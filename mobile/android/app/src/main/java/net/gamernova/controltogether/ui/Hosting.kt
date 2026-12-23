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
import net.gamernova.controltogether.Clips
import net.gamernova.controltogether.FriendCard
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

@Composable
private fun Handout(text: String, label: String, shareTitle: String) { // something to send on: the text in a box, Share and Copy
    val context = LocalContext.current
    // Streamer mode (Settings › General): Share and Copy still give the whole of it
    Text(net.gamernova.controltogether.Streamer.hide(text), style = MaterialTheme.typography.bodySmall, maxLines = 2, overflow = TextOverflow.Ellipsis,
        modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).background(Ct.field).padding(10.dp))
    ButtonRow(Modifier.padding(top = 8.dp)) {
        CtButton("Share", onClick = {
            val i = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text)
            // A TV may have nothing to share with: Copy still works
            if (runCatching { context.startActivity(Intent.createChooser(i, shareTitle)) }.isFailure) noApp(context, "Nothing here can share it. Copy it instead.")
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
    /** The panel is the app's page (sharing this device, Just talk): Back leaves it as its top button does. */
    page: Boolean = false,
) {
    // Our own music: its player in the panel's place while open
    var musicOpen by remember { mutableStateOf(false) }
    var chatOpen by remember { mutableStateOf(false) }
    // A TV's remote: Back closes the chat, then leaves this page as its top button does (to the background), never
    // the room: on Android 11 and older Back at the bottom finished the app and so stopped the sharing for everybody.
    // The music player has its own Back (MusicSheet.kt).
    androidx.activity.compose.BackHandler(enabled = !musicOpen && (page || chatOpen)) { if (chatOpen) chatOpen = false else onClose() }
    if (musicOpen) {
        MusicPlayer(host.music, onClose = { musicOpen = false },
            Modifier.widthIn(max = 880.dp).fillMaxWidth().padding(16.dp).heightIn(max = 720.dp).fillMaxHeight().remoteLayer("the music"))
        return
    }
    // The whole chat, as a guest's, in the panel's place while open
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
    val livePanel = rememberLivePanel()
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
            ConnectionPill(Connection(if (room.invite.isEmpty()) "Getting ready…" else if (host.talk) "Just talking" else "Sharing this device",
                waiting = room.invite.isEmpty())) { LiveBadge() }
            TopPill(closeLabel, "back", onClick = onClose)
            GoLivePill(livePanel)
            ClipPill { Clips.onCombo?.invoke() }
            if (onOtherScreen != null) TopPill("Move to the other screen", "monitor", onClick = onOtherScreen)
            LiveDockMenus()
        }
        LivePanel(livePanel)
        Column(
            Modifier.fillMaxWidth().then(if (whole) Modifier else Modifier.weight(1f)).clip(RoundedCornerShape(22.dp)).background(Sm.panel)
                .border(1.dp, Sm.edge, RoundedCornerShape(22.dp))
                .then(if (whole) Modifier else Modifier.verticalScroll(rememberScrollState())).padding(16.dp),
            verticalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(10.dp),
        ) {
            // Nobody here yet, or a friend who could not get in: the desktop's card over the game, here the page's first part
            val friendCard by host.friendCard.collectAsState()
            val card = friendCard.shown(room)
            if (card != FriendCard.None) FirstFriendCard(failed = card == FriendCard.Failed, room = room, overGame = false, modifier = Modifier.fillMaxWidth(),
                game = !host.talk, onClose = { host.closeFriendCard() })
            HostRoomPanel(host, onTalk = onTalk, onCamera = onCamera, onVoiceSettings = onVoiceSettings, onFriends = onFriends,
                onChat = { chatOpen = true }, onMusic = { musicOpen = true }, helpAbove = card == FriendCard.Failed, onStop = onStop)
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

/**
 * Why some friends over the internet may not get in (friendsReach), in the desktop's words; null while
 * there is nothing to say. What the router answered (upnpText) and what helps a friend who could not
 * (HostRoom.helpSteps) are said on their own.
 */
fun internetText(room: HostRoom): String? {
    if (room.meetTaken) return "Another session already uses this invite, so friends over the internet do not find yours. Make a new invite and send that one."
    if (room.relay != 0 && !room.relayFallback) return null
    val open = room.upnpState == 2 && room.upnpProblem == 0 && room.upnpPorts.isNotEmpty() && room.upnpPorts.all { it.second == 1 || it.second == 2 }
    // No address of one's own on the internet: a forwarded port cannot help
    val noPublic = room.upnpState == 2 && room.upnpProblem == 2
    if (room.meet == 2 && !open && room.unreached == 0) {
        if (room.mapping == 2)
            return "Your router gives every connection a new port (symmetric NAT). Friends with an ordinary router may still get in" +
                (if (noPublic) "." else "; if not, forward UDP port ${room.port}.")
        if (room.stunSilent)
            return "No STUN server answers, so friends cannot be told this device's address on the internet. Over IPv6 it may still work" +
                (if (noPublic) "." else "; otherwise forward UDP port ${room.port}.")
    }
    if (room.meet != 3) return null
    return when {
        open -> "The meeting point cannot be reached, so friends in a web browser cannot find you. Your router forwards UDP port ${room.port} to this device, so friends with the app get in with the Internet invite."
        noPublic -> "The meeting point cannot be reached, so friends over the internet cannot find you."
        else -> "The meeting point cannot be reached: friends over the internet need UDP port ${room.port} forwarded to this device."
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
