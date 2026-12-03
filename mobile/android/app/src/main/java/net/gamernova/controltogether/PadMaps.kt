// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.view.InputDevice
import android.view.InputEvent
import android.view.KeyEvent
import android.view.MotionEvent
import org.json.JSONArray
import org.json.JSONObject
import kotlin.math.abs
import kotlin.math.roundToInt

/**
 * Teach a controller its buttons (the desktop's Controllers › Teach a controller its buttons): for
 * a controller whose buttons mix up, which of its keys and axes is which button, and with "Also the
 * sticks and L2 / R2" its sticks and triggers too. Kept by the controller's kind (vendor, product,
 * name), as the desktop keeps one per kind of controller.
 *
 * A source: "k:<key code>" (a key), "a:<axis>" (an axis, all of it), "a:<axis>+" or "a:<axis>-"
 * (one half of it). Targets by the desktop's order: the 16 buttons by their bit, then L2, R2, the
 * sticks' four axes and the Mic button.
 */
class PadMap(val sticks: Boolean, val sources: Map<Int, List<String>>) {
    companion object {
        const val L2 = 16
        const val R2 = 17
        const val LX = 18
        const val LY = 19
        const val RX = 20
        const val RY = 21
        const val MIC = 22

        /** The dialog's names, by target. */
        val names = listOf("Cross", "Circle", "Square", "Triangle", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
            "L1", "R1", "L3", "R3", "Options", "Create / Share", "Touchpad", "PS button",
            "L2", "R2", "Left stick X", "Left stick Y", "Right stick X", "Right stick Y", "Mic button")

        fun read(text: String): PadMap? = runCatching {
            if (text.isEmpty()) return null
            val o = JSONObject(text)
            val m = o.getJSONObject("map")
            val out = HashMap<Int, List<String>>()
            m.keys().forEach { k ->
                val a = m.getJSONArray(k)
                out[k.toInt()] = (0 until a.length()).map { a.getString(it) }
            }
            PadMap(o.optBoolean("sticks"), out)
        }.getOrNull()

        /** A controller's kind, as its taught buttons are kept. */
        fun idOf(device: InputDevice): String = "%04x:%04x:%s".format(device.vendorId, device.productId, device.name ?: "")

        /** What the dialog lists, by target: the buttons, L2 and R2, the sticks' axes with "Also the sticks", the Mic button. */
        fun targets(sticks: Boolean): List<Int> = (0 until 16) + listOf(L2, R2) + (if (sticks) listOf(LX, LY, RX, RY) else emptyList()) + MIC

        /** The buttons a controller came with, as Android reads it (Pads.kt): where teaching starts. */
        fun standard(): Map<Int, List<String>> {
            fun k(code: Int) = "k:$code"
            return mapOf(
                0 to listOf(k(KeyEvent.KEYCODE_BUTTON_A)), 1 to listOf(k(KeyEvent.KEYCODE_BUTTON_B)),
                2 to listOf(k(KeyEvent.KEYCODE_BUTTON_X)), 3 to listOf(k(KeyEvent.KEYCODE_BUTTON_Y)),
                4 to listOf(k(KeyEvent.KEYCODE_DPAD_LEFT), "a:${MotionEvent.AXIS_HAT_X}-"),
                5 to listOf(k(KeyEvent.KEYCODE_DPAD_RIGHT), "a:${MotionEvent.AXIS_HAT_X}+"),
                6 to listOf(k(KeyEvent.KEYCODE_DPAD_UP), "a:${MotionEvent.AXIS_HAT_Y}-"),
                7 to listOf(k(KeyEvent.KEYCODE_DPAD_DOWN), "a:${MotionEvent.AXIS_HAT_Y}+"),
                8 to listOf(k(KeyEvent.KEYCODE_BUTTON_L1)), 9 to listOf(k(KeyEvent.KEYCODE_BUTTON_R1)),
                10 to listOf(k(KeyEvent.KEYCODE_BUTTON_THUMBL)), 11 to listOf(k(KeyEvent.KEYCODE_BUTTON_THUMBR)),
                12 to listOf(k(KeyEvent.KEYCODE_BUTTON_START)), 13 to listOf(k(KeyEvent.KEYCODE_BUTTON_SELECT)),
                15 to listOf(k(KeyEvent.KEYCODE_BUTTON_MODE)),
                L2 to listOf("a:${MotionEvent.AXIS_LTRIGGER}+", k(KeyEvent.KEYCODE_BUTTON_L2)),
                R2 to listOf("a:${MotionEvent.AXIS_RTRIGGER}+", k(KeyEvent.KEYCODE_BUTTON_R2)),
                LX to listOf("a:${MotionEvent.AXIS_X}"), LY to listOf("a:${MotionEvent.AXIS_Y}"),
                RX to listOf("a:${MotionEvent.AXIS_Z}"), RY to listOf("a:${MotionEvent.AXIS_RZ}"),
            )
        }
    }

    fun text(): String {
        val m = JSONObject()
        sources.forEach { (t, list) -> if (list.isNotEmpty()) m.put(t.toString(), JSONArray(list)) }
        return JSONObject().put("sticks", sticks).put("map", m).toString()
    }

    /** What the controller does now, from its keys held and its axes. */
    fun state(keys: Set<Int>, axes: Map<Int, Float>, plain: PadState): PadState {
        fun level(src: String): Float = when {
            src.startsWith("k:") -> if (src.substring(2).toIntOrNull()?.let { it in keys } == true) 1f else 0f
            src.startsWith("a:") -> {
                val half = src.last() == '+' || src.last() == '-'
                val axis = (if (half) src.substring(2, src.length - 1) else src.substring(2)).toIntOrNull()
                val v = axis?.let { axes[it] } ?: 0f
                when {
                    !half -> v
                    src.last() == '+' -> maxOf(0f, v)
                    else -> maxOf(0f, -v)
                }
            }
            else -> 0f
        }
        var buttons = 0
        for (t in 0 until 16) if (sources[t].orEmpty().any { level(it) > 0.5f }) buttons = buttons or (1 shl t)
        // Without the sticks, L2 and R2 are taught as buttons (fully pressed or not), the triggers' own travel stays
        fun pressed(t: Int, own: Int) = if (sources[t].orEmpty().any { level(it) > 0.5f }) 255 else own
        if (!sticks) return plain.copy(buttons = buttons, l2 = pressed(L2, plain.l2), r2 = pressed(R2, plain.r2))
        fun trigger(t: Int) = ((sources[t].orEmpty().maxOfOrNull { level(it).coerceIn(0f, 1f) } ?: 0f) * 255).roundToInt()
        fun stick(t: Int): Int {
            val v = sources[t].orEmpty().map { level(it) }.maxByOrNull { abs(it) } ?: 0f
            return (v * 32767).roundToInt().coerceIn(-32768, 32767)
        }
        return PadState(buttons, trigger(L2), trigger(R2), stick(LX), stick(LY), stick(RX), stick(RY))
    }

    fun micHeld(keys: Set<Int>, axes: Map<Int, Float>): Boolean = sources[MIC].orEmpty().any { src ->
        when {
            src.startsWith("k:") -> src.substring(2).toIntOrNull()?.let { it in keys } == true
            src.endsWith("+") -> (src.substring(2, src.length - 1).toIntOrNull()?.let { axes[it] } ?: 0f) > 0.5f
            src.endsWith("-") -> (src.substring(2, src.length - 1).toIntOrNull()?.let { axes[it] } ?: 0f) < -0.5f
            else -> false
        }
    }
}

/**
 * The teach dialog listens to the controller while it is open: every controller event goes here
 * first (MainActivity), and is the dialog's when it takes it.
 */
object PadCapture {
    /** The listener: a controller's key or motion; true when it took it. */
    @Volatile var listener: ((InputEvent) -> Boolean)? = null

    fun offer(event: InputEvent): Boolean = listener?.invoke(event) ?: false

    /**
     * What an event pressed, as a source of PadMap (a key going down, an axis moved more than 60 % of
     * the way from where it rests: a trigger from its end, a stick from its middle); null for nothing.
     */
    fun sourceOf(event: InputEvent, whole: Boolean): String? {
        if (event is KeyEvent) {
            if (event.action != KeyEvent.ACTION_DOWN || event.repeatCount > 0) return null
            if (event.keyCode == KeyEvent.KEYCODE_BACK && !isPad(event.device)) return null
            return "k:${event.keyCode}"
        }
        if (event !is MotionEvent || event.action != MotionEvent.ACTION_MOVE) return null
        val device = event.device ?: return null
        var best: Int? = null
        var bestValue = 0f
        for (range in device.motionRanges) {
            if (range.source and InputDevice.SOURCE_JOYSTICK == 0) continue
            val rest = if (range.min >= -0.01f) range.min else 0f
            val v = event.getAxisValue(range.axis) - rest
            if (abs(v) > 0.6f && abs(v) > abs(bestValue)) {
                best = range.axis
                bestValue = v
            }
        }
        val axis = best ?: return null
        return if (whole) "a:$axis" else "a:$axis${if (bestValue > 0) "+" else "-"}"
    }

    fun isPad(device: InputDevice?): Boolean {
        val s = device?.sources ?: return false
        return (s and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD || (s and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
    }

    /** How a source reads in the dialog. */
    fun shown(src: String): String = when {
        src.startsWith("k:") -> {
            val code = src.substring(2).toIntOrNull() ?: 0
            KeyEvent.keyCodeToString(code).removePrefix("KEYCODE_").removePrefix("BUTTON_").replace('_', ' ').lowercase()
                .replaceFirstChar { it.uppercase() }.let { if (it.length <= 2) "Button $it" else it }
        }
        src.startsWith("a:") -> {
            val half = src.last() == '+' || src.last() == '-'
            val axis = (if (half) src.substring(2, src.length - 1) else src.substring(2)).toIntOrNull() ?: 0
            val name = MotionEvent.axisToString(axis).removePrefix("AXIS_").replace('_', ' ')
            "Axis $name" + if (half) " ${src.last()}" else ""
        }
        else -> src
    }
}
