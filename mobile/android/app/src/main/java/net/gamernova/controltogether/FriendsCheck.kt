// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.os.Handler
import android.os.Looper
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.webkit.WebViewAssetLoader
import androidx.work.CoroutineWorker
import androidx.work.WorkerParameters
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread
import kotlin.coroutines.resume

/**
 * Android's periodic work for friends' news while the app is closed or asleep (FriendsNotify):
 * through the app's own Friends while its process has them, else a look of its own (FriendsCheck).
 */
class FriendsCheckWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    companion object {
        /** In the work's data: the tests' look (FriendsNotify.testCheck), always one of its own. */
        const val TEST = "test"
    }

    override suspend fun doWork(): Result {
        val c = applicationContext
        val test = inputData.getBoolean(TEST, false)
        if (!test) {
            // Off, not allowed, or the app on the screen (it shows what comes itself)
            if (!FriendsNotify.wanted(c) || !FriendsNotify.allowed(c) || FriendsNotify.inFront()) return Result.success()
            if (FriendsNotify.checkLive(30_000)) return Result.success()
        }
        val answer = withContext(Dispatchers.Main) { FriendsCheck(c).run(FriendsNotify.name(c), 90_000) }
        if (answer == null) {
            android.util.Log.w("ControlTogether", "friends: a look in the background gave no answer")
            return Result.success()
        }
        val state = answer.optString("state")
        val items = answer.optJSONArray("items")
        android.util.Log.i("ControlTogether", "friends: a look in the background: $state, ${items?.length() ?: 0} to tell")
        when (state) {
            "ok" -> items?.let { for (i in 0 until it.length()) it.optJSONObject(i)?.let { item -> FriendsNotify.show(c, item) } }
            // The app's own Friends came up meanwhile (they have the friends): they look
            "elsewhere" -> if (!test) FriendsNotify.checkLive(20_000)
            // Friends were switched off here: no more looks until they are on again
            "off" -> if (!test) FriendsNotify.friendsOn(c, false)
        }
        return Result.success()
    }
}

/**
 * One look into friends' inboxes without the app on the screen: the page (web/friends.html?check,
 * from the APK's assets, the same origin and storage as the app's Friends) in a web view of its
 * own without a window, which reads what came as the panel does, stores it, and says what to
 * notify. Its requests to the friends server go through here, as FriendsWeb's do. Made and used on
 * the main thread, for one look.
 */
@SuppressLint("SetJavaScriptEnabled")
class FriendsCheck(private val context: Context) {
    private val main = Handler(Looper.getMainLooper())
    private var view: WebView? = null
    private var answered: ((JSONObject?) -> Unit)? = null

    /** The page's answer ({state, items, news}), or null if it gave none in time. On the main thread. */
    suspend fun run(name: String, timeoutMs: Long): JSONObject? = try {
        withTimeoutOrNull(timeoutMs) {
            suspendCancellableCoroutine { cont ->
                answered = { answer -> if (cont.isActive) cont.resume(answer) }
                start(name)
            }
        }
    } finally {
        stop()
    }

    private fun answer(m: JSONObject?) {
        val a = answered ?: return
        answered = null
        a(m)
    }

    private fun start(name: String) {
        val loader = WebViewAssetLoader.Builder()
            .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(context))
            .build()
        view = WebView(context.applicationContext).apply {
            settings.javaScriptEnabled = true
            settings.domStorageEnabled = true
            settings.allowFileAccess = false
            settings.allowContentAccess = false
            // Never on the screen: its page process keeps the app's standing all the same, so that
            // Android does not freeze or end it in the middle of the look
            if (android.os.Build.VERSION.SDK_INT >= 26) setRendererPriorityPolicy(WebView.RENDERER_PRIORITY_IMPORTANT, false)
            webViewClient = object : WebViewClient() {
                override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? =
                    loader.shouldInterceptRequest(request.url)
                override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean = true
                override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                    main.post { answer(null) }
                    return true
                }
            }
            webChromeClient = object : android.webkit.WebChromeClient() {
                override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                    android.util.Log.i("ControlTogether", "friends check: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                    return true
                }
            }
            addJavascriptInterface(Bridge(name), "CtNative")
            loadUrl("https://appassets.androidplatform.net/assets/web/friends.html?check=1")
        }
    }

    private fun stop() {
        answered = null
        view?.apply {
            stopLoading()
            removeJavascriptInterface("CtNative")
            destroy()
        }
        view = null
    }

    private inner class Bridge(private val name: String) {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            when (m.optString("type")) {
                "fetch" -> forward(m.optInt("id"), m.optString("url"), m.optString("body"))
                "ready" -> main.post {
                    if (m.optBoolean("secure")) view?.evaluateJavascript("ctFriendsCheck.run(${JSONObject.quote(name)})", null)
                    else answer(null)
                }
                "checked" -> main.post { answer(m) }
            }
        }
    }

    /** One request to the friends server, as FriendsWeb sends them. */
    private fun forward(id: Int, url: String, body: String) {
        thread(name = "ct-friends-check") {
            var status = 0
            var text = ""
            if (url.startsWith("https://")) runCatching {
                val c = URL(url).openConnection() as HttpURLConnection
                c.requestMethod = "POST"
                c.connectTimeout = 10000
                c.readTimeout = 15000
                c.doOutput = true
                c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
                c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
                c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
                status = c.responseCode
                val stream = if (status >= 400) c.errorStream else c.inputStream
                text = stream?.use { String(it.readBytes().take(512 * 1024).toByteArray(), Charsets.UTF_8) } ?: ""
                c.disconnect()
            }
            main.post { view?.evaluateJavascript("ctFetchDone($id, $status, ${JSONObject.quote(text)})", null) }
        }
    }
}
