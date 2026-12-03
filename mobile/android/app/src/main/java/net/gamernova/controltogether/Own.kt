// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.media.MediaCodecList
import android.os.Build
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import org.json.JSONArray
import org.json.JSONObject

/**
 * One's own PS5, PS4 and game computer, what the desktop app's settings keep for them (Settings ›
 * Stream quality, Sound & Wi-Fi's console microphone, Your consoles' hidden ones), kept with the
 * app's settings.
 */
class OwnSettings(context: Context) {
    private val prefs = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    /** What a console sends: the resolution (1 360p, 2 540p, 3 720p, 4 1080p), its frame rate, bit rate (kbit/s, 0 the resolution's own) and codec. */
    data class Quality(val resolution: Int, val fps: Int, val kbps: Int, val codec: Int) {
        val height: Int get() = HEIGHTS.getOrElse(resolution - 1) { 720 }
    }

    companion object {
        val HEIGHTS = listOf(360, 540, 720, 1080)
        val NAMES = listOf("360p", "540p", "720p", "1080p")
        /** Mbit/s the console uses at a resolution when no bit rate is set. */
        val STANDARD_MBPS = listOf(2, 6, 10, 15)
        /** A game computer's picture: its height (the width follows its shape there). */
        val GC_HEIGHTS = listOf(720, 1080, 1440, 2160)
        val GC_FPS = listOf(30, 60, 120)
    }

    private fun key(what: String, kind: String, home: Boolean) = "q_${what}_${if (home) "home" else "away"}_${kind.lowercase()}"

    /** As the desktop's defaults: a PS5 1080p at home, a PS4 720p, 720p away; 60 fps; the resolution's bit rate; H.265. */
    fun resolution(kind: String, home: Boolean): Int = prefs.getInt(key("res", kind, home), if (home && kind == "PS5") 4 else 3).coerceIn(1, 4)
    fun setResolution(kind: String, home: Boolean, v: Int) {
        // The bit rate goes back to what the new resolution uses by itself
        prefs.edit().putInt(key("res", kind, home), v.coerceIn(1, 4)).putInt(key("kbps", kind, home), 0).apply()
    }
    fun fps(kind: String, home: Boolean): Int = if (prefs.getInt(key("fps", kind, home), 60) >= 60) 60 else 30
    fun setFps(kind: String, home: Boolean, v: Int) = prefs.edit().putInt(key("fps", kind, home), v).apply()
    fun bitrate(kind: String, home: Boolean): Int = prefs.getInt(key("kbps", kind, home), 0)
    fun setBitrate(kind: String, home: Boolean, kbps: Int) = prefs.edit().putInt(key("kbps", kind, home), kbps).apply()
    /** A PS5's codec: 0 H.264, 1 H.265 (HDR is Settings › Picture › HDR). A PS4 sends H.264. */
    fun codec(home: Boolean): Int = prefs.getInt(key("codec", "PS5", home), 1).coerceIn(0, 1)
    fun setCodec(home: Boolean, v: Int) = prefs.edit().putInt(key("codec", "PS5", home), v).apply()

    fun resetDefaults(kind: String) {
        val e = prefs.edit()
        for (home in listOf(true, false)) {
            for (what in listOf("res", "fps", "kbps")) e.remove(key(what, kind, home))
            if (kind == "PS5") e.remove(key("codec", kind, home))
        }
        e.apply()
    }

    /** What to ask of a console: its kind's values for at home or away; the codec with HDR where it is wanted and shown here. */
    fun quality(ps5: Boolean, home: Boolean): Quality {
        val kind = if (ps5) "PS5" else "PS4"
        val codec = when {
            !ps5 -> 0
            codec(home) == 0 -> 0
            Hdr.wanted && Hdr.supported -> 2
            else -> 1
        }
        return Quality(resolution(kind, home), fps(kind, home), bitrate(kind, home), codec)
    }

    /** "Console microphone on at the start": the microphone the console or a game computer hears, not the voice chat. */
    var micAtStart: Boolean
        get() = prefs.getBoolean("console_mic_start", false)
        set(v) = prefs.edit().putBoolean("console_mic_start", v).apply()

    // ---- Weak connection (the desktop's Sound & Wi-Fi), as its defaults

    /** "Warn about weak Wi-Fi": from this share of lost packets on (per cent). */
    var wifiWarn: Int
        get() = prefs.getInt("wifi_warn_percent", 3).coerceIn(0, 100)
        set(v) = prefs.edit().putInt("wifi_warn_percent", v).apply()
    /** "Loss told to the console": at most this (per cent), so the console keeps the quality up. */
    var lossReported: Int
        get() = prefs.getInt("loss_reported_percent", 5).coerceIn(0, 100)
        set(v) = prefs.edit().putInt("loss_reported_percent", v).apply()
    /** "Fresh picture after a failed repair". */
    var freshPicture: Boolean
        get() = prefs.getBoolean("idr_on_fec_failure", false)
        set(v) = prefs.edit().putBoolean("idr_on_fec_failure", v).apply()

    // ---- Your consoles: each one's login PIN, and the one that starts right away

    /** The passcode of the user on a console (4 digits), which the app enters for it; "" none. */
    fun consolePin(id: String): String = prefs.getString("console_pin_$id", "") ?: ""
    fun setConsolePin(id: String, pin: String) = prefs.edit().putString("console_pin_$id", pin).apply()
    /** "Start right away": plays that console as soon as the app opens (its id, "" none). */
    var startRightAway: String
        get() = prefs.getString("console_start_right_away", "") ?: ""
        set(v) = prefs.edit().putString("console_start_right_away", v).apply()

    // ---- consoles hidden from the start page (found on this network, not one's own)

    data class Hidden(val id: String, val name: String, val host: String, val ps5: Boolean)

    fun hidden(): List<Hidden> = runCatching {
        val a = JSONArray(prefs.getString("consoles_hidden", "[]"))
        (0 until a.length()).map { a.getJSONObject(it) }.map { Hidden(it.optString("id"), it.optString("name"), it.optString("host"), it.optBoolean("ps5")) }
    }.getOrDefault(emptyList())

    private fun saveHidden(list: List<Hidden>) {
        val a = JSONArray()
        list.forEach { a.put(JSONObject().put("id", it.id).put("name", it.name).put("host", it.host).put("ps5", it.ps5)) }
        prefs.edit().putString("consoles_hidden", a.toString()).apply()
    }

    fun hide(c: FoundConsole): List<Hidden> =
        (hidden().filter { it.id != c.id.ifEmpty { c.host } } + Hidden(c.id.ifEmpty { c.host }, c.name, c.host, c.ps5)).also { saveHidden(it) }

    fun unhide(id: String): List<Hidden> = hidden().filter { it.id != id }.also { saveHidden(it) }

    fun isHidden(c: FoundConsole, list: List<Hidden>): Boolean = list.any { it.id == c.id.ifEmpty { c.host } }

    // ---- game computers (Settings › Stream quality › Game computers)

    var gcHeight: Int
        get() = prefs.getInt("gc_height", 1080).let { if (it in GC_HEIGHTS) it else 1080 }
        set(v) = prefs.edit().putInt("gc_height", v).apply()
    var gcFps: Int
        get() = prefs.getInt("gc_fps", 60).let { if (it in GC_FPS) it else 60 }
        set(v) = prefs.edit().putInt("gc_fps", v).apply()
    /** kbit/s, fixed (up to 100 Mbit/s); 0 Auto, adapting to the network. */
    var gcBitrate: Int
        get() = prefs.getInt("gc_kbps", 0)
        set(v) = prefs.edit().putInt("gc_kbps", v).apply()
    /** 0 Automatic (HEVC or AV1 where both can, else H.264), 1 H.264, 2 HEVC, 3 AV1. */
    var gcCodec: Int
        get() = prefs.getInt("gc_codec", 0).coerceIn(0, 3)
        set(v) = prefs.edit().putInt("gc_codec", v).apply()
    var gcHdr: Boolean
        get() = prefs.getBoolean("gc_hdr", true)
        set(v) = prefs.edit().putBoolean("gc_hdr", v).apply()
    var gcMatchScreen: Boolean
        get() = prefs.getBoolean("gc_match_screen", false)
        set(v) = prefs.edit().putBoolean("gc_match_screen", v).apply()

    /** The codecs to ask a game computer for (OwnNative.GC_HEVC, GC_AV1), as chosen and as this device decodes them. */
    fun gcCodecs(): Int = when (gcCodec) {
        1 -> 0
        2 -> if (Decoders.hevc) OwnNative.GC_HEVC else 0
        3 -> if (Decoders.av1) OwnNative.GC_AV1 else if (Decoders.hevc) OwnNative.GC_HEVC else 0
        // Automatic: what decodes on this device's own chip; HEVC first there. AV1 only while you play alone (the session drops it when shared)
        else -> (if (Decoders.hevcHardware) OwnNative.GC_HEVC else 0) or (if (Decoders.av1Hardware) OwnNative.GC_AV1 else 0)
    }

    /** HDR from a game computer: where this screen shows it and a codec for it is asked. */
    fun gcHdrAsked(codecs: Int): Boolean = gcHdr && codecs != 0 && Hdr.supported

    /** Auto's numbers for a picture, as the desktop's: where it starts and how far it grows (Mbit/s); 40 at most while friends are there. */
    fun gcAuto(): Pair<Int, Int> {
        val h = gcHeight
        val w = (h * 16 / 9 + 1) and 1.inv()
        val pixels = w.toDouble() * h * maxOf(10, gcFps)
        val base = 1920.0 * 1080.0 * 60.0
        val start = Math.round(15000.0 * Math.pow(pixels / base, 0.8)).toInt().coerceIn(4000, 40000)
        val max = Math.round(30000.0 * Math.pow(pixels / base, 0.8)).toInt().coerceIn(10000, 100000)
        return Math.round(start / 1000.0).toInt() to Math.round(max / 1000.0).toInt()
    }

    /** What a game computer shares (one of its targets as JSON, "" its whole screen), by its id. */
    fun gcTarget(id: String): String = prefs.getString("gc_target_$id", "") ?: ""
    fun setGcTarget(id: String, json: String) = prefs.edit().putString("gc_target_$id", json).apply()
    /** Its adapters that wake it, as it said when it was last found (comma-separated). */
    fun gcWake(id: String): String = prefs.getString("gc_wake_$id", "") ?: ""
    fun setGcWake(id: String, macs: String) {
        if (macs.isNotEmpty() && macs != gcWake(id)) prefs.edit().putString("gc_wake_$id", macs).apply()
    }
}

/** What this device's decoders take, for what to ask a game computer for. */
object Decoders {
    private fun has(mime: String, hardware: Boolean): Boolean = runCatching {
        MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos.any { info ->
            !info.isEncoder && info.supportedTypes.any { it.equals(mime, ignoreCase = true) } &&
                (!hardware || (if (Build.VERSION.SDK_INT >= 29) info.isHardwareAccelerated
                    else !info.name.startsWith("OMX.google.") && !info.name.startsWith("c2.android.")))
        }
    }.getOrDefault(false)

    val hevc: Boolean by lazy { has("video/hevc", false) }
    val hevcHardware: Boolean by lazy { has("video/hevc", true) }
    /**
     * AV1: not asked for yet. The picture's decoder here (jni.cpp's Video) takes H.264 and H.265, and
     * a session shared with friends mid-game would hand them AV1, which their apps and browsers
     * cannot decode. The desktop asks for it only while its host plays alone.
     */
    val av1: Boolean get() = false
    val av1Hardware: Boolean get() = av1
}

/**
 * Several controllers in hand, each its own player on a game computer, as the desktop's: the first
 * one used is player 1 (with the touch controls and the keyboard), each further one used takes the
 * next free player, up to four. Each device's own Pads reads it.
 */
class PadPlayers {
    private val seats = LinkedHashMap<Int, Pads>()
    /** Something new took a seat: its name and its player (2 to 4), for a notice. */
    var onSeated: ((String, Int) -> Unit)? = null

    val count: Int get() = seats.size

    /** Controllers connected now (for a game computer that plugs them in at the start). */
    fun connected(isPad: (InputDevice) -> Boolean): Int =
        InputDevice.getDeviceIds().toList().mapNotNull { InputDevice.getDevice(it) }.count { isPad(it) && !it.isVirtual }

    /** Used once all four players were taken: they play along as player 1, as the desktop's. */
    private val along = LinkedHashMap<Int, Pads>()
    /** All four players are taken: its name, for the desktop's notice. */
    var onFull: ((String) -> Unit)? = null

    private fun seat(device: InputDevice?, used: Boolean): Pads? {
        device ?: return null
        seats[device.id]?.let { return it }
        along[device.id]?.let { return it }
        if (!used) return null
        val p = Pads()
        if (seats.size >= 4) {
            along[device.id] = p
            onFull?.invoke(device.name ?: "A controller")
            return p
        }
        seats[device.id] = p
        if (seats.size > 1) onSeated?.invoke(device.name ?: "A controller", seats.size)
        return p
    }

    fun onKey(event: KeyEvent): Boolean = seat(event.device, event.action == KeyEvent.ACTION_DOWN)?.onKey(event) ?: false
    fun onMotion(event: MotionEvent): Boolean {
        val p = seat(event.device, false) ?: Pads().takeIf { it.onMotion(event) && used(it.state) }?.let { seat(event.device, true) }
        return p?.onMotion(event) ?: false
    }

    private fun used(s: PadState) = s.buttons != 0 || s.l2 > 64 || s.r2 > 64 ||
        maxOf(kotlin.math.abs(s.lx), kotlin.math.abs(s.ly), kotlin.math.abs(s.rx), kotlin.math.abs(s.ry)) > 12000

    /** Each player's controller and kind, player 1 first (with those playing along). */
    fun states(): List<Pair<PadState, Int>> = seats.values.mapIndexed { i, p ->
        (if (i == 0) along.values.fold(p.state) { s, a -> s or a.state } else p.state) to p.kind
    }

    /** A controller went away: its seat is free again (the next one used takes it). */
    fun forget(deviceId: Int) {
        seats.remove(deviceId)
        along.remove(deviceId)
    }

    fun reset() {
        seats.clear()
        along.clear()
    }
}
