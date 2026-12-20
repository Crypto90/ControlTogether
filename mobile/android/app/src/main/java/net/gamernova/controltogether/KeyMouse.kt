// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.os.SystemClock
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent

/** Android's key codes as USB HID usages (what the core and hosts name keys by). */
object HidKeys {
    private val map: Map<Int, Int> = buildMap {
        for (i in 0 until 26) put(KeyEvent.KEYCODE_A + i, 0x04 + i)
        for (i in 1..9) put(KeyEvent.KEYCODE_1 + i - 1, 0x1E + i - 1)
        put(KeyEvent.KEYCODE_0, 0x27)
        put(KeyEvent.KEYCODE_ENTER, 0x28); put(KeyEvent.KEYCODE_NUMPAD_ENTER, 0x58)
        put(KeyEvent.KEYCODE_ESCAPE, 0x29); put(KeyEvent.KEYCODE_DEL, 0x2A); put(KeyEvent.KEYCODE_TAB, 0x2B)
        put(KeyEvent.KEYCODE_SPACE, 0x2C); put(KeyEvent.KEYCODE_MINUS, 0x2D); put(KeyEvent.KEYCODE_EQUALS, 0x2E)
        put(KeyEvent.KEYCODE_LEFT_BRACKET, 0x2F); put(KeyEvent.KEYCODE_RIGHT_BRACKET, 0x30); put(KeyEvent.KEYCODE_BACKSLASH, 0x31)
        put(KeyEvent.KEYCODE_SEMICOLON, 0x33); put(KeyEvent.KEYCODE_APOSTROPHE, 0x34); put(KeyEvent.KEYCODE_GRAVE, 0x35)
        put(KeyEvent.KEYCODE_COMMA, 0x36); put(KeyEvent.KEYCODE_PERIOD, 0x37); put(KeyEvent.KEYCODE_SLASH, 0x38)
        put(KeyEvent.KEYCODE_CAPS_LOCK, 0x39)
        for (i in 0 until 12) put(KeyEvent.KEYCODE_F1 + i, 0x3A + i)
        for (i in 0 until 12) put(326 + i, 0x68 + i) // F13 to F24: KEYCODE_F13 and on, from Android 16
        put(KeyEvent.KEYCODE_INSERT, 0x49); put(KeyEvent.KEYCODE_MOVE_HOME, 0x4A); put(KeyEvent.KEYCODE_PAGE_UP, 0x4B)
        put(KeyEvent.KEYCODE_FORWARD_DEL, 0x4C); put(KeyEvent.KEYCODE_MOVE_END, 0x4D); put(KeyEvent.KEYCODE_PAGE_DOWN, 0x4E)
        put(KeyEvent.KEYCODE_DPAD_RIGHT, 0x4F); put(KeyEvent.KEYCODE_DPAD_LEFT, 0x50)
        put(KeyEvent.KEYCODE_DPAD_DOWN, 0x51); put(KeyEvent.KEYCODE_DPAD_UP, 0x52)
        put(KeyEvent.KEYCODE_CTRL_LEFT, 0xE0); put(KeyEvent.KEYCODE_SHIFT_LEFT, 0xE1); put(KeyEvent.KEYCODE_ALT_LEFT, 0xE2)
        put(KeyEvent.KEYCODE_META_LEFT, 0xE3); put(KeyEvent.KEYCODE_CTRL_RIGHT, 0xE4); put(KeyEvent.KEYCODE_SHIFT_RIGHT, 0xE5)
        put(KeyEvent.KEYCODE_ALT_RIGHT, 0xE6); put(KeyEvent.KEYCODE_META_RIGHT, 0xE7)
    }

    fun of(keyCode: Int): Int = map[keyCode] ?: 0

    // ---- A key of the app's own that the player chooses (the clips'): its modifiers and its usage in one number

    const val CTRL = 0x100
    const val SHIFT = 0x200
    const val ALT = 0x400
    const val META = 0x800

    /** What was pressed, or 0 where it cannot be one: a letter or a digit needs Ctrl, Alt or Meta, F1 to F24 nothing. */
    fun shortcut(e: KeyEvent): Int {
        // Before Android 16 F13 to F24 have no key code of their own, only the keyboard's (a Stream Deck's, a macro pad's)
        val usage = if (e.keyCode == KeyEvent.KEYCODE_UNKNOWN && e.scanCode in 183..194) 0x68 + e.scanCode - 183 else of(e.keyCode)
        val mods = (if (e.isCtrlPressed) CTRL else 0) or (if (e.isShiftPressed) SHIFT else 0) or
            (if (e.isAltPressed) ALT else 0) or (if (e.isMetaPressed) META else 0)
        return when (usage) {
            in 0x3A..0x45, in 0x68..0x73 -> mods or usage
            in 0x04..0x27 -> if (mods and SHIFT.inv() != 0) mods or usage else 0
            else -> 0
        }
    }

    /** "Ctrl+K", "F13"; "" for none. */
    fun shortcutText(key: Int): String {
        val name = when (val u = key and 0xFF) {
            in 0x04..0x1D -> ('A' + (u - 0x04)).toString()
            in 0x1E..0x26 -> ('1' + (u - 0x1E)).toString()
            0x27 -> "0"
            in 0x3A..0x45 -> "F${u - 0x39}"
            in 0x68..0x73 -> "F${u - 0x68 + 13}"
            else -> return ""
        }
        return (if (key and CTRL != 0) "Ctrl+" else "") + (if (key and ALT != 0) "Alt+" else "") +
            (if (key and SHIFT != 0) "Shift+" else "") + (if (key and META != 0) "Meta+" else "") + name
    }

    /** What the app has this key for already, in words, or "" (MainActivity.shortcut). */
    fun shortcutUse(key: Int): String = when (key) {
        CTRL or 0x12 -> "the stream menu"
        CTRL or 0x17 -> "the chat"
        CTRL or SHIFT or 0x16 -> "the stream statistics"
        else -> ""
    }

    /** A keyboard is there. */
    fun keyboardThere(): Boolean = android.view.InputDevice.getDeviceIds().any { isKeyboard(android.view.InputDevice.getDevice(it)) }

    /** A typed character as the keys that make it: its usage and whether Shift is held (US layout). */
    fun ofChar(c: Char): Pair<Int, Boolean>? = when (c) {
        in 'a'..'z' -> (0x04 + (c - 'a')) to false
        in 'A'..'Z' -> (0x04 + (c - 'A')) to true
        in '1'..'9' -> (0x1E + (c - '1')) to false
        '0' -> 0x27 to false
        ' ' -> 0x2C to false
        '\n' -> 0x28 to false
        '-' -> 0x2D to false; '_' -> 0x2D to true
        '=' -> 0x2E to false; '+' -> 0x2E to true
        '.' -> 0x37 to false; '>' -> 0x37 to true
        ',' -> 0x36 to false; '<' -> 0x36 to true
        '/' -> 0x38 to false; '?' -> 0x38 to true
        ';' -> 0x33 to false; ':' -> 0x33 to true
        '\'' -> 0x34 to false; '"' -> 0x34 to true
        '!' -> 0x1E to true; '@' -> 0x1F to true; '#' -> 0x20 to true; '$' -> 0x21 to true; '%' -> 0x22 to true
        '^' -> 0x23 to true; '&' -> 0x24 to true; '*' -> 0x25 to true; '(' -> 0x26 to true; ')' -> 0x27 to true
        else -> null
    }

    /** A real keyboard (letters), not a TV remote or a controller's buttons. */
    fun isKeyboard(device: InputDevice?): Boolean {
        device ?: return false
        if ((device.sources and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD) return false
        return (device.sources and InputDevice.SOURCE_KEYBOARD) == InputDevice.SOURCE_KEYBOARD &&
            device.keyboardType == InputDevice.KEYBOARD_TYPE_ALPHABETIC
    }
}

/**
 * The keyboard and the mouse as a controller (the desktop's converter in the core), and what is
 * held for the host's own computer where it lets this player.
 */
class KeyMouse {
    private val keypad = Native.keypadNew()
    /** The mouse aims (moves the stick): its pointer is caught. */
    var aiming = false
        private set
    private val held = LinkedHashSet<Int>()
    private var buttons = 0

    fun now() = SystemClock.uptimeMillis()

    /** A key: true when it is taken (bound, or held for the host's computer when `raw`). */
    fun key(e: KeyEvent, raw: Boolean): Boolean {
        val usage = HidKeys.of(e.keyCode)
        if (usage == 0 || e.repeatCount > 0 && e.action == KeyEvent.ACTION_DOWN) return usage != 0
        val down = e.action == KeyEvent.ACTION_DOWN
        if (raw) {
            if (down) held.add(usage) else held.remove(usage)
            return true
        }
        return when (Native.keypadPress(keypad, usage, down)) {
            Native.KEYPAD_CATCH -> { aiming = !aiming; true }
            Native.KEYPAD_BOUND -> true
            else -> false
        }
    }

    /** A mouse button (1 left, 2 right, 3 middle, 4 back, 5 forward). */
    fun button(n: Int, down: Boolean, raw: Boolean) {
        val bit = when (n) { 1 -> 1; 2 -> 2; 3 -> 4; else -> 0 }
        if (raw) {
            buttons = if (down) buttons or bit else buttons and bit.inv()
            return
        }
        Native.keypadPress(keypad, Native.KEYPAD_MOUSE + n, down)
    }

    fun move(dx: Float, dy: Float) = Native.keypadMove(keypad, dx, dy, now())
    fun wheel(notches: Int) = Native.keypadWheel(keypad, notches, now())

    /** The controller as the keys and the mouse make it, and whether it still changes by itself. */
    fun state(): Pair<PadState, Boolean> {
        val v = Native.keypadState(keypad, now())
        return PadState(v[0], v[1], v[2], v[3], v[4], v[5], v[6]) to (v[7] != 0)
    }

    val rawButtons: Int get() = buttons
    val rawKeys: ByteArray get() = held.take(16).map { it.toByte() }.toByteArray()

    /** Settings › Keyboard & mouse: the keyboard plays as a controller (off: its keys do nothing in a game). */
    var keyboardOn = true
        private set
    /** Keyboard & mouse's "Mouse as touchpad": dragging on the picture swipes on the touchpad, another button presses it. */
    var mouseTouch = true
        private set

    /**
     * What the keys page set (its {type:'keys'} message, kept as keys_json): each function's keys
     * and mouse buttons, how the mouse aims. Empty: the core's own layout, as before anything is set.
     */
    fun applyKeys(json: String) {
        val m = runCatching { org.json.JSONObject(json) }.getOrNull() ?: return
        keyboardOn = m.optBoolean("keyboard", true)
        mouseTouch = m.optBoolean("mouseTouch", true)
        val hid = m.optJSONArray("hid") ?: return
        GuestNative.keypadUnbindAll(keypad)
        for (i in 0 until hid.length()) {
            val pair = hid.optJSONArray(i) ?: continue
            val input = pair.optLong(1)
            if (pair.length() >= 2 && input > 0) GuestNative.keypadBind(keypad, pair.optInt(0), input.toInt())
        }
        val o = m.optJSONObject("options") ?: return
        val c = o.optJSONArray("curve")
        val curve = if (c != null && c.length() == 4) DoubleArray(4) { c.optDouble(it, 0.2 * (it + 1)) } else doubleArrayOf(0.2, 0.4, 0.6, 0.8)
        GuestNative.keypadOptions(
            keypad,
            rightStick = o.optBoolean("rightStick", true),
            sensX = o.optDouble("sensX", 1.0),
            sensY = o.optDouble("sensY", 1.0),
            curve = curve,
            deadZone = o.optDouble("deadZone", 0.12),
            smoothingMs = o.optInt("smoothingMs", 24),
            aimFactor = o.optDouble("aimFactor", 0.6),
            aimButton = when (o.optString("aimButton", "l2")) { "l2" -> 0; "l1" -> 1; else -> 2 },
            invertY = o.optBoolean("invertY", false),
            walk = o.optDouble("walk", 0.5),
        )
        Native.keypadAim(keypad, o.optBoolean("aim", true))
    }

    fun releaseAll() {
        Native.keypadReleaseAll(keypad)
        held.clear()
        buttons = 0
    }

    fun close() = Native.keypadFree(keypad)
}

/** A mouse's buttons from a captured pointer's event, as 1..5 that changed. */
fun mouseButtonsOf(e: MotionEvent): Int =
    (if (e.isButtonPressed(MotionEvent.BUTTON_PRIMARY)) 1 else 0) or
        (if (e.isButtonPressed(MotionEvent.BUTTON_SECONDARY)) 2 else 0) or
        (if (e.isButtonPressed(MotionEvent.BUTTON_TERTIARY)) 4 else 0) or
        (if (e.isButtonPressed(MotionEvent.BUTTON_BACK)) 8 else 0) or
        (if (e.isButtonPressed(MotionEvent.BUTTON_FORWARD)) 16 else 0)
