// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.media.MediaCodec
import android.media.MediaDataSource
import android.media.MediaExtractor
import android.media.MediaFormat
import android.os.Build
import android.os.VibrationEffect
import kotlin.concurrent.thread

/**
 * A guest's choices and extras of the shared core (mobile/core/include/ctguest.h,
 * src/main/cpp/jni_guest.cpp): what comes to us, joining again by itself, leaving with the console
 * put to rest, the picture's numbers for the host, the controller switched off, its touchpad and
 * motion, the controller's extras of the settings (padfx), the apps' sounds, the microphone's
 * level, and the keyboard's own bindings. A session is Native's handle of it.
 */
object GuestNative {
    init {
        System.loadLibrary("controltogether")
    }

    // ---- what comes to us (any time, before connect too)

    /** Off is "With my controller only": no picture, no game sound, no room music here. */
    external fun setPictureAndSound(session: Long, on: Boolean)
    /** Take part in the voice chat: the others' voices come (the microphone is Native.setMic). */
    external fun setVoice(session: Long, on: Boolean)
    /** Voices on or off. */
    external fun setVoicesHeard(session: Long, on: Boolean)
    external fun setMusicOn(session: Long, on: Boolean)
    external fun setMusicDuck(session: Long, on: Boolean)
    /** A player muted just for us, or heard again. */
    external fun mutePlayer(session: Long, slot: Int, muted: Boolean)

    // ---- the host lets us run its viewer queue for our stream (ctroom.h ct_session_queue_*: as HostNative's queue*)

    external fun queueOn(session: Long, on: Boolean)
    /** Any of {"seats","turnMinutes","subscribersFirst","skipAbsent","twitchOnly","open","mic","camera","chat"} (JSON, UTF-8); the rest stays as it is. */
    external fun queueSet(session: Long, json: ByteArray)
    external fun queueRoundOver(session: Long)
    external fun queueKeepRound(session: Long)
    /** Takes a viewer out of the line, or ends its turn. */
    external fun queueRemove(session: Long, entry: ByteArray)
    /** What one viewer may use: which 0 microphone, 1 webcam, 2 chat. */
    external fun queueOwn(session: Long, entry: ByteArray, which: Int, on: Boolean)
    /** Show the other players' webcams. */
    external fun setCams(session: Long, on: Boolean)
    /** Leave me out of their streams. */
    external fun setNoStreams(session: Long, on: Boolean)

    // ---- dropped, and leaving

    /** Reconnect by itself (the console callback hears {"event":"rejoin","state":…}). */
    external fun setRejoin(session: Long, on: Boolean)
    external fun rejoining(session: Long): Boolean
    /** Native.free() puts the host's console to rest as it says goodbye, where the host lets us. */
    external fun setLeaveRest(session: Long, on: Boolean)
    /** The picture's decoder starts anew at the host's next key frame. */
    external fun requestKeyframe(session: Long)

    // ---- the picture's numbers and the controller

    /** Shown a second, a picture's time in the decoder (ms), dropped since joining; negative when not known. */
    external fun setShownStats(session: Long, shownFps: Double, decodeMs: Double, dropped: Long)
    /** Disconnect controller (true), or connect it again. */
    external fun setControllerOff(session: Long, off: Boolean)
    /** The touchpad's two fingers: [id0, x0, y0, id1, x1, y1], x 0..1919, y 0..1079, id -1 for none. */
    external fun setTouches(session: Long, touches: IntArray)
    /** The motion sensors: [gyro x, y, z in rad/s, accel x, y, z in g] in SDL's axes, or null (it lies still). */
    external fun setMotion(session: Long, motion: FloatArray?, timeUs: Long)
    /** The same for one's own console or game computer (a ConsoleSession's handle). */
    external fun ownTouches(handle: Long, touches: IntArray)
    external fun ownMotion(handle: Long, motion: FloatArray?, timeUs: Long)

    // ---- the controller's extras: the stream menu's buttons, the D-pad as the touchpad

    external fun padfxNew(): Long
    external fun padfxFree(fx: Long)
    /** Native's button bits held together, 0 none. */
    external fun padfxMenuButtons(fx: Long, buttons: Int)
    /** Swipe with the D-pad: how far one press moves (1..1079; 0 off), the buttons that switch. */
    external fun padfxDpadTouch(fx: Long, step: Int, switchButtons: Int)
    /**
     * The controller as read into what goes to the game: [flags (PADFX_*), buttons, l2, r2, lx, ly,
     * rx, ry, the D-pad finger's id (-1 none), its x, its y].
     */
    external fun padfxApply(fx: Long, buttons: Int, l2: Int, r2: Int, lx: Int, ly: Int, rx: Int, ry: Int, nowMs: Long): IntArray
    /** A button's bit from the desktop's numbering (1 Cross … 16 PS); 0 for 0. */
    external fun buttonFromIndex(index: Int): Int

    // ---- sounds and the microphone

    /** A sound's recording by name (SOUND_*): web/sounds/<name>.flac in the assets; null for an unknown kind. */
    external fun soundFile(kind: Int): String?
    /** When the speaker test's parts start, in ms: left, right, both, the end. */
    external fun speakerSteps(): IntArray
    /** How loud the microphone hears one (mono), 0..100; the mark from which the others hear one. */
    external fun voiceLevel(pcm: ShortArray, frames: Int): Int
    external fun voiceGate(): Int

    // ---- the keyboard and the mouse (a KeyMouse's keypad)

    external fun keypadUnbindAll(keypad: Long)
    external fun keypadBind(keypad: Long, function: Int, input: Int)
    /** aimButton: 0 L2, 1 L1, 2 none; curve: four points. */
    external fun keypadOptions(keypad: Long, rightStick: Boolean, sensX: Double, sensY: Double, curve: DoubleArray, deadZone: Double,
        smoothingMs: Int, aimFactor: Double, aimButton: Int, invertY: Boolean, walk: Double)

    const val PADFX_MENU = 1
    const val PADFX_AGAIN = 2

    const val SOUND_SPEAKER_TEST = 0
    const val SOUND_TURN_SOON = 1
    const val SOUND_TURN_NOW = 2

    /** The buttons' names in the desktop's numbering, for its lists (0 None … 16 PS). */
    val BUTTON_NAMES = listOf("None", "Cross", "Circle", "Square", "Triangle", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
        "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS")
    /** The same as key caps. */
    val BUTTON_CAPS = listOf("", "✕", "○", "□", "△", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
        "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS")

    /** Buttons in the desktop's numbering as Native's bits held together. */
    fun bitsOf(indices: List<Int>): Int = indices.fold(0) { bits, i -> bits or buttonFromIndex(i) }
}

/**
 * One of the apps' sounds, played once (a turn's note, the speaker test); stop() ends it early. Recorded:
 * web/sounds/<name>.flac (scripts/sounds/make_real_sounds.py), the desktop's and the page's file, decoded by
 * the system's own decoder into 16-bit stereo at 48 kHz once, then kept.
 */
class CtSound(context: Context, kind: Int) {
    private val pcm: ShortArray = pcmOf(context, kind)
    @Volatile private var stopped = false
    private var track: AudioTrack? = null

    /** How long it plays, in ms. */
    val durationMs: Long get() = pcm.size / 2 * 1000L / 48000

    /** Plays it on a thread of its own; `done` on that thread at the end (or when it could not play). */
    fun play(done: (Boolean) -> Unit = {}) {
        if (pcm.isEmpty()) return done(false)
        thread(name = "ct-sound") {
            val t = runCatching {
                AudioTrack.Builder()
                    .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
                    .setAudioFormat(AudioFormat.Builder().setSampleRate(48000).setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build())
                    .setBufferSizeInBytes(maxOf(AudioTrack.getMinBufferSize(48000, AudioFormat.CHANNEL_OUT_STEREO, AudioFormat.ENCODING_PCM_16BIT), 48000 / 5 * 4))
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .build()
            }.getOrNull()
            if (t == null || t.state != AudioTrack.STATE_INITIALIZED) {
                t?.release()
                done(false)
                return@thread
            }
            synchronized(this) { track = t }
            SoundDevices.route(t) // Settings › Sound › Devices: the chosen speakers
            var ok = true
            runCatching {
                t.play()
                var at = 0
                while (at < pcm.size && !stopped) {
                    val n = t.write(pcm, at, minOf(4800, pcm.size - at))
                    if (n <= 0) { ok = n == 0; break }
                    at += n
                }
                // What is still buffered plays out, unless stopped
                if (!stopped) Thread.sleep(250)
            }.onFailure { ok = false }
            synchronized(this) { track = null }
            runCatching { t.stop() }
            t.release()
            done(ok && !stopped)
        }
    }

    fun stop() {
        stopped = true
        synchronized(this) { track?.let { runCatching { it.pause(); it.flush() } } }
    }

    companion object {
        private val decoded = HashMap<Int, ShortArray>()

        /** The kind's recording as 16-bit stereo at 48 kHz (empty if it could not be read). */
        private fun pcmOf(context: Context, kind: Int): ShortArray = synchronized(decoded) {
            decoded.getOrPut(kind) {
                val name = runCatching { GuestNative.soundFile(kind) }.getOrNull() ?: return@getOrPut ShortArray(0)
                LiveFiles.asset(context, "sounds/$name.flac")?.let { runCatching { decode(it) }.getOrNull() } ?: ShortArray(0)
            }
        }

        /** A short FLAC (48 kHz stereo, as the apps' sounds are made) decoded whole, with MediaExtractor and MediaCodec. */
        private fun decode(data: ByteArray): ShortArray {
            val extractor = MediaExtractor()
            extractor.setDataSource(object : MediaDataSource() {
                override fun readAt(position: Long, buffer: ByteArray, offset: Int, size: Int): Int {
                    if (position >= data.size) return -1
                    val n = minOf(size.toLong(), data.size - position).toInt()
                    System.arraycopy(data, position.toInt(), buffer, offset, n)
                    return n
                }
                override fun getSize(): Long = data.size.toLong()
                override fun close() {}
            })
            val codec: MediaCodec
            try {
                extractor.selectTrack(0)
                val format = extractor.getTrackFormat(0)
                codec = MediaCodec.createDecoderByType(format.getString(MediaFormat.KEY_MIME)!!)
                codec.configure(format, null, null, 0)
                codec.start()
            } catch (e: Exception) {
                extractor.release()
                throw e
            }
            val out = java.io.ByteArrayOutputStream()
            var floats = false
            val info = MediaCodec.BufferInfo()
            var inputDone = false
            try {
                while (true) {
                    if (!inputDone) {
                        val i = codec.dequeueInputBuffer(5000)
                        if (i >= 0) {
                            val n = extractor.readSampleData(codec.getInputBuffer(i)!!, 0)
                            if (n < 0) {
                                codec.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                                inputDone = true
                            } else {
                                codec.queueInputBuffer(i, 0, n, extractor.sampleTime, 0)
                                extractor.advance()
                            }
                        }
                    }
                    val o = codec.dequeueOutputBuffer(info, 5000)
                    if (o == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                        // A decoder may hand out floats (AudioFormat.ENCODING_PCM_FLOAT, 4)
                        floats = codec.outputFormat.let { it.containsKey("pcm-encoding") && it.getInteger("pcm-encoding") == 4 }
                    } else if (o >= 0) {
                        val buf = codec.getOutputBuffer(o)!!.duplicate().order(java.nio.ByteOrder.LITTLE_ENDIAN)
                        buf.position(info.offset)
                        buf.limit(info.offset + info.size)
                        if (floats) {
                            val f = buf.asFloatBuffer()
                            while (f.hasRemaining()) {
                                val v = (f.get().coerceIn(-1f, 1f) * 32767f).toInt()
                                out.write(v and 0xff)
                                out.write((v shr 8) and 0xff)
                            }
                        } else {
                            val bytes = ByteArray(buf.remaining())
                            buf.get(bytes)
                            out.write(bytes)
                        }
                        codec.releaseOutputBuffer(o, false)
                        if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) break
                    }
                }
            } finally {
                runCatching { codec.stop() }
                codec.release()
                extractor.release()
            }
            val bytes = out.toByteArray()
            val shorts = ShortArray(bytes.size / 2)
            java.nio.ByteBuffer.wrap(bytes).order(java.nio.ByteOrder.LITTLE_ENDIAN).asShortBuffer().get(shorts)
            return shorts
        }

        /** A turn's sound with a short buzz of the device (a phone's, not the controller's). */
        fun turn(context: Context, kind: Int) {
            CtSound(context, kind).play()
            val ms = if (kind == GuestNative.SOUND_TURN_NOW) 60L else 30L
            runCatching {
                val vibrator = if (Build.VERSION.SDK_INT >= 31)
                    context.getSystemService(android.os.VibratorManager::class.java)?.defaultVibrator
                else
                    @Suppress("DEPRECATION") context.getSystemService(android.os.Vibrator::class.java)
                if (vibrator != null && vibrator.hasVibrator()) {
                    if (Build.VERSION.SDK_INT >= 26) vibrator.vibrate(VibrationEffect.createOneShot(ms, VibrationEffect.DEFAULT_AMPLITUDE))
                    else @Suppress("DEPRECATION") vibrator.vibrate(ms)
                }
            }
        }
    }
}
