// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL

/** A public room, as the list shows it (server/rooms/psrpt_rooms.php). */
data class PublicRoom(
    val id: String,
    val title: String,
    val host: String,
    val game: String,
    val lang: String,
    val players: Int,
    val max: Int,
    val policy: String,
    val control: String,
    val console: String,
    val invite: String,
    val supporter: Boolean,
    /** Friends in a web browser are welcome. */
    val web: Boolean = false,
    /** Seconds since 1970 when it opened, 0 unknown. */
    val since: Long = 0,
    /** The game's picture on Sony's image server, or "". */
    val cover: String = "",
    /** A picture of the game now, from the list, or "". */
    val picture: String = "",
    /** Each player's initial (the host first), and their picture's address on the list ("" for none). */
    val initials: List<String> = emptyList(),
    val faces: List<String> = emptyList(),
    /** Who streams it on Twitch: channel names. */
    val twitch: List<String> = emptyList(),
    /** The room's co-play protocol: one of another version of the app cannot be joined. */
    val compatible: Boolean = true,
    /** The host's controller in their look, as the list checked it (docs/public-rooms.md), or null. */
    val pad: PadLook? = null,
) {
    val full: Boolean get() = max > 0 && players >= max
}

/** The list of public rooms and room codes (the same server as the desktop app's). */
object Rooms {
    const val URL = "https://gamernova.net/api/psrpt_rooms.php"

    private fun get(address: String): JSONObject {
        val c = URL(address).openConnection() as HttpURLConnection
        c.connectTimeout = 6000
        c.readTimeout = 8000
        c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
        try {
            val stream = if (c.responseCode >= 400) c.errorStream else c.inputStream
            val text = stream?.use { String(it.readBytes(), Charsets.UTF_8) } ?: ""
            return JSONObject(text)
        } finally {
            c.disconnect()
        }
    }

    /** How often the list wants to be read while it is looked at (5 to 60 s), as it said last. */
    @Volatile var pollMs = 15000L
        private set

    private val roomId = Regex("^[0-9a-f]{16}$")
    private val protocol by lazy { SettingsNative.protocolVersion() }
    private val twitchLogin = Regex("^[a-z0-9_]{3,25}$")

    /** An address of the list with what is asked of it. */
    private fun at(base: String, query: String) = base + (if (base.contains('?')) "&" else "?") + query

    /** The rooms open now, from the list the settings name; throws when the list cannot be reached. */
    fun list(base: String = URL): List<PublicRoom> {
        val o = get(at(base, "v=1"))
        if (o.has("ok") && !o.optBoolean("ok")) throw IllegalStateException(o.optString("error").ifEmpty { "The list of public rooms gave an answer the app does not understand." })
        pollMs = o.optLong("poll", 15000L).coerceIn(5000L, 60000L)
        val a = o.optJSONArray("rooms") ?: return emptyList()
        return (0 until a.length()).mapNotNull { i ->
            val r = a.getJSONObject(i)
            val invite = r.optString("invite")
            if (invite.isEmpty()) return@mapNotNull null
            PublicRoom(
                id = r.optString("id"),
                title = r.optString("title"),
                host = r.optString("host"),
                game = r.optString("game"),
                lang = r.optString("lang"),
                players = r.optInt("players"),
                max = r.optInt("max"),
                policy = r.optString("policy"),
                control = r.optString("control"),
                console = r.optString("console"),
                invite = invite,
                supporter = r.optBoolean("supporter"),
            ).let { room -> withPictures(room, r, base) }
        }
    }

    /** What else the list says of a room, as the desktop reads it (gui/src/coplayrooms.cpp): pictures only from where they may come. */
    private fun withPictures(room: PublicRoom, r: JSONObject, base: String): PublicRoom {
        val id = room.id
        val taken = r.optLong("preview")
        val picture = if (taken > 0 && roomId.matches(id)) at(base, "v=1&preview=$id&t=$taken") else ""
        val initials = r.optString("initials").let { s ->
            val out = ArrayList<String>()
            var i = 0
            while (i < s.length && out.size < 16) {
                val cp = s.codePointAt(i)
                out.add(if (Character.isLetterOrDigit(cp)) String(Character.toChars(cp)) else "?")
                i += Character.charCount(cp)
            }
            out
        }
        val faces = r.optJSONArray("faces").let { a ->
            initials.indices.map { i ->
                val name = a?.optString(i).orEmpty()
                if (Regex("^[0-9a-f]{16}$").matches(name) && roomId.matches(id)) at(base, "v=1&face=$id&h=$name") else ""
            }
        }
        val twitch = r.optJSONArray("twitch").let { a ->
            (0 until (a?.length() ?: 0)).map { a!!.optString(it) }.filter { twitchLogin.matches(it) }.distinct().take(16)
        }
        val cover = r.optString("cover").takeIf { it.startsWith("https://image.api.playstation.com/") && it.length < 400 } ?: ""
        return room.copy(
            web = r.optBoolean("web"), since = r.optLong("since"), cover = cover, picture = picture,
            initials = initials, faces = faces, twitch = twitch,
            compatible = r.optInt("proto") == protocol, pad = PadLook.of(r.optJSONObject("pad")),
            title = room.title.take(60), game = room.game.take(80), host = room.host.take(32), lang = room.lang.take(2),
            policy = room.policy.takeIf { it == "watch" || it == "open" } ?: "ask",
            control = room.control.takeIf { it == "turns" || it == "host" || it == "each" } ?: "all",
        )
    }

    /** A picture from the list (a room's picture now, a player's): the bytes, or null. */
    fun picture(address: String): ByteArray? = runCatching {
        val c = URL(address).openConnection() as HttpURLConnection
        c.connectTimeout = 6000
        c.readTimeout = 8000
        c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
        try {
            if (c.responseCode != 200) null else c.inputStream.use { it.readBytes().take(512 * 1024).toByteArray() }
        } finally {
            c.disconnect()
        }
    }.getOrNull()

    /** The invite behind a room code (twelve digits); throws with a message for people. */
    fun resolveCode(digits: String, base: String = URL): String {
        val alias = Native.roomCodeAlias(digits) ?: throw IllegalArgumentException("A room code has twelve digits.")
        val id = alias.copyOfRange(0, 32).joinToString("") { "%02x".format(it) }
        if (base.isEmpty()) throw IllegalStateException("Room codes need the list of public rooms, which is switched off in Settings › Network & invites.")
        val o = get(at(base, "v=1&code=$id"))
        if (!o.optBoolean("ok")) {
            throw IllegalStateException(
                when (o.optString("error")) {
                    "no room has this code" -> "No room has this code right now. Check the digits, or ask whether they still host."
                    "too many codes tried" -> "Too many room codes were tried from this network in the last hour. Try again later, or ask for their invite."
                    "" -> "The room code could not be looked up."
                    else -> o.optString("error")
                }
            )
        }
        val data = o.optString("data")
        if (data.isEmpty())
            throw IllegalStateException("This list of rooms does not know room codes yet. Ask for their invite.")
        val invite = Native.roomCodeOpen(digits, alias, data)
            ?: throw IllegalStateException("No room has this code right now. Check the digits, or ask whether they still host.")
        if (invite.isEmpty())
            throw IllegalStateException("This room code led to an invite that does not belong to it, so you were not connected. Ask for their invite.")
        return invite
    }

    /**
     * An invite as people see it: with the project's name ("controltogether://…") also where it came
     * with the old one ("psrpt://…", which every version reads and the library still writes for
     * apps before 0.9.0).
     */
    fun shown(text: String): String = text.trim().let {
        when {
            it.startsWith("psrpt-relay://") -> "controltogether-relay://" + it.removePrefix("psrpt-relay://")
            it.startsWith("psrpt://") -> "controltogether://" + it.removePrefix("psrpt://")
            else -> it
        }
    }

    /** Twelve digits, with spaces or dashes between, is a room code. */
    fun isRoomCode(text: String): Boolean {
        val digits = text.filter { it.isDigit() }
        return digits.length == 12 && text.all { it.isDigit() || it == ' ' || it == '-' }
    }
}
