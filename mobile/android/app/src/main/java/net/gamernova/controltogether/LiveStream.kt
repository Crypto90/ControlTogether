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
 * docs/live-streaming.md): the settings and the key, Go live and Stop live, the numbers every half a
 * second, and telling the session: the others see LIVE next to this player's name once the stream
 * is on air, and whether this player asks to be left out of their streams. One stream for the whole
 * app; it follows whatever plays (a friend's session, one's own console or game computer, hosting it,
 * this device's own screen shared) and goes on with a session that takes a lost one's place, as the
 * desktop's does.
 *
 * The core mixes the sound and sends (ctlive.h; the AAC encoder and the game picture's second decoder
 * are in cpp/live_jni.cpp); LivePicture draws and encodes the picture; the stream's page (live.html,
 * LiveWeb.kt) draws the display, the scenes, the alerts and the Twitch elements; LiveSound plays the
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
    /** The stream's page, while live. */
    var stage by liveState<LivePage?>(null)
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

    /** Twitch's own choice of the nearest ingest server, over TLS (as the desktop's kTwitchServer). */
    private const val TWITCH_SERVER = "rtmps://ingest.global-contribute.live-video.net/app"
    private class Quality(val w: Int, val h: Int, val fps: Int, val kbps: Int)
    private val qualities = mapOf(
        "720p30" to Quality(1280, 720, 30, 3000), "720p60" to Quality(1280, 720, 60, 4500),
        "1080p30" to Quality(1920, 1080, 30, 4500), "1080p60" to Quality(1920, 1080, 60, 6000),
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
        LiveSettings.watch { settingsChanged() }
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
    private var picture: LivePicture? = null
    /** The stream's page for the session's threads. */
    @Volatile private var stageNow: LivePage? = null
    private var toldLive = false
    /** Stop was asked for: the engine may say "live" a moment longer, which is not told any more. */
    private var stopping = false
    private var twitchLogin = ""
    private var hudWants = false
    private var stageWants = false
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
                scope.launch { s.speaking.collect { slots -> stage?.call("talking", JSONArray(slots.toList()).toString()) } },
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
            )
        }
        sourceChanged()
    }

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
            if (guest == null) stage?.call("state", JSONObject.quote(json))
        }
    }

    /** A friend's session, one's own console or game computer, or this device's own screen shared. */
    private val hasSource: Boolean get() = guest != null || console != null || host?.device == true

    private fun sourceChanged() {
        main.removeCallbacks(endTimer)
        attachFeed()
        applyFlags()
        applyMix()
        sendSession()
        sendStatus()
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

    /** What a session hands its display: the display on screen, and the stream's page too while live. */
    fun feedFor(s: GuestSession, feed: DisplayFeed?): DisplayFeed? = if (stageNow != null && s === guest) LiveFan(feed) else feed

    /** The display on the game picture is there (HudWeb): it shows LIVE as everybody sees it. */
    fun hudMade(h: HudWeb) {
        hud = WeakReference(h)
        h.live(toldLive)
    }

    /** The display on screen wants everybody's inputs, or not: whether the session should send them. */
    fun hudWant(on: Boolean): Boolean {
        hudWants = on
        return on || (stageNow != null && stageWants)
    }

    private fun applyWants() {
        guest?.wantInputs(hudWants || (stageNow != null && stageWants))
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
        }
        host?.withLiveHandle {
            LiveNative.hostLive(it, on, leave)
            LiveNative.hostTwitch(it, login)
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
    }

    // ------------------------------------------------------------------ going live

    /** Goes live; returns what is missing, "" if it started (the desktop's LiveController::start()). */
    fun start(): String {
        if (live) return ""
        val why = begin()
        showProblem(why)
        return why
    }

    // ---- The tests' way in, as the desktop's PSRPT_LIVE_START: live to `url` (rtmp:// with the key in
    // it) four seconds into the session, for `seconds`. The address is never kept or shown.
    @Volatile private var testUrl: String? = null

    fun test(url: String, seconds: Int) {
        if (!url.startsWith("rtmp://") && !url.startsWith("rtmps://")) return
        testUrl = url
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
                    if (why.isEmpty() && seconds > 0) main.postDelayed({
                        android.util.Log.i("ControlTogether", "live: the test ends: ${String(LiveNative.stats())}")
                        stop()
                    }, seconds * 1000L)
                }, 4000)
            }
        }
        main.post(waitForSession)
    }

    private fun begin(): String {
        if (!hasSource) return "Going live works while you play."
        // The tests' way in (test()): its address as it is, never kept
        val test = testUrl
        val custom = test != null || LiveSettings.string(app, "live/service") == "custom"
        var base = test ?: if (custom) LiveSettings.string(app, "live/server").trim() else TWITCH_SERVER
        base = base.trimEnd('/')
        if (custom && !base.startsWith("rtmp://") && !base.startsWith("rtmps://"))
            return "Add the address of your streaming service (rtmp:// or rtmps://) under Settings → Live streaming."
        val key = if (test != null) "" else LiveSettings.secret(app, if (custom) "stream-key-custom" else "stream-key-twitch")
        if (!custom && key.isEmpty()) return "Add your Twitch stream key under Settings → Live streaming."
        val q = qualities[LiveSettings.string(app, "live/quality")] ?: qualities.getValue("720p30")
        val chosen = LiveSettings.int(app, "live/video_kbps")
        val kbps = if (chosen > 0) chosen.coerceIn(500, 20000) else q.kbps
        applyMix()
        val url = if (key.isEmpty()) base else "$base/$key"
        LiveNative.start(url, caFile(), q.w, q.h, q.fps, kbps, 160)?.let { reason ->
            return reason.ifEmpty { "The last stream is still ending. Try again in a moment." }
        }
        stopping = false
        val p = LivePicture(app, q.w, q.h, q.fps, kbps)
        p.start()?.let { reason ->
            LiveNative.stop()
            return reason
        }
        picture = p
        val page = newStage(p)
        stage = page
        stageNow = page
        attachFeed()
        toldLive = false
        state = "connecting"
        stats = JSONObject()
        sendStatus()
        main.removeCallbacks(pollTick)
        main.postDelayed(pollTick, 500)
        return ""
    }

    private fun newStage(p: LivePicture): LivePage {
        val page = LivePage(p.context, stage = true)
        page.onMessage = { stageMessage(it) }
        // Its drawing process gave up: a new page, while the stream goes on
        page.onGone = {
            if (stage === page && picture === p) {
                page.close()
                val again = newStage(p)
                stage = again
                stageNow = again
                attachFeed()
            }
        }
        p.setStage(page.view)
        return page
    }

    fun stop() {
        stopping = true
        LiveNative.stop()
        teardown()
        poll()
    }

    /** Ends what this side runs for the stream (the picture, its page, the sounds) and tells the session. */
    private fun teardown() {
        main.removeCallbacks(stillTick)
        val p = picture
        picture = null
        p?.stop()
        LiveNative.stopSound()
        LiveSound.stop()
        stage?.close()
        stage = null
        stageNow = null
        stageWants = false
        applyWants()
        sceneShown = "game"
        sceneChosen = "game"
        alerts = JSONObject()
        clearViewer()
        attachFeed()
        toldLive = false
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
        sendStatus()
        return going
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

    private fun stageMessage(m: JSONObject) {
        when (m.optString("type")) {
            "ready" -> {
                sendStatus()
                sendSession()
                sendView()
                if (guest == null)
                    stage?.call("state", JSONObject.quote(if (host != null && hostStateJson.isNotEmpty()) hostStateJson else ownState()))
                attachFeed()
            }
            "want" -> {
                stageWants = m.optBoolean("inputs")
                applyWants()
            }
            "scene" -> {
                sceneShown = m.optString("id", "game").ifEmpty { "game" }
                sceneChosen = if (m.has("chosen")) m.optString("chosen") else sceneShown
                picture?.covered = m.optBoolean("covers")
                wantStills(m.optBoolean("wantsGamePicture"))
            }
            "alerts" -> alerts = m
            "sound" -> LiveSound.play(m.optString("src"), m.optDouble("volume", 100.0), m.optBoolean("stream", true), m.optBoolean("here", false))
            "music" -> music(m)
            "viewer" -> press(m)
            "twitch-live" -> {
                val login = m.optString("login").lowercase()
                val ok = login.length in 3..25 && login.all { it in 'a'..'z' || it in '0'..'9' || it == '_' }
                twitchLogin = if (ok) login else ""
                applyFlags()
            }
        }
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
            "ready" -> sendStatus()
            "golive" -> start()
            "stoplive" -> stop()
            "close" -> closeSettings()
            "alert-test" -> stage?.call("alertTest", JSONObject.quote(m.optString("kind", "follow")))
            "sound" -> LiveSound.play(m.optString("src"), m.optDouble("volume", 100.0), m.optBoolean("stream", false) && live, m.optBoolean("here", true))
            "viewer" -> press(m)
        }
    }

    /** The live settings page (`context`: the activity, which the page's pickers and lists need). */
    fun openSettings(context: Context) {
        init(context)
        if (settingsPage != null) return
        val page = LivePage(context, stage = false)
        page.onMessage = { settingsMessage(it) }
        page.onGone = { if (settingsPage === page) closeSettings() }
        settingsPage = page
    }

    fun closeSettings() {
        settingsPage?.close()
        settingsPage = null
        settingsEmbedded = false
    }

    /** The settings page is one of Settings' pages (ui/SettingsWeb.kt), not laid over everything. */
    var settingsEmbedded by liveState(false)
        private set

    /**
     * The settings page as a page of the app's Settings (Live streaming, Stream scenes, Twitch, Alerts,
     * Viewer actions, Twitch elements): one for all six, its hash says which. One laid over everything
     * gives way to it.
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
        val json = s.toString()
        stage?.call("status", json, queue = false)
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
        stage?.call("view", JSONObject().put("width", viewW).put("height", viewH).toString())
    }

    /** What the scenes say about the session. */
    private fun sendSession() {
        val stage = stage ?: return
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
        stage.call("session", o.toString())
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
            picture?.still { jpeg ->
                if (jpeg != null) stageNow?.call("gamePicture", JSONObject.quote(Base64.encodeToString(jpeg, Base64.NO_WRAP)))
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

    // ------------------------------------------------------------------ the display's feed for the stream's page (the session's threads)

    internal fun feedState(json: String) {
        val talk = runCatching { JSONObject(json).optBoolean("talkOnly") }.getOrDefault(false)
        if (talk != talkOnly) main.post {
            talkOnly = talk
            sendSession()
        }
        stageNow?.call("state", JSONObject.quote(json))
    }
    internal fun feedInputs(json: String) { stageNow?.call("inputs", json, queue = false) }
    internal fun feedBlob(hash: String, data: ByteArray, skin: Boolean) {
        stageNow?.call("blob", JSONObject.quote(hash), JSONObject.quote(Base64.encodeToString(data, Base64.NO_WRAP)), skin.toString())
    }
    internal fun feedCam(slot: Int, jpeg: ByteArray) {
        stageNow?.call("cam", slot.toString(), JSONObject.quote(Base64.encodeToString(jpeg, Base64.NO_WRAP)), queue = false)
    }
}

/** The session's display feed to the display on screen and the stream's page alike. */
private class LiveFan(private val hud: DisplayFeed?) : DisplayFeed {
    override fun state(json: String) { hud?.state(json); LiveStream.feedState(json) }
    override fun inputs(json: String) { hud?.inputs(json); LiveStream.feedInputs(json) }
    override fun blob(hash: String, data: ByteArray, skin: Boolean) { hud?.blob(hash, data, skin); LiveStream.feedBlob(hash, data, skin) }
    override fun cam(slot: Int, jpeg: ByteArray) { hud?.cam(slot, jpeg); LiveStream.feedCam(slot, jpeg) }
    override fun emote(json: String) { hud?.emote(json) }
}
