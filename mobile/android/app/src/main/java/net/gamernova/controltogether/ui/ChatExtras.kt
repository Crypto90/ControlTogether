// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.BitmapFactory
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.verticalScroll
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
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
        CtTextField(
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

/**
 * A link's preview in a message: its picture, the site, the title, a line of the description; a tap
 * opens it. A TV has no browser: there it opens nothing, and its address is shown to be typed elsewhere.
 */
@Composable
fun EmbedCard(e: Embed, picture: ByteArray?, modifier: Modifier = Modifier) {
    val context = LocalContext.current
    val tv = LocalCtScreen.current.tv
    val image = remember(picture) { picture?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    Column(
        modifier.widthIn(max = 300.dp).clip(RoundedCornerShape(10.dp)).background(Color.Black.copy(alpha = 0.25f))
            .then(if (tv) Modifier else Modifier.clickable { openLink(context, e.url) }).padding(8.dp),
    ) {
        if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxWidth().height(120.dp).clip(RoundedCornerShape(8.dp)))
        if (e.site.isNotBlank()) Text(e.site, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 4.dp))
        if (e.title.isNotBlank()) Text(e.title, style = MaterialTheme.typography.titleSmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
        if (e.description.isNotBlank()) Text(e.description, style = MaterialTheme.typography.bodySmall, maxLines = 3, overflow = TextOverflow.Ellipsis)
        if (tv && e.url.isNotBlank()) Text(shownAddress(e.url), style = MaterialTheme.typography.bodySmall, color = Ct.textSoft, maxLines = 2,
            overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = 4.dp))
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

// ---- writing, as the desktop's ChatComposer.qml: the field, its emoji, @mentions, :shortcodes:

/** The emoji to choose from, by groups (the desktop's EmojiPicker.qml, the same lists). */
val EmojiGroups = listOf(
    "😀" to "😀 😃 😄 😁 😆 😅 😂 🤣 🙂 🙃 😉 😊 😇 🥰 😍 🤩 😘 😋 😛 😜 🤪 🤗 🤭 🤫 🤔 🤐 🤨 😐 😑 😶 😏 😒 🙄 😬 😌 😔 😪 😴 😷 🤒 🥵 🥶 🥴 😵 🤯 🤠 🥳 😎 🤓 🧐 😕 😟 🙁 😮 😯 😲 😳 🥺 😦 😨 😰 😥 😢 😭 😱 😖 😣 😞 😓 😩 😫 🥱 😤 😡 😠 🤬 😈 💀 ☠️ 💩 🤡 👻 👽 🤖",
    "👍" to "👍 👎 👌 🤌 🤏 ✌️ 🤞 🤟 🤘 🤙 👈 👉 👆 👇 ☝️ 👋 🤚 🖐️ ✋ 👏 🙌 👐 🤲 🙏 ✍️ 💪 🦾 🫡 🤝 👀 🧠 🫶",
    "❤️" to "❤️ 🧡 💛 💚 💙 💜 🖤 🤍 🤎 💔 ❤️‍🔥 💕 💞 💓 💗 💖 💘 💝 💯 💢 💥 💫 💦 💨 💤 ✨ ⭐ 🌟 🔥 ⚡ 🌈",
    "🎮" to "🎮 🕹️ 👾 🏆 🥇 🥈 🥉 🏅 🎯 🎲 ♟️ 🧩 🎉 🎊 🎁 🎈 🍕 🍔 🍟 🌮 🍿 🍩 🍪 🍺 🍻 🥤 ☕ 🚗 🏎️ 🚀 ✈️ 🛸 ⚔️ 🛡️ 🏹 🔫 💣 🗡️ 🪓 💰 💎 🔑 🗺️",
    "✅" to "✅ ❌ ❓ ❗ ‼️ ⁉️ ⚠️ 🚫 ⛔ 🔴 🟠 🟡 🟢 🔵 🟣 ⚫ ⚪ ⬆️ ⬇️ ⬅️ ➡️ 🔄 ⏸️ ▶️ ⏩ ⏪ 🆗 🆒 🆕 🆙 🔝 💬 💭 🗯️ 📢 🔔 🎵 🎶 ⏰ ⌛",
)

/**
 * All emoji in a list that opens over what opened it, by groups: for writing, and for reacting to a
 * message (`once`: one pick closes it).
 */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
fun EmojiPicker(expanded: Boolean, onDismiss: () -> Unit, once: Boolean = false, onPick: (String) -> Unit) {
    var group by remember { mutableStateOf(0) }
    SmMenu(expanded, onDismiss) {
        Row(Modifier.padding(top = 2.dp, bottom = 4.dp), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            EmojiGroups.forEachIndexed { i, (icon, _) -> EmojiKey(icon, chosen = group == i, size = 36) { group = i } }
        }
        androidx.compose.foundation.layout.FlowRow(
            Modifier.width(300.dp).height(220.dp).verticalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(2.dp), verticalArrangement = Arrangement.spacedBy(2.dp),
        ) {
            EmojiGroups[group].second.split(" ").forEach { e ->
                EmojiKey(e, size = 40) {
                    onPick(e)
                    if (once) onDismiss()
                }
            }
        }
    }
}

/** One emoji to press, with the remote's ring. */
@Composable
fun EmojiKey(emoji: String, chosen: Boolean = false, size: Int = 40, fontSize: Int = 22, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    Box(
        Modifier.size(size.dp).clip(RoundedCornerShape(10.dp))
            .background(if (chosen) Color(140, 82, 255, 70) else if (focused) Color.White.copy(alpha = 0.10f) else Color.Transparent)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, RoundedCornerShape(10.dp))
            .clickable(interactionSource = interaction, indication = null, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) { Text(emoji, fontSize = fontSize.sp) }
}

/** The "@name" being typed before the caret, and the players it may be. */
private fun mentionQuery(value: TextFieldValue): String? {
    val caret = value.selection.start.coerceIn(0, value.text.length)
    val m = Regex("(^|\\s)@([\\p{L}\\p{N}_.-]{0,24})$").find(value.text.substring(0, caret)) ?: return null
    return m.groupValues[2]
}

/** The chosen name in place of what was typed after "@". */
private fun TextFieldValue.withMention(query: String, name: String): TextFieldValue {
    val caret = selection.start.coerceIn(0, text.length)
    val start = caret - query.length
    if (start < 1 || text.substring(start, caret) != query) return this
    val put = "$name "
    return TextFieldValue(text.substring(0, start) + put + text.substring(caret), TextRange(start + put.length))
}

/** Whether a message mentions this player ("@" and their name), as the desktop marks it. */
fun mentions(text: String, name: String): Boolean =
    name.isNotBlank() && Regex("(^|\\s)@" + Regex.escape(name) + "(?![\\p{L}\\p{N}_])", RegexOption.IGNORE_CASE).containsMatchIn(text)

/**
 * The field to write in, as the desktop's: a rounded field ("Message everybody…"), the emoji at its
 * left (all of them in a list), Send at its right; :shortcode: and @name suggestions above it while
 * typing. On a TV the remote stops on it and OK starts writing (the keyboard waits for it).
 */
@Composable
fun ChatInput(
    placeholder: String,
    onSend: (String) -> Unit,
    modifier: Modifier = Modifier,
    compact: Boolean = false,
    names: List<String> = emptyList(),
    enabled: Boolean = true,
    /** Where the remote starts in the big chat: on the field (OK starts writing). */
    focus: androidx.compose.ui.focus.FocusRequester? = null,
) {
    var value by remember { mutableStateOf(TextFieldValue("")) }
    var emojiOpen by remember { mutableStateOf(false) }
    var focused by remember { mutableStateOf(false) }
    var typing by remember { mutableStateOf(false) }
    val config = androidx.compose.ui.platform.LocalConfiguration.current
    val keyboard = !RemoteTest.noKeyboard && config.keyboard == android.content.res.Configuration.KEYBOARD_QWERTY &&
        config.hardKeyboardHidden == android.content.res.Configuration.HARDKEYBOARDHIDDEN_NO
    val waits = remoteMoves() && !keyboard && !typing
    val softKeyboard = androidx.compose.ui.platform.LocalSoftwareKeyboardController.current
    fun send() {
        val text = value.text.trim()
        if (text.isEmpty()) return
        onSend(text)
        value = TextFieldValue("")
    }
    Column(modifier.fillMaxWidth()) {
        ShortcodeChips(value, { value = it })
        val query = mentionQuery(value)
        if (query != null) {
            val fits = names.filter { it.isNotBlank() && it.startsWith(query, ignoreCase = true) }.distinct().take(6)
            if (fits.isNotEmpty()) Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(bottom = 6.dp),
                horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                fits.forEach { n -> PanelPill("@$n", null, height = 30.dp) { value = value.withMention(query, n) } }
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            if (!compact) Box {
                EmojiKey("😊", size = 44, fontSize = 22) { emojiOpen = true }
                EmojiPicker(emojiOpen, { emojiOpen = false }) { e ->
                    val caret = value.selection.start.coerceIn(0, value.text.length)
                    value = TextFieldValue(value.text.substring(0, caret) + e + value.text.substring(caret), TextRange(caret + e.length))
                }
            }
            val shape = RoundedCornerShape(12.dp)
            BasicTextField(
                value = value,
                onValueChange = { if (it.text.length <= 400) value = it },
                enabled = enabled,
                readOnly = waits,
                singleLine = true,
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = if (compact) 13.sp else 14.sp, color = Ct.text),
                cursorBrush = SolidColor(Ct.focus),
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                keyboardActions = KeyboardActions(onSend = { send() }),
                modifier = Modifier.weight(1f).height(if (compact) 40.dp else 44.dp)
                    .then(if (focus != null) Modifier.focusRequester(focus) else Modifier)
                    .onFocusChanged { f -> focused = f.isFocused; if (!f.isFocused) typing = false }
                    .onPreviewKeyEvent { e ->
                        if (!waits || e.type != KeyEventType.KeyDown || e.key !in OkKeys) return@onPreviewKeyEvent false
                        typing = true
                        softKeyboard?.show()
                        true
                    },
                decorationBox = { inner ->
                    Box(
                        Modifier.fillMaxSize().clip(shape).background(Ct.field)
                            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.10f), shape)
                            .padding(horizontal = 12.dp),
                        contentAlignment = Alignment.CenterStart,
                    ) {
                        if (value.text.isEmpty())
                            Text(placeholder, color = Ct.textDim, fontSize = if (compact) 13.sp else 14.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        inner()
                    }
                },
            )
            SendButton(enabled = value.text.isNotBlank(), size = if (compact) 36 else 44) { send() }
        }
    }
}

private val OkKeys = setOf(Key.DirectionCenter, Key.Enter, Key.NumPadEnter, Key.ButtonA)

/** Send: the brand's purple while there is something to send. */
@Composable
fun SendButton(enabled: Boolean, size: Int = 44, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(if (size < 40) 9.dp else 12.dp)
    Box(
        Modifier.size(size.dp).clip(shape)
            .background(if (enabled) Ct.buttonFrom else Color.White.copy(alpha = 0.08f))
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .pressable(interaction, enabled, role = null, onClick = onClick)
            .semantics { contentDescription = "Send" },
        contentAlignment = Alignment.Center,
    ) { CtIcon("send", Modifier.size((size * 0.42f).dp), color = if (enabled) Color.White else Ct.textDim) }
}
