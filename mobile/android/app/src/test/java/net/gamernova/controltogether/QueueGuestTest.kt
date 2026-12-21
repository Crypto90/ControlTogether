// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/**
 * A guest runs the viewer queue (docs/viewer-queue.md, "A guest runs the queue"): what the queue's screen, the room
 * panel's row and the host's player menu say (QueueTexts.kt), word for word as the desktop's PlayTogetherBar.qml and
 * ViewerQueueWindow.qml.
 */
class QueueGuestTest {
    private fun entry(id: String) = QueueEntry(id, id, "", "app", true, "wait", 1, 0, false, false, false, true, false, false, false)
    private fun player(slot: Int, name: String, host: Boolean = false, web: Boolean = false, fromQueue: Boolean = false, runsQueue: Boolean = false) =
        Player(slot = slot, name = name, host = host, inControl = false, canControl = true, controller = 0, web = web, supporter = false,
            mayWake = false, battery = 255, media = 0, avatar = "", fromQueue = fromQueue, runsQueue = runsQueue)

    @Test
    fun theRoomRow() {
        val two = listOf(entry("a"), entry("b"))
        // The host itself
        assertEquals("On · 1 playing, 2 in line", QueueTexts.row(HostQueue(on = true, playing = listOf(entry("p")), line = two)))
        assertEquals("Your viewers line up and play with you, in turns.", QueueTexts.row(HostQueue(allowed = true)))
        assertEquals("Your viewers line up and play with you, in turns. It needs a relay.", QueueTexts.row(HostQueue()))
        // The host while Mika runs it
        assertEquals("Mika runs it · 1 playing, 2 in line",
            QueueTexts.row(HostQueue(on = true, playing = listOf(entry("p")), line = two, managerSlot = 3, managerName = "Mika")))
        assertEquals("Mika runs it for their stream", QueueTexts.row(HostQueue(managerSlot = 3, managerName = "Mika")))
        // Mika, who runs Nova's: the line's count, not the 100 that came
        assertEquals("On · 0 playing, 250 in line", QueueTexts.row(HostQueue(on = true, line = two, lineCount = 250, remote = true, hostName = "Nova")))
        assertEquals("Nova lets you run their queue for your stream", QueueTexts.row(HostQueue(remote = true, hostName = "Nova")))
        assertEquals("The host lets you run their queue for your stream", QueueTexts.row(HostQueue(remote = true)))
    }

    @Test
    fun theScreen() {
        val own = HostQueue(allowed = true)
        val remote = HostQueue(allowed = true, remote = true, hostName = "Nova")
        assertEquals("Your viewers line up and play with you, in turns.", QueueTexts.subtitle(own))
        assertEquals("Your viewers line up and play in Nova's room, in turns.", QueueTexts.subtitle(remote))
        assertEquals("Through your relay: nobody in the queue learns your address.", QueueTexts.relay(own))
        assertEquals("Through Nova's relay: nobody in the queue learns an address.", QueueTexts.relay(remote))
        assertEquals("The queue needs a relay in Nova's room", QueueTexts.relay(remote.copy(allowed = false, why = "The queue needs a relay in Nova's room")))
        assertEquals("The queue server said no.", QueueTexts.relay(remote.copy(error = "The queue server said no.")))
        // The host's banner while a guest runs it, with Take it back; none for the guest itself or without one
        assertEquals("Mika runs the queue from their app: the card is on their stream, \"!join\" works in their chat. You can still change everything here.",
            QueueTexts.banner(own.copy(managerSlot = 3, managerName = "Mika")))
        assertNull(QueueTexts.banner(own))
        assertNull(QueueTexts.banner(remote))
        // The round's clock: its time left with one, else how long it has run; counted on since the state
        assertEquals("Round 2, 4:59 left", QueueTexts.round(HostQueue(round = 2, roundLeft = 300_000, timed = true), 1_500))
        assertEquals("Round 2, 0:00 left", QueueTexts.round(HostQueue(round = 2, roundLeft = 1_000, timed = true), 5_000))
        assertEquals("Round 3, for 2 min", QueueTexts.round(HostQueue(round = 3, roundStartedAgo = 100_000, timed = false), 30_000))
        assertEquals("", QueueTexts.round(HostQueue(), 0))
        assertEquals(250, HostQueue(line = listOf(entry("a")), lineCount = 250).waiting)
        assertEquals(1, HostQueue(line = listOf(entry("a"))).waiting)
    }

    @Test
    fun theHostsPlayerMenu() {
        assertEquals("Let Mika run the viewer queue", QueueTexts.menuEntry(player(3, "Mika")))
        assertEquals("Take the viewer queue back", QueueTexts.menuEntry(player(3, "Mika", runsQueue = true)))
        assertEquals("Let Player 5 run the viewer queue", QueueTexts.menuEntry(player(4, "")))
        // A web browser cannot go live; a viewer from the queue, nor the host, runs it
        assertNull(QueueTexts.menuEntry(player(3, "Web", web = true)))
        assertNull(QueueTexts.menuEntry(player(3, "Bea", fromQueue = true)))
        assertNull(QueueTexts.menuEntry(player(0, "Nova", host = true)))
    }
}
