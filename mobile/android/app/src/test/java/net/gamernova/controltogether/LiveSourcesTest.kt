// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import net.gamernova.controltogether.LiveSources.Picture
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** Browser sources: the list as the settings write it (web/js/live/sources.js), and which run, are seen and heard where. */
class LiveSourcesTest {
    private val a = LiveSource("a", "https://a.example/x?token=1", on = true, shownOn = "both", screen = true, width = 800, height = 400,
        wide = LiveSpot(960.0, 540.0, 480.0), upright = LiveSpot(140.0, 1000.0, 800.0), sound = true, volume = 150, scenes = false)
    private val b = LiveSource("b", "http://192.168.1.5:5000/chat", on = true, shownOn = "screen", screen = false, width = 1920, height = 1080,
        wide = LiveSpot(0.0, 0.0, 1920.0), upright = LiveSpot(0.0, 276.0, 1080.0), sound = true, volume = 100, scenes = true)

    @Test
    fun theListIsReadAsTheSettingsWriteIt() {
        val list = LiveSources.read(listOf(
            mapOf("id" to "a", "on" to true, "where" to "both", "page" to listOf(800, 400), "wide" to listOf(960, 540, 480, 240), "upright" to listOf(140, 1000, 800, 400),
                "sound" to true, "volume" to 150, "address" to "https://a.example/x?token=1", "name" to "Alerts", "screen" to true),
            mapOf("id" to "b", "on" to true, "where" to "screen", "page" to listOf(1920, 1080), "wide" to listOf(0, 0, 1920, 1080), "upright" to listOf(0, 276, 1080, 608),
                "sound" to true, "volume" to 100, "address" to "http://192.168.1.5:5000/chat", "scenes" to true),
            // TikNova's are not run here
            mapOf("id" to "n", "overlay" to "alerts", "options" to mapOf("big" to 5), "on" to true, "where" to "both"),
        ))
        assertEquals(listOf(a, b), list)
        // The address can hold a secret
        assertFalse("token" in list.toString())
    }

    @Test
    fun whatIsWrongInItIsLeftOutOrPutRight() {
        for (odd in listOf(null, 1, "x", emptyMap<String, Any>(), mapOf("id" to "a"), mapOf("id" to "a", "address" to "file:///x"), mapOf("id" to "a", "address" to "about:blank"),
            mapOf("id" to "a", "address" to "https://"), mapOf("id" to "a", "address" to "https:///x"), mapOf("id" to "", "address" to "https://a.example/")))
            assertEquals("$odd", emptyList<LiveSource>(), LiveSources.read(listOf(odd)))
        val odd = LiveSources.read(listOf(
            mapOf("id" to "a", "address" to "https://a.example/", "page" to listOf(0, -5), "wide" to listOf(1e300, 0, -4, 2), "volume" to 9000, "where" to "moon", "on" to 1),
            mapOf("id" to "a", "address" to "https://b.example/"),
        ))
        assertEquals(1, odd.size)
        odd[0].let {
            assertEquals(200, it.volume)
            assertEquals("wide", it.shownOn)
            assertEquals(50, it.width)
            assertEquals(50, it.height)
            assertEquals(1920.0, it.wide.w, 0.0)
            assertTrue(it.on)
        }
        assertEquals(40, LiveSources.read((0 until 50).map { mapOf("id" to "$it", "address" to "https://a.example/") }).size)
    }

    @Test
    fun aPageGoesOnlyToWebPages() {
        for (ok in listOf("https://a.example/", "HTTP://a.example", "about:blank", "data:text/html,x", "blob:https://a.example/1")) assertTrue(ok, LiveSources.mayOpen(ok))
        for (no in listOf("", "file:///x", "javascript:alert(1)", "itms-apps://x", "intent://x", "content://x", "https")) assertFalse(no, LiveSources.mayOpen(no))
    }

    @Test
    fun aPageRunsWhileAPictureItIsOnIsDrawn() {
        val wide = a.copy(shownOn = "wide", screen = false)
        assertTrue(LiveSources.runs(wide, setOf(Picture.Wide)))
        assertFalse(LiveSources.runs(wide, setOf(Picture.Upright, Picture.Screen)))
        assertFalse(LiveSources.runs(wide, emptySet()))
        assertTrue(LiveSources.runs(a, setOf(Picture.Screen)) && LiveSources.runs(a, setOf(Picture.Upright)) && LiveSources.runs(b, setOf(Picture.Screen)))
        assertFalse(LiveSources.runs(b, setOf(Picture.Wide, Picture.Upright)))
        assertFalse(LiveSources.runs(a.copy(on = false), Picture.entries.toSet()))
    }

    @Test
    fun aStreamSceneCoversThoseThatDoNotStay() {
        assertTrue(LiveSources.seen(a, Picture.Wide, false))
        assertFalse(LiveSources.seen(a, Picture.Wide, true))
        // On this device's screen the game goes on
        assertTrue(LiveSources.seen(a, Picture.Screen, true))
        assertTrue(LiveSources.seen(a.copy(scenes = true), Picture.Upright, true))
        assertFalse(LiveSources.seen(b, Picture.Wide, false))
    }

    @Test
    fun itIsHeardWhereItIsSeen() {
        fun heard(s: LiveSource, scene: Boolean = false, onScreen: Boolean = true, trying: Boolean = false) = LiveSources.heard(s, scene, onScreen, trying)
        val wide = a.copy(shownOn = "wide", screen = false)
        assertEquals(LiveSources.Heard(1.5f, 3, true), heard(a))
        assertEquals(LiveSources.Heard(1.5f, 3, false), heard(a, onScreen = false))
        assertEquals(LiveSources.Heard(1.5f, 1, false), heard(wide))
        assertEquals(LiveSources.Heard(1.5f, 2, false), heard(a.copy(shownOn = "upright", screen = false)))
        assertEquals(LiveSources.Heard(1f, 0, true), heard(b))
        assertEquals(LiveSources.Heard(1.5f, 0, true), heard(a, scene = true))
        assertEquals(LiveSources.Heard(1.5f, 3, true), heard(a.copy(scenes = true), scene = true))
        val silent = LiveSources.Heard(0f, 0, false)
        assertEquals(silent, heard(a.copy(sound = false)))
        assertEquals(silent, heard(a.copy(volume = 0)))
        assertEquals(silent, heard(a.copy(on = false)))
        assertEquals(LiveSources.Heard(1.5f, 0, true), heard(wide, scene = true, trying = true))
    }

    @Test
    fun oneThatDoesNotLoadIsTriedAgain() {
        assertEquals(listOf(3.0, 6.0, 12.0, 24.0, 30.0, 30.0), (0 until 6).map { LiveSources.again(it) })
        assertEquals("its server does not answer", LiveSources.why(-6, "net::ERR_CONNECTION_REFUSED"))
        assertEquals("this device is offline", LiveSources.why(-2, "net::ERR_INTERNET_DISCONNECTED"))
        assertEquals("ERR_TOO_MANY_REDIRECTS", LiveSources.why(-9, "net::ERR_TOO_MANY_REDIRECTS"))
    }
}
