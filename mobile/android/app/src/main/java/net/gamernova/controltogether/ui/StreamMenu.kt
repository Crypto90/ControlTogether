// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.BitmapFactory
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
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
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.layout.Layout
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.zIndex
import kotlin.math.PI
import kotlin.math.floor
import kotlin.math.roundToInt
import kotlin.math.sin
import net.gamernova.controltogether.LiveStream
import net.gamernova.controltogether.Player

/*
 * The stream menu as the desktop's (gui/src/qml/StreamMenuContent.qml with PlayTogetherBar.qml), one
 * for every session: a friend's (Play.kt), one's own console or game computer and sharing it
 * (Consoles.kt, Hosting.kt). On a wide screen (CtScreen.menuWide) it frames the game: the top bar
 * with the connection and the ways out, the room panel at the right, the dock at the bottom. Under
 * that (a phone, the Thor's top screen, any short screen) the desktop's narrow form: one panel at
 * the side, the whole height, with the same parts. Each role shows only what it has.
 */

/** The menu's own colours, the desktop's (StreamMenuContent.qml, PlayTogetherBar.qml). */
internal object Sm {
    val scrim = Color(6, 4, 16)
    val panel = Color(16, 13, 34, 245)
    val dock = Color(14, 11, 30, 235)
    val pill = Color(14, 11, 30, 224)
    val edge = Color.White.copy(alpha = 0.10f)
    val edgeStrong = Color.White.copy(alpha = 0.12f)
    val soft = Color(0xFFCDB6FF)
    val dimText = Color(0xFFD9D5F2)
    val dangerText = Color(0xFFFFC2D1)
    val tile = Color(0xFF141126)
    val onLight = Color(0xFF2A1366)
    val track = Color(0xFF3A3458)

    /** One colour per place in the session, the same in the panel, the chat and on the game picture. */
    private val slots = listOf(0xFFB18CFF, 0xFF00F2FF, 0xFF34D399, 0xFFF472B6, 0xFFFBBF24, 0xFF60A5FA, 0xFFFB923C, 0xFFA3E635, 0xFFE879F9)
    fun slot(slot: Int): Color = Color(slots[((slot % slots.size) + slots.size) % slots.size])
}

/** The desktop's focus ring: 2 dp of the focus colour, a little outside the control. */
internal fun Modifier.focusRing(on: Boolean, radius: Dp, outset: Dp = 4.dp): Modifier = drawBehind {
    if (!on) return@drawBehind
    val o = outset.toPx()
    val w = 2.dp.toPx()
    drawRoundRect(
        Ct.focus, topLeft = Offset(-o + w / 2, -o + w / 2), size = Size(size.width + 2 * o - w, size.height + 2 * o - w),
        cornerRadius = CornerRadius(radius.toPx() + o), style = Stroke(w),
    )
}

/** What the connection pill says: where, and whether it waits (amber, pulsing) or plays (green). */
data class Connection(
    val text: String,
    val waiting: Boolean = false,
    /** The bit rate and the loss while connected; null leaves them out. */
    val mbps: Double? = null,
    val loss: Double? = null,
    /** Frames dropped here. */
    val dropped: Long = 0,
)

/** A badge's tone, as the desktop's C.Badge: its ground, its text, its dot. */
enum class SmTone(val ground: Color, val text: Color, val dot: Color) {
    Good(Color(0x1F34D399), Color(0xFF9FF0CC), Color(0xFF34D399)),
    Wait(Color(0x1FF5B942), Color(0xFFFBD98C), Color(0xFFF5B942)),
    Neutral(Color(0x14FFFFFF), Color(0xFFE7E4FA), Color(0xFFE7E4FA)),
    Play(Color(0x1C00F2FF), Color(0xFF9EF7FF), Color(0xFF00F2FF)),
    Bad(Color(0x24F0466E), Color(0xFFFFC2D1), Color(0xFFF0466E)),
}

@Composable
fun SmBadge(text: String, tone: SmTone, dot: Boolean = false, modifier: Modifier = Modifier) {
    Row(
        modifier.height(24.dp).clip(RoundedCornerShape(12.dp)).background(tone.ground).padding(horizontal = 10.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        if (dot) Box(Modifier.size(7.dp).clip(CircleShape).background(tone.dot))
        Text(text, color = tone.text, fontSize = 12.sp, fontWeight = FontWeight.Bold, maxLines = 1, softWrap = false)
    }
}

/**
 * The connection along the top, as the desktop's: a dot (green while it plays, amber pulsing while
 * it connects), where, the bit rate, the loss, dropped frames; `more` adds the live badge and the like.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun ConnectionPill(c: Connection, modifier: Modifier = Modifier, more: @Composable () -> Unit = {}) {
    val pulse = rememberInfiniteTransition(label = "pulse")
    val fade by pulse.animateFloat(1f, 0.3f, infiniteRepeatable(tween(600), RepeatMode.Reverse), label = "dot")
    FlowRow(
        modifier.clip(RoundedCornerShape(22.dp)).background(Sm.pill).border(1.dp, Sm.edge, RoundedCornerShape(22.dp))
            .heightIn(min = 44.dp).padding(start = 14.dp, end = 10.dp, top = 10.dp, bottom = 10.dp),
        horizontalArrangement = Arrangement.spacedBy(10.dp), verticalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Box(Modifier.size(17.dp).clip(CircleShape).background((if (c.waiting) Ct.wait else Ct.good).copy(alpha = 0.18f)).align(Alignment.CenterVertically),
            contentAlignment = Alignment.Center) {
            Box(Modifier.size(9.dp).alpha(if (c.waiting) fade else 1f).clip(CircleShape).background(if (c.waiting) Ct.wait else Ct.good))
        }
        Text(c.text, color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, overflow = TextOverflow.Ellipsis,
            modifier = Modifier.align(Alignment.CenterVertically).widthIn(max = 260.dp))
        c.mbps?.let { SmBadge("%.1f Mbps".format(it), SmTone.Play, modifier = Modifier.align(Alignment.CenterVertically)) }
        c.loss?.let { SmBadge("%.1f %% loss".format(it), if (it >= 1.0) SmTone.Bad else SmTone.Neutral, modifier = Modifier.align(Alignment.CenterVertically)) }
        if (c.dropped > 0) SmBadge("${c.dropped} dropped", SmTone.Bad, modifier = Modifier.align(Alignment.CenterVertically))
        more()
    }
}

/** A pill of the top bar: ghost (Go live), danger (End session, Leave, Stop live). */
@Composable
fun TopPill(text: String, icon: String?, danger: Boolean = false, modifier: Modifier = Modifier, hint: String = "", onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val shape = RoundedCornerShape(999.dp)
    Row(
        modifier.focusRing(focused, 22.dp).remoteReturn().height(44.dp).clip(shape)
            .background(if (danger) Color(240, 70, 110, if (pressed) 70 else 41) else Color.White.copy(alpha = if (pressed) 0.14f else 0.06f))
            .border(1.dp, if (danger) Color(240, 70, 110, 140) else Sm.edgeStrong, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .semantics { contentDescription = if (hint.isEmpty()) text else "$text. $hint" }
            .padding(horizontal = 20.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        if (icon != null) CtIcon(icon, Modifier.size(17.dp), color = if (danger) Sm.dangerText else Ct.text)
        Text(text, color = if (danger) Sm.dangerText else Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, softWrap = false)
    }
}

/**
 * The white "Back to game", the first the remote and the controller are on; its cap says what else
 * goes back (B on a controller, Back on a remote).
 */
@Composable
fun BackToGame(onClick: () -> Unit, cap: String?, modifier: Modifier = Modifier) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val shape = RoundedCornerShape(999.dp)
    Row(
        modifier.focusRing(focused, 22.dp).height(44.dp).clip(shape).background(if (pressed) Color(0xFFDDD9EE) else Ct.text)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(start = 18.dp, end = if (cap != null) 10.dp else 18.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("Back to game", color = Sm.onLight, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, softWrap = false)
        if (cap != null)
            Box(Modifier.height(22.dp).widthIn(min = 24.dp).clip(RoundedCornerShape(7.dp)).background(Color(42, 19, 102, 31)).padding(horizontal = 7.dp),
                contentAlignment = Alignment.Center) {
                Text(cap, color = Sm.onLight, fontSize = 11.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1)
            }
    }
}

/**
 * The stream menu over the game: wide, the desktop's three pieces framing it; narrow, one panel at
 * the side. `connection`, `exits` (Go live and the like, before Back to game and the way out),
 * `panel` (the room), `dock` (sound, picture, controller, overlays…) are filled by each session.
 * `focusFirst`: the remote or a controller opened it, Back to game is where it starts.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun StreamMenu(
    onClose: () -> Unit,
    exitText: String,
    onExit: () -> Unit,
    cap: String?,
    connection: @Composable (Modifier) -> Unit,
    extraExits: @Composable () -> Unit = {},
    below: @Composable () -> Unit = {},
    madeBy: String = "",
    panel: (@Composable ColumnScope.() -> Unit)?,
    dock: @Composable () -> Unit,
) {
    val screen = LocalCtScreen.current
    val back = remember { FocusRequester() }
    val moves = remoteMoves()
    // The remote or a controller: Back to game first, as on the desktop (the remote layer lets it)
    LaunchedEffect(Unit) {
        withFrameNanos { }
        note("the stream menu is drawn" + if (moves) " (the remote's)" else "")
    }
    // Opened with the remote or a controller, or one used first while it is open: Back to game is where it starts
    var placed by remember { mutableStateOf(false) }
    LaunchedEffect(moves) {
        if (!moves || placed) return@LaunchedEffect
        repeat(3) { withFrameNanos { } }
        placed = runCatching { back.requestFocus() }.isSuccess
    }
    val exits: @Composable () -> Unit = {
        extraExits()
        BackToGame(onClose, cap, Modifier.focusRequester(back))
        TopPill(exitText, "leave", danger = true, onClick = onExit)
    }
    if (screen.menuWide) BoxWithConstraints(Modifier.fillMaxSize().remoteLayer("the menu")) {
        val w = maxWidth
        val panelW = if (panel != null) (w * 0.2875f).coerceIn(368.dp, 420.dp) else 0.dp
        // The desktop's 16 at the edges; a TV a little more, inside its safe area
        val m = if (screen.tv) 28.dp else 16.dp
        val side = if (panel != null) panelW + 16.dp else 0.dp
        // The game, dimmed: more under the panel
        Box(
            Modifier.fillMaxSize().background(Brush.horizontalGradient(
                0f to Sm.scrim.copy(alpha = 0.30f), 0.55f to Sm.scrim.copy(alpha = 0.45f),
                1f to Sm.scrim.copy(alpha = if (panel != null) 0.78f else 0.45f),
            )).tapToClose(onClose),
        )
        Box(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing).padding(m)) {
            if (panel != null) {
                Column(
                    Modifier.align(Alignment.TopEnd).width(panelW).fillMaxHeight().clip(RoundedCornerShape(22.dp)).background(Sm.panel)
                        .border(1.dp, Sm.edge, RoundedCornerShape(22.dp)).keepTaps()
                        .verticalScroll(rememberScrollState()).padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp),
                ) { panel() }
            }
            // Over the dock: Go live's panel hangs from here
            Column(Modifier.align(Alignment.TopStart).width(w - m * 2 - side).zIndex(1f)) {
                TopBar(connection = { connection(Modifier) }, exits = exits)
                below()
            }
            Column(Modifier.align(Alignment.BottomStart).width(w - m * 2 - side)) {
                if (madeBy.isNotEmpty())
                    Text(madeBy, color = Ct.textDim, fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.padding(start = 6.dp, bottom = 8.dp))
                androidx.compose.runtime.CompositionLocalProvider(LocalDockOneLine provides (w - m * 2 - side >= 1300.dp)) { Dock(content = dock) }
            }
        }
    } else BoxWithConstraints(Modifier.fillMaxSize().remoteLayer("the menu")) {
        val w = maxWidth
        val full = w < 600.dp
        val panelW = if (full) w else minOf(440.dp, maxOf(340.dp, w * 0.62f))
        Box(Modifier.fillMaxSize().background(Sm.scrim.copy(alpha = 0.55f)).tapToClose(onClose))
        Column(
            Modifier.align(Alignment.CenterEnd).width(panelW).fillMaxHeight()
                .clip(if (full) RoundedCornerShape(0.dp) else RoundedCornerShape(topStart = 22.dp, bottomStart = 22.dp)).background(Sm.panel)
                .border(1.dp, Sm.edge, if (full) RoundedCornerShape(0.dp) else RoundedCornerShape(topStart = 22.dp, bottomStart = 22.dp)).keepTaps()
                .windowInsetsPadding(WindowInsets.safeDrawing)
                .verticalScroll(rememberScrollState()).padding(horizontal = 14.dp, vertical = 14.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            connection(Modifier.fillMaxWidth())
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                BackToGame(onClose, cap, Modifier.focusRequester(back))
                TopPill(exitText, "leave", danger = true, onClick = onExit)
                extraExits()
            }
            below()
            if (panel != null) {
                Box(Modifier.fillMaxWidth().height(1.dp).background(Ct.line))
                panel()
            }
            Box(Modifier.fillMaxWidth().height(1.dp).background(Ct.line))
            Dock(Modifier.fillMaxWidth(), dock)
            if (madeBy.isNotEmpty())
                Text(madeBy, color = Ct.textDim, fontSize = 12.sp, modifier = Modifier.padding(start = 4.dp, top = 2.dp))
        }
    }
}

/**
 * The top bar: the connection at the left, the ways out at the right; on one line where both fit,
 * else the ways out under it (the desktop's two rows), wrapping to the right where even they do not fit.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun TopBar(connection: @Composable () -> Unit, exits: @Composable () -> Unit) {
    Layout(
        content = {
            Box { connection() }
            FlowRow(horizontalArrangement = Arrangement.spacedBy(10.dp, Alignment.End), verticalArrangement = Arrangement.spacedBy(10.dp)) { exits() }
        },
    ) { measurables, constraints ->
        val max = constraints.maxWidth
        val gap = 10.dp.roundToPx()
        val free = constraints.copy(minWidth = 0, minHeight = 0)
        val exitsP = measurables[1].measure(free)
        val oneRow = measurables[0].maxIntrinsicWidth(44.dp.roundToPx()) + gap + exitsP.width <= max
        val connP = measurables[0].measure(if (oneRow) free.copy(maxWidth = max - gap - exitsP.width) else free)
        val exitsY = if (oneRow) 0 else connP.height + 8.dp.roundToPx()
        val height = maxOf(connP.height, exitsY + exitsP.height)
        layout(max, height) {
            connP.place(0, 0)
            exitsP.place(max - exitsP.width, exitsY)
        }
    }
}

/** The dock: a dark rounded bar with the controls in a row, wrapping where the screen is narrow. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Dock(modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    Box(modifier.clip(RoundedCornerShape(18.dp)).background(Sm.dock).border(1.dp, Sm.edge, RoundedCornerShape(18.dp)).keepTaps()
        .padding(horizontal = 10.dp, vertical = 8.dp)) {
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) { content() }
    }
}

// ---- the dock's controls

/**
 * A button of the dock (36 high): an icon, or an icon with a word; `checked` lights it (the
 * console's microphone on, a scene up); `chevron` says it opens a list.
 */
@Composable
fun DockButton(
    icon: String?, text: String = "", tip: String = "", checked: Boolean = false, chevron: Boolean = false, enabled: Boolean = true,
    modifier: Modifier = Modifier, onClick: () -> Unit,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val shape = RoundedCornerShape(10.dp)
    val words = text.isNotEmpty()
    Row(
        modifier.focusRing(focused, 10.dp).remoteReturn().height(36.dp).widthIn(min = 36.dp).alpha(if (enabled) 1f else 0.45f).clip(shape)
            .background(if (checked) Color(122, 60, 245, if (pressed) 115 else 89) else Color.White.copy(alpha = if (pressed) 0.14f else if (words) 0.05f else 0.07f))
            .border(if (checked || words) 1.dp else 0.dp, if (checked) Color(140, 82, 255, 179) else Sm.edgeStrong, shape)
            .pressable(interaction, enabled, onClick = onClick)
            .semantics { contentDescription = tip.ifEmpty { text } }
            .padding(horizontal = if (words) 11.dp else 9.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp, Alignment.CenterHorizontally),
    ) {
        if (icon != null) CtIcon(icon, Modifier.size(if (words) 15.dp else 17.dp),
            color = if (checked) Color.White else if (words) Sm.soft else Sm.dimText)
        if (words) Text(text, color = Ct.text, fontSize = 13.sp, fontWeight = FontWeight.Bold, maxLines = 1, softWrap = false)
        if (chevron) CtIcon("chevron-down", Modifier.size(14.dp), color = Ct.textSoft)
    }
}

/** A dock button that opens its list above it (the desktop's menus of the dock). */
@Composable
fun DockMenu(
    icon: String?, text: String, checked: Boolean = false, tip: String = "",
    entries: @Composable ColumnScope.(close: () -> Unit) -> Unit,
) {
    var open by remember { mutableStateOf(false) }
    Box {
        DockButton(icon, text, tip = tip, checked = checked, chevron = true) { open = true }
        SmMenu(open, { open = false }) { entries { open = false } }
    }
}

/** A thin upright line between the dock's groups. */
@Composable
fun DockLine() {
    // As the desktop's: only while the dock is one line (no lines at the ends of wrapped rows)
    if (!LocalDockOneLine.current) return
    Box(Modifier.height(36.dp).width(3.dp), contentAlignment = Alignment.Center) {
        Box(Modifier.width(1.dp).height(26.dp).background(Color.White.copy(alpha = 0.12f)))
    }
}

/** The dock has room for all of it on one line (about 1300 wide): the thin lines between its groups show. */
internal val LocalDockOneLine = androidx.compose.runtime.compositionLocalOf { false }

/** A bar to drag (for a finger); the buttons beside it are for the remote and the controller. */
@Composable
fun DockSlider(value: Float, range: ClosedFloatingPointRange<Float>, onChange: (Float) -> Unit, width: Dp = 88.dp) {
    // As the desktop's DockSlider: a 6 high track, the brand's gradient up to a white round handle
    val change by androidx.compose.runtime.rememberUpdatedState(onChange)
    var w by remember { mutableStateOf(1f) }
    val span = (range.endInclusive - range.start).takeIf { it > 0f } ?: 1f
    val frac = ((value - range.start) / span).coerceIn(0f, 1f)
    val handle = with(androidx.compose.ui.platform.LocalDensity.current) { 7.dp.toPx() }
    fun at(x: Float) = range.start + ((x - handle) / (w - 2 * handle).coerceAtLeast(1f)).coerceIn(0f, 1f) * span
    Canvas(
        Modifier.width(width).height(36.dp).onSizeChanged { w = it.width.toFloat() }
            .pointerInput(range) { detectTapGestures { change(at(it.x)) } }
            .pointerInput(range) { detectHorizontalDragGestures { c, _ -> c.consume(); change(at(c.position.x)) } },
    ) {
        val h = 6.dp.toPx()
        val y = size.height / 2
        val x = handle + frac * (size.width - 2 * handle)
        drawRoundRect(Color.White.copy(alpha = 0.14f), topLeft = Offset(handle, y - h / 2), size = Size(size.width - 2 * handle, h), cornerRadius = CornerRadius(h / 2))
        if (x > handle) drawRoundRect(Brush.horizontalGradient(listOf(Ct.brandFrom, Ct.brandTo), startX = handle, endX = size.width - handle),
            topLeft = Offset(handle, y - h / 2), size = Size(x - handle, h), cornerRadius = CornerRadius(h / 2))
        drawCircle(Color.White, handle, Offset(x, y))
        drawCircle(Ct.brandFrom, handle - 1.dp.toPx(), Offset(x, y), style = Stroke(2.dp.toPx()))
    }
}

/** Words beside a dock group (80 %, 1.20 ×). */
@Composable
fun DockValue(text: String, width: Dp = Dp.Unspecified) {
    Box(Modifier.height(36.dp).then(if (width != Dp.Unspecified) Modifier.width(width) else Modifier), contentAlignment = Alignment.CenterEnd) {
        Text(text, color = Ct.text, fontSize = 13.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, softWrap = false)
    }
}

/**
 * Two to four choices side by side, all on screen at once (the desktop's C.Segmented): the chosen one
 * in the brand's purple. `fill`: as wide as the row, each by its words.
 */
@Composable
fun SmSegmented(labels: List<String>, selected: Int, height: Dp = 40.dp, fill: Boolean = true, modifier: Modifier = Modifier, onSelect: (Int) -> Unit) {
    Row(
        modifier.then(if (fill) Modifier.fillMaxWidth() else Modifier).height(height).clip(RoundedCornerShape(12.dp)).background(Ct.field)
            .border(1.dp, Ct.line, RoundedCornerShape(12.dp)).padding(3.dp),
        horizontalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        labels.forEachIndexed { i, label ->
            val interaction = remember { MutableInteractionSource() }
            val focused by interaction.collectIsFocusedAsState()
            val chosen = i == selected
            Box(
                Modifier.then(if (fill) Modifier.weight(label.length + 6f) else Modifier).fillMaxHeight().clip(RoundedCornerShape(9.dp))
                    .background(if (chosen) Ct.buttonFrom else Color.Transparent)
                    .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, RoundedCornerShape(9.dp))
                    .clickable(interactionSource = interaction, indication = null, role = Role.RadioButton) { onSelect(i) }
                    .padding(horizontal = if (fill) 4.dp else 12.dp),
                contentAlignment = Alignment.Center,
            ) {
                Text(label, color = if (chosen) Color.White else Sm.dimText, fontSize = 13.sp,
                    fontWeight = if (chosen) FontWeight.ExtraBold else FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    textAlign = TextAlign.Center)
            }
        }
    }
}

// ---- menus

/** The ground of every menu of the stream menu, its items a layer for the remote. */
@Composable
fun SmMenu(expanded: Boolean, onDismiss: () -> Unit, content: @Composable ColumnScope.() -> Unit) {
    DropdownMenu(
        expanded = expanded, onDismissRequest = onDismiss, containerColor = Ct.popup, shape = RoundedCornerShape(16.dp),
        border = BorderStroke(1.dp, Ct.lineStrong),
    ) {
        MenuLayer { Column(Modifier.padding(horizontal = 6.dp).widthIn(min = 200.dp, max = 360.dp)) { content() } }
    }
}

/** A line of a menu: an icon, the text, a softer line under it, a tick for the one chosen; red for removing. */
@Composable
fun SmEntry(
    text: String, detail: String = "", icon: String? = null, chosen: Boolean = false, danger: Boolean = false, enabled: Boolean = true,
    onClick: () -> Unit,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    Row(
        Modifier.fillMaxWidth().heightIn(min = if (detail.isNotEmpty()) 52.dp else 40.dp).alpha(if (enabled) 1f else 0.45f)
            .clip(RoundedCornerShape(10.dp))
            .background(if (focused || pressed) Color(140, 82, 255, 51) else if (chosen) Color.White.copy(alpha = 0.05f) else Color.Transparent)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, RoundedCornerShape(10.dp))
            .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(start = 10.dp, end = 16.dp, top = 6.dp, bottom = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (icon != null) {
            CtIcon(icon, Modifier.size(17.dp), color = if (danger) Color(0xFFFF8FA8) else if (chosen) Sm.soft else Ct.textSoft)
            Spacer(Modifier.width(10.dp))
        }
        Column(Modifier.weight(1f, fill = false)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(text, color = if (danger) Color(0xFFFFB3C4) else Ct.text, fontSize = 14.sp,
                    fontWeight = if (danger || chosen) FontWeight.Bold else FontWeight.SemiBold)
                if (chosen) {
                    Spacer(Modifier.width(10.dp))
                    CtIcon("check", Modifier.size(15.dp), color = Sm.soft)
                }
            }
            if (detail.isNotEmpty()) Text(detail, color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(top = 1.dp))
        }
    }
}

@Composable
fun SmMenuLine() {
    Box(Modifier.fillMaxWidth().padding(vertical = 4.dp, horizontal = 6.dp).height(1.dp).background(Ct.line))
}

// ---- the room panel's parts

/** A small heading of the panel: WHO GETS IN, PLAYERS. */
@Composable
fun PanelLabel(text: String, modifier: Modifier = Modifier, color: Color = Ct.headingSoft) {
    Text(text.uppercase(), color = color, fontSize = 11.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 1.3.sp, modifier = modifier)
}

/** The panel's heading: the kind of room over its title, the line under it, buttons at the right. */
@Composable
fun PanelHeader(kicker: String?, kickerIcon: String?, title: String, line: String, trailing: @Composable () -> Unit = {}) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.Top) {
        Column(Modifier.weight(1f)) {
            if (kicker != null) Row(verticalAlignment = Alignment.CenterVertically) {
                if (kickerIcon != null) {
                    CtIcon(kickerIcon, Modifier.size(12.dp), color = Ct.headingSoft)
                    Spacer(Modifier.width(6.dp))
                }
                PanelLabel(kicker)
            }
            Text(title, color = Ct.text, fontSize = 17.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(top = 2.dp))
            if (line.isNotEmpty()) Text(line, color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(top = 2.dp))
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) { trailing() }
    }
}

/** The desktop's switch: a purple track while on; drawn only, the row around it takes the press. */
@Composable
fun SmSwitchLook(on: Boolean) {
    Box(Modifier.width(46.dp).height(26.dp).clip(RoundedCornerShape(13.dp)).background(if (on) Ct.buttonFrom else Sm.track).padding(3.dp),
        contentAlignment = if (on) Alignment.CenterEnd else Alignment.CenterStart) {
        Box(Modifier.size(20.dp).clip(CircleShape).background(if (on) Color.White else Color(0xFFCFCBE6)))
    }
}

/**
 * An option that is on or off, as the desktop's panel shows it: a card with its title, the line
 * that explains it and the switch; the whole card is one press (one stop for the remote).
 */
@Composable
fun PanelSwitch(title: String, text: String, on: Boolean, icon: String? = null, modifier: Modifier = Modifier, onChange: (Boolean) -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(14.dp)
    Row(
        modifier.fillMaxWidth().focusRing(focused, 14.dp).clip(shape).background(Color.White.copy(alpha = 0.04f)).border(1.dp, Ct.line, shape)
            .toggleable(on, interactionSource = interaction, indication = null, role = Role.Switch, onValueChange = onChange)
            .padding(horizontal = 14.dp, vertical = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (icon != null) {
            Box(Modifier.size(40.dp).clip(RoundedCornerShape(12.dp)).background(Color.White.copy(alpha = 0.06f)), contentAlignment = Alignment.Center) {
                CtIcon(icon, Modifier.size(19.dp), color = Sm.soft)
            }
            Spacer(Modifier.width(12.dp))
        }
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text(title, color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold)
            Text(text, color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(top = 2.dp))
        }
        SmSwitchLook(on)
    }
}

/** A square button of the panel (the room size's − and +, the turns' order). */
@Composable
fun SquareButton(icon: String, label: String, enabled: Boolean = true, size: Dp = 40.dp, flip: Boolean = false, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    Box(
        Modifier.focusRing(focused, 12.dp).size(size).alpha(if (enabled) 1f else 0.4f).clip(RoundedCornerShape(12.dp))
            .background(Color.White.copy(alpha = if (pressed) 0.14f else 0.06f))
            .pressable(interaction, enabled, onClick = onClick)
            .semantics { contentDescription = label },
        contentAlignment = Alignment.Center,
    ) { CtIcon(icon, Modifier.size(18.dp).graphicsLayer { if (flip) scaleY = -1f }, color = Ct.text) }
}

/** A title and its line at the left, something at the right (Room size and its stepper). */
@Composable
fun PanelRow(title: String, text: String, textColor: Color = Ct.textSoft, trailing: @Composable () -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(end = 10.dp)) {
            Text(title, color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold)
            if (text.isNotEmpty()) Text(text, color = textColor, fontSize = 12.sp, modifier = Modifier.padding(top = 2.dp))
        }
        trailing()
    }
}

/** The line under a choice that says what it does. */
@Composable
fun PanelHint(text: String) {
    Text(text, color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(top = 2.dp))
}

/** One's own switch: an icon over a word (Mic on, Voices on, Webcam off, Leave voice); its tone says how it stands. */
enum class SwitchTone { Plain, Bad, Good, Dim }

@Composable
fun OwnSwitch(icon: String, text: String, tone: SwitchTone = SwitchTone.Plain, modifier: Modifier = Modifier, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val shape = RoundedCornerShape(12.dp)
    val fg = when (tone) { SwitchTone.Bad -> Sm.dangerText; SwitchTone.Good -> Color(0xFFC9F7E3); SwitchTone.Dim -> Sm.dimText; else -> Ct.text }
    val ground = when (tone) {
        SwitchTone.Bad -> Color(240, 70, 110, 41); SwitchTone.Good -> Color(52, 211, 153, 41)
        SwitchTone.Dim -> Color.White.copy(alpha = 0.04f); else -> Color.White.copy(alpha = 0.07f)
    }
    val edge = when (tone) {
        SwitchTone.Bad -> Color(240, 70, 110, 128); SwitchTone.Good -> Color(52, 211, 153, 128)
        SwitchTone.Dim -> Color.White.copy(alpha = 0.10f); else -> Sm.edgeStrong
    }
    Column(
        modifier.focusRing(focused, 12.dp).height(54.dp).clip(shape).background(ground).border(1.dp, edge, shape)
            .then(if (pressed) Modifier.background(Color.White.copy(alpha = 0.12f)) else Modifier)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 2.dp),
        horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.Center,
    ) {
        CtIcon(icon, Modifier.size(18.dp), color = fg)
        Text(text, color = fg, fontSize = 11.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis,
            modifier = Modifier.padding(top = 4.dp))
    }
}

/** A small pill of the panel (Voice & webcam…, Friends, Music…, Invite, Open big). */
@Composable
fun PanelPill(text: String, icon: String?, modifier: Modifier = Modifier, height: Dp = 32.dp, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val shape = RoundedCornerShape(999.dp)
    Row(
        modifier.focusRing(focused, height / 2).remoteReturn().height(height).clip(shape).background(Color.White.copy(alpha = if (pressed) 0.14f else 0.06f))
            .border(1.dp, Sm.edgeStrong, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 13.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(7.dp),
    ) {
        if (icon != null) CtIcon(icon, Modifier.size(15.dp), color = Ct.text)
        Text(text, color = Ct.text, fontSize = 13.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** A tag on a player's tile: HOST, WEB, LIVE, WATCHING, P2. */
@Composable
fun TileTag(text: String, color: Color) {
    Box(Modifier.height(17.dp).clip(RoundedCornerShape(8.5.dp)).background(color).padding(horizontal = 7.dp), contentAlignment = Alignment.Center) {
        Text(text, color = Color.White, fontSize = 9.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 0.6.sp, maxLines = 1, softWrap = false)
    }
}

/** Three bars that move while somebody talks. */
@Composable
fun TalkBars(modifier: Modifier = Modifier) {
    val t = rememberInfiniteTransition(label = "talk")
    val phase by t.animateFloat(0f, 1f, infiniteRepeatable(tween(900, easing = LinearEasing)), label = "phase")
    Canvas(modifier.width(13.dp).height(12.dp)) {
        for (i in 0 until 3) {
            val h = size.height * (0.45f + 0.55f * (0.5f + 0.5f * sin(2 * PI * (phase - i * 0.29)).toFloat()))
            drawRoundRect(Ct.good, topLeft = Offset(i * 5.dp.toPx(), size.height - h), size = Size(3.dp.toPx(), h), cornerRadius = CornerRadius(1.5.dp.toPx()))
        }
    }
}

/** What a tile shows about one player; the session (a friend's, or the host's) fills it. */
data class TileInfo(
    val player: Player,
    val you: Boolean,
    /** Their webcam's newest picture; null without one. */
    val cam: ByteArray? = null,
    val mirror: Boolean = false,
    val talking: Boolean = false,
    /** Plays now (their buttons reach the game), or only watches. */
    val plays: Boolean = true,
    /** In the voice chat. */
    val voice: Boolean = false,
    val muted: Boolean = false,
    val mutedHere: Boolean = false,
    /** Each their own controller: the player the game sees (P2). */
    val number: Int = 0,
    val keyMouse: Boolean = false,
    val menuOpen: Boolean = false,
)

/**
 * A player as the desktop's tile: their webcam, else their picture or initial; tags along the top;
 * name, controller and voice along the bottom; framed green while they talk, purple while they hold
 * the controller. A press opens what can be done with them (`menu`, under the tile).
 */
@Composable
fun PlayerTile(info: TileInfo, pictures: Map<String, ByteArray>, modifier: Modifier = Modifier, onClick: (() -> Unit)?, menu: @Composable () -> Unit = {}) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val p = info.player
    val cam = remember(info.cam) { info.cam?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    val shape = RoundedCornerShape(10.dp)
    Box(modifier) {
        Box(
            Modifier.fillMaxWidth().height(88.dp).focusRing(focused, 10.dp)
                .drawBehind {
                    if (info.talking) {
                        val o = 4.dp.toPx()
                        drawRoundRect(Color(52, 211, 153, 56), topLeft = Offset(-o / 2, -o / 2), size = Size(size.width + o, size.height + o),
                            cornerRadius = CornerRadius(12.dp.toPx()), style = Stroke(o))
                    }
                }
                .clip(shape).background(Sm.tile)
                .then(if (onClick != null) Modifier.remoteReturn().clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick) else Modifier)
                .semantics { contentDescription = p.name + if (info.you) " (you)" else "" },
        ) {
            Box(Modifier.align(Alignment.TopCenter).padding(top = 11.dp)) { Avatar(p, pictures, talking = false, size = 40.dp) }
            if (cam != null)
                Image(cam, null, contentScale = ContentScale.Crop,
                    modifier = Modifier.fillMaxSize().padding(3.dp).clip(RoundedCornerShape(8.dp)).graphicsLayer { if (info.mirror) scaleX = -1f })
            Row(Modifier.padding(6.dp), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                if (info.number > 0) TileTag("P${info.number}", Color(14, 165, 233, 235))
                if (info.keyMouse) TileTag("M+K", Color(99, 102, 241, 235))
                if (p.live) TileTag("LIVE", Color(0xFFE91916))
                if (p.host) TileTag("HOST", Color(122, 60, 245, 235))
                // Runs the host's viewer queue for their stream
                if (p.runsQueue) Box(Modifier.semantics { contentDescription = "Runs the viewer queue" }) { TileTag("QUEUE", Color(167, 123, 255, 235)) }
                if (p.supporter) TileTag("♥", Color(255, 94, 91, 235))
                if (p.web) TileTag("WEB", Color(16, 140, 98, 235))
                if (!info.plays) TileTag("WATCHING", Color.Black.copy(alpha = 0.65f))
            }
            Row(
                Modifier.align(Alignment.BottomCenter).fillMaxWidth().padding(1.dp).height(24.dp)
                    .clip(RoundedCornerShape(bottomStart = 9.dp, bottomEnd = 9.dp)).background(Color.Black.copy(alpha = 0.62f))
                    .padding(start = 8.dp, end = 7.dp),
                verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                Text(p.name.ifBlank { "Player ${p.slot + 1}" } + if (info.you) " (you)" else "", color = Ct.text, fontSize = 12.sp,
                    fontWeight = FontWeight.ExtraBold, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                if (!p.host) CtIcon(if (info.plays) "gamepad" else "eye", Modifier.size(14.dp).alpha(if (info.plays && p.controller == 0) 0.35f else 1f),
                    color = if (info.plays) Sm.soft else Ct.textSoft)
                if (info.muted || info.mutedHere)
                    Box(Modifier.height(15.dp).clip(RoundedCornerShape(7.5.dp)).background(Color(0xFFD93A61)).padding(horizontal = 6.dp),
                        contentAlignment = Alignment.Center) {
                        Text(if (info.mutedHere && !info.muted) "MUTED HERE" else "MUTED", color = Color.White, fontSize = 9.sp,
                            fontWeight = FontWeight.ExtraBold, letterSpacing = 0.5.sp, maxLines = 1, softWrap = false)
                    }
                else if (info.voice && info.talking) TalkBars()
                else if (info.voice) Box(Modifier.size(8.dp).clip(CircleShape).background(Color.White.copy(alpha = 0.35f)))
            }
            // Talking, the open menu, who holds the controller
            Box(Modifier.fillMaxSize().border(
                if (info.talking || info.menuOpen || p.inControl) 2.dp else 1.dp,
                when {
                    info.talking -> Ct.good
                    info.menuOpen -> Ct.headingSoft
                    p.inControl -> Ct.brandFrom
                    else -> Sm.edgeStrong
                },
                shape,
            ))
        }
        menu()
    }
}

/** The players as the desktop's grid of tiles: two side by side in the panel, more where it is wide. */
@Composable
fun PlayerGrid(tiles: List<TileInfo>, pictures: Map<String, ByteArray>, onClick: (TileInfo) -> (() -> Unit)?, menu: @Composable (TileInfo) -> Unit = {}) {
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val columns = maxOf(2, floor((maxWidth.value + 8f) / 168f).toInt())
        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            tiles.chunked(columns).forEach { row ->
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    // Each by its player: one joining or leaving does not move the remote onto somebody else
                    row.forEach { t -> androidx.compose.runtime.key(t.player.slot) { PlayerTile(t, pictures, Modifier.weight(1f), onClick(t)) { menu(t) } } }
                    repeat(columns - row.size) { Spacer(Modifier.weight(1f)) }
                }
            }
        }
    }
}

/** The line between the panel's parts. */
@Composable
fun PanelLine() {
    Box(Modifier.fillMaxWidth().padding(vertical = 2.dp).height(1.dp).background(Ct.line))
}

/** The panel's chat: the last messages, newest at the bottom, the field, and Open big for the whole chat. */
@Composable
fun InlineChat(
    lines: List<net.gamernova.controltogether.ChatLine>,
    deleted: Set<Int>,
    pending: List<net.gamernova.controltogether.PendingLine>,
    unread: Int,
    openKeys: String,
    onOpenBig: () -> Unit,
    onSend: (String) -> Unit,
    /** The host has turned the chat off for us (a streamer's viewer queue, the host's player menu). */
    closed: Boolean = false,
) {
    PanelLine()
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        PanelLabel("Chat")
        if (unread > 0)
            Box(Modifier.height(18.dp).widthIn(min = 18.dp).clip(RoundedCornerShape(9.dp)).background(Ct.brandTo).padding(horizontal = 6.dp),
                contentAlignment = Alignment.Center) {
                Text("$unread", color = Color.White, fontSize = 11.sp, fontWeight = FontWeight.ExtraBold)
            }
        Spacer(Modifier.weight(1f))
        if (openKeys.isNotEmpty()) Text(openKeys, color = Ct.textDim, fontSize = 11.sp)
        PanelPill("Open big", "chat", height = 30.dp, onClick = onOpenBig)
    }
    val shown = lines.filter { it.seq !in deleted }.takeLast(8)
    if (shown.isEmpty() && pending.isEmpty())
        Text("No messages yet. Say hi!", color = Ct.textDim, fontSize = 12.sp)
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        shown.forEach { m ->
            Text(
                androidx.compose.ui.text.buildAnnotatedString {
                    pushStyle(androidx.compose.ui.text.SpanStyle(color = Sm.slot(m.slot), fontWeight = FontWeight.Bold))
                    append(m.name.ifBlank { "Player ${m.slot + 1}" })
                    pop()
                    append("  ")
                    append(m.text)
                },
                color = Color(0xFFE7E4FA), fontSize = 13.sp,
            )
        }
        pending.forEach { p -> Text(p.text, color = Color(0xFFE7E4FA), fontSize = 13.sp, modifier = Modifier.alpha(0.55f)) }
    }
    ChatInput(placeholder = if (closed) "The host has turned the chat off for you" else "Message everybody…", onSend = onSend, compact = true,
        enabled = !closed)
}

// ---- the dock's groups that every session has

/** What else goes back to the game, on Back to game's cap: B on a controller, Back on a remote. */
fun menuCap(tv: Boolean, padInUse: Boolean): String? = if (padInUse) "B" else if (tv) "Back" else null

/** Who makes this, quietly above the dock (the desktop's line). */
fun madeByLine(): String = "ControlTogether ${net.gamernova.controltogether.BuildConfig.VERSION_NAME} · powered by GamerNova.net"

/** The game's volume: quieter, the bar, louder, how loud (0..100, kept). */
@Composable
fun VolumeGroup(volume: Int, onVolume: (Int) -> Unit) {
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        DockButton("minus", tip = "Quieter", enabled = volume > 0) { onVolume((volume - 5).coerceIn(0, 100)) }
        DockSlider(volume.toFloat(), 0f..100f, { onVolume(it.toInt()) })
        DockButton("plus", tip = "Louder", enabled = volume < 100) { onVolume((volume + 5).coerceIn(0, 100)) }
        DockValue("$volume %", width = 46.dp)
    }
}

/** Fit, Zoom or Stretch, and how far it zooms while zooming. */
@Composable
fun PictureGroup(fit: String, zoom: Float, onFit: (String) -> Unit, onZoom: (Float) -> Unit) {
    val modes = listOf("fit", "zoom", "stretch")
    SmSegmented(listOf("Fit", "Zoom", "Stretch"), modes.indexOf(fit).coerceAtLeast(0), height = 36.dp, fill = false) { onFit(modes[it]) }
    if (fit == "zoom") Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        fun step(z: Float) = ((z * 100f).toInt() / 100f).coerceIn(-1f, 4f)
        DockButton("minus", tip = "Zoom out", enabled = zoom > -1f) { onZoom(step(zoom - 0.1f)) }
        DockSlider(zoom, -1f..4f, { onZoom(step(it)) })
        DockButton("plus", tip = "Zoom in", enabled = zoom < 4f) { onZoom(step(zoom + 0.1f)) }
        DockValue(if (zoom <= -1f + 0.001f) "No black bars" else "%.2f ×".format(if (zoom >= 0f) zoom + 1f else zoom))
    }
}

/** Quality (the renderer's preset), Placebo… for its own settings, and Smoother motion: how the picture is drawn. */
@Composable
fun QualityGroup(onPlacebo: () -> Unit) {
    val context = androidx.compose.ui.platform.LocalContext.current
    remember { net.gamernova.controltogether.Rendering.attach(context) }
    var preset by remember { mutableStateOf(net.gamernova.controltogether.Rendering.preset) }
    var smooth by remember { mutableStateOf(net.gamernova.controltogether.Rendering.smooth) }
    val names = net.gamernova.controltogether.Rendering.presetNames
    DockMenu(null, names[preset.coerceIn(1, names.size - 1)], tip = "Quality") { close ->
        names.drop(1).forEachIndexed { i, n ->
            SmEntry(n, chosen = preset == i + 1) { preset = i + 1; net.gamernova.controltogether.Rendering.preset = i + 1; close() }
        }
    }
    if (preset == net.gamernova.controltogether.Rendering.CUSTOM) DockButton(null, "Placebo…", onClick = onPlacebo)
    DockMenu("motion", "Smoother motion", checked = smooth > 0) { close ->
        listOf(
            "Off" to "Every picture as it comes, no delay",
            "Blend pictures" to "Softer motion, almost no delay",
            "Generate pictures (preview)" to "Moves like 60 from 30, about half a picture later",
        ).forEachIndexed { i, (t, d) ->
            SmEntry(t, d, chosen = smooth == i) { smooth = i; net.gamernova.controltogether.Rendering.smooth = i; close() }
        }
    }
}

/** The controller: how strongly it rumbles, and its settings pages (Controllers…, Keyboard & mouse…, Companion). */
@Composable
fun ControllerMenu(keep: net.gamernova.controltogether.Keep, onControllers: () -> Unit, onKeys: (() -> Unit)?, onCompanion: () -> Unit) {
    var level by remember { mutableStateOf(keep.rumbleLevel) }
    DockMenu("gamepad", "Controller") { close ->
        RumbleNames.forEachIndexed { i, n ->
            SmEntry(if (i == 0) "Rumble off" else "Rumble ${n.lowercase()}", chosen = level == i) { level = i; keep.rumbleLevel = i }
        }
        SmMenuLine()
        SmEntry("Controllers…", icon = "gamepad") { close(); onControllers() }
        if (onKeys != null) SmEntry("Keyboard & mouse…", icon = "keyboard") { close(); onKeys() }
        // A phone or tablet beside the game that does what this menu does
        SmEntry("Companion on another device…", icon = "tablet") { close(); onCompanion() }
    }
}

/** What sits on the game picture: Arrange (drag it into place), Options… (what shows, here and in OBS) and web pages. */
@Composable
fun OverlaysMenu(onArrange: (() -> Unit)?, onOptions: () -> Unit) {
    // Arranging drags with a finger: not on a TV with its remote (the display's options leave it out there too)
    val tv = LocalCtScreen.current.tv
    val context = LocalContext.current
    DockMenu("layers", "Overlays") { close ->
        if (onArrange != null && !tv) SmEntry("Arrange", icon = "layers") { close(); onArrange() }
        SmEntry("Options…", icon = "sliders") { close(); onOptions() }
        // Web pages in the stream, as in OBS
        SmEntry("Browser sources…", icon = "browser") { close(); LiveStream.openSettings(context, "sources") }
    }
}

/** The statistics while playing: off, compact, detailed, off. */
@Composable
fun StatsButton(level: Int, onStep: () -> Unit) {
    DockButton("stats", checked = level > 0, tip = when (level) {
        1 -> "Stream statistics: compact (next: detailed)"
        2 -> "Stream statistics: detailed (next: off)"
        else -> "Stream statistics (next: compact)"
    }, onClick = onStep)
}

/**
 * A game computer's bit rate while playing, as the desktop's room panel has it: Auto (it adapts to the
 * network) or Fixed, 1 to 100 Mbit/s, taken at once and kept in Settings › Game computers for the next time.
 */
@Composable
fun GcBitrateMenu(session: net.gamernova.controltogether.ConsoleSession) {
    val context = androidx.compose.ui.platform.LocalContext.current
    val own = remember { net.gamernova.controltogether.OwnSettings(context) }
    var kbps by remember { mutableStateOf(own.gcBitrate) }
    var held by remember { mutableStateOf<Int?>(null) }
    // Sent once the handle rests a moment
    LaunchedEffect(held) {
        val v = held ?: return@LaunchedEffect
        kotlinx.coroutines.delay(500)
        kbps = v
        own.gcBitrate = v
        session.setBitrate(v)
        held = null
    }
    DockMenu("wifi", if (kbps > 0) "${kbps / 1000} Mbit/s" else "Bit rate: Auto", tip = "The game computer's bit rate") { _ ->
        Column(Modifier.padding(horizontal = 12.dp, vertical = 8.dp).widthIn(min = 260.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            SmSegmented(listOf("Auto", "Fixed"), if (kbps > 0) 1 else 0, height = 36.dp, fill = false) {
                val k = if (it == 0) 0 else maxOf(1, ((session.stats.value?.kbps ?: 15000.0) / 1000).roundToInt()) * 1000
                kbps = k
                own.gcBitrate = k
                session.setBitrate(k)
            }
            if (kbps > 0) Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                val shown = held ?: kbps
                DockSlider(shown / 1000f, 1f..100f, { held = it.roundToInt() * 1000 }, width = 160.dp)
                DockValue("${shown / 1000} Mbit/s", width = 84.dp)
            }
            Text(if (kbps > 0) "At most this, whatever the network does. Changes at once." else "As the network allows. Changes at once.",
                color = Ct.textDim, fontSize = 12.sp)
        }
    }
}
