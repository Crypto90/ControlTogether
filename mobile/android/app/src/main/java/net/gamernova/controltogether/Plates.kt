// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.os.Handler
import android.os.Looper
import org.json.JSONObject
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread

/**
 * Nameplates for the web views that draw them (the display on the game picture, Friends, Controller
 * skins and its shop, the game night's card: docs/controller-skins.md "Nameplates"). Every nameplate
 * comes from the looks server's list (`plates`: the numbers its ring is drawn with, `art` the version of
 * its decoration's pictures); the pictures are two signed files a nameplate (coplay/nameplateart.h:
 * "base", a still picture and a small sheet; "large", a large sheet), fetched from the looks server,
 * checked natively (Native.plateArtCheck: the web views cannot check Ed25519) and kept, as the premium
 * emote packs' (Emotes.kt). The pages take them with web/js/platesart.js addCheckedPlateArt. iOS: Plates.swift.
 */
object Plates {
    private val main = Handler(Looper.getMainLooper())
    private val ID = Regex("^[a-z0-9][a-z0-9-]{0,31}$")
    /** The looks server's list (its text) and when it came: asked again after an hour (a new look's nameplate). */
    @Volatile private var listed: Pair<Long, String>? = null
    private val listLock = Any()
    /** What waits for each file being fetched ("<id>.<part>"): every page that asked. */
    private val waiting = HashMap<String, MutableList<(ByteArray) -> Unit>>()

    private fun folder(context: Context) = File(context.filesDir, "plates").apply { mkdirs() }

    private fun get(url: String, limit: Int): ByteArray? = runCatching {
        val c = URL(url).openConnection() as HttpURLConnection
        c.connectTimeout = 10000
        c.readTimeout = 20000
        c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
        try {
            if (c.responseCode != 200) return@runCatching null
            c.inputStream.use { input ->
                val out = java.io.ByteArrayOutputStream()
                val buf = ByteArray(16384)
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    out.write(buf, 0, n)
                    if (out.size() > limit) return@runCatching null
                }
                out.toByteArray()
            }
        } finally {
            c.disconnect()
        }
    }.getOrNull()

    /** The looks server's list as text (blocking), once an hour at most; null without an answer. */
    fun list(): String? {
        synchronized(listLock) {
            val had = listed
            if (had != null && System.currentTimeMillis() - had.first < 3600_000L) return had.second
            val text = get(LooksWeb.LOOKS_URL + "?v=1", 1 shl 20)?.toString(Charsets.UTF_8)
                ?.takeIf { runCatching { JSONObject(it).optBoolean("ok") }.getOrDefault(false) }
            if (text != null) listed = System.currentTimeMillis() to text
            return text ?: had?.second
        }
    }

    /** The list for a page (its text), on the main thread; nothing without one. */
    fun wantList(deliver: (String) -> Unit) {
        thread(name = "plates-list") { list()?.let { t -> main.post { deliver(t) } } }
    }

    /** The version of a nameplate's pictures as the list names it; 0: none (not listed, or the ring alone). */
    private fun artVersion(id: String): Int {
        val text = list() ?: return 0
        val a = runCatching { JSONObject(text).optJSONArray("plates") }.getOrNull() ?: return 0
        for (i in 0 until a.length()) {
            val p = a.optJSONObject(i) ?: continue
            if (p.optString("id") == id) return p.optInt("art").coerceAtLeast(0)
        }
        return 0
    }

    /**
     * A nameplate's pictures file for a page ("base" or "large"): the one kept, or fetched (and kept) when
     * the server has a newer one; checked before it goes. `deliver` runs on the main thread, not at all
     * without a file; pages that ask while it is being fetched get the same one.
     */
    fun wantArt(context: Context, id: String, part: String, deliver: (ByteArray) -> Unit) {
        if (!ID.matches(id) || (part != "base" && part != "large")) return
        val key = "$id.$part"
        synchronized(waiting) {
            waiting[key]?.let { it.add(deliver); return }
            waiting[key] = mutableListOf(deliver)
        }
        val app = context.applicationContext
        thread(name = "plate-art") {
            var file: ByteArray? = null
            try {
                file = artFile(app, id, part, key)
            } finally {
                val all = synchronized(waiting) { waiting.remove(key) }.orEmpty()
                file?.let { f -> main.post { all.forEach { runCatching { it(f) } } } }
            }
        }
    }

    private fun artFile(app: Context, id: String, part: String, key: String): ByteArray? {
        val dir = folder(app)
        // "<id>.<part>-v<version>.psrptplate": an id has no dot, so the parts never mix
        val kept = dir.listFiles { f -> f.name.startsWith("$key-v") && f.name.endsWith(".psrptplate") }?.firstOrNull()
        val version = artVersion(id)
        if (version > 0 && kept?.name != "$key-v$version.psrptplate") {
            val fetched = get(LooksWeb.LOOKS_URL + "?v=1&plate=" + id + "&part=" + part, 3 * 1024 * 1024)
            if (fetched != null && Native.plateArtCheck(fetched)) {
                dir.listFiles { f -> f.name.startsWith("$key-v") }?.forEach { it.delete() }
                File(dir, "$key-v$version.psrptplate").writeBytes(fetched)
                return fetched
            }
            if (fetched != null) android.util.Log.w("ControlTogether", "plates: $id ($part) from the looks server is not the project's")
        }
        val ok = kept?.readBytes()?.takeIf { Native.plateArtCheck(it) }
        if (ok == null) android.util.Log.i("ControlTogether", "plates: no pictures for $id ($part, version $version): its ring alone")
        return ok
    }

    /** A page's message {type: 'plateArtWanted', id, part}: its file, checked, to `deliver` as base64. */
    fun wanted(context: Context, m: JSONObject, deliver: (String) -> Unit) =
        wantArt(context, m.optString("id"), m.optString("part")) {
            deliver(android.util.Base64.encodeToString(it, android.util.Base64.NO_WRAP))
        }
}
