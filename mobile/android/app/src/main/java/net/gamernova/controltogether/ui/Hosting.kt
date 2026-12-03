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
import androidx.compose.material3.OutlinedTextField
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
import net.gamernova.controltogether.HostSetup
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.Keep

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
                    DropdownMenu(expanded = langOpen, onDismissRequest = { langOpen = false }, modifier = Modifier.heightIn(max = 360.dp)) {
                        DropdownMenuItem(text = { Text("Any language") }, onClick = { lang = ""; langOpen = false })
                        RoomLanguages.forEach { (code, label) ->
                            DropdownMenuItem(text = { Text(label) }, onClick = { lang = code; langOpen = false })
                        }
                    }
                }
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
                    onStart(HostSetup(policy, listed, title, game, lang, console, console == "pc", device,
                        titleId = if (game.trim() == playing.trim()) titleId else ""))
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
    OutlinedTextField(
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
    Text(text, style = MaterialTheme.typography.bodySmall, maxLines = 2, overflow = TextOverflow.Ellipsis,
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
    // Our own music: its player in the panel's place while open
    var musicOpen by remember { mutableStateOf(false) }
    if (musicOpen) {
        MusicPlayer(host.music, onClose = { musicOpen = false },
            Modifier.widthIn(max = 880.dp).fillMaxWidth().padding(16.dp).heightIn(max = 720.dp).fillMaxHeight())
        return
    }
    // The whole chat, as a guest's (answers, reactions, who has read it), in the panel's place while open
    var chatOpen by remember { mutableStateOf(false) }
    if (chatOpen) {
        val chat by host.chat.collectAsState()
        androidx.compose.runtime.LaunchedEffect(chat.size) { chat.lastOrNull()?.let { host.chatRead(it.seq) } }
        ChatPanel(host, 0, room.players, onClose = { chatOpen = false },
            Modifier.widthIn(max = 560.dp).fillMaxWidth().padding(16.dp).heightIn(max = 680.dp).fillMaxHeight().clip(RoundedCornerShape(22.dp)))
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
                Text("Send them this invite: they join with the app, here or on a computer.", style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.padding(top = 6.dp, bottom = 8.dp))
                Handout(room.invite, "Invite", "Invite")
            }
        }
        if (room.code.isNotEmpty()) {
            SectionTitle("Room code", Modifier.padding(top = 14.dp))
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(room.code, style = MaterialTheme.typography.headlineSmall, modifier = Modifier.weight(1f))
                CtButton("Copy", primary = false, onClick = {
                    (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager)
                        .setPrimaryClip(ClipData.newPlainText("Room code", room.code.replace(" ", "")))
                }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
            Text("Friends type it under Join, in the app or on play.controltogether.com.", style = MaterialTheme.typography.bodySmall)
        }
        // Supporters: the room link, under the room code as on the desktop
        RoomLinkInPanel(room)
        if (room.web.isNotEmpty()) {
            SectionTitle("For friends without the app", Modifier.padding(top = 14.dp))
            Text("They open this link in their web browser.", style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(bottom = 8.dp))
            Handout(room.web, "Link", "Link for a web browser")
        }
        if (host.setup.listed)
            Note(if (room.listed) "In Public rooms: anyone can find it." else room.listProblem.ifEmpty { "Putting it on the list of public rooms…" })
        when (room.relay) {
            1 -> Note("Connecting to the relay…")
            2 -> Note("Friends join through the relay.")
            3 -> Note(if (room.relayFallback) "The relay did not take your key: friends join this device directly." else "The relay: ${room.relayError}")
        }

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
                        ).joinToString(" · "),
                        style = MaterialTheme.typography.bodySmall,
                    )
                    if (!p.host) GuestStatsLine(stats[p.slot]) { statsFor = p.slot }
                }
                if (!p.host && host.device) {
                    val on = p.slot in room.touching
                    CtButton(if (on) "No taps" else "Let them tap", primary = false, onClick = {
                        if (!on && !net.gamernova.controltogether.RemoteTouch.on(context)) touchHelp = true
                        else host.letTouch(p.slot, !on)
                    }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
                    Spacer(Modifier.size(6.dp))
                }
                if (!p.host) CtButton("Remove", primary = false, onClick = { host.kick(p.slot) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
            }
        }
        if (touchHelp) {
            Text(
                "Friends' taps need Android's permission once: in Accessibility, turn on \"ControlTogether: friends' taps\". " +
                    "Then let each friend tap here. It works only while you share, and reads nothing on your screen.",
                style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 6.dp),
            )
            ButtonRow(Modifier.padding(top = 8.dp)) {
                CtButton("Open Android's settings", onClick = {
                    touchHelp = false
                    runCatching { context.startActivity(Intent(android.provider.Settings.ACTION_ACCESSIBILITY_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
                }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                CtButton("Not now", primary = false, onClick = { touchHelp = false }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
        room.pending.forEach { k ->
            Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("${k.name} would like to join" + if (k.web) " from a web browser" else "", style = MaterialTheme.typography.titleSmall,
                    modifier = Modifier.weight(1f))
                CtButton("Let in", onClick = { host.admit(k, true) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
                Spacer(Modifier.size(6.dp))
                CtButton("No", primary = false, onClick = { host.admit(k, false) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
            }
        }
        HostMusicSection(host, onOpen = { musicOpen = true })
        // As the desktop's panel: Chat, with Open big for the whole chat
        SectionTitle("Chat", Modifier.padding(top = 14.dp)) {
            CtButton("Open big", primary = false, onClick = { chatOpen = true }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
        }
        HostChat(host, pictures)
        ButtonRow(Modifier.padding(top = 14.dp)) {
            CtButton(if (room.locked) "Open again" else "Close the room", primary = false, onClick = { host.lock(!room.locked) },
                padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            CtButton("Stop sharing", primary = false, onClick = onStop, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            CtButton(closeLabel, onClick = onClose, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
}

@Composable
private fun Note(text: String) {
    Text(text, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 10.dp))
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
