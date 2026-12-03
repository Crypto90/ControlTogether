// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.graphics.SurfaceTexture
import android.os.Handler
import android.os.HandlerThread
import android.view.PointerIcon
import android.view.Surface
import android.view.View

/**
 * The game picture as the desktop's Settings › Picture has it, where a phone has the same:
 * Decoding › Hardware decoder (Auto, MediaCodec, Off: the processor), the Colour settings of its
 * custom renderer settings (brightness, contrast, saturation, hue, gamma, temperature), and hiding
 * the mouse pointer over the picture. Kept with the app's other settings and handed to the native
 * side (cpp/picture.cpp), which follows a change at once, also in a session.
 */
object GamePicture {
    private var app: Context? = null
    private val loaded = Native.let { true } // the library, for nativeSet

    fun attach(context: Context) {
        if (app != null) return
        app = context.applicationContext
        SoundDevices.attach(context)
        Rendering.attach(context)
        push()
    }

    private fun prefs() = app?.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    private fun float(key: String, default: Float) = prefs()?.getFloat(key, default) ?: default
    private fun put(key: String, v: Float) { prefs()?.edit()?.putFloat(key, v)?.apply(); push() }

    /** Hardware decoder: 0 Auto (the graphics chip when it can), 1 MediaCodec (the graphics chip only), 2 Off: the processor. */
    var decoder: Int
        get() = prefs()?.getInt("picture_decoder", 0) ?: 0
        set(v) { prefs()?.edit()?.putInt("picture_decoder", v)?.apply(); push() }

    /** Adjust the colours: on, as the desktop's, which changes nothing while the values are neutral. */
    var colours: Boolean
        get() = prefs()?.getBoolean("picture_colours", true) ?: true
        set(v) { prefs()?.edit()?.putBoolean("picture_colours", v)?.apply(); push() }

    /** Preset: 0 Custom (the values below), 1 Neutral. */
    var preset: Int
        get() = prefs()?.getInt("picture_colour_preset", 0) ?: 0
        set(v) { prefs()?.edit()?.putInt("picture_colour_preset", v)?.apply(); push() }

    var brightness: Float
        get() = float("picture_brightness", 0f)
        set(v) = put("picture_brightness", v)
    var contrast: Float
        get() = float("picture_contrast", 1f)
        set(v) = put("picture_contrast", v)
    var saturation: Float
        get() = float("picture_saturation", 1f)
        set(v) = put("picture_saturation", v)
    var hue: Float
        get() = float("picture_hue", 0f)
        set(v) = put("picture_hue", v)
    var gamma: Float
        get() = float("picture_gamma", 1f)
        set(v) = put("picture_gamma", v)
    var temperature: Float
        get() = float("picture_temperature", 0f)
        set(v) = put("picture_temperature", v)

    /** Hide the mouse pointer while streaming: on, as the desktop's. */
    var hidePointer: Boolean
        get() = prefs()?.getBoolean("picture_hide_pointer", true) ?: true
        set(v) { prefs()?.edit()?.putBoolean("picture_hide_pointer", v)?.apply() }

    /** To the native side: what the decoder and the drawing use from the next frame on. */
    fun push() {
        if (!loaded || app == null) return
        val on = colours && preset == 0
        runCatching { nativeSet(on, brightness, contrast, saturation, hue, gamma, temperature, decoder) }
        Rendering.push() // the renderer draws the colours too (Rendering.kt)
    }

    /** The game picture's view (a SurfaceView): the settings handed over, the pointer hidden over it where wanted. */
    fun prepare(view: View) {
        attach(view.context)
        push()
        Rendering.prepare(view) // Rendering and Your screen, for the screen the picture is on
        view.pointerIcon = if (hidePointer) PointerIcon.getSystemIcon(view.context, PointerIcon.TYPE_NULL) else null
    }

    /** The tests' way in (mobile.yml): the processor's decoder and warmer, stronger colours. */
    fun testSetup(on: Boolean) {
        if (!on) return
        decoder = 2
        colours = true
        preset = 0
        saturation = 1.6f
        temperature = -0.4f
    }

    @JvmStatic private external fun nativeSet(
        on: Boolean, brightness: Float, contrast: Float, saturation: Float, hue: Float, gamma: Float, temperature: Float, decoder: Int,
    )
}

/**
 * The frames MediaCodec decodes while the colours are adjusted: a SurfaceTexture on the native
 * colour stage's OpenGL context (made on its thread), whose frames it draws onto the screen.
 */
class PictureFrames private constructor(texture: Int, private val handle: Long) : SurfaceTexture.OnFrameAvailableListener {
    private val frames = SurfaceTexture(texture)
    val surface = Surface(frames)

    init {
        frames.setOnFrameAvailableListener(this, handler)
    }

    override fun onFrameAvailable(t: SurfaceTexture) = frame(handle)

    /** On the stage's thread: the frames that came, the newest last; its place in the texture into `matrix`. */
    fun latch(matrix: FloatArray, count: Int) {
        repeat(count.coerceIn(1, 8)) { frames.updateTexImage() }
        frames.getTransformMatrix(matrix)
    }

    fun release() {
        frames.setOnFrameAvailableListener(null)
        surface.release()
        frames.release()
    }

    companion object {
        private val handler by lazy { Handler(HandlerThread("ct-picture").apply { start() }.looper) }

        @JvmStatic fun create(texture: Int, handle: Long) = PictureFrames(texture, handle)

        @JvmStatic private external fun frame(handle: Long)
    }
}
