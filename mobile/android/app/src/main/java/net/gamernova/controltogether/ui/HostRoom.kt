// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Intent
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt
import kotlinx.coroutines.delay
import net.gamernova.controltogether.HostRoom
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.InviteChoice
import net.gamernova.controltogether.Knock
import net.gamernova.controltogether.invitesListed
import net.gamernova.controltogether.linkToSend

/*
 * The room panel while hosting, as the desktop's (gui/src/qml/PlayTogetherBar.qml) for its host: the
 * room and its invites, the room code, who knocks, Open to newcomers, Room size, Who gets in, Who
 * controls and who plays, PS and Share, the players as tiles with what can be done with each, one's
 * own microphone, voices and webcam, Voice & webcam…, Friends, Music…, the chat. In the stream menu
 * of one's own console or game computer (Consoles.kt), and on the page of this device shared
 * (HostPanel, Hosting.kt) in the same design.
 */

/** The room panel's content for the host. */
@Composable
fun ColumnScope.HostRoomPanel(
    host: HostShare,
    onTalk: (Boolean) -> Unit,
    onCamera: ((Boolean) -> Unit)?,
    onVoiceSettings: () -> Unit,
    onFriends: () -> Unit,
    onChat: () -> Unit,
    onMusic: () -> Unit,
    /** Emotes: the picker on the game picture (the menu goes first). */
    onReact: () -> Unit = {},
    /** The card right above says already what helps a friend who could not get in (HostPanel). */
    helpAbove: Boolean = false,
    onStop: () -> Unit,
) {
    val context = LocalContext.current
    val room by host.room.collectAsState()
    val problem by host.problem.collectAsState()
    val pictures by host.pictures.collectAsState()
    val talking by host.talking.collectAsState()
    val muted by host.muted.collectAsState()
    val camera by host.camera.collectAsState()
    val cams by host.cams.collectAsState()
    val ownCam by host.ownCam.collectAsState()
    val speaking by host.speaking.collectAsState()
    val voicesHeard by host.voicesHeard.collectAsState()
    val mutedHere by host.mutedHere.collectAsState()
    val chat by host.chat.collectAsState()
    val marks by host.marks.collectAsState()
    val pending by host.pending.collectAsState()
    val tapsLost by host.tapsLost.collectAsState()
    var touchHelp by remember { mutableStateOf(false) }
    val keep = remember { net.gamernova.controltogether.Keep(context) }
    // The panel shows the chat: read, as everybody sees
    LaunchedEffect(chat.size) { chat.lastOrNull()?.let { host.chatRead(it.seq) } }
    // Each guest's statistics (Settings: Your guests too): every number of one from their menu
    val guestStatsOn = remember { net.gamernova.controltogether.HostKeep(context).guestStats }
    val stats = if (guestStatsOn) rememberGuestStats(host) else emptyMap()
    var statsFor by remember { mutableStateOf<Int?>(null) }
    statsFor?.let { slot -> stats[slot]?.let { GuestStatsCard(it) { statsFor = null } } }

    val listed = host.setup.listed
    PanelHeader(
        kicker = if (listed) "Public room" else if (host.talk) "Just talk" else null, kickerIcon = if (listed) "globe" else null,
        title = if (listed && host.setup.title.isNotBlank()) host.setup.title else "Play Together",
        line = listOfNotNull(host.setup.game.takeIf { it.isNotBlank() }, if (room.players.size == 1) "1 player" else "${room.players.size} players")
            .joinToString(" · "),
    ) {
        if (room.invite.isNotEmpty()) {
            InviteButton(host, room)
            NewInviteButton(host)
        }
    }
    when {
        problem.isNotEmpty() -> Text(problem, color = Ct.bad, fontSize = 13.sp)
        room.invite.isEmpty() -> Text("Getting the invite ready…", color = Ct.textSoft, fontSize = 13.sp)
    }
    if (room.code.isNotEmpty()) RoomCodeRow(room.code)
    if (listed) Note(if (room.listed) "In Public rooms: anyone can find it." else room.listProblem.ifEmpty { "Putting it on the list of public rooms…" })
    when (room.relay) {
        1 -> Note("Connecting to the relay…")
        2 -> Note("Friends join through the relay.")
        3 -> Note(if (room.relayFallback) "The relay is not used: friends join this device directly and learn its internet address." else "The relay: ${room.relayError}")
    }
    internetText(room)?.let { Note(it) }
    upnpText(room)?.let { Note(it) }
    // A friend tried and could not get in, and nobody did since: what helps, also once the card over the game is closed
    val friendCard by host.friendCard.collectAsState()
    if (!helpAbove && room.unreached > friendCard.settled && room.helpSteps.isNotEmpty()) CouldNotGetInShort(room.helpSteps)

    // The console asleep: waking it
    val waking by host.waking.collectAsState()
    if (room.asleep) Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Color.White.copy(alpha = 0.04f)).border(1.dp, Ct.line, RoundedCornerShape(14.dp))
            .padding(12.dp), verticalAlignment = Alignment.CenterVertically,
    ) {
        CtIcon("moon", Modifier.padding(end = 10.dp).width(20.dp), color = Color(0xFFC4B5FD))
        Text(if (waking) "Waking the console…" else "The console is asleep. Wake it to play on.", color = Ct.textSoft, fontSize = 13.sp,
            modifier = Modifier.weight(1f))
        if (!waking) PanelPill("Wake the console", "power") { host.wakeOwn?.invoke() }
    }

    // Who gets in
    PanelSwitch("Open to newcomers", if (!room.locked) "Switch off to keep the room as it is" else "Closed: nobody new gets in", !room.locked) { host.lock(!it) }
    val places = room.maxGuests
    val here = room.players.size
    PanelRow(
        "Room size",
        (if (places == 1) "You and 1 friend" else "You and up to $places friends") + " · " + (if (here > places + 1) "$here here: nobody new gets in" else "$here here"),
        textColor = if (here > places + 1) Ct.wait else Ct.textSoft,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            SquareButton("minus", "Fewer", enabled = places > 1) { host.roomSize(places - 1) }
            Text("${places + 1}", color = Ct.text, fontSize = 18.sp, fontWeight = FontWeight.ExtraBold, modifier = Modifier.widthIn(min = 22.dp))
            SquareButton("plus", "More", enabled = places < room.maxGuestsLimit) { host.roomSize(places + 1) }
        }
    }
    if (!room.locked) {
        PanelLabel("Who gets in")
        val choices = listOfNotNull(2 to "Ask to join", 1 to "Join as viewers", if (host.device) null else 0 to "Join and play")
        SmSegmented(choices.map { it.second }, choices.indexOfFirst { it.first == room.policy }.coerceAtLeast(0)) { host.joinPolicy(choices[it].first) }
    }
    // Each by who knocks: after Let in the remote does not land on the next one's button unseen
    room.pending.forEach { k -> androidx.compose.runtime.key(k.id) { KnockCard(k, host) } }
    // A streamer's viewers line up and play in turns (ViewerQueue.kt), also run by a streaming friend for their stream
    ViewerQueueRow(room.queue)

    // Just talk: there is no game to control
    if (!host.talk) HowEverybodyPlays(host, room)
    // What is shared, and something else in the same room (the desktop's room panel: You share, Change…)
    HostSwitch.open?.let { open ->
        val setup = host.setup
        PanelLabel("You share", Modifier.padding(top = 4.dp))
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(when {
                setup.talk -> "Nothing: just talking"
                setup.device -> "This device's screen"
                else -> host.sourceName.ifBlank { if (setup.gameComputer) "Your game computer" else setup.console.uppercase() }
            }, color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.SemiBold, maxLines = 1,
                overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
            PanelPill("Change…", "refresh", onClick = open)
        }
        Text("Another console, a game computer, this device's screen or nothing: the room and everybody in it stay.",
            color = Ct.textDim, fontSize = 12.sp)
    }
    // This device shared: its bit rate and its sound, changed at once (the desktop's room panel has them for This computer)
    if (host.device && !host.talk) DeviceSharing(host)

    // Everybody who is here, as tiles; a friend's opens what can be done with them
    PanelLabel(if (room.players.size > 1) "Players · choose one for more" else "Players", Modifier.padding(top = 4.dp))
    var menuFor by remember { mutableStateOf<Int?>(null) }
    PlayerGrid(
        room.players.map { p ->
            TileInfo(
                player = p, you = p.host,
                cam = if (p.host) (if (camera) ownCam else null) else if (p.media and 4 != 0) cams[p.slot] else null,
                mirror = p.host && keep.camFacing != "back",
                talking = !p.host && p.slot in speaking && p.slot !in mutedHere,
                plays = p.host || (p.canControl && room.mode != "host"),
                voice = if (p.host) talking else p.media and 1 != 0,
                muted = if (p.host) talking && muted else p.slot in room.silenced || (p.media and 1 != 0 && p.media and 2 != 0),
                mutedHere = !p.host && p.slot in mutedHere,
                number = room.playerNumbers[p.slot] ?: 0,
                keyMouse = p.slot in room.keyMouse,
                menuOpen = menuFor == p.slot,
            )
        },
        pictures,
        onClick = { t -> if (t.you) null else ({ menuFor = t.player.slot }) },
        menu = { t ->
            SmMenu(menuFor == t.player.slot, { menuFor = null }) {
                PlayerEntries(host, room, t.player, mutedHere, hasStats = stats[t.player.slot] != null,
                    onStats = { statsFor = t.player.slot }, onTouchHelp = { touchHelp = true }, close = { menuFor = null })
            }
        },
    )
    if (touchHelp || tapsLost) TouchHelp(host, tapsLost) { touchHelp = false }

    // One's own microphone, voices and webcam
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        if (!talking) OwnSwitch("headphones", "Join voice chat", modifier = Modifier.weight(2f)) { onTalk(true) }
        else {
            OwnSwitch(if (muted) "mic-off" else "mic", if (muted) "Mic muted" else "Mic on", if (muted) SwitchTone.Bad else SwitchTone.Plain,
                Modifier.weight(1f)) { host.mute(!muted) }
            OwnSwitch(if (voicesHeard) "headphones" else "speaker-off", if (voicesHeard) "Voices on" else "Voices off",
                if (voicesHeard) SwitchTone.Plain else SwitchTone.Bad, Modifier.weight(1f)) { host.setVoicesHeard(!voicesHeard) }
        }
        onCamera?.let { cam ->
            OwnSwitch("camera", if (camera) "Webcam on" else "Webcam off", if (camera) SwitchTone.Good else SwitchTone.Plain, Modifier.weight(1f)) { cam(!camera) }
        }
        if (talking) OwnSwitch("leave", "Leave voice", SwitchTone.Dim, Modifier.weight(1f)) { onTalk(false) }
    }
    if (onCamera != null && host.device)
        PanelHint("Your webcam goes to your friends while ControlTogether is in front.")
    ButtonRow(spacing = 8.dp) {
        PanelPill("React", "heart", onClick = onReact)
        PanelPill("Voice & webcam…", "sliders", onClick = onVoiceSettings)
        PanelPill("Friends", "people", onClick = onFriends)
        PanelPill("Music…", "music", onClick = onMusic)
    }
    InlineChat(
        lines = chat, deleted = marks.deleted, pending = pending, unread = 0, openKeys = "",
        onOpenBig = onChat, onSend = { host.say(it) },
    )
    PanelLine()
    PanelRow("Stop sharing", if (host.device) "Friends leave; this device is yours again." else "Friends leave; you play on.") {
        TopPill("Stop sharing", "leave", danger = true, onClick = onStop)
    }
}

@Composable
private fun Note(text: String) {
    Text(text, color = Ct.headingSoft, fontSize = 12.sp)
}

/** The room code, big enough to read out, with Copy. */
@Composable
private fun RoomCodeRow(code: String) {
    val context = LocalContext.current
    var copied by remember { mutableStateOf(false) }
    LaunchedEffect(copied) { if (copied) { delay(1500); copied = false } }
    PanelRow("Room code", "Friends type it under Join, in the app or on play.controltogether.com.") {
        Column(horizontalAlignment = Alignment.End) {
            Text(net.gamernova.controltogether.Streamer.hideCode(code), color = Ct.focus, fontSize = 18.sp, fontWeight = FontWeight.ExtraBold,
                letterSpacing = 1.5.sp, maxLines = 1)
            PanelPill(if (copied) "Copied" else "Copy", if (copied) "check" else "copy", height = 30.dp, modifier = Modifier.padding(top = 4.dp)) {
                copyText(context, "Room code", code.replace(" ", ""))
                copied = true
            }
        }
    }
}

/**
 * Invite: the invites as the desktop's invite menu has them (invitesListed: the link everybody can open
 * first, then those for the app only), each copied at a press; the supporter's room link; Share… where
 * the device can send the link on.
 */
@Composable
private fun InviteButton(host: HostShare, room: HostRoom) {
    val context = LocalContext.current
    val tv = LocalCtScreen.current.tv
    var open by remember { mutableStateOf(false) }
    var copied by remember { mutableStateOf(false) }
    LaunchedEffect(copied) { if (copied) { delay(1500); copied = false } }
    val all = invitesListed(room)
    Box {
        PanelPill(if (copied) "Copied" else "Invite", if (copied) "check" else "copy", height = 34.dp) {
            if (all.size == 1) { copyText(context, "Invite", all[0].link); copied = true } else open = true
        }
        SmMenu(open, { open = false }) {
            all.forEachIndexed { i, c ->
                SmEntry(c.label, net.gamernova.controltogether.Streamer.hide(c.link).take(60), icon = when (c.to) {
                    InviteChoice.To.Everybody -> "link"
                    InviteChoice.To.Home -> "home"
                    InviteChoice.To.Internet -> "globe"
                }) {
                    copyText(context, c.label, c.link)
                    copied = true
                    open = false
                }
                // The others are for the app only
                if (c.to == InviteChoice.To.Everybody && i < all.lastIndex) SmMenuLine()
            }
            if (room.roomLink.isNotEmpty()) SmEntry("Room link", room.roomLink.removePrefix("https://"), icon = "heart") {
                copyText(context, "Room link", room.roomLink)
                copied = true
                open = false
            }
            if (!tv) {
                SmMenuLine()
                SmEntry("Share…", icon = "forward") {
                    open = false
                    shareText(context, linkToSend(room), "Invite", "Nothing here can share it. Copy the invite instead.")
                }
            }
        }
    }
}

/** New invite: a new one (the old ones stop working), or a new start for the next group. */
@Composable
private fun NewInviteButton(host: HostShare) {
    var open by remember { mutableStateOf(false) }
    Box {
        SquareButton("refresh", "New invite", size = 34.dp) { open = true }
        SmMenu(open, { open = false }) {
            Text("The invites and links you handed out stop working. Who is in stays and gets the new one by itself: remove first whom you do not want back. With an older app they need it from you once their connection breaks.",
                color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp).widthIn(max = 320.dp))
            SmEntry("Make a new invite", icon = "refresh") { host.newInvite(); open = false }
            Text("Or start over for the next group: everybody leaves, the chat starts empty, the game goes on.",
                color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp).widthIn(max = 320.dp))
            SmEntry("End for everyone, new invite", icon = "leave", danger = true) { host.startOver(); open = false }
            SmMenuLine()
            SmEntry("Keep the invite", icon = "check") { open = false }
        }
    }
}

/** Somebody knocks: Let in or No, in the panel as on the desktop. */
@Composable
fun KnockCard(k: Knock, host: HostShare) {
    Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Color(245, 185, 66, 26))
            .border(1.dp, Color(245, 185, 66, 115), RoundedCornerShape(14.dp)).padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text("${k.name.ifBlank { "?" }} wants to join", color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold,
                maxLines = 1, overflow = TextOverflow.Ellipsis)
            if (k.web) Text("From a web browser", color = Ct.textSoft, fontSize = 12.sp)
        }
        CtButton("Let in", onClick = { host.admit(k, true) }, padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        Spacer(Modifier.width(6.dp))
        CtButton("No", primary = false, onClick = { host.admit(k, false) },
            padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 14.dp, vertical = 8.dp))
    }
}

/** What can be done with one friend, as the desktop's player menu: play or watch, mouse and keyboard, the computer, muting, removing. */
@Composable
private fun PlayerEntries(
    host: HostShare, room: HostRoom, p: net.gamernova.controltogether.Player, mutedHere: Set<Int>, hasStats: Boolean,
    onStats: () -> Unit, onTouchHelp: () -> Unit, close: () -> Unit,
) {
    val control = p.slot in room.touching
    val allowed = p.slot in room.keyMouse
    val silenced = p.slot in room.silenced
    val muted = p.slot in mutedHere
    val name = p.name.ifBlank { "Player ${p.slot + 1}" }
    Text(name, color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold, modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp))
    // Who only watches has no use for them
    if (host.setup.gameComputer && room.keyMouseNewcomers)
        SmEntry(if (allowed) "No mouse and keyboard" else "Allow mouse and keyboard", icon = "keyboard", enabled = p.canControl && room.mode != "host") {
            close(); host.keyMouse(p.slot, !allowed)
        }
    // Remote desktop: in a private room only, as the desktop's
    if (host.setup.gameComputer && !host.setup.listed)
        SmEntry(if (control) "Take back the game computer" else "Let them control the game computer", icon = "remote-desktop") {
            close(); host.letTouch(p.slot, !control)
        }
    if (host.device)
        SmEntry(if (control) "Take back control" else "Let them control this device", icon = "remote-desktop") {
            close()
            // Off in Android's settings, or on there but not running: how to switch it on first
            if (!control && !net.gamernova.controltogether.RemoteTouch.active) onTouchHelp() else host.letTouch(p.slot, !control)
        }
    // While only the host controls, letting somebody play would change nothing yet
    if (!host.device)
        SmEntry(if (p.canControl) "Only let them watch" else "Let them play", icon = if (p.canControl) "eye" else "gamepad", enabled = room.mode != "host") {
            close(); host.letPlay(p.slot, !p.canControl)
        }
    SmEntry(if (muted) "Hear $name again" else "Mute $name for me", icon = if (muted) "headphones" else "speaker-off") { close(); host.muteHere(p.slot, !muted) }
    SmEntry(if (silenced) "Let everybody hear them again" else "Mute for everybody", icon = if (silenced) "mic" else "mic-off") {
        close(); host.silence(p.slot, !silenced)
    }
    // Their webcam and what they write, passed on or not (the host drops them itself)
    SmEntry(if (p.camBlocked) "Let everybody see their webcam" else "Webcam off for everybody", icon = "camera") {
        close(); host.camBlocked(p.slot, !p.camBlocked)
    }
    SmEntry(if (p.chatBlocked) "Let them write in the chat" else "Chat off for them", icon = "chat") {
        close(); host.chatBlocked(p.slot, !p.chatBlocked)
    }
    // A streaming friend runs the viewer queue for their stream: their app shows it, this room lets the viewers in
    // through the relay (docs/viewer-queue.md). Not for a web browser (it cannot go live) nor a viewer from the queue itself
    net.gamernova.controltogether.QueueTexts.menuEntry(p)?.let { entry ->
        SmEntry(entry, icon = "people") { close(); host.queueManager(if (p.runsQueue) 0 else p.slot) }
    }
    if (hasStats) SmEntry("Their numbers", icon = "stats") { close(); onStats() }
    SmMenuLine()
    SmEntry("Remove from the session", icon = "leave", danger = true) { close(); host.kick(p.slot) }
    SmEntry("Remove and block", icon = "close", danger = true) { close(); host.block(p.slot) }
}

/** Letting friends control this device needs Android's permission once: how to give it. */
@Composable
private fun TouchHelp(host: HostShare, tapsLost: Boolean, onDone: () -> Unit) {
    val context = LocalContext.current
    Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Color.White.copy(alpha = 0.04f)).border(1.dp, Ct.line, RoundedCornerShape(14.dp))
        .padding(12.dp)) {
        Text(
            if (tapsLost || net.gamernova.controltogether.RemoteTouch.on(context))
                "A friend controls this device, but Android is not running \"ControlTogether: friends' control\" right now (it " +
                    "stops when the app was stopped or updated). In Accessibility, switch it off and on again: it works from then on."
            else "Letting friends control this device needs Android's permission once: in Accessibility, turn on " +
                "\"ControlTogether: friends' control\". Then choose who may, here. It works only while you share, and reads " +
                "nothing on your screen.",
            color = Ct.headingSoft, fontSize = 12.sp,
        )
        ButtonRow(Modifier.padding(top = 8.dp)) {
            PanelPill("Open Android's settings", "sliders") {
                onDone()
                host.tapsSeen()
                runCatching { context.startActivity(Intent(android.provider.Settings.ACTION_ACCESSIBILITY_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
            }
            PanelPill("Not now", null) { onDone(); host.tapsSeen() }
        }
    }
}

/**
 * This device while shared, as the desktop's room panel has it for This computer: its bit rate (Auto by the
 * picture, or Fixed) and its sound (what the apps play, one app's alone, or none), changed at once and kept
 * for the next time (Settings › This device). One app's sound needs Android 10, as sharing any sound does.
 */
@Composable
private fun DeviceSharing(host: HostShare) {
    val context = androidx.compose.ui.platform.LocalContext.current
    val options = remember { net.gamernova.controltogether.Options(context) }
    var kbps by remember { mutableStateOf(options.deviceKbps) }
    var held by remember { mutableStateOf<Int?>(null) }
    var sound by remember { mutableStateOf(options.deviceSound) }
    // What goes out now and Auto's for the picture, once a second (the encoder's own)
    var now by remember { mutableStateOf(host.deviceBitrate()) }
    LaunchedEffect(Unit) { while (true) { now = host.deviceBitrate(); kotlinx.coroutines.delay(1000) } }
    // Sent once the handle rests a moment
    LaunchedEffect(held) {
        val v = held ?: return@LaunchedEffect
        kotlinx.coroutines.delay(500)
        kbps = v
        host.setDeviceBitrate(v)
        held = null
    }
    val mbps = ((now?.first ?: 0) + 500) / 1000
    PanelLabel("Bit rate", Modifier.padding(top = 4.dp))
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
        SmSegmented(listOf("Auto", "Fixed"), if (kbps > 0) 1 else 0, height = 36.dp, fill = false) {
            // Fixed starts where Auto is for this picture
            val k = if (it == 0) 0 else maxOf(1, ((now?.second ?: 10_000) + 500) / 1000) * 1000
            kbps = k
            host.setDeviceBitrate(k)
        }
        if (kbps > 0) {
            val shown = held ?: kbps
            DockSlider(shown / 1000f, 1f..100f, { held = it.roundToInt() * 1000 }, width = 150.dp)
            DockValue("${shown / 1000} Mbit/s", width = 84.dp)
        }
    }
    Text(if (kbps <= 0) "About $mbps Mbit/s for each friend. Less plays better for friends on a phone or a slow connection. Changes at once."
         else "At most $mbps Mbit/s for each friend. Changes at once.", color = Ct.textDim, fontSize = 12.sp)
    if (net.gamernova.controltogether.AppSound.possible) {
        PanelLabel("Sound", Modifier.padding(top = 4.dp))
        val apps = remember { net.gamernova.controltogether.AppSound.apps(context) }
        val items = listOf("" to "What the apps play") + apps.map { it.pkg to it.name } +
            (if (sound.isNotEmpty() && sound != "none" && apps.none { it.pkg == sound }) listOf(sound to "$sound (not installed)") else emptyList()) +
            listOf("none" to "No sound")
        ChoiceField("Sound", items, sound, onPick = {
            sound = it
            host.setDeviceSound(it)
        }, modifier = Modifier.fillMaxWidth())
        Text(when {
            sound == "none" -> "Your friends hear no sound of this device, only the voice chat."
            sound.isNotEmpty() -> "Only this app's sound. An app may keep its sound from being shared."
            else -> "What the apps on this device play: games, music and videos."
        }, color = Ct.textDim, fontSize = 12.sp)
    }
}

/** The room panel's Change… (set by MainActivity while it hosts): what can be shared instead in the same room. */
object HostSwitch {
    var open by mutableStateOf<(() -> Unit)?>(null)
}
