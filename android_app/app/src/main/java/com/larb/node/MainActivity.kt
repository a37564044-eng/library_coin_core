package com.larb.node

import android.app.Activity
import android.content.Context
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.text.InputType
import android.view.Gravity
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast
import java.io.File

class MainActivity : Activity() {
    private external fun nativeStartNode(chainPath: String, seedNode: String): Boolean
    private external fun nativeStopNode()
    private external fun nativeIsNodeRunning(): Boolean
    private external fun nativeGetStatus(): String
    private external fun nativeDrainLogs(): String

    private val handler = Handler(Looper.getMainLooper())
    private lateinit var seedInput: EditText
    private lateinit var statusText: TextView
    private lateinit var logText: TextView
    private lateinit var logScroll: ScrollView
    private var chainFile: File? = null
    private var wakeLock: PowerManager.WakeLock? = null

    private val pollNode = object : Runnable {
        override fun run() {
            if (::statusText.isInitialized) {
                updateStatus()
                drainLogs()
                handler.postDelayed(this, 1000)
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        try {
            chainFile = copyChainFromAssetsOnce()
        } catch (error: Exception) {
            Toast.makeText(this, "Gagal menyiapkan state blockchain: ${error.message}", Toast.LENGTH_LONG).show()
        }
        createUi()
    }

    override fun onStart() {
        super.onStart()
        handler.post(pollNode)
    }

    override fun onStop() {
        handler.removeCallbacks(pollNode)
        super.onStop()
    }

    override fun onDestroy() {
        releaseWakeLock()
        super.onDestroy()
    }

    private fun copyChainFromAssetsOnce(): File {
        val destination = File(filesDir, "larb_chain.dat")
        if (!destination.exists()) {
            val temporary = File(filesDir, "larb_chain.dat.tmp")
            try {
                assets.open("larb_chain.dat").use { input ->
                    temporary.outputStream().use { output -> input.copyTo(output) }
                }
                check(temporary.length() > 0L) { "larb_chain.dat kosong" }
                check(temporary.renameTo(destination)) {
                    "Tidak dapat menyimpan larb_chain.dat ke filesDir"
                }
            } catch (error: Exception) {
                temporary.delete()
                throw error
            }
        }
        check(destination.isFile && destination.length() > 0L) {
            "larb_chain.dat tidak ditemukan atau kosong"
        }
        return destination
    }

    private fun createUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(20, 20, 20, 20)
            setBackgroundColor(0xFFF4F6F8.toInt())
        }

        root.addView(TextView(this).apply {
            text = "LARB Mainnet Node"
            textSize = 24f
            setTextColor(0xFF15202B.toInt())
        })

        root.addView(TextView(this).apply {
            text = "IP / hostname Seed Node"
            textSize = 14f
            setPadding(0, 18, 0, 4)
        })

        seedInput = EditText(this).apply {
            setSingleLine(true)
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            hint = BuildConfig.DEFAULT_SEED_NODE
            setText(BuildConfig.DEFAULT_SEED_NODE)
        }
        root.addView(seedInput, matchWidth())

        val buttons = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
        }
        buttons.addView(Button(this).apply {
            text = "Start Node"
            setOnClickListener { startNode() }
        }, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        buttons.addView(Button(this).apply {
            text = "Stop Node"
            setOnClickListener {
                nativeStopNode()
                releaseWakeLock()
            }
        }, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        root.addView(buttons)

        statusText = TextView(this).apply {
            text = "STATUS=STOPPED\nBLOCK_HEIGHT=0\nPEERS=0"
            textSize = 15f
            setTextColor(0xFF15202B.toInt())
            setPadding(0, 12, 0, 12)
        }
        root.addView(statusText)

        root.addView(TextView(this).apply {
            text = "Log node"
            textSize = 16f
            setTextColor(0xFF15202B.toInt())
        })

        logText = TextView(this).apply {
            textSize = 13f
            setTextColor(0xFF243447.toInt())
            setPadding(10, 10, 10, 10)
        }
        logScroll = ScrollView(this).apply {
            isFillViewport = true
            addView(logText)
        }
        root.addView(
            logScroll,
            LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                0,
                1f
            )
        )
        setContentView(root)
    }

    private fun startNode() {
        val chain = chainFile
        if (chain == null || !chain.isFile) {
            Toast.makeText(this, "State blockchain belum tersedia.", Toast.LENGTH_LONG).show()
            return
        }

        val seed = seedInput.text.toString().trim().ifEmpty {
            BuildConfig.DEFAULT_SEED_NODE
        }
        if (nativeStartNode(chain.absolutePath, seed)) {
            acquireWakeLock()
        } else {
            Toast.makeText(this, "Node sudah berjalan atau gagal dimulai.", Toast.LENGTH_SHORT).show()
        }
    }

    private fun updateStatus() {
        val status = nativeGetStatus()
        statusText.text = status.replace("\n", "   |   ")
    }

    private fun drainLogs() {
        val fresh = nativeDrainLogs()
        if (fresh.isNotEmpty()) {
            logText.append(fresh)
            if (logText.text.length > 40000) {
                logText.text = logText.text.toString().takeLast(30000)
            }
            logScroll.post { logScroll.fullScroll(ScrollView.FOCUS_DOWN) }
        }

        if (!nativeIsNodeRunning()) {
            releaseWakeLock()
        }
    }

    private fun acquireWakeLock() {
        if (wakeLock?.isHeld == true) return
        val powerManager = getSystemService(Context.POWER_SERVICE) as PowerManager
        wakeLock = powerManager.newWakeLock(
            PowerManager.PARTIAL_WAKE_LOCK,
            "LARB:Node"
        ).apply {
            setReferenceCounted(false)
            acquire()
        }
    }

    private fun releaseWakeLock() {
        wakeLock?.let {
            if (it.isHeld) it.release()
        }
        wakeLock = null
    }

    private fun matchWidth() =
        LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT
        )

    companion object {
        init {
            System.loadLibrary("larb_android")
        }
    }
}
