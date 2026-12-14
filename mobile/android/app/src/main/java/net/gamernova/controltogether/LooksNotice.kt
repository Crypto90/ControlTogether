// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.ViewGroup
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.unit.dp
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.viewinterop.AndroidView
import androidx.webkit.WebViewAssetLoader
import kotlinx.coroutines.delay
import org.json.JSONObject
import java.lang.ref.WeakReference

/**
 * This week's look (web/looknotice.html, the desktop's WeeklyLookNotice.qml and LiveScenes' look of
 * the week): the page stays loaded and hidden while the app runs; it fetches the project's list
 * 20 seconds after the start and every 6 hours, installs a supporter's new looks by themselves and
 * says when a notice waits. The app lays it over the start screen once the notice may show: no
 * session, no other question, the intro or another page; checked every 2 seconds, as the desktop.
 */
/**
 * This week's look for the start screen's "New this week" (looknotice.js tellWeek): its picture as the app
 * keeps it (null before it came), its controller skin at rest (null without).
 */
data class WeekLook(
    val id: String, val name: String, val accent: String, val noticed: Boolean,
    val picture: androidx.compose.ui.graphics.ImageBitmap?, val skin: androidx.compose.ui.graphics.ImageBitmap?,
)

/** This week's look as the notice's page last said (null for none), and its window at any time (LooksNotice.openWeek). */
object ThisWeek {
    var look by mutableStateOf<WeekLook?>(null)
    var open: (() -> Unit)? = null
}

@SuppressLint("SetJavaScriptEnabled")
class LooksNotice(context: Context) {
    /** A notice waits for the start screen. */
    var wanted by mutableStateOf(false)
    /** The notice is up, over the start screen. */
    var showing by mutableStateOf(false)
    var onSeeIt: (() -> Unit)? = null
    private val app = context.applicationContext
    private val main = Handler(Looper.getMainLooper())
    private var ready = false
    private val loader = WebViewAssetLoader.Builder()
        .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(app))
        .build()

    val view: WebView = WebView(context).apply {
        settings.javaScriptEnabled = true
        settings.domStorageEnabled = true
        settings.allowFileAccess = false
        settings.allowContentAccess = false
        setBackgroundColor(Color.TRANSPARENT)
        isFocusable = false
        webViewClient = object : WebViewClient() {
            override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? {
                val url = request.url
                if (url.host != "appassets.androidplatform.net") return null
                val path = url.path ?: return null
                return if (path.startsWith("/assets/")) loader.shouldInterceptRequest(url) else LiveFiles.serve(app, path)
            }
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean =
                request.url.host != "appassets.androidplatform.net"
            override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                Log.w("ControlTogether", "look notice: the page's renderer is gone (crashed: ${detail.didCrash()})")
                ready = false
                main.post { showing = false; wanted = false }
                return true
            }
        }
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                Log.i("ControlTogether", "look notice: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
        }
        addJavascriptInterface(Bridge(), "CtNative")
        loadUrl("https://appassets.androidplatform.net/assets/web/looknotice.html")
    }

    init {
        // Every change of the live settings, wherever it was made (weakly: the page goes with the activity)
        val self = WeakReference(this)
        LiveSettings.watch { self.get()?.pushSettings() }
    }

    private fun pushSettings() {
        if (ready) view.evaluateJavascript("ctLive.settings(${LiveSettings.all(app)})", null)
    }

    private fun js(code: String) {
        if (ready) view.evaluateJavascript(code, null)
    }

    fun detached(): WebView = view.also { (it.parent as? ViewGroup)?.removeView(it) }

    /** The activity is gone: so is the page. */
    fun destroy() {
        ready = false
        detached()
        view.removeJavascriptInterface("CtNative")
        view.destroy()
    }

    /** The start screen is free: the notice shows. */
    fun open() {
        showing = true
        view.evaluateJavascript("ctLive.lookNoticeOpen()", null)
    }

    /** "New this week" on the start screen: this week's look's window, at any time. */
    fun openWeek() {
        if (!ready || showing) return
        showing = true
        view.evaluateJavascript("ctLive.lookWeekOpen()", null)
    }

    /** Back: Not now. */
    fun notNow() {
        view.evaluateJavascript("(function(){var d=document.querySelector('dialog');if(d&&d.open)d.close('no');})()", null)
    }

    private inner class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            main.post { message(m) }
        }
    }

    private fun message(m: JSONObject) {
        when (val type = m.optString("type")) {
            "ready" -> {
                ready = true
                pushSettings()
            }
            "set" -> {
                val key = m.optString("key")
                if (key.isNotEmpty()) LiveSettings.set(app, key, m.opt("value"))
            }
            "look-notice-want" -> wanted = m.optString("id").isNotEmpty()
            "look-week" -> ThisWeek.look = m.optString("id").takeIf { it.isNotEmpty() }?.let { id ->
                fun bitmap(bytes: ByteArray?) = bytes?.let {
                    runCatching { android.graphics.BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull()
                }
                val picture = if (m.optBoolean("preview")) bitmap(runCatching { LiveLooks.previewFile(app, id)?.readBytes() }.getOrNull()) else null
                val skin = bitmap(runCatching { android.util.Base64.decode(m.optString("skin"), android.util.Base64.DEFAULT) }.getOrNull()
                    ?.takeIf { it.isNotEmpty() })
                WeekLook(id, m.optString("name"), m.optString("accent"), m.optBoolean("noticed", true), picture, skin)
            }
            // The showcase: your name and picture, the looks' own nameplates, the look's premium emotes and
            // entrance to be seen (their files fetched and checked here, as for a session's display)
            "me" -> {
                val prefs = app.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
                val name = prefs.getString("name", null)?.takeIf { it.isNotBlank() }
                    ?: android.os.Build.MODEL?.takeIf { it.isNotBlank() && it.length <= 24 } ?: "Player"
                val avatar = runCatching { Keep(app).avatar() }.getOrNull()
                    ?.let { "data:image/jpeg;base64," + android.util.Base64.encodeToString(it, android.util.Base64.NO_WRAP) } ?: ""
                js("ctLive.me(${JSONObject().put("name", name).put("avatar", avatar)})")
            }
            "plates" -> Thread {
                val text = runCatching {
                    val c = java.net.URL("${LooksWeb.LOOKS_URL}?v=1").openConnection() as java.net.HttpURLConnection
                    c.connectTimeout = 15000
                    c.readTimeout = 20000
                    c.inputStream.use { it.readBytes().take(1024 * 1024).toByteArray().toString(Charsets.UTF_8) }
                }.getOrNull() ?: return@Thread
                main.post { js("ctLive.plates(${JSONObject.quote(text)})") }
            }.start()
            "emotePackWanted" -> Emotes.wantPack(app, m.optString("pack")) { data ->
                js("ctLive.emotePack(${JSONObject.quote(android.util.Base64.encodeToString(data, android.util.Base64.NO_WRAP))})")
            }
            "entranceWanted" -> Entrances.want(app, m.optString("entrance")) { data ->
                js("ctLive.entrance(${JSONObject.quote(android.util.Base64.encodeToString(data, android.util.Base64.NO_WRAP))})")
            }
            "look-notice-close" -> showing = false
            "look-see" -> {
                showing = false
                onSeeIt?.invoke()
            }
            else -> if (type.startsWith("look")) LiveLooks.handle(app, m) { code -> main.post { view.evaluateJavascript(code, null) } }
        }
    }
}

/**
 * This week's look's page, kept for the activity's life, and laid over everything while its notice
 * shows. `allowed`: the start screen with nothing over it; `inSession`: a session runs (nothing
 * installs by itself then); `onSeeIt`: Settings › Stream scenes at Look; `onSkins`: Controller skins
 * at Bought on Ko-fi; `held`: the kinds of the controllers held; `onShowing`: whether the notice is
 * up now (the card after a good session waits for it).
 */
@Composable
fun LooksNoticeLayer(
    allowed: Boolean, inSession: () -> Boolean, held: () -> List<Int>, onSeeIt: () -> Unit, onSkins: () -> Unit,
    onShowing: (Boolean) -> Unit = {},
) {
    val context = LocalContext.current
    val notice = remember { LooksNotice(context) }
    DisposableEffect(notice) {
        ThisWeek.open = { notice.openWeek() }
        onDispose {
            ThisWeek.open = null
            notice.destroy()
        }
    }
    val up = notice.showing
    LaunchedEffect(up) { onShowing(up) }
    SideEffect {
        notice.onSeeIt = onSeeIt
        LiveLooks.inSession = inSession
        LiveLooks.heldKinds = held
        LiveLooks.openSkins = onSkins
    }
    // As the desktop's Main.qml: every 2 seconds, while a notice waits, whether it may show now
    LaunchedEffect(notice.wanted, allowed) {
        while (notice.wanted && allowed && !notice.showing) {
            delay(2000)
            if (notice.wanted && allowed && !notice.showing) notice.open()
        }
    }
    // Only while it shows, so that it is the newest Back (pages opened before it had theirs taken first)
    if (notice.showing) BackHandler { notice.notNow() }
    // Always in the window, a dot while hidden: a page out of every window may have its timers stopped
    AndroidView(
        factory = { notice.detached() },
        modifier = if (notice.showing) Modifier.fillMaxSize() else Modifier.size(1.dp).alpha(0.01f),
        update = { v ->
            v.isFocusable = notice.showing
            v.isFocusableInTouchMode = notice.showing
            if (notice.showing) v.requestFocus()
        },
    )
}
