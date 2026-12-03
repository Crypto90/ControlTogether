// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.net.ConnectivityManager
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.Inet4Address
import java.net.URL
import kotlin.concurrent.thread

/** Somebody who knocks while friends are let in by hand. */
data class Knock(val id: String, val name: String, val web: Boolean = false)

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
    /** How often the list of public rooms takes a picture of the game (0: never). */
    val previewMs: Int = 0,
    /** The friends who may touch this device's screen. */
    val touching: Set<Int> = emptySet(),
)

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
) {
    fun roomJson(cover: String = ""): String = JSONObject()
        .put("public", listed).put("title", title.trim()).put("game", game.trim()).put("lang", lang)
        .put("console", console).put("titleId", titleId).put("gc", gameComputer).put("cover", cover)
        .toString()
}

/**
 * Sharing with friends from this device (ct_host_*), the desktop app's Host page in short: one's
 * own console or game computer (its picture and sound to the friends too, everybody's controllers
 * mixed back to it), or this device's own screen and sound (DeviceCapture), which friends watch.
 * The invite, the link for web browsers, the room code, the public room, the relay, the voice chat.
 */
class HostShare(private val context: Context, private val keep: Keep, name: String, avatar: ByteArray?, val setup: HostSetup) : HostListener {
    private val lock = Any()
    private var handle = 0L
    private val _room = MutableStateFlow(HostRoom())
    val room: StateFlow<HostRoom> = _room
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
    /** Called with the number of people here (the host too) when it changes: the notification says it. */
    var onCount: ((Int) -> Unit)? = null
    private var capture: DeviceCapture? = null
    /** What the game shows now (one's console's picture, or this device's screen), for the list's picture of the room. */
    var snapshot: (((android.graphics.Bitmap?) -> Unit) -> Unit)? = null
    @Volatile private var closed = false
    private var facesSent: List<String>? = null
    private val voices = HashMap<Int, AudioOut>()
    /** Our own music to the room ("Your music"), and a friend's while it plays: from when sharing starts. */
    val music = OwnMusic(context, hosting = true).also { it.volume = keep.musicVolume / 100f }
    /** Our messages on their way (their preview being made). */
    private val _pending = MutableStateFlow<List<PendingLine>>(emptyList())
    val pending: StateFlow<List<PendingLine>> = _pending
    private var pendingKey = 0
    private val mic = MicIn { pcm, count, rate -> synchronized(lock) { if (handle != 0L) Native.hostMic(handle, pcm, count, rate) } }

    init {
        val relay = keep.relayMode
        // Eight in the room with the host, sixteen with a relay
        val h = Native.hostNew(name, avatar, if (relay != 0) 15 else 7, setup.policy, this)
        handle = h
        if (h == 0L) _problem.value = "Sharing could not start here."
        else {
            Native.hostNetwork(h, keep.meet, keep.stun)
            // One's own meeting point, list of rooms and page (Settings › Network & invites)
            Options(context).let { o -> SettingsNative.hostSetServers(h, o.meetServer, o.roomsServer, o.pageServer) }
            Native.hostWeb(h, keep.hostWeb)
            if (relay != 0) {
                val key = if (relay == 1) keep.relayKey.ifBlank { keep.supporterKey } else keep.relayLink
                Native.hostRelay(h, relay, key)?.let { _problem.value = "The relay: $it Change it in Settings › Hosting." }
            }
            Native.hostRoom(h, setup.roomJson())
            if (keep.supporterKey.isNotBlank()) Native.hostSupporter(h, keep.supporterKey)
            // A public room shows the game's picture from Sony's catalog
            if (setup.listed && setup.titleId.isNotEmpty()) thread(name = "ct-cover") {
                val cover = Covers.find(setup.titleId)
                if (cover.isNotEmpty()) call { Native.hostRoom(it, setup.roomJson(cover)) }
            }
        }
    }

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
                    val b = android.graphics.BitmapFactory.decodeByteArray(bytes, 0, bytes.size) ?: return@runCatching null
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
            if (h == 0L || !begin(h)) {
                c.stop()
                return@thread
            }
            Native.hostShareDevice(h, c.width, c.height, c.fps)
            synchronized(lock) { capture = c }
            snapshot = { done -> c.snapshot(done) }
            c.onVideo = { buf, offset, size -> synchronized(lock) { if (handle != 0L) Native.hostDeviceVideo(handle, buf, offset, size) } }
            c.onAudio = { pcm, frames -> synchronized(lock) { if (handle != 0L) Native.hostDeviceAudio(handle, pcm, frames, 2, 48000) } }
            if (!c.begin()) _problem.value = "This device's screen could not be shared."
        }
    }

    private fun begin(h: Long): Boolean {
        val answer = Native.hostStart(h, localAddress())
        if (answer.startsWith("!")) {
            _problem.value = answer.substring(1)
            return false
        }
        _room.value = _room.value.copy(invite = Rooms.shown(answer))
        music.attachHost(h, keep.musicGuestsControl, keep.musicGuestsPlay)
        _started.value = true
        if (setup.listed) pictures()
        return true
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

    override fun onState(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val pl = o.optJSONArray("players")
        val players = (0 until (pl?.length() ?: 0)).map { pl!!.getJSONObject(it) }.map {
            Player(it.optInt("slot"), it.optString("name"), it.optBoolean("host"), it.optBoolean("inControl"), it.optBoolean("canControl"),
                it.optInt("controller"), it.optBoolean("web"), it.optBoolean("supporter"), false, it.optInt("battery", 255), it.optInt("media"), it.optString("avatar"))
        }
        val pe = o.optJSONArray("pending")
        val pending = (0 until (pe?.length() ?: 0)).map { pe!!.getJSONObject(it) }.map { Knock(it.optString("id"), it.optString("name"), it.optBoolean("web")) }
        val before = _room.value
        val invite = o.optString("invite").takeIf { it.isNotEmpty() }?.let { Rooms.shown(it) } ?: before.invite
        _room.value = HostRoom(
            mode = o.optString("mode"), locked = o.optBoolean("locked"), players = players, pending = pending,
            invite = invite, web = o.optString("web"), code = o.optString("code"), codeProblem = o.optString("codeProblem"),
            listed = o.optBoolean("listed"), listProblem = o.optString("listProblem"),
            relay = o.optInt("relay"), relayError = o.optString("relayError"), relayFallback = o.optBoolean("relayFallback"),
            previewMs = o.optInt("previewMs"),
            touching = (0 until (pl?.length() ?: 0)).map { pl!!.getJSONObject(it) }.filter { it.optBoolean("desktop") }.map { it.optInt("slot") }.toSet(),
        )
        if (players.size != before.players.size) onCount?.invoke(players.size)
        faces()
    }

    override fun onChat(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val e = o.optJSONObject("embed")
        val line = ChatLine(seq = o.optInt("seq"), up = 0, slot = o.optInt("slot"), name = o.optString("name"), text = o.optString("text"),
            own = o.optBoolean("own"), history = false, reply = o.optInt("reply"),
            embed = e?.let { Embed(it.optString("url"), it.optString("site"), it.optString("title"), it.optString("description"), it.optString("image")) })
        _chat.value = (_chat.value.filterNot { it.seq == line.seq } + line).takeLast(200)
    }

    /** Friends' voices, each its own player, at the voices' volume. */
    override fun onAudio(stream: Int, pcm: ShortArray, count: Int, channels: Int, rate: Int) {
        val out = synchronized(voices) { voices.getOrPut(stream) { AudioOut(voice = true) } }
        out.volume = keep.voiceVolume / 100f
        out.write(pcm, count, channels, rate)
    }

    override fun onBlob(hash: String, data: ByteArray) {
        _pictures.value = _pictures.value + (hash to data)
        faces()
    }

    override fun onPointer(slot: Int, buttons: Int, x: Int, y: Int, wheel: Int, gone: Boolean) {
        val c = synchronized(lock) { capture } ?: return
        val (sw, sh) = screenSize()
        RemoteTouch.pointer(slot, buttons, x, y, wheel, gone, c.width, c.height, sw, sh)
    }

    /** The whole screen as it stands now (turned or not), as the shared picture shows it. */
    private fun screenSize(): Pair<Int, Int> {
        val wm = context.getSystemService(android.view.WindowManager::class.java)
        return if (android.os.Build.VERSION.SDK_INT >= 30) wm.maximumWindowMetrics.bounds.let { it.width() to it.height() }
        else android.graphics.Point().also { @Suppress("DEPRECATION") wm.defaultDisplay.getRealSize(it) }.let { it.x to it.y }
    }

    override fun onKeyframe() {
        synchronized(lock) { capture }?.requestKeyframe()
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
