// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.os.Handler
import android.os.Looper
import android.view.ViewGroup
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.webkit.WebViewAssetLoader
import org.json.JSONObject

/**
 * Keyboard & mouse (web/keys.html): the page's own dialog of that name, the desktop's settings page
 * row by row. What it sets is kept whole (Keep.keysJson) and handed to the app's keypad on each
 * change (`onKeys`), so the keys and the mouse play as set at once, in a session too.
 */
@SuppressLint("SetJavaScriptEnabled")
class KeysWeb(
    context: Context,
    private val keep: Keep,
    /** "PS5", "PS4" or "Xbox": the controller its "Try it" picture shows. */
    private val skin: String,
    private val onKeys: (String) -> Unit,
    private val onClose: () -> Unit,
    /** A page of the app's Settings (ui/SettingsWeb.kt): its own title and Done give way to Settings'. */
    inSettings: Boolean = false,
) {
    private val main = Handler(Looper.getMainLooper())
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
            // Its drawing process gave up (memory, a crash): only this page goes, never the app
            override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                android.util.Log.w("ControlTogether", "keys page: the web view's renderer is gone (crashed: ${detail.didCrash()})")
                main.post { onClose() }
                return true
            }
        }
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                android.util.Log.i("ControlTogether", "keys page: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
        }
        addJavascriptInterface(Bridge(), "CtNative")
        loadUrl("https://appassets.androidplatform.net/assets/web/keys.html${if (inSettings) "?in=settings" else ""}")
    }

    fun detached(): WebView = view.also { (it.parent as? ViewGroup)?.removeView(it) }

    /**
     * The remote's Back (a TV's has no Escape): a key waited for or "Try it" ends there; [notDone] when neither
     * was on (the app's Back then). Without it the page took the remote's next press as the key to bind.
     */
    fun back(notDone: () -> Unit) {
        view.evaluateJavascript("window.ctKeys && ctKeys.back && ctKeys.back() ? 1 : 0") { r -> if (r?.trim() != "1") notDone() }
    }

    fun destroy() {
        detached()
        view.destroy()
    }

    private inner class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            main.post {
                when (m.optString("type")) {
                    // What was kept, or null: the page starts with the layout the app plays before anything is set
                    "ready" -> view.evaluateJavascript("ctKeys.load(${JSONObject.quote(keep.keysJson)}, ${JSONObject.quote(skin)})", null)
                    "keys" -> {
                        keep.keysJson = json
                        onKeys(json)
                    }
                    "close" -> onClose()
                }
            }
        }
    }
}
