// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// FocusRequester.Cancel: the remote stays on the page and its pop-ups
@file:OptIn(androidx.compose.ui.ExperimentalComposeUiApi::class)
package net.gamernova.controltogether.ui

import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.InputDevice
import androidx.activity.compose.BackHandler
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.InputMode
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalInputModeManager
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.Pads

/** The PlayStation buttons in the desktop's order, named as its Teach dialog names them. */
private val TEACH_BUTTONS = listOf(
    Native.CROSS to "Cross", Native.CIRCLE to "Circle", Native.SQUARE to "Square", Native.TRIANGLE to "Triangle",
    Native.LEFT to "D-pad left", Native.RIGHT to "D-pad right", Native.UP to "D-pad up", Native.DOWN to "D-pad down",
    Native.L1 to "L1", Native.R1 to "R1", Native.L3 to "L3", Native.R3 to "R3",
    Native.OPTIONS to "Options", Native.SHARE to "Create / Share", Native.TOUCHPAD to "Touchpad", Native.PS to "PS button",
    Pads.TARGET_L2 to "L2", Pads.TARGET_R2 to "R2",
    Pads.TARGET_LEFT_X to "Left stick X", Pads.TARGET_LEFT_Y to "Left stick Y",
    Pads.TARGET_RIGHT_X to "Right stick X", Pads.TARGET_RIGHT_Y to "Right stick Y",
    Pads.TARGET_MIC to "Mic button",
)

/** The desktop's colour for "Waiting for a button…". */
private val Waiting = Color(0xFFFBD98C)

/**
 * Teaching a controller its buttons, as the desktop app's (settings/ControllersPage.qml's pop-up,
 * then ControllerMappingDialog.qml): first the controller is picked by pressing one of its buttons;
 * then a page of its own lists every PlayStation button with the one or two of the controller's
 * buttons that do it. Tap one (or press A on it), then press the controller's button; "Save the
 * buttons" at the top right keeps it for this model of controller, Back leaves it as it was.
 * "Also the sticks and L2 / R2" (off each time it opens) lets the sticks and the analogue triggers
 * be taught too.
 *
 * `reset`: the desktop's Reset… instead: the controller whose button is pressed gets back the
 * buttons it came with, and the pop-up says whether it had been taught.
 *
 * While a pop-up waits for a button every button of the controllers comes here as it is
 * (Pads.onRaw, Pads.teachWaiting), before any mapping; nothing of it goes anywhere else. On the
 * page itself the controller's d-pad and A move around and press, as a TV remote does.
 */
@Composable
fun TeachScreen(pads: Pads, onClose: () -> Unit, reset: Boolean = false) {
    if (reset) ResetTeach(pads, onClose) else TeachPage(pads, onClose)
}

/** Whether the keys move around (a TV's remote, a keyboard, a controller's d-pad), not a finger. */
@Composable
private fun byKeys(): Boolean = LocalInputModeManager.current.inputMode == InputMode.Keyboard

@Composable
private fun TeachPage(pads: Pads, onClose: () -> Unit) {
    val t = remember { Teaching(pads) }
    DisposableEffect(pads) {
        t.start()
        onDispose { t.stop() }
    }
    BackHandler { if (t.asking != null) t.cancelAsk() else onClose() }
    val keys = byKeys()
    val popupFocus = remember { FocusRequester() }
    val slotFocus = remember { List(TEACH_BUTTONS.size * 2) { FocusRequester() } }
    val device = t.device
    val ask = t.asking
    val popup = device == null || ask != null
    // The remote's place: on the pop-up while it shows, then back on the button it was for
    LaunchedEffect(popup, device) {
        if (!keys) return@LaunchedEffect
        if (popup) runCatching { popupFocus.requestFocus() }
        else runCatching { slotFocus[t.lastSlot].requestFocus() }
    }

    // The page (once the controller is picked) and the pop-up over it; before, the pop-up over the settings
    Box(Modifier.fillMaxSize().remoteLayer("Teach")) { TeachLayers(t, popupFocus, slotFocus, onClose) }
}

@Composable
private fun TeachLayers(t: Teaching, popupFocus: FocusRequester, slotFocus: List<FocusRequester>, onClose: () -> Unit) {
    val device = t.device
    val ask = t.asking
    if (device != null) {
        val blocked = ask != null
        BoxWithConstraints(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Ct.ground, Ct.field)))) {
            val wide = maxWidth >= 640.dp
            val gutter = if (maxWidth < 600.dp) 16.dp else 32.dp
            Column(Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding()) {
                TitleBar(t.typeName, t.altered, blocked, wide, onBack = onClose, onSave = { t.save(); onClose() })
                Column(Modifier.fillMaxWidth().weight(1f).verticalScroll(rememberScrollState()), horizontalAlignment = Alignment.CenterHorizontally) {
                    Column(
                        Modifier.widthIn(max = 980.dp).fillMaxWidth().padding(horizontal = gutter, vertical = 24.dp),
                        verticalArrangement = Arrangement.spacedBy(18.dp),
                    ) {
                        TeachSection("Controller", null) {
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                Column(Modifier.weight(1f).padding(end = 12.dp)) {
                                    Text("Also the sticks and L2 / R2", style = MaterialTheme.typography.titleSmall, color = Ct.text)
                                    Text(
                                        "Teaches the sticks and the analogue triggers as well.",
                                        style = MaterialTheme.typography.bodySmall, color = Ct.textDim, modifier = Modifier.padding(top = 2.dp),
                                    )
                                }
                                Switch(
                                    checked = t.sticks,
                                    onCheckedChange = { t.sticks = it },
                                    modifier = Modifier.focusProperties {
                                        canFocus = !blocked
                                        // Nothing of the page beside it (the settings under the page are not for the remote)
                                        left = FocusRequester.Cancel
                                        right = FocusRequester.Cancel
                                    }.semantics { contentDescription = "Also the sticks and L2 / R2" },
                                    colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                                )
                            }
                        }
                        TeachSection(
                            "Buttons",
                            "Tap a button, then press the one on your controller that should do it. A second one is optional. Save at the top right.",
                        ) {
                            BoxWithConstraints(Modifier.fillMaxWidth().padding(top = 16.dp, bottom = 14.dp)) {
                                val columns = if (maxWidth >= 860.dp) 3 else if (maxWidth >= 520.dp) 2 else 1
                                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                                    TEACH_BUTTONS.indices.chunked(columns).forEach { row ->
                                        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                                            row.forEach { i ->
                                                // The arrows stop at the grid's edges, as the desktop's
                                                val n = TEACH_BUTTONS.size
                                                Tile(
                                                    name = TEACH_BUTTONS[i].second,
                                                    sources = t.table[TEACH_BUTTONS[i].first].orEmpty(),
                                                    label = { t.sourceName(it) },
                                                    blocked = blocked,
                                                    first = slotFocus[i * 2],
                                                    second = slotFocus[i * 2 + 1],
                                                    edges = Edges(
                                                        left = i % columns == 0,
                                                        right = i % columns == columns - 1 || i == n - 1,
                                                        bottom = i + columns >= n,
                                                    ),
                                                    onSlot = { which -> t.ask(i, which) },
                                                    modifier = Modifier.weight(1f),
                                                )
                                            }
                                            repeat(columns - row.size) { Spacer(Modifier.weight(1f)) }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (device == null) {
        TeachPopup(
            title = "Press a button on the controller",
            text = "Any button on the controller you want to teach. Then you show it which button is which.",
            button = "Cancel", onButton = onClose, focus = popupFocus,
        )
    } else if (ask != null) {
        val name = TEACH_BUTTONS[ask.index].second
        TeachPopup(
            kicker = "Controller buttons",
            title = if (ask.which == 0) "Press the button for $name" else "Press a second button for $name",
            text = "Press the button on your ${t.typeName} that should be $name, or cancel.",
            button = "Cancel", onButton = { t.cancelAsk() }, focus = popupFocus,
            onOutside = { t.cancelAsk() },
            // A phone has no Delete key: the slot's button goes with a button of its own
            extra = if (t.table[TEACH_BUTTONS[ask.index].first].orEmpty().size > ask.which) "Clear" to { t.clearAsk() } else null,
        )
    }
}

/** Back, the controller's type and what the page is, and "Save the buttons" (only for a change). */
@Composable
private fun TitleBar(type: String, altered: Boolean, blocked: Boolean, wide: Boolean, onBack: () -> Unit, onSave: () -> Unit) {
    val small = PaddingValues(horizontal = 14.dp, vertical = 8.dp)
    // The remote stops at the page's top and sides (the settings under the page are not for it)
    val back = Modifier.focusProperties {
        canFocus = !blocked
        up = FocusRequester.Cancel
        left = FocusRequester.Cancel
    }
    val save = Modifier.focusProperties {
        canFocus = !blocked
        up = FocusRequester.Cancel
        right = FocusRequester.Cancel
    }
    Column(Modifier.fillMaxWidth()) {
        Row(
            Modifier.fillMaxWidth().padding(horizontal = if (wide) 32.dp else 16.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            CtButton("Back", onClick = onBack, modifier = back, primary = false, padding = small)
            if (wide) Titles(type, 1, Modifier.weight(1f).padding(horizontal = 14.dp))
            else Spacer(Modifier.weight(1f))
            CtButton("Save the buttons", onClick = onSave, modifier = save, enabled = altered, padding = small)
        }
        // On a phone the name goes under the buttons: the whole of it
        if (!wide) Titles(type, 2, Modifier.fillMaxWidth().padding(start = 16.dp, end = 16.dp, bottom = 12.dp))
        Box(Modifier.fillMaxWidth().height(1.dp).background(Color.White.copy(alpha = 0.06f)))
    }
}

/** The controller's type as the title, and what the page is under it. */
@Composable
private fun Titles(type: String, lines: Int, modifier: Modifier) {
    Column(modifier) {
        Text(
            type, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.ExtraBold, color = Ct.text,
            maxLines = lines, overflow = TextOverflow.Ellipsis,
        )
        Text("Teach a controller its buttons", style = MaterialTheme.typography.bodySmall, color = Ct.textSoft, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** A section as the desktop's settings: its title over a card, a line that explains it. */
@Composable
private fun TeachSection(title: String, text: String?, content: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth()) {
        SectionTitle(title)
        CtCard {
            if (text != null) Text(text, style = MaterialTheme.typography.bodySmall, color = Ct.textSoft)
            content()
        }
    }
}

/** Where a tile sits in the grid: the arrows go no further there. */
private class Edges(val left: Boolean, val right: Boolean, val bottom: Boolean)

/** One PlayStation button: its name, and the one or two of the controller's buttons that do it. */
@Composable
private fun Tile(
    name: String,
    sources: List<Int>,
    label: (Int) -> String,
    blocked: Boolean,
    first: FocusRequester,
    second: FocusRequester,
    edges: Edges,
    onSlot: (Int) -> Unit,
    modifier: Modifier = Modifier,
) {
    val shape = RoundedCornerShape(12.dp)
    Row(
        modifier
            .height(50.dp)
            .clip(shape)
            .background(Color.White.copy(alpha = 0.03f))
            .border(1.dp, Ct.line, shape)
            .padding(start = 14.dp, end = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Text(
            name, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold, color = Ct.text,
            maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f),
        )
        Slot(name, 0, sources.getOrNull(0)?.let(label), blocked, first, edges.left, false, edges.bottom) { onSlot(0) }
        Slot(name, 1, sources.getOrNull(1)?.let(label), blocked, second, false, edges.right, edges.bottom) { onSlot(1) }
    }
}

/** One of the two buttons of the controller for a PlayStation button: shows which; a tap asks for a new one. */
@Composable
private fun Slot(
    name: String,
    which: Int,
    label: String?,
    blocked: Boolean,
    focus: FocusRequester,
    stopLeft: Boolean,
    stopRight: Boolean,
    stopDown: Boolean,
    onClick: () -> Unit,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(10.dp)
    val description = if (which == 0) "$name: ${label ?: "not set"}" else "$name, second button: ${label ?: "none"}"
    Box(
        Modifier
            .widthIn(min = 76.dp, max = 124.dp)
            .height(34.dp)
            .clip(shape)
            .background(if (label != null) Ct.field else Color.Transparent)
            .border(
                if (focused) 2.dp else 1.dp,
                if (focused) Ct.focus else Color.White.copy(alpha = if (label != null) 0.14f else 0.09f),
                shape,
            )
            .focusRequester(focus)
            .focusProperties {
                canFocus = !blocked
                if (stopLeft) left = FocusRequester.Cancel
                if (stopRight) right = FocusRequester.Cancel
                if (stopDown) down = FocusRequester.Cancel
            }
            .semantics { contentDescription = description }
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 6.dp),
        contentAlignment = Alignment.Center,
    ) {
        if (label != null) {
            Text(
                label, style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.ExtraBold, color = Ct.text,
                maxLines = 1, overflow = TextOverflow.Ellipsis,
            )
        } else {
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (which == 1) Canvas(Modifier.size(11.dp)) { glyph(Glyph.PLUS, Ct.textDim) }
                Text(
                    if (which == 0) "Not set" else "Add",
                    style = MaterialTheme.typography.labelMedium, fontWeight = FontWeight.Bold, color = Ct.textDim,
                    modifier = Modifier.padding(start = if (which == 1) 4.dp else 0.dp),
                )
            }
        }
    }
}

// ---------------------------------------------------------------- Reset…

/** The desktop's Reset…: waits for a button, then that controller has the buttons it came with. Over the settings. */
@Composable
private fun ResetTeach(pads: Pads, onClose: () -> Unit) {
    val r = remember { Resetting(pads) }
    DisposableEffect(pads) {
        r.start()
        onDispose { r.stop() }
    }
    BackHandler { onClose() }
    val keys = byKeys()
    val focus = remember { FocusRequester() }
    val result = r.result
    LaunchedEffect(result) {
        if (keys) runCatching { focus.requestFocus() }
    }
    when (result) {
        null -> TeachPopup(
            title = "Press a button on the controller",
            text = "Any button on the controller that should get back the buttons it came with.",
            button = "Cancel", onButton = onClose, focus = focus,
        )
        true -> TeachPopup(
            title = "Its buttons are back",
            text = "The controller has the buttons it came with again.",
            button = "OK", onButton = { if (r.settled) onClose() }, focus = focus, tone = Tone.DONE, waiting = false,
        )
        false -> TeachPopup(
            title = "Nothing to reset",
            text = "This controller was never taught here: it has the buttons it came with.",
            button = "OK", onButton = { if (r.settled) onClose() }, focus = focus, tone = Tone.INFO, waiting = false,
        )
    }
}

// ---------------------------------------------------------------- the pop-up

private enum class Tone { ASK, DONE, INFO }

/**
 * The desktop's capture pop-up: an icon, a title and a line, "Waiting for a button…" and one
 * button (`extra`: a second one before it). The remote stays in it (focus does not leave it);
 * `onOutside`: a tap beside it closes it (the slot's, as the desktop's), else taps beside it do nothing.
 */
@Composable
private fun TeachPopup(
    title: String,
    text: String,
    button: String,
    onButton: () -> Unit,
    focus: FocusRequester,
    kicker: String? = null,
    tone: Tone = Tone.ASK,
    waiting: Boolean = true,
    onOutside: (() -> Unit)? = null,
    extra: Pair<String, () -> Unit>? = null,
) {
    val shape = RoundedCornerShape(20.dp)
    Box(Modifier.fillMaxSize()) {
        Box(
            Modifier
                .fillMaxSize()
                .background(Color(0x9E050514))
                .pointerInput(onOutside) { detectTapGestures { onOutside?.invoke() } },
        )
        Column(
            Modifier
                .align(Alignment.Center)
                .statusBarsPadding()
                .navigationBarsPadding()
                .padding(horizontal = 16.dp)
                .widthIn(max = 460.dp)
                .fillMaxWidth()
                .clip(shape)
                .background(Ct.popup)
                .border(1.dp, Ct.lineStrong, shape)
                // A tap on it is not a tap beside it
                .pointerInput(Unit) { detectTapGestures { } }
                .padding(24.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            Row(verticalAlignment = Alignment.Top) {
                val done = tone == Tone.DONE
                Box(
                    Modifier
                        .size(48.dp)
                        .clip(RoundedCornerShape(14.dp))
                        .background(if (done) Color(0x2434D399) else Color(0x298C52FF)),
                    contentAlignment = Alignment.Center,
                ) {
                    val colour = if (done) Color(0xFF9FF0CC) else Color(0xFFCDB6FF)
                    Canvas(Modifier.size(24.dp)) {
                        when (tone) {
                            Tone.ASK -> gamepadGlyph(colour)
                            Tone.DONE -> tickGlyph(colour)
                            Tone.INFO -> infoGlyph(colour)
                        }
                    }
                }
                Column(Modifier.padding(start = 14.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    if (kicker != null)
                        Text(kicker.uppercase(), style = MaterialTheme.typography.labelMedium, fontWeight = FontWeight.Bold, color = Ct.heading)
                    Text(title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.ExtraBold, color = Ct.text)
                    Text(text, style = MaterialTheme.typography.bodyMedium, color = Ct.textSoft)
                }
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (waiting) {
                    val pulse = rememberInfiniteTransition(label = "waiting")
                    val glow by pulse.animateFloat(1f, 0.25f, infiniteRepeatable(tween(650), RepeatMode.Reverse), label = "dot")
                    Box(Modifier.size(8.dp).alpha(glow).clip(CircleShape).background(Ct.wait))
                    Text(
                        "Waiting for a button…",
                        style = MaterialTheme.typography.labelLarge, color = Waiting, fontWeight = FontWeight.Bold,
                        modifier = Modifier.padding(start = 9.dp),
                    )
                }
                Spacer(Modifier.weight(1f))
                // Its buttons keep the remote: the arrows go nowhere else (not to the page under it)
                extra?.let { (label, act) ->
                    CtButton(label, onClick = act, primary = false, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp),
                        modifier = Modifier.padding(end = 8.dp).focusProperties {
                            left = FocusRequester.Cancel
                            up = FocusRequester.Cancel
                            down = FocusRequester.Cancel
                            next = FocusRequester.Cancel
                            previous = FocusRequester.Cancel
                        })
                }
                val stay = Modifier.focusRequester(focus).focusProperties {
                    if (extra == null) left = FocusRequester.Cancel
                    right = FocusRequester.Cancel
                    up = FocusRequester.Cancel
                    down = FocusRequester.Cancel
                    next = FocusRequester.Cancel
                    previous = FocusRequester.Cancel
                }
                CtButton(button, onClick = onButton, modifier = stay, primary = !waiting, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
    }
}

/** A controller, drawn (the app carries no icon font). */
private fun DrawScope.gamepadGlyph(c: Color) {
    val w = size.width
    val h = size.height
    drawRoundRect(c, Offset(w * 0.06f, h * 0.24f), Size(w * 0.88f, h * 0.52f), CornerRadius(h * 0.24f), style = Stroke(width = w * 0.09f))
    drawLine(c, Offset(w * 0.23f, h * 0.5f), Offset(w * 0.43f, h * 0.5f), strokeWidth = w * 0.08f, cap = StrokeCap.Round)
    drawLine(c, Offset(w * 0.33f, h * 0.4f), Offset(w * 0.33f, h * 0.6f), strokeWidth = w * 0.08f, cap = StrokeCap.Round)
    drawCircle(c, radius = w * 0.055f, center = Offset(w * 0.63f, h * 0.56f))
    drawCircle(c, radius = w * 0.055f, center = Offset(w * 0.75f, h * 0.44f))
}

private fun DrawScope.tickGlyph(c: Color) {
    val w = size.width
    val h = size.height
    drawPath(
        Path().apply { moveTo(w * 0.18f, h * 0.52f); lineTo(w * 0.42f, h * 0.74f); lineTo(w * 0.82f, h * 0.28f) },
        c, style = Stroke(width = w * 0.11f, cap = StrokeCap.Round, join = StrokeJoin.Round),
    )
}

private fun DrawScope.infoGlyph(c: Color) {
    val w = size.width
    val h = size.height
    drawCircle(c, radius = w * 0.42f, center = Offset(w * 0.5f, h * 0.5f), style = Stroke(width = w * 0.08f))
    drawCircle(c, radius = w * 0.06f, center = Offset(w * 0.5f, h * 0.3f))
    drawLine(c, Offset(w * 0.5f, h * 0.45f), Offset(w * 0.5f, h * 0.72f), strokeWidth = w * 0.09f, cap = StrokeCap.Round)
}

// ---------------------------------------------------------------- the teaching under way

/** Which slot is asked for: the button's place in the list, and its first (0) or second (1) one. */
private class SlotAsk(val index: Int, val which: Int)

/** A trigger's key just taught: its axis, if it comes while the key is held, takes its place. */
private class Follow(val target: Int, val key: Int, val until: Long)

/**
 * The controller being taught, its table as changed here (each PlayStation button to the one or two
 * of its keys and axes that do it), and the slot waiting for a button. Main thread.
 */
private class Teaching(private val pads: Pads) {
    var device by mutableStateOf<InputDevice?>(null)
        private set
    val table = mutableStateMapOf<Int, List<Int>>()
    var altered by mutableStateOf(false)
        private set
    private val askState = mutableStateOf<SlotAsk?>(null)
    val asking: SlotAsk? get() = askState.value
    private val sticksState = mutableStateOf(false)

    /** Also the sticks and L2 / R2: off each time the page opens, as on the desktop. */
    var sticks: Boolean
        get() = sticksState.value
        set(v) {
            sticksState.value = v
            pads.teachSticks = v
        }

    /** The slot asked for last (its place among all of them): the remote goes back there. */
    var lastSlot = 0
        private set

    /** The table as it was when the controller was picked: "Save the buttons" only for a change. */
    private var applied: Map<Int, List<Int>> = emptyMap()
    /** The keys and axes held now: one press is one answer. */
    private val held = HashSet<Int>()
    /** Right after the page opened, the controller was picked or a slot was asked, nothing counts for a moment. */
    private var settleUntil = 0L
    private var follow: Follow? = null

    /** The controller's type, as the desktop's title shows it. */
    val typeName: String
        get() = device?.name?.takeIf { it.isNotBlank() } ?: "Unidentified Controller"

    fun start() {
        sticks = false
        settleUntil = SystemClock.uptimeMillis() + 300
        pads.onRaw = { d, source, down -> raw(d, source, down) }
        waiting()
    }

    fun stop() {
        pads.onRaw = null
        pads.teachSticks = false
        pads.teachWaiting = false
    }

    /** While a pop-up shows, every button of the controllers is its answer. */
    private fun waiting() {
        pads.teachWaiting = device == null || askState.value != null
    }

    fun sourceName(source: Int) = pads.sourceName(device, source)

    fun ask(index: Int, which: Int) {
        askState.value = SlotAsk(index, which)
        lastSlot = index * 2 + which
        follow = null
        settleUntil = SystemClock.uptimeMillis() + 300
        waiting()
    }

    fun cancelAsk() {
        askState.value = null
        waiting()
    }

    /** The slot asked for lets go of its button (a second one moves up into the first's place). */
    fun clearAsk() {
        val ask = askState.value ?: return
        val target = TEACH_BUTTONS[ask.index].first
        val rest = table[target].orEmpty().filterIndexed { i, _ -> i != ask.which }
        if (rest.isEmpty()) table.remove(target) else table[target] = rest
        altered = table.toMap() != applied
        cancelAsk()
    }

    fun raw(d: InputDevice, source: Int, down: Boolean) {
        if (!down) {
            held.remove(source)
            return
        }
        if (!held.add(source)) return
        val now = SystemClock.uptimeMillis()
        val current = device
        if (current == null) {
            if (now < settleUntil) return
            // The first button picks the controller; its buttons come after it
            device = d
            table.clear()
            table.putAll(pads.teachTable(d))
            applied = table.toMap()
            altered = false
            lastSlot = 0
            settleUntil = now + 300
            waiting()
            return
        }
        if (d.id != current.id) return
        // A trigger that is a key and an axis at once: the axis, a moment after the key, is the answer (it says how far)
        val f = follow
        follow = null
        if (f != null && Pads.isAxis(source) && now < f.until && f.key in held) {
            val i = table[f.target].orEmpty().indexOf(f.key)
            if (i >= 0) teach(f.target, source, i)
            return
        }
        val ask = askState.value ?: return
        if (now < settleUntil) return
        val target = TEACH_BUTTONS[ask.index].first
        // A stick's axis is taught whole, whichever way it was pushed
        teach(target, if (Pads.isStick(target)) Pads.wholeOf(source) else source, ask.which)
        if ((target == Pads.TARGET_L2 || target == Pads.TARGET_R2) && sticks && !Pads.isAxis(source))
            follow = Follow(target, source, now + 1500)
        askState.value = null
        settleUntil = now + 250
        waiting()
    }

    /**
     * The source does this PlayStation button from now on, as its first or second one, and nothing
     * else: what it did before lets go of it (an axis with its ways, as one control), and the one in
     * that slot before lets go too. As the desktop's teaching.
     */
    private fun teach(target: Int, source: Int, which: Int) {
        if (table[target]?.contains(source) == true) return
        for ((t, list) in table.toMap()) {
            val rest = list.filterNot { Pads.sameControl(it, source) }
            if (rest.size == list.size) continue
            if (rest.isEmpty()) table.remove(t) else table[t] = rest
        }
        val list = table[target].orEmpty().toMutableList()
        if (list.size > which) list.removeAt(which)
        if (which == 0) list.add(0, source) else list.add(source)
        table[target] = list.take(2)
        altered = table.toMap() != applied
    }

    fun save() {
        val d = device ?: return
        pads.saveTeach(d, table.toMap())
    }
}

/** The desktop's Reset…: waits for a button, then gives that controller its own buttons back. */
private class Resetting(private val pads: Pads) {
    private val resultState = mutableStateOf<Boolean?>(null)

    /** Null while waiting; then whether it had been taught. */
    val result: Boolean? get() = resultState.value

    /** A moment after the result shows, OK counts (a press still going through is not an answer). */
    var settled = false
        private set
    private var settleUntil = 0L
    private val main = Handler(Looper.getMainLooper())

    fun start() {
        settleUntil = SystemClock.uptimeMillis() + 300
        pads.onRaw = { d, _, down -> raw(d, down) }
        pads.teachWaiting = true
    }

    fun stop() {
        pads.onRaw = null
        pads.teachWaiting = false
        main.removeCallbacksAndMessages(null)
    }

    private fun raw(d: InputDevice, down: Boolean) {
        if (!down || resultState.value != null || SystemClock.uptimeMillis() < settleUntil) return
        resultState.value = pads.resetTeach(d)
        pads.teachWaiting = false
        main.postDelayed({ settled = true }, 500)
    }
}
