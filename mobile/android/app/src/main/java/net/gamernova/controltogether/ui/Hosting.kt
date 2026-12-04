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
                    DropdownMenu(expanded = langOpen, onDismissRequest = { langOpen = false }, modifier = Modifier.heightIn(max = 360.dp)) { MenuLayer {
                        DropdownMenuItem(text = { Text("Any language") }, onClick = { lang = ""; langOpen = false })
                        RoomLanguages.forEach { (code, label) ->
                            DropdownMenuItem(text = { Text(label) }, onClick = { lang = code; langOpen = false })
                        }
                    } }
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
 * Sharing this device: its own page while it runs (the device's screen is what friends see), in the
 * design of the stream menu's room panel (HostRoomPanel, HostRoom.kt): the connection and the ways
 * out along the top, then the room, the players, the voice chat and the chat.
 */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
fun HostPanel(
    host: HostShare, onStop: () -> Unit, onClose: () -> Unit, onTalk: (Boolean) -> Unit, closeLabel: String = "Back to the game",
    /** Our webcam on or off (the app asks for the camera first); null where there is none (a TV). */
    onCamera: ((Boolean) -> Unit)? = null,
    /** Two built-in screens (the AYN Thor): the app onto the other one; null with one screen. */
    onOtherScreen: (() -> Unit)? = null,
    /** Friends and Voice & webcam…, where the app has them. */
    onFriends: () -> Unit = {},
    onVoiceSettings: () -> Unit = {},
) {
    // Our own music: its player in the panel's place while open
    var musicOpen by remember { mutableStateOf(false) }
    if (musicOpen) {
        MusicPlayer(host.music, onClose = { musicOpen = false },
            Modifier.widthIn(max = 880.dp).fillMaxWidth().padding(16.dp).heightIn(max = 720.dp).fillMaxHeight().remoteLayer("the music"))
        return
    }
    // The whole chat, as a guest's, in the panel's place while open
    var chatOpen by remember { mutableStateOf(false) }
    if (chatOpen) {
        val room by host.room.collectAsState()
        val chat by host.chat.collectAsState()
        androidx.compose.runtime.LaunchedEffect(chat.size) { chat.lastOrNull()?.let { host.chatRead(it.seq) } }
        ChatPanel(host, 0, room.players, onClose = { chatOpen = false },
            Modifier.widthIn(max = 560.dp).fillMaxWidth().padding(16.dp).heightIn(max = 720.dp).fillMaxHeight().remoteLayer("the chat"))
        return
    }
    val room by host.room.collectAsState()
    val screen = LocalCtScreen.current
    // A short screen (a phone sideways, the Thor): the whole page scrolls, the top with it; else the room scrolls under the top
    val whole = screen.short
    Column(
        Modifier.fillMaxHeight().widthIn(max = if (screen.twoColumns) 640.dp else 560.dp).fillMaxWidth()
            .then(if (whole) Modifier.verticalScroll(rememberScrollState()) else Modifier).padding(horizontal = 16.dp, vertical = 12.dp),
        verticalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(10.dp),
    ) {
        // The connection and the ways out on one line where they fit, as the stream menu's top bar
        androidx.compose.foundation.layout.FlowRow(
            horizontalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(8.dp),
            verticalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(8.dp),
        ) {
            ConnectionPill(Connection(if (room.invite.isEmpty()) "Getting ready…" else "Sharing this device", waiting = room.invite.isEmpty())) { LiveBadge() }
            TopPill(closeLabel, "back", onClick = onClose)
            GoLivePill()
            if (onOtherScreen != null) TopPill("Move to the other screen", "monitor", onClick = onOtherScreen)
            LiveDockMenus()
        }
        LiveProblem()
        Column(
            Modifier.fillMaxWidth().then(if (whole) Modifier else Modifier.weight(1f)).clip(RoundedCornerShape(22.dp)).background(Sm.panel)
                .border(1.dp, Sm.edge, RoundedCornerShape(22.dp))
                .then(if (whole) Modifier else Modifier.verticalScroll(rememberScrollState())).padding(16.dp),
            verticalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(10.dp),
        ) {
            HostRoomPanel(host, onTalk = onTalk, onCamera = onCamera, onVoiceSettings = onVoiceSettings, onFriends = onFriends,
                onChat = { chatOpen = true }, onMusic = { musicOpen = true }, onStop = onStop)
        }
    }
}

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
