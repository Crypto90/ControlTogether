// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.media.AudioAttributes
import android.media.MediaCodec
import android.media.MediaDataSource
import android.media.MediaExtractor
import android.media.MediaFormat
import android.media.MediaPlayer
import android.os.Handler
import android.os.HandlerThread
import java.io.File
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * The stream's own sounds, as the desktop's alerts and SceneMusic make them (gui/src/livealerts.cpp,
 * gui/src/scenemusic.cpp): an alert's sound decoded whole into the stream's mix, played out after
 * any still playing (and on this device too where the page says so); a scene's music decoded a
 * quarter of a second ahead into the mix, at its level, fading in and out over 1.5 s when the scene
 * changes. A single track loops; several play in order (or shuffled) and start over; a file that
 * cannot be played is skipped, and when none can, the scene's own track plays. Where a sound comes
 * from: "builtin:<name>" the app's (web/live/sounds, gui/res/sounds), "look:<id>/<file>" a look's,
 * "own:<name>" a file of the player's own (filesDir/live-own). Decoded with MediaExtractor and
 * MediaCodec, the system's own.
 */
object LiveSound {
    private const val RATE = 48000
    private const val FADE_SAMPLES = 1.5 * RATE
    private val worker = HandlerThread("ct-live-sound").apply { start() }
    private val handler = Handler(worker.looper)
    private lateinit var app: Context

    fun init(context: Context) {
        if (!::app.isInitialized) app = context.applicationContext
    }

    /** The desktop's level curve: (v/100)^2. */
    fun gain(volume: Double): Float {
        val v = (volume / 100).coerceIn(0.0, 1.0)
        return (v * v).toFloat()
    }

    /** Where a sound's bytes are: an asset of the APK (bytes), or a file. */
    private sealed class Source {
        class Bytes(val data: ByteArray) : Source()
        class Path(val file: File) : Source()
    }

    private fun source(src: String): Source? {
        if (src.startsWith("builtin:")) {
            val name = src.removePrefix("builtin:")
            if (!LiveFiles.safe(name)) return null
            return LiveFiles.asset(app, "live/sounds/$name.flac")?.let { Source.Bytes(it) }
        }
        if (src.startsWith("look:")) {
            val rest = src.removePrefix("look:")
            val id = rest.substringBefore('/', "")
            val name = rest.substringAfter('/', "")
            if (!LiveFiles.safe(id) || !LiveFiles.safe(name)) return null
            return LiveLooks.file(app, id, name)?.takeIf { it.isFile }?.let { Source.Path(it) }
        }
        if (src.startsWith("own:")) {
            val name = src.removePrefix("own:")
            if (!LiveFiles.safe(name)) return null
            return File(LiveFiles.ownFolder(app), name).takeIf { it.isFile }?.let { Source.Path(it) }
        }
        return null
    }

    // ---- an alert's sound

    private val players = ArrayList<MediaPlayer>()

    /** `on`: the pictures whose viewers hear it, 1 the wide one's, 2 the upright one's, 3 both. */
    fun play(src: String, volume: Double, stream: Boolean, here: Boolean, on: Int = 3) {
        if (!::app.isInitialized) return
        val g = gain(volume)
        handler.post {
            val s = source(src) ?: return@post
            if (here) playHere(s, g)
            if (!stream || !LiveNative.running()) return@post
            val reader = Reader.open(s) ?: return@post
            val out = ShortArrayBuilder()
            try {
                while (out.size < RATE * 2 * 30) { // 30 s at most
                    val chunk = reader.read(4096) ?: break
                    if (chunk.isEmpty()) break
                    for (i in chunk.indices) out.add(sample(chunk[i] * g))
                }
            } finally {
                reader.release()
            }
            if (out.size > 0) LiveNative.pcm(LiveNative.PART_EFFECT, on, out.array(), out.size / 2, 2, RATE)
        }
    }

    /** On this device's speaker too (a Test, a slider, an alert shown here): beside the session's sound, never instead. */
    private fun playHere(s: Source, g: Float) {
        runCatching {
            val p = MediaPlayer()
            p.setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
            when (s) {
                is Source.Path -> p.setDataSource(s.file.absolutePath)
                is Source.Bytes -> p.setDataSource(BytesSource(s.data))
            }
            p.setVolume(g, g)
            p.setOnCompletionListener { done -> synchronized(players) { players.remove(done) }; done.release() }
            p.setOnErrorListener { bad, _, _ -> synchronized(players) { players.remove(bad) }; bad.release(); true }
            p.prepare()
            synchronized(players) { players.add(p) }
            p.start()
        }
    }

    private fun sample(v: Float): Short = (v * 32767f).roundToInt().coerceIn(-32768, 32767).toShort()

    // ---- a scene's music

    /** One scene's music: its list, what plays, how loud and where its fade is. */
    private class Program(val key: String, var list: List<String>, val fallback: String?, val shuffle: Boolean, var gain: Float) {
        var at = -1
        var reader: Reader? = null
        var targetGain = gain
        var fade = 0f
        var fadingOut = false
        var usingFallback = false
    }

    private val programs = ArrayList<Program>()
    private var feeding = false

    /** The scene's music now ([] fades out what plays). */
    fun music(src: List<String>, fallback: String?, shuffle: Boolean, volume: Double) {
        if (!::app.isInitialized) return
        handler.post {
            val g = gain(volume)
            val key = src.joinToString("|") + "/$shuffle/" + (fallback ?: "")
            if (src.isEmpty() && fallback.isNullOrEmpty()) {
                programs.forEach { it.fadingOut = true }
                return@post
            }
            val now = programs.lastOrNull()
            if (now != null && !now.fadingOut && now.key == key) {
                now.targetGain = g // only the level changed
                return@post
            }
            programs.forEach { it.fadingOut = true }
            val list = if (shuffle) src.shuffled() else src
            val p = Program(key, list, fallback, shuffle, g)
            programs.add(p)
            next(p)
            if (!feeding) {
                feeding = true
                handler.post(feed)
            }
        }
    }

    /** Everything stops at once (the stream ended). */
    fun stop() {
        handler.post {
            programs.forEach { it.reader?.release() }
            programs.clear()
        }
        synchronized(players) {
            players.forEach { runCatching { it.stop(); it.release() } }
            players.clear()
        }
    }

    /** The next track that plays; the scene's own when none of the list can. */
    private fun next(p: Program) {
        if (p.list.size == 1 && p.reader != null) {
            p.reader?.rewind() // a single track loops
            return
        }
        p.reader?.release()
        p.reader = null
        if (p.list.isNotEmpty()) {
            repeat(p.list.size) {
                p.at = (p.at + 1) % p.list.size
                if (p.at == 0 && p.shuffle && it > 0) p.list = p.list.shuffled()
                val r = source(p.list[p.at])?.let { s -> Reader.open(s) }
                if (r != null) {
                    p.reader = r
                    return
                }
            }
        }
        val f = p.fallback
        if (!p.usingFallback && !f.isNullOrEmpty()) {
            p.usingFallback = true
            p.list = listOf(f)
            p.at = -1
            next(p)
        }
    }

    /** A quarter of a second ahead in the stream's mix, every 50 ms. */
    private val feed = object : Runnable {
        override fun run() {
            // Gone: what faded out, and music none of whose files could be played
            programs.removeAll { gone -> (gone.reader == null || (gone.fadingOut && gone.fade <= 0f)).also { if (it) gone.reader?.release() } }
            if (programs.isEmpty()) {
                feeding = false
                return
            }
            if (LiveNative.running()) {
                val chunk = 1024
                var rounds = 0
                while (LiveNative.musicQueued() < RATE / 4 && rounds < 12) {
                    rounds++
                    val mix = FloatArray(chunk * 2)
                    for (p in programs) {
                        var done = 0
                        var restarts = 0
                        while (done < chunk && p.reader != null) {
                            val r = p.reader!!
                            val got = r.read(chunk - done)
                            if (got == null || got.isEmpty()) {
                                // At its end: the next track, or the same again (a file that gives nothing is not tried forever)
                                restarts++
                                if (restarts > 3) { r.release(); p.reader = null; break }
                                next(p)
                                continue
                            }
                            val n = got.size / 2
                            val step = (1.0 / FADE_SAMPLES).toFloat()
                            val glide = (1.0 / (0.3 * RATE)).toFloat()
                            for (i in 0 until n) {
                                p.fade = if (p.fadingOut) max(0f, p.fade - step) else min(1f, p.fade + step)
                                // The level moves over 0.3 s when only it changed
                                p.gain += (p.targetGain - p.gain) * glide
                                val g = p.gain * p.fade
                                mix[(done + i) * 2] += got[i * 2] * g
                                mix[(done + i) * 2 + 1] += got[i * 2 + 1] * g
                            }
                            done += n
                        }
                    }
                    val pcm = ShortArray(chunk * 2) { sample(mix[it]) }
                    LiveNative.pcm(LiveNative.PART_MUSIC, 0, pcm, chunk, 2, RATE)
                }
            }
            handler.postDelayed(this, 50)
        }
    }

    // ---- decoding: MediaExtractor + MediaCodec, out as 48 kHz stereo floats

    private class BytesSource(private val data: ByteArray) : MediaDataSource() {
        override fun readAt(position: Long, buffer: ByteArray, offset: Int, size: Int): Int {
            if (position >= data.size) return -1
            val n = min(size.toLong(), data.size - position).toInt()
            System.arraycopy(data, position.toInt(), buffer, offset, n)
            return n
        }
        override fun getSize(): Long = data.size.toLong()
        override fun close() {}
    }

    /** A file read in pieces, at 48 kHz stereo (resampled where it is not). */
    private class Reader private constructor(private val source: Source) {
        private val extractor = MediaExtractor()
        private var codec: MediaCodec? = null
        private var inputDone = false
        private var ended = false
        private var rate = RATE
        private var channels = 2
        private var floatOut = false
        private var pending = FloatArray(0) // decoded, at the file's rate, interleaved at its channels
        private var pendingAt = 0
        // the resampler: between the frame `cur` and the next one, `nxt`
        private var phase = 0.0
        private var curL = 0f
        private var curR = 0f
        private var nxtL = 0f
        private var nxtR = 0f
        private var fl = 0f // the frame `frame()` read
        private var fr = 0f
        private var primed = false
        private var finished = false

        companion object {
            fun open(source: Source): Reader? {
                val r = Reader(source)
                return if (runCatching { r.start() }.isSuccess) r else { r.release(); null }
            }
        }

        private fun start() {
            when (source) {
                is Source.Path -> extractor.setDataSource(source.file.absolutePath)
                is Source.Bytes -> extractor.setDataSource(BytesSource(source.data))
            }
            val track = (0 until extractor.trackCount).firstOrNull {
                extractor.getTrackFormat(it).getString(MediaFormat.KEY_MIME)?.startsWith("audio/") == true
            } ?: error("no sound in it")
            extractor.selectTrack(track)
            val format = extractor.getTrackFormat(track)
            rate = format.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            channels = format.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
            val c = MediaCodec.createDecoderByType(format.getString(MediaFormat.KEY_MIME)!!)
            try {
                c.configure(format, null, null, 0)
                c.start()
            } catch (e: Exception) {
                c.release()
                throw e
            }
            codec = c
        }

        fun rewind() {
            runCatching {
                extractor.seekTo(0, MediaExtractor.SEEK_TO_CLOSEST_SYNC)
                codec?.flush()
            }
            inputDone = false
            ended = false
            pending = FloatArray(0)
            pendingAt = 0
            phase = 0.0
            primed = false
            finished = false
        }

        fun release() {
            runCatching { codec?.stop() }
            runCatching { codec?.release() }
            codec = null
            runCatching { extractor.release() }
        }

        /** More decoded samples at the file's rate; false at its end (or when the decoder gives nothing). */
        private fun decodeMore(): Boolean {
            val c = codec ?: return false
            val info = MediaCodec.BufferInfo()
            repeat(200) {
                if (!inputDone) {
                    val i = c.dequeueInputBuffer(2000)
                    if (i >= 0) {
                        val buf = c.getInputBuffer(i)!!
                        val n = extractor.readSampleData(buf, 0)
                        if (n < 0) {
                            c.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                            inputDone = true
                        } else {
                            c.queueInputBuffer(i, 0, n, extractor.sampleTime, 0)
                            extractor.advance()
                        }
                    }
                }
                val o = c.dequeueOutputBuffer(info, 2000)
                if (o == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                    val f = c.outputFormat
                    rate = f.getInteger(MediaFormat.KEY_SAMPLE_RATE)
                    channels = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
                    // A decoder may hand out floats (AudioFormat.ENCODING_PCM_FLOAT, 4)
                    floatOut = f.containsKey("pcm-encoding") && f.getInteger("pcm-encoding") == 4
                } else if (o >= 0) {
                    val eos = info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0
                    if (info.size > 0) {
                        val buf = c.getOutputBuffer(o)!!.duplicate().order(java.nio.ByteOrder.LITTLE_ENDIAN)
                        buf.position(info.offset)
                        buf.limit(info.offset + info.size)
                        val out: FloatArray
                        if (floatOut) {
                            val floats = buf.asFloatBuffer()
                            out = FloatArray(floats.remaining())
                            floats.get(out)
                        } else {
                            val shorts = buf.asShortBuffer()
                            out = FloatArray(shorts.remaining())
                            for (k in out.indices) out[k] = shorts.get() / 32768f
                        }
                        c.releaseOutputBuffer(o, false)
                        pending = out
                        pendingAt = 0
                        return true
                    }
                    c.releaseOutputBuffer(o, false)
                    if (eos) return false
                }
            }
            return false
        }

        /** The next frame at the file's rate, as stereo, into fl/fr; false at the end. */
        private fun frame(): Boolean {
            while (pendingAt + channels > pending.size) {
                if (ended || !decodeMore()) {
                    ended = true
                    return false
                }
            }
            fl = pending[pendingAt]
            fr = if (channels > 1) pending[pendingAt + 1] else fl
            pendingAt += channels
            return true
        }

        /** Up to `frames` frames, 48 kHz stereo interleaved; empty or null at the end. */
        fun read(frames: Int): FloatArray? {
            val out = FloatArray(frames * 2)
            var n = 0
            if (rate == RATE) {
                while (n < frames && frame()) {
                    out[n * 2] = fl
                    out[n * 2 + 1] = fr
                    n++
                }
            } else {
                val step = rate.toDouble() / RATE
                if (!primed) {
                    if (!frame()) return null
                    curL = fl; curR = fr
                    if (frame()) { nxtL = fl; nxtR = fr } else { nxtL = curL; nxtR = curR; finished = true }
                    primed = true
                }
                while (n < frames && !finished) {
                    val t = phase.toFloat()
                    out[n * 2] = curL + (nxtL - curL) * t
                    out[n * 2 + 1] = curR + (nxtR - curR) * t
                    n++
                    phase += step
                    while (phase >= 1.0) {
                        phase -= 1.0
                        curL = nxtL; curR = nxtR
                        if (!frame()) {
                            finished = true
                            break
                        }
                        nxtL = fl; nxtR = fr
                    }
                }
            }
            return if (n == frames) out else out.copyOf(n * 2)
        }
    }

    /** A growing array of samples. */
    private class ShortArrayBuilder {
        private var data = ShortArray(48000)
        var size = 0
            private set
        fun add(v: Short) {
            if (size == data.size) data = data.copyOf(data.size * 2)
            data[size++] = v
        }
        fun array(): ShortArray = data
    }
}
