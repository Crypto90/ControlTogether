// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.os.Handler
import android.os.Looper
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.webkit.WebViewAssetLoader
import org.json.JSONObject

/**
 * Settings › Companion (web/companionsettings.html, ui/SettingsWeb.kt): the switch, the code to scan, who may do what
 * and the devices let in, as the desktop's page. The code works only while the page is on the screen.
 */
@SuppressLint("SetJavaScriptEnabled")
class CompanionWeb(private val context: Context) {
    private val main = Handler(Looper.getMainLooper())
    private var ready = false
    private var gone = false
    private var on = true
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
                android.util.Log.w("ControlTogether", "companion page: the web view's renderer is gone (crashed: ${detail.didCrash()})")
                main.post { shown(false) }
                return true
            }
        }
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                android.util.Log.i("ControlTogether", "companion page: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
        }
        addJavascriptInterface(Bridge(), "CtNative")
        loadUrl("https://appassets.androidplatform.net/assets/web/companionsettings.html?in=settings")
    }

    init {
        AppCompanion.page(this)
    }

    private fun js(code: String) {
        if (ready && !gone) view.evaluateJavascript(code, null)
    }

    fun state(json: String) = js("ctCompanion.state(${JSONObject.quote(json)})")

    /** On the screen, or the app is not: the code lives only that long. */
    fun shown(on: Boolean) {
        this.on = on
        js("ctCompanion.shown($on)")
        // Its scripts rest with the app: said here too, not only by the page
        if (!on) AppCompanion.say(JSONObject().put("do", "pairing").put("on", false))
    }

    /** The remote's Back: a name being written is left; [notDone] when none was (Settings' Back then). */
    fun back(notDone: () -> Unit) {
        view.evaluateJavascript("window.ctCompanion && ctCompanion.back() ? 1 : 0") { r -> if (r?.trim() != "1") notDone() }
    }

    fun destroy() {
        shown(false)
        gone = true
        if (AppCompanion.page === this) AppCompanion.page(null)
        (view.parent as? android.view.ViewGroup)?.removeView(view)
        view.destroy()
    }

    private inner class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            main.post {
                if (gone) return@post
                when (m.optString("type")) {
                    "ready" -> {
                        ready = true
                        js("ctCompanion.streamer(${Streamer.on})")
                        state(AppCompanion.stateJson)
                        js("ctCompanion.shown($on)")
                    }
                    "companion" -> AppCompanion.say(m)
                    "copy" -> runCatching {
                        context.getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("Companion", m.optString("text")))
                    }
                    "share" -> runCatching {
                        context.startActivity(Intent.createChooser(Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, m.optString("text")), "Send the link"))
                    }
                }
            }
        }
    }
}
