// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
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
 * On top of Android's own mapping, as the desktop app does with SDL's:
 *  - Buttons by label (the setting "Buttons by position" off, as it starts): a Nintendo-style
 *    controller (Nintendo's vendor id, 0x057E) has A on the right and B at the bottom. Android
 *    gives its buttons by where they sit (BUTTON_A the bottom one, as on an Xbox controller), so
 *    by label Cross and Circle swap, and Square and Triangle: its "A" is Cross, as SDL's labels
 *    make it on the desktop. By position nothing changes.
 *  - Taught buttons (Settings › Controllers › Teach…, ui/Teach.kt): per model of controller
 *    (vendor, product and name), which of its keys and axes does which button; what was not
 *    taught keeps Android's. The sticks are not taught.
 *
 * And the controller's extras for the game: the touchpad's fingers and the motion sensors, from a
 * DualSense on the app's cable (DualSense.kt reads them from its USB reports) or, Android 12 and
 * newer, the motion sensors Android gives of a DualSense or DualShock 4 over Bluetooth. Android
 * gives apps no touchpad fingers over Bluetooth (it is a mouse pad there, without capturing the
 * pointer): no touchpad over Bluetooth.
 */
class Pads {
    companion object {
        /** What a key or axis does beyond the 16 buttons' bits: L2 and R2 (as far as it is pressed, for an axis). */
        const val TARGET_L2 = 1 shl 16
        const val TARGET_R2 = 1 shl 17
        private const val SONY = 0x054C
        private const val NINTENDO = 0x057E
        private const val TEACH_KEY = "pad_teach"
        private const val AXIS_SOURCE = 0x10000

        /** A source of a controller's input: a key by its code, an axis by its number and way. */
        fun axisSource(axis: Int, minus: Boolean) = AXIS_SOURCE or (axis shl 1) or (if (minus) 1 else 0)
        fun isAxis(source: Int) = source >= AXIS_SOURCE
        private fun axisOf(source: Int) = (source and 0xFFFF) shr 1
        private fun minus(source: Int) = source and 1 == 1

        /** The axes that are sticks: they stay sticks, never taught as buttons. */
        private val STICKS = intArrayOf(MotionEvent.AXIS_X, MotionEvent.AXIS_Y, MotionEvent.AXIS_Z, MotionEvent.AXIS_RZ, MotionEvent.AXIS_RX, MotionEvent.AXIS_RY)

        /** Android's own keys of a controller and what they do. */
        private val KEYS = intArrayOf(
            KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_BUTTON_Y,
            KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_BUTTON_L2, KeyEvent.KEYCODE_BUTTON_R2,
            KeyEvent.KEYCODE_BUTTON_THUMBL, KeyEvent.KEYCODE_BUTTON_THUMBR,
            KeyEvent.KEYCODE_BUTTON_START, KeyEvent.KEYCODE_BUTTON_SELECT, KeyEvent.KEYCODE_BUTTON_MODE,
            KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT,
        )

        private fun keyTarget(code: Int): Int = when (code) {
            KeyEvent.KEYCODE_BUTTON_A -> Native.CROSS
            KeyEvent.KEYCODE_BUTTON_B -> Native.CIRCLE
            KeyEvent.KEYCODE_BUTTON_X -> Native.SQUARE
            KeyEvent.KEYCODE_BUTTON_Y -> Native.TRIANGLE
            KeyEvent.KEYCODE_BUTTON_L1 -> Native.L1
            KeyEvent.KEYCODE_BUTTON_R1 -> Native.R1
            KeyEvent.KEYCODE_BUTTON_L2 -> TARGET_L2
            KeyEvent.KEYCODE_BUTTON_R2 -> TARGET_R2
            KeyEvent.KEYCODE_BUTTON_THUMBL -> Native.L3
            KeyEvent.KEYCODE_BUTTON_THUMBR -> Native.R3
            KeyEvent.KEYCODE_BUTTON_START -> Native.OPTIONS
            KeyEvent.KEYCODE_BUTTON_SELECT -> Native.SHARE
            KeyEvent.KEYCODE_BUTTON_MODE -> Native.PS
            KeyEvent.KEYCODE_DPAD_UP -> Native.UP
            KeyEvent.KEYCODE_DPAD_DOWN -> Native.DOWN
            KeyEvent.KEYCODE_DPAD_LEFT -> Native.LEFT
            KeyEvent.KEYCODE_DPAD_RIGHT -> Native.RIGHT
            else -> 0
        }

        /** Android's own axes that are buttons or triggers: the hat (a d-pad) and the triggers. */
        private val AXES = intArrayOf(
            axisSource(MotionEvent.AXIS_HAT_X, true), axisSource(MotionEvent.AXIS_HAT_X, false),
            axisSource(MotionEvent.AXIS_HAT_Y, true), axisSource(MotionEvent.AXIS_HAT_Y, false),
            axisSource(MotionEvent.AXIS_LTRIGGER, false), axisSource(MotionEvent.AXIS_BRAKE, false),
            axisSource(MotionEvent.AXIS_RTRIGGER, false), axisSource(MotionEvent.AXIS_GAS, false),
        )

        private fun axisTarget(source: Int): Int {
            val axis = axisOf(source)
            val m = minus(source)
            return when (axis) {
                MotionEvent.AXIS_HAT_X -> if (m) Native.LEFT else Native.RIGHT
                MotionEvent.AXIS_HAT_Y -> if (m) Native.UP else Native.DOWN
                MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_BRAKE -> if (m) 0 else TARGET_L2
                MotionEvent.AXIS_RTRIGGER, MotionEvent.AXIS_GAS -> if (m) 0 else TARGET_R2
                else -> 0
            }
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

        /** A source's name as the Teach page shows it (Android's names for the keys). */
        fun sourceName(source: Int): String {
            if (isAxis(source)) {
                val axis = axisOf(source)
                val m = minus(source)
                return when (axis) {
                    MotionEvent.AXIS_HAT_X -> if (m) "Hat left" else "Hat right"
                    MotionEvent.AXIS_HAT_Y -> if (m) "Hat up" else "Hat down"
                    MotionEvent.AXIS_LTRIGGER -> "LT"
                    MotionEvent.AXIS_RTRIGGER -> "RT"
                    MotionEvent.AXIS_BRAKE -> "Brake"
                    MotionEvent.AXIS_GAS -> "Gas"
                    else -> MotionEvent.axisToString(axis).removePrefix("AXIS_").replace('_', ' ') + if (m) " −" else " +"
                }
            }
            return when (source) {
                KeyEvent.KEYCODE_DPAD_UP -> "D-pad up"
                KeyEvent.KEYCODE_DPAD_DOWN -> "D-pad down"
                KeyEvent.KEYCODE_DPAD_LEFT -> "D-pad left"
                KeyEvent.KEYCODE_DPAD_RIGHT -> "D-pad right"
                KeyEvent.KEYCODE_DPAD_CENTER -> "D-pad centre"
                KeyEvent.KEYCODE_BUTTON_THUMBL -> "L stick"
                KeyEvent.KEYCODE_BUTTON_THUMBR -> "R stick"
                KeyEvent.KEYCODE_BUTTON_START -> "Start"
                KeyEvent.KEYCODE_BUTTON_SELECT -> "Select"
                KeyEvent.KEYCODE_BUTTON_MODE -> "Home"
                KeyEvent.KEYCODE_BACK -> "Back"
                else -> KeyEvent.keyCodeToString(source).removePrefix("KEYCODE_").removePrefix("BUTTON_").replace('_', ' ')
            }
        }

        private val NO_TOUCH = intArrayOf(-1, 0, 0, -1, 0, 0)
    }

    private var app: Context? = null
    private val prefs get() = app?.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    private val main = Handler(Looper.getMainLooper())

    /** Prefs, the taught buttons, and the cable's DualSense's extras. */
    fun attach(context: Context) {
        app = context.applicationContext
        loadTaught()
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
            return PadState(
                buttons = held and 0xFFFF,
                l2 = if (held and TARGET_L2 != 0) 255 else (l2 * 255).roundToInt(),
                r2 = if (held and TARGET_R2 != 0) 255 else (r2 * 255).roundToInt(),
                lx = axis(lx), ly = axis(ly), rx = axis(rx), ry = axis(ry),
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

    /** What a source does on this controller: as taught, else Android's own (by label, unless Buttons by position). Null: nothing of a controller. */
    fun targetOf(device: InputDevice?, source: Int): Int? {
        taught(device)?.get(source)?.let { return it }
        return untaught(device, source)
    }

    /** What a source does without teaching: Android's own, by label for a Nintendo-style controller unless Buttons by position. */
    fun untaught(device: InputDevice?, source: Int): Int? {
        val t = if (isAxis(source)) axisTarget(source) else keyTarget(source)
        if (t == 0) return null
        val byPosition = prefs?.getBoolean("buttons_by_position", false) ?: false
        return if (device?.vendorId == NINTENDO && !byPosition) byLabel(t) else t
    }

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
                return true
            }
            return targetOf(device, code) != null
        }
        val target = targetOf(device, code) ?: return false
        noteDevice(device)
        keysHeld[code] = target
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
        // The hat, the triggers and what was taught: buttons past halfway, L2 and R2 as far as pressed
        val table = taught(device)
        var buttons = 0
        var left = 0f
        var right = 0f
        var analogLeft = false
        var analogRight = false
        fun fromAxis(source: Int, target: Int) {
            val axis = axisOf(source)
            if (target == 0 || !has(axis)) return
            val v = read(axis)
            val amount = (if (minus(source)) -v else v).coerceIn(0f, 1f)
            if (target and TARGET_L2 != 0) {
                analogLeft = true
                left = max(left, amount)
            }
            if (target and TARGET_R2 != 0) {
                analogRight = true
                right = max(right, amount)
            }
            if (amount > 0.5f) buttons = buttons or (target and 0xFFFF)
        }
        for (s in AXES) if (table?.containsKey(s) != true) untaught(device, s)?.let { fromAxis(s, it) }
        table?.forEach { (s, t) -> if (isAxis(s)) fromAxis(s, t) }
        axisButtons = buttons
        // A trigger with an axis: the axis says how far (its key, if it also sends one, no longer counts)
        if (analogLeft) {
            l2 = left
            dropHeld(TARGET_L2)
        }
        if (analogRight) {
            r2 = right
            dropHeld(TARGET_R2)
        }
        return true
    }

    private fun dropHeld(mask: Int) {
        for (e in keysHeld.entries) e.setValue(e.value and mask.inv())
    }

    fun reset() {
        keysHeld.clear()
        axisButtons = 0; l2 = 0f; r2 = 0f; lx = 0f; ly = 0f; rx = 0f; ry = 0f
    }

    // ---- teaching (ui/Teach.kt)

    /**
     * While the Teach page is open: each key and each axis that is not a stick as it is pressed
     * (down) and let go, before anything is made of it. An axis counts once it was seen at rest,
     * so one that rests at an end (a trigger on some controllers) is not taken as pressed.
     */
    var onRaw: ((device: InputDevice, source: Int, down: Boolean) -> Unit)? = null
        set(v) {
            field = v
            axisWays.clear()
            axisAtRest.clear()
        }
    private val axisWays = HashMap<Long, Int>()
    private val axisAtRest = HashSet<Long>()

    private fun teachAxes(device: InputDevice, event: MotionEvent, raw: (InputDevice, Int, Boolean) -> Unit) {
        val seen = HashSet<Int>()
        for (range in device.motionRanges) {
            if (range.source and InputDevice.SOURCE_CLASS_JOYSTICK == 0) continue
            val axis = range.axis
            if (axis in STICKS || !seen.add(axis)) continue
            val v = event.getAxisValue(axis)
            val key = (device.id.toLong() shl 16) or axis.toLong()
            if (abs(v) <= 0.25f) axisAtRest.add(key)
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

    /** Taught buttons per model of controller: source to what it does (0 nothing). */
    private val taughtTables = HashMap<String, Map<Int, Int>>()

    /** A controller as teaching knows it: every controller of the same model gets the same buttons. */
    private fun padKey(device: InputDevice) = "${device.vendorId}:${device.productId}:${device.name}"

    private fun taught(device: InputDevice?): Map<Int, Int>? = device?.let { taughtTables[padKey(it)] }

    private fun loadTaught() {
        taughtTables.clear()
        val text = prefs?.getString(TEACH_KEY, null) ?: return
        runCatching {
            val o = JSONObject(text)
            for (k in o.keys()) {
                val m = o.optJSONObject(k) ?: continue
                val table = HashMap<Int, Int>()
                for (s in m.keys()) s.toIntOrNull()?.let { table[it] = m.optInt(s) }
                if (table.isNotEmpty()) taughtTables[k] = table
            }
        }
    }

    private fun saveTaught() {
        val o = JSONObject()
        for ((k, table) in taughtTables) {
            val m = JSONObject()
            for ((s, t) in table) m.put(s.toString(), t)
            o.put(k, m)
        }
        prefs?.edit()?.putString(TEACH_KEY, o.toString())?.apply()
    }

    /** The game controllers connected now (not the phone's own keys). */
    fun controllers(): List<InputDevice> =
        InputDevice.getDeviceIds().toList().mapNotNull { InputDevice.getDevice(it) }.filter { isPad(it) && !it.isVirtual }

    /** The controller to teach: the one in use, or the only one; null when it has to be picked by a button. */
    fun teachDevice(): InputDevice? {
        val all = controllers()
        return all.firstOrNull { it.id == deviceId } ?: all.singleOrNull()
    }

    /** What was taught to this controller (source to what it does). */
    fun teachTable(device: InputDevice): Map<Int, Int> = taughtTables[padKey(device)] ?: emptyMap()

    /** The sources this controller has without teaching (Android's own keys and axes that it reports). */
    fun knownSources(device: InputDevice): List<Int> {
        val has = runCatching { device.hasKeys(*KEYS) }.getOrNull()
        val keys = KEYS.filterIndexed { i, _ -> has == null || has.getOrElse(i) { true } }
        val axes = AXES.filter { s -> device.motionRanges.any { it.axis == axisOf(s) } }
        return keys + axes
    }

    /** Keeps what was taught (only what differs from Android's own; nothing left: it has its own buttons again). */
    fun saveTeach(device: InputDevice, table: Map<Int, Int>) {
        val kept = table.filter { (s, t) -> t != (untaught(device, s) ?: 0) }
        if (kept.isEmpty()) taughtTables.remove(padKey(device)) else taughtTables[padKey(device)] = HashMap(kept)
        saveTaught()
        reset()
    }

    /** A controller is connected that can be taught. */
    fun canTeach(): Boolean = controllers().isNotEmpty()

    /** The controller in use gets back the buttons it came with (when it was not taught: every controller connected). */
    fun resetTeach() {
        val connected = controllers()
        val inUse = connected.firstOrNull { it.id == deviceId }
        if (inUse != null && taughtTables.containsKey(padKey(inUse))) taughtTables.remove(padKey(inUse))
        else connected.forEach { taughtTables.remove(padKey(it)) }
        saveTaught()
        reset()
    }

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
