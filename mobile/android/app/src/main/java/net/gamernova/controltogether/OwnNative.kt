// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * One's own console and game computer, the rest of the shared core's calls for them
 * (mobile/core/include/ctown.h, src/main/cpp/jni_own.cpp). Handles are Native's (a session made by
 * consoleCreate, consolePsnCreate or gcCreate).
 */
object OwnNative {
    init {
        System.loadLibrary("controltogether")
    }

    // ---- one's own PS5 or PS4

    /** The bit rate asked of the console (kbit/s; 0 what the resolution uses by itself). Before it starts. */
    external fun consoleBitrate(handle: Long, kbps: Int)
    /** Wake up & play: woken first, played once it is up. Before it starts. */
    external fun consoleWakeFirst(handle: Long)
    /** Weak connection: the most loss told to the console (per cent), a fresh picture after a failed repair. Before it starts. */
    external fun consoleLink(handle: Long, lossPercent: Int, freshPicture: Boolean)
    /** The console's microphone (not the voice chat): open, and muted or not. */
    external fun consoleSetMic(handle: Long, open: Boolean, muted: Boolean)
    /** What this device's microphone hears: mono 16-bit samples at any rate. */
    external fun consoleMic(handle: Long, pcm: ShortArray, count: Int, rate: Int)
    /** Registering without the PIN, through PSN: the registration as JSON, or "!" and why. Blocking, up to a minute. */
    external fun consoleRegisterPsn(token: String, accountId: String, duid: String, ps5: Boolean, name: String): String

    // ---- one's own game computer

    /** It takes another bit rate while playing (kGcFeatureRate, 1.0.0 and newer): the stream menu's Bit rate. */
    const val GC_RATE = 1 shl 2
    const val GC_POWER = 1 shl 7
    const val GC_LAUNCH = 1 shl 8
    const val GC_HEVC = 1 shl 9
    const val GC_AV1 = 1 shl 10
    const val GC_HDR = 1 shl 11
    const val GC_MIC = 1 shl 12
    const val GC_DISPLAY_MATCH = 1 shl 13

    /** Before it connects: the bit rate (0 Auto), the codecs this device decodes and wants (GC_HEVC, GC_AV1), HDR, matching its screen. */
    external fun gcQuality(handle: Long, kbps: Int, codecs: Int, hdr: Boolean, matchScreen: Boolean)
    /** While playing: the bit rate from now on (kbit/s, 0 Auto); false where the game computer keeps its own (before 1.0.0). */
    external fun gcBitrate(handle: Long, kbps: Int): Boolean
    /** Before it connects: what it shares (one of gcTargets' objects as UTF-8 JSON, or empty: its whole screen). */
    external fun gcTarget(handle: Long, json: ByteArray)
    /** Before it connects: asleep, woken first by these adapters (comma-separated). */
    external fun gcWake(handle: Long, macs: String)
    /** Before it connects: controllers plugged in at the start (an older game computer). */
    external fun gcPlayers(handle: Long, pads: Int)
    /** Several controllers, each its own player: seven numbers each (buttons, l2, r2, lx, ly, rx, ry), and each one's kind. */
    external fun gcPads(handle: Long, states: IntArray, kinds: IntArray)
    /** What it can do now (GC_* bits), 0 before it answered. */
    external fun gcFeatures(handle: Long): Int
    external fun gcTakesMic(handle: Long): Boolean
    external fun gcSetMic(handle: Long, open: Boolean, muted: Boolean)
    external fun gcMic(handle: Long, pcm: ShortArray, count: Int, rate: Int)
    /** Steam's games there: the answer comes as the console event "games". */
    external fun gcListGames(handle: Long): Boolean
    /** Big Picture (0) or a Steam game: the answer comes as the console event "launch". */
    external fun gcLaunch(handle: Long, appid: Int): Boolean
    /** What it can share: a JSON array (UTF-8), or "!" and why. Blocking. */
    external fun gcTargets(address: String, appId: String, pairing: String): ByteArray
    /** Its update: "answer\ntext" (1 it will, 2 with the app there, 3 it cannot, 0 no answer, -1 not paired). Blocking. */
    external fun gcUpdate(address: String, appId: String, pairing: String): ByteArray
}
