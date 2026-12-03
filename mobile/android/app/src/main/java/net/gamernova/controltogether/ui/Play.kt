// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.background
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.wrapContentSize
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.delay
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.PadState
import net.gamernova.controltogether.Phase
import net.gamernova.controltogether.Player

/**
 * In a friend's session: the game fills the screen; joining, waiting to be let in and the end are
 * said over it. The menu (Back on a remote or controller, a tap on a phone) has the players, the
 * chat, the touch controls and Leave.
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
) {
    val cameraOn by session.camera.collectAsState()
    val phase by session.phase.collectAsState()
    val talking by session.talking.collectAsState()
    val muted by session.muted.collectAsState()
    val room by session.room.collectAsState()
    val chat by session.chat.collectAsState()
    val stats by session.stats.collectAsState()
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

    BackHandler {
        when {
            musicOpen -> musicOpen = false
            chatOpen -> chatOpen = false
            menu -> menu = false
            phase !is Phase.Playing -> onLeave()
            else -> menu = true
        }
    }

    LaunchedEffect(menu, chatOpen, musicOpen) { onFront(menu || chatOpen || musicOpen) }
    // General › Stream menu on the controller: its buttons held together open and close the menu
    val menuAsked by net.gamernova.controltogether.StreamMenu.asked.collectAsState()
    var menuSeen by remember { mutableStateOf(menuAsked) }
    LaunchedEffect(menuAsked) {
        if (menuAsked != menuSeen) {
            menuSeen = menuAsked
            if (phase is Phase.Playing && !chatOpen && !musicOpen) menu = !menu
        }
    }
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

    val ratio = room?.let { if (it.width > 0 && it.height > 0) it.width.toFloat() / it.height else null } ?: (16f / 9f)
    val playstation = room?.let { it.source == 0 } ?: true // a console; a computer's game has Xbox buttons

    // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, SettingsMore.kt)
    Box(Modifier.fillMaxSize().background(Color.Black).gamePointer(phase is Phase.Playing && !menu && !chatOpen && !musicOpen)) {
        // The picture, as large as it fits, never stretched
        AndroidView(
            factory = { context ->
                SurfaceView(context).apply {
                    net.gamernova.controltogether.GamePicture.prepare(this) // the decoder and colours chosen (GamePicture.kt)
                    holder.addCallback(object : SurfaceHolder.Callback {
                        override fun surfaceCreated(h: SurfaceHolder) = session.setSurface(h.surface)
                        override fun surfaceChanged(h: SurfaceHolder, format: Int, width: Int, height: Int) {}
                        override fun surfaceDestroyed(h: SurfaceHolder) = session.surfaceGone(h.surface)
                    })
                }
            },
            modifier = Modifier.fillMaxSize().wrapContentSize(Alignment.Center).aspectRatio(ratio),
        )

        if (desktop && room?.desktop == true) {
            DesktopLayer(ratio, send = { b, x, y, w, keys -> session.keyMouse(b, 0, 0, w, keys, true, x, y) }, onDone = { desktop = false })
        }

        // A tap on the picture opens the menu (phones and tablets)
        if (!tv && phase is Phase.Playing && !(touch && !padInUse) && !desktop) {
            Box(Modifier.fillMaxSize().clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { menu = !menu })
        }

        if (phase is Phase.Playing && touch && !padInUse && !tv && !desktop) {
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
                    when (p.reason) {
                        Native.END_REMOVED -> "The host took you out of the session"
                        Native.END_LOST -> "The connection was lost"
                        Native.END_HOST_RECONNECTING -> "The host is getting the console back"
                        else -> "The session has ended"
                    },
                    style = MaterialTheme.typography.headlineSmall, textAlign = TextAlign.Center,
                )
                if (p.reason == Native.END_HOST_RECONNECTING || p.reason == Native.END_LOST)
                    Text("Join again in a moment.", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
                Spacer(Modifier.size(18.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    if (p.reason != Native.END_REMOVED) CtButton("Join again", onClick = onAgain)
                    CtButton("Back", primary = p.reason == Native.END_REMOVED, onClick = onLeave)
                }
            }
            Phase.Playing -> {}
        }

        if (phase is Phase.Playing && room?.asleep == true) {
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
            WebcamTiles(session, Modifier.align(Alignment.TopEnd).padding(top = 12.dp, end = 12.dp))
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

        toast?.let {
            Text(
                it, color = Ct.text, style = MaterialTheme.typography.bodyMedium.copy(color = Ct.text), maxLines = 2, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.align(Alignment.TopCenter).padding(top = 14.dp).clip(RoundedCornerShape(12.dp))
                    .background(Ct.popup).border(1.dp, Ct.lineStrong, RoundedCornerShape(12.dp)).padding(horizontal = 14.dp, vertical = 8.dp),
            )
        }

        // The menu
        AnimatedVisibility(menu && phase is Phase.Playing, enter = fadeIn(), exit = fadeOut()) {
            Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.55f)).clickable(
                interactionSource = remember { MutableInteractionSource() }, indication = null) { menu = false }) {
                Column(
                    Modifier.align(Alignment.Center).width(440.dp).padding(vertical = 12.dp)
                        .verticalScroll(androidx.compose.foundation.rememberScrollState()).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                        .border(1.dp, Ct.lineStrong, RoundedCornerShape(22.dp)).padding(20.dp),
                ) {
                    Text(room?.hostName?.let { "$it's session" } ?: "Session", style = MaterialTheme.typography.headlineSmall)
                    Text(modeText(room?.mode), style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 2.dp, bottom = 12.dp))
                    room?.players?.forEach { PlayerRow(it, it.slot == room?.you, session) }
                    room?.let { r -> RoomActions(r, session) }
                    MusicCard(session, onOwnMusic = session.ownMusic?.let { { menu = false; musicOpen = true } })
                    Spacer(Modifier.size(14.dp))
                    ButtonRow {
                        CtButton("Chat", onClick = { chatOpen = true; menu = false })
                        CtButton("Friends", primary = false, onClick = { menu = false; onFriends() })
                        onDisplay?.let { d -> CtButton("Overlays", primary = false, onClick = { menu = false; d() }) }
                        if (room?.desktop == true) CtButton("Remote desktop", primary = false, onClick = { menu = false; desktop = true })
                        if (!tv) CtButton(if (touch) "Hide touch" else "Touch controls", primary = false, onClick = { touch = !touch })
                        CtButton(when (showStats) { 0 -> "Stats"; 1 -> "Every number"; else -> "Hide stats" }, primary = false,
                            onClick = { showStats = (showStats + 1) % 3; keep.statsLevel = showStats })
                    }
                    Spacer(Modifier.size(10.dp))
                    ButtonRow {
                        CtButton(if (talking) "Stop talking" else "Talk", primary = !talking, onClick = { onTalk(!talking) })
                        if (talking) CtButton(if (muted) "Unmute" else "Mute", primary = false, onClick = { session.mute(!muted) })
                        onCamera?.let { cam -> CtButton(if (cameraOn) "Camera off" else "Camera", primary = false, onClick = { cam(!cameraOn) }) }
                    }
                    LiveMenuSection(close = { menu = false })
                    Spacer(Modifier.size(10.dp))
                    ButtonRow {
                        CtButton("Back to the game", primary = false, onClick = { menu = false })
                        CtButton("Settings", primary = false, onClick = { menu = false; onSettings() })
                        CtButton("Leave", primary = false, onClick = onLeave)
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

/**
 * What a player may do in the menu, as the desktop's stream menu: which picture, ending or passing
 * on a turn, and a game computer's Game Mode or desktop where the host lets guests.
 */
@Composable
internal fun RoomActions(room: net.gamernova.controltogether.RoomState, session: GuestSession) {
    val pad = androidx.compose.foundation.layout.PaddingValues(horizontal = 14.dp, vertical = 8.dp)
    room.picture?.let { pic ->
        Text("Picture", style = MaterialTheme.typography.labelMedium, color = Ct.heading, modifier = Modifier.padding(top = 12.dp, bottom = 6.dp))
        ButtonRow(spacing = 6.dp) {
            listOf(0 to "Auto", 1 to (if (pic.originalHeight > 0) "Original ${pic.originalHeight}p" else "Original"),
                2 to (if (pic.smallerHeight > 0) "Smaller ${pic.smallerHeight}p" else "Smaller")).forEach { (choice, label) ->
                CtButton(label, primary = pic.choice == choice, onClick = { session.setPicture(choice) }, padding = pad)
            }
        }
    }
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
