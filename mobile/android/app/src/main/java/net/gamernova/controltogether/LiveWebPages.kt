// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.app.Presentation
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.ColorSpace
import android.graphics.HardwareRenderer
import android.graphics.ImageFormat
import android.graphics.PixelFormat
import android.graphics.RenderNode
import android.graphics.drawable.ColorDrawable
import android.hardware.HardwareBuffer
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import android.media.ImageReader
import android.os.Build
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.os.SystemClock
import android.util.Base64
import android.util.Log
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import android.widget.FrameLayout
import androidx.annotation.RequiresApi
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import kotlin.concurrent.thread
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * The browser sources that run now (docs/live-streaming.md; LiveSources.kt says which, LiveWebPage.kt is one of them),
 * as the desktop's gui/src/qml/scenes/WebPages.qml and WebLayer.qml: one web view for each, however many pictures it
 * shows on, and only while one of them is drawn.
 *
 * The web views are on a small screen of their own that nobody sees, one of the page's pixels one of its pixels,
 * whatever this device's own screen is like. Where a page shows (on the stream's pictures, LivePicture.kt, between the
 * stream's page and the alerts; on this device's screen, over the game) a PageSpot draws it, as large as it is there,
 * each time the page drew something new: the web view's own picture on the graphics chip, not a copy of its pixels. The
 * settings get small pictures of them, about one a second. All of it on the main thread, except the sound.
 */
@SuppressLint("StaticFieldLeak") // the application's context
object LiveWebPages {
    private val main = Handler(Looper.getMainLooper())
    private lateinit var app: Context

    /** A picture has web pages, or none any more: its alerts are a layer of their own then (LiveStream). */
    var onOver: ((shape: Int, on: Boolean) -> Unit)? = null

    private var kept: String? = null
    private var list: List<LiveSource> = emptyList()
    private val running = LinkedHashMap<String, LiveWebPage>()
    /** The stream's pictures that go out: where their web pages are drawn. */
    private var boards: Map<Int, PageBoard> = emptyMap()
    /** This device's own screen: what only the player sees, or sees too. */
    private var screen: ScreenBoard? = null
    /** A session's picture is on it. */
    private var playing = false
    /** The settings show the pictures. */
    private var looking = false
    private var sceneUp = false
    /** Loaded again from the settings, and heard here until then. */
    private val trying = HashMap<String, Long>()
    private val over = HashSet<Int>()
    private var home: Home? = null

    fun init(context: Context) {
        if (::app.isInitialized) return
        app = context.applicationContext
        LiveSettings.watch { read() }
        main.post { read() }
    }

    /** The tests' way in (scripts/sources-check.sh): this page on both pictures instead of the settings' list, until the app quits. */
    fun test(address: String) {
        testing = true
        list = LiveSources.read(listOf(mapOf("id" to "test", "address" to address, "where" to "both", "page" to listOf(800, 400),
            "wide" to listOf(960, 540, 640, 320), "upright" to listOf(140, 1000, 800, 400))))
        sync()
    }
    private var testing = false

    /** The list, when it changed (every setting of going live comes by here). */
    private fun read() {
        if (testing) return
        val text = LiveSettings.string(app, "sources/list")
        if (text == kept) return
        kept = text
        list = LiveSources.read(LiveSettings.sources(text))
        sync()
    }

    // ---- what is drawn now

    fun show(now: Map<Int, PageBoard>) {
        if (now == boards) return
        val gone = boards.keys - now.keys
        boards = now
        now.values.forEach { it.onSize = ::place }
        sync()
        gone.forEach { streamShot(it, null) }
    }

    fun play(on: Boolean) {
        if (on == playing) return
        playing = on
        sync()
    }

    /** This device's own screen, over the display on the game picture; `away`: something of the app's is in front of the game. */
    fun over(content: ViewGroup, away: Boolean) {
        val s = screen?.takeIf { it.parent === content } ?: ScreenBoard(content.context).also {
            (screen?.parent as? ViewGroup)?.removeView(screen)
            screen = it
            it.pages.onSize = ::place
            content.addView(it, ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
            place()
        }
        if (content.getChildAt(content.childCount - 1) !== s) s.bringToFront()
        s.visibility = if (away) View.INVISIBLE else View.VISIBLE
    }

    /** The activity that shows it goes. */
    fun left(content: ViewGroup) {
        val s = screen?.takeIf { it.parent === content } ?: return
        content.removeView(s)
        screen = null
    }

    fun scene(up: Boolean) {
        if (up == sceneUp) return
        sceneUp = up
        place()
    }

    /** The settings show the pictures, or no longer. */
    fun look(on: Boolean) {
        if (on) told = ""
        if (on == looking) {
            if (on) tell()
            return
        }
        looking = on
        shots.clear()
        main.removeCallbacks(shotTick)
        if (on) main.postDelayed(shotTick, 300) else {
            trying.clear()
            still?.close()
            still = null
        }
        sync()
    }

    fun reload(id: String) {
        trying[id] = SystemClock.elapsedRealtime() + 20_000
        running[id]?.again()
    }

    // ---- which pages run, and where they are

    private fun on(shape: Int) = if (shape == LiveNative.UPRIGHT) LiveSources.Picture.Upright else LiveSources.Picture.Wide

    private fun sync() {
        if (!::app.isInitialized) return
        val drawn = HashSet<LiveSources.Picture>()
        if (looking) drawn.addAll(LiveSources.Picture.entries)
        boards.keys.forEach { drawn.add(on(it)) }
        if (playing) drawn.add(LiveSources.Picture.Screen)
        val wanted = list.filter { LiveSources.runs(it, drawn) }
        running.keys.filter { id -> wanted.none { it.id == id } }.forEach { id ->
            running.remove(id)?.close()
            shots.remove(id)
        }
        if (wanted.isEmpty()) {
            home?.close()
            home = null
        } else {
            val at = home ?: Home.make(app).also { home = it }
            if (at != null) for (s in wanted) {
                val page = running.getOrPut(s.id) {
                    LiveWebPage(s.id, at.root).also { p ->
                        p.onChange = ::tell
                        p.onSound = { heard(s.id, it) }
                        p.onDrawn = { drawn(p) }
                    }
                }
                page.show(s.address, s.width, s.height)
            }
        }
        for (shape in 0 until LiveNative.SHAPES) {
            val now = shape in boards && wanted.any { LiveSources.isOn(it, on(shape)) }
            if (now != shape in over) {
                if (now) over.add(shape) else over.remove(shape)
                onOver?.invoke(shape, now)
            }
        }
        place()
        tell()
    }

    /** Every page to its places, the later ones on top. */
    private fun place() {
        for ((shape, board) in boards) place(board, on(shape))
        screen?.let { if (playing) place(it.pages, LiveSources.Picture.Screen) else it.pages.removeAllViews() }
    }

    private fun place(board: PageBoard, picture: LiveSources.Picture) {
        val unit = board.width.toFloat() / if (picture == LiveSources.Picture.Upright) 1080f else 1920f
        val there = list.filter { LiveSources.isOn(it, picture) }.mapNotNull { s -> running[s.id]?.let { s to it } }
        val spots = (0 until board.childCount).map { board.getChildAt(it) as PageSpot }
        val order = there.map { (s, page) ->
            (spots.firstOrNull { it.page === page } ?: PageSpot(board.context, page)).also { spot ->
                val at = s.spot(picture)
                spot.at(at.x.toFloat() * unit, at.y.toFloat() * unit, at.w.toFloat() * unit / max(1, page.width))
                spot.visibility = if (unit > 0 && LiveSources.seen(s, picture, sceneUp)) View.VISIBLE else View.GONE
            }
        }
        if (order != spots) {
            board.removeAllViews()
            order.forEach { board.addView(it, FrameLayout.LayoutParams(1, 1)) }
        }
        order.forEach { it.fit() }
    }

    private fun drawn(page: LiveWebPage) {
        boards.values.forEach { it.drawn(page) }
        screen?.pages?.drawn(page)
    }

    /** Where a picture's web pages are drawn. */
    class PageBoard(context: Context) : FrameLayout(context) {
        var onSize: (() -> Unit)? = null
        override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
            super.onSizeChanged(w, h, oldw, oldh)
            // Not while it is being laid out
            post { onSize?.invoke() }
        }
        internal fun drawn(page: LiveWebPage) {
            for (i in 0 until childCount) (getChildAt(i) as? PageSpot)?.let { if (it.page === page) it.postInvalidateOnAnimation() }
        }
    }

    /** This device's own screen: the wide picture's shape in the middle of it; touches go through. */
    private class ScreenBoard(context: Context) : FrameLayout(context) {
        val pages = PageBoard(context)
        init {
            importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS
            isFocusable = false
            descendantFocusability = FOCUS_BLOCK_DESCENDANTS
            addView(pages, LayoutParams(0, 0, android.view.Gravity.CENTER))
        }
        override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
            val w = min(MeasureSpec.getSize(widthMeasureSpec), MeasureSpec.getSize(heightMeasureSpec) * 16 / 9)
            pages.layoutParams.width = w
            pages.layoutParams.height = w * 9 / 16
            super.onMeasure(widthMeasureSpec, heightMeasureSpec)
        }
    }

    /** One page on one picture. */
    @SuppressLint("ViewConstructor")
    private class PageSpot(context: Context, val page: LiveWebPage) : View(context) {
        private var scale = 1f
        fun at(x: Float, y: Float, scale: Float) {
            translationX = x
            translationY = y
            if (scale != this.scale) invalidate()
            this.scale = scale
        }
        fun fit() {
            val w = (page.width * scale).roundToInt()
            val h = (page.height * scale).roundToInt()
            val p = layoutParams
            if (p.width == w && p.height == h) return
            p.width = w
            p.height = h
            layoutParams = p
        }
        override fun onDraw(canvas: Canvas) {
            if (!canvas.isHardwareAccelerated) return
            canvas.clipRect(0, 0, width, height)
            canvas.scale(scale, scale)
            page.copy(canvas)
        }
    }

    // ---- the web views' own screen

    private class Home private constructor(private val display: VirtualDisplay, private val presentation: Presentation, private val sink: ImageReader, val root: FrameLayout) {
        fun close() {
            runCatching { presentation.dismiss() }
            display.release()
            sink.close()
        }

        companion object {
            private const val SIDE = 64

            /** Of 160 dots an inch: there one of a page's pixels is one of the screen's. A corner is enough, nobody looks at it. */
            fun make(app: Context): Home? = runCatching {
                val sink = ImageReader.newInstance(SIDE, SIDE, ImageFormat.PRIVATE, 2)
                sink.setOnImageAvailableListener({ r -> runCatching { r.acquireLatestImage()?.close() } }, main)
                val display = app.getSystemService(DisplayManager::class.java).createVirtualDisplay("ControlTogether web pages", SIDE, SIDE, 160, sink.surface, 0)
                    ?: error("no virtual display")
                val p = Presentation(app, display.display)
                p.window?.let { w ->
                    w.setType(WindowManager.LayoutParams.TYPE_PRIVATE_PRESENTATION)
                    val flags = WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED or WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
                        WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                    w.setFlags(flags, flags)
                    w.setBackgroundDrawable(ColorDrawable(Color.BLACK))
                }
                val root = FrameLayout(p.context)
                p.setContentView(root)
                p.show()
                Home(display, p, sink, root)
            }.onFailure { Log.w("ControlTogether", "live: the web pages' screen could not be made: $it") }.getOrNull()
        }
    }

    // ---- pictures of the pages, and of the stream, for the settings

    /** When each was taken last. */
    private val shots = HashMap<String, Long>()
    private val shown = LongArray(LiveNative.SHAPES)
    private var still: Still? = null

    private val shotTick = object : Runnable {
        override fun run() {
            if (!looking) return
            main.postDelayed(this, 100)
            val now = SystemClock.elapsedRealtime()
            for (shape in boards.keys) if (now - shown[shape] > 500) {
                shown[shape] = now
                LiveStream.preview(shape, if (shape == LiveNative.UPRIGHT) 360 else 640) { streamShot(shape, it) }
                return
            }
            // One a turn, the one that waits longest
            val page = running.values.filter { it.state == "ready" && now - (shots[it.id] ?: 0) > 1000 }.minByOrNull { shots[it.id] ?: 0 } ?: return
            shots[page.id] = now
            val scale = min(Still.WIDTH / page.width.toFloat(), Still.HEIGHT / page.height.toFloat())
            val w = max(1, (page.width * scale).roundToInt())
            val h = max(1, (page.height * scale).roundToInt())
            val done = { b: Bitmap ->
                val out = ByteArrayOutputStream()
                b.compress(Bitmap.CompressFormat.PNG, 100, out)
                val code = JSONObject.quote(Base64.encodeToString(out.toByteArray(), Base64.NO_WRAP))
                main.post { if (looking) LiveStream.settingsPage?.call("sourceShot", JSONObject.quote(page.id), code, "\"image/png\"", queue = false) }
                Unit
            }
            if (Build.VERSION.SDK_INT >= 29) {
                (still ?: Still().also { still = it }).take(w, h, { it.scale(scale, scale); page.copy(it) }, done)
            } else {
                // Before Android 10 drawn once more by the processor, without what only the graphics chip has (3D, videos)
                val b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
                runCatching { Canvas(b).let { it.scale(scale, scale); page.copy(it) } }
                sound.post { done(b) }
            }
        }
    }

    /** A small picture of what is drawn into it by the graphics chip, clear where nothing is. */
    private class Still {
        private var reader: ImageReader? = null
        private var renderer: HardwareRenderer? = null
        private var node: RenderNode? = null

        @RequiresApi(29)
        fun take(w: Int, h: Int, draw: (Canvas) -> Unit, done: (Bitmap) -> Unit) {
            val n = node ?: RenderNode("still").also { it.setPosition(0, 0, WIDTH, HEIGHT); node = it }
            val from = reader ?: ImageReader.newInstance(WIDTH, HEIGHT, PixelFormat.RGBA_8888, 2,
                HardwareBuffer.USAGE_GPU_SAMPLED_IMAGE or HardwareBuffer.USAGE_GPU_COLOR_OUTPUT).also { reader = it }
            from.setOnImageAvailableListener({ r ->
                runCatching {
                    r.acquireLatestImage()?.use { image ->
                        val buffer = image.hardwareBuffer ?: return@use
                        val all = Bitmap.wrapHardwareBuffer(buffer, ColorSpace.get(ColorSpace.Named.SRGB))
                        val copy = all?.copy(Bitmap.Config.ARGB_8888, false)
                        buffer.close()
                        all?.recycle()
                        if (copy != null) done(Bitmap.createBitmap(copy, 0, 0, w, h))
                    }
                }.onFailure { Log.w("ControlTogether", "live: no picture of a web page: $it") }
            }, sound)
            val out = renderer ?: HardwareRenderer().also {
                it.isOpaque = false
                it.setSurface(from.surface)
                it.setContentRoot(n)
                it.start()
                renderer = it
            }
            val c = n.beginRecording(WIDTH, HEIGHT)
            c.clipRect(0, 0, w, h)
            draw(c)
            n.endRecording()
            out.createRenderRequest().syncAndDraw()
        }

        fun close() {
            if (Build.VERSION.SDK_INT < 29) return
            renderer?.destroy()
            node?.discardDisplayList()
            reader?.close()
        }

        companion object {
            const val WIDTH = 320
            const val HEIGHT = 640
        }
    }

    /** The stream's own picture for the settings; null: it is not drawn any more. */
    private fun streamShot(shape: Int, image: Bitmap?) {
        val settings = LiveStream.settingsPage ?: return
        if (!looking) return
        val name = if (shape == LiveNative.UPRIGHT) "\"upright\"" else "\"wide\""
        if (image == null || shape !in boards) {
            if (shape !in boards) settings.call("streamShot", name, "\"\"", queue = false)
            return
        }
        sound.post {
            val out = ByteArrayOutputStream()
            image.compress(Bitmap.CompressFormat.JPEG, 60, out)
            settings.call("streamShot", name, JSONObject.quote(Base64.encodeToString(out.toByteArray(), Base64.NO_WRAP)), queue = false)
        }
    }

    // ---- how they go, for the settings

    private var told = ""

    private fun tell() {
        if (!looking) return
        val o = JSONObject()
        for ((id, p) in running) o.put(id, JSONObject().put("state", p.state).put("note", p.note).put("deaf", p.deaf).put("title", p.title))
        val json = o.toString()
        if (json == told) return
        told = json
        LiveStream.settingsPage?.call("sources", json)
    }

    // ---- what they play

    /** The core takes the sound apart there, one piece after the other. */
    private val sound = Handler(HandlerThread("ct-live-pages").apply { start() }.looper)

    private fun heard(id: String, message: String) {
        val s = list.firstOrNull { it.id == id } ?: return
        val streamed = boards.keys.any { LiveSources.isOn(s, on(it)) }
        val to = LiveSources.heard(s, sceneUp, playing, trying = !streamed && (trying[id] ?: 0) > SystemClock.elapsedRealtime())
        if (to.gain <= 0 || (to.shapes == 0 && !to.here)) return
        sound.post {
            val got = LiveNative.page(id, message, to.gain, to.shapes, to.here)
            if (to.here && got == LiveNative.PAGE_SOUND) speaker()
        }
    }

    @Volatile private var speaking = false

    /** The pages' sound on this device: a player of its own that is there only while one of them plays. */
    private fun speaker() {
        if (speaking) return
        speaking = true
        thread(name = "ct-live-pages-speaker") {
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_AUDIO)
            var track: AudioTrack? = null
            try {
                val format = AudioFormat.Builder().setSampleRate(48000).setEncoding(AudioFormat.ENCODING_PCM_16BIT).setChannelMask(AudioFormat.CHANNEL_OUT_STEREO).build()
                val room = max(AudioTrack.getMinBufferSize(48000, AudioFormat.CHANNEL_OUT_STEREO, AudioFormat.ENCODING_PCM_16BIT), 480 * 4 * 4)
                val t = AudioTrack.Builder().setAudioFormat(format).setBufferSizeInBytes(room).setTransferMode(AudioTrack.MODE_STREAM)
                    .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
                    .build()
                track = t
                t.play()
                val pcm = ShortArray(480 * 2)
                // Nothing for a while: it is made again with the next sound
                while (LiveNative.pagesHere(pcm, 480)) {
                    SoundDevices.route(t)
                    if (t.write(pcm, 0, pcm.size) < 0) break
                }
            } catch (e: Exception) {
                Log.w("ControlTogether", "live: the web pages' sound could not play here: $e")
            } finally {
                track?.let {
                    runCatching { it.stop() }
                    it.release()
                }
                speaking = false
            }
        }
    }
}
