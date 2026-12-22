// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.os.Handler
import android.os.Looper
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread

/**
 * Emotes in a session (the core's ct_session_emote, ct_host_emote, ct_emote_pad; the display draws them and
 * plays their sounds, web/js/emotes.js): the packs this installation may send, the picker the stream
 * menu's React opens on the display, as the desktop's stream menu and the page have it, and the premium
 * packs' signed files (docs/emotes.md), fetched from the looks server, checked natively (the web view
 * cannot check Ed25519) and kept, for the display.
 */
object Emotes {
    /** The display now (MainActivity sets it while a session shows one). */
    @Volatile var hud: HudWeb? = null
        set(value) {
            field = value
            AppCompanion.hud(value)
        }
    /** Opens one's friends (MainActivity): an earned pack's button, to bring three friends. */
    @Volatile var bringFriends: (() -> Unit)? = null
    /** Packs that are earned, never sold (Kindred, web/js/emotemotion.js `earned`). */
    val EARNED = setOf("kindred")
    private val main = Handler(Looper.getMainLooper())

    /** The packs we may send, as the core finds them in the looks server's proofs: the free one first. */
    fun packs(proofs: String, seed: ByteArray?): List<String> = runCatching {
        val a = JSONArray(Native.emotePacks(proofs, seed))
        List(a.length()) { a.getString(it) }
    }.getOrDefault(listOf("free")).ifEmpty { listOf("free") }

    /** The released packs (id -> version, Ko-fi code); null until asked. Asked again on a new UTC day (ListAge). */
    @Volatile private var listed: Map<String, Pair<Int, String>>? = null
    @Volatile private var listedAt = 0L
    @Volatile private var failedAt = 0L
    private val fetching = HashSet<String>()

    private fun folder(context: Context) = File(context.filesDir, "emotes").apply { mkdirs() }

    private fun get(url: String, limit: Int): ByteArray? = runCatching {
        val c = URL(url).openConnection() as HttpURLConnection
        c.connectTimeout = 10000
        c.readTimeout = 20000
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

    private fun list(): Map<String, Pair<Int, String>> {
        // A look that came out while the app runs: its pieces are listed at once (ListAge)
        listed?.let { if (!ListAge.stale(listedAt, failedAt)) return it }
        if (listed == null && !ListAge.stale(0, failedAt)) return emptyMap()
        val body = get(LooksWeb.LOOKS_URL + "?v=1", 1 shl 20) ?: run {
            failedAt = System.currentTimeMillis()
            return listed ?: emptyMap()
        }
        val out = HashMap<String, Pair<Int, String>>()
        runCatching {
            val a = JSONObject(String(body)).optJSONArray("emotes") ?: JSONArray()
            for (i in 0 until a.length()) {
                val p = a.optJSONObject(i) ?: continue
                val id = p.optString("id")
                if (!Regex("^[a-z0-9-]{1,32}$").matches(id) || id == "free") continue
                val kofi = p.optString("kofi").lowercase().takeIf { Regex("^[a-z0-9]{1,40}$").matches(it) } ?: ""
                out[id] = Pair(if (p.optInt("size") > 0) maxOf(1, p.optInt("version", 1)) else 0, kofi)
            }
        }
        listed = out
        listedAt = System.currentTimeMillis()
        return out
    }

    /**
     * Every pack but the free one comes as data (docs/emotes.md: its emotes name or carry their motions): its
     * emotes' ids and feelings for the core (ct_emote_pack_data), so that the packs we may send, what arrives and
     * the game night know it.
     */
    private fun teach(id: String, file: ByteArray) = runCatching {
        if (file.size < 69 + 6) return@runCatching
        val len = ((file[69].toInt() and 0xff) shl 24) or ((file[70].toInt() and 0xff) shl 16) or
            ((file[71].toInt() and 0xff) shl 8) or (file[72].toInt() and 0xff)
        if (len <= 0 || len > (2 shl 20)) return@runCatching
        val inflater = java.util.zip.Inflater()
        val out = ByteArray(len)
        var n = 0
        try {
            inflater.setInput(file, 73, file.size - 73)
            while (n < len && !inflater.finished()) {
                val k = inflater.inflate(out, n, len - n)
                if (k == 0 && (inflater.needsInput() || inflater.needsDictionary())) break
                n += k
            }
        } finally {
            inflater.end()
        }
        if (n != len) return@runCatching
        val emotes = JSONObject(String(out, Charsets.UTF_8)).optJSONArray("emotes") ?: return@runCatching
        // data: its emotes name their motions or carry them recorded (every pack but the free one)
        val first = emotes.optJSONObject(0)
        if (emotes.length() != 8 || first == null || !(first.has("motion") || first.has("track"))) return@runCatching
        val ids = List(8) { emotes.getJSONObject(it).optString("id") }
        val feelings = List(8) { emotes.getJSONObject(it).optString("feeling") }
        Native.emotePackData(id, ids.joinToString(","), feelings.joinToString(","))
    }

    /** The pack's file: the one kept, or fetched (and kept) when the server has a newer one; checked. */
    private fun keep(app: Context, id: String): ByteArray? {
        val dir = folder(app)
        val kept = dir.listFiles { f -> f.name.startsWith("$id-v") && f.name.endsWith(".psrptemote") }?.firstOrNull()
        val version = list()[id]?.first ?: 0
        if (version > 0 && kept?.name != "$id-v$version.psrptemote") {
            val fetched = get(LooksWeb.LOOKS_URL + "?v=1&emote=" + id, 768 * 1024)
            if (fetched != null && Native.emotePackCheck(fetched)) {
                dir.listFiles { f -> f.name.startsWith("$id-v") }?.forEach { it.delete() }
                File(dir, "$id-v$version.psrptemote").writeBytes(fetched)
                teach(id, fetched)
                return fetched
            }
        }
        return kept?.readBytes()?.takeIf { Native.emotePackCheck(it) }?.also { teach(id, it) }
    }

    /**
     * At the start (MainActivity): the packs kept here told to the core at once, then every released
     * pack fetched when the server has a newer one (as the desktop app does), so that a session knows them all.
     */
    fun prime(context: Context) {
        val app = context.applicationContext
        thread(name = "emote-packs") {
            val dir = folder(app)
            dir.listFiles { f -> f.name.endsWith(".psrptemote") }?.forEach { f ->
                val id = f.name.substringBefore("-v")
                runCatching { f.readBytes() }.getOrNull()?.takeIf { Native.emotePackCheck(it) }?.let { teach(id, it) }
            }
            for (id in list().keys) {
                synchronized(fetching) { if (!fetching.add(id)) null else Unit } ?: continue
                try {
                    keep(app, id)
                } finally {
                    synchronized(fetching) { fetching.remove(id) }
                }
            }
        }
    }

    /**
     * A premium pack's file for the display: the one kept, or fetched (and kept) when the server has a
     * newer one; checked before it goes. `deliver` runs on the main thread, not at all without a pack.
     */
    fun wantPack(context: Context, id: String, deliver: (ByteArray) -> Unit) {
        if (!Regex("^[a-z0-9-]{1,32}$").matches(id) || id == "free") return
        synchronized(fetching) { if (!fetching.add(id)) return }
        val app = context.applicationContext
        thread(name = "emote-pack") {
            try {
                keep(app, id)?.let { f -> main.post { deliver(f) } }
            } finally {
                synchronized(fetching) { fetching.remove(id) }
            }
        }
    }

    /** Where "Get it" goes: the pack's Ko-fi item once the server names it, else the shop. */
    fun shop(id: String): String = listed?.get(id)?.second?.takeIf { it.isNotEmpty() }?.let { "https://ko-fi.com/s/$it" }
        ?: "https://ko-fi.com/crypto90/shop"

    /** The menu's React: once the menu has gone and the display is in front again, the picker on it. */
    fun react(owned: List<String>, pack: String, controller: Boolean) {
        val h = hud ?: return
        val json = JSONObject().put("owned", JSONArray(owned)).put("packId", if (pack in owned) pack else "free")
            .put("controller", controller)
        main.postDelayed({ h.react(json.toString()) }, 200)
    }
}
