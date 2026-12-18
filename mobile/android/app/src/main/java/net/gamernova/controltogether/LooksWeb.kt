// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.net.Uri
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
import java.net.URLEncoder
import kotlin.concurrent.thread

/**
 * Controller skins (web/looks.html): the page's page of that name with the project's skins and
 * codes from Ko-fi, as the desktop app's. What needs keys and files is done here: supporter keys
 * and skin files are checked natively, this installation's key and owner token are kept here,
 * requests go to the looks server without a page's Origin, and one's look is kept for the next
 * session (Keep).
 */
@SuppressLint("SetJavaScriptEnabled")
class LooksWeb(
    private val context: Context,
    private val keep: Keep,
    private val onClose: () -> Unit,
    /** A page of the app's Settings (ui/SettingsWeb.kt): its own title and Done give way to Settings'. */
    inSettings: Boolean = false,
    /** Which of the page's parts: "skins" (Controller skins) or "style" (Your style: nameplate, entrance, emotes). */
    part: String = "skins",
) {
    companion object {
        const val LOOKS_URL = "https://gamernova.net/api/psrpt_looks.php"
        /** One's look was chosen anew (setLook): the app tells friends (FriendsWeb.setPad); on the main thread. */
        @Volatile var onLookChanged: (() -> Unit)? = null
        /** Your style's emote pack or wheel changed: a session running takes it at once (MainActivity); on the main thread. */
        @Volatile var onEmotePack: ((String) -> Unit)? = null
    }

    private val main = Handler(Looper.getMainLooper())
    private val loader = WebViewAssetLoader.Builder()
        .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(context))
        .build()
    private var ready = false
    /** A group to show once the page is up (the tests' way to the skins' list). */
    var showAtReady: String? = null
    /** A code to redeem once the page is up (a friend's gift). */
    private var redeemAtReady: String? = null
    /** What redeeming a code with redeem() said: whether it worked, and the page's words. */
    var onRedeemed: ((ok: Boolean, note: String) -> Unit)? = null

    /** Redeems a code as one typed under Bought on Ko-fi (a friend's gift), now or once the page is up. */
    fun redeem(code: String) = main.post {
        if (ready) view.evaluateJavascript("ctLooks.redeem(${JSONObject.quote(code)})", null) else redeemAtReady = code
    }

    /** The shop for oneself (web/js/shopview.js), at once or as soon as the page is there. */
    private var shopAtReady: Pair<String, String>? = null
    fun shop(only: String, what: String) = main.post {
        if (ready) view.evaluateJavascript("ctLooks.shop(${JSONObject.quote(only)}, ${JSONObject.quote(what)})", null)
        else shopAtReady = only to what
    }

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
            // Its drawing process gave up (memory, a crash): only this page goes, never the app
            override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                android.util.Log.w("ControlTogether", "skins page: the web view's renderer is gone (crashed: ${detail.didCrash()})")
                main.post { onClose() }
                return true
            }
        }
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                android.util.Log.i("ControlTogether", "skins page: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
        }
        addJavascriptInterface(Bridge(), "CtNative")
        loadUrl("https://appassets.androidplatform.net/assets/web/looks.html?part=$part${if (inSettings) "&in=settings" else ""}")
    }

    fun detached(): WebView = view.also { (it.parent as? ViewGroup)?.removeView(it) }

    /**
     * The remote's Back (a TV's has no Escape): a window of the page that is open (a question, a code to
     * type) closes; [notDone] when none was (the app's Back then). Without it Back closed the whole page.
     */
    fun back(notDone: () -> Unit) {
        if (!ready) { notDone(); return }
        view.evaluateJavascript("window.ctLooks && ctLooks.back && ctLooks.back() ? 1 : 0") { r -> if (r?.trim() != "1") notDone() }
    }

    /** What the controller in hand does, for the stage. */
    fun pad(p: PadState, kind: Int) {
        if (!ready) return
        val state = JSONObject().put("buttons", p.buttons).put("l2", p.l2).put("r2", p.r2)
            .put("lx", p.lx).put("ly", p.ly).put("rx", p.rx).put("ry", p.ry)
        view.evaluateJavascript("ctLooks.pad($state); ctLooks.held($kind)", null)
    }

    fun destroy() {
        detached()
        view.destroy()
    }

    private fun answer(id: Int, result: JSONObject?) {
        main.post { view.evaluateJavascript("ctLooksDone($id, ${result ?: "null"})", null) }
    }

    private inner class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            when (m.optString("type")) {
                "ready" -> main.post {
                    ready = true
                    showAtReady?.let { view.evaluateJavascript("ctLooks.show(${JSONObject.quote(it)})", null) }
                    redeemAtReady?.let { view.evaluateJavascript("ctLooks.redeem(${JSONObject.quote(it)})", null) }
                    redeemAtReady = null
                    shopAtReady?.let { view.evaluateJavascript("ctLooks.shop(${JSONObject.quote(it.first)}, ${JSONObject.quote(it.second)})", null) }
                    shopAtReady = null
                }
                "close" -> main.post { onClose() }
                // What decorates a nameplate's ring (one's own, the shop's): its file, checked here (Plates)
                "plateArtWanted" -> main.post {
                    Plates.wanted(context, m) { b64 ->
                        runCatching { view.evaluateJavascript("ctLooks.plateArt && ctLooks.plateArt(${JSONObject.quote(b64)})", null) }
                    }
                }
                "call" -> {
                    val id = m.optInt("id")
                    val args = m.optJSONObject("args") ?: JSONObject()
                    thread(name = "ct-looks") { answer(id, runCatching { call(m.optString("name"), args) }.getOrNull()) }
                }
            }
        }
    }

    private fun call(name: String, a: JSONObject): JSONObject? = when (name) {
        "identity" -> JSONObject().put("owner", keep.ownerToken)
            .put("inst", keep.installationSeed?.let { Native.installationPublic(it) } ?: "")
        "fetch" -> fetch(a.optString("url"), a.optString("body"), a.optBoolean("binary"))
        // Your name and picture, for the shop's nameplates, whole sets and entrances (as LiveLooks' look-me)
        "me" -> JSONObject()
            .put("name", context.getSharedPreferences("controltogether", Context.MODE_PRIVATE).getString("name", null)?.takeIf { it.isNotBlank() } ?: "")
            .put("avatar", runCatching { keep.avatar() }.getOrNull()?.let { "data:image/jpeg;base64," + Base64.encodeToString(it, Base64.NO_WRAP) } ?: "")
        "skinFile" -> skinFile(a.optString("id"), a.optInt("version"))
        "checkSupporter" -> JSONObject(Native.supporterCheck(a.optString("key")))
        "setLook" -> {
            val skin = a.optString("skin")
            keep.lookKind = if (skin.isNotEmpty()) Native.LOOK_SKIN else a.optInt("kind")
            keep.lookColour = a.optString("colour")
            keep.lookColourDs4 = a.optString("colourDs4")
            keep.lookColourXb = a.optString("colourXb")
            keep.lookSkin = skin
            keep.lookSkinVersion = a.optInt("version")
            keep.shape = a.optString("shape")
            val key = a.optString("supporterKey")
            val newKey = key != keep.supporterKey
            keep.supporterKey = key
            // A new key: its supporter's proof now, for the heart in the next session
            if (newKey) LiveLooks.refreshSupporterProof(context)
            // Friends see the controller next to the name
            main.post { onLookChanged?.invoke() }
            JSONObject().put("ok", true)
        }
        "setPlate" -> {
            keep.plate = a.optString("id").filter { it in 'a'..'z' || it == '-' }.take(32)
            // Friends see it round the picture and in the name
            main.post { onLookChanged?.invoke() }
            JSONObject().put("ok", true)
        }
        "emoteSettings" -> {
            // Your style's Emotes: the packs one may send (by the proofs kept here), the one the keys and the wheel send
            // from, and the wheel on or off
            val look = keep.ownLook()
            JSONObject().put("packs", org.json.JSONArray(Emotes.packs(look.proofs, look.seed))).put("pack", keep.emotePack)
                .put("wheel", keep.emoteWheel)
        }
        "emotePackFile" -> {
            // A premium emote pack's pictures, motion and sounds: its file, fetched, checked and kept (Emotes), as the display's
            val got = java.util.concurrent.LinkedBlockingQueue<ByteArray>()
            Emotes.wantPack(context, a.optString("id")) { got.offer(it) }
            val data = got.poll(20, java.util.concurrent.TimeUnit.SECONDS)
            if (data != null) JSONObject().put("ok", true).put("data", Base64.encodeToString(data, Base64.NO_WRAP))
            else JSONObject().put("ok", false)
        }
        "setEmotePack" -> {
            // From now on, in a session too (as the stream menu's picker); the session keeps only one it may send
            keep.emotePack = a.optString("id").filter { it in 'a'..'z' || it in '0'..'9' || it == '-' }.take(32).ifEmpty { "free" }
            main.post { onEmotePack?.invoke(keep.emotePack) }
            JSONObject().put("ok", true)
        }
        "setEmoteWheel" -> {
            keep.emoteWheel = a.optBoolean("on", true)
            main.post { onEmotePack?.invoke(keep.emotePack) }
            JSONObject().put("ok", true)
        }
        "openSettings" -> {
            // A link to another page of Settings (Controller skins' "Your style", and back)
            val page = a.optString("page").filter { it in 'a'..'z' }.take(24)
            main.post { net.gamernova.controltogether.ui.SettingsNav.go(page) }
            JSONObject().put("ok", true)
        }
        "setEntrance" -> {
            // From the next session on; "" for Pop in (Keep.ownEntrance() checks that it is one's own)
            keep.entrance = a.optString("id").filter { it in 'a'..'z' || it in '0'..'9' || it == '-' }.take(32)
            JSONObject().put("ok", true)
        }
        "entranceFile" -> {
            // A premium entrance's drawings and sound for the stage: its file, fetched, checked and kept (Entrances)
            val got = java.util.concurrent.LinkedBlockingQueue<ByteArray>()
            Entrances.want(context, a.optString("id")) { got.offer(it) }
            val data = got.poll(20, java.util.concurrent.TimeUnit.SECONDS)
            if (data != null) JSONObject().put("ok", true).put("data", Base64.encodeToString(data, Base64.NO_WRAP))
            else JSONObject().put("ok", false)
        }
        "setProofs" -> {
            val list = a.optJSONArray("proofs")
            val lines = (0 until (list?.length() ?: 0)).map { list!!.optString(it) }
                .filter { it.startsWith("psrpt-o1.") && it.length <= 400 && it.all { c -> c.code in 33..126 } }
            // Merged, not replaced: an answer the page got without the supporter key brings no supporter's
            // proof, and the one kept stays while it is valid (Native.proofsMerge)
            if (lines.isNotEmpty()) keep.proofs = Native.proofsMerge(keep.proofs, lines.joinToString("\n")) ?: keep.proofs
            JSONObject().put("ok", true)
        }
        "redeemed" -> {
            val ok = a.optBoolean("ok")
            val note = a.optString("note")
            main.post { onRedeemed?.invoke(ok, note) }
            JSONObject().put("ok", true)
        }
        "open" -> {
            val url = a.optString("url")
            if (url.startsWith("https://")) main.post {
                // No browser here (a TV): the page's own words stay, the app says why nothing opened
                if (runCatching { context.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }.isFailure)
                    net.gamernova.controltogether.ui.noApp(context, "This device has no browser to open it in: ${net.gamernova.controltogether.ui.shownAddress(url)}")
            }
            JSONObject().put("ok", true)
        }
        else -> null
    }

    /** To the looks server only: POST with a body, GET without. */
    private fun fetch(url: String, body: String, binary: Boolean = false): JSONObject {
        if (!url.startsWith(LOOKS_URL)) return JSONObject().put("status", 0).put("text", "")
        val (status, data) = request(url, body)
        // binary: a look's preview for the shop (web/js/shopview.js), as base64
        if (binary) return JSONObject().put("status", status)
            .put("base64", android.util.Base64.encodeToString(data.take(2 * 1024 * 1024).toByteArray(), android.util.Base64.NO_WRAP))
        return JSONObject().put("status", status).put("text", String(data.take(1024 * 1024).toByteArray(), Charsets.UTF_8))
    }

    private fun request(url: String, body: String): Pair<Int, ByteArray> = runCatching {
        val c = URL(url).openConnection() as HttpURLConnection
        c.connectTimeout = 10000
        c.readTimeout = 20000
        c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
        if (body.isNotEmpty()) {
            c.requestMethod = "POST"
            c.doOutput = true
            c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
            c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
        }
        val status = c.responseCode
        val stream = if (status >= 400) c.errorStream else c.inputStream
        val data = stream?.use { it.readBytes() } ?: ByteArray(0)
        c.disconnect()
        status to data
    }.getOrDefault(0 to ByteArray(0))

    /** A skin's file: kept by its version, fetched when new, and only when it is the project's. */
    private fun skinFile(id: String, version: Int): JSONObject {
        if (id.isEmpty() || !id.all { it.isLetterOrDigit() || it == '-' }) return JSONObject().put("ok", false)
        val file = keep.skinFile(id, version)
        var data = file.takeIf { it.exists() }?.readBytes()
        if (data == null || !Native.skinCheck(data)) {
            val (status, got) = request("$LOOKS_URL?v=1&skin=${URLEncoder.encode(id, "UTF-8")}", "")
            if (status != 200 || !Native.skinCheck(got)) return JSONObject().put("ok", false)
            data = got
            file.parentFile?.listFiles { f -> f.name.startsWith("$id-v") }?.forEach { it.delete() }
            file.writeBytes(got)
        }
        return JSONObject().put("ok", true).put("data", Base64.encodeToString(data, Base64.NO_WRAP))
    }
}
