// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.app.ActivityManager
import android.content.Context
import android.graphics.PixelFormat
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.layout.layout
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.GlVideo
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.RoomState
import net.gamernova.controltogether.VideoLook
import java.util.Collections
import java.util.WeakHashMap
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * The game picture of a session: fitted, zoomed or stretched, at the quality chosen.
 *
 * Default quality without Smoother motion: the decoder draws straight onto the screen's own
 * surface (nothing copied; HDR shows as HDR), its place set by the view's size. "High quality",
 * "HQ + spatial" and "Blend pictures" draw it with the graphics chip (GlVideo.kt). An HDR picture
 * always goes the plain way, and so does the rest of the session once the graphics chip's way
 * failed (logged).
 */
@Composable
fun GameVideo(session: GuestSession, fit: String, zoom: Float, quality: Int, smooth: Int, modifier: Modifier = Modifier, blend: Int = 0) {
    val room by session.room.collectAsState()
    val context = LocalContext.current
    val es3 = remember { hasEs3(context) }
    var plain by remember(session) { mutableStateOf(session in plainOnly) }
    val r = room
    val z = zoom.coerceIn(-1f, 4f)
    val ratio = r?.let { if (it.width > 0 && it.height > 0) it.width.toFloat() / it.height else null } ?: (16f / 9f)
    // H.265 HDR (ctmobile.h's CT_CODEC_H265_HDR) is shown as HDR only the plain way
    val gl = (quality != 0 || smooth != 0) && es3 && !plain && r != null && r.codec != 2
    Box(modifier.clipToBounds()) {
        key(session, gl) {
            if (gl) {
                val (w, h) = comingSize(r)
                GlPath(session, VideoLook(fit, z, quality, smooth, w, h, 60f, blend), onPlain = {
                    plainOnly.add(session)
                    plain = true
                })
            } else {
                PlainPath(session, fit, z, ratio)
            }
        }
    }
}

/**
 * Where the picture goes in a view of viewW x viewH (pixels): its box's left, top, width and
 * height. Fit keeps its shape, Stretch fills, Zoom scales the fitted box by the page's zoomScale
 * (it may reach beyond the view, which cuts it).
 */
internal fun shownBox(fit: String, zoom: Float, viewW: Float, viewH: Float, picW: Float, picH: Float): FloatArray {
    if (fit == "stretch" || picW <= 0f || picH <= 0f || viewW <= 0f || viewH <= 0f)
        return floatArrayOf(0f, 0f, viewW, viewH)
    val sx = viewW / picW
    val sy = viewH / picH
    var s = min(sx, sy)
    if (fit == "zoom") s *= zoomScale(zoom, sx, sy)
    val w = picW * s
    val h = picH * s
    return floatArrayOf((viewW - w) / 2f, (viewH - h) / 2f, w, h)
}

/**
 * The page's zoomScale (web/js/app.js): from 0 up the fitted picture 1 + z times as large; towards
 * -1 the black bars go, at -1 the picture covers the view.
 */
internal fun zoomScale(z: Float, sx: Float, sy: Float): Float =
    if (z >= 0f) 1f + z else 1f + (max(sx, sy) / min(sx, sy) - 1f) * -z

/** Sessions shown the plain way for good (the graphics chip's way failed, or the picture was HDR). Main thread. */
private val plainOnly: MutableSet<GuestSession> = Collections.newSetFromMap(WeakHashMap())

/** The largest side a view of the picture gets (Compose's constraints have a limit). */
private const val MAX_SIDE = 30000

private fun hasEs3(context: Context): Boolean = runCatching {
    val am = context.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
    am.deviceConfigurationInfo.reqGlEsVersion >= 0x30000
}.getOrDefault(false)

/** The picture's size as it comes now: the smaller picture's while the host sends that. */
private fun comingSize(r: RoomState?): Pair<Int, Int> {
    if (r == null || r.width <= 0 || r.height <= 0) return 1920 to 1080
    val p = r.picture
    val h = when {
        p == null -> r.height
        p.step == 1 && p.smallerHeight > 0 -> p.smallerHeight
        p.originalHeight > 0 -> p.originalHeight
        else -> r.height
    }
    return max(1, (r.width.toLong() * h / r.height).toInt()) to h
}

/** The decoder straight onto the view's surface; the view as large as the picture's box (beyond the screen when zoomed). */
@Composable
private fun PlainPath(session: GuestSession, fit: String, zoom: Float, ratio: Float) {
    AndroidView(
        factory = { context ->
            SurfaceView(context).apply {
                net.gamernova.controltogether.GamePicture.prepare(this) // the decoder and colours chosen (GamePicture.kt)
                holder.addCallback(object : SurfaceHolder.Callback {
                    override fun surfaceCreated(h: SurfaceHolder) = session.setSurface(h.surface)
                    override fun surfaceChanged(h: SurfaceHolder, format: Int, width: Int, height: Int) {}
                    override fun surfaceDestroyed(h: SurfaceHolder) = session.surfaceGone(h.surface)
                })
            }
        },
        modifier = Modifier.fillMaxSize().shownAs(fit, zoom, ratio),
    )
}

private fun Modifier.shownAs(fit: String, zoom: Float, ratio: Float): Modifier = layout { measurable, constraints ->
    val vw = if (constraints.hasBoundedWidth) constraints.maxWidth else constraints.minWidth
    val vh = if (constraints.hasBoundedHeight) constraints.maxHeight else constraints.minHeight
    val box = shownBox(fit, zoom, vw.toFloat(), vh.toFloat(), ratio, 1f)
    val w = box[2].roundToInt().coerceIn(1, MAX_SIDE)
    val h = box[3].roundToInt().coerceIn(1, MAX_SIDE)
    val placeable = measurable.measure(Constraints.fixed(w, h))
    layout(vw, vh) {
        placeable.place((vw - w) / 2, (vh - h) / 2)
    }
}

/** The graphics chip's way: a view over the whole box, the picture placed and scaled where it is drawn. */
@Composable
private fun GlPath(session: GuestSession, look: VideoLook, onPlain: () -> Unit) {
    val host = remember { GlHost(session) }
    SideEffect {
        host.onPlain = onPlain
        host.show(look)
    }
    DisposableEffect(host) {
        onDispose { host.release() }
    }
    AndroidView(
        factory = { context -> SurfaceView(context).also { net.gamernova.controltogether.GamePicture.prepare(it); host.attach(it) } },
        modifier = Modifier.fillMaxSize(),
    )
}

/**
 * The view's surface and the drawing on it (main thread): a GlVideo for each time the surface is
 * there, its SurfaceTexture handed to the session; the decoder taken off it before it goes.
 */
private class GlHost(private val session: GuestSession) : SurfaceHolder.Callback {
    var onPlain: () -> Unit = {}
    private var look: VideoLook? = null
    private var view: SurfaceView? = null
    private var video: GlVideo? = null
    private var given: Surface? = null

    fun attach(v: SurfaceView) {
        view = v
        v.holder.setFormat(PixelFormat.RGBA_8888)
        v.holder.addCallback(this)
    }

    fun show(l: VideoLook) {
        // The room's news recomposes the picture often: drawn again only when something changed
        if (l == look) return
        look = l
        video?.update(paced(l))
    }

    /** With the pace of the screen the view is on (Blend pictures mixes by it). */
    private fun paced(l: VideoLook): VideoLook {
        val hz = view?.display?.refreshRate ?: 0f
        return l.copy(refreshHz = if (hz >= 20f) hz else 60f)
    }

    override fun surfaceCreated(h: SurfaceHolder) {
        stopVideo()
        val v = GlVideo(
            onSurface = { s ->
                given = s
                session.setSurface(s)
            },
            onFail = { onPlain() },
        )
        video = v
        v.start(h.surface, look?.let { paced(it) })
    }

    override fun surfaceChanged(h: SurfaceHolder, format: Int, width: Int, height: Int) {
        look?.let { video?.update(paced(it)) }
    }

    override fun surfaceDestroyed(h: SurfaceHolder) = stopVideo()

    private fun stopVideo() {
        given?.let { session.surfaceGone(it) }
        given = null
        video?.stop()
        video = null
    }

    fun release() {
        stopVideo()
        view?.holder?.removeCallback(this)
        view = null
    }
}
