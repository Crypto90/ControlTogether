// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.Options
import net.gamernova.controltogether.Pictures
import net.gamernova.controltogether.PublicRoom
import net.gamernova.controltogether.Recent
import net.gamernova.controltogether.Rooms
import net.gamernova.controltogether.PadImage
import net.gamernova.controltogether.PadLook
import net.gamernova.controltogether.SettingsNative

/*
 * The Join page's parts (JoinPage.kt), as the desktop's (gui/src/qml/JoinDialog.qml): finding a room
 * (search, language, console, the order, hiding full rooms and rooms that ask, only rooms on Twitch),
 * the list of public rooms with each room's picture of the game now (or its cover), who plays, how
 * they play and who gets in, Join and Watch on Twitch; and Recent sessions, whether each host shares
 * now ("Open now", a quiet look at the meeting point), Join, and Remove from this list.
 */

/** Pictures from the list and from Sony's image server, kept while the app runs. */
private object RoomImages {
    private val cache = android.util.LruCache<String, ImageBitmap>(96)

    suspend fun load(url: String): ImageBitmap? {
        cache.get(url)?.let { return it }
        val image = withContext(Dispatchers.IO) {
            Pictures.decode(Rooms.picture(url), 640)?.asImageBitmap()
        } ?: return null
        cache.put(url, image)
        return image
    }
}

/** A picture from the list or Sony's image server, once it has come (`ready`: it shows). */
@Composable
internal fun NetImage(url: String, modifier: Modifier = Modifier, onReady: (Boolean) -> Unit = {}) {
    if (url.isEmpty()) return
    val image by produceState<ImageBitmap?>(null, url) { value = RoomImages.load(url) }
    LaunchedEffect(image) { onReady(image != null) }
    image?.let { Image(it, contentDescription = null, contentScale = ContentScale.Crop, modifier = modifier) }
}

/** What the list shows: every filter and the order, as the desktop's Join page. */
@Stable
internal class RoomFilters {
    var search by mutableStateOf("")
    var language by mutableStateOf("")
    var system by mutableStateOf("")
    /** 0 most players, 1 most free places, 2 newest, 3 open longest */
    var sort by mutableIntStateOf(0)
    var hideFull by mutableStateOf(false)
    var openOnly by mutableStateOf(false)
    var twitchOnly by mutableStateOf(false)

    /** How many filters are on (the order is none): for "Filters" where they are folded away. */
    val on: Int get() = listOf(search.isNotBlank(), language.isNotEmpty(), system.isNotEmpty(), hideFull, openOnly, twitchOnly).count { it }

    fun clear() {
        search = ""; language = ""; system = ""; hideFull = false; openOnly = false; twitchOnly = false
    }

    fun shown(all: List<PublicRoom>): List<PublicRoom> {
        val words = search.lowercase().split(Regex("\\s+")).filter { it.isNotEmpty() }
        val list = all.filter { r ->
            if (language.isNotEmpty() && r.lang.isNotEmpty() && r.lang != language) return@filter false
            if (system.isNotEmpty() && r.console != system) return@filter false
            if (hideFull && r.full) return@filter false
            if (openOnly && r.policy == "ask") return@filter false
            if (twitchOnly && r.twitch.isEmpty()) return@filter false
            val text = listOf(r.title, r.game, r.host, languageName(r.lang), consoleName(r.console)).joinToString(" ").lowercase()
            words.all { text.contains(it) }
        }
        val by: Comparator<PublicRoom> = when (sort) {
            1 -> compareByDescending<PublicRoom> { it.max - it.players }
            2 -> compareByDescending<PublicRoom> { it.since }
            3 -> compareBy<PublicRoom> { it.since }
            else -> compareByDescending<PublicRoom> { it.players }
        }
        // Full rooms last, whatever the order; before them, and among them, supporters' rooms first
        return list.sortedWith(compareBy<PublicRoom> { it.full }.thenByDescending { it.supporter }.then(by))
    }
}

internal fun consoleName(kind: String) = when (kind) { "ps5" -> "PS5"; "ps4" -> "PS4"; "pc" -> "PC"; "xbox" -> "Xbox"; else -> "" }
internal fun languageName(code: String) = RoomLanguages.firstOrNull { it.first == code }?.second ?: code.uppercase()

/** When a session was joined, in the desktop's words. */
private fun joinedText(ms: Long): String {
    if (ms <= 0) return "Joined before"
    val minutes = (System.currentTimeMillis() - ms) / 60000
    return when {
        minutes < 1 -> "Joined just now"
        minutes < 60 -> "Joined $minutes min ago"
        minutes < 24 * 60 -> "Joined ${minutes / 60} h ago"
        minutes / (24 * 60) == 1L -> "Joined yesterday"
        minutes / (24 * 60) < 30 -> "Joined ${minutes / (24 * 60)} days ago"
        else -> "Joined on " + java.text.DateFormat.getDateInstance(java.text.DateFormat.SHORT).format(java.util.Date(ms))
    }
}

private fun openFor(since: Long, nowMs: Long): String {
    if (since <= 0) return ""
    val minutes = ((nowMs / 1000 - since) / 60).coerceAtLeast(0)
    return when {
        minutes < 1 -> "just opened"
        minutes < 60 -> "open for $minutes min"
        minutes % 60 == 0L -> "open for ${minutes / 60} h"
        else -> "open for ${minutes / 60} h ${minutes % 60} min"
    }
}

/** How a room is played and how one gets in, in the words of the room list. */
internal fun controlWords(control: String) = when (control) { "turns" -> "One at a time"; "host" -> "Only me"; "each" -> "Each their own"; else -> "Together" }
internal fun doorWords(policy: String) = when (policy) { "ask" -> "Ask to join"; "watch" -> "Join as viewers"; else -> "Join and play" }

/** Joining one now: its invite, whether the host was found and it waits to be let in, the room's title and host where known. */
data class JoinWait(val invite: String, val waiting: Boolean, val title: String = "", val host: String = "", val still: Boolean = false) {
    /** Until the host has answered; still: somebody else did, with its invite. */
    val looking: String get() = if (still) "Still looking for your host…" else "Looking for the host…"
}

/**
 * The list of public rooms from the settings (one's own, or off), read again as often as the list
 * asks while the page is seen; the tests' rooms instead where the tests want them (JoinTest).
 */
@Stable
internal class RoomsList {
    var all by mutableStateOf<List<PublicRoom>?>(null)
    var error by mutableStateOf("")
    var off by mutableStateOf(false)
    var loading by mutableStateOf(false)
    var updatedAt by mutableLongStateOf(0L)
    var now by mutableLongStateOf(System.currentTimeMillis())
    var refreshes by mutableIntStateOf(0)
}

@Composable
internal fun rememberRoomsList(): RoomsList {
    val context = LocalContext.current
    val options = remember { Options(context) }
    val list = remember { RoomsList() }
    LaunchedEffect(list.refreshes) {
        while (true) {
            val base = options.roomsUrl
            when {
                JoinTest.rooms -> { list.off = false; list.all = JoinTest.demoRooms(); list.error = ""; list.updatedAt = System.currentTimeMillis() }
                base == null -> { list.off = false; list.all = emptyList(); list.error = "The address of the public rooms is not valid." }
                base.isEmpty() -> { list.off = true; list.all = emptyList(); list.error = "" }
                else -> {
                    list.off = false
                    list.loading = true
                    val result = withContext(Dispatchers.IO) { runCatching { Rooms.list(base) } }
                    list.loading = false
                    result.onSuccess { list.all = it; list.error = ""; list.updatedAt = System.currentTimeMillis() }
                        .onFailure { list.error = "The list of public rooms could not be read: ${it.message ?: "no answer"}" }
                }
            }
            list.now = System.currentTimeMillis()
            delay(Rooms.pollMs)
        }
    }
    return list
}

/**
 * Find a room, as the desktop's: the search, the language and console, the order, three switches.
 * `folded`: on a phone or a short screen everything but the search folds away behind Filters.
 */
@Composable
internal fun FindRoomCard(f: RoomFilters, folded: Boolean, searchFocus: FocusRequester? = null) {
    var open by remember { mutableStateOf(false) }
    PageCard {
        Row(verticalAlignment = Alignment.CenterVertically) {
            SectionLabel("Find a room", Modifier.weight(1f))
            if (folded) PillButton(
                if (open) "Fewer filters" else if (f.on - (if (f.search.isNotBlank()) 1 else 0) > 0) "Filters · ${f.on - (if (f.search.isNotBlank()) 1 else 0)} on" else "Filters",
                onClick = { open = !open }, kind = "ghost", small = true, icon = "sliders",
            )
        }
        PageField(f.search, { f.search = it }, "Title, game or host", Modifier.fillMaxWidth().padding(top = 12.dp), icon = "search",
            ime = ImeAction.Search, focus = searchFocus)
        if (folded && !open) return@PageCard
        FieldLabel("Language", Modifier.padding(top = 12.dp))
        ChoiceField("Language", listOf("" to "All languages") + RoomLanguages, f.language, { f.language = it }, Modifier.fillMaxWidth())
        FieldLabel("Console", Modifier.padding(top = 12.dp))
        ChoiceField("Console", listOf("" to "All consoles", "ps5" to "PS5", "ps4" to "PS4", "pc" to "PC", "xbox" to "Xbox"), f.system,
            { f.system = it }, Modifier.fillMaxWidth())
        FieldLabel("Order", Modifier.padding(top = 12.dp))
        listOf("Most players", "Most free places", "Newest", "Open longest").forEachIndexed { i, s ->
            RadioRow(s, f.sort == i) { f.sort = i }
        }
        Box(Modifier.padding(vertical = 10.dp).fillMaxWidth().height(1.dp).background(PageLine))
        CheckRow("Hide full rooms", f.hideFull) { f.hideFull = it }
        CheckRow("Hide rooms that ask to join", f.openOnly) { f.openOnly = it }
        CheckRow("Only rooms streaming on Twitch", f.twitchOnly) { f.twitchOnly = it }
    }
}

/** A heading of the page's right side ("Recent sessions", "Public rooms"), as the desktop's 22 px. */
@Composable
internal fun PageHeading(text: String, modifier: Modifier = Modifier) {
    Text(text, modifier = modifier, color = Ct.text, maxLines = 1,
        style = TextStyle(fontFamily = Jakarta, fontSize = 22.sp, fontWeight = FontWeight.ExtraBold))
}

/**
 * Public rooms, as the desktop's: their number, Refresh, what they are, the rooms one under the
 * other; why none shows; "N rooms hidden by your filters · show all".
 */
@Composable
internal fun PublicRoomsList(
    list: RoomsList, filters: RoomFilters, joining: JoinWait?, onJoin: (PublicRoom) -> Unit, onCancel: () -> Unit,
) {
    val rooms = list.all.orEmpty()
    val shown = filters.shown(rooms)
    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            PageHeading("Public rooms")
            if (rooms.isNotEmpty()) Text(
                if (shown.size == rooms.size) (if (rooms.size == 1) "1 room" else "${rooms.size} rooms") else "${shown.size} of ${rooms.size}",
                color = Ct.textSoft, modifier = Modifier.padding(start = 14.dp),
                style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, fontWeight = FontWeight.SemiBold),
            )
            Spacer(Modifier.weight(1f))
            if (list.updatedAt > 0 && !list.off) {
                val minutes = ((list.now - list.updatedAt) / 60000).toInt()
                Text(if (list.loading) "Loading…" else if (minutes < 1) "Updated just now" else "Updated $minutes min ago", color = Ct.textDim,
                    modifier = Modifier.padding(end = 10.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp))
            }
            CtIconButton("refresh", "Refresh", { if (!list.loading && !list.off) list.refreshes++ }, size = 40.dp)
        }
        Text(
            "Sessions their hosts want to be found. Join one like with an invite: you connect to the host directly. " +
                "Some rooms ask to join first; in others you join as a viewer or join and play.",
            color = Ct.textDim, style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 18.sp),
        )
        val why = when {
            list.off -> "Public rooms are switched off in Settings › Network & invites."
            list.all == null && list.loading -> null
            list.error.isNotEmpty() -> list.error
            rooms.isEmpty() -> "No public rooms right now. Host one yourself: choose Public on the Host page."
            shown.isEmpty() -> "No room matches. Try other words, another language, or show all rooms."
            else -> ""
        }
        when {
            why == null -> Box(Modifier.fillMaxWidth().padding(24.dp), contentAlignment = Alignment.Center) { CircularProgressIndicator(color = Ct.focus) }
            why.isNotEmpty() -> Text(why, color = Ct.textSoft, modifier = Modifier.padding(vertical = 8.dp),
                style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 20.sp))
        }
        // Each card by its room (the list is fetched anew every few seconds): the remote stays on the room it is on
        shown.forEach { r ->
            androidx.compose.runtime.key(r.id) {
                RoomCard(r, list.now, joining = joining, onJoin = { onJoin(r) }, onCancel = onCancel)
            }
        }
        val hidden = rooms.size - shown.size
        if (hidden > 0 && rooms.isNotEmpty()) Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
            PillButton(if (hidden == 1) "1 room hidden by your filters · show all" else "$hidden rooms hidden by your filters · show all",
                onClick = { filters.clear() }, kind = "ghost", small = true)
        }
    }
}

/**
 * A public room, as the desktop's card: the game now (or its cover, or its first letter), the title
 * with the supporter's heart, who plays what, its labels; who is in and how many; Join, Watch on
 * Twitch, or Full. Narrower than 540: who is in and the buttons under it. While it is the one being
 * joined: what happens, and Cancel.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun RoomCard(r: PublicRoom, now: Long, joining: JoinWait?, onJoin: () -> Unit, onCancel: () -> Unit) {
    val context = LocalContext.current
    val tv = LocalCtScreen.current.tv
    val here = joining != null && joining.invite == r.invite
    val shape = RoundedCornerShape(18.dp)
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val narrow = maxWidth < 540.dp
        Column(
            Modifier.fillMaxWidth().clip(shape).background(if (here) Color(0xFF1B1631) else Ct.card)
                .border(1.dp, if (here) Ct.wait.copy(alpha = 0.7f) else PageLine, shape)
                .padding(start = 12.dp, end = 14.dp, top = 12.dp, bottom = 12.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            val about: @Composable androidx.compose.foundation.layout.RowScope.() -> Unit = {
                // The host's controller in their look, in front of the cover's corner (as the page's .room-pad),
                // tucked in so that it stays clear of the room's words beside it
                Box {
                    RoomTile(r)
                    PadImage(r.pad, if (narrow) 40.dp else 50.dp,
                        Modifier.align(Alignment.BottomEnd).offset(x = if (narrow) 4.dp else 6.dp, y = if (narrow) 6.dp else 8.dp), tilt = -9f)
                }
                Spacer(Modifier.width(14.dp))
                Column(Modifier.weight(1f)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Text(r.title.ifBlank { "${r.host}'s room" }, color = Ct.text, maxLines = 1, overflow = TextOverflow.Ellipsis,
                            modifier = Modifier.weight(1f, fill = false),
                            style = TextStyle(fontFamily = Jakarta, fontSize = 16.sp, fontWeight = FontWeight.ExtraBold))
                        // Hosted by a supporter of the project
                        if (r.supporter) Text(" ♥", color = Color(0xFFFF8A87), style = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.Bold))
                    }
                    val line = listOf(if (r.game.isNotBlank()) "${r.host} plays ${r.game}" else "Hosted by ${r.host}", openFor(r.since, now))
                        .filter { it.isNotEmpty() }.joinToString(" · ")
                    Text(line, color = Ct.textSoft, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = 2.dp),
                        style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp))
                    FlowRow(Modifier.padding(top = 7.dp), horizontalArrangement = Arrangement.spacedBy(5.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
                        if (r.twitch.isNotEmpty()) TwitchBadge(if (r.twitch.size > 1) "${r.twitch.size} on Twitch" else "On Twitch")
                        if (r.console.isNotEmpty()) Badge(consoleName(r.console), BadgeTone.System)
                        if (r.lang.isNotEmpty()) Badge(languageName(r.lang))
                        Badge(controlWords(r.control), BadgeTone.Play)
                        Badge(doorWords(r.policy), BadgeTone.Door)
                        if (r.web) Badge("Browsers welcome", BadgeTone.Web)
                    }
                }
            }
            val people: @Composable () -> Unit = { RoomPeople(r, alignEnd = !narrow) }
            val buttons: @Composable () -> Unit = {
                Column(horizontalAlignment = Alignment.End, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    val joinable = r.compatible && !r.full
                    PillButton(
                        if (r.full) "Full" else if (here) (if (joining!!.waiting) "Knocking…" else "Connecting…") else "Join",
                        onClick = onJoin, kind = if (joinable) "primary" else "ghost", enabled = joinable && joining == null, minWidth = 104.dp,
                    )
                    // Only channel names come from the list; the addresses are made here. A TV has no browser:
                    // the address there, to be typed elsewhere
                    r.twitch.take(3).forEach { login ->
                        if (tv) Text("twitch.tv/$login", color = Ct.textSoft, maxLines = 1, overflow = TextOverflow.Ellipsis,
                            modifier = Modifier.widthIn(max = 180.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.Bold))
                        else PillButton(if (r.twitch.size > 1) "Watch $login" else "Watch on Twitch", kind = "ghost", minWidth = 104.dp,
                            onClick = { openLink(context, "https://www.twitch.tv/$login") })
                    }
                    if (!r.compatible) Text("Needs another version of the app", color = Ct.textDim, modifier = Modifier.widthIn(max = 160.dp),
                        style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp), textAlign = androidx.compose.ui.text.style.TextAlign.End)
                }
            }
            if (narrow) {
                Row(verticalAlignment = Alignment.Top, content = about)
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.weight(1f)) { people() }
                    buttons()
                }
            } else Row(verticalAlignment = Alignment.CenterVertically) {
                about()
                Spacer(Modifier.width(14.dp))
                Box(Modifier.width(104.dp), contentAlignment = Alignment.CenterEnd) { people() }
                Spacer(Modifier.width(14.dp))
                buttons()
            }
            if (here) WaitingInCard(joining!!, r.host, onCancel)
        }
    }
}

/** The game now (from the list), else its cover, else its first letter on the brand's gradient; the live one wider with its tag. */
@Composable
private fun RoomTile(r: PublicRoom) {
    var live by remember(r.picture) { mutableStateOf(false) }
    var cover by remember(r.cover) { mutableStateOf(false) }
    val shape = RoundedCornerShape(14.dp)
    Box(Modifier.size(width = if (live) 121.dp else 68.dp, height = 68.dp).clip(shape), contentAlignment = Alignment.Center) {
        if (!live) LetterTile(r.game.ifBlank { r.title }, 68.dp)
        if (!live && r.cover.isNotEmpty()) NetImage(r.cover + "?w=192", Modifier.fillMaxSize(), onReady = { cover = it })
        if (r.picture.isNotEmpty()) NetImage(r.picture, Modifier.fillMaxSize(), onReady = { live = it })
        if (live) {
            // Which game it is: its cover small in the corner
            if (r.cover.isNotEmpty()) NetImage(r.cover + "?w=192",
                Modifier.align(Alignment.TopEnd).padding(6.dp).size(26.dp).clip(RoundedCornerShape(8.dp)).border(1.5.dp, Color.White.copy(alpha = 0.75f), RoundedCornerShape(8.dp)))
            Row(Modifier.align(Alignment.BottomStart).padding(6.dp).clip(RoundedCornerShape(999.dp)).background(Color.Black.copy(alpha = 0.62f))
                .padding(horizontal = 7.dp, vertical = 2.dp), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(6.dp).clip(CircleShape).background(Ct.bad))
                Spacer(Modifier.width(4.dp))
                Text("Live", color = Color.White, style = TextStyle(fontFamily = Jakarta, fontSize = 10.sp, fontWeight = FontWeight.ExtraBold))
            }
        }
    }
}

/** Who is in: their pictures where they have one, else their initial; "3 / 5 players". */
@Composable
private fun RoomPeople(r: PublicRoom, alignEnd: Boolean) {
    Column(horizontalAlignment = if (alignEnd) Alignment.End else Alignment.Start) {
        val faces = r.initials.take(6)
        if (faces.isNotEmpty()) Box(Modifier.padding(bottom = 4.dp).height(24.dp).width((24 + 16 * (faces.size - 1)).dp)) {
            faces.forEachIndexed { i, initial ->
                Box(Modifier.offset(x = (16 * i).dp).size(24.dp).clip(CircleShape).background(androidx.compose.ui.graphics.Brush.linearGradient(listOf(Ct.brandFrom, Ct.brandTo))).border(2.dp, Ct.card, CircleShape),
                    contentAlignment = Alignment.Center) {
                    Text(initial, color = Color.White, style = TextStyle(fontFamily = Jakarta, fontSize = if (initial.length > 1) 9.sp else 11.sp, fontWeight = FontWeight.ExtraBold))
                    NetImage(r.faces.getOrElse(i) { "" }, Modifier.fillMaxSize())
                }
            }
        }
        Row(verticalAlignment = Alignment.Bottom) {
            Text("${r.players} / ${r.max}", color = if (r.full) Ct.bad.copy(alpha = 0.9f) else Ct.text,
                style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, fontWeight = FontWeight.ExtraBold))
            Text(" players", color = Ct.textDim, style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp))
        }
    }
}

/** In the card being joined: looking for the host, or waiting to be let in, and Cancel. */
@Composable
private fun WaitingInCard(j: JoinWait, host: String, onCancel: () -> Unit) {
    val c = Ct.wait
    Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(c.copy(alpha = 0.1f)).border(1.dp, c.copy(alpha = 0.45f), RoundedCornerShape(14.dp))
            .padding(start = 14.dp, end = 10.dp, top = 10.dp, bottom = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        DotPulse(Ct.wait)
        Spacer(Modifier.width(12.dp))
        Column(Modifier.weight(1f)) {
            Text(if (!j.waiting) j.looking else "Waiting for the host to let you in…", color = Color(0xFFFDE4A8),
                style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold))
            if (j.waiting && host.isNotBlank()) Text("$host sees your name. You can keep looking around meanwhile.", color = Ct.textSoft,
                modifier = Modifier.padding(top = 2.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp))
        }
        Spacer(Modifier.width(10.dp))
        PillButton("Cancel", onClick = onCancel, kind = "ghost", small = true)
    }
}

// ==================================================================== recent sessions

/**
 * Recent sessions, as the desktop's: whether each host shares now ("Open now", asked quietly at the
 * meeting point every 15 seconds while the page is seen, unless the meeting point is off), Join,
 * and Remove from this list.
 */
@Composable
internal fun RecentSessions(recent: List<Recent>, meet: Boolean, joining: JoinWait?, onJoin: (String) -> Unit, onForget: (String) -> Unit) {
    if (recent.isEmpty()) return
    /** By invite: 1 checking, 2 open now, 3 not open right now. */
    var status by remember { mutableStateOf<Map<String, Int>>(emptyMap()) }
    LaunchedEffect(recent, meet) {
        if (!meet) { status = emptyMap(); return@LaunchedEffect }
        while (true) {
            for (r in recent) {
                if (status[r.invite] == null) status = status + (r.invite to 1)
                val look = withContext(Dispatchers.IO) { runCatching { SettingsNative.recentLook(r.invite, SettingsNative.httpPoster) }.getOrDefault(0) }
                status = if (look == 0) status - r.invite else status + (r.invite to if (look == 1) 2 else 3)
            }
            delay(15_000)
        }
    }
    Column(Modifier.fillMaxWidth().padding(bottom = 18.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        PageHeading("Recent sessions")
        Text(
            "The sessions you joined. An invite stays the same until its host makes a new one, so you can join again here. “Open now” means the host is sharing it right now.",
            color = Ct.textDim, style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 18.sp),
        )
        recent.forEach { r -> RecentCard(r, status[r.invite] ?: 0, joining, onJoin, onForget) }
    }
}

@Composable
private fun RecentCard(r: Recent, status: Int, joining: JoinWait?, onJoin: (String) -> Unit, onForget: (String) -> Unit) {
    val here = joining != null && joining.invite == r.invite
    val shape = RoundedCornerShape(18.dp)
    val name = r.host.ifBlank { "A friend's session" }
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val narrow = maxWidth < 540.dp
        val about: @Composable androidx.compose.foundation.layout.RowScope.() -> Unit = {
            LetterTile(name, 56.dp)
            Spacer(Modifier.width(14.dp))
            Column(Modifier.weight(1f)) {
                Text(name, color = Ct.text, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    style = TextStyle(fontFamily = Jakarta, fontSize = 16.sp, fontWeight = FontWeight.ExtraBold))
                Text(joinedText(r.time), color = Ct.textSoft, maxLines = 1, modifier = Modifier.padding(top = 2.dp),
                    style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp))
                if (status > 0) Box(Modifier.padding(top = 6.dp)) {
                    Badge(when (status) { 2 -> "Open now"; 1 -> "Checking…"; else -> "Not open right now" },
                        when (status) { 2 -> BadgeTone.Good; 1 -> BadgeTone.Wait; else -> BadgeTone.Neutral }, dot = true)
                }
            }
        }
        val buttons: @Composable () -> Unit = {
            Row(verticalAlignment = Alignment.CenterVertically) {
                // Also when nobody is seen: a host without a meeting point is only found by trying
                PillButton(if (here) (if (joining!!.waiting) "Knocking…" else "Connecting…") else "Join",
                    onClick = { onJoin(r.invite) }, kind = if (status == 3) "ghost" else "primary", enabled = joining == null, minWidth = 104.dp)
                Spacer(Modifier.width(10.dp))
                CtIconButton("close", "Remove from this list", { if (!here) onForget(r.invite) }, size = 38.dp)
            }
        }
        Column(
            Modifier.fillMaxWidth().clip(shape).background(if (here) Color(0xFF1B1631) else Ct.card)
                .border(1.dp, if (here) Ct.wait.copy(alpha = 0.7f) else PageLine, shape).padding(12.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            if (narrow) {
                Row(verticalAlignment = Alignment.CenterVertically, content = about)
                Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.CenterEnd) { buttons() }
            } else Row(verticalAlignment = Alignment.CenterVertically) {
                about()
                Spacer(Modifier.width(14.dp))
                buttons()
            }
        }
    }
}

/** The tests' way to the Join page with rooms in it (the UI pictures): rooms as the desktop's pictures have them. */
object JoinTest {
    @Volatile var rooms = false

    fun demoRooms(): List<PublicRoom> {
        val now = System.currentTimeMillis() / 1000
        fun room(id: String, title: String, host: String, game: String, lang: String, players: Int, max: Int, policy: String, control: String,
            console: String, web: Boolean, minutes: Long, initials: List<String>, twitch: List<String> = emptyList(), supporter: Boolean = false,
            pad: PadLook? = null) =
            PublicRoom(id, title, host, game, lang, players, max, policy, control, console, "controltogether://demo-$id", supporter, web,
                now - minutes * 60, initials = initials, twitch = twitch, pad = pad)
        return listOf(
            room("a", "Late night boss practice", "Nova", "Hollow Crown", "en", 3, 5, "open", "all", "ps5", true, 42, listOf("N", "A", "M"),
                twitch = listOf("nova"), supporter = true, pad = PadLook.colour("PS5 (cosmic red)", "", "ds")),
            room("b", "Couch co-op on a Sunday", "Lena", "Wild Grove", "de", 3, 5, "watch", "turns", "xbox", true, 18, listOf("L", "J", "A"),
                pad = PadLook.colour("PS5 (starlight blue)", "Xbox (electric volt)", "xb")),
            room("c", "Speedrun practice", "Ravi", "Neon Runner", "en", 2, 4, "ask", "each", "pc", false, 9, listOf("R", "O"),
                pad = PadLook.colour("PS5 (nova pink)", "PS4 (gold)", "ds4")),
            room("d", "First playthrough, be kind", "Kenji", "Astral Drift", "en", 2, 4, "ask", "host", "ps5", false, 7, listOf("K", "S")),
            room("e", "Story night, all welcome", "Mia", "Hollow Crown", "fr", 4, 4, "open", "all", "ps4", true, 64, listOf("M", "J", "P", "E")),
        )
    }
}
