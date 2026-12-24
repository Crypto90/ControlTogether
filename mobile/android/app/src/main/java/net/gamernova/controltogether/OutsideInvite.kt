// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * An invite that came from outside the app: a link in a browser or a chat, a QR code, another app. The app
 * shows whose session it is, where that is known, and asks first; it joins with the microphone and the webcam
 * off, unless one joins with them on. The iPhone app asks with the same words (OutsideInvite.swift).
 */
data class OutsideInvite(
    /** What is joined after the question: an invite, a supporter's room link, the link of a viewer queue. */
    val text: String,
    /** Whose session it is ("" where nothing says it): from being there before ([known]), or as the invite says. */
    val host: String = "",
    val known: Boolean = false,
    /** "ps5", "ps4", "xbox", "pc" or "", as the invite says. */
    val console: String = "",
    /** The name of a supporter's room link, or "". */
    val room: String = "",
    /** A streamer's viewer queue: in line first. */
    val queue: Boolean = false,
) {
    val title: String get() = when {
        queue -> "Get in line to play?"
        host.isNotEmpty() -> "Join $host's session?"
        room.isNotEmpty() -> "Join the room “$room”?"
        else -> "Join this session?"
    }

    val join: String get() = if (queue) "Get in line" else "Join"

    /** Whether it is a link to the viewer queue `id`, which we came to by the room link with the name `by` ("" for a "#q=" link). */
    fun leadsTo(id: String, by: String): Boolean =
        if (queue) QueueWait.inLink(text) == id else room.isNotEmpty() && room == by

    /** The other way in: with what Settings switch on at the start of a session ("" where that is nothing). */
    fun joinWith(microphone: Boolean, webcam: Boolean): String = when {
        microphone && webcam -> "$join with microphone and webcam"
        microphone -> "$join with microphone"
        webcam -> "$join with webcam"
        else -> ""
    }

    /** `playing`: one's own console or game computer plays here, `session`: a friend's session does; they end first, for a room link once it leads somewhere. */
    fun words(webcam: Boolean, playing: Boolean, session: Boolean): String = listOf(
        when {
            queue -> "The link leads to a streamer's line of viewers. When it is your turn, you join their session by yourself."
            known -> "You were in this session before."
            host.isNotEmpty() -> "The invite says that it is from $host" + when (console) {
                "ps5" -> ", on a PS5"
                "ps4" -> ", on a PS4"
                "xbox" -> ", on an Xbox"
                "pc" -> ", on a computer"
                else -> ""
            } + ". Anybody can write a name there."
            room.isNotEmpty() -> "The link leads to whatever its owner hosts now, or to their line of viewers."
            else -> "The invite does not say whose session it is."
        },
        "Everybody there sees your name and your picture. " +
            if (webcam) "Your microphone and your webcam stay off until you switch them on." else "Your microphone stays off until you switch it on.",
        when {
            session -> if (room.isNotEmpty()) "If somebody hosts there, you leave the session you are in now." else "You leave the session you are in now."
            playing -> if (room.isNotEmpty()) "If somebody hosts there, what you play here now ends." else "What you play here now ends."
            else -> ""
        },
    ).filter { it.isNotEmpty() }.joinToString("\n\n")

    companion object {
        /** An invite, with what it says of itself (`says`: its host's name and console) and Recent sessions know of it. */
        fun of(invite: String, says: Pair<String, String>, recent: List<Recent>): OutsideInvite {
            val before = recent.firstOrNull { it.invite.trim() == invite.trim() }?.host.orEmpty()
            return OutsideInvite(invite, before.ifEmpty { says.first }, before.isNotEmpty(), says.second)
        }
    }
}
