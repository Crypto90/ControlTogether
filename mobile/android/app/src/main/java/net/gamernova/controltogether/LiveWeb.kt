// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.webkit.WebViewAssetLoader
import org.json.JSONObject
import java.io.ByteArrayInputStream
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread

/**
 * The live pages in web views (web/js/live/bridge.js says how they and the app talk):
 * live.html, the stream's picture over the game, while the player is live (on the stream's own
 * screen, LivePicture), one for the wide picture and one for the upright one (and livealertslayer.html, its alerts alone); livesettings.html,
 * the settings of the desktop's seven pages. All come from
 * the APK's assets at https://appassets.androidplatform.net, the same address as the display on the
 * game picture (hud.html), so that the stream's display is laid out as the one on screen. Requests
 * to Twitch go through here without a page's Origin, only to Twitch's own servers; secrets go to
 * the Android Keystore and never come back, except the Twitch login to the page that asks for it.
 */
object LiveFiles {
    private val types = mapOf(
        "html" to "text/html", "js" to "text/javascript", "css" to "text/css", "svg" to "image/svg+xml",
        "png" to "image/png", "jpg" to "image/jpeg", "jpeg" to "image/jpeg", "webp" to "image/webp",
        "woff2" to "font/woff2", "ttf" to "font/ttf", "otf" to "font/otf", "json" to "application/json",
        "flac" to "audio/flac", "mp3" to "audio/mpeg", "ogg" to "audio/ogg", "opus" to "audio/ogg", "wav" to "audio/wav",
    )

    fun mime(name: String): String = types[name.substringAfterLast('.', "").lowercase()] ?: "application/octet-stream"

    /** A name a page may ask for: [A-Za-z0-9._-], 1 to 80 characters, never "..". */
    fun safe(name: String): Boolean =
        name.isNotEmpty() && name.length <= 80 && !name.contains("..") && name.all { it.isLetterOrDigit() && it.code < 128 || it in "._-" }

    /** Where the player's own files are kept (picked for sounds, music, looks). */
    fun ownFolder(context: Context): File = File(context.filesDir, "live-own").apply { mkdirs() }

    /** A file of the APK's web/ folder, or null. */
    fun asset(context: Context, path: String): ByteArray? =
        runCatching { context.assets.open("web/$path").use { it.readBytes() } }.getOrNull()

    /** What bridge.js says the app serves besides the bundled web/ files; null for anything else. */
    fun serve(context: Context, path: String): WebResourceResponse? {
        fun answer(bytes: ByteArray?, name: String) = bytes?.let { WebResourceResponse(mime(name), null, ByteArrayInputStream(it)) }
        return when {
            path.startsWith("/look/") || path.startsWith("/scene/look/") -> LiveLooks.serve(context, path)
            path.startsWith("/own/") -> path.removePrefix("/own/").takeIf { safe(it) }?.let { name ->
                answer(runCatching { File(ownFolder(context), name).readBytes() }.getOrNull(), name)
            }
            path.startsWith("/fonts/") -> path.removePrefix("/fonts/").takeIf { safe(it) }?.let { answer(asset(context, "fonts/$it"), it) }
            path.startsWith("/twitch/") && path.endsWith(".svg") ->
                path.removePrefix("/twitch/").takeIf { safe(it) }?.let { answer(asset(context, "live/obs/twitch/$it"), it) }
            path == "/scene/logo.svg" -> answer(asset(context, "img/logo.svg"), "logo.svg")
            path.startsWith("/sounds/") -> path.removePrefix("/sounds/").takeIf { safe(it) }?.let { answer(asset(context, "live/sounds/$it"), it) }
            else -> null
        }
    }
}

/** One live page in its web view. */
@SuppressLint("SetJavaScriptEnabled")
class LivePage(
    private val context: Context,
    val stage: Boolean,
    /** A page of the app's Settings (ui/SettingsWeb.kt): its own title, Done and tabs give way to Settings'. */
    inSettings: Boolean = false,
    /** The page it opens at (#streaming, #alerts, …). */
    hash: String = "",
    /** The upright picture's page; `follows`: the second picture of a stream, drawn as the first one's page says. */
    val upright: Boolean = false,
    follows: Boolean = false,
    /** Not the whole of it, only its alerts, over the web pages in the stream (LiveWebPages.kt). */
    alerts: Boolean = false,
    /** The viewers' chat beside the game (livechat.html). */
    chat: Boolean = false,
) {
    /** A message the app itself handles (LiveStream), after the bridge's own ones. */
    var onMessage: ((JSONObject) -> Unit)? = null
    /** Its drawing process gave up: the page cannot go on. */
    var onGone: (() -> Unit)? = null
    var ready = false
        private set
    private val main = Handler(Looper.getMainLooper())
    private val waiting = ArrayList<String>()
    private val app = context.applicationContext
    private val loader = WebViewAssetLoader.Builder()
        .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(app))
        .build()
    @Volatile private var closed = false
    private val query = listOfNotNull("shape=upright".takeIf { upright }, "follow=1".takeIf { follows }, "in=settings".takeIf { inSettings })
        .joinToString("&").let { if (it.isEmpty()) "" else "?$it" }

    val view: WebView = WebView(context).apply {
        settings.javaScriptEnabled = true
        settings.domStorageEnabled = true
        settings.allowFileAccess = false
        settings.allowContentAccess = false
        settings.mediaPlaybackRequiresUserGesture = false
        // The stream is drawn as the desktop's, whatever this device's text size
        if (stage) settings.textZoom = 100
        setBackgroundColor(if (stage) Color.TRANSPARENT else Color.rgb(0x0C, 0x0A, 0x1D))
        isFocusable = !stage
        isFocusableInTouchMode = !stage
        webViewClient = object : WebViewClient() {
            override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? {
                val url = request.url
                if (url.host != "appassets.androidplatform.net") return null
                val path = url.path ?: return null
                return if (path.startsWith("/assets/")) loader.shouldInterceptRequest(url) else LiveFiles.serve(app, path)
            }
            // Only the app's own files; a link out goes nowhere here
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean =
                request.url.host != "appassets.androidplatform.net"
            override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                Log.w("ControlTogether", "live: the ${if (stage) "stream's" else "settings"} page's renderer is gone (crashed: ${detail.didCrash()})")
                ready = false
                main.post { onGone?.invoke() }
                return true
            }
        }
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                Log.i("ControlTogether", "live page: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
        }
        addJavascriptInterface(Bridge(), "CtNative")
        loadUrl("https://appassets.androidplatform.net/assets/web/${if (alerts) "livealertslayer.html" else if (stage) "live.html" else if (chat) "livechat.html" else "livesettings.html"}$query${if (hash.isNotEmpty()) "#$hash" else ""}")
    }

    init {
        LiveSettings.listen(this)
    }

    /** Gone: the web view lets go of everything. */
    fun close() {
        closed = true
        main.post {
            (view.parent as? android.view.ViewGroup)?.removeView(view)
            view.removeJavascriptInterface("CtNative")
            view.destroy()
        }
    }

    /** Runs `code` in the page once it is up (queued until then, unless `queue` is false). */
    fun js(code: String, queue: Boolean = true) {
        main.post {
            if (closed) return@post
            if (ready) view.evaluateJavascript(code, null) else if (queue) waiting.add(code)
        }
    }

    /** ctLive.<name>(args…), the arguments already in JavaScript. */
    fun call(name: String, vararg args: String, queue: Boolean = true) = js("ctLive.$name(${args.joinToString(",")})", queue)

    fun settings(all: JSONObject) = call("settings", all.toString())

    // ---- the page's messages

    private inner class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            main.post { if (!closed) message(m) }
        }
    }

    private fun message(m: JSONObject) {
        val type = m.optString("type")
        if (type.startsWith("look") && LiveLooks.handle(app, m) { code -> js(code) }) return
        when (type) {
            "ready" -> {
                ready = true
                settings(LiveSettings.all(app))
                waiting.forEach { view.evaluateJavascript(it, null) }
                waiting.clear()
                onMessage?.invoke(m)
            }
            "set" -> {
                val key = m.optString("key")
                if (key.isNotEmpty()) LiveSettings.set(app, key, m.opt("value"))
            }
            "secret" -> {
                val name = m.optString("name")
                val value = m.optString("value")
                thread(name = "ct-live-secret") { LiveSettings.saveSecret(app, name, value) }
            }
            "secret-get" -> if (m.optString("name") == "twitch") thread(name = "ct-live-secret") {
                val text = LiveSettings.secret(app, "twitch")
                val json = runCatching { JSONObject(text).toString() }.getOrNull() ?: "null"
                call("twitchToken", json)
            }
            "http" -> forward(m)
            "qr" -> {
                val id = m.optInt("id")
                val text = m.optString("text")
                thread(name = "ct-live-qr") { call("qr", id.toString(), JSONObject.quote(LiveNative.qr(text))) }
            }
            "open" -> open(m.optString("url"))
            "pick" -> LiveStream.pick(this, m.optInt("id"), m.optString("kind"))
            else -> onMessage?.invoke(m)
        }
    }

    /** One request to Twitch's servers for the page, without its Origin. */
    private fun forward(m: JSONObject) {
        val id = m.optInt("id")
        val address = m.optString("url")
        val url = runCatching { URL(address) }.getOrNull()
        if (url == null || url.protocol != "https" || (url.host != "id.twitch.tv" && url.host != "api.twitch.tv")) {
            call("http", id.toString(), "0", JSONObject.quote(""))
            return
        }
        val method = m.optString("method", "GET").uppercase()
        val headers = m.optJSONObject("headers")
        val body = m.optString("body")
        thread(name = "ct-live-http") {
            var status = 0
            var text = ""
            runCatching {
                val c = url.openConnection() as HttpURLConnection
                setMethod(c, method)
                c.connectTimeout = 20000
                c.readTimeout = 20000
                c.instanceFollowRedirects = false
                c.useCaches = false
                headers?.keys()?.forEach { k ->
                    val lower = k.lowercase()
                    if (lower != "origin" && lower != "referer" && lower != "cookie") c.setRequestProperty(k, headers.optString(k))
                }
                c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
                if (body.isNotEmpty() && method != "GET") {
                    c.doOutput = true
                    c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
                }
                status = c.responseCode
                val stream = if (status >= 400) c.errorStream else c.inputStream
                text = stream?.use { String(it.readBytes(), Charsets.UTF_8) } ?: ""
                c.disconnect()
            }
            call("http", id.toString(), status.toString(), JSONObject.quote(text))
        }
    }

    /** PATCH as Twitch wants it (Android's HttpURLConnection knows it; older ones by their field). */
    private fun setMethod(c: HttpURLConnection, method: String) {
        try {
            c.requestMethod = method
        } catch (e: java.net.ProtocolException) {
            runCatching {
                val field = HttpURLConnection::class.java.getDeclaredField("method")
                field.isAccessible = true
                field.set(c, method)
            }
        }
    }

    /** Twitch's pages (logging in at twitch.tv/activate, the dashboard), YouTube Studio, TikTok's LIVE page, TikNova and Ko-fi, in the browser. */
    private fun open(address: String) {
        val uri = runCatching { Uri.parse(address) }.getOrNull() ?: return
        val host = uri.host?.lowercase() ?: return
        if (uri.scheme != "https") return
        val allowed = host == "twitch.tv" || host.endsWith(".twitch.tv") || host == "ko-fi.com" || host.endsWith(".ko-fi.com") ||
            host == "studio.youtube.com" || address == LivePlaces.TIKTOK_PAGE || address == LivePlaces.TIKNOVA
        if (!allowed) return
        if (runCatching { context.startActivity(Intent(Intent.ACTION_VIEW, uri).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }.isFailure)
            net.gamernova.controltogether.ui.noApp(context, "This device has no browser to open it in: ${net.gamernova.controltogether.ui.shownAddress(address)}")
    }

    /** The system's picker chose a file (or none): it is copied into the app's own storage. */
    fun picked(id: Int, uri: Uri?) {
        if (uri == null) {
            call("picked", id.toString(), "null")
            return
        }
        thread(name = "ct-live-pick") {
            val shown = runCatching {
                app.contentResolver.query(uri, arrayOf(android.provider.OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
                    if (c.moveToFirst()) c.getString(0) else null
                }
            }.getOrNull() ?: uri.lastPathSegment?.substringAfterLast('/') ?: "file"
            // A name of our own: letters, digits, . _ -, and not one that is there already
            var base = shown.map { if (it.isLetterOrDigit() && it.code < 128 || it in "._-") it else '-' }.joinToString("")
                .trimStart('.').takeLast(60)
            if (base.isEmpty()) base = "file"
            val folder = LiveFiles.ownFolder(app)
            var name = base
            var n = 1
            while (File(folder, name).exists()) {
                n++
                name = "$n-$base"
            }
            val ok = runCatching {
                app.contentResolver.openInputStream(uri)?.use { input ->
                    File(folder, name).outputStream().use { input.copyTo(it) }
                } ?: error("no stream")
            }.isSuccess
            if (ok) call("picked", id.toString(), JSONObject().put("ref", "own:$name").put("name", shown).toString())
            else call("picked", id.toString(), "null")
        }
    }
}
