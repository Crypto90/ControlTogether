// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.content.SharedPreferences
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/**
 * The desktop's settings for a session (General › When a session ends and While streaming, Sound ›
 * Sound buffer, Controllers › Buttons and Touchpad from the D-pad, a controller's taught buttons),
 * kept with the app's other settings under the iOS app's keys, read where they act. `version` goes
 * up with every change: what uses them reads them again (MainActivity applies them at once).
 */
object PlaySettings {
    private var prefs: SharedPreferences? = null

    fun attach(context: Context) {
        if (prefs != null) return
        val p = context.applicationContext.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
        prefs = p
        moveEarlierKeys(p)
    }

    private fun int(key: String, default: Int) = prefs?.getInt(key, default) ?: default
    private fun bool(key: String, default: Boolean) = prefs?.getBoolean(key, default) ?: default
    private fun setInt(key: String, v: Int) { prefs?.edit()?.putInt(key, v)?.apply(); changed() }
    private fun setBool(key: String, v: Boolean) { prefs?.edit()?.putBoolean(key, v)?.apply(); changed() }

    /** Something changed: the session's parts read it again. */
    private val _version = MutableStateFlow(0)
    val version: StateFlow<Int> = _version
    private fun changed() { _version.value++ }
    /** Something of the session's screen was set elsewhere (the companion): it reads its settings again. */
    fun readAgain() = changed()

    // ---- General › When a session ends

    /** Closing the stream: one's own console when one leaves, and a guest's question where the host lets it decide. CLOSE_*. */
    var closing: Int
        get() = int("play_closing", CLOSE_ASK)
        set(v) = setInt("play_closing", v)
    /** When this device sleeps: CLOSE_REST or CLOSE_LEAVE_ON. */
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
    /** Stream menu on the controller: on, and its buttons (the desktop's numbering, up to four, 0 none). */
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

    /** A controller's taught buttons (Pads), by its kind ("vendor:product:name", the ids in hex); "" none. */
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

    private fun choicesText(v: List<Int>) = (v.map { it.coerceIn(0, 16) } + listOf(0, 0, 0, 0)).take(4).joinToString(",")

    private fun setChoices(key: String, v: List<Int>) {
        prefs?.edit()?.putString(key, choicesText(v))?.apply()
        changed()
    }

    /**
     * An earlier version of this app kept some of these under keys of its own: each moves over once
     * (where the new key is not set yet) and the old one goes.
     */
    private fun moveEarlierKeys(p: SharedPreferences) {
        val e = p.edit()
        var moved = false
        fun move(old: String, new: String, put: () -> Unit) {
            if (!p.contains(old)) return
            if (!p.contains(new)) runCatching { put() }
            e.remove(old)
            moved = true
        }
        fun list(old: String) = choicesText((p.getString(old, null) ?: "").split(',').map { it.trim().toIntOrNull() ?: 0 })
        move("close_action", "play_closing") { e.putInt("play_closing", p.getInt("close_action", CLOSE_ASK).coerceIn(0, 2)) }
        move("rejoin", "play_reconnect") { e.putBoolean("play_reconnect", p.getBoolean("rejoin", true)) }
        move("menu_on", "play_menu_combo") { e.putBoolean("play_menu_combo", p.getBoolean("menu_on", true)) }
        move("menu_buttons", "play_menu_buttons") { e.putString("play_menu_buttons", list("menu_buttons")) }
        move("buttons_by_position", "play_by_position") { e.putBoolean("play_by_position", p.getBoolean("buttons_by_position", false)) }
        move("dpad_touch", "play_dpad_touch") { e.putBoolean("play_dpad_touch", p.getBoolean("dpad_touch", true)) }
        move("dpad_touch_step", "play_dpad_step") { e.putInt("play_dpad_step", p.getInt("dpad_touch_step", 30).coerceIn(1, 1079)) }
        move("dpad_touch_buttons", "play_dpad_buttons") { e.putString("play_dpad_buttons", list("dpad_touch_buttons")) }
        if (moved) e.apply()
    }

    const val CLOSE_LEAVE_ON = 0
    const val CLOSE_REST = 1
    const val CLOSE_ASK = 2
}
