// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.Manifest
import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.PackageManager
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioPlaybackCaptureConfiguration
import android.media.AudioRecord
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.projection.MediaProjection
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.Process
import android.view.Surface
import java.nio.ByteBuffer
import kotlin.concurrent.thread

/**
 * This device's own screen and sound, for friends to watch ("This device"): the screen through a
 * MediaProjection onto the H.264 encoder's surface, the sound of other apps (Android 10 and newer,
 * from apps that let it be captured, which most games do) through AudioPlaybackCapture. Our own
 * app's sound (friends' voices) is left out, so that they do not hear themselves.
 *
 * The picture is landscape, as most games are, with the screen's own proportions: 960, 1280 or 1920
 * wide (Settings › This device: 540p, 720p, 1080p), at 30 or 60 frames a second and the bit rate
 * chosen there; a screen held upright shows in its middle.
 */
class DeviceCapture(private val context: Context, private val projection: MediaProjection) {
    /** Settings › This device: the picture's size, frame rate and bit rate. */
    private val quality = Options(context)
    val fps: Int
    private val bitrate = quality.deviceMbps * 1_000_000
    val width: Int
    val height: Int
    /** The encoder's output: the parameter sets on their own (again before each key frame), then each frame. */
    var onVideo: ((ByteBuffer, Int, Int) -> Unit)? = null
    /** The sound: 48 kHz stereo, `frames` of it. */
    var onAudio: ((ShortArray, Int) -> Unit)? = null
    /** The projection ended on its own (the system's "Stop sharing", or another app took the screen). */
    var onEnded: (() -> Unit)? = null

    @Volatile private var running = false
    private var codec: MediaCodec? = null
    private var display: VirtualDisplay? = null
    private var surface: Surface? = null
    private var record: AudioRecord? = null
    private var config: ByteBuffer? = null

    init {
        val dm = context.resources.displayMetrics
        val long = maxOf(dm.widthPixels, dm.heightPixels).coerceAtLeast(1)
        val short = minOf(dm.widthPixels, dm.heightPixels).coerceAtLeast(1)
        // 540p, 720p or 1080p wide as a 16:9 picture would be, in the screen's own shape, never more than it has
        fun sized(w: Int) = w.coerceAtMost(long / 16 * 16).coerceAtLeast(640).let { it to (((it.toDouble() * short / long) / 16).toInt() * 16).coerceIn(368, 1088) }
        var size = sized(when (quality.deviceHeight) { 540 -> 960; 1080 -> 1920; else -> 1280 })
        var rate = if (quality.deviceFps >= 60) 60 else 30
        // What this device's encoder cannot make: the usual 720p at 30 instead
        if (!encodes(size.first, size.second, rate)) {
            size = sized(1280)
            rate = 30
        }
        width = size.first
        height = size.second
        fps = rate
    }

    private fun encodes(w: Int, h: Int, f: Int): Boolean = runCatching {
        android.media.MediaCodecList(android.media.MediaCodecList.REGULAR_CODECS).codecInfos
            .filter { it.isEncoder && it.supportedTypes.any { t -> t.equals(MediaFormat.MIMETYPE_VIDEO_AVC, ignoreCase = true) } }
            .any { it.getCapabilitiesForType(MediaFormat.MIMETYPE_VIDEO_AVC).videoCapabilities?.areSizeAndRateSupported(w, h, f.toDouble()) == true }
    }.getOrDefault(true)

    /** Starts the encoder, the screen onto it and the sound; false when the encoder cannot be made. */
    fun begin(): Boolean {
        if (running) return true
        projection.registerCallback(object : MediaProjection.Callback() {
            override fun onStop() {
                if (running) {
                    stop()
                    onEnded?.invoke()
                }
            }
        }, Handler(Looper.getMainLooper()))
        val c = runCatching {
            val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height).apply {
                setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
                setInteger(MediaFormat.KEY_BIT_RATE, bitrate)
                setInteger(MediaFormat.KEY_FRAME_RATE, fps)
                setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 2)
                // A still screen still sends a frame now and then, so that a friend who comes in gets a picture
                setLong(MediaFormat.KEY_REPEAT_PREVIOUS_FRAME_AFTER, 100_000)
                setInteger(MediaFormat.KEY_PRIORITY, 0)
                if (Build.VERSION.SDK_INT >= 30) setInteger(MediaFormat.KEY_LOW_LATENCY, 1)
            }
            MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC).apply {
                configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
            }
        }.getOrNull() ?: return false
        val input = c.createInputSurface()
        c.start()
        codec = c
        surface = input
        running = true
        display = runCatching {
            projection.createVirtualDisplay("ControlTogether", width, height, context.resources.displayMetrics.densityDpi,
                DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, input, null, null)
        }.getOrNull()
        if (display == null) {
            stop()
            return false
        }
        thread(name = "ct-device-video") { drain(c) }
        startSound()
        return true
    }

    private fun drain(c: MediaCodec) {
        val info = MediaCodec.BufferInfo()
        while (running) {
            val index = runCatching { c.dequeueOutputBuffer(info, 50_000) }.getOrElse { return }
            if (index < 0) continue
            val buf = runCatching { c.getOutputBuffer(index) }.getOrNull()
            if (buf != null && info.size > 0) {
                if (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0) {
                    // Kept, and given again before each key frame: a friend who comes in later needs them
                    val copy = ByteBuffer.allocateDirect(info.size)
                    buf.position(info.offset)
                    buf.limit(info.offset + info.size)
                    copy.put(buf)
                    copy.flip()
                    config = copy
                    onVideo?.invoke(copy, 0, info.size)
                } else {
                    if (info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME != 0)
                        config?.let { onVideo?.invoke(it, 0, it.capacity()) }
                    onVideo?.invoke(buf, info.offset, info.size)
                }
            }
            runCatching { c.releaseOutputBuffer(index, false) }
        }
    }

    /** Other apps' sound (Android 10 and newer, with the microphone's permission: Android asks for both together). */
    @SuppressLint("MissingPermission")
    private fun startSound() {
        if (Build.VERSION.SDK_INT < 29) return
        if (context.checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) return
        val r = runCatching {
            val capture = AudioPlaybackCaptureConfiguration.Builder(projection)
                .addMatchingUsage(AudioAttributes.USAGE_GAME)
                .addMatchingUsage(AudioAttributes.USAGE_MEDIA)
                .addMatchingUsage(AudioAttributes.USAGE_UNKNOWN)
                .excludeUid(Process.myUid())
                .build()
            val format = AudioFormat.Builder().setSampleRate(48000).setChannelMask(AudioFormat.CHANNEL_IN_STEREO)
                .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()
            val min = AudioRecord.getMinBufferSize(48000, AudioFormat.CHANNEL_IN_STEREO, AudioFormat.ENCODING_PCM_16BIT)
            AudioRecord.Builder().setAudioFormat(format).setBufferSizeInBytes(maxOf(min, 48000 / 10 * 4))
                .setAudioPlaybackCaptureConfig(capture).build()
        }.getOrNull() ?: return
        if (r.state != AudioRecord.STATE_INITIALIZED) {
            r.release()
            return
        }
        record = r
        r.startRecording()
        thread(name = "ct-device-sound") {
            val pcm = ShortArray(480 * 2) // 10 ms
            while (running) {
                val n = r.read(pcm, 0, pcm.size)
                if (n > 0) onAudio?.invoke(pcm, n / 2) else if (n < 0) break
            }
        }
    }

    /**
     * What the screen shows now, for a public room's picture in the list: the screen goes to a
     * picture reader for one frame and back to the encoder (which repeats its last frame meanwhile).
     */
    fun snapshot(done: (android.graphics.Bitmap?) -> Unit) {
        val d = display
        val back = surface
        if (!running || d == null || back == null) return done(null)
        val reader = android.media.ImageReader.newInstance(width, height, android.graphics.PixelFormat.RGBA_8888, 2)
        val main = Handler(Looper.getMainLooper())
        var finished = false
        fun finish(b: android.graphics.Bitmap?) {
            if (finished) return
            finished = true
            runCatching { if (running) d.surface = back }
            reader.close()
            done(b)
        }
        reader.setOnImageAvailableListener({ r ->
            val image = runCatching { r.acquireLatestImage() }.getOrNull() ?: return@setOnImageAvailableListener
            val bitmap = runCatching {
                val plane = image.planes[0]
                val rowPixels = plane.rowStride / plane.pixelStride
                val full = android.graphics.Bitmap.createBitmap(rowPixels, height, android.graphics.Bitmap.Config.ARGB_8888)
                full.copyPixelsFromBuffer(plane.buffer)
                android.graphics.Bitmap.createBitmap(full, 0, 0, width, height)
            }.getOrNull()
            image.close()
            finish(bitmap)
        }, main)
        runCatching { d.surface = reader.surface }.onFailure { finish(null); return }
        // A screen that does not change draws nothing new: no picture then
        main.postDelayed({ finish(null) }, 1500)
    }

    /** A friend needs a key frame: the encoder's next frame is one. */
    fun requestKeyframe() {
        val c = codec ?: return
        runCatching { c.setParameters(Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_REQUEST_SYNC_FRAME, 0) }) }
    }

    fun stop() {
        if (!running && codec == null) return
        running = false
        runCatching { display?.release() }
        display = null
        record?.let { runCatching { it.stop() }; it.release() }
        record = null
        codec?.let { c ->
            // The drain thread lets go within 50 ms; the encoder goes after it
            thread(name = "ct-device-end") {
                Thread.sleep(120)
                runCatching { c.stop() }
                c.release()
            }
        }
        codec = null
        surface?.release()
        surface = null
        runCatching { projection.stop() }
    }
}
