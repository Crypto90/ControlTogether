// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.net.ConnectivityManager
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update
import org.json.JSONObject
import java.net.Inet4Address
import kotlin.concurrent.thread

/** Somebody who knocks while friends are let in by hand; for a notice, how many [more] came with them. */
data class Knock(val id: String, val name: String, val web: Boolean = false, val more: Int = 0) {
    /** "Ann wants to join", "Ann and 3 more want to join", as the desktop's note says it. */
    fun words(nameless: String): String =
        name.ifBlank { nameless } + if (more > 0) " and $more more want to join" else " wants to join"
}

/** Who is here while sharing from this device, and how friends find the room. */
data class HostRoom(
    val mode: String = "together",
    val locked: Boolean = false,
    val players: List<Player> = emptyList(),
    val pending: List<Knock> = emptyList(),
    /** The invite for the app, the link for web browsers ("" without), the room code ("" until the list keeps it). */
    val invite: String = "",
    val web: String = "",
    val code: String = "",
    val codeProblem: String = "",
    /** On the list of public rooms; why not when it should be. */
    val listed: Boolean = false,
    val listProblem: String = "",
    /** The relay: 0 off, 1 connecting, 2 connected, 3 failed; fallback: friends join this device directly instead. */
    val relay: Int = 0,
    val relayError: String = "",
    val relayFallback: Boolean = false,
    /** The meeting point, through which friends over the internet find this device: 0 off, 1 no answer yet, 2 it answers, 3 it cannot be reached. */
    val meet: Int = 0,
    /** Another host holds this invite's room there, so friends do not find this one: a new invite helps. */
    val meetTaken: Boolean = false,
    /** How often a friend found this session at the meeting point and could not get in through the two routers. */
    val unreached: Int = 0,
    /** This router gives every connection a new port (2), or no STUN server answers: some friends may not get in. */
    val mapping: Int = 0,
    val stunSilent: Boolean = false,
    /** Somebody was in this room already, also one who left since. */
    val hadFriend: Boolean = false,
    /** Once one could not get in: what helps, the easiest first, and the message to send them (with the link to try again). */
    val helpSteps: List<HelpStep> = emptyList(),
    val helpMessage: String = "",
    /** How often the list of public rooms takes a picture of the game (0: never). */
    val previewMs: Int = 0,
    /** The friends who may touch this device's screen. */
    val touching: Set<Int> = emptySet(),
    // ---- turns, each their own, chat (HostTurns.kt)
    /** One at a time: who plays, the turns, the clock. */
    val control: HostControl = HostControl(),
    /** Who may get control (the host 0, and every friend who may play). */
    val playable: List<Int> = listOf(0),
    /** Each their own controller can be offered (a game computer takes several), and each friend's player number (2 to 4). */
    val eachOwn: Boolean = false,
    val playerNumbers: Map<Int, Int> = emptyMap(),
    /** A game computer's modes and Steam's menus; null for another source. */
    val gc: HostGc? = null,
    /** The supporter's room link while it leads here, or why it does not. */
    val roomLink: String = "",
    val roomLinkProblem: String = "",
    /** Room controls (ct_host_* "room controls"): who is muted for everybody, who may use mouse and keyboard. */
    val silenced: Set<Int> = emptySet(),
    val keyMouse: Set<Int> = emptySet(),
    /** Room size: friends besides the host, and the most it can be (7, or 15 with a relay). */
    val maxGuests: Int = 7,
    val maxGuestsLimit: Int = 7,
    val systemButtons: Boolean = true,
    val mayWake: Boolean = false,
    val maySleep: Boolean = false,
    /** The console sleeps and the room stays. */
    val asleep: Boolean = false,
    /** The room's switch for mouse and keyboard (a game computer): with it on, friends one by one (keyMouse). */
    val keyMouseNewcomers: Boolean = false,
    /** The invites one by one, as the desktop's invite card has them ("" where there is none). */
    val invites: Invites = Invites(),
    /** The router's answer to UPnP: 0 off, 1 asking, 2 answered; its problem; the ports and what became of them. */
    val upnpState: Int = 0,
    val upnpProblem: Int = 0,
    val upnpPorts: List<Pair<Int, Int>> = emptyList(),
    val port: Int = 0,
    /** Who gets in now: 0 Join and play, 1 Join as viewers, 2 Ask to join. */
    val policy: Int = 2,
    /** A streamer's viewer queue (ctroom.h): on or off, its link, who plays, who waits, how it works. */
    val queue: HostQueue = HostQueue(),
) {
    /** The link everybody can open: the page for web browsers, which opens the app for one who has it; "" where browsers cannot join. */
    val webLink: String get() = invites.web.ifEmpty { web }
    /** The app's own invite, for a friend anywhere. */
    val appLink: String get() = invites.internet.ifEmpty { invite }
}

/** One viewer of the queue, as the host's state has it (ctroom.h). */
data class QueueEntry(
    val id: String, val name: String, val code: String,
    /** How it joins: "phone", "app" or "browser". */
    val kind: String,
    /** Its controller is there. */
    val ready: Boolean,
    /** "wait", "next", "called", "playing", "missed", "done", "removed". */
    val state: String,
    /** In line from 1, 0 not in line; its slot in the room (0 not in it); its connection lost while it plays. */
    val place: Int, val slot: Int, val away: Boolean,
    /** What it may use, and whether that was changed for this one. */
    val mic: Boolean, val camera: Boolean, val chat: Boolean,
    val ownMic: Boolean, val ownCamera: Boolean, val ownChat: Boolean,
) {
    companion object {
        fun parse(o: JSONObject) = QueueEntry(
            o.optString("id"), o.optString("name"), o.optString("code"), o.optString("kind"), o.optBoolean("ready"), o.optString("state"),
            o.optInt("place"), o.optInt("slot"), o.optBoolean("away"),
            o.optBoolean("mic"), o.optBoolean("camera"), o.optBoolean("chat"),
            o.optBoolean("ownMic"), o.optBoolean("ownCamera"), o.optBoolean("ownChat"),
        )
    }
}

/** A streamer's viewer queue while hosting (ctroom.h "queue", docs/viewer-queue.md). */
data class HostQueue(
    val on: Boolean = false,
    /** The way in for viewers: the room link while it leads here, else the page's "#q=" link; "" while off without one. */
    val link: String = "",
    val roomLink: Boolean = false,
    /** What the queue server said last, when it went wrong. */
    val error: String = "",
    val seats: Int = 1,
    /** 0: no limit, until Round over. */
    val turnMinutes: Int = 0,
    val subscribersFirst: Boolean = true,
    val skipAbsent: Boolean = true,
    /** Only who proved a name in the chat ("!join CODE"). */
    val twitchOnly: Boolean = false,
    /** Newcomers may get in line. */
    val open: Boolean = true,
    /** For everybody from the queue: microphone, webcam, chat. */
    val mic: Boolean = false,
    val camera: Boolean = false,
    val chat: Boolean = true,
    val round: Int = 0,
    val roundStartedAgo: Long = 0,
    val roundLeft: Long = 0,
    val playing: List<QueueEntry> = emptyList(),
    val line: List<QueueEntry> = emptyList(),
    /** It may be on (sharing through a relay); why not. */
    val allowed: Boolean = false,
    val why: String = "",
    /** Viewers at once at most: the room's size. */
    val seatsMost: Int = 1,
    /** When it came (SystemClock.uptimeMillis): the round's clock counts on from here. */
    val receivedMs: Long = 0,
    /** How many wait: a guest's copy of the host's queue has the line cut to 100; -1 the line's own size. */
    val lineCount: Int = -1,
    /** The round has a clock (roundLeft counts down). */
    val timed: Boolean = false,
    /** The host's own: a guest runs it for their stream (ctroom.h ct_host_queue_manager), that guest's slot (0 none) and name. */
    val managerSlot: Int = 0,
    val managerName: String = "",
    /** A guest's copy: the host lets us run it for our stream (docs/viewer-queue.md, "A guest runs the queue"), and the host's name. */
    val remote: Boolean = false,
    val hostName: String = "",
    /** Whose Twitch chat is read for "!join" ("" none). */
    val chatOf: String = "",
) {
    /** How many wait in line. */
    val waiting: Int get() = if (lineCount >= 0) lineCount else line.size

    companion object {
        fun parse(o: JSONObject?): HostQueue {
            if (o == null) return HostQueue()
            fun list(key: String): List<QueueEntry> = o.optJSONArray(key)?.let { a -> (0 until a.length()).map { QueueEntry.parse(a.getJSONObject(it)) } }.orEmpty()
            return HostQueue(
                on = o.optBoolean("on"), link = o.optString("link"), roomLink = o.optBoolean("roomLink"), error = o.optString("error"),
                seats = o.optInt("seats", 1), turnMinutes = o.optInt("turnMinutes"), skipAbsent = o.optBoolean("skipAbsent", true),
                subscribersFirst = o.optBoolean("subscribersFirst", true), twitchOnly = o.optBoolean("twitchOnly"),
                open = o.optBoolean("open", true), mic = o.optBoolean("mic"), camera = o.optBoolean("camera"), chat = o.optBoolean("chat", true),
                round = o.optInt("round"), roundStartedAgo = o.optLong("roundStartedAgo"), roundLeft = o.optLong("roundLeft"),
                playing = list("playing"), line = list("line"), allowed = o.optBoolean("allowed"), why = o.optString("why"),
                seatsMost = o.optInt("seatsMost", 1), receivedMs = android.os.SystemClock.uptimeMillis(),
                lineCount = o.optInt("lineCount", -1), timed = o.optBoolean("timed", o.optLong("roundLeft") > 0),
                managerSlot = o.optInt("managerSlot"), managerName = o.optString("managerName"),
                remote = o.optBoolean("remote"), hostName = o.optString("hostName"), chatOf = o.optString("chatOf"),
            )
        }
    }
}

/**
 * Who presses a viewer queue's keys (ui/ViewerQueue.kt): the host itself (HostShare), or a guest the host lets run
 * it for their stream (GuestSession; docs/viewer-queue.md, "A guest runs the queue"). The same screen for both.
 */
interface QueueRunner {
    /** The queue as the state said it last. */
    val queueNow: StateFlow<HostQueue>
    fun queueOn(on: Boolean)
    /** How it works ({"seats", "turnMinutes", "subscribersFirst", "skipAbsent", "twitchOnly", "open", "mic", "camera", "chat"}). */
    fun queueSet(choices: JSONObject)
    fun queueRoundOver()
    fun queueKeepRound()
    /** Takes a viewer out of the line, or ends its turn. */
    fun queueRemove(entry: String)
    /** What one viewer may use: which 0 microphone, 1 webcam, 2 chat. */
    fun queueOwn(entry: String, which: Int, on: Boolean)
    /** The host takes it back from the guest who runs it (a guest has nothing to take back). */
    fun queueTakeBack() {}
}

/** For the app over the internet, in the same network and over IPv6, and for everybody (the link to the page for web browsers). */
data class Invites(val internet: String = "", val lan: String = "", val ipv6: String = "", val web: String = "")

/** How sharing starts: what the share sheet chose and what Settings › Hosting says. */
data class HostSetup(
    /** 0 Join and play, 1 Join as viewers, 2 Ask to join. */
    val policy: Int,
    val listed: Boolean,
    val title: String,
    val game: String,
    val lang: String,
    /** "ps5", "ps4", "pc" (a game computer) or "" (this device). */
    val console: String,
    val gameComputer: Boolean,
    val device: Boolean,
    /** The running game's title id (a PS5's or PS4's, PPSA01234), for its picture in the list; "" when unknown. */
    val titleId: String = "",
    /** Live picture in the list. */
    val preview: Boolean = true,
    /** Room size, as the Host page chose it: friends besides the host (1 to 7, 15 with a relay). */
    val maxGuests: Int = 7,
    /** Who controls, as the Host page chose it: 0 Together, 1 One at a time, 2 Only me, 3 Each their own. */
    val mode: Int = 0,
    /** Just talk: no game at all, the players talk, write and see each other (ct_host_share_talk). */
    val talk: Boolean = false,
) {
    fun roomJson(cover: String = ""): String = JSONObject()
        .put("public", listed).put("title", title.trim()).put("game", game.trim()).put("lang", lang)
        .put("console", console).put("titleId", titleId).put("gc", gameComputer).put("cover", cover)
        .toString()
}

/**
 * A host made on this device (Native.hostNew), not started yet, as Settings › Hosting and Network &
 * invites have it: the meeting point, one's own servers, web browsers, the relay, the supporter key,
 * the ports and the router (UPnP). Why the relay cannot be used, or null.
 */
internal fun setUpHost(context: Context, keep: Keep, h: Long): String? {
    Native.hostNetwork(h, keep.meet, keep.stun)
    // One's own meeting point, list of rooms and page (Settings › Network & invites)
    Options(context).let { o -> SettingsNative.hostSetServers(h, o.meetServer, o.roomsServer, o.pageServer) }
    Native.hostWeb(h, keep.hostWeb)
    val relay = keep.relayMode
    val problem = if (relay == 0) null else Native.hostRelay(h, relay, if (relay == 1) keep.relayKey.ifBlank { keep.supporterKey } else keep.relayLink)
    if (keep.supporterKey.isNotBlank()) Native.hostSupporter(h, keep.supporterKey)
    if (!Native.hostPorts(h, keep.hostPort, keep.hostWebPort)) Native.hostPorts(h, 0, 0)
    Native.hostPublicAddress(h, keep.hostAddress)
    Native.hostUpnp(h, keep.hostUpnp)
    return problem
}

/**
 * Sharing with friends from this device (ct_host_*), the desktop app's Host page in short: one's
 * own console or game computer (its picture and sound to the friends too, everybody's controllers
 * mixed back to it), or this device's own screen and sound (DeviceCapture), which friends watch.
 * The invite, the link for web browsers, the room code, the public room, the relay, the voice chat.
 */
class HostShare(
    private val context: Context, private val keep: Keep, private val name: String, avatar: ByteArray?, startSetup: HostSetup,
    /** The UI pictures' room (startForTest): nothing outside this device hears of it, its link and code are made up. */
    private val test: Boolean = false,
) : HostListener, ChatRoom, QueueRunner {
    /** How sharing started, and what is shared now: another source in the same room changes it (sharing(), switchToTalk()). */
    var setup by mutableStateOf(startSetup)
        private set
    private val lock = Any()
    private var handle = 0L
    private val _room = MutableStateFlow(HostRoom())
    val room: StateFlow<HostRoom> = _room
    private val _friendCard = MutableStateFlow(FriendCardState())
    /** The card while nobody is here yet, or when a friend could not get in (ui/FirstFriendCard.kt): what was closed of it in this room. */
    val friendCard: StateFlow<FriendCardState> = _friendCard
    fun closeFriendCard() = _friendCard.update { it.closed(_room.value) }
    private val _chat = MutableStateFlow<List<ChatLine>>(emptyList())
    val chat: StateFlow<List<ChatLine>> = _chat
    private val _problem = MutableStateFlow("")
    val problem: StateFlow<String> = _problem
    private val _pictures = MutableStateFlow<Map<String, ByteArray>>(emptyMap())
    /** Players' pictures by their hash (Player.avatar). */
    val pictures: StateFlow<Map<String, ByteArray>> = _pictures
    private val _talking = MutableStateFlow(false)
    val talking: StateFlow<Boolean> = _talking
    private val _muted = MutableStateFlow(false)
    val muted: StateFlow<Boolean> = _muted
    /** Friends' webcams, the newest picture of each (JPEG) by slot; ours on or off, and its newest picture. */
    private val _cams = MutableStateFlow<Map<Int, ByteArray>>(emptyMap())
    val cams: StateFlow<Map<Int, ByteArray>> = _cams
    private val _camera = MutableStateFlow(false)
    val camera: StateFlow<Boolean> = _camera
    private val _ownCam = MutableStateFlow<ByteArray?>(null)
    val ownCam: StateFlow<ByteArray?> = _ownCam
    /** Whether sharing has started (the invite is there). */
    private val _started = MutableStateFlow(false)
    val started: StateFlow<Boolean> = _started
    val device get() = setup.device
    /** Just talk: nothing is shared, the players talk, write and see each other. */
    val talk get() = setup.talk
    /** Called with the number of people here (the host too) when it changes: the notification says it. */
    var onCount: ((Int) -> Unit)? = null
    private var capture: DeviceCapture? = null
    /** What the game shows now (one's console's picture, or this device's screen), for the list's picture of the room. */
    var snapshot: (((android.graphics.Bitmap?) -> Unit) -> Unit)? = null
    @Volatile private var closed = false
    /** The game's picture on Sony's image server, once found (a public room's): for friends' cards too. */
    @Volatile private var coverUrl = ""
    private var facesSent: List<String>? = null
    private val voices = HashMap<Int, AudioOut>()
    /** Our own music to the room ("Your music"), and a friend's while it plays: from when sharing starts. */
    val music = OwnMusic(context, hosting = true).also { it.volume = keep.musicVolume / 100f }
    /** Our messages on their way (their preview being made). */
    private val _pending = MutableStateFlow<List<PendingLine>>(emptyList())
    val pending: StateFlow<List<PendingLine>> = _pending
    private var pendingKey = 0
    private val mic = MicIn { pcm, count, rate -> synchronized(lock) { if (handle != 0L) Native.hostMic(handle, pcm, count, rate) } }
    /** Emotes: the packs we may send (our proofs; a supporter every one). Above init: roomSetup reads it there,
     *  and Kotlin sets properties up in the order they are written (below it, the lazy was still null). */
    val emotePacks: List<String> by lazy { Emotes.packs(keep.proofs, keep.installationSeed) }

    init {
        val relay = keep.relayMode
        // Eight in the room with the host, sixteen with a relay; as many as the Host page chose
        val h = Native.hostNew(name, avatar, setup.maxGuests.coerceIn(1, if (relay != 0) 15 else 7), setup.policy, this)
        handle = h
        if (h == 0L) _problem.value = "Sharing could not start here."
        else {
            if (test) {
                // No meeting point, so no list of rooms and no room code either; no router asked, no browser's way in
                Native.hostNetwork(h, false, "off")
                Native.hostWeb(h, false)
            } else setUpHost(context, keep, h)?.let { _problem.value = "The relay: $it Change it in Settings › Hosting." }
            Native.hostRoom(h, setup.roomJson())
            // One's nameplate and entrance, which the app checked one owns: everybody sees them
            Native.hostPlate(h, keep.ownPlate())
            Native.hostEntrance(h, keep.ownEntrance())
            // One's controller in front of the cover in the list: a bought skin with its proof, which this
            // installation's key signs for the room (a supporter's skin needs none)
            val look = keep.ownLook()
            keep.ownPad(look)?.let { pad ->
                if (pad.skin) Native.hostPad(h, 2, pad.id, "", pad.shape, look.proof, look.seed.takeIf { look.proof.isNotEmpty() })
                else Native.hostPad(h, 1, pad.colour, pad.own, pad.shape, "", null)
            }
            roomSetup(h)
            // A public room shows the game's picture from Sony's catalog
            if (setup.listed && setup.titleId.isNotEmpty()) thread(name = "ct-cover") {
                val cover = Covers.find(setup.titleId)
                if (cover.isNotEmpty()) call { Native.hostRoom(it, setup.roomJson(cover)) }
                coverUrl = cover
            }
        }
    }

    /** Your game night (GameNight.kt): sharing's half second, as Native.nightStepHost says it; 0 once it is over. */
    fun nightStep(night: Long): Long = synchronized(lock) { if (handle != 0L && !closed) Native.nightStepHost(night, handle) else 0L }

    /** While the room is on the list and it takes pictures: one of the game as often as it wants. */
    private fun pictures() = thread(name = "ct-room-picture") {
        var next = 0L
        while (!closed) {
            Thread.sleep(1000)
            val every = _room.value.previewMs
            val take = snapshot
            // No picture of the screen for the list while streamer mode is on, as the desktop's
            if (every <= 0 || take == null || Streamer.on || System.currentTimeMillis() < next) continue
            next = System.currentTimeMillis() + maxOf(every, 15000)
            take { bitmap ->
                if (bitmap != null) thread(name = "ct-room-jpeg") {
                    val jpeg = jpegWithin(bitmap, 640, 360, 48 * 1024)
                    if (jpeg != null) call { Native.hostRoomPicture(it, jpeg) }
                }
            }
        }
    }

    /** The players' pictures for the list, 64 x 64, in the order of the players (the host first), when they change. */
    @Synchronized
    private fun faces() {
        if (!setup.listed) return
        val players = _room.value.players
        val pics = _pictures.value
        val key = players.map { it.avatar.takeIf { a -> pics.containsKey(a) } ?: "" }
        if (key == facesSent) return
        facesSent = key
        thread(name = "ct-room-faces") {
            val list = key.map { hash ->
                if (hash.isEmpty()) null else runCatching {
                    val bytes = pics[hash] ?: return@runCatching null
                    val b = Pictures.decode(bytes, 64) ?: return@runCatching null
                    val side = minOf(b.width, b.height)
                    val square = android.graphics.Bitmap.createBitmap(b, (b.width - side) / 2, (b.height - side) / 2, side, side)
                    jpegWithin(android.graphics.Bitmap.createScaledBitmap(square, 64, 64, true), 64, 64, 8 * 1024)
                }.getOrNull()
            }
            call { Native.hostRoomFaces(it, list.toTypedArray()) }
        }
    }

    /** A JPEG of `b` within w x h and `most` bytes, or null. */
    private fun jpegWithin(b: android.graphics.Bitmap, w: Int, h: Int, most: Int): ByteArray? {
        val scale = minOf(w.toFloat() / b.width, h.toFloat() / b.height, 1f)
        val sized = if (scale < 1f) android.graphics.Bitmap.createScaledBitmap(b, (b.width * scale).toInt().coerceAtLeast(1), (b.height * scale).toInt().coerceAtLeast(1), true) else b
        var quality = 80
        while (quality >= 30) {
            val out = java.io.ByteArrayOutputStream()
            sized.compress(android.graphics.Bitmap.CompressFormat.JPEG, quality, out)
            if (out.size() <= most) return out.toByteArray()
            quality -= 12
        }
        return null
    }

    /** Starts sharing what `session` plays; the invite comes into `room`. */
    fun start(session: ConsoleSession) {
        if (_problem.value.isNotEmpty()) return
        thread(name = "ct-host-start") {
            val h = synchronized(lock) { handle }
            if (h == 0L) return@thread
            if (!begin(h)) return@thread
            session.shareWith(h)
            // Who controls, as the Host page chose it (each their own once the game computer is shared)
            if (setup.mode != 0) call { Native.hostMode(it, setup.mode) }
        }
    }

    /** This device while shared: what its encoder sends now (kbit/s) and Auto's for its picture; null while nothing is shared. */
    fun deviceBitrate(): Pair<Int, Int>? = synchronized(lock) { capture?.let { it.kbpsNow to it.autoKbps } }

    /**
     * This device while shared (the room panel's Sharing, kept as Settings › This device keeps them): the bit rate
     * (kbit/s, 0 Auto) and the sound ("" what the apps play, "none", an app's package), taken at once.
     */
    fun setDeviceBitrate(kbps: Int) {
        Options(context).deviceKbps = kbps
        synchronized(lock) { capture }?.setBitrate(kbps)
    }

    fun setDeviceSound(from: String) {
        Options(context).deviceSound = from
        synchronized(lock) { capture }?.setSound(from)
    }

    /** Just talk: sharing starts with no game at all; the players talk, write and see each other. */
    fun startTalk() {
        if (_problem.value.isNotEmpty()) return
        thread(name = "ct-host-start") {
            val h = synchronized(lock) { handle }
            if (h == 0L || !begin(h)) return@thread
            call { Native.hostShareTalk(it) }
        }
    }

    /** Starts sharing this device's own screen and sound from `c`, which has its projection already. */
    fun startDevice(c: DeviceCapture) {
        if (_problem.value.isNotEmpty()) {
            c.stop()
            return
        }
        thread(name = "ct-host-start") {
            val h = synchronized(lock) { handle }
            // Started already: another source in the same room (the room panel's Change…)
            if (h == 0L || (!_started.value && !begin(h))) {
                c.stop()
                return@thread
            }
            Native.hostShareDevice(h, c.width, c.height, c.fps)
            // What was shared before is let go of now (another source in the same room)
            afterDeviceShared?.invoke()
            afterDeviceShared = null
            synchronized(lock) { capture = c }
            snapshot = { done -> c.snapshot(done) }
            c.onVideo = { buf, offset, size -> synchronized(lock) { if (handle != 0L) Native.hostDeviceVideo(handle, buf, offset, size) } }
            c.onAudio = { pcm, frames -> synchronized(lock) { if (handle != 0L) Native.hostDeviceAudio(handle, pcm, frames, 2, 48000) } }
            if (!c.begin()) _problem.value = "This device's screen could not be shared."
        }
    }

    /**
     * What is shared now, the room staying (the room panel's Change…): this device's screen goes (its capture
     * stops), the console or game computer that plays here now is shared, or nothing (Just talk). The guests
     * see the new picture as it comes; the room, the invites and who is in stay.
     */
    fun stopDevice() {
        val c = synchronized(lock) { capture.also { capture = null } }
        c?.onVideo = null
        c?.onAudio = null
        c?.stop()
    }

    fun sharing(session: ConsoleSession, console: String, gameComputer: Boolean, game: String = "") {
        stopDevice()
        session.shareWith(synchronized(lock) { handle }.takeIf { it != 0L } ?: return)
        sourceName = session.name
        snapshot = { done -> session.snapshot(done) }
        switched(setup.copy(device = false, talk = false, console = console, gameComputer = gameComputer, game = game.ifBlank { setup.game }))
    }

    fun switchToTalk() {
        stopDevice()
        snapshot = null
        call { Native.hostShareTalk(it) }
        switched(setup.copy(device = false, talk = true, console = "", gameComputer = false, game = ""))
    }

    /** Once this device's screen is shared (startDevice()): what played before may go. */
    @Volatile var afterDeviceShared: (() -> Unit)? = null

    /** This device's screen is about to be shared in the same room (startDevice() follows with its capture). */
    fun sharingDevice() = switched(setup.copy(device = true, talk = false, console = "", gameComputer = false, game = ""))

    private fun switched(next: HostSetup) {
        setup = next
        // The public list and friends' cards say what is played now
        call { Native.hostRoom(it, next.roomJson(coverUrl)) }
    }

    /**
     * The UI pictures (ui-pictures.sh): the room opened without anything shared, for the page of this
     * device shared. Made with `test`: a room on this device alone (no meeting point, no list, no
     * router), whose link and room code are made up, so that the whole page shows (onState).
     */
    fun startForTest() {
        thread(name = "ct-host-start") {
            val h = synchronized(lock) { handle }
            if (h != 0L) begin(h)
        }
    }

    private fun begin(h: Long): Boolean {
        var answer = Native.hostStart(h, localAddress())
        // The UDP port of Settings › Hosting is taken here (another app has it): any free one then
        if (answer.startsWith("!") && keep.hostPort != 0 && Native.hostPorts(h, 0, 0)) answer = Native.hostStart(h, localAddress())
        if (answer.startsWith("!")) {
            _problem.value = answer.substring(1)
            return false
        }
        _room.value = _room.value.copy(invite = Rooms.shown(answer)).let { if (test) madeUp(it) else it }
        music.attachHost(h, keep.musicGuestsControl, keep.musicGuestsPlay)
        startedExtras(h)
        _started.value = true
        if (setup.listed) pictures()
        return true
    }

    // ---- room controls: the desktop's player menu, room panel and Network page

    /** Before sharing starts: the room's choices kept from the last time. */
    private fun roomSetup(h: Long) {
        // Emotes: the packs we may send, the one chosen last, the controller's wheel while shared
        HostNative.setEmotes(h, emotePacks.joinToString(",").toByteArray(), keep.emotePack.toByteArray(), keep.emoteWheel)
        Native.hostPreview(h, setup.preview)
        if (!setup.device && !setup.talk) {
            Native.hostSystemButtons(h, keep.hostSystemButtons)
            Native.hostMaySleep(h, keep.hostMaySleep)
            // Only one's own console sleeps and wakes from here (not a game computer)
            Native.hostMayWake(h, keep.hostKeepRoomAsleep && !setup.gameComputer)
            if (setup.gameComputer) Native.hostKeyMouseNewcomers(h, keep.hostKeyMouse)
        }
    }

    /** Let them play, or Only let them watch. */
    fun letPlay(slot: Int, on: Boolean) = call { Native.hostCanControl(it, slot, on) }
    /** Mute for everybody, or Let everybody hear them again. */
    fun silence(slot: Int, on: Boolean) = call { Native.hostSilence(it, slot, on) }
    /** Remove and block. */
    fun block(slot: Int) = call { Native.hostBlock(it, slot) }
    /** Room size: friends besides the host. */
    fun roomSize(n: Int) = call { Native.hostMaxGuests(it, n) }
    /** Make a new invite: the ones handed out stop working, who is in stays; the new one is copied, as on the desktop. */
    fun newInvite() {
        copyNext = true
        call { Native.hostNewInvite(it) }
    }
    /** End for everyone, new invite: everybody leaves, the chat starts empty, the game goes on. */
    fun startOver() {
        copyNext = true
        call { Native.hostStartOver(it) }
        _chat.value = emptyList()
    }
    @Volatile private var copyNext = false
    /** Who gets in from now on (kept for the next sharing too). */
    fun joinPolicy(p: Int) {
        if (setup.device) keep.hostPolicy = p.coerceAtLeast(1) else keep.hostPolicy = p
        call { Native.hostJoinPolicy(it, p) }
    }

    /** Who talks now (a voice louder than a murmur marks its friend for half a second), as a guest's session has it. */
    private val _speaking = MutableStateFlow<Set<Int>>(emptySet())
    val speaking: StateFlow<Set<Int>> = _speaking
    private val heardAt = HashMap<Int, Long>()
    /** Voices on or off for us (the stream menu's Voices on). */
    private val _voicesHeard = MutableStateFlow(true)
    val voicesHeard: StateFlow<Boolean> = _voicesHeard
    fun setVoicesHeard(on: Boolean) { _voicesHeard.value = on }
    /** The display on the game picture (web/hud.html) while one's own console is shared: the same as a guest's gets. */
    @Volatile var display: DisplayFeed? = null
        set(value) {
            field = value
            catchUp(value ?: return)
        }

    /** What came before a display was there: the players' pictures and skins, the state, the webcams. */
    fun catchUp(feed: DisplayFeed) {
        _pictures.value.forEach { (hash, data) -> feed.blob(hash, data, false) }
        skinFiles.forEach { (hash, data) -> feed.blob(hash, data, true) }
        if (lastDisplayState.isNotEmpty()) feed.state(lastDisplayState)
        _cams.value.forEach { (slot, jpeg) -> feed.cam(slot, jpeg) }
    }
    @Volatile private var lastDisplayState = ""

    private fun noteVoice(slot: Int, pcm: ShortArray, count: Int) {
        var peak = 0
        for (i in 0 until count) peak = maxOf(peak, kotlin.math.abs(pcm[i].toInt()))
        val now = android.os.SystemClock.uptimeMillis()
        synchronized(heardAt) {
            if (peak > 1500) heardAt[slot] = now
            val talking = heardAt.filterValues { now - it < 500 }.keys
            if (talking != _speaking.value) _speaking.value = talking.toSet()
        }
    }

    private val _mutedHere = MutableStateFlow<Set<Int>>(emptySet())
    /** Friends whose voice this device does not play (Mute %1 for me); the others still hear them. */
    val mutedHere: StateFlow<Set<Int>> = _mutedHere
    fun muteHere(slot: Int, on: Boolean) = _mutedHere.update { if (on) it + slot else it - slot }

    /** The console of the room that stayed is being woken; the host wakes it from the panel. */
    val waking = MutableStateFlow(false)
    var wakeOwn: (() -> Unit)? = null
    fun systemButtons(on: Boolean) {
        keep.hostSystemButtons = on
        call { Native.hostSystemButtons(it, on) }
    }
    fun maySleep(on: Boolean) {
        keep.hostMaySleep = on
        call { Native.hostMaySleep(it, on) }
    }
    /** Room stays while it sleeps: friends can wake the console. */
    fun keepRoomAsleep(on: Boolean) {
        keep.hostKeepRoomAsleep = on
        call { Native.hostMayWake(it, on) }
    }
    /** Mouse and keyboard (a game computer): for one friend, and the room's switch for it at all; nobody has them by coming in. */
    fun keyMouse(slot: Int, on: Boolean) = call { Native.hostKeyMouse(it, slot, on) }
    fun keyMouseNewcomers(on: Boolean) {
        keep.hostKeyMouse = on
        call { Native.hostKeyMouseNewcomers(it, on) }
    }
    /** The console sleeps and the room stays (the session with it may end), or not any more. */
    fun asleep(on: Boolean) = call { Native.hostAsleep(it, on) }
    /** One's own console awake again: shared from now on, in the room that stayed. */
    fun shareAgain(session: ConsoleSession) = call { session.shareWith(it) }

    private val _knocked = MutableStateFlow<Knock?>(null)
    /** Who knocked last (the note over the game picture), until the app has shown it. */
    val knocked: StateFlow<Knock?> = _knocked
    fun knockShown() { _knocked.value = null }
    /** A friend asks to wake the sleeping console; the last one out put it to rest (their name). */
    var onWake: ((String) -> Unit)? = null
    var onSlept: ((String) -> Unit)? = null

    /** The pack the wheel and the picker send from, as kept. */
    fun keepPack(): String = keep.emotePack

    fun setEmotePack(pack: String) {
        keep.emotePack = pack
        call { HostNative.setEmotes(it, emotePacks.joinToString(",").toByteArray(), pack.toByteArray(), keep.emoteWheel) }
    }

    /** Our emote: to everybody, and back on the display at once. False sooner than a second after the last. */
    fun emote(pack: String, index: Int): Boolean {
        val h = handle
        return h != 0L && pack in emotePacks && HostNative.emote(h, pack.toByteArray(), index)
    }

    override fun onEmote(json: ByteArray) {
        val text = String(json, Charsets.UTF_8)
        // Create held and the right stick pressed: the player's own Save clip (Clips.kt)
        if (text == "{\"keep\":true}") {
            Clips.onCombo?.invoke()
            return
        }
        display?.emote(text)
        LiveStream.hostFeed(this)?.emote(text)
    }

    /** We saved a clip of the last `seconds`: everybody in the session reads it. */
    fun tellClip(seconds: Int) = call { ClipNative.tellHost(it, seconds) }

    override fun onEvent(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val name = o.optString("name")
        when (o.optString("event")) {
            "knock" -> {
                val k = Knock(o.optString("id"), name, o.optBoolean("web"), o.optInt("more"))
                _knocked.value = k
                // This device: the app is not in front, a notification says it
                if (setup.device) HostingService.knock(context, k)
            }
            "wake" -> onWake?.invoke(name)
            "sleep" -> onSlept?.invoke(name)
        }
    }

    fun mode(m: Int) = call { Native.hostMode(it, m) }
    /** Lets a friend touch this device's screen (RemoteTouch, which the user turns on in Android's settings), or not. */
    fun letTouch(slot: Int, on: Boolean) = call { Native.hostDesktop(it, slot, on) }
    fun admit(k: Knock, allow: Boolean) = call { Native.hostAdmit(it, k.id, allow) }
    fun kick(slot: Int) = call { Native.hostKick(it, slot) }
    fun lock(on: Boolean) = call { Native.hostLock(it, on) }
    /** Writes in the chat as the desktop's host: :shortcodes: as emoji, a link's preview where "Preview links I post" is on. */
    fun say(text: String, reply: Int = 0) {
        val t = text.trim()
        if (t.isEmpty() || closed) return
        val line = PendingLine(synchronized(lock) { ++pendingKey }, RoomNative.text(RoomNative.chatEmoji(RoomNative.utf8(t))), reply)
        val previews = keep.linkPreviews
        if (previews && RoomNative.chatFirstLink(RoomNative.utf8(t)).isNotEmpty()) _pending.update { it + line }
        thread(name = "ct-host-chat") {
            val made = if (previews) runCatching { LinkPreview.make(line.text) }.getOrNull() else null
            call {
                RoomNative.hostChatEmbed(it, RoomNative.utf8(t), reply, RoomNative.utf8(made?.url ?: ""), RoomNative.utf8(made?.site ?: ""),
                    RoomNative.utf8(made?.title ?: ""), RoomNative.utf8(made?.description ?: ""), made?.jpeg)
            }
            _pending.update { list -> list.filterNot { it.key == line.key } }
        }
    }

    /** "Guests control the music" and "Guests play music to the room", kept for the next time. */
    fun musicGuests(control: Boolean, play: Boolean) {
        keep.musicGuestsControl = control
        keep.musicGuestsPlay = play
        music.guests(control, play)
    }

    /** Our Spotify Jam for the room ("" none): friends get Join the Jam. False when it is no Jam's link. */
    private val _jam = MutableStateFlow("")
    val jam: StateFlow<String> = _jam
    fun jam(link: String): Boolean {
        var ok = false
        call { ok = SettingsNative.hostSetJam(it, link.trim()) }
        if (ok) _jam.value = link.trim()
        return ok
    }

    /** The voice chat: the microphone open or not (the app asked for it first), muted or not. */
    fun talk(on: Boolean) {
        _talking.value = on
        if (!on) _muted.value = false
        call { Native.hostSetMic(it, on, _muted.value) }
        if (on) mic.start() else mic.stop()
    }

    /** Our webcam on or off, as everybody sees it (the app asked for the camera first); while on, sendCam() its pictures. */
    fun setCamera(on: Boolean) {
        _camera.value = on
        if (!on) _ownCam.value = null
        call { Native.hostCamera(it, on) }
    }

    fun sendCam(jpeg: ByteArray) {
        if (!_camera.value) return
        _ownCam.value = jpeg
        call { Native.hostCam(it, jpeg) }
    }

    override fun onCam(slot: Int, jpeg: ByteArray) {
        _cams.value = _cams.value + (slot to jpeg)
        display?.cam(slot, jpeg)
        LiveStream.hostFeed(this)?.cam(slot, jpeg)
    }

    fun mute(on: Boolean) {
        _muted.value = on
        call { Native.hostSetMic(it, _talking.value, on) }
    }

    private inline fun call(f: (Long) -> Unit) {
        synchronized(lock) { if (handle != 0L) f(handle) }
    }

    fun close() {
        closed = true
        stopExtras()
        mic.stop()
        val (h, c) = synchronized(lock) {
            val pair = handle to capture
            handle = 0L
            capture = null
            pair
        }
        c?.stop()
        synchronized(voices) {
            voices.values.forEach { it.release() }
            voices.clear()
        }
        if (h != 0L) thread(name = "ct-host-end") {
            music.detach() // before the host it belongs to
            Native.hostFree(h)
        }
        else music.detach()
    }

    /** This device's address on its Wi-Fi or wired network, for friends at home; the meeting point finds it for the rest. */
    private fun localAddress(): String = runCatching {
        val cm = context.getSystemService(ConnectivityManager::class.java)
        val props = cm.getLinkProperties(cm.activeNetwork) ?: return ""
        props.linkAddresses.map { it.address }.firstOrNull { it is Inet4Address && !it.isLoopbackAddress }?.hostAddress ?: ""
    }.getOrDefault("")

    /** Going live (LiveStream): the host for its flags (LIVE, left out of streams) and its Twitch login. */
    fun withLiveHandle(f: (Long) -> Unit) = call(f)

    /** The viewer queue as the host's state has it last (ctroom.h "queue"), for the stream's scenes (LiveStream). */
    @Volatile var queueJson: JSONObject = JSONObject()
        private set
    private val _queueNow = MutableStateFlow(HostQueue())
    override val queueNow: StateFlow<HostQueue> = _queueNow

    /** The room as the core said it last, whole, for the companion. */
    @Volatile var stateNow: StateNow? = null
        private set

    override fun onState(json: ByteArray) {
        val text = String(json, Charsets.UTF_8)
        val o = runCatching { JSONObject(text) }.getOrNull() ?: return
        stateNow = StateNow(text)
        o.optJSONObject("queue")?.let { queueJson = it }
        LiveStream.hostState(this, o) // the stream's display: the same players a guest sees
        displayState(o)
        val pl = o.optJSONArray("players")
        val players = (0 until (pl?.length() ?: 0)).map { pl!!.getJSONObject(it) }.map {
            Player(it.optInt("slot"), it.optString("name"), it.optBoolean("host"), it.optBoolean("inControl"), it.optBoolean("canControl"),
                it.optInt("controller"), it.optBoolean("web"), it.optBoolean("supporter"), false, it.optInt("battery", 255), it.optInt("media"), it.optString("avatar"),
                pad = PadLook.ofPlayer(it.optJSONObject("look"), it.optInt("controller")), skinHash = it.optJSONObject("look")?.optString("skin").orEmpty(),
                plate = it.optString("plate"), camBlocked = it.optBoolean("camBlocked"), chatBlocked = it.optBoolean("chatBlocked"),
                fromQueue = it.optBoolean("fromQueue"), runsQueue = it.optBoolean("runsQueue"))
        }
        val pe = o.optJSONArray("pending")
        val pending = (0 until (pe?.length() ?: 0)).map { pe!!.getJSONObject(it) }.map { Knock(it.optString("id"), it.optString("name"), it.optBoolean("web")) }
        // The project's relay is gone, and the room is private since: it does not go back on the list by itself
        if (o.optBoolean("madePrivate") && setup.listed) setup = setup.copy(listed = false)
        val before = _room.value
        val invite = o.optString("invite").takeIf { it.isNotEmpty() }?.let { Rooms.shown(it) } ?: before.invite
        val extras = extrasOf(o)
        _room.value = HostRoom(
            mode = o.optString("mode"), locked = o.optBoolean("locked"), players = players, pending = pending,
            invite = invite, web = o.optString("web"), code = o.optString("code"), codeProblem = o.optString("codeProblem"),
            listed = o.optBoolean("listed"), listProblem = o.optString("listProblem"),
            relay = o.optInt("relay"), relayError = o.optString("relayError"), relayFallback = o.optBoolean("relayFallback"),
            meet = o.optInt("meet"), meetTaken = o.optBoolean("meetTaken"), unreached = o.optInt("unreached"), mapping = o.optInt("mapping"), stunSilent = o.optBoolean("stunSilent"), hadFriend = o.optBoolean("hadFriend"),
            helpSteps = helpSteps(o.optJSONArray("helpSteps")), helpMessage = o.optString("helpMessage"),
            previewMs = o.optInt("previewMs"),
            touching = (0 until (pl?.length() ?: 0)).map { pl!!.getJSONObject(it) }.filter { it.optBoolean("desktop") }.map { it.optInt("slot") }.toSet(),
            silenced = (0 until (pl?.length() ?: 0)).map { pl!!.getJSONObject(it) }.filter { it.optBoolean("silenced") }.map { it.optInt("slot") }.toSet(),
            keyMouse = (0 until (pl?.length() ?: 0)).map { pl!!.getJSONObject(it) }.filter { it.optBoolean("keyMouse") }.map { it.optInt("slot") }.toSet(),
            maxGuests = o.optInt("maxGuests", 7), maxGuestsLimit = o.optInt("maxGuestsLimit", 7),
            systemButtons = o.optBoolean("systemButtons", true), mayWake = o.optBoolean("guestsMayWake"), maySleep = o.optBoolean("guestsMaySleep"),
            asleep = o.optBoolean("asleep"), keyMouseNewcomers = o.optBoolean("keyMouseNewcomers"),
            invites = o.optJSONObject("invites")?.let {
                Invites(shownOrEmpty(it.optString("internet")), shownOrEmpty(it.optString("lan")), shownOrEmpty(it.optString("ipv6")), it.optString("web"))
            } ?: Invites(),
            upnpState = o.optJSONObject("upnp")?.optInt("state") ?: 0, upnpProblem = o.optJSONObject("upnp")?.optInt("problem") ?: 0,
            upnpPorts = o.optJSONObject("upnp")?.optJSONArray("ports")?.let { a ->
                (0 until a.length()).map { a.getJSONObject(it) }.map { it.optInt("port") to it.optInt("outcome") }
            } ?: emptyList(),
            port = o.optInt("port"), policy = o.optInt("policy", setup.policy),
            queue = HostQueue.parse(o.optJSONObject("queue")),
        ).let(extras).let { if (test) madeUp(it) else it }
        _friendCard.update { it.after(before, _room.value) }
        _queueNow.value = _room.value.queue
        // A guest runs the queue and changed how it works: kept for the next time, as one's own choices (as the desktop's)
        _room.value.queue.let { q -> if (q.managerSlot != 0 && !test) hostKeep.keepQueueOf(q) }
        // After a new invite, the new one to send, as the desktop copies it
        if (copyNext && invite != before.invite) {
            copyNext = false
            android.os.Handler(android.os.Looper.getMainLooper()).post {
                runCatching {
                    (context.getSystemService(Context.CLIPBOARD_SERVICE) as android.content.ClipboardManager)
                        .setPrimaryClip(android.content.ClipData.newPlainText("Invite", invite))
                }
            }
        }
        if (players.size != before.players.size) onCount?.invoke(players.size)
        if (setup.device && pending.isEmpty() && before.pending.isNotEmpty()) HostingService.knocksAnswered(context)
        faces()
        afterState(o, before)
    }

    /** The UI pictures' room: a link, invites and a room code in the right form, which lead to nobody. */
    private fun madeUp(r: HostRoom): HostRoom {
        val invite = r.invite.ifEmpty { "controltogether://192.168.1.20:9410/AbCdEfGhIjKlMnOp" }
        return r.copy(invite = invite, web = DemoRoom.LINK, code = "2718 2818 2845", codeProblem = "",
            invites = Invites(internet = invite.replace("192.168.1.20", "203.0.113.7"), lan = invite, web = DemoRoom.LINK))
    }

    private fun shownOrEmpty(text: String) = if (text.isEmpty()) "" else Rooms.shown(text)

    override fun onChat(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val e = o.optJSONObject("embed")
        val line = ChatLine(seq = o.optInt("seq"), up = 0, slot = o.optInt("slot"), name = o.optString("name"), text = o.optString("text"),
            own = o.optBoolean("own"), history = false, reply = o.optInt("reply"), time = o.optLong("time"),
            embed = e?.let { Embed(it.optString("url"), it.optString("site"), it.optString("title"), it.optString("description"), it.optString("image")) })
        _chat.value = (_chat.value.filterNot { it.seq == line.seq } + line).takeLast(200)
    }

    /** Friends' voices, each its own player, at the voices' volume. */
    override fun onAudio(stream: Int, pcm: ShortArray, count: Int, channels: Int, rate: Int) {
        if (stream - 16 in _mutedHere.value) return // Mute %1 for me
        if (stream >= 16) noteVoice(stream - 16, pcm, count)
        if (!_voicesHeard.value) return // Voices off
        val out = synchronized(voices) { voices.getOrPut(stream) { AudioOut(voice = true) } }
        out.volume = keep.voiceVolume / 100f
        out.write(pcm, count, channels, rate)
    }

    /** Guests' skins' files, by hash (Player.skinHash), checked. */
    private val skinFiles = java.util.concurrent.ConcurrentHashMap<String, ByteArray>()
    fun skinFile(hash: String): ByteArray? = if (hash.isEmpty()) null else skinFiles[hash]

    override fun onBlob(hash: String, data: ByteArray) {
        // A guest's controller skin (the core sends them with the pictures): drawn only when it is the project's
        if (data.size > 4 && data[0] == 'P'.code.toByte() && data[1] == 'S'.code.toByte() && data[2] == 'K'.code.toByte() && data[3] == 'N'.code.toByte()) {
            if (Native.skinCheck(data)) {
                skinFiles[hash] = data
                display?.blob(hash, data, true)
                LiveStream.hostFeed(this)?.blob(hash, data, true)
            }
            return
        }
        _pictures.value = _pictures.value + (hash to data)
        display?.blob(hash, data, false)
        LiveStream.hostFeed(this)?.blob(hash, data, false)
        faces()
    }

    /** The state for the display on the game picture: the host is "you" there. */
    private fun displayState(o: JSONObject) {
        val state = JSONObject(o.toString())
        if (!state.has("you")) {
            val players = state.optJSONArray("players")
            for (i in 0 until (players?.length() ?: 0)) {
                val p = players!!.getJSONObject(i)
                if (p.optBoolean("host")) { state.put("you", p.optInt("slot")); break }
            }
        }
        lastDisplayState = state.toString()
        display?.state(lastDisplayState)
    }

    override fun onPointer(slot: Int, buttons: Int, x: Int, y: Int, wheel: Int, gone: Boolean) {
        val c = synchronized(lock) { capture } ?: return
        // A friend taps, and Android does not run the service that makes taps of it: said on the
        // panel (ui/Hosting.kt), not lost without a word
        if (!RemoteTouch.active && !gone && buttons != 0 && !_tapsLost.value) {
            _tapsLost.value = true
            AppLog.w("friends' control: a friend controls this device, but Android does not run ControlTogether: friends' control")
        }
        val (sw, sh) = screenSize()
        RemoteTouch.pointer(slot, buttons, x, y, wheel, gone, c.width, c.height, sw, sh)
    }

    private val _tapsLost = MutableStateFlow(false)
    /** A friend controlled this device while Android did not run the service for it (RemoteTouch). */
    val tapsLost: StateFlow<Boolean> = _tapsLost
    fun tapsSeen() { _tapsLost.value = false }

    /** The whole screen as it stands now (turned or not), as the shared picture shows it. */
    private fun screenSize(): Pair<Int, Int> {
        val wm = context.getSystemService(android.view.WindowManager::class.java)
        return if (android.os.Build.VERSION.SDK_INT >= 30) wm.maximumWindowMetrics.bounds.let { it.width() to it.height() }
        else android.graphics.Point().also { @Suppress("DEPRECATION") wm.defaultDisplay.getRealSize(it) }.let { it.x to it.y }
    }

    override fun onKeyframe() {
        synchronized(lock) { capture }?.requestKeyframe()
    }

    // The UI pictures' room asks nobody (it has nobody to ask; should the core ever want to, the answer is none)
    override fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray? =
        if (test) null else SettingsNative.httpPoster.httpPost(url, body, timeoutMs)

    // ---- turns, each their own, chat: as the desktop's Who plays and its host (HostTurns.kt shows them)

    private val hostKeep = HostKeep(context)
    private val _marks = MutableStateFlow(Marks())
    /** Who read how far, the reactions, the deleted messages: the host's own as everybody's. */
    val marks: StateFlow<Marks> = _marks
    /** The game computer's or console's name, for what the host is told ("Ava switches Deck to Desktop Mode."). */
    @Volatile var sourceName = ""
    /** The session's card for friends (FriendsWeb.setHosting) when it changes; null once sharing ends. */
    var onCard: ((JSONObject?) -> Unit)? = null
    private var cardSent: String? = null
    private var noticeSeen = 0
    private val main = android.os.Handler(android.os.Looper.getMainLooper())
    private var turnNotice: Runnable? = null
    /** The turn after which "your turn in half a minute" was said, so that it is said once per turn. */
    private var noticedAfter = -2

    /**
     * Once sharing runs (before what is shared is given to it): friends switching a game computer's
     * modes, the supporter's room link, who plays when one plays at a time as the host chose it last time.
     */
    private fun startedExtras(h: Long) {
        HostNative.guestsSwitchModes(h, hostKeep.guestsSwitchModes)
        // The viewer queue's settings as kept (it is off until the host turns it on)
        HostNative.queueSet(h, HostNative.utf8(hostKeep.queueJson()))
        val key = keep.supporterKey
        val link = hostKeep.roomLinkName
        if (!test && link.isNotEmpty() && key.isNotBlank() && runCatching { JSONObject(Native.supporterCheck(key)).optBoolean("valid") }.getOrDefault(false))
            HostNative.roomLink(h, HostNative.utf8(link), HostNative.utf8(hostKeep.roomLinkSpelling))
        HostNative.mayPass(h, hostKeep.mayPass)
        HostNative.turnMinutes(h, hostKeep.turnMinutes)
        HostNative.hostTakesTurns(h, hostKeep.hostTakesTurns)
        HostNative.skipAbsent(h, hostKeep.skipAbsent)
        HostNative.turnPolicy(h, hostKeep.turnPolicy)
    }

    fun turnPolicy(policy: Int) {
        hostKeep.turnPolicy = policy
        call { HostNative.turnPolicy(it, policy) }
    }

    fun giveControl(slot: Int) = call { HostNative.giveControl(it, slot) }

    fun mayPass(on: Boolean) {
        hostKeep.mayPass = on
        call { HostNative.mayPass(it, on) }
    }

    fun turnMinutes(minutes: Int) {
        hostKeep.turnMinutes = minutes
        call { HostNative.turnMinutes(it, minutes) }
    }

    fun hostTakesTurns(on: Boolean) {
        hostKeep.hostTakesTurns = on
        call { HostNative.hostTakesTurns(it, on) }
    }

    fun skipAbsent(on: Boolean) {
        hostKeep.skipAbsent = on
        call { HostNative.skipAbsent(it, on) }
    }

    fun pauseTurns(on: Boolean) = call { HostNative.pauseTurns(it, on) }
    fun nextTurn() = call { HostNative.nextTurn(it) }
    fun extendTurn(minutes: Int) = call { HostNative.extendTurn(it, minutes) }
    fun moveInTurns(slot: Int, delta: Int) = call { HostNative.moveInTurns(it, slot, delta) }
    /** Each their own controller: a friend becomes player `number` (2 to 4). */
    fun playerNumber(slot: Int, number: Int) = call { HostNative.playerNumber(it, slot, number) }

    fun guestsSwitchModes(on: Boolean) {
        hostKeep.guestsSwitchModes = on
        call { HostNative.guestsSwitchModes(it, on) }
    }

    // ---- a streamer's viewer queue (docs/viewer-queue.md; ui/ViewerQueue.kt shows it), and the player menu's webcam and chat

    /** The viewer queue on (only through a relay: the state's queue "allowed") or off; how it works as kept goes first. */
    override fun queueOn(on: Boolean) = call {
        if (on) HostNative.queueSet(it, HostNative.utf8(hostKeep.queueJson()))
        HostNative.queueOn(it, on)
    }
    /** How it works ({"seats", "turnMinutes", "subscribersFirst", "skipAbsent", "twitchOnly", "open", "mic", "camera", "chat"}), kept for the next time ("open" not). */
    override fun queueSet(choices: JSONObject) {
        hostKeep.keepQueue(choices)
        call { HostNative.queueSet(it, HostNative.utf8(choices.toString())) }
    }
    override fun queueRoundOver() = call { HostNative.queueRoundOver(it) }
    override fun queueKeepRound() = call { HostNative.queueKeepRound(it) }
    /** Takes a viewer out of the line, or ends its turn. */
    override fun queueRemove(entry: String) = call { HostNative.queueRemove(it, HostNative.utf8(entry)) }
    /** What one viewer may use: which 0 microphone, 1 webcam, 2 chat. */
    override fun queueOwn(entry: String, which: Int, on: Boolean) = call { HostNative.queueOwn(it, HostNative.utf8(entry), which, on) }
    /**
     * A streaming friend runs the viewer queue for their stream (the player menu; docs/viewer-queue.md): their app
     * shows it and their stream gets its card, this room keeps letting the viewers in through the relay. 0 takes it back.
     */
    fun queueManager(slot: Int) = call { HostNative.queueManager(it, slot) }
    override fun queueTakeBack() = queueManager(0)
    /** Webcam off for everybody / Chat off for them (the player menu, in every room). */
    fun camBlocked(slot: Int, blocked: Boolean) = call { HostNative.camBlocked(it, slot, blocked) }
    fun chatBlocked(slot: Int, blocked: Boolean) = call { HostNative.chatBlocked(it, slot, blocked) }

    /** Each guest's connection now (cheap enough every second), their line as Settings chooses it. */
    fun guestStats(): List<GuestStat> = synchronized(lock) {
        if (handle == 0L) emptyList() else GuestStat.parseAll(HostNative.text(HostNative.guestStats(handle, hostKeep.guestItems)))
    }

    // The chat as the guests have it (ChatPanel)
    override val chatLines: StateFlow<List<ChatLine>> get() = chat
    override val chatMarks: StateFlow<Marks> get() = marks
    override val chatPictures: StateFlow<Map<String, ByteArray>> get() = pictures
    override val chatPending: StateFlow<List<PendingLine>> get() = pending
    override fun chatSay(text: String, reply: Int) = say(text, reply)
    override fun chatReact(seq: Int, emoji: String, on: Boolean) = call { HostNative.react(it, seq, HostNative.utf8(emoji), on) }
    override fun chatDelete(seq: Int) = call { HostNative.chatDelete(it, seq) }
    override fun chatRead(seq: Int) = call { HostNative.chatRead(it, seq) }

    override fun onMarks(json: ByteArray) {
        parseMarks(json)?.let { _marks.value = it }
    }

    /** What the state says of the turns, each their own, a game computer's modes and the room link. */
    private fun extrasOf(o: JSONObject): (HostRoom) -> HostRoom {
        val control = HostControl.parse(o.optJSONObject("control"))
        val pa = o.optJSONArray("playable")
        val playable = (0 until (pa?.length() ?: 0)).map { pa!!.getInt(it) }
        val pn = o.optJSONObject("playerNumbers")
        val numbers = pn?.keys()?.asSequence()?.associate { it.toInt() to pn.optInt(it) }.orEmpty()
        val gc = o.optJSONObject("gc")?.let { HostGc(it.optInt("mode"), it.optInt("switching"), it.optBoolean("steamMenu"), it.optBoolean("guestsSwitchModes")) }
        return { r ->
            r.copy(control = control, playable = playable.ifEmpty { listOf(0) }, eachOwn = o.optBoolean("eachOwn"), playerNumbers = numbers, gc = gc,
                roomLink = o.optString("roomLink"), roomLinkProblem = o.optString("roomLinkProblem"))
        }
    }

    /** After each state: what the host is told (a friend switching modes, its own turn), and the card for friends. */
    private fun afterState(o: JSONObject, before: HostRoom) {
        val seq = o.optInt("noticeSeq")
        if (seq != noticeSeen) {
            noticeSeen = seq
            o.optString("notice").takeIf { it.isNotEmpty() }?.let { notice(named(it)) }
        }
        val now = _room.value
        // The room link does not lead here: said once, as the desktop's notice
        if (now.roomLinkProblem.isNotEmpty() && now.roomLinkProblem != before.roomLinkProblem)
            notice("Your room link does not lead here: ${now.roomLinkProblem}")
        main.post { armTurnNotice(now) } // its timer lives on the main thread
        val card = friendsCard()
        val text = card?.toString()
        if (text != cardSent) {
            cardSent = text
            onCard?.invoke(card)
        }
    }

    /** "Your turn in half a minute": once per turn of somebody else, while the host is next on a clock (CoPlayArmTurnNotice). */
    private fun armTurnNotice(r: HostRoom) {
        val c = r.control
        turnNotice?.let { main.removeCallbacks(it) }
        turnNotice = null
        val next = r.mode == "turns" && c.policy == "turns" && c.next == 0 && c.holder != 0 && c.turnMs > 0 && !c.paused
        if (!next || noticedAfter == c.holder || closed) return
        val left = c.leftNow()
        if (left <= 0) return
        val holder = c.holder
        val run = Runnable {
            noticedAfter = holder
            notice("Your turn in half a minute: get ready.")
        }
        turnNotice = run
        main.postDelayed(run, maxOf(0L, left - 30000L))
    }

    /** The core says "the game computer": the desktop says its name. */
    private fun named(text: String): String {
        val n = sourceName
        if (n.isBlank()) return text
        return text.replace("switches the game computer to", "switches $n to").replace("The game computer did not switch modes.", "$n did not switch modes.")
    }

    private fun notice(text: String) {
        if (closed) return
        main.post { android.widget.Toast.makeText(context, text, android.widget.Toast.LENGTH_LONG).show() }
    }

    /**
     * The session's card as friends see it (the desktop's GetCoPlayInviteCard): in their list with Join
     * while there is room and it is not closed, and in a chat with Invite. Null before the invite.
     */
    fun friendsCard(): JSONObject? {
        val r = _room.value
        if (r.invite.isEmpty() || closed) return null
        return JSONObject()
            .put("invite", r.invite).put("web", r.web)
            .put("title", setup.title.trim().ifEmpty { "$name's session" }).put("host", name)
            .put("game", setup.game.trim()).put("cover", coverUrl).put("console", setup.console)
            .put("policy", when (r.policy) { 2 -> "ask"; 1 -> "watch"; else -> "open" })
            .put("control", when (r.mode) { "turns" -> "turns"; "host" -> "host"; "each" -> "each"; else -> "all" })
            .put("players", r.players.size.coerceAtLeast(1)).put("max", r.maxGuests + 1)
            .put("locked", r.locked).put("talk", setup.talk)
    }

    private fun stopExtras() {
        turnNotice?.let { main.removeCallbacks(it) }
        turnNotice = null
    }
}
