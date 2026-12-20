// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.provider.MediaStore
import android.util.Base64
import android.view.ViewGroup
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.core.content.FileProvider
import androidx.webkit.WebViewAssetLoader
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.concurrent.Executors

/**
 * Your clip (web/clip.html, js/clip/clipapp.js): the page's own window to cut a kept clip and make its video, as the
 * desktop's ClipDialog. The page draws the video and encodes its picture; its sound and the file are made here
 * (ClipNative), then it is saved to Movies/ControlTogether or handed to the share sheet.
 */
@SuppressLint("SetJavaScriptEnabled")
class ClipsWeb(
    private val context: Context, private val first: String, private val supporter: Boolean,
    /** The tests (--es page clip_test): the clip's own pictures into a video at once (ctClips.test). */
    private val testing: Boolean = false,
    /** The emote packs the player has: those can be put into a clip. */
    private val packs: List<String> = listOf("free"),
    private val onClose: () -> Unit,
) {
    private val main = Handler(Looper.getMainLooper())
    private val worker = Executors.newSingleThreadExecutor()
    private val loader = WebViewAssetLoader.Builder()
        .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(context))
        .addPathHandler("/clips/", WebViewAssetLoader.InternalStoragePathHandler(context, Clips.folder()))
        .build()
    /** The video being made, and the last one made (the app's cache: shared and saved from there). */
    private var video = 0L
    private val made = File(File(context.cacheDir, "clips").apply { mkdirs() }, "clip.mp4")
    @Volatile private var gone = false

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
                android.util.Log.w("ControlTogether", "clip page: the web view's renderer is gone (crashed: ${detail.didCrash()})")
                main.post { onClose() }
                return true
            }
        }
        webChromeClient = object : android.webkit.WebChromeClient() {
            override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                android.util.Log.i("ControlTogether", "clip page: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                return true
            }
        }
        addJavascriptInterface(Bridge(), "CtNative")
        loadUrl("https://appassets.androidplatform.net/assets/web/clip.html")
    }

    fun detached(): WebView = view.also { (it.parent as? ViewGroup)?.removeView(it) }

    /** The phone's or the remote's Back: a video under way stops, else the page closes. */
    fun back() = js("window.ctClips ? ctClips.back() : 0")

    fun destroy() {
        gone = true
        detached()
        view.destroy()
        worker.execute { drop() }
        worker.shutdown()
    }

    private fun drop() {
        if (video != 0L) ClipNative.videoFree(video)
        video = 0L
    }

    private fun js(code: String) {
        main.post { if (!gone) view.evaluateJavascript(code, null) }
    }

    private fun load() {
        val kept = JSONArray()
        for (c in Clips.kept)
            kept.put(JSONObject().put("id", c.id).put("seconds", c.seconds)
                .put("thumb", c.thumb?.let { "data:image/jpeg;base64," + Base64.encodeToString(it, Base64.NO_WRAP) } ?: ""))
        val o = JSONObject().put("kept", kept).put("id", first).put("supporter", supporter).put("look", Clips.look)
            .put("packs", JSONArray(packs)).put("save", true).put("share", true)
            .put("cannot", "Making a video needs a newer Android System WebView. Update it in the Play Store.")
        js("ctClips.load($o)")
    }

    private inner class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            // The pictures come in order on this one thread, and go on in order
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            when (m.optString("type")) {
                "ready" -> main.post { if (!gone) load() }
                "look" -> Clips.look = m.optString("look")
                "opened" -> {
                    AppLog.i(m.optString("problem").ifEmpty { "Your clip is open" })
                    if (testing && m.optString("problem").isEmpty()) js("ctClips.test()")
                }
                "remove" -> main.post { Clips.remove(m.optString("id")) }
                "close" -> main.post { if (!gone) onClose() }
                "begin" -> work {
                    drop()
                    video = ClipNative.videoNew(Clips.file(m.optString("id")).path.toByteArray(), m.optInt("from"), m.optInt("to"),
                        m.optInt("width"), m.optInt("height"))
                    if (video != 0L) ClipNative.videoLevels(video, m.optInt("game", 100), m.optInt("voice", 100), m.optInt("silent"))
                }
                // An emote's or an entrance's own sound
                "sound" -> {
                    val data = Base64.decode(m.optString("data"), Base64.DEFAULT)
                    work { if (video != 0L) ClipNative.videoExtra(video, m.optInt("ms"), m.optInt("gain", 100), data) }
                }
                // What the players wear and threw, fetched and checked as for the display (HudWeb)
                "plates" -> Plates.wantList { text -> js("ctClips.plates(${JSONObject.quote(text)})") }
                "plateArtWanted" -> Plates.wanted(context, m) { js("ctClips.plateArt(${JSONObject.quote(it)})") }
                "emotePackWanted" -> Emotes.wantPack(context, m.optString("pack")) { js("ctClips.emotePack(${JSONObject.quote(b64(it))})") }
                "entranceWanted" -> Entrances.want(context, m.optString("entrance")) { js("ctClips.entrance(${JSONObject.quote(b64(it))})") }
                "picture" -> {
                    val data = Base64.decode(m.optString("data"), Base64.DEFAULT)
                    val us = m.optLong("us")
                    val key = m.optBoolean("key")
                    work { if (video != 0L) ClipNative.videoPicture(video, data, us, key) }
                }
                "end" -> work {
                    val ok = video != 0L && ClipNative.videoFinish(video, made.path.toByteArray(), m.optLong("us"))
                    drop()
                    AppLog.i(if (ok) "A clip's video was made (${made.length() / 1000} kB)" else "A clip's video could not be made")
                    js("ctClips.made($ok)")
                }
                "stop" -> work { drop() }
                "save" -> work { save(name(m)) }
                "share" -> work { share(name(m)) }
            }
        }
    }

    private fun b64(data: ByteArray) = Base64.encodeToString(data, Base64.NO_WRAP)

    private fun work(what: () -> Unit) {
        runCatching { worker.execute { runCatching(what).onFailure { android.util.Log.w("ControlTogether", "clip page", it) } } }
    }

    private fun name(m: JSONObject): String =
        m.optString("name").replace(Regex("[\\\\/:*?\"<>|\\x00-\\x1f]"), "").trim().take(120).ifEmpty { "Clip.mp4" }

    /** Into Movies/ControlTogether (Android 10 and later); before that, the share sheet saves it. */
    private fun save(name: String) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) return share(name)
        val ok = runCatching {
            val values = ContentValues().apply {
                put(MediaStore.Video.Media.DISPLAY_NAME, name)
                put(MediaStore.Video.Media.MIME_TYPE, "video/mp4")
                put(MediaStore.Video.Media.RELATIVE_PATH, "Movies/ControlTogether")
                put(MediaStore.Video.Media.IS_PENDING, 1)
            }
            val uri = context.contentResolver.insert(MediaStore.Video.Media.EXTERNAL_CONTENT_URI, values) ?: return@runCatching false
            context.contentResolver.openOutputStream(uri)!!.use { out -> made.inputStream().use { it.copyTo(out) } }
            context.contentResolver.update(uri, ContentValues().apply { put(MediaStore.Video.Media.IS_PENDING, 0) }, null, null)
            true
        }.getOrDefault(false)
        js(if (ok) "ctClips.done(\"Saved in Movies \u203a ControlTogether\")" else "ctClips.failed(\"The video could not be saved.\")")
    }

    /** To the system's share sheet (a file of the app's own, through its FileProvider), under its own name. */
    private fun share(name: String) {
        val ok = runCatching {
            val dir = File(made.parentFile, "share").apply { mkdirs() }
            dir.listFiles()?.forEach { it.delete() }
            val file = made.copyTo(File(dir, name), overwrite = true)
            val uri = FileProvider.getUriForFile(context, "${context.packageName}.night", file)
            val i = Intent(Intent.ACTION_SEND).setType("video/mp4").putExtra(Intent.EXTRA_STREAM, uri).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            main.post { if (!gone) context.startActivity(Intent.createChooser(i, "Share your clip")) }
        }.isSuccess
        js(if (ok) "ctClips.done(\"\")" else "ctClips.failed(\"The video could not be shared.\")")
    }
}
