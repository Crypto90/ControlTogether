// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.BitmapFactory
import android.os.Handler
import android.os.Looper
import android.util.Base64
import android.util.LruCache
import android.webkit.JavascriptInterface
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.produceState
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.BlurredEdgeTreatment
import androidx.compose.ui.draw.blur
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.webkit.WebViewAssetLoader
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder

/*
 * A player's controller in their look (docs/friends.md "Their controller"), as a friend's profile, a
 * public room and the card after a good session name it (the page's web/js/friends/pad.js), and its
 * picture for the app's own screens: drawn by the page (web/padpicture.html, js/padpicture.js) in a web
 * view without a window, as the page and the desktop draw it, into a PNG kept while the app runs.
 */

/** {kind "skin", id, shape} or {kind "colour", colour, own, shape}; made only through skin(), colour() and of(). */
class PadLook private constructor(val kind: String, val id: String, val colour: String, val own: String, val shape: String) {
    val skin: Boolean get() = kind == "skin"

    fun json(): JSONObject = if (skin) JSONObject().put("kind", "skin").put("id", id).put("shape", shape)
    else JSONObject().put("kind", "colour").put("colour", colour).apply { if (own.isNotEmpty()) put("own", own) }.put("shape", shape)

    override fun equals(other: Any?) = other is PadLook && other.json().toString() == json().toString()
    override fun hashCode() = json().toString().hashCode()

    companion object {
        private val skinId = Regex("^[a-z0-9][a-z0-9-]{0,39}$")
        private val ps5 = Regex("^PS5( \\([a-z0-9 ]{1,30}\\))?$")
        private val ps4 = Regex("^PS4( \\([a-z0-9 ]{1,30}\\))?$")
        private val xbox = Regex("^Xbox( \\([a-z0-9 ]{1,30}\\))?$")

        /** The id a player's skin from a session goes by here: its file is drawn, never looked up by it. */
        const val SESSION_SKIN = "session"

        private fun shapeOf(s: String) = if (s == "ds4" || s == "xb") s else "ds"

        fun skin(id: String, shape: String): PadLook? = if (skinId.matches(id)) PadLook("skin", id, "", "", shapeOf(shape)) else null

        fun colour(colour: String, own: String, shape: String): PadLook? {
            if (!ps5.matches(colour)) return null
            val sh = shapeOf(shape)
            val mine = if ((sh == "xb" && xbox.matches(own)) || (sh == "ds4" && ps4.matches(own))) own else ""
            return PadLook("colour", "", colour, mine, sh)
        }

        /** What a profile or the list says, checked as the page's padOf(); null for none and anything else. */
        fun of(o: JSONObject?): PadLook? = when (o?.optString("kind")) {
            "skin" -> skin(o.optString("id"), o.optString("shape"))
            "colour" -> colour(o.optString("colour"), o.optString("own"), o.optString("shape"))
            else -> null
        }

        /**
         * A player's look as a session's state has it ({kind, colour, colourDs4, colourXb, skin}), on the
         * shape of the controller they hold (coplay's ControllerKind: 2 Xbox, 4 DualShock 4, else the PS5
         * one); a skin by its file's hash (the skin's id comes from the file, PadPictures draws the file).
         */
        fun ofPlayer(look: JSONObject?, controller: Int): PadLook? {
            val shape = when (controller) { 2 -> "xb"; 4 -> "ds4"; else -> "ds" }
            return when (look?.optInt("kind") ?: 0) {
                Native.LOOK_COLOUR, Native.LOOK_COLOURS -> colour(look!!.optString("colour"),
                    if (shape == "xb") look.optString("colourXb") else if (shape == "ds4") look.optString("colourDs4") else "", shape)
                // Drawn from the session's file of it (PadPictures.picture's `skin`): the page only checks the id's form
                Native.LOOK_SKIN -> look!!.optString("skin").takeIf { it.isNotEmpty() }?.let { PadLook("skin", SESSION_SKIN, "", "", shape) }
                else -> null
            }
        }
    }
}

@SuppressLint("SetJavaScriptEnabled")
object PadPictures {
    private val main = Handler(Looper.getMainLooper())
    private val pictures = LruCache<String, ImageBitmap>(64)
    /** Skins' files from the looks server, by id, while the app runs (a public room's host's). */
    private val fetched = LruCache<String, ByteArray>(16)
    private var view: WebView? = null
    private var ready = false
    private var seq = 0
    /** Asked by id, and what waits for each picture (by its key, once for all who ask). */
    private val asked = HashMap<String, String>()
    private val waiting = HashMap<String, MutableList<CompletableDeferred<ImageBitmap?>>>()
    /** The game night's cards asked for (ctPad.card), by id: each its PNG, or null. */
    private val cards = HashMap<String, CompletableDeferred<ByteArray?>>()
    /** Pictures in their nameplates asked for (ctPad.plate), by id, with their keys. */
    private val plates = HashMap<String, Pair<String, CompletableDeferred<ImageBitmap?>>>()
    private val beforeReady = ArrayList<String>()
    private val idle = Runnable { stop() }

    private fun key(pad: PadLook, width: Int, skin: ByteArray?) =
        pad.json().toString() + "|" + width + "|" + (skin?.let { java.util.Arrays.hashCode(it) } ?: 0)

    /**
     * The picture of `pad`, `width` pixels wide (its own height), or null for none. A skin is drawn from
     * `skin` (a player's file from the session), else from the one kept here, else from the looks server.
     */
    suspend fun picture(context: Context, pad: PadLook, width: Int, skin: ByteArray? = null): ImageBitmap? {
        val file = if (!pad.skin) null
            else skin ?: (if (pad.id == PadLook.SESSION_SKIN) null else withContext(Dispatchers.IO) { skinFile(context, pad.id) }) ?: return null
        val k = key(pad, width, file)
        pictures.get(k)?.let { return it }
        val done = CompletableDeferred<ImageBitmap?>()
        withContext(Dispatchers.Main) {
            val list = waiting[k]
            if (list != null) list.add(done)
            else {
                waiting[k] = mutableListOf(done)
                val id = (++seq).toString()
                asked[id] = k
                val b64 = file?.let { Base64.encodeToString(it, Base64.NO_WRAP) } ?: ""
                val call = "ctPad.draw(${JSONObject.quote(id)}, ${pad.json()}, $width, ${JSONObject.quote(b64)})"
                start(context)
                if (ready) view?.evaluateJavascript(call, null) else beforeReady.add(call)
            }
            main.removeCallbacks(idle)
            main.postDelayed(idle, 120_000)
        }
        return withTimeoutOrNull(15_000) { done.await() }
    }

    /**
     * A picture of the game night (GameNight.kt), 1080 x 1350, as the page draws it (js/recap.js through
     * ctPad.card): `night` {minutes, game, console, when, frame, people}, `moment` null for the evening's
     * card, {numbers, stars} for "In numbers", else a moment {kind, minute, rank, words, frame}. Its PNG, or null.
     */
    suspend fun card(context: Context, night: JSONObject, moment: JSONObject?): ByteArray? {
        val done = CompletableDeferred<ByteArray?>()
        withContext(Dispatchers.Main) {
            val id = "c" + (++seq)
            cards[id] = done
            val call = "ctPad.card(${JSONObject.quote(id)}, $night, ${moment ?: "null"})"
            start(context)
            if (ready) view?.evaluateJavascript(call, null) else beforeReady.add(call)
            main.removeCallbacks(idle)
            main.postDelayed(idle, 120_000)
        }
        return withTimeoutOrNull(30_000) { done.await() }
    }

    /**
     * A picture in its nameplate, still, as friends see one round it (You play as): `avatar` (a JPEG, null for the
     * initial of `name` on the brand's colours), `size` the picture's diameter in pixels; the ring's room round it
     * (nameplates.js ROOM, 4.2 times). Null without a nameplate the page knows.
     */
    suspend fun plate(context: Context, plateId: String, avatar: ByteArray?, name: String, size: Int): ImageBitmap? {
        if (plateId.isEmpty()) return null
        val k = "plate|$plateId|$size|${name.take(1)}|" + (avatar?.let { java.util.Arrays.hashCode(it) } ?: 0)
        pictures.get(k)?.let { return it }
        val done = CompletableDeferred<ImageBitmap?>()
        withContext(Dispatchers.Main) {
            val id = "p" + (++seq)
            plates[id] = k to done
            val b64 = avatar?.let { Base64.encodeToString(it, Base64.NO_WRAP) } ?: ""
            val call = "ctPad.plate(${JSONObject.quote(id)}, ${JSONObject.quote(plateId)}, ${JSONObject.quote(b64)}, ${JSONObject.quote(name)}, $size)"
            start(context)
            if (ready) view?.evaluateJavascript(call, null) else beforeReady.add(call)
            main.removeCallbacks(idle)
            main.postDelayed(idle, 120_000)
        }
        return withTimeoutOrNull(20_000) { done.await() }
    }

    /** A skin's file: kept here, or from the looks server (checked); null when neither has it. */
    private fun skinFile(context: Context, id: String): ByteArray? {
        if (id.isEmpty()) return null
        Keep(context).keptSkin(id)?.let { return it }
        fetched.get(id)?.let { return it }
        return runCatching {
            val c = URL("${LooksWeb.LOOKS_URL}?v=1&skin=${URLEncoder.encode(id, "UTF-8")}").openConnection() as HttpURLConnection
            c.connectTimeout = 8000
            c.readTimeout = 15000
            c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
            try {
                if (c.responseCode != 200) null
                else c.inputStream.use { it.readBytes() }.takeIf { it.size <= 64 * 1024 && Native.skinCheck(it) }
            } finally {
                c.disconnect()
            }
        }.getOrNull()?.also { fetched.put(id, it) }
    }

    private fun start(context: Context) {
        if (view != null) return
        val loader = WebViewAssetLoader.Builder()
            .addPathHandler("/assets/", WebViewAssetLoader.AssetsPathHandler(context.applicationContext))
            .build()
        ready = false
        view = WebView(context.applicationContext).apply {
            settings.javaScriptEnabled = true
            settings.allowFileAccess = false
            settings.allowContentAccess = false
            // Never on the screen; a size of its own so that the page lays the controller out
            measure(android.view.View.MeasureSpec.makeMeasureSpec(1024, android.view.View.MeasureSpec.EXACTLY),
                android.view.View.MeasureSpec.makeMeasureSpec(1024, android.view.View.MeasureSpec.EXACTLY))
            layout(0, 0, 1024, 1024)
            webViewClient = object : WebViewClient() {
                override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? =
                    loader.shouldInterceptRequest(request.url)
                override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean = true
                override fun onRenderProcessGone(view: WebView, detail: android.webkit.RenderProcessGoneDetail): Boolean {
                    main.post { stop() }
                    return true
                }
            }
            webChromeClient = object : android.webkit.WebChromeClient() {
                override fun onConsoleMessage(m: android.webkit.ConsoleMessage): Boolean {
                    android.util.Log.i("ControlTogether", "pad pictures: ${m.message()} (${m.sourceId()}:${m.lineNumber()})")
                    return true
                }
            }
            addJavascriptInterface(Bridge(), "CtNative")
            loadUrl("https://appassets.androidplatform.net/assets/web/padpicture.html")
        }
    }

    /** Gone when nobody asked for two minutes (or its page process went): what waits gets none. */
    private fun stop() {
        main.removeCallbacks(idle)
        view?.apply {
            stopLoading()
            removeJavascriptInterface("CtNative")
            destroy()
        }
        view = null
        ready = false
        beforeReady.clear()
        asked.clear()
        waiting.values.flatten().forEach { it.complete(null) }
        waiting.clear()
        cards.values.forEach { it.complete(null) }
        cards.clear()
        plates.values.forEach { it.second.complete(null) }
        plates.clear()
    }

    private class Bridge {
        @JavascriptInterface
        fun post(json: String) {
            val m = runCatching { JSONObject(json) }.getOrNull() ?: return
            when (m.optString("type")) {
                "ready" -> main.post {
                    ready = true
                    beforeReady.forEach { view?.evaluateJavascript(it, null) }
                    beforeReady.clear()
                }
                // The game night's card: the nameplates (the looks server's list) and what decorates their rings
                // (their files, checked here: Plates), for the page to draw the people's frames
                "plates" -> Plates.wantList { text -> view?.evaluateJavascript("ctPad.plates(${JSONObject.quote(text)})", null) }
                "plateArtWanted" -> main.post {
                    val v = view ?: return@post
                    Plates.wanted(v.context, m) { b64 -> view?.evaluateJavascript("ctPad.plateArt(${JSONObject.quote(b64)})", null) }
                }
                "plate" -> {
                    val png = m.optString("png")
                    val image = if (png.isEmpty()) null else runCatching {
                        val b = Base64.decode(png, Base64.DEFAULT)
                        BitmapFactory.decodeByteArray(b, 0, b.size)?.asImageBitmap()
                    }.getOrNull()
                    main.post {
                        val (k, done) = plates.remove(m.optString("id")) ?: return@post
                        if (image != null) pictures.put(k, image)
                        done.complete(image)
                    }
                }
                "card" -> {
                    val png = m.optString("png")
                    val bytes = if (png.isEmpty()) null else runCatching { Base64.decode(png, Base64.DEFAULT) }.getOrNull()
                    main.post { cards.remove(m.optString("id"))?.complete(bytes) }
                }
                "pad" -> {
                    val png = m.optString("png")
                    val image = if (png.isEmpty()) null else runCatching {
                        val b = Base64.decode(png, Base64.DEFAULT)
                        BitmapFactory.decodeByteArray(b, 0, b.size)?.asImageBitmap()
                    }.getOrNull()
                    main.post {
                        val k = asked.remove(m.optString("id")) ?: return@post
                        if (image != null) pictures.put(k, image)
                        waiting.remove(k)?.forEach { it.complete(image) }
                    }
                }
            }
        }
    }
}

/**
 * A player's controller, `width` wide (its own height), once its picture is there; nothing meanwhile
 * or without one; tilted by `tilt` degrees, with a soft shadow under it as on the page (a dark copy,
 * blurred where Android blurs). `skin`: a player's skin file from the session.
 */
@Composable
fun PadImage(pad: PadLook?, width: Dp, modifier: Modifier = Modifier, tilt: Float = 0f, skin: ByteArray? = null, shadow: Dp = 4.dp) {
    if (pad == null) return
    val context = LocalContext.current
    val px = with(LocalDensity.current) { width.roundToPx() }
    val image by produceState<ImageBitmap?>(null, pad, px, skin) { value = PadPictures.picture(context, pad, px, skin) }
    val picture = image ?: return
    Box(modifier.rotate(tilt)) {
        if (shadow > 0.dp) Image(picture, contentDescription = null, contentScale = ContentScale.Fit,
            colorFilter = ColorFilter.tint(Color.Black.copy(alpha = 0.5f)),
            modifier = Modifier.width(width).offset(y = shadow).blur(shadow, BlurredEdgeTreatment.Unbounded))
        Image(picture, contentDescription = null, contentScale = ContentScale.Fit, modifier = Modifier.width(width))
    }
}

/**
 * One's own controller and nameplate as friends see them (You play as), kept current by MainActivity (at the
 * start, and as one's look changes: LooksWeb.onLookChanged), so the start page's header follows at once.
 */
object OwnStyle {
    var pad by mutableStateOf<PadLook?>(null)
    var skin by mutableStateOf<ByteArray?>(null)
    var plate by mutableStateOf("")

    fun refresh(keep: Keep) {
        val p = keep.ownPad()
        pad = p
        skin = if (p?.skin == true) keep.keptSkin(p.id) else null
        plate = keep.ownPlate()
    }
}

/**
 * A picture in its nameplate (PadPictures.plate): `size` the picture's diameter; the ring stands round it, over
 * what is around (the picture itself is in it too). Nothing until it is drawn, or without a nameplate.
 */
@Composable
fun PlateImage(plateId: String, avatar: ByteArray?, name: String, size: Dp, modifier: Modifier = Modifier) {
    if (plateId.isEmpty()) return
    val context = LocalContext.current
    val px = with(LocalDensity.current) { size.roundToPx() }
    val image by produceState<ImageBitmap?>(null, plateId, avatar, name, px) { value = PadPictures.plate(context, plateId, avatar, name, px) }
    val picture = image ?: return
    Image(picture, contentDescription = null, contentScale = ContentScale.Fit, modifier = modifier.requiredSize(size * 4.2f))
}
