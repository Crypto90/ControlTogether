// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The game picture through the graphics chip, for the Quality presets "High quality" and
// "HQ + spatial" and for Smoother motion's "Blend pictures" (ui/GameVideo.kt chooses this way or
// the plain one).
//
// "HQ + spatial" is AMD FidelityFX Super Resolution 1 (EASU, edge-adaptive upscaling, then RCAS,
// sharpening), as the page has it in web/js/upscale.js, a port of FidelityFX FSR 1.0.2 (ffx_fsr1.h):
//
//   Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software
//   and associated documentation files (the "Software"), to deal in the Software without
//   restriction, including without limitation the rights to use, copy, modify, merge, publish,
//   distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
//   Software is furnished to do so, subject to the following conditions: The above copyright
//   notice and this permission notice shall be included in all copies or substantial portions of
//   the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
//   PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
//   LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
//   OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
//   DEALINGS IN THE SOFTWARE.
package net.gamernova.controltogether

import android.graphics.SurfaceTexture
import android.hardware.DataSpace
import android.opengl.EGL14
import android.opengl.EGLConfig
import android.opengl.EGLContext
import android.opengl.EGLDisplay
import android.opengl.EGLExt
import android.opengl.EGLSurface
import android.opengl.GLES11Ext
import android.opengl.GLES20
import android.opengl.GLES30
import android.os.Build
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.util.Log
import android.view.Choreographer
import android.view.Surface
import net.gamernova.controltogether.ui.shownBox
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min

/**
 * How the picture is to be shown (GameVideo's choices), with the picture's size as it comes now
 * and the screen's refreshes a second.
 */
data class VideoLook(
    /** "fit", "zoom" or "stretch". */
    val fit: String,
    /** Zoom's amount, -1..4 (the page's zoomScale). */
    val zoom: Float,
    /** 0 Default, 1 High quality, 2 HQ + spatial. */
    val quality: Int,
    /** 0 Off, 1 Blend pictures. */
    val smooth: Int,
    val width: Int,
    val height: Int,
    val refreshHz: Float,
    /** Blend with: 0 Oversample, 1 Hermite, 2 Linear, 3 Cubic. */
    val blend: Int = 0,
)

/**
 * Blend with's weights for the newest picture, the one before and the one before that (the
 * desktop's frame mixers, without waiting for a later picture), and whether they still change:
 *  - Oversample: the newest by how much of a refresh it has been there
 *  - Hermite, Linear: by how much of a picture's time it has been there (t), smoothed or straight
 *  - Cubic (a B-spline over two pictures' time): the three newest by their distance to t,
 *    the share of the picture still to come left out
 */
internal fun mixWeights(blend: Int, sinceNs: Double, refreshNs: Double, periodNs: Double, pictures: Int): Pair<FloatArray, Boolean> {
    if (pictures < 2) return Pair(floatArrayOf(1f, 0f, 0f), false)
    if (blend !in 1..3) {
        val a = (sinceNs / refreshNs).coerceIn(0.0, 1.0)
        return Pair(floatArrayOf(a.toFloat(), (1 - a).toFloat(), 0f), a < 1.0)
    }
    val t = (sinceNs / periodNs).coerceIn(0.0, 1.0)
    val changing = t < 1.0
    return when (blend) {
        1 -> {
            val a = t * t * (3 - 2 * t)
            Pair(floatArrayOf(a.toFloat(), (1 - a).toFloat(), 0f), changing)
        }
        2 -> Pair(floatArrayOf(t.toFloat(), (1 - t).toFloat(), 0f), changing)
        else -> {
            fun k(x: Double): Double = when {
                x < 1.0 -> (3 * x * x * x - 6 * x * x + 4) / 6
                x < 2.0 -> (2 - x).let { it * it * it } / 6
                else -> 0.0
            }
            val n = k(1 - t)
            val p = k(t)
            val p2 = if (pictures >= 3) k(1 + t) else 0.0
            val sum = n + p + p2
            Pair(floatArrayOf((n / sum).toFloat(), (p / sum).toFloat(), (p2 / sum).toFloat()), changing)
        }
    }
}

/**
 * The decoder draws each picture onto a SurfaceTexture of ours ([onSurface] hands its Surface
 * over, on the main thread); the picture is copied as it comes into a picture of its own size,
 * and each draw puts it on the screen where GameVideo's fit, zoom or stretch place it:
 *  - Default: as the screen's own scaling would (bilinear), for Blend pictures alone
 *  - High quality: a sharp bicubic scaler (Catmull-Rom)
 *  - HQ + spatial: FSR 1's EASU into a picture of the part on the screen, then RCAS onto the
 *    screen, when the picture is shown larger than it comes; else as High quality
 *  - Blend pictures: the newest two pictures kept with the time each came, and at each of the
 *    screen's refreshes mixed by how long the newest has been there (libplacebo's oversampling:
 *    nothing waits for a later picture, so almost no delay)
 * All of it on a thread of its own with OpenGL ES 3. Whatever goes wrong (no ES 3, a shader the
 * driver refuses, an HDR picture) is logged and [onFail] is called once on the main thread: the
 * caller shows the picture the plain way from then on.
 */
class GlVideo(private val onSurface: (Surface) -> Unit, private val onFail: () -> Unit) {
    private val thread = HandlerThread("ct-video-gl").also { it.start() }
    private val gl = Handler(thread.looper)
    private val main = Handler(Looper.getMainLooper())
    @Volatile private var stopped = false

    // ---- the main thread's side

    /** The view's surface is there: the drawing starts on it. */
    fun start(window: Surface, look: VideoLook?) {
        gl.post {
            this.look = look
            setup(window)
        }
    }

    /** Another way to show it, or the view's size changed: drawn again. */
    fun update(look: VideoLook) {
        gl.post {
            if (stopped) return@post
            this.look = look
            redraw()
        }
    }

    /**
     * The view's surface goes: the drawing stops and lets go of it before this returns (the
     * caller has taken the decoder off our SurfaceTexture first).
     */
    fun stop() {
        if (stopped) return
        stopped = true
        val done = CountDownLatch(1)
        val posted = gl.post {
            runCatching { teardown() }.onFailure { Log.w(TAG, "picture: letting go of the graphics chip: $it") }
            done.countDown()
        }
        if (posted) runCatching { done.await(1, TimeUnit.SECONDS) }
        thread.quitSafely()
    }

    // ---- the drawing thread's own

    private var look: VideoLook? = null
    private var failed = false
    private var swapFailed = false

    private var display: EGLDisplay = EGL14.EGL_NO_DISPLAY
    private var context: EGLContext = EGL14.EGL_NO_CONTEXT
    private var window: EGLSurface = EGL14.EGL_NO_SURFACE
    private var texture: SurfaceTexture? = null
    private var surface: Surface? = null
    private var choreographer: Choreographer? = null

    private lateinit var copyProgram: Program
    private lateinit var blendProgram: Program
    private lateinit var bilinear: Program
    private lateinit var bicubic: Program
    private lateinit var easu: Program
    private lateinit var rcas: Program
    private var external = 0
    private var fbo = 0
    private var maxSide = 4096
    private val matrix = FloatArray(16)

    // The three newest pictures as they came (ring[cur] the newest) and when each came; how long
    // a picture lasts, on average (Blend with's Hermite, Linear and Cubic go by it)
    private val ring = IntArray(3)
    private var ringW = 0
    private var ringH = 0
    private var cur = 0
    private var frames = 0
    private val arrived = LongArray(3)
    private var periodNs = 0.0
    // Blend pictures' mix of the two, and EASU's picture of the part on the screen
    private var blend = 0
    private var mid = 0
    private var midW = 0
    private var midH = 0

    // Blend pictures: drawn at the screen's refreshes while a new picture is still being mixed in
    private var vsyncWaiting = false
    private var dirty = false
    private var blending = false
    private val vsync = Choreographer.FrameCallback {
        vsyncWaiting = false
        if (stopped || failed) return@FrameCallback
        if (dirty || blending) {
            dirty = false
            safely("drawing") { draw() }
        }
        if (blending) nextVsync()
    }

    private fun nextVsync() {
        if (vsyncWaiting) return
        val c = choreographer ?: return
        vsyncWaiting = true
        c.postFrameCallback(vsync)
    }

    private fun redraw() {
        val l = look ?: return
        if (failed || window == EGL14.EGL_NO_SURFACE) return
        if (l.smooth == 1) {
            dirty = true
            nextVsync()
        } else {
            safely("drawing") { draw() }
        }
    }

    private inline fun safely(what: String, block: () -> Unit) {
        try {
            block()
        } catch (e: Throwable) {
            fail("$what: $e")
        }
    }

    private fun fail(why: String) {
        if (failed || stopped) return
        failed = true
        Log.w(TAG, "picture: shown the plain way from now on ($why)")
        main.post { if (!stopped) onFail() }
    }

    private fun setup(out: Surface) {
        if (stopped) return
        safely("setting up") {
            display = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY)
            if (display == EGL14.EGL_NO_DISPLAY) throw IllegalStateException("no EGL display")
            val version = IntArray(2)
            if (!EGL14.eglInitialize(display, version, 0, version, 1)) throw IllegalStateException("EGL not started")
            val attributes = intArrayOf(
                EGL14.EGL_RED_SIZE, 8, EGL14.EGL_GREEN_SIZE, 8, EGL14.EGL_BLUE_SIZE, 8, EGL14.EGL_ALPHA_SIZE, 8,
                EGL14.EGL_RENDERABLE_TYPE, EGLExt.EGL_OPENGL_ES3_BIT_KHR,
                EGL14.EGL_SURFACE_TYPE, EGL14.EGL_WINDOW_BIT,
                EGL14.EGL_NONE,
            )
            val configs = arrayOfNulls<EGLConfig>(1)
            val count = IntArray(1)
            if (!EGL14.eglChooseConfig(display, attributes, 0, configs, 0, 1, count, 0) || count[0] < 1)
                throw IllegalStateException("no OpenGL ES 3 here")
            val config = configs[0] ?: throw IllegalStateException("no OpenGL ES 3 here")
            context = EGL14.eglCreateContext(display, config, EGL14.EGL_NO_CONTEXT, intArrayOf(EGL14.EGL_CONTEXT_CLIENT_VERSION, 3, EGL14.EGL_NONE), 0)
            if (context == EGL14.EGL_NO_CONTEXT) throw IllegalStateException("no OpenGL ES 3 context (0x${Integer.toHexString(EGL14.eglGetError())})")
            window = EGL14.eglCreateWindowSurface(display, config, out, intArrayOf(EGL14.EGL_NONE), 0)
            if (window == EGL14.EGL_NO_SURFACE) throw IllegalStateException("the view's surface not taken (0x${Integer.toHexString(EGL14.eglGetError())})")
            if (!EGL14.eglMakeCurrent(display, window, window, context)) throw IllegalStateException("EGL not current")

            copyProgram = program(COPY_VERTEX, COPY)
            blendProgram = program(VERTEX, BLEND)
            bilinear = program(VERTEX, BILINEAR)
            bicubic = program(VERTEX, BICUBIC)
            easu = program(VERTEX, COMMON + EASU)
            rcas = program(VERTEX, COMMON + RCAS)

            // One triangle that covers whatever is drawn into
            val corners = floatArrayOf(-1f, -1f, 3f, -1f, -1f, 3f)
            val data = ByteBuffer.allocateDirect(corners.size * 4).order(ByteOrder.nativeOrder()).asFloatBuffer()
            data.put(corners)
            data.position(0)
            val ids = IntArray(1)
            GLES20.glGenBuffers(1, ids, 0)
            GLES20.glBindBuffer(GLES20.GL_ARRAY_BUFFER, ids[0])
            GLES20.glBufferData(GLES20.GL_ARRAY_BUFFER, corners.size * 4, data, GLES20.GL_STATIC_DRAW)
            GLES20.glEnableVertexAttribArray(0)
            GLES20.glVertexAttribPointer(0, 2, GLES20.GL_FLOAT, false, 0, 0)
            GLES20.glDisable(GLES20.GL_DITHER)
            GLES20.glDisable(GLES20.GL_BLEND)

            GLES20.glGenFramebuffers(1, ids, 0)
            fbo = ids[0]
            val most = IntArray(1)
            GLES20.glGetIntegerv(GLES20.GL_MAX_TEXTURE_SIZE, most, 0)
            maxSide = most[0].coerceIn(2048, 8192)

            // What the decoder draws onto
            GLES20.glGenTextures(1, ids, 0)
            external = ids[0]
            GLES20.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, external)
            GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_MIN_FILTER, GLES20.GL_LINEAR)
            GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_MAG_FILTER, GLES20.GL_LINEAR)
            GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_WRAP_S, GLES20.GL_CLAMP_TO_EDGE)
            GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_WRAP_T, GLES20.GL_CLAMP_TO_EDGE)
            checkGl("setting up")

            val st = SurfaceTexture(external)
            st.setOnFrameAvailableListener({ onFrame() }, gl)
            val s = Surface(st)
            texture = st
            surface = s
            choreographer = Choreographer.getInstance()
            // Black until the first picture
            draw()
            main.post { if (!stopped && !failed) onSurface(s) }
        }
    }

    private fun teardown() {
        choreographer?.removeFrameCallback(vsync)
        choreographer = null
        texture?.setOnFrameAvailableListener(null)
        surface?.release()
        surface = null
        texture?.release()
        texture = null
        if (display != EGL14.EGL_NO_DISPLAY) {
            // The textures, buffers and programs go with the context
            EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT)
            if (window != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(display, window)
            if (context != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(display, context)
            EGL14.eglReleaseThread()
        }
        window = EGL14.EGL_NO_SURFACE
        context = EGL14.EGL_NO_CONTEXT
        display = EGL14.EGL_NO_DISPLAY
    }

    /** A picture from the decoder: copied, then drawn at once (or at the next refresh, when blending). */
    private fun onFrame() {
        val st = texture ?: return
        if (stopped) return
        safely("a picture") {
            st.updateTexImage()
            if (failed) return@safely
            // An HDR picture would look washed out this way: the plain way shows it as HDR
            if (Build.VERSION.SDK_INT >= 33 && hdr(st.dataSpace)) {
                fail("an HDR picture")
                return@safely
            }
            val l = look ?: return@safely
            st.getTransformMatrix(matrix)
            copy(l)
            if (l.smooth == 1) {
                dirty = true
                nextVsync()
            } else {
                draw()
            }
        }
    }

    private fun hdr(dataSpace: Int): Boolean {
        if (Build.VERSION.SDK_INT < 33) return false
        val transfer = DataSpace.getTransfer(dataSpace)
        return transfer == DataSpace.TRANSFER_ST2084 || transfer == DataSpace.TRANSFER_HLG
    }

    /** The decoder's picture into the newer of our two, at the size it comes (within what the chip takes). */
    private fun copy(l: VideoLook) {
        var w = l.width.coerceAtLeast(1)
        var h = l.height.coerceAtLeast(1)
        if (w > maxSide || h > maxSide) {
            val s = min(maxSide.toFloat() / w, maxSide.toFloat() / h)
            w = max(1, (w * s).toInt())
            h = max(1, (h * s).toInt())
        }
        if (w != ringW || h != ringH || ring[0] == 0) {
            dropTexture(ring[0])
            dropTexture(ring[1])
            dropTexture(ring[2])
            dropTexture(blend)
            ring[0] = 0
            ring[1] = 0
            ring[2] = 0
            blend = 0
            frames = 0
            periodNs = 0.0
            ring[0] = newTexture(w, h, GLES20.GL_LINEAR)
            ring[1] = newTexture(w, h, GLES20.GL_LINEAR)
            ring[2] = newTexture(w, h, GLES20.GL_LINEAR)
            ringW = w
            ringH = h
        }
        val next = if (frames == 0) 0 else (cur + 1) % 3
        drawInto(ring[next], ringW, ringH)
        GLES20.glUseProgram(copyProgram.id)
        GLES20.glActiveTexture(GLES20.GL_TEXTURE0)
        GLES20.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, external)
        GLES20.glUniform1i(copyProgram.at("frame"), 0)
        GLES20.glUniformMatrix4fv(copyProgram.at("texMatrix"), 1, false, matrix, 0)
        GLES20.glDrawArrays(GLES20.GL_TRIANGLES, 0, 3)
        val now = System.nanoTime()
        if (frames > 0) {
            val gap = (now - arrived[cur]).toDouble().coerceIn(4e6, 100e6)
            periodNs = if (periodNs == 0.0) gap else periodNs * 0.9 + gap * 0.1
        }
        cur = next
        arrived[cur] = now
        if (frames < 3) frames++
    }

    private fun draw() {
        if (stopped || failed || window == EGL14.EGL_NO_SURFACE) return
        val l = look
        val size = IntArray(2)
        EGL14.eglQuerySurface(display, window, EGL14.EGL_WIDTH, size, 0)
        EGL14.eglQuerySurface(display, window, EGL14.EGL_HEIGHT, size, 1)
        val w = size[0]
        val h = size[1]
        // What is shown: the newest picture, or (Blend pictures) it mixed with the one before by
        // how much of a refresh it has been there
        var src = 0
        blending = false
        if (l != null && frames > 0) {
            src = ring[cur]
            if (l.smooth == 1 && frames >= 2) {
                val refresh = 1e9 / l.refreshHz.coerceIn(20f, 500f)
                val since = (System.nanoTime() - arrived[cur]).toDouble()
                val (wt, changing) = mixWeights(l.blend, since, refresh, if (periodNs > 0.0) periodNs else refresh, frames)
                if (wt[0] < 1f) {
                    if (blend == 0) blend = newTexture(ringW, ringH, GLES20.GL_LINEAR)
                    drawInto(blend, ringW, ringH)
                    GLES20.glUseProgram(blendProgram.id)
                    bind(0, ring[cur])
                    bind(1, ring[(cur + 2) % 3])
                    bind(2, ring[(cur + 1) % 3])
                    GLES20.glUniform1i(blendProgram.at("newest"), 0)
                    GLES20.glUniform1i(blendProgram.at("before"), 1)
                    GLES20.glUniform1i(blendProgram.at("earlier"), 2)
                    GLES20.glUniform3f(blendProgram.at("weights"), wt[0], wt[1], wt[2])
                    GLES20.glDrawArrays(GLES20.GL_TRIANGLES, 0, 3)
                    src = blend
                }
                blending = changing
            }
        }
        GLES20.glBindFramebuffer(GLES20.GL_FRAMEBUFFER, 0)
        GLES20.glViewport(0, 0, w, h)
        GLES20.glClearColor(0f, 0f, 0f, 1f)
        GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT)
        if (l != null && src != 0 && w > 0 && h > 0) scale(src, l, w, h)
        if (!EGL14.eglSwapBuffers(display, window) && !swapFailed) {
            // The view's surface going away: it is let go of in a moment
            swapFailed = true
            Log.w(TAG, "picture: not shown (0x${Integer.toHexString(EGL14.eglGetError())})")
        }
    }

    /** The picture onto the screen at its place there: only the part on the screen is worked out. */
    private fun scale(src: Int, l: VideoLook, w: Int, h: Int) {
        val box = shownBox(l.fit, l.zoom, w.toFloat(), h.toFloat(), ringW.toFloat(), ringH.toFloat())
        val ox = box[0]
        val ow = box[2]
        val oh = box[3]
        val oy = h - box[1] - oh // GL counts rows from the bottom
        val x0 = max(0, floor(ox).toInt())
        val y0 = max(0, floor(oy).toInt())
        val x1 = min(w, ceil(ox + ow).toInt())
        val y1 = min(h, ceil(oy + oh).toInt())
        if (x1 <= x0 || y1 <= y0 || ow <= 0f || oh <= 0f) return
        val vw = x1 - x0
        val vh = y1 - y0
        val larger = min(ow / ringW, oh / ringH) >= MIN_FACTOR
        if (l.quality == 2 && larger && vw <= maxSide && vh <= maxSide) {
            // EASU into a picture of the part on the screen...
            if (mid == 0 || midW != vw || midH != vh) {
                dropTexture(mid)
                mid = 0
                mid = newTexture(vw, vh, GLES20.GL_NEAREST)
                midW = vw
                midH = vh
            }
            drawInto(mid, vw, vh)
            GLES20.glUseProgram(easu.id)
            bind(0, src)
            GLES20.glUniform1i(easu.at("src"), 0)
            GLES20.glUniform2f(easu.at("outSize"), ow, oh)
            GLES20.glUniform2f(easu.at("outOrigin"), x0 - ox, y0 - oy)
            GLES20.glDrawArrays(GLES20.GL_TRIANGLES, 0, 3)
            // ...then RCAS onto the screen
            GLES20.glBindFramebuffer(GLES20.GL_FRAMEBUFFER, 0)
            GLES20.glViewport(x0, y0, vw, vh)
            GLES20.glUseProgram(rcas.id)
            bind(0, mid)
            GLES20.glUniform1i(rcas.at("src"), 0)
            GLES20.glUniform2i(rcas.at("origin"), x0, y0)
            GLES20.glUniform1f(rcas.at("sharpness"), SHARPNESS)
            GLES20.glDrawArrays(GLES20.GL_TRIANGLES, 0, 3)
        } else {
            val p = if (l.quality >= 1) bicubic else bilinear
            GLES20.glViewport(x0, y0, vw, vh)
            GLES20.glUseProgram(p.id)
            bind(0, src)
            GLES20.glUniform1i(p.at("src"), 0)
            GLES20.glUniform2f(p.at("outOrigin"), ox, oy)
            GLES20.glUniform2f(p.at("outSize"), ow, oh)
            GLES20.glDrawArrays(GLES20.GL_TRIANGLES, 0, 3)
        }
    }

    private fun drawInto(target: Int, w: Int, h: Int) {
        GLES20.glBindFramebuffer(GLES20.GL_FRAMEBUFFER, fbo)
        GLES20.glFramebufferTexture2D(GLES20.GL_FRAMEBUFFER, GLES20.GL_COLOR_ATTACHMENT0, GLES20.GL_TEXTURE_2D, target, 0)
        GLES20.glViewport(0, 0, w, h)
    }

    private fun bind(unit: Int, texture: Int) {
        GLES20.glActiveTexture(GLES20.GL_TEXTURE0 + unit)
        GLES20.glBindTexture(GLES20.GL_TEXTURE_2D, texture)
    }

    /** A picture of our own (8 bits a colour) that can be drawn into. */
    private fun newTexture(w: Int, h: Int, filter: Int): Int {
        val ids = IntArray(1)
        GLES20.glGenTextures(1, ids, 0)
        GLES20.glBindTexture(GLES20.GL_TEXTURE_2D, ids[0])
        GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_MIN_FILTER, filter)
        GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_MAG_FILTER, filter)
        GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_WRAP_S, GLES20.GL_CLAMP_TO_EDGE)
        GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_WRAP_T, GLES20.GL_CLAMP_TO_EDGE)
        GLES20.glTexImage2D(GLES20.GL_TEXTURE_2D, 0, GLES30.GL_RGBA8, w, h, 0, GLES20.GL_RGBA, GLES20.GL_UNSIGNED_BYTE, null)
        GLES20.glBindFramebuffer(GLES20.GL_FRAMEBUFFER, fbo)
        GLES20.glFramebufferTexture2D(GLES20.GL_FRAMEBUFFER, GLES20.GL_COLOR_ATTACHMENT0, GLES20.GL_TEXTURE_2D, ids[0], 0)
        val status = GLES20.glCheckFramebufferStatus(GLES20.GL_FRAMEBUFFER)
        if (status != GLES20.GL_FRAMEBUFFER_COMPLETE) {
            GLES20.glDeleteTextures(1, ids, 0)
            throw IllegalStateException("a picture of ${w}x$h cannot be drawn into (0x${Integer.toHexString(status)})")
        }
        checkGl("a picture of ${w}x$h")
        return ids[0]
    }

    private fun dropTexture(t: Int) {
        if (t != 0) GLES20.glDeleteTextures(1, intArrayOf(t), 0)
    }

    private fun checkGl(where: String) {
        val e = GLES20.glGetError()
        if (e != GLES20.GL_NO_ERROR) throw IllegalStateException("GL error 0x${Integer.toHexString(e)} ($where)")
    }

    private class Program(val id: Int) {
        private val places = HashMap<String, Int>()
        fun at(name: String): Int = places.getOrPut(name) { GLES20.glGetUniformLocation(id, name) }
    }

    private fun shader(type: Int, text: String): Int {
        val s = GLES20.glCreateShader(type)
        if (s == 0) throw IllegalStateException("no shader")
        GLES20.glShaderSource(s, text)
        GLES20.glCompileShader(s)
        val ok = IntArray(1)
        GLES20.glGetShaderiv(s, GLES20.GL_COMPILE_STATUS, ok, 0)
        if (ok[0] == 0) {
            val why = GLES20.glGetShaderInfoLog(s)
            GLES20.glDeleteShader(s)
            throw IllegalStateException("a shader not taken: $why")
        }
        return s
    }

    private fun program(vertex: String, fragment: String): Program {
        val v = shader(GLES20.GL_VERTEX_SHADER, vertex)
        val f = shader(GLES20.GL_FRAGMENT_SHADER, fragment)
        val p = GLES20.glCreateProgram()
        if (p == 0) throw IllegalStateException("no program")
        GLES20.glAttachShader(p, v)
        GLES20.glAttachShader(p, f)
        GLES20.glBindAttribLocation(p, 0, "pos")
        GLES20.glLinkProgram(p)
        // Kept by the program as long as it is there
        GLES20.glDeleteShader(v)
        GLES20.glDeleteShader(f)
        val ok = IntArray(1)
        GLES20.glGetProgramiv(p, GLES20.GL_LINK_STATUS, ok, 0)
        if (ok[0] == 0) {
            val why = GLES20.glGetProgramInfoLog(p)
            GLES20.glDeleteProgram(p)
            throw IllegalStateException("a program not linked: $why")
        }
        return Program(p)
    }

    private companion object {
        const val TAG = "ControlTogether"
        /** Below this the picture is about as large as it comes: HQ + spatial draws it as High quality. */
        const val MIN_FACTOR = 1.05f
        /** RCAS' sharpness: 0.2 stops below the most, as the page and the desktop app have it. */
        val SHARPNESS = Math.pow(2.0, -0.2).toFloat()

        // The decoder's picture as it is (an external texture, which needs the older shading language),
        // rows from the bottom as GL counts them
        const val COPY_VERTEX = """attribute vec2 pos;
uniform mat4 texMatrix;
varying vec2 tc;
void main() {
  gl_Position = vec4(pos, 0.0, 1.0);
  tc = (texMatrix * vec4(pos * 0.5 + 0.5, 0.0, 1.0)).xy;
}
"""
        const val COPY = """#extension GL_OES_EGL_image_external : require
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform samplerExternalOES frame;
varying vec2 tc;
void main() {
  gl_FragColor = vec4(texture2D(frame, tc).rgb, 1.0);
}
"""

        const val VERTEX = """#version 300 es
in vec2 pos;
void main() {
  gl_Position = vec4(pos, 0.0, 1.0);
}
"""

        // Blend pictures: the three newest mixed by Blend with's weights (the earliest only where it counts)
        const val BLEND = """#version 300 es
precision highp float;
uniform highp sampler2D newest;
uniform highp sampler2D before;
uniform highp sampler2D earlier;
uniform vec3 weights;
out vec4 color;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy);
  vec3 c = texelFetch(newest, p, 0).rgb * weights.x + texelFetch(before, p, 0).rgb * weights.y;
  if (weights.z > 0.0) c += texelFetch(earlier, p, 0).rgb * weights.z;
  color = vec4(c, 1.0);
}
"""

        // The picture at outOrigin, outSize on the screen (both in the screen's pixels, from its bottom left)
        const val BILINEAR = """#version 300 es
precision highp float;
uniform highp sampler2D src;
uniform vec2 outOrigin;
uniform vec2 outSize;
out vec4 color;
void main() {
  color = vec4(texture(src, (gl_FragCoord.xy - outOrigin) / outSize).rgb, 1.0);
}
"""

        // High quality: Catmull-Rom over the four texels around each way, the middle two of each
        // row and column in one bilinear fetch (their weights are both positive), so nine fetches
        const val BICUBIC = """#version 300 es
precision highp float;
uniform highp sampler2D src;
uniform vec2 outOrigin;
uniform vec2 outSize;
out vec4 color;
void main() {
  vec2 size = vec2(textureSize(src, 0));
  vec2 p = (gl_FragCoord.xy - outOrigin) / outSize * size;
  // The texel centre at or before the point, and how far past it the point is
  vec2 c1 = floor(p - 0.5) + 0.5;
  vec2 t = p - c1;
  vec2 t2 = t * t;
  vec2 t3 = t2 * t;
  vec2 w0 = -0.5 * t3 + t2 - 0.5 * t;
  vec2 w1 = 1.5 * t3 - 2.5 * t2 + 1.0;
  vec2 w2 = -1.5 * t3 + 2.0 * t2 + 0.5 * t;
  vec2 w3 = 0.5 * t3 - 0.5 * t2;
  vec2 w12 = w1 + w2;
  vec2 a = (c1 - 1.0) / size;
  vec2 b = (c1 + w2 / w12) / size;
  vec2 c = (c1 + 2.0) / size;
  vec3 r0 = texture(src, vec2(a.x, a.y)).rgb * w0.x + texture(src, vec2(b.x, a.y)).rgb * w12.x + texture(src, vec2(c.x, a.y)).rgb * w3.x;
  vec3 r1 = texture(src, vec2(a.x, b.y)).rgb * w0.x + texture(src, vec2(b.x, b.y)).rgb * w12.x + texture(src, vec2(c.x, b.y)).rgb * w3.x;
  vec3 r2 = texture(src, vec2(a.x, c.y)).rgb * w0.x + texture(src, vec2(b.x, c.y)).rgb * w12.x + texture(src, vec2(c.x, c.y)).rgb * w3.x;
  color = vec4(clamp(r0 * w0.y + r1 * w12.y + r2 * w3.y, 0.0, 1.0), 1.0);
}
"""

        // FSR 1, as web/js/upscale.js has it: both passes read whole texels (texelFetch)
        const val COMMON = """#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D src;
out vec4 color;

float APrxLoRcpF1(float a) { return uintBitsToFloat(uint(0x7ef07ebb) - floatBitsToUint(a)); }
float APrxLoRsqF1(float a) { return uintBitsToFloat(uint(0x5f347d74) - (floatBitsToUint(a) >> uint(1))); }
float APrxMedRcpF1(float a) { float b = uintBitsToFloat(uint(0x7ef19fff) - floatBitsToUint(a)); return b * (-b * a + 2.0); }
float AMin3F1(float x, float y, float z) { return min(x, min(y, z)); }
float AMax3F1(float x, float y, float z) { return max(x, max(y, z)); }
vec3 AMin3F3(vec3 x, vec3 y, vec3 z) { return min(x, min(y, z)); }
vec3 AMax3F3(vec3 x, vec3 y, vec3 z) { return max(x, max(y, z)); }
// Luma times 2, as FSR's analysis takes it
float L(vec3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }
"""

        // EASU: the part of the enlarged picture that is on the screen. The whole picture would be
        // outSize large; this part starts outOrigin from its corner (all in the screen's pixels)
        const val EASU = """
uniform vec2 outSize;
uniform vec2 outOrigin;
vec3 at(ivec2 p, ivec2 last) { return texelFetch(src, clamp(p, ivec2(0), last), 0).rgb; }

void FsrEasuTap(inout vec3 aC, inout float aW, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c) {
  vec2 v;
  v.x = (off.x * ( dir.x)) + (off.y * dir.y);
  v.y = (off.x * (-dir.y)) + (off.y * dir.x);
  v *= len;
  float d2 = min(v.x * v.x + v.y * v.y, clp);
  float wB = (2.0 / 5.0) * d2 + -1.0;
  float wA = lob * d2 + -1.0;
  wB *= wB;
  wA *= wA;
  wB = (25.0 / 16.0) * wB + (-(25.0 / 16.0 - 1.0));
  float w = wB * wA;
  aC += c * w;
  aW += w;
}

void FsrEasuSet(inout vec2 dir, inout float len, float w, float lA, float lB, float lC, float lD, float lE) {
  float dc = lD - lC;
  float cb = lC - lB;
  float lenX = APrxLoRcpF1(max(abs(dc), abs(cb)));
  float dirX = lD - lB;
  lenX = clamp(abs(dirX) * lenX, 0.0, 1.0);
  lenX *= lenX;
  float ec = lE - lC;
  float ca = lC - lA;
  float lenY = APrxLoRcpF1(max(abs(ec), abs(ca)));
  float dirY = lE - lA;
  lenY = clamp(abs(dirY) * lenY, 0.0, 1.0);
  lenY *= lenY;
  dir += vec2(dirX, dirY) * w;
  len += (lenX + lenY) * w;
}

void main() {
  ivec2 size = textureSize(src, 0);
  ivec2 last = size - 1;
  // The output pixel's centre in the picture's texels; F is the texel before it each way
  vec2 pp = (gl_FragCoord.xy + outOrigin) * vec2(size) / outSize - vec2(0.5);
  vec2 fp = floor(pp);
  pp -= fp;
  ivec2 f0 = ivec2(fp);
  //    b c
  //  e f g h
  //  i j k l
  //    n o
  vec3 b = at(f0 + ivec2(0, -1), last), c = at(f0 + ivec2(1, -1), last);
  vec3 e = at(f0 + ivec2(-1, 0), last), f = at(f0, last), g = at(f0 + ivec2(1, 0), last), h = at(f0 + ivec2(2, 0), last);
  vec3 i = at(f0 + ivec2(-1, 1), last), j = at(f0 + ivec2(0, 1), last), k = at(f0 + ivec2(1, 1), last), l = at(f0 + ivec2(2, 1), last);
  vec3 n = at(f0 + ivec2(0, 2), last), oo = at(f0 + ivec2(1, 2), last);
  float bL = L(b), cL = L(c), eL = L(e), fL = L(f), gL = L(g), hL = L(h);
  float iL = L(i), jL = L(j), kL = L(k), lL = L(l), nL = L(n), oL = L(oo);

  // Direction and length, for the bilinear weights of f, g, j, k
  vec2 dir = vec2(0.0);
  float len = 0.0;
  FsrEasuSet(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
  FsrEasuSet(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
  FsrEasuSet(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
  FsrEasuSet(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);

  vec2 dir2 = dir * dir;
  float dirR = dir2.x + dir2.y;
  bool zro = dirR < (1.0 / 32768.0);
  dirR = APrxLoRsqF1(dirR);
  dirR = zro ? 1.0 : dirR;
  dir.x = zro ? 1.0 : dir.x;
  dir *= vec2(dirR);
  len = len * 0.5;
  len *= len;
  float stretch = (dir.x * dir.x + dir.y * dir.y) * APrxLoRcpF1(max(abs(dir.x), abs(dir.y)));
  vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 + -0.5 * len);
  float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
  float clp = APrxLoRcpF1(lob);

  vec3 aC = vec3(0.0);
  float aW = 0.0;
  FsrEasuTap(aC, aW, vec2( 0.0, -1.0) - pp, dir, len2, lob, clp, b);
  FsrEasuTap(aC, aW, vec2( 1.0, -1.0) - pp, dir, len2, lob, clp, c);
  FsrEasuTap(aC, aW, vec2(-1.0,  1.0) - pp, dir, len2, lob, clp, i);
  FsrEasuTap(aC, aW, vec2( 0.0,  1.0) - pp, dir, len2, lob, clp, j);
  FsrEasuTap(aC, aW, vec2( 0.0,  0.0) - pp, dir, len2, lob, clp, f);
  FsrEasuTap(aC, aW, vec2(-1.0,  0.0) - pp, dir, len2, lob, clp, e);
  FsrEasuTap(aC, aW, vec2( 1.0,  1.0) - pp, dir, len2, lob, clp, k);
  FsrEasuTap(aC, aW, vec2( 2.0,  1.0) - pp, dir, len2, lob, clp, l);
  FsrEasuTap(aC, aW, vec2( 2.0,  0.0) - pp, dir, len2, lob, clp, h);
  FsrEasuTap(aC, aW, vec2( 1.0,  0.0) - pp, dir, len2, lob, clp, g);
  FsrEasuTap(aC, aW, vec2( 1.0,  2.0) - pp, dir, len2, lob, clp, oo);
  FsrEasuTap(aC, aW, vec2( 0.0,  2.0) - pp, dir, len2, lob, clp, n);

  // Normalise, and no ringing beyond the four nearest texels
  vec3 min4 = min(AMin3F3(f, g, j), k);
  vec3 max4 = max(AMax3F3(f, g, j), k);
  color = vec4(clamp(aC / aW, min4, max4), 1.0);
}
"""

        // RCAS: EASU's picture sharpened onto the screen, where it starts at `origin`
        const val RCAS = """
uniform float sharpness;
uniform ivec2 origin;
void main() {
  ivec2 size = textureSize(src, 0);
  ivec2 last = size - 1;
  ivec2 p = ivec2(gl_FragCoord.xy) - origin;
  //    b
  //  d e f
  //    h
  vec3 b = texelFetch(src, clamp(p + ivec2(0, -1), ivec2(0), last), 0).rgb;
  vec3 d = texelFetch(src, clamp(p + ivec2(-1, 0), ivec2(0), last), 0).rgb;
  vec3 e = texelFetch(src, clamp(p, ivec2(0), last), 0).rgb;
  vec3 f = texelFetch(src, clamp(p + ivec2(1, 0), ivec2(0), last), 0).rgb;
  vec3 h = texelFetch(src, clamp(p + ivec2(0, 1), ivec2(0), last), 0).rgb;
  float bL = L(b), dL = L(d), eL = L(e), fL = L(f), hL = L(h);
  // Less sharpening where it is noisy
  float nz = 0.25 * bL + 0.25 * dL + 0.25 * fL + 0.25 * hL - eL;
  nz = clamp(abs(nz) * APrxMedRcpF1(AMax3F1(AMax3F1(bL, dL, eL), fL, hL) - AMin3F1(AMin3F1(bL, dL, eL), fL, hL)), 0.0, 1.0);
  nz = -0.5 * nz + 1.0;
  // Min and max of the ring, and how far the lobe may go before it clips
  vec3 mn4 = min(AMin3F3(b, d, f), h);
  vec3 mx4 = max(AMax3F3(b, d, f), h);
  vec2 peakC = vec2(1.0, -4.0);
  // (kept off 0: all black or all white around would divide 0 by 0, which GLSL leaves open)
  vec3 hitMin = min(mn4, e) / (4.0 * max(mx4, vec3(1e-5)));
  vec3 hitMax = (peakC.x - max(mx4, e)) / min(4.0 * mn4 + peakC.y, vec3(-1e-5));
  vec3 lobeRGB = max(-hitMin, hitMax);
  float lobe = max(-(0.25 - (1.0 / 16.0)), min(AMax3F1(lobeRGB.r, lobeRGB.g, lobeRGB.b), 0.0)) * sharpness;
  lobe *= nz;
  float rcpL = APrxMedRcpF1(4.0 * lobe + 1.0);
  color = vec4(clamp((lobe * b + lobe * d + lobe * h + lobe * f + e) * rcpL, 0.0, 1.0), 1.0);
}
"""
    }
}
