// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.Presentation
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.SurfaceTexture
import android.graphics.drawable.ColorDrawable
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.Choreographer
import android.view.Gravity
import android.view.Surface
import android.view.TextureView
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import android.widget.FrameLayout
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import kotlin.concurrent.thread
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * The stream's picture, made on this device as the desktop's live::Engine makes it
 * (gui/src/livestream.cpp): the game picture as this player gets it, drawn a second time at the
 * stream's size, with the stream's page on top (live.html: the display, the Twitch elements, the
 * scene up, the alerts), encoded as H.264 by the device's own encoder. The core sends it (FLV over
 * RTMP or RTMPS, mobile/core ctlive.h); the sound is encoded natively (cpp/live_jni.cpp).
 *
 * All of it is drawn on a screen of its own that nobody sees: a private virtual display (no screen
 * recording, no permission) of the stream's size, whose pictures go straight into the encoder's
 * input surface. On it, a presentation holds the game (decoded a second time from the core's
 * ct_live_callbacks.video_* onto a TextureView: black bars where the shapes differ), a black cover
 * while a scene covers the game, and the stream's page over both (transparent). A tick of the
 * stream's frame rate keeps pictures coming while nothing moves; the encoder repeats the last one
 * where the system draws nothing (in the background). A key frame every two seconds and whenever
 * the core asks; no B-frames.
 */
class LivePicture(context: Context, val width: Int, val height: Int, fps: Int, val kbps: Int) {
    val fps = max(1, fps)
    private val app = context.applicationContext
    private val main = Handler(Looper.getMainLooper())

    private var encoder: MediaCodec? = null
    private var input: Surface? = null
    private var display: VirtualDisplay? = null
    private var presentation: Presentation? = null
    private var root: FrameLayout? = null
    private var game: TextureView? = null
    private var gameSurface: Surface? = null
    private var cover: View? = null
    private var ticker: View? = null
    private var stageView: View? = null
    @Volatile private var running = false
    private var drain: Thread? = null
    private var gameW = 0
    private var gameH = 0

    /** The context of the stream's own screen: the stage page's web view is made with it (main thread). */
    val context: Context get() = presentation?.context ?: app

    /** The scene up covers the game: it is left out (the scene is opaque). Main thread. */
    var covered = false
        set(v) {
            field = v
            cover?.visibility = if (v) View.VISIBLE else View.GONE
        }

    /** Starts it (main thread): null, or what went wrong, in the desktop's words. */
    fun start(): String? {
        val made = makeEncoder() ?: return "This device's video encoder (H.264) could not start."
        encoder = made
        input = made.createInputSurface()
        made.start()
        LiveNative.setEncoder("MediaCodec " + made.name)
        running = true
        drain = thread(name = "ct-live-video") { drain(made) }
        val why = runCatching { makeScreen() }.exceptionOrNull()
        if (why != null) {
            Log.w("ControlTogether", "live: the stream's screen could not be made: $why")
            stop()
            return "This device could not draw the stream's picture."
        }
        main.post(fit)
        Choreographer.getInstance().postFrameCallback(tick)
        LiveNative.wantGameKeyframe()
        return null
    }

    /** Ends it (main thread). */
    fun stop() {
        running = false
        main.removeCallbacks(fit)
        Choreographer.getInstance().removeFrameCallback(tick)
        LiveNative.gameSurface(null)
        stageView?.let { (it.parent as? ViewGroup)?.removeView(it) }
        stageView = null
        runCatching { presentation?.dismiss() }
        presentation = null
        runCatching { display?.release() }
        display = null
        gameSurface?.release()
        gameSurface = null
        drain?.join(1000)
        drain = null
        runCatching { encoder?.stop() }
        runCatching { encoder?.release() }
        encoder = null
        input?.release()
        input = null
        root = null
        game = null
        cover = null
        ticker = null
    }

    /** The stream's page over the game (its web view, made with `context`). */
    fun setStage(view: View?) {
        stageView?.let { (it.parent as? ViewGroup)?.removeView(it) }
        stageView = view
        val r = root ?: return
        if (view != null) {
            (view.parent as? ViewGroup)?.removeView(view)
            r.addView(view, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        }
    }

    // ---- the stream's own screen

    private fun makeScreen() {
        val dm = app.getSystemService(DisplayManager::class.java)
        // Flags 0: a private display, only this app's, drawn into the encoder (density 1: the page's CSS px are the stream's)
        val vd = dm.createVirtualDisplay("ControlTogether live", width, height, 160, input, 0)
            ?: error("no virtual display")
        display = vd
        val p = Presentation(app, vd.display)
        p.window?.let { w ->
            // A private display takes only this kind of window; nothing on it is touched or focused
            w.setType(WindowManager.LayoutParams.TYPE_PRIVATE_PRESENTATION)
            w.setFlags(
                WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED or WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
                    WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE,
                WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED or WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
                    WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE,
            )
            w.setBackgroundDrawable(ColorDrawable(Color.BLACK))
        }
        val c = p.context
        val r = FrameLayout(c).apply { setBackgroundColor(Color.BLACK) }
        val tv = TextureView(c).apply {
            isOpaque = true
            surfaceTextureListener = object : TextureView.SurfaceTextureListener {
                override fun onSurfaceTextureAvailable(st: SurfaceTexture, w: Int, h: Int) {
                    val s = Surface(st)
                    gameSurface = s
                    LiveNative.gameSurface(s)
                }
                override fun onSurfaceTextureSizeChanged(st: SurfaceTexture, w: Int, h: Int) {}
                override fun onSurfaceTextureDestroyed(st: SurfaceTexture): Boolean {
                    LiveNative.gameSurface(null)
                    gameSurface?.release()
                    gameSurface = null
                    return true
                }
                override fun onSurfaceTextureUpdated(st: SurfaceTexture) {}
            }
        }
        r.addView(tv, FrameLayout.LayoutParams(width, height, Gravity.CENTER))
        val black = View(c).apply {
            setBackgroundColor(Color.BLACK)
            visibility = if (covered) View.VISIBLE else View.GONE
        }
        r.addView(black, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        // One pixel that is drawn anew on each tick: a picture of the stream's rate even when nothing moves
        val tickView = object : View(c) {
            var flip = false
            override fun onDraw(canvas: Canvas) {
                flip = !flip
                canvas.drawColor(if (flip) Color.argb(1, 0, 0, 0) else Color.argb(2, 0, 0, 0))
            }
        }
        r.addView(tickView, FrameLayout.LayoutParams(1, 1, Gravity.TOP or Gravity.START))
        p.setContentView(r)
        p.show()
        presentation = p
        root = r
        game = tv
        cover = black
        ticker = tickView
        stageView?.let { setStage(it) }
    }

    /** The game picture's place: as large as it fits, black bars where the shapes differ. */
    private val fit = object : Runnable {
        override fun run() {
            if (!running) return
            val size = LiveNative.gameSize()
            val w = size.getOrElse(0) { 0 }
            val h = size.getOrElse(1) { 0 }
            if (w > 0 && h > 0 && (w != gameW || h != gameH)) {
                gameW = w
                gameH = h
                val s = min(width.toFloat() / w, height.toFloat() / h)
                game?.layoutParams = FrameLayout.LayoutParams(max(1, (w * s).roundToInt()), max(1, (h * s).roundToInt()), Gravity.CENTER)
            }
            main.postDelayed(this, 500)
        }
    }

    private var lastTick = 0L
    private val tick = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            if (!running) return
            if (frameTimeNanos - lastTick >= 1_000_000_000L / fps - 2_000_000L) {
                lastTick = frameTimeNanos
                ticker?.invalidate()
            }
            Choreographer.getInstance().postFrameCallback(this)
        }
    }

    // ---- the encoder

    private fun makeEncoder(): MediaCodec? {
        val mime = MediaFormat.MIMETYPE_VIDEO_AVC
        for (tuned in listOf(true, false)) {
            val codec = runCatching { MediaCodec.createEncoderByType(mime) }.getOrNull() ?: return null
            val f = MediaFormat.createVideoFormat(mime, width, height)
            f.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            f.setInteger(MediaFormat.KEY_BIT_RATE, kbps * 1000)
            f.setInteger(MediaFormat.KEY_FRAME_RATE, fps)
            // A full picture every two seconds, as Twitch wants it
            f.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
            // The last picture again where none came (nothing moved, or the system draws nothing in the background)
            f.setLong(MediaFormat.KEY_REPEAT_PREVIOUS_FRAME_AFTER, 1_000_000L / fps)
            f.setFloat("max-fps-to-encoder", fps.toFloat())
            if (tuned) {
                val caps = runCatching { codec.codecInfo.getCapabilitiesForType(mime) }.getOrNull()
                if (caps?.encoderCapabilities?.isBitrateModeSupported(MediaCodecInfo.EncoderCapabilities.BITRATE_MODE_CBR) == true)
                    f.setInteger(MediaFormat.KEY_BITRATE_MODE, MediaCodecInfo.EncoderCapabilities.BITRATE_MODE_CBR)
                if (caps?.profileLevels?.any { it.profile == MediaCodecInfo.CodecProfileLevel.AVCProfileHigh } == true) {
                    f.setInteger(MediaFormat.KEY_PROFILE, MediaCodecInfo.CodecProfileLevel.AVCProfileHigh)
                    f.setInteger(MediaFormat.KEY_LEVEL,
                        if (width * height > 1280 * 720 || fps > 30) MediaCodecInfo.CodecProfileLevel.AVCLevel42 else MediaCodecInfo.CodecProfileLevel.AVCLevel31)
                }
                f.setInteger(MediaFormat.KEY_PRIORITY, 0) // real time
                f.setInteger("max-bframes", 0)
                // The stream is ordinary SDR (BT.709), as the desktop's
                f.setInteger(MediaFormat.KEY_COLOR_STANDARD, MediaFormat.COLOR_STANDARD_BT709)
                f.setInteger(MediaFormat.KEY_COLOR_TRANSFER, MediaFormat.COLOR_TRANSFER_SDR_VIDEO)
                f.setInteger(MediaFormat.KEY_COLOR_RANGE, MediaFormat.COLOR_RANGE_LIMITED)
            }
            val ok = runCatching { codec.configure(f, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE) }.isSuccess
            if (ok) return codec
            codec.release()
        }
        return null
    }

    private fun requestKey(codec: MediaCodec) {
        runCatching { codec.setParameters(Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_REQUEST_SYNC_FRAME, 0) }) }
    }

    /** Every encoded picture to the core as Annex B, on the stream's clock; key frames with their parameter sets in front. */
    private fun drain(codec: MediaCodec) {
        val info = MediaCodec.BufferInfo()
        var config: ByteArray? = null
        var joined = ByteBuffer.allocateDirect(1 shl 20)
        var offsetMs = Long.MIN_VALUE
        var lastTime = -1L
        // The stream's steady clock, as the desktop's encoder keeps it: each picture in a slot of its
        // own on the 1/fps grid (the display hands pictures over unevenly, the repeated one close to
        // a new one), never ahead of the sound by more than one slot
        val slotMs = 1000.0 / fps
        var lastSlot = Long.MIN_VALUE
        try {
            while (running) {
                if (LiveNative.takeKeyframe()) requestKey(codec)
                val i = codec.dequeueOutputBuffer(info, 20_000)
                if (i < 0) continue
                val buf = codec.getOutputBuffer(i)
                if (buf != null && info.size > 0) {
                    if (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0) {
                        val c = ByteArray(info.size)
                        buf.position(info.offset)
                        buf.get(c)
                        config = c
                    } else {
                        val ptsMs = info.presentationTimeUs / 1000
                        if (offsetMs == Long.MIN_VALUE) offsetMs = LiveNative.clockMs() - ptsMs
                        val real = ptsMs + offsetMs
                        var slot = Math.round(real / slotMs)
                        if (slot <= lastSlot) slot = lastSlot + 1
                        var time = Math.round(slot * slotMs)
                        if (time > real + slotMs) {
                            // More pictures than slots for a moment: off the grid rather than ahead
                            time = maxOf(real, lastTime + 1)
                            slot = Math.floor(time / slotMs).toLong()
                        }
                        if (time <= lastTime) time = lastTime + 1
                        lastSlot = slot
                        lastTime = time
                        val key = info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME != 0
                        val c = config
                        if (key && c != null && !startsWithSps(buf, info.offset, info.size)) {
                            val need = c.size + info.size
                            if (joined.capacity() < need) joined = ByteBuffer.allocateDirect(need + (need shr 2))
                            joined.clear()
                            joined.put(c)
                            buf.position(info.offset)
                            buf.limit(info.offset + info.size)
                            joined.put(buf)
                            LiveNative.video(joined, 0, need, time, true)
                        } else {
                            LiveNative.video(buf, info.offset, info.size, time, key)
                        }
                    }
                }
                codec.releaseOutputBuffer(i, false)
                if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) break
            }
        } catch (e: Exception) {
            if (running) Log.w("ControlTogether", "live: the video encoder stopped: $e")
        }
    }

    /** The picture starts with a sequence parameter set already (some encoders put them in front of key frames). */
    private fun startsWithSps(b: ByteBuffer, offset: Int, size: Int): Boolean {
        var i = offset
        val end = offset + min(size, 8)
        while (i < end && b.get(i).toInt() == 0) i++
        return i < end - 1 && b.get(i).toInt() == 1 && (b.get(i + 1).toInt() and 0x1f) == 7
    }

    // ---- a still of the game for the scenes

    /** JPEG, 640 x 360, black bars where the shapes differ; null when there is no game picture (main thread). */
    fun still(done: (ByteArray?) -> Unit) {
        val tv = game
        val size = LiveNative.gameSize()
        val w = size.getOrElse(0) { 0 }
        val h = size.getOrElse(1) { 0 }
        if (tv == null || !tv.isAvailable || w <= 0 || h <= 0) return done(null)
        val s = min(640f / w, 360f / h)
        val sw = max(1, (w * s).roundToInt())
        val sh = max(1, (h * s).roundToInt())
        val picture = runCatching { tv.getBitmap(sw, sh) }.getOrNull() ?: return done(null)
        thread(name = "ct-live-still") {
            val out = Bitmap.createBitmap(640, 360, Bitmap.Config.ARGB_8888)
            Canvas(out).apply {
                drawColor(Color.BLACK)
                drawBitmap(picture, (640 - sw) / 2f, (360 - sh) / 2f, null)
            }
            picture.recycle()
            val jpeg = ByteArrayOutputStream().also { out.compress(Bitmap.CompressFormat.JPEG, 80, it) }.toByteArray()
            out.recycle()
            done(jpeg)
        }
    }
}
