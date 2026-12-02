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
)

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

    /** The rooms open now; throws when the list cannot be reached. */
    fun list(): List<PublicRoom> {
        val o = get("$URL?v=1")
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
            )
        }
    }

    /** The invite behind a room code (twelve digits); throws with a message for people. */
    fun resolveCode(digits: String): String {
        val alias = Native.roomCodeAlias(digits) ?: throw IllegalArgumentException("A room code has twelve digits.")
        val id = alias.copyOfRange(0, 32).joinToString("") { "%02x".format(it) }
        val o = get("$URL?v=1&code=$id")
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
        return Native.roomCodeOpen(alias, data)
            ?: throw IllegalStateException("No room has this code right now. Check the digits, or ask whether they still host.")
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
