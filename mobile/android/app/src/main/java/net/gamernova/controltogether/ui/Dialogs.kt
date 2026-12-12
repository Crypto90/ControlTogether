// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Context
import android.hardware.input.InputManager
import android.view.InputDevice
import androidx.activity.compose.BackHandler
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusGroup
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
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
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
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.compose.ui.window.DialogWindowProvider
import net.gamernova.controltogether.R

/*
 * Every question, note and help over a page in one look, the desktop's (gui/src/qml/controls/ModalDialog.qml):
 * a badge for its kind, a small line saying where it comes from (the kicker), the title, a body that
 * scrolls when the screen is small, the answers named by what they do with the controller's buttons
 * in front of them, and the × in the corner. Three widths (420, 500, 600, never wider than the screen
 * less 16 a side); the primary answer red where it cannot be undone.
 *
 * - CtDialog: a window of its own over everything (from anywhere in a page, a card in a list too).
 * - CtDialogLayer: the same card as a layer in the page it is put in (the session's own questions
 *   over the game, which keep the controller's buttons going through the activity).
 *
 * Keys: OK or the controller's A gives the answer the focus is on (the primary first, as the desktop's
 * Return), Back or B cancels, Y gives the quiet third answer; the remote cannot leave it.
 */

/** What a box is about: its badge's colour and icon, the light behind it, the kicker's colour. */
enum class DialogKind { Question, Info, Warning, Danger, Done, Neutral, App }

/** The desktop's three widths: small 420 (a few words), medium 500, wide 600 (a long text, steps). */
enum class DialogSize(val width: Dp) { Small(420.dp), Medium(500.dp), Wide(600.dp) }

/** As the desktop's ConfirmDialog: wide for a long text, small without one. */
fun dialogSizeFor(text: String): DialogSize = when {
    text.length > 260 -> DialogSize.Wide
    text.isNotEmpty() -> DialogSize.Medium
    else -> DialogSize.Small
}

private val SCRIM = Color(5 / 255f, 5 / 255f, 20 / 255f, 0.66f)
private val CARD_TOP = Color(0xFF231D45)
private val CARD_MID = Color(0xFF1B1735)
private val CARD_BOTTOM = Color(0xFF17132F)

private fun glowOf(kind: DialogKind): Color = when (kind) {
    DialogKind.Danger -> Color(240 / 255f, 70 / 255f, 110 / 255f, 0.26f)
    DialogKind.Info -> Color(124 / 255f, 134 / 255f, 1f, 0.24f)
    DialogKind.Warning -> Color(245 / 255f, 185 / 255f, 66 / 255f, 0.20f)
    DialogKind.Done -> Color(52 / 255f, 211 / 255f, 153 / 255f, 0.20f)
    else -> Color(140 / 255f, 82 / 255f, 1f, 0.28f)
}

private fun kickerOf(kind: DialogKind): Color = when (kind) {
    DialogKind.Danger -> Color(0xFFFF8FA8)
    DialogKind.Warning -> Ct.wait
    DialogKind.Done -> Ct.good
    else -> Ct.headingSoft
}

/**
 * The badge of a box's kind, as the desktop's: the brand's gradient for a question, a tint with a fine
 * edge for the others, the app's icon for "app". [icon]: one of the desktop's icons instead of the kind's.
 */
@Composable
fun DialogBadge(kind: DialogKind, icon: String? = null, size: Dp = 46.dp) {
    if (kind == DialogKind.App) {
        Image(painterResource(R.drawable.logo), contentDescription = null, modifier = Modifier.size(size))
        return
    }
    val shape = RoundedCornerShape(size * (15f / 46f))
    val (fill, edge) = when (kind) {
        DialogKind.Info -> Color(124 / 255f, 134 / 255f, 1f, 0.16f) to Color(124 / 255f, 134 / 255f, 1f, 0.35f)
        DialogKind.Danger -> Color(240 / 255f, 70 / 255f, 110 / 255f, 0.15f) to Color(240 / 255f, 70 / 255f, 110 / 255f, 0.4f)
        DialogKind.Warning -> Color(245 / 255f, 185 / 255f, 66 / 255f, 0.14f) to Color(245 / 255f, 185 / 255f, 66 / 255f, 0.38f)
        DialogKind.Done -> Color(52 / 255f, 211 / 255f, 153 / 255f, 0.14f) to Color(52 / 255f, 211 / 255f, 153 / 255f, 0.38f)
        DialogKind.Neutral -> Color.White.copy(alpha = 0.07f) to Color.White.copy(alpha = 0.12f)
        else -> Color.Transparent to Color.Transparent
    }
    val name = icon ?: when (kind) {
        DialogKind.Info -> "info"
        DialogKind.Warning -> "alert"
        DialogKind.Danger -> "trash"
        DialogKind.Done -> "check"
        else -> "help"
    }
    val ink = when (kind) {
        DialogKind.Info -> Ct.headingSoft
        DialogKind.Danger -> Color(0xFFFF7A98)
        DialogKind.Warning -> Ct.wait
        DialogKind.Done -> Ct.good
        DialogKind.Neutral -> Color(0xFFE6E2FF)
        else -> Color.White
    }
    Box(
        Modifier.size(size).clip(shape)
            .then(if (kind == DialogKind.Question) Modifier.background(Brush.horizontalGradient(listOf(Ct.brandFrom, Ct.brandTo)))
                else Modifier.background(fill).border(1.dp, edge, shape)),
        contentAlignment = Alignment.Center,
    ) {
        CtIcon(name, Modifier.size(size * (22f / 46f)), color = ink)
    }
}

// ---- the controller's buttons

/** The controller's buttons as the desktop draws them (gui/res/buttons-ps.svg, buttons-deck.svg): PlayStation's shapes, or letters. */
enum class PadGlyphs { PlayStation, Letters }

/**
 * Which buttons to show in front of answers: a PlayStation controller's shapes when one is connected,
 * another controller's letters (A, B, X, Y: the AYN Thor's, an Xbox one's), none without a controller,
 * as the desktop's (Main.qml's controllerButton). Follows controllers as they come and go.
 */
@Composable
fun padGlyphs(): PadGlyphs? {
    val context = LocalContext.current
    var glyphs by remember { mutableStateOf(connectedGlyphs()) }
    DisposableEffect(context) {
        val input = context.getSystemService(Context.INPUT_SERVICE) as? InputManager
        val listener = object : InputManager.InputDeviceListener {
            override fun onInputDeviceAdded(id: Int) { glyphs = connectedGlyphs() }
            override fun onInputDeviceRemoved(id: Int) { glyphs = connectedGlyphs() }
            override fun onInputDeviceChanged(id: Int) { glyphs = connectedGlyphs() }
        }
        input?.registerInputDeviceListener(listener, null)
        onDispose { input?.unregisterInputDeviceListener(listener) }
    }
    return glyphs
}

private fun connectedGlyphs(): PadGlyphs? {
    var any = false
    for (id in InputDevice.getDeviceIds()) {
        val d = InputDevice.getDevice(id) ?: continue
        if (d.isVirtual) continue
        val s = d.sources
        val pad = (s and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
            (s and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
        if (!pad) continue
        if (d.vendorId == 0x054C) return PadGlyphs.PlayStation
        any = true
    }
    return if (any) PadGlyphs.Letters else null
}

/** A controller button: "cross" (A), "moon" (circle, B), "box" (square, X), "pyramid" (triangle, Y), as the desktop's pictures. */
@Composable
fun PadGlyph(name: String, glyphs: PadGlyphs, size: Dp = 26.dp, modifier: Modifier = Modifier) {
    if (glyphs == PadGlyphs.Letters) {
        val letter = when (name) { "cross" -> "A"; "moon" -> "B"; "box" -> "X"; else -> "Y" }
        Box(modifier.size(size).clip(CircleShape).background(Color.White), contentAlignment = Alignment.Center) {
            Text(letter, color = Color.Black, fontFamily = Jakarta, fontWeight = FontWeight.ExtraBold,
                fontSize = (size.value * 0.56f).sp, lineHeight = (size.value * 0.6f).sp,
                modifier = Modifier.offset(y = (-0.5).dp))
        }
        return
    }
    Canvas(modifier.size(size).semantics { contentDescription = name }) { drawPsGlyph(name) }
}

/** PlayStation's shapes in the desktop's own box of 135.47 (gui/res/buttons-ps.svg). */
private fun DrawScope.drawPsGlyph(name: String) {
    val k = size.minDimension / 135.4667f
    drawCircle(Color.White)
    val line = Stroke(width = 12.7f * k, cap = StrokeCap.Butt, join = StrokeJoin.Miter)
    fun p(x: Float, y: Float) = Offset(x * k, y * k)
    when (name) {
        "cross" -> {
            drawLine(Color.Black, p(28.82f, 28.82f), p(106.65f, 106.65f), strokeWidth = 12.7f * k)
            drawLine(Color.Black, p(28.82f, 106.65f), p(106.65f, 28.82f), strokeWidth = 12.7f * k)
        }
        "moon" -> drawCircle(Color.Black, radius = 46.58f * k, center = p(67.733f, 67.733f), style = line)
        "box" -> drawRect(Color.Black, p(31.34f, 31.34f), Size(72.79f * k, 72.79f * k), style = Stroke(width = 11.88f * k))
        else -> drawPath(Path().apply {
            moveTo(107.10f * k, 90.46f * k); lineTo(28.37f * k, 90.46f * k); lineTo(67.733f * k, 22.28f * k); close()
        }, Color.Black, style = line)
    }
}

// ---- the answers

/** "primary" (the gradient), "danger" (red: what cannot be undone), "secondary" or "text" (a quiet one). */
enum class AnswerKind { Primary, Danger, Secondary, Text }

/** An answer of a box, as the desktop's ModalButton: the controller's button that gives it, then what it does. */
@Composable
fun DialogAnswer(
    text: String,
    kind: AnswerKind,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    glyph: String? = null,
    glyphs: PadGlyphs? = null,
    enabled: Boolean = true,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val pill = RoundedCornerShape(999.dp)
    val filled = kind == AnswerKind.Primary || kind == AnswerKind.Danger
    val showGlyph = glyph != null && glyphs != null
    Box(
        modifier
            .remoteReturn()
            // The emulator check follows the remote by the buttons' words
            .then(if (RemoteTest.noKeyboard) Modifier.onFocusChanged { if (it.isFocused) note("on $text") } else Modifier)
            // The focus ring, a little outside the button
            .drawBehind {
                if (focused) {
                    val m = 5.dp.toPx()
                    drawRoundRect(Ct.focus, Offset(-m, -m), Size(size.width + 2 * m, size.height + 2 * m),
                        androidx.compose.ui.geometry.CornerRadius((size.height + 2 * m) / 2), style = Stroke(2.dp.toPx()))
                }
            }
            .graphicsLayer { alpha = if (enabled) 1f else 0.55f }
            .height(if (kind == AnswerKind.Text) 40.dp else 44.dp)
            .clip(pill)
            .then(when (kind) {
                AnswerKind.Primary -> Modifier.background(Brush.horizontalGradient(listOf(Ct.buttonFrom, Ct.buttonTo)))
                AnswerKind.Danger -> Modifier.background(Brush.horizontalGradient(listOf(Ct.bad, Color(0xFFC92D5B))))
                AnswerKind.Secondary -> Modifier.background(Color.White.copy(alpha = 0.06f)).border(1.dp, Color.White.copy(alpha = 0.13f), pill)
                AnswerKind.Text -> Modifier
            })
            .drawWithContent {
                drawContent()
                // A thin light along the top edge of a filled button, and the press
                if (filled) drawLine(Color.White.copy(alpha = 0.18f), Offset(size.height / 2, 0.5f), Offset(size.width - size.height / 2, 0.5f), 1.dp.toPx())
                if (pressed) drawRect(Color.White.copy(alpha = 0.14f))
            }
            .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(horizontal = if (kind == AnswerKind.Text) 8.dp else if (showGlyph) 14.dp else 18.dp),
        contentAlignment = Alignment.Center,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (showGlyph) {
                PadGlyph(glyph!!, glyphs!!, if (kind == AnswerKind.Text) 22.dp else 26.dp)
                Spacer(Modifier.width(9.dp))
            }
            Text(text, color = if (kind == AnswerKind.Text) Ct.textSoft else Ct.text, fontFamily = Jakarta,
                fontWeight = FontWeight.ExtraBold, fontSize = if (kind == AnswerKind.Text) 14.sp else 15.sp, maxLines = 1, softWrap = false)
        }
    }
}

/** The × in a box's corner (out of the remote's way: Back does the same). */
@Composable
private fun CloseX(onClick: () -> Unit, modifier: Modifier = Modifier) {
    val interaction = remember { MutableInteractionSource() }
    val pressed by interaction.collectIsPressedAsState()
    Box(
        modifier.size(32.dp).clip(CircleShape)
            .background(Color.White.copy(alpha = if (pressed) 0.16f else 0.06f))
            .focusProperties { canFocus = false }
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClickLabel = "Close", onClick = onClick)
            .semantics { contentDescription = "Close" },
        contentAlignment = Alignment.Center,
    ) { CtIcon("close", Modifier.size(14.dp), color = Ct.textSoft) }
}

// ---- the card

/** What a box shows and what its answers do: one value for the window and the layer. */
class DialogSpec(
    val title: String,
    val text: String = "",
    val kind: DialogKind = DialogKind.Question,
    val kicker: String = "",
    val icon: String? = null,
    val size: DialogSize = dialogSizeFor(text),
    val primary: String? = null,
    val onPrimary: () -> Unit = {},
    val secondary: String? = null,
    val onSecondary: () -> Unit = {},
    /** A quiet answer on the left (Y): "Remind me later". */
    val tertiary: String? = null,
    val onTertiary: () -> Unit = {},
    /** The primary answer cannot be undone: red. */
    val danger: Boolean = kind == DialogKind.Danger,
    /** Closed with the ×, Back or B where that answers nothing (it is the secondary answer where there is one, unless [cancelIsSecondary] is false). */
    val onDismiss: () -> Unit = {},
    /** Back, B and the × give the secondary answer (Cancel); false: they only close (the secondary does more than cancel). */
    val cancelIsSecondary: Boolean = secondary != null,
    val closeButton: Boolean = true,
    val primaryEnabled: Boolean = true,
    /** B shown on the secondary answer; false where B does not give it. */
    val secondaryGlyph: Boolean = cancelIsSecondary,
    /** The body beside the badge under the title; false: across the card (steps, a field, a list). */
    val bodyBesideBadge: Boolean = true,
    /** The kicker's colour and the light behind the badge instead of the kind's (the card after a good session's pink). */
    val kickerColor: Color? = null,
    val glow: Color? = null,
    /** How many lines the kicker may take (the card after a good session's names wrap, as on iOS). */
    val kickerLines: Int = 1,
) {
    fun cancel() = if (cancelIsSecondary && secondary != null) onSecondary() else onDismiss()
}

/** The card of a box: head (badge, kicker, title, ×), the body (the text, then [content]), the answers. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun DialogCard(
    spec: DialogSpec,
    maxHeight: Dp,
    maxWidth: Dp,
    /** The remote and the controller start on the primary answer, as the desktop's ring; false: the body takes them (a field). */
    focusPrimary: Boolean = true,
    content: (@Composable ColumnScope.() -> Unit)? = null,
) {
    val glyphs = padGlyphs()
    val width = maxOf(260.dp, minOf(spec.size.width, maxWidth - 32.dp))
    val shape = RoundedCornerShape(22.dp)
    val glow = spec.glow ?: glowOf(spec.kind)
    val primaryFocus = remember { FocusRequester() }
    val firstFocus = remember { FocusRequester() }
    val s by rememberUpdatedState(spec)
    Column(
        Modifier.width(width).heightIn(max = maxHeight - 48.dp).clip(shape)
            .background(Brush.verticalGradient(0f to CARD_TOP, 0.42f to CARD_MID, 1f to CARD_BOTTOM))
            // The kind's light from behind the badge
            .drawBehind {
                val c = Offset(46.dp.toPx(), 26.dp.toPx())
                drawCircle(Brush.radialGradient(listOf(glow, Color.Transparent), center = c, radius = 176.dp.toPx()), radius = 176.dp.toPx(), center = c)
            }
            .border(1.dp, Color.White.copy(alpha = 0.11f), shape)
            .keepTaps()
            .onPreviewKeyEvent { e ->
                // The controller's Y: the quiet answer; B: cancel (also where Android would not turn it into Back)
                when (e.key) {
                    Key.ButtonY -> { if (e.type == KeyEventType.KeyUp && s.tertiary != null) s.onTertiary(); s.tertiary != null }
                    Key.ButtonB -> { if (e.type == KeyEventType.KeyUp) s.cancel(); true }
                    else -> false
                }
            }
            .focusGroup()
            .padding(top = 24.dp, bottom = 20.dp),
    ) {
        // The remote comes in on the primary answer, as the desktop's ring starts there (the layer takes it to the
        // first answer on the left a frame later, and finds it in already)
        val moves = remoteMoves()
        LaunchedEffect(moves) {
            if (!moves || !focusPrimary) return@LaunchedEffect
            withFrameNanos { }
            val ok = s.primary != null && s.primaryEnabled && runCatching { primaryFocus.requestFocus() }.isSuccess
            if (!ok) runCatching { firstFocus.requestFocus() }
        }
        // ---- head: badge, small line and title, the ×
        Row(Modifier.fillMaxWidth().padding(horizontal = 24.dp)) {
            DialogBadge(spec.kind, spec.icon)
            Spacer(Modifier.width(14.dp))
            Column(Modifier.weight(1f).padding(top = 1.dp), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                if (spec.kicker.isNotEmpty())
                    Text(spec.kicker.uppercase(), color = spec.kickerColor ?: kickerOf(spec.kind), fontFamily = Jakarta, fontWeight = FontWeight.ExtraBold,
                        fontSize = 11.sp, letterSpacing = 1.4.sp, maxLines = spec.kickerLines, overflow = TextOverflow.Ellipsis)
                Text(spec.title, color = Ct.text, fontFamily = Jakarta, fontWeight = FontWeight.ExtraBold, fontSize = 19.sp, lineHeight = 21.sp)
            }
            if (spec.closeButton) {
                Spacer(Modifier.width(8.dp))
                CloseX({ s.cancel() }, Modifier.offset(x = 6.dp, y = (-4).dp))
            }
        }
        // ---- body: the text, then the pieces; scrolls when the screen is small
        val paragraphs = spec.text.split(Regex("\\n\\s*\\n")).filter { it.isNotBlank() }
        if (paragraphs.isNotEmpty() || content != null) {
            val scroll = rememberScrollState()
            // A text longer than the box has room for (a small screen, a TV) has nothing in it the remote could stop
            // on: then the text is a stop of its own, Up and Down read on through it, and the box shows the focus
            // (the scroll would cut a ring round the text itself)
            val reading = remember { MutableInteractionSource() }
            val readingFocused by reading.collectIsFocusedAsState()
            Column(
                Modifier.weight(1f, fill = false).padding(top = 14.dp)
                    .padding(start = 24.dp + if (spec.bodyBesideBadge) 60.dp else 0.dp, end = 24.dp)
                    .focusRing(readingFocused, 10.dp, outset = 8.dp)
                    .drawWithContent {
                        drawContent()
                        // A fade at its foot while there is more
                        if (scroll.value < scroll.maxValue - 2)
                            drawRect(Brush.verticalGradient(listOf(CARD_BOTTOM.copy(alpha = 0f), CARD_BOTTOM), startY = size.height - 28.dp.toPx(), endY = size.height),
                                topLeft = Offset(0f, size.height - 28.dp.toPx()), size = Size(size.width, 28.dp.toPx()))
                    }
                    .verticalScroll(scroll),
                verticalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                if (paragraphs.isNotEmpty()) Column(
                    Modifier.fillMaxWidth().remoteRead(reading, enabled = scroll.maxValue in 1 until Int.MAX_VALUE),
                    verticalArrangement = Arrangement.spacedBy(10.dp),
                ) {
                    paragraphs.forEach {
                        Text(it.trim(), color = Ct.textSoft, fontFamily = Jakarta, fontSize = 15.sp, lineHeight = 19.5.sp)
                    }
                }
                content?.invoke(this)
            }
        }
        // ---- foot: a quiet answer on the left, the others on the right
        if (spec.primary != null || spec.secondary != null || spec.tertiary != null) {
            Row(Modifier.fillMaxWidth().padding(top = 22.dp).padding(horizontal = 24.dp), verticalAlignment = Alignment.CenterVertically) {
                if (spec.tertiary != null)
                    DialogAnswer(spec.tertiary, AnswerKind.Text, { s.onTertiary() }, Modifier.focusRequester(firstFocus),
                        glyph = "pyramid", glyphs = glyphs)
                Spacer(Modifier.weight(1f).widthIn(min = 8.dp))
                FlowRow(horizontalArrangement = Arrangement.spacedBy(10.dp, Alignment.End), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    if (spec.secondary != null)
                        DialogAnswer(spec.secondary, AnswerKind.Secondary, { s.onSecondary() },
                            if (spec.tertiary == null) Modifier.focusRequester(firstFocus) else Modifier,
                            glyph = if (spec.secondaryGlyph) "moon" else null, glyphs = glyphs)
                    if (spec.primary != null)
                        DialogAnswer(spec.primary, if (spec.danger) AnswerKind.Danger else AnswerKind.Primary, { s.onPrimary() },
                            Modifier.focusRequester(primaryFocus).then(if (spec.tertiary == null && spec.secondary == null) Modifier.focusRequester(firstFocus) else Modifier),
                            glyph = "cross", glyphs = glyphs, enabled = spec.primaryEnabled)
                }
            }
        }
    }
}

/** The card's way in: a little scale and a fade, as the desktop's. */
@Composable
private fun Modifier.dialogEnter(): Modifier {
    val t = remember { Animatable(0f) }
    LaunchedEffect(Unit) { t.animateTo(1f, tween(180)) }
    return this.graphicsLayer {
        alpha = t.value
        val k = 0.96f + 0.04f * t.value
        scaleX = k
        scaleY = k
    }
}

/**
 * A box over everything, in a window of its own: from anywhere in a page. Only its answers, the ×,
 * Back and B close it (a tap beside it might skip something, as on the desktop).
 */
@Composable
fun CtDialog(spec: DialogSpec, focusPrimary: Boolean = true, content: (@Composable ColumnScope.() -> Unit)? = null) {
    val s by rememberUpdatedState(spec)
    Dialog(
        onDismissRequest = { s.cancel() },
        properties = DialogProperties(usePlatformDefaultWidth = false, dismissOnClickOutside = false, decorFitsSystemWindows = false),
    ) {
        // Our own scrim, the desktop's, instead of Android's dim
        val window = (LocalView.current.parent as? DialogWindowProvider)?.window
        SideEffect { window?.setDimAmount(0f) }
        DialogFrame(spec, focusPrimary, content)
    }
}

/**
 * The same box as a layer of the page it is put in (fill the screen with it): the session's own
 * questions over the game. Back and B cancel it.
 */
@Composable
fun CtDialogLayer(spec: DialogSpec, focusPrimary: Boolean = true, content: (@Composable ColumnScope.() -> Unit)? = null) {
    val s by rememberUpdatedState(spec)
    BackHandler { s.cancel() }
    DialogFrame(spec, focusPrimary, content)
}

@Composable
private fun DialogFrame(spec: DialogSpec, focusPrimary: Boolean, content: (@Composable ColumnScope.() -> Unit)?) {
    BoxWithConstraints(
        // The dimmed screen takes the touches (nothing under it reacts), without closing the box
        Modifier.fillMaxSize().background(SCRIM).keepTaps().statusBarsPadding().navigationBarsPadding()
            .remoteLayer(spec.kicker.ifEmpty { spec.title }),
        contentAlignment = Alignment.Center,
    ) {
        val h = maxHeight
        val w = maxWidth
        Box(Modifier.dialogEnter()) { DialogCard(spec, h, w, focusPrimary, content) }
    }
}

// ---- the boxes the app asks with

/**
 * A question before something that ends or changes something, as the desktop's ConfirmDialog: its
 * answers say what they do ("Delete", "Cancel"), red where it cannot be undone.
 */
@Composable
fun CtQuestion(
    title: String,
    text: String,
    yes: String,
    onYes: () -> Unit,
    onNo: () -> Unit,
    danger: Boolean = false,
    no: String = "Cancel",
    kind: DialogKind = if (danger) DialogKind.Danger else DialogKind.Question,
    kicker: String = "",
    icon: String? = null,
) {
    CtDialog(DialogSpec(title, text, kind = kind, kicker = kicker, icon = icon, primary = yes, onPrimary = onYes,
        secondary = no, onSecondary = onNo, danger = danger || kind == DialogKind.Danger, onDismiss = onNo))
}

/** A notice that stays until OK, as the desktop's info box. */
@Composable
fun CtNotice(title: String, text: String, onClose: () -> Unit, kicker: String = "", kind: DialogKind = DialogKind.Info, icon: String? = null) {
    CtDialog(DialogSpec(title, text, kind = kind, kicker = kicker, icon = icon, primary = "OK", onPrimary = onClose, onDismiss = onClose))
}

/**
 * The console asks for the passcode of the user on it (its 4-digit login PIN) while connecting, as the
 * desktop's SessionPinDialog: the digits go straight in, Log in, and Cancel or Back stop connecting.
 * [incorrect]: the last one was not it. [inline]: a layer of the session's screen rather than a window.
 */
@Composable
fun PasscodeDialog(consoleName: String, incorrect: Boolean, onLogIn: (String) -> Unit, onCancel: () -> Unit, inline: Boolean = false) {
    var pin by remember { mutableStateOf("") }
    val streamer = net.gamernova.controltogether.Streamer.on
    val field = remember { FocusRequester() }
    val spec = DialogSpec(
        title = if (incorrect) "That was not the passcode" else "Type your passcode",
        text = if (incorrect) "The console did not take it. Your user on the console has a 4-digit passcode: type it again."
            else "Your user on the console has a 4-digit passcode, and the console asks for it now.",
        kind = if (incorrect) DialogKind.Warning else DialogKind.Neutral, icon = "lock", size = DialogSize.Small,
        kicker = consoleName.ifBlank { "Your console" },
        primary = "Log in", onPrimary = { if (pin.length == 4) { onLogIn(pin); pin = "" } }, primaryEnabled = pin.length == 4,
        secondary = "Cancel", onSecondary = onCancel,
    )
    val body: @Composable ColumnScope.() -> Unit = {
        CtTextField(
            value = pin, onValueChange = { pin = it.filter(Char::isDigit).take(4) }, singleLine = true,
            placeholder = { Text("4 digits", color = Ct.textDim, fontFamily = Jakarta, fontWeight = FontWeight.SemiBold, fontSize = 15.sp) },
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.NumberPassword),
            keyboardActions = KeyboardActions(onDone = { if (pin.length == 4) { onLogIn(pin); pin = "" } }),
            visualTransformation = if (streamer) PasswordVisualTransformation() else VisualTransformation.None,
            colors = OutlinedTextFieldDefaults.colors(
                focusedBorderColor = Ct.brandFrom, unfocusedBorderColor = Color.White.copy(alpha = 0.12f),
                focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
                cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
            ),
            textStyle = TextStyle(fontFamily = Jakarta, fontSize = 24.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 12.sp, color = Ct.text),
            shape = RoundedCornerShape(14.dp),
            modifier = Modifier.fillMaxWidth().focusRequester(field),
        )
        Text("To skip this next time, save it with PIN on the console’s card under Your consoles.",
            color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 16.sp)
    }
    if (inline) CtDialogLayer(spec, focusPrimary = false, content = body) else CtDialog(spec, focusPrimary = false, content = body)
    // The digits go in at once with a finger; the remote first lands on the field and OK opens the keyboard
    LaunchedEffect(Unit) { withFrameNanos { }; runCatching { field.requestFocus() } }
}

// ---- a page over the start page

/**
 * A page over the start page, as the desktop's DialogView (Register, Pair, Console PIN, What it shares,
 * PSN): the dark ground with the settings' purple glow, a title bar with Back, the title, its line (from
 * 640 wide) and at the right the one thing the page is for ([button], the brand's pill; the controller's
 * Options presses it, as on the desktop). The content scrolls under it, as wide as [width] at most and
 * centred (a TV, a tablet), the screen's width on a phone. Back and B go back.
 */
@Composable
fun CtPage(
    title: String,
    onBack: () -> Unit,
    layer: String = title,
    header: String = "",
    button: String? = null,
    buttonEnabled: Boolean = true,
    onButton: () -> Unit = {},
    width: Dp = 640.dp,
    /** The page scrolls itself (a list, a web page): its content gets the room under the bar as it is. */
    scrolls: Boolean = true,
    content: @Composable ColumnScope.() -> Unit,
) {
    val back by rememberUpdatedState(onBack)
    val press by rememberUpdatedState(onButton)
    val enabled by rememberUpdatedState(buttonEnabled && button != null)
    BackHandler { back() }
    val screen = LocalCtScreen.current
    val glyphs = padGlyphs()
    Column(
        Modifier.fillMaxSize().background(Ct.ground)
            // A soft purple glow from the top left corner, as on the settings window
            .drawBehind {
                val r = 900.dp.toPx()
                scale(1f, 380f / 900f, pivot = Offset.Zero) {
                    drawCircle(Brush.radialGradient(0f to Color(140 / 255f, 82 / 255f, 1f, 0.14f), 0.7f to Color.Transparent,
                        center = Offset(0f, -90.dp.toPx()), radius = r), radius = r, center = Offset(0f, -90.dp.toPx()))
                }
            }
            // The page takes the touches: nothing of the start page under it reacts
            .keepTaps()
            .systemBarsPadding()
            .remoteLayer(layer)
            .onPreviewKeyEvent { e ->
                // The controller's Options presses the page's button, as on the desktop
                if (e.key != Key.ButtonStart && e.key != Key.Menu) return@onPreviewKeyEvent false
                if (e.type == KeyEventType.KeyUp && enabled) press()
                true
            },
    ) {
        // ---- the title bar
        val gutter = if (screen.narrow) 16.dp else if (screen.tv) 48.dp else 32.dp
        Row(
            Modifier.fillMaxWidth().height(64.dp).drawBehind {
                drawLine(Color.White.copy(alpha = 0.06f), Offset(0f, size.height - 0.5f), Offset(size.width, size.height - 0.5f), 1.dp.toPx())
            }.padding(horizontal = gutter),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            CtIconButton("back", "Back", onBack, size = 40.dp)
            Text(title, color = Ct.text, fontFamily = Jakarta, fontSize = if (screen.narrow) 19.sp else 22.sp, fontWeight = FontWeight.ExtraBold,
                maxLines = 1, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f, fill = header.isEmpty() || screen.width < 640.dp).widthIn(max = maxOf(120.dp, screen.width * 0.45f)))
            if (header.isNotEmpty() && screen.width >= 640.dp)
                Text(header, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 13.sp, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f))
            if (button != null) {
                if (glyphs != null && buttonEnabled) OptionsGlyph(Modifier.size(26.dp))
                CtButton(button, onClick = onButton, enabled = buttonEnabled, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
            }
        }
        // ---- the page
        val inner: @Composable ColumnScope.() -> Unit = {
            Column(
                Modifier.widthIn(max = width).fillMaxWidth().padding(horizontal = if (screen.narrow) 16.dp else 24.dp),
                verticalArrangement = Arrangement.spacedBy(16.dp),
                content = content,
            )
        }
        if (scrolls) Column(
            Modifier.fillMaxWidth().weight(1f).verticalScroll(rememberScrollState()).imePadding().padding(top = if (screen.short) 16.dp else 28.dp, bottom = 28.dp),
            horizontalAlignment = Alignment.CenterHorizontally, content = inner,
        ) else Column(
            Modifier.fillMaxWidth().weight(1f).imePadding().padding(top = if (screen.short) 12.dp else 20.dp, bottom = 16.dp),
            horizontalAlignment = Alignment.CenterHorizontally, content = inner,
        )
    }
}

/**
 * A card of a page, as the desktop's FormCard: a heading, a sentence that says what the form is for, the
 * fields, and maybe a note under them (where to find the value asked for).
 */
@Composable
fun FormCard(title: String = "", text: String = "", footnote: String = "", modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    val shape = RoundedCornerShape(20.dp)
    Column(
        modifier.fillMaxWidth().clip(shape).background(Ct.card).border(1.dp, Ct.line, shape).padding(horizontal = 24.dp, vertical = 22.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        if (title.isNotEmpty()) Text(title, color = Ct.text, fontFamily = Jakarta, fontSize = 20.sp, fontWeight = FontWeight.ExtraBold)
        if (text.isNotEmpty())
            Text(text, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 19.sp, modifier = Modifier.padding(bottom = 4.dp))
        content()
        if (footnote.isNotEmpty())
            Text(footnote, color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 17.sp, modifier = Modifier.padding(top = 4.dp))
    }
}

/** A field's label in a FormCard, as the desktop's. */
@Composable
fun FormLabel(text: String) {
    Text(text, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.Bold)
}

/** The controller's Options button (three lines), as the desktop's options.svg in the title bar. */
@Composable
fun OptionsGlyph(modifier: Modifier) {
    Canvas(modifier) {
        drawCircle(Color.White)
        val w = size.width
        listOf(0.36f, 0.5f, 0.64f).forEach { y ->
            drawLine(Color(0xFF1B1340), Offset(w * 0.3f, size.height * y), Offset(w * 0.7f, size.height * y), w * 0.075f, StrokeCap.Round)
        }
    }
}

/** The app's colours for a page's text field (the desktop's: its brand edge when it has the focus). */
@Composable
fun pageFieldColors() = OutlinedTextFieldDefaults.colors(
    focusedBorderColor = Ct.brandFrom, unfocusedBorderColor = Color.White.copy(alpha = 0.12f),
    focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
    cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
    focusedLabelColor = Ct.headingSoft, unfocusedLabelColor = Ct.textDim,
)
