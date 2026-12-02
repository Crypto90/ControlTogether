// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * The room's extras of the shared core (mobile/core/include/ctroom.h, src/main/cpp/jni_room.cpp):
 * one's own music to the room, the chat's emoji and link previews, the statistics' compact line.
 * Texts with emoji pass as UTF-8 bytes.
 */
object RoomNative {
    init {
        System.loadLibrary("controltogether")
    }

    // ---- one's own music to the room (the player is the core's; the app decodes the files)

    /** For a session we joined (its Native handle, after start), or for sharing from here (a host's handle, after hostStart). 0 when it cannot. */
    external fun musicNewGuest(session: Long, listener: MusicListener): Long
    external fun musicNewHost(host: Long, listener: MusicListener): Long
    external fun musicFree(music: Long)
    /** A song at the end of the list (its tags as far as known); its place. */
    external fun musicAdd(music: Long, uri: String, title: ByteArray, artist: ByteArray, album: ByteArray, durationMs: Int): Int
    /** A song's tags read later, and its cover for the room (a square JPEG of at most 320 x 320 and 48 KB), or null. */
    external fun musicTags(music: Long, uri: String, title: ByteArray, artist: ByteArray, album: ByteArray, durationMs: Int, cover: ByteArray?)
    external fun musicPlay(music: Long, index: Int)
    external fun musicPlayNext(music: Long, index: Int)
    external fun musicSetPlaying(music: Long, on: Boolean)
    external fun musicNext(music: Long)
    external fun musicPrevious(music: Long)
    external fun musicSeek(music: Long, ms: Int)
    external fun musicRemove(music: Long, index: Int)
    external fun musicMove(music: Long, from: Int, to: Int)
    external fun musicClear(music: Long)
    external fun musicShuffle(music: Long, on: Boolean)
    /** 0 off, 1 the whole list, 2 this song. */
    external fun musicRepeat(music: Long, mode: Int)
    /** Ours stops playing to the room; the list stays. */
    external fun musicStop(music: Long)
    /** Hosting: "Guests control the music", "Guests play music to the room". */
    external fun musicGuests(music: Long, control: Boolean, play: Boolean)
    /**
     * The decoded sound of the file opened for `gen` (any rate, interleaved): 1 taken, 2 taken and
     * enough waits (ask again in a moment with null), 0 stale (stop decoding).
     */
    external fun musicFeed(music: Long, gen: Int, pcm: ShortArray?, frames: Int, channels: Int, rate: Int): Int
    external fun musicFeedEnd(music: Long, gen: Int)
    external fun musicPosition(music: Long): Int

    // ---- the chat

    /** :shortcodes: and faces as emoji, as the desktop's chat. */
    external fun chatEmoji(text: ByteArray): ByteArray
    /** {"query",":codes":[{"code","emoji"}]} for the text before the caret. */
    external fun chatShortcodes(beforeCaret: ByteArray): ByteArray
    /** The first http(s) link in a text, or empty. */
    external fun chatFirstLink(text: ByteArray): ByteArray
    /** What to fetch for a link's preview (a YouTube link's oEmbed answer), or null. */
    external fun linkPreviewFetch(link: ByteArray): String?
    /** {"url","site","title","description","image"} from what came, or null when nothing is worth a preview. */
    external fun linkPreviewRead(link: ByteArray, contentType: String, body: ByteArray): ByteArray?
    /** Writes in the chat with a preview (url empty: none) and its picture; our number for it, 0 if not sent. */
    external fun sessionChatEmbed(session: Long, text: ByteArray, reply: Int, url: ByteArray, site: ByteArray, title: ByteArray,
        description: ByteArray, jpeg: ByteArray?): Int
    external fun hostChatEmbed(host: Long, text: ByteArray, reply: Int, url: ByteArray, site: ByteArray, title: ByteArray,
        description: ByteArray, jpeg: ByteArray?): Int

    // ---- the statistics

    /** values: shown fps, arriving fps, round trip ms, Mbps, loss %, frames lost, frames dropped, decode ms, encode ms (negative: left out). */
    external fun statsLine(values: DoubleArray, items: Int): ByteArray
    /** [{"bit","title","text"}] without those in `skip`. */
    external fun statsItems(skip: Int): ByteArray
    /** A session's picture here: frames shown and dropped since the start, decode time in µs (-1 unknown). */
    external fun videoNumbers(session: Long): LongArray

    const val STATS_SHOWN_FPS = 1
    const val STATS_ARRIVING_FPS = 2
    const val STATS_ROUND_TRIP = 4
    const val STATS_BITRATE = 8
    const val STATS_LOSS = 16
    const val STATS_FRAMES = 32
    const val STATS_DECODE = 64
    const val STATS_ENCODER = 128
    const val STATS_DEFAULT = STATS_SHOWN_FPS or STATS_ROUND_TRIP or STATS_BITRATE or STATS_LOSS

    fun utf8(s: String) = s.toByteArray(Charsets.UTF_8)
    fun text(b: ByteArray) = String(b, Charsets.UTF_8)
}

/** One's own music player's news, from the core's threads. */
interface MusicListener {
    /** Decode `uri` from `positionMs` on and feed it for `gen`. */
    fun onOpen(uri: String, positionMs: Int, gen: Int)
    /** What the player shows (JSON, ctroom.h). */
    fun onState(json: ByteArray)
    /** What goes to the room (or a friend's music while hosting): 48 kHz stereo. */
    fun onAudio(pcm: ShortArray, frames: Int)
    /** A friend's cover while their music plays (hosting), by its hash. */
    fun onBlob(hash: String, data: ByteArray)
}
