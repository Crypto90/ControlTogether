// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathFillType
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.FoundConsole
import net.gamernova.controltogether.FoundGameComputer
import net.gamernova.controltogether.MyConsole
import net.gamernova.controltogether.MyGameComputer
import net.gamernova.controltogether.PsnAway

/** One card of Your consoles: its drawing, name, state at a glance, how it is reached, what it does. */
private class Entry(
    val key: String,
    val art: String,
    val light: String,
    val seen: Boolean,
    val glow: Color,
    val title: String,
    val chips: List<Pair<String, Color>>,
    val line: String,
    val main: Pair<String, () -> Unit>?,
    /** Play itself (the light button), else the quiet one (Wake up & play, Register, Pair). */
    val mainIsPlay: Boolean,
    val more: List<Pair<String, () -> Unit>>,
)

/** "No console yet" among the cards. */
private val EMPTY = Entry("", "", "", false, Color.Unspecified, "", emptyList(), "", null, false, emptyList())

/**
 * Your consoles on a TV or a tablet, as the desktop's start page: the PS5s and PS4s, the game
 * computers and this device as cards side by side; Add console (by its address, and PSN away from
 * home) opens over the page. On a phone (narrow) one card under the other, each with its buttons
 * under it.
 */
@Composable
fun ConsoleGrid(
    mine: List<MyConsole>,
    found: Map<String, FoundConsole>,
    onPlay: (MyConsole) -> Unit,
    onWake: (MyConsole) -> Unit,
    onRegister: (FoundConsole) -> Unit,
    onAddress: (String) -> Unit,
    onPlayAway: (MyConsole) -> Unit,
    hidden: List<net.gamernova.controltogether.OwnSettings.Hidden>,
    onHide: (FoundConsole) -> Unit,
    onPin: (MyConsole) -> Unit,
    computers: List<MyGameComputer>,
    foundComputers: Map<String, FoundGameComputer>,
    onPlayComputer: (MyGameComputer) -> Unit,
    onPair: (FoundGameComputer) -> Unit,
    onForgetComputer: (MyGameComputer) -> Unit,
    wakes: (MyGameComputer) -> Boolean,
    onUpdate: (MyGameComputer) -> Unit,
    onShares: (MyGameComputer) -> Unit,
    onShareDevice: () -> Unit,
    tv: Boolean,
    /** A phone: one card under the other, each with its buttons under it. */
    narrow: Boolean = false,
    /** Add console: its page opens over the start page (AddConsoleSheet, from HomeWide). */
    onAdd: () -> Unit = {},
    /** Cards side by side: two from 1100 dp, as the desktop's. */
    columns: Int = 2,
) {
    val away = PsnAway.get(LocalContext.current)
    LaunchedEffect(away.signedIn) { away.update() }
    var hiding by remember { mutableStateOf<FoundConsole?>(null) }
    var forgetting by remember { mutableStateOf<MyGameComputer?>(null) }
    val hide = net.gamernova.controltogether.Streamer.on
    val ps = Color(0xFF7C5CFF)
    val pc = Color(0xFF00A7FF)

    val entries = buildList {
        mine.forEach { c ->
            val seen = found.values.firstOrNull { it.id == c.id && c.id.isNotEmpty() } ?: found[c.host]
            val reachable = seen == null && away.duidFor(c) != null
            val resting = seen?.state == "standby"
            val state = when {
                seen?.state == "ready" -> "On" to Ct.good
                resting -> "Rest mode" to Ct.wait
                reachable -> "Through PSN" to Ct.headingSoft
                else -> "Not seen here" to Ct.textDim
            }
            add(Entry(
                key = "c" + c.id + c.host, art = if (c.ps5) "console-ps5" else "console-ps4",
                light = if (resting) "standby" else "on", seen = seen != null || reachable, glow = ps,
                title = c.name.ifBlank { if (c.ps5) "PS5" else "PS4" },
                chips = listOfNotNull(state, seen?.running?.takeIf { it.isNotBlank() }?.let { it to Color.Unspecified }, "Registered" to Ct.heading),
                line = listOf(if (hide) "address hidden" else c.host, if (seen != null) "on this network" else if (reachable) "away from home" else "").filter { it.isNotEmpty() }.joinToString("  ·  "),
                main = when {
                    reachable -> "Play via PSN" to { onPlayAway(c) }
                    resting -> "Wake up & play" to { onPlay(c) }
                    else -> "Play" to { onPlay(c) }
                },
                mainIsPlay = !resting,
                more = listOfNotNull(
                    if (seen == null) ("Wake" to { onWake(c) }) else null,
                    if (reachable) ("Play here" to { onPlay(c) }) else null,
                    "PIN" to { onPin(c) },
                ),
            ))
        }
        found.values.filter { f -> mine.none { (it.id.isNotEmpty() && it.id == f.id) || it.host == f.host } }
            .filter { f -> hidden.none { it.id == f.id.ifEmpty { f.host } } }.forEach { f ->
                val auto = away.registerDuid(f) != null
                add(Entry(
                    key = "f" + f.id + f.host, art = if (f.ps5) "console-ps5" else "console-ps4",
                    light = if (f.state == "standby") "standby" else "on", seen = true, glow = ps,
                    title = f.name.ifBlank { if (f.ps5) "PS5" else "PS4" },
                    chips = listOf(if (auto) "Registers by itself" to Ct.good else "Not registered yet" to Ct.textDim),
                    line = listOf(if (hide) "address hidden" else f.host, "on this network").joinToString("  ·  "),
                    main = "Register" to { onRegister(f) }, mainIsPlay = false,
                    more = listOf("Hide" to { hiding = f }),
                ))
            }
        computers.forEach { g ->
            val seen = foundComputers[g.id]
            val asleep = seen == null && wakes(g)
            val outdated = seen != null && olderThanApp(seen.version)
            val state = when {
                asleep -> "Asleep" to Ct.wait
                seen == null -> "Not found" to Ct.textDim
                seen.busy -> (if (seen.busyWith.isNotBlank()) "${seen.busyWith} plays" else "In use") to Ct.wait
                else -> "Ready" to Ct.good
            }
            add(Entry(
                key = "g" + g.id, art = "gc-" + g.kind.ifBlank { "tower" },
                light = if (seen == null) "off" else if (seen.busy) "standby" else "on", seen = seen != null || asleep, glow = pc,
                title = g.name.ifBlank { "Game computer" },
                chips = listOfNotNull(state, seen?.game?.takeIf { it.isNotBlank() }?.let { it to Color.Unspecified },
                    if (outdated) "Update available" to Ct.headingSoft else "Paired" to Ct.heading),
                line = listOf("Game computer", if (hide) "address hidden" else g.address).joinToString("  ·  "),
                main = (if (asleep) "Wake up & play" else "Play") to { onPlayComputer(g) }, mainIsPlay = !asleep,
                more = listOfNotNull(
                    if (outdated) ("Update" to { onUpdate(g) }) else null,
                    "What it shares…" to { onShares(g) },
                    "Forget" to { forgetting = g },
                ),
            ))
        }
        foundComputers.values.filter { f -> computers.none { it.id == f.id } }.forEach { f ->
            add(Entry(
                key = "p" + f.id, art = "gc-" + f.kind.ifBlank { "tower" }, light = if (f.busy) "standby" else "on", seen = true, glow = pc,
                title = f.name.ifBlank { "Game computer" }, chips = listOf("Not paired yet" to Ct.textDim),
                line = listOf("Game computer", if (hide) "address hidden" else f.address).joinToString("  ·  "),
                main = "Pair" to { onPair(f) }, mainIsPlay = false, more = emptyList(),
            ))
        }
    }

    Column(Modifier.fillMaxWidth()) {
        Row(Modifier.fillMaxWidth().padding(bottom = 16.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("Your consoles", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.ExtraBold)
            val count = mine.size + computers.size
            if (count > 0) {
                Spacer(Modifier.size(10.dp))
                Box(Modifier.clip(RoundedCornerShape(999.dp)).background(Ct.raised).padding(horizontal = 10.dp, vertical = 3.dp)) {
                    Text("$count", style = MaterialTheme.typography.labelMedium)
                }
            }
            Spacer(Modifier.weight(1f))
            // As the desktop's: the app looks for consoles on this network while the start page is open
            if (!narrow) {
                Searching()
                Spacer(Modifier.size(10.dp))
            }
            CtButton(if (narrow) "Add" else "Add console", primary = false, onClick = onAdd, icon = "plus",
                padding = PaddingValues(horizontal = if (narrow) 14.dp else 18.dp, vertical = if (narrow) 8.dp else 10.dp))
        }
        if (narrow) Box(Modifier.padding(bottom = 12.dp)) { Searching() }
        // The cards, two side by side: the consoles and computers, "no console yet", this device
        val cards: List<Entry?> = entries + listOfNotNull(if (entries.isEmpty()) EMPTY else null) + listOf(null)
        val perRow = if (narrow) 1 else columns
        cards.chunked(perRow).forEach { pair ->
            Row(Modifier.fillMaxWidth().then(if (perRow == 1) Modifier else Modifier.height(IntrinsicSize.Min)).padding(bottom = if (narrow) 12.dp else 20.dp),
                horizontalArrangement = Arrangement.spacedBy(20.dp)) {
                pair.forEach { e ->
                    val m = Modifier.weight(1f).fillMaxHeight()
                    when {
                        e == null -> DeviceCard(tv, narrow, m, onShareDevice)
                        e === EMPTY -> EmptyCard(narrow, m, onAdd)
                        else -> ConsoleCard(e, narrow, m)
                    }
                }
                if (pair.size < perRow) Spacer(Modifier.weight(1f))
            }
        }
    }
    hiding?.let { f ->
        OwnQuestion("Hide this console?", "You can show it again under Settings › Your consoles › Hidden from the start page.", "Hide",
            onYes = { hiding = null; onHide(f) }, onNo = { hiding = null })
    }
    forgetting?.let { g ->
        OwnQuestion("Forget ${g.name.ifBlank { "the game computer" }}?", "To play on it again, pair it again with the PIN it shows.", "Forget",
            onYes = { forgetting = null; onForgetComputer(g) }, onNo = { forgetting = null }, danger = true)
    }
}

/**
 * Add console, over the start page (not inside the scrolling page, where a page that scrolls itself
 * cannot be): by its address, and PSN away from home.
 */
@Composable
fun AddConsoleSheet(mine: List<MyConsole>, onAddress: (String) -> Unit, onClose: () -> Unit) {
    HomeSheet("Add console", onClose = onClose) {
        Text(
            "A PS5 or PS4 on this network shows up by itself, resting or switched off with Remote Play allowed too. " +
                "Not showing up? Look for it at its address. Registered here, it plays from anywhere through PSN.",
            style = MaterialTheme.typography.bodyMedium,
        )
        AddConsoleParts(mine) { onAddress(it); onClose() }
    }
}

@Composable
private fun ConsoleCard(e: Entry, narrow: Boolean, modifier: Modifier) {
    val mainButton: (@Composable () -> Unit)? = e.main?.let { (text, go) ->
        @Composable {
            if (e.mainIsPlay) LightButton(text, go)
            else CtButton(text, primary = false, onClick = go, icon = if (text.startsWith("Wake")) "power" else null,
                padding = PaddingValues(horizontal = 20.dp, vertical = 12.dp))
        }
    }
    CardFrame(modifier, narrow, main = mainButton, more = {
        e.more.forEach { (text, go) ->
            CtButton(text, primary = false, onClick = go, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }) {
        ArtTile(e.glow, narrow, Modifier.alpha(if (e.seen) 1f else 0.45f)) { m -> ConsoleArt(e.art, e.light, m) }
        Spacer(Modifier.size(if (narrow) 12.dp else 18.dp))
        Column(Modifier.weight(1f)) {
            Text(e.title, style = MaterialTheme.typography.titleMedium, fontSize = if (narrow) 18.sp else 20.sp, fontWeight = FontWeight.ExtraBold,
                maxLines = 1, overflow = TextOverflow.Ellipsis)
            Row(Modifier.padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                e.chips.take(if (narrow) 2 else 3).forEach { (text, dot) -> Chip(text, dot) }
            }
            Text(e.line, style = MaterialTheme.typography.bodyMedium, color = Ct.textDim, maxLines = 1, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(top = 8.dp))
        }
    }
}

/** This device: its own screen and sound shared with friends, as a card beside one's consoles. */
@Composable
private fun DeviceCard(tv: Boolean, narrow: Boolean, modifier: Modifier, onShare: () -> Unit) {
    CardFrame(modifier, narrow, main = {
        CtButton("Share", primary = false, onClick = onShare, padding = PaddingValues(horizontal = 20.dp, vertical = 12.dp))
    }) {
        ArtTile(Color(0xFF00A7FF), narrow) { m -> DeviceArt(tv, m) }
        Spacer(Modifier.size(if (narrow) 12.dp else 18.dp))
        Column(Modifier.weight(1f)) {
            Text("This device", style = MaterialTheme.typography.titleMedium, fontSize = if (narrow) 18.sp else 20.sp, fontWeight = FontWeight.ExtraBold)
            Text("Share its screen and sound: friends watch what you play here and talk with you, in the app or a web browser.",
                style = MaterialTheme.typography.bodyMedium, color = Ct.textDim, modifier = Modifier.padding(top = 6.dp))
        }
    }
}

/** No console yet: what shows up by itself, and Add console. */
@Composable
private fun EmptyCard(narrow: Boolean, modifier: Modifier, onAdd: () -> Unit) {
    CardFrame(modifier, narrow, main = {
        CtButton("Add console", primary = false, onClick = onAdd, padding = PaddingValues(horizontal = 20.dp, vertical = 12.dp))
    }) {
        Column(Modifier.weight(1f)) {
            Text("No console yet", style = MaterialTheme.typography.titleMedium, fontSize = if (narrow) 18.sp else 20.sp, fontWeight = FontWeight.ExtraBold)
            Text("Looking on this network… A PS5 or PS4 resting or switched off with Remote Play allowed shows up here too, " +
                "and a game computer running ControlTogether's host service.",
                style = MaterialTheme.typography.bodyMedium, color = Ct.textDim, modifier = Modifier.padding(top = 6.dp))
        }
    }
}

/**
 * A card of Your consoles: what it is in a row, its buttons on the right (as the desktop's), or
 * under it on a phone.
 */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun CardFrame(
    modifier: Modifier,
    narrow: Boolean,
    main: (@Composable () -> Unit)?,
    more: @Composable () -> Unit = {},
    content: @Composable androidx.compose.foundation.layout.RowScope.() -> Unit,
) {
    val shape = RoundedCornerShape(22.dp)
    val frame = modifier.clip(shape).background(Ct.card).border(1.dp, Ct.line, shape)
    if (narrow) {
        Column(frame.padding(16.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, content = content)
            androidx.compose.foundation.layout.FlowRow(
                Modifier.padding(top = 12.dp),
                horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                main?.invoke()
                more()
            }
        }
        return
    }
    Row(frame.padding(horizontal = 20.dp, vertical = 18.dp), verticalAlignment = Alignment.CenterVertically) {
        content()
        Spacer(Modifier.size(12.dp))
        // The main button on top, the others in a row under it
        Column(horizontalAlignment = Alignment.End, verticalArrangement = Arrangement.spacedBy(8.dp)) {
            main?.invoke()
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) { more() }
        }
    }
}

/** As the desktop's: the app looks for consoles on this network while the start page is open. */
@Composable
private fun Searching() {
    Row(
        Modifier.clip(RoundedCornerShape(999.dp)).background(Ct.good.copy(alpha = 0.1f))
            .border(1.dp, Ct.good.copy(alpha = 0.35f), RoundedCornerShape(999.dp)).padding(horizontal = 14.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(8.dp).clip(CircleShape).background(Ct.good))
        Spacer(Modifier.size(8.dp))
        Text("Searching this network", style = MaterialTheme.typography.labelLarge, color = Ct.good, fontSize = 14.sp)
    }
}

/** The drawing on its soft glow, as the desktop's card. */
@Composable
private fun ArtTile(glow: Color, narrow: Boolean, modifier: Modifier = Modifier, art: @Composable (Modifier) -> Unit) {
    Box(modifier.width(if (narrow) 96.dp else 128.dp).height(if (narrow) 78.dp else 104.dp), contentAlignment = Alignment.Center) {
        Canvas(Modifier.fillMaxSize()) {
            drawCircle(Brush.radialGradient(listOf(glow.copy(alpha = 0.32f), Color.Transparent), center = center, radius = size.height * 0.62f),
                radius = size.height * 0.62f)
        }
        art(Modifier.fillMaxSize().padding(horizontal = 8.dp, vertical = 14.dp))
    }
}

/** A state at a glance: a coloured dot and its words (no dot: the game it plays). */
@Composable
private fun Chip(text: String, dot: Color) {
    Row(
        Modifier.clip(RoundedCornerShape(999.dp)).background(if (dot == Color.Unspecified) Ct.raised else dot.copy(alpha = 0.12f))
            .padding(horizontal = 10.dp, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (dot != Color.Unspecified) {
            Box(Modifier.size(7.dp).clip(CircleShape).background(dot))
            Spacer(Modifier.size(6.dp))
        }
        Text(text, style = MaterialTheme.typography.labelMedium, color = if (dot == Color.Unspecified) Ct.text else dot,
            maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.widthIn(max = 180.dp))
    }
}

/** Play, as the desktop's light button. */
@Composable
private fun LightButton(text: String, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    Box(
        Modifier.remoteReturn().clip(shape).background(Color(0xFFF1EEFF))
            .border(if (focused) 3.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 26.dp, vertical = 12.dp),
        contentAlignment = Alignment.Center,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            CtIcon("play", Modifier.size(17.dp), color = Color(0xFF1B1340))
            Spacer(Modifier.size(9.dp))
            Text(text, style = MaterialTheme.typography.labelLarge, color = Color(0xFF1B1340), maxLines = 1)
        }
    }
}

/** A desktop drawing (ConsoleArt.kt): its light under its body, fitted into the space. */
@Composable
internal fun ConsoleArt(name: String, light: String, modifier: Modifier) {
    val art = CONSOLE_ART[name] ?: CONSOLE_ART.getValue("gc-tower")
    val paths = remember(name, light) {
        val l = art.lights[light] ?: art.lights["standby"] ?: art.lights["on"]
        val lightPath = l?.let { PathParser().parsePathString(it.first).toPath() }
        val body = PathParser().parsePathString(art.body).toPath().apply { if (art.evenOdd) fillType = PathFillType.EvenOdd }
        Triple(lightPath, l?.second?.let { Color(it) }, body)
    }
    Canvas(modifier) {
        val k = minOf(size.width / art.width, size.height / art.height)
        translate((size.width - art.width * k) / 2f, (size.height - art.height * k) / 2f) {
            withTransform({ scale(k, k, Offset.Zero) }) {
                val (lightPath, color, body) = paths
                if (lightPath != null && color != null) drawPath(lightPath, color)
                drawPath(body, Color.Black)
            }
        }
    }
}

/** This device, drawn as the others: a TV, else a tablet, its screen lit. */
@Composable
private fun DeviceArt(tv: Boolean, modifier: Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val bodyW = if (tv) w * 0.86f else w * 0.66f
        val bodyH = if (tv) h * 0.72f else h * 0.86f
        val left = (w - bodyW) / 2f
        val top = if (tv) h * 0.04f else (h - bodyH) / 2f
        drawRoundRect(Color(0xFF00A7FF), Offset(left + bodyW * 0.06f, top + bodyH * 0.08f), Size(bodyW * 0.88f, bodyH * 0.84f), CornerRadius(4f, 4f))
        val frame = androidx.compose.ui.graphics.Path().apply {
            addRoundRect(androidx.compose.ui.geometry.RoundRect(left, top, left + bodyW, top + bodyH, CornerRadius(bodyH * 0.08f)))
            addRoundRect(androidx.compose.ui.geometry.RoundRect(left + bodyW * 0.06f, top + bodyH * 0.08f, left + bodyW * 0.94f, top + bodyH * 0.92f, CornerRadius(4f)))
            fillType = PathFillType.EvenOdd
        }
        drawPath(frame, Color.Black)
        if (tv) {
            drawRect(Color.Black, Offset(w * 0.46f, top + bodyH), Size(w * 0.08f, h * 0.12f))
            drawRoundRect(Color.Black, Offset(w * 0.3f, top + bodyH + h * 0.11f), Size(w * 0.4f, h * 0.06f), CornerRadius(6f))
        }
    }
}

/**
 * What the Host page offers to share (HostPage.kt), as the desktop's Host page has them as cards:
 * one's consoles and game computers with their drawings and states, This device, Just talk. Start
 * plays the console or game computer (waking it first where it rests), shares this device, or starts
 * a session without a game.
 */
internal class HostSourceCard(
    /** Which one it is, kept while the page is open. */
    val key: String,
    val source: HostSource,
    val title: String,
    val line: String,
    val lineColor: Color,
    /** Its drawing on its glow, or an icon tile. */
    val art: @Composable () -> Unit,
    /** Rests or sleeps: Start wakes it ("Wake up & start"). */
    val wakes: Boolean = false,
    /** The room list's words for what it runs on: "ps5", "ps4", "pc" or "". */
    val kind: String = "",
    /** What it plays now and its title id (a PS5's or PS4's, for the game's picture in the list). */
    val running: String = "",
    val titleId: String = "",
    val enabled: Boolean = true,
)

/** The cards, as the desktop's consoleLine says each one's state; `playing`: only what plays now. */
@Composable
internal fun hostSourceCards(
    consoles: List<MyConsole>,
    found: Map<String, FoundConsole>,
    computers: List<MyGameComputer>,
    foundComputers: Map<String, FoundGameComputer>,
    wakes: (MyGameComputer) -> Boolean,
    tv: Boolean,
    playing: HostPlaying?,
): List<HostSourceCard> {
    val away = PsnAway.get(LocalContext.current)
    val ps = Color(0xFF7C5CFF)
    val pc = Color(0xFF00A7FF)
    val awake = Color(0xFF9FF0CC)
    val resting = Color(0xFFFBD98C)
    if (playing != null) {
        val art = if (playing.kind == "pc") "gc-" + playing.drawing.ifBlank { "tower" } else if (playing.kind == "ps4") "console-ps4" else "console-ps5"
        return listOf(HostSourceCard(
            "playing", HostSource.Playing, playing.name,
            if (playing.running.isNotBlank()) "Plays now · ${playing.running}" else "Plays now: Start shares it with these settings",
            awake, art = { HostArt(if (playing.kind == "pc") pc else ps) { m -> ConsoleArt(art, "on", m) } },
            kind = playing.kind, running = playing.running, titleId = playing.titleId,
        ))
    }
    return buildList {
        consoles.forEach { c ->
            val seen = found.values.firstOrNull { it.id == c.id && c.id.isNotEmpty() } ?: found[c.host]
            val psn = seen == null && away.duidFor(c) != null
            val rest = seen?.state == "standby"
            val ready = seen?.state == "ready"
            add(HostSourceCard(
                "c" + c.id + c.host, HostSource.Console(c, away = psn), c.name.ifBlank { if (c.ps5) "PS5" else "PS4" },
                when {
                    rest -> "Rest mode · woken up when you start"
                    ready && seen!!.running.isNotBlank() -> "On · running ${seen.running}"
                    ready -> "Ready."
                    psn -> "Over the internet (PSN)."
                    else -> "Not seen on this network"
                },
                if (rest) resting else if (ready) awake else Ct.textSoft,
                art = { HostArt(ps, dim = seen == null && !psn) { m -> ConsoleArt(if (c.ps5) "console-ps5" else "console-ps4", if (rest) "standby" else "on", m) } },
                wakes = rest, kind = if (c.ps5) "ps5" else "ps4", running = seen?.running.orEmpty(), titleId = seen?.titleId.orEmpty(),
            ))
        }
        computers.forEach { g ->
            val seen = foundComputers[g.id]
            val asleep = seen == null && wakes(g)
            add(HostSourceCard(
                "g" + g.id, HostSource.Computer(g), g.name.ifBlank { "Game computer" },
                when {
                    asleep -> "Game computer · asleep, woken up when you start"
                    seen == null -> "Game computer · not found right now"
                    seen.busy -> if (seen.busyWith.isNotBlank()) "${seen.busyWith} plays on it now" else "In use by another app"
                    seen.game.isNotBlank() -> "Game computer · running ${seen.game}"
                    else -> "Game computer · ready"
                },
                if (asleep) resting else if (seen != null && !seen.busy) awake else Ct.textSoft,
                art = { HostArt(pc, dim = seen == null && !asleep) { m -> ConsoleArt("gc-" + g.kind.ifBlank { "tower" }, if (seen == null) "off" else if (seen.busy) "standby" else "on", m) } },
                wakes = asleep, kind = "pc", running = seen?.game.orEmpty(),
            ))
        }
        add(HostSourceCard(
            "device", HostSource.Device, "This device",
            "Its own screen and sound: friends watch what you play here and talk with you", Ct.textSoft,
            art = { HostArt(pc) { m -> DeviceArt(tv, m) } },
        ))
        add(HostSourceCard(
            "talk", HostSource.Talk, "Just talk", "Voice, webcams and chat, no game: to meet before playing", Ct.textSoft,
            art = { Box(Modifier.width(56.dp).height(44.dp), contentAlignment = Alignment.Center) { IconTile("chat") } },
        ))
    }
}

/** A drawing on its soft glow, small, as the start page's cards have them. */
@Composable
private fun HostArt(glow: Color, dim: Boolean = false, art: @Composable (Modifier) -> Unit) {
    Box(Modifier.width(56.dp).height(44.dp).alpha(if (dim) 0.5f else 1f), contentAlignment = Alignment.Center) {
        Canvas(Modifier.fillMaxSize()) {
            drawCircle(Brush.radialGradient(listOf(glow.copy(alpha = 0.38f), Color.Transparent), center = center, radius = size.height * 0.7f),
                radius = size.height * 0.7f)
        }
        art(Modifier.fillMaxSize().padding(horizontal = 4.dp, vertical = 6.dp))
    }
}
