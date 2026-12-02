// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.os.Build
import android.view.Surface
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread

/** A player in the room, from the session's state. */
data class Player(
    val slot: Int,
    val name: String,
    val host: Boolean,
    val inControl: Boolean,
    val canControl: Boolean,
    val controller: Int,
    val web: Boolean,
    val supporter: Boolean,
    val mayWake: Boolean,
)

data class RoomState(
    val you: Int,
    val mode: String,
    val width: Int,
    val height: Int,
    val fps: Int,
    val ps5: Boolean,
    val source: Int,
    val asleep: Boolean,
    val players: List<Player>,
) {
    val me: Player? get() = players.firstOrNull { it.slot == you }
    val hostName: String get() = players.firstOrNull { it.host }?.name ?: ""

    companion object {
        fun parse(text: String): RoomState? = runCatching {
            val o = JSONObject(text)
            val list = o.optJSONArray("players")
            val players = (0 until (list?.length() ?: 0)).map { i ->
                val p = list!!.getJSONObject(i)
                Player(
                    slot = p.optInt("slot"),
                    name = p.optString("name"),
                    host = p.optBoolean("host"),
                    inControl = p.optBoolean("inControl"),
                    canControl = p.optBoolean("canControl"),
                    controller = p.optInt("controller"),
                    web = p.optBoolean("web"),
                    supporter = p.optBoolean("supporter"),
                    mayWake = p.optBoolean("mayWake"),
                )
            }
            RoomState(
                you = o.optInt("you"),
                mode = o.optString("mode"),
                width = o.optInt("width"),
                height = o.optInt("height"),
                fps = o.optInt("fps"),
                ps5 = o.optBoolean("ps5", true),
                source = o.optInt("source"),
                asleep = o.optBoolean("asleep"),
                players = players,
            )
        }.getOrNull()
    }
}

data class ChatLine(val seq: Int, val up: Int, val slot: Int, val name: String, val text: String, val own: Boolean, val history: Boolean)

data class Stats(val rttMs: Int, val fps: Double, val kbps: Double, val lost: Long)

sealed class Phase {
    data object Connecting : Phase()
    data object Waiting : Phase()
    data object Playing : Phase()
    data class Failed(val why: String) : Phase()
    data class Ended(val reason: Int) : Phase()
}

/**
 * One visit to a friend's session: joins on a thread of its own, plays the sound, takes the
 * controller and the surface for the picture, and says what happens through its flows.
 */
class GuestSession(
    private val invite: String,
    private val name: String,
    private val playerId: Long,
    controller: Int,
    private val onRumble: (Int, Int) -> Unit,
) : SessionListener {
    private val _phase = MutableStateFlow<Phase>(Phase.Connecting)
    val phase: StateFlow<Phase> = _phase
    private val _room = MutableStateFlow<RoomState?>(null)
    val room: StateFlow<RoomState?> = _room
    private val _chat = MutableStateFlow<List<ChatLine>>(emptyList())
    val chat: StateFlow<List<ChatLine>> = _chat
    private val _stats = MutableStateFlow<Stats?>(null)
    val stats: StateFlow<Stats?> = _stats

    private val lock = Any()
    private var handle = 0L
    private var started = false
    private var connecting = false
    private var closed = false
    private var surface: Surface? = null
    private var controllerKind = controller
    private val audio = AudioOut()

    fun begin() {
        thread(name = "ct-join") {
            val error = arrayOfNulls<String>(1)
            val h = Native.create(invite, name, playerId, controllerKind, this, error)
            if (h == 0L) {
                _phase.value = Phase.Failed(error[0] ?: "This is not an invite.")
                return@thread
            }
            synchronized(lock) {
                if (closed) {
                    Native.free(h)
                    return@thread
                }
                handle = h
                connecting = true
            }
            val why = Native.connect(h)
            var leave = false
            synchronized(lock) {
                connecting = false
                leave = closed
            }
            if (leave) { // left while joining: only this thread may free it now
                Native.free(h)
                audio.release()
                return@thread
            }
            synchronized(lock) {
                if (closed)
                    return@thread
                if (why != null) {
                    _phase.value = Phase.Failed(why)
                    return@thread
                }
                Native.start(h)
                started = true
                Native.setSurface(h, surface)
            }
            _phase.value = Phase.Playing
            // The numbers for the statistics, once a second
            while (true) {
                Thread.sleep(1000)
                synchronized(lock) {
                    if (closed || handle == 0L)
                        return@thread
                    val o = JSONObject(String(Native.stats(handle), Charsets.UTF_8))
                    _stats.value = Stats(o.optInt("rtt"), o.optDouble("fps"), o.optDouble("kbps"), o.optLong("lost"))
                }
            }
        }
    }

    fun setSurface(s: Surface?) = synchronized(lock) {
        surface = s
        if (started && !closed)
            Native.setSurface(handle, s)
    }

    fun setPad(p: PadState) = synchronized(lock) {
        if (started && !closed)
            Native.setPad(handle, p.buttons, p.l2, p.r2, p.lx, p.ly, p.rx, p.ry)
    }

    fun setController(kind: Int) = synchronized(lock) {
        controllerKind = kind
        if (started && !closed)
            Native.setController(handle, kind)
    }

    fun setBattery(percent: Int) = synchronized(lock) {
        if (started && !closed)
            Native.setBattery(handle, percent)
    }

    fun send(text: String) = synchronized(lock) {
        if (started && !closed && text.isNotBlank())
            Native.chat(handle, text.trim().toByteArray(Charsets.UTF_8))
    }

    fun read(seq: Int) = synchronized(lock) {
        if (started && !closed)
            Native.chatRead(handle, seq)
    }

    fun wake() = synchronized(lock) {
        if (started && !closed)
            Native.wake(handle)
    }

    /** Leaves: says goodbye to the host off the main thread. */
    fun close() {
        val h: Long
        synchronized(lock) {
            if (closed)
                return
            closed = true
            h = handle
            handle = 0L
            if (h != 0L)
                Native.cancel(h)
            if (connecting)
                return // the joining thread frees it once connect() has returned
        }
        thread(name = "ct-leave") {
            if (h != 0L)
                Native.free(h)
            audio.release()
        }
    }

    // ---- SessionListener (the native side's threads)

    override fun onWaiting() {
        _phase.value = Phase.Waiting
    }

    override fun onState(json: ByteArray) {
        RoomState.parse(String(json, Charsets.UTF_8))?.let { _room.value = it }
    }

    override fun onChat(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val line = ChatLine(
            seq = o.optInt("seq"), up = o.optInt("up"), slot = o.optInt("slot"), name = o.optString("name"),
            text = o.optString("text"), own = o.optBoolean("own"), history = o.optBoolean("history"),
        )
        val list = _chat.value.filterNot { it.seq == line.seq && line.seq != 0 }
        _chat.value = (list + line).sortedBy { it.seq }.takeLast(200)
    }

    override fun onAudio(pcm: ShortArray, count: Int, channels: Int, rate: Int) {
        audio.write(pcm, count, channels, rate)
    }

    override fun onRumble(left: Int, right: Int) {
        onRumble.invoke(left, right)
    }

    override fun onEnded(reason: Int) {
        _phase.value = Phase.Ended(reason)
    }

    override fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray? = runCatching {
        val c = URL(url).openConnection() as HttpURLConnection
        c.requestMethod = "POST"
        c.connectTimeout = timeoutMs
        c.readTimeout = timeoutMs
        c.doOutput = true
        c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
        c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
        c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
        val status = c.responseCode
        val stream = if (status >= 400) c.errorStream else c.inputStream
        val text = stream?.use { it.readBytes().take(64 * 1024).toByteArray() } ?: ByteArray(0)
        c.disconnect()
        "$status\n".toByteArray() + text
    }.getOrNull()
}

/** The game's sound: as little buffered as the device allows, newest first when it falls behind. */
class AudioOut {
    private var track: AudioTrack? = null
    private var channels = 0
    private var rate = 0

    @Synchronized
    fun write(pcm: ShortArray, count: Int, ch: Int, r: Int) {
        if (track == null || ch != channels || r != rate) {
            releaseLocked()
            val mask = if (ch == 1) AudioFormat.CHANNEL_OUT_MONO else AudioFormat.CHANNEL_OUT_STEREO
            val min = AudioTrack.getMinBufferSize(r, mask, AudioFormat.ENCODING_PCM_16BIT)
            val builder = AudioTrack.Builder()
                .setAudioAttributes(
                    AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_MOVIE)
                        .build()
                )
                .setAudioFormat(
                    AudioFormat.Builder()
                        .setSampleRate(r)
                        .setChannelMask(mask)
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                        .build()
                )
                .setBufferSizeInBytes(maxOf(min, r / 10 * ch * 2)) // at most about 100 ms waiting
                .setTransferMode(AudioTrack.MODE_STREAM)
            if (Build.VERSION.SDK_INT >= 26)
                builder.setPerformanceMode(AudioTrack.PERFORMANCE_MODE_LOW_LATENCY)
            track = runCatching { builder.build().also { it.play() } }.getOrNull()
            channels = ch
            rate = r
        }
        track?.write(pcm, 0, count, AudioTrack.WRITE_NON_BLOCKING)
    }

    @Synchronized
    fun release() = releaseLocked()

    private fun releaseLocked() {
        track?.let {
            runCatching { it.stop() }
            it.release()
        }
        track = null
    }
}
