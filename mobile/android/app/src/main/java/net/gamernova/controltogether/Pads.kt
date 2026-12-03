// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import kotlin.math.abs
import kotlin.math.roundToInt

/** A controller's state, as the session sends it (sticks -32768..32767, y down; triggers 0..255). */
data class PadState(
    val buttons: Int = 0,
    val l2: Int = 0,
    val r2: Int = 0,
    val lx: Int = 0,
    val ly: Int = 0,
    val rx: Int = 0,
    val ry: Int = 0,
) {
    /** Two sources together (a controller and the touch controls): both count. */
    infix fun or(o: PadState) = PadState(
        buttons or o.buttons, maxOf(l2, o.l2), maxOf(r2, o.r2),
        bigger(lx, o.lx), bigger(ly, o.ly), bigger(rx, o.rx), bigger(ry, o.ry),
    )

    private fun bigger(a: Int, b: Int) = if (abs(a) >= abs(b)) a else b
}

/**
 * Game controllers through Android's own input: DualSense and DualShock 4 (Android 12 knows them),
 * Xbox controllers, the Shield's, a Fire TV's, a handheld's built-in controls. Buttons by their
 * place, as on the desktop: the bottom one is Cross (A).
 */
class Pads {
    private var buttons = 0
    private var digitalL2 = false
    private var digitalR2 = false
    private var l2 = 0f
    private var r2 = 0f
    private var lx = 0f
    private var ly = 0f
    private var rx = 0f
    private var ry = 0f
    private var hat = 0

    /** The controller in hand, as the others see it, from the last device that was used (a DualSense on the app's cable: that). */
    var kind = Native.CONTROLLER_NONE
        get() = if (DualSense.onCable) Native.CONTROLLER_DUALSENSE else field
        private set

    /** What the controllers do now: Android's, and a DualSense on a cable that the app reads itself while playing. */
    val state: PadState
        get() = PadState(
            buttons = buttons or hat,
            l2 = if (digitalL2) 255 else (l2 * 255).roundToInt(),
            r2 = if (digitalR2) 255 else (r2 * 255).roundToInt(),
            lx = axis(lx), ly = axis(ly), rx = axis(rx), ry = axis(ry),
        ).let { plain ->
            // A taught controller (Teach a controller its buttons): its own keys and axes, as it was shown
            val m = map
            if (m != null) m.state(rawKeys, rawAxes, plain)
            // Buttons by position off: a Nintendo-style controller by its labels (its A is Cross), as the desktop's default
            else if (nintendo && !PlaySettings.byPosition) plain.copy(buttons = byLabel(plain.buttons))
            else plain
        }.let { if (DualSense.onCable) it or DualSense.pad else it }

    // Teach a controller its buttons (PadMaps.kt): the controller in hand's keys held and axes, while it has some
    private var map: PadMap? = null
    private var mapId = ""
    private var mapSeen = -1
    private val rawKeys = HashSet<Int>()
    private val rawAxes = HashMap<Int, Float>()
    private var micHeld = false
    /** The controller in hand has Nintendo's layout (A on the right, B at the bottom). */
    private var nintendo = false

    /** Android reads buttons by where they sit: by their labels, A (right) and B (bottom) swap, and X (top) and Y (left). */
    private fun byLabel(b: Int): Int {
        var out = b and (Native.CROSS or Native.CIRCLE or Native.SQUARE or Native.TRIANGLE).inv()
        if (b and Native.CROSS != 0) out = out or Native.CIRCLE
        if (b and Native.CIRCLE != 0) out = out or Native.CROSS
        if (b and Native.SQUARE != 0) out = out or Native.TRIANGLE
        if (b and Native.TRIANGLE != 0) out = out or Native.SQUARE
        return out
    }

    /** The taught buttons of the controller in hand, read again when it or the settings change. */
    private fun noteMap(device: InputDevice) {
        val id = PadMap.idOf(device)
        val v = PlaySettings.version.value
        if (id == mapId && v == mapSeen) return
        mapId = id
        mapSeen = v
        map = PadMap.read(PlaySettings.mapping(id))
        rawKeys.clear()
        rawAxes.clear()
        val n = (device.name ?: "").lowercase()
        nintendo = device.vendorId == 0x057E || "nintendo" in n || "joy-con" in n || "pro controller" in n
    }

    /** A taught Mic button pressed: the stream's microphone (StreamMenu.mic). */
    private fun noteMic() {
        val m = map ?: return
        val held = m.micHeld(rawKeys, rawAxes)
        if (held && !micHeld) StreamMenu.micButton()
        micHeld = held
    }

    private fun axis(v: Float) = (v * 32767).roundToInt().coerceIn(-32768, 32767)

    /** Whether the event comes from a game controller (not a TV remote, keyboard or touch screen). */
    fun isPad(device: InputDevice?): Boolean {
        val s = device?.sources ?: return false
        return (s and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
            (s and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
    }

    /** The controller in hand's own name, for the settings' test. */
    var name = ""
        private set

    private fun noteDevice(device: InputDevice?) {
        device ?: return
        noteMap(device)
        name = device.name ?: ""
        kind = when (device.vendorId) {
            0x054C -> when (device.productId) {
                0x0CE6, 0x0DF2 -> Native.CONTROLLER_DUALSENSE
                else -> Native.CONTROLLER_DUALSHOCK4
            }
            0x045E -> Native.CONTROLLER_XBOX
            else -> {
                val n = device.name.lowercase()
                when {
                    "dualsense" in n -> Native.CONTROLLER_DUALSENSE
                    "wireless controller" in n || "dualshock" in n -> Native.CONTROLLER_DUALSHOCK4
                    "xbox" in n -> Native.CONTROLLER_XBOX
                    else -> Native.CONTROLLER_OTHER
                }
            }
        }
    }

    /** A button of a controller: true when it was one (the event is used). */
    fun onKey(event: KeyEvent): Boolean {
        if (!isPad(event.device))
            return false
        event.device?.let { noteMap(it) }
        if (map != null && event.keyCode != KeyEvent.KEYCODE_BACK) {
            noteDevice(event.device)
            if (event.action == KeyEvent.ACTION_DOWN) rawKeys.add(event.keyCode) else if (event.action == KeyEvent.ACTION_UP) rawKeys.remove(event.keyCode)
            noteMic()
            return true
        }
        val bit = when (event.keyCode) {
            KeyEvent.KEYCODE_BUTTON_A -> Native.CROSS
            KeyEvent.KEYCODE_BUTTON_B -> Native.CIRCLE
            KeyEvent.KEYCODE_BUTTON_X -> Native.SQUARE
            KeyEvent.KEYCODE_BUTTON_Y -> Native.TRIANGLE
            KeyEvent.KEYCODE_BUTTON_L1 -> Native.L1
            KeyEvent.KEYCODE_BUTTON_R1 -> Native.R1
            KeyEvent.KEYCODE_BUTTON_THUMBL -> Native.L3
            KeyEvent.KEYCODE_BUTTON_THUMBR -> Native.R3
            KeyEvent.KEYCODE_BUTTON_START -> Native.OPTIONS
            KeyEvent.KEYCODE_BUTTON_SELECT -> Native.SHARE
            KeyEvent.KEYCODE_BUTTON_MODE -> Native.PS
            KeyEvent.KEYCODE_DPAD_UP -> Native.UP
            KeyEvent.KEYCODE_DPAD_DOWN -> Native.DOWN
            KeyEvent.KEYCODE_DPAD_LEFT -> Native.LEFT
            KeyEvent.KEYCODE_DPAD_RIGHT -> Native.RIGHT
            KeyEvent.KEYCODE_BUTTON_L2 -> {
                digitalL2 = event.action == KeyEvent.ACTION_DOWN
                noteDevice(event.device)
                return true
            }
            KeyEvent.KEYCODE_BUTTON_R2 -> {
                digitalR2 = event.action == KeyEvent.ACTION_DOWN
                noteDevice(event.device)
                return true
            }
            else -> return false
        }
        noteDevice(event.device)
        buttons = if (event.action == KeyEvent.ACTION_DOWN) buttons or bit else buttons and bit.inv()
        return true
    }

    /** Sticks, triggers and a d-pad that is a hat. */
    fun onMotion(event: MotionEvent): Boolean {
        val device = event.device
        if (!isPad(device) || event.action != MotionEvent.ACTION_MOVE)
            return false
        noteDevice(device)
        fun read(axis: Int): Float {
            val v = event.getAxisValue(axis)
            val flat = device?.getMotionRange(axis, event.source)?.flat ?: 0f
            return if (abs(v) <= maxOf(flat, 0.04f)) 0f else v
        }
        fun has(axis: Int) = device?.getMotionRange(axis, event.source) != null
        lx = read(MotionEvent.AXIS_X)
        ly = read(MotionEvent.AXIS_Y)
        // The right stick is Z/RZ on most controllers, RX/RY on some
        if (has(MotionEvent.AXIS_Z) && has(MotionEvent.AXIS_RZ)) {
            rx = read(MotionEvent.AXIS_Z)
            ry = read(MotionEvent.AXIS_RZ)
        } else {
            rx = read(MotionEvent.AXIS_RX)
            ry = read(MotionEvent.AXIS_RY)
        }
        val lt = maxOf(read(MotionEvent.AXIS_LTRIGGER), read(MotionEvent.AXIS_BRAKE))
        val rt = maxOf(read(MotionEvent.AXIS_RTRIGGER), read(MotionEvent.AXIS_GAS))
        if (has(MotionEvent.AXIS_LTRIGGER) || has(MotionEvent.AXIS_BRAKE)) {
            l2 = lt.coerceIn(0f, 1f)
            digitalL2 = false
        }
        if (has(MotionEvent.AXIS_RTRIGGER) || has(MotionEvent.AXIS_GAS)) {
            r2 = rt.coerceIn(0f, 1f)
            digitalR2 = false
        }
        if (map != null) {
            device?.motionRanges?.forEach { r -> if (r.source and InputDevice.SOURCE_JOYSTICK != 0) rawAxes[r.axis] = event.getAxisValue(r.axis) }
            noteMic()
        }
        val hx = event.getAxisValue(MotionEvent.AXIS_HAT_X)
        val hy = event.getAxisValue(MotionEvent.AXIS_HAT_Y)
        hat = (if (hx < -0.5f) Native.LEFT else 0) or (if (hx > 0.5f) Native.RIGHT else 0) or
            (if (hy < -0.5f) Native.UP else 0) or (if (hy > 0.5f) Native.DOWN else 0)
        return true
    }

    fun reset() {
        buttons = 0; hat = 0; l2 = 0f; r2 = 0f; lx = 0f; ly = 0f; rx = 0f; ry = 0f
        digitalL2 = false; digitalR2 = false
        rawKeys.clear(); rawAxes.clear(); micHeld = false
    }
}
