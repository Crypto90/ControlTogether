// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.BitmapFactory
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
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
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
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
import net.gamernova.controltogether.PublicRoom
import net.gamernova.controltogether.Recent
import net.gamernova.controltogether.Rooms
import net.gamernova.controltogether.SettingsNative

private val small = PaddingValues(horizontal = 14.dp, vertical = 8.dp)

/** Pictures from the list and from Sony's image server, kept while the app runs. */
private object RoomImages {
    private val cache = android.util.LruCache<String, ImageBitmap>(96)

    suspend fun load(url: String): ImageBitmap? {
        cache.get(url)?.let { return it }
        val image = withContext(Dispatchers.IO) {
            Rooms.picture(url)?.let { b -> runCatching { BitmapFactory.decodeByteArray(b, 0, b.size)?.asImageBitmap() }.getOrNull() }
        } ?: return null
        cache.put(url, image)
        return image
    }
}

@Composable
private fun NetImage(url: String, modifier: Modifier = Modifier) {
    if (url.isEmpty()) return
    val image by produceState<ImageBitmap?>(null, url) { value = RoomImages.load(url) }
    image?.let { Image(it, contentDescription = null, contentScale = ContentScale.Crop, modifier = modifier) }
}

/** What the list shows: every filter and the order, as the desktop's Join page. */
private class RoomFilters {
    var search by mutableStateOf("")
    var language by mutableStateOf("")
    var system by mutableStateOf("")
    /** 0 most players, 1 most free places, 2 newest, 3 open longest */
    var sort by mutableIntStateOf(0)
    var hideFull by mutableStateOf(false)
    var openOnly by mutableStateOf(false)
    var twitchOnly by mutableStateOf(false)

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

private fun consoleName(kind: String) = when (kind) { "ps5" -> "PS5"; "ps4" -> "PS4"; "pc" -> "PC"; "xbox" -> "Xbox"; else -> "" }
private fun languageName(code: String) = RoomLanguages.firstOrNull { it.first == code }?.second ?: code.uppercase()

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

/**
 * Public rooms, as the desktop's Join page: each with a picture of the game now (or its cover), who
 * plays, how they play and who gets in; search, the language and console, the order, hiding full
 * rooms and rooms that ask, only rooms on Twitch; Join, and Watch on Twitch. The list from the
 * settings (one's own, or off), read again as often as it asks while it is seen.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun PublicRoomsSection(tv: Boolean, onJoin: (PublicRoom) -> Unit) {
    val context = LocalContext.current
    val options = remember { Options(context) }
    val filters = remember { RoomFilters() }
    var all by remember { mutableStateOf<List<PublicRoom>?>(null) }
    var error by remember { mutableStateOf("") }
    var off by remember { mutableStateOf(false) }
    var loading by remember { mutableStateOf(false) }
    var updatedAt by remember { mutableLongStateOf(0L) }
    var now by remember { mutableLongStateOf(System.currentTimeMillis()) }
    var refreshes by remember { mutableIntStateOf(0) }

    LaunchedEffect(refreshes) {
        while (true) {
            val base = options.roomsUrl
            when {
                base == null -> { off = false; all = emptyList(); error = "The address of the public rooms is not valid." }
                base.isEmpty() -> { off = true; all = emptyList(); error = "" }
                else -> {
                    off = false
                    loading = true
                    val result = withContext(Dispatchers.IO) { runCatching { Rooms.list(base) } }
                    loading = false
                    result.onSuccess { all = it; error = ""; updatedAt = System.currentTimeMillis() }
                        .onFailure { error = "The list of public rooms could not be read: ${it.message ?: "no answer"}" }
                }
            }
            now = System.currentTimeMillis()
            delay(Rooms.pollMs)
        }
    }

    val rooms = all.orEmpty()
    val shown = filters.shown(rooms)
    Column(Modifier.fillMaxWidth()) {
        SectionTitle("Public rooms") {
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (rooms.isNotEmpty()) Text(
                    if (shown.size == rooms.size) (if (rooms.size == 1) "1 room" else "${rooms.size} rooms") else "${shown.size} of ${rooms.size}",
                    style = MaterialTheme.typography.labelMedium, color = Ct.textDim, modifier = Modifier.padding(end = 10.dp),
                )
                CtButton(if (loading) "Loading…" else "Refresh", primary = false, enabled = !loading && !off, onClick = { refreshes++ },
                    padding = PaddingValues(horizontal = 14.dp, vertical = 7.dp))
            }
        }
        Text(
            "Sessions their hosts want to be found. Join one like with an invite: you connect to the host directly. " +
                "Some rooms ask to join first; in others you join as a viewer or join and play.",
            style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(bottom = 10.dp),
        )
        if (updatedAt > 0 && !off) {
            val minutes = ((now - updatedAt) / 60000).toInt()
            Text(if (minutes < 1) "Updated just now" else if (minutes == 1) "Updated 1 min ago" else "Updated $minutes min ago",
                style = MaterialTheme.typography.labelSmall, color = Ct.textDim, modifier = Modifier.padding(bottom = 8.dp))
        }
        if (!off && rooms.isNotEmpty()) Filters(filters, tv)
        when {
            off -> Text("Public rooms are switched off in the settings (Network & invites).", style = MaterialTheme.typography.bodyMedium)
            all == null && loading -> Box(Modifier.fillMaxWidth().padding(24.dp), contentAlignment = Alignment.Center) { CircularProgressIndicator(color = Ct.focus) }
            error.isNotEmpty() -> Text(error, style = MaterialTheme.typography.bodyMedium)
            rooms.isEmpty() -> Text("No public rooms right now. Host one yourself: choose Public when you share.", style = MaterialTheme.typography.bodyMedium)
            shown.isEmpty() -> Text("No room matches. Try other words, another language, or show all rooms.", style = MaterialTheme.typography.bodyMedium)
        }
        shown.forEach { r -> RoomCard(r, now, onJoin = { onJoin(r) }) }
        val hidden = rooms.size - shown.size
        if (hidden > 0) ButtonRow(Modifier.padding(top = 4.dp)) {
            CtButton(if (hidden == 1) "1 room hidden by your filters · show all" else "$hidden rooms hidden by your filters · show all",
                primary = false, onClick = { filters.clear() }, padding = small)
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Filters(f: RoomFilters, tv: Boolean) {
    OutlinedTextField(
        value = f.search,
        onValueChange = { f.search = it },
        singleLine = true,
        placeholder = { Text("Title, game or host", color = Ct.textDim) },
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
        colors = OutlinedTextFieldDefaults.colors(
            focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
            focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
            cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
        ),
        textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
        modifier = Modifier.fillMaxWidth(),
    )
    FlowRow(Modifier.padding(top = 8.dp, bottom = 12.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Menu(if (f.language.isEmpty()) "All languages" else languageName(f.language), f.language.isNotEmpty(),
            listOf("" to "All languages") + RoomLanguages) { f.language = it }
        Menu(if (f.system.isEmpty()) "All consoles" else consoleName(f.system), f.system.isNotEmpty(),
            listOf("" to "All consoles", "ps5" to "PS5", "ps4" to "PS4", "pc" to "PC", "xbox" to "Xbox")) { f.system = it }
        val orders = listOf("Most players", "Most free places", "Newest", "Open longest")
        Menu(orders[f.sort], false, orders.mapIndexed { i, s -> i.toString() to s }) { f.sort = it.toInt() }
        CtButton("Hide full rooms", primary = f.hideFull, onClick = { f.hideFull = !f.hideFull }, padding = small)
        CtButton("Hide rooms that ask to join", primary = f.openOnly, onClick = { f.openOnly = !f.openOnly }, padding = small)
        CtButton("Only rooms streaming on Twitch", primary = f.twitchOnly, onClick = { f.twitchOnly = !f.twitchOnly }, padding = small)
    }
}

/** A choice of a few, as a button that opens them. */
@Composable
private fun Menu(label: String, chosen: Boolean, items: List<Pair<String, String>>, onPick: (String) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        CtButton("$label ▾", primary = chosen, onClick = { open = true }, padding = small)
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            items.forEach { (key, text) -> DropdownMenuItem(text = { Text(text) }, onClick = { onPick(key); open = false }) }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun RoomCard(r: PublicRoom, now: Long, onJoin: () -> Unit) {
    val uri = LocalUriHandler.current
    CtCard(Modifier.padding(bottom = 10.dp)) {
        Row(verticalAlignment = Alignment.Top) {
            // The game as it is now, from the list; else its cover; else its first letter
            Box(Modifier.size(width = 112.dp, height = 72.dp).clip(RoundedCornerShape(14.dp)).background(Ct.raised).border(1.dp, Ct.line, RoundedCornerShape(14.dp)),
                contentAlignment = Alignment.Center) {
                Text((r.game.ifBlank { r.title }.trim().firstOrNull()?.uppercase() ?: "?"), style = MaterialTheme.typography.headlineSmall, color = Color.White)
                val live = r.picture.isNotEmpty()
                NetImage(if (live) r.picture else if (r.cover.isNotEmpty()) r.cover + "?w=192" else "", Modifier.fillMaxSize())
                if (live) {
                    if (r.cover.isNotEmpty()) NetImage(r.cover + "?w=192",
                        Modifier.align(Alignment.TopEnd).padding(5.dp).size(24.dp).clip(RoundedCornerShape(7.dp)).border(1.5.dp, Color.White.copy(alpha = 0.75f), RoundedCornerShape(7.dp)))
                    Row(Modifier.align(Alignment.BottomStart).padding(5.dp).clip(RoundedCornerShape(999.dp)).background(Color.Black.copy(alpha = 0.62f))
                        .padding(horizontal = 6.dp, vertical = 2.dp), verticalAlignment = Alignment.CenterVertically) {
                        Box(Modifier.size(6.dp).clip(CircleShape).background(Ct.bad))
                        Spacer(Modifier.width(4.dp))
                        Text("Live", style = MaterialTheme.typography.labelSmall, color = Color.White, fontWeight = FontWeight.ExtraBold)
                    }
                }
            }
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(r.title.ifBlank { "${r.host}'s room" }, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f, fill = false))
                    // Hosted by a supporter of the project
                    if (r.supporter) Text(" ♥", color = Ct.brandTo, style = MaterialTheme.typography.titleSmall)
                }
                Text(if (r.game.isNotBlank()) "${r.host} plays ${r.game}" else "Hosted by ${r.host}",
                    style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                FlowRow(Modifier.padding(top = 6.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    if (r.console.isNotEmpty()) Pill(consoleName(r.console), Ct.headingSoft)
                    if (r.lang.isNotEmpty()) Pill(languageName(r.lang), Ct.headingSoft)
                    if (r.twitch.isNotEmpty()) Pill(if (r.twitch.size > 1) "${r.twitch.size} on Twitch" else "On Twitch", Color(0xFFB58CFF))
                    Pill(when (r.control) { "turns" -> "One at a time"; "host" -> "Only me"; "each" -> "Each their own"; else -> "Together" }, Ct.focus)
                    Pill(when (r.policy) { "ask" -> "Ask to join"; "watch" -> "Join as viewers"; else -> "Join and play" },
                        if (r.policy == "open") Ct.good else Ct.wait)
                    if (r.web) Pill("Browsers welcome", Ct.headingSoft)
                }
                // Who plays: their pictures where they have one, else their initial
                Row(Modifier.padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                    r.initials.take(8).forEachIndexed { i, initial ->
                        Box(Modifier.offset(x = (-6 * i).dp).size(24.dp).clip(CircleShape).background(Ct.raised).border(1.5.dp, Ct.card, CircleShape),
                            contentAlignment = Alignment.Center) {
                            Text(initial, style = MaterialTheme.typography.labelSmall, color = Color.White)
                            NetImage(r.faces.getOrElse(i) { "" }, Modifier.fillMaxSize())
                        }
                    }
                    Text("${r.players}/${r.max} players", style = MaterialTheme.typography.labelMedium, color = Ct.textSoft,
                        modifier = Modifier.offset(x = (-6 * (r.initials.take(8).size - 1).coerceAtLeast(0) + 6).dp))
                }
                openFor(r.since, now).takeIf { it.isNotEmpty() }?.let {
                    Text(it, style = MaterialTheme.typography.labelSmall, color = Ct.textDim, modifier = Modifier.padding(top = 4.dp))
                }
            }
        }
        ButtonRow(Modifier.padding(top = 10.dp)) {
            val joinable = r.compatible && !r.full
            CtButton(if (r.full) "Full" else "Join", primary = joinable, enabled = joinable, onClick = onJoin, padding = PaddingValues(horizontal = 18.dp, vertical = 9.dp))
            // Only channel names come from the list; the addresses are made here
            r.twitch.take(3).forEach { login ->
                CtButton(if (r.twitch.size > 1) "Watch $login" else "Watch on Twitch", primary = false,
                    onClick = { runCatching { uri.openUri("https://www.twitch.tv/$login") } }, padding = small)
            }
        }
        if (!r.compatible) Text("Needs another version of the app", style = MaterialTheme.typography.bodySmall, color = Ct.textDim,
            modifier = Modifier.padding(top = 6.dp))
    }
}

// ==================================================================== recent sessions

/**
 * Recent sessions, as the desktop's: whether each host shares now ("Open now", asked quietly at the
 * meeting point every 15 seconds while the start page is seen, unless the meeting point is off),
 * Join, and Remove from this list.
 */
@Composable
fun RecentSessions(recent: List<Recent>, meet: Boolean, onJoin: (String) -> Unit, onForget: (String) -> Unit) {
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
    Column(Modifier.fillMaxWidth()) {
        SectionTitle("Recent sessions")
        Text(
            "The sessions you joined. An invite stays the same until its host makes a new one, so you can join again here. “Open now” means the host is sharing it right now.",
            style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(bottom = 10.dp),
        )
        recent.forEach { r ->
            CtCard(Modifier.padding(bottom = 10.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text(r.host.ifBlank { "A friend's session" }, style = MaterialTheme.typography.titleSmall)
                        Text(joinedText(r.time), style = MaterialTheme.typography.bodySmall)
                        when (status[r.invite]) {
                            2 -> Pill("Open now", Ct.good, Modifier.padding(top = 6.dp))
                            1 -> Pill("Checking…", Ct.wait, Modifier.padding(top = 6.dp))
                            3 -> Pill("Not open right now", Ct.textDim, Modifier.padding(top = 6.dp))
                            else -> {}
                        }
                    }
                }
                ButtonRow(Modifier.padding(top = 10.dp)) {
                    CtButton("Join", primary = status[r.invite] != 3, onClick = { onJoin(r.invite) }, padding = PaddingValues(horizontal = 18.dp, vertical = 9.dp))
                    CtButton("✕", primary = false, onClick = { onForget(r.invite) }, padding = small,
                        modifier = Modifier.semantics { contentDescription = "Remove from this list" })
                }
            }
        }
    }
}
