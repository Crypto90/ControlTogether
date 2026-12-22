// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.os.Bundle
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.os.SystemClock
import android.speech.tts.TextToSpeech
import android.speech.tts.UtteranceProgressListener
import android.util.Log
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.min

/**
 * The voice that reads the viewers' chat out loud (Settings › Chat; the desktop's ChatVoice, gui/src/chatvoice.cpp): the
 * one chosen in Android's settings, made into sound here instead of being played by the system, so that the stream gets
 * it too. What is read, and when, the stream's page decides (web/js/live/chat.js, ReadAloud): one text at a time.
 */
object LiveVoice {
    private const val PIECE_MS = 40
    private const val MAKE_MS = 15000L // a voice that takes longer than this is stuck
    private const val MOST_SECONDS = 60
    private const val NONE = "This device has no voice yet: install one in Android's settings, under Text-to-speech."

    private val main = Handler(Looper.getMainLooper())
    private val worker = Handler(HandlerThread("ct-live-voice").apply { start() }.looper)

    /** A WAV file's sound, 16 bit. */
    class Speech(val pcm: ShortArray, val channels: Int, val rate: Int) {
        companion object {
        /** null: it is something else, or nothing is in it. */
        fun read(file: ByteArray): Speech? {
            fun tag(at: Int) = String(file, at, 4, Charsets.ISO_8859_1)
            if (file.size < 12 || tag(0) != "RIFF" || tag(8) != "WAVE") return null
            val b = ByteBuffer.wrap(file).order(ByteOrder.LITTLE_ENDIAN)
            var channels = 0
            var rate = 0
            var at = 12
            while (at + 8 <= file.size) {
                // Written while it was made, its length may not be known in it
                val said = b.getInt(at + 4)
                val size = if (said < 0) file.size - at - 8 else min(said, file.size - at - 8)
                if (tag(at) == "fmt " && size >= 16) {
                    if (b.getShort(at + 22).toInt() != 16) return null
                    channels = b.getShort(at + 10).toInt()
                    rate = b.getInt(at + 12)
                } else if (tag(at) == "data") {
                    if (channels !in 1..2 || rate !in 8000..192000) return null
                    val samples = min(size / 2 / channels, rate * MOST_SECONDS) * channels
                    if (samples == 0) return null
                    val pcm = ShortArray(samples)
                    b.position(at + 8)
                    b.asShortBuffer().get(pcm)
                    return Speech(pcm, channels, rate)
                }
                at += 8 + size + (size and 1)
            }
            return null
        }
        }
    }

    /** The text that is being said; another number, or none, and what is still under way for it is ignored. */
    @Volatile private var now = 0L
    @Volatile private var speaking = false
    private var engine: TextToSpeech? = null // main thread
    private var ready = false

    /** Says `text` and tells `done` (main thread) once it was heard, with what went wrong or ""; "" leaves off. */
    fun say(context: Context, text: String, volume: Double, stream: Boolean, done: (String) -> Unit) {
        val number = ++now
        if (text.isBlank()) return
        val app = context.applicationContext
        val file = File(app.cacheDir, "chat-voice.wav")
        fun over(problem: String) {
            main.post {
                if (now != number) return@post
                now++
                done(problem)
            }
        }
        main.postDelayed({ if (now == number && !speaking) over(NONE) }, MAKE_MS)
        speaking = false
        engine(app) { e ->
            if (now != number) return@engine
            if (e == null) return@engine over(NONE)
            e.setOnUtteranceProgressListener(object : UtteranceProgressListener() {
                override fun onStart(id: String?) {}
                override fun onDone(id: String?) {
                    if (id != number.toString() || now != number) return
                    worker.post {
                        val speech = runCatching { Speech.read(file.readBytes()) }.getOrNull()
                        file.delete()
                        if (now != number) return@post
                        if (speech == null) return@post over(NONE)
                        speaking = true
                        feed(speech, 0, SystemClock.elapsedRealtime(), number, LiveSound.gain(volume), stream) { over("") }
                    }
                }
                @Deprecated("the older of the two", ReplaceWith("onError(id, 0)"))
                override fun onError(id: String?) = onError(id, 0)
                override fun onError(id: String?, code: Int) {
                    Log.w("ControlTogether", "live: the chat's voice failed: $code")
                    if (id == number.toString()) over(NONE)
                }
            })
            if (e.synthesizeToFile(text, Bundle(), file, number.toString()) != TextToSpeech.SUCCESS) over(NONE)
        }
    }

    /** The stream ended: silent at once, and the system's voice is let go. */
    fun stop() {
        now++
        main.post {
            engine?.shutdown()
            engine = null
            ready = false
        }
    }

    /** The system's voice, started with the first text; null where there is none. */
    private fun engine(app: Context, then: (TextToSpeech?) -> Unit) {
        main.post {
            engine?.takeIf { ready }?.let { return@post then(it) }
            engine?.shutdown()
            ready = false
            var made: TextToSpeech? = null
            made = TextToSpeech(app) { status ->
                // Told before the constructor is through where there is no voice at all
                main.post {
                    if (engine !== made) return@post
                    ready = status == TextToSpeech.SUCCESS
                    then(made.takeIf { ready })
                }
            }
            engine = made
        }
    }

    /** As much as has been heard by now, and one piece ahead (worker thread). */
    private fun feed(s: Speech, from: Int, since: Long, number: Long, gain: Float, stream: Boolean, end: () -> Unit) {
        if (now != number) return
        val all = s.pcm.size / s.channels
        val piece = s.rate * PIECE_MS / 1000
        val due = (SystemClock.elapsedRealtime() - since) * s.rate / 1000 + piece
        var at = from
        while (at < all && at + piece <= due) {
            val n = min(piece, all - at)
            LiveNative.voice(s.pcm.copyOfRange(at * s.channels, (at + n) * s.channels), n, s.channels, s.rate, gain, if (stream) 3 else 0, true)
            at += n
        }
        LiveWebPages.speaker()
        if (at >= all) worker.postDelayed(end, PIECE_MS.toLong())
        else worker.postDelayed({ feed(s, at, since, number, gain, stream, end) }, PIECE_MS / 2L)
    }
}
