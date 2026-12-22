// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.view.Surface
import java.nio.ByteBuffer

/**
 * Going live, the native side (cpp/live_jni.cpp over the core's ctlive.h): the core mixes the
 * stream's sound and sends it all (FLV over RTMP or RTMPS), to one place or several, in a wide and
 * an upright picture; the native side encodes the sound as AAC and decodes the game picture once
 * more for the stream. One stream for the whole app.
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

    /** The two pictures a stream can have (`shape`, ctlive.h CT_LIVE_WIDE and CT_LIVE_UPRIGHT). */
    const val WIDE = 0
    const val UPRIGHT = 1
    const val SHAPES = 2

    /**
     * Goes live to these places at once, each its address (the key at its end, never logged) and shape. `pictures`: width,
     * height, frames a second and kbit/s of the wide picture, then of the upright one. Null if it started, else why not.
     */
    external fun start(ids: Array<String>, urls: Array<String>, shapes: IntArray, caFile: String, pictures: IntArray, audioKbps: Int): String?
    /** While live: another place, or this one anew (another key, address or shape, or it had given up); the others go on. */
    external fun setPlace(id: String, url: String, shape: Int): Boolean
    /** While live: this place ends, the others go on. */
    external fun removePlace(id: String)
    /** Whether a place takes this picture (one that gave up does not). */
    external fun uses(shape: Int): Boolean
    /** This device cannot make this picture: its places say `why`, the others go on. */
    external fun noPicture(shape: Int, why: String)
    external fun stop()
    /** The sound's encoders go once the stream ended by itself. */
    external fun stopSound()
    external fun state(): Int
    external fun running(): Boolean
    /** Milliseconds since going live: the stream's clock, for the pictures' times. */
    external fun clockMs(): Long
    /** The numbers as JSON (ctlive.h ct_live_stats_json). */
    external fun stats(): ByteArray

    /** One picture of this shape's H.264 encoder (Annex B), or its codec config (the parameter sets). */
    external fun video(shape: Int, buffer: ByteBuffer, offset: Int, size: Int, timeMs: Long, key: Boolean)
    external fun setEncoder(name: String)
    /** The core wants a key frame of this shape (a new connection): asked by its encoder's thread. */
    external fun takeKeyframe(shape: Int): Boolean

    /** The surface the game picture is decoded onto (LiveGame's texture), or null. */
    external fun gameSurface(surface: Surface?)
    /** The game's drawing (LiveGame's thread, its OpenGL context current): made (0: not on this device), and let go. */
    external fun glNew(): Long
    external fun glFree(gl: Long)
    /** The game into the framebuffer bound now, at its place (gamePlace); false before a picture of it came. */
    external fun glDraw(gl: Long, texture: Int, matrix: FloatArray, place: FloatArray, width: Int, height: Int): Boolean
    /** All of the game as RGBA, the top row first; null before a picture of it came. */
    external fun glStill(gl: Long, texture: Int, matrix: FloatArray, width: Int, height: Int): ByteArray?
    /** Where the game goes, before a page says it: x, y, w, h, whole, blurred, zoom, fx, fy (ctlive.h ct_live_game). */
    external fun gamePlace(shape: Int): FloatArray
    external fun wantGameKeyframe()

    /** `slot`: the player of a voice; the pictures that hear an effect, 1 the wide one, 2 the upright one, 3 both. */
    external fun pcm(part: Int, slot: Int, pcm: ShortArray, frames: Int, channels: Int, rate: Int)
    external fun musicQueued(): Int

    // ctlive.h's CT_LIVE_PAGE_*
    const val PAGE_SOUND = 1
    /**
     * A browser source's page and its sound (LiveWebPages.kt), one message of web/js/live/pagesound.js: `gain` its level,
     * `shapes` the pictures whose places hear it (as for pcm, or 0), `here` whether this device plays it too. A PAGE_*.
     */
    external fun page(source: String, message: String, gain: Float, shapes: Int, here: Boolean): Int
    /** The voice that reads the chat (LiveVoice.kt), in pieces at the pace it is heard: `gain`, `shapes` and `here` as for page(). */
    external fun voice(pcm: ShortArray, frames: Int, channels: Int, rate: Int, gain: Float, shapes: Int, here: Boolean)
    /** What they play on this device now, 48 kHz stereo; false once none has played for a few seconds. */
    external fun pagesHere(pcm: ShortArray, frames: Int): Boolean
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
    /** One of the stream's chats is read here, for the viewer queue's "!join CODE"; the login: our Twitch channel, "" none. */
    external fun sessionQueueChat(handle: Long, login: String, reads: Boolean)
    external fun hostQueueChat(handle: Long, login: String, reads: Boolean)
    /** A viewer typed it (live.html's {type:'queue-join'}, JSON in UTF-8). */
    external fun sessionQueueJoin(handle: Long, json: ByteArray)
    external fun hostQueueJoin(handle: Long, json: ByteArray)
}
