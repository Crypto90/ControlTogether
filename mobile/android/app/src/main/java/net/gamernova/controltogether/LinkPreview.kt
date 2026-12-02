// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.os.SystemClock
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.net.HttpURLConnection
import java.net.URL

/**
 * A preview of a link one writes in the chat, as the desktop's (gui/src/coplaylinkpreview.cpp):
 * made by the writer's app only, once (the others never open a site they did not choose). The
 * page (or YouTube's oEmbed answer) is fetched here without cookies, at most 512 KB within five
 * seconds for everything; the core reads it; its picture (at most 4 MB) goes along as a JPEG of
 * at most 400 x 225 and 48 KB.
 */
object LinkPreview {
    class Made(val url: String, val site: String, val title: String, val description: String, val jpeg: ByteArray?)

    private class Got(val type: String, val body: ByteArray)

    /** Blocking (a thread of one's own), at most about five seconds. Null: no preview. */
    fun make(text: String): Made? {
        val link = RoomNative.text(RoomNative.chatFirstLink(RoomNative.utf8(text)))
        if (link.isEmpty()) return null
        val fetch = RoomNative.linkPreviewFetch(RoomNative.utf8(link)) ?: return null
        val deadline = SystemClock.uptimeMillis() + 5000
        val page = get(fetch, 512 * 1024, deadline) ?: return null
        val json = RoomNative.linkPreviewRead(RoomNative.utf8(link), page.type, page.body) ?: return null
        val o = runCatching { JSONObject(RoomNative.text(json)) }.getOrNull() ?: return null
        val image = o.optString("image")
        // Out of time: what was found so far, without a picture
        val jpeg = if (image.isNotEmpty() && SystemClock.uptimeMillis() < deadline)
            get(image, 4 * 1024 * 1024, deadline)?.let { thumbnail(it.body) } else null
        return Made(o.optString("url"), o.optString("site"), o.optString("title"), o.optString("description"), jpeg)
    }

    /** At most `limit` bytes of an http(s) address, following up to five redirects, until the deadline. */
    private fun get(address: String, limit: Int, deadline: Long): Got? {
        var url = address
        repeat(6) {
            val left = (deadline - SystemClock.uptimeMillis()).toInt()
            if (left <= 0) return null
            val u = runCatching { URL(url) }.getOrNull() ?: return null
            if (u.protocol != "http" && u.protocol != "https") return null
            val c = runCatching { u.openConnection() as HttpURLConnection }.getOrNull() ?: return null
            try {
                c.instanceFollowRedirects = false
                c.connectTimeout = left
                c.readTimeout = left
                c.useCaches = false
                c.setRequestProperty("User-Agent", "Mozilla/5.0 (compatible; ControlTogether link preview)")
                c.setRequestProperty("Accept-Language", "en, *;q=0.5")
                val status = c.responseCode
                if (status in 300..399) {
                    val next = c.getHeaderField("Location") ?: return null
                    url = URL(u, next).toString()
                    return@repeat
                }
                if (status !in 200..299) return null
                val type = c.contentType?.lowercase() ?: ""
                val out = ByteArrayOutputStream()
                c.inputStream.use { input ->
                    val buf = ByteArray(16 * 1024)
                    while (out.size() < limit && SystemClock.uptimeMillis() < deadline) {
                        val n = input.read(buf, 0, minOf(buf.size, limit - out.size()))
                        if (n < 0) break
                        out.write(buf, 0, n)
                    }
                }
                return Got(type, out.toByteArray())
            } catch (_: Exception) {
                return null
            } finally {
                c.disconnect()
            }
        }
        return null
    }

    /** The picture as the room gets it: within 400 x 225, a JPEG of at most 48 KB. */
    private fun thumbnail(bytes: ByteArray): ByteArray? = runCatching {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeByteArray(bytes, 0, bytes.size, bounds)
        var sample = 1
        while (bounds.outWidth / (sample * 2) >= 400 && bounds.outHeight / (sample * 2) >= 225) sample *= 2
        var image: Bitmap = BitmapFactory.decodeByteArray(bytes, 0, bytes.size, BitmapFactory.Options().apply { inSampleSize = sample })
            ?: return null
        val scale = minOf(400f / image.width, 225f / image.height, 1f)
        if (scale < 1f)
            image = Bitmap.createScaledBitmap(image, (image.width * scale).toInt().coerceAtLeast(1), (image.height * scale).toInt().coerceAtLeast(1), true)
        for (attempt in 0 until 4) {
            for (quality in 80 downTo 40 step 10) {
                val out = ByteArrayOutputStream()
                image.compress(Bitmap.CompressFormat.JPEG, quality, out)
                if (out.size() <= 48 * 1024) return out.toByteArray()
            }
            image = Bitmap.createScaledBitmap(image, (image.width * 3 / 4).coerceAtLeast(1), (image.height * 3 / 4).coerceAtLeast(1), true)
        }
        null
    }.getOrNull()
}
