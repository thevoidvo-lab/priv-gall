package app.skylyrics.companion

import android.media.MediaMetadata
import android.media.session.MediaController
import android.media.session.PlaybackState
import android.os.SystemClock
import org.json.JSONObject

/** Latest song info taken from the active media session. Positions are extrapolated at read time. */
object NowPlayingState {
    private var title = ""
    private var artist = ""
    private var album = ""
    private var pkg = ""
    private var durationSec = 0.0
    private var basePosSec = -1.0        // < 0 => position unknown
    private var baseElapsedMs = 0L       // SystemClock.elapsedRealtime() at which basePosSec was valid
    private var speed = 1f
    private var playing = false
    @Volatile var listenerConnected = false
    @Volatile var lastError = ""

    @Synchronized
    fun update(c: MediaController?) {
        if (c == null) { playing = false; return }
        val md = c.metadata
        title = md?.getString(MediaMetadata.METADATA_KEY_TITLE).orEmpty()
        artist = (md?.getString(MediaMetadata.METADATA_KEY_ARTIST)
            ?: md?.getString(MediaMetadata.METADATA_KEY_ALBUM_ARTIST)).orEmpty()
        album = md?.getString(MediaMetadata.METADATA_KEY_ALBUM).orEmpty()
        val d = md?.getLong(MediaMetadata.METADATA_KEY_DURATION) ?: 0L
        durationSec = if (d > 0) d / 1000.0 else 0.0
        pkg = c.packageName.orEmpty()
        val ps = c.playbackState
        playing = ps?.state == PlaybackState.STATE_PLAYING
        if (ps != null && ps.position >= 0) {
            basePosSec = ps.position / 1000.0
            baseElapsedMs = if (ps.lastPositionUpdateTime > 0) ps.lastPositionUpdateTime else SystemClock.elapsedRealtime()
            speed = if (ps.playbackSpeed != 0f) ps.playbackSpeed else 1f
        } else {
            basePosSec = -1.0
        }
    }

    @Synchronized
    fun currentPositionSec(): Double {
        if (basePosSec < 0) return -1.0
        var p = basePosSec
        if (playing) p += (SystemClock.elapsedRealtime() - baseElapsedMs) / 1000.0 * speed
        if (durationSec > 0 && p > durationSec) p = durationSec
        return if (p < 0) 0.0 else p
    }

    /** One JSON line for the mod (see README "Auto song detection"). */
    @Synchronized
    fun toJson(): String {
        val o = JSONObject()
        o.put("title", title)
        o.put("artist", artist)
        o.put("album", album)
        o.put("duration", durationSec)
        o.put("playing", playing)
        o.put("package", pkg)
        val pos = currentPositionSec()
        if (pos >= 0) o.put("position", pos)
        return o.toString()
    }

    @Synchronized
    fun summary(): String =
        if (title.isEmpty()) "Nothing playing"
        else "$title - $artist\n${"%.1f".format(currentPositionSec().coerceAtLeast(0.0))}s / ${"%.0f".format(durationSec)}s" +
            (if (playing) "  (playing)" else "  (paused)") + "\n$pkg"
}
