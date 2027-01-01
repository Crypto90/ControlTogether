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
    /** The running game's title id (PPSA01234), for its picture in a public room; "" when none. */
    val titleId: String = "",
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

/** A game computer this app is paired with: what ct_gc_pair gave, kept. */
data class MyGameComputer(val id: String, val address: String, val name: String, val kind: String, val pairing: String)

/** A game computer the network shows (ct_gc_find): with what wakes it (comma-separated), whether it updates itself, its version. */
data class FoundGameComputer(val id: String, val address: String, val name: String, val kind: String, val system: String,
    val game: String, val busy: Boolean, val openApp: Boolean, val wake: String = "", val updates: Boolean = false, val version: String = "",
    val busyWith: String = "")

/** Paired game computers and this app's id with them, kept. */
class GameComputerStore(context: Context) {
    private val prefs = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    fun list(): List<MyGameComputer> = runCatching {
        val a = JSONArray(prefs.getString("game_computers", "[]"))
        (0 until a.length()).map { a.getJSONObject(it) }.map {
            MyGameComputer(it.optString("id"), it.optString("address"), it.optString("name"), it.optString("kind"), it.optString("pairing"))
        }
    }.getOrDefault(emptyList())

    private fun save(list: List<MyGameComputer>) {
        val a = JSONArray()
        list.forEach { a.put(JSONObject().put("id", it.id).put("address", it.address).put("name", it.name).put("kind", it.kind).put("pairing", it.pairing)) }
        prefs.edit().putString("game_computers", a.toString()).apply()
    }

    fun keep(g: MyGameComputer): List<MyGameComputer> = (listOf(g) + list().filter { it.id != g.id }).also { save(it) }
    fun forget(g: MyGameComputer): List<MyGameComputer> = list().filter { it != g }.also { save(it) }
    fun moved(id: String, address: String) {
        val l = list()
        if (l.any { it.id == id && it.address != address }) save(l.map { if (it.id == id) it.copy(address = address) else it })
    }

    /** This app's id with game computers, made once. */
    val appId: String
        get() = prefs.getString("gc_app_id", null) ?: Native.gcNewAppId().also { prefs.edit().putString("gc_app_id", it).apply() }
}

/** Looking for game computers every few seconds while it lives (and at an address). */
class GameComputerFinder(private val address: String = "") {
    private val _found = MutableStateFlow<Map<String, FoundGameComputer>>(emptyMap())
    val found: StateFlow<Map<String, FoundGameComputer>> = _found
    @Volatile private var running = true

    init {
        thread(name = "ct-gc-find") {
            while (running) {
                val text = Native.gcFind(address, 800)
                val a = runCatching { JSONArray(text) }.getOrNull()
                if (a != null) {
                    val map = (0 until a.length()).map { a.getJSONObject(it) }.filter { !it.optBoolean("openApp") }.associate {
                        val addr = it.optString("address").let { h -> if (it.optInt("port") != 9413) "$h:${it.optInt("port")}" else h }
                        val wake = it.optJSONArray("wake")?.let { w -> (0 until w.length()).joinToString(",") { i -> w.optString(i) } }.orEmpty()
                        it.optString("id") to FoundGameComputer(it.optString("id"), addr, it.optString("name"), it.optString("kind"),
                            it.optString("system"), it.optString("game"), it.optBoolean("busy"), false, wake, it.optBoolean("updates"),
                            it.optString("version"), it.optString("busyWith"))
                    }
                    _found.value = map
                }
                repeat(30) { if (running) Thread.sleep(100) }
            }
        }
    }

    fun close() { running = false }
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
            o.optString("id"), o.optString("firmware"), o.optString("running"), o.optString("titleId"),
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
 * Signing in with PlayStation on Sony's own page (as the desktop app does it): the page's redirect
 * carries a code, which becomes the tokens, which tell the account's id. The tokens open the way
 * to one's console away from home (PsnAway); the access token lasts about an hour, the refresh
 * token makes a new one.
 */
object Psn {
    private const val CLIENT_ID = "ba495a24-818c-472b-b12d-ff231c1b5745"
    private const val CLIENT_SECRET = "mvaiZkRsAsI1IBkY"
    private const val SCOPE = "psn:clientapp referenceDataService:countryConfig.read pushNotification:webSocket.desktop.connect sessionManager:remotePlaySession.system.update"
    const val REDIRECT = "https://remoteplay.dl.playstation.net/remoteplay/redirect"
    private const val TOKEN_URL = "https://auth.api.sonyentertainmentnetwork.com/2.0/oauth/token"
    private val LOGIN_URL = "https://auth.api.sonyentertainmentnetwork.com/2.0/oauth/authorize?service_entity=urn:service-entity:psn" +
        "&response_type=code&client_id=$CLIENT_ID&redirect_uri=$REDIRECT&scope=${URLEncoder.encode(SCOPE, "UTF-8").replace("+", "%20")}" +
        "&request_locale=en_US&ui=pr&service_logo=ps&layout_type=popup&smcid=remoteplay&prompt=always&PlatformPrivacyWs1=minimal&"

    /** Sony's page, with a new id of this device for PSN (as the desktop's): away from home needs it in the tokens. */
    fun loginUrl(): String = LOGIN_URL + "duid=" + Native.psnClientDuid() + "&"

    private val basic = "Basic " + Base64.encodeToString("$CLIENT_ID:$CLIENT_SECRET".toByteArray(), Base64.NO_WRAP)

    /** PSN answered with an error (status): 400 or 401 for a sign-in it no longer takes. */
    class Refused(val status: Int) : Exception("PlayStation Network said no ($status).")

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
        if (status >= 400) throw Refused(status)
        return JSONObject(text)
    }

    /** The tokens: the access token, the refresh token and when the access token ends (ms since 1970). */
    data class Tokens(val access: String, val refresh: String, val expiresAt: Long)

    /** What signing in gives: the account id (base64 of 8 bytes) and the tokens. */
    data class SignedIn(val accountId: String, val tokens: Tokens)

    private fun tokens(o: JSONObject, refresh: String = "") = Tokens(
        o.getString("access_token"), o.optString("refresh_token").ifEmpty { refresh },
        System.currentTimeMillis() + o.optLong("expires_in", 3600) * 1000,
    )

    private fun form(grant: String) = "$grant&scope=${URLEncoder.encode(SCOPE, "UTF-8")}&redirect_uri=${URLEncoder.encode(REDIRECT, "UTF-8")}&"

    /** The account id and the tokens for the code of the sign-in page's redirect. Blocking. */
    fun signIn(code: String): SignedIn {
        val t = tokens(call(TOKEN_URL, form("grant_type=authorization_code&code=${URLEncoder.encode(code, "UTF-8")}")))
        val userId = call("$TOKEN_URL/${t.access}", null).getString("user_id").toLong()
        val bytes = ByteArray(8) { i -> (userId ushr (8 * i)).toByte() } // little-endian, as the console wants it
        return SignedIn(Base64.encodeToString(bytes, Base64.NO_WRAP), t)
    }

    /** A new access token from the refresh token, as the desktop's PSNToken. Blocking; Refused (400, 401) when PSN no longer takes it. */
    fun refresh(refreshToken: String): Tokens =
        tokens(call(TOKEN_URL, form("grant_type=refresh_token&refresh_token=${URLEncoder.encode(refreshToken, "UTF-8")}")), refreshToken)

    /**
     * The account id that belongs to a PSN online ID, without signing in (the desktop's "Look it up by my
     * PSN name", at the same place): only for accounts whose privacy settings let anyone find them. Blocking;
     * throws with why not.
     */
    fun lookUp(onlineId: String): String {
        val c = URL("https://psn.flipscreen.games/search.php?username=" + URLEncoder.encode(onlineId, "UTF-8").replace("+", "%20")).openConnection() as HttpURLConnection
        c.connectTimeout = 10000
        c.readTimeout = 15000
        val text = try {
            (if (c.responseCode >= 400) c.errorStream else c.inputStream)?.use { String(it.readBytes(), Charsets.UTF_8) } ?: ""
        } finally {
            c.disconnect()
        }
        val o = runCatching { JSONObject(text) }.getOrDefault(JSONObject())
        return o.optString("encoded_id").ifEmpty { throw IllegalStateException(o.optString("error").ifEmpty { "there was no answer." }) }
    }

    /** Whether a typed account id is one: base64 of 8 bytes. */
    fun isAccountId(text: String): Boolean = runCatching { Base64.decode(text.trim(), Base64.DEFAULT).size == 8 }.getOrDefault(false)
}

/**
 * Playing on what is one's own, a PS5 or PS4 (ct_console) or a game computer (ct_gc): the same
 * picture and sound path as a friend's session (Native's Session with either inside), with its
 * own few states.
 */
class ConsoleSession private constructor(
    /** Its name, and what it is ("PS5", "PS4", "Game computer"). */
    val name: String,
    val label: String,
    /** PlayStation buttons on the touch controls (a console), else Xbox ones (a computer's games). */
    val playstation: Boolean,
    private val create: (SessionListener, Array<String?>) -> Long,
    /** Starts it: null, or why it did not. Blocking. */
    private val start: (Long) -> String?,
    private val toSleep: (Long) -> Unit,
    private val onRumble: (Int, Int) -> Unit,
    /** The DualSense effects and the like, as JSON events (LED, triggers). */
    private val onEffect: (JSONObject) -> Unit,
    /** A start still waiting gives up (from another thread); it is freed once it returned. */
    private val cancel: (Long) -> Unit = {},
    /** One's own console away from home, through PSN (PsnAway). */
    val away: Boolean = false,
    /** After it is made, before it starts: its quality, waking it first, what a game computer shares (OwnNative). */
    private val prepare: (Long) -> Unit = {},
    /** Its microphone (the console's, or a game computer's "ControlTogether microphone") on from the start. */
    private val micAtStart: Boolean = false,
    /** The console's login PIN, entered for it when it asks (Your consoles › PIN); "" none. */
    private val savedPin: String = "",
) : SessionListener {
    companion object {
        /** At home, as Settings says (Stream quality, Weak connection, the microphone, its login PIN); `wake` Wake up & play: it rests, woken first. */
        fun console(c: MyConsole, own: OwnSettings, wake: Boolean, onRumble: (Int, Int) -> Unit, onEffect: (JSONObject) -> Unit = {}): ConsoleSession {
            val q = own.quality(c.ps5, home = true)
            val loss = own.lossReported
            val fresh = own.freshPicture
            return ConsoleSession(
                c.name.ifBlank { if (c.ps5) "PS5" else "PS4" }, if (c.ps5) "PS5" else "PS4", true,
                create = { l, e -> Native.consoleCreate(c.host, c.ps5, c.registration, q.height, q.fps, q.codec, l, e) },
                start = { h -> Native.consoleConnect(h) },
                toSleep = { h -> Native.consoleSleep(h) },
                onRumble = onRumble, onEffect = onEffect,
                cancel = { h -> Native.consoleCancel(h) },
                prepare = { h ->
                    OwnNative.consoleBitrate(h, q.kbps)
                    OwnNative.consoleLink(h, loss, fresh)
                    if (wake) OwnNative.consoleWakeFirst(h)
                },
                micAtStart = own.micAtStart, savedPin = own.consolePin(c.id.ifEmpty { c.host }),
            )
        }

        /**
         * One's own console away from home, through PSN (PsnAway): `duid` the PS5's on PSN ("" the
         * account's main PS4), `token` a fresh access token (blocking, or why not as its message); the
         * quality for away.
         */
        fun away(c: MyConsole, duid: String, accountId: String, token: () -> String, own: OwnSettings,
            onRumble: (Int, Int) -> Unit, onEffect: (JSONObject) -> Unit = {}): ConsoleSession {
            val q = own.quality(c.ps5, home = false)
            val loss = own.lossReported
            val fresh = own.freshPicture
            return ConsoleSession(
                c.name.ifBlank { if (c.ps5) "PS5" else "PS4" }, if (c.ps5) "PS5" else "PS4", true,
                create = { l, e ->
                    val t = runCatching(token)
                    if (t.isFailure) {
                        e[0] = t.exceptionOrNull()?.message ?: "PSN could not be reached."
                        0L
                    } else Native.consolePsnCreate(t.getOrThrow(), accountId, duid, c.ps5, q.height, q.fps, q.codec, l, e)
                },
                start = { h -> Native.consoleConnect(h) },
                toSleep = { h -> Native.consoleSleep(h) },
                onRumble = onRumble, onEffect = onEffect,
                cancel = { h -> Native.consoleCancel(h) },
                away = true,
                prepare = { h ->
                    OwnNative.consoleBitrate(h, q.kbps)
                    OwnNative.consoleLink(h, loss, fresh)
                },
                micAtStart = own.micAtStart, savedPin = own.consolePin(c.id.ifEmpty { c.host }),
            )
        }

        /**
         * One's own game computer, as Settings › Stream quality › Game computers says, sharing what was
         * chosen for it, woken first where it sleeps (`wake`: its adapters), with `players` controllers.
         */
        fun gameComputer(g: MyGameComputer, appId: String, appName: String, own: OwnSettings, wake: String, players: Int,
            onRumble: (Int, Int) -> Unit, onEffect: (JSONObject) -> Unit = {}) =
            ConsoleSession(
                g.name.ifBlank { "Game computer" }, "Game computer", false,
                create = { l, e -> Native.gcCreate(g.address, appId, appName, g.pairing, own.gcHeight, own.gcFps, l, e) },
                start = { h -> Native.gcConnect(h) },
                toSleep = { h -> Native.gcPower(h, 1) },
                onRumble = onRumble, onEffect = onEffect,
                cancel = { h -> Native.gcCancel(h) },
                prepare = { h ->
                    val codecs = own.gcCodecs()
                    OwnNative.gcQuality(h, own.gcBitrate, codecs, own.gcHdrAsked(codecs), own.gcMatchScreen)
                    OwnNative.gcTarget(h, own.gcTarget(g.id).toByteArray(Charsets.UTF_8))
                    if (wake.isNotEmpty()) OwnNative.gcWake(h, wake)
                    OwnNative.gcPlayers(h, players.coerceIn(1, 4))
                },
                micAtStart = own.micAtStart,
            )
    }

    /** A game computer (else a PS5 or PS4). */
    val computer: Boolean get() = label == "Game computer"

    sealed class State {
        data object Connecting : State()
        data object Playing : State()
        data class Pin(val incorrect: Boolean) : State()
        /** lost: the connection broke (not stopped, not put to rest): Reconnect by itself may get it back. */
        data class Ended(val why: String, val error: Boolean, val lost: Boolean = false) : State()
    }

    private val _state = MutableStateFlow<State>(State.Connecting)
    val state: StateFlow<State> = _state
    private val _stats = MutableStateFlow<Stats?>(null)
    val stats: StateFlow<Stats?> = _stats
    /** Away from home, the step on the way as the desktop's PSN view tells it: "psn", "console", "connecting". */
    private val _step = MutableStateFlow("psn")
    val step: StateFlow<String> = _step
    /** Wake up & play: it is woken now, played once it is up (a console resting, a game computer asleep). */
    private val _waking = MutableStateFlow(false)
    val waking: StateFlow<Boolean> = _waking
    /** It was woken for this session (the words when it does not come). */
    @Volatile var woken = false
        private set
    /** A game computer's mode (1 Game Mode, 2 Desktop Mode, 0 none), a switch under way (a GcSwitching), what it can do (OwnNative.GC_*). */
    private val _gcMode = MutableStateFlow(0)
    val gcMode: StateFlow<Int> = _gcMode
    private val _gcSwitching = MutableStateFlow(0)
    val gcSwitching: StateFlow<Int> = _gcSwitching
    private val _gcFeatures = MutableStateFlow(0)
    val gcFeatures: StateFlow<Int> = _gcFeatures
    /** The microphone the console or game computer hears is open and on (not muted). */
    private val _mic = MutableStateFlow(false)
    val mic: StateFlow<Boolean> = _mic
    /** A game computer takes this device's microphone (both said so). */
    private val _takesMic = MutableStateFlow(false)
    val takesMic: StateFlow<Boolean> = _takesMic
    /** Steam's games there (Start a game…): null while asked, with why there are none. */
    private val _games = MutableStateFlow<List<Pair<Int, String>>?>(emptyList())
    val games: StateFlow<List<Pair<Int, String>>?> = _games
    private val _gamesProblem = MutableStateFlow("")
    val gamesProblem: StateFlow<String> = _gamesProblem
    /** A short notice from it (it cannot restart now, a game did not start), shown for a moment. */
    private val _notice = MutableStateFlow("")
    val notice: StateFlow<String> = _notice
    /** The connection loses more than Settings' share now: the desktop's "Weak connection" note. */
    private val _weak = MutableStateFlow(false)
    val weak: StateFlow<Boolean> = _weak
    private val micIn = MicIn { pcm, n, rate -> micSamples(pcm, n, rate) }
    /** The microphone's permission, asked by the activity: null when it is there. */
    var askMic: (() -> Unit)? = null
    /** It played (the picture came) at least once. */
    @Volatile var played = false
        private set
    private val lock = Any()
    private var handle = 0L
    private var surface: Surface? = null
    private var closed = false
    /** The start runs (blocking, not under the lock): close() asks it to give up, and it is freed after. */
    private var starting = false
    private val out = AudioOut(game = true)
    @Volatile var volume = 1f
    /** A console, not a game computer (General › Closing the stream, Reconnect by itself). */
    val console: Boolean get() = label != "Game computer"
    /** We asked it to rest or sleep: its end is no loss. */
    @Volatile private var sleepAsked = false

    /** General › While streaming › On this device: the picture off here (friends still get it). */
    private fun shownSurface(): Surface? = if (PlaySettings.noPicture) null else surface

    /** On this device switched while it plays (the share sheet's I play on the TV): the picture goes or comes. */
    fun pictureChanged() = synchronized(lock) {
        val off = PlaySettings.noPicture
        if (off == pictureOff) return@synchronized
        pictureOff = off
        if (handle != 0L && !closed) Native.setSurface(handle, shownSurface())
    }
    private var pictureOff = PlaySettings.noPicture

    fun begin() {
        thread(name = "ct-own") {
            val error = arrayOfNulls<String>(1)
            val h = create(this, error)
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
                starting = true
                Native.setSurface(h, shownSurface())
                prepare(h)
            }
            // A game computer's start waits for its picture, one through PSN for the way: not under the lock
            val why = start(h)
            synchronized(lock) {
                starting = false
                if (closed) {
                    // Left meanwhile: close() only asked it to give up
                    Native.free(h)
                    out.release()
                    return@thread
                }
                if (why != null) {
                    _state.value = State.Ended(why, true)
                    return@thread
                }
            }
            var shownBefore = -1L
            while (true) {
                Thread.sleep(1000)
                synchronized(lock) {
                    if (closed || handle == 0L)
                        return@thread
                    val o = JSONObject(String(Native.stats(handle), Charsets.UTF_8))
                    // What this device's decoder did: shown a second, its time
                    val v = RoomNative.videoNumbers(handle)
                    val shown = if (shownBefore >= 0) (v[0] - shownBefore).toDouble() else -1.0
                    shownBefore = v[0]
                    val loss = o.optDouble("loss", -1.0)
                    val weak = o.optBoolean("weak")
                    _stats.value = Stats(o.optInt("rtt"), o.optDouble("fps"), o.optDouble("kbps"), o.optLong("lost"), o.optLong("recovered"),
                        loss = loss, shownFps = shown, decodeMs = if (v[2] >= 0) v[2] / 1000.0 else -1.0, weak = weak)
                    // "Weak connection", the desktop's and the page's rule: the core's (coplay/weaknote.h)
                    _weak.value = weak
                }
            }
        }
    }

    /** Its desktop from here (a game computer): the pointer at x, y (0..65535), buttons, the wheel's step, keys held. */
    fun desktop(buttons: Int, x: Int, y: Int, wheelY: Int, keys: ByteArray) = synchronized(lock) {
        if (handle != 0L && !closed && label == "Game computer") Native.keyMouse(handle, buttons, 0, 0, wheelY, 0, keys, true, x, y)
    }

    /** Shares what it plays with a host on this device (HostShare). */
    fun shareWith(host: Long) = synchronized(lock) { if (handle != 0L && !closed) Native.hostShare(host, handle) }

    /** The kind of controller in hand (a game computer plugs in the same). */
    fun setController(kind: Int) = synchronized(lock) { if (handle != 0L && !closed) Native.setController(handle, kind) }

    /** What the picture shows now, at most 640 x 360, for a public room's picture in the list; null without a picture. */
    fun snapshot(done: (android.graphics.Bitmap?) -> Unit) {
        val s = synchronized(lock) { surface }
        if (s == null || !s.isValid) return done(null)
        // 960 wide: the game night's pictures (GameNight.kt) too; the room's picture is made smaller from it
        val bitmap = android.graphics.Bitmap.createBitmap(960, 540, android.graphics.Bitmap.Config.ARGB_8888)
        runCatching {
            android.view.PixelCopy.request(s, bitmap, { result ->
                done(if (result == android.view.PixelCopy.SUCCESS) bitmap else null)
            }, android.os.Handler(android.os.Looper.getMainLooper()))
        }.onFailure { done(null) }
    }

    fun setSurface(s: Surface?) = synchronized(lock) {
        surface = s
        if (handle != 0L && !closed) Native.setSurface(handle, shownSurface())
    }

    fun surfaceGone(s: Surface) = synchronized(lock) {
        if (surface == s) {
            surface = null
            if (handle != 0L && !closed) Native.setSurface(handle, null)
        }
    }

    fun setPad(state: PadState) = synchronized(lock) {
        // "Disconnect controller": the game gets nothing from it until it is connected again
        val p = if (_controllerOff.value) PadState() else state
        if (handle != 0L && !closed) Native.setPad(handle, p.buttons, p.l2, p.r2, p.lx, p.ly, p.rx, p.ry)
    }

    /** The touchpad's fingers and the motion of the controller in hand (GuestNative's form). */
    fun setTouches(t: IntArray) = synchronized(lock) { if (handle != 0L && !closed) GuestNative.ownTouches(handle, t) }
    fun setMotion(m: FloatArray?, timeUs: Long) = synchronized(lock) { if (handle != 0L && !closed) GuestNative.ownMotion(handle, m, timeUs) }
    /** The desktop's "Disconnect controller": your controllers stop playing until you connect them again. */
    private val _controllerOff = MutableStateFlow(false)
    val controllerOff: StateFlow<Boolean> = _controllerOff

    fun setControllerOff(off: Boolean) {
        _controllerOff.value = off
        if (off) setPad(PadState())
    }

    fun loginPin(pin: String) = synchronized(lock) {
        if (handle != 0L && !closed) {
            Native.consoleLoginPin(handle, pin)
            _state.value = State.Connecting
        }
    }

    /** Puts it to rest (a console) or to sleep (a game computer); the session ends with it. */
    fun sleep() = synchronized(lock) {
        if (handle != 0L && !closed) {
            sleepAsked = true
            toSleep(handle)
        }
    }

    // ---- the rest of what the desktop's stream menu does with it

    /**
     * The microphone the console hears (or a game computer's "ControlTogether microphone"), on or off:
     * the desktop's microphone button. The activity asks for the permission first (askMic).
     */
    fun setMic(on: Boolean) {
        synchronized(lock) {
            if (handle == 0L || closed) return
            if (computer) OwnNative.gcSetMic(handle, on, false) else OwnNative.consoleSetMic(handle, on, !on)
        }
        _mic.value = on
        if (on) micIn.start() else micIn.stop()
    }

    /**
     * A game computer while playing (the stream menu's Bit rate, the desktop's room panel): kbit/s, 0 Auto, from
     * now on; Settings keeps it for the next time. False where it keeps its own (a game computer before 1.0.0).
     */
    fun setBitrate(kbps: Int): Boolean = synchronized(lock) {
        if (handle == 0L || closed || !computer) false else OwnNative.gcBitrate(handle, kbps)
    }

    private fun micSamples(pcm: ShortArray, n: Int, rate: Int) = synchronized(lock) {
        if (handle == 0L || closed) return@synchronized
        if (computer) OwnNative.gcMic(handle, pcm, n, rate) else OwnNative.consoleMic(handle, pcm, n, rate)
    }

    /** A game computer: sleep (1), restart (2) or shut down (3); it answers with a "power" event, or the desktop's notice after 10 s. */
    fun power(action: Int) {
        val asked = synchronized(lock) { handle != 0L && !closed && computer && Native.gcPower(handle, action) }
        if (!asked) return
        powerAsked = action
        // No answer at all: it never heard (the session goes on)
        main.postDelayed({
            if (powerAsked == action && !closed) {
                powerAsked = 0
                _notice.value = "$name did not answer. Its log there says why (journalctl --user -u psrpt-host)."
            }
        }, 10000)
    }

    /** A SteamOS game computer: to Game Mode (1) or Desktop Mode (2); the desktop's notice when it does not start switching. */
    fun switchMode(mode: Int) {
        synchronized(lock) { if (handle != 0L && !closed && computer) Native.gcSwitchMode(handle, mode) else return }
        switchAsked = true
        switchSeen = false
        main.postDelayed({
            if (!switchAsked) return@postDelayed
            switchAsked = false
            if (!switchSeen && !closed) _notice.value = "$name did not switch modes. Its log there says why (journalctl --user -u psrpt-host)."
        }, 8000)
    }

    private val main = android.os.Handler(android.os.Looper.getMainLooper())
    @Volatile private var powerAsked = 0
    @Volatile private var switchAsked = false
    @Volatile private var switchSeen = false
    /** What the controllers' notices said last (the desktop's: told once, and when it changes). */
    private var padsNote = ""
    private var kindsSaid = false

    /** Steam's games there, for Start a game… (the answer: games). */
    fun listGames() {
        val asked = synchronized(lock) { handle != 0L && !closed && computer && OwnNative.gcListGames(handle) }
        if (asked) {
            _games.value = null
            _gamesProblem.value = ""
        }
    }

    /** Big Picture (0) or a Steam game there. */
    fun launch(appid: Int) = synchronized(lock) { if (handle != 0L && !closed && computer) OwnNative.gcLaunch(handle, appid) }

    /** Several controllers in hand, each its own player on a game computer (player 1 first). */
    fun setPads(players: List<Pair<PadState, Int>>) = synchronized(lock) {
        if (handle == 0L || closed || !computer || players.isEmpty()) return@synchronized
        val states = IntArray(players.size * 7)
        players.forEachIndexed { i, (state, _) ->
            val p = if (_controllerOff.value) PadState() else state
            intArrayOf(p.buttons, p.l2, p.r2, p.lx, p.ly, p.rx, p.ry).copyInto(states, i * 7)
        }
        OwnNative.gcPads(handle, states, IntArray(players.size) { players[it].second })
    }

    fun clearNotice() {
        _notice.value = ""
    }

    fun close() {
        val h: Long
        val waiting: Boolean
        micIn.stop()
        synchronized(lock) {
            if (closed) return
            closed = true
            h = handle
            handle = 0L
            waiting = starting
        }
        // A start still waiting gives up, and its thread frees it once it returned
        if (h != 0L && waiting) cancel(h)
        thread(name = "ct-console-end") {
            if (h != 0L && !waiting) Native.free(h)
            out.release()
        }
    }

    // ---- SessionListener (the library's threads)

    override fun onConsole(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        when (o.optString("event")) {
            "connected" -> {
                played = true
                _waking.value = false
                _state.value = State.Playing
                // "Console microphone on at the start", where the permission is there (else the activity asks)
                if (micAtStart && (!computer || _takesMic.value)) startMic()
            }
            "psn" -> _step.value = o.optString("step")
            // Its login PIN saved (Your consoles › PIN): entered for it, unless it was wrong (as the desktop's)
            "pin" -> if (savedPin.length == 4 && !o.optBoolean("incorrect")) loginPin(savedPin) else _state.value = State.Pin(o.optBoolean("incorrect"))
            "quit" -> o.optBoolean("error").let { error ->
                // lost: Reconnect by itself may get it back (not stopped, not put to rest)
                _state.value = State.Ended(o.optString("reason"), error, lost = error && played && !sleepAsked)
            }
            "waking" -> {
                woken = true
                _waking.value = true
            }
            "awake" -> _waking.value = false
            "modes" -> {
                _gcMode.value = o.optInt("mode")
                val switching = o.optInt("switching")
                if (switching != 0) switchSeen = true
                _gcSwitching.value = switching
                _gcFeatures.value = o.optInt("features")
                val takes = o.optBoolean("takesMic")
                if (takes && !_takesMic.value && micAtStart && played && !_mic.value) startMic()
                _takesMic.value = takes
                // The controllers there, in the desktop's notices: a PlayStation controller plugged in as an Xbox one
                // (once), or none for the players (when it changes)
                val pads = o.optInt("pads")
                val problem = o.optString("padsProblem")
                if (pads > 0 && problem.isNotEmpty() && !kindsSaid) {
                    kindsSaid = true
                    _notice.value = "$name plays your PlayStation controller as an Xbox controller. \"Set up controllers\" there once changes that."
                }
                val none = if (pads == 0) problem else ""
                if (none != padsNote) {
                    padsNote = none
                    if (none.isNotEmpty()) _notice.value = "$name has no controllers for the players: you and your friends watch there. $none"
                }
            }
            "games" -> {
                val a = o.optJSONArray("games")
                _games.value = if (a == null) emptyList() else (0 until a.length()).map { a.getJSONObject(it) }.map { it.optInt("appid") to it.optString("name") }
                _gamesProblem.value = o.optString("problem")
            }
            "launch" -> _notice.value = when {
                !o.optBoolean("ok") -> "Steam did not start it on $name: ${o.optString("text")}"
                o.optInt("op") == 2 -> "Big Picture opens on $name."
                else -> "Steam starts the game on $name."
            }
            // Sleep, restart or shut down: done, the session ends with it; or why not, in the desktop's words
            "power" -> if (o.optBoolean("doing")) powerAsked = 0 else {
                powerAsked = 0
                val why = o.optString("text")
                _notice.value = when (o.optInt("action")) {
                    1 -> "$name cannot go to sleep from here: $why"
                    2 -> "$name cannot restart from here: $why"
                    else -> "$name cannot shut down from here: $why"
                }
            }
            "waiting", "status", "reconnecting" -> {}
            else -> onEffect(o)
        }
    }

    /** The microphone on, once the session is up: with the permission, else the activity asks first. */
    private fun startMic() {
        val ask = askMic
        if (ask != null) ask() else setMic(true)
    }

    override fun onAudio(stream: Int, pcm: ShortArray, count: Int, channels: Int, rate: Int) {
        if (PlaySettings.noSound) return // General › While streaming › On this device: no sound here
        out.volume = volume
        out.write(pcm, count, channels, rate)
    }

    override fun onRumble(left: Int, right: Int) = onRumble.invoke(left, right)

    override fun onEnded(reason: Int) {
        if (_state.value !is State.Ended)
            _state.value = State.Ended(if (reason == Native.END_REMOVED) "Someone else took it over." else "$name is gone.", true)
    }

    override fun onWaiting() {}
    override fun onLooking() {}
    override fun onState(json: ByteArray) {}
    override fun onChat(json: ByteArray) {}
    override fun onBlob(hash: String, data: ByteArray) {}
    override fun onMarks(json: ByteArray) {}
    override fun onCam(slot: Int, jpeg: ByteArray) {}
    override fun onMusic(json: ByteArray) {}
    override fun onInputs(json: ByteArray) {}
    override fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray? = null
}
