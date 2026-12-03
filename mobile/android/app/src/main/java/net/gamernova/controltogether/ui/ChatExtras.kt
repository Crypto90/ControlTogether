// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Intent
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.Embed
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.RoomNative
import org.json.JSONObject

/** The :shortcode: being typed before the caret and the emoji it may be (at most eight). */
class Shortcodes(val query: String, val codes: List<Pair<String, String>>)

/** The core's suggestions (the page's own list of shortcodes) for the text before the caret. */
fun shortcodesFor(value: TextFieldValue): Shortcodes {
    val caret = value.selection.start.coerceIn(0, value.text.length)
    val o = runCatching { JSONObject(RoomNative.text(RoomNative.chatShortcodes(RoomNative.utf8(value.text.substring(0, caret))))) }.getOrNull()
        ?: return Shortcodes("", emptyList())
    val a = o.optJSONArray("codes")
    val codes = (0 until (a?.length() ?: 0)).map { a!!.getJSONObject(it).let { c -> c.optString("code") to c.optString("emoji") } }
    return Shortcodes(o.optString("query"), codes)
}

/** The chosen emoji in place of the query before the caret (the query is plain ASCII). */
fun TextFieldValue.withEmoji(query: String, emoji: String): TextFieldValue {
    val caret = selection.start.coerceIn(0, text.length)
    val start = caret - query.length
    if (start < 0 || text.substring(start, caret) != query) return this
    return TextFieldValue(text.substring(0, start) + emoji + text.substring(caret), TextRange(start + emoji.length))
}

/** Suggestions while typing ":sm": a row of chips ("😄 :smile:"); one tapped takes the query's place. */
@Composable
fun ShortcodeChips(value: TextFieldValue, onPick: (TextFieldValue) -> Unit, modifier: Modifier = Modifier) {
    val s = remember(value.text, value.selection) { shortcodesFor(value) }
    if (s.codes.isEmpty()) return
    Row(modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(bottom = 6.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        s.codes.forEach { (code, emoji) ->
            Row(
                Modifier.clip(RoundedCornerShape(999.dp)).background(Ct.raised).border(1.dp, Ct.lineStrong, RoundedCornerShape(999.dp))
                    .clickable { onPick(value.withEmoji(s.query, emoji)) }.padding(horizontal = 10.dp, vertical = 5.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(emoji, fontSize = 17.sp)
                Spacer(Modifier.size(6.dp))
                Text(code, style = MaterialTheme.typography.bodySmall.copy(color = Ct.textSoft))
            }
        }
    }
}

/** The field to write in, with its :shortcode: suggestions above it. */
@Composable
fun ChatField(value: TextFieldValue, onChange: (TextFieldValue) -> Unit, placeholder: String, onSend: () -> Unit, modifier: Modifier = Modifier) {
    Column(modifier) {
        ShortcodeChips(value, onChange)
        OutlinedTextField(
            value = value, onValueChange = { if (it.text.length <= 400) onChange(it) }, singleLine = true,
            placeholder = { Text(placeholder, color = Ct.textDim) },
            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
            keyboardActions = KeyboardActions(onSend = { if (value.text.isNotBlank()) onSend() }),
            textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
            colors = OutlinedTextFieldDefaults.colors(
                focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong, cursorColor = Ct.focus,
                focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
            ),
            modifier = Modifier.fillMaxWidth(),
        )
    }
}

/** A link's preview in a message: its picture, the site, the title, a line of the description; a tap opens it. */
@Composable
fun EmbedCard(e: Embed, picture: ByteArray?, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val image = remember(picture) { picture?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    Column(
        modifier.widthIn(max = 300.dp).clip(RoundedCornerShape(10.dp)).background(Color.Black.copy(alpha = 0.25f))
            .clickable { runCatching { context.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(e.url))) } }.padding(8.dp),
    ) {
        if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxWidth().height(120.dp).clip(RoundedCornerShape(8.dp)))
        if (e.site.isNotBlank()) Text(e.site, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 4.dp))
        if (e.title.isNotBlank()) Text(e.title, style = MaterialTheme.typography.titleSmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
        if (e.description.isNotBlank()) Text(e.description, style = MaterialTheme.typography.bodySmall, maxLines = 3, overflow = TextOverflow.Ellipsis)
    }
}

/** A message of ours on its way: dimmed, "Sending…". */
@Composable
fun PendingBubble(text: String) {
    Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.End) {
        Text(text, style = MaterialTheme.typography.bodyLarge, modifier = Modifier.widthIn(max = 300.dp).alpha(0.55f).clip(RoundedCornerShape(14.dp))
            .background(Ct.buttonFrom.copy(alpha = 0.55f)).padding(horizontal = 12.dp, vertical = 7.dp))
        Text("Sending…", style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
    }
}

/**
 * The host's chat in its panel: the last messages with their previews and reactions, ours on their
 * way, and the field; the whole chat (answers, reactions, deleting, who has read it) at a tap.
 */
@Composable
fun HostChat(host: HostShare, pictures: Map<String, ByteArray>, onOpen: () -> Unit = {}) {
    val chat by host.chat.collectAsState()
    val marks by host.marks.collectAsState()
    val pending by host.pending.collectAsState()
    var field by remember { mutableStateOf(TextFieldValue("")) }
    // The panel shows it: read, as everybody sees
    androidx.compose.runtime.LaunchedEffect(chat.size) { chat.lastOrNull()?.let { host.chatRead(it.seq) } }
    chat.filter { it.seq !in marks.deleted }.takeLast(6).forEach { m ->
        Column(Modifier.padding(vertical = 2.dp)) {
            val quote = chat.firstOrNull { it.seq == m.reply && m.reply != 0 }
            if (quote != null)
                Text("↪ ${quote.name}: ${quote.text}", style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text("${m.name}: ${m.text}", style = MaterialTheme.typography.bodySmall.copy(color = Ct.textSoft))
            m.embed?.let { e -> EmbedCard(e, pictures[e.image], Modifier.padding(top = 4.dp)) }
            marks.reactions[m.seq]?.takeIf { it.isNotEmpty() }?.let { r ->
                Text(r.entries.joinToString("   ") { "${it.key} ${it.value.size}" }, style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.padding(top = 2.dp))
            }
        }
    }
    pending.forEach { p -> Text("${p.text} · Sending…", style = MaterialTheme.typography.bodySmall, modifier = Modifier.alpha(0.55f).padding(vertical = 2.dp)) }
    Row(Modifier.padding(top = 6.dp), verticalAlignment = Alignment.Bottom) {
        ChatField(field, { field = it }, "Say something", onSend = { host.say(field.text); field = TextFieldValue("") }, Modifier.weight(1f))
        Spacer(Modifier.size(8.dp))
        CtButton("Send", onClick = { host.say(field.text); field = TextFieldValue("") }, enabled = field.text.isNotBlank(),
            padding = PaddingValues(horizontal = 16.dp, vertical = 12.dp))
    }
    CtButton("The whole chat", primary = false, onClick = onOpen, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp),
        modifier = Modifier.padding(top = 8.dp))
    Text("Answer, react with a long press, delete your own, see who has read it.", style = MaterialTheme.typography.bodySmall,
        modifier = Modifier.padding(top = 4.dp))
}
