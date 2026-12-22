// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import kotlin.math.min
import kotlin.math.pow

/** A place on one of the pictures, in its own units (1920 x 1080, or 1080 x 1920); its height follows from the page's shape. */
data class LiveSpot(val x: Double, val y: Double, val w: Double)

data class LiveSource(
    val id: String,
    /** Can hold a secret: never in a log. */
    val address: String,
    val on: Boolean,
    /** "wide", "upright", "both" or "screen" (only this device's). */
    val shownOn: String,
    /** On this device's screen too, over the game. */
    val screen: Boolean,
    /** The page's own size. */
    val width: Int,
    val height: Int,
    val wide: LiveSpot,
    val upright: LiveSpot,
    val sound: Boolean,
    /** Percent, 0 to 200. */
    val volume: Int,
    /** It stays while a stream scene covers the game. */
    val scenes: Boolean,
) {
    /** The streamer's own screen has the places of the wide picture. */
    fun spot(picture: LiveSources.Picture): LiveSpot = if (picture == LiveSources.Picture.Upright) upright else wide

    /** Not its address. */
    override fun toString() = "LiveSource($id, on $on, $shownOn, screen $screen, $width x $height, $wide, $upright, sound $sound, $volume, scenes $scenes)"
}

/**
 * Browser sources (docs/live-streaming.md): the web pages in the live stream, as the settings keep them
 * ("sources/list", one JSON text, the desktop's: gui/src/websources.cpp). The page of the settings
 * (web/js/live/sources.js) checks and changes the list; here it is only read: which pages run, where
 * each shows and where it is heard. The pages themselves: LiveWebPages.kt. As on the iPhone
 * (LiveSources.swift).
 */
object LiveSources {
    /** Each is a web page that runs. */
    const val MOST = 40

    enum class Picture { Wide, Upright, Screen }

    /** What the settings keep; whatever is wrong in it is left out. TikNova's overlays answer only on their own computer. */
    fun read(all: List<Any?>): List<LiveSource> {
        val list = ArrayList<LiveSource>()
        for (v in all) {
            val o = v as? Map<*, *> ?: continue
            val id = o["id"] as? String ?: continue
            val address = o["address"] as? String ?: continue
            if (list.size >= MOST || id.isEmpty() || list.any { it.id == id } || o["overlay"] != null || !webPage(address)) continue
            val size = (o["page"] as? List<*>)?.map { (number(it) ?: 0.0).coerceIn(50.0, 3840.0).toInt() }?.takeIf { it.size == 2 } ?: listOf(1920, 1080)
            list.add(LiveSource(
                id, address, on = o["on"] as? Boolean ?: true,
                shownOn = (o["where"] as? String)?.takeIf { it in listOf("wide", "upright", "both", "screen") } ?: "wide",
                screen = o["screen"] as? Boolean ?: false, width = size[0], height = size[1],
                wide = spot(o["wide"], 1920.0), upright = spot(o["upright"], 1080.0), sound = o["sound"] as? Boolean ?: true,
                volume = (number(o["volume"]) ?: 100.0).coerceIn(0.0, 200.0).toInt(), scenes = o["scenes"] as? Boolean ?: false,
            ))
        }
        return list
    }

    private fun number(v: Any?): Double? = (v as? Number)?.toDouble()?.takeIf { it.isFinite() }

    private fun spot(v: Any?, width: Double): LiveSpot {
        val a = (v as? List<*>)?.map { number(it) ?: 0.0 }
        // The settings write none without its size: the whole width then
        if (a == null || a.size != 4 || a[2] <= 0 || a[3] <= 0) return LiveSpot(0.0, 0.0, width)
        return LiveSpot(a[0], a[1], a[2].coerceIn(40.0, width * 3))
    }

    private fun webPage(address: String): Boolean {
        val a = address.lowercase()
        if (!a.startsWith("http://") && !a.startsWith("https://")) return false
        return a.substringAfter("://").takeWhile { it !in "/?#" }.substringAfterLast('@').substringBefore(':').isNotBlank()
    }

    /** A page may go to these, and nowhere else: no other app, no file. */
    fun mayOpen(address: String): Boolean =
        address.lowercase().let { a -> listOf("http:", "https:", "about:", "data:", "blob:").any { a.startsWith(it) } }

    /** It has a place on this picture. */
    fun isOn(s: LiveSource, picture: Picture): Boolean = s.on && when (picture) {
        Picture.Wide -> s.shownOn == "wide" || s.shownOn == "both"
        Picture.Upright -> s.shownOn == "upright" || s.shownOn == "both"
        Picture.Screen -> s.shownOn == "screen" || s.screen
    }

    /** It has to run: a picture it is on is drawn. */
    fun runs(s: LiveSource, drawn: Set<Picture>): Boolean = drawn.any { isOn(s, it) }

    /** It is seen there now. A stream scene covers the game in the stream; on this device's screen the game goes on. */
    fun seen(s: LiveSource, picture: Picture, sceneUp: Boolean): Boolean = isOn(s, picture) && (picture == Picture.Screen || !sceneUp || s.scenes)

    /** How loud, the pictures' bits (1 wide, 2 upright, ctlive.h), and whether it plays on this device. */
    data class Heard(val gain: Float, val shapes: Int, val here: Boolean)

    /**
     * Where its sound goes. `trying`: loaded again from the settings while the stream does not run it, so it is only
     * heard here.
     */
    fun heard(s: LiveSource, sceneUp: Boolean, onScreen: Boolean, trying: Boolean): Heard {
        if (!s.on || !s.sound || s.volume <= 0) return Heard(0f, 0, false)
        val gain = s.volume / 100f
        if (trying) return Heard(gain, 0, true)
        val shapes = (if (seen(s, Picture.Wide, sceneUp)) 1 else 0) or (if (seen(s, Picture.Upright, sceneUp)) 2 else 0)
        return Heard(gain, shapes, onScreen && isOn(s, Picture.Screen))
    }

    /** One that does not load is tried again after 3, 6, 12, 24, then every 30 seconds. */
    fun again(tries: Int): Double = min(30.0, 3 * 2.0.pow(min(tries, 5)))

    /** Why a page did not load, in words: Chromium's own say "net::ERR_…" (WebViewClient's numbers). */
    fun why(error: Int, words: String): String = when {
        "DISCONNECTED" in words -> "this device is offline"
        error == -2 -> "its server was not found"
        error == -6 -> "its server does not answer"
        error == -8 -> "it took too long"
        error == -11 -> "its certificate is not valid"
        else -> words.removePrefix("net::").trimEnd('.')
    }
}
