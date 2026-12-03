// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.layout.layout
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.GamePicture
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.Rendering
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * The game picture of a session: fitted, zoomed or stretched.
 *
 * While Settings › Picture asks the renderer for nothing (the Fast preset, the rest neutral:
 * Rendering.kt), the decoder draws straight onto the screen's own surface (nothing copied; HDR shows
 * as HDR), its place set by the view's size. Otherwise the desktop's renderer (libplacebo, in
 * picture.cpp) draws it onto a view over the whole box and places it there itself (Rendering.place),
 * HDR too. Once the renderer failed on this device, the picture goes the plain way for the rest of
 * the app's run (logged; Rendering.drawing).
 */
@Composable
fun GameVideo(session: GuestSession, fit: String, zoom: Float, modifier: Modifier = Modifier) {
    val room by session.room.collectAsState()
    val drawing by Rendering.drawing
    val z = zoom.coerceIn(-1f, 4f)
    val ratio = room?.let { if (it.width > 0 && it.height > 0) it.width.toFloat() / it.height else null } ?: (16f / 9f)
    SideEffect { Rendering.place(fit, z) }
    Box(modifier.clipToBounds()) {
        // One view either way: switching only changes its size (the decoder starts anew from a key frame)
        AndroidView(
            factory = { context ->
                SurfaceView(context).apply {
                    GamePicture.prepare(this) // the decoder, colours and renderer settings for this screen (GamePicture.kt)
                    holder.addCallback(object : SurfaceHolder.Callback {
                        override fun surfaceCreated(h: SurfaceHolder) = session.setSurface(h.surface)
                        override fun surfaceChanged(h: SurfaceHolder, format: Int, width: Int, height: Int) {}
                        override fun surfaceDestroyed(h: SurfaceHolder) = session.surfaceGone(h.surface)
                    })
                }
            },
            modifier = if (drawing) Modifier.fillMaxSize() else Modifier.fillMaxSize().shownAs(fit, z, ratio),
        )
    }
}

/**
 * Where the picture goes in a view of viewW x viewH (pixels): its box's left, top, width and
 * height. Fit keeps its shape, Stretch fills, Zoom scales the fitted box by the page's zoomScale
 * (it may reach beyond the view, which cuts it). The renderer's way uses the core's same rule
 * (ct_render_box).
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

/** The largest side a view of the picture gets (Compose's constraints have a limit). */
private const val MAX_SIDE = 30000

/** The plain way: the view as large as the picture's box (beyond the screen when zoomed). */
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
