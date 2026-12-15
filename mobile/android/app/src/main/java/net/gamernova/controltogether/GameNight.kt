// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.graphics.Bitmap
import android.os.SystemClock
import android.util.Base64
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream

/*
 * Your game night (docs/supporters.md "Your game night"), as the desktop's and the page's (web/js/gamenight.js):
 * while a friend's session or sharing from here runs, its best moments by coplay's rule (the core's ct_night_*),
 * each with a picture of the game from just before it; when the evening was a good one (as the card after it
 * counts: half an hour or more with somebody) its pictures to keep or to share (ui/GameNightSheet.kt): the
 * evening, the evening in numbers, its best three moments, and the others under More moments. Everything stays on
 * the device until it is saved or shared. One night for the evening: Join again goes on with it.
 */

/** A moment of the evening with its picture (JPEG) and its words ("Nova lost it"). */
class NightMoment(val kind: String, val minute: Int, val words: String, val jpeg: ByteArray)

/** A good evening's pictures to offer: everybody (oneself added when shown), the moments, the numbers, the game. */
class NightPending(
    val minutes: Int, val people: List<SupportPerson>, val moments: List<NightMoment>, val numbers: JSONObject?,
    val gameJpeg: ByteArray?, val game: String, val console: String, val whenMs: Long,
)

class GameNight {
    private var night = 0L
    private var job: Job? = null
    /** The friend's session that sends everybody's inputs for the night (its presses), while it does. */
    private var inputsFrom: GuestSession? = null
    /** The last few pictures of the game, one a second (ms of the steady clock, the picture). */
    private val ring = ArrayDeque<Pair<Long, Bitmap>>()
    /** Each kept moment's picture, by its id. */
    private val frames = HashMap<Long, ByteArray>()
    @Volatile private var gameJpeg: ByteArray? = null
    private var gameAt = 0L
    private var startedAt = 0L
    private val main = android.os.Handler(android.os.Looper.getMainLooper())
    private var lastShot = 0L
    private var lastPrune = 0L
    /** The game and its console as the session says them (for the cards). */
    var game = ""
    var console = ""

    private fun now() = SystemClock.elapsedRealtime()

    /** A friend's session: from when it plays, every half second while it does (Join again goes on with the same night). */
    fun guest(scope: CoroutineScope, s: GuestSession) {
        job?.cancel()
        begin()
        // Everybody's inputs from the start, for as long as the night runs (as the page's and the desktop's)
        if (inputsFrom !== s) inputsFrom?.nightInputs(false)
        inputsFrom = s
        s.nightInputs(true)
        job = scope.launch {
            val p = s.phase.first { it is Phase.Playing || it is Phase.Failed || it is Phase.Ended }
            if (p !is Phase.Playing) return@launch
            while (isActive && s.phase.value is Phase.Playing) {
                val room = s.room.value
                if (room != null) console = when {
                    room.talkOnly -> ""
                    room.source == 1 -> "PC"
                    room.source == 2 -> "Xbox"
                    room.ps5 -> "PS5"
                    else -> "PS4"
                }
                tick({ s.nightStep(it) }, ringing = true) { done -> s.snapshot(960, 540, done) }
                delay(500)
            }
        }
    }

    /** Sharing from here: from when it has started to Stop sharing. */
    fun host(scope: CoroutineScope, h: HostShare) {
        job?.cancel()
        begin()
        job = scope.launch {
            h.started.first { it }
            while (isActive) {
                game = h.setup.game
                console = when (h.setup.console) { "ps5" -> "PS5"; "ps4" -> "PS4"; "pc" -> "PC"; else -> "" }
                // This device's screen: a picture of it turns its stream aside for a moment (DeviceShare.snapshot), so
                // only at the evening's moments, not one every second
                tick({ h.nightStep(it) }, ringing = !h.setup.device) { done -> h.snapshot?.invoke(done) ?: done(null) }
                delay(500)
            }
        }
    }

    private fun begin() {
        if (night != 0L) return
        night = Native.nightNew()
        startedAt = now()
        gameAt = startedAt
    }

    /**
     * One half second (main thread): the night's step, and a moment's picture kept. `ringing`: a picture of the game
     * once a second, and a moment's the one of them nearest to its lead before it; else one taken at the moment.
     */
    private fun tick(step: (Long) -> Long, ringing: Boolean, shot: ((Bitmap?) -> Unit) -> Unit) {
        val n = night.takeIf { it != 0L } ?: return
        val t = now()
        if (ringing && t - lastShot >= 1000) {
            lastShot = t
            shot { bitmap -> if (bitmap != null) main.post { took(t, bitmap) } }
        } else if (!ringing && ((gameJpeg == null && t - startedAt >= 60_000) || t - gameAt >= 5 * 60 * 1000L)) {
            gameAt = t
            shot { bitmap -> if (bitmap != null) jpegLater(bitmap) { gameJpeg = it } }
        }
        val v = step(n)
        val id = v ushr 32
        val lead = v and 0xffffffffL
        if (id != 0L) {
            if (ringing) keep(id, t - lead)
            else shot { bitmap -> if (bitmap != null) jpegLater(bitmap) { jpeg -> synchronized(frames) { frames[id] = jpeg } } }
        }
        if (t - lastPrune >= 2000) {
            lastPrune = t
            prune()
        }
    }

    private fun took(at: Long, bitmap: Bitmap) {
        ring.addLast(at to bitmap)
        while (ring.size > 4) ring.removeFirst()
        // The evening card's picture: a minute in (past a loading screen), then every five minutes
        if ((gameJpeg == null && at - startedAt >= 60_000) || (gameJpeg != null && at - gameAt >= 5 * 60 * 1000L)) {
            gameAt = at
            jpegLater(bitmap) { gameJpeg = it }
        }
    }

    /** The picture of a moment: of the last few, the one nearest to its lead before it. */
    private fun keep(id: Long, at: Long) {
        val best = ring.minByOrNull { kotlin.math.abs(it.first - at) } ?: return
        jpegLater(best.second) { jpeg -> synchronized(frames) { frames[id] = jpeg } }
    }

    /** Pictures of moments no longer kept go. */
    private fun prune() {
        val n = night.takeIf { it != 0L } ?: return
        val kept = runCatching { JSONArray(String(Native.nightKept(n))) }.getOrNull() ?: return
        val ids = (0 until kept.length()).map { kept.optLong(it) }.toSet()
        synchronized(frames) { frames.keys.retainAll(ids) }
    }

    private fun jpegLater(bitmap: Bitmap, done: (ByteArray) -> Unit) {
        CoroutineScope(Dispatchers.Default).launch {
            val jpeg = runCatching { jpeg(bitmap) }.getOrNull() ?: return@launch
            done(jpeg)
        }
    }

    private fun jpeg(bitmap: Bitmap): ByteArray =
        ByteArrayOutputStream().also { bitmap.compress(Bitmap.CompressFormat.JPEG, 86, it) }.toByteArray()

    /**
     * The evening is over (main thread): its pictures when `good` (the card's tally: half an hour or more with
     * somebody; null for a short one), else nothing. The night is let go of either way.
     */
    fun end(good: SupportPending?): NightPending? {
        job?.cancel()
        job = null
        inputsFrom?.nightInputs(false)
        inputsFrom = null
        val n = night
        night = 0L
        if (n == 0L) return null
        val o = runCatching { JSONObject(String(Native.nightEnd(n))) }.getOrNull()
        Native.nightFree(n)
        // The last round: a picture of now
        val last = o?.optLong("last") ?: 0L
        val latest = ring.lastOrNull()?.second
        if (last != 0L) (latest?.let { runCatching { jpeg(it) }.getOrNull() } ?: gameJpeg)?.let { synchronized(frames) { frames[last] = it } }
        val gameFrame = gameJpeg ?: latest?.let { runCatching { jpeg(it) }.getOrNull() }
        ring.clear()
        gameJpeg = null
        if (good == null || o == null) {
            synchronized(frames) { frames.clear() }
            return null
        }
        val list = o.optJSONArray("moments") ?: JSONArray()
        val moments = ArrayList<NightMoment>()
        for (i in 0 until list.length()) {
            val m = list.optJSONObject(i) ?: continue
            val jpeg = synchronized(frames) { frames[m.optLong("id")] } ?: continue
            moments.add(NightMoment(m.optString("kind"), m.optInt("minute"), m.optString("words"), jpeg))
        }
        synchronized(frames) { frames.clear() }
        return NightPending(good.minutes, good.people, moments, o.optJSONObject("numbers"), gameFrame, game, console,
            System.currentTimeMillis())
    }

    companion object {
        private fun b64(b: ByteArray?) = if (b == null) "" else Base64.encodeToString(b, Base64.NO_WRAP)

        /** A made-up evening's sky, for the tests' sheet: a dusk from `top` to `bottom`, a sun, hills. */
        private fun demoFrame(top: Int, bottom: Int, sun: Int): ByteArray {
            val b = Bitmap.createBitmap(960, 540, Bitmap.Config.ARGB_8888)
            val c = android.graphics.Canvas(b)
            val p = android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG)
            p.shader = android.graphics.LinearGradient(0f, 0f, 0f, 540f, top, bottom, android.graphics.Shader.TileMode.CLAMP)
            c.drawRect(0f, 0f, 960f, 540f, p)
            p.shader = null
            p.color = sun
            c.drawCircle(640f, 250f, 70f, p)
            p.color = 0xFF2A1638.toInt()
            val hills = android.graphics.Path().apply {
                moveTo(0f, 400f); lineTo(180f, 300f); lineTo(360f, 390f); lineTo(560f, 280f); lineTo(760f, 380f); lineTo(960f, 320f)
                lineTo(960f, 540f); lineTo(0f, 540f); close()
            }
            c.drawPath(hills, p)
            return ByteArrayOutputStream().also { b.compress(Bitmap.CompressFormat.JPEG, 86, it) }.toByteArray()
        }

        /** The tests' evening (--es page gamenight): made-up friends, moments and numbers, as the page's demo has them. */
        fun demo(): NightPending {
            val people = listOf(
                SupportPerson("Nova", null, PadLook.colour("PS5 (cosmic red)", "", "ds")),
                SupportPerson("Leo", null, PadLook.colour("PS5 (starlight blue)", "Xbox (electric volt)", "xb")),
                SupportPerson("Mia", null, PadLook.colour("PS5 (nova pink)", "PS4 (gold)", "ds4")),
            )
            val moments = listOf(
                NightMoment("laugh", 72, "Everybody laughed", demoFrame(0xFFF2A65A.toInt(), 0xFF8C3B5E.toInt(), 0xFFFFE9B0.toInt())),
                NightMoment("rush", 38, "The wildest minute", demoFrame(0xFF2B2F77.toInt(), 0xFF6A4C93.toInt(), 0xFFFFD166.toInt())),
                NightMoment("cheer", 95, "Everybody cheered", demoFrame(0xFF0F4C5C.toInt(), 0xFF5F0F40.toInt(), 0xFFFB8B24.toInt())),
                NightMoment("lostIt", 21, "Nova lost it", demoFrame(0xFF3D348B.toInt(), 0xFFE76F51.toInt(), 0xFFF7B801.toInt())),
            )
            val curve = JSONArray()
            for (m in 0 until 102) curve.put((22 + 18 * kotlin.math.sin(m / 7.0) + (if (m in 70..74) 55 else 0) + (if (m in 36..40) 40 else 0)).toInt().coerceIn(0, 100))
            val players = JSONArray()
            for ((i, p) in listOf("Alex" to 3100, "Nova" to 2700, "Leo" to 1900, "Mia" to 2300).withIndex())
                players.put(JSONObject().put("id", i + 1).put("name", p.first).put("talkMs", p.second * 1000L).put("presses", 2400 + 300 * i)
                    .put("emotes", 3 + i).put("loudest", 0.6 + 0.1 * i))
            val numbers = JSONObject().put("lengthMs", 102 * 60000L).put("curve", curve).put("laughs", 7).put("longestQuietMs", 41000)
                .put("players", players)
            return NightPending(102, people, moments, numbers, demoFrame(0xFF1B1D4D.toInt(), 0xFFB5577F.toInt(), 0xFFFFE3A3.toInt()),
                "Hollow Crown", "PS5", System.currentTimeMillis())
        }

        /**
         * The night as ctPad.card takes it (web/js/padpicture.js): oneself first, with one's picture and controller
         * (a skin's file from Keep), then everybody who was there.
         */
        fun cardNight(p: NightPending, ownName: String, ownPicture: ByteArray?, ownPad: PadLook?, ownSkin: ByteArray?, ownPlate: String = ""): JSONObject {
            val people = JSONArray()
            fun person(name: String, picture: ByteArray?, pad: PadLook?, skin: ByteArray?, plate: String) = JSONObject().put("name", name)
                .put("avatar", b64(picture)).put("pad", pad?.json() ?: JSONObject.NULL).put("skin", b64(skin)).put("plate", plate)
            people.put(person(ownName, ownPicture, ownPad, ownSkin, ownPlate))
            for (x in p.people) people.put(person(x.name, x.picture, x.pad, x.skin, x.plate))
            return JSONObject().put("minutes", p.minutes).put("game", p.game).put("console", p.console).put("when", p.whenMs)
                .put("frame", b64(p.gameJpeg)).put("people", people)
        }

        /** A moment as ctPad.card takes it: its picture, words, when, and its rank (1 to 3 highlights, more: moments). */
        fun cardMoment(m: NightMoment, rank: Int): JSONObject = JSONObject().put("kind", m.kind).put("minute", m.minute)
            .put("rank", rank).put("words", m.words).put("frame", b64(m.jpeg))

        /** "In numbers": the numbers, and the best three as stars on its curve. */
        fun cardNumbers(p: NightPending): JSONObject? {
            val numbers = p.numbers ?: return null
            val stars = JSONArray()
            for (m in p.moments.take(3)) stars.put(JSONObject().put("kind", m.kind).put("minute", m.minute))
            return JSONObject().put("numbers", numbers).put("stars", stars)
        }
    }
}
