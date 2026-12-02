// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Intent
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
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
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import net.gamernova.controltogether.ChatLine
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.Player
import net.gamernova.controltogether.RoomState

/** The reactions offered at a long press, as the desktop app's quick ones. */
private val QUICK = listOf("👍", "❤️", "😂", "😮", "😢", "🎉")

/** A player's picture (or their first letter), with a ring in the focus colour while they talk. */
@Composable
internal fun Avatar(p: Player, blobs: Map<String, ByteArray>, talking: Boolean, size: Dp = 34.dp) {
    val bytes = blobs[p.avatar]
    val image = remember(bytes) { bytes?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    Box(
        Modifier.size(size).clip(CircleShape).background(if (p.host) Ct.buttonFrom else Ct.raised)
            .border(if (talking) 2.dp else 0.dp, if (talking) Ct.focus else Color.Transparent, CircleShape),
        contentAlignment = Alignment.Center,
    ) {
        if (image != null)
            Image(image, contentDescription = null, contentScale = ContentScale.Crop, modifier = Modifier.size(size))
        else
            Text(p.name.take(1).uppercase(), fontWeight = FontWeight.Bold, color = Color.White)
    }
}

/** A player in the room: picture, name, what they do, their controller and its battery; mute them just for us. */
@Composable
internal fun PlayerRow(p: Player, you: Boolean, session: GuestSession) {
    val blobs by session.blobs.collectAsState()
    val speaking by session.speaking.collectAsState()
    val mutedForMe by session.mutedForMe.collectAsState()
    Row(Modifier.fillMaxWidth().padding(vertical = 5.dp), verticalAlignment = Alignment.CenterVertically) {
        Avatar(p, blobs, talking = p.slot in speaking && p.slot !in mutedForMe)
        Spacer(Modifier.size(10.dp))
        Column(Modifier.weight(1f)) {
            Text(p.name + if (you) " (you)" else "", style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(
                listOfNotNull(
                    if (p.host) "Host" else null,
                    if (p.inControl) "Playing" else if (!p.host && !p.canControl) "Watching" else null,
                    when (p.controller) {
                        Native.CONTROLLER_DUALSENSE -> "DualSense"; Native.CONTROLLER_DUALSHOCK4 -> "DualShock 4"
                        Native.CONTROLLER_XBOX -> "Xbox controller"; Native.CONTROLLER_OTHER -> "Controller"; else -> null
                    },
                    when (p.battery) { in 0..100 -> "${p.battery} %"; 254 -> "on a cable"; else -> null },
                    if (p.media and 1 != 0) (if (p.media and 2 != 0) "muted" else "voice") else null,
                    if (p.web) "Browser" else null,
                ).joinToString(" · "),
                style = MaterialTheme.typography.bodySmall,
            )
        }
        if (p.supporter) Text("♥", color = Ct.brandTo, modifier = Modifier.padding(end = 6.dp))
        if (!you && p.media and 1 != 0) {
            val muted = p.slot in mutedForMe
            CtButton(if (muted) "Hear" else "Mute", primary = false, onClick = { session.muteForMe(p.slot, !muted) },
                padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
        }
    }
}

/** One at a time: whose turn it is and how long is left, over the game. */
@Composable
internal fun TurnBanner(room: RoomState, modifier: Modifier = Modifier) {
    val c = room.control ?: return
    if (room.mode != "turns" || c.holder < 0) return
    val name = { slot: Int -> room.players.firstOrNull { it.slot == slot }?.name ?: "" }
    var left by remember(c.leftMs, c.paused) { mutableStateOf(c.leftMs) }
    LaunchedEffect(c.leftMs, c.paused) {
        while (!c.paused && left > 0) { delay(1000); left = maxOf(0, left - 1000) }
    }
    val clock = if (c.policy == "turns" && c.turnMs > 0) " · %d:%02d".format(left / 60000, left / 1000 % 60) else ""
    val text = when {
        c.holder == room.you -> "Your turn$clock"
        else -> "${name(c.holder)} plays$clock" + if (c.next == room.you) " · you're next" else ""
    } + if (c.paused) " · paused" else ""
    Text(
        text, style = MaterialTheme.typography.labelLarge, color = if (c.holder == room.you) Color.White else Ct.text,
        modifier = modifier.clip(RoundedCornerShape(999.dp))
            .background(if (c.holder == room.you) Ct.buttonFrom.copy(alpha = 0.9f) else Ct.popup.copy(alpha = 0.9f))
            .padding(horizontal = 14.dp, vertical = 6.dp),
    )
}

/** The room's chat: answers, reactions (a long press), who has read it, links with their preview. */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun ChatPanel(
    session: GuestSession,
    onClose: (() -> Unit)?,
    modifier: Modifier = Modifier.fillMaxHeight().width(380.dp),
) {
    val chat by session.chat.collectAsState()
    val room by session.room.collectAsState()
    val marks by session.marks.collectAsState()
    val blobs by session.blobs.collectAsState()
    val you = room?.you ?: -1
    var text by remember { mutableStateOf("") }
    var replyTo by remember { mutableStateOf<ChatLine?>(null) }
    var menuFor by remember { mutableStateOf<Int?>(null) }
    val list = rememberLazyListState()
    val context = LocalContext.current
    val shown = chat.filter { it.seq !in marks.deleted }
    LaunchedEffect(shown.size) { if (shown.isNotEmpty()) list.animateScrollToItem(shown.size - 1) }

    fun send() {
        val r = replyTo
        if (r != null) session.reply(text, r.seq) else session.send(text)
        text = ""
        replyTo = null
    }

    Column(modifier.background(Ct.card).border(1.dp, Ct.line).padding(14.dp).imePadding()) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Chat", style = MaterialTheme.typography.titleMedium, modifier = Modifier.weight(1f))
            if (onClose != null)
                CtButton("Close", primary = false, onClick = onClose, padding = PaddingValues(horizontal = 14.dp, vertical = 7.dp))
        }
        LazyColumn(Modifier.weight(1f).padding(vertical = 10.dp), state = list, verticalArrangement = Arrangement.spacedBy(10.dp)) {
            items(shown, key = { "${it.seq}-${it.up}" }) { m ->
                val mine = m.own || m.slot == you
                Column(Modifier.fillMaxWidth(), horizontalAlignment = if (mine) Alignment.End else Alignment.Start) {
                    if (!mine) Text(m.name, style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft)
                    Box {
                        Column(
                            Modifier.widthIn(max = 300.dp).clip(RoundedCornerShape(14.dp))
                                .background(if (mine) Ct.buttonFrom.copy(alpha = 0.55f) else Ct.raised)
                                .combinedClickable(onClick = { m.embed?.let { e -> runCatching { context.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(e.url))) } } },
                                    onLongClick = { if (m.seq != 0) menuFor = m.seq })
                                .padding(horizontal = 12.dp, vertical = 7.dp),
                        ) {
                            chat.firstOrNull { it.seq == m.reply && m.reply != 0 }?.let { q ->
                                Text("↪ ${q.name}: ${q.text}", style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis,
                                    modifier = Modifier.padding(bottom = 4.dp))
                            }
                            Text(m.text, style = MaterialTheme.typography.bodyLarge)
                            m.embed?.let { e ->
                                Column(Modifier.padding(top = 6.dp).clip(RoundedCornerShape(10.dp)).background(Color.Black.copy(alpha = 0.25f)).padding(8.dp)) {
                                    val bytes = blobs[e.image]
                                    val image = remember(bytes) { bytes?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
                                    if (image != null) Image(image, null, contentScale = ContentScale.Crop,
                                        modifier = Modifier.fillMaxWidth().height(120.dp).clip(RoundedCornerShape(8.dp)))
                                    if (e.site.isNotBlank()) Text(e.site, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft)
                                    if (e.title.isNotBlank()) Text(e.title, style = MaterialTheme.typography.titleSmall, maxLines = 2)
                                    if (e.description.isNotBlank()) Text(e.description, style = MaterialTheme.typography.bodySmall, maxLines = 3)
                                }
                            }
                        }
                        DropdownMenu(expanded = menuFor == m.seq, onDismissRequest = { menuFor = null }) {
                            Row(Modifier.padding(horizontal = 8.dp), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
                                QUICK.forEach { emoji ->
                                    val mineToo = you in (marks.reactions[m.seq]?.get(emoji) ?: emptyList())
                                    Text(emoji, fontSize = 22.sp, modifier = Modifier.clip(CircleShape)
                                        .background(if (mineToo) Ct.focus.copy(alpha = 0.25f) else Color.Transparent)
                                        .clickable { session.react(m.seq, emoji, !mineToo); menuFor = null }.padding(6.dp))
                                }
                            }
                            DropdownMenuItem(text = { Text("Reply") }, onClick = { replyTo = m; menuFor = null })
                            if (mine) DropdownMenuItem(text = { Text("Delete for everybody") }, onClick = { session.deleteMessage(m.seq); menuFor = null })
                        }
                    }
                    marks.reactions[m.seq]?.takeIf { it.isNotEmpty() }?.let { r ->
                        Row(Modifier.padding(top = 3.dp), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                            r.forEach { (emoji, slots) ->
                                val mineToo = you in slots
                                Text("$emoji ${slots.size}", style = MaterialTheme.typography.bodySmall.copy(color = Ct.text),
                                    modifier = Modifier.clip(RoundedCornerShape(999.dp))
                                        .background(if (mineToo) Ct.focus.copy(alpha = 0.25f) else Ct.raised)
                                        .clickable { session.react(m.seq, emoji, !mineToo) }.padding(horizontal = 8.dp, vertical = 2.dp))
                            }
                        }
                    }
                    // Who has read our newest message
                    if (mine && m == shown.lastOrNull { it.own || it.slot == you }) {
                        val readers = marks.read.filter { (slot, seq) -> slot != you && seq >= m.seq }.keys
                            .mapNotNull { slot -> room?.players?.firstOrNull { it.slot == slot }?.name }
                        if (readers.isNotEmpty())
                            Text("Read by " + readers.joinToString(", "), style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
                    }
                }
            }
        }
        replyTo?.let { r ->
            Row(Modifier.fillMaxWidth().padding(bottom = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("↪ ${r.name}: ${r.text}", style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                Text("✕", color = Ct.textDim, modifier = Modifier.clickable { replyTo = null }.padding(6.dp))
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            OutlinedTextField(
                value = text, onValueChange = { text = it.take(400) }, singleLine = true,
                placeholder = { Text(if (replyTo != null) "Your answer" else "Write something", color = Ct.textDim) },
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                keyboardActions = KeyboardActions(onSend = { if (text.isNotBlank()) send() }),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong, cursorColor = Ct.focus),
                modifier = Modifier.weight(1f),
            )
            Spacer(Modifier.size(8.dp))
            CtButton("Send", onClick = { send() }, enabled = text.isNotBlank(), padding = PaddingValues(horizontal = 16.dp, vertical = 12.dp))
        }
    }
}
