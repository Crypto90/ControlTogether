// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.PadState
import kotlin.math.hypot
import kotlin.math.min

private enum class Kind { Button, Trigger, Stick }

/** One control on the glass: where it is, what it presses. */
/**
 * Where the display on the game picture keeps its corners while the controller on the screen is shown, in dp
 * from the left, top, right and bottom edges (null: not shown): its players right of L1 and L2, its webcams
 * left of R1 and R2 (MainActivity: HudWeb.insets); its notes go between the sticks, its controllers aside.
 */
object TouchArea {
    var insets by androidx.compose.runtime.mutableStateOf<FloatArray?>(null)
}

private data class Control(val id: String, val kind: Kind, val bit: Int, val label: String, val centre: Offset, val radius: Float, val wide: Boolean = false)

/**
 * A controller drawn over the game for phones and tablets: a stick that appears where the left thumb
 * lands, the d-pad, the four face buttons, the shoulders and triggers, the right stick, Options,
 * Create and the PS button. Several fingers at once; each press is felt.
 */
@Composable
fun TouchControls(playstation: Boolean, onPad: (PadState) -> Unit, modifier: Modifier = Modifier) {
    val density = LocalDensity.current
    // Gone: the display on the game picture has the whole picture again
    androidx.compose.runtime.DisposableEffect(Unit) { onDispose { TouchArea.insets = null } }
    val haptic = LocalHapticFeedback.current
    val measurer = rememberTextMeasurer()
    // Which control each finger holds, and where a stick is pushed (its offset from its middle)
    val held = remember { mutableStateMapOf<PointerId, String>() }
    val sticks = remember { mutableStateMapOf<String, Pair<Offset, Offset>>() } // id -> (origin, push)

    fun px(v: Dp) = with(density) { v.toPx() }

    fun layout(size: Size): List<Control> {
        val w = size.width
        val h = size.height
        val u = min(px(1.dp), min(w, h) / 380f) // scales down on small phones
        val face = 30 * u
        val gap = 44 * u
        val fx = w - 92 * u
        val fy = h - 150 * u
        val dx = 96 * u
        val dy = h * 0.42f
        val names = if (playstation) listOf("✕", "○", "□", "△") else listOf("A", "B", "X", "Y")
        return listOf(
            Control("cross", Kind.Button, Native.CROSS, names[0], Offset(fx, fy + gap), face),
            Control("circle", Kind.Button, Native.CIRCLE, names[1], Offset(fx + gap, fy), face),
            Control("square", Kind.Button, Native.SQUARE, names[2], Offset(fx - gap, fy), face),
            Control("triangle", Kind.Button, Native.TRIANGLE, names[3], Offset(fx, fy - gap), face),
            Control("up", Kind.Button, Native.UP, "▲", Offset(dx, dy - 40 * u), 24 * u),
            Control("down", Kind.Button, Native.DOWN, "▼", Offset(dx, dy + 40 * u), 24 * u),
            Control("left", Kind.Button, Native.LEFT, "◀", Offset(dx - 40 * u, dy), 24 * u),
            Control("right", Kind.Button, Native.RIGHT, "▶", Offset(dx + 40 * u, dy), 24 * u),
            Control("l1", Kind.Button, Native.L1, if (playstation) "L1" else "LB", Offset(70 * u, 82 * u), 26 * u, wide = true),
            Control("l2", Kind.Trigger, 0, if (playstation) "L2" else "LT", Offset(70 * u, 30 * u), 22 * u, wide = true),
            Control("r1", Kind.Button, Native.R1, if (playstation) "R1" else "RB", Offset(w - 70 * u, 82 * u), 26 * u, wide = true),
            Control("r2", Kind.Trigger, 0, if (playstation) "R2" else "RT", Offset(w - 70 * u, 30 * u), 22 * u, wide = true),
            Control("share", Kind.Button, Native.SHARE, if (playstation) "Create" else "View", Offset(w / 2 - 72 * u, 30 * u), 18 * u, wide = true),
            Control("ps", Kind.Button, Native.PS, if (playstation) "PS" else "Home", Offset(w / 2, 30 * u), 18 * u),
            Control("options", Kind.Button, Native.OPTIONS, if (playstation) "Options" else "Menu", Offset(w / 2 + 72 * u, 30 * u), 18 * u, wide = true),
            Control("rstick", Kind.Stick, Native.R3, "", Offset(w - 230 * u, h - 74 * u), 44 * u),
            Control("lstick", Kind.Stick, Native.L3, "", Offset(150 * u, h - 96 * u), 54 * u),
        )
    }

    fun state(controls: List<Control>): PadState {
        var buttons = 0
        var l2 = 0
        var r2 = 0
        var lx = 0; var ly = 0; var rx = 0; var ry = 0
        for (id in held.values) {
            val c = controls.firstOrNull { it.id == id } ?: continue
            when {
                c.id == "l2" -> l2 = 255
                c.id == "r2" -> r2 = 255
                c.kind == Kind.Button -> buttons = buttons or c.bit
            }
        }
        for ((id, s) in sticks) {
            val c = controls.firstOrNull { it.id == id } ?: continue
            val push = s.second
            val x = (push.x / c.radius).coerceIn(-1f, 1f)
            val y = (push.y / c.radius).coerceIn(-1f, 1f)
            if (id == "lstick") { lx = (x * 32767).toInt(); ly = (y * 32767).toInt() } else { rx = (x * 32767).toInt(); ry = (y * 32767).toInt() }
        }
        return PadState(buttons, l2, r2, lx, ly, rx, ry)
    }

    Canvas(
        modifier
            .fillMaxSize()
            .onSizeChanged { s ->
                // Where the display on the game picture keeps its corners: beside the shoulder buttons (L1 and L2
                // reach 114 from the left edge, R1 and R2 from the right), the top and bottom edges as they are
                val u = min(px(1.dp), min(s.width, s.height) / 380f)
                val d = density.density
                // and the D-pad (from the left edge to 160, from 0.42 of the height less 64 down), which a long list of
                // players at the left goes beside
                TouchArea.insets = floatArrayOf(124 * u / d, 0f, 124 * u / d, 0f, 168 * u / d, (s.height * 0.42f - 72 * u) / d)
            }
            .pointerInput(playstation) {
                awaitPointerEventScope {
                    while (true) {
                        val event = awaitPointerEvent()
                        val controls = layout(Size(size.width.toFloat(), size.height.toFloat()))
                        var changed = false
                        for (change in event.changes) {
                            val id = change.id
                            if (change.pressed && !change.previousPressed) {
                                // A finger lands: the nearest control under it; the left stick anywhere low on the left
                                val p = change.position
                                val hit = controls.filter { it.kind != Kind.Stick }.firstOrNull { hypot(p.x - it.centre.x, p.y - it.centre.y) <= it.radius * 1.35f }
                                    ?: controls.firstOrNull { it.kind == Kind.Stick && hypot(p.x - it.centre.x, p.y - it.centre.y) <= it.radius * 1.6f }
                                    ?: if (p.x < size.width * 0.42f && p.y > size.height * 0.5f) controls.first { it.id == "lstick" } else null
                                if (hit != null) {
                                    held[id] = hit.id
                                    if (hit.kind == Kind.Stick)
                                        sticks[hit.id] = Pair(if (hit.id == "lstick") p else hit.centre, Offset.Zero)
                                    else
                                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                    change.consume()
                                    changed = true
                                }
                            } else if (change.pressed) {
                                val c = held[id]?.let { h -> controls.firstOrNull { it.id == h } }
                                if (c?.kind == Kind.Stick) {
                                    val s = sticks[c.id] ?: continue
                                    val v = change.position - s.first
                                    val len = hypot(v.x, v.y)
                                    val push = if (len > c.radius) v * (c.radius / len) else v
                                    sticks[c.id] = Pair(s.first, push)
                                    change.consume()
                                    changed = true
                                }
                            } else if (!change.pressed && change.previousPressed) {
                                val h = held.remove(id)
                                if (h != null) {
                                    sticks.remove(h)
                                    change.consume()
                                    changed = true
                                }
                            }
                        }
                        if (changed)
                            onPad(state(controls))
                    }
                }
            }
    ) {
        val controls = layout(size)
        val pressed = held.values.toSet()
        for (c in controls) {
            val on = c.id in pressed
            when (c.kind) {
                Kind.Stick -> {
                    val s = sticks[c.id]
                    val origin = s?.first ?: c.centre
                    drawCircle(Color.White.copy(alpha = if (s != null) 0.16f else 0.08f), c.radius, origin)
                    drawCircle(Color.White.copy(alpha = 0.22f), c.radius, origin, style = Stroke(1.5f * density.density))
                    drawCircle(
                        if (s != null) Ct.focus.copy(alpha = 0.55f) else Color.White.copy(alpha = 0.28f),
                        c.radius * 0.46f, origin + (s?.second ?: Offset.Zero),
                    )
                }
                else -> drawControl(c, on, measurer)
            }
        }
    }
}

private fun DrawScope.drawControl(c: Control, on: Boolean, measurer: androidx.compose.ui.text.TextMeasurer) {
    val fill = if (on) Ct.focus.copy(alpha = 0.5f) else Color.White.copy(alpha = 0.12f)
    val edge = if (on) Ct.focus else Color.White.copy(alpha = 0.3f)
    if (c.wide) {
        val r = Rect(c.centre.x - c.radius * 1.7f, c.centre.y - c.radius * 0.8f, c.centre.x + c.radius * 1.7f, c.centre.y + c.radius * 0.8f)
        drawRoundRect(fill, r.topLeft, r.size, CornerRadius(r.height / 2))
        drawRoundRect(edge, r.topLeft, r.size, CornerRadius(r.height / 2), style = Stroke(1.5f * density))
    } else {
        drawCircle(fill, c.radius, c.centre)
        drawCircle(edge, c.radius, c.centre, style = Stroke(1.5f * density))
    }
    val style = TextStyle(fontFamily = Jakarta, fontWeight = FontWeight.Bold, fontSize = (if (c.wide) 11 else 15).sp, color = Color.White.copy(alpha = 0.92f))
    val text = measurer.measure(c.label, style)
    drawText(text, topLeft = Offset(c.centre.x - text.size.width / 2f, c.centre.y - text.size.height / 2f))
}
