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
    /** An emote chosen in the display's picker (ctHud.react): to send. */
    private val onEmote: (String, Int) -> Unit = { _, _ -> },
    /** The picker's or the controller wheel's pack chosen: to keep. */
    private val onEmotePack: (String) -> Unit = {},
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
        // The emotes' sounds come from the others, without a tap here
        settings.mediaPlaybackRequiresUserGesture = false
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

    /** A premium emote pack's file, checked (Emotes.wantPack): its pictures and sounds for the display. */
    fun emotePack(data: ByteArray) = js("ctHud.emotePack(${JSONObject.quote(b64(data))})")
    /** A premium entrance's file, checked (Entrances.want), for the display. */
    fun entrance(data: ByteArray) = js("ctHud.entrance(${JSONObject.quote(b64(data))})")

    /** A nameplate's pictures file, checked (Plates.wantArt): what decorates its ring on the display. */
    private fun plateArt(base64: String) = js("ctHud.plateArt && ctHud.plateArt(${JSONObject.quote(base64)})")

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
    override fun emote(json: String) {
        when {
            // The controller's wheel: the newest only (it comes with each press while it plays)
            json.contains("\"wheel\"") -> latest("ctHud.emoteWheel && ctHud.emoteWheel($json)")
            json.contains("\"chosen\"") -> runCatching { JSONObject(json).optString("chosen") }.getOrNull()
                ?.takeIf { it.isNotEmpty() }?.let { p -> main.post { onEmotePack(p) } }
            else -> js("ctHud.emote && ctHud.emote($json)")
        }
    }

    /** The companion beside this device (AppCompanion.kt): what it shows of the display, and its presses there. */
    fun companion(m: JSONObject) = js("ctHud.companion && ctHud.companion($m)")

    /** The stream menu's React: the picker on the display ({owned, packId, controller}). */
    fun react(json: String) = js("ctHud.react && ctHud.react($json)")

    // ---- from the app

    fun talking(slots: Set<Int>) = js("ctHud.talking(${JSONArray(slots.toList())})")
    fun chat(slot: Int, name: String, text: String) =
        js("ctHud.chat(${JSONObject().put("slot", slot).put("name", name).put("text", text)})")
    fun chatOpen(open: Boolean) = js("ctHud.chatOpen($open)")
    /**
     * Something of the app's is in front (its menu, chat, Friends, Settings): the display steps back, also
     * while it takes touches (the Just talk lobby, arranging, its options): laid over the app's own views,
     * it would cover the menu the remote is in. Back again, the remote goes into what it has open.
     */
    fun away(on: Boolean) {
        stepped = on
        // At once, in the frame the app's menu comes in (the page's own step back follows)
        main.post {
            view.visibility = if (on) android.view.View.INVISIBLE else android.view.View.VISIBLE
            if (!on) takeFocus()
        }
        js("ctHud.away($on)")
    }

    /** A TV's remote is all there is: no arranging (it drags with a finger). */
    fun tv(on: Boolean) = js("ctHud.tv && ctHud.tv($on)")

    /**
     * The remote's Back while the display takes touches and nothing of the app's is in front: what it has
     * open closes (the options' question, the options, arranging, a big tile in the lobby); [notDone] when
     * nothing was (then the app's own Back: the menu). False: not the display's (the app's Back at once).
     */
    fun back(notDone: () -> Unit): Boolean {
        if (!ready || !touching || stepped) return false
        view.evaluateJavascript("window.ctHud && ctHud.back && ctHud.back() ? 1 : 0") { r -> if (r?.trim() != "1") notDone() }
        return true
    }

    /** The remote into the display, where it takes touches (its options, arranging, the lobby) and is in front. */
    fun takeFocus() {
        if (!touching || stepped) return
        view.isFocusable = true
        view.requestFocus()
        js("ctHud.focus && ctHud.focus()")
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
    /** The others' controller presses (Settings › Sound & Wi-Fi): on, and how loud, 0..100. */
    fun pressSounds(on: Boolean, volume: Int) = js("ctHud.pressSounds && ctHud.pressSounds($on, $volume)")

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
                    "emote" -> onEmote(m.optString("pack"), m.optInt("index"))
                    "emotePack" -> onEmotePack(m.optString("pack"))
                    "emoteGet" -> if (m.optString("pack") in Emotes.EARNED) Emotes.bringFriends?.invoke()
                        else if (LiveLooks.openShop != null) main.post { LiveLooks.openShop?.invoke("", "emotes:" + m.optString("pack")) }
                        else runCatching {
                            view.context.startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW,
                                android.net.Uri.parse(Emotes.shop(m.optString("pack")))).addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK))
                        }
                    // The picker's More: the app's shop, on its emote packs (docs/shop.md)
                    "emoteShop" -> {
                        val pack = m.optString("pack")
                        main.post { LiveLooks.openShop?.invoke(if (pack.isEmpty()) "emotes" else "", if (pack.isEmpty()) "" else "emotes:$pack") }
                    }
                    // A premium pack's pictures and sounds: its file, checked here, handed to the display
                    "emotePackWanted" -> Emotes.wantPack(view.context, m.optString("pack")) { emotePack(it) }
                    // A nameplate in the session the page does not know yet: the looks server's list, its text to the page
                    "plates" -> Plates.wantList { text -> js("ctHud.plates(${JSONObject.quote(text)})") }
                    // What decorates a nameplate's ring: its file, checked here, handed to the display
                    "plateArtWanted" -> Plates.wanted(view.context, m) { plateArt(it) }
                    // While live: the others' controller presses as heard here, into the stream's mix
                    "pressPcm" -> runCatching {
                        val raw = android.util.Base64.decode(m.optString("pcm"), android.util.Base64.DEFAULT)
                        val pcm = ShortArray(raw.size / 2)
                        java.nio.ByteBuffer.wrap(raw).order(java.nio.ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(pcm)
                        if (pcm.size >= 2 && LiveNative.running())
                            LiveNative.pcm(LiveNative.PART_PRESSES, 0, pcm, pcm.size / 2, 2, m.optInt("rate", 48000))
                    }
                    "companion" -> AppCompanion.fromHud(m)
                    "companion-picture" -> AppCompanion.picture("emotes", m.optString("name"), m.optString("data"))
                    "companion-done" -> AppCompanion.done(m.optLong("press"), m.optString("error"))
                    "entranceWanted" -> Entrances.want(view.context, m.optString("entrance")) { entrance(it) }
                    "touch" -> {
                        touching = m.optBoolean("on")
                        view.isFocusable = touching
                        if (touching) takeFocus()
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

    /**
     * The remote's Back (a TV's has no Escape): what is open in the options closes (naming a preset, the
     * Defaults button's "Sure?"); [notDone] when nothing was (Settings' Back then). Without it Back left the page
     * while a preset was being named.
     */
    fun back(notDone: () -> Unit) {
        view.evaluateJavascript("window.ctHud && ctHud.back && ctHud.back() ? 1 : 0") { r -> if (r?.trim() != "1") notDone() }
    }

    fun destroy() {
        (view.parent as? android.view.ViewGroup)?.removeView(view)
        view.destroy()
    }
}
