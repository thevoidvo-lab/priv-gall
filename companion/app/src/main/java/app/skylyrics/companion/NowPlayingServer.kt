package app.skylyrics.companion

import java.io.IOException
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import kotlin.concurrent.thread

/** Loopback-only TCP server: every connected client (the Minecraft mod) gets one JSON line every 500 ms. */
object NowPlayingServer {
    const val PORT = 43817
    @Volatile private var running = false
    @Volatile var clients = 0
        private set
    private var server: ServerSocket? = null

    @Synchronized
    fun ensureStarted() {
        if (running) return
        running = true
        thread(name = "skylyrics-accept", isDaemon = true) { acceptLoop() }
    }

    private fun acceptLoop() {
        while (running) {
            try {
                val s = ServerSocket(PORT, 4, InetAddress.getByName("127.0.0.1")).also { server = it }
                NowPlayingState.lastError = ""
                while (running) {
                    val c = s.accept()
                    thread(name = "skylyrics-client", isDaemon = true) { serve(c) }
                }
            } catch (e: IOException) {
                NowPlayingState.lastError = "server: ${e.message}"
                try { Thread.sleep(3000) } catch (_: InterruptedException) { return }
            }
        }
    }

    private fun serve(c: Socket) {
        synchronized(this) { clients++ }
        try {
            c.tcpNoDelay = true
            val out = c.getOutputStream()
            while (running && !c.isClosed) {
                out.write((NowPlayingState.toJson() + "\n").toByteArray(Charsets.UTF_8))
                out.flush()
                Thread.sleep(500)
            }
        } catch (_: IOException) {
        } catch (_: InterruptedException) {
        } finally {
            try { c.close() } catch (_: IOException) {}
            synchronized(this) { clients-- }
        }
    }
}
