// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.os.Build
import android.view.Surface
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread

/** A player in the room, from the session's state. */
data class Player(
    val slot: Int,
    val name: String,
    val host: Boolean,
    val inControl: Boolean,
    val canControl: Boolean,
    val controller: Int,
    val web: Boolean,
    val supporter: Boolean,
    val mayWake: Boolean,
    val battery: Int,
    /** MediaFlags: 1 voice chat open, 2 muted, 4 webcam on. */
    val media: Int,
    /** The hash of their picture (GuestSession.blobs), or empty. */
    val avatar: String,
    /** The host lets them play a game on its computer with mouse and keyboard. */
    val keyMouse: Boolean = false,
    /** Leaving, they may put the host's console to rest (the last one out). */
    val maySleep: Boolean = false,
    /** They stream the room (Go live). */
    val live: Boolean = false,
    /** Muted by the host. */
    val silenced: Boolean = false,
    /** Left out of the others' streams. */
    val noStreams: Boolean = false,
    /** Their controller in their look on the shape they hold (PadLook.ofPlayer), and a skin's file's hash. */
    val pad: PadLook? = null,
    val skinHash: String = "",
    /** Their nameplate as the host checked it (docs/controller-skins.md "Nameplates"), "" for none. */
    val plate: String = "",
    /** Hosting: their webcam and what they write are not passed on (the player menu); they came from the viewer queue. */
    val camBlocked: Boolean = false,
    val chatBlocked: Boolean = false,
    val fromQueue: Boolean = false,
    /** Runs the host's viewer queue for their stream (the QUEUE tag; docs/viewer-queue.md, "A guest runs the queue"). */
    val runsQueue: Boolean = false,
)

/** What the host lets us do (the state's "rights"): false keeps our webcam off and the chat closed to us; from a viewer queue. */
data class Rights(val camera: Boolean = true, val chat: Boolean = true, val queue: Boolean = false)

/** One at a time: who plays, who is next, how long is left. */
data class Control(val policy: String, val holder: Int, val next: Int, val turnMs: Long, val leftMs: Long, val mayPass: Boolean, val paused: Boolean)

/** Which picture we get: the choice (0 Auto, 1 Original, 2 Smaller) and what comes now (0 the original, 1 the smaller). */
data class PictureNow(val choice: Int, val step: Int, val originalHeight: Int, val smallerHeight: Int)

data class RoomState(
    val you: Int,
    val mode: String,
    val width: Int,
    val height: Int,
    val fps: Int,
    val codec: Int = 0,
    val ps5: Boolean,
    val source: Int,
    val asleep: Boolean,
    val talkOnly: Boolean,
    /** A game computer whose host lets guests switch it: 1 in Game Mode, 2 on the desktop; else 0. */
    val gcModeForGuests: Int,
    /** A game computer switching: 1 to the desktop, 2 to Game Mode, 3 its desktop asks what to share; else 0. */
    val gcSwitching: Int,
    /** The host lets us control its computer (remote desktop). */
    val desktop: Boolean = false,
    val control: Control?,
    val picture: PictureNow?,
    val players: List<Player>,
    /** When it came (SystemClock.uptimeMillis): the turn's time left counts from here. */
    val receivedMs: Long = 0,
    /** What the host lets us do (a streamer's viewer queue, the host's player menu). */
    val rights: Rights = Rights(),
    /** Who runs the host's viewer queue for their stream (0 the host itself), and the queue while that is us. */
    val queueManager: Int = 0,
    val queue: HostQueue = HostQueue(),
    /** What we know of who the host is, in words (ctmobile.h). */
    val hostCheck: String = "",
) {
    val me: Player? get() = players.firstOrNull { it.slot == you }
    /** The host lets us run its viewer queue for our stream. */
    val runsQueue: Boolean get() = queueManager != 0 && queueManager == you && queue.remote
    val hostName: String get() = players.firstOrNull { it.host }?.name ?: ""

    companion object {
        fun parse(text: String): RoomState? = runCatching {
            val o = JSONObject(text)
            val list = o.optJSONArray("players")
            val players = (0 until (list?.length() ?: 0)).map { i ->
                val p = list!!.getJSONObject(i)
                Player(
                    slot = p.optInt("slot"),
                    name = p.optString("name"),
                    host = p.optBoolean("host"),
                    inControl = p.optBoolean("inControl"),
                    canControl = p.optBoolean("canControl"),
                    controller = p.optInt("controller"),
                    web = p.optBoolean("web"),
                    supporter = p.optBoolean("supporter"),
                    mayWake = p.optBoolean("mayWake"),
                    battery = p.optInt("battery", 255),
                    media = p.optInt("media"),
                    avatar = p.optString("avatar"),
                    keyMouse = p.optBoolean("keyMouse"),
                    maySleep = p.optBoolean("maySleep"),
                    live = p.optBoolean("live"),
                    silenced = p.optBoolean("silenced"),
                    noStreams = p.optBoolean("noStreams"),
                    pad = PadLook.ofPlayer(p.optJSONObject("look"), p.optInt("controller")),
                    skinHash = p.optJSONObject("look")?.optString("skin").orEmpty(),
                    plate = p.optString("plate"),
                    runsQueue = p.optBoolean("runsQueue"),
                )
            }
            val c = o.optJSONObject("control")
            val pic = o.optJSONObject("picture")
            RoomState(
                you = o.optInt("you"),
                mode = o.optString("mode"),
                width = o.optInt("width"),
                height = o.optInt("height"),
                fps = o.optInt("fps"),
                codec = o.optInt("codec"),
                ps5 = o.optBoolean("ps5", true),
                source = o.optInt("source"),
                asleep = o.optBoolean("asleep"),
                talkOnly = o.optBoolean("talkOnly"),
                gcModeForGuests = o.optInt("gcModeForGuests"),
                gcSwitching = o.optInt("gcSwitching"),
                desktop = o.optBoolean("desktop"),
                control = c?.let {
                    Control(it.optString("policy"), it.optInt("holder", -1), it.optInt("next", -1), it.optLong("turnMs"),
                        it.optLong("leftMs"), it.optBoolean("mayPass"), it.optBoolean("paused"))
                },
                picture = pic?.let {
                    PictureNow(it.optInt("choice"), it.optInt("step"),
                        it.optJSONObject("original")?.optInt("height") ?: 0, it.optJSONObject("smaller")?.optInt("height") ?: 0)
                },
                players = players,
                receivedMs = android.os.SystemClock.uptimeMillis(),
                rights = o.optJSONObject("rights")?.let { Rights(it.optBoolean("camera", true), it.optBoolean("chat", true), it.optBoolean("queue")) } ?: Rights(),
                hostCheck = o.optString("hostCheck"),
                queueManager = o.optInt("queueManager"),
                queue = HostQueue.parse(o.optJSONObject("queue")),
            )
        }.getOrNull()
    }
}

/** A link's preview in a message: its picture by hash (GuestSession.blobs). */
data class Embed(val url: String, val site: String, val title: String, val description: String, val image: String)

data class ChatLine(
    val seq: Int, val up: Int, val slot: Int, val name: String, val text: String, val own: Boolean, val history: Boolean,
    val reply: Int = 0, val embed: Embed? = null,
    /** When the host got it, milliseconds since 1970 by its clock (0: not said). */
    val time: Long = 0,
)

/** A song of the host's list. */
data class Song(val title: String, val artist: String, val durationMs: Long)

/** The room's music: what plays (0 none, 1 a program, 2 files), its cover by hash, the host's list. */
data class Music(
    val kind: Int, val playing: Boolean, val track: Int, val positionMs: Long, val durationMs: Long,
    val title: String, val artist: String, val cover: String, val guestsControl: Boolean, val dj: Int, val jam: String,
    val list: List<Song>, val listTotal: Int,
    /** The host lets guests play music of their own to the room. */
    val guestsPlay: Boolean = false,
)

/** A message of ours on its way (its preview being made, or not back from the host yet): shown dimmed. */
data class PendingLine(val key: Int, val text: String, val reply: Int, val up: Int = 0)

/** Who read how far, the reactions (message -> emoji -> slots), and what was deleted. */
data class Marks(val read: Map<Int, Int> = emptyMap(), val reactions: Map<Int, Map<String, List<Int>>> = emptyMap(), val deleted: Set<Int> = emptySet())

data class Stats(
    val rttMs: Int, val fps: Double, val kbps: Double, val lost: Long, val recovered: Long = 0,
    /** Loss before repairs (%), frames shown here a second, frames dropped here, a frame's time in the decoder: -1 unknown. */
    val loss: Double = -1.0, val shownFps: Double = -1.0, val dropped: Long = -1, val decodeMs: Double = -1.0,
    /** "Weak connection" shows: the core's rule, the desktop's and the page's (coplay/weaknote.h). */
    val weak: Boolean = false,
) {
    /** The compact line's values (RoomNative.statsLine). */
    fun values(): DoubleArray = doubleArrayOf(shownFps, fps, rttMs.toDouble(), kbps / 1000, loss, lost.toDouble(), dropped.toDouble(), decodeMs, -1.0)
}

sealed class Phase {
    /** still: somebody else answered with the invite, and the host is still looked for. */
    data class Connecting(val still: Boolean = false) : Phase()
    data object Waiting : Phase()
    data object Playing : Phase()
    data class Failed(val why: String) : Phase()
    data class Ended(val reason: Int) : Phase()
}

/**
 * One visit to a friend's session: joins on a thread of its own, plays the sound, takes the
 * controller and the surface for the picture, and says what happens through its flows.
 */
/** How our controller looks to everybody, and what proves it ours: set before the session connects. */
class OwnLook(
    val kind: Int = Native.LOOK_NONE,
    val colour: String = "",
    val colourDs4: String = "",
    val colourXb: String = "",
    /** A skin's signed file, for LOOK_SKIN. */
    val skin: ByteArray? = null,
    /** The supporter key is valid now: the Hello carries the supporter's proof of `proofs` (never the key). */
    val supporter: Boolean = false,
    /** The looks server's proof that this installation bought the skin, and this installation's key. */
    val proof: String = "",
    val seed: ByteArray? = null,
    /** All the looks server's proofs kept (one per line), where the supporter's is picked from. */
    val proofs: String = "",
    /** Our nameplate while it is ours (Keep.ownPlate()), "" for none: its proof is picked from `proofs`. */
    val plate: String = "",
    /** The entrance we arrive in while it is ours (Keep.ownEntrance()), "" for Pop in: its proof as the nameplate's. */
    val entrance: String = "",
)

/**
 * A guest's choices from the settings, set before the session connects; each can change while it
 * runs too (GuestSession's setters).
 */
data class GuestChoices(
    /** Off: "With my controller only". */
    val pictureAndSound: Boolean = true,
    /** Take part in the voice chat: the others' voices come. */
    val voice: Boolean = true,
    val musicOn: Boolean = true,
    val musicDuck: Boolean = true,
    /** Show the other players' webcams. */
    val cams: Boolean = true,
    val noStreams: Boolean = false,
    /** Reconnect by itself. */
    val rejoin: Boolean = true,
)

/** What the display on the game picture (HudWeb) gets from the session, on the session's threads. */
interface DisplayFeed {
    fun state(json: String)
    fun inputs(json: String)
    fun blob(hash: String, data: ByteArray, skin: Boolean)
    fun cam(slot: Int, jpeg: ByteArray)
    /** Somebody's emote, ours too, or the controller's emote wheel (JSON, ct_callbacks.emote). */
    fun emote(json: String) {}
}

class GuestSession(
    private val invite: String,
    private val name: String,
    private val playerId: Long,
    controller: Int,
    private val onRumble: (Int, Int) -> Unit,
    /** Our picture (an image file, at most 48 KB), or null. */
    private val avatar: ByteArray? = null,
    /** The picture we start with: 0 the host decides, 1 the original, 2 the smaller one. */
    private val pictureChoice: Int = 0,
    /** Network & invites: the meeting point, and the STUN server ("" the default, "off", or one's own). */
    private val meet: Boolean = true,
    private val stun: String = "",
    /** Our controller's look, supporter key and proof. */
    private val look: OwnLook = OwnLook(),
    /** Our own music to the room, where the host lets guests (made for this session, freed with it). */
    val ownMusic: OwnMusic? = null,
    /** What comes to us, from the settings. */
    choices: GuestChoices = GuestChoices(),
    /** "With my controller only": no picture, sound or music; the controller plays (the choices say). */
    val controllerOnly: Boolean = !choices.pictureAndSound,
    /** The one-time ticket of a streamer's viewer queue that called us (QueueWait), "" for none. */
    val ticket: String = "",
) : SessionListener, ChatRoom, QueueRunner {
    // The chat as its panel shows it (ui/Room.kt ChatPanel), the same for a room we host (HostShare)
    override val chatLines get() = chat
    override val chatMarks get() = marks
    override val chatPictures get() = blobs
    override val chatPending get() = pending
    override fun chatSay(text: String, reply: Int) = say(text, reply)
    override fun chatReact(seq: Int, emoji: String, on: Boolean) = react(seq, emoji, on)
    override fun chatDelete(seq: Int) = deleteMessage(seq)
    override fun chatRead(seq: Int) = read(seq)
    /** The display on the game picture, while there is one. */
    @Volatile var display: DisplayFeed? = null
    @Volatile private var wantInputs = false
    @Volatile private var nightInputs = false
    /** The skins' files that arrived, by hash, for a display that comes later. */
    private val skinFiles = java.util.concurrent.ConcurrentHashMap<String, ByteArray>()
    /** A player's skin's file by its hash (Player.skinHash), checked; null while it has not come. */
    fun skinFile(hash: String): ByteArray? = if (hash.isEmpty()) null else skinFiles[hash]
    /** The room as the core said it last, whole (the display, the companion). */
    @Volatile var stateNow: StateNow? = null
        private set

    /** Whether the display on the game picture is there: it shows the webcams then (WebcamTiles only without it). */
    private val _displayOn = MutableStateFlow(false)
    val displayOn: StateFlow<Boolean> = _displayOn

    /** The display the app attached; while live, the stream's page gets the same (LiveStream.feedFor). */
    @Volatile var shownFeed: DisplayFeed? = null
        private set

    /** Hands the display what came before it: the state, the pictures and skins, the webcams. */
    fun attach(feed: DisplayFeed?) {
        shownFeed = feed
        val to = LiveStream.feedFor(this, feed)
        display = to
        _displayOn.value = feed != null
        if (to == null) return
        _blobs.value.forEach { (hash, data) -> to.blob(hash, data, false) }
        skinFiles.forEach { (hash, data) -> to.blob(hash, data, true) }
        stateNow?.let { to.state(it.json) }
        _cams.value.forEach { (slot, jpeg) -> to.cam(slot, jpeg) }
    }

    /** Going live (LiveStream): the session for its flags (LIVE, left out of streams) and its Twitch login. */
    fun withLiveHandle(f: (Long) -> Unit) = synchronized(lock) {
        if (started && !closed && handle != 0L) f(handle)
    }

    /** Everybody's inputs, while the display draws controllers. */
    fun wantInputs(on: Boolean) = synchronized(lock) {
        wantInputs = on
        if (handle != 0L && !closed) Native.wantInputs(handle, on)
    }

    /** Everybody's inputs while your game night runs (GameNight.kt), from the start: it counts their presses. */
    fun nightInputs(on: Boolean) = synchronized(lock) {
        nightInputs = on
        if (handle != 0L && !closed) Native.nightInputs(handle, on)
    }
    /** Each sound's volume, 0..1: the game, the voices, the room's music. */
    @Volatile var gameVolume = 1f
    @Volatile var voiceVolume = 1f
    @Volatile var musicVolume = 0.8f
        set(v) {
            field = v
            ownMusic?.volume = v
        }
    /** "Preview links I post": our app opens a link we write once to make its preview. */
    @Volatile var linkPreviews = true
    private val _pending = MutableStateFlow<List<PendingLine>>(emptyList())
    /** Our messages on their way. */
    val pending: StateFlow<List<PendingLine>> = _pending
    private var pendingKey = 0
    private val _phase = MutableStateFlow<Phase>(Phase.Connecting())
    val phase: StateFlow<Phase> = _phase
    private val _room = MutableStateFlow<RoomState?>(null)
    val room: StateFlow<RoomState?> = _room
    private val _chat = MutableStateFlow<List<ChatLine>>(emptyList())
    val chat: StateFlow<List<ChatLine>> = _chat
    private val _stats = MutableStateFlow<Stats?>(null)
    val stats: StateFlow<Stats?> = _stats
    /** The players' pictures and the links' previews by their hash, as they arrive (image files). */
    private val _blobs = MutableStateFlow<Map<String, ByteArray>>(emptyMap())
    val blobs: StateFlow<Map<String, ByteArray>> = _blobs
    private val _marks = MutableStateFlow(Marks())
    val marks: StateFlow<Marks> = _marks
    /** The players' webcams: the newest picture of each (JPEG), by slot. */
    private val _cams = MutableStateFlow<Map<Int, ByteArray>>(emptyMap())
    val cams: StateFlow<Map<Int, ByteArray>> = _cams
    private val _music = MutableStateFlow<Music?>(null)
    val music: StateFlow<Music?> = _music
    private val _camera = MutableStateFlow(false)
    val camera: StateFlow<Boolean> = _camera
    /** Who is talking now (their voice was heard in the last half second), by slot. */
    private val _speaking = MutableStateFlow<Set<Int>>(emptySet())
    val speaking: StateFlow<Set<Int>> = _speaking
    private val heardAt = HashMap<Int, Long>()
    /** Players muted just for us, by slot: their voice is not played here. */
    private val _mutedForMe = MutableStateFlow<Set<Int>>(emptySet())
    val mutedForMe: StateFlow<Set<Int>> = _mutedForMe

    private val lock = Any()
    private var handle = 0L
    private var started = false
    private var connecting = false
    private var closed = false
    private var surface: Surface? = null
    private var controllerKind = controller
    /** A player for each sound: the game, the room's music, each voice. */
    private val audio = HashMap<Int, AudioOut>()
    private val mic = MicIn { pcm, count, rate -> synchronized(lock) { if (started && !closed) Native.mic(handle, pcm, count, rate) } }
    private val _talking = MutableStateFlow(false)
    val talking: StateFlow<Boolean> = _talking
    private val _muted = MutableStateFlow(false)
    val muted: StateFlow<Boolean> = _muted

    // ---- a guest's choices (GuestNative): all before connect() too
    private val _pictureAndSound = MutableStateFlow(choices.pictureAndSound)
    /** Picture and sound here; off is "With my controller only". */
    val pictureAndSound: StateFlow<Boolean> = _pictureAndSound
    private val _voice = MutableStateFlow(choices.voice)
    /** Taking part in the voice chat (the others' voices come); the microphone is talking. */
    val voice: StateFlow<Boolean> = _voice
    private val _voicesHeard = MutableStateFlow(true)
    val voicesHeard: StateFlow<Boolean> = _voicesHeard
    private val _musicOn = MutableStateFlow(choices.musicOn)
    val musicOn: StateFlow<Boolean> = _musicOn
    @Volatile private var musicDuck = choices.musicDuck
    @Volatile private var showCams = choices.cams
    @Volatile private var noStreams = choices.noStreams
    @Volatile private var rejoinOn = choices.rejoin
    private val _controllerOff = MutableStateFlow(false)
    /** Disconnect controller: the game gets nothing from us. */
    val controllerOff: StateFlow<Boolean> = _controllerOff
    private val _rejoin = MutableStateFlow("")
    /** Joining again by itself: "lost" (the connection), "host" (the host's console); "" not. */
    val rejoin: StateFlow<String> = _rejoin
    private val _codecChanged = MutableStateFlow(false)
    /** It ended because the host came back with other video settings: join again for its picture. */
    val codecChanged: StateFlow<Boolean> = _codecChanged

    /** Calls the core with the handle while there is one (connecting too). */
    private inline fun live(f: (Long) -> Unit) = synchronized(lock) { if (handle != 0L && !closed) f(handle) }

    // ---- the host lets us run its viewer queue for our stream (docs/viewer-queue.md, "A guest runs the queue")

    private val _queueNow = MutableStateFlow(HostQueue())
    /** The host's queue while it lets us run it ("remote"), else an empty one. */
    override val queueNow: StateFlow<HostQueue> = _queueNow
    override fun queueOn(on: Boolean) = live { GuestNative.queueOn(it, on) }
    override fun queueSet(choices: JSONObject) = live { GuestNative.queueSet(it, RoomNative.utf8(choices.toString())) }
    override fun queueRoundOver() = live { GuestNative.queueRoundOver(it) }
    override fun queueKeepRound() = live { GuestNative.queueKeepRound(it) }
    override fun queueRemove(entry: String) = live { GuestNative.queueRemove(it, RoomNative.utf8(entry)) }
    override fun queueOwn(entry: String, which: Int, on: Boolean) = live { GuestNative.queueOwn(it, RoomNative.utf8(entry), which, on) }
    /** What the host's app tells us once ("Mika lets you run the viewer queue…"), on the core's thread. */
    @Volatile var onNotice: ((String) -> Unit)? = null
    /** The host made a new invite and handed it to us: the one we joined with leads in no more. On the core's thread. */
    @Volatile var onInvite: ((String) -> Unit)? = null
    /** The host's queue as the state has it while we run it (its "queue"), for our stream's scenes (LiveStream); else empty. */
    @Volatile var queueJson: JSONObject = JSONObject()
        private set

    /** All choices into a new session, before it connects (under the lock). */
    private fun applyChoices(h: Long) {
        GuestNative.setPictureAndSound(h, _pictureAndSound.value)
        GuestNative.setVoice(h, _voice.value)
        GuestNative.setVoicesHeard(h, _voicesHeard.value)
        GuestNative.setMusicOn(h, _musicOn.value)
        GuestNative.setMusicDuck(h, musicDuck)
        GuestNative.setCams(h, showCams)
        GuestNative.setNoStreams(h, noStreams)
        GuestNative.setRejoin(h, rejoinOn)
        _mutedForMe.value.forEach { GuestNative.mutePlayer(h, it, true) }
    }

    fun setPictureAndSound(on: Boolean) { _pictureAndSound.value = on; live { GuestNative.setPictureAndSound(it, on) } }
    fun setVoice(on: Boolean) { _voice.value = on; live { GuestNative.setVoice(it, on) } }
    fun setVoicesHeard(on: Boolean) { _voicesHeard.value = on; live { GuestNative.setVoicesHeard(it, on) } }
    fun setMusicOn(on: Boolean) { _musicOn.value = on; live { GuestNative.setMusicOn(it, on) } }
    fun setMusicDuck(on: Boolean) { musicDuck = on; live { GuestNative.setMusicDuck(it, on) } }
    fun setCams(on: Boolean) { showCams = on; live { GuestNative.setCams(it, on) } }
    fun setNoStreams(on: Boolean) { noStreams = on; live { GuestNative.setNoStreams(it, on) } }
    fun setRejoin(on: Boolean) { rejoinOn = on; live { GuestNative.setRejoin(it, on) } }
    fun setControllerOff(off: Boolean) { _controllerOff.value = off; live { GuestNative.setControllerOff(it, off) } }

    /** The touchpad's fingers: [id0, x0, y0, id1, x1, y1] (ids -1 for none). */
    fun setTouches(t: IntArray) = synchronized(lock) { if (started && !closed) GuestNative.setTouches(handle, t) }
    /** The controller's motion ([gx, gy, gz, ax, ay, az], ct_motion's units), or null. */
    fun setMotion(m: FloatArray?, timeUs: Long) = synchronized(lock) { if (started && !closed) GuestNative.setMotion(handle, m, timeUs) }
    /** The picture's decoder starts anew at the next key frame. */
    fun requestKeyframe() = synchronized(lock) { if (started && !closed) GuestNative.requestKeyframe(handle) }

    fun begin() {
        thread(name = "ct-join") {
            val error = arrayOfNulls<String>(1)
            val h = Native.create(invite, name, playerId, controllerKind, this, error)
            if (h == 0L) {
                _phase.value = Phase.Failed(error[0] ?: "This is not an invite.")
                return@thread
            }
            synchronized(lock) {
                if (closed) {
                    Native.free(h)
                    return@thread
                }
                handle = h
                connecting = true
                applyChoices(h)
            }
            avatar?.let { Native.setAvatar(h, it) }
            Native.setNetwork(h, meet, stun)
            if (controllerOnly) SettingsNative.setControllerOnly(h, true)
            AppLog.i("Joining ${invite} as $name" + (if (controllerOnly) ", with the controller only" else "") +
                (if (!meet) ", without the meeting point" else "") + (if (stun.isNotEmpty()) ", address lookup: $stun" else ""))
            if (look.kind != Native.LOOK_NONE)
                Native.setLook(h, look.kind, look.colour, look.colourDs4, look.colourXb, look.skin)
            // The heart next to our name: the looks server's proof, which the app asks for (LiveLooks)
            if (look.supporter && look.seed != null && !Native.setSupporterProof(h, look.proofs, look.seed))
                AppLog.i("No supporter's proof from the looks server yet: no heart next to our name this time")
            if (look.proof.isNotEmpty() && look.seed != null) Native.setOwnership(h, look.proof, look.seed)
            // Emotes: the packs bought (their proofs, signed for the session), and the controller's wheel
            if (look.seed != null) Native.setEmoteProofs(h, look.proofs, look.seed)
            Native.setEmotes(h, emotePacks.joinToString(","), emotePack, emoteWheel)
            // Our nameplate: everybody sees it once the host has checked its proof (a supporter's needs none)
            if (look.plate.isNotEmpty() && look.seed != null) Native.setPlate(h, look.plate, look.proofs, look.seed)
            // Our entrance: everybody already there sees us arrive in it, once the host has checked it
            if (look.entrance.isNotEmpty() && look.seed != null) Native.setEntrance(h, look.entrance, look.proofs, look.seed)
            if (wantInputs) Native.wantInputs(h, true)
            if (nightInputs) Native.nightInputs(h, true)
            // Called by a streamer's viewer queue: its ticket lets us in at once, with what the streamer allows
            if (ticket.isNotEmpty()) Native.setTicket(h, ticket)
            val why = Native.connect(h)
            var leave = false
            synchronized(lock) {
                connecting = false
                leave = closed
            }
            if (leave) { // left while joining: only this thread may free it now
                ownMusic?.detach()
                Native.free(h)
                releaseAudio()
                return@thread
            }
            synchronized(lock) {
                if (closed)
                    return@thread
                if (why != null) {
                    AppLog.w("Joining did not work: $why")
                    _phase.value = Phase.Failed(why)
                    return@thread
                }
                Native.start(h)
                started = true
                Native.setSurface(h, surface)
                if (pictureChoice != 0) Native.setPicture(h, pictureChoice)
                ownMusic?.attachGuest(h)
            }
            _phase.value = Phase.Playing
            AppLog.i("In the session")
            // The numbers for the statistics, once a second
            var shownBefore = -1L
            var droppedBefore = -1L
            while (true) {
                Thread.sleep(1000)
                synchronized(lock) {
                    if (closed || handle == 0L)
                        return@thread
                    val o = JSONObject(String(Native.stats(handle), Charsets.UTF_8))
                    // What this device's decoder did: shown a second, dropped (since the last), its time
                    val v = RoomNative.videoNumbers(handle)
                    val shown = if (shownBefore >= 0) (v[0] - shownBefore).toDouble() else -1.0
                    val dropped = if (droppedBefore >= 0) v[1] - droppedBefore else -1L
                    shownBefore = v[0]
                    droppedBefore = v[1]
                    val decodeMs = if (v[2] >= 0) v[2] / 1000.0 else -1.0
                    AppLog.d { "Statistics: $o" }
                    _stats.value = Stats(o.optInt("rtt"), o.optDouble("fps"), o.optDouble("kbps"), o.optLong("lost"), o.optLong("recovered"),
                        loss = o.optDouble("loss", -1.0), shownFps = shown, dropped = dropped, decodeMs = decodeMs, weak = o.optBoolean("weak"))
                    // The same numbers for the host's statistics of its guests (dropped: since joining)
                    GuestNative.setShownStats(handle, shown, decodeMs, v[1])
                }
            }
        }
    }

    fun setSurface(s: Surface?) = synchronized(lock) {
        surface = s
        if (started && !closed)
            Native.setSurface(handle, s)
    }

    /** Your game night (GameNight.kt): this session's half second, as Native.nightStep says it; 0 while it does not run. */
    fun nightStep(night: Long): Long = synchronized(lock) {
        if (started && !closed && handle != 0L) Native.nightStep(night, handle) else 0L
    }

    /** What the picture shows now, `w` x `h` (the picture's shape is 16:9), for your game night; null without a picture. */
    fun snapshot(w: Int = 960, h: Int = 540, done: (android.graphics.Bitmap?) -> Unit) {
        val s = synchronized(lock) { surface }
        if (s == null || !s.isValid) return done(null)
        val bitmap = android.graphics.Bitmap.createBitmap(w, h, android.graphics.Bitmap.Config.ARGB_8888)
        runCatching {
            android.view.PixelCopy.request(s, bitmap, { result ->
                done(if (result == android.view.PixelCopy.SUCCESS) bitmap else null)
            }, android.os.Handler(android.os.Looper.getMainLooper()))
        }.onFailure { done(null) }
    }

    /** A surface went away: only if it is the one in use (a new one on the other screen may already have come). */
    fun surfaceGone(s: Surface) = synchronized(lock) {
        if (surface === s)
            setSurface(null)
    }

    fun setPad(pad: PadState) = synchronized(lock) {
        if (started && !closed)
            Native.setPad(handle, pad.buttons, pad.l2, pad.r2, pad.lx, pad.ly, pad.rx, pad.ry)
    }

    fun setController(kind: Int) = synchronized(lock) {
        controllerKind = kind
        if (started && !closed)
            Native.setController(handle, kind)
    }

    fun setBattery(percent: Int) = synchronized(lock) {
        if (started && !closed)
            Native.setBattery(handle, percent)
    }

    fun send(text: String) = say(text, 0)

    /**
     * Writes in the chat, as the desktop's: :shortcodes: become emoji, and with "Preview links I
     * post" a link's preview goes along (made here first, at most five seconds). Shown dimmed until
     * it comes back from the host.
     */
    fun say(text: String, reply: Int) {
        val t = text.trim()
        if (t.isEmpty()) return
        val shown = RoomNative.text(RoomNative.chatEmoji(RoomNative.utf8(t)))
        val line = synchronized(lock) {
            if (!started || closed) return
            PendingLine(++pendingKey, shown, reply)
        }
        _pending.update { it + line }
        val previews = linkPreviews
        thread(name = "ct-chat-send") {
            val made = if (previews) runCatching { LinkPreview.make(shown) }.getOrNull() else null
            val up = synchronized(lock) {
                if (!started || closed) 0
                else RoomNative.sessionChatEmbed(handle, RoomNative.utf8(t), reply, RoomNative.utf8(made?.url ?: ""), RoomNative.utf8(made?.site ?: ""),
                    RoomNative.utf8(made?.title ?: ""), RoomNative.utf8(made?.description ?: ""), made?.jpeg)
            }
            // Not sent, or already back: no longer on its way
            val back = up != 0 && _chat.value.any { it.own && it.up == up }
            _pending.update { list -> if (up == 0 || back) list.filterNot { it.key == line.key } else list.map { if (it.key == line.key) it.copy(up = up) else it } }
        }
    }

    fun read(seq: Int) = synchronized(lock) {
        if (started && !closed)
            Native.chatRead(handle, seq)
    }

    /** Mouse and keyboard to the host's computer, or the pointer over its picture (remote desktop). */
    fun keyMouse(buttons: Int, moveX: Int, moveY: Int, wheelY: Int, keys: ByteArray, absolute: Boolean, x: Int, y: Int) = synchronized(lock) {
        if (started && !closed) Native.keyMouse(handle, buttons, moveX, moveY, wheelY, 0, keys, absolute, x, y)
    }

    fun wake() = synchronized(lock) {
        if (started && !closed)
            Native.wake(handle)
    }

    /**
     * Leaves: says goodbye to the host off the main thread; with `rest` the host's console goes to
     * rest as we go, where the host lets us (our player's maySleep: the last one out).
     */
    fun close(rest: Boolean = false) {
        val h: Long
        synchronized(lock) {
            if (closed)
                return
            closed = true
            h = handle
            handle = 0L
            if (h != 0L)
                Native.cancel(h)
            if (connecting)
                return // the joining thread frees it once connect() has returned
        }
        mic.stop()
        thread(name = "ct-leave") {
            ownMusic?.detach() // before the session it belongs to
            if (h != 0L) {
                if (rest) GuestNative.setLeaveRest(h, true)
                Native.free(h)
            }
            releaseAudio()
        }
    }

    // ---- SessionListener (the native side's threads)

    override fun onWaiting() {
        _phase.value = Phase.Waiting
    }

    override fun onLooking() {
        _phase.value = Phase.Connecting(still = true)
    }

    override fun onState(json: ByteArray) {
        val text = String(json, Charsets.UTF_8)
        RoomState.parse(text)?.let {
            // Before the room's news: the stream's scenes read it when the room changes
            queueJson = if (it.runsQueue) runCatching { JSONObject(text).optJSONObject("queue") }.getOrNull() ?: JSONObject() else JSONObject()
            _queueNow.value = if (it.runsQueue) it.queue else HostQueue()
            _room.value = it
        }
        stateNow = StateNow(text)
        display?.state(text)
    }

    /** The host's console's effects as events (light bar, player lights, adaptive triggers, strengths), as one's own console's. */
    @Volatile var onEffect: ((JSONObject) -> Unit)? = null

    override fun onConsole(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        // Joining again by itself after a drop (ct_session_set_rejoin): said over the game
        if (o.optString("event") == "rejoin") {
            when (o.optString("state")) {
                "lost" -> _rejoin.value = "lost"
                "host" -> _rejoin.value = "host"
                "back" -> {
                    _rejoin.value = ""
                    // The decoder starts at the host's next key frame (asked off the core's thread)
                    thread(name = "ct-keyframe") { requestKeyframe() }
                }
                "codec" -> {
                    _rejoin.value = ""
                    _codecChanged.value = true
                }
            }
            return
        }
        // What the host's app tells us once: it lets us run its viewer queue, or no longer
        if (o.optString("event") == "notice") {
            o.optString("text").takeIf { it.isNotEmpty() }?.let { onNotice?.invoke(it) }
            return
        }
        // The host made a new invite: what joins this session from now on (joining again by itself uses it already)
        if (o.optString("event") == "invite") {
            o.optString("invite").takeIf { it.isNotEmpty() }?.let { onInvite?.invoke(it) }
            return
        }
        onEffect?.invoke(o)
    }

    override fun onInputs(json: ByteArray) {
        display?.inputs(String(json, Charsets.UTF_8))
    }

    override fun onChat(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val e = o.optJSONObject("embed")
        val line = ChatLine(
            seq = o.optInt("seq"), up = o.optInt("up"), slot = o.optInt("slot"), name = o.optString("name"),
            text = o.optString("text"), own = o.optBoolean("own"), history = o.optBoolean("history"),
            reply = o.optInt("reply"), time = o.optLong("time"),
            embed = e?.let { Embed(it.optString("url"), it.optString("site"), it.optString("title"), it.optString("description"), it.optString("image")) },
        )
        val list = _chat.value.filterNot { it.seq == line.seq && line.seq != 0 }
        _chat.value = (list + line).sortedBy { it.seq }.takeLast(200)
        // Ours is back: no longer on its way
        if (line.own && line.up != 0)
            _pending.update { list -> list.filterNot { it.up == line.up } }
    }

    override fun onAudio(stream: Int, pcm: ShortArray, count: Int, channels: Int, rate: Int) {
        if (stream >= 16) {
            val slot = stream - 16
            if (slot in _mutedForMe.value) return
            noteVoice(slot, pcm, count)
        }
        val out = synchronized(audio) { audio.getOrPut(stream) { AudioOut(voice = stream >= 16, game = stream == 0) } }
        out.volume = when { stream >= 16 -> voiceVolume; stream == 1 -> musicVolume; else -> gameVolume }
        out.write(pcm, count, channels, rate)
    }

    /** Who talks: a voice louder than a murmur marks its player for half a second. */
    private fun noteVoice(slot: Int, pcm: ShortArray, count: Int) {
        var peak = 0
        for (i in 0 until count) peak = maxOf(peak, kotlin.math.abs(pcm[i].toInt()))
        val now = android.os.SystemClock.uptimeMillis()
        synchronized(heardAt) {
            if (peak > 1500) heardAt[slot] = now
            val talking = heardAt.filterValues { now - it < 500 }.keys
            if (talking != _speaking.value) _speaking.value = talking
        }
    }

    override fun onCam(slot: Int, jpeg: ByteArray) {
        _cams.value = _cams.value + (slot to jpeg)
        display?.cam(slot, jpeg)
    }

    override fun onMusic(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val a = o.optJSONArray("list")
        _music.value = Music(
            kind = o.optInt("kind"), playing = o.optBoolean("playing"), track = o.optInt("track"),
            positionMs = o.optLong("positionMs"), durationMs = o.optLong("durationMs"), title = o.optString("title"),
            artist = o.optString("artist"), cover = o.optString("cover"), guestsControl = o.optBoolean("guestsControl"),
            dj = o.optInt("dj"), jam = o.optString("jam"), guestsPlay = o.optBoolean("guestsPlay"),
            list = (0 until (a?.length() ?: 0)).map { i -> a!!.getJSONObject(i).let { Song(it.optString("title"), it.optString("artist"), it.optLong("durationMs")) } },
            listTotal = o.optInt("listTotal"),
        )
    }

    /** Our webcam on or off, as the others see it; while on, send() its pictures. */
    fun setCamera(on: Boolean) = synchronized(lock) {
        _camera.value = on
        if (started && !closed) Native.setCamera(handle, on)
    }

    /** Our own webcam's newest picture, to see ourselves as the others do. */
    private val _ownCam = MutableStateFlow<ByteArray?>(null)
    val ownCam: StateFlow<ByteArray?> = _ownCam
    /** Our own webcam's picture: for our tile, here and on the display on the game picture (as the others see it). */
    fun ownCam(jpeg: ByteArray) {
        _ownCam.value = jpeg
        _room.value?.you?.let { display?.cam(it, jpeg) }
    }

    fun sendCam(jpeg: ByteArray) = synchronized(lock) { if (started && !closed && _camera.value) Native.cam(handle, jpeg) }

    fun music(action: Int, track: Int = 0, position: Int = 0) = synchronized(lock) {
        if (started && !closed) Native.music(handle, action, track, position)
    }

    override fun onBlob(hash: String, data: ByteArray) {
        // A player's controller skin: drawn only when it is the project's (checked here)
        if (data.size > 4 && data[0] == 'P'.code.toByte() && data[1] == 'S'.code.toByte() && data[2] == 'K'.code.toByte() && data[3] == 'N'.code.toByte()) {
            if (Native.skinCheck(data)) {
                skinFiles[hash] = data
                display?.blob(hash, data, true)
            }
            return
        }
        _blobs.value = _blobs.value + (hash to data)
        display?.blob(hash, data, false)
    }

    override fun onMarks(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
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
        _marks.value = Marks(read, reactions, deleted)
    }

    // ---- what a player does

    fun setPicture(choice: Int) = synchronized(lock) { if (started && !closed) Native.setPicture(handle, choice) }
    fun passControl(slot: Int) = synchronized(lock) { if (started && !closed) Native.passControl(handle, slot) }
    fun endTurn() = synchronized(lock) { if (started && !closed) Native.endTurn(handle) }
    fun switchMode(mode: Int) = synchronized(lock) { if (started && !closed) Native.switchMode(handle, mode) }
    fun deleteMessage(seq: Int) = synchronized(lock) { if (started && !closed) Native.chatDelete(handle, seq) }

    fun reply(text: String, seq: Int) = say(text, seq)

    /** Emotes: the packs we may send, the one the wheel and the picker send from, the wheel on or off (Keep). */
    val emotePacks: List<String> by lazy { Emotes.packs(look.proofs, look.seed) }
    @Volatile var emotePack: String = "free"
    @Volatile var emoteWheel: Boolean = true

    fun chooseEmotePack(pack: String) = synchronized(lock) {
        emotePack = pack
        if (started && !closed) Native.setEmotes(handle, emotePacks.joinToString(","), pack, emoteWheel)
    }

    /** Our emote: to everybody, and back on the display at once. False sooner than a second after the last. */
    fun emote(pack: String, index: Int): Boolean = synchronized(lock) {
        started && !closed && pack in emotePacks && Native.emote(handle, pack, index)
    }

    override fun onEmote(json: ByteArray) {
        val text = String(json, Charsets.UTF_8)
        // Create held and the right stick pressed: the player's own Save clip (Clips.kt)
        if (text == "{\"keep\":true}") Clips.onCombo?.invoke() else display?.emote(text)
    }

    /** We saved a clip of the last `seconds`: everybody in the session reads it. */
    fun tellClip(seconds: Int) = synchronized(lock) { if (started && !closed) ClipNative.tellGuest(handle, seconds) }

    fun react(seq: Int, emoji: String, on: Boolean) = synchronized(lock) {
        if (started && !closed) Native.react(handle, seq, emoji.toByteArray(Charsets.UTF_8), on)
    }

    /** Mute a player just for us, or hear them again (the core drops their voice, nor lets it lower the music). */
    fun muteForMe(slot: Int, on: Boolean) {
        _mutedForMe.value = if (on) _mutedForMe.value + slot else _mutedForMe.value - slot
        live { GuestNative.mutePlayer(it, slot, on) }
    }

    private fun releaseAudio() = synchronized(audio) {
        audio.values.forEach { it.release() }
        audio.clear()
    }

    /** The voice chat: our microphone on (it needs the permission, which the activity asks for). */
    fun talk(on: Boolean) {
        synchronized(lock) {
            if (!started || closed) return
            Native.setMic(handle, on, _muted.value)
        }
        _talking.value = on
        if (on) mic.start() else mic.stop()
    }

    fun mute(on: Boolean) {
        _muted.value = on
        synchronized(lock) {
            if (started && !closed) Native.setMic(handle, _talking.value, on)
        }
    }

    override fun onRumble(left: Int, right: Int) {
        onRumble.invoke(left, right)
    }

    override fun onEnded(reason: Int) {
        _rejoin.value = ""
        AppLog.i("The session ended (reason $reason)")
        _phase.value = Phase.Ended(reason)
    }

    override fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray? = runCatching {
        val c = URL(url).openConnection() as HttpURLConnection
        c.requestMethod = "POST"
        c.connectTimeout = timeoutMs
        c.readTimeout = timeoutMs
        c.doOutput = true
        c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
        c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
        c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
        val status = c.responseCode
        val stream = if (status >= 400) c.errorStream else c.inputStream
        val text = stream?.use { it.readBytes().take(64 * 1024).toByteArray() } ?: ByteArray(0)
        c.disconnect()
        "$status\n".toByteArray() + text
    }.getOrNull()
}

/**
 * One sound: as little buffered as the device allows, newest first when it falls behind. The game's
 * (game = true) waits for Settings › Sound › Sound buffer first, and again after it ran dry.
 */
class AudioOut(private val voice: Boolean = false, private val game: Boolean = false) {
    private var track: AudioTrack? = null
    private var bufferMs = 0
    /** Samples written since it waits to start; it plays once the buffer holds them. */
    private var primed = 0
    private var playing = false
    private var underruns = 0
    /** 0..1, applied as it changes. */
    var volume = 1f
        set(v) {
            if (v != field) { field = v; track?.setVolume(v) }
        }
    private var channels = 0
    private var rate = 0

    @Synchronized
    fun write(pcm: ShortArray, count: Int, ch: Int, r: Int) {
        val want = if (game) PlaySettings.soundBufferMs else 0
        if (track == null || ch != channels || r != rate || want != bufferMs) {
            releaseLocked()
            val mask = if (ch == 1) AudioFormat.CHANNEL_OUT_MONO else AudioFormat.CHANNEL_OUT_STEREO
            val min = AudioTrack.getMinBufferSize(r, mask, AudioFormat.ENCODING_PCM_16BIT)
            val builder = AudioTrack.Builder()
                .setAudioAttributes(
                    AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(if (voice) AudioAttributes.CONTENT_TYPE_SPEECH else AudioAttributes.CONTENT_TYPE_MOVIE)
                        .build()
                )
                .setAudioFormat(
                    AudioFormat.Builder()
                        .setSampleRate(r)
                        .setChannelMask(mask)
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                        .build()
                )
                // At most about 100 ms waiting; the game's twice its Sound buffer, so that it can hold it
                .setBufferSizeInBytes(if (game) maxOf(min, r * want / 1000 * ch * 2 * 2) else maxOf(min, r / 10 * ch * 2))
                .setTransferMode(AudioTrack.MODE_STREAM)
            if (Build.VERSION.SDK_INT >= 26)
                builder.setPerformanceMode(AudioTrack.PERFORMANCE_MODE_LOW_LATENCY)
            track = runCatching { builder.build().also { it.setVolume(volume); if (!game) it.play() } }.getOrNull()
            channels = ch
            rate = r
            bufferMs = want
            playing = !game
            primed = 0
            underruns = 0
        }
        val t = track ?: return
        SoundDevices.route(t) // Settings › Sound › Devices: the chosen speakers
        t.write(pcm, 0, count, AudioTrack.WRITE_NON_BLOCKING)
        if (!game) return
        if (!playing) {
            // The Sound buffer first: larger is smoother on a weak line, smaller has less delay
            primed += count
            if (primed >= r * bufferMs / 1000 * ch) {
                runCatching { t.play() }
                playing = true
            }
        } else if (Build.VERSION.SDK_INT >= 24) {
            // It ran dry (the line hiccuped): fill the buffer again before it goes on
            val u = runCatching { t.underrunCount }.getOrDefault(underruns)
            if (u > underruns) {
                underruns = u
                runCatching { t.pause() }
                playing = false
                primed = count
            }
        }
    }

    @Synchronized
    fun release() = releaseLocked()

    private fun releaseLocked() {
        track?.let {
            runCatching { it.stop() }
            it.release()
        }
        track = null
    }
}


/**
 * Our microphone for the voice chat: what it hears, mono at 48 kHz, through the system's voice
 * path (its echo cancelling keeps the game's sound and the others' voices out).
 */
class MicIn(private val out: (ShortArray, Int, Int) -> Unit) {
    @Volatile private var running = false
    private var worker: Thread? = null

    @Synchronized
    fun start() {
        if (running) return
        running = true
        worker = thread(name = "ct-mic") {
            val rate = 48000
            val min = android.media.AudioRecord.getMinBufferSize(rate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT)
            // Settings › Cleaner voice: Android's noise suppressor and echo canceller; with both off, the microphone as it hears
            val noise = VoiceClean.noise(VoiceClean.app)
            val echo = VoiceClean.echo(VoiceClean.app)
            val record = runCatching {
                @Suppress("MissingPermission")
                android.media.AudioRecord(
                    if (noise || echo) android.media.MediaRecorder.AudioSource.VOICE_COMMUNICATION else android.media.MediaRecorder.AudioSource.MIC, rate,
                    AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, maxOf(min, rate / 10 * 2),
                )
            }.getOrNull()
            if (record == null || record.state != android.media.AudioRecord.STATE_INITIALIZED) {
                running = false
                return@thread
            }
            if (android.media.audiofx.AcousticEchoCanceler.isAvailable())
                runCatching { android.media.audiofx.AcousticEchoCanceler.create(record.audioSessionId)?.enabled = echo }
            if (android.media.audiofx.NoiseSuppressor.isAvailable())
                runCatching { android.media.audiofx.NoiseSuppressor.create(record.audioSessionId)?.enabled = noise }
            val buf = ShortArray(960)
            record.startRecording()
            while (running) {
                SoundDevices.route(record) // Settings › Sound › Devices: the chosen microphone
                val n = record.read(buf, 0, buf.size)
                if (n > 0) out(buf, n, rate)
            }
            SoundDevices.done(record)
            record.stop()
            record.release()
        }
    }

    @Synchronized
    fun stop() {
        running = false
        worker = null
    }
}
