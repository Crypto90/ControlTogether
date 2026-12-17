// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.content.Intent
import android.content.SharedPreferences
import android.util.Base64
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/**
 * Setting sets, as the desktop's (Settings › Setting sets): complete sets of settings, each with its
 * own consoles, game computers, PSN sign-in, name and picture, for example one for each person who
 * uses this device. The set in use lives in the app's settings as ever; the others wait as a copy
 * here. "Take your settings along" saves the set in use in a file another device opens.
 *
 * What belongs to this installation stays with it whatever the set: who it is to hosts and to the
 * looks server, what it bought, whether the intro film was seen.
 */
class Sets(private val context: Context) {
    private val main = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    private val store = context.getSharedPreferences("controltogether_sets", Context.MODE_PRIVATE)
    private val avatar = File(context.filesDir, "avatar.jpg")

    /** The set in use: "" is the first one, Default. */
    val current: String get() = store.getString("current", "") ?: ""

    /** Every set's name, Default ("") first, then by name. */
    fun names(): List<String> {
        val others = runCatching { JSONArray(store.getString("names", "[]")) }.getOrDefault(JSONArray())
        val list = (0 until others.length()).map { others.optString(it) }.filter { it.isNotEmpty() }.toMutableSet()
        if (current.isNotEmpty()) list.add(current)
        return listOf("") + list.sortedBy { it.lowercase() }
    }

    /** What a set holds, in short: its consoles and game computers, PSN, streamer mode. */
    fun summary(name: String): Summary {
        val values = if (name == current) snapshot() else runCatching { JSONObject(store.getString("set:$name", "{}") ?: "{}") }.getOrDefault(JSONObject())
        fun text(key: String) = values.optJSONObject(key)?.optString("v").orEmpty()
        val consoles = runCatching { JSONArray(text("consoles").ifEmpty { "[]" }).length() }.getOrDefault(0) +
            runCatching { JSONArray(text("game_computers").ifEmpty { "[]" }).length() }.getOrDefault(0)
        return Summary(consoles, text("psn_refresh_token").isNotEmpty(), values.optJSONObject("streamer_mode")?.optBoolean("v") == true)
    }

    data class Summary(val consoles: Int, val psn: Boolean, val streamer: Boolean)

    /** Why `name` cannot be a new set's (or a set's new) name, or null. */
    fun problem(name: String, except: String? = null): String? {
        val n = name.trim()
        return when {
            n.isEmpty() -> "A set needs a name."
            n.equals("Default", ignoreCase = true) -> "There is a set with this name already."
            names().any { it.equals(n, ignoreCase = true) && it != except } -> "There is a set with this name already."
            n.length > 40 -> "That name is too long."
            else -> null
        }
    }

    /** A new set with the usual settings, in use from now on (the app starts again). */
    fun create(name: String) {
        val n = name.trim()
        if (problem(n) != null) return
        park()
        clear()
        avatar.delete()
        use(n)
    }

    /** Another set in use (the app starts again). */
    fun switchTo(name: String) {
        if (name == current) return
        park()
        clear()
        restore(runCatching { JSONObject(store.getString("set:$name", "{}") ?: "{}") }.getOrDefault(JSONObject()))
        store.edit().remove("set:$name").apply()
        use(name)
    }

    fun rename(from: String, to: String): Boolean {
        val n = to.trim()
        if (from.isEmpty() || problem(n, except = from) != null) return false
        val e = store.edit()
        if (from == current) e.putString("current", n)
        else e.putString("set:$n", store.getString("set:$from", "{}")).remove("set:$from")
        e.putString("names", JSONArray(names().filter { it.isNotEmpty() && it != from } + n).toString()).apply()
        return true
    }

    /** Only one that is not in use; its settings, consoles and PSN sign-in go with it. */
    fun delete(name: String) {
        if (name.isEmpty() || name == current) return
        store.edit().remove("set:$name").putString("names", JSONArray(names().filter { it.isNotEmpty() && it != name }).toString()).apply()
    }

    /** The set in use as a file's text, for another device (Take your settings along). */
    fun export(): String = JSONObject()
        .put("app", "ControlTogether")
        .put("kind", "settings")
        .put("version", 1)
        .put("platform", "android")
        .put("set", current.ifEmpty { "Default" })
        .put("values", snapshot())
        .toString(1)

    /** A file saved by Take your settings along, into the set in use (the app starts again); else why not. */
    fun import(text: String): String? {
        val o = runCatching { JSONObject(text) }.getOrNull()
        if (o == null || o.optString("app") != "ControlTogether" || o.optString("kind") != "settings")
            return "This is no settings file of ControlTogether."
        if (o.optInt("version") > 1)
            return "This file comes from a newer version of the app. Update this one first."
        val values = o.optJSONObject("values") ?: return "This settings file is empty."
        // From an iPhone or iPad: the settings both apps keep the same way, and the picture
        val same = o.optString("platform", "android") == "android"
        if (same) clear()
        else for (k in values.keys().asSequence().toList()) if (!common(k) && k != AVATAR) values.remove(k)
        avatar.delete()
        restore(values)
        return null
    }

    /** Starts the app again with what the settings say now (nothing else may hold the old ones). */
    fun restartApp() {
        val i = context.packageManager.getLaunchIntentForPackage(context.packageName) ?: return
        context.startActivity(i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TASK))
        Runtime.getRuntime().exit(0)
    }

    // ---------------------------------------------------------------- the copies

    private fun mine(key: String) = key !in INSTALLATION

    /** The settings in use as JSON, each value with its kind; the picture too. */
    private fun snapshot(): JSONObject {
        val o = JSONObject()
        for ((k, v) in main.all) {
            if (!mine(k) || v == null) continue
            o.put(k, when (v) {
                is Boolean -> JSONObject().put("t", "b").put("v", v)
                is Int -> JSONObject().put("t", "i").put("v", v)
                is Long -> JSONObject().put("t", "l").put("v", v)
                is Float -> JSONObject().put("t", "f").put("v", v.toDouble())
                is Set<*> -> JSONObject().put("t", "ss").put("v", JSONArray(v.map { it.toString() }))
                else -> JSONObject().put("t", "s").put("v", v.toString())
            })
        }
        if (avatar.exists()) o.put(AVATAR, JSONObject().put("t", "s").put("v", Base64.encodeToString(avatar.readBytes(), Base64.NO_WRAP)))
        return o
    }

    private fun restore(values: JSONObject) {
        val e: SharedPreferences.Editor = main.edit()
        for (k in values.keys()) {
            val item = values.optJSONObject(k) ?: continue
            if (k == AVATAR) {
                runCatching { avatar.writeBytes(Base64.decode(item.optString("v"), Base64.NO_WRAP)) }
                continue
            }
            if (!mine(k)) continue
            when (item.optString("t")) {
                "b" -> e.putBoolean(k, item.optBoolean("v"))
                "i" -> e.putInt(k, item.optInt("v"))
                "l" -> e.putLong(k, item.optLong("v"))
                "f" -> e.putFloat(k, item.optDouble("v").toFloat())
                "ss" -> e.putStringSet(k, item.optJSONArray("v")?.let { a -> (0 until a.length()).map { a.optString(it) }.toSet() } ?: emptySet())
                else -> e.putString(k, item.optString("v"))
            }
        }
        e.commit()
    }

    /** The set in use waits as a copy. */
    private fun park() {
        store.edit().putString("set:$current", snapshot().toString())
            .putString("names", JSONArray(names().filter { it.isNotEmpty() }).toString()).commit()
    }

    private fun clear() {
        val e = main.edit()
        main.all.keys.filter { mine(it) }.forEach { e.remove(it) }
        e.commit()
    }

    private fun use(name: String) {
        store.edit().putString("current", name).putString("names", JSONArray((names().filter { it.isNotEmpty() } + name).distinct().filter { it.isNotEmpty() }).toString()).commit()
        // The intro film is the installation's: never again for a new set
        main.edit().putString("intro", "seen").commit()
    }

    companion object {
        private const val AVATAR = "__avatar"
        /**
         * Who this installation is to hosts and the looks server, what it bought, the film seen, when the card
         * after a good session last showed: not a set's. When the supporter's proof was fetched goes with the
         * proofs: in a settings file another device would take it for its own and wait hours for a proof it does not have.
         */
        val INSTALLATION = setOf("player_id", "owner_token", "installation_seed", "proofs", "supporter_proof_at", "supporter_proof_for", "intro",
            "support_notice_shown")
        /** Settings both apps keep under the same names: what a file from the other kind of device brings. */
        val COMMON = setOf(
            "name", "vol_game", "vol_voice", "vol_music", "meet", "stun", "rumble_level", "stats_level", "stats_items", "look_kind",
            "look_colour", "look_colour_ds4", "look_colour_xb", "look_shape", "supporter_key", "meet_server", "rooms_server",
            "rooms_server_kept", "page_server", "streamer_mode", "notify_words", "weak_wifi", "controller_only", "log_sanitize",
            "log_verbose", "device_height", "device_fps", "device_kbps", "host_web", "voice_clean",
            // The session settings (PlaySettings.kt)
            "play_closing", "play_when_locked", "play_reconnect", "play_no_picture", "play_no_sound", "play_menu_combo",
            "play_menu_buttons", "play_sound_buffer", "play_by_position", "play_background", "play_dpad_touch", "play_dpad_step",
            "play_dpad_buttons",
            // A guest's choices and the picture (Keep; picture_zoom not: a Float here, a Double there)
            "voice_on", "voice_start_muted", "music_duck", "music_muted", "cam_facing", "cam_size", "cam_on_start", "show_cams",
            "no_streams", "picture_fit", "keys_json", "lobby",
            // The others' controller presses (Sound & Wi-Fi)
            "press_sounds", "press_volume",
            // Hosting: who controls, each guest's statistics, the room link (HostKeep)
            "turn_policy", "turn_may_pass", "turn_minutes", "turn_host_takes", "turn_skip_absent", "guests_switch_modes",
            "stream_stats_guests", "guest_stats_items", "room_link_name", "room_link_spelling",
            // Settings › Picture › Rendering and Your screen (Rendering.kt); the custom renderer settings: common()
            "render_preset", "render_vsync", "render_frame_queue", "render_smooth", "render_mixer", "render_target_prim",
            "render_target_trc", "render_target_peak", "render_target_contrast",
        )

        /** One of COMMON, or a custom renderer setting ("placebo.<option>", text on both). */
        fun common(key: String) = key in COMMON || key.startsWith("placebo.")
    }
}
