// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** The places a live stream goes to: the list as every app keeps it, what each needs, and the words about them (the desktop's). */
class LivePlacesTest {
    private fun place(id: String, service: String = id, on: Boolean = true, upright: Boolean = false, server: String = "", name: String = id) =
        LivePlace(id, service, name, on, upright, server)

    @Test
    fun theOnePlaceOfEarlierVersionsBecomesTheList() {
        assertEquals(listOf(LivePlace("twitch", "twitch", "Twitch", true, false, "")), LivePlaces.first("twitch", ""))
        // Another service by its address: Twitch stays there, off; the ids are where the keys of 1.4.2 are
        assertEquals(
            listOf(LivePlace("twitch", "twitch", "Twitch", false, false, ""), LivePlace("custom", "other", "live.example.org", true, false, "rtmp://live.example.org:1935/app")),
            LivePlaces.first("custom", " rtmp://live.example.org:1935/app "),
        )
        // An address typed once, but Twitch chosen: there, and off
        assertEquals(listOf(true, false), LivePlaces.first("twitch", "rtmps://a.b/c").map { it.on })
        assertEquals("My service", LivePlaces.first("custom", "").last().name)
        assertEquals("stream-key-custom", LivePlaces.first("custom", "").last().keyName)
    }

    @Test
    fun theListIsReadAsTheDesktopWritesIt() {
        val kept = listOf(
            mapOf("id" to "twitch", "service" to "twitch", "name" to "Twitch", "shape" to "wide", "server" to "", "on" to true),
            mapOf("id" to "a1b2c3", "service" to "tiktok", "name" to "TikTok", "shape" to "upright", "server" to "rtmp://t.example/x", "on" to false),
        )
        val list = LivePlaces.read(kept)
        assertEquals(kept, LivePlaces.write(list))
        assertEquals(LiveNative.UPRIGHT, list[1].shape)
        // Nothing that could not be there: no id, one with other letters, one twice, another service, another shape
        val odd = LivePlaces.read(listOf(mapOf("service" to "twitch"), mapOf("id" to "../x"), mapOf("id" to "k", "service" to "kick", "shape" to "square"), mapOf("id" to "k")))
        assertEquals(listOf(LivePlace("k", "other", "", false, false, "")), odd)
    }

    @Test
    fun whatAPlaceStillNeeds() {
        assertEquals("Needs its stream key", LivePlaces.missing(place("twitch"), false))
        assertEquals("", LivePlaces.missing(place("twitch"), true))
        assertEquals("", LivePlaces.missing(place("youtube"), true)) // YouTube's own address
        assertEquals("Needs its stream URL", LivePlaces.missing(place("tiktok"), true))
        assertEquals("Its stream URL must start with rtmp:// or rtmps://", LivePlaces.missing(place("tiktok", server = "https://tiktok.com"), true))
        // Another service may have the key in its address, or none
        assertEquals("", LivePlaces.missing(place("k", "other", server = "RTMP://my.server/app"), false))
        assertEquals("TikTok: Needs its stream URL. Settings → Live streaming.", LivePlaces.cannot(place("tiktok", name = "TikTok"), "Needs its stream URL"))
        assertEquals("Twitch: its stream key could not be read, paste it again. Settings → Live streaming.", LivePlaces.cannot(place("twitch", name = "Twitch"), ""))
    }

    @Test
    fun whereItConnects() {
        assertEquals("rtmps://ingest.global-contribute.live-video.net/app/KEY", LivePlaces.address(place("twitch", server = "rtmp://elsewhere"), "KEY"))
        assertEquals("rtmps://a.rtmps.youtube.com/live2/KEY", LivePlaces.address(place("youtube"), "KEY"))
        assertEquals("rtmp://b.youtube.example/live2/KEY", LivePlaces.address(place("youtube", server = "rtmp://b.youtube.example/live2/"), "KEY"))
        assertEquals("rtmp://my.server/app/KEY", LivePlaces.address(place("k", "other", server = " rtmp://my.server/app/KEY/ "), ""))
        assertEquals("Twitch", LivePlaces.where(listOf(place("a", name = "Twitch"), place("b", name = "YouTube", on = false))))
        assertEquals("Twitch, YouTube and TikTok", LivePlaces.where(listOf(place("a", name = "Twitch"), place("b", name = "YouTube"), place("c", name = "TikTok"))))
        assertEquals("", LivePlaces.where(emptyList()))
    }

    @Test
    fun whileLiveOnlyWhatChangedConnects() {
        val twitch = place("twitch")
        val tiktok = place("tiktok", upright = true, server = "rtmp://t/x")
        val before = listOf(twitch, tiktok, place("youtube", on = false))
        fun now(vararg p: LivePlace) = LivePlaces.changes(before, p.toList())
        assertEquals(emptyList<String>() to emptyList<LivePlace>(), now(twitch.copy(name = "Mine"), tiktok))
        assertEquals(listOf("tiktok") to emptyList<LivePlace>(), now(twitch, tiktok.copy(on = false)))
        assertEquals(listOf("twitch") to emptyList<LivePlace>(), now(tiktok))
        assertEquals(emptyList<String>() to listOf(place("youtube")), now(twitch, tiktok, place("youtube")))
        assertEquals(emptyList<String>() to listOf(tiktok.copy(server = "rtmp://t/y")), now(twitch, tiktok.copy(server = "rtmp://t/y")))
        assertEquals(emptyList<String>() to listOf(twitch.copy(upright = true)), now(twitch.copy(upright = true), tiktok))
    }

    @Test
    fun whatWasCopiedIsLookedAt() {
        assertEquals("Nothing is copied yet.", LivePlaces.keyNote("  \n"))
        assertEquals("That is a stream URL. The key is the other one.", LivePlaces.keyNote("rtmps://live.example/app"))
        assertEquals("What you copied does not look like a stream key.", LivePlaces.keyNote("two words"))
        assertEquals("What you copied does not look like a stream key.", LivePlaces.keyNote("k".repeat(301)))
        assertEquals("", LivePlaces.keyNote(" live_1234_abc?x=1&y=2 \n"))
        assertEquals("Nothing is copied yet.", LivePlaces.urlNote(""))
        for (bad in listOf("live_1234", "https://live.example/app", "rtmp://a b", "rtmp://")) assertEquals("What you copied does not start with rtmp:// or rtmps://.", LivePlaces.urlNote(bad))
        assertEquals("", LivePlaces.urlNote("rtmps://live.example/app\n"))
        assertEquals("What you copied does not look like a stream key.", LivePlaces.keyNote("https://live.example/key"))
        // Either of TikTok's two, or both at once
        assertEquals("rtmps://t/x" to "", LivePlaces.copied(" rtmps://t/x \n"))
        assertEquals("" to "stream-1?a=b", LivePlaces.copied("stream-1?a=b"))
        assertEquals("rtmps://t/x" to "key", LivePlaces.copied("rtmps://t/x\nkey"))
        assertEquals("rtmps://t/x" to "", LivePlaces.copied("Server URL rtmps://t/x"))
        assertEquals("" to "", LivePlaces.copied("https://t/x"))
        assertEquals("", LivePlaces.eitherNote("key rtmps://t/x"))
        assertEquals("Nothing is copied yet.", LivePlaces.eitherNote(" "))
        assertEquals("What you copied is neither the server URL nor the stream key.", LivePlaces.eitherNote("some words from a page"))
    }

    @Test
    fun thePanelsWords() {
        assertEquals("Go live", LivePlaces.title("off", false, 2, 0, "Twitch and TikTok"))
        assertEquals("Going live…", LivePlaces.title("connecting", true, 2, 0, ""))
        assertEquals("Connecting again…", LivePlaces.title("reconnecting", true, 1, 0, "Twitch"))
        assertEquals("Live on Twitch", LivePlaces.title("live", true, 1, 1, "Twitch"))
        assertEquals("Live in 2 places", LivePlaces.title("live", true, 2, 2, ""))
        assertEquals("Live in 1 of 2 places", LivePlaces.title("live", true, 2, 1, ""))
        assertEquals("0:07", LivePlaces.time(7))
        assertEquals("59:59", LivePlaces.time(3599))
        assertEquals("1 h 5 min", LivePlaces.time(3900))

        val p = place("tiktok", upright = true)
        fun line(now: LivePlaceNow?, needs: String = "", onAir: Int = 0, of: LivePlace = p) = LivePlaces.line(of, now, needs, onAir)
        assertEquals("Live · 4100 kbit/s", line(LivePlaceNow("live", kbps = 4100), onAir = 1))
        assertEquals("Live · 4100 kbit/s · 3 left out", line(LivePlaceNow("live", kbps = 4100, dropped = 3), onAir = 1))
        assertEquals("Connecting…", line(LivePlaceNow("connecting")))
        assertEquals("Connecting again…", line(LivePlaceNow("reconnecting")))
        assertEquals("The server refused the stream key. The others stay live.", line(LivePlaceNow("failed", "The server refused the stream key."), onAir = 1))
        assertEquals("Needs its stream key. The others stay live.", line(LivePlaceNow("missing", "Needs its stream key"), onAir = 1))
        assertEquals("Did not work", line(LivePlaceNow("failed")))
        assertEquals("Needs its stream key", line(null, "Needs its stream key"))
        assertEquals("Upright · ready", line(null))
        assertEquals("Wide · ready", line(null, of = place("twitch")))
        assertEquals("Off", line(null, "Needs its stream key", of = p.copy(on = false)))
    }

    @Test
    fun aKeyIsPastedWhereItIsMissing() {
        val p = place("tiktok", upright = true, server = "rtmp://t/x")
        assertTrue(LivePlaces.needsKey(p, LivePlaceNow("failed"), true, true))
        // TikTok gives a URL too: the same Paste takes it
        assertTrue(LivePlaces.needsKey(p.copy(server = ""), null, false, true))
        assertTrue(LivePlaces.needsKey(p, LivePlaceNow("missing"), true, false))
        assertTrue(LivePlaces.needsKey(p, null, false, false))
        assertFalse(LivePlaces.needsKey(p, null, false, true))
        assertFalse(LivePlaces.needsKey(p.copy(on = false), null, false, false))
        assertFalse(LivePlaces.needsKey(p, LivePlaceNow("live"), true, true))
        assertFalse(LivePlaces.needsKey(place("k", "other"), LivePlaceNow("failed"), true, false))
    }

    @Test
    fun aKeyOfAnotherDayIsSaid() {
        val p = place("t", "tiktok", upright = true, server = "rtmp://t/x")
        val hour = 3_600_000L
        fun old(of: LivePlace = p, live: Boolean = false, saved: Boolean = true, at: Long = hour) = LivePlaces.oldKey(of, live, saved, at, 20 * hour)
        assertTrue(old())
        assertFalse(old(at = 9 * hour))
        assertFalse(old(at = 0))
        assertFalse(old(live = true))
        assertFalse(old(saved = false))
        assertFalse(old(p.copy(on = false)))
        assertFalse(old(place("t", "twitch")))
        assertEquals("Its key is from another day. TikTok may want a new one for every stream.", LivePlaces.line(p, null, "", 0, oldKey = true))
    }

    @Test
    fun thePictures() {
        fun q(shape: Int, id: String, kbps: Int = 0) = LivePlaces.quality(shape, id, kbps).let { listOf(it.width, it.height, it.fps, it.kbps) }
        assertEquals(listOf(1280, 720, 30, 3000), q(LiveNative.WIDE, "720p30"))
        assertEquals(listOf(1280, 720, 30, 3000), q(LiveNative.WIDE, "nonsense"))
        assertEquals(listOf(1080, 1920, 30, 4000), q(LiveNative.UPRIGHT, ""))
        assertEquals(listOf(720, 1280, 30, 2500), q(LiveNative.UPRIGHT, "720p30"))
        assertEquals(listOf(1080, 1920, 60, 20000), q(LiveNative.UPRIGHT, "1080p60", 90000))
    }
}
