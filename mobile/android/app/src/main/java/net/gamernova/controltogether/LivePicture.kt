// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.Presentation
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.ImageFormat
import android.graphics.SurfaceTexture
import android.graphics.drawable.ColorDrawable
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.ImageReader
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.Choreographer
import android.view.Gravity
import android.view.PixelCopy
import android.view.Surface
import android.view.TextureView
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import android.widget.FrameLayout
import java.nio.ByteBuffer
import kotlin.concurrent.thread
import kotlin.math.max
import kotlin.math.min

/**
 * One of the stream's pictures, the wide one or the upright one, made on this device as the desktop's
 * live::Engine makes them (gui/src/livestream.cpp): the game picture as this player gets it, drawn at
 * the stream's size (LiveGame), with the stream's page on top (live.html: the display, the Twitch
 * elements, the scene up, the alerts), encoded as H.264 by the device's own encoder. The core sends it
 * (FLV over RTMP or RTMPS, mobile/core ctlive.h); the sound is encoded natively (cpp/live_jni.cpp).
 *
 * All of it is drawn on a screen of its own that nobody sees: a private virtual display (no screen
 * recording, no permission) of the stream's size, whose pictures go straight into the encoder's
 * input surface. On it, a presentation holds the game (a TextureView that LiveGame draws into), a
 * black cover while a scene covers the game, the stream's page over both (transparent), and over that
 * the web pages (LiveWebPages) and then the alerts, with a page of their own then. A tick
 * of the stream's frame rate keeps pictures coming while nothing moves; the encoder repeats the last
 * one where the system draws nothing (in the background). A key frame every two seconds and whenever
 * the core asks; no B-frames.
 */
class LivePicture internal constructor(
    context: Context,
    val shape: Int,
    val quality: LiveQuality,
    private val source: LiveGame,
    /** Its encoder stopped by itself (main thread). */
    private val onDead: (LivePicture) -> Unit,
) {
    val width = quality.width
    val height = quality.height
    val fps = max(1, quality.fps)
    private val kbps = quality.kbps
    private val app = context.applicationContext
    private val main = Handler(Looper.getMainLooper())

    private var encoder: MediaCodec? = null
    private var input: Surface? = null
    private var display: VirtualDisplay? = null
    private var presentation: Presentation? = null
    private var root: FrameLayout? = null
    private var gameSurface: Surface? = null
    private var cover: View? = null
    private var ticker: View? = null
    private var stageView: View? = null
    private var alertsView: View? = null
    /** Where its web pages are drawn; null before it started. */
    var pages: LiveWebPages.PageBoard? = null
        private set
    @Volatile private var running = false
    private var drain: Thread? = null
    /** Takes the screen's pictures while nobody streams them (rest()). */
    private var sink: ImageReader? = null

    /** The context of the stream's own screen: the stage page's web view is made with it (main thread). */
    val context: Context get() = presentation?.context ?: app

    /** Pictures of it go out (not at rest). */
    val awake: Boolean get() = running

    /** The scene up covers the game: it is left out (the scene is opaque). Main thread. */
    var covered = false
        set(v) {
            field = v
            cover?.visibility = if (v) View.VISIBLE else View.GONE
            source.cover(shape, v)
        }

    /** Starts it (main thread): null, or what went wrong, in the desktop's words. */
    fun start(): String? {
        if (!encode()) return "This device's video encoder (H.264) could not start."
        val why = runCatching { makeScreen() }.exceptionOrNull()
        if (why != null) {
            Log.w("ControlTogether", "live: the stream's screen could not be made: $why")
            stop()
            return "This device could not draw the stream's picture."
        }
        return null
    }

    /** Ends it (main thread). */
    fun stop() {
        endEncode()
        source.remove(shape)
        stageView?.let { (it.parent as? ViewGroup)?.removeView(it) }
        stageView = null
        alertsView?.let { (it.parent as? ViewGroup)?.removeView(it) }
        alertsView = null
        pages?.removeAllViews()
        pages = null
        runCatching { presentation?.dismiss() }
        presentation = null
        runCatching { display?.release() }
        display = null
        gameSurface?.release()
        gameSurface = null
        input?.release()
        input = null
        sink?.close()
        sink = null
        root = null
        cover = null
        ticker = null
    }

    /**
     * Nobody takes this picture any more, but its page leads the other one's: the screen stays, so that the page goes on,
     * the encoder ends (main thread).
     */
    fun rest() {
        if (!running) return
        endEncode()
        val reader = sink ?: ImageReader.newInstance(width, height, ImageFormat.PRIVATE, 2).apply {
            setOnImageAvailableListener({ r -> runCatching { r.acquireLatestImage()?.close() } }, main)
        }
        sink = reader
        display?.surface = reader.surface
        input?.release()
        input = null
    }

    /** A place takes it again: as start(), on the screen that is there. */
    fun wake(): String? {
        if (running) return null
        if (!encode()) return "This device's video encoder (H.264) could not start."
        display?.surface = input
        sink?.close()
        sink = null
        return null
    }

    /** The encoder with its input surface, and the ticking. */
    private fun encode(): Boolean {
        val made = makeEncoder() ?: return false
        encoder = made
        LiveNative.setEncoder("MediaCodec " + made.name)
        running = true
        drain = thread(name = "ct-live-video-$shape") { drain(made) }
        Choreographer.getInstance().postFrameCallback(tick)
        return true
    }

    private fun endEncode() {
        running = false
        Choreographer.getInstance().removeFrameCallback(tick)
        drain?.join(1000)
        drain = null
        runCatching { encoder?.stop() }
        runCatching { encoder?.release() }
        encoder = null
    }

    /** The stream's page over the game (its web view, made with `context`). */
    fun setStage(view: View?) {
        stageView?.let { (it.parent as? ViewGroup)?.removeView(it) }
        stageView = view
        val r = root ?: return
        if (view != null) {
            (view.parent as? ViewGroup)?.removeView(view)
            r.addView(view, r.indexOfChild(pages), FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        }
    }

    /** The alerts' own page over the web pages, or none: the stream's page draws them then. */
    fun setAlerts(view: View?) {
        alertsView?.let { (it.parent as? ViewGroup)?.removeView(it) }
        alertsView = view
        val r = root ?: return
        if (view != null) r.addView(view, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
    }

    /**
     * What viewers get now, `across` pixels wide, for the preview in the stream menu: null before the first picture, and
     * on Android 7, which cannot read a window's picture back (main thread).
     */
    fun preview(across: Int, done: (Bitmap?) -> Unit) {
        val window = presentation?.window
        if (Build.VERSION.SDK_INT < 26 || window == null || !running) return done(null)
        val out = Bitmap.createBitmap(across, across * height / width, Bitmap.Config.ARGB_8888)
        runCatching {
            PixelCopy.request(window, out, { result -> done(if (result == PixelCopy.SUCCESS) out else null) }, main)
        }.onFailure { done(null) }
    }

    // ---- the stream's own screen

    private fun makeScreen() {
        val dm = app.getSystemService(DisplayManager::class.java)
        // Flags 0: a private display, only this app's, drawn into the encoder (density 1: the page's CSS px are the stream's)
        val vd = dm.createVirtualDisplay(if (shape == LiveNative.UPRIGHT) "ControlTogether live upright" else "ControlTogether live", width, height, 160, input, 0)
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
                    source.add(shape, s, w, h, fps)
                }
                override fun onSurfaceTextureSizeChanged(st: SurfaceTexture, w: Int, h: Int) {
                    gameSurface?.let { source.add(shape, it, w, h, fps) }
                }
                override fun onSurfaceTextureDestroyed(st: SurfaceTexture): Boolean {
                    source.remove(shape)
                    gameSurface?.release()
                    gameSurface = null
                    return true
                }
                override fun onSurfaceTextureUpdated(st: SurfaceTexture) {}
            }
        }
        r.addView(tv, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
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
        val board = LiveWebPages.PageBoard(c)
        r.addView(board, FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        pages = board
        p.setContentView(r)
        p.show()
        presentation = p
        root = r
        cover = black
        ticker = tickView
        stageView?.let { setStage(it) }
        alertsView?.let { setAlerts(it) }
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

    /** Started, with its input surface; null where the device has none left (`input` stays as it was then). */
    private fun makeEncoder(): MediaCodec? {
        val mime = MediaFormat.MIMETYPE_VIDEO_AVC
        for (tuned in listOf(true, false)) {
            val codec = runCatching { MediaCodec.createEncoderByType(mime) }.getOrNull() ?: return null
            val f = MediaFormat.createVideoFormat(mime, width, height)
            f.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            f.setInteger(MediaFormat.KEY_BIT_RATE, kbps * 1000)
            f.setInteger(MediaFormat.KEY_FRAME_RATE, fps)
            // A full picture every two seconds, as Twitch and TikTok want it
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
            var surface: Surface? = null
            val ok = runCatching {
                codec.configure(f, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
                surface = codec.createInputSurface()
                codec.start()
            }.onFailure { Log.w("ControlTogether", "live: the encoder for $width x $height, $fps a second, refused: $it") }.isSuccess
            if (ok) {
                input?.release()
                input = surface
                return codec
            }
            surface?.release()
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
                if (LiveNative.takeKeyframe(shape)) requestKey(codec)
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
                            LiveNative.video(shape, joined, 0, need, time, true)
                        } else {
                            LiveNative.video(shape, buf, info.offset, info.size, time, key)
                        }
                    }
                }
                codec.releaseOutputBuffer(i, false)
                if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) break
            }
        } catch (e: Exception) {
            if (running) {
                Log.w("ControlTogether", "live: the video encoder stopped: $e")
                main.post { if (encoder === codec) onDead(this) }
            }
        }
    }

    /** The picture starts with a sequence parameter set already (some encoders put them in front of key frames). */
    private fun startsWithSps(b: ByteBuffer, offset: Int, size: Int): Boolean {
        var i = offset
        val end = offset + min(size, 8)
        while (i < end && b.get(i).toInt() == 0) i++
        return i < end - 1 && b.get(i).toInt() == 1 && (b.get(i + 1).toInt() and 0x1f) == 7
    }
}
