// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.OnBackPressedCallback
import androidx.activity.compose.LocalOnBackPressedDispatcherOwner
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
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
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.ConsoleSession
import net.gamernova.controltogether.FoundConsole
import net.gamernova.controltogether.FoundGameComputer
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.MyConsole
import net.gamernova.controltogether.MyGameComputer
import net.gamernova.controltogether.Phase
import net.gamernova.controltogether.R
import net.gamernova.controltogether.Recent

/*
 * The second built-in screen of a dual-screen handheld (the AYN Thor: about 640 x 360 on top, 413 x 360
 * below), like the lower screen of a handheld console: the game on one, everything around it on the
 * other, in the desktop's look. A friend's session: who plays, the chat, voice, the menu, Friends and
 * Settings without covering the game. One's own console or game computer: the same around it, its room
 * while it is shared. Sharing this device: the room, and the app onto this screen. Nothing playing:
 * one's consoles, recent sessions and how to start. Swap screens wherever there is a game.
 */

/** The companion's toolbar: round icon buttons, the voice's lit while it talks, the news on Friends. */
@Composable
private fun Tool(icon: String, label: String, on: Boolean = false, badge: Int = 0, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(14.dp)
    Box {
        Box(
            Modifier.remoteReturn().size(44.dp).clip(shape)
                .background(if (on) Ct.buttonFrom.copy(alpha = 0.85f) else if (focused) Ct.raised else Color.White.copy(alpha = 0.05f))
                .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.09f), shape)
                .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClickLabel = label, onClick = onClick),
            contentAlignment = Alignment.Center,
        ) { CtIcon(icon, Modifier.size(20.dp)) }
        if (badge > 0)
            Text(if (badge > 99) "99+" else "$badge", color = Color.White, fontFamily = Jakarta, fontSize = 10.sp, fontWeight = FontWeight.Bold,
                modifier = Modifier.align(Alignment.TopEnd).padding(top = 0.dp).clip(RoundedCornerShape(999.dp)).background(Ct.brandTo)
                    .padding(horizontal = 5.dp, vertical = 1.dp))
    }
}

/** The desktop's red pill that ends: "Leave" for a guest, "End session" on one's own console. */
@Composable
private fun EndPill(text: String, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    Row(
        Modifier.remoteReturn().height(38.dp).clip(shape)
            .background(Brush.horizontalGradient(listOf(Ct.bad, Color(0xFFC92D5B))))
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 14.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        CtIcon("leave", Modifier.size(15.dp))
        Spacer(Modifier.width(7.dp))
        Text(text, color = Color.White, fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1)
    }
}

/** The ground of the lower screen and its head: what plays, its line, the red pill; the toolbar under them. */
@Composable
private fun CompanionFrame(
    title: String,
    line: String,
    end: Pair<String, () -> Unit>?,
    tools: @Composable androidx.compose.foundation.layout.RowScope.() -> Unit,
    modifier: Modifier = Modifier,
    content: @Composable ColumnScope.() -> Unit,
) {
    // A short screen (the AYN Thor's lower one, 360 dp high): tighter, for the chat's sake
    val short = LocalCtScreen.current.short
    Column(
        modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Ct.ground, Ct.field))).statusBarsPadding()
            .padding(horizontal = 14.dp, vertical = if (short) 8.dp else 12.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text(title, color = Ct.text, fontFamily = Jakarta, fontSize = 17.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1,
                    overflow = TextOverflow.Ellipsis)
                if (line.isNotEmpty())
                    Text(line, color = Ct.textDim, fontFamily = Jakarta, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            if (end != null) {
                Spacer(Modifier.width(10.dp))
                EndPill(end.first, end.second)
            }
        }
        Row(Modifier.fillMaxWidth().padding(top = if (short) 6.dp else 10.dp), horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically) {
            tools()
        }
        Column(Modifier.fillMaxWidth().weight(1f).padding(top = if (short) 6.dp else 10.dp), content = content)
    }
}

/**
 * Back beside the game, as in the session (PlayScreen, ConsolePlayScreen): the game's screen on the other
 * screen has its own Back (it closes the chat, the music or a webcam first, then opens or closes the
 * stream menu) and goes first wherever it is there, whichever of the two was put in last. Only without
 * it: the stream menu opens or closes (`onMenu`) while it plays, else the question whether to leave.
 *
 * The modifier, on the companion: Back pressed while the remote is in it (the lower screen is a
 * window of its own, whose Back would otherwise close that window) goes the same way.
 */
@Composable
private fun companionBack(playing: Boolean, onMenu: (() -> Unit)?, onLeave: () -> Unit): Modifier {
    val dispatcher = LocalOnBackPressedDispatcherOwner.current?.onBackPressedDispatcher ?: return Modifier
    val isPlaying by rememberUpdatedState(playing)
    val menu by rememberUpdatedState(onMenu)
    val leave by rememberUpdatedState(onLeave)
    DisposableEffect(dispatcher) {
        val callback = object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                isEnabled = false
                try {
                    if (dispatcher.hasEnabledCallbacks()) { dispatcher.onBackPressed(); return }
                } finally {
                    isEnabled = true
                }
                val m = menu
                note("back beside the game: " + if (isPlaying && m != null) "the menu" else "leaving")
                if (isPlaying && m != null) m() else leave()
            }
        }
        dispatcher.addCallback(callback)
        onDispose { callback.remove() }
    }
    return Modifier.onKeyEvent { e ->
        if (e.key != Key.Back) return@onKeyEvent false
        if (e.type == KeyEventType.KeyUp && !e.nativeKeyEvent.isCanceled) dispatcher.onBackPressed()
        true
    }
}

/**
 * A friend's session with the game on the other screen: who plays, the chat to read and write without
 * covering the game, the numbers; voice, the stream menu (on the game's screen), Friends, Settings,
 * Swap screens and Leave.
 */
@Composable
fun CompanionScreen(
    session: GuestSession,
    onSwap: () -> Unit,
    onLeave: () -> Unit,
    onMenu: (() -> Unit)? = null,
    onFriends: (() -> Unit)? = null,
    onSettings: (() -> Unit)? = null,
    onTalk: ((Boolean) -> Unit)? = null,
    friendsNews: Int = 0,
) {
    val room by session.room.collectAsState()
    val chat by session.chat.collectAsState()
    val stats by session.stats.collectAsState()
    val phase by session.phase.collectAsState()
    val talking by session.talking.collectAsState()

    LaunchedEffect(chat.size) { chat.lastOrNull()?.let { session.read(it.seq) } }

    CompanionFrame(
        title = room?.hostName?.takeIf { it.isNotBlank() }?.let { "$it’s session" } ?: "ControlTogether",
        line = listOfNotNull(
            when (phase) {
                is Phase.Connecting -> "Joining…"
                Phase.Waiting -> "Waiting to be let in"
                is Phase.Failed, is Phase.Ended -> "Not in a session"
                Phase.Playing -> modeText(room?.mode)
            },
            stats?.let { "%.0f fps · %d ms".format(it.fps, it.rttMs) },
        ).joinToString("  ·  "),
        end = "Leave" to onLeave,
        modifier = companionBack(phase is Phase.Playing, onMenu, onLeave),
        tools = {
            if (onTalk != null) Tool(if (talking) "mic" else "mic-off", if (talking) "Stop talking" else "Talk", on = talking) { onTalk(!talking) }
            if (onMenu != null) Tool("more", "Menu", onClick = onMenu)
            if (onFriends != null) Tool("people", "Friends", badge = friendsNews, onClick = onFriends)
            if (onSettings != null) Tool("sliders", "Settings", onClick = onSettings)
            Spacer(Modifier.weight(1f))
            CtButton("Swap screens", primary = false, onClick = onSwap, icon = "layers", padding = PaddingValues(horizontal = 12.dp, vertical = 9.dp))
        },
    ) {
        // Who plays takes the room its rows need, at most about a third; the chat the rest, so that on the AYN Thor's
        // lower screen (360 dp high) its messages have room to be read: there who plays is one line of small chips
        if (LocalCtScreen.current.short) Column(Modifier.fillMaxWidth().weight(1f)) {
            // More names than the row shows: the row is one stop for the remote, Left and Right scroll it
            val across = rememberScrollState()
            val chips = remember { MutableInteractionSource() }
            val chipsFocused by chips.collectIsFocusedAsState()
            Row(Modifier.fillMaxWidth().focusRing(chipsFocused, 17.dp, outset = 2.dp)
                .remoteScroll(null, across, chips, enabled = across.maxValue in 1 until Int.MAX_VALUE)
                .horizontalScroll(across).padding(vertical = 2.dp),
                horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                room?.players?.forEach { PlayerChip(it, it.slot == room?.you, session) }
            }
            ChatPanel(session = session, onClose = null, modifier = Modifier.fillMaxWidth().weight(1f).padding(top = 4.dp))
        } else androidx.compose.foundation.layout.BoxWithConstraints(Modifier.fillMaxWidth().weight(1f)) {
            val most = maxHeight * 0.38f
            Column(Modifier.fillMaxSize()) {
                Column(Modifier.heightIn(max = most).verticalScroll(rememberScrollState())) {
                    room?.players?.forEach { PlayerRow(it, it.slot == room?.you, session) }
                }
                ChatPanel(session = session, onClose = null, modifier = Modifier.fillMaxWidth().weight(1f).padding(top = 6.dp))
            }
        }
    }
}

/**
 * One's own console or game computer with the game on the other screen: its name and numbers, its
 * microphone, the stream menu (on the game's screen), Friends, Settings, Swap screens, End session;
 * while it is shared its room ([room]: who is here, knocks with Let in and No, the chat, voice), else
 * Share with friends.
 */
@Composable
fun OwnCompanionScreen(
    session: ConsoleSession,
    host: HostShare?,
    onSwap: () -> Unit,
    onLeave: () -> Unit,
    onMenu: () -> Unit,
    onShare: () -> Unit,
    onFriends: () -> Unit,
    onSettings: () -> Unit,
    onMic: (Boolean) -> Unit,
    friendsNews: Int = 0,
    room: @Composable () -> Unit,
) {
    val stats by session.stats.collectAsState()
    val mic by session.mic.collectAsState()
    val takesMic by session.takesMic.collectAsState()
    val state by session.state.collectAsState()
    CompanionFrame(
        title = session.name,
        line = listOfNotNull(
            if (host != null) "Hosting" else when (state) {
                is ConsoleSession.State.Playing -> "Playing"
                is ConsoleSession.State.Connecting -> "Connecting…"
                is ConsoleSession.State.Pin -> "The console asks for your passcode"
                is ConsoleSession.State.Ended -> "Not playing"
                else -> null
            },
            stats?.let { "%.0f fps · %d ms".format(it.fps, it.rttMs) },
        ).joinToString("  ·  "),
        end = "End session" to onLeave,
        modifier = companionBack(state is ConsoleSession.State.Playing, onMenu, onLeave),
        tools = {
            // The console's own microphone; a game computer's where it has one
            if (!session.computer || takesMic)
                Tool(if (mic) "mic" else "mic-off", if (mic) "Its microphone: on" else "Its microphone: off", on = mic) { onMic(!mic) }
            Tool("more", "Menu", onClick = onMenu)
            Tool("people", "Friends", badge = friendsNews, onClick = onFriends)
            Tool("sliders", "Settings", onClick = onSettings)
            Spacer(Modifier.weight(1f))
            CtButton("Swap screens", primary = false, onClick = onSwap, icon = "layers", padding = PaddingValues(horizontal = 12.dp, vertical = 9.dp))
        },
    ) {
        if (host != null) Box(Modifier.fillMaxWidth().weight(1f)) { room() }
        else SecondCard(Modifier.fillMaxWidth()) {
            Text("Play it with friends", color = Ct.text, fontFamily = Jakarta, fontSize = 16.sp, fontWeight = FontWeight.ExtraBold)
            Text("Share it: friends join from their app or a web browser. Their names, the chat and voice come here, beside the game.",
                color = Ct.textSoft, fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 18.sp, modifier = Modifier.padding(top = 4.dp, bottom = 12.dp))
            CtButton("Share with friends", onClick = onShare, icon = "broadcast", padding = PaddingValues(horizontal = 18.dp, vertical = 11.dp))
        }
    }
}

/**
 * Sharing this device while the app is on the other screen: the room here ([room]), and the way to
 * move the whole app onto this screen, so that the game has the other one to itself.
 */
@Composable
fun DeviceCompanionScreen(onMove: (() -> Unit)?, room: @Composable () -> Unit) {
    CompanionFrame(title = "Sharing this device", line = "Your friends see and hear the other screen", end = null, tools = {
        if (onMove != null)
            CtButton("Move the app to this screen", onClick = onMove, icon = "layers", padding = PaddingValues(horizontal = 14.dp, vertical = 9.dp))
    }) {
        Box(Modifier.fillMaxWidth().weight(1f)) { room() }
    }
}

/** A card on the lower screen, as the desktop's. */
@Composable
private fun SecondCard(modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    val shape = RoundedCornerShape(18.dp)
    Column(modifier.clip(shape).background(Ct.card).border(1.dp, Ct.line, shape).padding(16.dp), content = content)
}

/**
 * The lower screen while nothing plays: one's consoles and game computers with Play, the recent
 * sessions with Join, Friends and Settings; with nothing yet, how to start.
 */
@Composable
fun SecondHome(
    consoles: List<MyConsole>,
    found: Map<String, FoundConsole>,
    computers: List<MyGameComputer>,
    foundComputers: Map<String, FoundGameComputer>,
    recent: List<Recent>,
    friendsNews: Int,
    wakes: (MyGameComputer) -> Boolean,
    onPlay: (MyConsole) -> Unit,
    onPlayComputer: (MyGameComputer) -> Unit,
    onJoin: (String) -> Unit,
    onFriends: () -> Unit,
    onSettings: () -> Unit,
    onHost: () -> Unit,
) {
    Column(
        Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Ct.ground, Ct.field))).statusBarsPadding()
            .padding(horizontal = 14.dp, vertical = 12.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Image(painterResource(R.drawable.logo), contentDescription = null, modifier = Modifier.size(34.dp))
            Spacer(Modifier.width(10.dp))
            Text("ControlTogether", fontFamily = Jakarta, fontSize = 18.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1,
                style = androidx.compose.ui.text.TextStyle(brush = Ct.nameGradient), modifier = Modifier.weight(1f))
            Tool("people", "Friends", badge = friendsNews, onClick = onFriends)
            Spacer(Modifier.width(8.dp))
            Tool("sliders", "Settings", onClick = onSettings)
        }
        Column(Modifier.fillMaxWidth().weight(1f).padding(top = 12.dp).verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(10.dp)) {
            if (consoles.isNotEmpty() || computers.isNotEmpty()) {
                SectionTitle("Your consoles")
                consoles.forEach { c ->
                    val seen = found.values.firstOrNull { it.id == c.id && c.id.isNotEmpty() } ?: found[c.host]
                    val resting = seen?.state == "standby"
                    SecondRow(if (c.ps5) "console-ps5" else "console-ps4", if (resting) "standby" else "on", seen != null,
                        c.name.ifBlank { if (c.ps5) "PS5" else "PS4" },
                        when { seen?.state == "ready" -> "On"; resting -> "Rest mode"; else -> "Not seen here" },
                        when { seen?.state == "ready" -> Ct.good; resting -> Ct.wait; else -> Ct.textDim },
                        if (resting) "Wake up & play" else "Play") { onPlay(c) }
                }
                computers.forEach { g ->
                    val seen = foundComputers[g.id]
                    val asleep = seen == null && wakes(g)
                    SecondRow("gc-" + g.kind.ifBlank { "tower" }, if (seen == null) "off" else if (seen.busy) "standby" else "on", seen != null || asleep,
                        g.name.ifBlank { "Game computer" },
                        when { asleep -> "Asleep"; seen == null -> "Not found"; seen.busy -> "In use"; else -> "Ready" },
                        when { seen != null && !seen.busy -> Ct.good; asleep || seen?.busy == true -> Ct.wait; else -> Ct.textDim },
                        if (asleep) "Wake up & play" else "Play") { onPlayComputer(g) }
                }
            }
            if (recent.isNotEmpty()) {
                SectionTitle("Recent sessions")
                recent.take(3).forEach { r ->
                    Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Ct.card).border(1.dp, Ct.line, RoundedCornerShape(14.dp))
                        .padding(horizontal = 12.dp, vertical = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                        Box(Modifier.size(30.dp).clip(CircleShape).background(Ct.raised), contentAlignment = Alignment.Center) {
                            Text(r.host.take(1).uppercase().ifEmpty { "?" }, color = Ct.text, fontFamily = Jakarta, fontWeight = FontWeight.Bold, fontSize = 13.sp)
                        }
                        Spacer(Modifier.width(10.dp))
                        Text(r.host.ifBlank { "A session" }, color = Ct.text, fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.Bold,
                            maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                        CtButton("Join", primary = false, onClick = { onJoin(r.invite) }, trailingIcon = "forward",
                            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                    }
                }
            }
            if (consoles.isEmpty() && computers.isEmpty() && recent.isEmpty()) {
                SectionTitle("How to start")
                SecondCard(Modifier.fillMaxWidth()) {
                    Steps(listOf(
                        "Host: share your PlayStation, your game computer or this device with friends.",
                        "Join: open the invite a friend sent you, or type their room code under Join… above.",
                        "Play on the upper screen; who is here, the chat and voice stay down here.",
                    ))
                    CtButton("Host…", onClick = onHost, trailingIcon = "forward", modifier = Modifier.padding(top = 12.dp),
                        padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
                }
            }
        }
    }
}

/** A console on the lower screen: its drawing, name and state, and Play. */
@Composable
private fun SecondRow(art: String, light: String, seen: Boolean, title: String, state: String, dot: Color, button: String, onClick: () -> Unit) {
    val shape = RoundedCornerShape(14.dp)
    Row(Modifier.fillMaxWidth().clip(shape).background(Ct.card).border(1.dp, Ct.line, shape).padding(horizontal = 12.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.width(54.dp).height(40.dp), contentAlignment = Alignment.Center) {
            ConsoleArt(art, light, Modifier.fillMaxSize().padding(4.dp).alpha(if (seen) 1f else 0.5f))
        }
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(title, color = Ct.text, fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(7.dp).clip(CircleShape).background(dot))
                Spacer(Modifier.width(6.dp))
                Text(state, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 12.sp, maxLines = 1)
            }
        }
        CtButton(button, primary = button == "Play", onClick = onClick, icon = if (button == "Play") "play" else "power",
            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
    }
}
