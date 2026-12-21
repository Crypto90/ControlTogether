// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.graphics.Bitmap
import android.graphics.SurfaceTexture
import android.opengl.EGL14
import android.opengl.EGLConfig
import android.opengl.EGLContext
import android.opengl.EGLDisplay
import android.opengl.EGLSurface
import android.opengl.GLES20
import android.os.Handler
import android.os.HandlerThread
import android.util.Log
import android.view.Surface
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

/**
 * The game picture for the live stream: decoded once more on this device (cpp/live_jni.cpp's Game, onto the texture
 * here), however many pictures the stream has, and drawn from that texture into each of them at its place (the core's
 * ct_live_gl_draw: whole in the wide one, where its page says in the upright one, with a blurred copy behind). Each
 * picture gives a surface (LivePicture's TextureView); all the drawing happens on one thread with one OpenGL context.
 */
internal class LiveGame {
    /** One of the stream's pictures: what is drawn into, and when last. */
    private class Out(val surface: EGLSurface, val width: Int, val height: Int, fps: Int) {
        /** The stream's own rate is enough, whatever the game's; a little less, for pictures that come unevenly. */
        val gap = 1_000_000_000L / fps - 4_000_000L
        var drawn = 0L
    }

    private val thread = HandlerThread("ct-live-game").apply { start() }
    private val handler = Handler(thread.looper)
    private var display: EGLDisplay = EGL14.EGL_NO_DISPLAY
    private var context: EGLContext = EGL14.EGL_NO_CONTEXT
    private var config: EGLConfig? = null
    /** A pixel that nobody sees: the context is current on it between the drawings. */
    private var hold: EGLSurface = EGL14.EGL_NO_SURFACE
    private var gl = 0L
    private var texture = 0
    private var frames: SurfaceTexture? = null
    private var surface: Surface? = null
    private val matrix = FloatArray(16)
    /** A picture of the game is in the texture. */
    private var had = false
    private val outs = arrayOfNulls<Out>(LiveNative.SHAPES)
    private val places = Array(LiveNative.SHAPES) { LiveNative.gamePlace(it) }
    private val covered = BooleanArray(LiveNative.SHAPES)

    /** Everything made and the decoder on its way; false where this device's OpenGL cannot. */
    fun start(): Boolean {
        val ok = sync(false) {
            runCatching { make() }.onFailure { Log.w("ControlTogether", "live: no OpenGL for the game picture: $it") }.isSuccess
        }
        if (ok) LiveNative.gameSurface(surface)
        return ok
    }

    fun stop() {
        LiveNative.gameSurface(null)
        sync(Unit) {
            frames?.setOnFrameAvailableListener(null)
            outs.indices.forEach(::drop)
            if (gl != 0L) LiveNative.glFree(gl)
            gl = 0
            surface?.release()
            surface = null
            frames?.release()
            frames = null
            if (display != EGL14.EGL_NO_DISPLAY) {
                EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT)
                if (hold != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(display, hold)
                if (context != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(display, context)
                EGL14.eglReleaseThread()
                // Not eglTerminate(): the display connection is the whole app's
            }
            display = EGL14.EGL_NO_DISPLAY
        }
        thread.quitSafely()
    }

    /** This picture's surface is there: the game goes into it from now on. */
    fun add(shape: Int, to: Surface, width: Int, height: Int, fps: Int) = sync(Unit) {
        drop(shape)
        if (display == EGL14.EGL_NO_DISPLAY) return@sync
        val s = runCatching { EGL14.eglCreateWindowSurface(display, config, to, intArrayOf(EGL14.EGL_NONE), 0) }.getOrNull()
        if (s == null || s == EGL14.EGL_NO_SURFACE) {
            Log.w("ControlTogether", "live: the game cannot be drawn into the ${if (shape == LiveNative.UPRIGHT) "upright" else "wide"} picture")
            return@sync
        }
        outs[shape] = Out(s, width, height, fps)
        draw(shape)
    }

    /** Its surface goes: nothing is drawn into it any more when this returns. */
    fun remove(shape: Int) = sync(Unit) { drop(shape) }

    /** Where the game goes in this picture (LiveNative.gamePlace's nine numbers). */
    fun place(shape: Int, place: FloatArray) {
        handler.post {
            if (places[shape].contentEquals(place)) return@post
            places[shape] = place
            draw(shape)
        }
    }

    /** A scene covers the game in this picture: it is not drawn meanwhile. */
    fun cover(shape: Int, on: Boolean) {
        handler.post {
            if (covered[shape] == on) return@post
            covered[shape] = on
            if (!on) draw(shape)
        }
    }

    /** All of the game as a JPEG, 640 x 360, black where the shapes differ; null before it came. */
    fun still(done: (ByteArray?) -> Unit) {
        handler.post {
            val rgba = if (had && current(hold)) LiveNative.glStill(gl, texture, matrix, 640, 360) else null
            if (rgba == null) return@post done(null)
            thread(name = "ct-live-still") {
                val picture = Bitmap.createBitmap(640, 360, Bitmap.Config.ARGB_8888)
                picture.copyPixelsFromBuffer(ByteBuffer.wrap(rgba))
                val jpeg = ByteArrayOutputStream().also { picture.compress(Bitmap.CompressFormat.JPEG, 80, it) }.toByteArray()
                picture.recycle()
                done(jpeg)
            }
        }
    }

    // ---- on the thread

    private fun make() {
        display = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY)
        val version = IntArray(2)
        check(EGL14.eglInitialize(display, version, 0, version, 1)) { "no display" }
        val configs = arrayOfNulls<EGLConfig>(1)
        val count = IntArray(1)
        val want = intArrayOf(
            EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT, EGL14.EGL_SURFACE_TYPE, EGL14.EGL_WINDOW_BIT or EGL14.EGL_PBUFFER_BIT,
            EGL14.EGL_RED_SIZE, 8, EGL14.EGL_GREEN_SIZE, 8, EGL14.EGL_BLUE_SIZE, 8, EGL14.EGL_NONE,
        )
        check(EGL14.eglChooseConfig(display, want, 0, configs, 0, 1, count, 0) && count[0] > 0) { "no config" }
        config = configs[0]
        context = EGL14.eglCreateContext(display, config, EGL14.EGL_NO_CONTEXT, intArrayOf(EGL14.EGL_CONTEXT_CLIENT_VERSION, 2, EGL14.EGL_NONE), 0)
        check(context != EGL14.EGL_NO_CONTEXT) { "no context" }
        hold = EGL14.eglCreatePbufferSurface(display, config, intArrayOf(EGL14.EGL_WIDTH, 1, EGL14.EGL_HEIGHT, 1, EGL14.EGL_NONE), 0)
        check(current(hold)) { "not current" }
        gl = LiveNative.glNew()
        check(gl != 0L) { "its functions" }
        val name = IntArray(1)
        GLES20.glGenTextures(1, name, 0)
        texture = name[0]
        val st = SurfaceTexture(texture)
        st.setOnFrameAvailableListener({ frame() }, handler)
        frames = st
        surface = Surface(st)
    }

    private fun current(s: EGLSurface): Boolean =
        display != EGL14.EGL_NO_DISPLAY && s != EGL14.EGL_NO_SURFACE && EGL14.eglMakeCurrent(display, s, s, context)

    /** The decoder's next picture: into every picture of the stream whose turn it is. */
    private fun frame() {
        val st = frames ?: return
        if (!current(hold)) return
        runCatching { st.updateTexImage() }.onFailure { return }
        st.getTransformMatrix(matrix)
        had = true
        val now = System.nanoTime()
        for (shape in outs.indices) {
            val o = outs[shape] ?: continue
            if (now - o.drawn >= o.gap) draw(shape)
        }
    }

    private fun draw(shape: Int) {
        val o = outs[shape] ?: return
        if (!had || covered[shape] || !current(o.surface)) return
        // Nobody waits for the system to take a picture: the newest one counts
        EGL14.eglSwapInterval(display, 0)
        if (LiveNative.glDraw(gl, texture, matrix, places[shape], o.width, o.height)) {
            o.drawn = System.nanoTime()
            EGL14.eglSwapBuffers(display, o.surface)
        }
    }

    private fun drop(shape: Int) {
        val o = outs[shape] ?: return
        outs[shape] = null
        current(hold)
        EGL14.eglDestroySurface(display, o.surface)
    }

    /** Does it on the thread and waits; `lost` when the thread is gone or stuck. */
    private fun <T> sync(lost: T, f: () -> T): T {
        var out = lost
        val done = CountDownLatch(1)
        if (!handler.post { try { out = f() } finally { done.countDown() } }) return lost
        done.await(3, TimeUnit.SECONDS)
        return out
    }
}
