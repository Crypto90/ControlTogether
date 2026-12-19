// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/*
 * The parts of the Join and Host pages (JoinPage.kt, HostPage.kt) in the desktop's look
 * (gui/src/qml/controls): the page with its title bar (DialogView), the small capital headings
 * (SectionLabel), the labels of a room (Badge), a choice as a card (HostDialog's ChoiceCard), a row
 * that is on or off (ToggleRow), a few choices side by side (Segmented), the room's size (Stepper),
 * a choice from a list (ComboBox), a field, radio buttons and check boxes, and the pill buttons
 * (PillButton: primary, brand, ghost). Each with the app's focus ring for a TV remote.
 */

/** The desktop's line colours of the pages: a card's edge, a field's. */
internal val PageLine = Color.White.copy(alpha = 0.08f)

/**
 * A page as the desktop's (DialogView, JoinDialog): the whole screen, a soft glow from the top left,
 * the title bar (Back, the title, what stands beside it), what scrolls under it, a bar at the
 * bottom. The remote goes in and stays in it; Back closes it. Back is not something the remote
 * stops on (the remote's own Back does the same), as on the desktop.
 */
@Composable
internal fun PageFrame(
    title: String,
    onBack: () -> Unit,
    /** The title bar: TitleRow with what stands beside the title, and what goes under it. */
    bar: @Composable ColumnScope.() -> Unit = { TitleRow(title, onBack) },
    footer: (@Composable () -> Unit)? = null,
    content: @Composable BoxScope.() -> Unit,
) {
    BackHandler { onBack() }
    val screen = LocalCtScreen.current
    Box(
        Modifier.fillMaxSize().background(Ct.ground)
            .drawBehind {
                // The desktop's soft purple glow from the top left corner (an ellipse 900 wide, 400 high)
                scale(1f, 400f / 900f, pivot = Offset.Zero) {
                    drawCircle(
                        Brush.radialGradient(listOf(Ct.brandFrom.copy(alpha = 0.16f), Color.Transparent),
                            center = Offset(0f, -90f), radius = 900.dp.toPx() * 0.7f),
                        radius = 900.dp.toPx() * 0.7f, center = Offset(0f, -90f),
                    )
                }
            }
            .keepTaps()
            .remoteLayer(title),
    ) {
        Column(Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding()) {
            Column(Modifier.fillMaxWidth().padding(horizontal = pageGutter(screen)).padding(top = if (screen.short) 6.dp else 12.dp, bottom = if (screen.short) 8.dp else 12.dp)) {
                bar()
            }
            Box(Modifier.fillMaxWidth().height(1.dp).background(Color.White.copy(alpha = 0.06f)))
            Box(Modifier.weight(1f).fillMaxWidth()) { content() }
            if (footer != null) {
                Box(Modifier.fillMaxWidth().height(1.dp).background(PageLine))
                Box(Modifier.fillMaxWidth().background(Ct.ground.copy(alpha = 0.92f))) { footer() }
            }
        }
    }
}

/** The page's margin at the sides: the desktop's 16 under 600, 32 from it; a TV's safe area. */
internal fun pageGutter(s: CtScreen): Dp = if (s.tv) 48.dp else if (s.narrow) 16.dp else if (s.short) 22.dp else 32.dp

/** Back and the title, as the desktop's title bar; `trailing` beside it (the invite field, Hosting as). */
@Composable
internal fun TitleRow(title: String, onBack: () -> Unit, trailing: @Composable RowScope.() -> Unit = {}) {
    val screen = LocalCtScreen.current
    Row(Modifier.fillMaxWidth().heightIn(min = if (screen.short) 44.dp else 52.dp), verticalAlignment = Alignment.CenterVertically) {
        // As the desktop's: Back (and the remote's Back) closes; the remote does not stop on it
        CtIconButton("back", "Back", onBack, size = if (screen.short) 40.dp else 46.dp,
            modifier = Modifier.focusProperties { canFocus = false })
        Spacer(Modifier.width(14.dp))
        Text(title, style = MaterialTheme.typography.headlineSmall.copy(fontSize = if (screen.short) 19.sp else 22.sp, fontWeight = FontWeight.ExtraBold),
            maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(end = 14.dp))
        trailing()
    }
}

/** The small capital heading over a group, as the desktop's SectionLabel ("FIND A ROOM", "WHO CAN JOIN"). */
@Composable
internal fun SectionLabel(text: String, modifier: Modifier = Modifier) {
    Text(text.uppercase(), modifier = modifier, color = Ct.headingSoft,
        style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 1.4.sp))
}

/** A field's small title above it ("Language", "Title"), as the desktop's. */
@Composable
internal fun FieldLabel(text: String, modifier: Modifier = Modifier) {
    Text(text, modifier = modifier.padding(bottom = 5.dp), color = Ct.textSoft,
        style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, fontWeight = FontWeight.Bold))
}

/** A card of a page: the desktop's C.Card (its colour, a fine edge, rounded 18). */
@Composable
internal fun PageCard(modifier: Modifier = Modifier, padding: Dp = 16.dp, content: @Composable ColumnScope.() -> Unit) {
    Column(
        modifier.fillMaxWidth().clip(RoundedCornerShape(18.dp)).background(Ct.card).border(1.dp, PageLine, RoundedCornerShape(18.dp)).padding(padding),
        content = content,
    )
}

/**
 * The labels on a room, as the desktop's Badge: its tone keeps its meaning everywhere (good on,
 * wait resting or waiting, play how a room is played, door how one gets in, web browsers welcome,
 * system what the game runs on, neutral the rest).
 */
internal enum class BadgeTone(val fill: Long, val text: Long, val dot: Long) {
    Good(0x1f34d399, 0xff9ff0cc, 0xff34d399),
    Wait(0x1ff5b942, 0xfffbd98c, 0xfff5b942),
    Brand(0x248c52ff, 0xffcdb6ff, 0xffa77bff),
    Neutral(0x14ffffff, 0xffe7e4fa, 0xffe7e4fa),
    Play(0x1c00f2ff, 0xff9ef7ff, 0xff00f2ff),
    Door(0x338c52ff, 0xffd8c6ff, 0xffa77bff),
    Web(0x2434d399, 0xff9ff0cc, 0xff34d399),
    System(0x244f8cff, 0xffc4d8ff, 0xff4f8cff),
    Bad(0x24f0466e, 0xffffc2d1, 0xfff0466e),
}

@Composable
internal fun Badge(text: String, tone: BadgeTone = BadgeTone.Neutral, dot: Boolean = false, small: Boolean = true) {
    Row(
        Modifier.height(if (small) 22.dp else 24.dp).clip(RoundedCornerShape(999.dp)).background(Color(tone.fill))
            .padding(horizontal = if (small) 9.dp else 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (dot) {
            Box(Modifier.size(7.dp).clip(CircleShape).background(Color(tone.dot)))
            Spacer(Modifier.width(6.dp))
        }
        Text(text, color = Color(tone.text), maxLines = 1,
            style = TextStyle(fontFamily = Jakarta, fontSize = if (small) 11.5.sp else 12.sp, fontWeight = FontWeight.Bold))
    }
}

/** On Twitch: the desktop's filled purple label with its white dot. */
@Composable
internal fun TwitchBadge(text: String) {
    Row(
        Modifier.height(22.dp).clip(RoundedCornerShape(999.dp)).background(Color(0xFF8C52FF)).padding(horizontal = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(6.dp).clip(CircleShape).background(Color.White))
        Spacer(Modifier.width(6.dp))
        Text(text, color = Color.White, maxLines = 1, style = TextStyle(fontFamily = Jakarta, fontSize = 11.5.sp, fontWeight = FontWeight.ExtraBold))
    }
}

/**
 * A focusable surface: its focus ring in the app's focus colour, drawn 4 dp out around it as the
 * desktop draws it (taking no room: the cards line up with the rest of the page).
 */
private fun focusRing(focused: Boolean, radius: Dp): Modifier = Modifier.drawWithContent {
    drawContent()
    if (!focused) return@drawWithContent
    val out = 4.dp.toPx()
    val line = 2.dp.toPx()
    drawRoundRect(
        Ct.focus, topLeft = Offset(-out + line / 2, -out + line / 2),
        size = androidx.compose.ui.geometry.Size(size.width + 2 * out - line, size.height + 2 * out - line),
        cornerRadius = androidx.compose.ui.geometry.CornerRadius((radius + 4.dp).toPx()), style = Stroke(line),
    )
}

/** The emulator check follows the remote by what it stops on (as CtButton). */
private fun Modifier.noteFocus(what: String): Modifier =
    if (RemoteTest.noKeyboard) this.onFocusChanged { if (it.isFocused) note("on $what") } else this

/**
 * A choice as a card, as the desktop's ChoiceCard: what stands in front (a drawing, an icon), its
 * title and a line about it, the round tick on the right for things (consoles); chosen in the
 * brand's colour. `compact` for the choices inside a group (Who gets in).
 */
@Composable
internal fun ChoiceCard(
    title: String,
    subtitle: String,
    chosen: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    subtitleColor: Color = Ct.textSoft,
    tick: Boolean = false,
    compact: Boolean = false,
    enabled: Boolean = true,
    focus: FocusRequester? = null,
    /** The line about it at most so many lines (a short screen: 2). */
    subtitleLines: Int = Int.MAX_VALUE,
    leading: (@Composable () -> Unit)? = null,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val radius = if (compact) 14.dp else 16.dp
    val shape = RoundedCornerShape(radius)
    Box(modifier.then(focusRing(focused, radius))) {
        Row(
            Modifier.fillMaxWidth().heightIn(min = if (compact) 48.dp else 60.dp).fillMaxHeight()
                .clip(shape)
                .background(if (chosen) Ct.brandFrom.copy(alpha = if (compact) 0.16f else 0.14f) else Color.White.copy(alpha = 0.04f))
                .border(if (chosen || !compact) 2.dp else 1.dp, if (chosen) Ct.brandFrom else Color.White.copy(alpha = 0.1f), shape)
                .then(if (focus != null) Modifier.focusRequester(focus) else Modifier)
                .noteFocus(title)
                .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.RadioButton, onClick = onClick)
                .padding(horizontal = if (compact) 12.dp else 14.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            if (leading != null) {
                leading()
                Spacer(Modifier.width(if (compact) 10.dp else 12.dp))
            }
            Column(Modifier.weight(1f)) {
                Text(title, color = if (!enabled) Ct.textDim else if (compact && !chosen) Color(0xFFE7E4FA) else Ct.text,
                    maxLines = if (compact) 2 else 1, overflow = TextOverflow.Ellipsis,
                    style = TextStyle(fontFamily = Jakarta, fontSize = if (compact) 13.sp else 15.sp,
                        fontWeight = if (compact) FontWeight.Bold else FontWeight.ExtraBold))
                if (subtitle.isNotEmpty())
                    Text(subtitle, color = if (enabled) subtitleColor else Ct.textDim, modifier = Modifier.padding(top = 2.dp),
                        maxLines = subtitleLines, overflow = TextOverflow.Ellipsis,
                        style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 17.sp))
            }
            if (tick) {
                Spacer(Modifier.width(12.dp))
                Box(
                    Modifier.size(22.dp).clip(CircleShape).background(if (chosen) Ct.brandFrom else Color.Transparent)
                        .border(2.dp, if (chosen) Ct.brandFrom else Color.White.copy(alpha = 0.28f), CircleShape),
                    contentAlignment = Alignment.Center,
                ) { if (chosen) CtIcon("check", Modifier.size(12.dp)) }
            }
        }
    }
}

/** A line icon on a small tinted square, as the desktop's IconTile. */
@Composable
internal fun IconTile(icon: String, tint: Color = Color.White.copy(alpha = 0.07f), color: Color = Color(0xFFD9D5F2), size: Dp = 34.dp) {
    Box(Modifier.size(size).clip(RoundedCornerShape(10.dp)).background(tint), contentAlignment = Alignment.Center) {
        CtIcon(icon, Modifier.size(size * 0.53f), color = color)
    }
}

/** On or off, as the desktop's Toggle: its track in the button's purple when on. Only drawn: the row it is in is what one presses. */
@Composable
internal fun ToggleKnob(checked: Boolean, enabled: Boolean = true) {
    Box(
        Modifier.width(44.dp).height(26.dp).clip(RoundedCornerShape(13.dp))
            .background(if (!enabled) Color(0xFF2A2640) else if (checked) Color(0xFF7A3CF5) else Color(0xFF3A3458)),
        contentAlignment = if (checked) Alignment.CenterEnd else Alignment.CenterStart,
    ) {
        Box(Modifier.padding(3.dp).size(20.dp).clip(CircleShape).background(if (enabled) Color.White else Color(0xFF8F8AAD)))
    }
}

/**
 * A setting that is on or off as a row, as the desktop's ToggleRow: an icon, what it is, a line
 * about it, the switch; pressing anywhere on it switches it.
 */
@Composable
internal fun ToggleRow(
    title: String, subtitle: String, checked: Boolean, onChange: (Boolean) -> Unit,
    modifier: Modifier = Modifier, icon: String? = null, enabled: Boolean = true,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(14.dp)
    Box(modifier.then(focusRing(focused, 14.dp))) {
        Row(
            Modifier.fillMaxWidth().heightIn(min = 56.dp).fillMaxHeight().clip(shape).background(Color.White.copy(alpha = 0.03f)).border(1.dp, PageLine, shape)
                .noteFocus(title)
                .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Switch) { onChange(!checked) }
                .padding(start = 12.dp, end = 14.dp, top = 10.dp, bottom = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            if (icon != null) {
                IconTile(icon, tint = Color(0xFF7C86FF).copy(alpha = 0.14f), color = Ct.headingSoft)
                Spacer(Modifier.width(12.dp))
            }
            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                Text(title, color = if (enabled) Ct.text else Ct.textDim, style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold))
                if (subtitle.isNotEmpty())
                    Text(subtitle, color = Ct.textDim, modifier = Modifier.padding(top = 1.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, lineHeight = 16.sp))
            }
            ToggleKnob(checked, enabled)
        }
    }
}

/** Two to four choices side by side, as the desktop's Segmented: the chosen one in the button's purple. */
@Composable
internal fun Segmented(items: List<String>, chosen: Int, onPick: (Int) -> Unit, modifier: Modifier = Modifier) {
    Row(
        modifier.fillMaxWidth().height(IntrinsicSize.Min).clip(RoundedCornerShape(12.dp)).background(Ct.field).border(1.dp, PageLine, RoundedCornerShape(12.dp))
            .padding(3.dp),
        horizontalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        items.forEachIndexed { i, label ->
            val interaction = remember { MutableInteractionSource() }
            val focused by interaction.collectIsFocusedAsState()
            val on = i == chosen
            Box(
                Modifier.weight(1f).fillMaxHeight().heightIn(min = 38.dp).clip(RoundedCornerShape(9.dp))
                    .background(if (on) Color(0xFF7A3CF5) else Color.Transparent)
                    .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, RoundedCornerShape(9.dp))
                    .noteFocus(label)
                    .clickable(interactionSource = interaction, indication = null, role = Role.RadioButton) { onPick(i) }
                    .padding(horizontal = 8.dp, vertical = 6.dp),
                contentAlignment = Alignment.Center,
            ) {
                Text(label, color = if (on) Color.White else Color(0xFFD9D5F2), maxLines = 2, textAlign = androidx.compose.ui.text.style.TextAlign.Center,
                    style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 15.sp, fontWeight = if (on) FontWeight.ExtraBold else FontWeight.Bold))
            }
        }
    }
}

/** − the number +, as the desktop's Stepper (Room size). */
@Composable
internal fun RoomStepper(value: Int, from: Int, to: Int, onChange: (Int) -> Unit, lessText: String, moreText: String) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        StepButton("minus", lessText, value > from) { onChange(value - 1) }
        Text("$value", color = Ct.text, textAlign = androidx.compose.ui.text.style.TextAlign.Center, modifier = Modifier.widthIn(min = 34.dp),
            style = TextStyle(fontFamily = Jakarta, fontSize = 18.sp, fontWeight = FontWeight.ExtraBold))
        StepButton("plus", moreText, value < to) { onChange(value + 1) }
    }
}

@Composable
private fun StepButton(icon: String, label: String, enabled: Boolean, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    Box(
        Modifier.size(36.dp).clip(RoundedCornerShape(10.dp)).background(Color.White.copy(alpha = 0.07f))
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, RoundedCornerShape(10.dp))
            .noteFocus(label)
            .pressable(interaction, enabled, onClickLabel = label, onClick = onClick)
            .semantics { contentDescription = label },
        contentAlignment = Alignment.Center,
    ) { CtIcon(icon, Modifier.size(16.dp), color = if (enabled) Ct.text else Ct.textDim.copy(alpha = 0.5f)) }
}

/**
 * A choice from a list, as the desktop's ComboBox: the chosen one in a field with its arrow; the
 * list opens under it (a layer for the remote, never cut off: it scrolls).
 */
@Composable
internal fun ChoiceField(label: String, items: List<Pair<String, String>>, chosen: String, onPick: (String) -> Unit, modifier: Modifier = Modifier) {
    var open by remember { mutableStateOf(false) }
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(12.dp)
    Box(modifier) {
        Row(
            Modifier.fillMaxWidth().height(44.dp).remoteReturn().clip(shape).background(Ct.field)
                .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Ct.lineStrong, shape)
                .noteFocus(label)
                .clickable(interactionSource = interaction, indication = null, role = Role.DropdownList, onClickLabel = label) { open = true }
                .padding(start = 12.dp, end = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(items.firstOrNull { it.first == chosen }?.second ?: items.firstOrNull()?.second.orEmpty(), color = Ct.text, maxLines = 1,
                overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f),
                style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.SemiBold))
            CtIcon("chevron-down", Modifier.size(16.dp), color = Ct.textSoft)
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }, modifier = Modifier.heightIn(max = 360.dp).background(Ct.popup)) { MenuLayer {
            // The remote opens it on the chosen one (as CtDropdown), not at the top of a long list
            val chosenRequester = remember { FocusRequester() }
            val moves = remoteMoves()
            LaunchedEffect(Unit) {
                withFrameNanos { }
                if (moves) runCatching { chosenRequester.requestFocus() }
            }
            items.forEach { (key, text) ->
                DropdownMenuItem(
                    text = { Text(text, color = if (key == chosen) Color(0xFFCDB6FF) else Ct.text, fontWeight = if (key == chosen) FontWeight.ExtraBold else FontWeight.SemiBold) },
                    onClick = { onPick(key); open = false },
                    modifier = if (key == chosen) Modifier.focusRequester(chosenRequester) else Modifier,
                )
            }
        } }
    }
}

/** One of a few, as a row with the desktop's round radio button; the chosen row tinted (Order). */
@Composable
internal fun RadioRow(text: String, chosen: Boolean, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(10.dp)
    Row(
        Modifier.fillMaxWidth().height(42.dp).clip(shape).background(if (chosen) Ct.brandFrom.copy(alpha = 0.16f) else Color.Transparent)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .noteFocus(text)
            .clickable(interactionSource = interaction, indication = null, role = Role.RadioButton, onClick = onClick)
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(20.dp).clip(CircleShape).border(2.dp, if (chosen) Color(0xFFA77BFF) else Color.White.copy(alpha = 0.3f), CircleShape),
            contentAlignment = Alignment.Center) {
            if (chosen) Box(Modifier.size(10.dp).clip(CircleShape).background(Color(0xFFA77BFF)))
        }
        Spacer(Modifier.width(12.dp))
        Text(text, color = Ct.text, style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.Bold))
    }
}

/** On or off with the desktop's square check box, the words beside it (Hide full rooms). */
@Composable
internal fun CheckRow(text: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(10.dp)
    Row(
        Modifier.fillMaxWidth().heightIn(min = 40.dp).clip(shape)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .noteFocus(text)
            .clickable(interactionSource = interaction, indication = null, role = Role.Checkbox) { onChange(!checked) }
            .padding(horizontal = 8.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            Modifier.size(20.dp).clip(RoundedCornerShape(5.dp)).background(if (checked) Color(0xFF7A3CF5) else Color.Transparent)
                .border(2.dp, if (checked) Color(0xFF7A3CF5) else Color.White.copy(alpha = 0.3f), RoundedCornerShape(5.dp)),
            contentAlignment = Alignment.Center,
        ) { if (checked) CtIcon("check", Modifier.size(13.dp)) }
        Spacer(Modifier.width(12.dp))
        Text(text, color = Ct.text, style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.SemiBold))
    }
}

/**
 * A field of the pages, as the desktop's: in the field's colour, its edge in the focus colour while
 * it has it, an icon in front where it has one. On a TV the remote only lights it up: OK opens the
 * keyboard (remoteWaiting).
 */
@Composable
internal fun PageField(
    value: String,
    onChange: (String) -> Unit,
    placeholder: String,
    modifier: Modifier = Modifier,
    icon: String? = null,
    height: Dp = 44.dp,
    hidden: Boolean = false,
    ime: ImeAction = ImeAction.Done,
    onGo: (() -> Unit)? = null,
    focus: FocusRequester? = null,
    /** Drawn with the bar around it: no edge of its own (the invite field). */
    bare: Boolean = false,
    textStyle: TextStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.SemiBold, color = Ct.text),
    onFocus: (Boolean) -> Unit = {},
) {
    val (waiting, waits) = remoteWaiting()
    var focused by remember { mutableStateOf(false) }
    val shape = RoundedCornerShape(12.dp)
    BasicTextField(
        value = value,
        onValueChange = onChange,
        singleLine = true,
        readOnly = waits,
        textStyle = textStyle,
        cursorBrush = SolidColor(Ct.focus),
        visualTransformation = if (hidden) androidx.compose.ui.text.input.PasswordVisualTransformation() else VisualTransformation.None,
        keyboardOptions = KeyboardOptions(imeAction = ime, autoCorrectEnabled = false),
        keyboardActions = KeyboardActions(onGo = { onGo?.invoke() }, onSearch = { onGo?.invoke() }, onDone = { onGo?.invoke() }),
        modifier = modifier
            .then(if (focus != null) Modifier.focusRequester(focus) else Modifier)
            .onFocusChanged { focused = it.isFocused; onFocus(it.isFocused) }
            .noteFocus(placeholder)
            .then(waiting),
        decorationBox = { inner ->
            Row(
                (if (bare) Modifier.fillMaxWidth().height(height) else Modifier.fillMaxWidth().height(height).clip(shape).background(Ct.field)
                    .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Ct.lineStrong, shape))
                    .padding(start = if (bare) 0.dp else 12.dp, end = if (bare) 0.dp else 12.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                if (icon != null) {
                    CtIcon(icon, Modifier.size(16.dp), color = Ct.textSoft)
                    Spacer(Modifier.width(10.dp))
                }
                Box(Modifier.weight(1f), contentAlignment = Alignment.CenterStart) {
                    if (value.isEmpty()) Text(placeholder, color = Ct.textDim, maxLines = 1, overflow = TextOverflow.Ellipsis, style = textStyle.copy(color = Ct.textDim))
                    inner()
                }
            }
        },
    )
}

/**
 * The desktop's PillButton: `kind` says what it does (primary the button's purple, brand the
 * gradient, ghost the quiet one, light white); 44 high, `small` 34. The focus ring as the app's.
 */
@Composable
internal fun PillButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    kind: String = "primary",
    small: Boolean = false,
    enabled: Boolean = true,
    icon: String? = null,
    minWidth: Dp = 0.dp,
    /** The icon after the words (what leaves the app: "external"). */
    iconAfter: Boolean = false,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    val fill: Brush = when {
        // Disabled: the desktop's (its own colours, faded)
        !enabled && kind == "brand" -> Brush.horizontalGradient(listOf(Ct.buttonFrom.copy(alpha = 0.45f), Ct.buttonTo.copy(alpha = 0.45f)))
        !enabled && kind == "primary" -> SolidColor(Color(0xFF7A3CF5).copy(alpha = 0.45f))
        kind == "brand" -> Ct.buttonGradient
        kind == "primary" -> SolidColor(Color(0xFF7A3CF5))
        kind == "light" -> SolidColor(Ct.text)
        else -> SolidColor(if (focused) Color.White.copy(alpha = 0.08f) else Color.Transparent)
    }
    val fg = when {
        !enabled -> if (kind == "ghost") Ct.textDim else Color.White.copy(alpha = 0.6f)
        kind == "light" -> Color(0xFF1B1340)
        else -> Color.White
    }
    Box(
        modifier
            .remoteReturn()
            .noteFocus(text)
            .heightIn(min = if (small) 34.dp else 44.dp)
            .widthIn(min = minWidth)
            .clip(shape)
            .background(fill)
            .border(if (focused) 2.dp else if (kind == "ghost") 1.dp else 0.dp,
                if (focused) Ct.focus else if (kind == "ghost") Color.White.copy(alpha = 0.12f) else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(horizontal = if (small) 13.dp else 20.dp),
        contentAlignment = Alignment.Center,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (icon != null && !iconAfter) {
                CtIcon(icon, Modifier.size(if (small) 15.dp else 17.dp), color = fg)
                Spacer(Modifier.width(8.dp))
            }
            Text(text, color = fg, maxLines = 1, softWrap = false,
                style = TextStyle(fontFamily = Jakarta, fontSize = if (small) 13.sp else 15.sp, fontWeight = if (kind == "ghost") FontWeight.Bold else FontWeight.ExtraBold))
            if (icon != null && iconAfter) {
                Spacer(Modifier.width(8.dp))
                CtIcon(icon, Modifier.size(if (small) 14.dp else 16.dp), color = fg)
            }
        }
    }
}

/** A picture's stand-in, as the desktop's: the brand's gradient with the first letter (a room's game, a session). */
@Composable
internal fun LetterTile(text: String, size: Dp, modifier: Modifier = Modifier, radius: Dp = 14.dp) {
    Box(
        modifier.size(size).clip(RoundedCornerShape(radius)).background(Brush.linearGradient(listOf(Ct.brandFrom, Ct.brandTo))),
        contentAlignment = Alignment.Center,
    ) {
        Text(text.trim().firstOrNull()?.uppercase() ?: "?", color = Color.White,
            style = TextStyle(fontFamily = Jakarta, fontSize = (size.value * 0.41f).sp, fontWeight = FontWeight.ExtraBold))
    }
}

/** A dashed frame, as the desktop's room preview ("Your room in the list"). */
internal fun Modifier.dashedFrame(color: Color, radius: Dp): Modifier = this.drawBehind {
    val r = radius.toPx()
    drawRoundRect(color, style = Stroke(width = 1.dp.toPx(), pathEffect = PathEffect.dashPathEffect(floatArrayOf(4.dp.toPx(), 3.dp.toPx()))),
        cornerRadius = androidx.compose.ui.geometry.CornerRadius(r, r))
}

/**
 * A text of several lines (what went wrong, then what to try, a line each): the first in bold, the steps
 * under it lighter. A single line stays as it is.
 */
internal fun withSteps(text: String): AnnotatedString = buildAnnotatedString {
    val first = text.substringBefore('\n')
    append(text)
    if (first.length < text.length) {
        addStyle(SpanStyle(fontWeight = FontWeight.Bold), 0, first.length)
        addStyle(SpanStyle(fontWeight = FontWeight.Medium), first.length, text.length)
    }
}

/**
 * A note in a tinted box with its dot (why something cannot be, what is going on): the desktop's. One of
 * several lines (withSteps) has its dot at the first.
 */
@Composable
internal fun NoteBox(text: String, tone: BadgeTone, modifier: Modifier = Modifier, leading: (@Composable () -> Unit)? = null, trailing: (@Composable () -> Unit)? = null) {
    val c = Color(tone.dot)
    Row(
        modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(c.copy(alpha = 0.1f)).border(1.dp, c.copy(alpha = 0.45f), RoundedCornerShape(14.dp))
            .padding(start = 14.dp, end = 10.dp, top = 10.dp, bottom = 10.dp),
        verticalAlignment = if ('\n' in text) Alignment.Top else Alignment.CenterVertically,
    ) {
        if (leading != null) leading() else Box(Modifier.padding(top = if ('\n' in text) 6.dp else 0.dp).size(8.dp).clip(CircleShape).background(c))
        Spacer(Modifier.width(12.dp))
        Text(withSteps(text), color = Color(tone.text), modifier = Modifier.weight(1f),
            style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 19.sp, fontWeight = FontWeight.Bold))
        if (trailing != null) {
            Spacer(Modifier.width(10.dp))
            trailing()
        }
    }
}

/** Asks for the focus once the remote (or a controller, a keyboard) moves around: the page's first stop. */
@Composable
internal fun FirstFocus(requester: FocusRequester, key: Any? = Unit) {
    val moves = remoteMoves()
    LaunchedEffect(key, moves) {
        if (!moves) return@LaunchedEffect
        androidx.compose.runtime.withFrameNanos { }
        runCatching { requester.requestFocus() }
    }
}
