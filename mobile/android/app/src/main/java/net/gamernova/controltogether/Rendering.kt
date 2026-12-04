// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.view.Display
import android.view.View
import androidx.compose.runtime.mutableStateOf
import org.json.JSONObject

/**
 * Settings › Picture › Rendering and Your screen, as the desktop's: the quality preset, the custom
 * renderer settings (libplacebo's options by their own names, as the desktop keeps them), vertical
 * sync, frame delivery, smoother motion, and what this screen is. Kept with the app's other settings
 * (so they go along with a setting set) and handed to the native side (cpp/picture.cpp), which draws
 * with the core's renderer (ctrender.h) and follows a change at once, also in a session. While the
 * settings ask for nothing (the Fast preset, Direct, the rest on Auto), the picture goes to the
 * screen as the system shows it.
 */
object Rendering {
    private var app: Context? = null
    private val loaded = Native.let { true } // the library, for the native calls

    /** The desktop's quality presets, in its order (ctrender.h's names). */
    val presetValues = listOf("fast", "default", "high_quality", "high_quality_spatial", "high_quality_advanced_spatial", "custom")
    val presetNames = listOf("Fast", "Default", "High quality", "HQ + spatial", "HQ + advanced spatial", "Custom")
    const val FAST = 0
    const val HIGH_QUALITY = 2
    const val CUSTOM = 5

    /** Blend with: the desktop's frame mixers (its None is Smoother motion's Off). */
    val mixerValues = listOf("oversample", "hermite", "linear", "cubic")
    val mixerNames = listOf("Oversample", "Hermite", "Linear", "Cubic")

    fun attach(context: Context) {
        if (app != null) return
        app = context.applicationContext
        migrate()
        seed()
    }

    /**
     * Once: the guest view's own Quality preset, Smoother motion and Blend with of earlier builds
     * (video_quality, smooth_motion, blend_with) into these, by their names, then gone.
     */
    private fun migrate() {
        val p = prefs() ?: return
        if (!p.contains("video_quality") && !p.contains("smooth_motion") && !p.contains("blend_with")) return
        val e = p.edit()
        // Its Default, High quality and HQ + spatial are the desktop's presets of those names
        if (p.contains("video_quality") && !p.contains("render_preset"))
            e.putInt("render_preset", when (runCatching { p.getInt("video_quality", 0) }.getOrDefault(0)) { 1 -> HIGH_QUALITY; 2 -> 3; else -> 1 })
        if (p.contains("smooth_motion") && !p.contains("render_smooth"))
            e.putInt("render_smooth", runCatching { p.getInt("smooth_motion", 0) }.getOrDefault(0).coerceIn(0, 1))
        if (p.contains("blend_with") && !p.contains("render_mixer"))
            e.putInt("render_mixer", runCatching { p.getInt("blend_with", 0) }.getOrDefault(0).coerceIn(0, 3))
        e.remove("video_quality").remove("smooth_motion").remove("blend_with").apply()
    }

    private fun prefs() = app?.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    private fun int(key: String, default: Int) = prefs()?.getInt(key, default) ?: default
    private fun putInt(key: String, v: Int) { prefs()?.edit()?.putInt(key, v)?.apply(); push() }
    private fun bool(key: String, default: Boolean) = prefs()?.getBoolean(key, default) ?: default
    private fun putBool(key: String, v: Boolean) { prefs()?.edit()?.putBoolean(key, v)?.apply(); push() }

    /** Whether this build of the app has the renderer (libplacebo). */
    val available: Boolean by lazy { loaded && runCatching { nativeAvailable() }.getOrDefault(false) }

    /** Quality preset: High quality, as the desktop's. */
    var preset: Int
        get() = int("render_preset", HIGH_QUALITY).coerceIn(0, CUSTOM)
        set(v) = putInt("render_preset", v.coerceIn(0, CUSTOM))

    /** Vertical sync: off, as the desktop's. */
    var vsync: Boolean
        get() = bool("render_vsync", false)
        set(v) = putBool("render_vsync", v)

    /** Frame delivery: Direct (false, the desktop's) or Frame queue. */
    var frameQueue: Boolean
        get() = bool("render_frame_queue", false)
        set(v) = putBool("render_frame_queue", v)

    /** Smoother motion: 0 Off, 1 Blend pictures, 2 Generate pictures. */
    var smooth: Int
        get() = int("render_smooth", 0).coerceIn(0, 2)
        set(v) = putInt("render_smooth", v.coerceIn(0, 2))

    /** Blend with: Oversample (where none was chosen, as the desktop's), Hermite, Linear, Cubic. */
    var mixer: Int
        get() = int("render_mixer", 0).coerceIn(0, 3)
        set(v) = putInt("render_mixer", v.coerceIn(0, 3))

    /** Your screen: libplacebo's colour primaries and transfer (0 Auto), nits (0 Auto), n:1 (0 Auto, -1 infinite). */
    var colourSpace: Int
        get() = int("render_target_prim", 0)
        set(v) = putInt("render_target_prim", v)
    var brightnessCurve: Int
        get() = int("render_target_trc", 0)
        set(v) = putInt("render_target_trc", v)
    var peak: Int
        get() = int("render_target_peak", 0)
        set(v) = putInt("render_target_peak", v)
    var contrast: Int
        get() = int("render_target_contrast", 0)
        set(v) = putInt("render_target_contrast", v)

    /** One of the custom renderer settings as written ("placebo.<key>"), or null while none was. */
    fun placebo(key: String): String? = prefs()?.getString("placebo.$key", null)

    /** Every custom renderer setting written, by its key. */
    fun placeboAll(): Map<String, String> =
        prefs()?.all?.filterKeys { it.startsWith("placebo.") }?.mapNotNull { (k, v) -> (v as? String)?.let { k.removePrefix("placebo.") to it } }?.toMap()
            ?: emptyMap()

    /** Writes one (null removes it: the desktop's "Custom" of a preset). */
    fun setPlacebo(key: String, value: String?) {
        prefs()?.edit()?.apply { if (value == null) remove("placebo.$key") else putString("placebo.$key", value) }?.apply()
        push()
    }

    /** The custom renderer settings' pages (the core's, ctrender.h), parsed once. */
    val pages: List<Page> by lazy { runCatching { parse(JSONObject(nativeOptions())) }.getOrDefault(emptyList()) }

    /** The desktop's first start writes these; so does this app's, once. */
    private fun seed() {
        val p = prefs() ?: return
        if (p.getBoolean("render_seeded", false) || !loaded) return
        val seed = runCatching { JSONObject(nativeOptions()).getJSONObject("seed") }.getOrNull() ?: return
        val edit = p.edit()
        seed.keys().forEach { k -> if (!p.contains("placebo.$k")) edit.putString("placebo.$k", seed.getString(k)) }
        edit.putBoolean("render_seeded", true).apply()
    }

    // ---- The screen the picture is on

    private var hz = 60f
    private var hdrScreen = false
    private var peakNits = 0f

    /** The game picture's view: its screen's refresh rate and HDR, then the settings to the native side. */
    fun prepare(view: View) {
        attach(view.context)
        view.display?.let { screen(it) }
        push()
    }

    private fun screen(display: Display) {
        hz = display.refreshRate.takeIf { it > 1f } ?: 60f
        @Suppress("DEPRECATION")
        val caps = runCatching { display.hdrCapabilities }.getOrNull()
        val types = caps?.supportedHdrTypes ?: intArrayOf()
        hdrScreen = (Build.VERSION.SDK_INT < 26 || display.isHdr) && types.any {
            it == Display.HdrCapabilities.HDR_TYPE_HDR10 || it == Display.HdrCapabilities.HDR_TYPE_HLG ||
                it == Display.HdrCapabilities.HDR_TYPE_HDR10_PLUS
        }
        peakNits = caps?.desiredMaxLuminance?.takeIf { it > 0f && it < 100000f } ?: 0f
    }

    /** The refresh rate of the screen the picture was last on. */
    val refreshRate: Float get() = hz

    /** The settings as the core reads them (ctrender.h), the Colour settings with them. */
    fun text(): String = buildString {
        fun line(k: String, v: Any) = append(k).append('=').append(v.toString()).append('\n')
        line("preset", presetValues[preset])
        line("vsync", if (vsync) "yes" else "no")
        line("frame_queue", if (frameQueue) "yes" else "no")
        line("smooth_motion", smooth)
        line("frame_mixer", mixerValues[mixer])
        line("target_prim", colourSpace)
        line("target_trc", brightnessCurve)
        line("target_peak", peak)
        line("target_contrast", contrast)
        if (GamePicture.colours && GamePicture.preset == 0) {
            line("colours", "yes")
            line("brightness", GamePicture.brightness)
            line("contrast", GamePicture.contrast)
            line("saturation", GamePicture.saturation)
            line("hue", GamePicture.hue)
            line("gamma", GamePicture.gamma)
            line("temperature", GamePicture.temperature)
        }
        placeboAll().toSortedMap().forEach { (k, v) -> line("placebo.$k", v) }
    }

    /** What the settings add to each picture's delay, in milliseconds, for a stream at `fps` (a guide). */
    fun delayMs(fps: Double = 60.0): Double = runCatching { nativeDelay(text(), fps, hz.toDouble()) }.getOrDefault(0.0)

    /** To the native side: the renderer takes them at once. */
    fun push() {
        if (!loaded || app == null) return
        runCatching { nativeSet(text(), hz, hdrScreen, peakNits) }
    }

    // ---- Where the picture goes on the renderer's way, and whether it draws

    /**
     * Whether the renderer draws the game picture now, as the native side says each time a decoder
     * starts (the settings ask for it, it works here, HDR is kept): the game view then covers its
     * whole box and the renderer places the picture in it (place). Compose state.
     */
    val drawing = mutableStateOf(false)

    /** Fit, Zoom or Stretch ("fit", "zoom", "stretch") and Zoom's amount (-1 to 4), as the game view's. */
    fun place(fit: String, zoom: Float) {
        if (!loaded) return
        val f = when (fit) { "zoom" -> 1; "stretch" -> 2; else -> 0 }
        runCatching { nativePlace(f, zoom.coerceIn(-1f, 4f)) }
    }

    /** The native side (picture.cpp, any thread): whether the renderer draws the picture from now on. */
    @JvmStatic
    fun showing(renderer: Boolean) {
        Handler(Looper.getMainLooper()).post { drawing.value = renderer }
    }

    /**
     * The tests' way in (mobile.yml): "fast" (nothing asked for: the picture as the system shows it),
     * "hq" (High quality, the desktop's default) or "linear" (Fast with Your screen's brightness
     * curve on Linear: the renderer, and a darker picture).
     */
    fun testSetup(which: String?) {
        if (which.isNullOrEmpty()) return
        preset = if (which == "hq") HIGH_QUALITY else FAST
        vsync = false
        frameQueue = false
        smooth = 0
        colourSpace = 0
        brightnessCurve = if (which == "linear") 3 else 0
        peak = 0
        contrast = 0
        GamePicture.colours = false
    }

    // ---- The pages

    class Row(
        val kind: String, val key: String, val title: String, val text: String, val default: String, val shownWhen: String,
        val choices: List<Pair<String, String>>, val from: Double, val to: Double, val step: Double, val decimals: Int,
    )
    class Group(val title: String, val text: String, val rows: List<Row>)
    class Section(val title: String, val groups: List<Group>)
    class Page(val id: String, val title: String, val sections: List<Section>)

    private fun parse(o: JSONObject): List<Page> {
        val pages = o.getJSONArray("pages")
        return (0 until pages.length()).map { pi ->
            val p = pages.getJSONObject(pi)
            val sections = p.getJSONArray("sections")
            Page(p.getString("id"), p.getString("title"), (0 until sections.length()).map { si ->
                val s = sections.getJSONObject(si)
                val groups = s.getJSONArray("groups")
                Section(s.getString("title"), (0 until groups.length()).map { gi ->
                    val g = groups.getJSONObject(gi)
                    val rows = g.getJSONArray("rows")
                    Group(g.getString("title"), g.getString("text"), (0 until rows.length()).map { ri ->
                        val r = rows.getJSONObject(ri)
                        val choices = r.optJSONArray("choices")
                        Row(
                            r.getString("kind"), r.getString("key"), r.getString("title"), r.getString("text"), r.getString("default"),
                            r.optString("when"),
                            if (choices == null) emptyList() else (0 until choices.length()).map { ci ->
                                choices.getJSONArray(ci).let { it.getString(0) to it.getString(1) }
                            },
                            r.optDouble("from", 0.0), r.optDouble("to", 0.0), r.optDouble("step", 1.0), r.optInt("decimals", 0),
                        )
                    })
                })
            })
        }
    }

    /** Each key's value shown while none was written (the desktop's getter's default). */
    val defaults: Map<String, String> by lazy {
        pages.flatMap { p -> p.sections.flatMap { s -> s.groups.flatMap { g -> g.rows } } }
            .filter { it.key.isNotEmpty() && it.kind != "open" && it.kind != "link" }.associate { it.key to it.default }
    }

    /** Whether a row is shown: "key=a|b;other!=c", each by the value shown. */
    fun shown(rule: String, value: (String) -> String): Boolean = rule.split(';').filter { it.isNotBlank() }.all { part ->
        val not = part.contains("!=")
        val (k, vs) = part.split(if (not) "!=" else "=", limit = 2).let { it[0] to it.getOrElse(1) { "" } }
        val now = value(k)
        val match = vs.split('|').any { it == now }
        if (not) !match else match
    }

    @JvmStatic private external fun nativeSet(text: String, refreshHz: Float, hdrScreen: Boolean, peakNits: Float)
    @JvmStatic private external fun nativeAvailable(): Boolean
    @JvmStatic private external fun nativePlace(fit: Int, zoom: Float)
    @JvmStatic private external fun nativeOptions(): String
    @JvmStatic private external fun nativeDelay(text: String, fps: Double, hz: Double): Double
}
