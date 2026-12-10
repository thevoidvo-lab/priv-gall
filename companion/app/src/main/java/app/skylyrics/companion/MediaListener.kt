package app.skylyrics.companion

import android.content.ComponentName
import android.media.MediaMetadata
import android.media.session.MediaController
import android.media.session.MediaSessionManager
import android.media.session.PlaybackState
import android.os.Handler
import android.os.Looper
import android.service.notification.NotificationListenerService

/**
 * Enabled by the user under "Notification access". Android then lets us read the active media sessions
 * (title, artist, duration, playback position) of any music/video app.
 */
class MediaListener : NotificationListenerService() {
    private val handler = Handler(Looper.getMainLooper())
    private val controllers = ArrayList<MediaController>()
    private var manager: MediaSessionManager? = null

    private val callback = object : MediaController.Callback() {
        override fun onPlaybackStateChanged(state: PlaybackState?) = refresh()
        override fun onMetadataChanged(metadata: MediaMetadata?) = refresh()
        override fun onSessionDestroyed() = refresh()
    }
    private val sessionsListener =
        MediaSessionManager.OnActiveSessionsChangedListener { list -> track(list ?: emptyList()) }

    override fun onListenerConnected() {
        super.onListenerConnected()
        NowPlayingState.listenerConnected = true
        NowPlayingServer.ensureStarted()
        val m = getSystemService(MediaSessionManager::class.java)
        manager = m
        val me = ComponentName(this, MediaListener::class.java)
        try {
            m.addOnActiveSessionsChangedListener(sessionsListener, me, handler)
            track(m.getActiveSessions(me))
        } catch (e: SecurityException) {
            NowPlayingState.lastError = "notification access missing"
        }
    }

    override fun onListenerDisconnected() {
        NowPlayingState.listenerConnected = false
        untrack()
        manager?.removeOnActiveSessionsChangedListener(sessionsListener)
        super.onListenerDisconnected()
    }

    private fun untrack() {
        controllers.forEach { it.unregisterCallback(callback) }
        controllers.clear()
    }

    private fun track(list: List<MediaController>) {
        untrack()
        list.forEach { it.registerCallback(callback, handler); controllers.add(it) }
        refresh()
    }

    /** Prefer a session that is playing; otherwise the first one that has metadata. */
    private fun refresh() {
        val c = controllers.firstOrNull { it.playbackState?.state == PlaybackState.STATE_PLAYING }
            ?: controllers.firstOrNull { it.metadata != null }
        NowPlayingState.update(c)
    }
}
