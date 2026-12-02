// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.util.Base64
import android.view.Surface
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONArray
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import kotlin.concurrent.thread

/** A console the network shows (ct_finder). */
data class FoundConsole(
    val host: String,
    val name: String,
    val ps5: Boolean,
    val target: Int,
    /** "ready", "standby" (resting) or "unknown". */
    val state: String,
    val id: String,
    val firmware: String,
    val running: String,
)

/** A console this app is registered with: what ct_console_register gave, kept. */
data class MyConsole(
    val id: String,
    val host: String,
    val name: String,
    val ps5: Boolean,
    /** The registration as JSON ({"key","morning",...}). */
    val registration: String,
) {
    val key: String get() = runCatching { JSONObject(registration).optString("key") }.getOrDefault("")
}

/** Registered consoles and the PSN account id, kept in the app's settings. */
class ConsoleStore(context: Context) {
    private val prefs = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    fun list(): List<MyConsole> = runCatching {
        val a = JSONArray(prefs.getString("consoles", "[]"))
        (0 until a.length()).map { a.getJSONObject(it) }.map {
            MyConsole(it.optString("id"), it.optString("host"), it.optString("name"), it.optBoolean("ps5"), it.optString("registration"))
        }
    }.getOrDefault(emptyList())

    fun save(list: List<MyConsole>) {
        val a = JSONArray()
        list.forEach {
            a.put(JSONObject().put("id", it.id).put("host", it.host).put("name", it.name).put("ps5", it.ps5).put("registration", it.registration))
        }
        prefs.edit().putString("consoles", a.toString()).apply()
    }

    /** Kept, or put in place of the one with the same id (or address). */
    fun keep(c: MyConsole): List<MyConsole> {
        val list = listOf(c) + list().filter { it.id != c.id && (c.id.isNotEmpty() || it.host != c.host) }
        save(list)
        return list
    }

    fun forget(c: MyConsole): List<MyConsole> = list().filter { it != c }.also { save(it) }

    /** A console that moved to another address: the new one kept. */
    fun moved(id: String, host: String) {
        val list = list()
        if (list.any { it.id == id && it.host != host }) save(list.map { if (it.id == id) it.copy(host = host) else it })
    }

    /** The PSN account id (base64 of 8 bytes), from signing in or typed. */
    var accountId: String
        get() = prefs.getString("psn_account_id", "") ?: ""
        set(v) = prefs.edit().putString("psn_account_id", v).apply()

    /** The picture asked of one's own console: height and frames a second. */
    var height: Int
        get() = prefs.getInt("console_height", 720)
        set(v) = prefs.edit().putInt("console_height", v).apply()
    var fps: Int
        get() = prefs.getInt("console_fps", 60)
        set(v) = prefs.edit().putInt("console_fps", v).apply()
}

/** Looking for consoles on the network while it lives. */
class ConsoleFinder(address: String = "") : FinderListener {
    private val _found = MutableStateFlow<Map<String, FoundConsole>>(emptyMap())
    val found: StateFlow<Map<String, FoundConsole>> = _found
    private var handle = Native.finderNew(address, this)
    val works: Boolean get() = handle != 0L

    override fun onFound(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val c = FoundConsole(
            o.optString("host"), o.optString("name"), o.optBoolean("ps5"), o.optInt("target"), o.optString("state"),
            o.optString("id"), o.optString("firmware"), o.optString("running"),
        )
        _found.value = _found.value + (c.host to c)
    }

    fun close() {
        val h = handle
        handle = 0L
        if (h != 0L) thread(name = "ct-finder-free") { Native.finderFree(h) }
    }
}

/**
 * The PSN account id through Sony's own sign-in page (as the desktop app gets it): the page's
 * redirect carries a code, which becomes a token, which tells the account's id.
 */
object Psn {
    private const val CLIENT_ID = "ba495a24-818c-472b-b12d-ff231c1b5745"
    private const val CLIENT_SECRET = "mvaiZkRsAsI1IBkY"
    private const val SCOPE = "psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update"
    const val REDIRECT = "https://remoteplay.dl.playstation.net/remoteplay/redirect"
    private const val TOKEN_URL = "https://auth.api.sonyentertainmentnetwork.com/2.0/oauth/token"
    val LOGIN_URL = "https://auth.api.sonyentertainmentnetwork.com/2.0/oauth/authorize?service_entity=urn:service-entity:psn" +
        "&response_type=code&client_id=$CLIENT_ID&redirect_uri=$REDIRECT&scope=${URLEncoder.encode(SCOPE, "UTF-8").replace("+", "%20")}" +
        "&request_locale=en_US&ui=pr&service_logo=ps&layout_type=popup&smcid=remoteplay&prompt=always&PlatformPrivacyWs1=minimal&"

    private val basic = "Basic " + Base64.encodeToString("$CLIENT_ID:$CLIENT_SECRET".toByteArray(), Base64.NO_WRAP)

    private fun call(url: String, body: String?): JSONObject {
        val c = URL(url).openConnection() as HttpURLConnection
        c.connectTimeout = 10000
        c.readTimeout = 15000
        c.setRequestProperty("Authorization", basic)
        if (body != null) {
            c.requestMethod = "POST"
            c.doOutput = true
            c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
            c.outputStream.use { it.write(body.toByteArray()) }
        }
        val status = c.responseCode
        val text = (if (status >= 400) c.errorStream else c.inputStream)?.use { String(it.readBytes()) } ?: ""
        c.disconnect()
        if (status >= 400) throw IllegalStateException("PlayStation Network said no ($status).")
        return JSONObject(text)
    }

    /** The account id (base64) for the code of the sign-in page's redirect. Blocking. */
    fun accountId(code: String): String {
        val token = call(TOKEN_URL, "grant_type=authorization_code&code=${URLEncoder.encode(code, "UTF-8")}" +
            "&scope=${URLEncoder.encode(SCOPE, "UTF-8")}&redirect_uri=${URLEncoder.encode(REDIRECT, "UTF-8")}&")
            .getString("access_token")
        val userId = call("$TOKEN_URL/$token", null).getString("user_id").toLong()
        val bytes = ByteArray(8) { i -> (userId ushr (8 * i)).toByte() } // little-endian, as the console wants it
        return Base64.encodeToString(bytes, Base64.NO_WRAP)
    }

    /** Whether a typed account id is one: base64 of 8 bytes. */
    fun isAccountId(text: String): Boolean = runCatching { Base64.decode(text.trim(), Base64.DEFAULT).size == 8 }.getOrDefault(false)
}

/**
 * Playing on one's own console: the same picture and sound path as a friend's session
 * (Native's Session with ct_console inside), with its own few states.
 */
class ConsoleSession(
    val console: MyConsole,
    private val height: Int,
    private val fps: Int,
    private val onRumble: (Int, Int) -> Unit,
    /** The console's DualSense effects and the like, as its JSON events (LED, triggers). */
    private val onEffect: (JSONObject) -> Unit = {},
) : SessionListener {
    sealed class State {
        data object Connecting : State()
        data object Playing : State()
        data class Pin(val incorrect: Boolean) : State()
        data class Ended(val why: String, val error: Boolean) : State()
    }

    private val _state = MutableStateFlow<State>(State.Connecting)
    val state: StateFlow<State> = _state
    private val _stats = MutableStateFlow<Stats?>(null)
    val stats: StateFlow<Stats?> = _stats
    private val lock = Any()
    private var handle = 0L
    private var surface: Surface? = null
    private var closed = false
    private val out = AudioOut()
    @Volatile var volume = 1f

    fun begin() {
        thread(name = "ct-console") {
            val error = arrayOfNulls<String>(1)
            // H.265 where the console has it (a PS5): the same picture in less data
            val codec = if (console.ps5) 1 else 0
            val h = Native.consoleCreate(console.host, console.ps5, console.registration, height, fps, codec, this, error)
            if (h == 0L) {
                _state.value = State.Ended(error[0] ?: "The session could not start.", true)
                return@thread
            }
            synchronized(lock) {
                if (closed) {
                    Native.free(h)
                    return@thread
                }
                handle = h
                Native.setSurface(h, surface)
                if (!Native.consoleStart(h)) {
                    _state.value = State.Ended("The session could not start.", true)
                    return@thread
                }
            }
            while (true) {
                Thread.sleep(1000)
                synchronized(lock) {
                    if (closed || handle == 0L)
                        return@thread
                    val o = JSONObject(String(Native.stats(handle), Charsets.UTF_8))
                    _stats.value = Stats(o.optInt("rtt"), o.optDouble("fps"), o.optDouble("kbps"), o.optLong("lost"), o.optLong("recovered"))
                }
            }
        }
    }

    fun setSurface(s: Surface?) = synchronized(lock) {
        surface = s
        if (handle != 0L && !closed) Native.setSurface(handle, s)
    }

    fun surfaceGone(s: Surface) = synchronized(lock) {
        if (surface == s) {
            surface = null
            if (handle != 0L && !closed) Native.setSurface(handle, null)
        }
    }

    fun setPad(p: PadState) = synchronized(lock) {
        if (handle != 0L && !closed) Native.setPad(handle, p.buttons, p.l2, p.r2, p.lx, p.ly, p.rx, p.ry)
    }

    fun loginPin(pin: String) = synchronized(lock) {
        if (handle != 0L && !closed) {
            Native.consoleLoginPin(handle, pin)
            _state.value = State.Connecting
        }
    }

    /** Puts the console to rest; the session ends with it. */
    fun sleep() = synchronized(lock) { if (handle != 0L && !closed) Native.consoleSleep(handle) }

    fun close() {
        val h: Long
        synchronized(lock) {
            if (closed) return
            closed = true
            h = handle
            handle = 0L
        }
        thread(name = "ct-console-end") {
            if (h != 0L) Native.free(h)
            out.release()
        }
    }

    // ---- SessionListener (the library's threads)

    override fun onConsole(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        when (o.optString("event")) {
            "connected" -> _state.value = State.Playing
            "pin" -> _state.value = State.Pin(o.optBoolean("incorrect"))
            "quit" -> _state.value = State.Ended(o.optString("reason"), o.optBoolean("error"))
            else -> onEffect(o)
        }
    }

    override fun onAudio(stream: Int, pcm: ShortArray, count: Int, channels: Int, rate: Int) {
        out.volume = volume
        out.write(pcm, count, channels, rate)
    }

    override fun onRumble(left: Int, right: Int) = onRumble.invoke(left, right)

    override fun onEnded(reason: Int) {
        if (_state.value !is State.Ended)
            _state.value = State.Ended(if (reason == Native.END_REMOVED) "Someone else plays on it with Remote Play." else "The console is gone.", true)
    }

    override fun onWaiting() {}
    override fun onState(json: ByteArray) {}
    override fun onChat(json: ByteArray) {}
    override fun onBlob(hash: String, data: ByteArray) {}
    override fun onMarks(json: ByteArray) {}
    override fun onCam(slot: Int, jpeg: ByteArray) {}
    override fun onMusic(json: ByteArray) {}
    override fun onInputs(json: ByteArray) {}
    override fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray? = null
}
