// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.File

/** A session we were in, for Recent sessions on the start screen. */
data class Recent(val invite: String, val host: String, val time: Long)

/** What the app keeps between starts: recent sessions, our picture. */
class Keep(private val context: Context) {
    private val prefs = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    private val avatarFile = File(context.filesDir, "avatar.jpg")

    fun recent(): List<Recent> = runCatching {
        val a = JSONArray(prefs.getString("recent", "[]"))
        (0 until a.length()).map { a.getJSONObject(it) }.map { Recent(it.getString("invite"), it.optString("host"), it.optLong("time")) }
    }.getOrDefault(emptyList())

    /** The newest first, eight at most, one entry per host. */
    fun remember(invite: String, host: String): List<Recent> {
        val list = (listOf(Recent(invite, host, System.currentTimeMillis())) + recent().filter { it.invite != invite && (host.isBlank() || it.host != host) }).take(8)
        val a = JSONArray()
        list.forEach { a.put(JSONObject().put("invite", it.invite).put("host", it.host).put("time", it.time)) }
        prefs.edit().putString("recent", a.toString()).apply()
        return list
    }

    var picture: Int
        get() = prefs.getInt("picture", 0)
        set(v) = prefs.edit().putInt("picture", v).apply()

    /** Sound: each its own volume, 0..100. */
    var gameVolume: Int
        get() = prefs.getInt("vol_game", 100)
        set(v) = prefs.edit().putInt("vol_game", v).apply()
    var voiceVolume: Int
        get() = prefs.getInt("vol_voice", 100)
        set(v) = prefs.edit().putInt("vol_voice", v).apply()
    var musicVolume: Int
        get() = prefs.getInt("vol_music", 80)
        set(v) = prefs.edit().putInt("vol_music", v).apply()
    /** Network & invites: the meeting point, and the STUN server ("" the default, "off", or one's own). */
    var meet: Boolean
        get() = prefs.getBoolean("meet", true)
        set(v) = prefs.edit().putBoolean("meet", v).apply()
    var stun: String
        get() = prefs.getString("stun", "") ?: ""
        set(v) = prefs.edit().putString("stun", v).apply()
    /** How strongly the controller rumbles: 0 off … 3 normal … 5 very strong (the desktop's levels). */
    var rumbleLevel: Int
        get() = prefs.getInt("rumble_level", 3)
        set(v) = prefs.edit().putInt("rumble_level", v.coerceIn(0, 5)).apply()

    fun avatar(): ByteArray? = avatarFile.takeIf { it.exists() }?.readBytes()

    fun clearAvatar() {
        avatarFile.delete()
    }

    /**
     * A picture from the gallery as the others get it: square from its middle, 256 pixels, JPEG
     * small enough for a session (at most 48 KB, as the desktop app's).
     */
    fun setAvatar(uri: Uri): ByteArray? = runCatching {
        val source = context.contentResolver.openInputStream(uri).use { BitmapFactory.decodeStream(it) } ?: return null
        val side = minOf(source.width, source.height)
        val square = Bitmap.createBitmap(source, (source.width - side) / 2, (source.height - side) / 2, side, side)
        var size = 256
        var bytes: ByteArray
        var quality = 88
        while (true) {
            val scaled = Bitmap.createScaledBitmap(square, size, size, true)
            val out = ByteArrayOutputStream()
            scaled.compress(Bitmap.CompressFormat.JPEG, quality, out)
            bytes = out.toByteArray()
            if (bytes.size <= 48 * 1024 || size <= 96) break
            if (quality > 60) quality -= 10 else size -= 32
        }
        avatarFile.writeBytes(bytes)
        bytes
    }.getOrNull()
}
