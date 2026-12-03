// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.os.SystemClock
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.GuestStat
import net.gamernova.controltogether.HostKeep
import net.gamernova.controltogether.HostNative
import net.gamernova.controltogether.HostRoom
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.Keep
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.RoomLinks
import org.json.JSONObject

// While hosting from this device, as the desktop's: who controls and who plays when one plays at a
// time (gui/src/qml/WhoPlays.qml), each their own controller on a game computer, its modes for
// friends, each guest's statistics (a line under their name, every number at a tap), the supporter's
// room link (here and in Settings).

private val small = PaddingValues(horizontal = 12.dp, vertical = 7.dp)

/** An option: a clear title, the line that explains it, its switch. */
@Composable
private fun Toggle(title: String, text: String, on: Boolean, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text(title, style = MaterialTheme.typography.titleSmall)
            Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
        }
        Switch(
            checked = on, onCheckedChange = onChange,
            colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
        )
    }
}

@Composable
private fun Label(text: String) {
    Text(text.uppercase(), style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft, modifier = Modifier.padding(top = 10.dp, bottom = 6.dp))
}

@Composable
private fun Hint(text: String) {
    Text(text, style = MaterialTheme.typography.bodySmall, color = Ct.textDim, modifier = Modifier.padding(top = 6.dp))
}

/** A clock as the desktop's: 4:05, or 1:02:03. */
private fun clock(ms: Long): String {
    val total = (ms + 999) / 1000
    val h = total / 3600
    val m = (total % 3600) / 60
    val s = total % 60
    return if (h > 0) "%d:%02d:%02d".format(h, m, s) else "%d:%02d".format(m, s)
}

/**
 * Who controls, as the desktop's Play Together panel (PlayTogetherBar.qml) with its Who plays when one
 * plays at a time (WhoPlays.qml): Together, One at a time, Only me, and Each their own where the
 * source takes several controllers (a game computer); whoever picks up, the host deciding or taking
 * turns; each friend's player; a game computer's modes for friends.
 */
@Composable
fun HowEverybodyPlays(host: HostShare, room: HostRoom) {
    SectionTitle("Who controls", Modifier.padding(top = 14.dp))
    if (host.device) {
        Text("Your friends watch: a phone takes no controller from outside. A friend you let tap can touch your screen from theirs.",
            style = MaterialTheme.typography.bodySmall)
        return
    }
    val modes = buildList {
        add(Triple(0, "together", "Together"))
        add(Triple(1, "turns", "One at a time"))
        add(Triple(2, "host", "Only me"))
        if (room.eachOwn) add(Triple(3, "each", "Each their own"))
    }
    ButtonRow(spacing = 6.dp) {
        modes.forEach { (m, key, label) -> CtButton(label, primary = room.mode == key, onClick = { host.mode(m) }, padding = small) }
    }
    Hint(
        when (room.mode) {
            "turns" -> "One player at a time, the others rest."
            "host" -> "Your friends watch."
            "each" -> "Every player is a player of their own: you 1, your friends 2, 3 and 4."
            else -> "Everybody's buttons count at the same time."
        }
    )
    if (room.mode == "turns") WhoPlays(host, room)
    if (room.mode == "each") EachTheirOwn(host, room)
    // A SteamOS game computer: friends switch its modes and use Steam's own menus too
    room.gc?.takeIf { it.mode > 0 }?.let { gc ->
        Toggle("Mode switch for guests",
            "Off: only you switch ${host.sourceName.ifBlank { "the game computer" }} between Game Mode and Desktop Mode, and only you use Steam's own menus there",
            gc.guestsSwitchModes) { host.guestsSwitchModes(it) }
    }
}

/** One at a time, for the host: who plays, and the turns with their clock, order and choices. */
@Composable
private fun WhoPlays(host: HostShare, room: HostRoom) {
    val c = room.control
    val nameOf = { slot: Int -> if (slot == 0) "You" else room.players.firstOrNull { it.slot == slot }?.name?.ifBlank { null } ?: "Player ${slot + 1}" }
    val possessive = { slot: Int -> if (slot == 0) "Your turn" else "${nameOf(slot)}'s turn" }
    Label("Who plays")
    ButtonRow(spacing = 6.dp) {
        listOf("Whoever picks up", "You decide", "Taking turns").forEachIndexed { i, label ->
            CtButton(label, primary = c.policyIndex == i, onClick = { host.turnPolicy(i) }, padding = small)
        }
    }
    Hint(listOf("Whoever moves takes over; the others rest.", "Only the player you pick plays. Pick somebody below, yourself too.",
        "Everybody plays in turn, on a clock or until they pass it on.")[c.policyIndex])

    if (c.policyIndex == 1) {
        // Everybody who may play, the one who plays lit
        ButtonRow(Modifier.padding(top = 8.dp), spacing = 6.dp) {
            room.playable.forEach { slot ->
                CtButton(nameOf(slot) + if (c.holder == slot) "  🎮" else "", primary = c.holder == slot, onClick = { host.giveControl(slot) }, padding = small)
            }
        }
        Toggle("They may pass it on", "The player can hand the controller to somebody else, or back to you", c.mayPass) { host.mayPass(it) }
    }

    if (c.policyIndex == 2) {
        // Whose turn, the clock, and what the host can do about it
        var now by remember { mutableLongStateOf(SystemClock.elapsedRealtime()) }
        LaunchedEffect(c) {
            while (c.turnMs > 0 && !c.paused) {
                now = SystemClock.elapsedRealtime()
                delay(250)
            }
        }
        val left = c.leftNow(now)
        Column(
            Modifier.fillMaxWidth().padding(top = 10.dp).clip(RoundedCornerShape(14.dp)).background(Ct.brandFrom.copy(alpha = 0.10f))
                .border(1.dp, Ct.brandFrom.copy(alpha = 0.45f), RoundedCornerShape(14.dp)).padding(12.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(if (c.holder >= 0) possessive(c.holder) else "", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.ExtraBold,
                    maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                Text(if (c.turnMs > 0) clock(left) else "No clock", fontFamily = FontFamily.Monospace, fontWeight = FontWeight.ExtraBold, fontSize = 20.sp,
                    color = if (c.paused) Ct.wait else if (c.turnMs > 0 && left <= 30000) Ct.bad else Ct.focus)
            }
            Text(
                when {
                    c.paused -> "Paused: the clock stands still."
                    c.next >= 0 -> "Next: ${nameOf(c.next)}"
                    else -> "Nobody else can play right now."
                },
                style = MaterialTheme.typography.bodySmall, color = Ct.textSoft, modifier = Modifier.padding(top = 4.dp),
            )
            ButtonRow(Modifier.padding(top = 8.dp), spacing = 6.dp) {
                if (c.turnMs > 0) CtButton(if (c.paused) "Go on" else "Pause", primary = false, onClick = { host.pauseTurns(!c.paused) }, padding = small)
                CtButton("Next player", primary = false, enabled = c.next >= 0, onClick = { host.nextTurn() }, padding = small)
                if (c.turnMs > 0) CtButton("5 minutes", primary = false, onClick = { host.extendTurn(5) }, padding = small)
            }
        }
        Label("Turn length")
        val lengths = listOf(5, 10, 15, 30, 0)
        val minutes = ((c.turnMs + 30000) / 60000).toInt()
        ButtonRow(spacing = 6.dp) {
            lengths.forEach { m ->
                CtButton(if (m == 0) "No clock" else "$m min", primary = minutes == m, onClick = { host.turnMinutes(m) }, padding = small)
            }
        }
        Hint(if (c.turnMs > 0) "Everybody sees the clock. The next player hears 30 seconds before."
            else "A turn lasts until the player passes it on, or you go to the next one.")
        Label("Order")
        c.order.forEachIndexed { i, slot ->
            Row(Modifier.fillMaxWidth().padding(vertical = 3.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("${i + 1}.", style = MaterialTheme.typography.titleSmall, color = Ct.textDim, modifier = Modifier.width(26.dp))
                Text(nameOf(slot), style = MaterialTheme.typography.titleSmall, color = if (c.holder == slot) Ct.focus else Ct.text,
                    fontWeight = if (c.holder == slot) FontWeight.ExtraBold else FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f))
                CtButton("↑", primary = false, enabled = i > 0, onClick = { host.moveInTurns(slot, -1) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
                Spacer(Modifier.width(4.dp))
                CtButton("↓", primary = false, enabled = i < c.order.size - 1, onClick = { host.moveInTurns(slot, 1) },
                    padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
                Spacer(Modifier.width(4.dp))
                CtButton("Now", primary = false, enabled = c.holder != slot, onClick = { host.giveControl(slot) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
            }
        }
        Toggle("You take turns too", "Off: only your friends take turns, you watch", c.hostTakesTurns) { host.hostTakesTurns(it) }
        Toggle("Skip who is away", "A turn passes on if its player presses nothing for a minute", c.skipAbsent) { host.skipAbsent(it) }
    }
}

/**
 * Each their own controller: you are player 1, every friend a player of their own (2 to 4), as the
 * desktop's player menu gives them (Player 2, Player 3, Player 4: whoever was it gets their old number).
 */
@Composable
private fun EachTheirOwn(host: HostShare, room: HostRoom) {
    room.players.filter { !it.host }.forEach { p ->
        val number = room.playerNumbers[p.slot] ?: 0
        Column(Modifier.fillMaxWidth().padding(top = 8.dp)) {
            Text(p.name + if (number > 0) " · P$number" else "", style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            ButtonRow(Modifier.padding(top = 4.dp), spacing = 6.dp) {
                listOf(2, 3, 4).forEach { n ->
                    CtButton("Player $n", primary = number == n, onClick = { host.playerNumber(p.slot, n) }, padding = small)
                }
            }
        }
    }
}

// ------------------------------------------------------------------ each guest's statistics

/** The dot by a guest's name: green, amber or red; grey while nothing is known. */
private fun healthColour(health: Int): Color = when (health) {
    1 -> Ct.good
    2 -> Ct.wait
    3 -> Ct.bad
    else -> Ct.textDim
}

/** Each guest's numbers, every second while the panel shows them. */
@Composable
fun rememberGuestStats(host: HostShare): Map<Int, GuestStat> {
    val stats by produceState(emptyMap<Int, GuestStat>(), host) {
        while (true) {
            value = withContext(Dispatchers.Default) { host.guestStats() }.associateBy { it.slot }
            delay(1000)
        }
    }
    return stats
}

/** A guest's line, as the desktop's: a dot for how they do, then what Settings chooses; a tap shows every number. */
@Composable
fun GuestStatsLine(stat: GuestStat?, onDetails: () -> Unit) {
    if (stat == null) return
    Row(Modifier.padding(top = 2.dp).clip(RoundedCornerShape(6.dp)).clickable(onClick = onDetails).padding(vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(8.dp).clip(CircleShape).background(healthColour(stat.health)))
        Spacer(Modifier.width(6.dp))
        Text(stat.line, style = MaterialTheme.typography.bodySmall, color = Ct.textSoft, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** Every number of a guest, with its frame times, as the desktop's card of a guest (Detailed), at a tap on its line. */
@Composable
fun GuestStatsCard(stat: GuestStat, onClose: () -> Unit) {
    Dialog(onDismissRequest = onClose) {
        Column(Modifier.widthIn(max = 420.dp).heightIn(max = 620.dp).verticalScroll(rememberScrollState())) {
            GuestNumbers(stat)
            ButtonRow(Modifier.padding(top = 10.dp)) { CtButton("Close", onClick = onClose, padding = PaddingValues(horizontal = 16.dp, vertical = 9.dp)) }
        }
    }
}

/** The desktop's card of a guest: its name with a dot and its route, every number, what is missing, its frame times. */
@Composable
fun GuestNumbers(stat: GuestStat) {
    Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Color(0xE015122B)).border(1.dp, Ct.line, RoundedCornerShape(14.dp))
        .padding(horizontal = 14.dp, vertical = 10.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(10.dp).clip(CircleShape).background(healthColour(stat.health)))
            Spacer(Modifier.width(8.dp))
            Text(stat.name, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
            Text(stat.routeWord, style = MaterialTheme.typography.bodySmall, color = Ct.textDim)
        }
        val ms = { v: Double -> if (v < 0) "–" else (if (v < 9.95) "%.1f".format(v) else "%d".format(Math.round(v))) + " ms" }
        val fps = { v: Double -> if (v < 0) "–" else "${Math.round(v)} fps" }
        val count = { v: Long -> if (v < 0) "–" else v.toString() }
        val tone = { v: Double, wait: Double, bad: Double -> if (v < 0) Ct.text else if (v < wait) Ct.good else if (v < bad) Ct.wait else Ct.bad }
        val ratio = if (stat.frameMs > 0 && stat.worstMs >= 0) stat.worstMs / stat.frameMs else -1.0
        val browser = stat.route == 2 || stat.route == 3
        val cells = listOf(
            Triple("Round trip", ms(stat.rtt), tone(stat.rtt, 80.0, 150.0)),
            Triple("Jitter", ms(stat.jitter), tone(stat.jitter, 5.0, 12.0)),
            Triple("Frames in", fps(stat.fps), Ct.text),
            Triple("Shown", fps(stat.shown), Ct.text),
            Triple("Frame time", ms(stat.frameMs), Ct.text),
            Triple("Worst", ms(stat.worstMs), tone(ratio, 4.0, 8.0)),
            Triple("Bit rate", if (stat.mbps < 0) "–" else "%.1f Mbps".format(stat.mbps), Ct.text),
            Triple("Loss", if (stat.loss < 0) "–" else "%.1f%%".format(stat.loss), tone(stat.loss, 1.0, 3.0)),
            Triple("Lost", count(stat.lost), if (stat.lost > 0) Ct.wait else Ct.text),
            Triple("Dropped", count(stat.dropped), if (stat.dropped > 0) Ct.wait else Ct.text),
            Triple("Decode", ms(stat.decode), Ct.text),
            Triple("Fell behind", if (browser) stat.fellBehind.toString() else "–", if (stat.fellBehind > 0) Ct.wait else Ct.text),
        )
        cells.chunked(2).forEach { pair ->
            Row(Modifier.fillMaxWidth().padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                pair.forEach { (title, value, colour) ->
                    Row(Modifier.weight(1f), verticalAlignment = Alignment.CenterVertically) {
                        Text(title, style = MaterialTheme.typography.bodySmall, color = Ct.textDim, modifier = Modifier.weight(1f))
                        Text(value, style = MaterialTheme.typography.titleSmall, color = colour)
                    }
                }
            }
        }
        if (stat.note.isNotEmpty()) Hint(stat.note)
        // Its frame times of the last seconds: a bar each, the usual one's height a quarter of the box
        if (stat.video && stat.reports && stat.frameTimes.isNotEmpty()) {
            val times = stat.frameTimes
            Canvas(Modifier.fillMaxWidth().padding(top = 12.dp).height(64.dp).clip(RoundedCornerShape(8.dp)).background(Ct.field)) {
                val usual = if (stat.frameMs > 0) stat.frameMs.toFloat() else (times.average().toFloat().coerceAtLeast(1f))
                val top = maxOf(usual * 4f, times.maxOrNull() ?: 0f)
                val w = size.width / times.size
                times.forEachIndexed { i, t ->
                    val h = (t / top).coerceIn(0f, 1f) * size.height
                    val colour = if (t >= usual * 4f) Ct.bad else if (t >= usual * 1.5f) Ct.wait else Ct.focus
                    drawLine(colour, Offset(i * w + w / 2, size.height), Offset(i * w + w / 2, size.height - h), strokeWidth = maxOf(1f, w * 0.7f))
                }
            }
        }
    }
}

// ------------------------------------------------------------------ the supporter's room link

/**
 * Supporters: one's room link, which leads to this session while it runs, as the desktop's panel has
 * it under the room code: a heart, the link, Room link to copy it (why it does not lead here comes as
 * a notice, as on the desktop).
 */
@Composable
fun RoomLinkInPanel(room: HostRoom) {
    val context = LocalContext.current
    if (room.roomLink.isEmpty()) return
    var copied by remember { mutableStateOf(false) }
    LaunchedEffect(copied) {
        if (copied) {
            delay(1500)
            copied = false
        }
    }
    Row(Modifier.fillMaxWidth().padding(top = 10.dp), verticalAlignment = Alignment.CenterVertically) {
        Text("♥", color = Color(0xFFFF8A87), fontSize = 13.sp)
        Spacer(Modifier.width(8.dp))
        Text(room.roomLink.removePrefix("https://"), style = MaterialTheme.typography.bodySmall, color = Ct.textSoft, maxLines = 1,
            overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
        Spacer(Modifier.width(8.dp))
        CtButton(if (copied) "Copied" else "Room link", primary = false, onClick = {
            (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText("Room link", room.roomLink))
            copied = true
        }, padding = small)
    }
}

/**
 * Settings › Your room link, as the desktop's Settings › Supporter: a name of one's own for a link
 * that always leads to the session one hosts (play.controltogether.com/r/name).
 */
@Composable
fun RoomLinkSettings(keep: Keep) {
    val context = LocalContext.current
    val hostKeep = remember { HostKeep(context) }
    val scope = rememberCoroutineScope()
    val valid = remember(keep.supporterKey) {
        keep.supporterKey.isNotBlank() && runCatching { JSONObject(Native.supporterCheck(keep.supporterKey)).optBoolean("valid") }.getOrDefault(false)
    }
    var typed by remember { mutableStateOf(hostKeep.roomLinkSpelling.ifEmpty { hostKeep.roomLinkName }) }
    var saved by remember { mutableStateOf(hostKeep.roomLinkName) }
    /** "", "free", "yours", "taken", "busy", or what went wrong. */
    var state by remember { mutableStateOf("") }
    var copied by remember { mutableStateOf(false) }
    LaunchedEffect(copied) {
        if (copied) {
            delay(1500)
            copied = false
        }
    }
    // As the desktop's field when its editing finishes: the name checked (or taken back when empty)
    fun use() {
        val t = typed.trim()
        val name = t.lowercase()
        if (t.isEmpty()) {
            hostKeep.roomLinkName = ""
            hostKeep.roomLinkSpelling = ""
            saved = ""
            state = ""
            return
        }
        if (Regex("^[A-Za-z0-9-]{3,24}$").matches(t).not() || RoomLinks.nameIn("r/$name") != name) {
            state = "3 to 24 of a–z, A–Z, 0–9 and -, starting and ending with a letter or digit."
            return
        }
        state = "busy"
        scope.launch {
            val answer = withContext(Dispatchers.IO) { RoomLinks.check(name, keep.supporterKey) }
            state = answer
            if (answer == "free" || answer == "yours") {
                hostKeep.roomLinkName = name
                hostKeep.roomLinkSpelling = if (t != name) t else ""
                saved = name
            }
        }
    }
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        // The desktop's group note: "With a supporter key" while there is none
        if (valid) SectionTitle("Your room link")
        else SectionTitle("Your room link") { Text("With a supporter key", style = MaterialTheme.typography.bodySmall, color = Ct.textDim) }
        CtCard {
            Column(Modifier.alpha(if (valid) 1f else 0.6f)) {
                Text("Name", style = MaterialTheme.typography.titleSmall)
                Text(
                    when (state) {
                        "free" -> "Yours now. Your app keeps it pointing at the session you host."
                        "yours" -> "Already yours."
                        "taken" -> "Somebody else has this name. Try another one."
                        "", "busy" -> "3 to 24 of a–z, 0–9 and -, with capitals as you like them in your room's previews; the link itself is in small letters. Whoever has the link can join like with an invite; with Ask to join you let each one in."
                        else -> state
                    },
                    style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp),
                )
                OutlinedTextField(
                    value = typed, onValueChange = { v -> if (v.length <= 24) { typed = v.filter { it.isLetterOrDigit() || it == '-' }; state = "" } },
                    enabled = valid, singleLine = true, placeholder = { Text("YourName", color = Ct.textDim) },
                    keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                    keyboardActions = KeyboardActions(onDone = { if (state != "busy") use() }),
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong, focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
                        cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
                    ),
                    textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                    modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
                )
            }
            if (saved.isNotEmpty()) {
                val link = remember(saved) { RoomLinks.url(saved) }
                Row(Modifier.fillMaxWidth().padding(top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f).padding(end = 12.dp)) {
                        Text(link, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        Text("Leads to the session you host right now; while you host none, it says so.", style = MaterialTheme.typography.bodySmall)
                    }
                    CtButton(if (copied) "Copied" else "Copy", primary = false, onClick = {
                        (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText("Room link", link))
                        copied = true
                    }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
        }
    }
}

/**
 * Settings › Stream statistics, for the host, as the desktop's: Your guests too (while statistics show),
 * and in Compact what each guest's line shows.
 */
@Composable
fun GuestStatsOptions(level: Int) {
    val context = LocalContext.current
    val hostKeep = remember { HostKeep(context) }
    var guests by remember { mutableStateOf(hostKeep.guestStats) }
    var items by remember { mutableIntStateOf(hostKeep.guestItems) }
    val choices = remember {
        runCatching {
            val a = org.json.JSONArray(HostNative.text(HostNative.guestStatsItems()))
            (0 until a.length()).map { a.getJSONObject(it) }.map { Triple(it.optInt("bit"), it.optString("title"), it.optString("text")) }
        }.getOrDefault(emptyList())
    }
    if (level <= 0) return
    Toggle("Your guests too", "While you host: a line for each guest, or in Detailed a card with every number and their frame times.", guests) {
        guests = it
        hostKeep.guestStats = it
    }
    if (level != 1 || !guests) return
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Text("Each guest's line", style = MaterialTheme.typography.titleSmall)
        Text("What it shows after the guest's name. A dot in front says how they do: green, amber or red.",
            style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
    }
    choices.forEach { (bit, title, text) ->
        Row(Modifier.padding(start = 12.dp)) {
            Toggle(title, text, items and bit != 0) { on ->
                items = if (on) items or bit else items and bit.inv()
                hostKeep.guestItems = items
            }
        }
    }
}

/**
 * Each guest over the game, under one's own statistics, as the desktop's: in Compact a line each (a
 * dot, the name, what Settings chooses), in Detailed a card each with every number and the frame times.
 */
@Composable
fun GuestStatsOverlay(host: HostShare, level: Int) {
    val context = LocalContext.current
    val on = remember { HostKeep(context).guestStats }
    if (level <= 0 || !on) return
    val stats = rememberGuestStats(host)
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        stats.values.sortedBy { it.slot }.forEach { s ->
            if (level == 1) {
                Row(Modifier.clip(RoundedCornerShape(8.dp)).background(Color.Black.copy(alpha = 0.55f)).padding(horizontal = 8.dp, vertical = 4.dp),
                    verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(8.dp).clip(CircleShape).background(healthColour(s.health)))
                    Spacer(Modifier.width(6.dp))
                    Text("${s.name} · ${s.line}", color = Color.White, style = MaterialTheme.typography.labelMedium, maxLines = 1)
                }
            } else {
                Box(Modifier.widthIn(max = 312.dp)) { GuestNumbers(s) }
            }
        }
    }
}

/** A friend's player in the game while each has their own controller ("Player 2"), for their row. */
fun playerTag(room: HostRoom, slot: Int): String? = room.playerNumbers[slot]?.let { "Player $it" }
