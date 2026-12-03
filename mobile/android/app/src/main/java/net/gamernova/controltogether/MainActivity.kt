// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.UiModeManager
import android.content.Intent
import android.content.pm.ActivityInfo
import android.content.pm.PackageManager
import android.content.res.Configuration
import android.hardware.display.DisplayManager
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import android.os.VibrationEffect
import android.view.Display
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.WindowManager
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.ContextCompat
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.unit.dp
import androidx.core.view.WindowCompat
import androidx.lifecycle.lifecycleScope
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlin.concurrent.thread
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import net.gamernova.controltogether.ui.CompanionScreen
import net.gamernova.controltogether.ui.CtTheme
import net.gamernova.controltogether.ui.HomeScreen
import net.gamernova.controltogether.ui.PlayScreen
import kotlin.random.Random

class MainActivity : ComponentActivity() {
    private val pads = Pads()
    private var touchPad = PadState()
    private var session by mutableStateOf<GuestSession?>(null)
    private var lastInvite = ""
    private var link by mutableStateOf("")
    private var name by mutableStateOf("")
    /** A controller was used lately: the touch controls step aside. */
    private var padInUse by mutableStateOf(false)
    private var padUsedAt = 0L
    private var sentKind = -1
    private val prefs by lazy { getSharedPreferences("controltogether", MODE_PRIVATE) }
    private val keep by lazy { Keep(this) }

    // Friends (the page's panel in a web view that lives as long as the app: FriendsWeb)
    private var friends by mutableStateOf<FriendsWeb?>(null)

    // Your PS5 or PS4: the consoles registered here, the ones the network shows, a session with one
    private val consoleStore by lazy { ConsoleStore(this) }
    private var myConsoles by mutableStateOf<List<MyConsole>>(emptyList())
    private var found by mutableStateOf<Map<String, FoundConsole>>(emptyMap())
    private var finder: ConsoleFinder? = null
    private var finderJob: kotlinx.coroutines.Job? = null
    private var consoleSession by mutableStateOf<ConsoleSession?>(null)
    private var registering by mutableStateOf<FoundConsole?>(null)
    /** Sharing one's own console or game computer, or this device's screen, with friends from here. */
    private var hostShare by mutableStateOf<HostShare?>(null)
    /** The share sheet: 0 not shown, 1 for the console or game computer playing, 2 for this device. */
    private var shareAsk by mutableStateOf(0)
    /** The host's voice chat waits for the microphone's permission. */
    private var hostTalkAsked = false

    private fun newHost(setup: HostSetup): HostShare {
        val h = HostShare(this, keep, name.ifBlank { defaultName() }, avatar, setup)
        h.onCount = { n -> HostingService.update(this, n) }
        // Friends see the session in our status and join from there, as from the desktop app
        h.onCard = { card -> runOnUiThread { friends?.setHosting(card) } }
        return h
    }

    /** Sharing what plays here (one's console or game computer); it goes on in the background (HostingService). */
    private fun startSharing(setup: HostSetup) {
        val s = consoleSession ?: return
        if (hostShare != null) return
        val h = newHost(setup)
        hostShare = h
        h.sourceName = s.name
        h.snapshot = { done -> s.snapshot(done) }
        h.start(s)
        // The room stays while the console sleeps, where the host wants it; friends ask to wake it
        h.onWake = { _ -> runOnUiThread { wakeRoomConsole() } }
        h.wakeOwn = { wakeRoomConsole() }
        h.onSlept = { who ->
            runOnUiThread { android.widget.Toast.makeText(this, "$who left and put the console to sleep.", android.widget.Toast.LENGTH_LONG).show() }
        }
        watchConsole(s)
        askNotifications()
        HostingService.startConsole(this)
    }

    /** The console sleeps and the room stays (Room stays while it sleeps), and while it is being woken. */
    private var roomAsleep by mutableStateOf(false)
    private var roomWakingNow by mutableStateOf(false)
    private var roomWaking: Boolean
        get() = roomWakingNow
        set(v) {
            roomWakingNow = v
            hostShare?.waking?.value = v // the panel's line says it too
        }
    private var consoleWatch: kotlinx.coroutines.Job? = null

    /**
     * While shared: one's own console's session ends (put to rest, lost) and the room stays, where the
     * host wants it; once a woken console plays again, it is shared in that room.
     */
    private fun watchConsole(s: ConsoleSession) {
        consoleWatch?.cancel()
        consoleWatch = lifecycleScope.launch {
            s.state.collect { st ->
                val h = hostShare ?: return@collect
                when (st) {
                    is ConsoleSession.State.Playing -> if (roomAsleep) {
                        h.shareAgain(s)
                        roomAsleep = false
                        roomWaking = false
                    }
                    is ConsoleSession.State.Ended -> when {
                        roomAsleep -> roomWaking = false // it did not wake: the room stays as it was
                        keep.hostKeepRoomAsleep && !s.away && !h.setup.gameComputer && playingConsole != null -> {
                            h.asleep(true)
                            roomAsleep = true
                        }
                    }
                    else -> {}
                }
            }
        }
    }

    /** Wakes the console of the room that stayed (the host, or a friend who asks), then plays it again once it answers. */
    private fun wakeRoomConsole() {
        val c = playingConsole ?: return
        if (!roomAsleep || roomWaking || hostShare == null) return
        roomWaking = true
        thread(name = "ct-wake") {
            if (!Native.consoleWake(c.host, c.ps5, c.key)) runOnUiThread {
                android.widget.Toast.makeText(this, "The console could not be woken from this device.", android.widget.Toast.LENGTH_LONG).show()
            }
        }
        val f = ConsoleFinder(c.host)
        lifecycleScope.launch {
            val ready = kotlinx.coroutines.withTimeoutOrNull(60000) {
                f.found.first { m -> m.values.any { (it.id.isNotEmpty() && it.id == c.id || it.host == c.host) && it.state == "ready" } }
            }
            f.close()
            if (!roomAsleep || hostShare == null) return@launch
            if (ready == null) {
                roomWaking = false
                android.widget.Toast.makeText(this@MainActivity, "The console did not wake up. You and your friends can try again.",
                    android.widget.Toast.LENGTH_LONG).show()
                return@launch
            }
            // A session of its own again; shared once it plays (watchConsole)
            val old = consoleSession
            // Already awake: its quality, microphone and link as one's own console's (Own.kt), no second wake
            val s = ConsoleSession.console(c, own, wake = false, onRumble = { l, r -> rumble(l, r) }, onEffect = { effect(it) })
            s.volume = keep.gameVolume / 100f
            if (ContextCompat.checkSelfPermission(this@MainActivity, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED)
                s.askMic = { runOnUiThread { consoleMic(true) } }
            consoleSession = s
            hostShare?.snapshot = { done -> s.snapshot(done) }
            s.begin()
            watchConsole(s)
            old?.close()
        }
    }

    /** Sharing this device's own screen: Android asks for the sound (the microphone's permission) and the notification, then for the screen. */
    private fun shareDevice(setup: HostSetup) {
        if (hostShare != null) return
        hostShare = newHost(setup)
        val wanted = buildList {
            if (Build.VERSION.SDK_INT >= 29 && ContextCompat.checkSelfPermission(this@MainActivity, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED)
                add(android.Manifest.permission.RECORD_AUDIO)
            if (Build.VERSION.SDK_INT >= 33 && ContextCompat.checkSelfPermission(this@MainActivity, android.Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
                add(android.Manifest.permission.POST_NOTIFICATIONS)
        }
        if (wanted.isEmpty()) askScreen() else askDevicePermissions.launch(wanted.toTypedArray())
    }

    private val askDevicePermissions = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { askScreen() }
    private val askNotify = registerForActivityResult(ActivityResultContracts.RequestPermission()) {}

    private fun askNotifications() {
        if (Build.VERSION.SDK_INT >= 33 && ContextCompat.checkSelfPermission(this, android.Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            askNotify.launch(android.Manifest.permission.POST_NOTIFICATIONS)
    }

    private fun askScreen() {
        if (hostShare?.device != true) return
        val mpm = getSystemService(android.media.projection.MediaProjectionManager::class.java)
        val asked = mpm != null && runCatching { screenAnswer.launch(mpm.createScreenCaptureIntent()) }.isSuccess
        if (!asked) {
            stopSharing()
            android.widget.Toast.makeText(this, "This device cannot share its screen.", android.widget.Toast.LENGTH_LONG).show()
        }
    }

    /** Android's "Start now" (or not): the service starts, and gets the screen for us. */
    private val screenAnswer = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { r ->
        val data = r.data
        if (hostShare?.device != true) return@registerForActivityResult
        if (r.resultCode != RESULT_OK || data == null) {
            stopSharing()
            return@registerForActivityResult
        }
        HostingService.onProjection = { projection -> runOnUiThread { deviceProjection(projection) } }
        HostingService.startDevice(this, r.resultCode, data)
    }

    private fun deviceProjection(projection: android.media.projection.MediaProjection?) {
        val h = hostShare
        if (projection == null || h == null || !h.device) {
            projection?.stop()
            stopSharing()
            if (projection == null) android.widget.Toast.makeText(this, "This device's screen could not be shared.", android.widget.Toast.LENGTH_LONG).show()
            return
        }
        val capture = DeviceCapture(this, projection)
        capture.onEnded = { runOnUiThread { stopSharing() } }
        h.startDevice(capture)
    }

    private fun stopSharing() {
        HostingService.onProjection = null
        hostWebcam?.stop()
        hostWebcam = null
        val wasHosting = hostShare != null
        if (wasHosting) friends?.setHosting(null)
        hostShare?.close()
        hostShare = null
        if (wasHosting) ownActivityToFriends()
        hostTalkAsked = false
        HostingService.stop(this)
    }

    /** The host's own voice chat: the microphone's permission first, as for a guest. */
    private fun hostTalk(on: Boolean) {
        val h = hostShare ?: return
        if (on && ContextCompat.checkSelfPermission(this, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            hostTalkAsked = true
            askMic.launch(android.Manifest.permission.RECORD_AUDIO)
        } else
            h.talk(on)
    }
    // Your game computer
    private val gcStore by lazy { GameComputerStore(this) }
    private var myComputers by mutableStateOf<List<MyGameComputer>>(emptyList())
    private var foundComputers by mutableStateOf<Map<String, FoundGameComputer>>(emptyMap())
    private var gcFinder: GameComputerFinder? = null
    private var gcFinderJob: kotlinx.coroutines.Job? = null
    private var pairing by mutableStateOf<FoundGameComputer?>(null)

    private fun startGcFinder(address: String = "") {
        stopGcFinder()
        val f = GameComputerFinder(address)
        gcFinder = f
        gcFinderJob = lifecycleScope.launch {
            f.found.collect { map ->
                foundComputers = map
                map.values.forEach {
                    gcStore.moved(it.id, it.address)
                    own.setGcWake(it.id, it.wake) // kept: Wake up & play once it sleeps
                }
            }
        }
    }

    private fun stopGcFinder() {
        gcFinderJob?.cancel()
        gcFinderJob = null
        gcFinder?.close()
        gcFinder = null
    }

    private fun playComputer(g: MyGameComputer) {
        // Not found, and it said which adapters wake it: asleep, woken first (Wake up & play)
        val wake = if (foundComputers.containsKey(g.id)) "" else own.gcWake(g.id)
        stopFinder()
        stopGcFinder()
        pads.reset()
        padPlayers.reset()
        touchPad = PadState()
        sentKind = -1
        playInput.reset()
        val s = ConsoleSession.gameComputer(g, gcStore.appId, "ControlTogether on ${defaultName()}", own, wake,
            padPlayers.connected { pads.isPad(it) }, onRumble = { l, r -> rumble(l, r) }, onEffect = { effect(it) })
        playingComputer = g
        startOwn(s)
    }

    // One's own console and game computer: their settings, the controllers in hand each their own player there
    private val own by lazy { OwnSettings(this) }
    private val padPlayers = PadPlayers().also { p ->
        p.onSeated = { name, player ->
            val there = consoleSession?.name ?: "the game computer"
            runOnUiThread { android.widget.Toast.makeText(this, "$name plays as player $player on $there.", android.widget.Toast.LENGTH_LONG).show() }
        }
        p.onFull = { name ->
            val there = consoleSession?.name ?: "the game computer"
            runOnUiThread { android.widget.Toast.makeText(this, "All four players on $there are taken: $name plays along as player 1.", android.widget.Toast.LENGTH_LONG).show() }
        }
    }
    /** Consoles hidden from the start page (Settings › Your consoles). */
    private var hiddenConsoles by mutableStateOf<List<OwnSettings.Hidden>>(emptyList())
    /** What a game computer shares, being chosen (its card's What it shares…). */
    private var sharesFor by mutableStateOf<MyGameComputer?>(null)
    /** A console's login PIN, being saved (its card's PIN). */
    private var pinFor by mutableStateOf<MyConsole?>(null)
    /** "Start right away" (Settings › Your consoles): tried once, while the app opens. */
    private var startedRightAway = false
    private val openedAt = SystemClock.uptimeMillis()

    /** Plays the console chosen to start right away as soon as it shows up on the network, once after the app opened (as the desktop's). */
    private fun startRightAway(map: Map<String, FoundConsole>) {
        if (startedRightAway || session != null || consoleSession != null || SystemClock.uptimeMillis() - openedAt > 60_000) return
        val id = own.startRightAway
        if (id.isEmpty()) return
        val c = myConsoles.firstOrNull { it.id.ifEmpty { it.host } == id } ?: return
        if (map.values.none { (it.id.isNotEmpty() && it.id == c.id) || it.host == c.host }) return
        startedRightAway = true
        playConsole(c)
    }
    /** The game computer that plays now. */
    private var playingComputer: MyGameComputer? = null
    /** The console microphone waits for the microphone's permission. */
    private var consoleMicAsked = false

    /** A session with one's own console or game computer begins: its sound, its microphone, the game in front. */
    private fun startOwn(s: ConsoleSession) {
        s.volume = keep.gameVolume / 100f
        if (ContextCompat.checkSelfPermission(this, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED)
            s.askMic = { runOnUiThread { consoleMic(true) } }
        consoleSession = s
        s.begin()
        watchOwn(s) // Reconnect by itself
        enterGame(true)
        ownActivityToFriends()
    }

    /** The microphone the console or game computer hears: the permission first, as for the voice chat. */
    private fun consoleMic(on: Boolean) {
        val s = consoleSession ?: return
        if (on && ContextCompat.checkSelfPermission(this, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            consoleMicAsked = true
            askMic.launch(android.Manifest.permission.RECORD_AUDIO)
        } else {
            s.askMic = null
            s.setMic(on)
        }
    }

    /** A paired game computer asked to update (its card's Update), and what it answered, in the desktop's words and box. */
    private fun updateComputer(g: MyGameComputer) {
        val seen = foundComputers[g.id]
        thread(name = "ct-gc-update") {
            val text = String(OwnNative.gcUpdate(g.address, gcStore.appId, g.pairing), Charsets.UTF_8)
            val answer = text.substringBefore('\n').toIntOrNull() ?: 0
            val words = text.substringAfter('\n', "")
            val said = net.gamernova.controltogether.ui.gcUpdateWords(g.name.ifBlank { seen?.name ?: "The game computer" },
                seen?.system.orEmpty(), seen?.version.orEmpty(), answer, words)
            runOnUiThread { ownInfo = said }
        }
    }

    /** A notice that stays until OK (a game computer's answer to Update): kicker, title, text. */
    private var ownInfo by mutableStateOf<Triple<String, String, String>?>(null)

    /** Looking for consoles while the start page shows (and at an address typed there). */
    private fun startFinder(address: String = "") {
        stopFinder()
        startGcFinder(address)
        val f = ConsoleFinder(address)
        if (!f.works) return
        finder = f
        finderJob = lifecycleScope.launch {
            f.found.collect { map ->
                found = map
                map.values.forEach { c -> if (c.id.isNotEmpty()) consoleStore.moved(c.id, c.host) }
                if (map.values.any { c -> myConsoles.any { it.id == c.id && it.host != c.host } }) myConsoles = consoleStore.list()
                startRightAway(map)
            }
        }
    }

    private fun stopFinder() {
        stopGcFinder()
        finderJob?.cancel()
        finderJob = null
        finder?.close()
        finder = null
    }

    /** The intro film over everything: at the first start of a new installation, and from How it works. */
    private var introOpen by mutableStateOf(false)

    private fun introDone(door: String) {
        introOpen = false
        keep.introState = "seen"
        // Its doors: Host a game goes to what can be shared here, Join a friend to the start page's invite
        if (door == "host") android.widget.Toast.makeText(this, "Your PS5 or PS4, your game computer, or This device: further down the start page.", android.widget.Toast.LENGTH_LONG).show()
    }

    /** One's own console that plays now (for what a shared room says it plays). */
    private var playingConsole: MyConsole? = null

    /**
     * What friends see us do with our own console or game computer while not sharing it, in the
     * desktop's words (updateFriendsActivity): "Playing Astro Bot on PS5", "Playing on Deck"; "" for nothing.
     */
    private fun ownActivity(): String {
        val s = consoleSession ?: return ""
        val pc = playingConsole
        val game = pc?.let { c -> (found.values.firstOrNull { it.id.isNotEmpty() && it.id == c.id } ?: found[c.host])?.running }.orEmpty()
        val console = if (pc != null) s.label else s.name
        return if (game.isBlank()) "Playing on $console" else "Playing $game on $console"
    }

    /** The status while no friend's session or our own sharing says more. */
    private fun ownActivityToFriends() {
        if (session == null && hostShare == null) friends?.setActivity(ownActivity())
    }

    /** Plays one's own console: on the network or at its address, or away from home through PSN (PsnAway). */
    private fun playConsole(c: MyConsole, away: Boolean = false) {
        // Resting on this network: Wake up & play (woken first, played once it is up)
        val seen = found.values.firstOrNull { it.id.isNotEmpty() && it.id == c.id } ?: found[c.host]
        val s = if (away) {
            PsnAway.get(this).session(c, own, onRumble = { l, r -> rumble(l, r) }, onEffect = { effect(it) }) ?: return
        } else {
            ConsoleSession.console(c, own, wake = seen?.state == "standby", onRumble = { l, r -> rumble(l, r) }, onEffect = { effect(it) })
        }
        playingConsole = c
        stopFinder()
        pads.reset()
        touchPad = PadState()
        playInput.reset()
        startOwn(s)
    }

    private fun leaveConsole() {
        stopReconnect()
        playingConsole = null
        playingComputer = null
        padPlayers.reset()
        consoleWatch?.cancel()
        consoleWatch = null
        roomAsleep = false
        roomWaking = false
        stopSharing()
        letGoKeyMouse()
        clearLights()
        consoleSession?.close()
        consoleSession = null
        if (session == null) friends?.setActivity("")
        enterGame(false)
        startFinder()
    }

    private fun wakeConsole(c: MyConsole) {
        thread(name = "ct-wake") { Native.consoleWake(c.host, c.ps5, c.key) }
        android.widget.Toast.makeText(this, "Waking ${c.name.ifBlank { "the console" }}…", android.widget.Toast.LENGTH_SHORT).show()
    }

    // The keyboard and the mouse: a controller (the desktop's converter), or the host's own computer's
    private val keyMouse by lazy { KeyMouse() }
    private var keyPad = PadState()
    private var captured = false
    private var rawMoveX = 0
    private var rawMoveY = 0
    private var rawWheel = 0
    private val keyTick = Runnable { refreshKeyPad() }

    /** The host lets this player use mouse and keyboard on its computer, and a computer's game is shown. */
    private fun rawKeyMouse(): Boolean {
        val r = session?.room?.value ?: return false
        return r.me?.keyMouse == true && r.source != 0
    }

    private fun refreshKeyPad() {
        window.decorView.removeCallbacks(keyTick)
        val (p, busy) = keyMouse.state()
        if (p != keyPad) {
            keyPad = p
            sendPad()
        }
        if (busy) window.decorView.postDelayed(keyTick, 8)
    }

    private fun sendRawKeyMouse() {
        session?.keyMouse(keyMouse.rawButtons, rawMoveX, rawMoveY, rawWheel, keyMouse.rawKeys, false, 0, 0)
    }

    /** The mouse caught for aiming (its pointer gone), or let go. */
    private fun setCapture(on: Boolean) {
        if (on == captured) return
        captured = on
        if (Build.VERSION.SDK_INT < 26) return // Android 8 and newer can catch the mouse
        if (on) window.decorView.requestPointerCapture() else window.decorView.releasePointerCapture()
    }

    private fun onCaptured(e: MotionEvent): Boolean {
        val raw = rawKeyMouse()
        when (e.actionMasked) {
            MotionEvent.ACTION_MOVE, MotionEvent.ACTION_HOVER_MOVE -> {
                if (raw) { rawMoveX += e.x.toInt(); rawMoveY += e.y.toInt(); sendRawKeyMouse() }
                else { keyMouse.move(e.x, e.y); refreshKeyPad() }
            }
            MotionEvent.ACTION_BUTTON_PRESS, MotionEvent.ACTION_BUTTON_RELEASE -> {
                val n = when (e.actionButton) {
                    MotionEvent.BUTTON_PRIMARY -> 1; MotionEvent.BUTTON_SECONDARY -> 2; MotionEvent.BUTTON_TERTIARY -> 3
                    MotionEvent.BUTTON_BACK -> 4; MotionEvent.BUTTON_FORWARD -> 5; else -> 0
                }
                if (n != 0) {
                    keyMouse.button(n, e.actionMasked == MotionEvent.ACTION_BUTTON_PRESS, raw)
                    if (raw) sendRawKeyMouse() else refreshKeyPad()
                }
            }
            MotionEvent.ACTION_SCROLL -> {
                val notches = Math.round(e.getAxisValue(MotionEvent.AXIS_VSCROLL))
                if (notches != 0) {
                    if (raw) { rawWheel += notches * 120; sendRawKeyMouse() }
                    else { keyMouse.wheel(notches); refreshKeyPad() }
                }
            }
        }
        return true
    }

    // The DualSense's light bar as the game sets it (Android 12 and newer: its lights), while playing
    private val lightSessions = mutableListOf<Any>()

    private fun effect(o: org.json.JSONObject) {
        if (DualSense.effect(o)) return // a DualSense on a cable, the console's strengths
        if (o.optString("event") != "led") return
        val a = o.optJSONArray("rgb") ?: return
        runOnUiThread { lightBar(a.optInt(0), a.optInt(1), a.optInt(2)) }
    }

    private fun lightBar(r: Int, g: Int, b: Int) {
        if (Build.VERSION.SDK_INT < 31) return
        clearLights()
        for (id in InputDevice.getDeviceIds()) {
            val d = InputDevice.getDevice(id) ?: continue
            if (!pads.isPad(d)) continue
            val lights = d.lightsManager.lights.filter { it.hasRgbControl() }
            if (lights.isEmpty()) continue
            val session = d.lightsManager.openSession()
            val request = android.hardware.lights.LightsRequest.Builder().apply {
                val state = android.hardware.lights.LightState.Builder().setColor(android.graphics.Color.rgb(r, g, b)).build()
                lights.forEach { addLight(it, state) }
            }.build()
            runCatching { session.requestLights(request) }
            lightSessions.add(session) // open while it shows: closing gives the light back
        }
    }

    private fun clearLights() {
        if (Build.VERSION.SDK_INT < 31) return
        lightSessions.forEach { runCatching { (it as android.hardware.lights.LightsManager.LightsSession).close() } }
        lightSessions.clear()
    }

    /** Leaving a game or a menu in front: nothing stays held, the mouse is given back. */
    private fun letGoKeyMouse() {
        setCapture(false)
        keyMouse.releaseAll()
        keyPad = PadState()
    }

    // Settings (over the start or the session), with a live test of the controller in hand
    private var settingsOpen by mutableStateOf(false)
    private var padTest by mutableStateOf(PadState())

    private fun closeSettings() {
        settingsOpen = false
        hiddenConsoles = own.hidden() // shown again there
        myConsoles = consoleStore.list() // deleted there
        pads.reset()
        sendPad()
        syncAway()
    }

    // Controller skins (web/looks.html), over the start, the settings or the session
    private var looks by mutableStateOf<LooksWeb?>(null)

    private fun openLooks() {
        if (looks == null) looks = LooksWeb(this, keep) { closeLooks() }
        syncAway()
    }

    private fun closeLooks() {
        looks?.destroy()
        looks = null
        pads.reset()
        sendPad()
        syncAway()
    }

    // The display on the game picture (web/hud.html), laid over everything while in a session: its
    // web view lets touches through to what is under it, unless it is being arranged
    private var hud: HudWeb? = null
    private var hudJobs: List<kotlinx.coroutines.Job> = emptyList()
    private var front = false

    private fun startHud(s: GuestSession) {
        stopHud()
        val h = HudWeb(this, onWant = { session?.wantInputs(it) }, onTouch = {}, onGone = { stopHud() })
        hud = h
        findViewById<android.widget.FrameLayout>(android.R.id.content).addView(h.view,
            android.widget.FrameLayout.LayoutParams(android.view.ViewGroup.LayoutParams.MATCH_PARENT, android.view.ViewGroup.LayoutParams.MATCH_PARENT))
        s.attach(h)
        var seen = 0
        hudJobs = listOf(
            lifecycleScope.launch { s.speaking.collect { h.talking(it) } },
            lifecycleScope.launch {
                s.chat.collect { list ->
                    list.filter { it.seq > seen && !it.own && !it.history }.forEach { h.chat(it.slot, it.name, it.text) }
                    seen = maxOf(seen, list.lastOrNull()?.seq ?: 0)
                }
            },
        )
        syncAway()
    }

    private fun stopHud() {
        hudJobs.forEach { it.cancel() }
        hudJobs = emptyList()
        session?.attach(null)
        hud?.let {
            (it.view.parent as? android.view.ViewGroup)?.removeView(it.view)
            it.view.destroy()
        }
        hud = null
    }

    /** The display steps back while something of the app's is in front of the game. */
    private fun syncAway() {
        hud?.away(front || settingsOpen || friendsOpen || looks != null || (secondOn && gameOnSecond))
    }

    /** The Controller shape chosen in Controller skins, while a controller is held; else the one held. */
    private fun shownKind(): Int {
        val held = pads.kind
        if (held == Native.CONTROLLER_NONE) return held
        return when (keep.shape) {
            "ds" -> Native.CONTROLLER_DUALSENSE
            "ds4" -> Native.CONTROLLER_DUALSHOCK4
            "xb" -> Native.CONTROLLER_XBOX
            else -> held
        }
    }

    /** Each sound's volume from the settings, into the session (at once, while it plays). */
    private fun applyVolumes() {
        hostShare?.music?.volume = keep.musicVolume / 100f
        val s = session ?: return
        s.gameVolume = keep.gameVolume / 100f
        s.voiceVolume = keep.voiceVolume / 100f
        s.musicVolume = keep.musicVolume / 100f
        s.linkPreviews = keep.linkPreviews
    }

    private fun tryRumble() {
        rumble(160, 160)
        window.decorView.postDelayed({ rumble(0, 0) }, 450)
    }
    private var friendsOpen by mutableStateOf(false)
    private var friendsNews by mutableStateOf(0)

    private fun startFriends() {
        if (friends != null) return
        friends = FriendsWeb(this, object : FriendsWeb.Events {
            override fun onJoin(invite: String, title: String) {
                friendsOpen = false
                if (session != null) leave()
                join(invite)
            }
            override fun onCount(news: Int, online: Int) { friendsNews = news }
            override fun onEvent(kind: String, name: String, text: String, title: String) {
                if (friendsOpen) return
                val line = when (kind) {
                    "request" -> "$name would like to be your friend"
                    "hosting" -> "$name is hosting" + if (title.isNotBlank()) ": $title" else ""
                    else -> "$name: $text"
                }
                android.widget.Toast.makeText(this@MainActivity, line, android.widget.Toast.LENGTH_LONG).show()
            }
            override fun onClose() { friendsOpen = false }
            override fun onGone() {
                friendsOpen = false
                friends?.detached()
                friends = null
                window.decorView.postDelayed({ startFriends() }, 1000)
            }
            override fun onReady() {
                friends?.setProfile(name, avatar)
                friends?.setPlaying(if (session != null) "" else null)
                hostShare?.friendsCard()?.let { friends?.setHosting(it) }
                ownActivityToFriends()
                showFriendLink()
            }
        })
    }

    private var friendLink = ""

    private fun showFriendLink() {
        val l = friendLink.takeIf { it.isNotEmpty() } ?: return
        friendLink = ""
        friendsOpen = true
        friends?.showLink(l)
    }

    private fun openFriends() {
        startFriends()
        friendsOpen = true
        friends?.show()
    }
    private var avatar by mutableStateOf<ByteArray?>(null)
    private var recent by mutableStateOf<List<Recent>>(emptyList())
    private var picture by mutableStateOf(0)

    /** Our picture, from the gallery (no permission needed: the system's photo picker). */
    private val pickAvatar = registerForActivityResult(ActivityResultContracts.PickVisualMedia()) { uri ->
        if (uri != null) keep.setAvatar(uri)?.let { avatar = it; friends?.setProfile(name, it) }
    }

    /** The voice chat asks for the microphone the first time it is switched on. */
    private val askMic = registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
        if (granted) {
            if (consoleMicAsked) consoleSession?.let { it.askMic = null; it.setMic(true) }
            else if (hostTalkAsked) hostShare?.talk(true) else session?.talk(true)
        }
        hostTalkAsked = false
        consoleMicAsked = false
    }

    /** The webcam asks for the camera the first time it is switched on. */
    private val askCamera = registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
        if (granted) { if (hostCamAsked) hostCamera(true) else camera(true) }
        hostCamAsked = false
    }
    /** The host's webcam waits for the camera's permission. */
    private var hostCamAsked = false
    private var hostWebcam: Webcam? = null

    /** The host's own webcam while sharing: the camera's permission first, as for a guest. */
    private fun hostCamera(on: Boolean) {
        val h = hostShare ?: return
        if (on && ContextCompat.checkSelfPermission(this, android.Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            hostCamAsked = true
            askCamera.launch(android.Manifest.permission.CAMERA)
            return
        }
        h.setCamera(on)
        if (on) {
            hostWebcam = hostWebcam ?: Webcam(this) { jpeg -> hostShare?.sendCam(jpeg) }
            hostWebcam?.start()
        } else {
            hostWebcam?.stop()
        }
    }
    private var webcam: Webcam? = null
    val hasCamera: Boolean by lazy { packageManager.hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY) }

    private fun camera(on: Boolean) {
        val s = session ?: return
        if (on && ContextCompat.checkSelfPermission(this, android.Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            askCamera.launch(android.Manifest.permission.CAMERA)
            return
        }
        s.setCamera(on)
        if (on) {
            webcam = webcam ?: Webcam(this) { jpeg -> session?.let { it.sendCam(jpeg); it.ownCam(jpeg) } }
            webcam?.start()
        } else {
            webcam?.stop()
        }
    }

    private fun talk(on: Boolean) {
        val s = session ?: return
        if (on && ContextCompat.checkSelfPermission(this, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED)
            askMic.launch(android.Manifest.permission.RECORD_AUDIO)
        else
            s.talk(on)
    }

    // A second built-in screen (a dual-screen handheld such as the AYN Thor): the game on one, its
    // companion (players, chat, numbers) on the other
    private val displays by lazy { getSystemService(DisplayManager::class.java) }
    private var second: SecondScreen? = null
    private var secondOn by mutableStateOf(false)
    private var gameOnSecond by mutableStateOf(false)
    private val displayListener = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(id: Int) = updateSecondScreen()
        override fun onDisplayRemoved(id: Int) = updateSecondScreen()
        override fun onDisplayChanged(id: Int) {}
    }

    private val tv: Boolean by lazy {
        val ui = getSystemService(UI_MODE_SERVICE) as UiModeManager
        ui.currentModeType == Configuration.UI_MODE_TYPE_TELEVISION ||
            packageManager.hasSystemFeature(PackageManager.FEATURE_LEANBACK) ||
            packageManager.hasSystemFeature("amazon.hardware.fire_tv")
    }

    /** Random and the same for this installation: the host gives us our place back after a drop. */
    private val playerId: Long by lazy {
        prefs.getLong("player_id", 0L).takeIf { it != 0L } ?: Random.nextLong().let { if (it == 0L) 1L else it }.also {
            prefs.edit().putLong("player_id", it).apply()
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        // The log (Settings › Logs), streamer mode and the microphone's cleaning, read from the start
        AppLog.start(this); Options.start(this)
        DualSense.attach(this); Hdr.attach(this); PlaySettings.attach(this)
        startSessionSettings() // the desktop's session settings (the end of this file)
        name = prefs.getString("name", null) ?: defaultName()
        avatar = keep.avatar()
        recent = keep.recent()
        picture = keep.picture
        readLink(intent)
        displays.registerDisplayListener(displayListener, null)
        if (Build.VERSION.SDK_INT >= 26) window.decorView.setOnCapturedPointerListener { _, e -> onCaptured(e) }
        // The intro film by itself once, at the first start (not when a link opened the app, nor in the tests)
        if (keep.introState == "pending" && intent?.data == null && intent?.extras == null) introOpen = true
        // Stop sharing from the notification (or the app swiped away)
        HostingService.onStop = { runOnUiThread { stopSharing() } }
        setContent {
            CtTheme {
              androidx.compose.foundation.layout.Box(androidx.compose.ui.Modifier.fillMaxSize()) {
                val s = session
                val cs = consoleSession
                if (cs != null) {
                    // A console woken in the room that stayed is a session of its own: its picture anew
                    androidx.compose.runtime.key(cs) {
                        net.gamernova.controltogether.ui.ConsolePlayScreen(
                            session = cs, tv = tv, padInUse = padInUse,
                            onTouchPad = { touchPad = it; sendPad() }, onLeave = { askLeaveConsole() },
                            host = hostShare, onShare = { shareAsk = 1 }, onStopSharing = { stopSharing() },
                            onHostTalk = { hostTalk(it) },
                            onHostCamera = if (hasCamera) { on -> hostCamera(on) } else null,
                            onMic = { consoleMic(it) },
                            wakes = playingComputer?.let { own.gcWake(it.id).isNotEmpty() } ?: false,
                            several = { padPlayers.count > 1 },
                            asleepRoom = roomAsleep, waking = roomWaking, onWakeRoom = { wakeRoomConsole() },
                            onFront = { menuFront = it },
                        )
                    }
                } else if (s == null && hostShare?.device == true) {
                    // Sharing this device: the panel is the app's page while it runs
                    val h = hostShare!!
                    androidx.compose.foundation.layout.Box(
                        androidx.compose.ui.Modifier.fillMaxSize()
                            .background(androidx.compose.ui.graphics.Brush.verticalGradient(listOf(net.gamernova.controltogether.ui.Ct.ground, net.gamernova.controltogether.ui.Ct.field)))
                            .statusBarsPadding().navigationBarsPadding(),
                        contentAlignment = androidx.compose.ui.Alignment.Center,
                    ) {
                        net.gamernova.controltogether.ui.HostPanel(h, onStop = { stopSharing() }, onClose = { moveTaskToBack(true) },
                            onTalk = { hostTalk(it) }, closeLabel = "Back to your game",
                            onCamera = if (hasCamera) { on -> hostCamera(on) } else null)
                        // Friends' webcams, beside the panel
                        net.gamernova.controltogether.ui.HostCams(h,
                            androidx.compose.ui.Modifier.align(androidx.compose.ui.Alignment.TopEnd).padding(top = 12.dp, end = 12.dp))
                    }
                } else if (s != null && secondOn && gameOnSecond) {
                    CompanionScreen(s, onSwap = { swapScreens() }, onLeave = { askLeave() })
                } else if (s == null) {
                    HomeScreen(
                        name = name,
                        onName = { name = it; prefs.edit().putString("name", it).apply(); friends?.setProfile(it, avatar) },
                        link = link,
                        onJoin = { join(it) },
                        tv = tv,
                        avatar = avatar,
                        onPickAvatar = {
                            pickAvatar.launch(androidx.activity.result.PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly))
                        },
                        onClearAvatar = { keep.clearAvatar(); avatar = null },
                        recent = recent,
                        friendsNews = friendsNews,
                        onFriends = { openFriends() },
                        onSettings = { settingsOpen = true },
                        onIntro = { introOpen = true },
                        onForgetRecent = { recent = keep.forget(it) },
                        consoles = {
                            net.gamernova.controltogether.ui.ConsolesCard(
                                mine = myConsoles, found = found,
                                onPlay = { playConsole(it) }, onWake = { wakeConsole(it) }, onPlayAway = { playConsole(it, away = true) },
                                onRegister = { registering = it },
                                onForget = { myConsoles = consoleStore.forget(it) },
                                onAddress = { startFinder(it) },
                                hidden = hiddenConsoles, onHide = { hiddenConsoles = own.hide(it) },
                                onPin = { pinFor = it },
                            )
                            net.gamernova.controltogether.ui.GameComputersCard(
                                mine = myComputers, found = foundComputers,
                                onPlay = { playComputer(it) }, onPair = { pairing = it },
                                onForget = { myComputers = gcStore.forget(it) },
                                wakes = { own.gcWake(it.id).isNotEmpty() },
                                onUpdate = { updateComputer(it) },
                                onShares = { sharesFor = it },
                            )
                            net.gamernova.controltogether.ui.ThisDeviceCard(onShare = { shareAsk = 2 })
                        },
                    )
                } else {
                    PlayScreen(
                        session = s,
                        tv = tv,
                        padInUse = padInUse,
                        onTouchPad = { touchPad = it; sendPad() },
                        onLeave = { askLeave() },
                        onAgain = { leave(); join(lastInvite) },
                        onTalk = { talk(it) },
                        onFriends = { openFriends() },
                        onSettings = { settingsOpen = true; syncAway() },
                        onCamera = if (hasCamera) { on -> camera(on) } else null,
                        onDisplay = { hud?.options() },
                        onFront = { front = it; menuFront = it; syncAway() },
                        chatNotes = false,
                    )
                }
                if (settingsOpen) {
                    net.gamernova.controltogether.ui.SettingsScreen(
                        keep = keep,
                        inGame = s != null,
                        pad = padTest,
                        padName = pads.name,
                        padKind = pads.kind,
                        picture = picture,
                        onPicture = { picture = it; keep.picture = it },
                        onVolumes = { applyVolumes() },
                        onTryRumble = { tryRumble() },
                        onLooks = { openLooks() },
                        sharingDevice = hostShare?.device == true,
                        onClose = { closeSettings() },
                    )
                }
                if (shareAsk != 0) {
                    val device = shareAsk == 2
                    val cs2 = consoleSession
                    val kind = if (device || cs2 == null) "" else if (cs2.label == "Game computer") "pc" else if (cs2.label == "PS5") "ps5" else "ps4"
                    androidx.compose.foundation.layout.Box(
                        androidx.compose.ui.Modifier.fillMaxSize().background(androidx.compose.ui.graphics.Color.Black.copy(alpha = 0.55f))
                            .statusBarsPadding().navigationBarsPadding(),
                        contentAlignment = androidx.compose.ui.Alignment.Center,
                    ) {
                        // What one's console says it plays (seen on the network before playing)
                    val seen = if (device) null else playingConsole?.let { pc -> found.values.firstOrNull { it.id.isNotEmpty() && it.id == pc.id } ?: found[pc.host] }
                    net.gamernova.controltogether.ui.ShareSetup(keep, name.ifBlank { defaultName() }, kind, device,
                            onStart = { setup -> shareAsk = 0; if (setup.device) shareDevice(setup) else startSharing(setup) },
                            onClose = { shareAsk = 0 },
                            playing = seen?.running.orEmpty(), titleId = seen?.titleId.orEmpty())
                    }
                }
                SessionSettingsOverlays()
                looks?.let { l -> net.gamernova.controltogether.ui.LooksScreen(l, onClose = { closeLooks() }) }
                if (introOpen) net.gamernova.controltogether.ui.IntroScreen(onDone = { introDone(it) })
                pairing?.let { p ->
                    net.gamernova.controltogether.ui.PairScreen(p, gcStore.appId, "ControlTogether on ${defaultName()}",
                        onDone = { g -> myComputers = gcStore.keep(g); pairing = null },
                        onClose = { pairing = null })
                }
                registering?.let { r ->
                    net.gamernova.controltogether.ui.RegisterScreen(r, consoleStore,
                        onDone = { c -> myConsoles = consoleStore.keep(c); registering = null },
                        onClose = { registering = null })
                }
                sharesFor?.let { g ->
                    net.gamernova.controltogether.ui.GcShareScreen(g, gcStore.appId, own, onClose = { sharesFor = null })
                }
                ownInfo?.let { (kicker, title, text) ->
                    net.gamernova.controltogether.ui.OwnInfo(kicker, title, text, onClose = { ownInfo = null })
                }
                pinFor?.let { c ->
                    val id = c.id.ifEmpty { c.host }
                    net.gamernova.controltogether.ui.ConsolePinScreen(c.name.ifBlank { if (c.ps5) "PS5" else "PS4" }, own.consolePin(id),
                        onSave = { own.setConsolePin(id, it); pinFor = null }, onClose = { pinFor = null })
                }
                androidx.compose.runtime.LaunchedEffect(friendsOpen, settingsOpen, looks, secondOn, gameOnSecond) { syncAway() }
                val f = friends
                if (friendsOpen && f != null)
                    net.gamernova.controltogether.ui.FriendsScreen(f, inGame = session != null, onClose = { friendsOpen = false })
                // ---- Going live (LiveStream, ui/LiveUi.kt): the stream follows what plays, a viewer action is held on
                // top of the controller (sendPad), its settings page and "Viewers see: …" come over everything, and
                // the display on the game picture steps back while those settings are open
                net.gamernova.controltogether.ui.LiveHost(
                    session = session, console = consoleSession, host = hostShare, name = name.ifBlank { defaultName() },
                    game = { playingConsole?.let { pc -> found.values.firstOrNull { it.id.isNotEmpty() && it.id == pc.id } ?: found[pc.host] }?.running.orEmpty() },
                    relay = keep.relayMode != 0,
                    sendPad = { sendPad() },
                )
                val liveSettings = LiveStream.settingsPage
                androidx.compose.runtime.LaunchedEffect(liveSettings) { if (liveSettings != null) hud?.away(true) else syncAway() }
                // ---- end of Going live
                // ---- The stream scenes' looks (LooksNotice.kt, LiveLooks.kt): this week's look's notice over the
                // start screen only, never during a session, over another question, the intro or another page
                LooksNoticeLayer(
                    allowed = session == null && consoleSession == null && hostShare == null && !settingsOpen && looks == null
                        && !introOpen && !friendsOpen && pairing == null && registering == null && shareAsk == 0
                        && LiveStream.settingsPage == null && !LiveLooks.pageOpen(),
                    inSession = { session != null || consoleSession != null || hostShare != null },
                    held = { listOf(pads.kind).filter { it != Native.CONTROLLER_NONE } },
                    onSeeIt = {
                        LiveLooks.openScenes?.invoke() ?: run {
                            LiveStream.openSettings(this@MainActivity)
                            LiveStream.settingsPage?.js("location.hash='#looks'")
                        }
                    },
                    onSkins = {
                        LiveStream.closeSettings()
                        openLooks()
                        looks?.showAtReady = "Bought on Ko-fi"
                    },
                )
                // ---- end of the stream scenes' looks
              }
            }
        }
        // Friends start with the app, so that their news and messages come while it is open
        window.decorView.post {
            startFriends()
            if (intent?.getBooleanExtra("friends", false) == true) openFriends() // the tests' way in
        }
        if (intent?.getBooleanExtra("settings", false) == true) settingsOpen = true // the tests' way in
        if (intent?.getBooleanExtra("looks", false) == true) {
            openLooks()
            looks?.showAtReady = intent?.getStringExtra("looks_at")
        }
        // Once a day: whether a newer version is out (Settings › Updates installs it)
        Updater.get(this).checkDaily { v ->
            android.widget.Toast.makeText(this, "ControlTogether $v is out: Settings › Updates", android.widget.Toast.LENGTH_LONG).show()
        }
        // Opened with an invite link: straight into the session, as when the app was running already
        if (link.isNotEmpty()) join(link)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        readLink(intent)
        if (session == null && link.isNotEmpty())
            join(link)
    }

    /** The desktop's command line and automation as intents and the icon's shortcuts (Automation.kt). */
    private val automationHooks by lazy {
        Automation.Hooks(
            host = { hostShare },
            join = { invite -> if (session != null) leave(); join(invite) },
            shareDevice = { if (hostShare == null && consoleSession == null) shareAsk = 2 },
            playConsole = { c -> if (session == null && consoleSession == null) playConsole(c) },
            playComputer = { g -> if (session == null && consoleSession == null) playComputer(g) },
            problem = { why -> android.widget.Toast.makeText(this, why, android.widget.Toast.LENGTH_LONG).show() },
        )
    }

    /** An invite link opened with the app (controltogether://…, or the page's link). */
    private fun readLink(intent: Intent?) {
        if (Automation.read(this, intent, automationHooks)) return // join, share this device, play one's own
        if (intent?.getBooleanExtra("friends_check", false) == true) FriendsNotify.testCheck(this) // the tests' way in
        intent?.getStringExtra("live_test")?.let { LiveStream.test(it, intent.getIntExtra("live_seconds", 12)) } // the tests' way in
        // A friends' notification (FriendsNotify): Friends open at its chat, once
        intent?.getStringExtra(FriendsNotify.EXTRA_CHAT)?.let { chat ->
            intent.removeExtra(FriendsNotify.EXTRA_CHAT)
            window.decorView.post { startFriends(); friendsOpen = true; friends?.show(chat) }
            return
        }
        val data = intent?.dataString ?: intent?.getStringExtra(Intent.EXTRA_TEXT) ?: return
        if (RoomLinks.nameIn(data).isNotEmpty()) // a supporter's room link: join() looks up where it leads
            link = data.trim()
        else if (Native.readInvite(data) != null)
            link = Rooms.shown(data)
        else if (data.contains("#f=")) { // a friend link: Friends open at it
            friendLink = data
            if (friends?.ready == true) showFriendLink()
        }
    }

    private fun defaultName(): String = Build.MODEL?.takeIf { it.isNotBlank() && it.length <= 24 } ?: "Player"

    /**
     * `remembered`: what Join again keeps (a room link, which leads to whatever its owner hosts then). Recent sessions
     * keep the invite itself, as the desktop's, so that Open now can look for its host.
     */
    private fun join(invite: String, remembered: String = invite) {
        if (invite.isBlank())
            return
        // A supporter's room link: where it leads right now, joined as that invite (as the desktop's Join)
        val roomLink = RoomLinks.nameIn(invite)
        if (roomLink.isNotEmpty() && Native.readInvite(invite) == null) {
            lifecycleScope.launch {
                kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { runCatching { RoomLinks.resolve(roomLink) } }
                    .onSuccess { join(it, remembered = invite.trim()) }
                    .onFailure { android.widget.Toast.makeText(this@MainActivity, it.message ?: "The room link could not be looked up.", android.widget.Toast.LENGTH_LONG).show() }
            }
            return
        }
        session?.close()
        lastInvite = remembered
        link = ""
        pads.reset()
        touchPad = PadState()
        sentKind = -1
        playInput.reset()
        val s = GuestSession(invite, name.ifBlank { defaultName() }, playerId, shownKind(), onRumble = { l, r -> rumble(l, r) },
            avatar = avatar, pictureChoice = picture, meet = keep.meet, stun = keep.stun, look = keep.ownLook(),
            ownMusic = OwnMusic(this, hosting = false), controllerOnly = Options(this).controllerOnly)
        s.onEffect = { effect(it) } // the host's console's light bar, triggers and strengths
        // In: the session goes into Recent sessions with its host's name
        lifecycleScope.launch {
            val joined = s.room.first { it != null && it.hostName.isNotBlank() }
            recent = keep.remember(invite.trim(), joined!!.hostName)
        }
        stopFinder()
        session = s
        applyVolumes()
        startHud(s)
        s.begin()
        enterGame(true)
        friends?.setPlaying("")
        updateSecondScreen()
        watchGuest(s)
    }

    private fun leave() {
        stopReconnect()
        letGoKeyMouse()
        webcam?.stop()
        stopHud()
        session?.close()
        session = null
        friends?.setPlaying(null)
        enterGame(false)
        updateSecondScreen()
    }

    override fun onResume() {
        super.onResume()
        myConsoles = consoleStore.list()
        myComputers = gcStore.list()
        hiddenConsoles = own.hidden()
        if (session == null && consoleSession == null && finder == null) startFinder()
    }

    override fun onPause() {
        letGoKeyMouse()
        stopFinder()
        super.onPause()
    }

    override fun onDestroy() {
        runCatching { unregisterReceiver(screenOff) }
        HostingService.onStop = null
        DualSense.end()
        stopSharing()
        consoleSession?.close()
        session?.close()
        displays.unregisterDisplayListener(displayListener)
        second?.dismiss()
        super.onDestroy()
    }

    /** The other built-in screen, while in a session: shows the game or its companion. */
    private fun otherDisplay(): Display? {
        val mine = if (Build.VERSION.SDK_INT >= 30) display?.displayId else @Suppress("DEPRECATION") windowManager.defaultDisplay.displayId
        return displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION).firstOrNull { it.displayId != mine }
    }

    private fun updateSecondScreen() {
        val s = session
        val other = if (s != null) otherDisplay() else null
        if (other == null) {
            second?.dismiss()
            second = null
            secondOn = false
            gameOnSecond = false
            return
        }
        if (second?.display?.displayId == other.displayId)
            return
        second?.dismiss()
        // By default the game on the larger screen and the chat on the smaller one: on the AYN Thor the
        // game on top (1920 x 1080) and the chat below (1240 x 1080), whichever screen the app was
        // started on. Equal screens: the game on the main one. Swap screens changes it for the session.
        fun area(d: Display): Long {
            val m = android.util.DisplayMetrics()
            @Suppress("DEPRECATION") d.getRealMetrics(m)
            return m.widthPixels.toLong() * m.heightPixels
        }
        val mine = if (Build.VERSION.SDK_INT >= 30) display else @Suppress("DEPRECATION") windowManager.defaultDisplay
        val hereArea = mine?.let { area(it) } ?: 0L
        val thereArea = area(other)
        gameOnSecond = thereArea > hereArea || (thereArea == hereArea && other.displayId == Display.DEFAULT_DISPLAY)
        val screen = SecondScreen(this, other) {
            val now = session
            if (now != null && gameOnSecond)
                PlayScreen(
                    session = now, tv = false, padInUse = padInUse,
                    onTouchPad = { touchPad = it; sendPad() }, onLeave = { askLeave() }, onAgain = { leave(); join(lastInvite) },
                    onTalk = { talk(it) },
                )
            else if (now != null)
                CompanionScreen(now, onSwap = { swapScreens() }, onLeave = { askLeave() })
        }
        screen.setOnDismissListener { if (second === screen) { second = null; secondOn = false } }
        runCatching { screen.show() }.onSuccess {
            second = screen
            secondOn = true
        }
    }

    private fun swapScreens() {
        gameOnSecond = !gameOnSecond
    }

    /**
     * In a session: the whole screen, landscape on a phone, the screen kept on; a DualSense on a
     * cable taken over for its haptics and adaptive triggers (DualSense.kt), its buttons to the game.
     */
    private fun enterGame(on: Boolean) {
        if (on) DualSense.begin { notePadUse(); padTest = pads.state; sendPad() } else DualSense.end()
        val controller = WindowCompat.getInsetsController(window, window.decorView)
        if (on) {
            controller.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            controller.hide(WindowInsetsCompat.Type.systemBars())
            window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
            if (!tv)
                requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
        } else {
            controller.show(WindowInsetsCompat.Type.systemBars())
            window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
            requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED
        }
    }

    private fun sendPad() {
        val cs = consoleSession
        val s = session
        if (cs == null && s == null) return
        val kind = shownKind()
        if (kind != sentKind) {
            sentKind = kind
            if (cs != null) cs.setController(kind) else s?.setController(kind)
        }
        // A game computer with several controllers in hand: each its own player, player 1 with the touch
        // controls and the keyboard (a DualSense on the app's cable plays as player 1 alone). The stream menu's
        // buttons count from player 1; the menu open, or another window in front, nobody presses
        if (cs != null && cs.computer && padPlayers.count > 1 && !DualSense.onCable) {
            val players = padPlayers.states()
            playInput.process((players.firstOrNull()?.first ?: PadState()) or touchPad or keyPad, SystemClock.uptimeMillis(), inFront, toGame = false)
            val quiet = menuFront || (!inFront && !PlaySettings.background)
            cs.setPads(players.mapIndexed { i, (p, k) -> (if (quiet) PadState() else if (i == 0) p or touchPad or keyPad or LiveStream.viewer else p) to k })
            return
        }
        // The stream menu's buttons, the D-pad as a finger on the touchpad, nothing while another window is in front
        val pad = playInput.process(pads.state or touchPad or keyPad, SystemClock.uptimeMillis(), inFront, toGame = !menuFront)
        if (!menuFront) LiveStream.viewerOnto(pad) // a viewer action of the live stream, held on top
        if (cs != null) cs.setPadFull(pad) else s?.setPadFull(pad)
        if (playInput.busy && !padTickPosted) {
            padTickPosted = true
            window.decorView.postDelayed(padTick, 10)
        }
    }

    private fun notePadUse() {
        padUsedAt = SystemClock.uptimeMillis()
        if (!padInUse)
            padInUse = true
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        // Teach a controller its buttons: the dialog has the controller first (ui/TeachPad.kt)
        if (PadCapture.offer(event)) return true
        // Settings open: the controller's test sees every button, and the buttons still find their way around the page
        if (settingsOpen || looks != null) {
            if (pads.isPad(event.device) && pads.onKey(event)) {
                padTest = pads.state
                looks?.pad(pads.state, pads.kind)
                // The d-pad and A move around the page and press; the other buttons (B too) are only tested
                val moves = event.keyCode == KeyEvent.KEYCODE_DPAD_UP || event.keyCode == KeyEvent.KEYCODE_DPAD_DOWN ||
                    event.keyCode == KeyEvent.KEYCODE_DPAD_LEFT || event.keyCode == KeyEvent.KEYCODE_DPAD_RIGHT ||
                    event.keyCode == KeyEvent.KEYCODE_DPAD_CENTER || event.keyCode == KeyEvent.KEYCODE_BUTTON_A
                if (!moves) return true
            }
            return super.dispatchKeyEvent(event)
        }
        // A keyboard in a game: the converter's controller, or keys for the host's computer
        if ((session != null || consoleSession != null) && !friendsOpen && HidKeys.isKeyboard(event.device)) {
            val raw = rawKeyMouse()
            if (keyMouse.key(event, raw)) {
                if (raw) sendRawKeyMouse() else refreshKeyPad()
                setCapture(keyMouse.aiming)
                return true
            }
        }
        val s = session
        if ((s != null || consoleSession != null) && pads.isPad(event.device)) {
            // A controller's B on the menu screens goes back as usual; in the game every button is the game's
            val gameKey = event.keyCode != KeyEvent.KEYCODE_BACK
            if (gameKey && consoleSession?.computer == true) padPlayers.onKey(event) // each its own player there
            if (gameKey && pads.onKey(event)) {
                notePadUse()
                sendPad()
                // The stream menu open: the controller moves around it (A presses, B goes back), the game gets nothing
                if (menuFront) return super.dispatchKeyEvent(event)
                return true
            }
        }
        return super.dispatchKeyEvent(event)
    }

    override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean {
        if (PadCapture.offer(event)) return true
        if (settingsOpen || looks != null) {
            if (pads.onMotion(event)) {
                padTest = pads.state
                looks?.pad(pads.state, pads.kind)
            }
            return super.dispatchGenericMotionEvent(event) // a hat d-pad still moves around the page
        }
        if (consoleSession?.computer == true) padPlayers.onMotion(event) // each its own player there
        if ((session != null || consoleSession != null) && pads.onMotion(event)) {
            notePadUse()
            sendPad()
            if (menuFront) return super.dispatchGenericMotionEvent(event) // a hat D-pad moves around the menu
            return true
        }
        return super.dispatchGenericMotionEvent(event)
    }

    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        // A mouse's click on the game catches the mouse for aiming, as in a game on a computer
        if (event.isFromSource(InputDevice.SOURCE_MOUSE) && event.actionMasked == MotionEvent.ACTION_DOWN &&
            (consoleSession != null || session?.room?.value?.me?.keyMouse == true) && !friendsOpen && !settingsOpen && !captured) {
            setCapture(true)
            return true
        }
        // Touching the screen again brings the touch controls back after a while without a controller
        if (padInUse && event.actionMasked == MotionEvent.ACTION_DOWN && SystemClock.uptimeMillis() - padUsedAt > 4000)
            padInUse = false
        return super.dispatchTouchEvent(event)
    }

    /** The console's rumble on the controller in hand (Android 12 and newer can address it). */
    private fun rumble(left: Int, right: Int) {
        if (DualSense.rumble(left, right)) return
        val strength = net.gamernova.controltogether.ui.rumbleAt(keep.rumbleLevel, maxOf(left, right))
        val ids = InputDevice.getDeviceIds()
        for (id in ids) {
            val device = InputDevice.getDevice(id) ?: continue
            if (!pads.isPad(device))
                continue
            @Suppress("DEPRECATION")
            val vibrator = if (Build.VERSION.SDK_INT >= 31) device.vibratorManager.defaultVibrator else device.vibrator
            if (!vibrator.hasVibrator())
                continue
            if (strength == 0)
                vibrator.cancel()
            else if (Build.VERSION.SDK_INT >= 26)
                vibrator.vibrate(VibrationEffect.createOneShot(5000, strength.coerceIn(1, 255)))
            else
                @Suppress("DEPRECATION") vibrator.vibrate(5000)
        }
    }

    // ---- The desktop's session settings (PlaySettings.kt, ui/SettingsSession.kt, ui/SessionDialogs.kt): the
    // controller on its way, the stream menu's buttons, Closing the stream, Reconnect by itself, When
    // this device sleeps, On this device

    private val playInput by lazy { PlayInput() }
    /** The app's window has the focus (Controllers › Also when another window is in front). */
    private var inFront = true
    /** The stream menu (or a panel) is open over the game: the controller moves around it. */
    private var menuFront = false
    private var padTickPosted = false
    /** Touchpad from the D-pad: the finger moves by itself every 10 ms while it swipes. */
    private val padTick = Runnable {
        padTickPosted = false
        if (playInput.busy) sendPad()
    }
    /** Closing the stream: the question while it is asked. */
    private var stopAsk by mutableStateOf<net.gamernova.controltogether.ui.StopAsk?>(null)
    /** Reconnect by itself: what it waits for (null: nothing), and whether as a guest. */
    private var reconnectNote by mutableStateOf<String?>(null)
    private var reconnectGuest = false
    private var reconnectJob: kotlinx.coroutines.Job? = null

    private fun startSessionSettings() {
        // When this device sleeps: the screen goes off while one's own console plays
        ContextCompat.registerReceiver(this, screenOff, android.content.IntentFilter(Intent.ACTION_SCREEN_OFF), ContextCompat.RECEIVER_NOT_EXPORTED)
        lifecycleScope.launch {
            // On this device, switched while one's console plays (the share sheet's I play on the TV)
            PlaySettings.version.collect { consoleSession?.pictureChanged() }
        }
        lifecycleScope.launch {
            // A taught Mic button: as a guest, the voice chat's mute while talking; with one's own console or
            // game computer, the microphone it hears (the stream menu's microphone button)
            var seen = StreamMenu.mic.value
            StreamMenu.mic.collect { v ->
                if (v == seen) return@collect
                seen = v
                session?.let { g -> if (g.talking.value) g.mute(!g.muted.value) }
                consoleSession?.let { c -> consoleMic(!c.mic.value) }
            }
        }
    }

    @androidx.compose.runtime.Composable
    private fun SessionSettingsOverlays() {
        reconnectNote?.let { note ->
            net.gamernova.controltogether.ui.ReconnectNote(note, if (reconnectGuest) "Leave" else "Cancel") {
                if (reconnectGuest) leave() else leaveConsole()
            }
        }
        stopAsk?.let { a ->
            net.gamernova.controltogether.ui.StopDialog(a,
                onRest = {
                    stopAsk = null
                    if (a.guest) {
                        session?.restOnLeave()
                        leave()
                    } else consoleSession?.let { restThenLeave(it) }
                },
                onLeave = {
                    stopAsk = null
                    if (a.guest) leave() else leaveConsole()
                },
                onKeepPlaying = { stopAsk = null },
            )
        }
        net.gamernova.controltogether.ui.TeachPadOverlay()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (inFront == hasFocus) return
        inFront = hasFocus
        if (session == null && consoleSession == null) return
        // Android gives a controller's buttons only to the window in front: let go of what it held (a cable DualSense goes on)
        if (!hasFocus) {
            pads.reset()
            touchPad = PadState()
        }
        sendPad()
    }

    /** Leaving a friend's session: Closing the stream asks first, where the host lets us put its console to rest. */
    private fun askLeave() {
        val s = session ?: return leave()
        val r = s.room.value ?: return leave()
        // As the desktop: a guest is asked (Ask me or Rest mode), never sent to rest without it
        if (reconnectNote != null || s.phase.value !is Phase.Playing || r.me?.maySleep != true || PlaySettings.closing == PlaySettings.CLOSE_LEAVE_ON)
            return leave()
        stopAsk = net.gamernova.controltogether.ui.StopAsk(guest = true, alone = r.players.count { !it.host } <= 1, hostName = r.hostName, consoleName = "")
    }

    /** Leaving one's own console: Closing the stream (Ask me, Rest mode, Leave it on); a game computer just ends. */
    private fun askLeaveConsole() {
        val cs = consoleSession ?: return leaveConsole()
        if (reconnectNote != null || !cs.console || roomAsleep || cs.state.value !is ConsoleSession.State.Playing) return leaveConsole()
        when (PlaySettings.closing) {
            PlaySettings.CLOSE_ASK -> stopAsk = net.gamernova.controltogether.ui.StopAsk(guest = false, alone = true, hostName = "",
                consoleName = playingConsole?.name?.takeIf { it.isNotBlank() } ?: if (cs.label == "PS5") "your PS5" else "your PS4")
            PlaySettings.CLOSE_REST -> restThenLeave(cs)
            else -> leaveConsole()
        }
    }

    /** Rest mode, then the session ends: once the console said so, or after three seconds. */
    private fun restThenLeave(cs: ConsoleSession) {
        cs.sleep()
        lifecycleScope.launch {
            kotlinx.coroutines.withTimeoutOrNull(3000) { cs.state.first { it is ConsoleSession.State.Ended } }
            if (consoleSession === cs) leaveConsole()
        }
    }

    /** When this device sleeps: Rest mode puts one's own console to rest and ends the session (not while friends play on it). */
    private val screenOff = object : android.content.BroadcastReceiver() {
        override fun onReceive(context: android.content.Context, intent: Intent) {
            if (PlaySettings.whenLocked != PlaySettings.CLOSE_REST) return
            val cs = consoleSession ?: return
            if (!cs.console || hostShare != null || cs.state.value !is ConsoleSession.State.Playing) return
            AppLog.i("The screen went off: the console to rest (When this device sleeps)")
            restThenLeave(cs)
        }
    }

    private fun stopReconnect() {
        reconnectJob?.cancel()
        reconnectJob = null
        reconnectNote = null
    }

    /** As a guest: the connection lost (or the host getting its console back), and Reconnect by itself joins again. */
    private fun watchGuest(s: GuestSession) {
        lifecycleScope.launch {
            val end = s.phase.first { it is Phase.Ended || it is Phase.Failed }
            if (end !is Phase.Ended || session !== s || !PlaySettings.reconnect || reconnectJob?.isActive == true) return@launch
            if (end.reason != Native.END_LOST && end.reason != Native.END_HOST_RECONNECTING) return@launch
            rejoin(end.reason == Native.END_HOST_RECONNECTING)
        }
    }

    /** As the desktop: every two seconds for a minute and a half (first a moment's wait while the host gets its console back). */
    private fun rejoin(hostReconnecting: Boolean) {
        val invite = lastInvite
        reconnectGuest = true
        reconnectNote = if (hostReconnecting) "The host lost its console — waiting for it to come back…" else "Connection to the host lost — reconnecting…"
        AppLog.i("Joining again by itself" + if (hostReconnecting) " (the host gets its console back)" else "")
        reconnectJob = lifecycleScope.launch {
            val until = SystemClock.uptimeMillis() + 90_000
            if (hostReconnecting) kotlinx.coroutines.delay(1500)
            while (SystemClock.uptimeMillis() < until) {
                join(invite)
                val s = session ?: break
                val p = s.phase.first { it !is Phase.Connecting }
                if (p is Phase.Playing || p is Phase.Waiting) {
                    reconnectNote = null
                    return@launch
                }
                if (p is Phase.Ended && (p.reason == Native.END_HOST_ENDED || p.reason == Native.END_REMOVED)) break
                kotlinx.coroutines.delay(2000)
            }
            reconnectNote = null // given up: the last try's screen says why
        }
    }

    /** One's own console: Reconnect by itself after a loss (on the network, not through PSN, not while shared). */
    private fun watchOwn(s: ConsoleSession) {
        lifecycleScope.launch {
            val end = s.state.first { it is ConsoleSession.State.Ended } as ConsoleSession.State.Ended
            val c = playingConsole
            if (consoleSession !== s || !end.lost || !PlaySettings.reconnect || reconnectJob?.isActive == true) return@launch
            // As the desktop: a session through PSN is set up anew, not got back; a shared one has its room's own waiting
            if (c == null || !s.console || s.away || hostShare != null) return@launch
            reconnectConsole(c)
        }
    }

    /** As the desktop: tries after 1.5, 2.5, 4, 6, then every 8 seconds, for a minute. */
    private fun reconnectConsole(c: MyConsole) {
        reconnectGuest = false
        reconnectNote = "Connection lost — reconnecting…"
        AppLog.i("Connecting to the console again by itself")
        reconnectJob = lifecycleScope.launch {
            val until = SystemClock.uptimeMillis() + 60_000
            val waits = longArrayOf(1500, 2500, 4000, 6000, 8000)
            var i = 0
            while (true) {
                kotlinx.coroutines.delay(waits[minOf(i++, waits.size - 1)])
                if (SystemClock.uptimeMillis() > until || playingConsole == null) break
                val old = consoleSession
                val s = ConsoleSession.console(c, own, wake = false, onRumble = { l, r -> rumble(l, r) }, onEffect = { effect(it) })
                playInput.reset()
                old?.close()
                startOwn(s) // its sound, its microphone, and watched again (watchOwn)
                val r = s.state.first { it !is ConsoleSession.State.Connecting }
                if (r !is ConsoleSession.State.Ended) {
                    reconnectNote = null
                    return@launch
                }
            }
            reconnectNote = null // given up: the last try's screen says why
        }
    }
}
