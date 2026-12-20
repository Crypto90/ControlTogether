// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Bitmap
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.File
import java.util.concurrent.Executors

/** One kept clip: its file is named after when it was made (Unix time, milliseconds). */
class KeptClip(val id: String, val seconds: Int, val game: String, thumb: ByteArray?) {
    /** A JPEG of the game as one saved it; it comes a moment after the clip. */
    var thumb by mutableStateOf(thumb)
}

/**
 * Clips (docs/clips.md), as the desktop app has them (gui/src/clips.cpp): while something plays the core keeps the
 * last seconds in memory (ClipNative), Save clip makes a file of them, and the trim page (ClipsWeb.kt, the page's
 * own) makes a video of one. The files stay on this device (filesDir/clips), the last few of them.
 */
@SuppressLint("StaticFieldLeak") // the application's context
object Clips {
    /** Each is up to 200 MB: a phone keeps fewer than a computer. */
    private const val KEPT = 5
    private const val AGAIN_MS = 2000L
    /** How long a clip may be, in seconds (coplay/clip.h kClipLengths): a phone has less memory than a computer, so no 2 minutes. */
    val LENGTHS = listOf(15, 30, 60)
    /** Ctrl+K. */
    private const val USUAL_KEY = HidKeys.CTRL or 0x0E
    private lateinit var app: Context
    private val main = Handler(Looper.getMainLooper())
    private val worker = Executors.newSingleThreadExecutor()
    private val prefs by lazy { app.getSharedPreferences("clips", Context.MODE_PRIVATE) }

    /** The kept ones, the newest first. */
    var kept by mutableStateOf<List<KeptClip>>(emptyList())
        private set
    /** "Save clip" is there: something plays and clips are on. */
    var on by mutableStateOf(false)
        private set
    var saving by mutableStateOf(false)
        private set
    /** The note over the game that one was kept; after the session the ones nobody opened yet. */
    var note by mutableStateOf<KeptClip?>(null)
    var waiting by mutableStateOf<List<KeptClip>>(emptyList())

    private var playing = false
    private var session = listOf<KeptClip>()
    private var savedAt = -AGAIN_MS

    /** Opens one of the kept ones on the trim page, the newest for "" (the activity). */
    var open: ((String) -> Unit)? = null

    /** Asked by the controller (Create held and R3 pressed) on the core's thread: the activity saves one. */
    @Volatile var onCombo: (() -> Unit)? = null

    fun init(context: Context) {
        if (::app.isInitialized) return
        app = context.applicationContext
        wanted = prefs.getBoolean("wanted", true)
        seconds = prefs.getInt("seconds", 30).takeIf { it in LENGTHS } ?: 30
        ClipNative.setSeconds(seconds)
        key = prefs.getInt("key", USUAL_KEY)
        kept = folder().listFiles { f -> f.name.endsWith(".json") }.orEmpty().sortedByDescending { it.name }.mapNotNull { f ->
            val id = f.name.removeSuffix(".json")
            if (!file(id).isFile) return@mapNotNull null
            val o = runCatching { JSONObject(f.readText()) }.getOrNull() ?: return@mapNotNull null
            KeptClip(id, o.optInt("seconds"), o.optString("game"), File(folder(), "$id.jpg").takeIf { it.isFile }?.readBytes())
        }
    }

    fun folder(): File = File(app.filesDir, "clips").apply { mkdirs() }
    fun file(id: String): File = File(folder(), "${id.filter { it.isDigit() }}.ctclip")

    /** Settings › General › While streaming. */
    var wanted by mutableStateOf(true)
        private set

    fun want(want: Boolean) {
        wanted = want
        prefs.edit().putBoolean("wanted", want).apply()
        sync()
    }

    /** How many seconds a clip has; changed while one plays, it counts from then on. */
    var seconds by mutableIntStateOf(30)
        private set

    fun length(s: Int) {
        seconds = s
        prefs.edit().putInt("seconds", s).apply()
        ClipNative.setSeconds(s)
    }

    /** The key that saves one (HidKeys.shortcut), 0 for none. */
    var key by mutableIntStateOf(USUAL_KEY)
        private set

    fun useKey(k: Int) {
        key = k
        prefs.edit().putInt("key", k).apply()
    }

    /** While Settings waits for that key: each key press goes there (MainActivity.dispatchKeyEvent). True: it was taken. */
    var choosing: ((android.view.KeyEvent) -> Boolean)? = null

    /** What was chosen on the trim page last, as the page keeps it. */
    var look: String
        get() = prefs.getString("look", "") ?: ""
        set(v) = prefs.edit().putString("look", v).apply()

    private fun sync() {
        on = playing && wanted
        ClipNative.setOn(on)
    }

    /** Whether something plays now (a friend's session, one's own console, sharing); each new session begins empty. */
    fun playing(now: Boolean) {
        if (now == playing) return
        playing = now
        if (now) {
            session = emptyList()
            waiting = emptyList()
        } else {
            note = null
            waiting = session.filter { c -> kept.any { it === c } }
            session = emptyList()
        }
        sync()
    }

    /** One was opened: nothing waits any more. */
    fun seen() {
        session = emptyList()
        waiting = emptyList()
        note = null
    }

    /**
     * Keeps the last seconds (main thread). `shot`: a picture of the game as it is now; `tell`: everybody in the
     * session; `failed`: why nothing was kept, in words.
     */
    fun save(game: String, shot: ((Bitmap?) -> Unit) -> Unit, tell: (Int) -> Unit, failed: (String) -> Unit) {
        if (!playing) return
        if (!wanted) return failed("Clips are switched off under Settings › General.")
        val t = SystemClock.elapsedRealtime()
        if (saving || t - savedAt < AGAIN_MS) return // pressed twice in the excitement: one clip
        saving = true
        val made = System.currentTimeMillis()
        val id = made.toString()
        var picture: ByteArray? = null
        var clip: KeptClip? = null
        // The picture now; the clip may be there before it
        shot { b ->
            if (b != null) worker.execute {
                val jpeg = runCatching { jpeg(b) }.getOrNull() ?: return@execute
                runCatching { File(folder(), "$id.jpg").writeBytes(jpeg) }
                main.post { picture = jpeg; clip?.thumb = jpeg }
            }
        }
        worker.execute {
            val seconds = ClipNative.save(file(id).path.toByteArray(), game.toByteArray(), made)
            if (seconds > 0) runCatching {
                File(folder(), "$id.json").writeText(JSONObject().put("seconds", seconds).put("game", game).put("made", made).toString())
            }
            main.post {
                saving = false
                when {
                    seconds == 0 -> failed("There is nothing to keep yet. Try again in a moment.")
                    seconds < 0 -> failed("The clip could not be kept: is there room on this device?")
                    else -> {
                        savedAt = SystemClock.elapsedRealtime()
                        val c = KeptClip(id, seconds, game, picture)
                        clip = c
                        kept = listOf(c) + kept
                        while (kept.size > KEPT) remove(kept.last().id)
                        if (playing) session = listOf(c) + session
                        note = c
                        AppLog.i("A clip of the last $seconds seconds was kept")
                        tell(seconds)
                    }
                }
            }
        }
    }

    fun remove(id: String) {
        kept = kept.filter { it.id != id }
        worker.execute { for (end in arrayOf("json", "jpg", "ctclip")) File(folder(), "${id.filter { it.isDigit() }}.$end").delete() }
    }

    private fun jpeg(b: Bitmap): ByteArray {
        val small = Bitmap.createScaledBitmap(b, 480, (480L * b.height / b.width.coerceAtLeast(1)).toInt().coerceAtLeast(1), true)
        return ByteArrayOutputStream().also { small.compress(Bitmap.CompressFormat.JPEG, 82, it) }.toByteArray()
    }
}
