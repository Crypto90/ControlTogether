// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.BitmapFactory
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
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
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
import androidx.compose.ui.graphics.asImageBitmap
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
}

/** The Just talk lobby's note: how its menu opens. */
const val LOBBY_NOTE = "No game is shared · tap the room for the menu"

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
    /** Leaving with the host's console put to rest, where our player may (the last one out); null: never asked. */
    onLeaveRest: (() -> Unit)? = null,
    /** Keyboard & mouse (the keys page); null where it is not offered. */
    onKeys: (() -> Unit)? = null,
    /** Just talk: the lobby (true) or the plain view, on the display on the game picture. */
    onLobby: ((Boolean) -> Unit)? = null,
    /** What the activity asks of this screen. */
    requests: PlayRequests? = null,
) {
    val cameraOn by session.camera.collectAsState()
    val phase by session.phase.collectAsState()
    val talking by session.talking.collectAsState()
    val muted by session.muted.collectAsState()
    val voice by session.voice.collectAsState()
    val voicesHeard by session.voicesHeard.collectAsState()
    val musicOn by session.musicOn.collectAsState()
    val pictureOn by session.pictureAndSound.collectAsState()
    val controllerOff by session.controllerOff.collectAsState()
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
    var showStats by remember { mutableStateOf(keep.statsLevel) }
    /** One's own music to the room: its player over the game. */
    var musicOpen by remember { mutableStateOf(false) }
    var touch by remember { mutableStateOf(!tv) }
    var lastSeen by remember { mutableStateOf(0) }
    var toast by remember { mutableStateOf<String?>(null) }
    /** The picture on this screen (kept): how it fills it, the zoom, the quality, smoother motion. */
    var fit by remember { mutableStateOf(keep.pictureFit) }
    var zoom by remember { mutableFloatStateOf(keep.pictureZoom) }
    var quality by remember { mutableIntStateOf(keep.videoQuality) }
    var smooth by remember { mutableIntStateOf(keep.smoothMotion) }
    var blendWith by remember { mutableIntStateOf(keep.blendWith) }
    var lobbyOn by remember { mutableStateOf(keep.lobby) }
    /** Leave asks first whether the host's console goes to rest (Ask me, and we are the last one out). */
    var leaveAsk by remember { mutableStateOf(false) }
    /** A webcam big, over the game (its slot), until tapped. */
    var bigCam by remember { mutableStateOf<Int?>(null) }
    /** "Your turn" and the half-minute before it. */
    var turnNote by remember { mutableStateOf<String?>(null) }
    val turnNotes = remember { TurnNotes() }
    val talkOnly = room?.talkOnly == true

    /** Leave in the menu: Closing the stream says whether the host's console goes to rest, where our player may. */
    fun leave() {
        val rest = onLeaveRest
        val action = keep.closeAction
        if (rest == null || phase !is Phase.Playing || room?.me?.maySleep != true || action == 0) return onLeave()
        if (action == 1) rest() else { menu = false; leaveAsk = true }
    }

    BackHandler {
        when {
            bigCam != null -> bigCam = null
            leaveAsk -> leaveAsk = false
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
            if (rq.menuToggle != seen[0]) { seen[0] = rq.menuToggle; if (phase is Phase.Playing) menu = !menu }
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
        LaunchedEffect(rq.settings) {
            quality = keep.videoQuality
            smooth = keep.smoothMotion
            blendWith = keep.blendWith
        }
    }

    LaunchedEffect(menu, chatOpen, musicOpen, leaveAsk, bigCam) { onFront(menu || chatOpen || musicOpen || leaveAsk || bigCam != null) }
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
    val touchShown = phase is Phase.Playing && touch && !padInUse && !tv && !desktop && !talkOnly

    // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, SettingsMore.kt)
    Box(Modifier.fillMaxSize().background(Color.Black).gamePointer(phase is Phase.Playing && !menu && !chatOpen && !musicOpen)) {
        // The picture: fitted, zoomed or stretched, at the quality chosen (GameVideo decides how it is
        // drawn; its views take the decoder and colours chosen, GamePicture.kt)
        GameVideo(session, fit, zoom, quality, smooth, Modifier.fillMaxSize(), blend = blendWith)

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
            Box(
                Modifier.align(Alignment.TopCenter).padding(top = 64.dp).size(44.dp).clip(CircleShape)
                    .background(Color.White.copy(alpha = 0.12f)).clickable { menu = true },
                contentAlignment = Alignment.Center,
            ) { Text("☰", color = Color.White, fontSize = 18.sp) }
        }

        // Joining, waiting, the end
        when (val p = phase) {
            Phase.Connecting -> Centre {
                CircularProgressIndicator(color = Ct.focus)
                Spacer(Modifier.size(16.dp))
                Text("Joining…", style = MaterialTheme.typography.titleMedium)
                Text("Looking for your friend's session", style = MaterialTheme.typography.bodyMedium)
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
                Text(p.why, style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center, modifier = Modifier.padding(top = 6.dp))
                Spacer(Modifier.size(18.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    CtButton("Try again", onClick = onAgain)
                    CtButton("Back", primary = false, onClick = onLeave)
                }
            }
            is Phase.Ended -> Centre {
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
        if (phase is Phase.Playing && rejoin.isNotEmpty()) {
            Centre {
                CircularProgressIndicator(color = Ct.wait)
                Spacer(Modifier.size(16.dp))
                Text(
                    if (rejoin == "host") "The host lost its console — waiting for it to come back…" else "Connection to the host lost — reconnecting…",
                    style = MaterialTheme.typography.titleMedium, textAlign = TextAlign.Center,
                )
                Spacer(Modifier.size(18.dp))
                CtButton("Leave", primary = false, onClick = onLeave)
            }
        }

        if (phase is Phase.Playing && rejoin.isEmpty() && room?.asleep == true) {
            Centre {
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
            PlayNotes(session)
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

        // The menu
        AnimatedVisibility(menu && phase is Phase.Playing, enter = fadeIn(), exit = fadeOut()) {
            Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.55f)).clickable(
                interactionSource = remember { MutableInteractionSource() }, indication = null) { menu = false }) {
                Column(
                    Modifier.align(Alignment.Center).width(440.dp).padding(vertical = 12.dp)
                        .verticalScroll(androidx.compose.foundation.rememberScrollState()).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                        .border(1.dp, Ct.lineStrong, RoundedCornerShape(22.dp))
                        // Taps on the card stay on it
                        .pointerInput(Unit) { detectTapGestures { } }
                        .padding(20.dp),
                ) {
                    val pad = PaddingValues(horizontal = 14.dp, vertical = 8.dp)
                    Text(room?.hostName?.let { "$it's session" } ?: "Session", style = MaterialTheme.typography.headlineSmall)
                    Text(modeText(room?.mode), style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 2.dp, bottom = 12.dp))
                    room?.players?.forEach { PlayerRow(it, it.slot == room?.you, session) }

                    // One's own microphone, voices and webcam, as the desktop's stream menu
                    MenuLabel("Voice chat")
                    ButtonRow(spacing = 6.dp) {
                        if (!voice) {
                            CtButton("Join voice chat", onClick = { session.setVoice(true); onTalk(true) }, padding = pad)
                        } else {
                            val micOn = talking && !muted
                            CtButton(if (micOn) "Mic on" else "Mic muted", primary = false, padding = pad, onClick = {
                                if (!talking) { session.mute(false); onTalk(true) } else session.mute(!muted)
                            })
                            CtButton(if (voicesHeard) "Voices on" else "Voices off", primary = false, onClick = { session.setVoicesHeard(!voicesHeard) }, padding = pad)
                        }
                        onCamera?.let { cam -> CtButton(if (cameraOn) "Webcam on" else "Webcam off", primary = false, onClick = { cam(!cameraOn) }, padding = pad) }
                        if (voice) CtButton("Leave voice", primary = false, onClick = { onTalk(false); session.setVoice(false) }, padding = pad)
                    }
                    // The rest of voice and webcam is in Settings, as the desktop's; the room's music for us; the controllers and keys
                    val hostMusic = room?.players?.firstOrNull { it.host }?.let { it.media and 64 != 0 } == true
                    ButtonRow(Modifier.padding(top = 8.dp), spacing = 6.dp) {
                        CtButton("Voice & webcam…", primary = false, onClick = { menu = false; onSettings() }, padding = pad)
                        if (hostMusic) CtButton(if (musicOn) "Music on" else "Music off", primary = false, padding = pad, onClick = {
                            val on = !musicOn
                            session.setMusicOn(on)
                            keep.musicMuted = !on
                        })
                        CtButton("Controllers…", primary = false, onClick = { menu = false; onSettings() }, padding = pad)
                        onKeys?.let { k -> CtButton("Keyboard & mouse…", primary = false, onClick = { menu = false; k() }, padding = pad) }
                        if (talkOnly && onLobby != null) CtButton(if (lobbyOn) "Plain view" else "Lobby", primary = false, padding = pad, onClick = {
                            lobbyOn = !lobbyOn
                            keep.lobby = lobbyOn
                            onLobby(lobbyOn)
                        })
                    }

                    if (!talkOnly) {
                        // A guest decides here, any time, whether picture and sound come to this device
                        Row(Modifier.fillMaxWidth().padding(top = 14.dp), verticalAlignment = Alignment.CenterVertically) {
                            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                                Text("Picture and sound", style = MaterialTheme.typography.titleSmall)
                                Text(if (pictureOn) "The game here too, as the host sends it" else "Controller only: your controller plays along, rumble too",
                                    style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
                            }
                            Switch(
                                checked = pictureOn, onCheckedChange = { session.setPictureAndSound(it) },
                                colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                            )
                        }
                        if (pictureOn) room?.let { r ->
                            PictureMenu(r, session, fit, zoom, quality, smooth,
                                onFit = { fit = it; keep.pictureFit = it },
                                onZoom = { zoom = it; keep.pictureZoom = it },
                                onQuality = { quality = it; keep.videoQuality = it },
                                onSmooth = { smooth = it; keep.smoothMotion = it })
                        }
                    }
                    room?.let { r -> RoomActions(r, session) }

                    // The controller: the game gets nothing from it while it is disconnected
                    MenuLabel("Controller")
                    CtButton(if (controllerOff) "Connect controller" else "Disconnect controller", primary = controllerOff,
                        onClick = { session.setControllerOff(!controllerOff) }, padding = pad)
                    Text(
                        if (controllerOff) "Your controller is disconnected: the game gets nothing from it, and nobody sees it. Connect it again to play."
                        else "Your controller stops playing and leaves everybody's display, until you connect it again.",
                        style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp),
                    )

                    MusicCard(session, onOwnMusic = session.ownMusic?.let { { menu = false; musicOpen = true } })
                    Spacer(Modifier.size(14.dp))
                    ButtonRow {
                        CtButton("Chat", onClick = { chatOpen = true; menu = false })
                        CtButton("Friends", primary = false, onClick = { menu = false; onFriends() })
                        onDisplay?.let { d -> CtButton("Overlays", primary = false, onClick = { menu = false; d() }) }
                        if (room?.desktop == true) CtButton("Remote desktop", primary = false, onClick = { menu = false; desktop = true })
                        if (!tv && !talkOnly) CtButton(if (touch) "Hide touch" else "Touch controls", primary = false, onClick = { touch = !touch })
                        CtButton(when (showStats) { 0 -> "Stats"; 1 -> "Every number"; else -> "Hide stats" }, primary = false,
                            onClick = { showStats = (showStats + 1) % 3; keep.statsLevel = showStats })
                    }
                    Spacer(Modifier.size(10.dp))
                    ButtonRow {
                        CtButton("Back to the game", primary = false, onClick = { menu = false })
                        CtButton("Settings", primary = false, onClick = { menu = false; onSettings() })
                        CtButton("Leave", primary = false, onClick = { leave() })
                    }
                }
            }
        }

        // The chat, at the side
        AnimatedVisibility(
            chatOpen, modifier = Modifier.align(Alignment.CenterEnd),
            enter = slideInHorizontally { it }, exit = slideOutHorizontally { it },
        ) {
            ChatPanel(session = session, onClose = { chatOpen = false })
        }

        // One's own music to the room
        if (musicOpen) session.ownMusic?.let { m -> MusicOverlay(m, onClose = { musicOpen = false }) }

        // A webcam big, over the game
        bigCam?.let { slot ->
            val mine = slot == room?.you
            val jpeg = if (mine) ownCam else cams[slot]
            val name = if (mine) "You" else room?.players?.firstOrNull { it.slot == slot }?.name.orEmpty()
            BigCam(jpeg, name, mirror = mine && keep.camFacing != "back", onClose = { bigCam = null })
        }

        // Leaving: whether the host's console goes to rest, as the desktop's question
        val rest = onLeaveRest
        if (leaveAsk && rest != null) room?.let { r ->
            LeaveDialog(r, onRest = { leaveAsk = false; rest() }, onLeave = { leaveAsk = false; onLeave() }, onStay = { leaveAsk = false })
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
private fun Centre(content: @Composable () -> Unit) {
    Box(Modifier.fillMaxSize().background(Ct.ground.copy(alpha = 0.92f)), contentAlignment = Alignment.Center) {
        Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.padding(28.dp).width(440.dp)) { content() }
    }
}

@Composable
private fun MenuLabel(text: String) {
    Text(text, style = MaterialTheme.typography.labelMedium, color = Ct.heading, modifier = Modifier.padding(top = 14.dp, bottom = 6.dp))
}

/**
 * The picture in the menu, as the desktop's stream menu: which one comes (the host's original or
 * smaller one), how it fills the screen (Fit keeps its shape, Zoom past the edges, Stretch fills),
 * its quality and smoother motion.
 */
@Composable
private fun PictureMenu(
    room: RoomState, session: GuestSession, fit: String, zoom: Float, quality: Int, smooth: Int,
    onFit: (String) -> Unit, onZoom: (Float) -> Unit, onQuality: (Int) -> Unit, onSmooth: (Int) -> Unit,
) {
    val pad = PaddingValues(horizontal = 14.dp, vertical = 8.dp)
    MenuLabel("Picture")
    room.picture?.let { pic ->
        ButtonRow(Modifier.padding(bottom = 8.dp), spacing = 6.dp) {
            listOf(0 to "Auto", 1 to (if (pic.originalHeight > 0) "Original ${pic.originalHeight}p" else "Original"),
                2 to (if (pic.smallerHeight > 0) "Smaller ${pic.smallerHeight}p" else "Smaller")).forEach { (choice, label) ->
                CtButton(label, primary = pic.choice == choice, onClick = { session.setPicture(choice) }, padding = pad)
            }
        }
    }
    ButtonRow(spacing = 6.dp) {
        listOf("fit" to "Fit", "zoom" to "Zoom", "stretch" to "Stretch").forEach { (mode, label) ->
            CtButton(label, primary = fit == mode, onClick = { onFit(mode) }, padding = pad)
        }
    }
    if (fit == "zoom") {
        Row(Modifier.fillMaxWidth().padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            CtButton("−", primary = false, enabled = zoom > -1f, onClick = { onZoom(stepZoom(zoom - 0.1f)) }, padding = pad)
            val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised)
            Slider(
                value = zoom, onValueChange = { onZoom(stepZoom(it)) }, valueRange = -1f..4f, colors = colors,
                modifier = Modifier.weight(1f).padding(horizontal = 8.dp),
            )
            CtButton("+", primary = false, enabled = zoom < 4f, onClick = { onZoom(stepZoom(zoom + 0.1f)) }, padding = pad)
        }
        Text(
            if (zoom <= -1f + 0.001f) "No black bars" else "%.2f ×".format(if (zoom >= 0f) zoom + 1f else zoom),
            style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft, modifier = Modifier.padding(top = 2.dp),
        )
    }
    Text("Quality", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 12.dp, bottom = 6.dp))
    ButtonRow(spacing = 6.dp) {
        listOf(0 to "Default", 1 to "High quality", 2 to "HQ + spatial").forEach { (q, label) ->
            CtButton(label, primary = quality == q, onClick = { onQuality(q) }, padding = pad)
        }
    }
    Text("Smoother motion", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 12.dp, bottom = 6.dp))
    ButtonRow(spacing = 6.dp) {
        listOf(0 to "Off", 1 to "Blend pictures").forEach { (s, label) ->
            CtButton(label, primary = smooth == s, onClick = { onSmooth(s) }, padding = pad)
        }
    }
    Text(if (smooth == 1) "Softer motion, almost no delay" else "Every picture as it comes, no delay",
        style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
}

/** The zoom in steps of 0.01, from -1 ("No black bars") to 4. */
private fun stepZoom(z: Float): Float = ((z * 100f).roundToInt() / 100f).coerceIn(-1f, 4f)

/**
 * What a player may do in the menu, as the desktop's stream menu: ending or passing on a turn, and
 * a game computer's Game Mode or desktop where the host lets guests.
 */
@Composable
internal fun RoomActions(room: RoomState, session: GuestSession) {
    val pad = PaddingValues(horizontal = 14.dp, vertical = 8.dp)
    val c = room.control
    if (c != null && c.holder == room.you && room.mode == "turns") {
        ButtonRow(Modifier.padding(top = 12.dp), spacing = 6.dp) {
            if (c.policy == "turns") CtButton("End my turn", primary = false, onClick = { session.endTurn() }, padding = pad)
            if (c.mayPass) room.players.filter { it.slot != room.you && (it.canControl || it.host) }.take(3).forEach { p ->
                CtButton("Pass to ${p.name}", primary = false, onClick = { session.passControl(p.slot) }, padding = pad)
            }
        }
    }
    if (room.gcModeForGuests != 0) {
        ButtonRow(Modifier.padding(top = 12.dp), spacing = 6.dp) {
            CtButton("Game Mode", primary = room.gcModeForGuests == 1, onClick = { session.switchMode(1) }, padding = pad)
            CtButton("Desktop Mode", primary = room.gcModeForGuests == 2, onClick = { session.switchMode(2) }, padding = pad)
        }
    }
}

/**
 * Leaving where our player may put the host's console to rest (the last one out), as the desktop's
 * question: Rest mode, or leave it on; a tap outside keeps playing.
 */
@Composable
private fun LeaveDialog(room: RoomState, onRest: () -> Unit, onLeave: () -> Unit, onStay: () -> Unit) {
    val host = room.hostName
    val alone = room.players.none { !it.host && it.slot != room.you }
    Box(
        Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.6f))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { onStay() },
        contentAlignment = Alignment.Center,
    ) {
        Column(
            Modifier.width(420.dp).padding(16.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                .border(1.dp, Ct.lineStrong, RoundedCornerShape(22.dp))
                .pointerInput(Unit) { detectTapGestures { } }
                .padding(22.dp),
        ) {
            Text((if (host.isNotBlank()) "Leaving $host’s room" else "Leaving the room").uppercase(),
                style = MaterialTheme.typography.labelMedium, color = Ct.heading)
            Text(if (host.isNotBlank()) "Put $host’s console into rest mode?" else "Put the host’s console into rest mode?",
                style = MaterialTheme.typography.headlineSmall, modifier = Modifier.padding(top = 6.dp))
            Text(
                if (alone) "You’re the last one here. Rest mode ends the session for ${host.ifBlank { "the host" }} too."
                else "That ends the session for everybody in the room. Just leave, and the others play on without you.",
                style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 8.dp),
            )
            ButtonRow(Modifier.padding(top = 18.dp)) {
                CtButton("Rest mode", onClick = onRest)
                CtButton(if (alone) "Leave it on" else "Just leave", primary = false, onClick = onLeave)
            }
        }
    }
}

/** A webcam filling the screen over the game; a tap closes it. */
@Composable
private fun BigCam(jpeg: ByteArray?, name: String, mirror: Boolean, onClose: () -> Unit) {
    val image = remember(jpeg) { jpeg?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    Box(
        Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.92f))
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { onClose() },
        contentAlignment = Alignment.Center,
    ) {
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
