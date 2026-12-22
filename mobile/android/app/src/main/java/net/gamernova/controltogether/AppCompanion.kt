// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Bitmap
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Base64
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.util.Date
import java.util.Locale
import java.util.concurrent.Executors
import kotlin.math.max

/**
 * The companion (docs/companion.md): a phone, a tablet or a browser window beside this device that shows what the app
 * does and works its switches, as the desktop's (gui/src/appcompanion.cpp). The core has the devices and the
 * connection (CompanionNative); the live stream's part comes from the stream's page (web/js/live/companion.js), the
 * display's and the emotes' from the display (web/js/companion/display.js), the room and the queue from the core's own
 * state. Here is the rest: what plays, the clips, the sounds, the music, this device, and the presses.
 *
 * It runs while the app is on the screen or something plays, not in a pocket. Main thread, but for the listener's calls.
 */
@SuppressLint("StaticFieldLeak") // the application's context
object AppCompanion : CompanionNative.Listener {
    /** What the activity lends. */
    class Hooks(
        val name: () -> String,
        /** What this device is: "phone", "tablet" or "TV". */
        val kind: String,
        val hasCamera: Boolean,
        val guest: () -> GuestSession?,
        val console: () -> ConsoleSession?,
        val host: () -> HostShare?,
        /** What is played, as far as it is known. */
        val game: () -> String,
        /** One's own console sleeps and the room stayed. */
        val asleep: () -> Boolean,
        val mic: (Boolean) -> Unit,
        val camera: (Boolean) -> Unit,
        val clip: () -> Unit,
        val snapshot: ((Bitmap?) -> Unit) -> Unit,
        val volumes: () -> Unit,
        /** The picture's fit or the statistics were changed here: the session's screen reads them again. */
        val screen: () -> Unit,
        val wake: () -> Unit,
        /** The session ends; true: and one's own console rests. */
        val end: (Boolean) -> Unit,
    )

    private const val EVERY_MS = 250L
    private const val SHOTS_MS = 350L
    private const val ROOM_CHAT_MOST = 60
    private const val TRACKS_MOST = 300
    private const val SCENE_MS = 4000L

    private val main = Handler(Looper.getMainLooper())
    private val worker by lazy { Executors.newSingleThreadExecutor() }
    private lateinit var app: Context
    private val prefs by lazy { app.getSharedPreferences("companion", Context.MODE_PRIVATE) }
    private val keep by lazy { Keep(app) }
    private var handle = 0L

    var hooks: Hooks? = null
        set(value) {
            field = value
            sync()
        }

    /** The switch in Settings, kept. */
    private var wanted = false
    private var visible = false
    private var running = false

    /** What the settings page shows (ct_companion_callbacks.state). */
    var stateJson = "{}"
        private set
    /** Who opened the code and waits for a word; `number` stands on its screen; `another`: the question before was about another device, a moment ago. */
    data class Asking(val peer: String, val name: String, val kind: String, val number: String, val another: Boolean)

    var asking by mutableStateOf<Asking?>(null)
        private set
    /** How many are connected. */
    var here by mutableStateOf(0)
        private set
    /** Settings › Companion while it is on the screen: it asks the question itself. */
    var page by mutableStateOf<CompanionWeb?>(null)
        private set

    private var seen = emptySet<String>()
    private var live = JSONObject()
    private var liveCan = JSONArray()
    private var liveMessages = JSONArray()
    private var hud: HudWeb? = null
    private var hudParts = JSONObject()
    private var hudOwned = emptyList<String>()

    // ------------------------------------------------------------------ when it runs

    fun init(context: Context) {
        if (::app.isInitialized) return
        app = context.applicationContext
        wanted = prefs.getBoolean("on", false)
    }

    /** The app is on the screen. */
    fun visible(on: Boolean) {
        visible = on
        page?.shown(on)
        sync()
    }

    private val plays: Boolean get() = hooks?.let { it.guest() != null || it.console() != null || it.host() != null } == true

    /** Something that decides whether it runs is another than before. */
    fun sync() {
        if (!::app.isInitialized) return
        val run = wanted && (visible || plays)
        if (run == running && (handle != 0L || !run)) return
        running = run
        if (handle == 0L) make(run) else CompanionNative.setOn(handle, run)
    }

    private fun make(on: Boolean) {
        handle = CompanionNative.create(CompanionNative.utf8(prefs.getString("kept", "") ?: ""), false, this)
        network()
        if (on) CompanionNative.setOn(handle, true)
    }

    /** Network & invites may be set anew (Settings closed). */
    fun network() {
        if (handle == 0L) return
        val o = Options(app)
        CompanionNative.network(handle, keep.meet, keep.stun, o.meetServer, o.pageServer)
    }

    // ------------------------------------------------------------------ Settings › Companion

    /** The settings page is made, or gone (null). */
    fun page(p: CompanionWeb?) {
        page = p
        if (p != null && handle == 0L) make(false)
    }

    /** A press on the settings page, or on the question over the game. */
    fun say(m: JSONObject) {
        val was = wanted
        when (m.optString("do")) {
            "on" -> wanted = m.optBoolean("on")
            "pairing" -> if (m.optBoolean("on")) wanted = true
        }
        if (wanted != was) {
            prefs.edit().putBoolean("on", wanted).apply()
            sync()
        }
        if (handle != 0L) CompanionNative.page(handle, CompanionNative.utf8(m.toString()))
    }

    fun allow(who: Asking, rights: Int) = say(JSONObject().put("do", "allow").put("peer", who.peer).put("rights", rights))

    // ------------------------------------------------------------------ the core's calls

    override fun onState(json: ByteArray) {
        val text = String(json, Charsets.UTF_8)
        val o = runCatching { JSONObject(text) }.getOrNull() ?: return
        main.post {
            stateJson = text
            asking = o.optJSONObject("asking")?.let { Asking(it.optString("peer"), it.optString("name"), it.optString("kind"), it.optString("number"), it.optBoolean("another")) }
            page?.state(text)
            val now = o.optInt("here")
            if ((now > 0) != (here > 0)) watch(now > 0)
            here = now
        }
    }

    override fun onKeep(kept: ByteArray) = prefs.edit().putString("kept", String(kept, Charsets.UTF_8)).apply()

    override fun onSeen(what: ByteArray) {
        val now = String(what, Charsets.UTF_8).split(' ').filter { it.isNotEmpty() }.toSet()
        main.post {
            val emotes = ("emotes" in now) != ("emotes" in seen)
            seen = now
            if (emotes) watchHud()
            main.removeCallbacks(shots)
            if ("shots" in now) shots.run()
            main.removeCallbacks(scenePicture)
            if ("scenes" in now) scenePicture.run()
        }
    }

    override fun onAct(press: Long, what: ByteArray, with: ByteArray) {
        val name = String(what, Charsets.UTF_8)
        val given = runCatching { JSONObject(String(with, Charsets.UTF_8)) }.getOrDefault(JSONObject())
        main.post { act(press, name, given) }
    }

    override fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray? = SettingsNative.httpPoster.httpPost(url, body, timeoutMs)

    // ------------------------------------------------------------------ the two pages that know a part of it

    private fun watch(on: Boolean) {
        main.removeCallbacks(tick)
        LiveStream.companion(JSONObject().put("do", "watch").put("on", on))
        watchHud(on)
        if (on) tick.run() else livePageGone()
    }

    /** The stream's page is there, or there anew. */
    fun livePage() {
        if (here > 0) LiveStream.companion(JSONObject().put("do", "watch").put("on", true))
    }

    fun livePageGone() {
        live = JSONObject()
        liveCan = JSONArray()
        liveMessages = JSONArray()
    }

    fun fromLive(m: JSONObject) {
        m.optJSONObject("parts")?.let { parts -> parts.keys().forEach { live.put(it, parts.opt(it)) } }
        m.optJSONArray("can")?.let { liveCan = it }
        m.optJSONArray("messages")?.let { liveMessages = it }
        soon()
    }

    fun hud(h: HudWeb?) {
        hud = h
        hudParts = JSONObject()
        if (h != null && here > 0) watchHud()
    }

    private fun owned(): List<String> = hooks?.let { it.guest()?.emotePacks ?: it.host()?.emotePacks } ?: listOf("free")

    private fun watchHud(on: Boolean = here > 0) {
        hudOwned = owned()
        hud?.companion(JSONObject().put("do", "watch").put("on", on).put("pictures", on && "emotes" in seen).put("owned", JSONArray(hudOwned)))
    }

    fun fromHud(m: JSONObject) {
        hudParts = m
        soon()
    }

    fun picture(see: String, name: String, data: String) {
        if (handle != 0L) CompanionNative.picture(handle, see, name, CompanionNative.utf8(data))
    }

    fun done(press: Long, error: String) {
        if (handle != 0L) CompanionNative.done(handle, press, CompanionNative.utf8(error))
        soon()
    }

    // ------------------------------------------------------------------ what is

    private val tick = object : Runnable {
        override fun run() {
            look()
            main.postDelayed(this, EVERY_MS)
        }
    }

    /** What a person waits for goes out at once, after everything that follows from the press. */
    private val now = Runnable { if (here > 0) look() }
    private fun soon() {
        main.removeCallbacks(now)
        main.postDelayed(now, 40)
    }

    private fun look() {
        val h = hooks
        if (handle == 0L || h == null) return
        val guest = h.guest()
        val host = if (guest == null) h.host() else null
        val console = if (guest == null) h.console() else null
        if (hud != null && hudOwned != owned()) watchHud()
        val parts = JSONObject()
        fun put(name: String, value: Any?) = parts.put(name, value ?: JSONObject.NULL)
        val chat = live.optJSONObject("chat")
        put("session", session(h, guest, host, console))
        put("live", livePart())
        put("roomchat", roomChat(guest, host))
        put("alerts", live.optJSONObject("alerts"))
        put("looks", live.optJSONObject("looks"))
        put("chat", chat)
        put("overlays", overlays())
        put("display", hudParts.optJSONObject("display"))
        put("emotes", if (guest != null || host != null) hudParts.optJSONArray("emotes") else null)
        put("clips", clips(guest != null || host != null || console != null))
        put("sound", sound(guest != null || host != null))
        put("music", music(guest, host))
        put("device", device(guest, host, console))
        val o = JSONObject()
            .put("app", JSONObject().put("name", deviceName(h)).put("version", BuildConfig.VERSION_NAME).put("device", h.kind.lowercase()))
            .put("can", JSONArray(can(h, guest, host, console)))
            .put("parts", parts)
            .put("chat", if (chat != null) liveMessages else JSONArray())
        // The room and the queue as the core said them last: whole, as they came
        val state = guest?.stateNow ?: host?.stateNow
        if (state != null) {
            o.put("age", SystemClock.elapsedRealtime() - state.at)
            o.put("mutedHere", JSONArray((guest?.mutedForMe?.value ?: host?.mutedHere?.value).orEmpty().toList()))
            host?.room?.value?.let { r ->
                o.put("link", r.roomLink.ifEmpty { r.webLink.ifEmpty { r.invite } })
                o.put("eachTheirOwn", r.eachOwn)
            }
        }
        val json = o.toString()
        CompanionNative.look(handle, CompanionNative.utf8(if (state == null) json else
            json.dropLast(1) + ",\"" + (if (guest != null) "guest" else "host") + "\":" + state.json + "}"))
    }

    private fun deviceName(h: Hooks): String {
        val name = h.name().trim()
        // Until somebody chose one, a player has the device's own name (MainActivity.defaultName())
        return if (name.isEmpty() || name == Build.MODEL) Build.MODEL else "$name’s ${h.kind}"
    }

    private fun session(h: Hooks, guest: GuestSession?, host: HostShare?, console: ConsoleSession?): JSONObject? {
        if (guest == null && host == null && console == null) return null
        val s = JSONObject()
        val room = guest?.room?.value
        s.put("role", if (guest != null) "guest" else if (host != null) "host" else "alone")
        s.put("title", when {
            guest != null -> room?.hostName?.takeIf { it.isNotBlank() }?.let { "$it’s session" } ?: "A friend’s session"
            host != null -> host.setup.title.trim().ifEmpty { playsOn(host, console) }
            else -> console!!.name
        })
        s.put("game", host?.setup?.game?.takeIf { it.isNotBlank() } ?: h.game())
        s.put("source", if ((room?.source ?: 0) != 0 || host?.device == true || console?.computer == true) "computer" else "console")
        if (guest != null || host != null) {
            val on = if (guest != null) guest.talking.value && !guest.muted.value else host!!.talking.value && !host.muted.value
            s.put("mic", JSONObject().put("on", on))
            if (h.hasCamera) s.put("camera", JSONObject().put("on", (guest?.camera ?: host!!.camera).value))
        }
        return s
    }

    private fun playsOn(host: HostShare?, console: ConsoleSession?): String = when {
        console != null -> console.name
        host?.device == true -> "This device"
        host?.talk == true -> "Just talk"
        else -> host?.setup?.console.orEmpty()
    }

    /** On air, or with all it takes: a place without its key is there from the start, for everybody. */
    private val streams: Boolean get() = LiveStream.canGoLive && (LiveStream.live || LiveStream.places.any { LiveStream.missing(it).isEmpty() })

    private fun livePart(): JSONObject? {
        if (!streams) return null
        val scenes = live.optJSONObject("scenes")
        val viewers = scenes?.optInt("viewers", -1) ?: -1
        val upright = LiveStream.places.any { it.on && it.upright }
        val on = LiveStream.live
        val l = JSONObject().put("on", on).put("seconds", if (on) LiveStream.stats.optLong("seconds") else 0)
        if (viewers >= 0) l.put("viewers", viewers)
        l.put("wide", LiveStream.places.any { it.on && !it.upright } || !upright).put("upright", upright)
        l.put("scene", scenes?.optString("scene") ?: LiveStream.sceneShown)
        l.put("scenes", scenes?.optJSONArray("scenes") ?: JSONArray(LiveStream.scenes.map { JSONObject().put("id", it.first).put("name", it.second) }))
        val places = JSONArray()
        for (p in LiveStream.places) {
            val now = if (on) LiveStream.placesNow[p.id] else null
            val o = JSONObject().put("id", p.id).put("platform", p.service).put("name", p.name).put("on", p.on)
                .put("state", when (now?.state) { "live" -> "live"; "connecting" -> "starting"; "reconnecting" -> "again"; else -> "off" })
            val problem = now?.error.orEmpty().ifEmpty { if (p.on) LiveStream.missing(p) else "" }
            if (problem.isNotEmpty()) o.put("problem", problem)
            if (viewers >= 0 && p.service == "twitch" && now?.state == "live") o.put("viewers", viewers)
            places.put(o)
        }
        return l.put("places", places)
    }

    private fun roomChat(guest: GuestSession?, host: HostShare?): JSONArray? {
        val list = (guest?.chat ?: host?.chat ?: return null).value
        val deleted = (guest?.marks ?: host!!.marks).value.deleted
        val out = JSONArray()
        for (line in list.takeLast(ROOM_CHAT_MOST)) {
            val o = JSONObject().put("key", line.seq.toString()).put("name", line.name).put("text", line.text)
            if (line.own) o.put("mine", true)
            if (line.seq in deleted) o.put("gone", true)
            out.put(o)
        }
        return out
    }

    private fun overlays(): JSONArray? {
        val out = JSONArray()
        for (list in arrayOf(live.optJSONArray("overlays"), hudParts.optJSONArray("overlays")))
            for (i in 0 until (list?.length() ?: 0)) out.put(list!!.get(i))
        return out.takeIf { it.length() > 0 }
    }

    private fun clips(plays: Boolean): JSONObject {
        val kept = JSONArray()
        val day = android.text.format.DateFormat.getDateFormat(app)
        val time = android.text.format.DateFormat.getTimeFormat(app)
        for (c in Clips.kept) {
            val made = c.id.filter { it.isDigit() }.toLongOrNull() ?: 0L
            kept.put(JSONObject().put("id", c.id).put("game", c.game).put("seconds", c.seconds).put("people", "")
                .put("when", (if (android.text.format.DateUtils.isToday(made)) time else day).format(Date(made))))
        }
        return JSONObject().put("wanted", Clips.wanted).put("seconds", Clips.seconds).put("lengths", JSONArray(Clips.LENGTHS))
            .put("saving", Clips.saving).put("here", plays).put("kept", kept)
    }

    private fun sound(room: Boolean): JSONArray {
        fun level(id: String, name: String, value: Int) = JSONObject().put("id", id).put("name", name).put("value", value)
        val out = JSONArray().put(level("game", "Game", keep.gameVolume))
        if (room) out.put(level("voices", "Friends’ voices", keep.voiceVolume)).put(level("music", "Music in the room", keep.musicVolume))
        // As the page has it until somebody chose (web/js/live/alerts.js)
        val alerts = if (LiveSettings.get(app, "alerts/sound_volume") == null) 80 else LiveSettings.int(app, "alerts/sound_volume")
        if (streams) out.put(level("alerts", "Alerts", alerts))
        return out
    }

    /** One's own list plays, or may (a guest: only while it is the room's music). */
    private fun ownList(guest: GuestSession?, host: HostShare?): OwnMusic? =
        if (guest != null) guest.ownMusic?.takeIf { it.state.value.on } else host?.music

    private fun music(guest: GuestSession?, host: HostShare?): JSONObject? {
        if (guest == null && host == null) return null
        val tracks = JSONArray()
        fun song(index: Int, title: String, by: String) { if (index < TRACKS_MOST) tracks.put(JSONObject().put("index", index).put("title", title).put("by", by)) }
        val m = JSONObject()
        val own = ownList(guest, host)?.state?.value
        if (own != null) {
            val dj = own.djNow?.takeIf { own.dj != 0 }
            if (own.list.isEmpty() && dj == null && own.program.isEmpty()) return null
            val shown = own.shown
            m.put("title", dj?.title ?: own.program.ifEmpty { shown?.title.orEmpty() })
            m.put("by", if (dj != null) dj.artist.ifEmpty { own.djName } else if (own.program.isEmpty()) shown?.artist.orEmpty() else "")
            m.put("playing", dj?.playing ?: (own.on && own.playing))
            m.put("mayPlay", own.list.isNotEmpty()).put("current", if (dj == null && own.program.isEmpty()) own.current else -1)
            own.list.forEachIndexed { i, t -> song(i, t.title, t.artist) }
        } else {
            val now = guest?.music?.value?.takeIf { it.kind != 0 } ?: return null
            val dj = guest.room.value?.players?.firstOrNull { it.slot == now.dj }?.name
            m.put("title", now.title).put("by", now.artist.ifEmpty { dj.orEmpty() }).put("playing", now.playing).put("mayPlay", now.guestsControl).put("current", -1)
            now.list.forEachIndexed { i, t -> song(i, t.title, t.artist) }
        }
        return m.put("tracks", tracks)
    }

    private fun device(guest: GuestSession?, host: HostShare?, console: ConsoleSession?): JSONObject? {
        if (guest == null && host == null && console == null) return null
        val d = JSONObject()
        d.put("name", if (guest != null) guest.room.value?.hostName.orEmpty() else playsOn(host, console))
        if (guest != null) d.put("picture", keep.pictureFit)
        if (guest != null || console != null) d.put("stats", keep.statsLevel > 0)
        d.put("asleep", guest?.room?.value?.asleep ?: (hooks?.asleep?.invoke() == true))
        val numbers = JSONArray()
        fun number(id: String, name: String, value: String) = numbers.put(JSONObject().put("id", id).put("name", name).put("value", value))
        (guest?.stats ?: console?.stats)?.value?.let { s ->
            number("rate", "Bit rate", String.format(Locale.ROOT, "%.1f Mbit/s", s.kbps / 1000))
            if (s.loss >= 0) number("loss", "Lost on the way", String.format(Locale.ROOT, "%.1f %%", s.loss))
            if (s.dropped >= 0) number("dropped", "Pictures left out", s.dropped.toString())
        }
        return d.put("numbers", numbers)
    }

    private fun mayWake(guest: GuestSession?, host: HostShare?): Boolean =
        if (guest != null) guest.room.value?.let { it.asleep && it.me?.mayWake == true } == true else host != null && hooks?.asleep?.invoke() == true

    private fun can(h: Hooks, guest: GuestSession?, host: HostShare?, console: ConsoleSession?): List<String> {
        val can = mutableListOf("clips-on", "clips-length", "clip-remove", "volume")
        if (guest == null && host == null && console == null) return can
        can += listOf("clip", "end")
        if (hud != null) can += listOf("overlay", "display")
        if (guest != null) can += "picture"
        if (guest != null || console != null) can += "stats"
        // A guest's is the host's console, where the host lets them
        if (guest?.room?.value?.me?.maySleep == true || console?.console == true && !h.asleep()) can += "end-sleep"
        if (streams) can += listOf("place", "live-start", "live-stop")
        for (i in 0 until liveCan.length()) if (liveCan.optString(i) !in can) can += liveCan.optString(i)
        if (mayWake(guest, host)) can += "wake"
        if (guest == null && host == null) return can
        if (h.hasCamera && guest?.room?.value?.rights?.camera != false) can += "camera"
        if (host != null || guest?.music?.value?.guestsControl == true || ownList(guest, null) != null) can += "music"
        return can
    }

    // ------------------------------------------------------------------ pictures, while somebody looks at them

    private fun jpeg(bitmap: Bitmap, across: Int, quality: Int): String {
        val small = if (bitmap.width > across) Bitmap.createScaledBitmap(bitmap, across, max(1, across * bitmap.height / bitmap.width), true) else bitmap
        val out = ByteArrayOutputStream()
        small.compress(Bitmap.CompressFormat.JPEG, quality, out)
        return "data:image/jpeg;base64," + Base64.encodeToString(out.toByteArray(), Base64.NO_WRAP)
    }

    private fun send(see: String, name: String, bitmap: Bitmap?, across: Int, quality: Int, then: () -> Unit = {}) {
        if (bitmap == null) {
            picture(see, name, "")
            return then()
        }
        worker.execute {
            val data = runCatching { jpeg(bitmap, across, quality) }.getOrDefault("")
            main.post {
                picture(see, name, data)
                then()
            }
        }
    }

    /** When each shape's picture was asked for, 0 while none is on its way. */
    private val shotAt = LongArray(LiveNative.SHAPES)

    /** What goes out now, a few times a second. */
    private val shots = object : Runnable {
        override fun run() {
            val now = SystemClock.elapsedRealtime()
            for (shape in 0 until LiveNative.SHAPES) {
                // One at a time; an answer that never came (the picture ended meanwhile) is not waited for
                if (shotAt[shape] != 0L && now - shotAt[shape] < 2000) continue
                shotAt[shape] = now
                val upright = shape == LiveNative.UPRIGHT
                val across = if (upright) 270 else 640
                LiveStream.preview(shape, across) { bitmap -> send("shots", if (upright) "shot.upright" else "shot.wide", bitmap, across, 70) { shotAt[shape] = 0L } }
            }
            main.postDelayed(this, SHOTS_MS)
        }
    }

    /** The game's own small picture, for the scene that shows it. */
    private val scenePicture = object : Runnable {
        override fun run() {
            if (plays) hooks?.snapshot?.invoke { bitmap -> main.post { if (bitmap != null) send("scenes", "scene.game", bitmap, 320, 72) } }
            main.postDelayed(this, SCENE_MS)
        }
    }

    // ------------------------------------------------------------------ presses

    private fun act(press: Long, what: String, with: JSONObject) {
        val id = with.optString("id")
        val toHud = what == "display" || (what == "overlay" && id.startsWith("hud:"))
        val m = JSONObject().put("do", "press").put("press", press).put("what", what).put("with", with)
        // These two answer themselves ("companion-done")
        if (toHud) return hud?.companion(m) ?: done(press, "There is no game picture right now.")
        if (what in LIVE) return if (LiveStream.stage != null) LiveStream.companion(m) else done(press, "You are not live right now.")
        done(press, runCatching { act(what, with) }.getOrElse { it.message ?: "That did not work." })
    }

    /** web/js/live/companion.js PRESSES */
    private val LIVE = setOf("scene", "countdown", "alert-skip", "alert-pause", "alert-clear", "alert-test", "overlay", "look",
        "chat-big", "chat-hide", "chat-test", "chat-send")

    /** What went wrong, "" for nothing. */
    private fun act(what: String, with: JSONObject): String {
        val h = hooks ?: return NO_SESSION
        val id = with.optString("id")
        val on = with.optBoolean("on")
        when (what) {
            "clips-on" -> { Clips.want(on); return "" }
            "clips-length" -> { with.optInt("seconds").takeIf { it in Clips.LENGTHS }?.let { Clips.length(it) }; return "" }
            "clip-remove" -> { Clips.remove(id); return "" }
            "volume" -> { volume(id, with.optInt("value").coerceIn(0, 100)); return "" }
        }
        val guest = h.guest()
        val host = if (guest == null) h.host() else null
        val console = if (guest == null) h.console() else null
        if (guest == null && host == null && console == null) return NO_SESSION
        when (what) {
            "clip" -> return when {
                !Clips.wanted -> "Clips are switched off."
                !Clips.on || Clips.saving -> "There is nothing to keep yet, or one was saved a moment ago."
                else -> { h.clip(); "" }
            }
            "end" -> { h.end(false); return "" }
            "end-sleep" -> { h.end(true); return "" }
            "wake" -> { if (guest != null) guest.wake() else h.wake(); return "" }
            "picture" -> { keep.pictureFit = with.optString("mode").takeIf { it == "zoom" || it == "stretch" } ?: "fit"; h.screen(); return "" }
            "stats" -> { keep.statsLevel = if (!on) 0 else max(1, keep.statsLevel); h.screen(); return "" }
            "place" -> { LiveStream.setPlaceOn(id, on); return "" }
            "live-start" -> return LiveStream.start()
            "live-stop" -> { LiveStream.stop(); return "" }
        }
        if (guest == null && host == null) return "This session is not shared right now."
        val slot = with.optInt("slot", -1)
        val queue: QueueRunner = guest ?: host!!
        when (what) {
            "mic" -> mic(h, guest, host, on)
            "camera" -> h.camera(on)
            "hear" -> guest?.muteForMe(slot, !on) ?: host!!.muteHere(slot, !on)
            "say" -> {
                val text = with.optString("text").trim()
                if (text.toByteArray().size > 400) return "That is too long."
                if (text.isNotEmpty()) guest?.say(text, 0) ?: host!!.say(text)
            }
            // Sooner than a second after the last one it is left out: no word about it
            "emote" -> guest?.emote(with.optString("pack"), with.optInt("index")) ?: host!!.emote(with.optString("pack"), with.optInt("index"))
            "music" -> music(guest, host, with.optString("what"), with.optInt("index"))
            "queue-on" -> queue.queueOn(on)
            "queue-set" -> queue.queueSet(JSONObject().also { o ->
                for (key in arrayOf("seats", "turnMinutes")) if (with.has(key)) o.put(key, with.optInt(key))
                for (key in arrayOf("subscribersFirst", "skipAbsent", "twitchOnly", "open")) if (with.has(key)) o.put(key, with.optBoolean(key))
            })
            "queue-keep" -> queue.queueKeepRound()
            "queue-remove" -> queue.queueRemove(id)
            "round-over" -> queue.queueRoundOver()
            else -> return if (host != null) room(host, what, with, slot, on) else when (what) {
                "give" -> { guest!!.passControl(slot); "" }
                "next-turn" -> { guest!!.endTurn(); "" }
                else -> UNKNOWN
            }
        }
        return ""
    }

    private fun volume(id: String, value: Int) {
        when (id) {
            "game" -> keep.gameVolume = value
            "voices" -> keep.voiceVolume = value
            "music" -> keep.musicVolume = value
            "alerts" -> return LiveSettings.set(app, "alerts/sound_volume", value)
        }
        hooks?.volumes?.invoke()
    }

    private fun mic(h: Hooks, guest: GuestSession?, host: HostShare?, on: Boolean) {
        val talking = (guest?.talking ?: host!!.talking).value
        if (on && !talking) h.mic(true) // the permission first, asked on this device
        if (talking || on) guest?.mute(!on) ?: host!!.mute(!on)
    }

    private fun music(guest: GuestSession?, host: HostShare?, what: String, index: Int) {
        val own = ownList(guest, host)
        if (own != null) when (what) {
            "toggle" -> own.toggle()
            "next" -> own.next()
            "previous" -> own.previous()
            "play" -> own.play(index)
        } else guest?.music?.value?.let { m ->
            // A wish: the host's app answers it (Native.music)
            when (what) {
                "toggle" -> guest.music(if (m.playing) 2 else 1, m.track)
                "next" -> guest.music(3, m.track)
                "previous" -> guest.music(4, m.track)
                "play" -> guest.music(6, index)
            }
        }
    }

    /** The host's own, with the words and checks of docs/automation.md. */
    private fun room(host: HostShare, what: String, with: JSONObject, slot: Int, on: Boolean): String {
        val friend = host.room.value.players.any { it.slot == slot && !it.host }
        when (what) {
            "lock" -> host.lock(with.optBoolean("locked"))
            "join-policy" -> host.joinPolicy(when (with.optString("policy")) { "open" -> 0; "watch-first" -> 1; "ask" -> 2; else -> return UNKNOWN })
            "mode" -> {
                if (host.device || host.talk) return "Friends watch this device: there is no controller to share."
                host.mode(when (with.optString("mode")) {
                    "together" -> 0
                    "one-at-a-time" -> 1
                    "only-me" -> 2
                    "each-their-own" -> if (host.room.value.eachOwn) 3 else return "Each their own controller only works on a game computer."
                    else -> return UNKNOWN
                })
            }
            "control" -> {
                when (with.optString("policy")) { "pick-up" -> host.turnPolicy(0); "host-decides" -> host.turnPolicy(1); "turns" -> host.turnPolicy(2) }
                if (with.has("turnMinutes")) host.turnMinutes(with.optInt("turnMinutes").coerceIn(0, 240))
                if (with.has("mayPass")) host.mayPass(with.optBoolean("mayPass"))
                if (with.has("hostTakesTurns")) host.hostTakesTurns(with.optBoolean("hostTakesTurns"))
                if (with.has("skipAbsent")) host.skipAbsent(with.optBoolean("skipAbsent"))
                if (with.has("guestSystemButtons")) host.systemButtons(with.optBoolean("guestSystemButtons"))
            }
            "give" -> if (slot == 0 || friend) host.giveControl(slot) else return NOBODY
            "next-turn" -> host.nextTurn()
            "pause-turns" -> host.pauseTurns(with.optBoolean("paused"))
            "extend-turn" -> host.extendTurn(with.optInt("minutes").coerceIn(1, 240))
            "can-play" -> if (friend) host.letPlay(slot, with.optBoolean("allowed")) else return NOBODY
            "kick" -> if (friend) { if (with.optBoolean("block")) host.block(slot) else host.kick(slot) } else return NOBODY
            "admit" -> host.room.value.pending.firstOrNull { it.id == with.optString("id") }?.let { host.admit(it, with.optBoolean("allow")) } ?: return "They do not wait any more."
            "silence" -> if (friend) host.silence(slot, on) else return NOBODY
            "cam-block" -> if (friend) host.camBlocked(slot, on) else return NOBODY
            else -> return UNKNOWN
        }
        return ""
    }

    private const val NO_SESSION = "No session is running."
    private const val NOBODY = "They are not here any more."
    private const val UNKNOWN = "This app does not know that."
}

/** A state as the core said it, and when (SystemClock.elapsedRealtime). */
class StateNow(val json: String, val at: Long = SystemClock.elapsedRealtime())
