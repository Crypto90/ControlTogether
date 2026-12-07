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
 * The picture is landscape, as most games are, with the screen's own proportions: as high as
 * Settings › This device says (720p to 4K, never more than the screen), at 30 or 60 frames a second,
 * the bit rate Auto or Fixed as there; a screen held upright shows in its middle.
 */
class DeviceCapture(private val context: Context, private val projection: MediaProjection) {
    /** Settings › This device: the picture's size, frame rate and bit rate. */
    private val quality = Options(context)
    val fps: Int
    private val bitrate: Int
    /** Auto's bit rate for this picture (kbit/s), for the room panel's Bit rate. */
    val autoKbps: Int
    /** What the encoder sends now (kbit/s): Settings › This device's, or what the room panel chose since. */
    @Volatile var kbpsNow: Int = 0
        private set
    /** Whose sound: "" what the apps play (games, music, videos), "none", or one app's package (Options.deviceSound). */
    @Volatile var soundFrom: String = ""
        private set
    /** Each start of the sound counts one up: an older sound thread sees it and ends. */
    @Volatile private var soundRun = 0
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
        // The height chosen in the screen's own shape (DevicePicture, as the desktop's This computer)
        var p = DevicePicture.of(context, quality.deviceHeight, quality.deviceFps, quality.deviceKbps)
        // What this device's encoder cannot make: lower, down to 720p at 30
        for (h in listOf(1440, 1080, 720)) {
            if (encodes(p.width, p.height, p.fps)) break
            p = DevicePicture.of(context, minOf(h, p.height), p.fps, quality.deviceKbps)
        }
        if (!encodes(p.width, p.height, p.fps)) p = DevicePicture.of(context, 720, 30, quality.deviceKbps)
        width = p.width
        height = p.height
        fps = p.fps
        bitrate = p.kbps * 1000
        kbpsNow = p.kbps
        autoKbps = DevicePicture.of(context, height, fps, 0).kbps
        soundFrom = quality.deviceSound
    }

    /** The host chose another bit rate while sharing (kbit/s, 0 Auto by the picture): the encoder takes it at once. */
    fun setBitrate(kbps: Int) {
        val k = if (kbps > 0) kbps.coerceIn(1000, 100_000) else autoKbps
        codec?.let { c -> runCatching { c.setParameters(android.os.Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_VIDEO_BITRATE, k * 1000) }) } }
        kbpsNow = k
    }

    /** The host chose another sound while sharing ("" what the apps play, "none", an app's package): it starts anew. */
    fun setSound(from: String) {
        soundFrom = from
        if (!running) return
        stopSound()
        startSound()
    }

    private fun stopSound() {
        soundRun++
        record?.let { runCatching { it.stop() }; it.release() }
        record = null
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

    /**
     * Other apps' sound (Android 10 and newer, with the microphone's permission: Android asks for both together):
     * what they play (games, music, videos), one app's alone (the room panel's Sound), or none.
     */
    @SuppressLint("MissingPermission")
    private fun startSound() {
        if (Build.VERSION.SDK_INT < 29) return
        if (soundFrom == "none") return
        if (context.checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) return
        val appUid = if (soundFrom.isEmpty()) -1
            else runCatching { context.packageManager.getApplicationInfo(soundFrom, 0).uid }.getOrDefault(-1)
        val r = runCatching {
            val capture = AudioPlaybackCaptureConfiguration.Builder(projection).let { b ->
                // One app's alone (its process, whatever it plays); else what the apps play, without this one's
                if (appUid >= 0) b.addMatchingUid(appUid)
                else b.addMatchingUsage(AudioAttributes.USAGE_GAME)
                    .addMatchingUsage(AudioAttributes.USAGE_MEDIA)
                    .addMatchingUsage(AudioAttributes.USAGE_UNKNOWN)
                    .excludeUid(Process.myUid())
            }.build()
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
        val run = soundRun
        thread(name = "ct-device-sound") {
            val pcm = ShortArray(480 * 2) // 10 ms
            while (running && run == soundRun) {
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
