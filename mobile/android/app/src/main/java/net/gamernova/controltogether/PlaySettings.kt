// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.content.SharedPreferences
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/**
 * The shared core's part of the session settings (mobile/core/include/ctplay.h,
 * src/main/cpp/jni_play.cpp). A controller as 13 ints: buttons, l2, r2, lx, ly, rx, ry, then two
 * fingers on the touchpad as id (0 none, else the finger's id + 1), x (0..1920), y (0..1079).
 */
object PlayNative {
    init {
        System.loadLibrary("controltogether")
    }

    /** The controller with its touchpad's fingers, to whatever the handle plays (a friend's session, one's console or game computer). */
    external fun setPad(handle: Long, pad: IntArray)

    // ---- Touchpad from the D-pad
    external fun dpadNew(): Long
    external fun dpadFree(t: Long)
    external fun dpadSetup(t: Long, on: Boolean, step: Int, buttons: Int)
    external fun dpadReset(t: Long)
    external fun dpadSwiping(t: Long): Boolean
    /** The pad changed in place into what goes to the game; true while it changes by itself (again in 10 ms). */
    external fun dpadApply(t: Long, pad: IntArray, now: Long): Boolean

    // ---- Voice: the tests
    /** How loud, 0..100 (-60..0 dBFS), as the desktop's Microphone test shows it. */
    external fun micLevel(pcm: ShortArray, count: Int): Int
    /** The voice chat's mark on that scale: from here on friends hear you. */
    external fun micGate(): Int
    /** The Speaker test's chime: 48 kHz stereo, interleaved; left, then right from CHIME_RIGHT_MS, then both from CHIME_BOTH_MS. */
    external fun chime(): ShortArray

    /** Closing the stream with Rest mode, as a guest: the handle's free() asks the host to put its console to rest. */
    external fun restOnLeave(handle: Long)

    const val CHIME_RIGHT_MS = 850
    const val CHIME_BOTH_MS = 1700
    const val CHIME_MS = 3200
}

/**
 * The desktop's settings for a session (General, Sound, Voice and Controllers) that the phone app
 * had not: kept with the app's other settings, read where they act.
 */
object PlaySettings {
    private var prefs: SharedPreferences? = null

    fun attach(context: Context) {
        if (prefs == null) prefs = context.applicationContext.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    }

    private fun int(key: String, default: Int) = prefs?.getInt(key, default) ?: default
    private fun bool(key: String, default: Boolean) = prefs?.getBoolean(key, default) ?: default
    private fun setInt(key: String, v: Int) { prefs?.edit()?.putInt(key, v)?.apply(); changed() }
    private fun setBool(key: String, v: Boolean) { prefs?.edit()?.putBoolean(key, v)?.apply(); changed() }

    /** Something changed: the session's parts read it again. */
    private val _version = MutableStateFlow(0)
    val version: StateFlow<Int> = _version
    private fun changed() { _version.value++ }

    // ---- General › When a session ends

    /** Closing the stream: what happens to one's own console when one leaves. CLOSE_*. */
    var closing: Int
        get() = int("play_closing", CLOSE_ASK)
        set(v) = setInt("play_closing", v)
    /** When this device locks: CLOSE_REST or CLOSE_LEAVE_ON. */
    var whenLocked: Int
        get() = int("play_when_locked", CLOSE_LEAVE_ON)
        set(v) = setInt("play_when_locked", v)
    /** Reconnect by itself: to one's own console, or as a guest to the host. */
    var reconnect: Boolean
        get() = bool("play_reconnect", true)
        set(v) = setBool("play_reconnect", v)

    // ---- General › While streaming

    /** On this device: no picture, no sound (the console's or game computer's; friends still get both). */
    var noPicture: Boolean
        get() = bool("play_no_picture", false)
        set(v) = setBool("play_no_picture", v)
    var noSound: Boolean
        get() = bool("play_no_sound", false)
        set(v) = setBool("play_no_sound", v)
    /** Stream menu on the controller: on, and its buttons (button choices, 0 none). */
    var menuCombo: Boolean
        get() = bool("play_menu_combo", true)
        set(v) = setBool("play_menu_combo", v)
    var menuButtons: List<Int>
        get() = choices("play_menu_buttons", listOf(9, 10, 11, 12))
        set(v) = setChoices("play_menu_buttons", v)

    // ---- Sound

    /** Sound buffer, 10..100 ms (the desktop's default 50): the game's sound waits for this much. */
    var soundBufferMs: Int
        get() = int("play_sound_buffer", 50).coerceIn(10, 100)
        set(v) = setInt("play_sound_buffer", v.coerceIn(10, 100))

    // ---- Controllers

    /** Buttons by position: by where they sit, not their label (Nintendo-style layouts). */
    var byPosition: Boolean
        get() = bool("play_by_position", false)
        set(v) = setBool("play_by_position", v)
    /** Also when another window is in front: the controller keeps playing. */
    var background: Boolean
        get() = bool("play_background", true)
        set(v) = setBool("play_background", v)
    /** Touchpad from the D-pad: on, the step (1..1079, shown as / 100 mm), the buttons that switch. */
    var dpadTouch: Boolean
        get() = bool("play_dpad_touch", true)
        set(v) = setBool("play_dpad_touch", v)
    var dpadStep: Int
        get() = int("play_dpad_step", 30).coerceIn(1, 1079)
        set(v) = setInt("play_dpad_step", v.coerceIn(1, 1079))
    var dpadButtons: List<Int>
        get() = choices("play_dpad_buttons", listOf(9, 10, 7, 0))
        set(v) = setChoices("play_dpad_buttons", v)

    /** A controller's taught buttons (PadMaps), by its kind ("vendor:product:name"); "" none. */
    fun mapping(id: String): String = prefs?.getString("play_padmap_$id", "") ?: ""
    fun setMapping(id: String, text: String) {
        prefs?.edit()?.apply { if (text.isEmpty()) remove("play_padmap_$id") else putString("play_padmap_$id", text) }?.apply()
        changed()
    }

    private fun choices(key: String, default: List<Int>): List<Int> {
        val text = prefs?.getString(key, null) ?: return default
        val list = text.split(',').mapNotNull { it.trim().toIntOrNull()?.coerceIn(0, 16) }
        return if (list.size == 4) list else default
    }

    private fun setChoices(key: String, v: List<Int>) {
        prefs?.edit()?.putString(key, (v + listOf(0, 0, 0, 0)).take(4).joinToString(","))?.apply()
        changed()
    }

    const val CLOSE_LEAVE_ON = 0
    const val CLOSE_REST = 1
    const val CLOSE_ASK = 2
}

/** The desktop's button choices (General › Stream menu on the controller, Controllers › Touchpad from the D-pad). */
object ButtonChoices {
    /** 0 is none; choice i is the button bit 1 shl (i - 1) (Native's, the console's). */
    val names = listOf("None", "Cross", "Circle", "Square", "Triangle", "D-pad left", "D-pad right", "D-pad up", "D-pad down",
        "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS")
    /** The same on a key cap. */
    val caps = listOf("", "✕", "○", "□", "△", "←", "→", "↑", "↓", "L1", "R1", "L3", "R3", "Options", "Create", "Touchpad", "PS")

    fun bits(choices: List<Int>): Int = choices.filter { it in 1..16 }.fold(0) { a, c -> a or (1 shl (c - 1)) }
}

/** Opening the session's menu from the controller (Stream menu on the controller): each ask once. */
object StreamMenu {
    private val _asked = MutableStateFlow(0)
    val asked: StateFlow<Int> = _asked
    fun ask() { _asked.value++ }

    /** The controller's Mic button (a taught one): the microphone of the session on or off. */
    private val _mic = MutableStateFlow(0)
    val mic: StateFlow<Int> = _mic
    fun micButton() { _mic.value++ }
}

/**
 * The controller on its way to the game, as the desktop's stream does it: the stream menu's buttons
 * (all held, then one let go: the menu opens, the buttons still reach the game) and Touchpad from the
 * D-pad (the core's ct_dpad_touch). Also when another window is in front: off, nothing is pressed
 * while the app is not the one in front.
 */
class PlayInput {
    private val dpad = PlayNative.dpadNew()
    private var lastButtons = 0
    private var setupSeen = -1
    /** The D-pad's finger moves by itself: ask again in 10 ms. */
    var busy = false
        private set

    fun reset() {
        PlayNative.dpadReset(dpad)
        lastButtons = 0
        busy = false
    }

    fun release() = PlayNative.dpadFree(dpad)

    /**
     * What goes to the game (13 ints) for the controller held now. toGame false: the stream menu is
     * open and takes the controller (the game gets nothing, its buttons still close the menu).
     */
    fun process(p: PadState, now: Long, inFront: Boolean, toGame: Boolean = true): IntArray {
        val v = PlaySettings.version.value
        if (v != setupSeen) {
            setupSeen = v
            PlayNative.dpadSetup(dpad, PlaySettings.dpadTouch, PlaySettings.dpadStep, ButtonChoices.bits(PlaySettings.dpadButtons))
        }
        val held = if (inFront || PlaySettings.background) p else PadState()
        if (PlaySettings.menuCombo) {
            val combo = ButtonChoices.bits(PlaySettings.menuButtons)
            if (combo != 0 && (lastButtons and combo) == combo && (held.buttons and combo) != combo) StreamMenu.ask()
        }
        lastButtons = held.buttons
        val g = if (toGame) held else PadState()
        val pad = intArrayOf(g.buttons, g.l2, g.r2, g.lx, g.ly, g.rx, g.ry, 0, 0, 0, 0, 0, 0)
        busy = PlayNative.dpadApply(dpad, pad, now)
        return pad
    }
}
