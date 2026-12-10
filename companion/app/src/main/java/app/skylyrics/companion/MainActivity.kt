package app.skylyrics.companion

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView

class MainActivity : Activity() {
    private lateinit var status: TextView
    private lateinit var now: TextView
    private val handler = Handler(Looper.getMainLooper())
    private val ticker = object : Runnable {
        override fun run() { refresh(); handler.postDelayed(this, 1000) }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val pad = (20 * resources.displayMetrics.density).toInt()
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(pad, pad, pad, pad) }
        fun label(text: String, size: Float, bold: Boolean = false) = TextView(this).apply {
            this.text = text; textSize = size; if (bold) setTypeface(typeface, android.graphics.Typeface.BOLD)
            setPadding(0, pad / 2, 0, pad / 2)
        }
        root.addView(label("SkyLyrics Companion", 22f, true))
        root.addView(label("Sends the song, duration and playback position of your music app to the SkyLyrics mod, " +
            "so lyrics follow the music automatically. Everything stays on this phone (127.0.0.1:${NowPlayingServer.PORT}).", 14f))
        status = label("", 15f, true)
        root.addView(status)
        root.addView(Button(this).apply {
            text = "Open notification access settings"
            setOnClickListener { startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS)) }
        })
        now = label("", 16f).apply { gravity = Gravity.START }
        root.addView(now)
        root.addView(label("Tip: allow SkyLyrics Companion in 'Notification access', and exclude it from battery optimization " +
            "so Android keeps it running while you play.", 13f))
        setContentView(ScrollView(this).apply { addView(root) })
    }

    override fun onResume() { super.onResume(); handler.post(ticker) }
    override fun onPause() { handler.removeCallbacks(ticker); super.onPause() }

    private fun refresh() {
        val enabled = Settings.Secure.getString(contentResolver, "enabled_notification_listeners")
            ?.contains(packageName) == true
        status.text = when {
            !enabled -> "Step 1: turn on notification access for SkyLyrics Companion."
            !NowPlayingState.listenerConnected -> "Notification access is on; waiting for Android to connect the service..."
            NowPlayingState.lastError.isNotEmpty() -> "Error: ${NowPlayingState.lastError}"
            NowPlayingServer.clients > 0 -> "Running - the mod is connected."
            else -> "Running - waiting for the mod to connect."
        }
        now.text = NowPlayingState.summary()
    }
}
