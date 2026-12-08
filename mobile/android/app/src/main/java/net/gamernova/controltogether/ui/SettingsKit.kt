// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.relocation.BringIntoViewRequester
import androidx.compose.foundation.relocation.bringIntoViewRequester
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.minimumInteractiveComponentSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.Layout
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.ProgressBarRangeInfo
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.progressBarRangeInfo
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.setProgress
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlin.math.roundToInt

/*
 * The parts of Settings, as the desktop's (gui/src/qml/controls): a page's heading (SettingsPage.qml),
 * its groups (SettingsGroup.qml: a small capital heading, maybe a note beside it, the rows on one card
 * with a thin line between two), a row (SettingsRow.qml: what it is and what it does on the left, its
 * control on the right, under the text where the row is too narrow; a tap on the text switches its
 * switch), and the controls: Toggle, Segmented, Dropdown, ValueSlider, a field. Every control shows the
 * remote's and the controller's focus in the app's cyan.
 *
 * The search (Settings.kt) finds rows by their title, the line under it and their keywords: each row
 * tells it where it is (LocalSettingsCollect while it looks through every page, LocalSettingsPage to
 * scroll to it and light it up).
 */

/** What the search knows of a row: what it is called and where it is. */
class SettingsHit(val page: String, val pageTitle: String, val group: String, val title: String, val subtitle: String, keywords: String) {
    val words = listOf(title, subtitle, keywords, group, pageTitle).joinToString(" ").lowercase()
}

/** While the search looks through every page (Settings.kt's collector): the rows put themselves in here and draw nothing. */
internal val LocalSettingsCollect = staticCompositionLocalOf<MutableList<SettingsHit>?> { null }
/** The page being made: its key and title, for the search. */
internal val LocalSettingsPageDef = staticCompositionLocalOf<SettingsPageDef?> { null }
/** The page shown: where its rows are, which one is lit up. */
internal val LocalSettingsPage = staticCompositionLocalOf<SettingsPageState?> { null }
/** The group a row is in, for the search's "Page › Group". */
private val LocalSettingsGroup = staticCompositionLocalOf { "" }

/** The page shown: where its rows are (by title), to scroll to one, light it up and give it the focus. */
@Stable
internal class SettingsPageState {
    val rows = HashMap<String, LayoutCoordinates>()
    val requesters = HashMap<String, FocusRequester>()
    var content: LayoutCoordinates? = null
    var flash by mutableStateOf("")
}

private val RowLine = Color.White.copy(alpha = 0.06f)
private val SoftText = Color(0xFFD9D5F2)

// ==================================================================== page, group, row

/** A page's heading and the line about it (SettingsPage.qml). */
@Composable
internal fun SettingsHeading(title: String, description: String, short: Boolean) {
    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(title, color = Ct.text, fontSize = if (short) 21.sp else 24.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta,
            lineHeight = if (short) 26.sp else 30.sp)
        if (description.isNotEmpty())
            Text(description, color = Ct.textSoft, fontSize = 14.sp, lineHeight = 19.sp, fontFamily = Jakarta)
    }
}

/**
 * A group of settings on a page: its small capital heading, a note beside it, and its rows on one card
 * with a thin line between two of them. `card` false: the rows without a card (things that are cards
 * of their own).
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun SGroup(title: String, note: String = "", card: Boolean = true, content: @Composable () -> Unit) {
    CompositionLocalProvider(LocalSettingsGroup provides title) {
        if (LocalSettingsCollect.current != null) {
            content()
        } else {
            Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                if (title.isNotEmpty() || note.isNotEmpty()) FlowRow(
                    Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(2.dp),
                ) {
                    if (title.isNotEmpty()) GroupLabel(title, Modifier.align(Alignment.CenterVertically))
                    if (note.isNotEmpty()) Text(note, color = Ct.textDim, fontSize = 12.sp, fontFamily = Jakarta,
                        modifier = Modifier.align(Alignment.CenterVertically))
                }
                if (card) RowsCard(content) else Column(verticalArrangement = Arrangement.spacedBy(10.dp)) { content() }
            }
        }
    }
}

/** The small capital heading over a group (SectionLabel.qml). */
@Composable
internal fun GroupLabel(text: String, modifier: Modifier = Modifier) {
    Text(text.uppercase(), color = Ct.headingSoft, fontSize = 12.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 1.4.sp,
        fontFamily = Jakarta, modifier = modifier)
}

/** The group's card: its rows one under the other, a thin line between two (none over one that takes no room). */
@Composable
private fun RowsCard(content: @Composable () -> Unit) {
    val lines = remember { IntArray(64) }
    val count = remember { IntArray(1) }
    val shape = RoundedCornerShape(18.dp)
    Layout(
        content,
        Modifier.fillMaxWidth().clip(shape).background(Ct.card).border(1.dp, Ct.line, shape).drawBehind {
            for (i in 0 until count[0]) drawRect(RowLine, topLeft = Offset(0f, lines[i].toFloat()), size = androidx.compose.ui.geometry.Size(size.width, 1.dp.toPx()))
        },
    ) { measurables, constraints ->
        val placeables = measurables.map { it.measure(constraints.copy(minHeight = 0)) }
        var y = 0
        var n = 0
        var first = true
        placeables.forEach { p ->
            if (p.height > 0) {
                if (!first && n < lines.size) lines[n++] = y
                first = false
            }
            y += p.height
        }
        count[0] = n
        layout(constraints.maxWidth, y) {
            var top = 0
            placeables.forEach { it.place(0, top); top += it.height }
        }
    }
}

/** Something on a group's card that is not a row (a note, a test, a list): with a row's margins. */
@Composable
fun SBlock(modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    if (LocalSettingsCollect.current != null) { content(); return }
    Box(modifier.fillMaxWidth().padding(horizontal = 18.dp, vertical = 12.dp)) { content() }
}

/** A short note on a group's card (what counts from when). */
@Composable
fun SNote(text: String, color: Color = Ct.headingSoft) {
    if (LocalSettingsCollect.current != null) return
    SBlock { Text(text, color = color, fontSize = 12.sp, lineHeight = 16.sp, fontFamily = Jakarta) }
}

/**
 * One setting (SettingsRow.qml): its title and the line that explains it on the left, its control on
 * the right; under the text where the row is too narrow for both (the text keeps `textMinimum`).
 * `onTextClick`: a tap on the text does it too (a switch's row switches). `sub`: belongs to the row
 * above, set in. The remote's focus on any of its controls brings the whole row into view.
 */
@Composable
fun SRow(
    title: String,
    subtitle: String = "",
    keywords: String = "",
    enabled: Boolean = true,
    sub: Boolean = false,
    textMinimum: Dp = 240.dp,
    titleColor: Color = Ct.text,
    subtitleColor: Color = Ct.textDim,
    onTextClick: (() -> Unit)? = null,
    /** False: the search passes it by (a server's address under its switch, say). */
    find: Boolean = true,
    control: (@Composable RowScope.() -> Unit)? = null,
) {
    if (registered(title, subtitle, keywords, find)) return
    SRowFrame(title, enabled, sub) { modifier ->
        RowLayout(
            modifier, textMinimum,
            text = {
                Column(
                    (if (onTextClick != null && enabled) Modifier.pointerInput(onTextClick) { detectTapGestures { onTextClick() } } else Modifier),
                    verticalArrangement = Arrangement.spacedBy(2.dp),
                ) {
                    if (title.isNotEmpty()) Text(title, color = titleColor, fontSize = 15.sp, lineHeight = 20.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta)
                    if (subtitle.isNotEmpty()) Text(subtitle, color = subtitleColor, fontSize = 13.sp, lineHeight = 18.sp, fontFamily = Jakarta)
                }
            },
            control = control,
        )
    }
}

/**
 * Something the search finds like a row, drawn as it is (the profile's picture and name, a list): its
 * title, explaining line and keywords only for the search.
 */
@Composable
fun SItem(title: String, subtitle: String = "", keywords: String = "", content: @Composable () -> Unit) {
    if (registered(title, subtitle, keywords)) return
    SRowFrame(title, enabled = true, sub = false) { modifier -> Box(modifier) { content() } }
}

/** In the search's look through every page: the row tells it about itself and is not drawn. */
@Composable
private fun registered(title: String, subtitle: String, keywords: String, find: Boolean = true): Boolean {
    val collect = LocalSettingsCollect.current ?: return false
    if (title.isEmpty() || !find) return true
    val def = LocalSettingsPageDef.current
    val group = LocalSettingsGroup.current
    DisposableEffect(title, subtitle) {
        val hit = SettingsHit(def?.key.orEmpty(), def?.title.orEmpty(), group, title, subtitle, keywords)
        collect.add(hit)
        onDispose { collect.remove(hit) }
    }
    return true
}

/** What every row is: where it is on the page (for the search), lit up when found, the whole of it shown when its control has the focus. */
@OptIn(androidx.compose.foundation.ExperimentalFoundationApi::class)
@Composable
private fun SRowFrame(title: String, enabled: Boolean, sub: Boolean, content: @Composable (Modifier) -> Unit) {
    val page = LocalSettingsPage.current
    val scope = rememberCoroutineScope()
    val bring = remember { BringIntoViewRequester() }
    val requester = remember { FocusRequester() }
    if (page != null && title.isNotEmpty()) DisposableEffect(page, title) {
        page.requesters[title] = requester
        onDispose { if (page.requesters[title] === requester) page.requesters.remove(title); page.rows.remove(title) }
    }
    val lit = page != null && title.isNotEmpty() && page.flash == title
    val glow by animateFloatAsState(if (lit) 1f else 0f, tween(if (lit) 120 else 600), label = "found")
    val shape = RoundedCornerShape(14.dp)
    content(
        Modifier
            .fillMaxWidth()
            .then(if (page != null && title.isNotEmpty()) Modifier.onGloballyPositioned { page.rows[title] = it } else Modifier)
            .bringIntoViewRequester(bring)
            .onFocusChanged { if (it.hasFocus) scope.launch { runCatching { bring.bringIntoView() } } }
            .focusRequester(requester)
            .focusGroup()
            .then(if (glow > 0f) Modifier.background(Ct.brandFrom.copy(alpha = 0.16f * glow), shape).border(2.dp, Ct.brandFrom.copy(alpha = glow), shape) else Modifier)
            .alpha(if (enabled) 1f else 0.5f)
            .padding(start = if (sub) 34.dp else 18.dp, end = 18.dp, top = 12.dp, bottom = 12.dp),
    )
}

/** The text on the left and the control on the right, or the control under the text where the text would get less than `textMinimum`. */
@Composable
private fun RowLayout(modifier: Modifier, textMinimum: Dp, text: @Composable () -> Unit, control: (@Composable RowScope.() -> Unit)?) {
    Layout(
        contents = listOf(text, {
            if (control != null) Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) { control() }
        }),
        modifier = modifier,
    ) { (texts, controls), constraints ->
        val w = constraints.maxWidth
        val gap = 20.dp.roundToPx()
        val below = 10.dp.roundToPx()
        val ctl = controls.firstOrNull()?.measure(Constraints(maxWidth = w))
        val cw = ctl?.width ?: 0
        val side = ctl == null || cw == 0 || w - cw - gap >= textMinimum.roundToPx()
        val txt = texts.first().measure(Constraints(maxWidth = if (side && cw > 0) (w - cw - gap).coerceAtLeast(0) else w))
        if (side) {
            val h = maxOf(txt.height, ctl?.height ?: 0)
            layout(w, h) {
                txt.place(0, (h - txt.height) / 2)
                ctl?.place(w - cw, (h - ctl.height) / 2)
            }
        } else {
            val h = txt.height + (if (txt.height > 0) below else 0) + (ctl?.height ?: 0)
            layout(w, h) {
                txt.place(0, 0)
                ctl?.place(0, h - ctl.height)
            }
        }
    }
}

// ==================================================================== rows with their control

/** A switch's row: the switch on the right, a tap on the text switches it too. */
@Composable
fun SToggle(title: String, subtitle: String = "", checked: Boolean, enabled: Boolean = true, keywords: String = "", sub: Boolean = false,
    onChange: (Boolean) -> Unit) {
    SRow(title, subtitle, keywords, enabled, sub, onTextClick = { onChange(!checked) }) {
        CtToggle(checked, onChange, enabled = enabled, label = title)
    }
}

/** Two to four choices side by side (Segmented). */
@Composable
fun SChoice(title: String, subtitle: String = "", choices: List<String>, chosen: Int, enabled: Boolean = true, keywords: String = "",
    sub: Boolean = false, textMinimum: Dp = 200.dp, onChoose: (Int) -> Unit) {
    SRow(title, subtitle, keywords, enabled, sub, textMinimum) { CtSegmented(choices, chosen, enabled, onChoose) }
}

/** A choice of many (Dropdown). */
@Composable
fun <T> SDrop(title: String, subtitle: String = "", shown: String, choices: List<Pair<T, String>>, chosen: T?, enabled: Boolean = true,
    keywords: String = "", sub: Boolean = false, onPick: (T) -> Unit) {
    SRow(title, subtitle, keywords, enabled, sub, textMinimum = 200.dp) { CtDropdown(shown, choices, chosen, enabled, onPick) }
}

/** An amount on a slider with its value beside it (ValueSlider); the remote's left and right move it a step. */
@Composable
fun SSlider(title: String, subtitle: String = "", value: Float, range: ClosedFloatingPointRange<Float>, step: Float, valueText: String,
    enabled: Boolean = true, keywords: String = "", sub: Boolean = false, valueWidth: Dp = 64.dp, width: Dp = 260.dp, textMinimum: Dp = 200.dp,
    onDone: () -> Unit = {}, onChange: (Float) -> Unit) {
    SRow(title, subtitle, keywords, enabled, sub, textMinimum) {
        CtSlider(value, onChange, range, step, Modifier.weight(1f, fill = false), enabled = enabled, valueText = valueText, valueWidth = valueWidth,
            onDone = onDone, label = title, width = width)
    }
}

// ==================================================================== the controls

/** An on/off switch (Toggle.qml): 44 x 26, purple when on, the focus ring around it. */
@Composable
fun CtToggle(checked: Boolean, onChange: (Boolean) -> Unit, modifier: Modifier = Modifier, enabled: Boolean = true, label: String = "") {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val knob by animateDpAsState(if (checked) 21.dp else 3.dp, tween(120), label = "knob")
    val track by animateColorAsState(if (checked) Ct.buttonFrom else Color(0xFF3A3458), tween(120), label = "track")
    Box(
        modifier
            .minimumInteractiveComponentSize()
            .toggleable(checked, interactionSource = interaction, indication = null, enabled = enabled, role = Role.Switch, onValueChange = onChange)
            .then(if (label.isNotEmpty()) Modifier.semantics { contentDescription = label } else Modifier),
        contentAlignment = Alignment.Center,
    ) {
        Box(
            Modifier.size(44.dp, 26.dp).clip(RoundedCornerShape(13.dp)).background(track)
                .then(if (focused) Modifier.border(2.dp, Ct.focus, RoundedCornerShape(13.dp)) else Modifier),
        ) {
            Box(Modifier.offset(x = knob, y = 3.dp).size(20.dp).clip(CircleShape).background(if (checked) Color.White else Color(0xFFCFCBE6)))
        }
    }
}

/** Two or more choices, all on screen at once (Segmented.qml): one field, the chosen one solid purple. Wraps where it cannot fit. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun CtSegmented(choices: List<String>, chosen: Int, enabled: Boolean = true, onChoose: (Int) -> Unit) {
    val shape = RoundedCornerShape(12.dp)
    FlowRow(
        Modifier.clip(shape).background(Ct.field).border(1.dp, Ct.line, shape).padding(3.dp),
        horizontalArrangement = Arrangement.spacedBy(2.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        choices.forEachIndexed { i, label -> Segment(label, i == chosen, enabled) { onChoose(i) } }
    }
}

@Composable
private fun Segment(label: String, chosen: Boolean, enabled: Boolean, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val hovered by interaction.collectIsHoveredAsState()
    val shape = RoundedCornerShape(9.dp)
    Box(
        Modifier
            .heightIn(min = 34.dp)
            .clip(shape)
            .background(if (chosen) Ct.buttonFrom else Color.White.copy(alpha = if (hovered || focused) 0.06f else 0f))
            .then(if (focused) Modifier.border(2.dp, Ct.focus, shape) else Modifier)
            .selectable(chosen, interactionSource = interaction, indication = null, enabled = enabled, role = Role.RadioButton, onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 7.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(label, color = if (chosen) Color.White else SoftText, fontSize = 13.sp, fontWeight = if (chosen) FontWeight.ExtraBold else FontWeight.Bold,
            fontFamily = Jakarta, maxLines = 1, softWrap = false)
    }
}

/**
 * A choice of many (Dropdown.qml): the chosen one on a field with a chevron, as wide as its longest
 * entry (never wider than there is room), the list under it when opened, the remote on the chosen one.
 */
@Composable
fun <T> CtDropdown(shown: String, choices: List<Pair<T, String>>, chosen: T?, enabled: Boolean = true, onPick: (T) -> Unit,
    modifier: Modifier = Modifier) {
    var open by remember { mutableStateOf(false) }
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val turn by animateFloatAsState(if (open) 180f else 0f, tween(120), label = "chevron")
    var fieldWidth by remember { mutableIntStateOf(0) }
    val shape = RoundedCornerShape(12.dp)
    val style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
    Box(modifier) {
        Row(
            Modifier
                .remoteReturn()
                .onSizeChanged { fieldWidth = it.width }
                .heightIn(min = 40.dp)
                .clip(shape)
                .background(Ct.field)
                .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = if (open) 0.2f else 0.12f), shape)
                .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.DropdownList) { open = true }
                .padding(start = 12.dp, end = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            // As wide as the longest entry: each one there, unseen, under the one shown
            Box(Modifier.weight(1f, fill = false)) {
                choices.forEach { (_, name) ->
                    Text(name, style = style, maxLines = 1, softWrap = false, color = Color.Transparent, modifier = Modifier.clearAndSetSemantics { })
                }
                Text(shown, style = style, color = Ct.text, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            Spacer(Modifier.width(10.dp))
            CtIcon("chevron-down", Modifier.size(16.dp).rotate(turn), color = Ct.textSoft)
        }
        val density = LocalDensity.current
        DropdownMenu(
            open, onDismissRequest = { open = false },
            offset = DpOffset(0.dp, 4.dp),
            shape = RoundedCornerShape(12.dp),
            containerColor = Ct.popup,
            border = BorderStroke(1.dp, Ct.lineStrong),
            modifier = Modifier.widthIn(min = with(density) { fieldWidth.toDp() }),
        ) {
            MenuLayer {
                val chosenRequester = remember { FocusRequester() }
                val moves = remoteMoves()
                LaunchedEffect(Unit) {
                    withFrameNanos { }
                    if (moves) runCatching { chosenRequester.requestFocus() }
                }
                choices.forEach { (key, name) ->
                    DropEntry(name, key == chosen, if (key == chosen) Modifier.focusRequester(chosenRequester) else Modifier) {
                        open = false
                        onPick(key)
                    }
                }
            }
        }
    }
}

/** One entry of a dropdown's list: the chosen one bold, the remote's one lit with the focus ring. */
@Composable
internal fun DropEntry(name: String, chosen: Boolean, modifier: Modifier = Modifier, detail: String = "", onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val hovered by interaction.collectIsHoveredAsState()
    val shape = RoundedCornerShape(8.dp)
    Column(
        modifier
            .fillMaxWidth()
            .padding(horizontal = 4.dp, vertical = 1.dp)
            .heightIn(min = 38.dp)
            .clip(shape)
            .background(if (focused || hovered) Ct.brandFrom.copy(alpha = 0.22f) else Color.Transparent)
            .then(if (focused) Modifier.border(2.dp, Ct.focus, shape) else Modifier)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 8.dp),
        verticalArrangement = Arrangement.Center,
    ) {
        Text(name, color = if (chosen) Ct.text else SoftText, fontSize = 14.sp, fontWeight = if (chosen) FontWeight.ExtraBold else FontWeight.SemiBold,
            fontFamily = Jakarta)
        if (detail.isNotEmpty()) Text(detail, color = Ct.textDim, fontSize = 12.sp, fontFamily = Jakarta)
    }
}

/**
 * An amount (ValueSlider.qml): a track with the brand's gradient, a round knob, the value beside it.
 * A finger drags or taps it (a vertical move still scrolls the page); the remote's and a controller's
 * left and right move it a `step`; `onDone` when a move ends (for settings saved only then).
 */
@Composable
fun CtSlider(
    value: Float,
    onChange: (Float) -> Unit,
    range: ClosedFloatingPointRange<Float>,
    step: Float,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    valueText: String = "",
    valueWidth: Dp = 64.dp,
    label: String = "",
    /** At most this wide, the value included (less where there is not the room). */
    width: Dp = 260.dp,
    onDone: () -> Unit = {},
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val now by rememberUpdatedState(value)
    val change by rememberUpdatedState(onChange)
    val done by rememberUpdatedState(onDone)
    val from = range.start
    val to = range.endInclusive
    fun snapped(v: Float): Float {
        val s = if (step > 0f) from + ((v - from) / step).roundToInt() * step else v
        return s.coerceIn(from, to)
    }
    val fraction = if (to > from) ((value - from) / (to - from)).coerceIn(0f, 1f) else 0f
    Row(modifier.widthIn(max = width).fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Box(
            Modifier
                .weight(1f)
                .height(32.dp)
                .onPreviewKeyEvent { e ->
                    if (!enabled || e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
                    // At its end the key goes on: the remote moves to what is beside it (the sidebar, the
                    // next control) instead of staying on a slider that cannot go further
                    when (e.key) {
                        Key.DirectionLeft -> if (now <= from) false else { change(snapped(now - step)); done(); true }
                        Key.DirectionRight -> if (now >= to) false else { change(snapped(now + step)); done(); true }
                        else -> false
                    }
                }
                .focusable(enabled, interaction)
                .semantics {
                    if (label.isNotEmpty()) contentDescription = label
                    if (valueText.isNotEmpty()) stateDescription = valueText
                    progressBarRangeInfo = ProgressBarRangeInfo(value, range)
                    setProgress { v -> change(snapped(v)); done(); true }
                }
                .pointerInput(enabled, from, to, step) {
                    if (!enabled) return@pointerInput
                    val pad = 9.dp.toPx()
                    detectTapGestures { p ->
                        val f = ((p.x - pad) / (size.width - 2 * pad)).coerceIn(0f, 1f)
                        change(snapped(from + f * (to - from)))
                        done()
                    }
                }
                .pointerInput(enabled, from, to, step) {
                    if (!enabled) return@pointerInput
                    val pad = 9.dp.toPx()
                    detectHorizontalDragGestures(onDragEnd = { done() }, onDragCancel = { done() }) { c, _ ->
                        val f = ((c.position.x - pad) / (size.width - 2 * pad)).coerceIn(0f, 1f)
                        change(snapped(from + f * (to - from)))
                        c.consume()
                    }
                }
                .drawBehind {
                    val pad = 9.dp.toPx()
                    val track = 6.dp.toPx()
                    val w = size.width - 2 * pad
                    val cy = size.height / 2
                    val r = androidx.compose.ui.geometry.CornerRadius(track / 2)
                    drawRoundRect(Color.White.copy(alpha = 0.14f), Offset(pad, cy - track / 2), androidx.compose.ui.geometry.Size(w, track), r)
                    if (fraction > 0f) drawRoundRect(
                        Brush.horizontalGradient(listOf(Ct.brandFrom, Ct.brandTo), startX = pad, endX = pad + w),
                        Offset(pad, cy - track / 2), androidx.compose.ui.geometry.Size(w * fraction, track), r,
                    )
                    val x = pad + w * fraction
                    val knob = 9.dp.toPx()
                    drawCircle(Color.White, knob, Offset(x, cy))
                    drawCircle(Ct.brandFrom, knob - 1.5.dp.toPx(), Offset(x, cy), style = Stroke(3.dp.toPx()))
                    if (focused) drawCircle(Ct.focus, knob + 4.dp.toPx(), Offset(x, cy), style = Stroke(2.dp.toPx()))
                },
        )
        if (valueText.isNotEmpty()) Text(
            valueText, color = Ct.text, fontSize = 13.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta, maxLines = 1,
            textAlign = TextAlign.End, modifier = Modifier.padding(start = 12.dp).width(valueWidth),
        )
    }
}

/** A text field of the settings (the desktop's Field): kept as it is typed; `hidden` shows dots unless it is being typed (streamer mode). */
@Composable
fun SField(
    value: String,
    onChange: (String) -> Unit,
    placeholder: String,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    hidden: Boolean = false,
    keyboardType: KeyboardType = KeyboardType.Text,
    onDone: (() -> Unit)? = null,
) {
    var typing by remember { mutableStateOf(false) }
    CtTextField(
        value = value,
        onValueChange = onChange,
        enabled = enabled,
        singleLine = true,
        visualTransformation = if (hidden && !typing) PasswordVisualTransformation() else VisualTransformation.None,
        placeholder = { Text(placeholder, color = Ct.textDim, fontSize = 15.sp, fontFamily = Jakarta, maxLines = 1) },
        keyboardOptions = KeyboardOptions(keyboardType = keyboardType, imeAction = ImeAction.Done),
        keyboardActions = KeyboardActions(onDone = { onDone?.invoke() }),
        shape = RoundedCornerShape(12.dp),
        colors = settingsFieldColors(),
        textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
        modifier = modifier.onFocusChanged { typing = it.isFocused },
    )
}

@Composable
internal fun settingsFieldColors() = OutlinedTextFieldDefaults.colors(
    focusedBorderColor = Ct.focus, unfocusedBorderColor = Color.White.copy(alpha = 0.12f), disabledBorderColor = Color.White.copy(alpha = 0.06f),
    focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field, disabledContainerColor = Ct.field,
    cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text, disabledTextColor = Ct.textDim,
)

/** A short pause, then the lit row goes dark again (the search's reveal). */
internal suspend fun SettingsPageState.light(title: String) {
    flash = title
    delay(1500)
    if (flash == title) flash = ""
}
