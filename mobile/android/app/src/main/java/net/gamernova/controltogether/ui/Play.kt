// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.os.SystemClock
import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import net.gamernova.controltogether.CtSound
import net.gamernova.controltogether.GuestNative
import net.gamernova.controltogether.Emotes
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.PadState
import net.gamernova.controltogether.Phase
import net.gamernova.controltogether.RoomState
import kotlin.math.roundToInt

/**
 * What the activity asks of the session's screen: the keyboard's shortcuts, the controller's menu
 * buttons, a tap on the Just talk lobby. Each is a count that goes up once per ask.
 */
class PlayRequests {
    /** The menu opens, or closes when it is open (Ctrl+O, the controller's menu buttons). */
    var menuToggle by mutableIntStateOf(0)
    /** The menu opens (the lobby's room was tapped). */
    var menuOpen by mutableIntStateOf(0)
    /** The chat opens (Ctrl+T). */
    var chat by mutableIntStateOf(0)
    /** The statistics step: off, compact, detailed (Ctrl+Shift+S). */
    var stats by mutableIntStateOf(0)
    /** Settings closed: what they set for the picture is read again. */
    var settings by mutableIntStateOf(0)
    /** Save clip (Clips.kt): the activity knows what plays. */
    var onClip: (() -> Unit)? = null
}

/** The Just talk lobby's note: how its menu opens. */
const val LOBBY_NOTE = "No game is shared · tap the room for the menu"

/** The lobby's note as it fits the hands: with a controller in use (the Thor, a pad), its menu buttons. */
fun lobbyNote(padInUse: Boolean): String =
    if (padInUse && net.gamernova.controltogether.PlaySettings.menuCombo) "No game is shared · your controller's menu buttons open the menu" else LOBBY_NOTE

/**
 * In a friend's session: the game fills the screen; joining, waiting to be let in and the end are
 * said over it. The menu (Back on a remote or controller, a tap on a phone, the controller's menu
 * buttons, Ctrl+O) has the players, the voice chat, the picture, the controller, the chat, the
 * touch controls and Leave.
 */
@Composable
fun PlayScreen(
    session: GuestSession,
    tv: Boolean,
    padInUse: Boolean,
    onTouchPad: (PadState) -> Unit,
    onLeave: () -> Unit,
    onAgain: () -> Unit,
    /** After a turn of a streamer's viewer queue: back into the same queue ("Get in line again"); null for none. */
    onLineAgain: (() -> Unit)? = null,
    onTalk: (Boolean) -> Unit = { session.talk(it) },
    onFriends: () -> Unit = {},
    onSettings: () -> Unit = {},
    /** The display on the game picture's options (arrange, what it shows); null without one. */
    onDisplay: (() -> Unit)? = null,
    /** The menu or the chat is in front of the game, or not. */
    onFront: (Boolean) -> Unit = {},
    /** New messages as a note on the picture here; the display shows its own where there is one. */
    chatNotes: Boolean = true,
    /** The webcam on or off; null where the device has none (a TV). */
    onCamera: ((Boolean) -> Unit)? = null,
    /** Keyboard & mouse (the keys page); null where it is not offered. */
    onKeys: (() -> Unit)? = null,
    /** Just talk: the lobby (true) or the plain view, on the display on the game picture. */
    onLobby: ((Boolean) -> Unit)? = null,
    /** What the activity asks of this screen. */
    requests: PlayRequests? = null,
    /** Overlays › Arrange: drag what is on the game picture into place; null without the display. */
    onArrange: (() -> Unit)? = null,
    /** Mouse aims (keyboard and mouse as a controller): whether it does now; null where there is no mouse to aim with. */
    mouseAims: Boolean? = null,
    onMouseAims: ((Boolean) -> Unit)? = null,
) {
    val phase by session.phase.collectAsState()
    val pictureOn by session.pictureAndSound.collectAsState()
    val rejoin by session.rejoin.collectAsState()
    val codecChanged by session.codecChanged.collectAsState()
    val room by session.room.collectAsState()
    val chat by session.chat.collectAsState()
    val stats by session.stats.collectAsState()
    val cams by session.cams.collectAsState()
    val ownCam by session.ownCam.collectAsState()
    var menu by remember { mutableStateOf(false) }
    var chatOpen by remember { mutableStateOf(false) }
    /** Remote desktop: the finger is the host computer's pointer (where the host lets us). */
    var desktop by remember { mutableStateOf(false) }
    /** The statistics: 0 off, 1 the compact line of what Settings chose, 2 every number (as the desktop's stats button steps; kept). */
    val context = androidx.compose.ui.platform.LocalContext.current
    val keep = remember { net.gamernova.controltogether.Keep(context) }
    /** Changed elsewhere (Settings, the companion on another device): what is kept is read again. */
    val playSettings by net.gamernova.controltogether.PlaySettings.version.collectAsState()
    var showStats by remember(playSettings) { mutableStateOf(keep.statsLevel) }
    /** One's own music to the room: its player over the game. */
    var musicOpen by remember { mutableStateOf(false) }
    /** The custom renderer settings, opened from the menu's Placebo…. */
    var placebo by remember { mutableStateOf(false) }
    var touch by remember { mutableStateOf(!tv) }
    var lastSeen by remember { mutableStateOf(0) }
    var toast by remember { mutableStateOf<String?>(null) }
    /** The picture on this screen (kept): how it fills it and the zoom (its quality and smoother motion: Rendering.kt). */
    var fit by remember(playSettings) { mutableStateOf(keep.pictureFit) }
    var zoom by remember { mutableFloatStateOf(keep.pictureZoom) }
    var lobbyOn by remember { mutableStateOf(keep.lobby) }
    /** A webcam big, over the game (its slot), until tapped. */
    var bigCam by remember { mutableStateOf<Int?>(null) }
    /** "Your turn" and the half-minute before it. */
    var turnNote by remember { mutableStateOf<String?>(null) }
    val turnNotes = remember { TurnNotes() }
    val talkOnly = room?.talkOnly == true

    // What the host lets us do (a streamer's viewer queue, the host's player menu): the webcam off where it may not be seen
    val camAllowed = room?.rights?.camera != false
    val chatAllowed = room?.rights?.chat != false
    val cameraNow by session.camera.collectAsState()
    var rightsSeen by remember { mutableStateOf<Pair<Boolean, Boolean>?>(null) }
    LaunchedEffect(camAllowed, chatAllowed, phase) {
        if (phase !is Phase.Playing) return@LaunchedEffect
        val before = rightsSeen
        rightsSeen = camAllowed to chatAllowed
        if (!camAllowed && cameraNow) {
            onCamera?.invoke(false)
            toast = "The host has turned your webcam off."
        }
        if (before != null && before.second != chatAllowed)
            toast = if (chatAllowed) "You can write in the chat again." else "The host has turned the chat off for you."
        else if (before == null && !chatAllowed)
            toast = "The host has turned the chat off for you."
    }
    LaunchedEffect(toast) {
        if (toast != null && toast!!.startsWith("The host") || toast == "You can write in the chat again.") {
            delay(5000)
            toast = null
        }
    }

    BackHandler {
        // The remote's way, for the tests (ui-pictures.sh): what Back did
        note("back in the session: " + when {
            bigCam != null -> "the webcam closes"; musicOpen -> "the music closes"; chatOpen -> "the chat closes"
            menu -> "the menu closes"; phase !is Phase.Playing -> "leaving"; else -> "the menu opens"
        })
        when {
            bigCam != null -> bigCam = null
            musicOpen -> musicOpen = false
            chatOpen -> chatOpen = false
            menu -> menu = false
            phase !is Phase.Playing -> onLeave()
            else -> menu = true
        }
    }

    // What the activity asks: the shortcuts, the controller's menu buttons, the lobby's tap
    requests?.let { rq ->
        val seen = remember { intArrayOf(rq.menuToggle, rq.menuOpen, rq.chat, rq.stats) }
        LaunchedEffect(rq.menuToggle) {
            // Not under the chat, the music or a webcam in front: the menu would open behind them with the remote in it
            if (rq.menuToggle != seen[0]) { seen[0] = rq.menuToggle; if (phase is Phase.Playing && !chatOpen && !musicOpen && bigCam == null) menu = !menu }
        }
        LaunchedEffect(rq.menuOpen) {
            if (rq.menuOpen != seen[1]) { seen[1] = rq.menuOpen; if (phase is Phase.Playing) menu = true }
        }
        LaunchedEffect(rq.chat) {
            if (rq.chat != seen[2]) { seen[2] = rq.chat; if (phase is Phase.Playing) { menu = false; chatOpen = true } }
        }
        LaunchedEffect(rq.stats) {
            if (rq.stats != seen[3]) { seen[3] = rq.stats; showStats = (showStats + 1) % 3; keep.statsLevel = showStats }
        }
    }

    // The viewers' chat opened (from the menu's Go live): the menu gives way to it
    val viewersChat = net.gamernova.controltogether.LiveStream.chatPage
    LaunchedEffect(viewersChat) { if (viewersChat != null) menu = false }
    LaunchedEffect(menu, chatOpen, musicOpen, bigCam) { onFront(menu || chatOpen || musicOpen || bigCam != null) }
    // A new message from somebody else shows for a few seconds while the chat is closed
    LaunchedEffect(chat.size) {
        val newest = chat.lastOrNull() ?: return@LaunchedEffect
        if (chatNotes && !chatOpen && !newest.own && !newest.history && newest.seq > lastSeen) {
            toast = "${newest.name}: ${newest.text}"
            delay(5000)
            toast = null
        }
    }
    LaunchedEffect(chatOpen, chat.size) {
        if (chatOpen) {
            chat.lastOrNull()?.let { lastSeen = it.seq; session.read(it.seq) }
        }
    }
    // One at a time: our turn in half a minute, and when it comes, with a sound and a short buzz
    LaunchedEffect(room, phase) {
        val r = room ?: return@LaunchedEffect
        if (phase !is Phase.Playing) return@LaunchedEffect
        while (true) {
            val (say, waitMs) = turnNotes.update(r, SystemClock.uptimeMillis())
            say.lastOrNull()?.let { (text, sound) ->
                CtSound.turn(context, sound)
                turnNote = text
            }
            if (waitMs < 0) break
            delay(waitMs.coerceAtLeast(50))
        }
    }
    LaunchedEffect(turnNote) {
        if (turnNote != null) {
            delay(6000)
            turnNote = null
        }
    }

    val ratio = room?.let { if (it.width > 0 && it.height > 0) it.width.toFloat() / it.height else null } ?: (16f / 9f)
    val playstation = room?.let { it.source == 0 } ?: true // a console; a computer's game has Xbox buttons
    // Not under the menu: the game shows dimmed there, as on the desktop
    val touchShown = phase is Phase.Playing && touch && !padInUse && !tv && !desktop && !talkOnly && !menu

    // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, SettingsMore.kt)
    Box(Modifier.fillMaxSize().background(Color.Black).besideLiveChat().gamePointer(phase is Phase.Playing && !menu && !chatOpen && !musicOpen)) {
        // The picture: fitted, zoomed or stretched (GameVideo; the renderer or the system draws it as
        // Settings › Picture says, Rendering.kt, with the decoder and colours chosen, GamePicture.kt)
        GameVideo(session, fit, zoom, Modifier.fillMaxSize())

        if (desktop && room?.desktop == true) {
            DesktopLayer(ratio, send = { b, x, y, w, keys -> session.keyMouse(b, 0, 0, w, keys, true, x, y) }, onDone = { desktop = false })
        }

        // Controller only: no picture here, and how to get it
        if (phase is Phase.Playing && !pictureOn && !talkOnly) {
            Text(
                "Controller only: no picture and sound here. Your controller plays along.\nTo get picture and sound: stream menu → Picture and sound.",
                style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center,
                modifier = Modifier.align(Alignment.Center).padding(28.dp).widthIn(max = 440.dp),
            )
        }

        // A tap on the picture opens the menu (phones and tablets)
        if (!tv && phase is Phase.Playing && !touchShown && !desktop) {
            Box(Modifier.fillMaxSize().clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { menu = !menu })
        }

        if (touchShown) {
            TouchControls(playstation = playstation, onPad = onTouchPad)
            // A small button in the touch layout for the menu
            CtIconButton("more", "Menu", { menu = true }, Modifier.align(Alignment.TopCenter).padding(top = 64.dp), size = 44.dp)
        }

        // Joining, waiting, the end
        when (val p = phase) {
            is Phase.Connecting -> Centre {
                CircularProgressIndicator(color = Ct.focus)
                Spacer(Modifier.size(16.dp))
                Text("Joining…", style = MaterialTheme.typography.titleMedium)
                Text(if (p.still) "Still looking for your host: somebody else answered" else "Looking for your friend's session", style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center)
                Spacer(Modifier.size(18.dp))
                CtButton("Cancel", primary = false, onClick = onLeave)
            }
            Phase.Waiting -> Centre {
                CircularProgressIndicator(color = Ct.wait)
                Spacer(Modifier.size(16.dp))
                Text("Waiting to be let in", style = MaterialTheme.typography.titleMedium)
                Text("The host lets guests in by hand. It can take a moment.", style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center)
                Spacer(Modifier.size(18.dp))
                CtButton("Cancel", primary = false, onClick = onLeave)
            }
            is Phase.Failed -> Centre {
                Text("Couldn't join", style = MaterialTheme.typography.headlineSmall)
                // What to try has a line each: those start at the left, one line alone stays in the middle
                val steps = '\n' in p.why
                Text(withSteps(p.why), style = MaterialTheme.typography.bodyMedium, textAlign = if (steps) TextAlign.Start else TextAlign.Center,
                    modifier = Modifier.padding(top = if (steps) 10.dp else 6.dp))
                Spacer(Modifier.size(18.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    CtButton("Try again", onClick = onAgain)
                    CtButton("Back", primary = false, onClick = onLeave)
                }
            }
            // From a streamer's viewer queue: the turn is over, nothing went wrong; never joined again by itself
            is Phase.Ended -> if (p.reason == Native.END_TURN_OVER && !codecChanged) Centre {
                Text("Your turn is over", style = MaterialTheme.typography.headlineSmall, textAlign = TextAlign.Center)
                Text("Thanks for playing! You can get in line again for another turn.", style = MaterialTheme.typography.bodyMedium,
                    textAlign = TextAlign.Center, modifier = Modifier.padding(top = 6.dp))
                Spacer(Modifier.size(18.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    if (onLineAgain != null) CtButton("Get in line again", onClick = onLineAgain)
                    CtButton("Back", primary = onLineAgain == null, onClick = onLeave)
                }
            } else Centre {
                Text(
                    when {
                        codecChanged -> "The host changed its video settings. Please join again."
                        p.reason == Native.END_REMOVED -> "The host took you out of the session"
                        p.reason == Native.END_LOST -> "The connection was lost"
                        p.reason == Native.END_HOST_RECONNECTING -> "The host is getting the console back"
                        else -> "The session has ended"
                    },
                    style = MaterialTheme.typography.headlineSmall, textAlign = TextAlign.Center,
                )
                if (!codecChanged && (p.reason == Native.END_HOST_RECONNECTING || p.reason == Native.END_LOST))
                    Text("Join again in a moment.", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
                Spacer(Modifier.size(18.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    if (p.reason != Native.END_REMOVED) CtButton("Join again", onClick = onAgain)
                    CtButton("Back", primary = p.reason == Native.END_REMOVED, onClick = onLeave)
                }
            }
            Phase.Playing -> {}
        }

        // Joining again by itself after a drop: the session stays, the picture comes back
        if (phase is Phase.Playing && rejoin.isNotEmpty())
            ReconnectNote(
                if (rejoin == "host") "The host lost its console — waiting for it to come back…" else "Connection to the host lost — reconnecting…",
                "Leave", active = !menu, onStop = onLeave,
            )

        if (phase is Phase.Playing && rejoin.isEmpty() && room?.asleep == true) {
            Centre(active = !menu) {
                Text("The console is asleep", style = MaterialTheme.typography.headlineSmall)
                if (room?.me?.mayWake == true) {
                    Spacer(Modifier.size(14.dp))
                    CtButton("Wake the console", onClick = { session.wake() })
                } else {
                    Text("The host can wake it.", style = MaterialTheme.typography.bodyMedium)
                }
            }
        }

        if (phase is Phase.Playing) room?.let { r ->
            TurnBanner(r, Modifier.align(Alignment.TopCenter).padding(top = 14.dp))
        }
        if (phase is Phase.Playing) {
            WebcamTiles(session, Modifier.align(Alignment.TopEnd).padding(top = 12.dp, end = 12.dp), onOpen = { bigCam = it })
            NowPlaying(session, Modifier.align(Alignment.BottomCenter).padding(bottom = 18.dp))
            // Weak connection, controller only (PlayNotes.kt)
            if (!menu) PlayNotes(session)
        }

        if (showStats > 0) stats?.let { s ->
            // Compact: the line of what Settings chose (what does not apply is left out); detailed: every number
            val text = if (showStats == 1) net.gamernova.controltogether.RoomNative.text(net.gamernova.controltogether.RoomNative.statsLine(s.values(), keep.statsItems))
                else listOfNotNull(
                    "%.1f frames a second".format(s.fps),
                    if (s.shownFps >= 0) "%.0f shown a second".format(s.shownFps) else null,
                    "%d ms there and back".format(s.rttMs),
                    "%.2f Mbit/s".format(s.kbps / 1000),
                    if (s.loss >= 0) "%.1f %% lost on the way, before repairs".format(s.loss) else null,
                    "%d frames lost, %d repaired".format(s.lost, s.recovered),
                    if (s.decodeMs >= 0) "%.1f ms in the decoder".format(s.decodeMs) else null,
                    room?.let { "${it.width} × ${it.height}, ${if (it.codec == 0) "H.264" else "H.265"}" },
                ).joinToString("\n")
            if (text.isNotEmpty()) Text(
                text,
                color = Color.White, fontSize = 12.sp,
                modifier = Modifier.align(Alignment.TopStart).padding(12.dp).clip(RoundedCornerShape(8.dp))
                    .background(Color.Black.copy(alpha = 0.55f)).padding(horizontal = 8.dp, vertical = 4.dp),
            )
        }

        (turnNote ?: toast)?.let {
            Text(
                it, color = Ct.text, style = MaterialTheme.typography.bodyMedium.copy(color = Ct.text), maxLines = 2, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.align(Alignment.TopCenter).padding(top = if (turnNote != null) 56.dp else 14.dp).clip(RoundedCornerShape(12.dp))
                    .background(Ct.popup).border(1.dp, if (turnNote != null) Ct.focus else Ct.lineStrong, RoundedCornerShape(12.dp))
                    .padding(horizontal = 14.dp, vertical = 8.dp),
            )
        }

        // The menu: the desktop's stream menu (StreamMenu.kt)
        if (menu && phase is Phase.Playing) GuestMenu(
            session = session, tv = tv, padInUse = padInUse, keep = keep,
            fit = fit, zoom = zoom, onFit = { fit = it; keep.pictureFit = it }, onZoom = { zoom = it; keep.pictureZoom = it },
            touch = touch, onTouch = { touch = !touch }, showStats = showStats,
            onStats = { showStats = (showStats + 1) % 3; keep.statsLevel = showStats },
            lobbyOn = lobbyOn, onLobbyToggle = onLobby?.let { l -> { lobbyOn = !lobbyOn; keep.lobby = lobbyOn; l(lobbyOn) } },
            desktop = desktop, onDesktop = { desktop = it; if (it) menu = false },
            onClose = { menu = false }, onLeave = onLeave, onTalk = onTalk, onCamera = onCamera,
            onSettings = { menu = false; onSettings() }, onFriends = { menu = false; onFriends() },
            onKeys = onKeys?.let { k -> { menu = false; k() } },
            onDisplay = onDisplay?.let { d -> { menu = false; d() } }, onArrange = onArrange?.let { a -> { menu = false; a() } },
            onChat = { menu = false; chatOpen = true }, onPlacebo = { menu = false; placebo = true },
            onReact = { menu = false; Emotes.react(session.emotePacks, session.emotePack, padInUse) },
            onClip = { menu = false; requests?.onClip?.invoke() },
            onOwnMusic = session.ownMusic?.let { { menu = false; musicOpen = true } },
            mouseAims = mouseAims, onMouseAims = onMouseAims,
        )

        // The chat, at the side (the whole width on a phone held upright)
        AnimatedVisibility(
            chatOpen, modifier = Modifier.align(Alignment.CenterEnd),
            enter = slideInHorizontally { it }, exit = slideOutHorizontally { it },
        ) {
            val screen = LocalCtScreen.current
            ChatPanel(
                session = session, onClose = { chatOpen = false },
                modifier = (if (screen.narrow) Modifier.fillMaxSize() else Modifier.fillMaxHeight().width(400.dp).padding(12.dp)).remoteLayer("the chat"),
            )
        }

        // One's own music to the room
        if (musicOpen) session.ownMusic?.let { m -> MusicOverlay(m, onClose = { musicOpen = false }) }

        // The custom renderer settings from the menu's Placebo… (SettingsRendering.kt)
        if (placebo) RendererDialog(onClose = { placebo = false })
        // A webcam big, over the game
        bigCam?.let { slot ->
            val mine = slot == room?.you
            val jpeg = if (mine) ownCam else cams[slot]
            val name = if (mine) "You" else room?.players?.firstOrNull { it.slot == slot }?.name.orEmpty()
            BigCam(jpeg, name, mirror = mine && keep.camFacing != "back", onClose = { bigCam = null })
        }
    }
}

internal fun modeText(mode: String?) = when (mode) {
    "together" -> "Together: everybody controls at once"
    "turns" -> "One at a time"
    "host" -> "Only the host plays: you watch"
    "each" -> "Each on their own controller"
    else -> ""
}

@Composable
private fun Centre(active: Boolean = true, content: @Composable () -> Unit) {
    // `active` false: under the stream menu, not a layer of the remote's until that closes (Remote.kt)
    Box(Modifier.fillMaxSize().background(Ct.ground.copy(alpha = 0.92f)).remoteLayer("a note", active), contentAlignment = Alignment.Center) {
        Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.padding(28.dp).width(440.dp)) { content() }
    }
}

/**
 * A friend's session's menu, as the desktop's stream menu for a guest: Playing at…, Go live, Back to
 * game and Leave along the top; the room at the side (Picture and sound, Control the computer, whose
 * turn, the players, one's own microphone, voices and webcam, the chat); sound, picture, quality,
 * the controller and the overlays in the dock.
 */
@Composable
internal fun GuestMenu(
    session: GuestSession, tv: Boolean, padInUse: Boolean, keep: net.gamernova.controltogether.Keep,
    fit: String, zoom: Float, onFit: (String) -> Unit, onZoom: (Float) -> Unit,
    touch: Boolean, onTouch: () -> Unit, showStats: Int, onStats: () -> Unit,
    lobbyOn: Boolean, onLobbyToggle: (() -> Unit)?,
    desktop: Boolean, onDesktop: (Boolean) -> Unit,
    onClose: () -> Unit, onLeave: () -> Unit, onTalk: (Boolean) -> Unit, onCamera: ((Boolean) -> Unit)?,
    onSettings: () -> Unit, onFriends: () -> Unit, onKeys: (() -> Unit)?,
    onDisplay: (() -> Unit)?, onArrange: (() -> Unit)?,
    onChat: () -> Unit, onPlacebo: () -> Unit, onOwnMusic: (() -> Unit)?,
    mouseAims: Boolean?, onMouseAims: ((Boolean) -> Unit)?,
    onReact: () -> Unit = {},
    onClip: () -> Unit = {},
) {
    val room by session.room.collectAsState()
    val stats by session.stats.collectAsState()
    val rejoin by session.rejoin.collectAsState()
    val pictureOn by session.pictureAndSound.collectAsState()
    val controllerOff by session.controllerOff.collectAsState()
    val r = room
    val talkOnly = r?.talkOnly == true
    val host = r?.hostName.orEmpty().ifBlank { "the host" }
    val s = stats
    val conn = Connection(
        text = if (rejoin.isNotEmpty()) "Reconnecting to $host…" else "Playing at $host",
        waiting = rejoin.isNotEmpty(),
        mbps = s?.let { it.kbps / 1000 }, loss = s?.loss?.takeIf { it >= 0 }, dropped = s?.dropped?.takeIf { it > 0 } ?: 0,
    )
    var volume by remember { mutableIntStateOf(keep.gameVolume) }
    val livePanel = rememberLivePanel()
    StreamMenu(
        onClose = onClose, exitText = "Leave", onExit = onLeave, cap = menuCap(tv, padInUse),
        connection = { m -> ConnectionPill(conn, m) { LiveBadge() } },
        extraExits = { GoLivePill(livePanel); ClipPill(onClip) },
        below = { LivePanel(livePanel) },
        madeBy = madeByLine(),
        panel = { GuestPanel(session, desktop, onDesktop, onTalk, onCamera, onSettings, onFriends, onChat, onOwnMusic, onReact) },
        dock = {
            if (!talkOnly) {
                VolumeGroup(volume) { v -> volume = v; keep.gameVolume = v; session.gameVolume = v / 100f }
                DockLine()
                if (pictureOn) {
                    PictureGroup(fit, zoom, onFit, onZoom)
                    // Which picture the host sends: Auto, its console's own, or a smaller one it makes
                    r?.picture?.let { pic ->
                        SmSegmented(listOf("Auto", if (pic.originalHeight > 0) "Original ${pic.originalHeight}p" else "Original",
                            if (pic.smallerHeight > 0) "Smaller ${pic.smallerHeight}p" else "Smaller"), pic.choice, height = 36.dp, fill = false) {
                            session.setPicture(it)
                        }
                    }
                    DockLine()
                    QualityGroup(onPlacebo)
                }
            }
            ControllerMenu(keep, onControllers = { SettingsNav.at("controllers"); onSettings() }, onKeys = onKeys,
                onCompanion = { SettingsNav.at("companion"); onSettings() })
            if (onDisplay != null) OverlaysMenu(onArrange, onDisplay)
            LiveDockMenus()
            if (talkOnly && onLobbyToggle != null) DockButton("people", if (lobbyOn) "Lobby" else "Plain view", checked = lobbyOn, onClick = onLobbyToggle)
            DockLine()
            if (!talkOnly) DockButton("gamepad", if (controllerOff) "Connect controller" else "Disconnect controller",
                tip = if (controllerOff) "Your controller is disconnected: the game gets nothing from it, and nobody sees it. Connect it again to play."
                else "Your controller stops playing and leaves everybody's display, until you connect it again.",
                checked = controllerOff) { session.setControllerOff(!controllerOff) }
            if (mouseAims != null && onMouseAims != null && !talkOnly)
                DockButton("keyboard", "Mouse aims", checked = mouseAims,
                    tip = if (mouseAims) "While you play, the mouse is caught and aims. This menu lets it go."
                    else "Aim with the mouse and walk with the keys, as in a game on a computer") { onMouseAims(!mouseAims) }
            // A game computer whose host lets friends switch it: Desktop Mode and back
            if (r != null && r.gcModeForGuests != 0)
                DockButton(if (r.gcModeForGuests == 1) "monitor" else "gamepad", if (r.gcModeForGuests == 1) "Desktop Mode" else "Game Mode",
                    enabled = r.gcSwitching == 0 || r.gcSwitching == 3) { session.switchMode(if (r.gcModeForGuests == 1) 2 else 1); onClose() }
            if (!tv && !talkOnly) DockButton(null, if (touch) "Hide touch" else "Touch controls", checked = touch, onClick = onTouch)
            if (pictureOn && !talkOnly) StatsButton(showStats, onStats)
            DockButton("sliders", tip = "Settings", onClick = onSettings)
        },
    )
}

/** The room at the side, for a guest (PlayTogetherBar.qml's order). */
@Composable
private fun ColumnScope.GuestPanel(
    session: GuestSession, desktop: Boolean, onDesktop: (Boolean) -> Unit,
    onTalk: (Boolean) -> Unit, onCamera: ((Boolean) -> Unit)?,
    onSettings: () -> Unit, onFriends: () -> Unit, onChat: () -> Unit, onOwnMusic: (() -> Unit)?,
    onReact: () -> Unit = {},
) {
    val room by session.room.collectAsState()
    val pictureOn by session.pictureAndSound.collectAsState()
    val blobs by session.blobs.collectAsState()
    val cams by session.cams.collectAsState()
    val ownCam by session.ownCam.collectAsState()
    val cameraOn by session.camera.collectAsState()
    val speaking by session.speaking.collectAsState()
    val mutedForMe by session.mutedForMe.collectAsState()
    val talking by session.talking.collectAsState()
    val muted by session.muted.collectAsState()
    val voice by session.voice.collectAsState()
    val voicesHeard by session.voicesHeard.collectAsState()
    val musicOn by session.musicOn.collectAsState()
    val music by session.music.collectAsState()
    val chat by session.chat.collectAsState()
    val marks by session.marks.collectAsState()
    val pending by session.pending.collectAsState()
    val context = androidx.compose.ui.platform.LocalContext.current
    val keep = remember { net.gamernova.controltogether.Keep(context) }
    val r = room ?: return
    val talkOnly = r.talkOnly
    val players = r.players
    PanelHeader(null, null, "Play Together",
        listOfNotNull(r.hostName.takeIf { it.isNotBlank() }?.let { "Hosted by $it" }, if (players.size == 1) "1 player" else "${players.size} players")
            .joinToString(" · "))
    if (!talkOnly)
        PanelSwitch("Picture and sound", if (pictureOn) "The game here too, as the host sends it" else "Controller only: your controller plays along, rumble too",
            pictureOn) { session.setPictureAndSound(it) }
    // Whether the host has shown that it made the invite (docs/host-proof.md)
    if (r.hostCheck.isNotEmpty()) Text(r.hostCheck, style = MaterialTheme.typography.bodySmall, color = Ct.textSoft, modifier = Modifier.padding(horizontal = 4.dp))
    // The host's computer takes a pointer: with only a TV's remote there is none (as "Its desktop" for one's own game computer)
    if (r.desktop && !LocalCtScreen.current.tv)
        PanelSwitch("Control the computer", if (desktop) "Your pointer and keys go to the host's computer. Its button at the top brings the menu."
            else "The host lets you use their computer: your pointer and keys go there", desktop) { onDesktop(it) }
    GuestWhoPlays(r, session)
    // The host lets us run its viewer queue for our stream (ViewerQueue.kt): Open shows the same screen as the host's
    if (r.runsQueue) ViewerQueueRow(r.queue)

    // The players, each a tile; one with a voice can be muted for us
    PanelLabel(if (players.size > 1) "Players · choose one for more" else "Players", Modifier.padding(top = 4.dp))
    var menuFor by remember { mutableStateOf<Int?>(null) }
    PlayerGrid(
        players.map { p ->
            val you = p.slot == r.you
            TileInfo(
                player = p, you = you,
                cam = if (you) (if (cameraOn) ownCam else null) else if (p.media and 4 != 0) cams[p.slot] else null,
                mirror = you && keep.camFacing != "back",
                talking = p.slot in speaking && p.slot !in mutedForMe,
                plays = p.host || (p.canControl && r.mode != "host"),
                voice = p.media and 1 != 0, muted = p.silenced || (p.media and 1 != 0 && p.media and 2 != 0),
                mutedHere = !you && p.slot in mutedForMe,
                keyMouse = p.keyMouse, menuOpen = menuFor == p.slot,
            )
        },
        blobs,
        onClick = { t -> if (t.you || !t.voice) null else ({ menuFor = t.player.slot }) },
        menu = { t ->
            SmMenu(menuFor == t.player.slot, { menuFor = null }) {
                val name = t.player.name.ifBlank { "Player ${t.player.slot + 1}" }
                SmEntry(if (t.mutedHere) "Hear $name again" else "Mute $name for me", icon = if (t.mutedHere) "headphones" else "speaker-off") {
                    session.muteForMe(t.player.slot, !t.mutedHere)
                    menuFor = null
                }
            }
        },
    )

    // One's own microphone, voices and webcam
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        if (!voice) OwnSwitch("headphones", "Join voice chat", modifier = Modifier.weight(2f)) { session.setVoice(true); onTalk(true) }
        else {
            val micOn = talking && !muted
            OwnSwitch(if (micOn) "mic" else "mic-off", if (micOn) "Mic on" else "Mic muted", if (micOn) SwitchTone.Plain else SwitchTone.Bad,
                Modifier.weight(1f)) { if (!talking) { session.mute(false); onTalk(true) } else session.mute(!muted) }
            OwnSwitch(if (voicesHeard) "headphones" else "speaker-off", if (voicesHeard) "Voices on" else "Voices off",
                if (voicesHeard) SwitchTone.Plain else SwitchTone.Bad, Modifier.weight(1f)) { session.setVoicesHeard(!voicesHeard) }
        }
        onCamera?.let { cam ->
            // The host does not pass our webcam on (a streamer's viewer queue, its player menu): off, and it says so
            if (room?.rights?.camera == false)
                OwnSwitch("camera", "Host turned it off", SwitchTone.Dim, Modifier.weight(1f)) {
                    android.widget.Toast.makeText(context, "The host has turned your webcam off.", android.widget.Toast.LENGTH_SHORT).show()
                }
            else OwnSwitch("camera", if (cameraOn) "Webcam on" else "Webcam off", if (cameraOn) SwitchTone.Good else SwitchTone.Plain, Modifier.weight(1f)) {
                cam(!cameraOn)
            }
        }
        if (voice) OwnSwitch("leave", "Leave voice", SwitchTone.Dim, Modifier.weight(1f)) { onTalk(false); session.setVoice(false) }
    }
    // Voice & webcam in Settings, Friends, the room's music
    val hostMusic = players.firstOrNull { it.host }?.let { it.media and 64 != 0 } == true || (music?.kind ?: 0) != 0
    ButtonRow(spacing = 8.dp) {
        // Emotes: the picker on the game picture (an emote at your name and over everybody's picture)
        PanelPill("React", "heart", onClick = onReact)
        PanelPill("Voice & webcam…", "sliders", onClick = { SettingsNav.at("voice"); onSettings() })
        PanelPill("Friends", "people", onClick = onFriends)
        if (hostMusic) PanelPill(if (musicOn) "Music on" else "Music off", if (musicOn) "music" else "speaker-off") {
            val on = !musicOn
            session.setMusicOn(on)
            keep.musicMuted = !on
        }
    }
    // What the room's music plays, and one's own where the host lets guests play theirs
    MusicCard(session, onOwnMusic = onOwnMusic)
    // The chat, its last messages and the field
    InlineChat(
        lines = chat, deleted = marks.deleted, pending = pending, unread = 0,
        openKeys = "", onOpenBig = onChat, onSend = { session.send(it) }, closed = room?.rights?.chat == false,
    )
}

/** One at a time, for a guest: whose turn, the clock, what comes next; ending one's turn and handing it on. */
@Composable
private fun GuestWhoPlays(r: RoomState, session: GuestSession) {
    val c = r.control ?: return
    if (r.mode != "turns" || c.policy == "pickup" || c.holder < 0) return
    val nameOf = { slot: Int -> if (slot == r.you) "You" else r.players.firstOrNull { it.slot == slot }?.name?.ifBlank { null } ?: "Player ${slot + 1}" }
    val youHold = c.holder == r.you
    var left by remember(c.leftMs, c.paused) { mutableStateOf(c.leftMs) }
    LaunchedEffect(c.leftMs, c.paused) {
        while (!c.paused && left > 0) { delay(1000); left = maxOf(0, left - 1000) }
    }
    PanelLabel("Who plays", Modifier.padding(top = 4.dp))
    Column(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Ct.brandFrom.copy(alpha = 0.10f))
            .border(1.dp, Ct.brandFrom.copy(alpha = 0.45f), RoundedCornerShape(14.dp)).padding(14.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(if (c.policy == "turns") (if (youHold) "Your turn" else "${nameOf(c.holder)}'s turn") else if (youHold) "You play" else "${nameOf(c.holder)} plays",
                color = Ct.text, fontSize = 17.sp, fontWeight = androidx.compose.ui.text.font.FontWeight.ExtraBold, maxLines = 1,
                overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
            if (c.policy == "turns" && c.turnMs > 0)
                Text("%d:%02d".format(left / 60000, left / 1000 % 60), fontFamily = androidx.compose.ui.text.font.FontFamily.Monospace,
                    fontWeight = androidx.compose.ui.text.font.FontWeight.ExtraBold, fontSize = 20.sp,
                    color = if (c.paused) Ct.wait else if (left <= 30000) Ct.bad else Ct.focus)
        }
        Text(
            when {
                c.policy == "turns" && c.paused -> "Paused: the clock stands still."
                c.policy == "turns" && c.next == r.you && c.turnMs > 0 && left <= 30000 -> "You are next: get ready!"
                c.policy == "turns" && c.next == r.you -> "You are next."
                c.policy == "turns" && c.next >= 0 -> "Next: ${nameOf(c.next)}"
                youHold && c.mayPass -> "Hand the controller to:"
                else -> "The host decides who plays."
            },
            color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(top = 4.dp),
        )
        if (youHold) ButtonRow(Modifier.padding(top = 10.dp), spacing = 6.dp) {
            if (c.mayPass) r.players.filter { it.slot != r.you && (it.canControl || it.host) }.take(4).forEach { p ->
                PanelPill(p.name.ifBlank { "Player ${p.slot + 1}" }, "forward") { session.passControl(p.slot) }
            }
            if (c.policy == "turns") PanelPill("End my turn", "skip") { session.endTurn() }
        }
    }
}

/** A webcam filling the screen over the game; a tap closes it. */
@Composable
private fun BigCam(jpeg: ByteArray?, name: String, mirror: Boolean, onClose: () -> Unit) {
    val image = rememberPicture(jpeg, 1080.dp)
    Box(
        Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.92f))
            .tapToClose(onClose)
            .remoteLayer("a webcam"),
        contentAlignment = Alignment.Center,
    ) {
        // Something for a TV's remote to be on (it stayed on the tiles behind, unseen): OK closes it, as a tap
        Box(Modifier.fillMaxSize().clickable(interactionSource = remember { MutableInteractionSource() }, indication = null,
            onClickLabel = "Close", onClick = onClose))
        if (image != null)
            Image(image, contentDescription = name, contentScale = ContentScale.Fit,
                modifier = Modifier.fillMaxSize().padding(16.dp).graphicsLayer { if (mirror) scaleX = -1f })
        Text(name, style = MaterialTheme.typography.titleSmall, color = Color.White,
            modifier = Modifier.align(Alignment.BottomStart).padding(24.dp).clip(RoundedCornerShape(8.dp))
                .background(Color.Black.copy(alpha = 0.5f)).padding(horizontal = 10.dp, vertical = 4.dp))
    }
}

/**
 * The notes a player gets about their turn (One at a time), as the page's and the desktop's: "your
 * turn" when it comes, and half a minute before it does, once for each turn of somebody else; not
 * for the first state after joining.
 */
private class TurnNotes {
    private var heldBefore: Boolean? = null
    private var warnedAfter = -2

    /** What to say now (text and sound), and when to look again for the half-minute note (-1: not needed). */
    fun update(r: RoomState, now: Long): Pair<List<Pair<String, Int>>, Long> {
        val c = r.control
        if (c == null) {
            heldBefore = null
            return emptyList<Pair<String, Int>>() to -1L
        }
        val say = mutableListOf<Pair<String, Int>>()
        val one = r.mode == "turns" && c.policy != "pickup"
        val holds = one && c.holder == r.you
        if (holds && heldBefore == false)
            say += (if (c.policy == "turns") "Your turn: the controller is yours now." else "You have the controller now.") to GuestNative.SOUND_TURN_NOW
        heldBefore = holds
        var wait = -1L
        if (one && c.policy == "turns" && c.next == r.you && !holds && c.turnMs > 0 && !c.paused && warnedAfter != c.holder) {
            val left = c.leftMs - (now - r.receivedMs)
            if (left in 1..TURN_NOTICE_MS) {
                warnedAfter = c.holder
                say += "Your turn in half a minute: get ready." to GuestNative.SOUND_TURN_SOON
            } else if (left > 0) wait = left - TURN_NOTICE_MS
        }
        return say to wait
    }

    companion object {
        const val TURN_NOTICE_MS = 30_000L
    }
}
