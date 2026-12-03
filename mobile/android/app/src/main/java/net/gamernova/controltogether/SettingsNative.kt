// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * What the settings need of the shared core (mobile/core/include/ctroom.h, "the settings' servers…";
 * src/main/cpp/jni_settings.cpp): the servers' addresses as the desktop reads them, one's own servers
 * while hosting, Recent sessions' quiet look, the controller only, the Spotify Jam, and another app's
 * sound as the room's music.
 */
object SettingsNative {
    init {
        System.loadLibrary("controltogether")
    }

    const val SERVER_MEET = 0
    const val SERVER_ROOMS = 1
    const val SERVER_PAGE = 2

    /** The address a setting stands for ("" the project's; "" back when switched off), or null when it is no address of that kind. */
    external fun serverUrl(kind: Int, setting: String): String?
    /** Before hostStart, after the network: one's own servers ("" the project's). False when one is no address. */
    external fun hostSetServers(host: Long, meet: String, rooms: String, page: String): Boolean
    /** Whether the host of a session joined before shares it now: 1 open now, 2 not open, 0 unknown. Blocks: not on the main thread. */
    external fun recentLook(invite: String, poster: Poster): Int
    /** Before connecting: "With my controller only", no picture, sound, voices, music or webcams. */
    external fun setControllerOnly(session: Long, on: Boolean)
    external fun jamCheck(link: String): Boolean
    /** The co-play protocol's version: a public room's has to be the same to be joined. */
    external fun protocolVersion(): Int
    /** Hosting, after the start: one's Spotify Jam for the room ("" none). */
    external fun hostSetJam(host: Long, link: String): Boolean
    /** Hosting: another app's sound as the room's music (a RoomNative music player's handle); musicStop or musicPlay ends it. */
    external fun musicProgram(music: Long, title: String, artist: String)
    external fun musicProgramFeed(music: Long, pcm: ShortArray, frames: Int, channels: Int, rate: Int)

    /** Asks over HTTPS for the core: "status\nbody", or null when no answer came. */
    fun interface Poster {
        fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray?
    }

    /** A form POST as the sessions make it (GuestSession.httpPost). */
    val httpPoster = Poster { url, body, timeoutMs ->
        runCatching {
            val c = java.net.URL(url).openConnection() as java.net.HttpURLConnection
            c.requestMethod = "POST"
            c.connectTimeout = timeoutMs
            c.readTimeout = timeoutMs
            c.doOutput = true
            c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
            c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
            c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
            val status = c.responseCode
            val stream = if (status >= 400) c.errorStream else c.inputStream
            val text = stream?.use { it.readBytes().take(64 * 1024).toByteArray() } ?: ByteArray(0)
            c.disconnect()
            "$status\n".toByteArray() + text
        }.getOrNull()
    }
}
