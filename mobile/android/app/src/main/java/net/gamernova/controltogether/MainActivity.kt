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
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.ContextCompat
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.unit.dp
import androidx.core.view.WindowCompat
import androidx.lifecycle.lifecycleScope
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.flowOf
import kotlinx.coroutines.launch
import kotlin.concurrent.thread
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import net.gamernova.controltogether.ui.CompanionScreen
import net.gamernova.controltogether.ui.CtTheme
import net.gamernova.controltogether.ui.GuestActions
import net.gamernova.controltogether.ui.HomeScreen
import net.gamernova.controltogether.ui.LOBBY_NOTE
import net.gamernova.controltogether.ui.PlayRequests
import net.gamernova.controltogether.ui.PlayScreen
import net.gamernova.controltogether.ui.remoteLayer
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
    /** Host… on the start page: the Host page (ui/HostPage.kt). */
    private var hostAsk by mutableStateOf(false)
    /** Started there: once the console or game computer plays, it is shared with the page's settings. */
    private var pendingShare: HostSetup? = null
    /** Joined from the Join page: it stays while the host is looked for and lets us in, as the desktop's; why it did not work. */
    private var joinFromPage by mutableStateOf(false)
    private var joinProblem by mutableStateOf("")
    /**
     * A streamer's viewer queue we wait in (QueueWait, docs/viewer-queue.md): its card instead of the start page;
     * the room link that led to it (for Get in line again), the ticket it called us with (Join again after a drop).
     */
    private var queueWait by mutableStateOf<QueueWait?>(null)
    private var queueLinkName = ""
    private var queueTicket = ""
    private var queueInvite = ""
    /** The host's voice chat waits for the microphone's permission. */
    private var hostTalkAsked = false

    /** Joined from the Join page and not in yet: the page stays (looking for the host, waiting to be let in, why not). */
    @androidx.compose.runtime.Composable
    private fun waitingInPage(s: GuestSession): Boolean {
        if (!joinFromPage) return false
        val p = s.phase.collectAsState().value
        return p is Phase.Connecting || p is Phase.Waiting || p is Phase.Failed
    }

    /** Just talk (the Host page): a session without a game; the voice chat on where Settings start it. */
    private fun startTalk(setup: HostSetup) {
        if (hostShare != null) return
        val h = newHost(setup)
        hostShare = h
        h.startTalk()
        askNotifications()
        HostingService.startConsole(this)
        if (keep.voiceOn) hostTalk(true)
    }

    /** `test`: the UI pictures' room, which nothing outside this device hears of (HostShare.startForTest). */
    private fun newHost(setup: HostSetup, test: Boolean = false): HostShare {
        val h = HostShare(this, keep, name.ifBlank { defaultName() }, avatar, setup, test)
        h.onCount = { n -> HostingService.update(this, n) }
        // Friends see the session in our status and join from there, as from the desktop app
        if (!test) h.onCard = { card -> runOnUiThread { friends?.setHosting(card) } }
        // The card after a good session: from when sharing has started to Stop sharing, and who came (stopSharing)
        supportHost?.end()
        supportHost = SupportTally().also { it.host(lifecycleScope, h) { names, ms -> friends?.played(names, ms) } }
        // Your game night: its moments while sharing runs (GameNight.kt)
        nightHost?.end(null)
        nightHost = GameNight().also { it.host(lifecycleScope, h) }
        return h
    }

    // ---- The card after a good session (SupportNotice.kt, ui/SupportCard.kt), as the desktop's Main.qml: half an hour
    // or more with somebody, as a guest or hosting, at most once in 30 days and never to a supporter. Who was there is
    // gathered while it runs (the session's list goes with it); the card waits for the start page with nothing over it.

    /** A friend's session now (Join again goes on with it), and sharing from here. */
    private var supportGuest: SupportTally? = null
    private var supportHost: SupportTally? = null
    /** A good session that ended, waiting for the start page; the card up now. */
    private var supportPending by mutableStateOf<SupportPending?>(null)
    private var supportCard by mutableStateOf<SupportPending?>(null)
    /** This week's look's notice is up (LooksNoticeLayer): the card waits for it. */
    private var looksNoticeUp by mutableStateOf(false)

    /**
     * A session is over: the card waits for the start page where it was a good one and may show; a good one's game
     * night (its pictures) waits too, for the card's "See your game night" or a note of its own.
     */
    private fun supportOver(t: SupportTally?, n: GameNight?) {
        val done = t?.end()
        n?.end(done)?.let {
            AppLog.i("A good session ended: its game night waits (${it.moments.size} moments)")
            nightPending = it
        }
        if (done == null || !SupportNotice.due(keep)) return
        AppLog.i("A good session ended (${done.minutes} min, ${done.people.size} others): the card after it waits for the start page")
        supportPending = done
    }

    private fun supportGuestOver() {
        supportOver(supportGuest, nightGuest)
        supportGuest = null
        nightGuest = null
    }

    // ---- Your game night (GameNight.kt, ui/GameNightSheet.kt), as the page's: the evening's moments while a session
    // runs; after a good one its pictures wait for the card's "See your game night" or a note on the start page

    private var nightGuest: GameNight? = null
    private var nightHost: GameNight? = null
    /** A good evening's pictures waiting; the note up now; the sheet up now; the card's own (its button). */
    private var nightPending by mutableStateOf<NightPending?>(null)
    private var nightNote by mutableStateOf<NightPending?>(null)
    private var nightSheet by mutableStateOf<NightPending?>(null)
    private var nightOfCard by mutableStateOf<NightPending?>(null)

    /** The note now, where it may: no card waiting, the start page free. */
    private fun showNightNote() {
        if (nightPending == null || supportPending != null || supportCard != null || nightSheet != null || !startFree() || looksNoticeUp
            || pageUp || stopAsk != null || reconnectNote != null || switchAsk || net.gamernova.controltogether.ui.layersOverScreen() > 0)
            return
        nightNote = nightPending
        nightPending = null
    }

    /** The evening as the cards draw it: oneself first, with one's name, picture and controller. */
    private fun nightCards(p: NightPending): org.json.JSONObject {
        val pad = keep.ownPad()
        val skin = if (pad?.skin == true) keep.keptSkin(pad.id) else null
        return GameNight.cardNight(p, name.ifBlank { defaultName() }, avatar, pad, skin, keep.ownPlate())
    }

    /** The start page with nothing of ours over it: no session (nor its own end), page, question or intro. */
    private fun startFree(): Boolean =
        session == null && consoleSession == null && hostShare == null && !settingsOpen && looks == null
            && !introOpen && !friendsOpen && pairing == null && registering == null && shareAsk == 0 && !hostAsk
            && cardTest.isEmpty()
            && LiveStream.settingsPage == null && !LiveLooks.pageOpen()
            // nor over a page of the start page's or a console's (its PIN, what it shares, its details)
            && !net.gamernova.controltogether.ui.HomeTest.sheetOpen && pinFor == null && sharesFor == null && ownInfo == null

    /** The card now, where it may: the start page free, this week's look not up, no question or menu over the screen. */
    private fun showSupportNotice() {
        if (supportPending == null || supportCard != null || !startFree() || looksNoticeUp || pageUp || stopAsk != null
            || reconnectNote != null || switchAsk || net.gamernova.controltogether.ui.layersOverScreen() > 0)
            return
        val p = supportPending ?: return
        supportPending = null
        // A supporter key put in meanwhile, or another card shown since
        if (!SupportNotice.due(keep)) return
        keep.supportNoticeShown = System.currentTimeMillis()
        AppLog.i("The card after a good session shows")
        // The evening's pictures go with it (its "See your game night")
        nightOfCard = nightPending
        nightPending = null
        supportCard = p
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
                    is ConsoleSession.State.Playing -> if (switchingTo === s) {
                        // Another source in the same room (Change…): it plays now, the friends get it, the one before goes
                        switchingTo = null
                        h.sharing(s, if (s.computer) "pc" else if (playingConsole?.ps5 == false) "ps4" else "ps5", s.computer)
                        switchingFrom?.close()
                        switchingFrom = null
                        HostingService.startConsole(this@MainActivity)
                    } else if (roomAsleep) {
                        h.shareAgain(s)
                        roomAsleep = false
                        roomWaking = false
                    }
                    is ConsoleSession.State.Ended -> when {
                        // Another source did not come: the room goes on with the one before, which still plays
                        switchingTo === s -> {
                            switchingTo = null
                            val back = switchingFrom
                            switchingFrom = null
                            android.widget.Toast.makeText(this@MainActivity, "${s.name.ifBlank { "It" }} did not answer: your friends still get what you shared before.",
                                android.widget.Toast.LENGTH_LONG).show()
                            if (back != null) {
                                consoleSession = back
                                watchConsole(back)
                            } else enterGame(false)
                        }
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
        if (hostShare?.device != true && !switchToDevice) return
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
        if (hostShare?.device != true && !switchToDevice) return@registerForActivityResult
        if (r.resultCode != RESULT_OK || data == null) {
            // Asked for a switch and said no: the room shares what it did before
            if (switchToDevice) switchToDevice = false else stopSharing()
            return@registerForActivityResult
        }
        HostingService.onProjection = { projection -> runOnUiThread { deviceProjection(projection) } }
        HostingService.startDevice(this, r.resultCode, data)
    }

    private fun deviceProjection(projection: android.media.projection.MediaProjection?) {
        val h = hostShare
        if (switchToDevice && h != null && projection != null) {
            // The room shares this device's screen now: the console or game computer that played here goes
            switchToDevice = false
            h.sharingDevice()
            // The console or game computer that played here goes once the screen is shared (the room has it till then)
            if (consoleSession != null) h.afterDeviceShared = { runOnUiThread { closeOwnKeepRoom() } }
        } else if (switchToDevice) {
            switchToDevice = false
            projection?.stop()
            if (projection == null) android.widget.Toast.makeText(this, "This device's screen could not be shared.", android.widget.Toast.LENGTH_LONG).show()
            return
        }
        if (projection == null || h == null || !h.device) {
            projection?.stop()
            stopSharing()
            if (projection == null) android.widget.Toast.makeText(this, "This device's screen could not be shared.", android.widget.Toast.LENGTH_LONG).show()
            return
        }
        val capture = DeviceCapture(this, projection)
        capture.onEnded = { runOnUiThread { stopSharing() } }
        h.startDevice(capture)
        // Two built-in screens (the AYN Thor): the main one is shared, so the app goes to the other,
        // where the room, chat, voice and invites stay beside the game instead of behind it
        val onMain = (if (Build.VERSION.SDK_INT >= 30) display?.displayId else @Suppress("DEPRECATION") windowManager.defaultDisplay.displayId) == Display.DEFAULT_DISPLAY
        if (onMain && otherScreen() != null && moveToOtherScreen())
            android.widget.Toast.makeText(this, "ControlTogether is on the other screen now: start your game on this one.", android.widget.Toast.LENGTH_LONG).show()
    }

    private fun stopSharing() {
        switchAsk = false
        switchingTo = null
        switchingFrom?.close()
        switchingFrom = null
        switchToDevice = false
        HostingService.onProjection = null
        hostWebcam?.stop()
        hostWebcam = null
        val wasHosting = hostShare != null
        if (wasHosting) friends?.setHosting(null)
        // The card after a good session and the game night: sharing is over (who came was gathered while it ran)
        supportOver(supportHost, nightHost)
        supportHost = null
        nightHost = null
        hostShare?.close()
        hostShare = null
        if (wasHosting) ownActivityToFriends()
        hostTalkAsked = false
        HostingService.stop(this)
    }

    // ---- Another source in the same room (the room panel's Change…, as the desktop's)

    /** The room panel's Change… is open: what can be shared instead. */
    private var switchAsk by mutableStateOf(false)
    /** A console or game computer that takes the room's place once it plays (watchConsole). */
    private var switchingTo: ConsoleSession? = null
    /** The one it takes the place of: shared until then, closed once the new one is (never before: the room still has it). */
    private var switchingFrom: ConsoleSession? = null
    /** A switch to this device's screen waits for Android's question (screenAnswer, deviceProjection). */
    private var switchToDevice = false

    /** One's own console or game computer goes, the room stays (it shares something else now). */
    private fun closeOwnKeepRoom() {
        stopReconnect()
        stopAsk = null
        playingConsole = null
        playingComputer = null
        padPlayers.reset()
        consoleWatch?.cancel()
        consoleWatch = null
        roomAsleep = false
        roomWaking = false
        letGoKeyMouse()
        clearLights()
        switchingTo = null
        switchingFrom?.close()
        switchingFrom = null
        consoleSession?.close()
        consoleSession = null
        enterGame(false)
    }

    /** A console or game computer of one's own instead: played here, shared in the room once it plays. */
    private fun switchToOwn(console: MyConsole?, computer: MyGameComputer?, away: Boolean = false) {
        val h = hostShare ?: return
        switchAsk = false
        // Out of the game that plays now first (its controller, its picture); the room keeps sharing it until the new one plays
        val before = consoleSession
        if (before != null) {
            consoleWatch?.cancel()
            consoleWatch = null
            consoleSession = null
            // Its picture leaves the screen here (the new one's decoder takes the surface); its stream to the room goes on
            before.setSurface(null)
        }
        if (console != null) {
            val seen = found.values.firstOrNull { it.id.isNotEmpty() && it.id == console.id } ?: found[console.host]
            // Away from home through PSN, as Play away from home; else on this network, woken first where it rests
            val s = if (away) PsnAway.get(this).session(console, own, onRumble = { l, r -> rumble(l, r) }, onEffect = { effect(it) })
                ?: run { if (before != null) { consoleSession = before; watchConsole(before) }; return }
            else ConsoleSession.console(console, own, wake = seen?.state == "standby", onRumble = { l, r -> rumble(l, r) }, onEffect = { effect(it) })
            playingConsole = console
            playingComputer = null
            switchingTo = s
            pads.reset()
            touchPad = PadState()
            startOwn(s)
            watchConsole(s)
        } else if (computer != null) {
            val wake = if (foundComputers.containsKey(computer.id)) "" else own.gcWake(computer.id)
            pads.reset()
            padPlayers.reset()
            touchPad = PadState()
            sentKind = -1
            val s = ConsoleSession.gameComputer(computer, gcStore.appId, "ControlTogether on ${defaultName()}", own, wake,
                padPlayers.connected { pads.isPad(it) }, onRumble = { l, r -> rumble(l, r) }, onEffect = { effect(it) })
            playingComputer = computer
            playingConsole = null
            switchingTo = s
            startOwn(s)
            watchConsole(s)
        }
        // The one before stays shared until the new one plays (the core lets go of it then, watchConsole closes
        // it); this device's screen stops as the new one is shared (HostShare.sharing)
        switchingFrom?.close()
        switchingFrom = before
    }

    /** This device's screen instead: Android asks for it first, then the room shares it (deviceProjection). */
    private fun switchToScreen() {
        if (hostShare == null) return
        switchAsk = false
        switchToDevice = true
        askScreen()
    }

    /** Nothing shared: the room stays for talking (Just talk). */
    private fun switchToTalk() {
        val h = hostShare ?: return
        switchAsk = false
        h.switchToTalk()
        if (consoleSession != null) closeOwnKeepRoom()
        HostingService.startConsole(this)
    }

    /** The host's own voice chat: the microphone's permission first, as for a guest. */
    private fun hostTalk(on: Boolean) {
        val h = hostShare ?: return
        if (on && ContextCompat.checkSelfPermission(this, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            hostTalkAsked = true
            askMic.launch(android.Manifest.permission.RECORD_AUDIO)
        } else
            hostVoice(h, on)
    }

    /** The microphone's permission is there: the service that keeps sharing going hears of it first (behind the game it needs to). */
    private fun hostVoice(h: HostShare, on: Boolean) {
        HostingService.voice(on)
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
        if (startedRightAway || session != null || consoleSession != null || outside != null || queueWait != null ||
            SystemClock.uptimeMillis() - openedAt > 60_000) return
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
        askNotificationsOnce { if (consoleSession === s) s.state.value is ConsoleSession.State.Playing else null }
        enterGame(true)
        ownActivityToFriends()
    }

    // ---- A friend's session, one's own console or game computer go on behind another app, as sharing does (HostingService)

    /**
     * What plays here, told to the service as it changes: with a notification to come back and to leave, and the
     * microphone while one is heard. Not on a TV: its start screen shows no notification, so nothing there would
     * say that a session goes on or end it.
     */
    private fun keepPlaying() {
        if (tv) return
        HostingService.onLeave = { runOnUiThread { leavePlaying() } }
        lifecycleScope.launch {
            androidx.compose.runtime.snapshotFlow { Triple(session, consoleSession, reconnectNote != null) }.collectLatest { (s, c, again) ->
                val now = when {
                    s != null -> combine(s.phase, s.room, s.talking, s.muted) { phase, room, talking, muted ->
                        guestTitle(phase, room?.hostName.orEmpty()) to (talking && !muted)
                    }
                    c != null -> combine(c.state, c.mic) { state, mic -> ownTitle(state is ConsoleSession.State.Ended, c.name, again) to mic }
                    else -> flowOf(null to false)
                }
                now.distinctUntilChanged().collectLatest { (title, heard) ->
                    // A connection to one's own console was lost: Reconnect by itself may begin in a moment, and behind
                    // another app Android would not let the service begin again
                    if (title == null && s == null && c != null) kotlinx.coroutines.delay(2000)
                    HostingService.play(this@MainActivity, title, heard)
                }
            }
        }
    }

    /** Leave, from the notification: as in the stream menu, but nobody is there to be asked. Rest mode only where Settings always want it. */
    private fun leavePlaying() {
        val c = consoleSession
        when {
            session != null -> leave()
            c == null -> {}
            PlaySettings.closing == PlaySettings.CLOSE_REST && c.console && reconnectNote == null && !roomAsleep
                && c.state.value is ConsoleSession.State.Playing -> restThenLeave(c)
            else -> leaveConsole()
        }
    }

    /**
     * Android 13 and newer show that notification only when allowed: asked once, when something first plays, after
     * Android's other questions (the microphone's, the camera's take the window's focus: it asks one at a time).
     * `plays`: whether it does by now, null once it is over.
     */
    private fun askNotificationsOnce(plays: () -> Boolean?) {
        if (tv || Build.VERSION.SDK_INT < 33 || prefs.getBoolean("notifications_asked", false)) return
        lifecycleScope.launch {
            var calm = 0
            while (calm < 3) {
                kotlinx.coroutines.delay(1000)
                val now = plays() ?: return@launch
                calm = if (now && hasWindowFocus()) calm + 1 else 0
            }
            prefs.edit().putBoolean("notifications_asked", true).apply()
            askNotifications()
        }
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
        // Looking on this network switched off on the start page (the desktop's discovery): only what is asked for by its address
        if (address.isEmpty() && !net.gamernova.controltogether.ui.NetworkSearch.read(this)) return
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
        startOwn(s)
    }

    private fun leaveConsole() {
        stopReconnect()
        stopAsk = null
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
        teachOpen = false
        hiddenConsoles = own.hidden() // shown again there
        myConsoles = consoleStore.list() // deleted there
        pads.reset()
        sendPad()
        applyGuestSettings()
        AppCompanion.network()
        playAsks.settings++
        syncAway()
    }

    // A guest's extras (GuestNative): the controller's stream menu buttons and the D-pad as the
    // touchpad (padfx), the touchpad's fingers and the motion, Keyboard & mouse, teaching a controller
    private var padFx = 0L
    private val padAgain = Runnable { sendPad() }
    /** The D-pad's finger on the touchpad: [id (-1 none), x, y]. */
    private var dpadFinger = intArrayOf(-1, 0, 0)
    /** The mouse's finger on the touchpad (Mouse as touchpad): [id (-1 none), x, y]; another button held presses it. */
    private var mouseFinger = intArrayOf(-1, 0, 0)
    private var mouseFingers = 0
    private var mousePress = false
    private var mouseDownX = 0f
    private var mouseDownY = 0f
    private var sentTouches = IntArray(0)
    /** What the session's screen is asked from here: the shortcuts, the menu buttons, the lobby's tap. */
    private val playAsks = PlayRequests()
    /** Keyboard & mouse (web/keys.html), over the settings or the session. */
    private var keysWeb by mutableStateOf<KeysWeb?>(null)
    /** Your clip (web/clip.html, ClipsWeb.kt): one of the kept clips, over the start page or the session. */
    private var clipsWeb by mutableStateOf<ClipsWeb?>(null)
    /** A page of its own has the screen and the keys. */
    private val pageUp get() = keysWeb != null || clipsWeb != null
    /** Teaching a controller its buttons (the Teach page, over Settings); `teachReset`: its Reset… instead. */
    private var teachOpen by mutableStateOf(false)
    private var teachReset by mutableStateOf(false)
    private val guestActions by lazy {
        GuestActions(
            pads,
            onTeach = { teachReset = false; teachOpen = true; syncAway() },
            onReset = { teachReset = true; teachOpen = true; syncAway() },
            onKeys = { openKeys() }, onChanged = { applyGuestSettings() },
        )
    }
    /** The shortcuts' keys while held: none of them reaches the game. */
    private val shortcutKeys = HashSet<Int>()
    /** The webcam waits for the microphone's question at a session's start (one question at a time). */
    private var camAfterMic = false

    /** The stream menu's buttons and the D-pad as the touchpad, from the settings (PlaySettings). */
    private fun applyPadFx() {
        val fx = padFx
        if (fx == 0L) return
        GuestNative.padfxMenuButtons(fx, if (PlaySettings.menuCombo) GuestNative.bitsOf(PlaySettings.menuButtons) else 0)
        GuestNative.padfxDpadTouch(fx, if (PlaySettings.dpadTouch) PlaySettings.dpadStep else 0, GuestNative.bitsOf(PlaySettings.dpadButtons))
    }

    /** A session begins: the controller's extras start anew (the D-pad as itself, nothing swiping), as the settings say. */
    private fun freshPadFx() {
        if (padFx != 0L) GuestNative.padfxFree(padFx)
        padFx = GuestNative.padfxNew()
        applyPadFx()
    }

    /** What the settings changed, at once: the controller's extras, and in a session what comes to us and the webcam. */
    private fun applyGuestSettings() {
        applyPadFx()
        val s = session ?: return
        s.setMusicDuck(keep.musicDuck)
        s.setCams(keep.showCams)
        s.setNoStreams(keep.noStreams)
        s.setRejoin(PlaySettings.reconnect)
        // The webcam with the camera and the size chosen now
        if (s.camera.value && webcam != null && webcamSetup != "${keep.camFacing}/${keep.camSize}") camera(true)
    }

    /** "PS5", "PS4" or "Xbox": the controller Keyboard & mouse's "Try it" shows. */
    private fun keysSkin(): String = when (shownKind()) {
        Native.CONTROLLER_DUALSHOCK4 -> "PS4"
        Native.CONTROLLER_XBOX, Native.CONTROLLER_OTHER -> "Xbox"
        else -> "PS5"
    }

    private fun openKeys() {
        letGoKeyMouse()
        if (keysWeb == null)
            keysWeb = KeysWeb(this, keep, keysSkin(), onKeys = { keyMouse.applyKeys(it) }, onClose = { closeKeys() })
        syncAway()
    }

    private fun closeKeys() {
        keysWeb?.destroy()
        keysWeb = null
        syncAway()
    }

    // ---- Clips (Clips.kt): the last seconds kept, and the page to cut one and make its video

    private fun openClip(id: String, testing: Boolean = false) {
        val one = Clips.kept.firstOrNull { it.id == id } ?: Clips.kept.firstOrNull() ?: return
        letGoKeyMouse()
        Clips.seen()
        val look = keep.ownLook()
        if (clipsWeb == null) clipsWeb = ClipsWeb(this, one.id, look.supporter, testing, Emotes.packs(look.proofs, look.seed)) { closeClips() }
        syncAway()
    }

    private fun closeClips() {
        clipsWeb?.destroy()
        clipsWeb = null
        syncAway()
    }

    /** Save clip (the menu, its key, the controller): of the friend's session, one's own console or what is shared from here. */
    private fun saveClip() {
        val s = session
        val c = consoleSession
        val h = hostShare
        Clips.save(
            game = (h?.setup?.game ?: nightGuest?.game).orEmpty(),
            shot = { done ->
                when {
                    s != null -> s.snapshot(done = done)
                    c != null -> c.snapshot(done)
                    else -> h?.snapshot?.invoke(done) ?: done(null)
                }
            },
            tell = { seconds -> if (s != null) s.tellClip(seconds) else h?.tellClip(seconds) },
            failed = { why -> android.widget.Toast.makeText(this, why, android.widget.Toast.LENGTH_LONG).show() },
        )
    }

    /** The touchpad's fingers (the controller's, and the D-pad's while it swipes) and the motion, to the game. */
    private fun sendExtras() {
        if (session == null && consoleSession == null) return
        val src = pads.touches()
        val t = IntArray(6) { i -> src.getOrElse(i) { if (i % 3 == 0) -1 else 0 } }
        for (f in arrayOf(dpadFinger, mouseFinger)) {
            if (f[0] < 0) continue
            val at = if (t[0] < 0) 0 else if (t[3] < 0) 3 else continue
            t[at] = f[0]
            t[at + 1] = f[1]
            t[at + 2] = f[2]
        }
        if (!t.contentEquals(sentTouches)) {
            sentTouches = t
            session?.setTouches(t)
            consoleSession?.setTouches(t)
        }
        val m = pads.motion()
        val time = pads.motionTimeUs()
        session?.setMotion(m, time)
        consoleSession?.setMotion(m, time)
    }

    /** Ctrl+O the menu, Ctrl+T the chat, Ctrl+Shift+S the statistics, the clips' own key: true when the key was one of them (never the game's). */
    private fun shortcut(e: KeyEvent): Boolean {
        val code = if (e.keyCode == KeyEvent.KEYCODE_UNKNOWN) -e.scanCode else e.keyCode
        if (e.action == KeyEvent.ACTION_UP) return shortcutKeys.remove(code)
        if (e.action != KeyEvent.ACTION_DOWN) return false
        if (e.repeatCount > 0) return code in shortcutKeys
        if (Clips.key != 0 && HidKeys.shortcut(e) == Clips.key) {
            saveClip()
            shortcutKeys.add(code)
            return true
        }
        if (!e.isCtrlPressed) return false
        when {
            code == KeyEvent.KEYCODE_O && !e.isShiftPressed -> playAsks.menuToggle++
            code == KeyEvent.KEYCODE_T && !e.isShiftPressed -> playAsks.chat++
            code == KeyEvent.KEYCODE_S && e.isShiftPressed -> playAsks.stats++
            else -> return false
        }
        shortcutKeys.add(code)
        return true
    }

    // Controller skins (web/looks.html), over the start, the settings or the session
    private var looks by mutableStateOf<LooksWeb?>(null)
    /** Settings › Controller skins, a page of Settings (its own copy of looks.html): the controller's buttons go to it too. */
    private var settingsLooks: LooksWeb? = null
    /** Settings › Keyboard & mouse while shown (the remote's Back ends a key it waits for first). */
    private var settingsKeys: KeysWeb? = null
    /** Settings › Overlays while shown (the remote's Back ends naming a preset first). */
    private var settingsOverlays: OverlayOptionsWeb? = null

    /**
     * Settings' pages that are web pages (ui/SettingsWeb.kt), as the desktop's pages: made as each shows,
     * let go as it is left. Friends & chats is the Friends panel itself, at its settings (one friends page:
     * two would both talk to the friends server).
     */
    private fun settingsWeb(key: String): net.gamernova.controltogether.ui.SettingsWeb? {
        fun web(view: android.webkit.WebView, release: () -> Unit) = net.gamernova.controltogether.ui.SettingsWeb(view, release)
        return when (key) {
            "keyboard" -> KeysWeb(this, keep, keysSkin(), onKeys = { keyMouse.applyKeys(it) }, onClose = {}, inSettings = true)
                .let { k ->
                    settingsKeys = k
                    web(k.view) {
                        if (settingsKeys === k) settingsKeys = null
                        k.destroy()
                    }
                }
            "skins", "style" -> LooksWeb(this, keep, onClose = {}, inSettings = true, part = key).let { l ->
                settingsLooks = l
                web(l.view) {
                    if (settingsLooks === l) settingsLooks = null
                    l.destroy()
                    pads.reset()
                    sendPad()
                }
            }
            "friends" -> {
                startFriends()
                friends?.let { f ->
                    f.settings(true)
                    web(f.view) {
                        f.settings(false)
                        f.view.setBackgroundColor(0xFF0C0A1D.toInt())
                        if (!friendsOpen) f.detached()
                    }
                }
            }
            "overlays" -> OverlayOptionsWeb(this).let { o ->
                settingsOverlays = o
                web(o.view) {
                    if (settingsOverlays === o) settingsOverlays = null
                    o.destroy()
                    hud?.reload()
                }
            }
            "companion" -> CompanionWeb(this).let { c ->
                web(c.view) { c.destroy() }
            }
            else -> net.gamernova.controltogether.ui.LiveSettingsPages[key]?.let { hash ->
                LiveStream.embeddedSettings(this, hash).let { page ->
                    web(page.view) { if (LiveStream.settingsPage === page) LiveStream.closeSettings() }
                }
            }
        }
    }

    // ---- The companion (AppCompanion.kt): a phone or tablet beside this device

    private var companionHooks: AppCompanion.Hooks? = null

    private fun startCompanion() {
        AppCompanion.init(this)
        val hooks = AppCompanion.Hooks(
            name = { name },
            kind = if (tv) "TV" else if (resources.configuration.smallestScreenWidthDp >= 600) "tablet" else "phone",
            hasCamera = hasCamera,
            guest = { session },
            console = { consoleSession },
            host = { hostShare },
            game = { nightGuest?.game.orEmpty() },
            asleep = { roomAsleep },
            mic = { if (session != null) talk(it) else hostTalk(it) },
            camera = { if (session != null) camera(it) else hostCamera(it) },
            clip = { saveClip() },
            snapshot = { done ->
                val s = session
                val c = consoleSession
                if (s != null) s.snapshot(320, 180, done) else c?.snapshot(done) ?: hostShare?.snapshot?.invoke(done) ?: done(null)
            },
            volumes = { applyVolumes() },
            screen = { PlaySettings.readAgain() },
            wake = { wakeRoomConsole() },
            end = { rest ->
                val c = consoleSession
                if (session != null) leave(rest) else if (c != null) { if (rest && !roomAsleep) restThenLeave(c) else leaveConsole() } else stopSharing()
            },
        )
        companionHooks = hooks
        AppCompanion.hooks = hooks
        // It runs while something plays, also with the app in the background
        lifecycleScope.launch {
            androidx.compose.runtime.snapshotFlow { Triple(session, consoleSession, hostShare) }.collect { AppCompanion.sync() }
        }
    }

    override fun onStart() {
        super.onStart()
        AppCompanion.visible(true)
    }

    override fun onStop() {
        AppCompanion.visible(false)
        super.onStop()
    }

    private fun openLooks() {
        if (looks == null) looks = LooksWeb(this, keep, onClose = { closeLooks() })
        syncAway()
    }

    private fun closeLooks() {
        looks?.destroy()
        looks = null
        pads.reset()
        sendPad()
        // Opened from a gift in a chat: back to the chat; a gift still being opened is not (the page went first)
        giftPending?.let { friends?.giftOpened(it, false, "") }
        giftPending = null
        if (giftBack) {
            giftBack = false
            friendsOpen = true
        }
        syncAway()
    }

    // The display on the game picture (web/hud.html), laid over everything while in a session: its
    // web view lets touches through to what is under it, unless it is being arranged
    private var hud: HudWeb? = null
    private var hudJobs: List<kotlinx.coroutines.Job> = emptyList()
    private var front = false

    private fun startHud(s: GuestSession) {
        stopHud()
        val h = HudWeb(this, onWant = { session?.wantInputs(it) }, onTouch = {}, onGone = { stopHud() }, onMenu = { playAsks.menuOpen++ },
            onEmote = { pack, index -> session?.emote(pack, index) },
            onEmotePack = { pack -> keep.emotePack = pack; session?.chooseEmotePack(pack) })
        hud = h
        Emotes.hud = h
        Emotes.bringFriends = { runOnUiThread { openFriends() } }
        findViewById<android.widget.FrameLayout>(android.R.id.content).addView(h.view,
            android.widget.FrameLayout.LayoutParams(android.view.ViewGroup.LayoutParams.MATCH_PARENT, android.view.ViewGroup.LayoutParams.MATCH_PARENT))
        besideChat()
        h.tv(tv)
        h.pressSounds(keep.pressSounds, keep.pressVolume)
        // Just talk: the lobby or the plain view, as the settings keep it
        h.lobby(keep.lobby, net.gamernova.controltogether.ui.lobbyNote(padInUse))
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

    /** The display on the game picture while one's own console or game computer is shared: the host's room, as a guest's has it. */
    private var hostHudOf: HostShare? = null
    private var hostHudOn by mutableStateOf(false)

    private fun startHostHud(h: HostShare) {
        if (hostHudOf === h && hud != null) return
        stopHud()
        val hw = HudWeb(this, onWant = {}, onTouch = {}, onGone = { stopHud() }, onMenu = { playAsks.menuToggle++ },
            onEmote = { pack, index -> h.emote(pack, index) },
            onEmotePack = { pack -> h.setEmotePack(pack) })
        hud = hw
        Emotes.hud = hw
        findViewById<android.widget.FrameLayout>(android.R.id.content).addView(hw.view,
            android.widget.FrameLayout.LayoutParams(android.view.ViewGroup.LayoutParams.MATCH_PARENT, android.view.ViewGroup.LayoutParams.MATCH_PARENT))
        besideChat()
        hw.tv(tv)
        hw.pressSounds(keep.pressSounds, keep.pressVolume)
        h.display = hw
        hostHudOf = h
        hostHudOn = true
        var seen = h.chat.value.lastOrNull()?.seq ?: 0
        hudJobs = listOf(
            lifecycleScope.launch { h.speaking.collect { hw.talking(it) } },
            lifecycleScope.launch {
                h.chat.collect { list ->
                    list.filter { it.seq > seen && !it.own }.forEach { hw.chat(it.slot, it.name, it.text) }
                    seen = maxOf(seen, list.lastOrNull()?.seq ?: 0)
                }
            },
        )
        syncAway()
    }

    /** Mouse aims (the stream menu's): a click on the game catches the mouse to aim with it; kept. */
    private var mouseAims by mutableStateOf(true)
    private fun mouseThere(): Boolean = InputDevice.getDeviceIds().any { id ->
        InputDevice.getDevice(id)?.let { !it.isVirtual && it.supportsSource(InputDevice.SOURCE_MOUSE) } == true
    }
    private fun changeMouseAims(on: Boolean) {
        mouseAims = on
        prefs.edit().putBoolean("mouse_aims", on).apply()
        if (!on) setCapture(false)
    }

    private fun stopHud() {
        hudJobs.forEach { it.cancel() }
        hudJobs = emptyList()
        hostHudOf?.display = null
        hostHudOf = null
        hostHudOn = false
        session?.attach(null)
        hud?.let {
            (it.view.parent as? android.view.ViewGroup)?.removeView(it.view)
            it.view.destroy()
        }
        hud = null
        Emotes.hud = null
    }

    /** The display steps back while something of the app's is in front of the game. */
    private fun syncAway() {
        val away = front || settingsOpen || friendsOpen || looks != null || pageUp || teachOpen || LiveStream.settingsPage != null || (secondOn && gameOnSecond)
        hud?.away(away)
        // The browser sources the player sees too, over it
        LiveWebPages.over(findViewById(android.R.id.content), away)
        besideChat()
    }

    /** The display and the browser sources keep to the game's part of the screen while the viewers' chat has the rest. */
    private fun besideChat() {
        val px = (net.gamernova.controltogether.ui.LiveChatRoom.end.value * resources.displayMetrics.density).toInt()
        LiveWebPages.beside(px)
        val view = hud?.view ?: return
        val at = view.layoutParams as? android.view.ViewGroup.MarginLayoutParams ?: return
        if (at.rightMargin == px) return
        at.rightMargin = px
        view.layoutParams = at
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
        consoleSession?.volume = keep.gameVolume / 100f
        hud?.pressSounds(keep.pressSounds, keep.pressVolume)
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
    /** The Controller skins page was opened from a gift in the friends' chat: closing it goes back there. */
    private var giftBack = false
    /** The gift (its message id) whose code the Controller skins page is redeeming. */
    private var giftPending: String? = null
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
            // A friend's gift: redeemed on the Controller skins page, which then shows what it brought
            override fun onGift(code: String, id: String, what: String) {
                friendsOpen = false
                giftBack = true
                openLooks()
                giftPending = id
                looks?.onRedeemed = { ok, note ->
                    giftPending = null
                    friends?.giftOpened(id, ok, note)
                }
                looks?.redeem(code)
            }
            override fun ownerToken(): String = keep.ownerToken
            override fun installationSeed(): ByteArray? = keep.installationSeed
            override fun onGiftUse(what: String) {
                friendsOpen = false
                giftBack = true
                openLooks()
            }
            override fun onSaveFile(name: String, text: String, answer: (String) -> Unit) = saveFriendsFile(name, text, answer)
            override fun onChooseFile(answer: (android.net.Uri?) -> Unit): Boolean = chooseFriendsFile(answer)
            override fun onGone() {
                friendsOpen = false
                friends?.detached()
                friends = null
                window.decorView.postDelayed({ startFriends() }, 1000)
            }
            override fun onReady() {
                friends?.setProfile(name, avatar)
                // The controller friends see next to the name, from the start (and when chosen anew: LooksWeb)
                friends?.setPad(keep.ownPad())
                friends?.setPlate(keep.ownPlate())
                friends?.setPlaying(if (session != null) "" else null)
                hostShare?.friendsCard()?.let { friends?.setHosting(it) }
                ownActivityToFriends()
                showFriendLink()
            }
        })
    }

    // ---- A backup of the friends (Friends & chats › Backup, Restore from a backup): the system's own windows for files

    /** The backup being saved: its text, and how the page hears of it. */
    private var backupSaving: Pair<String, (String) -> Unit>? = null
    private val saveBackup = registerForActivityResult(ActivityResultContracts.CreateDocument("application/octet-stream")) { uri ->
        val saving = backupSaving
        backupSaving = null
        if (uri == null) saving?.second?.invoke("cancelled")
        else thread(name = "ct-backup") {
            val done = BackupFile.write(saving?.first,
                // "wt": a file chosen again is written anew as a whole; not every place knows it (BackupFile empties the file then)
                open = { runCatching { contentResolver.openOutputStream(uri, "wt") }.getOrNull() ?: contentResolver.openOutputStream(uri) },
                size = {
                    contentResolver.query(uri, arrayOf(android.provider.OpenableColumns.SIZE), null, null, null)
                        ?.use { if (it.moveToFirst() && !it.isNull(0)) it.getLong(0) else null }
                },
                delete = { android.provider.DocumentsContract.deleteDocument(contentResolver, uri) })
            runOnUiThread {
                if (saving != null) saving.second(if (done) "saved" else "failed")
                else android.widget.Toast.makeText(this, "The backup was not saved: please save it once more.", android.widget.Toast.LENGTH_LONG).show()
            }
        }
    }
    private var backupChoosing: ((android.net.Uri?) -> Unit)? = null
    private val chooseBackup = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        backupChoosing?.invoke(uri)
        backupChoosing = null
    }

    /** Whether something here opens the system's window for files: a TV may have nothing, or only Android TV's stand-in that closes at once. */
    private fun filesHere(action: String): Boolean {
        val window = Intent(action).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").resolveActivity(packageManager)
        return window?.packageName?.contains("frameworkpackagestubs") != true
    }

    private fun saveFriendsFile(name: String, text: String, answer: (String) -> Unit) {
        backupSaving?.second?.invoke("cancelled")
        backupSaving = text to answer
        if (filesHere(Intent.ACTION_CREATE_DOCUMENT) && runCatching { saveBackup.launch(name) }.isSuccess) answer("open")
        else {
            backupSaving = null
            answer("none")
        }
    }

    private fun chooseFriendsFile(answer: (android.net.Uri?) -> Unit): Boolean {
        backupChoosing?.invoke(null)
        backupChoosing = answer
        // Every kind: no app knows a backup's
        if (filesHere(Intent.ACTION_OPEN_DOCUMENT) && runCatching { chooseBackup.launch(arrayOf("*/*")) }.isSuccess) return true
        backupChoosing = null
        return false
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
    /** Choose picture…: the system's photo picker; a TV may have none (nothing to pick with: a note instead of a crash). */
    private fun pickPicture() {
        val ok = runCatching { pickAvatar.launch(androidx.activity.result.PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) }.isSuccess
        if (!ok) android.widget.Toast.makeText(this, "This device has no app to choose a picture with.", android.widget.Toast.LENGTH_LONG).show()
    }

    private val pickAvatar = registerForActivityResult(ActivityResultContracts.PickVisualMedia()) { uri ->
        if (uri != null) keep.setAvatar(uri)?.let { avatar = it; friends?.setProfile(name, it) }
    }

    /** The voice chat asks for the microphone the first time it is switched on. */
    private val askMic = registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
        if (granted) {
            if (consoleMicAsked) consoleSession?.let { it.askMic = null; it.setMic(true) }
            else if (hostTalkAsked) hostShare?.let { hostVoice(it, true) } else session?.talk(true)
        }
        hostTalkAsked = false
        // A session's start: the webcam's question after the microphone's
        if (camAfterMic) {
            camAfterMic = false
            camera(true)
        }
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
    /** The camera and picture size the webcam runs with ("front/1"). */
    private var webcamSetup = ""
    val hasCamera: Boolean by lazy { packageManager.hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY) }

    private fun camera(on: Boolean) {
        val s = session ?: return
        // The host does not pass our webcam on (a streamer's viewer queue, its player menu): it stays off
        if (on && s.room.value?.rights?.camera == false) return
        if (on && ContextCompat.checkSelfPermission(this, android.Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            askCamera.launch(android.Manifest.permission.CAMERA)
            return
        }
        s.setCamera(on)
        if (on) {
            // The camera and the picture size of Settings › Webcam (made anew: they may have changed)
            webcam?.stop()
            webcamSetup = "${keep.camFacing}/${keep.camSize}"
            webcam = Webcam(this, keep.camFacing, keep.camSize) { jpeg -> session?.let { it.sendCam(jpeg); it.ownCam(jpeg) } }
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
        override fun onDisplayAdded(id: Int) { updateSecondScreen(); otherScreenThere = otherScreen() != null }
        override fun onDisplayRemoved(id: Int) { updateSecondScreen(); otherScreenThere = otherScreen() != null }
        override fun onDisplayChanged(id: Int) {}
    }
    /** Another built-in screen the app can go to (the AYN Thor's): Move to the other screen. */
    private var otherScreenThere by mutableStateOf(false)

    /** A built-in screen besides the one the app is on (not one of the app's own, for its picture). */
    private fun otherScreen(): Display? {
        if (Build.VERSION.SDK_INT < 26) return null
        val mine = if (Build.VERSION.SDK_INT >= 30) display?.displayId else @Suppress("DEPRECATION") windowManager.defaultDisplay.displayId
        return displays.displays.firstOrNull { it.displayId != mine && it.isValid && it.state != Display.STATE_OFF && (it.flags and Display.FLAG_PRIVATE) == 0 }
    }

    /**
     * The whole app onto the other screen: sharing this device (the screen with the game), the room,
     * chat, voice, webcams and invites beside it. False where Android does not let it go there.
     */
    private fun moveToOtherScreen(): Boolean {
        val other = otherScreen() ?: return false
        if (Build.VERSION.SDK_INT < 26) return false
        val options = android.app.ActivityOptions.makeBasic().setLaunchDisplayId(other.displayId)
        return runCatching {
            startActivity(Intent(this, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_REORDER_TO_FRONT),
                options.toBundle())
        }.onFailure {
            AppLog.w("other screen: ${it.message}")
            android.widget.Toast.makeText(this, "Android did not let the app go to the other screen. Your device's own switch for its screens moves it.",
                android.widget.Toast.LENGTH_LONG).show()
        }.isSuccess
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        // Moved to another screen, or one went: which one is the other now
        otherScreenThere = otherScreen() != null
    }

    private val tv: Boolean by lazy {
        val ui = getSystemService(UI_MODE_SERVICE) as UiModeManager
        // as_tv: the UI pictures of a TV in the emulator (mobile/android/scripts/ui-pictures.sh)
        intent?.getBooleanExtra("as_tv", false) == true ||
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
        // The looks' emote packs (their data) known before a session asks which packs we may send
        Emotes.prime(this)
        enableEdgeToEdge()
        // The log (Settings › Logs), streamer mode and the microphone's cleaning, read from the start
        AppLog.start(this); Options.start(this)
        // The kept clips, and the ways to save and open one (Clips.kt)
        Clips.init(this)
        Clips.onCombo = { runOnUiThread { saveClip() } }
        Clips.open = { openClip(it) }
        playAsks.onClip = { saveClip() }
        startCompanion()
        // The session settings first: the controllers' taught buttons are kept there
        DualSense.attach(this); Hdr.attach(this); PlaySettings.attach(this)
        // The controllers' touchpad and motion, and the controller's extras of the settings
        pads.attach(this)
        pads.onExtras = { sendExtras() }
        // A taught "Mic button", as the desktop's: the microphone one's own console or game computer hears,
        // on or off; a guest's voice chat it leaves alone
        pads.onMicButton = { consoleSession?.let { s -> consoleMic(!s.mic.value) } }
        freshPadFx()
        // The keys and the mouse as Settings › Keyboard & mouse set them
        keyMouse.applyKeys(keep.keysJson)
        startSessionSettings() // the desktop's session settings (the end of this file)
        // One's controller chosen anew on Controller skins: friends see it next to the name
        // and You play as on the start page (OwnStyle), from the start
        OwnStyle.refresh(keep)
        LooksWeb.onLookChanged = {
            OwnStyle.refresh(keep)
            friends?.setPad(keep.ownPad())
            friends?.setPlate(keep.ownPlate())
        }
        // Your style's emote pack or the wheel switched: a session running takes them at once, as the picker's choice
        LooksWeb.onEmotePack = { pack ->
            session?.let { it.emoteWheel = keep.emoteWheel; it.chooseEmotePack(pack) }
            hostShare?.setEmotePack(pack)
        }
        name = prefs.getString("name", null) ?: defaultName()
        avatar = keep.avatar()
        recent = keep.recent()
        picture = keep.picture
        readLink(intent)
        displays.registerDisplayListener(displayListener, null)
        otherScreenThere = otherScreen() != null
        if (Build.VERSION.SDK_INT >= 26) window.decorView.setOnCapturedPointerListener { _, e -> onCaptured(e) }
        // The intro film by itself once, at the first start (not when a link opened the app, nor in the tests)
        if (keep.introState == "pending" && intent?.data == null && intent?.extras == null) introOpen = true
        // Stop sharing from the notification (or the app swiped away)
        HostingService.onStop = { runOnUiThread { stopSharing() } }
        keepPlaying()
        mouseAims = prefs.getBoolean("mouse_aims", true)
        setContent {
            CtTheme {
              // The screen's size in the desktop's steps (ui/Screen.kt), for every page's layout
              net.gamernova.controltogether.ui.ProvideCtScreen(tv) {
              androidx.compose.foundation.layout.Box(androidx.compose.ui.Modifier.fillMaxSize()) {
                val s = session
                val cs = consoleSession
                // The screen under everything that opens over it: the remote's first layer (ui/Remote.kt)
                androidx.compose.foundation.layout.Box(androidx.compose.ui.Modifier.fillMaxSize().remoteLayer("the screen")) {
                if (cs != null && secondOn && gameOnSecond) {
                    // The game on the other screen (Swap screens): what is around it here
                    net.gamernova.controltogether.ui.OwnCompanionScreen(cs, hostShare, onSwap = { swapScreens() }, onLeave = { askLeaveConsole() },
                        onMenu = { playAsks.menuToggle++ }, onShare = { shareAsk = 1 }, onFriends = { openFriends() },
                        onSettings = { settingsOpen = true; syncAway() }, onMic = { consoleMic(it) }, friendsNews = friendsNews,
                        room = { hostShare?.let { h -> net.gamernova.controltogether.ui.HostPanel(h, onStop = { stopSharing() }, onClose = { playAsks.menuToggle++ },
                            onTalk = { hostTalk(it) }, closeLabel = "Menu", onCamera = if (hasCamera) { on -> hostCamera(on) } else null,
                            onFriends = { openFriends() }, onVoiceSettings = { net.gamernova.controltogether.ui.SettingsNav.at("voice"); settingsOpen = true; syncAway() }) } })
                } else if (cs != null) {
                    // A console woken in the room that stayed is a session of its own: its picture anew
                    androidx.compose.runtime.key(cs) {
                        // The Host page started it: shared with the page's settings once it plays (no second page)
                        androidx.compose.runtime.LaunchedEffect(cs) {
                            val setup = pendingShare ?: return@LaunchedEffect
                            val st = cs.state.first { it is ConsoleSession.State.Playing || it is ConsoleSession.State.Ended }
                            pendingShare = null
                            if (st is ConsoleSession.State.Playing && hostShare == null) startSharing(setup)
                        }
                        // Shared: the display on the game picture, the host's room as a guest's has it (Overlays in the menu)
                        val shared = hostShare
                        androidx.compose.runtime.DisposableEffect(cs, shared) {
                            if (shared != null && !shared.device) startHostHud(shared)
                            onDispose { if (hostHudOf != null) stopHud() }
                        }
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
                            menuAsk = playAsks.menuToggle,
                            onFront = { front = it; menuFront = it; syncAway() },
                            onSettings = { settingsOpen = true; syncAway() },
                            onKeys = { openKeys() },
                            onFriends = { openFriends() },
                            onDisplay = if (hostHudOn) { { hud?.options() } } else null,
                            onArrange = if (hostHudOn) { { hud?.arrange() } } else null,
                            mouseAims = if (keyMouse.keyboardOn && mouseThere()) mouseAims else null,
                            onMouseAims = { changeMouseAims(it) },
                            // The other screen has the room, and the card for whoever hosts with it (HostPanel)
                            friendCard = !secondOn,
                        )
                    }
                } else if (s == null && hostShare?.let { it.device || it.talk } == true) {
                    // Sharing this device, or Just talk: the panel is the app's page while it runs
                    val h = hostShare!!
                    androidx.compose.foundation.layout.Box(
                        androidx.compose.ui.Modifier.fillMaxSize()
                            .background(androidx.compose.ui.graphics.Brush.verticalGradient(listOf(net.gamernova.controltogether.ui.Ct.ground, net.gamernova.controltogether.ui.Ct.field)))
                            .statusBarsPadding().navigationBarsPadding(),
                        contentAlignment = androidx.compose.ui.Alignment.Center,
                    ) {
                        net.gamernova.controltogether.ui.HostPanel(h, onStop = { stopSharing() }, onClose = { moveTaskToBack(true) },
                            onOtherScreen = if (otherScreenThere) { { moveToOtherScreen() } } else null,
                            onTalk = { hostTalk(it) }, closeLabel = if (h.talk) "Continue in the background" else "Back to your game",
                            onCamera = if (hasCamera) { on -> hostCamera(on) } else null,
                            onFriends = { openFriends() }, onVoiceSettings = { net.gamernova.controltogether.ui.SettingsNav.at("voice"); settingsOpen = true },
                            page = true)
                        // Friends' webcams, beside the panel
                        net.gamernova.controltogether.ui.HostCams(h,
                            androidx.compose.ui.Modifier.align(androidx.compose.ui.Alignment.TopEnd).padding(top = 12.dp, end = 12.dp))
                    }
                } else if (s != null && !waitingInPage(s) && secondOn && gameOnSecond) {
                    CompanionScreen(s, onSwap = { swapScreens() }, onLeave = { askLeave() },
                        onMenu = { playAsks.menuToggle++ }, onFriends = { openFriends() }, onSettings = { settingsOpen = true; syncAway() },
                        onTalk = { talk(it) }, friendsNews = friendsNews)
                } else if ((s == null || waitingInPage(s)) && queueWait != null) {
                    // In a streamer's viewer queue: its card (it joins by itself when it is our turn, and stays while it joins)
                    val q = queueWait!!
                    val phase = s?.phase?.collectAsState()?.value
                    if (s != null && phase is Phase.Failed) androidx.compose.runtime.LaunchedEffect(s) { joinProblem = phase.why; leave(keepQueue = true) }
                    // Whether our controller is there, for the streamer's list
                    androidx.compose.runtime.LaunchedEffect(q) { while (true) { q.ready = pads.kind != Native.CONTROLLER_NONE; kotlinx.coroutines.delay(2000) } }
                    val view by q.state.collectAsState()
                    net.gamernova.controltogether.ui.QueueWaitScreen(view, name, joinProblem,
                        onLeave = { joinProblem = ""; if (s != null) leave() else leaveQueue() },
                        onNewCode = { q.askNewCode() },
                        onBack = { moveTaskToBack(true) })
                } else if (s == null || waitingInPage(s)) {
                    // Joined from the Join page: it stays while the host is looked for and lets us in (as the desktop's)
                    val phase = s?.phase?.collectAsState()?.value
                    if (s != null && phase is Phase.Failed) androidx.compose.runtime.LaunchedEffect(s) { joinProblem = phase.why; leave() }
                    HomeScreen(
                        name = name,
                        onName = { name = it; prefs.edit().putString("name", it).apply(); friends?.setProfile(it, avatar) },
                        onJoin = { joinProblem = ""; join(it, fromPage = true) },
                        joining = if (s != null && (phase is Phase.Connecting || phase is Phase.Waiting))
                            net.gamernova.controltogether.ui.JoinWait(lastInvite, phase is Phase.Waiting, still = (phase as? Phase.Connecting)?.still == true) else null,
                        joinProblem = joinProblem,
                        onCancelJoin = { leave() },
                        tv = tv,
                        avatar = avatar,
                        onPickAvatar = {
                            pickPicture()
                        },
                        onClearAvatar = { keep.clearAvatar(); avatar = null },
                        recent = recent,
                        friendsNews = friendsNews,
                        onFriends = { openFriends() },
                        onSettings = { settingsOpen = true },
                        onIntro = { introOpen = true },
                        onForgetRecent = { recent = keep.forget(it) },
                        // Your consoles, as the desktop's cards
                        consoleGrid = { narrow, columns, onAdd ->
                            net.gamernova.controltogether.ui.ConsoleGrid(
                                mine = myConsoles, found = found,
                                onPlay = { playConsole(it) }, onWake = { wakeConsole(it) }, onRegister = { registering = it },
                                onAddress = { startFinder(it) }, onPlayAway = { playConsole(it, away = true) },
                                hidden = hiddenConsoles, onHide = { hiddenConsoles = own.hide(it) }, onPin = { pinFor = it },
                                computers = myComputers, foundComputers = foundComputers,
                                onPlayComputer = { playComputer(it) }, onPair = { pairing = it },
                                onForgetComputer = { myComputers = gcStore.forget(it) },
                                wakes = { own.gcWake(it.id).isNotEmpty() }, onUpdate = { updateComputer(it) }, onShares = { sharesFor = it },
                                onShareDevice = { shareAsk = 2 }, tv = tv, narrow = narrow, onAdd = onAdd, columns = columns,
                                onDelete = { c ->
                                    if (own.startRightAway == c.id.ifEmpty { c.host }) own.startRightAway = ""
                                    myConsoles = consoleStore.forget(c)
                                },
                                onSearch = { on -> if (on) startFinder() else { stopFinder(); found = emptyMap(); foundComputers = emptyMap() } },
                            )
                        },
                        addConsole = { close ->
                            net.gamernova.controltogether.ui.AddConsoleSheet(myConsoles, onAddress = { startFinder(it) }, onClose = close)
                        },
                        onHost = { hostAsk = true },
                    )
                } else {
                    PlayScreen(
                        session = s,
                        tv = tv,
                        padInUse = padInUse,
                        onTouchPad = { touchPad = it; sendPad() },
                        onLeave = { askLeave() },
                        onAgain = { joinAgain() },
                        onLineAgain = if (queueWait != null) { { lineAgain() } } else null,
                        onTalk = { talk(it) },
                        onFriends = { openFriends() },
                        onSettings = { settingsOpen = true; syncAway() },
                        onCamera = if (hasCamera) { on -> camera(on) } else null,
                        onDisplay = { hud?.options() },
                        onFront = { front = it; menuFront = it; syncAway() },
                        chatNotes = false,
                        onKeys = { openKeys() },
                        onLobby = { on -> hud?.lobby(on, net.gamernova.controltogether.ui.lobbyNote(padInUse)) },
                        requests = playAsks,
                        onArrange = { hud?.arrange() },
                        mouseAims = if (s.room.value?.me?.keyMouse == true && mouseThere()) mouseAims else null,
                        onMouseAims = { changeMouseAims(it) },
                    )
                }
                } // the screen's layer
                if (settingsOpen) {
                    // The groups for joining (GuestSettings.kt) reach the controllers, the Teach and keys pages through this
                    androidx.compose.runtime.CompositionLocalProvider(net.gamernova.controltogether.ui.LocalGuestActions provides guestActions) {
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
                            name = name,
                            avatar = avatar,
                            onName = { name = it; prefs.edit().putString("name", it).apply(); friends?.setProfile(it, avatar) },
                            onPickAvatar = {
                                pickPicture()
                            },
                            onClearAvatar = { keep.clearAvatar(); avatar = null },
                            onFriends = { openFriends() },
                            onDisplay = if (s != null) { { closeSettings(); hud?.options() } } else null,
                            webPage = { settingsWeb(it) },
                            onClose = { closeSettings() },
                        )
                    }
                }
                // The streamer's viewer queue (the room panel's Open), over everything while hosting, and for a guest
                // the host lets run its queue for their stream (closed when it no longer does)
                val queueGuest = session
                val guestRunsQueue = queueGuest?.queueNow?.collectAsState()?.value?.remote == true
                val queueRunner: QueueRunner? = hostShare ?: if (guestRunsQueue) queueGuest else null
                if (net.gamernova.controltogether.ui.ViewerQueueNav.open && queueRunner != null && !settingsOpen)
                    net.gamernova.controltogether.ui.ViewerQueueScreen(queueRunner, onClose = { net.gamernova.controltogether.ui.ViewerQueueNav.open = false })
                else if (net.gamernova.controltogether.ui.ViewerQueueNav.open && queueRunner == null)
                    androidx.compose.runtime.SideEffect { net.gamernova.controltogether.ui.ViewerQueueNav.open = false }
                // Host…, This device's Share and a console's Share with friends: the one Host page (ui/HostPage.kt).
                // Start plays the console or game computer and shares it with these settings once it plays, shares
                // this device, or starts Just talk; what plays already is shared at once.
                val cs2 = consoleSession
                val hostPage = hostShare == null && session == null &&
                    ((hostAsk && cs2 == null) || (shareAsk == 2 && cs2 == null) || (shareAsk == 1 && cs2 != null))
                if (hostPage) {
                    // What plays already: one's console (and what the network says it plays) or game computer
                    val playingNow = if (shareAsk == 1 && cs2 != null) {
                        val seen = playingConsole?.let { pc -> found.values.firstOrNull { it.id.isNotEmpty() && it.id == pc.id } ?: found[pc.host] }
                        net.gamernova.controltogether.ui.HostPlaying(cs2.name,
                            if (cs2.label == "Game computer") "pc" else if (cs2.label == "PS5") "ps5" else "ps4",
                            drawing = playingComputer?.kind.orEmpty(), running = seen?.running.orEmpty(), titleId = seen?.titleId.orEmpty())
                    } else null
                    net.gamernova.controltogether.ui.HostPage(
                        keep = keep, name = name.ifBlank { defaultName() }, avatar = avatar, tv = tv,
                        consoles = myConsoles, found = found, computers = myComputers, foundComputers = foundComputers,
                        wakes = { own.gcWake(it.id).isNotEmpty() }, playing = playingNow, startAt = if (shareAsk == 2) "device" else "",
                        hidden = hiddenConsoles,
                        // Over this page, which is still there afterwards, with the console or game computer ready
                        onSetUp = { source ->
                            when (source) {
                                is net.gamernova.controltogether.ui.HostSource.Register -> registering = source.console
                                is net.gamernova.controltogether.ui.HostSource.Pair -> pairing = source.computer
                                else -> {}
                            }
                        },
                        onStart = { source, setup ->
                            hostAsk = false
                            shareAsk = 0
                            when (source) {
                                is net.gamernova.controltogether.ui.HostSource.Console -> { pendingShare = setup; playConsole(source.console, away = source.away); if (consoleSession == null) pendingShare = null }
                                is net.gamernova.controltogether.ui.HostSource.Computer -> { pendingShare = setup; playComputer(source.computer); if (consoleSession == null) pendingShare = null }
                                net.gamernova.controltogether.ui.HostSource.Device -> shareDevice(setup)
                                net.gamernova.controltogether.ui.HostSource.Talk -> startTalk(setup)
                                net.gamernova.controltogether.ui.HostSource.Playing -> startSharing(setup)
                                // Set up first (onSetUp), never started
                                is net.gamernova.controltogether.ui.HostSource.Register, is net.gamernova.controltogether.ui.HostSource.Pair -> {}
                            }
                        },
                        onClose = { hostAsk = false; shareAsk = 0 },
                    )
                }
                SessionSettingsOverlays()
                looks?.let { l -> net.gamernova.controltogether.ui.LooksScreen(l, onClose = { closeLooks() }) }
                if (teachOpen && settingsOpen)
                    net.gamernova.controltogether.ui.TeachScreen(pads, onClose = { teachOpen = false; pads.reset(); syncAway() }, reset = teachReset)
                keysWeb?.let { k -> net.gamernova.controltogether.ui.KeysScreen(k, onClose = { closeKeys() }) }
                // ---- Clips: whether something plays, the note that one was kept (over the game, or on the start page
                // afterwards), and the page with one open
                val plays = session != null || consoleSession != null || hostShare != null
                androidx.compose.runtime.LaunchedEffect(plays) { Clips.playing(plays) }
                val alone = consoleSession != null && session == null && hostShare == null
                androidx.compose.runtime.LaunchedEffect(alone, name, avatar) {
                    if (alone) {
                        val l = keep.ownLook()
                        ClipNative.aloneLook(shownKind(), l.colour.toByteArray(), l.colourDs4.toByteArray(), l.colourXb.toByteArray(), l.plate.toByteArray(), l.skin)
                        ClipNative.alone(name.ifBlank { defaultName() }.toByteArray(), avatar)
                    }
                }
                val clipNote = Clips.note
                val clipsWait = Clips.waiting
                if (clipsWeb == null && (clipNote != null || clipsWait.isNotEmpty())) {
                    val inGame = clipNote != null && plays
                    val shown = clipNote ?: clipsWait.first()
                    // Over the game in a window of its own: the display (names, webcams) is a view over all of Compose's
                    if (inGame) androidx.compose.ui.window.Popup(
                        alignment = androidx.compose.ui.Alignment.TopCenter,
                        offset = with(androidx.compose.ui.platform.LocalDensity.current) { androidx.compose.ui.unit.IntOffset(0, 58.dp.roundToPx()) },
                    ) {
                        net.gamernova.controltogether.ui.ClipNote(shown, 0, onOpen = { openClip(shown.id) }, onClose = { Clips.note = null },
                            modifier = androidx.compose.ui.Modifier.padding(horizontal = 16.dp).widthIn(max = 560.dp))
                    } else if (clipsWait.isNotEmpty() && nightNote == null && supportCard == null && nightSheet == null && startFree())
                        androidx.compose.foundation.layout.Box(
                            androidx.compose.ui.Modifier.fillMaxSize().padding(16.dp), contentAlignment = androidx.compose.ui.Alignment.BottomCenter,
                        ) {
                            net.gamernova.controltogether.ui.ClipNote(shown, clipsWait.size, onOpen = { openClip(shown.id) },
                                onClose = { Clips.waiting = emptyList() }, modifier = androidx.compose.ui.Modifier.widthIn(max = 560.dp))
                        }
                    androidx.compose.runtime.LaunchedEffect(shown, inGame) {
                        kotlinx.coroutines.delay(if (inGame) 8_000 else 60_000)
                        if (inGame) { if (Clips.note === shown) Clips.note = null } else Clips.waiting = emptyList()
                    }
                }
                clipsWeb?.let { w -> net.gamernova.controltogether.ui.ClipsScreen(w) }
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
                if (cardTest.isNotEmpty())
                    net.gamernova.controltogether.ui.FriendCardTest(failed = cardTest == "friend-failed", tv = tv, touch = !tv && !cardTestPad, onDone = { cardTest = "" })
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
                androidx.compose.runtime.LaunchedEffect(friendsOpen, settingsOpen, looks, secondOn, gameOnSecond, keysWeb, clipsWeb, teachOpen, session, consoleSession) { syncAway() }
                // The controller on the screen: the display on the game picture keeps inside the middle it leaves free
                val touchInsets = net.gamernova.controltogether.ui.TouchArea.insets
                androidx.compose.runtime.LaunchedEffect(touchInsets, hud) { hud?.insets(touchInsets) }
                // The other built-in screen (the AYN Thor's) follows what plays: a session, one's own console, this device shared
                androidx.compose.runtime.LaunchedEffect(session, consoleSession, hostShare?.device) { updateSecondScreen() }
                val f = friends
                if (friendsOpen && f != null)
                    net.gamernova.controltogether.ui.FriendsScreen(f, inGame = session != null, onClose = { friendsOpen = false })
                // ---- Going live (LiveStream, ui/LiveUi.kt): the stream follows what plays, a viewer action is held on
                // top of the controller (sendPad), its settings page, the chat and "Viewers see: …" come over everything, and
                // the display on the game picture steps back while those settings are open
                net.gamernova.controltogether.ui.LiveHost(
                    session = session, console = consoleSession, host = hostShare, name = name.ifBlank { defaultName() },
                    game = { playingConsole?.let { pc -> found.values.firstOrNull { it.id.isNotEmpty() && it.id == pc.id } ?: found[pc.host] }?.running.orEmpty() },
                    relay = keep.relayMode != 0,
                    sendPad = { sendPad() },
                    menuUp = menuFront,
                )
                val liveSettings = LiveStream.settingsPage
                androidx.compose.runtime.LaunchedEffect(liveSettings) { syncAway() }
                // The viewers' chat: opened from Settings too, which give way to it; the display keeps beside it
                val viewersChat = LiveStream.chatPage
                androidx.compose.runtime.LaunchedEffect(viewersChat) { if (viewersChat != null) settingsOpen = false }
                val chatRoom = net.gamernova.controltogether.ui.LiveChatRoom.end
                androidx.compose.runtime.LaunchedEffect(chatRoom, hud) { besideChat() }
                // ---- end of Going live
                // ---- The stream scenes' looks (LooksNotice.kt, LiveLooks.kt): this week's look's notice over the
                // start screen only, never during a session, over another question, the intro or another page (nor
                // over the card after a good session)
                LooksNoticeLayer(
                    allowed = startFree() && supportCard == null,
                    onShowing = { looksNoticeUp = it },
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
                    onShop = { only, what ->
                        LiveStream.closeSettings()
                        openLooks()
                        looks?.shop(only, what)
                    },
                )
                // ---- end of the stream scenes' looks
                // ---- The card after a good session (showSupportNotice): while one waits, every 1.5 seconds whether
                // the start page is free for it now, as the desktop's; each way closes it and opens its place
                val supportWaits = supportPending != null
                androidx.compose.runtime.LaunchedEffect(supportWaits) {
                    while (supportPending != null) {
                        kotlinx.coroutines.delay(1500)
                        showSupportNotice()
                    }
                }
                supportCard?.let { card ->
                    // Closed without its game night: the note offers it still
                    val closed = { supportCard = null; nightOfCard?.let { nightPending = it }; nightOfCard = null }
                    net.gamernova.controltogether.ui.SupportCard(card,
                        onSupport = { closed(); net.gamernova.controltogether.ui.openLink(this@MainActivity, SupportNotice.KOFI) },
                        onSkins = { closed(); openLooks() },
                        onGift = { closed(); openFriends() },
                        onClose = closed,
                        onNight = nightOfCard?.let { n -> { supportCard = null; nightOfCard = null; nightSheet = n } })
                }
                // ---- end of the card after a good session
                // ---- Your game night: the note on the start page while one waits (every 1.5 seconds whether it may
                // show), and the sheet with the evening's pictures
                val nightWaits = nightPending != null
                androidx.compose.runtime.LaunchedEffect(nightWaits) {
                    while (nightPending != null) {
                        kotlinx.coroutines.delay(1500)
                        showNightNote()
                    }
                }
                nightNote?.let { n ->
                    androidx.compose.foundation.layout.Box(
                        androidx.compose.ui.Modifier.fillMaxSize().padding(16.dp),
                        contentAlignment = androidx.compose.ui.Alignment.BottomCenter,
                    ) {
                        net.gamernova.controltogether.ui.GameNightNote(
                            onOpen = { nightNote = null; nightSheet = n },
                            onClose = { nightNote = null },
                            modifier = androidx.compose.ui.Modifier.widthIn(max = 560.dp),
                        )
                    }
                    androidx.compose.runtime.LaunchedEffect(n) {
                        kotlinx.coroutines.delay(60_000)
                        if (nightNote === n) nightNote = null
                    }
                }
                nightSheet?.let { n ->
                    net.gamernova.controltogether.ui.GameNightSheet(n, androidx.compose.runtime.remember(n) { nightCards(n) }, onClose = { nightSheet = null })
                }
                // ---- end of your game night
                // An invite from a link or another app: whose it is, and whether to join
                OutsideQuestion()
                // Somebody opened the companion's code, and its page is not there any more: what may they do?
                net.gamernova.controltogether.ui.CompanionAsk()
              }
              } // the screen's size
            }
        }
        // Friends start with the app, so that their news and messages come while it is open
        window.decorView.post {
            startFriends()
            if (intent?.getBooleanExtra("friends", false) == true) openFriends() // the tests' way in
        }
        if (intent?.getBooleanExtra("settings", false) == true) settingsOpen = true // the tests' way in
        intent?.getStringExtra("settings_page")?.let { net.gamernova.controltogether.ui.SettingsNav.at(it); settingsOpen = true }
        intent?.getStringExtra("settings_search")?.let { net.gamernova.controltogether.ui.SettingsNav.searchFor = it; settingsOpen = true }
        if (intent?.getBooleanExtra("remote_test", false) == true) net.gamernova.controltogether.ui.RemoteTest.noKeyboard = true // the tests' way in
        // The UI pictures: the page of this device shared, its room open without the screen. On this device alone (no
        // meeting point, no list of rooms, no router): its link and room code are made up
        if (intent?.getBooleanExtra("host_test", false) == true && hostShare == null) {
            hostShare = newHost(HostSetup(policy = 2, listed = false, title = "", game = "", lang = "", console = "", gameComputer = false, device = true), test = true)
                .also { it.startForTest() }
            // The emulator test: its voice chat, and the service that keeps the microphone behind another app
            if (intent?.getBooleanExtra("host_voice", false) == true) {
                HostingService.startConsole(this)
                hostTalk(true)
            }
        }
        // The UI pictures (mobile/android/scripts/ui-pictures.sh): a page over the start page at once
        // The Join page with rooms, with an invite's preview; the Host page with consoles (demo_rooms, join_text, demo_consoles)
        if (intent?.getBooleanExtra("demo_rooms", false) == true) net.gamernova.controltogether.ui.JoinTest.rooms = true
        intent?.getStringExtra("join_text")?.let { net.gamernova.controltogether.ui.HomeTest.text = it }
        if (intent?.getBooleanExtra("demo_consoles", false) == true) net.gamernova.controltogether.ui.HostTest.demo = true
        if (intent?.getBooleanExtra("demo_public", false) == true) net.gamernova.controltogether.ui.HostTest.publicRoom = true
        // The Host page with nothing set up yet but a PS5 on the network; the card over the game with a controller in use
        if (intent?.getBooleanExtra("demo_found", false) == true) net.gamernova.controltogether.ui.HostTest.onlyFound = true
        cardTestPad = intent?.getBooleanExtra("demo_pad", false) == true
        when (val page = intent?.getStringExtra("page")) {
            null, "" -> {}
            "host" -> hostAsk = true
            "intro" -> introOpen = true
            // The pages over the start page and the start page's questions, with a console or game computer made up for them
            // Register in its steps: as it opens, signed in, the account knows the console, More open for a PS4
            "register", "register-signed", "register-known", "register-more" -> {
                net.gamernova.controltogether.ui.RegisterTest.signedIn = page != "register"
                net.gamernova.controltogether.ui.RegisterTest.known = page == "register-known"
                net.gamernova.controltogether.ui.RegisterTest.more = page == "register-more"
                registering = if (page == "register-more") FoundConsole("192.168.1.27", "PS4 Bedroom", false, 1000, "ready", "", "", "")
                    else FoundConsole("192.168.1.20", "PS5 Living Room", true, 1000100, "ready", "", "", "")
            }
            // The card for whoever hosts over a game (sideways, as a game is), with a room made up for it
            "friend-waiting", "friend-failed" -> {
                cardTest = page
                if (!tv) requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
            }
            "pin" -> pinFor = MyConsole("", "192.168.1.20", "PS5 Living Room", true, "{}")
            "pair" -> pairing = FoundGameComputer("test", "192.0.2.1", "Steam Deck", "steamdeck", "linux", "", false, false)
            "shares" -> sharesFor = MyGameComputer("test", "192.0.2.1", "Steam Deck", "steamdeck", "")
            // The card after a good session, with people made up for it (nothing is marked as shown)
            // Each with their controller: free colours on the three shapes (a skin needs a file from a session)
            "support" -> supportCard = SupportPending(102, listOf(
                SupportPerson("Nova", null, PadLook.colour("PS5 (cosmic red)", "", "ds")),
                SupportPerson("Leo", null, PadLook.colour("PS5 (starlight blue)", "Xbox (electric volt)", "xb")),
                SupportPerson("Mia", null, PadLook.colour("PS5 (nova pink)", "PS4 (gold)", "ds4")),
            ))
            // Your game night's sheet, with a made-up evening (its cards drawn by the page as in a real one)
            "gamenight" -> nightSheet = GameNight.demo()
            // The newest kept clip on its trim page, the start page's note about it (clip_note)
            "clip" -> openClip("")
            "clip_test" -> openClip("", testing = true)
            "clip_note" -> Clips.waiting = Clips.kept.take(1)
            "howto", "forget", "cards" -> net.gamernova.controltogether.ui.GridTest.page = page
            else -> net.gamernova.controltogether.ui.HomeTest.page = page
        }
        if (intent?.getBooleanExtra("looks", false) == true) {
            openLooks()
            looks?.showAtReady = intent?.getStringExtra("looks_at")
        }
        // Once a day: whether a newer version is out (Settings › Updates installs it)
        Updater.get(this).checkDaily { v ->
            android.widget.Toast.makeText(this, "ControlTogether $v is out: Settings › Updates", android.widget.Toast.LENGTH_LONG).show()
        }
        // Opened with an invite link: asked first, as when the app was running already
        if (link.isNotEmpty()) joinFromOutside(link)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        readLink(intent)
        if (link.isNotEmpty()) joinFromOutside(link)
    }

    /** An invite from outside the app, while the player is asked about it (OutsideInvite). */
    private var outside by mutableStateOf<OutsideInvite?>(null)
    /** This session or place in a line was joined from outside with the microphone and the webcam off: also once more after a drop. */
    private var joinedQuiet = false

    /** A link, a QR code or another app's invite: whose it is, and whether to join. The tests' computer joins without the question. */
    private fun joinFromOutside(invite: String) {
        link = ""
        if (LiveStream.testsJoin()) {
            if (session == null) join(invite)
            return
        }
        val room = if (Native.readInvite(invite) == null) RoomLinks.nameIn(invite) else ""
        outside = when {
            QueueWait.inLink(invite).isNotEmpty() -> OutsideInvite(invite, queue = true)
            room.isNotEmpty() -> OutsideInvite(invite, room = room)
            else -> OutsideInvite.of(invite, net.gamernova.controltogether.ui.inviteHost(invite), recent)
        }
        // Back to the line we are in, or to our turn from it: nothing to ask, the place stays
        val q = queueWait
        if (q != null && !q.state.value.over && consoleSession == null && (session == null || queueTicket.isNotEmpty()) &&
            outside?.leadsTo(q.queue, queueLinkName) == true) outside = null
        else AppLog.i("An invite from outside the app: asked first")
    }

    /** The answer: in, with what is played here over first. Where a room link leads is looked up before anything ends: join() does it then. */
    private fun joinOutside(quiet: Boolean) {
        val invite = outside ?: return
        outside = null
        startedRightAway = true // one's own console does not start in between
        if (invite.room.isEmpty()) {
            // To a line: join() keeps the place where it is the one we are in
            if (!invite.queue) { if (session != null) leave() else leaveQueue() }
            if (consoleSession != null) leaveConsole()
        }
        join(invite.text, quiet = quiet)
    }

    @androidx.compose.runtime.Composable
    private fun OutsideQuestion() {
        val invite = outside ?: return
        net.gamernova.controltogether.ui.OutsideInviteDialog(invite,
            microphone = keep.voiceOn && !keep.voiceStartMuted, webcam = keep.camOnStart && hasCamera,
            playing = consoleSession != null, session = session != null,
            onJoin = { joinOutside(it) }, onClose = { outside = null })
    }

    /** The UI pictures: the card for whoever hosts over a game, "friend-waiting" or "friend-failed" ("" none); with a controller in use. */
    private var cardTest by mutableStateOf("")
    private var cardTestPad = false

    /** The desktop's command line and automation as intents and the icon's shortcuts (Automation.kt). */
    private val automationHooks by lazy {
        Automation.Hooks(
            host = { hostShare },
            clip = { saveClip() },
            join = { invite, asked ->
                if (asked) joinFromOutside(invite)
                else {
                    if (session != null) leave()
                    join(invite)
                }
            },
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
        // The tests' way in: live to this address, and to this one with the upright picture, a browser source in it, and the chat. Any
        // app of the device can open this one, so it counts only where a computer opened it (LiveStream.testsMay())
        if (intent != null && listOf("live_test", "live_test_upright", "live_source", "live_chat").any { intent.hasExtra(it) } && LiveStream.testsMay()) {
            LiveStream.test(intent.getStringExtra("live_test"), intent.getStringExtra("live_test_upright"), intent.getIntExtra("live_seconds", 12))
            intent.getStringExtra("live_source")?.let { LiveStream.init(this); LiveWebPages.test(it) }
            if (intent.hasExtra("live_chat")) LiveStream.testChat(this)
        }
        // A friends' notification (FriendsNotify): Friends open at its chat, once
        intent?.getStringExtra(FriendsNotify.EXTRA_CHAT)?.let { chat ->
            intent.removeExtra(FriendsNotify.EXTRA_CHAT)
            window.decorView.post { startFriends(); friendsOpen = true; friends?.show(chat) }
            return
        }
        val data = intent?.dataString ?: intent?.getStringExtra(Intent.EXTRA_TEXT) ?: return
        if (QueueWait.inLink(data).isNotEmpty()) // a streamer's viewer queue: join() gets in line
            link = data.trim()
        else if (RoomLinks.nameIn(data).isNotEmpty()) // a supporter's room link: join() looks up where it leads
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
     * keep the invite itself, as the desktop's, so that Open now can look for its host. `again`: Join again or Try
     * again on the session's own screen, the same session to the card after it (SupportTally goes on). `quiet`: with
     * the microphone and the webcam off, whatever Settings start (an invite from outside the app).
     */
    private fun join(invite: String, remembered: String = invite, fromPage: Boolean = false, again: Boolean = false, ticket: String = "",
        quiet: Boolean = false) {
        if (invite.isBlank()) {
            if (again) supportGuestOver()
            return
        }
        // A streamer's viewer queue without a room link ("…/#q=<id>"): in line first, the room when it is our turn
        val queue = QueueWait.inLink(invite)
        if (queue.isNotEmpty()) {
            link = ""
            // In its line already, or in our turn from it: the place stays, and only another session ends
            val q = queueWait
            if (q != null && q.queue == queue && !q.state.value.over) {
                if (session != null && queueTicket.isEmpty()) leave(keepQueue = true)
                joinedQuiet = quiet
            } else openQueue(queue, RoomLinks.nameIn(remembered), quiet)
            return
        }
        // A supporter's room link: where it leads right now, joined as that invite (as the desktop's Join)
        val roomLink = RoomLinks.nameIn(invite)
        if (roomLink.isNotEmpty() && Native.readInvite(invite) == null) {
            lifecycleScope.launch {
                kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { runCatching { RoomLinks.resolve(roomLink) } }
                    // Its streamer's viewer queue is on: "#q=<id>", in line by the lines above. Else into the room, out of any session and line
                    .onSuccess {
                        if (QueueWait.inLink(it).isEmpty()) { if (session != null) leave() else leaveQueue() }
                        if (consoleSession != null) leaveConsole()
                        join(it, remembered = invite.trim(), fromPage = fromPage, again = again, quiet = quiet)
                    }
                    .onFailure {
                        if (again) supportGuestOver()
                        android.widget.Toast.makeText(this@MainActivity, it.message ?: "The room link could not be looked up.", android.widget.Toast.LENGTH_LONG).show()
                    }
            }
            return
        }
        session?.close()
        lastInvite = remembered
        joinedQuiet = quiet
        link = ""
        pads.reset()
        touchPad = PadState()
        sentKind = -1
        // What comes to us, as Settings and the join card's "With my controller only" say
        val choices = GuestChoices(
            pictureAndSound = !keep.controllerOnly, voice = keep.voiceOn, musicOn = !keep.musicMuted, musicDuck = keep.musicDuck,
            cams = keep.showCams, noStreams = keep.noStreams, rejoin = PlaySettings.reconnect,
        )
        val s = GuestSession(invite, name.ifBlank { defaultName() }, playerId, shownKind(), onRumble = { l, r -> rumble(l, r) },
            avatar = avatar, pictureChoice = picture, meet = keep.meet, stun = keep.stun, look = keep.ownLook(),
            ownMusic = OwnMusic(this, hosting = false), choices = choices, ticket = ticket)
        s.onEffect = { effect(it) } // the host's console's light bar, triggers and strengths
        // What the host's app tells us once (it lets us run its viewer queue, or no longer), as the host's notices
        s.onNotice = { text -> runOnUiThread { android.widget.Toast.makeText(this, text, android.widget.Toast.LENGTH_LONG).show() } }
        // Emotes: the pack the wheel sends from, the wheel on or off (Settings), as kept
        s.emotePack = keep.emotePack
        s.emoteWheel = keep.emoteWheel
        // The card after a good session: this one's time and who is in it, from when it plays (Join again goes on
        // with the one before; another session instead ends it)
        if (!again) supportGuestOver()
        (supportGuest ?: SupportTally().also { supportGuest = it }).guest(lifecycleScope, s) { names, ms -> friends?.played(names, ms) }
        (nightGuest ?: GameNight().also { nightGuest = it }).guest(lifecycleScope, s)
        // The host may make a new invite while we are in and hand it to us: Join again and Recent sessions go by it then
        var current = invite.trim()
        s.onInvite = { text -> runOnUiThread {
            // Not a room link, which leads to it by itself
            if (session === s && lastInvite.trim() == current) lastInvite = text
            recent = keep.renew(current, text)
            current = text
        } }
        // In: the session goes into Recent sessions with its host's name (not a turn of a viewer queue: a ticket lets in once)
        if (ticket.isEmpty()) lifecycleScope.launch {
            val joined = s.room.first { it != null && it.hostName.isNotBlank() }
            recent = keep.remember(current, joined!!.hostName)
        }
        // In: the voice chat (the microphone, muted where Settings say so) and the webcam, as Settings start them
        lifecycleScope.launch {
            val p = s.phase.first { it is Phase.Playing || it is Phase.Failed || it is Phase.Ended }
            if (p !is Phase.Playing || session !== s) return@launch
            val camToo = keep.camOnStart && hasCamera && !quiet
            if (keep.voiceOn && !quiet) {
                if (keep.voiceStartMuted) s.mute(true)
                val asks = ContextCompat.checkSelfPermission(this@MainActivity, android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED
                camAfterMic = camToo && asks
                talk(true)
                if (camToo && !asks) camera(true)
            } else if (camToo) camera(true)
            askNotificationsOnce { if (session === s) true else null }
        }
        stopFinder()
        session = s
        applyVolumes()
        // From the Join page: the page stays while the host is looked for and lets us in (as the desktop's);
        // the game's screen (its overlay, full screen, landscape) once we are in
        joinFromPage = fromPage
        if (fromPage) lifecycleScope.launch {
            val p = s.phase.first { it is Phase.Playing || it is Phase.Failed || it is Phase.Ended }
            // Why it did not work: said on the page, which then leaves (the screen's HomeScreen branch)
            if (session !== s || p is Phase.Failed) return@launch
            joinFromPage = false
            if (p is Phase.Playing) {
                startHud(s)
                enterGame(true)
            }
        } else {
            startHud(s)
            enterGame(true)
        }
        s.begin()
        friends?.setPlaying("")
        updateSecondScreen()
    }

    /**
     * Leaves the session; with `rest` the host's console goes to rest as we go (where our player may). `again`:
     * for Join again, which goes on with this session for the card after it.
     */
    private fun leave(rest: Boolean = false, again: Boolean = false, keepQueue: Boolean = again) {
        if (!again) supportGuestOver()
        // Out of the session: out of the streamer's line too (Get in line again and Join again keep it)
        if (!keepQueue) leaveQueue()
        stopAsk = null
        letGoKeyMouse()
        webcam?.stop()
        webcam = null
        camAfterMic = false
        stopHud()
        session?.close(rest)
        session = null
        joinFromPage = false
        friends?.setPlaying(null)
        enterGame(false)
        updateSecondScreen()
    }

    /**
     * Gets in line in a streamer's viewer queue (docs/viewer-queue.md): its card instead of the start page, a sound
     * when we are next and when it is our turn; then the room with the queue's ticket, at once. `linkName`: the
     * room link that led here ("" for a "#q=" link). `quiet`: the room then too, as join().
     */
    private fun openQueue(id: String, linkName: String, quiet: Boolean = false) {
        if (session != null) leave()
        joinedQuiet = quiet
        queueWait?.leave()
        queueLinkName = linkName
        queueTicket = ""
        joinProblem = ""
        val q = QueueWait(id, name.ifBlank { defaultName() }, if (tv) "app" else "phone", lifecycleScope,
            onCalled = { invite, ticket -> queueCalled(invite, ticket) },
            onSound = { CtSound.turn(this, it) })
        queueWait = q
        q.start(pads.kind != Native.CONTROLLER_NONE)
    }

    /** Join again after a drop: a turn of the queue with its ticket (the host keeps it for us until the turn is over). */
    private fun joinAgain() {
        val ticket = if (queueWait != null) queueTicket else ""
        // Joined from outside with the microphone off: off again, unless it was switched on meanwhile
        val quiet = joinedQuiet && session?.talking?.value != true
        leave(again = true)
        if (ticket.isNotEmpty()) join(queueInvite, remembered = lastInvite, again = true, ticket = ticket, quiet = quiet)
        else join(lastInvite, again = true, quiet = quiet)
    }

    /**
     * Our turn: into the room with the invite and the ticket, at once (the queue's card stays while it joins). False
     * while another session is on: said again then, so that a link to this line (join()) leads into the turn.
     */
    private fun queueCalled(invite: String, ticket: String): Boolean {
        val q = queueWait ?: return false
        if (session != null) return false
        queueTicket = ticket
        queueInvite = invite
        joinProblem = ""
        join(invite, remembered = if (queueLinkName.isNotEmpty()) RoomLinks.url(queueLinkName) else "#q=${q.queue}", fromPage = true, ticket = ticket,
            quiet = joinedQuiet)
        return true
    }

    /** Out of the line (or a turn that is over forgotten). */
    private fun leaveQueue() {
        queueWait?.leave()
        queueWait = null
        queueTicket = ""
    }

    /** After a turn: in line again in the same queue, with a new place. */
    private fun lineAgain() {
        val id = queueWait?.queue ?: QueueWait.inLink(lastInvite).ifEmpty { null } ?: return
        val linkName = queueLinkName
        val quiet = joinedQuiet && session?.talking?.value != true
        leave(keepQueue = true)
        openQueue(id, linkName, quiet)
    }

    override fun onResume() {
        super.onResume()
        myConsoles = consoleStore.list()
        myComputers = gcStore.list()
        hiddenConsoles = own.hidden()
        if (session == null && consoleSession == null && finder == null) startFinder()
        // Voice chat switched on from the companion while the app was behind another one: Android lets the service have the microphone now
        if (hostShare?.talking?.value == true) HostingService.voice(true)
        // ... and one it did not let begin there (our turn in a viewer queue came), or without the microphone
        HostingService.playAgain(this)
        // At the start and back in front: the supporter's proof for the heart, when the key is valid and the
        // proof older than six hours (LiveLooks, off the main thread)
        LiveLooks.refreshSupporterProof(this)
    }

    override fun onPause() {
        letGoKeyMouse()
        stopFinder()
        super.onPause()
    }

    override fun onDestroy() {
        runCatching { unregisterReceiver(screenOff) }
        LooksWeb.onLookChanged = null
        LooksWeb.onEmotePack = null
        HostingService.onStop = null
        HostingService.onLeave = null
        DualSense.end()
        pads.stopSensors()
        pads.onExtras = null
        pads.onMicButton = null
        keysWeb?.destroy()
        keysWeb = null
        Clips.onCombo = null
        Clips.open = null
        if (AppCompanion.hooks === companionHooks) AppCompanion.hooks = null
        clipsWeb?.destroy()
        clipsWeb = null
        stopSharing()
        consoleSession?.close()
        session?.close()
        HostingService.play(this, null, false)
        displays.unregisterDisplayListener(displayListener)
        second?.dismiss()
        LiveWebPages.left(findViewById(android.R.id.content))
        window.decorView.removeCallbacks(padAgain)
        if (padFx != 0L) {
            GuestNative.padfxFree(padFx)
            padFx = 0L
        }
        super.onDestroy()
    }

    /** The other built-in screen, while in a session: shows the game or its companion. */
    private fun otherDisplay(): Display? {
        val mine = if (Build.VERSION.SDK_INT >= 30) display?.displayId else @Suppress("DEPRECATION") windowManager.defaultDisplay.displayId
        return displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION).firstOrNull { it.displayId != mine }
    }

    /** The other screen is the smaller one (the AYN Thor's lower screen while the app is on the top one). */
    private var secondSmaller by mutableStateOf(false)
    /** What the second screen is for now ("guest", "own", "device", "home"): Swap screens starts anew with each. */
    private var secondFor = ""

    /**
     * The other built-in screen (a dual-screen handheld such as the AYN Thor), always while there is one: a
     * friend's session and one's own console or game computer with the game on one screen and everything
     * around it on the other (Swap screens), sharing this device with its room, the start page with one's
     * consoles and recent sessions (on the smaller one only).
     */
    private fun updateSecondScreen() {
        val other = otherDisplay()
        if (other == null) {
            second?.dismiss()
            second = null
            secondOn = false
            gameOnSecond = false
            secondFor = ""
            return
        }
        fun area(d: Display): Long {
            val m = android.util.DisplayMetrics()
            @Suppress("DEPRECATION") d.getRealMetrics(m)
            return m.widthPixels.toLong() * m.heightPixels
        }
        val mine = if (Build.VERSION.SDK_INT >= 30) display else @Suppress("DEPRECATION") windowManager.defaultDisplay
        val hereArea = mine?.let { area(it) } ?: 0L
        val thereArea = area(other)
        secondSmaller = thereArea < hereArea
        // By default the game on the larger screen and the rest on the smaller one: on the AYN Thor the game on
        // top (1920 x 1080) and the room below (1240 x 1080), whichever screen the app was started on. Equal
        // screens: the game on the main one. Swap screens changes it until the session ends.
        val now = when {
            session != null -> "guest"
            consoleSession != null -> "own"
            hostShare?.device == true -> "device"
            else -> "home"
        }
        if (now != secondFor) {
            secondFor = now
            gameOnSecond = (now == "guest" || now == "own") && (thereArea > hereArea || (thereArea == hereArea && other.displayId == Display.DEFAULT_DISPLAY))
        }
        if (second?.display?.displayId == other.displayId)
            return
        second?.dismiss()
        val screen = SecondScreen(this, other) { SecondScreenContent() }
        screen.setOnDismissListener { if (second === screen) { second = null; secondOn = false } }
        runCatching { screen.show() }.onSuccess {
            second = screen
            secondOn = true
        }
    }

    /** What the other screen shows, as the session and the sharing change (updateSecondScreen). */
    @androidx.compose.runtime.Composable
    private fun SecondScreenContent() {
        val s = session
        val cs = consoleSession
        val h = hostShare
        val room: @androidx.compose.runtime.Composable () -> Unit = {
            if (h != null) androidx.compose.foundation.layout.Box(androidx.compose.ui.Modifier.fillMaxSize(), contentAlignment = androidx.compose.ui.Alignment.TopCenter) {
                net.gamernova.controltogether.ui.HostPanel(h, onStop = { stopSharing() }, onClose = { playAsks.menuToggle++ },
                    onTalk = { hostTalk(it) }, closeLabel = if (cs != null) "Menu" else "Back to your game",
                    onCamera = if (hasCamera) { on -> hostCamera(on) } else null,
                    onOtherScreen = if (cs == null && otherScreenThere) { { moveToOtherScreen() } } else null,
                    onFriends = { openFriends() }, onVoiceSettings = { net.gamernova.controltogether.ui.SettingsNav.at("voice"); settingsOpen = true; syncAway() })
            }
        }
        when {
            s != null && gameOnSecond -> PlayScreen(
                session = s, tv = false, padInUse = padInUse,
                onTouchPad = { touchPad = it; sendPad() }, onLeave = { askLeave() }, onAgain = { joinAgain() },
                onLineAgain = if (queueWait != null) { { lineAgain() } } else null,
                onTalk = { talk(it) },
                onFriends = { openFriends() },
                onSettings = { settingsOpen = true; syncAway() },
                onCamera = if (hasCamera) { on -> camera(on) } else null,
                onDisplay = { hud?.options() },
                onFront = { front = it; menuFront = it; syncAway() },
                onKeys = { openKeys() },
                onLobby = { on -> hud?.lobby(on, LOBBY_NOTE) },
                requests = playAsks,
            )
            s != null -> CompanionScreen(s, onSwap = { swapScreens() }, onLeave = { askLeave() },
                onMenu = { playAsks.menuToggle++ }, onFriends = { openFriends() }, onSettings = { settingsOpen = true; syncAway() },
                onTalk = { talk(it) }, friendsNews = friendsNews)
            cs != null && gameOnSecond -> androidx.compose.runtime.key(cs) {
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
                    menuAsk = playAsks.menuToggle,
                    onFront = { menuFront = it },
                    friendCard = false, // beside the game, with the room on the app's own screen
                )
            }
            cs != null -> net.gamernova.controltogether.ui.OwnCompanionScreen(cs, h, onSwap = { swapScreens() }, onLeave = { askLeaveConsole() },
                onMenu = { playAsks.menuToggle++ }, onShare = { shareAsk = 1 }, onFriends = { openFriends() },
                onSettings = { settingsOpen = true; syncAway() }, onMic = { consoleMic(it) }, friendsNews = friendsNews, room = room)
            h?.device == true -> net.gamernova.controltogether.ui.DeviceCompanionScreen(
                onMove = if (secondSmaller) { { moveToOtherScreen() } } else null, room = room)
            secondSmaller -> net.gamernova.controltogether.ui.SecondHome(
                consoles = myConsoles, found = found, computers = myComputers, foundComputers = foundComputers, recent = recent,
                friendsNews = friendsNews, wakes = { own.gcWake(it.id).isNotEmpty() },
                onPlay = { playConsole(it) }, onPlayComputer = { playComputer(it) }, onJoin = { join(it) },
                onFriends = { openFriends() }, onSettings = { settingsOpen = true }, onHost = { hostAsk = true },
            )
            // The app is on the smaller screen: the larger one stays free for the game the user opens there
            else -> androidx.compose.foundation.layout.Box(androidx.compose.ui.Modifier.fillMaxSize().background(net.gamernova.controltogether.ui.Ct.ground))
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
        // The controller's motion sensors only while playing; its touchpad and the D-pad's finger start empty
        if (on) pads.startSensors() else pads.stopSensors()
        window.decorView.removeCallbacks(padAgain)
        if (on) freshPadFx()
        menuFront = false // the session's screen says when its menu opens
        dpadFinger = intArrayOf(-1, 0, 0)
        mouseFinger = intArrayOf(-1, 0, 0)
        mousePress = false
        sentTouches = IntArray(0)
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
        window.decorView.removeCallbacks(padAgain)
        // A game computer with several controllers in hand (each its own player): the extras go with player 1's
        val several = consoleSession?.let { it.computer && padPlayers.count > 1 && !DualSense.onCable } == true
        // Controllers › Also when another window is in front, off: nothing is pressed while the app is not in front
        val away = !inFront && !PlaySettings.background
        var held = if (away) PadState() else (if (several) padPlayers.states().firstOrNull()?.first ?: PadState() else pads.state) or touchPad or keyPad
        if (mousePress && !away) held = held.copy(buttons = held.buttons or Native.TOUCHPAD)
        // The session's menu, its stop question or going live's settings in front: the controller moves around it (its
        // menu buttons still close it), the game gets an idle controller meanwhile
        val quiet = away || gameBehind
        // The settings' extras between the controller and the game: the stream menu's buttons, the D-pad swiping on the touchpad
        var out = held
        val fx = padFx
        if (fx != 0L && (session != null || consoleSession != null)) {
            val r = GuestNative.padfxApply(fx, held.buttons, held.l2, held.r2, held.lx, held.ly, held.rx, held.ry, SystemClock.uptimeMillis())
            out = PadState(r[1], r[2], r[3], r[4], r[5], r[6], r[7])
            val finger = if (quiet) intArrayOf(-1, 0, 0) else intArrayOf(r[8], r[9], r[10])
            if (!finger.contentEquals(dpadFinger)) {
                dpadFinger = finger
                sendExtras()
            }
            if (r[0] and GuestNative.PADFX_MENU != 0 && !settingsOpen && looks == null && !pageUp && stopAsk == null && !liveSettingsUp && !chatFront)
                playAsks.menuToggle++
            // A swipe goes on by itself
            if (r[0] and GuestNative.PADFX_AGAIN != 0) window.decorView.postDelayed(padAgain, 10)
        }
        // A viewer action of the live stream held on top, while the game has the controller
        out = if (quiet) PadState() else out or LiveStream.viewer
        consoleSession?.let {
            val kind = shownKind()
            if (kind != sentKind) {
                sentKind = kind
                it.setController(kind)
            }
            // A game computer with several controllers in hand: each its own player, player 1 with the touch
            // controls, the keyboard and the settings' extras (a DualSense on the app's cable plays as player 1 alone)
            if (several) {
                it.setPads(padPlayers.states().mapIndexed { i, (p, k) -> (if (quiet) PadState() else if (i == 0) out else p) to k })
                return
            }
            it.setPad(out)
            return
        }
        val s = session ?: return
        val kind = shownKind()
        if (kind != sentKind) {
            sentKind = kind
            s.setController(kind)
        }
        s.setPad(out)
    }

    private fun notePadUse() {
        padUsedAt = SystemClock.uptimeMillis()
        if (!padInUse)
            padInUse = true
    }

    /**
     * The remote's Back: a web page in front that has something of its own open closes that first (the display's
     * options, arranging or a big tile in the lobby; a key waited for in Keyboard & mouse; a window of Controller
     * skins, naming a preset in Overlays, both pages of Settings), else the app's Back. The full-screen Controller
     * skins asks its page itself (LooksScreen's Back).
     */
    private fun backKey() {
        val app = { onBackPressedDispatcher.onBackPressed() }
        clipsWeb?.let { it.back(); return }
        if (hud?.back(app) == true) return
        val keys = keysWeb ?: settingsKeys.takeIf { settingsOpen }
        if (keys != null) { keys.back(app); return }
        val skins = settingsLooks.takeIf { settingsOpen && looks == null }
        if (skins != null) { skins.back(app); return }
        val overlays = settingsOverlays.takeIf { settingsOpen && looks == null }
        if (overlays != null) { overlays.back(app); return }
        val companion = AppCompanion.page?.takeIf { settingsOpen && looks == null }
        if (companion != null) companion.back(app) else app()
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        // Settings waits for the clips' key
        Clips.choosing?.let { if (it(event)) return true }
        // A remote's or keyboard's Back is the back button everywhere: what is open closes, as the desktop's
        // Esc. Not Compose's own use of it (focus out to the element around the focused one), which on a
        // TV left Settings open while the remote sat on a choice inside a row. A controller's Back goes on
        // its own way (the game, the Teach page).
        if (event.keyCode == KeyEvent.KEYCODE_BACK && !pads.isPad(event.device)) {
            // The display on the game picture first, where it has something open the remote is in (its options,
            // arranging, a big tile in the lobby): that closes; else the app's Back
            if (event.action == KeyEvent.ACTION_UP && !event.isCanceled) backKey()
            return true
        }
        // Teaching a controller its buttons: while its pop-up waits, each button is its answer (Pads.onRaw) and
        // nothing else moves; on the page the d-pad and A move around and press, as in Settings
        if (teachOpen && settingsOpen && pads.isPad(event.device)) {
            val waiting = pads.teachWaiting
            pads.onKey(event)
            padTest = pads.state
            val moves = event.keyCode == KeyEvent.KEYCODE_DPAD_UP || event.keyCode == KeyEvent.KEYCODE_DPAD_DOWN ||
                event.keyCode == KeyEvent.KEYCODE_DPAD_LEFT || event.keyCode == KeyEvent.KEYCODE_DPAD_RIGHT ||
                event.keyCode == KeyEvent.KEYCODE_DPAD_CENTER || event.keyCode == KeyEvent.KEYCODE_BUTTON_A
            if (!waiting && moves) return super.dispatchKeyEvent(event)
            return true
        }
        // Your clip: the page moves with the arrows; A presses, B goes back
        clipsWeb?.let { w ->
            if (event.keyCode == KeyEvent.KEYCODE_BUTTON_B) {
                if (event.action == KeyEvent.ACTION_UP) w.back()
                return true
            }
            if (event.keyCode == KeyEvent.KEYCODE_BUTTON_A) return w.view.dispatchKeyEvent(KeyEvent(event.action, KeyEvent.KEYCODE_ENTER))
        }
        // Keyboard & mouse: the keys are its page's (it waits for the ones to bind)
        if (pageUp)
            return super.dispatchKeyEvent(event)
        // Settings open: the controller's test sees every button, and the buttons still find their way around the page
        if (settingsOpen || looks != null) {
            if (pads.isPad(event.device) && pads.onKey(event)) {
                padTest = pads.state
                looks?.pad(pads.state, pads.kind)
                settingsLooks?.pad(pads.state, pads.kind)
                // In Settings B goes back (page, sidebar, closed) and L1 / R1 change the page, as the desktop's; with the
                // controller test focused they are the test's (ui/Settings.kt, SettingsNav)
                if (settingsOpen && looks == null && !net.gamernova.controltogether.ui.SettingsNav.testFocused) {
                    if (event.keyCode == KeyEvent.KEYCODE_BUTTON_B || event.keyCode == KeyEvent.KEYCODE_BACK) {
                        if (event.action == KeyEvent.ACTION_UP && !event.isCanceled) onBackPressedDispatcher.onBackPressed()
                        return true
                    }
                    if (event.keyCode == KeyEvent.KEYCODE_BUTTON_L1 || event.keyCode == KeyEvent.KEYCODE_BUTTON_R1) return super.dispatchKeyEvent(event)
                }
                // The d-pad and A move around the page and press; the other buttons are only tested
                val moves = event.keyCode == KeyEvent.KEYCODE_DPAD_UP || event.keyCode == KeyEvent.KEYCODE_DPAD_DOWN ||
                    event.keyCode == KeyEvent.KEYCODE_DPAD_LEFT || event.keyCode == KeyEvent.KEYCODE_DPAD_RIGHT ||
                    event.keyCode == KeyEvent.KEYCODE_DPAD_CENTER || event.keyCode == KeyEvent.KEYCODE_BUTTON_A
                if (!moves) return true
            }
            return super.dispatchKeyEvent(event)
        }
        // A remote's Menu key (Fire TV, Android TV remotes): the stream menu, in a friend's session or one's own
        if ((session != null || consoleSession != null) && !friendsOpen && event.keyCode == KeyEvent.KEYCODE_MENU) {
            if (event.action == KeyEvent.ACTION_DOWN && event.repeatCount == 0) playAsks.menuToggle++
            return true
        }
        // The shortcuts in a session: Ctrl+O the menu, Ctrl+T the chat, Ctrl+Shift+S the statistics (never the game's)
        if (session != null && !friendsOpen && shortcut(event))
            return true
        // In one's own console's session: Ctrl+O its menu, the clips' key a clip
        if (consoleSession != null && session == null && !friendsOpen) {
            val menu = event.isCtrlPressed && !event.isShiftPressed && event.keyCode == KeyEvent.KEYCODE_O
            if (menu || (Clips.key != 0 && HidKeys.shortcut(event) == Clips.key)) {
                if (event.action == KeyEvent.ACTION_DOWN && event.repeatCount == 0) {
                    if (menu) playAsks.menuToggle++ else saveClip()
                }
                return true
            }
        }
        // A keyboard in a game: the converter's controller (unless Keyboard & mouse switched it off), or keys for the host's computer
        if ((session != null || consoleSession != null) && !friendsOpen && HidKeys.isKeyboard(event.device)) {
            val raw = rawKeyMouse()
            // The menu or the stop question in front: the keys are its (the arrows move around it, a field is typed
            // into), as a controller's d-pad; one let go there is let go for the game too
            val menu = gameBehind
            if ((raw || keyMouse.keyboardOn) && (!menu || event.action == KeyEvent.ACTION_UP) && keyMouse.key(event, raw)) {
                if (raw) sendRawKeyMouse() else refreshKeyPad()
                if (!menu) {
                    setCapture(keyMouse.aiming)
                    return true
                }
            }
        }
        // 1 to 8 in a session, a key the keyboard does not play with (that was the game's, above): an emote of
        // the chosen pack, as the desktop's keys and the page's
        if ((session != null || hostShare != null) && !friendsOpen && !gameBehind && HidKeys.isKeyboard(event.device)
            && event.keyCode >= KeyEvent.KEYCODE_1 && event.keyCode <= KeyEvent.KEYCODE_8
            && !event.isCtrlPressed && !event.isAltPressed && !event.isMetaPressed && !event.isShiftPressed) {
            if (event.action == KeyEvent.ACTION_DOWN && event.repeatCount == 0) {
                val index = event.keyCode - KeyEvent.KEYCODE_1
                session?.let { it.emote(it.emotePack, index) } ?: hostShare?.let { it.emote(it.keepPack(), index) }
            }
            return true
        }
        val s = session
        if ((s != null || consoleSession != null) && pads.isPad(event.device)) {
            // A controller's B on the menu screens goes back as usual; in the game every button is the game's
            val gameKey = event.keyCode != KeyEvent.KEYCODE_BACK
            if (gameKey && consoleSession?.computer == true) padPlayers.onKey(event) // each its own player there
            if (gameKey && pads.onKey(event)) {
                notePadUse()
                sendPad()
                // The stream menu, the stop question or going live's settings open: the controller moves around it
                // (A presses, B goes back), the game gets nothing (sendPad)
                if (gameBehind) return super.dispatchKeyEvent(event)
                return true
            }
        }
        return super.dispatchKeyEvent(event)
    }

    override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean {
        // Teaching a controller: its sticks, triggers and hat are for the Teach page too (on the page itself a hat d-pad still moves around)
        if (teachOpen && settingsOpen && pads.isPad(event.device)) {
            val waiting = pads.teachWaiting
            pads.onMotion(event)
            padTest = pads.state
            if (!waiting) return super.dispatchGenericMotionEvent(event)
            return true
        }
        if (pageUp)
            return super.dispatchGenericMotionEvent(event)
        if (settingsOpen || looks != null) {
            if (pads.onMotion(event)) {
                padTest = pads.state
                looks?.pad(pads.state, pads.kind)
                settingsLooks?.pad(pads.state, pads.kind)
            }
            return super.dispatchGenericMotionEvent(event) // a hat d-pad still moves around the page
        }
        if (consoleSession?.computer == true) padPlayers.onMotion(event) // each its own player there
        if ((session != null || consoleSession != null) && pads.onMotion(event)) {
            notePadUse()
            sendPad()
            if (gameBehind) return super.dispatchGenericMotionEvent(event) // a hat D-pad moves around the menu
            return true
        }
        return super.dispatchGenericMotionEvent(event)
    }

    /** Mouse as touchpad (Keyboard & mouse), as the page's: in a game, while the mouse does not aim and keys are not the host's computer's. */
    private fun mouseTouches(): Boolean =
        keyMouse.mouseTouch && (session != null || consoleSession != null) && !captured && !rawKeyMouse() &&
            !friendsOpen && !settingsOpen && !pageUp && looks == null

    /**
     * The mouse on the picture: dragging with the left button moves a finger on the controller's
     * touchpad (a click without moving stays a click: the menu), any other button presses it.
     */
    private fun mouseTouch(e: MotionEvent): Boolean {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                if (e.buttonState and MotionEvent.BUTTON_PRIMARY == 0) {
                    mousePress = true
                    sendPad()
                    return true
                }
                mouseDownX = e.x
                mouseDownY = e.y
                return false
            }
            MotionEvent.ACTION_MOVE -> {
                if (e.buttonState and MotionEvent.BUTTON_PRIMARY == 0) return mousePress
                val slop = 8 * resources.displayMetrics.density
                if (mouseFinger[0] < 0 && Math.hypot((e.x - mouseDownX).toDouble(), (e.y - mouseDownY).toDouble()) < slop) return false
                // Where on the touchpad (1920 x 1080), as where on the screen
                val v = window.decorView
                val x = ((e.x / v.width.coerceAtLeast(1)).coerceIn(0f, 1f) * 1919).toInt()
                val y = ((e.y / v.height.coerceAtLeast(1)).coerceIn(0f, 1f) * 1079).toInt()
                if (mouseFinger[0] < 0) {
                    mouseFingers = (mouseFingers + 1) % 64
                    // The picture's own taps stop here: this is a swipe
                    val cancel = MotionEvent.obtain(e)
                    cancel.action = MotionEvent.ACTION_CANCEL
                    super.dispatchTouchEvent(cancel)
                    cancel.recycle()
                }
                mouseFinger = intArrayOf(1000 + mouseFingers, x, y)
                sendExtras()
                return true
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                val was = mouseFinger[0] >= 0 || mousePress
                mouseFinger = intArrayOf(-1, 0, 0)
                if (mousePress) {
                    mousePress = false
                    sendPad()
                }
                sendExtras()
                return was
            }
        }
        return false
    }

    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        if (event.isFromSource(InputDevice.SOURCE_MOUSE) && (mouseTouches() || mouseFinger[0] >= 0 || mousePress) && mouseTouch(event))
            return true
        // A mouse's click on the game catches the mouse for aiming, as in a game on a computer
        if (event.isFromSource(InputDevice.SOURCE_MOUSE) && event.actionMasked == MotionEvent.ACTION_DOWN && mouseAims &&
            ((consoleSession != null && keyMouse.keyboardOn) || session?.room?.value?.me?.keyMouse == true) &&
            !friendsOpen && !settingsOpen && !pageUp && !captured) {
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

    // ---- The desktop's session settings (PlaySettings.kt, ui/GuestSettings.kt, ui/SessionDialogs.kt): the
    // controller in the background and while the menu is open, Closing the stream, Reconnect by itself with
    // one's own console (a guest's is the core's: GuestSession.rejoin), When this device sleeps, On this device

    /** The app's window has the focus (Controllers › Also when another window is in front). */
    private var inFront = true
    /** The session's menu (or a panel) is open over the game: the controller moves around it. */
    private var menuFront by mutableStateOf(false)
    /** Going live's settings are laid over everything (not one of Settings' pages). */
    private val liveSettingsUp get() = LiveStream.settingsPage != null && !LiveStream.settingsEmbedded
    /** Something the keys and the controller belong to is over the game: the menu, the stop question, going live's settings. */
    private val gameBehind get() = menuFront || stopAsk != null || liveSettingsUp || chatFront
    /**
     * The viewers' chat beside the game has the keys: while something is written there, and on a TV, where nothing can
     * be tapped. Else the game goes on under the controller.
     */
    private val chatFront get() = LiveStream.chatPage != null && (LiveStream.chatTyping || tv)
    /** Closing the stream: the question while it is asked. */
    private var stopAsk by mutableStateOf<net.gamernova.controltogether.ui.StopAsk?>(null)
    /** Reconnect by itself with one's own console: what it waits for (null: nothing). */
    private var reconnectNote by mutableStateOf<String?>(null)
    private var reconnectJob: kotlinx.coroutines.Job? = null

    private fun startSessionSettings() {
        // When this device sleeps: the screen goes off while one's own console plays
        ContextCompat.registerReceiver(this, screenOff, android.content.IntentFilter(Intent.ACTION_SCREEN_OFF), ContextCompat.RECEIVER_NOT_EXPORTED)
        lifecycleScope.launch {
            // A session setting changed (in Settings, or the share sheet's I play on the TV): at once, also while one plays
            PlaySettings.version.collect {
                consoleSession?.pictureChanged()
                applyGuestSettings()
            }
        }
    }

    @androidx.compose.runtime.Composable
    private fun SessionSettingsOverlays() {
        // The room panel's Change… while hosting: what can be shared instead, the room staying
        val hosting = hostShare
        androidx.compose.runtime.LaunchedEffect(hosting) {
            net.gamernova.controltogether.ui.HostSwitch.open = if (hosting != null) { { switchAsk = true } } else null
        }
        if (switchAsk && hosting != null) {
            // The Host page in its switching way (as the desktop's): only what to share
            net.gamernova.controltogether.ui.HostPage(
                keep = keep, name = name.ifBlank { defaultName() }, avatar = avatar, tv = tv,
                consoles = myConsoles, found = found, computers = myComputers, foundComputers = foundComputers,
                wakes = { own.gcWake(it.id).isNotEmpty() }, switching = true,
                onStart = { source, _ ->
                    when (source) {
                        is net.gamernova.controltogether.ui.HostSource.Console -> switchToOwn(source.console, null, source.away)
                        is net.gamernova.controltogether.ui.HostSource.Computer -> switchToOwn(null, source.computer)
                        net.gamernova.controltogether.ui.HostSource.Device -> switchToScreen()
                        net.gamernova.controltogether.ui.HostSource.Talk -> switchToTalk()
                        net.gamernova.controltogether.ui.HostSource.Playing -> switchAsk = false
                        // Not offered while switching
                        is net.gamernova.controltogether.ui.HostSource.Register, is net.gamernova.controltogether.ui.HostSource.Pair -> {}
                    }
                },
                onClose = { switchAsk = false },
            )
        }
        reconnectNote?.let { note -> net.gamernova.controltogether.ui.ReconnectNote(note, "Cancel") { leaveConsole() } }
        stopAsk?.let { a ->
            net.gamernova.controltogether.ui.StopDialog(a,
                onRest = {
                    stopAsk = null
                    if (a.guest) leave(rest = true) else consoleSession?.let { restThenLeave(it) }
                },
                onLeave = {
                    stopAsk = null
                    if (a.guest) leave() else leaveConsole()
                },
                onKeepPlaying = { stopAsk = null },
            )
        }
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
        // As the desktop: a guest is asked (Ask me or Rest mode), never sent to rest without it; joining again by itself, nothing to ask
        if (s.rejoin.value.isNotEmpty() || s.phase.value !is Phase.Playing || r.me?.maySleep != true || PlaySettings.closing == PlaySettings.CLOSE_LEAVE_ON)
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
                old?.close()
                startOwn(s) // its sound, its microphone, the controller's extras anew, and watched again (watchOwn)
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
