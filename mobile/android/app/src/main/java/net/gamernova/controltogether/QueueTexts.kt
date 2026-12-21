// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * What the streamer's side of a viewer queue says (ui/ViewerQueue.kt), word for word as the desktop's
 * PlayTogetherBar.qml and ViewerQueueWindow.qml: for the host itself, for a host while a guest runs its queue,
 * and for that guest (docs/viewer-queue.md, "A guest runs the queue").
 */
object QueueTexts {
    /** The room panel's row under "Viewer queue". */
    fun row(q: HostQueue): String = when {
        // A guest runs ours
        !q.remote && q.managerSlot != 0 -> if (q.on) "${q.managerName} runs it · ${q.playing.size} playing, ${q.waiting} in line"
            else "${q.managerName} runs it for their stream"
        // Ours, or the host's that we run for our stream
        q.on -> "On · ${q.playing.size} playing, ${q.waiting} in line"
        q.remote -> "${q.hostName.ifEmpty { "The host" }} lets you run their queue for your stream"
        q.allowed -> "Your viewers line up and play with you, in turns."
        else -> "Your viewers line up and play with you, in turns. It needs a relay."
    }

    /** Under the screen's title. */
    fun subtitle(q: HostQueue): String =
        if (q.remote) "Your viewers line up and play in ${q.hostName.ifEmpty { "the host" }}'s room, in turns."
        else "Your viewers line up and play with you, in turns."

    /** Through a relay (nobody learns an address), or why not, or what the queue server said. */
    fun relay(q: HostQueue): String = q.error.ifEmpty {
        when {
            !q.allowed -> q.why
            q.remote -> "Through ${q.hostName.ifEmpty { "the host" }}'s relay: nobody in the queue learns an address."
            else -> "Through your relay: nobody in the queue learns your address."
        }
    }

    /** The host's banner while a guest runs its queue (with "Take it back"); null without one. */
    fun banner(q: HostQueue): String? =
        if (q.remote || q.managerSlot == 0) null
        else "${q.managerName} runs the queue from their app: the card is on their stream, \"!join\" works in their chat. You can still change everything here."

    /**
     * The host's player menu: a streaming friend runs the viewer queue for their stream, or the host takes it back;
     * null where nobody can (the host, a web browser: it cannot go live, a viewer who came from the queue itself).
     */
    fun menuEntry(p: Player): String? = when {
        p.host || p.web || p.fromQueue -> null
        p.runsQueue -> "Take the viewer queue back"
        else -> "Let ${p.name.ifBlank { "Player ${p.slot + 1}" }} run the viewer queue"
    }

    /** The round's clock beside "Playing now": its time left where it has one, else how long it has run (`since`: ms since the state). */
    fun round(q: HostQueue, since: Long): String =
        if (q.round <= 0) ""
        else if (q.timed) "Round ${q.round}, ${clock(q.roundLeft - since)} left"
        else "Round ${q.round}, for ${minutes(q.roundStartedAgo + since)}"

    fun minutes(ms: Long): String {
        val m = (maxOf(0L, ms) / 60000L).toInt()
        return if (m < 1) "less than a minute" else if (m == 1) "1 min" else "$m min"
    }

    fun clock(ms: Long): String {
        val s = maxOf(0L, (ms + 999) / 1000)
        return "${s / 60}:${if (s % 60 < 10) "0" else ""}${s % 60}"
    }
}
