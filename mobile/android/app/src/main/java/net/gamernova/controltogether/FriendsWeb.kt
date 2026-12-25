// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.os.Handler
import android.os.Looper
import android.util.Base64
import android.view.ViewGroup
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.webkit.WebViewAssetLoader
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread

/**
 * Friends, chats, groups, plans and statuses: the page's friends panel (web/friends.html, from the
 * APK's assets) in one web view that lives as long as the app, so that counts and messages keep
 * coming. Its requests to the friends server go through here, without a page's Origin, as the
 * desktop app's do.
 */
@SuppressLint("SetJavaScriptEnabled")
class FriendsWeb(context: Context, private val events: Events) {
    interface Events {
        fun onJoin(invite: String, title: String)
        fun onCount(news: Int, online: Int)
        fun onEvent(kind: String, name: String, text: String, title: String)
        fun onClose()
        fun onReady()
        /** The page is gone (its renderer crashed): a new one is needed. */
        fun onGone() {}
        /** Open the gift: its code to redeem on the Controller skins page; answer with giftOpened(). */
        fun onGift(code: String, id: String, what: String) {}
        /** Where an opened gift is used (Controller skins). */
        fun onGiftUse(what: String) {}
        /** This installation's owner token for the looks server (its linked Ko-fi purchases, docs/kofi-link.md). */
        fun ownerToken(): String = ""
        /** This installation's key (its seed), which signs Bring your friends' vouch (Native.vouchSign). */
        fun installationSeed(): ByteArray? = null
        /** A backup's file with the system's window: answer with "open" once it is up, then "saved", "cancelled" or "failed"; "none" without an app for it. */
        fun onSaveFile(name: String, text: String, answer: (String) -> Unit) = answer("none")
        /** Restore: the system's window to choose the file; answer with it, or null (closed). False where there is no app for it. */
        fun onChooseFile(answer: (android.net.Uri?) -> Unit): Boolean = false
    }

    private val main = Handler(Looper.getMainLooper())
    private val appContext: Context = context.applicationContext

    /**
     * Whether the system's web view reads the page's JavaScript (Chrome 90 and newer): an older one
     * (an Android 7 to 10 device or a Fire TV stick that has not updated it) shows a blank page.
     */
    val webViewOk: Boolean = runCatching {
        val version = androidx.webkit.WebViewCompat.getCurrentWebViewPackage(context)?.versionName ?: return@runCatching true
        (version.substringBefore('.').toIntOrNull() ?: 0) >= 90
    }.getOrDefault(true)
    val webViewName: String = runCatching {
        androidx.webkit.WebViewCompat.getCurrentWebViewPackage(context)?.let { "${it.packageName} ${it.versionName}" }
    }.getOrNull() ?: ""
    private val loader = WebViewAssetLoader.Builder()
        .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(context))
        .build()
    var ready = false
        private set

    val view: WebView = WebView(context).apply {
        settings.javaScriptEnabled = true
        settings.domStorageEnabled = true
        settings.allowFileAccess = false
        settings.allowContentAccess = false
        setBackgroundColor(0xFF0C0A1D.toInt())
        webViewClient = object : WebViewClient() {
            override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? =
                loader.shouldInterceptRequest(request.url)
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
                // A link in a chat opens outside, never in here
                runCatching { context.startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW, request.url)) }
                return true
            }
            // Its drawing process gave up (memory, a crash): only this page goes, never the app
            override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                android.util.Log.w("ControlTogether", "friends: the web view's renderer is gone (crashed: ${detail.didCrash()})")
                main.post { events.onGone() }
                return true
            }
        }
        // What the page says on its console (an error above all) goes into the app's log
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                android.util.Log.i("ControlTogether", "friends page: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
            // The page's file field (Restore from a backup): the web view has no window of its own for it. Each call
            // is answered once, also with nothing, or the field never opens again
            override fun onShowFileChooser(v: WebView, answer: android.webkit.ValueCallback<Array<android.net.Uri>>, params: FileChooserParams): Boolean {
                val there = events.onChooseFile { uri -> answer.onReceiveValue(uri?.let { arrayOf(it) }) }
                if (!there) {
                    answer.onReceiveValue(null)
                    js("ctFriends.noFiles()")
                }
                return true
            }
        }
        addJavascriptInterface(Bridge(), "CtNative")
        loadUrl("https://appassets.androidplatform.net/assets/web/friends.html")
    }

    // While the app is in the background, Android's periodic look goes through this page (FriendsNotify)
    init { FriendsNotify.attach(this) }

    /** Detached from where it was shown, to be shown somewhere else. */
    fun detached(): WebView = view.also { (it.parent as? ViewGroup)?.removeView(it) }

    fun show(chat: String = "") = js("ctFriends.show(${JSONObject.quote(chat)})")

    /** What redeeming a gift's code said (LooksWeb.redeem): its card shows it, and its giver hears it was opened. */
    fun giftOpened(id: String, ok: Boolean, note: String) =
        js("ctFriends.giftOpened(${JSONObject.quote(id)}, $ok, ${JSONObject.quote(note)})")

    /** Settings › Friends & chats: the panel's settings alone, as a page of Settings (ui/SettingsWeb.kt); false: as before. */
    fun settings(on: Boolean) = js("ctFriends.settings($on)")

    /**
     * Back (a remote's, a controller's B), as Escape in the panel: a question, a menu or a picker closes first,
     * then the panel (it says so: Events.onClose). False while the page is not up: then the app closes it.
     */
    fun back(): Boolean {
        if (!ready) return false
        view.evaluateJavascript("window.ctFriends && ctFriends.back && ctFriends.back() ? 1 : 0") { done ->
            if (done?.trim() != "1") events.onClose()
        }
        return true
    }
    fun showLink(link: String) = js("ctFriends.showLink(${JSONObject.quote(link)})")

    fun setProfile(name: String, avatar: ByteArray?) {
        val b64 = avatar?.let { Base64.encodeToString(it, Base64.NO_WRAP) } ?: ""
        js("ctFriends.setProfile(${JSONObject.quote(name)}, ${JSONObject.quote(b64)})")
    }

    /** One's controller as friends see it next to the name (Keep.ownPad), or none. */
    fun setPad(pad: PadLook?) = js("ctFriends.setPad(${pad?.json()?.toString() ?: "null"})")

    /** One's nameplate as friends see it round the picture and in the name ("" for none). */
    fun setPlate(id: String) = js("ctFriends.setPlate(${JSONObject.quote(id)})")

    /** Bring your friends: some time in a session with these players (their names). */
    fun played(names: List<String>, ms: Long) = js("ctFriends.played(${org.json.JSONArray(names)}, $ms)")

    /** In a friend's session (the game's name, or empty), or in none (null). */
    fun setPlaying(game: String?) = js("ctFriends.setPlaying(${if (game == null) "null" else JSONObject.quote(game)})")

    /** What we do, as the status says it ("Playing Astro Bot on PS5"), "" for nothing. */
    fun setActivity(text: String) = js("ctFriends.setActivity(${JSONObject.quote(text)})")

    /** Hosting: the session's card as friends see it (HostShare.friendsCard), or null when it ends. */
    fun setHosting(card: JSONObject?) = js("ctFriends.setHosting(${card?.toString() ?: "null"})")

    /** A look at the inboxes now (FriendsNotify, in the background): what came comes as events, then {type: 'checked'}. */
    fun check() = js("ctFriends.check()")

    /** What the app says before the page is up waits for it (opening Friends at the start, the profile). */
    private val waiting = ArrayList<String>()

    private fun js(code: String) {
        main.post { if (ready) view.evaluateJavascript(code, null) else waiting.add(code) }
    }

    private inner class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            when (m.optString("type")) {
                "fetch" -> forward(m.optInt("id"), m.optString("url"), m.optString("body"),
                    m.optString("method") == "GET", m.optBoolean("binary"))
                else -> main.post { handle(m) }
            }
        }
    }

    private fun handle(m: JSONObject) {
        when (m.optString("type")) {
            "ready" -> {
                ready = true
                android.util.Log.i("ControlTogether", "friends: ready, secure context ${m.optBoolean("secure")}")
                waiting.forEach { view.evaluateJavascript(it, null) }
                waiting.clear()
                if (!m.optBoolean("secure")) android.util.Log.w("ControlTogether", "friends: no WebCrypto in the web view")
                events.onReady()
            }
            "join" -> events.onJoin(m.optString("invite").ifEmpty { m.optString("web") }, m.optString("title"))
            "count" -> {
                if (m.has("on")) FriendsNotify.friendsOn(appContext, m.optBoolean("on"))
                events.onCount(m.optInt("news"), m.optInt("online"))
            }
            // Not in front: Android's notification instead of the notice on the screen
            "event" -> if (!FriendsNotify.fromPage(appContext, m))
                events.onEvent(m.optString("kind"), m.optString("name"), m.optString("text"), m.optString("title"))
            "checked" -> FriendsNotify.liveChecked()
            "gift" -> events.onGift(m.optString("code"), m.optString("id"), m.optString("what"))
            // A link outside (Ko-fi, to buy a gift): https only; a TV without a browser says so
            "open" -> m.optString("url").takeIf { it.startsWith("https://") }?.let { url ->
                if (runCatching { appContext.startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW, android.net.Uri.parse(url))
                        .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)) }.isFailure)
                    net.gamernova.controltogether.ui.noApp(appContext, "This device has no browser to open it in: ${net.gamernova.controltogether.ui.shownAddress(url)}")
            }
            "giftuse" -> events.onGiftUse(m.optString("what"))
            // What decorates a nameplate's ring (a friend's, a gift's, the shop's): its file, checked here (Plates)
            "plateArtWanted" -> Plates.wanted(appContext, m) { js("ctFriends.plateArt && ctFriends.plateArt(${JSONObject.quote(it)})") }
            "identity" -> view.evaluateJavascript("ctIdentityDone(${m.optInt("id")}, ${JSONObject.quote(events.ownerToken())})", null)
            // Bring your friends: only an invite code is signed (ct_vouch_sign checks it)
            "vouch" -> {
                val signed = events.installationSeed()?.let { Native.vouchSign(it, m.optString("r")) }
                view.evaluateJavascript("ctVouchDone(${m.optInt("id")}, ${JSONObject.quote(signed?.getOrNull(0) ?: "")}, " +
                    "${JSONObject.quote(signed?.getOrNull(1) ?: "")})", null)
            }
            // A backup of the friends: "Backup saved" only once the file is written
            "save-file" -> {
                val id = m.optInt("id")
                events.onSaveFile(m.optString("name"), m.optString("text")) { state -> js("ctFileSaved($id, ${JSONObject.quote(state)})") }
            }
            "close" -> events.onClose()
        }
    }

    /**
     * One request to the friends server (or the looks server, for gifts): a form, as the page's client
     * writes it, or a GET; binary: the bytes as base64 too (a look's preview, a skin's file).
     */
    private fun forward(id: Int, url: String, body: String, get: Boolean = false, binary: Boolean = false) {
        thread(name = "ct-friends") {
            var status = 0
            var text = ""
            var base64 = ""
            if (url.startsWith("https://")) runCatching {
                val c = URL(url).openConnection() as HttpURLConnection
                c.requestMethod = if (get) "GET" else "POST"
                c.connectTimeout = 10000
                c.readTimeout = 15000
                c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
                if (!get) {
                    c.doOutput = true
                    c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
                    c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
                }
                status = c.responseCode
                val stream = if (status >= 400) c.errorStream else c.inputStream
                val data = stream?.use { it.readBytes() } ?: ByteArray(0)
                if (binary && status in 200..299 && data.size <= 2 * 1024 * 1024)
                    base64 = Base64.encodeToString(data, Base64.NO_WRAP)
                else
                    text = String(data.take(512 * 1024).toByteArray(), Charsets.UTF_8)
                c.disconnect()
            }
            main.post { view.evaluateJavascript("ctFetchDone($id, $status, ${JSONObject.quote(text)}, ${JSONObject.quote(base64)})", null) }
        }
    }
}
