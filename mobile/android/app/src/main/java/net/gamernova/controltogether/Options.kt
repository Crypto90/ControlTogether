// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/**
 * The settings after the desktop's Network › Servers, General, Sound & Wi-Fi's weak connection and
 * cleaner voice, Updates & logs, and This device's quality: kept with the others (the
 * "controltogether" preferences, so that a setting set holds them too).
 */
class Options(context: Context) {
    private val prefs = context.applicationContext.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    // ---- Network & invites › Servers: "" the project's own, or one's own address (kept while switched off)

    var meetServer: String
        get() = prefs.getString("meet_server", "") ?: ""
        set(v) = prefs.edit().putString("meet_server", v.trim()).apply()
    /** The list of public rooms: "" the project's, "off", or one's own. */
    var roomsServer: String
        get() = prefs.getString("rooms_server", "") ?: ""
        set(v) = prefs.edit().putString("rooms_server", v.trim()).apply()
    /** One's own list while the list is switched off, so that it comes back with it. */
    var roomsServerKept: String
        get() = prefs.getString("rooms_server_kept", "") ?: ""
        set(v) = prefs.edit().putString("rooms_server_kept", v.trim()).apply()
    var pageServer: String
        get() = prefs.getString("page_server", "") ?: ""
        set(v) = prefs.edit().putString("page_server", v.trim()).apply()

    /** The list of public rooms' address now: "" when switched off, null when one's own is no address. */
    val roomsUrl: String? get() = SettingsNative.serverUrl(SettingsNative.SERVER_ROOMS, roomsServer)

    // ---- General

    /** Hides invites, room codes and addresses while the screen is seen by others (Streamer, for the UI). */
    var streamerMode: Boolean
        get() = prefs.getBoolean("streamer_mode", false)
        set(v) {
            prefs.edit().putBoolean("streamer_mode", v).apply()
            Streamer.on = v
        }
    /** Friends' notifications show what was written (off: who wrote, not what), as the desktop's. */
    var notifyWords: Boolean
        get() = prefs.getBoolean("notify_words", false)
        set(v) = prefs.edit().putBoolean("notify_words", v).apply()
    /** "With my controller only": no picture or sound, I sit in front of the same TV. */
    var controllerOnly: Boolean
        get() = prefs.getBoolean("controller_only", false)
        set(v) = prefs.edit().putBoolean("controller_only", v).apply()

    // ---- Sound & Wi-Fi

    /**
     * Warn about weak Wi-Fi when more than this share of packets gets lost (0..100 %) and the picture
     * suffers from it, as the desktop's: the core decides ("weak" in Native.stats), told at once.
     */
    var weakWifi: Int
        get() = prefs.getInt("weak_wifi", 3)
        set(v) {
            prefs.edit().putInt("weak_wifi", v.coerceIn(0, 100)).apply()
            Native.setWeakWarning(v.coerceIn(0, 100))
        }
    /** Cleaner voice: Remove noise and echo, then Noise and Echo (Android's suppressor and canceller), all on at first. */
    var voiceClean: Boolean
        get() = prefs.getBoolean("voice_clean", true)
        set(v) = prefs.edit().putBoolean("voice_clean", v).apply()
    var voiceNoise: Boolean
        get() = prefs.getBoolean("voice_noise", true)
        set(v) = prefs.edit().putBoolean("voice_noise", v).apply()
    var voiceEcho: Boolean
        get() = prefs.getBoolean("voice_echo", true)
        set(v) = prefs.edit().putBoolean("voice_echo", v).apply()

    // ---- Updates & logs

    var logSanitize: Boolean
        get() = prefs.getBoolean("log_sanitize", true)
        set(v) = prefs.edit().putBoolean("log_sanitize", v).apply()
    var logVerbose: Boolean
        get() = prefs.getBoolean("log_verbose", false)
        set(v) {
            prefs.edit().putBoolean("log_verbose", v).apply()
            AppLog.verbose = v
        }

    // ---- This device: what friends get of this device's screen

    /** The picture's height, as the desktop's This computer: 720, 1080, 1440 or 2160 (the screen's own shape, never more than it has). */
    var deviceHeight: Int
        get() = prefs.getInt("device_height", 1080)
        set(v) = prefs.edit().putInt("device_height", v).apply()
    var deviceFps: Int
        get() = prefs.getInt("device_fps", 60)
        set(v) = prefs.edit().putInt("device_fps", v).apply()
    /** kbit/s for each friend: 0 Auto (by the picture), else Fixed, 1 to 100 Mbit/s. */
    var deviceKbps: Int
        get() = prefs.getInt("device_kbps", 0)
        set(v) = prefs.edit().putInt("device_kbps", v.coerceIn(0, 100_000)).apply()
    /** Whose sound friends hear: "" what the apps play, "none", or one app's package (the room panel's Sound). */
    var deviceSound: String
        get() = prefs.getString("device_sound", "") ?: ""
        set(v) = prefs.edit().putString("device_sound", v).apply()

    companion object {
        /** At the app's start: what the screens and the microphone read without a context. */
        fun start(context: Context) {
            val o = Options(context)
            Streamer.on = o.streamerMode
            AppLog.verbose = o.logVerbose
            VoiceClean.app = context.applicationContext
            // "Weak connection" over the picture: the core decides with this share (Native.stats' "weak")
            Native.setWeakWarning(o.weakWifi)
        }
    }
}

/** The voice chat's microphone (MicIn): Android's noise suppressor and echo canceller, as Settings › Cleaner voice says. */
object VoiceClean {
    fun noise(context: Context?) = context == null || Options(context).let { it.voiceClean && it.voiceNoise }
    fun echo(context: Context?) = context == null || Options(context).let { it.voiceClean && it.voiceEcho }
    /** The app's context, for MicIn, which has none of its own. */
    @Volatile var app: Context? = null
}

/** Streamer mode as the screens read it: they hide invites, room codes and addresses while it is on. */
object Streamer {
    var on by mutableStateOf(false)

    /** A secret as shown in streamer mode: its kind stays readable, the rest is dots. */
    fun hide(text: String): String {
        if (!on || text.isEmpty()) return text
        val scheme = text.indexOf("://")
        return (if (scheme in 1..24) text.substring(0, scheme + 3) else "") + "••••••••••••"
    }

    /** A room code (twelve digits) in streamer mode. */
    fun hideCode(code: String): String = if (on && code.isNotEmpty()) "•••• •••• ••••" else code
}

/**
 * What This device sends, as the desktop's This computer (gui/src/pcsource.cpp): the height chosen,
 * in the screen's own shape and never more than it has, and the bit rate, Auto by the picture
 * (PcSource::BitrateFor: 15 Mbit/s for 1080p at 60, 4 to 40) or Fixed.
 */
data class DevicePicture(val width: Int, val height: Int, val fps: Int, val kbps: Int, val auto: Boolean) {
    val mbps: Int get() = Math.round(kbps / 1000.0).toInt()

    companion object {
        fun of(context: Context, height: Int, fps: Int, kbps: Int): DevicePicture {
            val dm = context.resources.displayMetrics
            val long = maxOf(dm.widthPixels, dm.heightPixels).coerceAtLeast(1)
            val short = minOf(dm.widthPixels, dm.heightPixels).coerceAtLeast(1)
            val h = (minOf(height, short) / 16 * 16).coerceAtLeast(368)
            val w = (Math.round(h.toDouble() * long / short / 16) * 16).toInt()
            val f = if (fps >= 60) 60 else 30
            return DevicePicture(w, h, f, if (kbps > 0) kbps else auto(w, h, f), kbps <= 0)
        }

        fun auto(width: Int, height: Int, fps: Int): Int {
            val pixels = width.toDouble() * height * maxOf(10, fps)
            return Math.round(15000.0 * Math.pow(pixels / (1920.0 * 1080.0 * 60.0), 0.8)).toInt().coerceIn(4000, 40000)
        }
    }
}
