// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** A viewer's side of a streamer's viewer queue (QueueWait.kt), as the page's web/js/queuewait.js. */
class QueueWaitTest {
    @Test
    fun queueInALink() {
        assertEquals("0123456789abcdef", QueueWait.inLink("https://play.controltogether.com/#q=0123456789abcdef"))
        assertEquals("0123456789abcdef", QueueWait.inLink("#q=0123456789abcdef"))
        assertEquals("0123456789abcdef", QueueWait.inLink(" https://play.controltogether.com/#x=1&q=0123456789abcdef&y=2 "))
        assertEquals("", QueueWait.inLink("https://play.controltogether.com/#q=0123456789ABCDEF")) // only small hex digits
        assertEquals("", QueueWait.inLink("https://play.controltogether.com/#q=0123456789abcde"))
        assertEquals("", QueueWait.inLink("https://play.controltogether.com/r/nova"))
        assertEquals("", QueueWait.inLink("https://play.controltogether.com/?q=0123456789abcdef"))
    }

    @Test
    fun soundsAsThePage() {
        assertEquals(GuestNative.SOUND_TURN_SOON, QueueWait.soundFor("wait", "next"))
        assertEquals(GuestNative.SOUND_TURN_NOW, QueueWait.soundFor("next", "called"))
        assertEquals(GuestNative.SOUND_TURN_NOW, QueueWait.soundFor("wait", "called"))
        assertEquals(0, QueueWait.soundFor("next", "next"))
        assertEquals(0, QueueWait.soundFor("playing", "next")) // a round kept: no "soon" while playing
        assertEquals(0, QueueWait.soundFor("called", "playing"))
    }

    @Test
    fun whatTheCardSays() {
        val q = QueueView(state = "wait", rights = "-ch")
        assertFalse(q.microphone)
        assertTrue(q.camera)
        assertTrue(q.chatOn)
        assertFalse(q.over)
        assertTrue(QueueView(state = "done").over)
        assertTrue(QueueView(state = "gone").over)
    }
}
