// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.res.Configuration
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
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
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathFillType
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.DpOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.FoundConsole
import net.gamernova.controltogether.FoundGameComputer
import net.gamernova.controltogether.GuestNative
import net.gamernova.controltogether.MyConsole
import net.gamernova.controltogether.MyGameComputer
import net.gamernova.controltogether.PlaySettings
import net.gamernova.controltogether.PsnAway
import net.gamernova.controltogether.notPaired
import net.gamernova.controltogether.notRegistered

/** The look of a card's main button, as the desktop's PageButton kinds. */
private enum class MainKind { Light, Ghost, Primary }

/** An entry of a card's "…" menu: its words, the controller's button that does it from the card (as the desktop's), what it does. */
private class MenuEntry(val text: String, val glyph: String? = null, val danger: Boolean = false, val go: () -> Unit)

/** One card of Your consoles: its drawing, name, state at a glance, how it is reached, what it does. */
private class Entry(
    val key: String,
    val art: String,
    val light: String,
    /** The light behind the drawing: purple when on, amber at rest or in use, faint otherwise (the desktop's). */
    val glow: Color,
    val dim: Boolean,
    val title: String,
    val badges: List<Badge>,
    val line: String,
    val main: Pair<String, () -> Unit>,
    val mainKind: MainKind,
    val mainIcon: String?,
    /** Its small buttons beside the "…": Update (a game computer older than the app), PIN (a registered console). */
    val update: (() -> Unit)? = null,
    val pin: (() -> Unit)? = null,
    val menu: List<MenuEntry> = emptyList(),
)

/** A small label for what something is, in the desktop's tones (controls/Badge.qml): with a dot for a state. */
private class Badge(val text: String, val tone: String, val dot: Boolean = true)

private val TONES = mapOf(
    "good" to Triple(Color(0x1F34D399), Color(0xFF9FF0CC), Color(0xFF34D399)),
    "wait" to Triple(Color(0x1FF5B942), Color(0xFFFBD98C), Color(0xFFF5B942)),
    "brand" to Triple(Color(0x248C52FF), Color(0xFFCDB6FF), Color(0xFFA77BFF)),
    "neutral" to Triple(Color(0x14FFFFFF), Color(0xFFE7E4FA), Color(0xFFE7E4FA)),
    "play" to Triple(Color(0x1C00F2FF), Color(0xFF9EF7FF), Color(0xFF00F2FF)),
    "bad" to Triple(Color(0x24F0466E), Color(0xFFFFC2D1), Color(0xFFF0466E)),
)

private val GLOW_ON = Color(140 / 255f, 82 / 255f, 1f, 0.45f)
private val GLOW_REST = Color(245 / 255f, 185 / 255f, 66 / 255f, 0.16f)
private val GLOW_OFF = Color(1f, 1f, 1f, 0.06f)

/** The desktop's names of a game computer's kinds (Main.qml's gameComputerKindName). */
private fun kindName(kind: String) = when (kind) {
    "steamdeck" -> "Steam Deck"
    "steammachine" -> "Steam Machine"
    "minipc" -> "Mini PC"
    "laptop" -> "Laptop"
    "macmini" -> "Mac"
    "macbook" -> "MacBook"
    "tower" -> "PC"
    else -> "Computer"
}

/** The tests' way in (intent extra page, mobile/android/scripts/ui-pictures.sh): a question of Your consoles open at once. */
object GridTest {
    @Volatile var page = ""
    fun take(): String = page.also { page = "" }
}

/**
 * Looking for consoles on this network, on or off, as the desktop's discovery (its pill on the start
 * page): kept for the next start.
 */
object NetworkSearch {
    private const val KEY = "search_off"
    var on by mutableStateOf(true)
        private set

    fun read(context: Context): Boolean {
        on = !context.getSharedPreferences("controltogether", Context.MODE_PRIVATE).getBoolean(KEY, false)
        return on
    }

    fun set(context: Context, value: Boolean) {
        on = value
        context.getSharedPreferences("controltogether", Context.MODE_PRIVATE).edit().putBoolean(KEY, !value).apply()
    }
}

/**
 * Your consoles, as the desktop's start page (MainView.qml): the PS5s and PS4s, the game computers and
 * this device as cards, one column, two from 1100; Add console (by its address, and PSN away from home)
 * opens over the page. A card lights up as a whole while the remote or the controller is on it, and a
 * tap anywhere on it does its main thing (Play, Wake up & play, Register, Pair); its PIN, Update and
 * "…" (Wake, What it shares…, Hide, Delete, Forget) beside it. On a phone (narrow) one card under the
 * other, each with its buttons under it. Under them the desktop's "While playing" strip.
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
    /** Delete a registered console (its card's "…", as Settings › Your consoles). */
    onDelete: ((MyConsole) -> Unit)? = null,
    /** Looking on this network switched on or off (NetworkSearch), as the desktop's pill. */
    onSearch: ((Boolean) -> Unit)? = null,
    /** "Try it with another device" (TryPage.kt), offered while there is no console yet; null where it cannot be tried now. */
    onTry: (() -> Unit)? = null,
) {
    val context = LocalContext.current
    val away = PsnAway.get(context)
    LaunchedEffect(away.signedIn) { away.update() }
    var hiding by remember { mutableStateOf<FoundConsole?>(null) }
    // The tests' way in (GridTest): the how-to, or Forget with a game computer made up for it
    val test = remember { GridTest.take() }
    var forgetting by remember { mutableStateOf(if (test == "forget") MyGameComputer("test", "192.0.2.1", "Steam Deck", "steamdeck", "") else null) }
    var deleting by remember { mutableStateOf<MyConsole?>(null) }
    var howTo by remember { mutableStateOf(test == "howto") }
    val hide = net.gamernova.controltogether.Streamer.on
    val searching = NetworkSearch.on
    // The tests' cards (GridTest "cards"): the desktop's picture's consoles, made up (a PS5 at rest, a PS4 playing, a Steam Deck)
    val demo = test == "cards"
    @Suppress("NAME_SHADOWING") val mine = if (demo) listOf(MyConsole("demo5", "192.168.1.20", "PS5 Living Room", true, "{}"),
        MyConsole("demo4", "192.168.1.27", "PS4 Bedroom", false, "{}")) else mine
    @Suppress("NAME_SHADOWING") val found = if (demo) mapOf(
        "192.168.1.20" to FoundConsole("192.168.1.20", "PS5 Living Room", true, 1000100, "standby", "demo5", "", ""),
        "192.168.1.27" to FoundConsole("192.168.1.27", "PS4 Bedroom", false, 1000, "ready", "demo4", "", "Hollow Crown"),
    ) else found
    @Suppress("NAME_SHADOWING") val computers = if (demo) listOf(MyGameComputer("demodeck", "192.168.1.31", "Steam Deck", "steamdeck", "")) else computers
    @Suppress("NAME_SHADOWING") val foundComputers = if (demo)
        mapOf("demodeck" to FoundGameComputer("demodeck", "192.168.1.31", "Steam Deck", "steamdeck", "linux", "", false, false)) else foundComputers

    val entries = buildList {
        mine.forEach { c ->
            val seen = found.values.firstOrNull { it.id == c.id && c.id.isNotEmpty() } ?: found[c.host]
            val reachable = seen == null && away.duidFor(c) != null
            val resting = seen?.state == "standby"
            val on = seen?.state == "ready"
            add(Entry(
                key = "c" + c.id + c.host, art = if (c.ps5) "console-ps5" else "console-ps4",
                light = if (resting) "standby" else "on",
                glow = if (on) GLOW_ON else if (resting) GLOW_REST else GLOW_OFF, dim = seen == null && !reachable,
                title = c.name.ifBlank { if (c.ps5) "PlayStation 5" else "PlayStation 4" },
                badges = listOfNotNull(
                    when {
                        on -> Badge("On", "good")
                        resting -> Badge("Rest mode", "wait")
                        reachable -> Badge("Through PSN", "play")
                        else -> Badge("Not seen here", "neutral")
                    },
                    seen?.running?.takeIf { it.isNotBlank() }?.let { Badge(it, "neutral", dot = false) },
                    Badge("Registered", "brand"),
                ),
                line = listOfNotNull(
                    if (hide) "Address hidden" else c.host,
                    if (seen != null) "on this network" else if (reachable) "away from home" else null,
                    c.id.takeIf { it.isNotEmpty() && !hide }?.let { "ID $it" },
                    seen?.titleId?.takeIf { it.isNotBlank() },
                ).joinToString("  ·  "),
                main = when {
                    reachable -> "Play via PSN" to { onPlayAway(c) }
                    resting -> "Wake up & play" to { onPlay(c) }
                    else -> "Play" to { onPlay(c) }
                },
                mainKind = if (resting) MainKind.Ghost else MainKind.Light,
                mainIcon = if (reachable) "globe" else if (resting) "power" else "play",
                pin = { onPin(c) },
                menu = listOfNotNull(
                    if (seen == null) MenuEntry("Wake", "pyramid") { onWake(c) } else null,
                    // Away from home PSN plays it; at its address too, where it can be reached
                    if (reachable) MenuEntry("Play here") { onPlay(c) } else null,
                    if (onDelete != null) MenuEntry("Delete", "box", danger = true) { deleting = c } else null,
                ),
            ))
        }
        notRegistered(found.values, mine, hidden).forEach { f ->
            val auto = away.registerDuid(f) != null
            add(Entry(
                key = "f" + f.id + f.host, art = if (f.ps5) "console-ps5" else "console-ps4",
                light = if (f.state == "standby") "standby" else "on",
                glow = if (f.state == "ready") GLOW_ON else if (f.state == "standby") GLOW_REST else GLOW_OFF, dim = false,
                title = f.name.ifBlank { if (f.ps5) "PlayStation 5" else "PlayStation 4" },
                badges = listOfNotNull(
                    if (f.state == "ready") Badge("On", "good") else if (f.state == "standby") Badge("Rest mode", "wait") else null,
                    if (auto) Badge("Automatic registration available", "play") else Badge("Not registered yet", "bad"),
                ),
                line = listOfNotNull(if (hide) "Address hidden" else f.host, "on this network",
                    f.id.takeIf { it.isNotEmpty() && !hide }?.let { "ID $it" }).joinToString("  ·  "),
                main = "Register" to { onRegister(f) }, mainKind = MainKind.Primary, mainIcon = null,
                menu = listOf(MenuEntry("Hide", "box") { hiding = f }),
            ))
        }
        computers.forEach { g ->
            val seen = foundComputers[g.id]
            val asleep = seen == null && wakes(g)
            val outdated = seen != null && olderThanApp(seen.version)
            add(Entry(
                key = "g" + g.id, art = "gc-" + g.kind.ifBlank { "tower" },
                light = if (seen == null) "off" else if (seen.busy) "standby" else "on",
                glow = if (seen != null && !seen.busy) GLOW_ON else if (seen?.busy == true || asleep) GLOW_REST else GLOW_OFF,
                dim = seen == null && !asleep,
                title = g.name.ifBlank { "Game computer" },
                badges = listOfNotNull(
                    when {
                        asleep -> Badge("Asleep", "wait")
                        seen == null -> Badge("Not found", "neutral")
                        seen.busy -> Badge(if (seen.busyWith.isNotBlank()) "${seen.busyWith} plays" else "In use", "wait")
                        else -> Badge("Ready", "good")
                    },
                    seen?.game?.takeIf { it.isNotBlank() }?.let { Badge(it, "neutral", dot = false) },
                    Badge("Paired", "brand"),
                    if (outdated) Badge("Update available", "wait") else null,
                ),
                line = listOf("${kindName(g.kind)} · game computer", if (hide) "Address hidden" else g.address).joinToString("  ·  "),
                main = (if (asleep) "Wake up & play" else "Play") to { onPlayComputer(g) },
                mainKind = if (asleep) MainKind.Ghost else MainKind.Light, mainIcon = if (asleep) "power" else "play",
                update = if (outdated) ({ onUpdate(g) }) else null,
                menu = listOf(
                    MenuEntry("What it shares…") { onShares(g) },
                    MenuEntry("Forget", "box", danger = true) { forgetting = g },
                ),
            ))
        }
        notPaired(foundComputers.values, computers).forEach { f ->
            add(Entry(
                key = "p" + f.id, art = "gc-" + f.kind.ifBlank { "tower" }, light = if (f.busy) "standby" else "on",
                glow = if (f.busy) GLOW_REST else GLOW_ON, dim = false,
                title = f.name.ifBlank { "Game computer" },
                badges = listOf(if (f.busy) Badge(if (f.busyWith.isNotBlank()) "${f.busyWith} plays" else "In use", "wait") else Badge("Ready", "good"),
                    Badge("Not paired yet", "bad")),
                line = listOf("${kindName(f.kind)} · game computer", if (hide) "Address hidden" else f.address).joinToString("  ·  "),
                main = "Pair" to { onPair(f) }, mainKind = MainKind.Primary, mainIcon = null,
            ))
        }
    }

    Column(Modifier.fillMaxWidth()) {
        Row(Modifier.fillMaxWidth().padding(bottom = 14.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("Your consoles", color = Ct.text, fontFamily = Jakarta, fontSize = 20.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1)
            // The desktop counts the consoles it shows
            if (entries.isNotEmpty()) {
                Spacer(Modifier.size(10.dp))
                Box(Modifier.clip(RoundedCornerShape(999.dp)).background(TONES.getValue("neutral").first).padding(horizontal = 10.dp, vertical = 3.dp)) {
                    Text("${entries.size}", color = TONES.getValue("neutral").second, fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                }
            }
            Spacer(Modifier.weight(1f))
            if (!narrow) {
                SearchPill(searching) { on -> NetworkSearch.set(context, on); onSearch?.invoke(on) }
                Spacer(Modifier.size(10.dp))
            }
            CtButton(if (narrow) "Add" else "Add console", primary = false, onClick = onAdd, icon = "plus",
                padding = PaddingValues(horizontal = if (narrow) 14.dp else 18.dp, vertical = if (narrow) 8.dp else 10.dp))
        }
        if (narrow) Box(Modifier.padding(bottom = 12.dp)) { SearchPill(searching) { on -> NetworkSearch.set(context, on); onSearch?.invoke(on) } }
        // The cards: the consoles and computers, "no console yet" while there is none, this device last
        val cards: List<Entry?> = entries + listOfNotNull(if (entries.isEmpty()) EMPTY else null) + listOf(null)
        val perRow = if (narrow) 1 else columns
        // The desktop's compact card under 520 (a smaller drawing, the main button as wide as its words)
        val screen = LocalCtScreen.current
        val compact = (minOf(screen.width, 1280.dp) - screen.side * 2 - 18.dp * (perRow - 1)) / perRow < 520.dp
        cards.chunked(perRow).forEach { pair ->
            Row(Modifier.fillMaxWidth().then(if (perRow == 1) Modifier else Modifier.height(IntrinsicSize.Min)).padding(bottom = if (narrow) 12.dp else 18.dp),
                horizontalArrangement = Arrangement.spacedBy(18.dp)) {
                pair.forEach { e -> androidx.compose.runtime.key(e?.key ?: "this device") {
                    val m = Modifier.weight(1f).fillMaxHeight()
                    when {
                        e == null -> DeviceCard(tv, narrow, m, onShareDevice)
                        e === EMPTY -> EmptyCard(narrow, searching, m, onTry, onAdd,
                            onSearch = { NetworkSearch.set(context, true); onSearch?.invoke(true) }, onHowTo = { howTo = true })
                        else -> ConsoleCard(e, narrow, compact, m)
                    }
                } }
                if (pair.size < perRow) Spacer(Modifier.weight(1f))
            }
        }
        WhilePlaying(tv, Modifier.padding(top = if (narrow) 4.dp else 6.dp))
    }
    hiding?.let { f ->
        OwnQuestion("Hide this console?", "You can show it again under Settings › Your consoles › Hidden from the start page.", "Hide",
            onYes = { hiding = null; onHide(f) }, onNo = { hiding = null }, kind = DialogKind.Neutral, icon = "eye", kicker = "Your consoles")
    }
    forgetting?.let { g ->
        OwnQuestion("Forget ${g.name.ifBlank { "the game computer" }}?", "To play on it again, pair it again with the PIN it shows.", "Forget",
            onYes = { forgetting = null; onForgetComputer(g) }, onNo = { forgetting = null }, danger = true, icon = "monitor", kicker = "Game computer")
    }
    deleting?.let { c ->
        OwnQuestion("Delete ${c.name.ifBlank { if (c.ps5) "PS5" else "PS4" }}?", "To play it again, you register it again.", "Delete",
            onYes = { deleting = null; onDelete?.invoke(c) }, onNo = { deleting = null }, danger = true, kicker = "Your consoles")
    }
    if (howTo) GameComputerHowTo { howTo = false }
}

/** "No console yet" among the cards. */
private val EMPTY = Entry("", "", "", Color.Unspecified, false, "", emptyList(), "", "" to {}, MainKind.Light, null)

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

/**
 * A card of Your consoles as the desktop's: the drawing on its light, the name, the badges and how it
 * is reached, the main button with PIN, Update and "…" under it. It lights up as a whole (the brand's
 * frame) while the remote or the controller is on one of its buttons; a tap anywhere plays. The
 * controller's buttons on it, as the desktop's: A the main button, L1 PIN, Y Wake, X Delete / Hide / Forget.
 */
@Composable
private fun ConsoleCard(e: Entry, narrow: Boolean, compact: Boolean, modifier: Modifier) {
    var lit by remember { mutableStateOf(false) }
    var menu by remember { mutableStateOf(false) }
    val glyphs = padGlyphs()
    val main by rememberUpdatedState(e.main.second)
    val wake = e.menu.firstOrNull { it.glyph == "pyramid" }
    val remove = e.menu.firstOrNull { it.glyph == "box" }
    val hints = lit && glyphs != null
    run {
        CardShell(lit, modifier
            .onFocusChanged { lit = it.hasFocus }
            .onPreviewKeyEvent { k ->
                if (k.type != KeyEventType.KeyUp) return@onPreviewKeyEvent k.key in setOf(Key.ButtonL1, Key.ButtonY, Key.ButtonX) &&
                    ((k.key == Key.ButtonL1 && e.pin != null) || (k.key == Key.ButtonY && wake != null) || (k.key == Key.ButtonX && remove != null))
                when {
                    k.key == Key.ButtonL1 && e.pin != null -> { e.pin.invoke(); true }
                    k.key == Key.ButtonY && wake != null -> { wake.go(); true }
                    k.key == Key.ButtonX && remove != null -> { remove.go(); true }
                    else -> false
                }
            }
            // A tap anywhere on it does its main thing, as a click on the desktop's card (not a stop for the remote: its buttons are)
            .pointerInput(Unit) { detectTapGestures { main() } }
            .semantics { onClick(e.main.first) { main(); true } },
        ) {
            val art: @Composable () -> Unit = {
                ArtTile(e.glow, if (narrow) 80.dp else if (compact) 88.dp else 104.dp, if (narrow) 84.dp else if (compact) 100.dp else 124.dp,
                    Modifier.alpha(if (e.dim) 0.55f else 1f)) { m -> ConsoleArt(e.art, e.light, m) }
            }
            val info: @Composable (Modifier) -> Unit = { m ->
                Column(m, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text(e.title, color = Ct.text, fontFamily = Jakarta, fontSize = if (narrow) 18.sp else 20.sp, fontWeight = FontWeight.ExtraBold,
                        maxLines = 1, overflow = TextOverflow.Ellipsis)
                    Badges(e.badges, if (narrow) 3 else 4)
                    Text(e.line, color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
            }
            val mainButton: @Composable () -> Unit = {
                CardMain(e.main.first, e.mainKind, if (hints) null else e.mainIcon, glyph = if (hints) glyphs else null,
                    minWidth = if (narrow || compact) 0.dp else 150.dp, onClick = e.main.second)
            }
            val smalls: @Composable () -> Unit = {
                e.update?.let { SmallPill("Update", onClick = it) }
                e.pin?.let { SmallPill("PIN", glyph = if (hints) "l1" else null, glyphs = glyphs, onClick = it) }
                if (e.menu.isNotEmpty()) Box {
                    MoreButton { menu = true }
                    CardMenu(menu, e.menu, glyphs, onClose = { menu = false })
                }
            }
            if (narrow) {
                Column(Modifier.padding(16.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        art()
                        Spacer(Modifier.size(12.dp))
                        info(Modifier.weight(1f))
                    }
                    Row(Modifier.fillMaxWidth().padding(top = 12.dp), verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        mainButton()
                        Spacer(Modifier.weight(1f))
                        smalls()
                    }
                }
            } else {
                Row(Modifier.padding(horizontal = 20.dp, vertical = 18.dp), verticalAlignment = Alignment.CenterVertically) {
                    art()
                    Spacer(Modifier.size(if (compact) 14.dp else 18.dp))
                    info(Modifier.weight(1f))
                    Spacer(Modifier.size(14.dp))
                    // What to do with it: one big main action, the rest small under it
                    Column(horizontalAlignment = Alignment.End, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        mainButton()
                        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) { smalls() }
                    }
                }
            }
        }
    }
}

/** The card itself: its ground, the brand's frame and a faint glow round it while it is the one in hand. */
@Composable
private fun CardShell(lit: Boolean, modifier: Modifier, content: @Composable () -> Unit) {
    val shape = RoundedCornerShape(22.dp)
    Box(
        modifier
            .drawBehind {
                if (lit) {
                    val m = 4.dp.toPx()
                    drawRoundRect(Color(140 / 255f, 82 / 255f, 1f, 0.12f), Offset(-m, -m), Size(size.width + 2 * m, size.height + 2 * m),
                        CornerRadius(26.dp.toPx()), style = Stroke(4.dp.toPx()))
                }
            }
            .clip(shape)
            .background(if (lit) Ct.cardHigh else Ct.card)
            .border(if (lit) 2.dp else 1.dp, if (lit) Ct.brandFrom else Ct.line, shape),
    ) { content() }
}

/** The badges of a card, as many as fit in its width (the rest is in its line or its menu). */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun Badges(badges: List<Badge>, most: Int) {
    androidx.compose.foundation.layout.FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp),
        maxLines = 2) {
        badges.take(most).forEach { b ->
            val (fill, ink, dot) = TONES[b.tone] ?: TONES.getValue("neutral")
            Row(
                Modifier.height(24.dp).clip(RoundedCornerShape(999.dp)).background(fill).padding(horizontal = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                if (b.dot) {
                    Box(Modifier.size(7.dp).clip(CircleShape).background(dot))
                    Spacer(Modifier.size(6.dp))
                }
                Text(b.text, color = ink, fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.Bold, maxLines = 1,
                    overflow = TextOverflow.Ellipsis, modifier = Modifier.widthIn(max = 190.dp))
            }
        }
    }
}

/**
 * A card's main button, as the desktop's PageButton: light (Play), ghost (Wake up & play) or the
 * brand's (Register, Pair); the controller's A in front while the card is the one in hand.
 */
@Composable
private fun CardMain(text: String, kind: MainKind, icon: String?, glyph: PadGlyphs?, minWidth: Dp, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    val ink = if (kind == MainKind.Light) Color(0xFF1B1340) else Color.White
    Box(
        Modifier.remoteReturn().widthIn(min = minWidth).height(46.dp)
            .drawBehind {
                if (focused) {
                    val m = 4.dp.toPx()
                    drawRoundRect(Ct.focus, Offset(-m, -m), Size(size.width + 2 * m, size.height + 2 * m), CornerRadius(size.height), style = Stroke(2.dp.toPx()))
                }
            }
            .clip(shape)
            .then(when (kind) {
                MainKind.Light -> Modifier.background(Color(0xFFF1EEFF))
                MainKind.Ghost -> Modifier.background(Color.White.copy(alpha = 0.06f)).border(1.dp, Color.White.copy(alpha = 0.16f), shape)
                MainKind.Primary -> Modifier.background(Ct.buttonGradient)
            })
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = if (glyph != null) 14.dp else 22.dp),
        contentAlignment = Alignment.Center,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (glyph != null) {
                PadGlyph("cross", glyph, 24.dp)
                Spacer(Modifier.size(9.dp))
            } else if (icon != null) {
                CtIcon(icon, Modifier.size(17.dp), color = ink)
                Spacer(Modifier.size(9.dp))
            }
            Text(text, color = ink, fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, softWrap = false)
        }
    }
}

/** A card's small button (PIN, Update), the controller's button that gives it in front while the card is in hand. */
@Composable
private fun SmallPill(text: String, glyph: String? = null, glyphs: PadGlyphs? = null, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    Row(
        Modifier.remoteReturn().height(36.dp).clip(shape)
            .background(if (focused) Ct.raised else Color.White.copy(alpha = 0.06f))
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.13f), shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = if (glyph != null && glyphs != null) 9.dp else 14.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (glyph != null && glyphs != null) {
            ShoulderGlyph(glyph, 20.dp)
            Spacer(Modifier.size(6.dp))
        }
        Text(text, color = Ct.text, fontFamily = Jakarta, fontSize = 13.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1)
    }
}

/** The round "…" of a card, as the desktop's: its menu opens under it. */
@Composable
private fun MoreButton(onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    Box(
        Modifier.remoteReturn().size(36.dp).clip(CircleShape)
            .background(if (focused) Ct.raised else Color.White.copy(alpha = 0.06f))
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.13f), CircleShape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClickLabel = "More", onClick = onClick)
            .semantics { contentDescription = "More" },
        contentAlignment = Alignment.Center,
    ) { CtIcon("more", Modifier.size(18.dp), color = Ct.textSoft) }
}

/** A card's "…" menu, as the desktop's: its entries with the controller's button that does them from the card. */
@Composable
private fun CardMenu(open: Boolean, entries: List<MenuEntry>, glyphs: PadGlyphs?, onClose: () -> Unit) {
    DropdownMenu(
        expanded = open, onDismissRequest = onClose, offset = DpOffset(0.dp, 6.dp),
        shape = RoundedCornerShape(14.dp), containerColor = Ct.popup, border = androidx.compose.foundation.BorderStroke(1.dp, Ct.lineStrong),
    ) {
        MenuLayer {
            entries.forEach { m ->
                val interaction = remember { MutableInteractionSource() }
                val focused by interaction.collectIsFocusedAsState()
                Row(
                    Modifier.widthIn(min = 200.dp).padding(horizontal = 6.dp, vertical = 2.dp).clip(RoundedCornerShape(10.dp))
                        .background(if (focused) Ct.raised else Color.Transparent)
                        .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, RoundedCornerShape(10.dp))
                        .clickable(interactionSource = interaction, indication = null, role = Role.Button) { onClose(); m.go() }
                        .padding(horizontal = 12.dp, vertical = 11.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    if (m.glyph != null && glyphs != null) {
                        PadGlyph(m.glyph, glyphs, 20.dp)
                        Spacer(Modifier.size(10.dp))
                    }
                    Text(m.text, color = if (m.danger) Color(0xFFFF8FA8) else Ct.text, fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                }
            }
        }
    }
}

/** This device: its own screen and sound shared with friends, as a card beside one's consoles. */
@Composable
private fun DeviceCard(tv: Boolean, narrow: Boolean, modifier: Modifier, onShare: () -> Unit) {
    var lit by remember { mutableStateOf(false) }
    val share by rememberUpdatedState(onShare)
    CardShell(lit, modifier.onFocusChanged { lit = it.hasFocus }.pointerInput(Unit) { detectTapGestures { share() } }) {
        val button: @Composable () -> Unit = {
            CardMain("Share", MainKind.Ghost, "broadcast", null, if (narrow) 0.dp else 120.dp, onShare)
        }
        val words: @Composable (Modifier) -> Unit = { m ->
            Column(m) {
                Text("This device", color = Ct.text, fontFamily = Jakarta, fontSize = if (narrow) 18.sp else 20.sp, fontWeight = FontWeight.ExtraBold)
                Text("Share its screen and sound: friends watch what you play here and talk with you, in the app or a web browser.",
                    color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 18.sp, modifier = Modifier.padding(top = 6.dp))
            }
        }
        if (narrow) Column(Modifier.padding(16.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                ArtTile(Color(0x4D00A7FF), 80.dp, 84.dp) { m -> DeviceArt(tv, m) }
                Spacer(Modifier.size(12.dp))
                words(Modifier.weight(1f))
            }
            Box(Modifier.padding(top = 12.dp)) { button() }
        } else Row(Modifier.padding(horizontal = 20.dp, vertical = 18.dp), verticalAlignment = Alignment.CenterVertically) {
            ArtTile(Color(0x4D00A7FF), 104.dp, 124.dp) { m -> DeviceArt(tv, m) }
            Spacer(Modifier.size(18.dp))
            words(Modifier.weight(1f))
            Spacer(Modifier.size(14.dp))
            button()
        }
    }
}

/**
 * No console yet, as the desktop's: looking for it (a spinner for the first seconds), what shows up by
 * itself, after twenty seconds without one what keeps a console out of sight; Try it with another device
 * (what hosting is like, with a test picture), Add a console by address, Search this network (while the
 * search is off), Play on your Steam Deck or PC, and the line for those without a console.
 */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun EmptyCard(
    narrow: Boolean, searching: Boolean, modifier: Modifier, onTry: (() -> Unit)?, onAdd: () -> Unit, onSearch: () -> Unit, onHowTo: () -> Unit,
) {
    // The spinner turns for the first seconds of looking only, as the desktop's
    var lookedLong by remember { mutableStateOf(false) }
    LaunchedEffect(searching) { lookedLong = false; if (searching) { kotlinx.coroutines.delay(20000); lookedLong = true } }
    val shape = RoundedCornerShape(22.dp)
    Column(
        modifier.clip(shape).background(Ct.card).border(1.dp, Ct.line, shape).padding(horizontal = if (narrow) 18.dp else 24.dp, vertical = 22.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (searching && !lookedLong) {
                CircularProgressIndicator(color = Ct.brandFrom, strokeWidth = 3.dp, modifier = Modifier.size(24.dp))
                Spacer(Modifier.size(12.dp))
            }
            Text(if (searching) "Looking for your PlayStation…" else "No consoles yet", color = Ct.text, fontFamily = Jakarta,
                fontSize = if (narrow) 18.sp else 20.sp, fontWeight = FontWeight.ExtraBold)
        }
        Text(
            if (lookedLong) "Nothing found yet. Is your PS5 or PS4 on or in rest mode, and in the same network as this device? A guest Wi-Fi or a VPN " +
                "keeps them apart. Somewhere else? Add it by its address."
            else "Switch your PS5 or PS4 on (rest mode is fine) and make sure it is on the same network as this device. It shows up here by itself, " +
                "and so does a computer with controltogether-host (a game computer). Somewhere else? Add it by its address.",
            color = Ct.textSoft, fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 20.sp)
        androidx.compose.foundation.layout.FlowRow(Modifier.padding(top = 6.dp), horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)) {
            // Nothing here yet to play with: what it is like, with a test picture and another device of one's own
            if (onTry != null) CtButton(TRY_IT, onClick = onTry, icon = "gamepad", padding = PaddingValues(horizontal = 18.dp, vertical = 11.dp))
            CtButton("Add a console by address", primary = false, onClick = onAdd, icon = "plus", padding = PaddingValues(horizontal = 18.dp, vertical = 11.dp))
            if (!searching) CtButton("Search this network", primary = false, onClick = onSearch, icon = "search", padding = PaddingValues(horizontal = 18.dp, vertical = 11.dp))
            CtButton("Play on your Steam Deck or PC", primary = false, onClick = onHowTo, icon = "console", padding = PaddingValues(horizontal = 18.dp, vertical = 11.dp))
        }
        Text("No console of your own? Join a friend's with Join, above.", color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp,
            modifier = Modifier.padding(top = 6.dp))
    }
}

/**
 * How a Steam Deck or PC becomes a game computer, in the desktop's box (Main.qml's showGameComputerHowTo):
 * the steps, and for SteamOS and Linux the one command to copy.
 */
@Composable
private fun GameComputerHowTo(onClose: () -> Unit) {
    val context = LocalContext.current
    var copied by remember { mutableStateOf(false) }
    val command = "curl -fsSL https://github.com/Crypto90/ControlTogether/releases/latest/download/install-controltogether-host.sh | bash"
    val there = "your Steam Deck or PC"
    CtDialog(DialogSpec(
        title = "Play on your Steam Deck or PC",
        text = "Play its games from here, like a console's, also with friends: make $there a game computer.",
        kind = DialogKind.Neutral, icon = "monitor", kicker = "Game computer", size = DialogSize.Wide,
        primary = if (copied) "Copied" else "Copy the command", onPrimary = {
            if (copied) onClose() else {
                runCatching {
                    (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText("ControlTogether", command))
                }
                copied = true
            }
        },
        secondary = "Done", onSecondary = onClose, cancelIsSecondary = false, onDismiss = onClose, bodyBesideBadge = false,
    )) {
        Steps(listOf(
            "Open ControlTogether on $there (on a Steam Deck: in Desktop Mode).",
            "Settings › Game computer: switch on Use this computer as a game computer.",
            "It shows up here by itself. Choose Pair, and type the PIN it shows.",
        ))
        Text("NO APP THERE? STEAMOS AND LINUX", color = Ct.textDim, fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.ExtraBold,
            letterSpacing = 1.1.sp, modifier = Modifier.padding(top = 6.dp))
        Text(command, color = Ct.text, fontFamily = FontFamily.Monospace, fontSize = 13.sp, lineHeight = 18.sp,
            modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(Ct.field).border(1.dp, Ct.lineStrong, RoundedCornerShape(12.dp))
                .padding(horizontal = 14.dp, vertical = 12.dp))
        Text("In a terminal (on a Steam Deck: Konsole). On Windows and a Mac, install the app there: the game computer comes with it.",
            color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 17.sp)
    }
}

/** Numbered steps, as the desktop's ModalSteps. */
@Composable
internal fun Steps(items: List<String>) {
    Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
        items.forEachIndexed { i, s ->
            Row {
                Box(Modifier.size(24.dp).clip(CircleShape).background(Color(140 / 255f, 82 / 255f, 1f, 0.22f)), contentAlignment = Alignment.Center) {
                    Text("${i + 1}", color = Color(0xFFCDB6FF), fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.ExtraBold)
                }
                Spacer(Modifier.size(12.dp))
                Text(s, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 15.sp, lineHeight = 20.sp, modifier = Modifier.weight(1f).padding(top = 2.dp))
            }
        }
    }
}

/**
 * Looking for consoles on this network, on or off, as the desktop's pill: green with its dot pulsing
 * while it looks ("Searching this network"), quiet while it does not ("Search is off").
 */
@Composable
private fun SearchPill(on: Boolean, onChange: (Boolean) -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val tint = if (on) Ct.good else Ct.textDim
    val pulse = rememberInfiniteTransition(label = "search")
    val a by pulse.animateFloat(1f, 0.35f, infiniteRepeatable(tween(900), RepeatMode.Reverse), label = "dot")
    val shape = RoundedCornerShape(999.dp)
    Row(
        Modifier.remoteReturn().height(36.dp)
            .drawBehind {
                if (focused) {
                    val m = 3.dp.toPx()
                    drawRoundRect(Ct.focus, Offset(-m, -m), Size(size.width + 2 * m, size.height + 2 * m), CornerRadius(size.height), style = Stroke(2.dp.toPx()))
                }
            }
            .clip(shape).background(tint.copy(alpha = 0.09f)).border(1.dp, tint.copy(alpha = if (on) 0.45f else 0.3f), shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Switch) { onChange(!on) }
            .padding(horizontal = 14.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(8.dp).alpha(if (on) a else 1f).clip(CircleShape).background(tint))
        Spacer(Modifier.size(8.dp))
        Text(if (on) "Searching this network" else "Search is off", color = if (on) Color(0xFFD7FBE9) else Ct.textSoft, fontFamily = Jakarta,
            fontSize = 13.sp, fontWeight = FontWeight.Bold, maxLines = 1)
    }
}

/**
 * The keys worth knowing during a game, as the desktop's "While playing" strip: what opens the stream
 * menu here (the controller's buttons held together, the remote's Back, a tap on the game, Ctrl+O), and
 * the chat's Ctrl+T with a keyboard.
 */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun WhilePlaying(tv: Boolean, modifier: Modifier = Modifier) {
    val glyphs = padGlyphs()
    val config = LocalConfiguration.current
    val keyboard = config.keyboard == Configuration.KEYBOARD_QWERTY && config.hardKeyboardHidden == Configuration.HARDKEYBOARDHIDDEN_NO
    val combo = if (glyphs != null && PlaySettings.menuCombo) PlaySettings.menuButtons.filter { it in 1..16 } else emptyList()
    val shape = RoundedCornerShape(16.dp)
    androidx.compose.foundation.layout.FlowRow(
        modifier.fillMaxWidth().clip(shape).background(Color.White.copy(alpha = 0.03f)).border(1.dp, Color.White.copy(alpha = 0.09f), shape)
            .padding(horizontal = 18.dp, vertical = 12.dp),
        horizontalArrangement = Arrangement.spacedBy(18.dp), verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("While playing", color = Ct.textSoft, fontFamily = Jakarta, fontSize = 13.sp, fontWeight = FontWeight.ExtraBold,
            modifier = Modifier.height(30.dp).padding(top = 6.dp))
        // What opens the stream menu here: the controller's buttons held together, the remote's Back, a tap, Ctrl+O
        StripEntry("Menu") {
            combo.forEachIndexed { i, b ->
                if (i > 0) Text("+", color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp)
                PadKey(b, glyphs!!)
            }
            if (combo.isNotEmpty()) Text("or", color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp)
            CapKey(if (tv) "Back" else "Tap the game")
            if (keyboard) {
                Text("or", color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp)
                CapKey("Ctrl+O")
            }
        }
        if (keyboard) StripEntry("Chat") { CapKey("Ctrl+T") }
    }
}

@Composable
private fun StripEntry(label: String, keys: @Composable () -> Unit) {
    Row(Modifier.height(30.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        keys()
        Spacer(Modifier.size(2.dp))
        Text(label, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 13.sp)
    }
}

/** A key as the desktop's Keycap: a dark cap with its edge. */
@Composable
internal fun CapKey(text: String) {
    Box(
        Modifier.clip(RoundedCornerShape(7.dp)).background(Color(0xFF39325E)).padding(start = 1.dp, end = 1.dp, top = 1.dp, bottom = 3.dp)
            .clip(RoundedCornerShape(6.dp)).background(Color(0xFF221D3E)).padding(horizontal = 8.dp, vertical = 3.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(text, color = Ct.text, fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.Bold, maxLines = 1)
    }
}

/** A controller button in the desktop's numbering (PlaySettings.menuButtons): the face buttons drawn, the others as their names. */
@Composable
private fun PadKey(index: Int, glyphs: PadGlyphs) {
    when (index) {
        1 -> PadGlyph("cross", glyphs, 22.dp)
        2 -> PadGlyph("moon", glyphs, 22.dp)
        3 -> PadGlyph("box", glyphs, 22.dp)
        4 -> PadGlyph("pyramid", glyphs, 22.dp)
        9, 10, 11, 12 -> ShoulderGlyph(listOf("l1", "r1", "l3", "r3")[index - 9], 22.dp)
        else -> CapKey(GuestNative.BUTTON_CAPS.getOrElse(index) { "?" })
    }
}

/**
 * L1, R1, L3 or R3 as the desktop draws them (gui/res/l1.svg …): a white shoulder tab, or a white
 * stick, with its name in the dark.
 */
@Composable
internal fun ShoulderGlyph(name: String, side: Dp, modifier: Modifier = Modifier) {
    Box(modifier.size(side), contentAlignment = Alignment.Center) {
        val stick = name.endsWith("3")
        Canvas(Modifier.fillMaxSize()) {
            if (stick) {
                drawCircle(Color.White)
                drawCircle(Color.Black.copy(alpha = 0.12f), radius = size.minDimension * 0.36f, style = Stroke(size.minDimension * 0.05f))
            } else {
                // The shoulder's tab: round at the bottom right, cut at the top left
                val w = size.width
                val h = size.height
                val p = androidx.compose.ui.graphics.Path().apply {
                    moveTo(w * 0.55f, 0f); lineTo(0f, h * 0.55f); lineTo(w * 0.29f, h * 0.84f)
                    cubicTo(w * 0.5f, h * 1.05f, w * 0.85f, h * 1.05f, w * 0.99f, h * 0.84f)
                    cubicTo(w * 1.07f, h * 0.62f, w * 1.07f, h * 0.38f, w * 0.85f, h * 0.29f); close()
                }
                drawPath(p, Color.White)
            }
        }
        Text(name.uppercase(), color = Color.Black, fontFamily = Jakarta, fontWeight = FontWeight.ExtraBold,
            fontSize = (side.value * 0.36f).sp, modifier = Modifier.padding(top = if (stick) 0.dp else side * 0.14f, start = if (stick) 0.dp else side * 0.12f))
    }
}

/** The drawing on its soft light, as the desktop's card: the light a little under its middle. */
@Composable
private fun ArtTile(glow: Color, width: Dp, height: Dp, modifier: Modifier = Modifier, art: @Composable (Modifier) -> Unit) {
    Box(modifier.width(width).height(height), contentAlignment = Alignment.Center) {
        Canvas(Modifier.fillMaxSize()) {
            val c = Offset(size.width / 2, size.height * 0.55f)
            val r = kotlin.math.sqrt(size.width * size.width / 4 + c.y * c.y)
            drawCircle(Brush.radialGradient(0f to glow, 0.68f to Color.Transparent, center = c, radius = r), radius = r, center = c)
        }
        art(Modifier.fillMaxSize().padding(10.dp))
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
    /** Only found so far: what the start button says instead, which sets it up once ("Set up this PS5", "Pair it"); "" for the others. */
    val setUp: String = "",
)

/**
 * The cards, as the desktop's consoleLine says each one's state; `playing`: only what plays now. After the
 * consoles and game computers that are ready come those the network shows and that still have to be set up
 * once (`setUps`: not while another source is chosen for a running room).
 */
@Composable
internal fun hostSourceCards(
    consoles: List<MyConsole>,
    found: Map<String, FoundConsole>,
    computers: List<MyGameComputer>,
    foundComputers: Map<String, FoundGameComputer>,
    wakes: (MyGameComputer) -> Boolean,
    tv: Boolean,
    playing: HostPlaying?,
    hidden: List<net.gamernova.controltogether.OwnSettings.Hidden> = emptyList(),
    setUps: Boolean = true,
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
        // Their keys are those they have once they are set up, with a + in front (chosenSource)
        if (setUps) {
            notRegistered(found.values, consoles, hidden).forEach { f ->
                val kind = if (f.ps5) "PS5" else "PS4"
                add(HostSourceCard(
                    "+c" + f.id + f.host, HostSource.Register(f), f.name.ifBlank { kind }, "Found in your network · set it up once, then start", awake,
                    art = { HostArt(ps) { m -> ConsoleArt(if (f.ps5) "console-ps5" else "console-ps4", if (f.state == "standby") "standby" else "on", m) } },
                    kind = kind.lowercase(), running = f.running, titleId = f.titleId, setUp = "Set up this $kind",
                ))
            }
            notPaired(foundComputers.values, computers).forEach { f ->
                add(HostSourceCard(
                    "+g" + f.id, HostSource.Pair(f), f.name.ifBlank { "Game computer" }, "Found in your network · pair it once, then start", awake,
                    art = { HostArt(pc) { m -> ConsoleArt("gc-" + f.kind.ifBlank { "tower" }, if (f.busy) "standby" else "on", m) } },
                    kind = "pc", running = f.game, setUp = "Pair it",
                ))
            }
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
