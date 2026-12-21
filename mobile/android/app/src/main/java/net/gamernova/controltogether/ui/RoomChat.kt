// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.launch
import net.gamernova.controltogether.ChatLine
import net.gamernova.controltogether.ChatRoom
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.Player

/*
 * The session's chat as the desktop's (gui/src/qml/RoomChat.qml, ChatBubble.qml, ChatComposer.qml,
 * EmojiPicker.qml): a panel at the side with "Chat" and how many are here; one's own messages at the
 * right in the brand's colour, the others' at the left with their picture and name at the start of a
 * run, the time under each; the message it answers above it, a link's preview, the reactions, the
 * pictures of who has read up to it; a message that mentions you is marked. A long press (OK on a TV)
 * opens the quick reactions (❤️ 😂 👍 😮 😢 🔥 and + for all of them), Reply and Delete.
 */

/** The reactions offered at a long press, the desktop's quick ones. */
private val QUICK = listOf("❤️", "😂", "👍", "😮", "😢", "🔥")

/** The room's chat for a friend's session. */
@Composable
internal fun ChatPanel(
    session: GuestSession,
    onClose: (() -> Unit)?,
    modifier: Modifier = Modifier.fillMaxHeight().width(380.dp),
) {
    val room by session.room.collectAsState()
    ChatPanel(session, room?.you ?: -1, room?.players ?: emptyList(), onClose, modifier, closed = room?.rights?.chat == false)
}

/** The chat of a room we joined or host (`you`: our slot, 0 for the host; `players`: names, pictures, who read it). */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun ChatPanel(
    chatRoom: ChatRoom,
    you: Int,
    players: List<Player>,
    onClose: (() -> Unit)?,
    modifier: Modifier = Modifier.fillMaxHeight().width(380.dp),
    /** The host has turned the chat off for us: the field is closed (what we wrote would go to nobody). */
    closed: Boolean = false,
) {
    val chat by chatRoom.chatLines.collectAsState()
    val marks by chatRoom.chatMarks.collectAsState()
    val blobs by chatRoom.chatPictures.collectAsState()
    val pending by chatRoom.chatPending.collectAsState()
    var replyTo by remember { mutableStateOf<ChatLine?>(null) }
    val list = rememberLazyListState()
    val scope = rememberCoroutineScope()
    val myName = players.firstOrNull { it.slot == you }?.name.orEmpty()
    // The newest at the bottom: there at once when the chat opens, gliding there for each new one
    var placed by remember { mutableStateOf(false) }
    LaunchedEffect(chat.size, pending.size) {
        val last = chat.size + pending.size - 1
        if (last < 0) return@LaunchedEffect
        if (placed) list.animateScrollToItem(last) else list.scrollToItem(last, 100_000)
        placed = true
    }

    // Whoever read up to a message and no further: their pictures under it
    val readers: Map<Int, List<Player>> = remember(chat, marks, players) {
        val out = HashMap<Int, MutableList<Player>>()
        marks.read.forEach { (slot, seq) ->
            if (slot == you) return@forEach
            val p = players.firstOrNull { it.slot == slot } ?: return@forEach
            val at = chat.lastOrNull { it.seq in 1..seq && it.seq !in marks.deleted } ?: return@forEach
            out.getOrPut(at.seq) { mutableListOf() }.add(p)
        }
        out
    }

    val overlay = onClose != null
    // A short screen (the AYN Thor's lower one): no heading of its own, the room for the messages
    val compact = !overlay && LocalCtScreen.current.short
    // The remote or a controller: on the field, where OK starts writing (the desktop's chat focuses its field)
    val field = remember { androidx.compose.ui.focus.FocusRequester() }
    val moves = remoteMoves()
    LaunchedEffect(Unit) {
        if (!overlay || !moves) return@LaunchedEffect
        repeat(3) { androidx.compose.runtime.withFrameNanos { } }
        runCatching { field.requestFocus() }
    }
    val shape = RoundedCornerShape(22.dp)
    Column(
        modifier.then(
            if (overlay) Modifier.clip(shape).background(Ct.card).border(1.dp, Color(140, 82, 255, 115), shape).keepTaps() else Modifier
        ).imePadding(),
    ) {
        // Chat, and how many are here
        // On a short screen the messages go right under who is here (the companion shows them above the chat)
        if (!compact) Row(Modifier.fillMaxWidth().padding(start = 20.dp, end = 12.dp, top = 14.dp, bottom = 10.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text("Chat", color = Ct.text, fontSize = 22.sp, fontWeight = FontWeight.ExtraBold)
                Text(if (players.isNotEmpty()) (if (players.size == 1) "1 player in this session" else "${players.size} players in this session")
                    else "Everybody who joins can read along", color = Ct.textSoft, fontSize = 12.sp)
            }
            if (onClose != null) CtIconButton("close", "Close", onClose, size = 44.dp)
        }
        Box(Modifier.fillMaxWidth().height(1.dp).background(Ct.line))
        Box(Modifier.weight(1f).fillMaxWidth()) {
            if (chat.isEmpty() && pending.isEmpty()) {
                Column(Modifier.align(Alignment.Center).padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                    Text("No messages yet", color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.Bold)
                    Text("Say hi! Links get a preview, and :fire: or :) turn into emoji.", color = Ct.textDim, fontSize = 13.sp,
                        textAlign = TextAlign.Center, modifier = Modifier.padding(top = 4.dp))
                }
            }
            LazyColumn(Modifier.fillMaxSize(), state = list, contentPadding = androidx.compose.foundation.layout.PaddingValues(horizontal = 10.dp, vertical = 8.dp)) {
                itemsIndexed(chat, key = { _, m -> "${m.seq}-${m.up}" }) { i, m ->
                    val before = chat.getOrNull(i - 1)
                    val mine = m.own || m.slot == you
                    val first = before == null || before.slot != m.slot || (m.time > 0 && before.time > 0 && m.time - before.time > 5 * 60_000)
                    val writer = players.firstOrNull { it.slot == m.slot }
                    ChatBubble(
                        m = m, mine = mine, first = first, writer = writer, blobs = blobs, you = you,
                        deleted = m.seq in marks.deleted,
                        quote = chat.firstOrNull { it.seq == m.reply && m.reply != 0 }?.let { q -> q to (q.seq in marks.deleted) },
                        reactions = marks.reactions[m.seq].orEmpty(),
                        readers = readers[m.seq].orEmpty(),
                        mentionsMe = !mine && mentions(m.text, myName),
                        onReact = { emoji, on -> chatRoom.chatReact(m.seq, emoji, on) },
                        onReply = { replyTo = m },
                        onDelete = { chatRoom.chatDelete(m.seq) },
                        onQuote = {
                            val at = chat.indexOfFirst { it.seq == m.reply }
                            if (at >= 0) scope.launch { list.animateScrollToItem(at) }
                        },
                    )
                }
                items(pending, key = { "pending-${it.key}" }) { p ->
                    Column(Modifier.fillMaxWidth().padding(top = 3.dp, end = 6.dp), horizontalAlignment = Alignment.End) {
                        Column(Modifier.widthIn(max = 300.dp).alpha(0.6f).clip(RoundedCornerShape(16.dp)).background(Color(140, 82, 255, 77))
                            .border(1.dp, Color(140, 82, 255, 115), RoundedCornerShape(16.dp)).padding(horizontal = 12.dp, vertical = 8.dp)) {
                            Text(p.text, color = Ct.text, fontSize = 14.sp)
                            Text("Sending…", color = Ct.textDim, fontSize = 11.sp, modifier = Modifier.padding(top = 4.dp))
                        }
                    }
                }
            }
        }
        Box(Modifier.fillMaxWidth().height(1.dp).background(Ct.line))
        Column(Modifier.fillMaxWidth().padding(if (compact) 8.dp else 12.dp)) {
            replyTo?.let { r ->
                Row(Modifier.fillMaxWidth().padding(bottom = 8.dp).clip(RoundedCornerShape(10.dp)).background(Color.White.copy(alpha = 0.05f))
                    .padding(start = 10.dp, end = 4.dp, top = 4.dp, bottom = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                    CtIcon("reply", Modifier.size(15.dp), color = Sm.soft)
                    Spacer(Modifier.width(8.dp))
                    Column(Modifier.weight(1f)) {
                        Text("Replying to ${if (r.own || r.slot == you) "yourself" else r.name}", color = Sm.soft, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                        Text(r.text, color = Ct.textSoft, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                    CtIconButton("close", "Don't reply", { replyTo = null }, size = 34.dp)
                }
            }
            ChatInput(
                focus = if (overlay) field else null,
                placeholder = if (closed) "The host has turned the chat off for you"
                    else if (players.size > 1 || players.isEmpty()) "Message everybody…" else "Chat works once somebody joins",
                enabled = !closed,
                names = players.filter { it.slot != you }.map { it.name },
                onSend = { text -> chatRoom.chatSay(text, replyTo?.seq ?: 0); replyTo = null },
            )
        }
    }
}

/** A message's time as this device says times (21:38, or 9:38 PM). */
@Composable
private fun timeText(ms: Long): String {
    if (ms <= 0) return ""
    val context = LocalContext.current
    return remember(ms) { android.text.format.DateFormat.getTimeFormat(context).format(java.util.Date(ms)) }
}

/** One message, as the desktop's ChatBubble. */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun ChatBubble(
    m: ChatLine, mine: Boolean, first: Boolean, writer: Player?, blobs: Map<String, ByteArray>, you: Int,
    deleted: Boolean, quote: Pair<ChatLine, Boolean>?, reactions: Map<String, List<Int>>, readers: List<Player>, mentionsMe: Boolean,
    onReact: (String, Boolean) -> Unit, onReply: () -> Unit, onDelete: () -> Unit, onQuote: () -> Unit,
) {
    val context = LocalContext.current
    val tv = LocalCtScreen.current.tv
    var bar by remember { mutableStateOf(false) }
    var allEmoji by remember { mutableStateOf(false) }
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(16.dp)
    Row(Modifier.fillMaxWidth().padding(top = if (first) 8.dp else 3.dp), verticalAlignment = Alignment.Top,
        horizontalArrangement = if (mine) Arrangement.End else Arrangement.Start) {
        if (!mine) {
            Box(Modifier.padding(start = 2.dp, end = 8.dp, top = if (first) 18.dp else 0.dp).size(30.dp)) {
                if (first && writer != null) Avatar(writer, blobs, talking = false, size = 30.dp)
            }
        }
        Column(Modifier.weight(1f, fill = false).padding(end = if (mine) 4.dp else 0.dp), horizontalAlignment = if (mine) Alignment.End else Alignment.Start) {
            if (!mine && first) Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(bottom = 4.dp)) {
                Text(m.name.ifBlank { "Player ${m.slot + 1}" }, color = Sm.slot(m.slot), fontSize = 12.sp, fontWeight = FontWeight.Bold)
                if (writer?.host == true) {
                    Spacer(Modifier.width(6.dp))
                    Box(Modifier.height(14.dp).clip(RoundedCornerShape(7.dp)).background(Color(140, 82, 255, 204)).padding(horizontal = 5.dp),
                        contentAlignment = Alignment.Center) {
                        Text("HOST", color = Color.White, fontSize = 8.sp, fontWeight = FontWeight.Bold)
                    }
                }
            }
            Box {
                Column(
                    Modifier.widthIn(max = 300.dp).focusRing(focused, 16.dp).clip(shape)
                        .background(when {
                            deleted -> Color.White.copy(alpha = 0.03f)
                            mine -> Color(140, 82, 255, 77)
                            mentionsMe -> Color(140, 82, 255, 41)
                            else -> Ct.cardHigh
                        })
                        .border(if (mentionsMe && !deleted) 1.5.dp else 1.dp, when {
                            deleted -> Ct.line
                            mentionsMe -> Color(177, 140, 255, 217)
                            mine -> Color(140, 82, 255, 115)
                            else -> Ct.line
                        }, shape)
                        .combinedClickable(
                            interactionSource = interaction, indication = null, enabled = !deleted && m.seq != 0, role = Role.Button,
                            onClick = {
                                // A TV's OK opens what can be done with it; a finger opens the link
                                val url = m.embed?.url
                                if (tv || url == null) bar = true
                                else openLink(context, url)
                            },
                            onLongClick = { bar = true },
                        )
                        .padding(horizontal = 12.dp, vertical = 8.dp),
                ) {
                    if (deleted) {
                        Text("Message deleted", color = Ct.textDim, fontSize = 13.sp, fontStyle = FontStyle.Italic)
                    } else {
                        quote?.let { (q, gone) ->
                            Row(
                                Modifier.padding(bottom = 6.dp).clip(RoundedCornerShape(8.dp)).background(Color.White.copy(alpha = 0.06f))
                                    .clickable(onClick = onQuote).padding(start = 4.dp, end = 8.dp, top = 5.dp, bottom = 5.dp),
                            ) {
                                Box(Modifier.width(3.dp).height(30.dp).clip(RoundedCornerShape(1.5.dp)).background(Sm.slot(q.slot)))
                                Spacer(Modifier.width(7.dp))
                                Column {
                                    Text(q.name.ifBlank { "Player ${q.slot + 1}" }, color = Sm.slot(q.slot), fontSize = 11.sp, fontWeight = FontWeight.Bold,
                                        maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    Text(if (gone) "Deleted message" else q.text, color = Ct.text.copy(alpha = 0.75f), fontSize = 12.sp,
                                        fontStyle = if (gone) FontStyle.Italic else FontStyle.Normal, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                }
                            }
                        }
                        if (m.text.isNotEmpty()) Text(m.text, color = Ct.text, fontSize = 14.sp)
                        m.embed?.takeIf { it.title.isNotBlank() || it.description.isNotBlank() || it.image.isNotBlank() }?.let { e ->
                            EmbedCard(e, blobs[e.image], Modifier.padding(top = 6.dp))
                        }
                        val time = timeText(m.time)
                        if (time.isNotEmpty()) Text(time, color = Ct.textDim, fontSize = 11.sp,
                            modifier = Modifier.padding(top = 4.dp).then(if (mine) Modifier.align(Alignment.End) else Modifier))
                    }
                }
                // The quick reactions, Reply and Delete: over the message
                SmMenu(bar, { bar = false }) {
                    Row(Modifier.padding(vertical = 2.dp), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
                        QUICK.forEach { e ->
                            val on = you in reactions[e].orEmpty()
                            EmojiKey(e, chosen = on, size = 40) { onReact(e, !on); bar = false }
                        }
                        Box {
                            EmojiKey("+", size = 40, fontSize = 20) { allEmoji = true }
                        }
                    }
                    SmMenuLine()
                    SmEntry("Reply", icon = "reply") { bar = false; onReply() }
                    if (mine) SmEntry("Delete", icon = "trash", danger = true) { bar = false; onDelete() }
                }
                EmojiPicker(allEmoji, { allEmoji = false; bar = false }, once = true) { e ->
                    onReact(e, you !in reactions[e].orEmpty())
                }
            }
            // The reactions: a press adds or takes back one's own
            if (!deleted && reactions.isNotEmpty()) Row(Modifier.padding(top = 4.dp), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                reactions.forEach { (emoji, slots) ->
                    val on = you in slots
                    val ri = remember { MutableInteractionSource() }
                    val rf by ri.collectIsFocusedAsState()
                    Row(
                        Modifier.height(26.dp).clip(RoundedCornerShape(13.dp))
                            .background(if (on) Color(140, 82, 255, 64) else Color.White.copy(alpha = 0.06f))
                            .border(if (rf) 2.dp else 1.dp, if (rf) Ct.focus else if (on) Color(177, 140, 255, 179) else Ct.line, RoundedCornerShape(13.dp))
                            .clickable(interactionSource = ri, indication = null) { onReact(emoji, !on) }
                            .padding(horizontal = 8.dp),
                        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp),
                    ) {
                        Text(emoji, fontSize = 13.sp)
                        Text("${slots.size}", color = Ct.text, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                    }
                }
            }
            // Who has read up to here
            if (readers.isNotEmpty()) Row(Modifier.padding(top = 4.dp), horizontalArrangement = Arrangement.spacedBy((-4).dp)) {
                readers.take(6).forEach { p -> Avatar(p, blobs, talking = false, size = 16.dp) }
            }
        }
    }
}
