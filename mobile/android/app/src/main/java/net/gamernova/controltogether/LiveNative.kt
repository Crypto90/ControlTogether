// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.view.Surface
import java.nio.ByteBuffer

/**
 * Going live, the native side (cpp/live_jni.cpp over the core's ctlive.h): the core mixes the
 * stream's sound and sends it all (FLV over RTMP or RTMPS); the native side encodes the sound as
 * AAC and decodes the game picture a second time for the stream's own screen. One stream for the
 * whole app.
 */
object LiveNative {
    init {
        Native.version() // the library is loaded with Native
    }

    // ctlive.h's CT_LIVE_* states and parts of the sound
    const val OFF = 0
    const val CONNECTING = 1
    const val LIVE = 2
    const val RECONNECTING = 3
    const val FAILED = 4

    const val PART_GAME = 0
    const val PART_VOICE = 1
    const val PART_MIC = 2
    const val PART_EFFECT = 3
    const val PART_MUSIC = 4
    const val PART_ROOM_MUSIC = 5
    const val PART_PRESSES = 6

    /** Goes live (the key at the end of the address, never logged): null if it started, else why not. */
    external fun start(url: String, caFile: String, width: Int, height: Int, fps: Int, videoKbps: Int, audioKbps: Int): String?
    external fun stop()
    /** The sound's encoder goes once the stream ended by itself. */
    external fun stopSound()
    external fun state(): Int
    external fun running(): Boolean
    /** Milliseconds since going live: the stream's clock, for the pictures' times. */
    external fun clockMs(): Long
    /** The numbers as JSON (ctlive.h ct_live_stats_json). */
    external fun stats(): ByteArray

    /** One picture of the H.264 encoder (Annex B), or its codec config (the parameter sets). */
    external fun video(buffer: ByteBuffer, offset: Int, size: Int, timeMs: Long, key: Boolean)
    external fun setEncoder(name: String)
    /** The core wants a key frame (a new connection): asked by the encoder's thread. */
    external fun takeKeyframe(): Boolean

    /** The stream's screen's surface the game picture is decoded onto, or null. */
    external fun gameSurface(surface: Surface?)
    /** [width, height] of the game picture; 0 x 0 before it came. */
    external fun gameSize(): IntArray
    external fun wantGameKeyframe()

    external fun pcm(part: Int, slot: Int, pcm: ShortArray, frames: Int, channels: Int, rate: Int)
    external fun musicQueued(): Int
    external fun levels(game: Int, voices: Int, mic: Int)
    external fun parts(voices: Boolean, mic: Boolean)
    external fun leftOut(slots: Long)
    external fun roomMusic(allowed: Boolean)

    /** A QR code as SVG text, as the desktop's scenes draw it. */
    external fun qr(text: String): String

    /** What the others see (a friend's session: Native's handle; hosting: HostShare's handle). */
    external fun sessionLive(handle: Long, live: Boolean, leaveOut: Boolean)
    external fun hostLive(handle: Long, live: Boolean, leaveOut: Boolean)
    external fun sessionTwitch(handle: Long, login: String)
    external fun hostTwitch(handle: Long, login: String)
}
