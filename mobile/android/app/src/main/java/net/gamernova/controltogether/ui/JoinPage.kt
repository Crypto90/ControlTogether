// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.ClipboardManager
import android.content.Context
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.Options
import net.gamernova.controltogether.Recent
import net.gamernova.controltogether.RoomLinks
import net.gamernova.controltogether.Rooms

/**
 * Join, as the desktop's one page (gui/src/qml/JoinDialog.qml): the invite or room code in the title
 * bar like an address, with Join (and Paste where there is a clipboard); who invites, as the link
 * says; waiting for the host inside the page, with Cancel. Under it Find a room and You join as at
 * the left from 900 dp, Recent sessions and the public rooms at the right; one under the other below
 * 900. Join… opens it at the invite, Browse public rooms at the rooms (in the search). On a phone and
 * a short screen (the AYN Thor's top one, a phone sideways) the filters fold away behind Filters.
 */
@Composable
internal fun JoinPage(
    /** Where it starts: at the invite, or at the public rooms (in the search). */
    atRooms: Boolean,
    tv: Boolean,
    name: String,
    avatar: ByteArray?,
    recent: List<Recent>,
    meet: Boolean,
    /** Joining one now, from this page: the host is looked for, or lets us in. */
    joining: JoinWait?,
    /** Why the last join did not work (the host's answer, the network's). */
    problem: String,
    onJoin: (String) -> Unit,
    onCancel: () -> Unit,
    onForgetRecent: (String) -> Unit,
    /** You join as › Change…: your name and picture. */
    onChangeProfile: () -> Unit,
    onClose: () -> Unit,
    /** What the field starts with (a link that came, the tests' invite). */
    startText: String = "",
) {
    val context = LocalContext.current
    val screen = LocalCtScreen.current
    val scope = rememberCoroutineScope()
    val options = remember { Options(context) }
    var text by remember { mutableStateOf(startText) }
    var error by remember { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }
    /** The room being joined from the list, for what is said while waiting. */
    var joiningTitle by remember { mutableStateOf("") }
    val filters = remember { RoomFilters() }
    val list = rememberRoomsList()
    val inviteFocus = remember { FocusRequester() }
    val searchFocus = remember { FocusRequester() }
    FirstFocus(if (atRooms) searchFocus else inviteFocus)

    fun join(input: String, title: String = "") {
        val t = input.trim()
        error = ""
        joiningTitle = title
        when {
            t.isEmpty() -> error = "Paste the invite your friend sent you, or type the twelve digits of their room code."
            Rooms.isRoomCode(t) -> {
                busy = true
                scope.launch {
                    val result = withContext(Dispatchers.IO) { runCatching { Rooms.resolveCode(t, options.roomsUrl ?: "") } }
                    busy = false
                    result.onSuccess { onJoin(it) }.onFailure { error = it.message ?: "The room code could not be looked up." }
                }
            }
            // A supporter's room link: where it leads right now (as the desktop's Join, before an invite)
            RoomLinks.nameIn(t).isNotEmpty() -> {
                busy = true
                scope.launch {
                    val result = withContext(Dispatchers.IO) { runCatching { RoomLinks.resolve(RoomLinks.nameIn(t)) } }
                    busy = false
                    // Joined by the link, so that Recent sessions keep it (it leads to whatever its owner hosts then)
                    result.onSuccess { onJoin(t) }.onFailure { error = it.message ?: "The room link could not be looked up." }
                }
            }
            Native.readInvite(t) != null -> onJoin(t)
            else -> error = "That is neither an invite link nor a room code (twelve digits)."
        }
    }

    val host = remember(text) { inviteHost(text) }
    val inlineBar = screen.width >= 760.dp || (screen.short && screen.width >= 600.dp)
    PageFrame(
        title = "Join a session",
        onBack = onClose,
        bar = {
            val address: @Composable (Modifier) -> Unit = { m ->
                AddressBar(text, { text = it; error = "" }, busy || joining != null, tv, inviteFocus, m, onJoin = { join(text) })
            }
            if (inlineBar) TitleRow("Join a session", onClose) { address(Modifier.weight(1f)) }
            else {
                TitleRow("Join a session", onClose)
                address(Modifier.fillMaxWidth().padding(top = 10.dp))
            }
            // Who invites, as the link says (the page's invite card says the same): "Crypto90 invites you to play on a PS5"
            val waitHere = joining != null && list.all.orEmpty().none { it.invite == joining.invite }
            if (host.first.isNotEmpty() && !waitHere) InviteFrom(host.first, host.second)
            if (waitHere) {
                val who = joiningTitle.ifEmpty { host.first }
                NoteBox(
                    when {
                        !joining!!.waiting -> "Looking for the host…"
                        joiningTitle.isNotEmpty() -> "Waiting for the host of “$joiningTitle” to let you in…"
                        who.isNotEmpty() -> "Waiting for $who to let you in…"
                        else -> "Waiting for the host to let you in…"
                    },
                    BadgeTone.Wait, Modifier.padding(top = 10.dp), leading = { DotPulse(Ct.wait) },
                    trailing = { PillButton("Cancel", onClick = onCancel, kind = "ghost", small = true) },
                )
            }
            val why = error.ifEmpty { problem }
            if (why.isNotEmpty() && joining == null) NoteBox(why, BadgeTone.Bad, Modifier.padding(top = 10.dp))
        },
    ) {
        BoxWithConstraints(Modifier.fillMaxSize()) {
            val gutter = pageGutter(screen)
            val inner = (maxWidth - gutter * 2).coerceAtMost(1336.dp)
            val wide = screen.twoColumns
            val folded = screen.narrow || screen.short
            val aside: @Composable (Modifier, Boolean) -> Unit = { m, sideBySide ->
                if (sideBySide) Row(m, horizontalArrangement = Arrangement.spacedBy(14.dp), verticalAlignment = Alignment.Top) {
                    Box(Modifier.weight(1f)) { FindRoomCard(filters, folded, searchFocus) }
                    Box(Modifier.weight(1f)) { YouJoinAsCard(name, avatar, options, onChangeProfile) }
                } else Column(m, verticalArrangement = Arrangement.spacedBy(14.dp)) {
                    FindRoomCard(filters, folded, searchFocus)
                    YouJoinAsCard(name, avatar, options, onChangeProfile)
                }
            }
            val rooms: @Composable () -> Unit = {
                RecentSessions(recent, meet, joining, onJoin = { join(it) }, onForget = onForgetRecent)
                PublicRoomsList(list, filters, joining, onJoin = { r -> join(r.invite, r.title.ifBlank { "${r.host}'s room" }) }, onCancel = onCancel)
            }
            if (wide) {
                // Find a room and You join as stay in view while the rooms scroll past (the desktop's sticky aside)
                val asideWidth = (inner * 0.26f).coerceIn(260.dp, 300.dp)
                Row(Modifier.fillMaxSize().padding(horizontal = gutter), horizontalArrangement = Arrangement.Center) {
                    Row(Modifier.widthIn(max = 1336.dp).fillMaxHeight()) {
                        aside(Modifier.width(asideWidth).fillMaxHeight().verticalScroll(rememberScrollState()).padding(top = 20.dp, bottom = 24.dp), false)
                        Spacer(Modifier.width(24.dp))
                        Column(Modifier.weight(1f).fillMaxHeight().verticalScroll(rememberScrollState()).padding(top = 20.dp, bottom = 24.dp)) { rooms() }
                    }
                }
            } else {
                Column(
                    Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = gutter).padding(top = if (screen.short) 12.dp else 20.dp, bottom = 24.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    // Side by side from 600 (and on a short screen from 520: the rooms come sooner)
                    aside(Modifier.fillMaxWidth(), inner >= 600.dp || (screen.short && inner >= 520.dp))
                    Spacer(Modifier.height(24.dp))
                    Column(Modifier.fillMaxWidth()) { rooms() }
                }
            }
        }
    }
}

/**
 * The invite field, as the desktop's: like an address bar, the link's icon in front, Join inside it;
 * Paste where there is a clipboard (not on a TV, where the field waits for OK and the remote's
 * keyboard types the room code).
 */
@Composable
private fun AddressBar(
    text: String, onText: (String) -> Unit, busy: Boolean, tv: Boolean, focus: FocusRequester, modifier: Modifier, onJoin: () -> Unit,
) {
    val context = LocalContext.current
    var focused by remember { mutableStateOf(false) }
    val shape = RoundedCornerShape(16.dp)
    Box(modifier.border(4.dp, Ct.heading.copy(alpha = 0.08f), RoundedCornerShape(20.dp)).padding(4.dp)) {
        Row(
            Modifier.fillMaxWidth().height(52.dp).clip(shape).background(Ct.card)
                .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Ct.heading.copy(alpha = 0.4f), shape)
                .padding(start = 16.dp, end = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            CtIcon("link", Modifier.size(18.dp), color = Ct.headingSoft)
            Spacer(Modifier.width(10.dp))
            PageField(
                text, onText, "Paste an invite or room link, or type a room code", Modifier.weight(1f),
                height = 48.dp, bare = true, hidden = net.gamernova.controltogether.Streamer.on, ime = ImeAction.Go, onGo = onJoin, focus = focus,
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.SemiBold, color = Ct.text),
                onFocus = { focused = it },
            )
            // While the field is empty (then Join has the room, as on the desktop)
            if (!tv && text.isEmpty()) {
                PillButton("Paste", kind = "ghost", small = true, onClick = {
                    val clip = (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).primaryClip
                    val pasted = clip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(context)?.toString().orEmpty().trim()
                    if (pasted.isNotBlank()) onText(pasted)
                })
                Spacer(Modifier.width(6.dp))
            }
            PillButton(if (busy) "Connecting…" else "Join", onClick = onJoin, enabled = !busy && text.isNotBlank(), modifier = Modifier.height(40.dp))
        }
    }
}

/** "Alex invites you to play on a PS5", as the desktop's line under the invite. */
@Composable
private fun InviteFrom(name: String, console: String) {
    Row(Modifier.fillMaxWidth().padding(top = 10.dp, start = 4.dp), verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(30.dp).clip(CircleShape).background(Brush.horizontalGradient(listOf(Ct.brandFrom, Ct.brandTo))), contentAlignment = Alignment.Center) {
            Text(name.codePoints().findFirst().let { if (it.isPresent) String(Character.toChars(it.asInt)).uppercase() else "" }, color = Color.White,
                style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold))
        }
        Spacer(Modifier.width(10.dp))
        val where = when (console) { "ps5" -> "on a PS5"; "ps4" -> "on a PS4"; "xbox" -> "on an Xbox"; "pc" -> "on a computer"; else -> "" }
        Text(if (where.isNotEmpty()) "$name invites you to play $where" else "$name invites you to play", color = Ct.text, maxLines = 1,
            overflow = TextOverflow.Ellipsis, style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.Bold))
    }
}

/**
 * Who invites, as the link says ("…#KEY?n=Crypto90&c=ps5", written by the host's app since 0.8.1;
 * the desktop's JoinDialog hostOf and the page's web/js/meet.js read it the same way): a name and a
 * console, or empty. Only ever shown as plain text.
 */
internal fun inviteHost(text: String): Pair<String, String> {
    val s = text.trim()
    val hash = s.lastIndexOf('#')
    if (hash < 0) return "" to ""
    val after = s.substring(hash + 1)
    val start = after.indexOfFirst { it == '?' || it == '&' }
    if (start < 0) return "" to ""
    var name = ""
    var console = ""
    for (part in after.substring(start + 1).split('&')) {
        if (!part.startsWith("n=") && !part.startsWith("c=")) continue
        val raw = part.substring(2)
        val value = runCatching { java.net.URLDecoder.decode(raw.replace("+", "%2B"), "UTF-8") }.getOrDefault(raw)
        if (part[0] == 'n') {
            val words = value.replace(Regex("[\\s\\u00a0\\u3000\\u2000-\\u200a]+"), " ")
                .replace(Regex("[\\u0000-\\u001f\\u007f-\\u009f\\u061c\\u200e\\u200f\\u202a-\\u202e\\u2066-\\u2069\\ufeff]"), "")
                .replace(Regex(" +"), " ").trim()
            val points = words.codePoints().limit(32).toArray()
            name = String(points, 0, points.size).trim()
        } else if (value in listOf("ps5", "ps4", "pc", "xbox")) console = value
    }
    return name to console
}

/**
 * You join as, as the desktop's: your picture and name, Change… (your name and picture), and With
 * my controller only (no picture or sound: in front of the host's own screen).
 */
@Composable
private fun YouJoinAsCard(name: String, avatar: ByteArray?, options: Options, onChange: () -> Unit) {
    var controllerOnly by remember { mutableStateOf(options.controllerOnly) }
    PageCard {
        SectionLabel("You join as")
        Row(Modifier.padding(top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
            val image = remember(avatar) { avatar?.let { runCatching { android.graphics.BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
            Box(Modifier.size(44.dp).clip(CircleShape).background(Ct.raised), contentAlignment = Alignment.Center) {
                if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.size(44.dp))
                else Text(name.take(1).uppercase().ifEmpty { "?" }, color = Ct.text, style = TextStyle(fontFamily = Jakarta, fontSize = 17.sp, fontWeight = FontWeight.Bold))
            }
            Spacer(Modifier.width(12.dp))
            Text(name.ifBlank { "Player" }, color = Ct.text, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f),
                style = TextStyle(fontFamily = Jakarta, fontSize = 16.sp, fontWeight = FontWeight.ExtraBold))
            Spacer(Modifier.width(10.dp))
            PillButton("Change…", onClick = onChange, kind = "ghost", small = true)
        }
        ControllerOnlyRow(controllerOnly) { controllerOnly = it; options.controllerOnly = it }
    }
}

/** With my controller only: the row is what one presses (the remote stops on it, OK switches it). */
@Composable
private fun ControllerOnlyRow(on: Boolean, onChange: (Boolean) -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(12.dp)
    Row(
        Modifier.fillMaxWidth().padding(top = 12.dp).clip(shape)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Switch) { onChange(!on) }
            .padding(vertical = 6.dp, horizontal = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text("With my controller only", color = Ct.text, style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold))
            Text("No picture or sound: I sit in front of the same TV", color = Ct.textDim, modifier = Modifier.padding(top = 2.dp),
                style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, lineHeight = 16.sp))
        }
        ToggleKnob(on)
    }
}
