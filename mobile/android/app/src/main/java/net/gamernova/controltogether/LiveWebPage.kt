// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.net.Uri
import android.net.http.SslError
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.View
import android.view.ViewGroup
import android.webkit.ClientCertRequest
import android.webkit.ConsoleMessage
import android.webkit.GeolocationPermissions
import android.webkit.HttpAuthHandler
import android.webkit.JsPromptResult
import android.webkit.JsResult
import android.webkit.PermissionRequest
import android.webkit.RenderProcessGoneDetail
import android.webkit.SslErrorHandler
import android.webkit.ValueCallback
import android.webkit.WebChromeClient
import android.webkit.WebResourceError
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.FrameLayout
import androidx.webkit.ProfileStore
import androidx.webkit.UserAgentMetadata
import androidx.webkit.WebMessageCompat
import androidx.webkit.WebSettingsCompat
import androidx.webkit.WebViewCompat
import androidx.webkit.WebViewFeature
import java.io.ByteArrayInputStream
import kotlin.concurrent.thread

/**
 * One browser source as it runs (docs/live-streaming.md): any web page at its own size in a web view, clear where the
 * page is, as the desktop's gui/src/qml/scenes/WebPage.qml and WebPageEngine.qml. It is on the pages' own screen that
 * nobody sees (LiveWebPages.kt), whose pixels are the page's; the pictures draw it from there (paint()). It never takes a
 * touch, has nobody to ask (no permissions, dialogs, windows, files or downloads), and reaches nothing of the app: the
 * one thing the app hears of it are the messages of web/js/live/pagesound.js, put into every frame before the page's
 * own scripts (its sound; the core takes them apart, ctlive.h). Its address can hold a secret: it is never logged.
 */
class LiveWebPage(val id: String, private val home: FrameLayout) {
    /** "loading", "ready" or "failed", and why, in words. */
    var state = "loading"
        private set
    var note = ""
        private set
    /** Why some of its sound cannot be had: "site" or "speech" (pagesound.js), "old": this device's web view is too old for it. */
    var deaf = if (hears) "" else "old"
        private set
    var title = ""
        private set
    /** How it goes or what it is called has changed. */
    var onChange: (() -> Unit)? = null
    /** A piece of its sound, as pagesound.js wrote it. */
    var onSound: ((String) -> Unit)? = null
    /** There is a new picture of it: paint() draws another one than before. */
    var onDrawn: (() -> Unit)? = null

    var width = 0
        private set
    var height = 0
        private set
    private var view: WebView? = null
    private var address = ""
    private var tries = 0
    private val main = Handler(Looper.getMainLooper())
    private val retry = Runnable { tries++; open() }
    /** This load failed (its page is Chromium's own about that, with the address in it: never drawn). */
    private var broken = false
    private var hidden = true
    private var copying = false
    /** What it drew last, for every place it shows at; null before Android 10. */
    private val film = if (Build.VERSION.SDK_INT >= 29) LivePageFilm(::draw) { onDrawn?.invoke() } else null
    private var shown = 0f
    private var told = 0L
    private val take = Runnable {
        waiting = false
        if (Build.VERSION.SDK_INT >= 29 && film != null) film.take() else {
            told = SystemClock.uptimeMillis()
            onDrawn?.invoke()
        }
    }
    private var waiting = false

    /** The page and its size; another address is opened at once, another size only lays it out anew. */
    fun show(address: String, width: Int, height: Int) {
        if (width != this.width || height != this.height) {
            this.width = width
            this.height = height
            view?.layoutParams = FrameLayout.LayoutParams(width, height)
            sized()
        }
        if (address == this.address) return
        this.address = address
        tries = 0
        if (hears) deaf = ""
        open()
    }

    private fun open() {
        main.removeCallbacks(retry)
        broken = false
        val v = view ?: make(home.context).also { view = it; home.addView(it, FrameLayout.LayoutParams(width, height)) }
        v.stopLoading()
        v.loadUrl(address)
    }

    /** Load again: from its server, not from what is kept of it. */
    fun again() {
        tries = 0
        if (hears) deaf = ""
        view?.settings?.cacheMode = WebSettings.LOAD_NO_CACHE
        open()
        onChange?.invoke()
    }

    fun close() {
        main.removeCallbacks(retry)
        onChange = null
        onSound = null
        onDrawn = null
        main.removeCallbacks(take)
        if (Build.VERSION.SDK_INT >= 29) film?.close()
        drop()
    }

    private fun drop() {
        view?.let {
            (it.parent as? ViewGroup)?.removeView(it)
            it.destroy()
        }
        view = null
        hidden = true
    }

    /** How large it is shown at most: 1, as large as it is. */
    fun shown(scale: Float) {
        shown = scale
        sized()
    }

    private fun sized() {
        if (Build.VERSION.SDK_INT >= 29 && shown > 0) film?.size(width, height, shown)
    }

    /** It is to be drawn anew. Before Android 10 no more than 30 times a second: with two places it would ask for more for ever (LivePageFilm.kt). */
    private fun drew() {
        if (waiting) return
        waiting = true
        main.postAtTime(take, if (film != null) 0 else told + 33)
    }

    /** The page as it is now, `w` x `h` of the canvas' pixels large. */
    fun paint(canvas: Canvas, w: Int, h: Int) {
        if (Build.VERSION.SDK_INT >= 29 && film != null) film.paint(canvas, w, h) else {
            canvas.clipRect(0, 0, w, h)
            canvas.scale(w / width.toFloat(), h / height.toFloat())
            draw(canvas)
        }
    }

    /** A small picture of it for the settings; `done` beside the main thread. */
    fun copy(w: Int, h: Int, done: (Bitmap) -> Unit) {
        if (Build.VERSION.SDK_INT >= 29 && film != null) return film.copy(w, h, done)
        // Before Android 10 drawn once more by the processor, without what only the graphics chip has (3D, videos)
        val b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        runCatching { paint(Canvas(b), w, h) }
        thread(name = "ct-live-page-small") { done(b) }
    }

    /** The web view's own picture, a pixel for each of the page's. */
    private fun draw(canvas: Canvas) {
        val v = view ?: return
        if (hidden || v.width != width || v.height != height) return
        copying = true
        v.draw(canvas)
        copying = false
    }

    private fun tell(state: String, note: String) {
        this.state = state
        this.note = note
        if (state == "ready") tries = 0
        if (state == "failed") {
            // The network was away, or its server not up yet
            main.removeCallbacks(retry)
            main.postDelayed(retry, (LiveSources.again(tries) * 1000).toLong())
        }
        onChange?.invoke()
    }

    private fun failed(why: String) {
        broken = true
        hidden = true
        drew()
        tell("failed", why)
    }

    @SuppressLint("SetJavaScriptEnabled")
    private fun make(context: Context): WebView {
        val v = object : WebView(context) {
            override fun onDraw(canvas: Canvas) {
                // On the pages' own screen nothing is drawn: it only says there that it has something new
                if (copying) super.onDraw(canvas) else drew()
            }
        }
        // A store of its own, not the app's, and with it a renderer of its own (first of all: it cannot change later)
        if (WebViewFeature.isFeatureSupported(WebViewFeature.MULTI_PROFILE)) {
            ProfileStore.getInstance().getOrCreateProfile("sources")
            WebViewCompat.setProfile(v, "sources")
        }
        v.settings.apply {
            javaScriptEnabled = true
            domStorageEnabled = true
            allowFileAccess = false
            allowContentAccess = false
            mediaPlaybackRequiresUserGesture = false
            setGeolocationEnabled(false)
            // Asked for a new window, it gets none (onCreateWindow)
            setSupportMultipleWindows(true)
            javaScriptCanOpenWindowsAutomatically = false
            setSupportZoom(false)
            textZoom = 100
            // As wide as its web view, whatever it says about phones
            useWideViewPort = false
            loadWithOverviewMode = false
            // All of it is drawn though its own screen shows only a corner
            offscreenPreRaster = true
            // Pages for a stream are made for a computer: the browser a phone's "Desktop site" says it is
            val version = Regex("Chrome/(\\d+)").find(userAgentString)?.groupValues?.get(1) ?: "130"
            userAgentString = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/$version.0.0.0 Safari/537.36"
        }
        if (WebViewFeature.isFeatureSupported(WebViewFeature.USER_AGENT_METADATA)) runCatching {
            val now = WebSettingsCompat.getUserAgentMetadata(v.settings)
            WebSettingsCompat.setUserAgentMetadata(v.settings, UserAgentMetadata.Builder(now).setMobile(false).setPlatform("Linux").setModel("").build())
        }
        v.setBackgroundColor(Color.TRANSPARENT)
        v.overScrollMode = View.OVER_SCROLL_NEVER
        v.isVerticalScrollBarEnabled = false
        v.isHorizontalScrollBarEnabled = false
        v.isFocusable = false
        v.isFocusableInTouchMode = false
        v.importantForAccessibility = View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS
        if (hears) {
            WebViewCompat.addWebMessageListener(v, "ctpage", setOf("*")) { _, message, _, inMain, _ -> if (inMain) heard(message) }
            WebViewCompat.addDocumentStartJavaScript(v, scripts(context) + "\nwindow.__ctPage && window.__ctPage($width, 1)", setOf("*"))
        }
        // Whatever that cannot have is silent, not played beside the game
        if (WebViewFeature.isFeatureSupported(WebViewFeature.MUTE_AUDIO)) WebViewCompat.setAudioMuted(v, true)
        v.setDownloadListener { _, _, _, _, _ -> if (view === v && state == "loading") failed("not a web page") }
        v.webViewClient = Client()
        v.webChromeClient = Nobody()
        return v
    }

    private fun heard(message: WebMessageCompat) {
        // Those of the frames inside come through the page itself; anything else it says is its own business
        val text = message.takeIf { it.type == WebMessageCompat.TYPE_STRING }?.data ?: return
        if (!text.startsWith("ctpage1|") || text.length > 100_000) return
        if (text.startsWith("ctpage1|d|")) {
            if (deaf.isNotEmpty()) return
            deaf = if (text.endsWith("|speech")) "speech" else "site"
            onChange?.invoke()
        } else onSound?.invoke(text)
    }

    /** How its loading goes, and where it may go: web pages, here. */
    private inner class Client : WebViewClient() {
        override fun onPageStarted(v: WebView, url: String?, icon: android.graphics.Bitmap?) {
            if (v !== view) return
            // Chromium says that it starts its own page about an error, too
            if (!broken) tell("loading", "")
        }

        override fun onPageCommitVisible(v: WebView, url: String?) {
            if (v !== view || broken) return
            hidden = false
            drew()
        }

        override fun onPageFinished(v: WebView, url: String?) {
            if (v !== view || broken) return
            v.settings.cacheMode = WebSettings.LOAD_DEFAULT
            hidden = false
            drew()
            tell("ready", "")
        }

        override fun onReceivedError(v: WebView, request: WebResourceRequest, error: WebResourceError) {
            if (v === view && request.isForMainFrame) failed(LiveSources.why(error.errorCode, error.description?.toString() ?: ""))
        }

        override fun onReceivedSslError(v: WebView, handler: SslErrorHandler, error: SslError) {
            handler.cancel()
            fun host(a: String?) = a?.let { Uri.parse(it).host }
            if (v === view && host(error.url).let { it == host(v.url) || it == host(address) }) failed(LiveSources.why(ERROR_FAILED_SSL_HANDSHAKE, ""))
        }

        override fun onRenderProcessGone(v: WebView, detail: RenderProcessGoneDetail): Boolean {
            if (v === view) {
                drop()
                failed("The page crashed")
            }
            return true
        }

        override fun shouldOverrideUrlLoading(v: WebView, request: WebResourceRequest): Boolean = !LiveSources.mayOpen(request.url.toString())

        /** The app's own pages have this address (LiveWeb.kt): not here. */
        override fun shouldInterceptRequest(v: WebView, request: WebResourceRequest): WebResourceResponse? =
            if (request.url.host.equals("appassets.androidplatform.net", true)) WebResourceResponse("text/plain", null, ByteArrayInputStream(ByteArray(0))) else null

        // No names and passwords, no certificates of this device's
        override fun onReceivedHttpAuthRequest(v: WebView, handler: HttpAuthHandler, host: String?, realm: String?) = handler.cancel()
        override fun onReceivedClientCertRequest(v: WebView, request: ClientCertRequest) = request.cancel()
    }

    /** A page in a stream has nobody to ask. */
    private inner class Nobody : WebChromeClient() {
        override fun onReceivedTitle(v: WebView, title: String?) {
            // While it has none its address stands there
            val named = title.orEmpty().takeIf { v === view && !broken && !v.url.orEmpty().endsWith(it) && !address.endsWith(it) } ?: return
            if (named == this@LiveWebPage.title) return
            this@LiveWebPage.title = named
            onChange?.invoke()
        }
        // Its own messages can hold anything: they are not logged
        override fun onConsoleMessage(m: ConsoleMessage) = true
        override fun onPermissionRequest(request: PermissionRequest) = request.deny()
        override fun onGeolocationPermissionsShowPrompt(origin: String?, callback: GeolocationPermissions.Callback) = callback.invoke(origin, false, false)
        override fun onCreateWindow(v: WebView?, isDialog: Boolean, isUserGesture: Boolean, result: android.os.Message?) = false
        override fun onShowFileChooser(v: WebView?, answer: ValueCallback<Array<Uri>>, params: FileChooserParams?): Boolean { answer.onReceiveValue(null); return true }
        override fun onShowCustomView(v: View?, callback: CustomViewCallback) = callback.onCustomViewHidden()
        override fun onJsAlert(v: WebView?, url: String?, message: String?, result: JsResult): Boolean { result.cancel(); return true }
        override fun onJsConfirm(v: WebView?, url: String?, message: String?, result: JsResult): Boolean { result.cancel(); return true }
        override fun onJsPrompt(v: WebView?, url: String?, message: String?, value: String?, result: JsPromptResult): Boolean { result.cancel(); return true }
        override fun onJsBeforeUnload(v: WebView?, url: String?, message: String?, result: JsResult): Boolean { result.confirm(); return true }
    }

    companion object {
        /** This device's web view can put a script in front of a page's own and take its messages (Chromium 85 on, 2020). */
        val hears: Boolean by lazy {
            WebViewFeature.isFeatureSupported(WebViewFeature.DOCUMENT_START_SCRIPT) && WebViewFeature.isFeatureSupported(WebViewFeature.WEB_MESSAGE_LISTENER)
        }

        private var kept = ""
        private fun scripts(context: Context): String {
            if (kept.isEmpty()) kept = listOf("pagephone", "pagesound").joinToString("\n") { name -> LiveFiles.asset(context, "js/live/$name.js")?.let { String(it, Charsets.UTF_8) } ?: "" }
            return kept
        }
    }
}
