// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import net.gamernova.controltogether.ui.inviteHost
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** An invite from outside the app: what is said of it before it is joined (OutsideInvite). */
class OutsideInviteTest {
    private val link = "controltogether://203.0.113.5:9295/#AAECAwQFBgcICQoLDA0ODw?n=Nova%20B&c=ps5"

    @Test
    fun whoseSessionItIsAndWhoSaysSo() {
        val said = OutsideInvite.of(link, inviteHost(link), emptyList())
        assertEquals("Join Nova B's session?", said.title)
        assertTrue(said.words(false, false, false).startsWith("The invite says that it is from Nova B, on a PS5. Anybody can write a name there."))
        // Been there before: the host's name from then, whatever the link says
        val known = OutsideInvite.of(link, inviteHost(link), listOf(Recent(link, "Mika", 0)))
        assertEquals("Join Mika's session?", known.title)
        assertTrue(known.words(false, false, false).startsWith("You were in this session before."))
        val nobody = OutsideInvite.of("controltogether://203.0.113.5:9295/#AAECAwQFBgcICQoLDA0ODw", "" to "", emptyList())
        assertEquals("Join this session?", nobody.title)
        assertTrue(nobody.words(false, false, false).contains("does not say whose session"))
        assertEquals("Join the room “nova”?", OutsideInvite("https://play.controltogether.com/r/nova", room = "nova").title)
        assertEquals("Get in line", OutsideInvite("#q=0123456789abcdef", queue = true).join)
    }

    @Test
    fun aLinkToTheLineOneIsInAlready() {
        val here = "0123456789abcdef"
        val queue = OutsideInvite("https://play.controltogether.com/#q=$here", queue = true)
        assertTrue(queue.leadsTo(here, ""))
        assertTrue(queue.leadsTo(here, "nova")) // in line by the room link, back by the queue's own
        assertFalse(queue.leadsTo("fedcba9876543210", ""))
        val room = OutsideInvite("https://play.controltogether.com/r/nova", room = "nova")
        assertTrue(room.leadsTo(here, "nova"))
        assertFalse(room.leadsTo(here, "luna"))
        assertFalse(room.leadsTo(here, "")) // where it leads is not known before it is looked up
        assertFalse(OutsideInvite(link).leadsTo(here, ""))
    }

    @Test
    fun theMicrophoneOnlyWithTheAnswerThatSaysSo() {
        val i = OutsideInvite(link)
        assertTrue(i.words(false, false, false).contains("Your microphone stays off until you switch it on."))
        assertTrue(i.words(true, false, false).contains("Your microphone and your webcam stay off until you switch them on."))
        assertEquals("", i.joinWith(microphone = false, webcam = false))
        assertEquals("Join with microphone", i.joinWith(microphone = true, webcam = false))
        assertEquals("Join with microphone and webcam", i.joinWith(microphone = true, webcam = true))
    }

    @Test
    fun whatEndsIsSaid() {
        val i = OutsideInvite(link)
        assertTrue(i.words(false, playing = true, session = false).endsWith("What you play here now ends."))
        assertTrue(i.words(false, playing = false, session = true).endsWith("You leave the session you are in now."))
        assertFalse(i.words(false, playing = false, session = false).contains(" now"))
        // Where a room link leads shows only once it is joined: what is on ends if it leads somewhere
        val room = OutsideInvite("https://play.controltogether.com/r/nova", room = "nova")
        assertTrue(room.words(false, playing = false, session = true).endsWith("If somebody hosts there, you leave the session you are in now."))
        assertTrue(room.words(false, playing = true, session = false).endsWith("If somebody hosts there, what you play here now ends."))
    }
}
