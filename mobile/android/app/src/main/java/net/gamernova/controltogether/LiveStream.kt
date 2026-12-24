// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.util.Base64
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import kotlinx.coroutines.Job
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.launch
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.lang.ref.WeakReference
import java.security.KeyStore
import java.security.cert.X509Certificate
import kotlin.concurrent.thread
import kotlin.math.max
import kotlin.math.min

/**
 * A state every composition can read, whichever thread makes it. LiveStream is made by what touches it
 * first, and that can be hosting's own thread (HostShare.onState, hostState) while the hosting screen
 * is being composed. A state made outside a snapshot cannot be read in a composition that began
 * before it, and LiveBadge's read of [LiveStream.state] stopped the app ("Reading a state that was
 * created after the snapshot was taken", 2026-12-15). Made in a snapshot, Compose gives it a first
 * value that every snapshot reads (LiveStreamStateTest).
 */
private fun <T> liveState(value: T): MutableState<T> =
    if (Snapshot.isInSnapshot) mutableStateOf(value) else Snapshot.withMutableSnapshot { mutableStateOf(value) }

/**
 * Going live, as the desktop's LiveController does it (gui/src/livecontroller.cpp,
 * docs/live-streaming.md): the places the stream goes to, one or several at once, Go live and Stop
 * live for all and for each, the numbers every half a second, and telling the session: the others see LIVE next to this player's name once the stream
 * is on air, and whether this player asks to be left out of their streams. One stream for the whole
 * app; it follows whatever plays (a friend's session, one's own console or game computer, hosting it,
 * this device's own screen shared) and goes on with a session that takes a lost one's place, as the
 * desktop's does.
 *
 * The core mixes the sound and sends (ctlive.h; the AAC encoders and the game picture's second decoder
 * are in cpp/live_jni.cpp); LiveGame draws the game into the stream's pictures, the wide one and,
 * where a place takes it, the upright one; a LivePicture is one of them with its encoder; its page
 * (live.html, LiveWeb.kt) draws the display, the scenes, the alerts and the Twitch elements. With
 * both, one page leads and the other draws what it says (web/js/live/bridge.js). LiveSound plays the
 * alerts' sounds and the scenes' music into the mix. Everything here runs on the main thread, except
 * the display's feed (the session's threads) and the host's state (hostState), which only hand on.
 */
object LiveStream {
    /** "off", "connecting", "live", "reconnecting" or "failed". */
    var state by liveState("off")
        private set
    /** kbps, frames, dropped, seconds, reconnects, encoder, error, server. */
    var stats by liveState(JSONObject())
        private set
    /** What is missing for going live, under the buttons for a moment (the desktop's 8 s). */
    var problem by liveState("")
        private set
    /** The scene viewers see now and the one chosen ("game": none). */
    var sceneShown by liveState("game")
        private set
    var sceneChosen by liveState("game")
        private set
    /** What the menu's Alerts shows (live.html's {type:'alerts'}). */
    var alerts by liveState(JSONObject())
        private set
    /** The live settings page, while it is open. */
    var settingsPage by liveState<LivePage?>(null)
        private set
    /** The viewers' chat beside the game (livechat.html), while it is open. */
    var chatPage by liveState<LivePage?>(null)
        private set
    /** Something is being written there: a keyboard belongs to it, not to the game. */
    var chatTyping = false
        private set
    /** The stream's page, while live: the leading one, which makes things happen. */
    var stage by liveState<LivePage?>(null)
        private set
    /** The places the stream goes to (Settings › Live streaming), and those that have their key: since when (ms since 1970). */
    var places by liveState(emptyList<LivePlace>())
        private set
    var keys by liveState(emptyMap<String, Long>())
        private set
    /** While live: what each place that is on does, by its id. */
    var placesNow by liveState(emptyMap<String, LivePlaceNow>())
        private set
    /** A Just talk session (no game shared): "The game" is the plain view. */
    var talkOnly by liveState(false)
        private set

    val live: Boolean get() = state == "connecting" || state == "live" || state == "reconnecting"

    /** The scenes as the desktop lists them (web/js/live/scenes.js SCENES). */
    val scenes = listOf(
        "game" to "The game", "starting" to "Starting soon", "lobby" to "Lobby", "brb" to "Be right back",
        "play" to "Play with us", "difficulties" to "Technical difficulties", "ending" to "Thanks for watching",
    )

    // MediaFlags (coplay/include/coplay/protocol.h): asks to be left out of streams; the host lets its music in
    private const val MEDIA_NO_STREAMS = 1 shl 5
    private const val MEDIA_MUSIC_IN_STREAMS = 1 shl 7

    private val main = Handler(Looper.getMainLooper())
    private val scope = MainScope()
    private lateinit var app: Context

    fun init(context: Context) {
        if (::app.isInitialized) return
        app = context.applicationContext
        LiveSound.init(app)
        LiveWebPages.onOver = ::alertsApart
        LiveWebPages.init(app)
        LiveSettings.watch { settingsChanged() }
        main.post { loadPlaces() }
        // Leave me out of their streams (Voice & webcam, Keep.noStreams): the host says it too
        app.getSharedPreferences("controltogether", Context.MODE_PRIVATE).registerOnSharedPreferenceChangeListener(noStreamsWatch)
        thread(name = "ct-live-certs") { caFile() }
    }

    private val noStreamsWatch = android.content.SharedPreferences.OnSharedPreferenceChangeListener { _, key ->
        if (key == "no_streams") main.post { applyFlags() }
    }

    // ---- what the app tells (LiveHost, main thread)

    /** This player's name, for the scenes. */
    var ownName = ""
    /** What one's own console says it plays, for the scenes. */
    var game: () -> String = { "" }
    /** A relay is set up: sixteen in a room, not eight. */
    var relay = false
    /** Sends the controller to the session again (MainActivity.sendPad), with a viewer action held on top. */
    var resendPad: (() -> Unit)? = null
    /** Opens the system's file picker for these kinds of files (LiveHost's); null while there is none. */
    var picker: ((Array<String>) -> Unit)? = null

    // ---- what plays
    private var guest: GuestSession? = null
    private var console: ConsoleSession? = null
    private var host: HostShare? = null
    private var watches: List<Job> = emptyList()
    private var hostWatches: List<Job> = emptyList()
    private var startedAt = System.currentTimeMillis()
    @Volatile private var hostStateJson = ""
    private val endTimer = Runnable { if (!hasSource) stop() }

    // ---- the stream
    /** One of its pictures with its page. */
    private class Part(val picture: LivePicture) {
        var page: LivePage? = null
        /** The alerts' own page, over its web pages. */
        var alerts: LivePage? = null
        /** The page wants everybody's inputs. */
        var wants = false
        /** When its encoder last died. */
        var died = 0L
    }
    private val parts = arrayOfNulls<Part>(LiveNative.SHAPES)
    /** Whose page leads: the wide one's where a wide place was there at the start. */
    private var lead = LiveNative.WIDE
    private var gamePicture: LiveGame? = null
    /** The scene up covers the game, in both pictures. */
    private var covers = false
    /** The stream's pages for the session's threads, the leading one first; empty while not live. */
    @Volatile private var stages: List<LivePage> = emptyList()
    private var toldLive = false
    /** Stop was asked for: the engine may say "live" a moment longer, which is not told any more. */
    private var stopping = false
    private var twitchLogin = ""
    /** One of the stream's chats is read (live.html's {type:'queue-chat'}), and our Twitch channel. */
    private var chatRead = false
    private var chatLogin = ""
    private var hudWants = false
    private var hud: WeakReference<HudWeb>? = null
    private var viewW = 1280.0
    private var viewH = 720.0

    /** A viewer action held on top of the player's controller (the sessions' setPad). */
    @Volatile var viewer = PadState()
        private set
    private var viewerGen = 0

    // ------------------------------------------------------------------ what plays

    fun setGuest(s: GuestSession?) {
        if (s === guest) return
        guest = s
        watches.forEach { it.cancel() }
        watches = emptyList()
        if (s != null) {
            startedAt = System.currentTimeMillis()
            watches = listOf(
                scope.launch {
                    s.phase.collect { phase ->
                        if (phase == Phase.Playing) applyFlags()
                        sendSession()
                    }
                },
                scope.launch { s.speaking.collect { talking(it) } },
                scope.launch { s.chat.collect { newChat(it) } },
                scope.launch { s.mutedForMe.collect { applyMix() } },
                scope.launch { s.room.collect { applyMix(); sendSession() } },
            )
        }
        sourceChanged()
    }

    fun setConsole(c: ConsoleSession?) {
        if (c === console) return
        console = c
        if (c != null) startedAt = System.currentTimeMillis()
        sourceChanged()
    }

    fun setHost(h: HostShare?) {
        if (h === host) return
        host = h
        hostStateJson = ""
        hostWatches.forEach { it.cancel() }
        hostWatches = emptyList()
        if (h != null) {
            if (h.device) startedAt = System.currentTimeMillis()
            hostWatches = listOf(
                scope.launch { h.room.collect { applyMix(); sendSession() } },
                // The room's chat: its sound in the stream, as for a guest
                scope.launch { h.chat.collect { if (guest == null) newChat(it) } },
                scope.launch { h.speaking.collect { if (guest == null) talking(it) } },
            )
        }
        sourceChanged()
    }

    private fun talking(slots: Set<Int>) = stages.forEach { it.call("talking", JSONArray(slots.toList()).toString()) }

    /** The host's state (HostShare.onState, any thread), for the stream's display: the same players a guest sees. */
    fun hostState(h: HostShare, o: JSONObject) {
        val state = JSONObject(o.toString())
        if (!state.has("you")) {
            val players = state.optJSONArray("players")
            for (i in 0 until (players?.length() ?: 0)) {
                val p = players!!.getJSONObject(i)
                if (p.optBoolean("host")) {
                    state.put("you", p.optInt("slot"))
                    break
                }
            }
        }
        val json = state.toString()
        main.post {
            if (h !== host && host != null) return@post
            hostStateJson = json
            if (guest == null) stages.forEach { it.call("state", JSONObject.quote(json)) }
        }
    }

    /** What a host gets of its guests, for the stream's pages too while live: pictures, skins, webcams, emotes (its threads). */
    fun hostFeed(h: HostShare): DisplayFeed? = if (stages.isNotEmpty() && h === host && guest == null) toStages else null

    /** A friend's session, one's own console or game computer, or this device's own screen shared. */
    /** Something plays that can go out: one's own console, a friend's session, this device's screen. */
    val canGoLive: Boolean get() = hasSource
    private val hasSource: Boolean get() = guest != null || console != null || host?.device == true

    private fun sourceChanged() {
        main.removeCallbacks(endTimer)
        attachFeed()
        applyFlags()
        applyMix()
        sendSession()
        sendStatus()
        // This device's own screen shared has no game picture here
        LiveWebPages.play(guest != null || console != null)
        // No session: no stream. A moment's grace, for the one that takes a lost one's place ("Join again")
        if (!hasSource && live) main.postDelayed(endTimer, 2000)
    }

    /** The session's display feed goes to the display on screen and, while live, to the stream's page. */
    private fun attachFeed() {
        hud?.get()?.live(toldLive)
        val s = guest ?: return
        // After the app's own attach (it attaches the display right after it has the session)
        main.post { if (s === guest) s.attach(s.shownFeed) }
    }

    /** A page of the stream just started: what it missed. A guest's comes with the display's (attachFeed). */
    private fun catchUp(page: LivePage) {
        if (guest != null) return attachFeed()
        if (host == null || hostStateJson.isEmpty()) page.call("state", JSONObject.quote(ownState()))
        host?.catchUp(PageFeed { listOf(page) })
    }

    /** What a session hands its display: the display on screen, and the stream's page too while live. */
    fun feedFor(s: GuestSession, feed: DisplayFeed?): DisplayFeed? = if (stages.isNotEmpty() && s === guest) LiveFan(feed) else feed

    /** The display on the game picture is there (HudWeb): it shows LIVE as everybody sees it. */
    fun hudMade(h: HudWeb) {
        hud = WeakReference(h)
        h.live(toldLive)
    }

    /** The display on screen wants everybody's inputs, or not: whether the session should send them. */
    fun hudWant(on: Boolean): Boolean {
        hudWants = on
        return on || stageWants
    }

    private val stageWants: Boolean get() = parts.any { it?.wants == true }

    private fun applyWants() {
        guest?.wantInputs(hudWants || stageWants)
    }

    // ------------------------------------------------------------------ what the others see, what goes in

    private fun applyFlags() {
        if (!::app.isInitialized) return
        // Settings › Voice & webcam › When others go live (Keep.noStreams): for the host too
        val leave = app.getSharedPreferences("controltogether", Context.MODE_PRIVATE).getBoolean("no_streams", false)
        val on = toldLive
        val login = twitchLogin
        guest?.withLiveHandle {
            LiveNative.sessionLive(it, on, leave)
            LiveNative.sessionTwitch(it, login)
            LiveNative.sessionQueueChat(it, chatLogin, chatRead)
        }
        host?.withLiveHandle {
            LiveNative.hostLive(it, on, leave)
            LiveNative.hostTwitch(it, login)
            LiveNative.hostQueueChat(it, chatLogin, chatRead)
        }
        hud?.get()?.live(on)
    }

    /** Levels and parts from the settings; who is left out; the room's music where the host lets it in. */
    private fun applyMix() {
        if (!::app.isInitialized) return
        LiveNative.levels(LiveSettings.int(app, "live/game_level"), LiveSettings.int(app, "live/voices_level"), LiveSettings.int(app, "live/mic_level"))
        LiveNative.parts(LiveSettings.bool(app, "live/voices"), LiveSettings.bool(app, "live/own_mic"))
        var mask = 0L
        var music = false
        val players = guest?.room?.value?.players ?: host?.room?.value?.players ?: emptyList()
        for (p in players) {
            if (p.slot !in 0..63) continue
            if (p.media and MEDIA_NO_STREAMS != 0) mask = mask or (1L shl p.slot)
            if (p.host && p.media and MEDIA_MUSIC_IN_STREAMS != 0) music = true
        }
        for (slot in guest?.mutedForMe?.value ?: emptySet()) if (slot in 0..63) mask = mask or (1L shl slot)
        LiveNative.leftOut(mask)
        LiveNative.roomMusic(music)
    }

    private fun settingsChanged() {
        applyMix()
        applyFlags()
        loadPlaces()
    }

    // ------------------------------------------------------------------ the places it goes to

    /** The list as the settings have it now; while live, what changed in it happens at once, the others go on. */
    private fun loadPlaces() {
        val before = places
        val now = LiveSettings.places(app)
        val saved = now.filter { LiveSettings.keySaved(app, it) }.associate { it.id to LiveSettings.keyAt(app, it) }
        if (saved != keys) keys = saved
        if (now == before) return
        places = now
        if (!live || testPlaces != null) return
        val (gone, join) = LivePlaces.changes(before, now)
        gone.forEach { LiveNative.removePlace(it) }
        join.forEach { join(it) }
        poll()
    }

    /** What a place that is on still needs, "" for nothing. */
    fun missing(p: LivePlace): String = needs(p)
    private fun needs(p: LivePlace) = LivePlaces.missing(p, p.id in keys)

    /** The address with the key at its end; null where the key cannot be read. */
    private fun addressOf(p: LivePlace): String? {
        val key = if (testPlaces == null && p.id in keys) LiveSettings.secret(app, p.keyName) else ""
        return if (key.isEmpty() && p.service != "other") null else LivePlaces.address(p, key)
    }

    /** While live: this place connects (anew). */
    private fun join(p: LivePlace) {
        if (needs(p).isEmpty()) addressOf(p)?.let { LiveNative.setPlace(p.id, it, p.shape) }
    }

    /** A place of the running stream has another key (LiveSettings.saveSecret): it connects with it, the others stay. */
    fun keyChanged(name: String) {
        loadPlaces()
        if (live && testPlaces == null) places.firstOrNull { it.on && it.keyName == name }?.let {
            join(it)
            poll()
        }
    }

    /** A place on or off; while live it joins or leaves, the others go on. */
    fun setPlaceOn(id: String, on: Boolean) = LiveSettings.setPlaces(app, places.map { if (it.id == id) it.copy(on = on) else it })

    /** A place that failed, once more. */
    fun retry(id: String) {
        if (live) places.firstOrNull { it.on && it.id == id }?.let(::join)
        poll()
    }

    /**
     * What was copied becomes this place's stream key (`kind` "key"), its stream URL ("url"), or whichever of the two it
     * is, both at once too ("any": TikTok gives both). What is wrong with it, "" for nothing.
     */
    fun paste(id: String, kind: String): String {
        val got = copied()
        val place = places.firstOrNull { it.id == id } ?: return ""
        val note = when (kind) { "url" -> LivePlaces.urlNote(got); "any" -> LivePlaces.eitherNote(got); else -> LivePlaces.keyNote(got) }
        if (note.isNotEmpty()) return note
        val (url, key) = LivePlaces.copied(got)
        if (kind != "key" && url.isNotEmpty()) LiveSettings.setPlaces(app, places.map { if (it.id == id) it.copy(server = url) else it })
        if (kind == "url" || key.isEmpty()) return ""
        return if (LiveSettings.saveSecret(app, place.keyName, key)) "" else "The key could not be saved, so it is kept only until the app quits."
    }

    private fun copied(): String {
        val board = app.getSystemService(android.content.ClipboardManager::class.java)
        return runCatching { board.primaryClip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(app)?.toString() }.getOrNull()?.trim() ?: ""
    }

    // ------------------------------------------------------------------ going live

    /** Goes live; returns what is missing, "" if it started (the desktop's LiveController::start()). */
    fun start(): String {
        if (live) return ""
        val why = begin()
        showProblem(why)
        return why
    }

    // ---- The tests' way in, as the desktop's PSRPT_LIVE_START: live to these addresses (rtmp:// with the key in
    // them; `upright` takes the upright picture) four seconds into the session, for `seconds`. They are never kept
    // or shown.
    private var testPlaces: List<LivePlace>? = null

    /**
     * Whether the tests may go live: only with `adb shell setprop debug.controltogether.tests 1`, which a computer connected
     * to the device can set and no app on it can. Without this any app could send a session to an address of its own.
     */
    fun testsMay(): Boolean {
        val may = testsSay("tests")
        if (!may) android.util.Log.i("ControlTogether", "live: the tests' way in is closed")
        return may
    }

    /** The same for joining an invite from outside the app without the question (OutsideInvite): `debug.controltogether.join`. */
    fun testsJoin(): Boolean = testsSay("join")

    private fun testsSay(what: String): Boolean = runCatching {
        ProcessBuilder("/system/bin/getprop", "debug.controltogether.$what").start().inputStream.bufferedReader().use { it.readText().trim() } == "1"
    }.getOrDefault(false)

    fun test(wide: String?, upright: String?, seconds: Int) {
        val list = listOfNotNull(wide?.let { LivePlace("test", "other", "Test", true, false, it) }, upright?.let { LivePlace("test-upright", "other", "Test upright", true, true, it) })
        if (list.isEmpty() || list.any { LivePlaces.missing(it, false).isNotEmpty() }) return
        testPlaces = list
        android.util.Log.i("ControlTogether", "live: the test goes live four seconds into the session")
        val waitForSession = object : Runnable {
            var waited = 0
            override fun run() {
                if (!hasSource) {
                    if (waited++ < 180) main.postDelayed(this, 1000)
                    return
                }
                main.postDelayed({
                    val why = start()
                    android.util.Log.i("ControlTogether", if (why.isEmpty()) "live: the test started" else "live: the test did not start: $why")
                    if (why.isEmpty() && seconds > 0) main.postDelayed({ measure() }, seconds * 1000L - 2000)
                    if (why.isEmpty() && seconds > 0) main.postDelayed({
                        android.util.Log.i("ControlTogether", "live: the test ends: ${String(LiveNative.stats())}")
                        stop()
                    }, seconds * 1000L)
                }, 4000)
            }
        }
        main.post(waitForSession)
    }

    /** The test (chat-check.sh): the chat beside the game with its test messages, once live, and the voice says something. */
    fun testChat(context: Context) {
        init(context)
        var waited = 0
        val open = object : Runnable {
            override fun run() {
                if (stage == null || !live) {
                    if (waited++ < 180) main.postDelayed(this, 1000)
                    return
                }
                if (chatPage?.ready != true) {
                    openChat(context)
                    if (waited++ < 180) main.postDelayed(this, 1000)
                    return
                }
                val from = android.os.SystemClock.elapsedRealtime()
                main.postDelayed({
                    stage?.call("chatDo", JSONObject().put("do", "test").toString())
                    android.util.Log.i("ControlTogether", "live: the test's chat is open")
                    LiveVoice.say(context, "Luna: that jump was close.", 100.0, true) {
                        android.util.Log.i("ControlTogether", "live: the test's voice after ${android.os.SystemClock.elapsedRealtime() - from} ms: ${it.ifEmpty { "heard" }}")
                    }
                }, 3000)
            }
        }
        main.post(open)
    }

    /** The test: whether each page's stage (the display, scenes and alerts) is as large as its picture, to the log. */
    private fun measure() {
        for (p in parts.filterNotNull()) for (page in listOfNotNull(p.page, p.alerts))
            page.js("{const r=document.getElementById('live').getBoundingClientRect();" +
                "console.log('its stage is '+Math.round(r.right)+' x '+Math.round(r.bottom)+' in ${page.view.width} x ${page.view.height}')}", queue = false)
    }

    private fun begin(): String {
        if (!hasSource) return "Going live works while you play."
        val going = ArrayList<Pair<LivePlace, String>>()
        var missing = ""
        for (p in testPlaces ?: places) {
            if (!p.on) continue
            val needs = needs(p)
            val address = if (needs.isEmpty()) addressOf(p) else null
            if (address != null) going.add(p to address) else if (missing.isEmpty()) missing = LivePlaces.cannot(p, needs)
        }
        if (going.isEmpty()) return missing.ifEmpty { LivePlaces.NONE_ON }
        applyMix()
        val pictures = (0 until LiveNative.SHAPES).flatMap { quality(it).run { listOf(width, height, fps, kbps) } }
        LiveNative.start(going.map { it.first.id }.toTypedArray(), going.map { it.second }.toTypedArray(), going.map { it.first.shape }.toIntArray(),
            caFile(), pictures.toIntArray(), LivePlaces.AUDIO_KBPS)?.let { reason ->
            return reason.ifEmpty { "The last stream is still ending. Try again in a moment." }
        }
        stopping = false
        val why = makePictures()
        if (stage == null) {
            LiveNative.stop()
            teardown()
            return why
        }
        attachFeed()
        toldLive = false
        state = "connecting"
        stats = JSONObject()
        placesNow = emptyMap()
        poll()
        main.removeCallbacks(pollTick)
        main.postDelayed(pollTick, 500)
        return ""
    }

    private fun quality(shape: Int): LiveQuality =
        if (shape == LiveNative.UPRIGHT) LivePlaces.quality(shape, LiveSettings.string(app, "live/upright_quality"), LiveSettings.int(app, "live/upright_kbps"))
        else LivePlaces.quality(shape, LiveSettings.string(app, "live/quality"), LiveSettings.int(app, "live/video_kbps"))

    // ---- its pictures: each made when the first place that takes it joins, ended when the last one leaves

    /** The game's drawing and the pictures the places take; what went wrong with the first one if none could be made. */
    private fun makePictures(): String {
        val g = LiveGame()
        gamePicture = g
        if (!g.start()) return "This device could not draw the stream's picture."
        covers = false
        var why = ""
        for (shape in listOf(LiveNative.WIDE, LiveNative.UPRIGHT)) {
            if (!LiveNative.uses(shape)) continue
            if (stage == null) lead = shape
            val reason = makePart(shape)
            if (why.isEmpty()) why = reason
        }
        return why
    }

    /** One picture with its page; "" or why this device cannot make it, which its places say then. */
    private fun makePart(shape: Int): String {
        val g = gamePicture ?: return ""
        val p = LivePicture(app, shape, quality(shape), g) { died(it) }
        p.start()?.let { reason -> return refuse(shape, reason) }
        val part = Part(p)
        parts[shape] = part
        p.covered = covers
        newPage(part)
        return ""
    }

    /** This device cannot make this picture: its places say why, the other picture's go on. */
    private fun refuse(shape: Int, reason: String): String {
        val second = parts[1 - shape]?.picture?.awake == true
        val why = if (second) "This device's video encoder cannot make a second picture." else reason
        android.util.Log.w("ControlTogether", "live: no ${if (shape == LiveNative.UPRIGHT) "upright" else "wide"} picture: $why")
        LiveNative.noPicture(shape, why)
        return why
    }

    /** An encoder stopped by itself: once more, and if that does not hold, its places say so. */
    private fun died(p: LivePicture) {
        val part = parts[p.shape]?.takeIf { it.picture === p } ?: return
        p.rest()
        val now = android.os.SystemClock.elapsedRealtime()
        val again = part.died == 0L || now - part.died > 30_000
        part.died = now
        val why = if (again) p.wake() else "This device's video encoder (H.264) could not start."
        if (why != null) refuse(p.shape, why)
        showPages()
    }

    /**
     * The pictures the places take now (places join, leave and give up at any time). The leading page stays while the
     * other picture goes on, its encoder at rest: it makes the scenes, the alerts and their sounds for both.
     */
    private fun syncPictures() {
        if (gamePicture == null) return
        for (shape in listOf(lead, 1 - lead)) {
            val part = parts[shape]
            val used = LiveNative.uses(shape)
            when {
                used && part == null -> if (makePart(shape).isEmpty()) attachFeed()
                used && part != null -> if (!part.picture.awake) part.picture.wake()?.let { refuse(shape, it) }
                !used && part != null && shape != lead -> endPart(shape)
                !used && part != null && LiveNative.uses(1 - shape) -> part.picture.rest()
            }
        }
        showPages()
    }

    /** The pictures that go out, for the web pages on them: not the leading one's while its encoder is at rest. */
    private fun showPages() = LiveWebPages.show(parts.filterNotNull().filter { it.picture.awake }.mapNotNull { p -> p.picture.pages?.let { p.picture.shape to it } }.toMap())

    /** A picture has web pages now, or none any more: over them its alerts are drawn by a page of their own. */
    private fun alertsApart(shape: Int, on: Boolean) {
        val part = parts[shape] ?: return
        part.alerts?.close()
        part.alerts = null
        part.picture.setAlerts(null)
        if (!on) {
            part.page?.call("alertsApart", "false")
            return
        }
        val page = LivePage(part.picture.context, stage = true, upright = shape == LiveNative.UPRIGHT, alerts = true)
        // From when it can draw them, its picture's own page leaves them out
        page.onMessage = { if (it.optString("type") == "ready") part.page?.call("alertsApart", "true") }
        page.onGone = { if (part.alerts === page && parts[shape] === part) alertsApart(shape, true) }
        part.alerts = page
        part.picture.setAlerts(page.view)
    }

    private fun newPage(part: Part) {
        val upright = part.picture.shape == LiveNative.UPRIGHT
        val leads = part.picture.shape == lead
        val page = LivePage(part.picture.context, stage = true, upright = upright, follows = !leads)
        page.onMessage = { stageMessage(part, it) }
        // Its drawing process gave up: a new page, while the stream goes on
        page.onGone = {
            if (part.page === page && parts[part.picture.shape] === part) {
                page.close()
                newPage(part)
                attachFeed()
            }
        }
        part.page = page
        part.picture.setStage(page.view)
        if (leads) stage = page
        listStages()
    }

    private fun listStages() {
        stages = listOfNotNull(parts[lead]?.page, parts[1 - lead]?.page)
        showPages()
    }

    private fun endPart(shape: Int) {
        val part = parts[shape] ?: return
        parts[shape] = null
        listStages()
        part.picture.stop()
        part.page?.close()
        part.alerts?.close()
        // Nothing follows any more
        if (shape != lead) parts[lead]?.page?.call("mirrorWanted", "false")
        applyWants()
    }

    /** What viewers get of this shape now, for the preview in the stream menu (LivePicture.preview). */
    fun preview(shape: Int, across: Int, done: (android.graphics.Bitmap?) -> Unit) =
        parts[shape]?.picture?.preview(across, done) ?: done(null)

    fun stop() {
        stopping = true
        LiveNative.stop()
        teardown()
        poll()
    }

    /** Ends what this side runs for the stream (the picture, its page, the sounds) and tells the session. */
    private fun teardown() {
        main.removeCallbacks(stillTick)
        val ending = parts.filterNotNull()
        parts.fill(null)
        listStages()
        for (part in ending) {
            part.picture.stop()
            part.page?.close()
            part.alerts?.close()
        }
        LiveWebPages.scene(false)
        gamePicture?.stop()
        gamePicture = null
        stage = null
        AppCompanion.livePageGone()
        LiveNative.stopSound()
        LiveSound.stop()
        LiveVoice.stop()
        applyWants()
        sceneShown = "game"
        sceneChosen = "game"
        alerts = JSONObject()
        clearViewer()
        attachFeed()
        toldLive = false
        chatRead = false
        chatLogin = ""
        closeChat()
        applyFlags()
    }

    private val pollTick = object : Runnable {
        override fun run() {
            if (poll()) main.postDelayed(this, 500)
        }
    }

    /** The numbers; false once the stream is over. */
    private fun poll(): Boolean {
        val o = runCatching { JSONObject(String(LiveNative.stats(), Charsets.UTF_8)) }.getOrNull() ?: return true
        val now = o.optString("state", "off")
        stats = o
        if (now != state) state = now
        placesNow = placesOf(o, now == "off" || now == "failed")
        var going = true
        if (now == "off" || now == "failed") {
            going = false
            main.removeCallbacks(pollTick)
            stopping = false
            // It gave up by itself: the others should not see us as live any more
            if (stage != null || toldLive) teardown()
        } else if (now == "live" && !toldLive && !stopping) {
            // On air: now everybody sees it (and keeps seeing it while a lost connection is made again)
            toldLive = true
            applyFlags()
        }
        if (going && !stopping) syncPictures()
        sendStatus()
        return going
    }

    private fun placesOf(o: JSONObject, over: Boolean): Map<String, LivePlaceNow> {
        val out = LinkedHashMap<String, LivePlaceNow>()
        val each = o.optJSONObject("places")
        each?.keys()?.forEach { id ->
            val p = each.optJSONObject(id) ?: return@forEach
            out[id] = LivePlaceNow(p.optString("state"), p.optString("error"), p.optInt("kbps"), p.optInt("seconds"), p.optInt("dropped"), p.optInt("reconnects"))
        }
        // Switched on, but it cannot join yet: it says what it needs
        if (!over && testPlaces == null) for (p in places) if (p.on && p.id !in out) out[p.id] = LivePlaceNow("missing", needs(p))
        return out
    }

    private val problemEnd = Runnable {
        problem = ""
        sendStatus()
    }

    private fun showProblem(text: String) {
        problem = text
        main.removeCallbacks(problemEnd)
        sendStatus()
        if (text.isNotEmpty()) main.postDelayed(problemEnd, 8000)
    }

    /** The certificates an RTMPS server is checked against: the system's trusted ones, as one PEM file (once a start). */
    @Synchronized
    private fun caFile(): String {
        val file = File(app.filesDir, "live-certificates.pem")
        if (caWritten) return file.absolutePath
        runCatching {
            val store = KeyStore.getInstance("AndroidCAStore").apply { load(null) }
            val pem = StringBuilder()
            for (alias in store.aliases()) {
                if (!alias.startsWith("system:")) continue
                val cert = store.getCertificate(alias) as? X509Certificate ?: continue
                pem.append("-----BEGIN CERTIFICATE-----\n")
                pem.append(Base64.encodeToString(cert.encoded, Base64.NO_WRAP).chunked(64).joinToString("\n"))
                pem.append("\n-----END CERTIFICATE-----\n")
            }
            file.writeText(pem.toString())
            caWritten = true
        }
        return if (caWritten) file.absolutePath else ""
    }
    private var caWritten = false

    // ------------------------------------------------------------------ the stream's page

    private fun stageMessage(part: Part, m: JSONObject) {
        val type = m.optString("type")
        when (type) {
            "ready" -> {
                sendStatus()
                sendSession()
                sendView()
                part.page?.let(::catchUp)
                // The leading page says what the following one draws, as long as there is one
                if (parts[1 - lead]?.page?.ready == true) parts[lead]?.page?.call("mirrorWanted", "true")
                if (part.alerts?.ready == true) part.page?.call("alertsApart", "true")
                if (part.picture.shape == lead && chatPage != null) watchChat(true)
                if (part.picture.shape == lead) AppCompanion.livePage()
            }
            "alerts-layer" -> part.alerts?.call("alertsLayer", JSONObject.quote(m.optString("data", "{}")), scriptOf(m.opt("at")))
            "want" -> {
                part.wants = m.optBoolean("inputs")
                applyWants()
            }
            // Where the game goes in the upright picture
            "upright-game" -> if (part.picture.shape == LiveNative.UPRIGHT) {
                fun part(name: String, or: Double) = m.optDouble(name, or).toFloat()
                gamePicture?.place(LiveNative.UPRIGHT, floatArrayOf(part("x", 0.0), part("y", 0.0), part("w", 1.0), part("h", 1.0),
                    if (m.optBoolean("whole")) 1f else 0f, if (m.optBoolean("blurred")) 1f else 0f, part("zoom", 1.0), part("fx", 0.5), part("fy", 0.5)))
            }
            else -> if (part.picture.shape == lead) leaderMessage(type, m)
        }
    }

    /** What only the leading page says: it makes things happen, in both pictures. */
    private fun leaderMessage(type: String, m: JSONObject) {
        when (type) {
            // For the page that follows, as it is
            "mirror" -> parts[1 - lead]?.page?.call("mirror", JSONObject.quote(m.optString("kind")), scriptOf(m.opt("data")))
            "scene" -> {
                sceneShown = m.optString("id", "game").ifEmpty { "game" }
                sceneChosen = if (m.has("chosen")) m.optString("chosen") else sceneShown
                covers = m.optBoolean("covers")
                parts.forEach { it?.picture?.covered = covers }
                LiveWebPages.scene(sceneShown != "game")
                wantStills(m.optBoolean("wantsGamePicture"))
            }
            "alerts" -> alerts = m
            "sound" -> LiveSound.play(m.optString("src"), m.optDouble("volume", 100.0), m.optBoolean("stream", true), m.optBoolean("here", false),
                when (m.optString("on")) { "wide" -> 1 shl LiveNative.WIDE; "upright" -> 1 shl LiveNative.UPRIGHT; else -> 3 })
            "music" -> music(m)
            "viewer" -> press(m)
            "twitch-live" -> {
                val login = m.optString("login").lowercase()
                val ok = login.length in 3..25 && login.all { it in 'a'..'z' || it in '0'..'9' || it == '_' }
                twitchLogin = if (ok) login else ""
                applyFlags()
            }
            // The merged chat: whether one is read, a viewer's "!join CODE", and all of it while it is open here
            "queue-chat" -> {
                chatRead = m.optBoolean("reads")
                chatLogin = m.optString("twitch").lowercase()
                applyFlags()
            }
            "queue-join" -> {
                val json = m.toString().toByteArray(Charsets.UTF_8)
                guest?.withLiveHandle { LiveNative.sessionQueueJoin(it, json) }
                host?.withLiveHandle { LiveNative.hostQueueJoin(it, json) }
            }
            "companion" -> AppCompanion.fromLive(m)
            "companion-done" -> AppCompanion.done(m.optLong("press"), m.optString("error"))
            "chat" -> chatPage?.call("chatNow", m.toString())
            "chat-sent" -> chatPage?.call("chatSent", JSONObject.quote(m.optString("problem")))
            // The voice reads a message out loud, or leaves off ("")
            "voice" -> LiveVoice.say(app, m.optString("text"), m.optDouble("volume", 80.0), m.optBoolean("stream", true)) { problem ->
                stage?.call("voiceDone", JSONObject.quote(problem))
            }
        }
    }

    /** A value of a message, as JavaScript again. */
    private fun scriptOf(v: Any?): String = when (v) {
        null, JSONObject.NULL -> "null"
        is String -> JSONObject.quote(v)
        else -> v.toString()
    }

    private fun music(m: JSONObject) {
        val list = m.optJSONArray("src")
        val src = (0 until (list?.length() ?: 0)).mapNotNull { list!!.optString(it).takeIf { s -> s.isNotEmpty() } }
        val fallback = if (m.isNull("fallback")) null else m.optString("fallback").takeIf { it.isNotEmpty() }
        LiveSound.music(src, fallback, m.optBoolean("shuffle"), m.optDouble("volume", 100.0))
    }

    /** From the settings page: the messages that are not its own. */
    private fun settingsMessage(m: JSONObject) {
        when (m.optString("type")) {
            "place-retry" -> retry(m.optString("id"))
            "paste" -> {
                val id = m.optString("id")
                val kind = m.optString("kind")
                if (kind == "source") {
                    // A web page's address: the settings judge it
                    settingsPage?.call("pasted", JSONObject.quote(id), "\"source\"", "\"\"", JSONObject.quote(copied().take(4000)))
                    return
                }
                val note = paste(id, kind)
                settingsPage?.call("pasted", JSONObject.quote(id), JSONObject.quote(kind), JSONObject.quote(note))
            }
            "ready" -> {
                sendStatus()
                LiveWebPages.look(false) // it says when it shows them (again)
            }
            "sources-look" -> LiveWebPages.look(m.optBoolean("on"))
            "source-reload" -> LiveWebPages.reload(m.optString("id"))
            "golive" -> start()
            "stoplive" -> stop()
            "close" -> closeSettings()
            "chat-open" -> {
                if (!settingsEmbedded) closeSettings()
                openChat(app)
            }
            "alert-test" -> stage?.call("alertTest", JSONObject.quote(m.optString("kind", "follow")))
            "sound" -> LiveSound.play(m.optString("src"), m.optDouble("volume", 100.0), m.optBoolean("stream", false) && live, m.optBoolean("here", true))
            "viewer" -> press(m)
        }
    }

    /** The live settings page, at one of its parts (its hash); `context`: the activity, which the page's pickers and lists need. */
    fun openSettings(context: Context, hash: String = "") {
        init(context)
        if (settingsPage != null) return
        val page = LivePage(context, stage = false, hash = hash)
        page.onMessage = { settingsMessage(it) }
        page.onGone = { if (settingsPage === page) closeSettings() }
        settingsPage = page
    }

    // ---- the viewers' chat beside the game (docs/live-streaming.md, "One chat for every platform")

    /** Opens it over the right side of the game (its lower part, held upright); only while the stream's page is there. */
    fun openChat(context: Context) {
        if (chatPage != null || stage == null) return
        val page = LivePage(context, stage = false, chat = true)
        page.onMessage = { chatMessage(it) }
        page.onGone = { if (chatPage === page) closeChat() }
        chatPage = page
    }

    fun closeChat() {
        val page = chatPage ?: return
        chatPage = null
        chatTyping = false
        watchChat(false)
        page.close()
    }

    /** The stream's page tells every message only while somebody looks. */
    private fun watchChat(on: Boolean) = stage?.call("chatDo", JSONObject().put("do", "watch").put("on", on).toString())

    private fun chatMessage(m: JSONObject) {
        when (m.optString("type")) {
            "ready" -> watchChat(true)
            "chat-do" -> stage?.call("chatDo", m.toString())
            "chat-typing" -> chatTyping = m.optBoolean("on")
            "chat-settings" -> settingsPage?.js("location.hash='#chat'") ?: openSettings(app, "chat")
            "copy" -> runCatching {
                app.getSystemService(android.content.ClipboardManager::class.java)
                    .setPrimaryClip(android.content.ClipData.newPlainText("Chat", m.optString("text")))
            }
            "close" -> closeChat()
        }
    }

    fun closeSettings() {
        LiveWebPages.look(false)
        settingsPage?.close()
        settingsPage = null
        settingsEmbedded = false
    }

    /** The settings page is one of Settings' pages (ui/SettingsWeb.kt), not laid over everything. */
    var settingsEmbedded by liveState(false)
        private set

    /**
     * The settings page as a page of the app's Settings (Live streaming, Stream scenes, Browser sources,
     * Twitch, Chat, Alerts, Viewer actions, Twitch elements): one for all eight, its hash says which. One laid
     * over everything gives way to it.
     */
    fun embeddedSettings(context: Context, hash: String): LivePage {
        settingsPage?.takeIf { settingsEmbedded }?.let { return it }
        closeSettings()
        init(context)
        val page = LivePage(context, stage = false, inSettings = true, hash = hash)
        page.onMessage = { settingsMessage(it) }
        page.onGone = { if (settingsPage === page) closeSettings() }
        settingsPage = page
        settingsEmbedded = true
        return page
    }

    /** The companion beside this device (AppCompanion.kt, web/js/live/companion.js): only while the stream's page is there. */
    fun companion(m: JSONObject) = stage?.call("companion", m.toString()) ?: Unit

    /** The session's menu: a scene, the countdown, the alerts. */
    fun showScene(id: String) = stage?.call("scene", JSONObject.quote(id))
    fun restartCountdown() = stage?.call("restartCountdown")
    /** The lobby's layout: "grid" or "talker" (who talks big). */
    fun lobbyLayout(layout: String) = stage?.call("lobby", JSONObject.quote(layout), "-1")
    fun alertCommand(command: String) = stage?.call("alerts", JSONObject.quote(command))
    fun testAlert() = stage?.call("alertTest", JSONObject.quote("follow"))

    private fun sendStatus() {
        val s = JSONObject(stats.toString())
        s.put("state", state)
        s.put("inSession", hasSource)
        s.put("keyStore", LiveSettings.keyStore)
        // What is missing for going live (Go live on the settings page), for a moment
        s.put("problem", problem)
        s.put("where", LivePlaces.where(places))
        s.put("places", JSONObject().also { o ->
            if (live) placesNow.forEach { (id, p) ->
                o.put(id, JSONObject().put("state", p.state).put("error", p.error).put("kbps", p.kbps).put("seconds", p.seconds)
                    .put("dropped", p.dropped).put("reconnects", p.reconnects))
            }
        })
        // Stream URLs are hidden on the settings page while they are not being typed
        s.put("streamerMode", Streamer.on)
        val json = s.toString()
        stages.forEach { it.call("status", json, queue = false) }
        settingsPage?.call("status", json, queue = false)
    }

    /** The size of the display on this device's screen (dp, the page's CSS px), for the stream's display. */
    fun setView(width: Double, height: Double) {
        if (width == viewW && height == viewH) return
        viewW = width
        viewH = height
        sendView()
    }

    private fun sendView() {
        val json = JSONObject().put("width", viewW).put("height", viewH).toString()
        stages.forEach { it.call("view", json) }
    }

    /** What the scenes say about the session. */
    private fun sendSession() {
        if (stages.isEmpty()) return
        val me = ownName.ifBlank { "Player" }
        val o = JSONObject().put("startedAt", startedAt.toDouble()).put("ownName", me).put("reconnecting", false)
        val s = guest
        val c = console
        val h = host
        if (s != null) {
            o.put("kind", "guest")
            o.put("game", "")
            o.put("hostName", s.room.value?.hostName ?: "")
            o.put("justTalk", talkOnly)
            val phase = s.phase.value
            if (phase is Phase.Ended) o.put("reconnecting", phase.reason == Native.END_HOST_RECONNECTING)
            if (phase == Phase.Connecting) o.put("reconnecting", true)
            // The host lets us run its viewer queue for our stream (docs/viewer-queue.md): its card on our stream, "Play with" us
            o.put("room", if (s.room.value?.runsQueue == true) JSONObject().put("queue", s.queueJson) else JSONObject())
        } else if (c != null || h?.device == true) {
            o.put("game", if (c != null) game() else "")
            o.put("kind", if (h != null) "host" else if (c?.label == "Game computer") "gc" else "console")
            o.put("hostName", me)
            o.put("justTalk", false)
            if (c?.state?.value == ConsoleSession.State.Connecting) o.put("reconnecting", true)
            if (h != null) {
                val most = if (relay) 16 else 8
                val room = h.room.value
                o.put("room", JSONObject().put("title", h.setup.title.trim()).put("public", h.setup.listed).put("browsers", room.web.isNotEmpty())
                    .put("freePlaces", max(0, most - room.players.size)).put("maxPlayers", most).put("link", "").put("webPage", room.web)
                    // The viewer queue as the host's state has it (on, link, seats, playing, line): the scenes show it
                    .put("queue", h.queueJson))
            } else {
                o.put("room", JSONObject())
            }
        } else {
            return
        }
        val json = o.toString()
        stages.forEach { it.call("session", json) }
    }

    /** One's own console or game computer: only this player, for the display and the scenes. */
    private fun ownState(): String {
        val me = ownName.ifBlank { "Player" }
        return JSONObject().put("you", 0).put("mode", "together").put("players", JSONArray().put(
            JSONObject().put("slot", 0).put("name", me).put("host", true).put("canControl", true).put("inControl", true)
                .put("controller", 0).put("battery", 255).put("player", 1).put("media", 0).put("avatar", ""),
        )).toString()
    }

    private var chatSeen = 0
    private fun newChat(list: List<ChatLine>) {
        val stage = stage
        if (stage == null) {
            chatSeen = list.lastOrNull()?.seq ?: chatSeen
            return
        }
        for (line in list) if (line.seq > chatSeen && !line.history)
            stage.call("chat", JSONObject().put("slot", line.slot).put("name", line.name).put("text", line.text).put("own", line.own).toString())
        chatSeen = max(chatSeen, list.lastOrNull()?.seq ?: 0)
    }

    /** A still of the game every few seconds while a scene shows it (Be right back, Play with us, the lobby). */
    private val stillTick = object : Runnable {
        override fun run() {
            gamePicture?.still { jpeg ->
                val picture = JSONObject.quote(Base64.encodeToString(jpeg ?: return@still, Base64.NO_WRAP))
                stages.forEach { it.call("gamePicture", picture) }
            }
            main.postDelayed(this, 5000)
        }
    }

    private fun wantStills(on: Boolean) {
        main.removeCallbacks(stillTick)
        if (on) stillTick.run()
    }

    // ------------------------------------------------------------------ the system's file picker

    private var pickPage: WeakReference<LivePage>? = null
    private var pickId = 0

    /** A page asks for a file of the player's own: a sound, music, or a look pack. */
    fun pick(page: LivePage, id: Int, kind: String) {
        val open = picker
        if (open == null) {
            page.picked(id, null)
            return
        }
        pickPage?.get()?.picked(pickId, null) // one at a time: an earlier ask gets nothing
        pickPage = WeakReference(page)
        pickId = id
        open(if (kind == "sound" || kind == "music") arrayOf("audio/*") else arrayOf("*/*"))
    }

    /** The picker's answer (null: none chosen). */
    fun picked(uri: Uri?) {
        val page = pickPage?.get()
        pickPage = null
        page?.picked(pickId, uri)
    }

    // ------------------------------------------------------------------ viewer actions

    private fun press(m: JSONObject) {
        val p = PadState(
            m.optInt("buttons"), m.optInt("l2").coerceIn(0, 255), m.optInt("r2").coerceIn(0, 255),
            m.optInt("lx").coerceIn(-32768, 32767), m.optInt("ly").coerceIn(-32768, 32767),
            m.optInt("rx").coerceIn(-32768, 32767), m.optInt("ry").coerceIn(-32768, 32767),
        )
        val ms = m.optInt("ms")
        viewerGen++
        val gen = viewerGen
        viewer = if (ms > 0) p else PadState()
        resendPad?.invoke()
        if (ms <= 0) return
        main.postDelayed({ if (viewerGen == gen) clearViewer() }, min(ms, 10000).toLong())
    }

    private fun clearViewer() {
        viewerGen++
        if (viewer == PadState()) return
        viewer = PadState()
        resendPad?.invoke()
    }

    // ------------------------------------------------------------------ the display's feed for the stream's pages (the session's threads)

    /** What the stream's pages get of a session. */
    internal val toStages: DisplayFeed = PageFeed { stages }

    internal fun feedState(json: String) {
        val talk = runCatching { JSONObject(json).optBoolean("talkOnly") }.getOrDefault(false)
        if (talk != talkOnly) main.post {
            talkOnly = talk
            sendSession()
        }
        toStages.state(json)
    }
}

/** A session's display feed as calls into the stream's pages (web/js/live/bridge.js). */
private class PageFeed(private val pages: () -> List<LivePage>) : DisplayFeed {
    override fun state(json: String) = each("state", JSONObject.quote(json))
    override fun inputs(json: String) = each("inputs", json, queue = false)
    override fun blob(hash: String, data: ByteArray, skin: Boolean) = each("blob", JSONObject.quote(hash), text(data), skin.toString())
    override fun cam(slot: Int, jpeg: ByteArray) = each("cam", slot.toString(), text(jpeg), queue = false)
    // Everybody's emotes fly in the stream; a controller's wheel and the pack chosen are this screen's alone
    override fun emote(json: String) { if (!json.contains("\"wheel\"") && !json.contains("\"chosen\"")) each("emote", json, queue = false) }

    private fun text(data: ByteArray) = JSONObject.quote(Base64.encodeToString(data, Base64.NO_WRAP))
    private fun each(name: String, vararg args: String, queue: Boolean = true) = pages().forEach { it.call(name, *args, queue = queue) }
}

/** The session's display feed to the display on screen and the stream's pages alike. */
private class LiveFan(private val hud: DisplayFeed?) : DisplayFeed {
    override fun state(json: String) { hud?.state(json); LiveStream.feedState(json) }
    override fun inputs(json: String) { hud?.inputs(json); LiveStream.toStages.inputs(json) }
    override fun blob(hash: String, data: ByteArray, skin: Boolean) { hud?.blob(hash, data, skin); LiveStream.toStages.blob(hash, data, skin) }
    override fun cam(slot: Int, jpeg: ByteArray) { hud?.cam(slot, jpeg); LiveStream.toStages.cam(slot, jpeg) }
    override fun emote(json: String) { hud?.emote(json); LiveStream.toStages.emote(json) }
}
