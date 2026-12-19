// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import net.gamernova.controltogether.ui.CardForm
import net.gamernova.controltogether.ui.cardForms
import net.gamernova.controltogether.ui.chosenSource
import net.gamernova.controltogether.ui.friendCardPlace
import net.gamernova.controltogether.ui.internetText
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** Getting the first friend in: the invites' order, the card over the game, what is set up from the Host page, the try-out's states. */
class FirstFriendTest {
    private val web = "https://play.controltogether.com/#KEY"

    private fun friend(slot: Int) = Player(slot, "Mia", false, false, true, 0, false, false, false, 255, 0, "")
    private fun room(friends: Int = 0, unreached: Int = 0, hadFriend: Boolean = friends > 0) = HostRoom(
        players = listOf(Player(0, "Nova", true, true, true, 0, false, false, false, 255, 0, "")) + (1..friends).map { friend(it) },
        invite = "controltogether://a", web = web, unreached = unreached, hadFriend = hadFriend,
    )

    @Test
    fun theLinkForEverybodyComesFirst() {
        val all = HostRoom(invite = "anywhere", web = web, invites = Invites(internet = "out", lan = "home", ipv6 = "six", web = web))
        assertEquals(
            listOf(
                "Link for everybody: opens in any browser" to web, "For the app, in the same network" to "home",
                "For the app, over the internet" to "out", "For the app, over the internet with IPv6" to "six",
            ),
            invitesListed(all).map { it.label to it.link },
        )
        assertEquals(web, linkToSend(all))
        // A relay: home and elsewhere are one invite; browsers not allowed: the app's is what one sends
        val relay = HostRoom(invite = "relay", invites = Invites(internet = "relay", lan = "relay"))
        assertEquals(listOf("For the app, at home or elsewhere" to "relay"), invitesListed(relay).map { it.label to it.link })
        assertEquals("relay", linkToSend(relay))
        assertTrue(invitesListed(HostRoom()).isEmpty())
    }

    @Test
    fun theCardWaitsForTheFirstFriendOnly() {
        val alone = room()
        var card = FriendCardState()
        assertEquals("no invite yet", FriendCard.None, card.shown(HostRoom()))
        assertEquals(FriendCard.Waiting, card.shown(alone))
        val here = room(friends = 1)
        card = card.after(alone, here)
        assertEquals(FriendCard.None, card.shown(here))
        assertEquals("who left again was here", FriendCard.None, card.after(here, room(hadFriend = true)).shown(room(hadFriend = true)))
        assertEquals("closed by hand", FriendCard.None, FriendCardState().closed(alone).shown(alone))
    }

    @Test
    fun theCardSaysWhenAFriendCouldNotGetIn() {
        val failed = room(unreached = 1)
        val closed = FriendCardState().closed(failed)
        assertEquals(FriendCard.Failed, FriendCardState().shown(failed))
        assertEquals("the link is still to be sent", FriendCard.Waiting, closed.shown(failed))
        assertEquals("the next one", FriendCard.Failed, closed.shown(room(unreached = 2)))
        // Somebody got in since: old news, until another one fails
        val here = room(friends = 1, unreached = 2)
        val settled = closed.after(room(unreached = 2), here)
        assertEquals(FriendCard.None, settled.shown(here))
        assertEquals(FriendCard.Failed, settled.shown(room(friends = 1, unreached = 3)))
    }

    @Test
    fun friendsOverTheInternet() {
        val opened = listOf(9410 to 1, 9411 to 2)
        assertNull("still asking", friendsReach(HostRoom(meet = 1)))
        assertEquals(true, friendsReach(HostRoom(meet = 2)))
        assertEquals(false, friendsReach(HostRoom(meet = 3, upnpState = 2, upnpPorts = opened)))
        assertEquals("one could not", false, friendsReach(HostRoom(meet = 2, unreached = 1)))
        assertEquals("the ports are open", true, friendsReach(HostRoom(meet = 2, unreached = 1, upnpState = 2, upnpPorts = opened)))
        assertEquals(false, friendsReach(HostRoom(upnpState = 2, upnpPorts = listOf(9410 to 1, 9411 to 4))))
        assertNull(friendsReach(HostRoom()))
        assertNull("the relay is asked", friendsReach(HostRoom(relay = 1, meet = 2)))
        assertEquals(true, friendsReach(HostRoom(relay = 2)))
        assertEquals("directly instead", true, friendsReach(HostRoom(relay = 3, relayFallback = true, meet = 2)))
    }

    /** "The menu says why": whatever makes the line amber has its sentence in the room panel. */
    @Test
    fun whyFriendsMayNotGetIn() {
        val opened = listOf(9410 to 1, 9411 to 2)
        assertNull("all is well", internetText(HostRoom(meet = 2, port = 9410)))
        val newPorts = HostRoom(meet = 2, mapping = 2, port = 9410)
        assertEquals(false, friendsReach(newPorts))
        assertTrue(internetText(newPorts)!!.endsWith("forward UDP port 9410."))
        assertTrue("a forwarded port cannot help", internetText(newPorts.copy(upnpState = 2, upnpProblem = 2))!!.endsWith("may still get in."))
        assertNull("the router lets everybody in", internetText(newPorts.copy(upnpState = 2, upnpPorts = opened)))
        assertNull("the steps say it", internetText(newPorts.copy(unreached = 1)))
        val silent = HostRoom(meet = 2, stunSilent = true, port = 9410)
        assertEquals(false, friendsReach(silent))
        assertTrue(internetText(silent)!!.startsWith("No STUN server answers"))
        assertTrue(internetText(HostRoom(meet = 3, port = 9410))!!.startsWith("The meeting point cannot be reached: "))
        assertNull("a relay needs none of it", internetText(HostRoom(meet = 3, relay = 2)))
    }

    @Test
    fun theCardKeepsClearOfTheTouchControls() {
        // Phones sideways, the AYN Thor's top screen, a tablet, a phone upright
        for ((w, h) in listOf(915f to 412f, 800f to 360f, 640f to 360f, 1280f to 800f, 411f to 800f)) {
            val p = friendCardPlace(w, h, touch = true, tv = false)
            val u = minOf(1f, minOf(w, h) / 380f)
            val right = p.left + p.width
            val bottom = p.top + p.height
            val at = "$w x $h: $p"
            assertTrue("in sight, $at", p.left >= 0 && right <= w && bottom <= h && p.width >= 200 && p.height >= 96)
            assertTrue("under the menu's button, $at", p.top >= 100)
            // Touch.kt: the D-pad, the left stick, the right stick, the face buttons (left, top, right, bottom)
            val controls = listOf(
                listOf(32 * u, h * 0.42f - 64 * u, 160 * u, h * 0.42f + 64 * u), listOf(96 * u, h - 150 * u, 204 * u, h - 42 * u),
                listOf(w - 274 * u, h - 118 * u, w - 186 * u, h - 30 * u), listOf(w - 166 * u, h - 224 * u, w - 18 * u, h - 76 * u),
            )
            for (c in controls) assertFalse("over $c, $at", p.left < c[2] && right > c[0] && p.top < c[3] && bottom > c[1])
        }
        val tv = friendCardPlace(960f, 540f, touch = false, tv = true)
        assertEquals("a TV's safe area", 912f, tv.left + tv.width, 0.01f)
    }

    /** Whatever the room, the last form has what to press, and a TV (words only) none of the short ones. */
    @Test
    fun theCardShowsLessWhereThereIsLittleRoom() {
        val tablet = friendCardPlace(1280f, 800f, touch = false, tv = false)
        assertEquals(CardForm.entries.toList(), cardForms(tablet, failed = false, reachKnown = true, words = false))
        val phone = friendCardPlace(640f, 360f, touch = true, tv = false)
        assertEquals(listOf(CardForm.Short, CardForm.Line, CardForm.Small), cardForms(phone, failed = false, reachKnown = true, words = false))
        assertEquals(listOf(CardForm.Short, CardForm.Small), cardForms(phone, failed = false, reachKnown = false, words = false))
        assertEquals(listOf(CardForm.Short, CardForm.Small), cardForms(phone, failed = true, reachKnown = true, words = false))
        assertEquals(listOf(CardForm.Full, CardForm.Short), cardForms(friendCardPlace(960f, 540f, touch = false, tv = true), failed = true, reachKnown = true, words = true))
    }

    @Test
    fun whatTheHostPageChooses() {
        val device = "device" to null
        val found = "+cid192.168.1.20" to false
        val ready = "cother192.168.1.21" to true
        assertEquals("device", chosenSource(listOf(device, "talk" to null), null, ""))
        assertEquals("found, nothing ready", found.first, chosenSource(listOf(found, device), null, ""))
        assertEquals("ready first", ready.first, chosenSource(listOf(found, ready, device), null, ""))
        assertEquals("as last time", "talk", chosenSource(listOf(ready, device, "talk" to null), null, "talk"))
        assertEquals("set up meanwhile", "cid192.168.1.20", chosenSource(listOf(ready, "cid192.168.1.20" to true, device), found.first, ready.first))
        assertEquals("gone again", "device", chosenSource(listOf(device), found.first, ""))
    }

    @Test
    fun onlyWhatIsNotOnesOwnIsSetUp() {
        val ps5 = FoundConsole("192.168.1.20", "PS5", true, 1000100, "ready", "A", "", "")
        val ps4 = FoundConsole("192.168.1.21", "PS4", false, 1000, "standby", "", "", "")
        val mine = listOf(MyConsole("A", "192.168.1.99", "PS5", true, "{}"))
        assertEquals("registered, at another address now", listOf(ps4), notRegistered(listOf(ps5, ps4), mine, emptyList()))
        assertEquals(listOf(ps5), notRegistered(listOf(ps5, ps4), emptyList(), listOf(OwnSettings.Hidden("192.168.1.21", "PS4", "192.168.1.21", false))))
        val deck = FoundGameComputer("deck", "192.168.1.30", "Steam Deck", "steamdeck", "linux", "", false, false)
        assertEquals(listOf(deck), notPaired(listOf(deck), emptyList()))
        assertTrue(notPaired(listOf(deck), listOf(MyGameComputer("deck", "192.168.1.30", "Steam Deck", "steamdeck", ""))).isEmpty())
    }

    @Test
    fun theTryOutsStates() {
        val here = TryCard.parse(JSONObject("""{"try":true,"link":"$web","qr":["010","111","001"],"kind":"here","title":"Your other device is in",
            "text":"Now press any button on its screen.","steps":[],"checks":[{"text":"Joined","done":true},{"text":"Its buttons arrive here","done":false}]}"""))!!
        assertEquals("here", here.kind)
        assertEquals(listOf("010", "111", "001"), here.qr)
        assertEquals(listOf(TryCheck("Joined", true), TryCheck("Its buttons arrive here", false)), here.checks)
        assertTrue(here.scans)
        assertFalse(here.good)
        val failed = TryCard.parse(JSONObject("""{"try":true,"kind":"failed","title":"t","steps":[{"title":"Share through a relay","text":"Then everybody gets in."}]}"""))!!
        assertEquals(listOf(HelpStep("Share through a relay", "Then everybody gets in.")), failed.steps)
        assertFalse(failed.scans)
        assertNull("a room's state", TryCard.parse(JSONObject("""{"you":0,"mode":"together"}""")))
        // The UI pictures' code is a whole one
        assertTrue(TryOut.demoCard("scan").qr.let { rows -> rows.size == 33 && rows.all { it.length == 33 } })
    }
}
