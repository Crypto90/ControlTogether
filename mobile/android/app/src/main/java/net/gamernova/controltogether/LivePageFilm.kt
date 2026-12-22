// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.ColorSpace
import android.graphics.HardwareRenderer
import android.graphics.Paint
import android.graphics.PixelFormat
import android.graphics.Rect
import android.graphics.RenderNode
import android.hardware.HardwareBuffer
import android.media.Image
import android.media.ImageReader
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.util.Log
import androidx.annotation.RequiresApi
import kotlin.math.ceil
import kotlin.math.max
import kotlin.math.roundToInt

/**
 * What a browser source drew last, as one picture on the graphics chip that every place of the page shows
 * (LiveWebPages.kt): the web view draws once for all of them. Were it drawn into each of their windows itself, it would
 * lay itself out for the next window's size every time and never rest, also with a page that stands still. Main thread.
 */
@RequiresApi(29) // before Android 10 the places draw the web view itself
class LivePageFilm(private val draw: (Canvas) -> Unit, private val onNew: () -> Unit) {
    /** One picture: the chip's memory it lies in goes back to be drawn into again once nobody uses it any more. */
    private class Shot(private val image: Image, val bitmap: Bitmap) {
        private var users = 1
        fun use() { users++ }
        fun leave() {
            if (--users > 0) return
            bitmap.recycle()
            image.close()
        }
    }

    private var width = 0
    private var height = 0
    private var scale = 0f
    private var reader: ImageReader? = null
    private var renderer: HardwareRenderer? = null
    private val node = RenderNode("web page")
    /** The newest, and the one before, which may still be on its way to a window. */
    private var newest: Shot? = null
    private var before: Shot? = null
    /** Counts up with each that is asked for; `taking`: it has not come yet. The page drew again meanwhile: `again`. */
    private var turn = 0
    private var taking = false
    private var again = false
    private var closed = false
    private val whole = Rect()
    private val smooth = Paint(Paint.FILTER_BITMAP_FLAG)

    /** The page's size and how large it is shown at most (1: a pixel for each of its pixels). */
    fun size(width: Int, height: Int, shown: Float) {
        // In quarters, so that pulling at its corner does not make it anew all the time
        val to = ceil(shown.coerceIn(0.01f, 1f) * 4) / 4
        if (closed || (width == this.width && height == this.height && to == scale)) return
        this.width = width
        this.height = height
        scale = to
        // The last picture stays on until the next one is there
        drop()
        take()
    }

    /** The newest picture, `w` x `h` of the canvas' pixels large. */
    fun paint(canvas: Canvas, w: Int, h: Int) {
        val shot = newest ?: return
        whole.set(0, 0, w, h)
        canvas.drawBitmap(shot.bitmap, null, whole, smooth)
    }

    /** The newest picture in ordinary memory, `w` x `h` large; `done` on this class' own thread. */
    fun copy(w: Int, h: Int, done: (Bitmap) -> Unit) {
        val shot = newest ?: return
        shot.use()
        thread.post {
            runCatching {
                val all = shot.bitmap.copy(Bitmap.Config.ARGB_8888, false)
                done(Bitmap.createScaledBitmap(all, w, h, true))
            }.onFailure { Log.w("ControlTogether", "live: no small picture of a web page: $it") }
            main.post { shot.leave() }
        }
    }

    /** The page drew something. */
    fun take() {
        if (closed || scale == 0f) return
        if (taking) {
            again = true
            return
        }
        taking = true
        again = false
        val mine = ++turn
        val w = max(1, (width * scale).roundToInt())
        val h = max(1, (height * scale).roundToInt())
        val from = reader ?: ImageReader.newInstance(w, h, PixelFormat.RGBA_8888, 4, HardwareBuffer.USAGE_GPU_SAMPLED_IMAGE or HardwareBuffer.USAGE_GPU_COLOR_OUTPUT)
            .also { r ->
                r.setOnImageAvailableListener({ came(it) }, thread)
                reader = r
            }
        val out = renderer ?: HardwareRenderer().also {
            node.setPosition(0, 0, w, h)
            it.isOpaque = false
            it.setSurface(from.surface)
            it.setContentRoot(node)
            it.start()
            renderer = it
        }
        val c = node.beginRecording(w, h)
        c.scale(scale, scale)
        draw(c)
        node.endRecording()
        out.createRenderRequest().syncAndDraw()
        // It should be there in a few milliseconds; whatever happened to it, the next one is not held up by it
        main.postDelayed({ if (taking && turn == mine) next() }, 500)
    }

    private fun next() {
        taking = false
        if (again) take()
    }

    private fun came(from: ImageReader) {
        val image = runCatching { from.acquireNextImage() }.getOrNull() ?: return
        val made = runCatching { image.hardwareBuffer?.use { Bitmap.wrapHardwareBuffer(it, ColorSpace.get(ColorSpace.Named.SRGB)) } }
            .onFailure { Log.w("ControlTogether", "live: no picture of a web page: $it") }.getOrNull()
        main.post {
            if (closed || from !== reader || made == null) {
                made?.recycle()
                image.close()
            } else {
                before?.leave()
                before = newest
                newest = Shot(image, made)
                onNew()
            }
            // Not before the windows have it: then the one before it is not needed any more
            if (from === reader) main.postDelayed({ if (from === reader) next() }, 4)
        }
    }

    private fun drop() {
        renderer?.destroy()
        renderer = null
        reader?.close()
        reader = null
        taking = false
        again = false
    }

    fun close() {
        closed = true
        drop()
        node.discardDisplayList()
        before?.leave()
        newest?.leave()
        before = null
        newest = null
    }

    companion object {
        private val main = Handler(Looper.getMainLooper())
        /** Beside the main thread, for all pages. */
        private val thread = Handler(HandlerThread("ct-live-page-film").apply { start() }.looper)
    }
}
