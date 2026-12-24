// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONObject

/** What the waiting card shows (web/js/queuewait.js's state, the desktop's ViewerQueueGuest::State()). */
data class QueueView(
    /** "joining", "wait", "next", "called", "playing", or over: "missed", "done", "removed", "gone", "closed", "full". */
    val state: String = "joining",
    /** The code to type after !join in the streamer's Twitch chat. */
    val code: String = "",
    /** Our place in line from 1 (0 while not in line). */
    val place: Int = 0,
    val name: String = "",
    /** Our Twitch name is proven (the streamer's app heard !join with our code). */
    val twitch: Boolean = false,
    /** That name can go for a new code (askNewCode()): the queue server and the streamer's app know how. */
    val newCode: Boolean = false,
    /** What we may use while playing, as the streamer said ("" not said yet). */
    val rights: String = "",
    val host: String = "",
    val title: String = "",
    /** The streamer's Twitch login while live there. */
    val channel: String = "",
    val seats: Int = 1,
    val round: Int = 0,
    val endsMs: Int = 0,
    val count: Int = 0,
    val onlyTwitch: Boolean = false,
    /** The streamer's app reads "!join CODE" in its Twitch chat (a phone that hosts does not): the code shows only then. */
    val chat: Boolean = true,
    val playing: List<String> = emptyList(),
    val next: List<String> = emptyList(),
    val error: String = "",
) {
    val over: Boolean get() = state in QueueWait.OVER
    val microphone: Boolean get() = rights.getOrNull(0) == 'm'
    val camera: Boolean get() = rights.getOrNull(1) == 'c'
    val chatOn: Boolean get() = rights.getOrNull(2) == 'h'
}

/**
 * A viewer's place in a streamer's viewer queue (docs/viewer-queue.md), as the page's web/js/queuewait.js:
 * gets in line on the queue server (psrpt_queue.php next to the room links), asks for its place every few
 * seconds, plays a sound when we are next and when it is our turn, and hands over the invite and the
 * one-time ticket until they are taken (onCalled). It goes on asking while we play: the streamer's word says when the turn
 * is over. The place (entry and token) is kept for as long as the app runs, so that opening the same queue
 * again keeps it.
 */
class QueueWait(
    val queue: String,
    name: String,
    /** "phone" (a phone or tablet), "app" (a TV): how the streamer's list says we join. */
    private val kind: String,
    private val scope: CoroutineScope,
    /** Our turn. False where it cannot be taken yet: said again with the next answer then. */
    private val onCalled: (invite: String, ticket: String) -> Boolean,
    /** GuestNative.SOUND_TURN_SOON when we are next, SOUND_TURN_NOW when it is our turn. */
    private val onSound: (Int) -> Unit,
) {
    companion object {
        /** A viewer's states that end its waiting: the card says why, and nothing more is asked. */
        val OVER = setOf("missed", "done", "removed", "gone", "closed", "full")

        /** "#q=<16 hex>" in a link (the page's address of a queue without a room link): the queue's id, "" for none. */
        fun inLink(text: String): String =
            Regex("(?:^#|[#&])q=([0-9a-f]{16})(?:&|$)").find(text.trim())?.groupValues?.get(1) ?: ""

        /** Which sound a change of state asks for, as the page's: soon when we are next, now when it is our turn, else 0. */
        fun soundFor(before: String, now: String): Int = when {
            now == before -> 0
            now == "called" -> GuestNative.SOUND_TURN_NOW
            now == "next" && before != "called" && before != "playing" -> GuestNative.SOUND_TURN_SOON
            else -> 0
        }

        /** The queue server: next to the room links (psrpt_links.php → psrpt_queue.php), as the desktop's. */
        fun serverUrl(): String = HostNative.text(HostNative.roomLinksServer()).replace("psrpt_links.php", "psrpt_queue.php")

        /** Our places by queue (entry, token), for as long as the app runs. */
        private val places = HashMap<String, Pair<String, String>>()

        private fun hex(bytes: Int): String {
            val b = ByteArray(bytes)
            java.security.SecureRandom().nextBytes(b)
            return b.joinToString("") { "%02x".format(it.toInt() and 0xff) }
        }
    }

    private val name = name.trim().take(32)
    private val entry: String
    private val token: String
    private val _state = MutableStateFlow(QueueView())
    val state: StateFlow<QueueView> = _state
    @Volatile var ready = false
    @Volatile private var stopped = false
    private var called = ""
    /** New codes asked for: an answer to what was asked before one says nothing any more. */
    @Volatile private var codes = 0
    private var job: Job? = null

    init {
        val kept = synchronized(places) { places[queue] }
        if (kept != null) {
            entry = kept.first
            token = kept.second
        } else {
            entry = hex(8)
            token = hex(16)
            synchronized(places) { places[queue] = entry to token }
        }
    }

    /** One request to the queue server; null when no answer came. */
    private suspend fun post(action: String, vararg extra: Pair<String, String>): JSONObject? = withContext(Dispatchers.IO) {
        runCatching {
            val c = URL(serverUrl()).openConnection() as HttpURLConnection
            c.requestMethod = "POST"
            c.connectTimeout = 8000
            c.readTimeout = 10000
            c.doOutput = true
            c.useCaches = false
            c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
            c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
            val fields = listOf("v" to "1", "action" to action, "queue" to queue, "entry" to entry, "token" to token) + extra
            val body = fields.joinToString("&") { (k, v) -> k + "=" + URLEncoder.encode(v, "UTF-8") }
            c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
            try {
                val stream = if (c.responseCode >= 400) c.errorStream else c.inputStream
                val text = stream?.use { String(it.readBytes(), Charsets.UTF_8) } ?: ""
                JSONObject(text)
            } finally {
                c.disconnect()
            }
        }.getOrNull()
    }

    private fun change(next: QueueView) {
        val before = _state.value.state
        _state.value = next
        val sound = soundFor(before, next.state)
        if (sound != 0) onSound(sound)
    }

    /** Gets in line (again: the same place), then asks for it until the waiting is over. */
    fun start(ready: Boolean) {
        this.ready = ready
        job?.cancel()
        job = scope.launch {
            // The next wait in ms: 0 over, below 0 the join again (it did not arrive)
            var wait = join()
            while (!stopped && wait != 0L) {
                delay(kotlin.math.abs(wait))
                if (stopped) break
                wait = if (wait < 0) join() else poll()
            }
        }
    }

    /** Join: the next wait in ms (0: over, below 0: join again then). */
    private suspend fun join(): Long {
        val a = post("join", "name" to name, "kind" to kind, "ready" to if (ready) "1" else "0")
        if (stopped) return 0
        if (a == null) {
            change(_state.value.copy(error = "The queue cannot be reached right now. Trying again…"))
            return -5000L // asked again with a join
        }
        if (!a.optBoolean("ok")) return over(a)
        change(_state.value.copy(state = "wait", code = a.optString("code"), error = ""))
        return poll()
    }

    /** Not in line any more, or not let in: the card says why; a few tries too many waits a minute. */
    private fun over(a: JSONObject): Long {
        val code = a.optString("code").ifEmpty { "gone" }
        if (code == "rate_limited") {
            change(_state.value.copy(error = "Too many tries from here: once more in a minute."))
            return -60000L // a new place only from a join: getting in line again in a minute
        }
        stopped = true
        forget()
        change(_state.value.copy(state = if (code == "out") "removed" else code, error = a.optString("error")))
        return 0
    }

    /** The name from the chat on our place is not ours: a new code to type, and the place stays (QueueView.newCode). */
    fun askNewCode() {
        if (stopped || !_state.value.newCode) return
        codes++
        change(_state.value.copy(newCode = false))
        scope.launch {
            val a = post("code")
            val code = a?.optString("code").orEmpty()
            if (stopped || a?.optBoolean("ok") != true || code.isEmpty()) return@launch
            codes++
            change(_state.value.copy(code = code, twitch = false, name = name, error = ""))
        }
    }

    /** One look at our place: the next wait in ms (0: over). */
    private suspend fun poll(): Long {
        if (stopped) return 0
        val asked = codes
        val a = post("poll", "ready" to if (ready) "1" else "0")
        if (stopped) return 0
        if (asked != codes) return 1000L
        if (a == null) {
            change(_state.value.copy(error = "The queue cannot be reached right now. Trying again…"))
            return 5000L
        }
        if (!a.optBoolean("ok")) {
            // Not in line any more while we were called or played: the turn is over
            val now = _state.value.state
            if (a.optString("code") == "out" && (now == "playing" || now == "called")) return over(JSONObject().put("code", "done"))
            return over(a)
        }
        val you = a.optJSONObject("you") ?: JSONObject()
        val about = a.optJSONObject("queue") ?: JSONObject()
        val line = a.optJSONObject("line") ?: JSONObject()
        fun names(key: String): List<String> = line.optJSONArray(key)?.let { arr -> (0 until arr.length()).mapNotNull { arr.opt(it) as? String } }.orEmpty()
        val now = you.optString("state").ifEmpty { "wait" }
        change(QueueView(
            state = now,
            code = you.optString("code").ifEmpty { _state.value.code },
            place = you.optInt("place"),
            name = if (you.has("name")) you.optString("name") else name,
            twitch = you.optBoolean("twitch"),
            newCode = you.optBoolean("new_code"),
            rights = you.optString("rights"),
            host = about.optString("host"),
            title = about.optString("title"),
            channel = about.optString("twitch"),
            seats = about.optInt("seats", 1),
            round = about.optInt("round"),
            endsMs = about.optInt("ends"),
            count = about.optInt("count"),
            onlyTwitch = about.optBoolean("only_twitch"),
            // The streamer's app reads "!join CODE" in its chat (older ones did not say: they do)
            chat = about.optBoolean("chat", true),
            playing = names("playing"),
            next = names("next"),
        ))
        if (now in OVER) {
            stopped = true
            forget()
            return 0
        }
        val ticket = you.optString("ticket")
        val invite = you.optString("invite")
        if (now == "called" && ticket.isNotEmpty() && invite.isNotEmpty() && ticket != called && onCalled(invite, ticket)) called = ticket
        val wait = a.optLong("poll", 3000L).coerceIn(1000L, 15000L)
        return if (now == "next" || now == "called") minOf(wait, 2000L) else wait
    }

    private fun forget() {
        synchronized(places) { if (places[queue]?.first == entry) places.remove(queue) }
    }

    /** Leaves the line (or forgets a turn that is over). */
    fun leave() {
        val was = stopped
        stopped = true
        job?.cancel()
        job = null
        forget()
        // The place goes by itself a minute later if this does not arrive
        if (!was) scope.launch { post("leave") }
    }
}
