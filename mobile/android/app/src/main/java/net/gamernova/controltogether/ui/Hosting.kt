// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.HostRoom
import net.gamernova.controltogether.HostSetup
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.Keep
import net.gamernova.controltogether.Player

/** The languages a public room can say it speaks, as the page's list of rooms has them (web/js/rooms.js). */
val RoomLanguages = listOf(
    "en" to "English", "de" to "Deutsch", "fr" to "Français", "es" to "Español", "it" to "Italiano",
    "pt" to "Português", "nl" to "Nederlands", "pl" to "Polski", "tr" to "Türkçe", "ru" to "Русский",
    "uk" to "Українська", "cs" to "Čeština", "sv" to "Svenska", "da" to "Dansk", "no" to "Norsk",
    "fi" to "Suomi", "hu" to "Magyar", "ro" to "Română", "el" to "Ελληνικά", "ar" to "العربية",
    "hi" to "हिन्दी", "ja" to "日本語", "ko" to "한국어", "zh" to "中文",
)

/**
 * Before sharing starts, as the desktop's Host page: who gets in, and whether the room is public
 * (on the list in the app and on play.controltogether.com). The last choices are kept.
 * `console`: "ps5", "ps4", "pc" for a game computer, "" for this device.
 */
@Composable
fun ShareSetup(
    keep: Keep, name: String, console: String, device: Boolean, onStart: (HostSetup) -> Unit, onClose: () -> Unit,
    /** What the console says it plays now, and its title id (for the game's picture in the list). */
    playing: String = "", titleId: String = "",
) {
    androidx.activity.compose.BackHandler { onClose() }
    var policy by remember { mutableIntStateOf(keep.hostPolicy.let { if (device && it == 0) 1 else it }) }
    var listed by remember { mutableStateOf(keep.roomPublic) }
    var title by remember { mutableStateOf(keep.roomTitle) }
    var game by remember { mutableStateOf(playing.ifBlank { keep.roomGame }) }
    var lang by remember { mutableStateOf(keep.roomLang) }
    var langOpen by remember { mutableStateOf(false) }
    var preview by remember { mutableStateOf(keep.roomPreview) }
    // The desktop's Host page: Mouse and keyboard (a computer's game), Last one out may rest it, Room stays while it sleeps
    var keyMouse by remember { mutableStateOf(keep.hostKeyMouse) }
    var maySleep by remember { mutableStateOf(keep.hostMaySleep) }
    var keepAsleep by remember { mutableStateOf(keep.hostKeepRoomAsleep) }
    // The desktop's Host page: I play on the TV (Settings › While streaming › On this device, both off)
    var onTv by remember { mutableStateOf(net.gamernova.controltogether.PlaySettings.noPicture) }
    Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
        Column(
            Modifier.widthIn(max = 560.dp).padding(16.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                .heightIn(max = 680.dp).verticalScroll(rememberScrollState()).padding(20.dp),
        ) {
            Text(if (device) "Share this device" else "Share with friends", style = MaterialTheme.typography.headlineSmall)
            Text(
                if (device) "Friends watch your screen and hear its sound, and you talk together. On a phone nobody else can press in another app, so you play."
                else "Friends see and hear your game and play along with their own controllers.",
                style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp),
            )
            SectionTitle("Who gets in", Modifier.padding(top = 14.dp))
            Choice("Ask to join", "You let each friend in.", policy == 2) { policy = 2 }
            Choice("Join as viewers", if (device) "Everyone with the invite gets in and watches." else "Friends watch until you let them play.", policy == 1) { policy = 1 }
            if (!device) Choice("Join and play", "Everyone with the invite gets in and plays.", policy == 0) { policy = 0 }

            SectionTitle("Public room", Modifier.padding(top = 14.dp))
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f).padding(end = 12.dp)) {
                    Text("List it in Public rooms", style = MaterialTheme.typography.titleSmall)
                    Text("Anyone can find it in the app and on play.controltogether.com.", style = MaterialTheme.typography.bodySmall)
                }
                Switch(
                    checked = listed, onCheckedChange = { listed = it },
                    colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                )
            }
            if (listed) {
                Field(title, { title = it }, "${name.ifBlank { "Your" }}'s room", Modifier.padding(top = 10.dp))
                Field(game, { game = it }, "Game (what you play)", Modifier.padding(top = 8.dp))
                Box(Modifier.padding(top = 8.dp)) {
                    CtButton(RoomLanguages.firstOrNull { it.first == lang }?.second ?: "Any language", primary = false,
                        onClick = { langOpen = true }, padding = PaddingValues(horizontal = 16.dp, vertical = 9.dp))
                    DropdownMenu(expanded = langOpen, onDismissRequest = { langOpen = false }, modifier = Modifier.heightIn(max = 360.dp).remoteLayer("a menu")) {
                        DropdownMenuItem(text = { Text("Any language") }, onClick = { lang = ""; langOpen = false })
                        RoomLanguages.forEach { (code, label) ->
                            DropdownMenuItem(text = { Text(label) }, onClick = { lang = code; langOpen = false })
                        }
                    }
                }
                Toggle("Live picture in the list", "A small picture of your game now and then, so that people see what you play.",
                    preview, Modifier.padding(top = 10.dp)) { preview = it }
            }
            if (console == "pc")
                Toggle("Mouse and keyboard",
                    if (keyMouse) "Friends you allow use theirs in the game: the mouse one at a time, keys together."
                    else "Off: friends play with controllers only",
                    keyMouse, Modifier.padding(top = 14.dp)) { keyMouse = it }
            if (!device) {
                Toggle("Last one out may rest it", "For lending it while you're out", maySleep, Modifier.padding(top = 10.dp)) { maySleep = it }
                // Only one's own console sleeps and wakes from here
                if (console != "pc") Toggle("Room stays while it sleeps", "Friends can wake the console", keepAsleep) { keepAsleep = it }
                Toggle("I play on the TV", "No picture or sound here", onTv, Modifier.padding(top = 10.dp)) { onTv = it }
            }
            Text(
                "Friends in a web browser and the relay: Settings › Hosting.",
                style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 14.dp),
            )
            ButtonRow(Modifier.padding(top = 16.dp)) {
                CtButton("Start sharing", onClick = {
                    keep.hostPolicy = policy
                    keep.roomPublic = listed
                    keep.roomTitle = title
                    keep.roomGame = game
                    keep.roomLang = lang
                    keep.roomPreview = preview
                    keep.hostKeyMouse = keyMouse
                    keep.hostMaySleep = maySleep
                    keep.hostKeepRoomAsleep = keepAsleep
                    if (!device) {
                        net.gamernova.controltogether.PlaySettings.noPicture = onTv
                        net.gamernova.controltogether.PlaySettings.noSound = onTv
                    }
                    onStart(HostSetup(policy, listed, title, game, lang, console, console == "pc", device,
                        titleId = if (game.trim() == playing.trim()) titleId else "", preview = preview))
                }, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
                CtButton("Cancel", primary = false, onClick = onClose, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
            }
        }
    }
}

/** One of a few options: its title and a line that explains it, marked when chosen. */
@Composable
private fun Choice(title: String, text: String, chosen: Boolean, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(14.dp)
    Row(
        Modifier.fillMaxWidth().padding(vertical = 3.dp).clip(shape)
            .background(if (chosen) Ct.focus.copy(alpha = 0.14f) else Ct.field)
            .border(if (focused) 2.dp else 1.dp, if (focused || chosen) Ct.focus else Ct.line, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.RadioButton, onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            Modifier.size(18.dp).clip(RoundedCornerShape(999.dp)).border(2.dp, if (chosen) Ct.focus else Ct.lineStrong, RoundedCornerShape(999.dp)),
            contentAlignment = Alignment.Center,
        ) {
            if (chosen) Box(Modifier.size(9.dp).clip(RoundedCornerShape(999.dp)).background(Ct.focus))
        }
        Spacer(Modifier.size(12.dp))
        Column {
            Text(title, style = MaterialTheme.typography.titleSmall)
            Text(text, style = MaterialTheme.typography.bodySmall)
        }
    }
}

@Composable
private fun Field(value: String, onChange: (String) -> Unit, placeholder: String, modifier: Modifier = Modifier, onDone: (() -> Unit)? = null) {
    CtTextField(
        value = value, onValueChange = onChange, singleLine = true,
        placeholder = { Text(placeholder, color = Ct.textDim) },
        keyboardOptions = KeyboardOptions(imeAction = if (onDone != null) ImeAction.Send else ImeAction.Done),
        keyboardActions = KeyboardActions(onSend = { onDone?.invoke() }),
        colors = OutlinedTextFieldDefaults.colors(
            focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
            focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
        ),
        textStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, color = Ct.text),
        modifier = modifier.fillMaxWidth(),
    )
}

/** Something to send on: the text in a box, Share and Copy. */
@Composable
private fun Handout(text: String, label: String, shareTitle: String) {
    val context = LocalContext.current
    // Streamer mode (Settings › General): Share and Copy still give the whole of it
    Text(net.gamernova.controltogether.Streamer.hide(text), style = MaterialTheme.typography.bodySmall, maxLines = 2, overflow = TextOverflow.Ellipsis,
        modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).background(Ct.field).padding(10.dp))
    ButtonRow(Modifier.padding(top = 8.dp)) {
        CtButton("Share", onClick = {
            val i = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text)
            context.startActivity(Intent.createChooser(i, shareTitle))
        }, padding = PaddingValues(horizontal = 16.dp, vertical = 9.dp))
        CtButton("Copy", primary = false, onClick = {
            (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText(label, text))
        }, padding = PaddingValues(horizontal = 14.dp, vertical = 9.dp))
    }
}

/**
 * Sharing from this device, as the desktop's Host page in short: the invite, the room code and the
 * link for web browsers to send, the public room and the relay, the voice chat, how everybody plays
 * (the desktop's words: Together, One at a time, Only me), who is here, who knocks, the chat.
 */
@Composable
fun HostPanel(
    host: HostShare, onStop: () -> Unit, onClose: () -> Unit, onTalk: (Boolean) -> Unit, closeLabel: String = "Back to the game",
    /** Our webcam on or off (the app asks for the camera first); null where there is none (a TV). */
    onCamera: ((Boolean) -> Unit)? = null,
) {
    val context = LocalContext.current
    val problem by host.problem.collectAsState()
    val room by host.room.collectAsState()
    val pictures by host.pictures.collectAsState()
    val talking by host.talking.collectAsState()
    val muted by host.muted.collectAsState()
    val camera by host.camera.collectAsState()
    var touchHelp by remember { mutableStateOf(false) }
    val tapsLost by host.tapsLost.collectAsState()
    // Our own music: its player in the panel's place while open
    var musicOpen by remember { mutableStateOf(false) }
    if (musicOpen) {
        MusicPlayer(host.music, onClose = { musicOpen = false },
            Modifier.widthIn(max = 880.dp).fillMaxWidth().padding(16.dp).heightIn(max = 720.dp).fillMaxHeight().remoteLayer("the music"))
        return
    }
    // The whole chat, as a guest's (answers, reactions, who has read it), in the panel's place while open
    var chatOpen by remember { mutableStateOf(false) }
    if (chatOpen) {
        val chat by host.chat.collectAsState()
        androidx.compose.runtime.LaunchedEffect(chat.size) { chat.lastOrNull()?.let { host.chatRead(it.seq) } }
        ChatPanel(host, 0, room.players, onClose = { chatOpen = false },
            Modifier.widthIn(max = 560.dp).fillMaxWidth().padding(16.dp).heightIn(max = 680.dp).fillMaxHeight().clip(RoundedCornerShape(22.dp))
                .remoteLayer("the chat"))
        return
    }
    // Each guest's statistics (Settings: Your guests too), every second while the panel shows; every number of one at a tap
    val guestStatsOn = remember { net.gamernova.controltogether.HostKeep(context).guestStats }
    val stats = if (guestStatsOn) rememberGuestStats(host) else emptyMap()
    var statsFor by remember { mutableStateOf<Int?>(null) }
    statsFor?.let { slot -> stats[slot]?.let { GuestStatsCard(it) { statsFor = null } } }
    Column(
        Modifier.widthIn(max = 560.dp).padding(16.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
            .heightIn(max = 680.dp).verticalScroll(rememberScrollState()).padding(20.dp),
    ) {
        Text(if (host.device) "Sharing this device" else "Sharing with friends", style = MaterialTheme.typography.headlineSmall)
        when {
            problem.isNotEmpty() -> Text(problem, color = Ct.bad, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
            room.invite.isEmpty() -> Text("Getting the invite ready…", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
            else -> {
                Text("Send them an invite: they join with the app, here or on a computer, or in a web browser.", style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.padding(top = 6.dp))
                InviteCard(host, room)
            }
        }
        if (room.code.isNotEmpty()) {
            SectionTitle("Room code", Modifier.padding(top = 14.dp))
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(net.gamernova.controltogether.Streamer.hideCode(room.code), style = MaterialTheme.typography.headlineSmall, modifier = Modifier.weight(1f))
                CtButton("Copy", primary = false, onClick = {
                    (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager)
                        .setPrimaryClip(ClipData.newPlainText("Room code", room.code.replace(" ", "")))
                }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
            Text("Friends type it under Join, in the app or on play.controltogether.com.", style = MaterialTheme.typography.bodySmall)
        }
        // Supporters: the room link, under the room code as on the desktop
        RoomLinkInPanel(room)
        if (host.setup.listed)
            Note(if (room.listed) "In Public rooms: anyone can find it." else room.listProblem.ifEmpty { "Putting it on the list of public rooms…" })
        when (room.relay) {
            1 -> Note("Connecting to the relay…")
            2 -> Note("Friends join through the relay.")
            3 -> Note(if (room.relayFallback) "The relay did not take your key: friends join this device directly." else "The relay: ${room.relayError}")
        }
        upnpText(room)?.let { Note(it) }
        RoomSection(host, room)

        SectionTitle("Voice chat", Modifier.padding(top = 14.dp))
        ButtonRow(spacing = 6.dp) {
            CtButton(if (talking) "Stop talking" else "Talk", primary = !talking, onClick = { onTalk(!talking) },
                padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            if (talking) CtButton(if (muted) "Unmute" else "Mute", primary = false, onClick = { host.mute(!muted) },
                padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            onCamera?.let { cam ->
                CtButton(if (camera) "Camera off" else "Camera", primary = false, onClick = { cam(!camera) },
                    padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
        if (onCamera != null && host.device)
            Text("Your webcam goes to your friends while ControlTogether is in front.", style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(top = 6.dp))

        HowEverybodyPlays(host, room)

        SectionTitle("Who is here", Modifier.padding(top = 14.dp))
        room.players.forEach { p ->
            Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Avatar(p, pictures, talking = (p.media and 3) == 1)
                Spacer(Modifier.size(10.dp))
                Column(Modifier.weight(1f)) {
                    Text(p.name + if (p.host) " (you)" else "", style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    Text(
                        listOfNotNull(
                            if (p.inControl) "Plays now" else if (p.canControl && !host.device) "Plays" else "Watches",
                            playerTag(room, p.slot),
                            if (p.web) "in a web browser" else null,
                            if (p.slot in room.silenced) "muted for everybody" else null,
                            if (p.slot in room.keyMouse) "mouse and keyboard" else null,
                            if (p.slot in room.touching && host.setup.gameComputer) "controls the game computer" else null,
                            if (p.slot in room.touching && host.device) "controls this device" else null,
                        ).joinToString(" · "),
                        style = MaterialTheme.typography.bodySmall,
                    )
                    if (!p.host) GuestStatsLine(stats[p.slot]) { statsFor = p.slot }
                }
                if (!p.host) PlayerMenu(host, room, p, onTouchHelp = { touchHelp = true })
            }
        }
        if (touchHelp || tapsLost) {
            Text(
                if (tapsLost || net.gamernova.controltogether.RemoteTouch.on(context))
                    "A friend controls this device, but Android is not running \"ControlTogether: friends' control\" right now (it " +
                        "stops when the app was stopped or updated). In Accessibility, switch it off and on again: it works from then on."
                else "Letting friends control this device needs Android's permission once: in Accessibility, turn on " +
                    "\"ControlTogether: friends' control\". Then choose who may, here. It works only while you share, and reads " +
                    "nothing on your screen.",
                style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 6.dp),
            )
            ButtonRow(Modifier.padding(top = 8.dp)) {
                CtButton("Open Android's settings", onClick = {
                    touchHelp = false
                    host.tapsSeen()
                    runCatching { context.startActivity(Intent(android.provider.Settings.ACTION_ACCESSIBILITY_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
                }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                CtButton("Not now", primary = false, onClick = { touchHelp = false; host.tapsSeen() }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
        HostMusicSection(host, onOpen = { musicOpen = true })
        // Going live with this device's screen (one's console or game computer: in its own menu)
        if (host.device) {
            SectionTitle("Live streaming", Modifier.padding(top = 14.dp))
            LiveMenuSection()
        }
        // As the desktop's panel: Chat, with Open big for the whole chat
        SectionTitle("Chat", Modifier.padding(top = 14.dp)) {
            CtButton("Open big", primary = false, onClick = { chatOpen = true }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
        }
        HostChat(host, pictures)
        ButtonRow(Modifier.padding(top = 14.dp)) {
            CtButton("Stop sharing", primary = false, onClick = onStop, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            CtButton(closeLabel, onClick = onClose, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
}

@Composable
private fun Note(text: String) {
    Text(text, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 10.dp))
}

// ---- room controls: the invites one by one, the room's choices, what can be done with one player

/** An option that is on or off: its title, a line that explains it, the switch. */
@Composable
private fun Toggle(title: String, text: String, checked: Boolean, modifier: Modifier = Modifier, onChange: (Boolean) -> Unit) {
    Row(modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text(title, style = MaterialTheme.typography.titleSmall)
            Text(text, style = MaterialTheme.typography.bodySmall)
        }
        Switch(
            checked = checked, onCheckedChange = onChange,
            colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
        )
    }
}

/**
 * The invites as the desktop's invite menu has them, in its order: for a friend in the same network,
 * over the internet, over IPv6, and the link for a web browser, each to share or copy; and New invite
 * (a new one, or a new start for the next group), the new invite copied as the desktop does.
 */
@Composable
private fun InviteCard(host: HostShare, room: HostRoom) {
    val inv = room.invites
    val internet = inv.internet.ifEmpty { room.invite }
    val oneForAll = inv.lan.isNotEmpty() && inv.lan == internet
    if (inv.lan.isNotEmpty() && !oneForAll) InviteItem("For a friend in the same network", inv.lan, "Invite")
    InviteItem(if (oneForAll) "For a friend, at home or elsewhere" else "For a friend over the internet", internet, "Invite")
    if (inv.ipv6.isNotEmpty()) InviteItem("For a friend over the internet, IPv6", inv.ipv6, "Invite")
    val web = inv.web.ifEmpty { room.web }
    if (web.isNotEmpty()) InviteItem("For a friend without the app: a link for the web browser", web, "Link for a web browser")
    var asking by remember { mutableStateOf(false) }
    if (!asking) {
        CtButton("New invite…", primary = false, onClick = { asking = true }, modifier = Modifier.padding(top = 10.dp),
            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        return
    }
    Column(Modifier.padding(top = 10.dp).fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Ct.field).padding(12.dp)) {
        Text("The invites and links you handed out stop working. Who is in stays; whose connection breaks needs the new one to come back.",
            style = MaterialTheme.typography.bodySmall)
        CtButton("Make a new invite", onClick = { host.newInvite(); asking = false }, modifier = Modifier.padding(top = 8.dp),
            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        Text("Or start over for the next group: everybody leaves, the chat starts empty, the game goes on.",
            style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 12.dp))
        CtButton("End for everyone, new invite", onClick = { host.startOver(); asking = false }, modifier = Modifier.padding(top = 8.dp),
            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        CtButton("Keep the invite", primary = false, onClick = { asking = false }, modifier = Modifier.padding(top = 12.dp),
            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
    }
}

@Composable
private fun InviteItem(label: String, text: String, shareTitle: String) {
    Text(label, style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 10.dp, bottom = 6.dp))
    Handout(text, label, shareTitle)
}

/**
 * The room as the desktop's panel has it, in its order: the console asleep (and waking it), Open to
 * newcomers, Room size, Who gets in, who knocks; then PS and Share for guests (on the desktop under Who
 * plays, which is How everybody plays here).
 */
@Composable
private fun RoomSection(host: HostShare, room: HostRoom) {
    val waking by host.waking.collectAsState()
    if (room.asleep) {
        Row(Modifier.fillMaxWidth().padding(top = 12.dp).clip(RoundedCornerShape(14.dp)).background(Ct.field).padding(12.dp),
            verticalAlignment = Alignment.CenterVertically) {
            Text("☾", color = Color(0xFFC4B5FD), style = MaterialTheme.typography.titleLarge, modifier = Modifier.padding(end = 10.dp))
            Text(if (waking) "Waking the console…" else "The console is asleep. Wake it to play on.", style = MaterialTheme.typography.bodyMedium,
                color = Ct.textSoft, modifier = Modifier.weight(1f))
            if (!waking) CtButton("Wake the console", onClick = { host.wakeOwn?.invoke() }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
    Toggle("Open to newcomers", if (!room.locked) "Switch off to keep the room as it is" else "Closed: nobody new gets in", !room.locked,
        Modifier.padding(top = 12.dp)) { host.lock(!it) }
    // How many may be in, changed while playing; fewer than are in removes nobody
    Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
        val places = room.maxGuests
        val here = room.players.size
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text("Room size", style = MaterialTheme.typography.titleSmall)
            Text(
                (if (places == 1) "You and 1 friend" else "You and up to $places friends") + " · " +
                    (if (here > places + 1) "$here here: nobody new gets in" else "$here here"),
                style = MaterialTheme.typography.bodySmall, color = if (here > places + 1) Ct.wait else Color.Unspecified,
            )
        }
        // As the desktop's stepper: the room's people, the host too (2 to 8, or 16 with a relay)
        CtButton("−", primary = false, enabled = places > 1, onClick = { host.roomSize(places - 1) },
            padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
        Text("${places + 1}", style = MaterialTheme.typography.titleMedium, modifier = Modifier.padding(horizontal = 12.dp))
        CtButton("+", primary = false, enabled = places < room.maxGuestsLimit, onClick = { host.roomSize(places + 1) },
            padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
    }
    // Open to newcomers: how they get in (the words of the room list)
    if (!room.locked) {
        SectionTitle("Who gets in", Modifier.padding(top = 10.dp))
        ButtonRow(spacing = 6.dp) {
            listOfNotNull(2 to "Ask to join", 1 to "Join as viewers", if (host.device) null else 0 to "Join and play").forEach { (p, label) ->
                CtButton(label, primary = room.policy == p, onClick = { host.joinPolicy(p) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
    }
    // Who knocks
    room.pending.forEach { k ->
        Row(Modifier.fillMaxWidth().padding(top = 8.dp).clip(RoundedCornerShape(14.dp)).background(Ct.field).padding(horizontal = 12.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text("${k.name.ifBlank { "?" }} wants to join", style = MaterialTheme.typography.titleSmall)
                if (k.web) Text("From a web browser", style = MaterialTheme.typography.bodySmall)
            }
            CtButton("Let in", onClick = { host.admit(k, true) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
            Spacer(Modifier.size(6.dp))
            CtButton("No", primary = false, onClick = { host.admit(k, false) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
        }
    }
    if (!host.device)
        Toggle("PS and Share for guests", "Off: only you open the console's menu or capture", room.systemButtons, Modifier.padding(top = 10.dp)) {
            host.systemButtons(it)
        }
}

/** What can be done with one friend, as the desktop's player menu: play or watch, mouse and keyboard, the computer, muting, removing. */
@Composable
private fun PlayerMenu(host: HostShare, room: HostRoom, p: Player, onTouchHelp: () -> Unit) {
    val context = LocalContext.current
    var open by remember { mutableStateOf(false) }
    val mutedHere by host.mutedHere.collectAsState()
    Box {
        CtButton("More", primary = false, onClick = { open = true }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
        DropdownMenu(expanded = open, onDismissRequest = { open = false }, modifier = Modifier.remoteLayer("a menu")) {
            val control = p.slot in room.touching
            val allowed = p.slot in room.keyMouse
            val silenced = p.slot in room.silenced
            val muted = p.slot in mutedHere
            val name = p.name.ifBlank { "Player ${p.slot + 1}" }
            if (host.setup.gameComputer && room.keyMouseNewcomers)
                DropdownMenuItem(text = { Text(if (allowed) "No mouse and keyboard" else "Allow mouse and keyboard") },
                    onClick = { open = false; host.keyMouse(p.slot, !allowed) })
            // Remote desktop: in a private room only, as the desktop's
            if (host.setup.gameComputer && !host.setup.listed)
                DropdownMenuItem(text = { Text(if (control) "Take back the game computer" else "Let them control the game computer") },
                    onClick = { open = false; host.letTouch(p.slot, !control) })
            if (host.device)
                DropdownMenuItem(text = { Text(if (control) "Take back control" else "Let them control this device") }, onClick = {
                    open = false
                    // Off in Android's settings, or on there but not running: how to switch it on first
                    if (!control && !net.gamernova.controltogether.RemoteTouch.active) onTouchHelp() else host.letTouch(p.slot, !control)
                })
            // While only the host controls, letting somebody play would change nothing yet
            if (!host.device)
                DropdownMenuItem(text = { Text(if (p.canControl) "Only let them watch" else "Let them play") }, enabled = room.mode != "host",
                    onClick = { open = false; host.letPlay(p.slot, !p.canControl) })
            DropdownMenuItem(text = { Text(if (muted) "Hear $name again" else "Mute $name for me") },
                onClick = { open = false; host.muteHere(p.slot, !muted) })
            DropdownMenuItem(text = { Text(if (silenced) "Let everybody hear them again" else "Mute for everybody") },
                onClick = { open = false; host.silence(p.slot, !silenced) })
            androidx.compose.material3.HorizontalDivider(color = Ct.line)
            DropdownMenuItem(text = { Text("Remove from the session", color = Ct.bad) }, onClick = { open = false; host.kick(p.slot) })
            DropdownMenuItem(text = { Text("Remove and block", color = Ct.bad) }, onClick = { open = false; host.block(p.slot) })
        }
    }
}

/** What the router said about the ports (UPnP), in the desktop's words; null while there is nothing to say. */
fun upnpText(room: HostRoom): String? {
    if (room.upnpState != 2) return null
    fun words(ports: List<Int>) = ports.sorted().let { if (it.size <= 1) "UDP port ${it.firstOrNull() ?: room.port}" else "UDP ports ${it.dropLast(1).joinToString(", ")} and ${it.last()}" }
    val asked = room.upnpPorts.map { it.first }
    when (room.upnpProblem) {
        1 -> return "Your router did not answer when asked to open the ports (UPnP is off there, or it has none). If a friend cannot connect, forward ${words(asked)} to this device yourself."
        2 -> return "Your router has no internet address of its own: it is behind your provider's network or another router, so forwarding ports cannot help on this connection. Where a friend cannot get in, a relay helps (Settings › Hosting)."
    }
    val opened = room.upnpPorts.filter { it.second == 1 }.map { it.first }
    val forwarded = room.upnpPorts.filter { it.second == 2 }.map { it.first }
    val taken = room.upnpPorts.filter { it.second == 3 }.map { it.first }
    val refused = room.upnpPorts.filter { it.second == 4 }.map { it.first }
    val out = mutableListOf<String>()
    if (opened.isNotEmpty() || forwarded.isNotEmpty()) {
        val what = words(opened + forwarded)
        val all = taken.isEmpty() && refused.isEmpty() && opened.size + forwarded.size == asked.size
        out += if (forwarded.isEmpty()) "The app opened $what on your router for this session" + (if (all) ", so friends get in whatever their own router is like." else ".")
            else "Your router forwards $what to this device" + (if (all) ", so friends get in whatever their own router is like." else ".")
    }
    if (taken.isNotEmpty())
        out += "Your router already forwards ${words(taken)} to another device, so the app left it alone. If a friend cannot connect, change that in the router, or choose another port under Settings › Hosting."
    if (refused.isNotEmpty()) out += "Your router did not open ${words(refused)}. If a friend cannot connect, forward it to this device yourself."
    return out.joinToString(" ").ifEmpty { null }
}

/** This device's own screen and sound, shared with friends: on the start page, next to one's consoles. */
@Composable
fun ThisDeviceCard(onShare: () -> Unit) {
    CtCard(Modifier.padding(top = 14.dp)) {
        Text("This device", style = MaterialTheme.typography.titleMedium)
        Text(
            "Share its screen and sound: friends watch what you play here and talk with you, in the app or a web browser.",
            style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 4.dp, bottom = 10.dp),
        )
        CtButton("Share this device", onClick = onShare, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
    }
}

/** Friends' webcams while sharing, and ours mirrored, as the tiles of a session show them. */
@Composable
fun HostCams(host: HostShare, modifier: Modifier = Modifier) {
    val cams by host.cams.collectAsState()
    val own by host.ownCam.collectAsState()
    val camera by host.camera.collectAsState()
    val room by host.room.collectAsState()
    val shown = room.players.filter { !it.host && (it.media and 4) != 0 && cams[it.slot] != null }
    if (shown.isEmpty() && !(camera && own != null)) return
    Column(modifier, verticalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(6.dp)) {
        shown.forEach { p -> CamTile(cams[p.slot]!!, p.name, mirror = false) }
        if (camera) own?.let { CamTile(it, "You", mirror = true) }
    }
}
