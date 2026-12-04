// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.content.SharedPreferences
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import org.json.JSONArray
import org.json.JSONObject
import kotlin.math.abs
import kotlin.math.max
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
 *
 * Every controller goes through a table, as the desktop app's through SDL's mapping: for each
 * PlayStation button, L2 and R2, each stick's axis and the "Mic button", the one or two of the
 * controller's keys and axes that do it.
 *  - Without teaching it is Android's own mapping, with buttons by label (the setting "Buttons by
 *    position" off, as it starts): a Nintendo-style controller (Nintendo's vendor id, 0x057E, or a
 *    name that says Nintendo, Joy-Con or Pro Controller) has A on the right and B at the bottom.
 *    Android gives its buttons by where they sit (BUTTON_A the bottom one, as on an Xbox
 *    controller), so by label Cross and Circle swap, and Square and
 *    Triangle: its "A" is Cross, as SDL's labels make it on the desktop. By position nothing changes.
 *  - Taught (Settings › Controllers › Teach…, ui/Teach.kt): per model of controller (vendor,
 *    product and name) a whole table of its own, kept with the session settings in the iOS app's
 *    format (PlaySettings.mapping, "play_padmap_<id>"); "Also the sticks and L2 / R2" teaches the
 *    sticks and the analogue triggers too, as on the desktop.
 *
 * And the controller's extras for the game: the touchpad's fingers and the motion sensors, from a
 * DualSense on the app's cable (DualSense.kt reads them from its USB reports) or, Android 12 and
 * newer, the motion sensors Android gives of a DualSense or DualShock 4 over Bluetooth. Android
 * gives apps no touchpad fingers over Bluetooth (it is a mouse pad there, without capturing the
 * pointer): no touchpad over Bluetooth.
 */
class Pads {
    companion object {
        /** What a key or axis may do beyond the 16 buttons' bits, as the desktop's teaching has them. */
        const val TARGET_L2 = 1 shl 16
        const val TARGET_R2 = 1 shl 17
        const val TARGET_LEFT_X = 1 shl 18
        const val TARGET_LEFT_Y = 1 shl 19
        const val TARGET_RIGHT_X = 1 shl 20
        const val TARGET_RIGHT_Y = 1 shl 21
        /** The desktop's "Mic button": let go, it mutes and unmutes one's microphone (onMicButton). */
        const val TARGET_MIC = 1 shl 22

        private const val SONY = 0x054C
        private const val NINTENDO = 0x057E
        private const val AXIS_SOURCE = 0x10000
        private const val WHOLE = 0x8000

        // A source of a controller's input:
        //   a key                     its key code (below 0x10000)
        //   a way of an axis          0x10000 | axis << 1 | 1 for its minus way, 0..1 as far as it goes that way
        //   a whole axis (a stick's)  0x10000 | 0x8000 | axis << 1, -1..1

        fun axisSource(axis: Int, minus: Boolean) = AXIS_SOURCE or (axis shl 1) or (if (minus) 1 else 0)
        fun wholeAxis(axis: Int) = AXIS_SOURCE or WHOLE or (axis shl 1)
        fun isAxis(source: Int) = source >= AXIS_SOURCE
        fun isWhole(source: Int) = isAxis(source) && source and WHOLE != 0
        private fun axisOf(source: Int) = (source and (WHOLE - 1)) shr 1
        private fun minus(source: Int) = !isWhole(source) && source and 1 == 1

        /** An axis's way as a whole axis (what a stick's axis is taught as); a key stays as it is. */
        fun wholeOf(source: Int) = if (isAxis(source)) wholeAxis(axisOf(source)) else source

        /** One control of the controller: the same key, or the same axis where one of them is the whole axis. */
        fun sameControl(a: Int, b: Int) =
            a == b || (isAxis(a) && isAxis(b) && axisOf(a) == axisOf(b) && (isWhole(a) || isWhole(b)))

        /** Which stick axis a target is (left x, left y, right x, right y), -1 none. */
        fun stickIndex(target: Int) = when (target) {
            TARGET_LEFT_X -> 0
            TARGET_LEFT_Y -> 1
            TARGET_RIGHT_X -> 2
            TARGET_RIGHT_Y -> 3
            else -> -1
        }

        fun isStick(target: Int) = stickIndex(target) >= 0

        /** Android's own keys of a controller and what each does. */
        private val KEY_TARGETS = listOf(
            KeyEvent.KEYCODE_BUTTON_A to Native.CROSS, KeyEvent.KEYCODE_BUTTON_B to Native.CIRCLE,
            KeyEvent.KEYCODE_BUTTON_X to Native.SQUARE, KeyEvent.KEYCODE_BUTTON_Y to Native.TRIANGLE,
            KeyEvent.KEYCODE_DPAD_LEFT to Native.LEFT, KeyEvent.KEYCODE_DPAD_RIGHT to Native.RIGHT,
            KeyEvent.KEYCODE_DPAD_UP to Native.UP, KeyEvent.KEYCODE_DPAD_DOWN to Native.DOWN,
            KeyEvent.KEYCODE_BUTTON_L1 to Native.L1, KeyEvent.KEYCODE_BUTTON_R1 to Native.R1,
            KeyEvent.KEYCODE_BUTTON_THUMBL to Native.L3, KeyEvent.KEYCODE_BUTTON_THUMBR to Native.R3,
            KeyEvent.KEYCODE_BUTTON_START to Native.OPTIONS, KeyEvent.KEYCODE_BUTTON_SELECT to Native.SHARE,
            KeyEvent.KEYCODE_BUTTON_MODE to Native.PS,
            KeyEvent.KEYCODE_BUTTON_L2 to TARGET_L2, KeyEvent.KEYCODE_BUTTON_R2 to TARGET_R2,
        )
        private val KEYS = KEY_TARGETS.map { it.first }.toIntArray()

        /** A Nintendo-style controller (A on the right, B at the bottom): Nintendo's, or its name says so. */
        private fun nintendo(device: InputDevice): Boolean {
            val n = (device.name ?: "").lowercase()
            return device.vendorId == NINTENDO || "nintendo" in n || "joy-con" in n || "pro controller" in n
        }

        /** Cross and Circle swapped, and Square and Triangle: a Nintendo-style controller by its labels. */
        private fun byLabel(t: Int): Int {
            val face = Native.CROSS or Native.CIRCLE or Native.SQUARE or Native.TRIANGLE
            var r = t and face.inv()
            if (t and Native.CROSS != 0) r = r or Native.CIRCLE
            if (t and Native.CIRCLE != 0) r = r or Native.CROSS
            if (t and Native.SQUARE != 0) r = r or Native.TRIANGLE
            if (t and Native.TRIANGLE != 0) r = r or Native.SQUARE
            return r
        }

        /** Without a whole table yet: no list empty, and every list two at most. */
        private fun tidy(table: Map<Int, List<Int>>): Map<Int, List<Int>> {
            val out = HashMap<Int, List<Int>>()
            for ((t, list) in table) {
                val l = list.distinct().take(2)
                if (l.isNotEmpty()) out[t] = l
            }
            return out
        }

        private val NO_TOUCH = intArrayOf(-1, 0, 0, -1, 0, 0)
    }

    private val main = Handler(Looper.getMainLooper())

    /** The taught buttons of an earlier version moved over (after PlaySettings.attach), and the cable's DualSense's extras. */
    fun attach(context: Context) {
        moveEarlierTeaching(context.applicationContext.getSharedPreferences("controltogether", Context.MODE_PRIVATE))
        DualSense.onExtras = { onExtras?.invoke() }
    }

    // ---- buttons, sticks and triggers

    /** The keys held now and what each does (as when it was pressed: so it lets go of the same). */
    private val keysHeld = HashMap<Int, Int>()
    /** Buttons from axes: the hat, and axes taught as buttons. */
    private var axisButtons = 0
    private var l2 = 0f
    private var r2 = 0f
    private var lx = 0f
    private var ly = 0f
    private var rx = 0f
    private var ry = 0f

    /** The controller in hand, as the others see it, from the last device that was used (a DualSense on the app's cable: that). */
    var kind = Native.CONTROLLER_NONE
        get() = if (DualSense.onCable) Native.CONTROLLER_DUALSENSE else field
        private set

    /** What the controllers do now: Android's, and a DualSense on a cable that the app reads itself while playing. */
    val state: PadState
        get() {
            var held = axisButtons
            for (v in keysHeld.values) held = held or v
            // A key that does a stick's axis pushes it all the way
            fun stick(v: Float, target: Int) = axis(if (held and target != 0) 1f else v)
            return PadState(
                buttons = held and 0xFFFF,
                l2 = if (held and TARGET_L2 != 0) 255 else (l2 * 255).roundToInt(),
                r2 = if (held and TARGET_R2 != 0) 255 else (r2 * 255).roundToInt(),
                lx = stick(lx, TARGET_LEFT_X), ly = stick(ly, TARGET_LEFT_Y),
                rx = stick(rx, TARGET_RIGHT_X), ry = stick(ry, TARGET_RIGHT_Y),
            ).let { if (DualSense.onCable) it or DualSense.pad else it }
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

    /** The controller used last (Android's device id), -1 none yet. */
    private var deviceId = -1

    private fun noteDevice(device: InputDevice?) {
        device ?: return
        name = device.name ?: ""
        kind = when (device.vendorId) {
            SONY -> when (device.productId) {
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
        if (device.id != deviceId) {
            deviceId = device.id
            // Its motion sensors, if it has them, from now on
            if (sensorsOn) followSensors()
        }
    }

    /** What a source does in a table (its targets together), null nothing. */
    private fun targetIn(table: Map<Int, List<Int>>, source: Int): Int? {
        var t = 0
        for ((target, list) in table) if (source in list) t = t or target
        return if (t == 0) null else t
    }

    /** What one of Android's own keys does without teaching (by label unless Buttons by position). */
    private fun ownTarget(device: InputDevice, code: Int): Int? {
        val t = KEY_TARGETS.firstOrNull { it.first == code }?.second ?: return null
        return if (nintendo(device) && !byPosition()) byLabel(t) else t
    }

    /** A key of a game controller (one that does nothing now too: it never goes on to Android, B never goes back). */
    private fun controllerKey(code: Int) = KeyEvent.isGamepadButton(code) || code in KEYS

    /** A button of a controller: true when it was one (the event is used). */
    fun onKey(event: KeyEvent): Boolean {
        val device = event.device
        if (!isPad(device)) return false
        val code = event.keyCode
        val down = event.action == KeyEvent.ACTION_DOWN
        // Teaching: each key as it is, before anything is made of it
        if (device != null && event.repeatCount == 0) onRaw?.invoke(device, code, down)
        if (!down) {
            if (keysHeld.remove(code) != null) {
                noteDevice(device)
                checkMic()
                return true
            }
            return controllerKey(code) || (device != null && targetIn(tableOf(device), code) != null)
        }
        if (device == null) return controllerKey(code)
        val table = tableOf(device)
        // Untaught, a key Android did not list for the controller (hasKeys) still does what it always does
        var target = targetIn(table, code) ?: (if (isTaught(device)) null else ownTarget(device, code)) ?: return controllerKey(code)
        // A trigger that is a key and an axis at once: the axis says how far (its key no longer counts)
        if (code == KeyEvent.KEYCODE_BUTTON_L2 && target and TARGET_L2 != 0 && table[TARGET_L2].orEmpty().any { isAxis(it) })
            target = target and TARGET_L2.inv()
        if (code == KeyEvent.KEYCODE_BUTTON_R2 && target and TARGET_R2 != 0 && table[TARGET_R2].orEmpty().any { isAxis(it) })
            target = target and TARGET_R2.inv()
        noteDevice(device)
        keysHeld[code] = target
        checkMic()
        return true
    }

    /** Sticks, triggers, a d-pad that is a hat, and axes taught as buttons. */
    fun onMotion(event: MotionEvent): Boolean {
        val device = event.device ?: return false
        if (!isPad(device) || event.action != MotionEvent.ACTION_MOVE)
            return false
        noteDevice(device)
        val from = event.source
        fun has(axis: Int) = device.getMotionRange(axis, from) != null
        fun read(axis: Int): Float {
            val v = event.getAxisValue(axis)
            val flat = device.getMotionRange(axis, from)?.flat ?: 0f
            return if (abs(v) <= maxOf(flat, 0.04f)) 0f else v
        }
        onRaw?.let { teachAxes(device, event, it) }
        // The sticks as whole axes; the hat, the triggers and axes taught as buttons by their way:
        // buttons past halfway, L2 and R2 as far as pressed
        val sticks = FloatArray(4)
        var buttons = 0
        var left = 0f
        var right = 0f
        var mic = false
        for ((target, sources) in tableOf(device)) {
            for (s in sources) {
                if (!isAxis(s)) continue
                val axis = axisOf(s)
                if (!has(axis)) continue
                val v = read(axis)
                val stick = stickIndex(target)
                if (stick >= 0) {
                    val a = if (isWhole(s)) v else (if (minus(s)) -v else v).coerceIn(0f, 1f)
                    if (abs(a) > abs(sticks[stick])) sticks[stick] = a
                    continue
                }
                val amount = (if (minus(s)) -v else v).coerceIn(0f, 1f)
                when (target) {
                    TARGET_L2 -> left = max(left, amount)
                    TARGET_R2 -> right = max(right, amount)
                    TARGET_MIC -> if (amount > 0.5f) mic = true
                    else -> if (amount > 0.5f) buttons = buttons or (target and 0xFFFF)
                }
            }
        }
        lx = sticks[0]
        ly = sticks[1]
        rx = sticks[2]
        ry = sticks[3]
        l2 = left
        r2 = right
        axisButtons = buttons
        micAxis = mic
        checkMic()
        return true
    }

    fun reset() {
        keysHeld.clear()
        axisButtons = 0; l2 = 0f; r2 = 0f; lx = 0f; ly = 0f; rx = 0f; ry = 0f
        micAxis = false
        micWas = false
    }

    // ---- the "Mic button"

    /** The taught "Mic button" was pressed and let go (main thread): the voice chat mutes or unmutes. */
    var onMicButton: (() -> Unit)? = null
    private var micAxis = false
    private var micWas = false

    /** As the desktop's: it counts when it is let go (not while a Teach page is open). */
    private fun checkMic() {
        var now = micAxis
        if (!now) for (v in keysHeld.values) if (v and TARGET_MIC != 0) now = true
        if (micWas && !now && onRaw == null) onMicButton?.invoke()
        micWas = now
    }

    // ---- teaching (ui/Teach.kt)

    /**
     * While a Teach page is open: each key, the hat's ways and (with teachSticks) every other axis's
     * ways as they are pressed (down) and let go, before anything is made of them. An axis counts
     * once it was seen at rest, so one that rests at an end (a trigger on some controllers) is not
     * taken as pressed.
     */
    var onRaw: ((device: InputDevice, source: Int, down: Boolean) -> Unit)? = null
        set(v) {
            field = v
            axisWays.clear()
            axisAtRest.clear()
        }

    /** "Also the sticks and L2 / R2": the sticks and the other axes are taught too (else keys and the hat only, as the desktop's). */
    var teachSticks = false
        set(v) {
            field = v
            axisWays.clear()
            axisAtRest.clear()
        }

    /**
     * A Teach page waits for a controller's button (its pop-up shows): every button of the
     * controllers is its answer. Else the d-pad and A move around the page and press, as in Settings.
     */
    var teachWaiting = false

    private val axisWays = HashMap<Long, Int>()
    private val axisAtRest = HashSet<Long>()

    private fun teachAxes(device: InputDevice, event: MotionEvent, raw: (InputDevice, Int, Boolean) -> Unit) {
        val seen = HashSet<Int>()
        for (range in device.motionRanges) {
            if (range.source and InputDevice.SOURCE_CLASS_JOYSTICK == 0) continue
            val axis = range.axis
            if (!seen.add(axis)) continue
            val hat = axis == MotionEvent.AXIS_HAT_X || axis == MotionEvent.AXIS_HAT_Y
            if (!hat && !teachSticks) continue
            val v = event.getAxisValue(axis)
            val key = (device.id.toLong() shl 16) or axis.toLong()
            // A hat (a d-pad) is never held at the start
            if (hat || abs(v) <= 0.25f) axisAtRest.add(key)
            val way = when {
                v > 0.5f -> 1
                v < -0.5f -> -1
                else -> 0
            }
            val before = axisWays[key] ?: 0
            if (way == before) continue
            axisWays[key] = way
            if (before != 0) raw(device, axisSource(axis, before < 0), false)
            if (way != 0 && key in axisAtRest) raw(device, axisSource(axis, way < 0), true)
        }
    }

    /** The table each connected controller goes by now (by its device id), with the settings' version it was made with. */
    private val resolved = HashMap<Int, Pair<Int, Map<Int, List<Int>>>>()

    /** A controller's kind as its taught buttons are kept: vendor and product (hex) and its name, every one of a model alike. */
    private fun idOf(device: InputDevice) = "%04x:%04x:%s".format(device.vendorId, device.productId, device.name ?: "")

    /** Settings › Controllers › Buttons by position. */
    private fun byPosition() = PlaySettings.byPosition

    /** The table a controller goes by: as taught, else Android's own (made again when the settings change). */
    private fun tableOf(device: InputDevice): Map<Int, List<Int>> {
        val v = PlaySettings.version.value
        resolved[device.id]?.let { (seen, t) -> if (seen == v) return t }
        val t = taught(device) ?: defaultTable(device)
        resolved[device.id] = v to t
        return t
    }

    /** What the controller does without teaching: Android's own keys and axes that it has (by label unless Buttons by position). */
    fun defaultTable(device: InputDevice): Map<Int, List<Int>> {
        val table = HashMap<Int, MutableList<Int>>()
        fun add(target: Int, source: Int) {
            val l = table.getOrPut(target) { ArrayList() }
            if (l.size < 2 && source !in l) l.add(source)
        }
        val has = runCatching { device.hasKeys(*KEYS) }.getOrNull()
        val axes = device.motionRanges.filter { it.source and InputDevice.SOURCE_CLASS_JOYSTICK != 0 }.map { it.axis }.toSet()
        val swap = nintendo(device) && !byPosition()
        val trigger = mapOf(
            TARGET_L2 to listOf(MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_BRAKE).filter { it in axes },
            TARGET_R2 to listOf(MotionEvent.AXIS_RTRIGGER, MotionEvent.AXIS_GAS).filter { it in axes },
        )
        KEY_TARGETS.forEachIndexed { i, (code, target) ->
            if (has != null && !has.getOrElse(i) { true }) return@forEachIndexed
            // A trigger with an axis is that axis (how far it is pressed), not its key
            if (trigger[target]?.isNotEmpty() == true) return@forEachIndexed
            add(if (swap) byLabel(target) else target, code)
        }
        if (MotionEvent.AXIS_HAT_X in axes) {
            add(Native.LEFT, axisSource(MotionEvent.AXIS_HAT_X, true))
            add(Native.RIGHT, axisSource(MotionEvent.AXIS_HAT_X, false))
        }
        if (MotionEvent.AXIS_HAT_Y in axes) {
            add(Native.UP, axisSource(MotionEvent.AXIS_HAT_Y, true))
            add(Native.DOWN, axisSource(MotionEvent.AXIS_HAT_Y, false))
        }
        for ((target, list) in trigger) list.forEach { add(target, axisSource(it, false)) }
        if (MotionEvent.AXIS_X in axes) add(TARGET_LEFT_X, wholeAxis(MotionEvent.AXIS_X))
        if (MotionEvent.AXIS_Y in axes) add(TARGET_LEFT_Y, wholeAxis(MotionEvent.AXIS_Y))
        // The right stick is Z/RZ on most controllers, RX/RY on some
        if (MotionEvent.AXIS_Z in axes && MotionEvent.AXIS_RZ in axes) {
            add(TARGET_RIGHT_X, wholeAxis(MotionEvent.AXIS_Z))
            add(TARGET_RIGHT_Y, wholeAxis(MotionEvent.AXIS_RZ))
        } else {
            if (MotionEvent.AXIS_RX in axes) add(TARGET_RIGHT_X, wholeAxis(MotionEvent.AXIS_RX))
            if (MotionEvent.AXIS_RY in axes) add(TARGET_RIGHT_Y, wholeAxis(MotionEvent.AXIS_RY))
        }
        return tidy(table)
    }

    // A taught table as it is kept (the iOS app's format, PlaySettings.mapping):
    //   {"sticks": true, "map": {"<target>": ["<source>", …]}}
    // a target the number of its bit (0..15 the buttons, 16 L2, 17 R2, 18..21 the sticks' axes, 22 the Mic
    // button); a source "k:<key code>", "a:<axis>" (all of it) or "a:<axis>+" / "a:<axis>-" (one way). Ours
    // is always the whole table ("sticks"); without it the sticks and the triggers' travel are Android's own.

    /** What was taught for this kind of controller, as a whole table; null when it was not. */
    private fun taught(device: InputDevice): Map<Int, List<Int>>? {
        val text = PlaySettings.mapping(idOf(device))
        if (text.isEmpty()) return null
        return runCatching {
            val o = JSONObject(text)
            val m = o.getJSONObject("map")
            val table = HashMap<Int, List<Int>>()
            for (k in m.keys()) {
                val index = k.toIntOrNull() ?: continue
                val list = m.optJSONArray(k) ?: continue
                if (index in 0..22) table[1 shl index] = (0 until list.length()).mapNotNull { sourceOf(list.optString(it)) }
            }
            if (!o.optBoolean("sticks")) {
                // The sticks as Android has them; L2 and R2 taught as buttons, their own travel stays
                val own = defaultTable(device)
                for (t in listOf(TARGET_LEFT_X, TARGET_LEFT_Y, TARGET_RIGHT_X, TARGET_RIGHT_Y)) {
                    val sticks = own[t]
                    if (sticks != null) table[t] = sticks else table.remove(t)
                }
                for (t in listOf(TARGET_L2, TARGET_R2)) table[t] = own[t].orEmpty().filter { isAxis(it) } + table[t].orEmpty()
            }
            tidy(table)
        }.getOrNull()
    }

    private fun mappingText(table: Map<Int, List<Int>>): String {
        val m = JSONObject()
        for ((t, list) in table) {
            if (list.isEmpty() || Integer.bitCount(t) != 1) continue
            m.put(Integer.numberOfTrailingZeros(t).toString(), JSONArray(list.map { sourceText(it) }))
        }
        return JSONObject().put("sticks", true).put("map", m).toString()
    }

    private fun sourceText(source: Int): String = when {
        !isAxis(source) -> "k:$source"
        isWhole(source) -> "a:${axisOf(source)}"
        else -> "a:${axisOf(source)}" + if (minus(source)) "-" else "+"
    }

    private fun sourceOf(text: String): Int? {
        val body = text.drop(2)
        return when {
            text.startsWith("k:") -> body.toIntOrNull()?.takeIf { it in 0 until AXIS_SOURCE }
            !text.startsWith("a:") -> null
            body.endsWith("+") -> body.dropLast(1).toIntOrNull()?.let { axisSource(it, false) }
            body.endsWith("-") -> body.dropLast(1).toIntOrNull()?.let { axisSource(it, true) }
            else -> body.toIntOrNull()?.let { wholeAxis(it) }
        }
    }

    /**
     * An earlier version kept every taught table in one ("pad_teach", by vendor:product:name in
     * decimal): each moves once to PlaySettings (where that kind has none yet), and the old one goes.
     */
    private fun moveEarlierTeaching(prefs: SharedPreferences) {
        val text = prefs.getString("pad_teach", null) ?: return
        runCatching {
            val o = JSONObject(text)
            for (k in o.keys()) {
                val m = o.optJSONObject(k) ?: continue
                val parts = k.split(':', limit = 3)
                val vendor = parts.getOrNull(0)?.toIntOrNull() ?: continue
                val product = parts.getOrNull(1)?.toIntOrNull() ?: continue
                val table = HashMap<Int, List<Int>>()
                for (s in m.keys()) {
                    // Only whole tables (lists); the very first version's single keys are not taken along
                    val list = m.optJSONArray(s) ?: continue
                    val target = s.toIntOrNull() ?: continue
                    table[target] = (0 until list.length()).map { list.optInt(it) }.filter { it != 0 }
                }
                val id = "%04x:%04x:%s".format(vendor, product, parts.getOrElse(2) { "" })
                val whole = tidy(table)
                if (whole.isNotEmpty() && PlaySettings.mapping(id).isEmpty()) PlaySettings.setMapping(id, mappingText(whole))
            }
        }
        prefs.edit().remove("pad_teach").apply()
    }

    /** The game controllers connected now (not the phone's own keys). */
    fun controllers(): List<InputDevice> =
        InputDevice.getDeviceIds().toList().mapNotNull { InputDevice.getDevice(it) }.filter { isPad(it) && !it.isVirtual }

    /** What the controller does now, as the Teach page starts from: as taught, else Android's own. */
    fun teachTable(device: InputDevice): Map<Int, List<Int>> = tableOf(device)

    /** Whether this controller's model was taught. */
    fun isTaught(device: InputDevice): Boolean = PlaySettings.mapping(idOf(device)).isNotEmpty()

    /** Keeps what was taught for this model of controller (the same as Android's own: it has its own buttons again). */
    fun saveTeach(device: InputDevice, table: Map<Int, List<Int>>) {
        val t = tidy(table)
        PlaySettings.setMapping(idOf(device), if (t == defaultTable(device)) "" else mappingText(t))
        reset()
    }

    /** A controller is connected that can be taught. */
    fun canTeach(): Boolean = controllers().isNotEmpty()

    /** One controller gets back the buttons it came with: true when it had been taught. */
    fun resetTeach(device: InputDevice): Boolean {
        val done = isTaught(device)
        if (done) PlaySettings.setMapping(idOf(device), "")
        reset()
        return done
    }

    /** A source's name as the Teach page shows it: Android's names for the keys, the sticks by their side. */
    fun sourceName(device: InputDevice?, source: Int): String {
        if (!isAxis(source)) {
            return when (source) {
                KeyEvent.KEYCODE_DPAD_UP -> "D-pad up"
                KeyEvent.KEYCODE_DPAD_DOWN -> "D-pad down"
                KeyEvent.KEYCODE_DPAD_LEFT -> "D-pad left"
                KeyEvent.KEYCODE_DPAD_RIGHT -> "D-pad right"
                KeyEvent.KEYCODE_DPAD_CENTER -> "D-pad centre"
                KeyEvent.KEYCODE_BUTTON_THUMBL -> "L stick press"
                KeyEvent.KEYCODE_BUTTON_THUMBR -> "R stick press"
                KeyEvent.KEYCODE_BUTTON_START -> "Start"
                KeyEvent.KEYCODE_BUTTON_SELECT -> "Select"
                KeyEvent.KEYCODE_BUTTON_MODE -> "Home"
                KeyEvent.KEYCODE_BACK -> "Back"
                else -> KeyEvent.keyCodeToString(source).removePrefix("KEYCODE_").removePrefix("BUTTON_").replace('_', ' ')
            }
        }
        val axis = axisOf(source)
        val zStick = device == null || (device.getMotionRange(MotionEvent.AXIS_Z) != null && device.getMotionRange(MotionEvent.AXIS_RZ) != null)
        val stick = when (axis) {
            MotionEvent.AXIS_X -> "L stick" to true
            MotionEvent.AXIS_Y -> "L stick" to false
            MotionEvent.AXIS_Z -> if (zStick) "R stick" to true else null
            MotionEvent.AXIS_RZ -> if (zStick) "R stick" to false else null
            MotionEvent.AXIS_RX -> if (!zStick) "R stick" to true else null
            MotionEvent.AXIS_RY -> if (!zStick) "R stick" to false else null
            else -> null
        }
        val m = minus(source)
        if (isWhole(source)) {
            return when {
                stick != null -> stick.first + if (stick.second) " X" else " Y"
                axis == MotionEvent.AXIS_HAT_X -> "D-pad X"
                axis == MotionEvent.AXIS_HAT_Y -> "D-pad Y"
                else -> axisName(axis)
            }
        }
        if (stick != null) return stick.first + " " + if (stick.second) (if (m) "left" else "right") else (if (m) "up" else "down")
        return when (axis) {
            MotionEvent.AXIS_HAT_X -> if (m) "D-pad left" else "D-pad right"
            MotionEvent.AXIS_HAT_Y -> if (m) "D-pad up" else "D-pad down"
            MotionEvent.AXIS_LTRIGGER -> if (m) "LT −" else "LT"
            MotionEvent.AXIS_RTRIGGER -> if (m) "RT −" else "RT"
            MotionEvent.AXIS_BRAKE -> if (m) "Brake −" else "Brake"
            MotionEvent.AXIS_GAS -> if (m) "Gas −" else "Gas"
            else -> axisName(axis) + if (m) " −" else " +"
        }
    }

    private fun axisName(axis: Int) = MotionEvent.axisToString(axis).removePrefix("AXIS_").replace('_', ' ')

    // ---- the touchpad and the motion sensors

    /** Called on the main thread when the touchpad's fingers or the motion changed. */
    var onExtras: (() -> Unit)? = null

    private var sensorsOn = false
    private var sensorDeviceId = -1
    private var sensorManager: SensorManager? = null
    private var hasGyro = false
    private var hasAccel = false
    private var gotGyro = false
    private var gotAccel = false
    private val gyro = FloatArray(3)
    private val accel = FloatArray(3)
    private var sensorUs = 0L
    private var sensorAt = 0L

    /**
     * Android's sensors of a controller (12 and newer): the axes as the controller's driver gives
     * them, which for a DualSense and a DualShock 4 (Linux's hid-playstation and hid-sony, and
     * Android's key layouts for them) are SDL's: x to the right, y up, z towards the player.
     * The rotation comes in radians a second, the acceleration in m/s² (made g here).
     */
    private val sensorListener = object : SensorEventListener {
        override fun onSensorChanged(e: SensorEvent) {
            if (e.values.size < 3) return
            when (e.sensor.type) {
                Sensor.TYPE_GYROSCOPE -> {
                    for (i in 0..2) gyro[i] = e.values[i]
                    gotGyro = true
                }
                Sensor.TYPE_ACCELEROMETER -> {
                    for (i in 0..2) accel[i] = e.values[i] / SensorManager.GRAVITY_EARTH
                    gotAccel = true
                }
                else -> return
            }
            sensorUs = e.timestamp / 1000
            sensorAt = SystemClock.uptimeMillis()
            // With each turn reading (a controller without a gyroscope: each acceleration)
            if (e.sensor.type == Sensor.TYPE_GYROSCOPE || !hasGyro) onExtras?.invoke()
        }

        override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) {}
    }

    /** A session plays: the motion of the controller in use goes to the game. */
    fun startSensors() {
        sensorsOn = true
        followSensors()
    }

    fun stopSensors() {
        sensorsOn = false
        dropSensors()
    }

    /** Android's sensors of the controller in use (a DualSense or DualShock 4), or of the first one connected before any was used. */
    private fun followSensors() {
        if (Build.VERSION.SDK_INT < 31) return
        val wanted = if (sensorsOn && !DualSense.onCable) sensorDevice() else null
        if (wanted != null && wanted.id == sensorDeviceId && sensorManager != null) return
        dropSensors()
        if (wanted != null) listen(wanted)
    }

    @androidx.annotation.RequiresApi(31)
    private fun listen(device: InputDevice) {
        try {
            val sm = device.sensorManager
            val g = sm.getDefaultSensor(Sensor.TYPE_GYROSCOPE)
            val a = sm.getDefaultSensor(Sensor.TYPE_ACCELEROMETER)
            if (g == null && a == null) return
            hasGyro = g != null
            hasAccel = a != null
            // 200 a second at most (faster needs a permission of its own)
            if (g != null) sm.registerListener(sensorListener, g, 5000, main)
            if (a != null) sm.registerListener(sensorListener, a, 5000, main)
            sensorManager = sm
            sensorDeviceId = device.id
        } catch (e: Exception) {
            android.util.Log.w("ControlTogether", "controller motion: not available ($e)")
        }
    }

    private fun sensorDevice(): InputDevice? {
        val all = controllers()
        val inUse = all.firstOrNull { it.id == deviceId }
        if (inUse != null) return inUse.takeIf { it.vendorId == SONY }
        return all.firstOrNull { it.vendorId == SONY }
    }

    private fun dropSensors() {
        sensorManager?.let { sm -> runCatching { sm.unregisterListener(sensorListener) } }
        sensorManager = null
        sensorDeviceId = -1
        hasGyro = false
        hasAccel = false
        gotGyro = false
        gotAccel = false
    }

    /** The touchpad's fingers: [id0, x0, y0, id1, x1, y1] (x 0..1919, y 0..1079), id -1 for none. */
    fun touches(): IntArray = if (DualSense.onCable) DualSense.touches.copyOf() else NO_TOUCH.copyOf()

    /** The motion [gyro x, y, z in rad/s, acceleration x, y, z in g] in SDL's axes, or null (none). */
    fun motion(): FloatArray? {
        if (!sensorsOn) return null
        if (DualSense.onCable) return DualSense.motion?.copyOf()
        if (sensorManager == null) return null
        if ((hasGyro && !gotGyro) || (hasAccel && !gotAccel)) return null
        // A controller that went away (no reading for a second): none
        if (SystemClock.uptimeMillis() - sensorAt > 1000) return null
        return floatArrayOf(gyro[0], gyro[1], gyro[2], accel[0], accel[1], accel[2])
    }

    /** When the motion was measured, in microseconds of a steady clock. */
    fun motionTimeUs(): Long = if (DualSense.onCable) DualSense.motionUs else sensorUs
}
