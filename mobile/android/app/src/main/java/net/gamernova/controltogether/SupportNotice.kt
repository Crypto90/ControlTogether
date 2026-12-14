// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.os.SystemClock
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import org.json.JSONObject

/*
 * The card after a good session, as the desktop's (gui/src/qml/SupportNotice.qml, Main.qml) and the
 * page's (web/js/supportnotice.js): half an hour or more with somebody, as a guest or hosting, at most
 * once in 30 days for the installation and never to a supporter. Who played and for how long, that
 * the app is free, and the ways to help (ui/SupportCard.kt). MainActivity says when it may show.
 */

/**
 * Somebody who was in the session: their name, their picture where it came (an image file), and their
 * controller as last seen (PadLook, with a skin's file from the session), drawn in front of the picture.
 */
class SupportPerson(val name: String, val picture: ByteArray?, val pad: PadLook? = null, val skin: ByteArray? = null, val plate: String = "")

/** A good session that ended: how long, and the others in it, each once. */
class SupportPending(val minutes: Int, val people: List<SupportPerson>)

object SupportNotice {
    const val KOFI = "https://ko-fi.com/crypto90"
    /** At least this long together, and this long between two cards. */
    const val MIN_MS = 30L * 60 * 1000
    const val EVERY_MS = 30L * 24 * 3600 * 1000

    /** Whether the card may show now: not in the last 30 days, never with a supporter key that is valid now. */
    fun due(keep: Keep, now: Long = System.currentTimeMillis()): Boolean {
        val key = keep.supporterKey
        if (key.isNotBlank() && runCatching { JSONObject(Native.supporterCheck(key)).optBoolean("valid") }.getOrDefault(false))
            return false
        val last = keep.supportNoticeShown
        return last <= 0L || now - last >= EVERY_MS
    }

    private fun named(people: List<SupportPerson>) = people.map { it.name }.filter { it.isNotEmpty() }

    /** "Nova", "Nova and Leo", "Nova, Leo and Mia", "Nova, Leo, Mia and 3 others"; "" without names. */
    fun names(people: List<SupportPerson>): String {
        val n = named(people)
        return when {
            n.isEmpty() -> ""
            n.size > 4 -> "${n.take(3).joinToString(", ")} and ${n.size - 3} others"
            n.size == 1 -> n[0]
            else -> "${n.dropLast(1).joinToString(", ")} and ${n.last()}"
        }
    }

    /** The gift, for whom was there: a skin or a look for the first ones by name. */
    fun giftLine(people: List<SupportPerson>): String {
        val n = named(people)
        if (n.isEmpty()) return "A skin or a look for a friend"
        if (n.size == 1) return "A skin or a look for ${n[0]}"
        val k = minOf(n.size, 3)
        return "A skin or a look for ${n.take(k - 1).joinToString(", ")} or ${n[k - 1]}"
    }

    /** "1 h 42 min", "35 min". */
    fun duration(minutes: Int): String =
        if (minutes >= 60) "${minutes / 60} h ${minutes % 60} min" else "${maxOf(1, minutes)} min"

    /** The card's small line: how long, and with whom. */
    fun kicker(p: SupportPending): String {
        val who = names(p.people)
        return if (who.isNotEmpty()) "${duration(p.minutes)} with $who" else duration(p.minutes)
    }
}

/**
 * One session's time and the others in it, gathered while it runs (the session's list goes with it):
 * from when it plays to its end; each name once, with their picture once it came. On the main thread
 * (the activity's scope): what it gathers is read and ended there too.
 */
class SupportTally {
    private var startedAt = 0L
    /** When it ended while its screen stayed (the session's own end: "The session has ended"); 0 still on. */
    private var endedAt = 0L
    private val people = ArrayList<SupportPerson>()
    private var job: Job? = null
    /** The others' names as the session lists them now (Bring your friends counts the time with them). */
    @Volatile private var namesNow: List<String> = emptyList()

    /** Every half minute while it plays: who else is in it (MainActivity hands it to the friends page). */
    private fun CoroutineScope.tick(onPlayed: ((List<String>, Long) -> Unit)?) {
        if (onPlayed == null) return
        launch {
            while (true) {
                kotlinx.coroutines.delay(30_000)
                if (startedAt != 0L && endedAt == 0L && namesNow.isNotEmpty()) onPlayed(namesNow, 30_000)
            }
        }
    }

    private fun now() = SystemClock.elapsedRealtime()

    /**
     * A friend's session: from the first time it plays (joining again by itself goes on in the same
     * session; Join again and Try again bring the next one here, which goes on from the same start).
     */
    fun guest(scope: CoroutineScope, s: GuestSession, onPlayed: ((List<String>, Long) -> Unit)? = null) {
        job?.cancel()
        job = scope.launch {
            val p = s.phase.first { it is Phase.Playing || it is Phase.Failed || it is Phase.Ended }
            if (p !is Phase.Playing) return@launch
            tick(onPlayed)
            if (startedAt == 0L) startedAt = now()
            endedAt = 0L
            combine(s.phase, s.room, s.blobs) { phase, room, pictures ->
                if (room != null) see(room.players.filter { it.slot != room.you }, pictures) { s.skinFile(it) }
                if (phase is Phase.Ended && endedAt == 0L) endedAt = now()
            }.collect { }
        }
    }

    /** Sharing from here (one's console or game computer, this device, Just talk): from when it has started to Stop sharing. */
    fun host(scope: CoroutineScope, h: HostShare, onPlayed: ((List<String>, Long) -> Unit)? = null) {
        job?.cancel()
        job = scope.launch {
            h.started.first { it }
            tick(onPlayed)
            if (startedAt == 0L) startedAt = now()
            combine(h.room, h.pictures) { room, pictures -> see(room.players.filter { !it.host }, pictures) { h.skinFile(it) } }.collect { }
        }
    }

    /**
     * The others as the session lists them now: each name once, their picture added once it is there,
     * their controller as last seen (a skin once its file is here: `skinFile` by its hash).
     */
    private fun see(players: List<Player>, pictures: Map<String, ByteArray>, skinFile: (String) -> ByteArray?) {
        if (startedAt == 0L) return
        namesNow = players.map { it.name }.filter { it.isNotBlank() }
        for (p in players) {
            if (p.name.isBlank()) continue
            val picture = if (p.avatar.isNotEmpty()) pictures[p.avatar] else null
            val skin = if (p.pad?.skin == true) skinFile(p.skinHash) else null
            val pad = p.pad?.takeIf { !it.skin || skin != null }
            var at = people.indexOfFirst { it.name == p.name }
            if (at < 0) {
                people.add(SupportPerson(p.name, picture))
                at = people.size - 1
            } else if (people[at].picture == null && picture != null) people[at] = SupportPerson(p.name, picture, people[at].pad, people[at].skin, people[at].plate)
            if (pad != null) people[at] = SupportPerson(p.name, people[at].picture, pad, skin, people[at].plate)
            // Their nameplate on the evening's cards
            if (p.plate.isNotEmpty()) people[at] = SupportPerson(p.name, people[at].picture, people[at].pad, people[at].skin, p.plate)
        }
    }

    /** The session is over: how long and with whom where it was half an hour or more with somebody; else null. */
    fun end(): SupportPending? {
        job?.cancel()
        namesNow = emptyList()
        job = null
        if (startedAt == 0L) return null
        val ms = (if (endedAt != 0L) endedAt else now()) - startedAt
        val list = people.toList()
        startedAt = 0L
        endedAt = 0L
        people.clear()
        return if (ms >= SupportNotice.MIN_MS && list.isNotEmpty()) SupportPending((ms / 60000L).toInt(), list) else null
    }
}
