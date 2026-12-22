// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder

/**
 * Hosting from this device beyond sharing itself (the core's ctroom.h, jni_host.cpp): one at a time
 * as the desktop's Who plays, each their own controller on a game computer, its modes for friends,
 * the chat's reactions, read marks and deleting, the statistics of each guest, a supporter's room link.
 */
object HostNative {
    init {
        System.loadLibrary("controltogether")
    }

    /** 0 Whoever picks up, 1 You decide, 2 Taking turns. */
    external fun turnPolicy(host: Long, policy: Int)
    /** You decide: this player plays now (0 the host). Taking turns: their turn now. */
    external fun giveControl(host: Long, slot: Int)
    external fun mayPass(host: Long, on: Boolean)
    /** Taking turns: minutes a turn (0: no clock). */
    external fun turnMinutes(host: Long, minutes: Int)
    external fun hostTakesTurns(host: Long, on: Boolean)
    external fun skipAbsent(host: Long, on: Boolean)
    external fun pauseTurns(host: Long, on: Boolean)
    external fun nextTurn(host: Long)
    external fun extendTurn(host: Long, minutes: Int)
    /** A player one place earlier (-1) or later (1) in the order. */
    external fun moveInTurns(host: Long, slot: Int, delta: Int)
    /** Each their own controller: a friend's player number (2 to 4); whoever had it gets theirs. */
    external fun playerNumber(host: Long, slot: Int, number: Int)
    /** Mode switch for guests: friends switch the game computer's modes and use Steam's menus too. */
    external fun guestsSwitchModes(host: Long, on: Boolean)
    external fun react(host: Long, seq: Int, emoji: ByteArray, on: Boolean)
    /** The host's own emote (a pack it owns, 0..7); false sooner than a second after the last. */
    external fun emote(host: Long, pack: ByteArray, index: Int): Boolean
    /** The controller's emote wheel while shared: the packs we may send ("free,neon"), the one chosen last, on or off. */
    external fun setEmotes(host: Long, packs: ByteArray, pack: ByteArray, wheel: Boolean)
    external fun chatDelete(host: Long, seq: Int)
    external fun chatRead(host: Long, seq: Int)
    /** Each guest's numbers (JSON, ct_host_guest_stats_json), their line with `items` (CT_GUEST_*). */
    external fun guestStats(host: Long, items: Int): ByteArray
    /** The items of a guest's line, with the desktop's words: [{"bit","title","text"}]. */
    external fun guestStatsItems(): ByteArray
    /** The supporter's room link kept pointing here while sharing ("" none), with its spelling. */
    external fun roomLink(host: Long, name: ByteArray, spelling: ByteArray)
    /** The room link's name in a text, "" for none. */
    external fun roomLinkName(text: ByteArray): ByteArray
    external fun roomLinkUrl(name: ByteArray): ByteArray
    external fun roomLinksServer(): ByteArray

    // A streamer's viewer queue (ctroom.h, docs/viewer-queue.md): on only with a relay (the state's queue "allowed")
    external fun queueOn(host: Long, on: Boolean)
    /** How it works: any of {"seats","turnMinutes","subscribersFirst","skipAbsent","twitchOnly","open","mic","camera","chat"} (JSON, UTF-8). */
    external fun queueSet(host: Long, json: ByteArray)
    external fun queueRoundOver(host: Long)
    external fun queueKeepRound(host: Long)
    /** Takes a viewer out of the line, or ends its turn. */
    external fun queueRemove(host: Long, entry: ByteArray)
    /** What one viewer may use: which 0 microphone, 1 webcam, 2 chat. */
    external fun queueOwn(host: Long, entry: ByteArray, which: Int, on: Boolean)
    /** A guest runs the viewer queue for their stream (ct_host_queue_manager): its slot, 0 takes it back. */
    external fun queueManager(host: Long, slot: Int)
    /** The player menu, in every room: this guest's webcam / chat passed on, or not. */
    external fun camBlocked(host: Long, slot: Int, blocked: Boolean)
    external fun chatBlocked(host: Long, slot: Int, blocked: Boolean)

    /** What each guest's line shows until the host chooses: route, round trip, arriving frame rate, loss. */
    const val GUEST_DEFAULT = 1 or 2 or 8 or 128

    fun utf8(s: String): ByteArray = s.toByteArray(Charsets.UTF_8)
    fun text(b: ByteArray): String = String(b, Charsets.UTF_8)
}

/** One at a time: who plays and where the turns stand, as the host has it (the state's "control"). */
data class HostControl(
    /** "pickup" Whoever picks up, "host" You decide, "turns" Taking turns. */
    val policy: String = "pickup",
    val holder: Int = -1,
    val next: Int = -1,
    val turnMs: Long = 0,
    val leftMs: Long = 0,
    /** When the state came (SystemClock.elapsedRealtime), for the clock between states. */
    val at: Long = 0,
    val paused: Boolean = false,
    val mayPass: Boolean = false,
    val skipAbsent: Boolean = false,
    val hostTakesTurns: Boolean = true,
    val order: List<Int> = emptyList(),
) {
    val policyIndex get() = when (policy) { "host" -> 1; "turns" -> 2; else -> 0 }

    /** What is left of the turn now. */
    fun leftNow(now: Long = android.os.SystemClock.elapsedRealtime()): Long =
        if (turnMs <= 0) 0 else if (paused) leftMs else maxOf(0, leftMs - (now - at))

    companion object {
        fun parse(o: JSONObject?): HostControl = o?.let { c ->
            val order = c.optJSONArray("order")
            HostControl(
                c.optString("policy", "pickup"), c.optInt("holder", -1), c.optInt("next", -1), c.optLong("turnMs"), c.optLong("leftMs"),
                android.os.SystemClock.elapsedRealtime(), c.optBoolean("paused"), c.optBoolean("mayPass"), c.optBoolean("skipAbsent"),
                c.optBoolean("hostTakesTurns", true), (0 until (order?.length() ?: 0)).map { order!!.getInt(it) },
            )
        } ?: HostControl()
    }
}

/** A game computer while it is shared: its mode (1 Game Mode, 2 Desktop Mode, 0 none), whether it switches, Steam's menus. */
data class HostGc(val mode: Int = 0, val switching: Int = 0, val steamMenu: Boolean = false, val guestsSwitchModes: Boolean = false)

/** One guest's connection, as the desktop's statistics of its guests (ct_host_guest_stats_json). */
data class GuestStat(
    val slot: Int, val name: String, val route: Int, val routeWord: String, val video: Boolean, val reports: Boolean,
    val rtt: Double, val jitter: Double, val fps: Double, val shown: Double, val frameMs: Double, val worstMs: Double,
    val mbps: Double, val loss: Double, val lost: Long, val dropped: Long, val decode: Double, val fellBehind: Int,
    /** 0 unknown, 1 good, 2 so-so, 3 bad. */
    val health: Int, val line: String, val note: String, val frameTimes: List<Float>,
) {
    companion object {
        fun parseAll(json: String): List<GuestStat> = runCatching {
            val a = JSONArray(json)
            (0 until a.length()).map { a.getJSONObject(it) }.map { o ->
                val t = o.optJSONArray("frameTimes")
                GuestStat(
                    o.optInt("slot"), o.optString("name"), o.optInt("route"), o.optString("routeWord"), o.optBoolean("video"), o.optBoolean("reports"),
                    o.optDouble("rtt", -1.0), o.optDouble("jitter", -1.0), o.optDouble("fps", -1.0), o.optDouble("shown", -1.0),
                    o.optDouble("frameMs", -1.0), o.optDouble("worstMs", -1.0), o.optDouble("mbps", -1.0), o.optDouble("loss", -1.0),
                    o.optLong("lost", -1), o.optLong("dropped", -1), o.optDouble("decode", -1.0), o.optInt("fellBehind"),
                    o.optInt("health"), o.optString("line"), o.optString("note"),
                    (0 until (t?.length() ?: 0)).map { t!!.getDouble(it).toFloat() },
                )
            }
        }.getOrDefault(emptyList())
    }
}

/** What the host chose here, for the next sharing too (as the desktop's settings keep them). */
class HostKeep(context: Context) {
    private val prefs = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    /**
     * The viewer queue's settings (ct_host_queue_set), kept for the next time: viewers at once, a turn's length
     * (0 no limit), subscribers first, skip who isn't there, only names proven in the chat, and what everybody from the
     * queue may use.
     */
    fun queueJson(): String = org.json.JSONObject()
        .put("seats", prefs.getInt("queue_seats", 1)).put("turnMinutes", prefs.getInt("queue_turn_minutes", 0))
        .put("skipAbsent", prefs.getBoolean("queue_skip_absent", true))
        .put("twitchOnly", prefs.getBoolean("queue_twitch_only", false)).put("subscribersFirst", prefs.getBoolean("queue_subscribers_first", true))
        .put("mic", prefs.getBoolean("queue_mic", false)).put("camera", prefs.getBoolean("queue_camera", false))
        .put("chat", prefs.getBoolean("queue_chat", true)).toString()

    /** What a guest who runs the queue chose (the state's queue), kept as one's own where it differs. */
    fun keepQueueOf(q: HostQueue) {
        val kept = org.json.JSONObject(queueJson())
        val now = org.json.JSONObject().put("seats", q.seats).put("turnMinutes", q.turnMinutes).put("skipAbsent", q.skipAbsent)
            .put("mic", q.mic).put("camera", q.camera).put("chat", q.chat).put("subscribersFirst", q.subscribersFirst).put("twitchOnly", q.twitchOnly)
        if (now.keys().asSequence().any { kept.opt(it) != now.opt(it) }) keepQueue(now)
    }

    fun keepQueue(choices: org.json.JSONObject) {
        val e = prefs.edit()
        if (choices.has("seats")) e.putInt("queue_seats", choices.optInt("seats", 1))
        if (choices.has("turnMinutes")) e.putInt("queue_turn_minutes", choices.optInt("turnMinutes"))
        if (choices.has("skipAbsent")) e.putBoolean("queue_skip_absent", choices.optBoolean("skipAbsent", true))
        if (choices.has("subscribersFirst")) e.putBoolean("queue_subscribers_first", choices.optBoolean("subscribersFirst", true))
        if (choices.has("twitchOnly")) e.putBoolean("queue_twitch_only", choices.optBoolean("twitchOnly"))
        if (choices.has("mic")) e.putBoolean("queue_mic", choices.optBoolean("mic"))
        if (choices.has("camera")) e.putBoolean("queue_camera", choices.optBoolean("camera"))
        if (choices.has("chat")) e.putBoolean("queue_chat", choices.optBoolean("chat", true))
        e.apply()
    }

    /** Who plays when one plays at a time: 0 Whoever picks up, 1 You decide, 2 Taking turns. */
    var turnPolicy: Int
        get() = prefs.getInt("turn_policy", 0)
        set(v) = prefs.edit().putInt("turn_policy", v).apply()
    var mayPass: Boolean
        get() = prefs.getBoolean("turn_may_pass", false)
        set(v) = prefs.edit().putBoolean("turn_may_pass", v).apply()
    /** Minutes a turn; 0 no clock. */
    var turnMinutes: Int
        get() = prefs.getInt("turn_minutes", 10)
        set(v) = prefs.edit().putInt("turn_minutes", v).apply()
    var hostTakesTurns: Boolean
        get() = prefs.getBoolean("turn_host_takes", true)
        set(v) = prefs.edit().putBoolean("turn_host_takes", v).apply()
    var skipAbsent: Boolean
        get() = prefs.getBoolean("turn_skip_absent", true)
        set(v) = prefs.edit().putBoolean("turn_skip_absent", v).apply()
    /** Mode switch for guests (a SteamOS game computer). */
    var guestsSwitchModes: Boolean
        get() = prefs.getBoolean("guests_switch_modes", false)
        set(v) = prefs.edit().putBoolean("guests_switch_modes", v).apply()
    /** Stream statistics: your guests too (a line for each, or a card each in Detailed), as the desktop's; on at first. */
    var guestStats: Boolean
        get() = prefs.getBoolean("stream_stats_guests", true)
        set(v) = prefs.edit().putBoolean("stream_stats_guests", v).apply()
    /** What each guest's line shows (CT_GUEST_* bits). */
    var guestItems: Int
        get() = prefs.getInt("guest_stats_items", HostNative.GUEST_DEFAULT)
        set(v) = prefs.edit().putInt("guest_stats_items", v).apply()
    /** The supporter's room link: its name (small letters), and as its owner writes it ("" for the name itself). */
    var roomLinkName: String
        get() = prefs.getString("room_link_name", "") ?: ""
        set(v) = prefs.edit().putString("room_link_name", v).apply()
    var roomLinkSpelling: String
        get() = prefs.getString("room_link_spelling", "") ?: ""
        set(v) = prefs.edit().putString("room_link_spelling", v).apply()
}

/** A supporter's room link (docs/supporters.md): where it leads, and whether a name is free (gui/src/supporterlinks.cpp). */
object RoomLinks {
    /** The room link's name in a text ("" for none). */
    fun nameIn(text: String): String = HostNative.text(HostNative.roomLinkName(HostNative.utf8(text)))

    fun url(name: String): String = HostNative.text(HostNative.roomLinkUrl(HostNative.utf8(name)))

    private fun read(c: HttpURLConnection): JSONObject {
        val stream = if (c.responseCode >= 400) c.errorStream else c.inputStream
        val text = stream?.use { String(it.readBytes(), Charsets.UTF_8) } ?: ""
        return runCatching { JSONObject(text) }.getOrDefault(JSONObject())
    }

    /**
     * The invite a room link leads to now, or "#q=<id>" while its streamer's viewer queue is on (docs/viewer-queue.md:
     * no invite then, one gets in line instead, QueueWait.inLink); throws with the desktop's words when it leads nowhere.
     */
    fun resolve(name: String): String {
        val o = runCatching {
            val c = URL(HostNative.text(HostNative.roomLinksServer()) + "?v=1&name=" + URLEncoder.encode(name, "UTF-8")).openConnection() as HttpURLConnection
            c.connectTimeout = 8000
            c.readTimeout = 10000
            c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
            try { read(c) } finally { c.disconnect() }
        }.getOrElse { throw IllegalStateException("The room link could not be looked up. Check your connection and try again.") }
        if (!o.optBoolean("ok")) {
            throw IllegalStateException(
                when (o.optString("error")) {
                    "no such room link" -> "There is no room link \"$name\"."
                    "the support behind this room link has ended" -> "The room link \"$name\" is not in use any more."
                    else -> "The room link could not be looked up."
                }
            )
        }
        // The streamer's viewer queue is on: in line first, the room with a ticket when it is one's turn
        val queue = o.optString("queue")
        if (Regex("[0-9a-f]{16}").matches(queue)) return "#q=$queue"
        val invite = o.optString("invite")
        if (!o.optBoolean("live") || invite.isEmpty())
            throw IllegalStateException("Nobody hosts on the room link \"$name\" right now. Try again when they have started.")
        return invite
    }

    /** Whether the name is free for this supporter key or already its own: "free", "yours", "taken", or why not. */
    fun check(name: String, key: String): String {
        val o = runCatching {
            val c = URL(HostNative.text(HostNative.roomLinksServer())).openConnection() as HttpURLConnection
            c.requestMethod = "POST"
            c.connectTimeout = 8000
            c.readTimeout = 10000
            c.doOutput = true
            c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
            c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
            val body = "v=1&action=check&name=" + URLEncoder.encode(name, "UTF-8") + "&key=" + URLEncoder.encode(key, "UTF-8")
            c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
            try { read(c) } finally { c.disconnect() }
        }.getOrElse { return "The room links could not be reached. Check your connection and try again." }
        if (!o.optBoolean("ok")) return o.optString("error").ifEmpty { "The room links did not answer." }
        return if (o.optBoolean("yours")) "yours" else if (o.optBoolean("free")) "free" else "taken"
    }
}

/** A room's chat as its panel shows it (ui/Room.kt ChatPanel): a session we joined, or one we host. */
interface ChatRoom {
    val chatLines: kotlinx.coroutines.flow.StateFlow<List<ChatLine>>
    val chatMarks: kotlinx.coroutines.flow.StateFlow<Marks>
    /** Pictures by hash: link previews' (and players'). */
    val chatPictures: kotlinx.coroutines.flow.StateFlow<Map<String, ByteArray>>
    val chatPending: kotlinx.coroutines.flow.StateFlow<List<PendingLine>>
    fun chatSay(text: String, reply: Int)
    fun chatReact(seq: Int, emoji: String, on: Boolean)
    fun chatDelete(seq: Int)
    fun chatRead(seq: Int)
}

/** Read marks, reactions and deleted messages as the core says them: {"read":{slot:seq},"reactions":{seq:{emoji:[slots]}},"deleted":[seq]}. */
fun parseMarks(json: ByteArray): Marks? = runCatching {
    val o = JSONObject(String(json, Charsets.UTF_8))
    val read = o.optJSONObject("read")?.let { r -> r.keys().asSequence().associate { it.toInt() to r.optInt(it) } }.orEmpty()
    val reactions = o.optJSONObject("reactions")?.let { r ->
        r.keys().asSequence().associate { seq ->
            val e = r.getJSONObject(seq)
            seq.toInt() to e.keys().asSequence().associate { emoji ->
                val a = e.getJSONArray(emoji)
                emoji to (0 until a.length()).map { a.getInt(it) }
            }
        }
    }.orEmpty()
    val deleted = o.optJSONArray("deleted")?.let { a -> (0 until a.length()).map { a.getInt(it) }.toSet() }.orEmpty()
    Marks(read, reactions, deleted)
}.getOrNull()
