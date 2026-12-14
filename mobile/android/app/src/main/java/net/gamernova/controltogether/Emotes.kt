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

    /** The released packs (id -> version, Ko-fi code), asked once a run; null until then. */
    @Volatile private var listed: Map<String, Pair<Int, String>>? = null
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
        listed?.let { return it }
        val body = get(LooksWeb.LOOKS_URL + "?v=1", 1 shl 20) ?: return emptyMap()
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
        return out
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
                val dir = folder(app)
                val kept = dir.listFiles { f -> f.name.startsWith("$id-v") && f.name.endsWith(".psrptemote") }?.firstOrNull()
                val version = list()[id]?.first ?: 0
                var file: ByteArray? = null
                if (version > 0 && kept?.name != "$id-v$version.psrptemote") {
                    val fetched = get(LooksWeb.LOOKS_URL + "?v=1&emote=" + id, 768 * 1024)
                    if (fetched != null && Native.emotePackCheck(fetched)) {
                        dir.listFiles { f -> f.name.startsWith("$id-v") }?.forEach { it.delete() }
                        File(dir, "$id-v$version.psrptemote").writeBytes(fetched)
                        file = fetched
                    }
                }
                if (file == null && kept != null) file = kept.readBytes().takeIf { Native.emotePackCheck(it) }
                file?.let { f -> main.post { deliver(f) } }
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
