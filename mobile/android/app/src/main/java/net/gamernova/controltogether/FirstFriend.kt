// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.json.JSONArray

/*
 * Getting the first friend into a running room, as the desktop has it (PlayTogetherBar.qml's invite
 * menu, FirstFriendCard.qml): which invites there are and which one to send, whether friends over the
 * internet can get in, and when the card over the game shows. Without any screen, so that the JVM
 * tests read it (FirstFriendTest).
 */

/** One thing that helps, the easiest first (the core's coplay/reachhelp.h): what to do, and a line about it. */
data class HelpStep(val title: String, val text: String)

/** The steps as the core's states have them: [{"title","text"}]. */
fun helpSteps(a: JSONArray?): List<HelpStep> =
    (0 until (a?.length() ?: 0)).mapNotNull { a!!.optJSONObject(it) }.map { HelpStep(it.optString("title"), it.optString("text")) }

/** An entry of the invite menu: its words, what it copies, and whom it is for (its icon). */
data class InviteChoice(val label: String, val link: String, val to: To) {
    enum class To { Everybody, Home, Internet }
}

/**
 * The invites of a running room in the menu's order: the link everybody can open first (the page for
 * web browsers, which opens the app for one who has it), then those for the app only. With a relay the
 * one for home and the one for elsewhere are the same: one entry is enough.
 */
fun invitesListed(room: HostRoom): List<InviteChoice> {
    val lan = room.invites.lan
    val internet = room.appLink
    val both = lan.isNotEmpty() && lan == internet
    return buildList {
        if (room.webLink.isNotEmpty()) add(InviteChoice("Link for everybody: opens in any browser", room.webLink, InviteChoice.To.Everybody))
        if (lan.isNotEmpty() && !both) add(InviteChoice("For the app, in the same network", lan, InviteChoice.To.Home))
        if (internet.isNotEmpty())
            add(InviteChoice(if (both) "For the app, at home or elsewhere" else "For the app, over the internet", internet, InviteChoice.To.Internet))
        if (room.invites.ipv6.isNotEmpty()) add(InviteChoice("For the app, over the internet with IPv6", room.invites.ipv6, InviteChoice.To.Internet))
    }
}

/** What to send a friend: the link everybody can open; the app's own invite only where there is no such link. */
fun linkToSend(room: HostRoom): String = room.webLink.ifEmpty { room.appLink }.ifEmpty { room.invites.lan }

/**
 * Whether friends over the internet can get in, for the card's green or amber line (the desktop's
 * GetCoPlayReachGood); null while nothing is known yet (the router or the relay is still being asked).
 */
fun friendsReach(r: HostRoom): Boolean? {
    if (r.meetTaken) return false
    if (r.relay != 0 && !r.relayFallback) return when (r.relay) { 2 -> true; 3 -> false; else -> null }
    val answered = r.upnpState == 2 && r.upnpPorts.isNotEmpty()
    // The router forwards every port asked for: opened by the app (1), or by hand before (2)
    val open = answered && r.upnpProblem == 0 && r.upnpPorts.all { it.second == 1 || it.second == 2 }
    if (open && r.meet != 3) return true
    if (r.meet == 0) return if (answered) false else null
    if (r.unreached > 0) return false
    // A router that gives every connection a new port, or no address to tell friends
    if (r.meet == 2 && (r.mapping == 2 || r.stunSilent)) return false
    return when (r.meet) { 2 -> true; 3 -> false; else -> null }
}

/** What the card for whoever hosts shows (ui/FirstFriendCard.kt). */
enum class FriendCard {
    None,
    /** Nobody is here yet: the link to send. */
    Waiting,
    /** A friend found the room and could not get in: what helps. */
    Failed,
}

/** What was closed on that card in this room, and which failed tries are old news. */
data class FriendCardState(
    /** Closed with ×: the link does not show again in this room. */
    val linkClosed: Boolean = false,
    /** Closed with × when so many friends could not get in: the next one shows it again. */
    val failedClosed: Int = 0,
    /** So many could not get in before somebody did. */
    val settled: Int = 0,
) {
    fun shown(room: HostRoom): FriendCard = when {
        room.invite.isEmpty() -> FriendCard.None
        room.unreached > maxOf(failedClosed, settled) -> FriendCard.Failed
        !linkClosed && !room.hadFriend -> FriendCard.Waiting
        else -> FriendCard.None
    }

    /** After the room changed: somebody got in since, whoever could not before or another, so the words are old news. */
    fun after(before: HostRoom, now: HostRoom): FriendCardState {
        val friends = now.players.count { !it.host }
        return if (friends > 0 && friends != before.players.count { !it.host }) copy(settled = now.unreached) else this
    }

    /** What shows now was closed. */
    fun closed(room: HostRoom): FriendCardState = when (shown(room)) {
        FriendCard.Failed -> copy(failedClosed = room.unreached)
        FriendCard.Waiting -> copy(linkClosed = true)
        FriendCard.None -> this
    }
}

/** The UI pictures' room: a link in the right form that leads to nobody, and what the core says helps there. */
internal object DemoRoom {
    const val LINK = "https://play.controltogether.com/#AbCdEfGh?n=Alex"

    /** A friend could not get in, the host has no supporter key and its router did not answer. */
    val STEPS = listOf(
        HelpStep("Are they on mobile data?", "Home Wi-Fi usually works."),
        HelpStep("Open two ports on your router", "UDP 9410 and 9411 to this device. Your router did not do it by itself."),
        HelpStep("Share through a relay", "Then everybody gets in, whatever the routers do. The project's is for supporters."),
    )
}

/** The consoles the network shows that are neither registered here nor hidden: to be set up once. */
fun notRegistered(found: Collection<FoundConsole>, mine: List<MyConsole>, hidden: List<OwnSettings.Hidden>): List<FoundConsole> =
    found.filter { f -> mine.none { (it.id.isNotEmpty() && it.id == f.id) || it.host == f.host } }
        .filter { f -> hidden.none { it.id == f.id.ifEmpty { f.host } } }

/** The game computers the network shows that are not paired with this app. */
fun notPaired(found: Collection<FoundGameComputer>, mine: List<MyGameComputer>): List<FoundGameComputer> =
    found.filter { f -> mine.none { it.id == f.id } }
