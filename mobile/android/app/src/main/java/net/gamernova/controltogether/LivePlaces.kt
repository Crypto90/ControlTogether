// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * One place the live stream goes to: a line of Settings › Live streaming's list ("live/places", the same in the
 * desktop's settings file). Its key is not here: the Android Keystore has it as "stream-key-<id>".
 */
data class LivePlace(
    val id: String,
    /** "twitch", "youtube", "tiktok" or "other". */
    val service: String,
    val name: String,
    val on: Boolean,
    /** The upright picture, for phones; else the wide one. */
    val upright: Boolean,
    /** Its stream URL; "" for Twitch, and for YouTube's own. */
    val server: String,
) {
    val shape: Int get() = if (upright) LiveNative.UPRIGHT else LiveNative.WIDE
    val keyName: String get() = "stream-key-$id"
}

/** What one place does right now, while live. */
data class LivePlaceNow(val state: String, val error: String = "", val kbps: Int = 0, val seconds: Int = 0, val dropped: Int = 0, val reconnects: Int = 0) {
    /** It does not go on by itself: it needs something, or gave up. */
    val dead: Boolean get() = state == "failed" || state == "missing"
}

/** A stream's picture: its size, pictures a second and what suits it, kbit/s. */
class LiveQuality(val width: Int, val height: Int, val fps: Int, val kbps: Int)

/**
 * The rules of the places a stream goes to and what the app says about them, the desktop's
 * (gui/src/livecontroller.cpp, LivePanel.qml, LiveKeyPaste.qml) word for word; the settings page has the same in
 * web/js/live/places.js. No Android in here: LivePlacesTest tries it on any computer.
 */
object LivePlaces {
    /** Twitch's own choice of the nearest ingest server, over TLS. */
    const val TWITCH_SERVER = "rtmps://ingest.global-contribute.live-video.net/app"
    const val YOUTUBE_SERVER = "rtmps://a.rtmps.youtube.com/live2"
    const val AUDIO_KBPS = 160
    /** Where TikTok shows a player the stream URL and key, and the program for more on a TikTok LIVE (web/js/live/tiktoksetup.js). */
    const val TIKTOK_PAGE = "https://livecenter.tiktok.com/producer"
    const val TIKNOVA = "https://github.com/Crypto90/TikNova/releases/latest"

    private val services = setOf("twitch", "youtube", "tiktok", "other")
    private val idForm = Regex("[A-Za-z0-9_-]{1,40}")
    private val rtmp = Regex("^rtmps?://", RegexOption.IGNORE_CASE)
    private val rtmpUrl = Regex("^rtmps?://\\S+$", RegexOption.IGNORE_CASE)
    private val address = Regex("^[a-z]+://", RegexOption.IGNORE_CASE)

    private val wide = mapOf(
        "720p30" to LiveQuality(1280, 720, 30, 3000), "720p60" to LiveQuality(1280, 720, 60, 4500),
        "1080p30" to LiveQuality(1920, 1080, 30, 4500), "1080p60" to LiveQuality(1920, 1080, 60, 6000),
    )
    private val upright = mapOf(
        "720p30" to LiveQuality(720, 1280, 30, 2500), "1080p30" to LiveQuality(1080, 1920, 30, 4000), "1080p60" to LiveQuality(1080, 1920, 60, 6000),
    )

    /** The picture of a shape as chosen, `kbps` one's own bit rate (0: what suits it). */
    fun quality(shape: Int, id: String, kbps: Int): LiveQuality {
        val q = if (shape == LiveNative.UPRIGHT) upright[id] ?: upright.getValue("1080p30") else wide[id] ?: wide.getValue("720p30")
        return LiveQuality(q.width, q.height, q.fps, if (kbps > 0) kbps.coerceIn(500, 20000) else q.kbps)
    }

    // ---- the list

    /** "live/places" as kept (its JSON read into maps): entries without an id, or with one there already, are left out. */
    fun read(list: List<Map<String, Any?>>): List<LivePlace> {
        val out = ArrayList<LivePlace>()
        for (o in list) {
            val id = o["id"] as? String ?: continue
            if (!idForm.matches(id) || out.any { it.id == id }) continue
            val service = o["service"] as? String ?: ""
            out.add(LivePlace(id, if (service in services) service else "other", o["name"] as? String ?: "", o["on"] == true,
                o["shape"] == "upright", o["server"] as? String ?: ""))
        }
        return out
    }

    fun write(places: List<LivePlace>): List<Map<String, Any>> = places.map {
        mapOf("id" to it.id, "service" to it.service, "name" to it.name, "shape" to (if (it.upright) "upright" else "wide"), "server" to it.server, "on" to it.on)
    }

    /** Up to 1.4.2 there was one: Twitch, or another service by its address. */
    fun first(service: String, server: String): List<LivePlace> {
        val custom = service == "custom"
        val address = server.trim()
        val out = arrayListOf(LivePlace("twitch", "twitch", "Twitch", !custom, false, ""))
        if (custom || address.isNotEmpty()) out.add(LivePlace("custom", "other", host(address).ifEmpty { "My service" }, custom, false, address))
        return out
    }

    private fun host(address: String): String = Regex("^rtmps?://([^/:?#]+)", RegexOption.IGNORE_CASE).find(address)?.groupValues?.get(1) ?: ""

    /** What changed between two lists while live: the places that end, and the ones that connect (anew). */
    fun changes(before: List<LivePlace>, now: List<LivePlace>): Pair<List<String>, List<LivePlace>> {
        val old = before.filter { it.on }.associateBy { it.id }
        val on = now.filter { it.on }
        val gone = old.keys.filter { id -> on.none { it.id == id } }
        val join = on.filter { p -> old[p.id].let { it == null || it.upright != p.upright || it.server != p.server } }
        return gone to join
    }

    // ---- one place

    private fun server(p: LivePlace): String =
        if (p.service == "twitch") TWITCH_SERVER else p.server.trim().ifEmpty { if (p.service == "youtube") YOUTUBE_SERVER else "" }

    /** What it still needs before it can go live, "" for nothing. */
    fun missing(p: LivePlace, keySaved: Boolean): String {
        val to = server(p)
        return when {
            to.isEmpty() -> "Needs its stream URL"
            !rtmp.containsMatchIn(to) -> "Its stream URL must start with rtmp:// or rtmps://"
            // Another service may have the key in its address, or none
            p.service != "other" && !keySaved -> "Needs its stream key"
            else -> ""
        }
    }

    /** Where it connects, the key at the end: never logged or shown. */
    fun address(p: LivePlace, key: String): String = server(p).trimEnd('/').let { if (key.isEmpty()) it else "$it/$key" }

    /** Why going live does not start with a place: it needs something, or its key could not be read. */
    fun cannot(p: LivePlace, needs: String): String =
        "${p.name}: ${needs.ifEmpty { "its stream key could not be read, paste it again" }}. Settings → Live streaming."

    const val NONE_ON = "Switch on where to stream under Settings → Live streaming."

    /** "Twitch, YouTube and TikTok": every place that is on. */
    fun where(places: List<LivePlace>): String {
        val names = places.filter { it.on }.map { it.name }
        return if (names.size < 2) names.firstOrNull() ?: "" else names.dropLast(1).joinToString(", ") + " and " + names.last()
    }

    // ---- pasting (LiveKeyPaste.qml)

    /** A copied stream URL and a copied key (one other word beside it at most), "" where there is none: livepaste.js. */
    fun copied(text: String): Pair<String, String> {
        val words = text.trim().split(Regex("\\s+")).filter { it.isNotEmpty() }
        val urls = words.filter { rtmpUrl.matches(it) }
        val others = words.filter { !address.containsMatchIn(it) }
        return (urls.singleOrNull() ?: "") to (others.singleOrNull()?.takeIf { urls.size + 1 == words.size && it.length <= 300 } ?: "")
    }

    /** What is wrong with what was copied where a stream URL, a key or both are taken (TikTok gives the two), "" for nothing. */
    fun eitherNote(copied: String): String = when {
        copied.isBlank() -> "Nothing is copied yet."
        copied(copied) == "" to "" -> "What you copied is neither the server URL nor the stream key."
        else -> ""
    }

    /** What is wrong with a copied stream key, "" for nothing. */
    fun keyNote(copied: String): String {
        val got = copied.trim()
        return when {
            got.isEmpty() -> "Nothing is copied yet."
            rtmp.containsMatchIn(got) -> "That is a stream URL. The key is the other one."
            // One word and no address: anything else is no key
            copied(got).second != got -> "What you copied does not look like a stream key."
            else -> ""
        }
    }

    /** What is wrong with a copied stream URL, "" for nothing. */
    fun urlNote(copied: String): String {
        val got = copied.trim()
        return when {
            got.isEmpty() -> "Nothing is copied yet."
            !rtmpUrl.matches(got) -> "What you copied does not start with rtmp:// or rtmps://."
            else -> ""
        }
    }

    // ---- the stream menu's panel (LivePanel.qml)

    /** Its title. `state`: the whole stream's; `onAir`: how many places are live. */
    fun title(state: String, live: Boolean, on: Int, onAir: Int, where: String): String = when {
        !live -> "Go live"
        onAir == 0 -> if (state == "reconnecting") "Connecting again…" else "Going live…"
        on > 1 -> if (onAir == on) "Live in $onAir places" else "Live in $onAir of $on places"
        else -> "Live on $where"
    }

    /** How long, "12:34" or "1 h 5 min". */
    fun time(seconds: Int): String {
        val h = seconds / 3600
        val m = seconds / 60 % 60
        return if (h > 0) "$h h $m min" else "$m:${(seconds % 60).toString().padStart(2, '0')}"
    }

    /** A place's second line. `needs`: missing(); `onAir`: how many places are live; `oldKey`: oldKey(). */
    fun line(p: LivePlace, now: LivePlaceNow?, needs: String, onAir: Int, oldKey: Boolean = false): String = when {
        now?.state == "live" -> "Live · ${now.kbps} kbit/s" + if (now.dropped > 0) " · ${now.dropped} left out" else ""
        now?.state == "connecting" -> "Connecting…"
        now?.state == "reconnecting" -> "Connecting again…"
        now?.dead == true -> now.error.ifEmpty { "Did not work" }.let { if (onAir > 0) it.removeSuffix(".") + ". The others stay live." else it }
        p.on && needs.isNotEmpty() -> needs
        oldKey -> "Its key is from another day. TikTok may want a new one for every stream."
        p.on -> if (p.upright) "Upright · ready" else "Wide · ready"
        else -> "Off"
    }

    /** A key is what it needs (of TikTok, its URL too): it can be pasted right there. */
    fun needsKey(p: LivePlace, now: LivePlaceNow?, live: Boolean, keySaved: Boolean): Boolean =
        p.service != "other" && (now?.dead == true || (!live && p.on && (!keySaved || (p.service == "tiktok" && missing(p, true).isNotEmpty()))))

    /** TikTok may want a new key for every stream: one from another day is said. `keyAt`: when it was pasted (ms since 1970, 0: not known). */
    fun oldKey(p: LivePlace, live: Boolean, keySaved: Boolean, keyAt: Long, now: Long): Boolean =
        p.service == "tiktok" && !live && p.on && keySaved && keyAt > 0 && now - keyAt > 12 * 3600 * 1000L
}
