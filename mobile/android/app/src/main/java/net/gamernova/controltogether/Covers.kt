// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.json.JSONArray
import java.net.HttpURLConnection
import java.net.URL
import java.util.Locale

/**
 * A game's picture for a public room, as the desktop finds it (gui/src/coplayrooms.cpp, FindCover):
 * the square key art from Sony's public catalog, which needs no login, by the game's title id. The
 * store of this device's country first, then the American one (a game sold in one only has pictures
 * there). Asked once per title id while the app runs.
 */
object Covers {
    private val found = HashMap<String, String>()

    /** The picture's address on Sony's image server, or "" when the catalog has none. Blocks: call it off the main thread. */
    fun find(titleId: String): String {
        if (!Regex("^[A-Z]{4}[0-9]{5}$").matches(titleId)) return ""
        synchronized(found) { found[titleId]?.let { return it } }
        val own = Locale.getDefault().let { "${it.language}-${it.country}" }
        val markets = (if (Regex("^[a-z]{2}-[A-Z]{2}$").matches(own) && own != "en-US") listOf(own) else emptyList()) + "en-US"
        var answered = false
        var cover = ""
        for (market in markets) {
            val body = ask(titleId, market) ?: continue
            answered = true
            cover = coverIn(body)
            if (cover.isNotEmpty()) break
        }
        if (answered) synchronized(found) { found[titleId] = cover }
        return cover
    }

    private fun ask(titleId: String, market: String): String? = runCatching {
        val country = market.substringAfter('-')
        val c = URL("https://m.np.playstation.com/api/catalog/v2/titles/${titleId}_00/concepts?country=$country&language=$market&age=99")
            .openConnection() as HttpURLConnection
        c.connectTimeout = 8000
        c.readTimeout = 8000
        c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
        val text = if (c.responseCode == 200) c.inputStream.use { it.readBytes().take(512 * 1024).toByteArray() }.toString(Charsets.UTF_8) else null
        c.disconnect()
        text
    }.getOrNull()

    private fun coverIn(body: String): String = runCatching {
        val concepts = JSONArray(body)
        for (i in 0 until concepts.length()) {
            val images = concepts.getJSONObject(i).optJSONObject("media")?.optJSONArray("images") ?: continue
            for (k in 0 until images.length()) {
                val o = images.getJSONObject(k)
                val url = o.optString("url")
                if (o.optString("type") == "MASTER" && url.startsWith("https://image.api.playstation.com/")) return url
            }
        }
        ""
    }.getOrDefault("")
}
