#include <jni.h>

#include "src/consensus/constants.h"
#include "src/genesis.h"
#include "src/node.h"
#include "src/p2p.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

namespace {

constexpr std::uint16_t NODE_PORT = 8333;
constexpr std::size_t MAX_LOG_LINES = 300;

std::mutex lifecycle_mutex;
std::mutex log_mutex;
std::mutex status_mutex;
std::thread node_thread;
std::atomic<bool> node_running{false};
std::atomic<std::size_t> block_height{0};
std::atomic<std::size_t> peer_count{0};
std::deque<std::string> log_lines;
std::string node_state = "STOPPED";
std::string synchronization_state = "NOT_STARTED";

void add_log(const std::string& message) {
    std::lock_guard<std::mutex> lock(log_mutex);
    log_lines.push_back(message);
    while (log_lines.size() > MAX_LOG_LINES) {
        log_lines.pop_front();
    }
}

void set_state(const std::string& state) {
    std::lock_guard<std::mutex> lock(status_mutex);
    node_state = state;
}

void set_sync_state(const std::string& state) {
    std::lock_guard<std::mutex> lock(status_mutex);
    synchronization_state = state;
}

std::string from_java(JNIEnv* env, jstring value) {
    if (value == nullptr) {
        return {};
    }
    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (chars == nullptr) {
        return {};
    }
    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}

bool resolve_ipv4(const std::string& host, std::string& address) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* results = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &results) != 0) {
        return false;
    }

    char buffer[INET_ADDRSTRLEN]{};
    const auto* ipv4 =
        reinterpret_cast<const sockaddr_in*>(results->ai_addr);
    const bool converted =
        inet_ntop(AF_INET, &ipv4->sin_addr, buffer, sizeof(buffer)) != nullptr;
    if (converted) {
        address = buffer;
    }
    freeaddrinfo(results);
    return converted;
}

bool parse_seed(std::string seed, std::string& host, std::uint16_t& port) {
    port = NODE_PORT;
    const std::size_t colon = seed.rfind(':');
    if (colon != std::string::npos) {
        const std::string port_text = seed.substr(colon + 1);
        if (port_text.empty()) {
            return false;
        }
        try {
            const unsigned long parsed = std::stoul(port_text);
            if (parsed == 0 || parsed > 65535) {
                return false;
            }
            port = static_cast<std::uint16_t>(parsed);
        } catch (...) {
            return false;
        }
        seed.resize(colon);
    }
    host = seed;
    return !host.empty();
}

void wake_server() {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(NODE_PORT);
    inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    close(fd);
}

void run_node(const std::string& chain_path, const std::string& seed) {
    try {
        larb::Node node(
            larb::Genesis::create(),
            larb::INITIAL_POW_DIFFICULTY
        );
        if (!node.load_state(chain_path)) {
            add_log("ERROR: File state blockchain tidak valid atau gagal dibaca.");
            set_state("ERROR");
            node_running.store(false);
            return;
        }

        block_height.store(node.chain_size() - 1);
        add_log("State blockchain dimuat; tinggi blok " +
                std::to_string(block_height.load()) + ".");

        larb::P2PServer server(NODE_PORT);
        server.set_blockchain(&node.blockchain());
        server.set_node(&node);
        if (!server.start()) {
            add_log("ERROR: Gagal membuka port P2P 8333.");
            set_state("ERROR");
            node_running.store(false);
            return;
        }

        std::string seed_host;
        std::uint16_t seed_port = NODE_PORT;
        if (parse_seed(seed, seed_host, seed_port)) {
            set_sync_state("SYNCING");
            std::string seed_ip;
            add_log("Mencari seed node " + seed_host + ":" +
                    std::to_string(seed_port) + ".");
            if (resolve_ipv4(seed_host, seed_ip)) {
                server.add_peer(seed_ip, seed_port);
                add_log("Menghubungkan ke seed " + seed_ip + ":" +
                        std::to_string(seed_port) + ".");
                if (server.sync_from_peer(seed_ip, seed_port)) {
                    if (node.save_state(chain_path)) {
                        set_sync_state("SYNCED");
                        add_log("Sinkronisasi seed berhasil; tinggi blok " +
                                std::to_string(node.chain_size() - 1) + ".");
                    } else {
                        set_sync_state("SAVE_FAILED");
                        add_log("ERROR: State hasil sinkronisasi gagal disimpan.");
                    }
                } else {
                    set_sync_state("NO_UPDATE_OR_UNREACHABLE");
                    add_log("Seed tidak mengirim chain yang lebih baru; node tetap berjalan.");
                }
            } else {
                set_sync_state("SEED_UNRESOLVED");
                add_log("Seed tidak dapat di-resolve ke alamat IPv4.");
            }
        } else {
            set_sync_state("INVALID_SEED");
            add_log("Alamat seed tidak valid; node berjalan tanpa seed.");
        }

        peer_count.store(server.peer_count());
        block_height.store(node.chain_size() - 1);
        set_state("RUNNING");
        add_log("Node P2P aktif pada port 8333.");

        while (node_running.load()) {
            server.serve_once();
            const std::size_t height = node.chain_size() - 1;
            if (height != block_height.load()) {
                block_height.store(height);
                if (node.save_state(chain_path)) {
                    add_log("Blok baru disimpan; tinggi blok " +
                            std::to_string(height) + ".");
                } else {
                    add_log("ERROR: Gagal menyimpan blok baru ke filesDir.");
                }
            }
        }

        server.stop();
        if (!node.save_state(chain_path)) {
            add_log("ERROR: Penyimpanan state terakhir gagal.");
        }
    } catch (const std::exception& error) {
        add_log(std::string("ERROR: Node berhenti: ") + error.what());
        set_state("ERROR");
        node_running.store(false);
        peer_count.store(0);
        return;
    }

    peer_count.store(0);
    node_running.store(false);
    set_state("STOPPED");
    add_log("Node dihentikan.");
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_larb_node_MainActivity_nativeStartNode(
    JNIEnv* env,
    jobject,
    jstring chain_path,
    jstring seed_node
) {
    const std::string chain = from_java(env, chain_path);
    const std::string seed = from_java(env, seed_node);
    if (chain.empty()) {
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(lifecycle_mutex);
    if (node_running.load()) {
        return JNI_FALSE;
    }
    if (node_thread.joinable()) {
        node_thread.join();
    }

    {
        std::lock_guard<std::mutex> log_lock(log_mutex);
        log_lines.clear();
    }
    node_running.store(true);
    set_state("STARTING");
    set_sync_state("NOT_STARTED");
    add_log("Memulai node LARB...");
    node_thread = std::thread(run_node, chain, seed);
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_larb_node_MainActivity_nativeStopNode(JNIEnv*, jobject) {
    if (node_running.exchange(false)) {
        add_log("Menghentikan node...");
        wake_server();
    }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_larb_node_MainActivity_nativeIsNodeRunning(JNIEnv*, jobject) {
    return node_running.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_larb_node_MainActivity_nativeGetStatus(JNIEnv* env, jobject) {
    std::string state;
    std::string sync_state;
    {
        std::lock_guard<std::mutex> lock(status_mutex);
        state = node_state;
        sync_state = synchronization_state;
    }

    std::ostringstream status;
    status << "STATUS=" << state
           << "\nSYNC_STATUS=" << sync_state
           << "\nBLOCK_HEIGHT=" << block_height.load()
           << "\nPEERS=" << peer_count.load();
    return env->NewStringUTF(status.str().c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_larb_node_MainActivity_nativeDrainLogs(JNIEnv* env, jobject) {
    std::ostringstream output;
    {
        std::lock_guard<std::mutex> lock(log_mutex);
        while (!log_lines.empty()) {
            output << log_lines.front() << '\n';
            log_lines.pop_front();
        }
    }
    return env->NewStringUTF(output.str().c_str());
}
