cmake_minimum_required(VERSION 3.22.1)

project(larb_android LANGUAGES C CXX)

include(FetchContent)

set(LARB_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../..")
set(OQS_BUILD_ONLY_LIB ON CACHE BOOL "" FORCE)
set(OQS_DIST_BUILD OFF CACHE BOOL "" FORCE)
set(OQS_USE_OPENSSL OFF CACHE BOOL "" FORCE)
set(OQS_MINIMAL_BUILD "SIG_ml_dsa_44" CACHE STRING "" FORCE)

FetchContent_Declare(
    liboqs
    GIT_REPOSITORY https://github.com/open-quantum-safe/liboqs.git
    GIT_TAG 0.14.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(liboqs)

find_package(openssl REQUIRED CONFIG)

add_library(larb_core STATIC
    "${LARB_ROOT}/src/consensus/coin_core.cpp"
    "${LARB_ROOT}/src/wallet/wallet.cpp"
    "${LARB_ROOT}/src/address_codec.cpp"
    "${LARB_ROOT}/src/crypto/pqc.cpp"
    "${LARB_ROOT}/src/crypto/pqc_backend.cpp"
    "${LARB_ROOT}/src/transaction.cpp"
    "${LARB_ROOT}/src/utxo.cpp"
    "${LARB_ROOT}/src/utxo_set.cpp"
    "${LARB_ROOT}/src/mempool.cpp"
    "${LARB_ROOT}/src/block.cpp"
    "${LARB_ROOT}/src/script.cpp"
    "${LARB_ROOT}/src/genesis.cpp"
    "${LARB_ROOT}/src/blockchain.cpp"
    "${LARB_ROOT}/src/node.cpp"
    "${LARB_ROOT}/src/p2p.cpp"
    "${LARB_ROOT}/src/chain_codec.cpp"
    "${LARB_ROOT}/src/transaction_validator.cpp"
    "${LARB_ROOT}/src/message_transaction.cpp"
    "${LARB_ROOT}/src/message.cpp"
    "${LARB_ROOT}/src/block_validator.cpp"
    "${LARB_ROOT}/src/consensus/pow.cpp"
    "${LARB_ROOT}/src/persistence.cpp"
    "${LARB_ROOT}/src/mainnet_final.cpp"
)

set_target_properties(larb_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(larb_core PUBLIC
    "${LARB_ROOT}/src"
    "${LARB_ROOT}/src/wallet"
    "${liboqs_BINARY_DIR}/include"
)
target_link_libraries(larb_core PUBLIC openssl::crypto oqs)

add_library(larb_android SHARED android_node_jni.cpp)
target_include_directories(larb_android PRIVATE "${LARB_ROOT}")
target_link_libraries(larb_android PRIVATE larb_core openssl::crypto oqs android log)
