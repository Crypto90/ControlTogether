// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.os.Handler
import android.os.Looper
import android.util.Base64
import android.view.MotionEvent
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.webkit.WebViewAssetLoader
import org.json.JSONArray
import org.json.JSONObject

/**
 * The display on the game picture: the page's own (web/hud.html: who plays, everybody's
 * controller in their skin or colour, what the console gets, webcams, notes, arrange mode) on a
 * clear web view laid over the picture. Touches go through it to the game and the touch controls,
 * except while it is arranged or its options are open.
 */
@SuppressLint("SetJavaScriptEnabled", "ViewConstructor")
class HudWeb(
    context: Context,
    private val onWant: (Boolean) -> Unit,
    private val onTouch: (Boolean) -> Unit,
    /** Its page is gone (its renderer crashed): the session goes on without overlays. */
    private val onGone: () -> Unit = {},
    /** A tap on the Just talk lobby's room: the session's menu, please. */
    private val onMenu: () -> Unit = {},
) : DisplayFeed {
    private val main = Handler(Looper.getMainLooper())
    private val loader = WebViewAssetLoader.Builder()
        .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(context))
        .build()
    private var ready = false
    private val waiting = ArrayList<String>()
    /** The display takes touches (arranging, its options); otherwise they go to what is under it. */
    @Volatile var touching = false
        private set
    /** Something of the app's is in front (its menu, Settings): touches go to that, even while the lobby shows. */
    @Volatile private var stepped = false

    val view: WebView = object : WebView(context) {
        override fun dispatchTouchEvent(event: MotionEvent): Boolean = if (touching && !stepped) super.dispatchTouchEvent(event) else false
    }.apply {
        settings.javaScriptEnabled = true
        settings.domStorageEnabled = true
        settings.allowFileAccess = false
        settings.allowContentAccess = false
        setBackgroundColor(Color.TRANSPARENT)
        isFocusable = false
        webViewClient = object : WebViewClient() {
            override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? =
                loader.shouldInterceptRequest(request.url)
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean = true
            // Its drawing process gave up (memory, a crash): only this page goes, never the app
            override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                android.util.Log.w("ControlTogether", "overlays: the web view's renderer is gone (crashed: ${detail.didCrash()})")
                main.post { onGone() }
                return true
            }
        }
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                android.util.Log.i("ControlTogether", "display: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
        }
        addJavascriptInterface(Bridge(), "CtNative")
        loadUrl("https://appassets.androidplatform.net/assets/web/hud.html")
    }

    /** Scripts sent to the page that it has not run yet: while it is behind, pictures and inputs wait their turn out. */
    private var behind = 0

    private fun run(code: String) {
        behind++
        view.evaluateJavascript(code) { behind-- }
    }

    private fun js(code: String) {
        main.post { if (ready) run(code) else waiting.add(code) }
    }

    /**
     * A webcam's picture or everybody's inputs: the next one replaces it, so it is left out while the page has not
     * caught up (8 pictures a second and dozens of inputs could put "the menu is open" seconds behind).
     */
    private fun latest(code: String) {
        main.post { if (ready && behind < 3) run(code) }
    }

    private fun b64(data: ByteArray) = Base64.encodeToString(data, Base64.NO_WRAP)

    // ---- from the session (its threads)

    override fun state(json: String) = js("ctHud.state(${JSONObject.quote(json)})")
    override fun inputs(json: String) {
        // Several dozen a second: only once the page is up, never queued
        latest("ctHud.inputs($json)")
    }
    override fun blob(hash: String, data: ByteArray, skin: Boolean) =
        js("ctHud.blob(${JSONObject.quote(hash)}, ${JSONObject.quote(b64(data))}, $skin)")
    override fun cam(slot: Int, jpeg: ByteArray) {
        latest("ctHud.cam($slot, ${JSONObject.quote(b64(jpeg))})")
    }

    // ---- from the app

    fun talking(slots: Set<Int>) = js("ctHud.talking(${JSONArray(slots.toList())})")
    fun chat(slot: Int, name: String, text: String) =
        js("ctHud.chat(${JSONObject().put("slot", slot).put("name", name).put("text", text)})")
    fun chatOpen(open: Boolean) = js("ctHud.chatOpen($open)")
    /** Something of the app's is in front (its menu, chat, Friends, Settings): the display steps back. */
    fun away(on: Boolean) {
        stepped = on
        // At once, in the frame the app's menu comes in (the page's own step back follows): not while it takes touches
        // (the Just talk lobby, arranging, its options), which stay where they are
        main.post { view.visibility = if (on && !touching) android.view.View.INVISIBLE else android.view.View.VISIBLE }
        js("ctHud.away($on)")
    }
    fun options() = js("ctHud.options()")
    /** The controller on the screen is shown: the display keeps inside the middle it leaves free (dp); null: the whole picture. */
    fun insets(edges: FloatArray?) {
        val e = edges ?: floatArrayOf(0f, 0f, 0f, 0f, 0f, 0f)
        js("ctHud.insets && ctHud.insets(${e[0]}, ${e[1]}, ${e[2]}, ${e[3]}, ${e.getOrElse(4) { 0f }}, ${e.getOrElse(5) { 0f }})")
    }
    /** What Settings › Overlays set meanwhile (OverlayOptionsWeb, the same storage). */
    fun reload() = js("ctHud.reload && ctHud.reload()")
    fun arrange() = js("ctHud.arrange()")
    fun clear() = js("ctHud.clear()")
    /** This player is live now (LiveStream): who asked to be left out of streams says NOT IN STREAM. */
    fun live(on: Boolean) = js("ctHud.live($on)")

    init {
        LiveStream.hudMade(this)
    }

    /** Just talk: the lobby (on) or the plain view; `note` says how the menu opens. */
    fun lobby(on: Boolean, note: String) = js("ctHud.lobby($on, ${JSONObject.quote(note)})")

    private inner class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            main.post {
                when (m.optString("type")) {
                    "ready" -> {
                        ready = true
                        waiting.forEach { view.evaluateJavascript(it, null) }
                        waiting.clear()
                    }
                    // Also while the stream's page wants them (LiveStream)
                    "want" -> onWant(LiveStream.hudWant(m.optBoolean("inputs")))
                    "menu" -> onMenu()
                    "touch" -> {
                        touching = m.optBoolean("on")
                        view.isFocusable = touching
                        if (touching) view.requestFocus()
                        onTouch(touching)
                    }
                }
            }
        }
    }
}

/**
 * Settings › Overlays (ui/SettingsWeb.kt): the display's options alone (web/hud.html?in=settings), as a page
 * of Settings, as the desktop's page has them. It keeps them where the display on the game picture reads
 * them (the page's storage); a session's display takes them at once (HudWeb.reload, the storage event).
 */
@SuppressLint("SetJavaScriptEnabled")
class OverlayOptionsWeb(context: Context) {
    private val loader = WebViewAssetLoader.Builder()
        .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(context))
        .build()

    val view: WebView = WebView(context).apply {
        settings.javaScriptEnabled = true
        settings.domStorageEnabled = true
        settings.allowFileAccess = false
        settings.allowContentAccess = false
        setBackgroundColor(0xFF0C0A1D.toInt())
        webViewClient = object : WebViewClient() {
            override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? =
                loader.shouldInterceptRequest(request.url)
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean = true
            override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                android.util.Log.w("ControlTogether", "overlays page: the web view's renderer is gone (crashed: ${detail.didCrash()})")
                return true
            }
        }
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                android.util.Log.i("ControlTogether", "overlays page: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
        }
        loadUrl("https://appassets.androidplatform.net/assets/web/hud.html?in=settings")
    }

    fun destroy() {
        (view.parent as? android.view.ViewGroup)?.removeView(view)
        view.destroy()
    }
}
