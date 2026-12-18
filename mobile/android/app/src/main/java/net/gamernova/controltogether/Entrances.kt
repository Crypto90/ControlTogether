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
 * Entrances (docs/entrances.md): the display plays them as people come in (web/js/entrances.js); the
 * premium ones' signed files are fetched from the looks server, checked natively (ct_entrance_check: the
 * web view cannot check Ed25519) and kept here, for the display (ctHud.entrance). iOS: Entrances.swift.
 */
object Entrances {
    private val main = Handler(Looper.getMainLooper())
    private val ID = Regex("^[a-z0-9-]{1,32}$")

    /** The released entrances (id -> version, Ko-fi code); null until asked. Asked again on a new UTC day (ListAge). */
    @Volatile private var listed: Map<String, Pair<Int, String>>? = null
    @Volatile private var listedAt = 0L
    @Volatile private var failedAt = 0L
    private val fetching = HashSet<String>()

    private fun folder(context: Context) = File(context.filesDir, "entrances").apply { mkdirs() }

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
            val a = JSONObject(String(body)).optJSONArray("entrances") ?: JSONArray()
            for (i in 0 until a.length()) {
                val p = a.optJSONObject(i) ?: continue
                val id = p.optString("id")
                if (!ID.matches(id) || id == "hello") continue
                val kofi = p.optString("kofi").lowercase().takeIf { Regex("^[a-z0-9]{1,40}$").matches(it) } ?: ""
                out[id] = Pair(if (p.optInt("size") > 0) maxOf(1, p.optInt("version", 1)) else 0, kofi)
            }
        }
        listed = out
        listedAt = System.currentTimeMillis()
        return out
    }

    /**
     * A premium entrance's file for the display: the one kept, or fetched (and kept) when the server has a
     * newer one; checked before it goes. `deliver` runs on the main thread, not at all without one.
     */
    fun want(context: Context, id: String, deliver: (ByteArray) -> Unit) {
        if (!ID.matches(id) || id == "hello") return
        synchronized(fetching) { if (!fetching.add(id)) return }
        val app = context.applicationContext
        thread(name = "entrance") {
            try {
                val dir = folder(app)
                val kept = dir.listFiles { f -> f.name.startsWith("$id-v") && f.name.endsWith(".psrptentrance") }?.firstOrNull()
                val version = list()[id]?.first ?: 0
                var file: ByteArray? = null
                if (version > 0 && kept?.name != "$id-v$version.psrptentrance") {
                    val fetched = get(LooksWeb.LOOKS_URL + "?v=1&entrance=" + id, 512 * 1024)
                    if (fetched != null && Native.entranceCheck(fetched)) {
                        dir.listFiles { f -> f.name.startsWith("$id-v") }?.forEach { it.delete() }
                        File(dir, "$id-v$version.psrptentrance").writeBytes(fetched)
                        file = fetched
                    }
                }
                if (file == null && kept != null) file = kept.readBytes().takeIf { Native.entranceCheck(it) }
                file?.let { f -> main.post { deliver(f) } }
            } finally {
                synchronized(fetching) { fetching.remove(id) }
            }
        }
    }

    /** Where "Get it" goes: the entrance's Ko-fi item once the server names it, else the shop. */
    fun shop(id: String): String = listed?.get(id)?.second?.takeIf { it.isNotEmpty() }?.let { "https://ko-fi.com/s/$it" }
        ?: "https://ko-fi.com/crypto90/shop"
}
