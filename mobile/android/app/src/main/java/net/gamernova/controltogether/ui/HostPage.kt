// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Context
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.IntrinsicSize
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
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.FoundConsole
import net.gamernova.controltogether.FoundGameComputer
import net.gamernova.controltogether.HostSetup
import net.gamernova.controltogether.Keep
import net.gamernova.controltogether.MyConsole
import net.gamernova.controltogether.MyGameComputer
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.Options
import net.gamernova.controltogether.PlaySettings
import net.gamernova.controltogether.Streamer
import org.json.JSONObject

/** What the Host page starts: one's console (through PSN where it is away), game computer, this device, no game, or what plays already. */
sealed class HostSource {
    data class Console(val console: MyConsole, val away: Boolean) : HostSource()
    data class Computer(val computer: MyGameComputer) : HostSource()
    /** Found on the network only: registered or paired once first, then it is a Console or a Computer. */
    data class Register(val console: FoundConsole) : HostSource()
    data class Pair(val computer: FoundGameComputer) : HostSource()
    data object Device : HostSource()
    data object Talk : HostSource()
    /** One's console or game computer plays already (Share with friends from its menu): Start shares it. */
    data object Playing : HostSource()
}

/** One's console or game computer that plays already: its name, "ps5", "ps4" or "pc", a game computer's drawing, what it plays. */
data class HostPlaying(val name: String, val kind: String, val drawing: String = "", val running: String = "", val titleId: String = "")

/** The tests' way to the Host page with consoles on it (the UI pictures). */
object HostTest {
    @Volatile var demo = false
    /** A public room, its title and language, as the desktop's picture has them. */
    @Volatile var publicRoom = false
    /** Nothing set up yet: only a PS5 the network shows. */
    @Volatile var onlyFound = false
    val consoles = listOf(
        MyConsole("demo-ps5", "192.168.1.20", "PS5 Living Room", true, "{}"),
        MyConsole("demo-ps4", "192.168.1.21", "PS4 Bedroom", false, "{}"),
    )
    val found = mapOf(
        "192.168.1.20" to FoundConsole("192.168.1.20", "PS5 Living Room", true, 0, "standby", "demo-ps5", "", ""),
        "192.168.1.21" to FoundConsole("192.168.1.21", "PS4 Bedroom", false, 0, "ready", "demo-ps4", "", "Hollow Crown"),
    )
    val newOne = mapOf("192.168.1.20" to FoundConsole("192.168.1.20", "PS5 Living Room", true, 1000100, "ready", "demo-ps5", "", ""))
    val computers = listOf(MyGameComputer("demo-gc", "192.168.1.30", "Steam Deck", "steamdeck", ""))
    val foundComputers = mapOf("demo-gc" to FoundGameComputer("demo-gc", "192.168.1.30", "Steam Deck", "steamdeck", "SteamOS", "", false, false))
}

/**
 * Which card the Host page has chosen, of those there are now: each with its key and whether it can be
 * started as it is (true), is set up first (false) or is neither (This device, Just talk: null).
 * `picked` is what was pressed; once it is set up it is a console or game computer of one's own, under
 * its key without the +. Else what was hosted last, else the first that is ready, else the first that was
 * found, and This device only where there is none of them.
 */
internal fun chosenSource(cards: List<kotlin.Pair<String, Boolean?>>, picked: String?, last: String): String {
    val keys = cards.map { it.first }
    return listOfNotNull(picked, picked?.removePrefix("+"), last).firstOrNull { it in keys }
        ?: (cards.firstOrNull { it.second == true } ?: cards.firstOrNull { it.second == false })?.first
        ?: keys.firstOrNull { it == "device" } ?: keys.first()
}

/** The Host page's choices that hold for the next time too (the rest are Keep's and Settings'). */
private class HostPageKeep(context: Context) {
    private val prefs = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    /** Room size: the people in it, the host too (2 to 8, 16 with a relay). */
    var roomSize: Int
        get() = prefs.getInt("host_room_size", 8)
        set(v) = prefs.edit().putInt("host_room_size", v).apply()
    /** Who controls: 0 Together, 1 One at a time, 2 Only me, 3 Each their own. */
    var mode: Int
        get() = prefs.getInt("host_mode", 0)
        set(v) = prefs.edit().putInt("host_mode", v).apply()
    /** What was hosted last ("device", "talk", a console's or game computer's key), chosen again first. */
    var source: String
        get() = prefs.getString("host_source", "") ?: ""
        set(v) = prefs.edit().putString("host_source", v).apply()
}

/**
 * Host a session, as the desktop's one page (gui/src/qml/HostDialog.qml): what to share (one's
 * consoles and game computers, This device, Just talk), who can join (Private or Public room, its
 * title and language, who gets in, the live picture in the list), the players (room size, who
 * controls), the switches and the relay; at the right from 900 dp your room as the list shows it and
 * the invites; at the bottom what is about to start, Cancel and Start (Wake up & start). Start plays
 * the console or game computer and shares it with these settings, shares this device, or starts a
 * session without a game: no second page. One that the network shows and that is not set up yet is set up
 * from here (Set up this PS5, Pair it), and the page goes on with it.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun HostPage(
    keep: Keep,
    name: String,
    avatar: ByteArray?,
    tv: Boolean,
    consoles: List<MyConsole>,
    found: Map<String, FoundConsole>,
    computers: List<MyGameComputer>,
    foundComputers: Map<String, FoundGameComputer>,
    wakes: (MyGameComputer) -> Boolean,
    /** What plays already, when Share with friends opened the page from its menu: only it. */
    playing: HostPlaying? = null,
    /** Where it starts: "device" for This device (its card on the start page). */
    startAt: String = "",
    /**
     * While hosting (the room panel's Change…): only what to share, as the desktop's page in its switching
     * way; the room, its players and its invites stay as they are, so their parts are not here.
     */
    switching: Boolean = false,
    /** Consoles hidden from the start page: not offered here either. */
    hidden: List<net.gamernova.controltogether.OwnSettings.Hidden> = emptyList(),
    /** Set up this PS5, Pair it: the Register or Pair page over this one, which comes back with it ready. */
    onSetUp: (HostSource) -> Unit = {},
    /** "Try it with another device" (TryPage.kt); null where it cannot be tried now. */
    onTry: (() -> Unit)? = null,
    onStart: (HostSource, HostSetup) -> Unit,
    onClose: () -> Unit,
) {
    val context = LocalContext.current
    val screen = LocalCtScreen.current
    val options = remember { Options(context) }
    val pageKeep = remember { HostPageKeep(context) }
    val demo = HostTest.demo || HostTest.onlyFound
    val cards = hostSourceCards(
        if (HostTest.onlyFound) emptyList() else if (demo) HostTest.consoles else consoles,
        if (HostTest.onlyFound) HostTest.newOne else if (demo) HostTest.found else found,
        if (HostTest.onlyFound) emptyList() else if (demo) HostTest.computers else computers,
        if (HostTest.onlyFound) emptyMap() else if (demo) HostTest.foundComputers else foundComputers, wakes, tv, playing,
        hidden = if (demo) emptyList() else hidden, setUps = !switching,
    )
    /** The card pressed; until one is, the page goes along with what the network shows (chosenSource). */
    var picked by remember { mutableStateOf<String?>(if (playing != null) "playing" else startAt.ifEmpty { null }) }
    val last = remember { pageKeep.source }
    val chosenKey = chosenSource(cards.map {
        it.key to when (it.source) {
            is HostSource.Console, is HostSource.Computer -> true
            is HostSource.Register, is HostSource.Pair -> false
            else -> null
        }
    }, picked, last)
    val chosen = cards.firstOrNull { it.key == chosenKey } ?: cards.first()
    val talk = chosen.source is HostSource.Talk
    val device = chosen.source is HostSource.Device
    val game = !talk && !device
    val gc = chosen.kind == "pc"

    var publicRoom by remember { mutableStateOf(keep.roomPublic || HostTest.publicRoom) }
    var title by remember { mutableStateOf(if (HostTest.publicRoom) "Late night boss practice" else keep.roomTitle) }
    var gameName by remember(chosenKey.removePrefix("+")) { mutableStateOf(chosen.running.ifBlank { keep.roomGame }) }
    var lang by remember { mutableStateOf(if (HostTest.publicRoom) "en" else keep.roomLang) }
    var preview by remember { mutableStateOf(keep.roomPreview) }
    /** 0 Join and play, 1 Join as viewers, 2 Ask to join (ct_host_new's policy). */
    var policy by remember { mutableIntStateOf(keep.hostPolicy) }
    var mode by remember { mutableIntStateOf(pageKeep.mode) }
    var web by remember { mutableStateOf(keep.hostWeb) }
    var keyMouse by remember { mutableStateOf(keep.hostKeyMouse) }
    var maySleep by remember { mutableStateOf(keep.hostMaySleep) }
    var keepAsleep by remember { mutableStateOf(keep.hostKeepRoomAsleep) }
    var onTv by remember { mutableStateOf(PlaySettings.noPicture) }
    val offered = remember { Native.relayOffered() }
    var relay by remember { mutableIntStateOf(keep.relayMode.let { if (it == 1 && !offered) 0 else it }) }
    val most = if (relay != 0) 16 else 8
    var roomSize by remember { mutableIntStateOf(pageKeep.roomSize) }
    val size = roomSize.coerceIn(2, most)
    // This device: nobody can press in another app on a phone, so friends watch (Join and play is none)
    val door = if (device && policy == 0) 1 else policy
    val shownMode = if (mode == 3 && !gc) 0 else mode
    val roomsOn = options.roomsUrl.let { !it.isNullOrEmpty() } && keep.meet
    val supporter = remember(keep.supporterKey) {
        keep.supporterKey.isNotBlank() && runCatching { JSONObject(Native.supporterCheck(keep.supporterKey)).optBoolean("valid") }.getOrDefault(false)
    }
    val hostName = name.ifBlank { "Host" }
    val roomTitle = title.replace(Regex("\\s+"), " ").trim().ifEmpty { "$hostName's room" }
    val controlNames = listOf("Together", "One at a time", "Only me", "Each their own")
    val doorNames = mapOf(2 to "Ask to join", 1 to "Join as viewers", 0 to "Join and play")
    val canStart = chosen.enabled && (switching || !(publicRoom && !roomsOn))

    fun start() {
        if (!canStart) return
        // Only found so far: set up over this page, which then goes on with it
        if (chosen.setUp.isNotEmpty()) {
            picked = chosenKey
            onSetUp(chosen.source)
            return
        }
        keep.roomPublic = publicRoom
        keep.roomTitle = title
        if (game) keep.roomGame = gameName
        keep.roomLang = lang
        keep.roomPreview = preview
        keep.hostPolicy = door
        keep.hostWeb = web
        keep.relayMode = relay
        pageKeep.roomSize = size
        if (!talk && !device) pageKeep.mode = shownMode
        if (playing == null) pageKeep.source = chosenKey
        if (game) {
            keep.hostKeyMouse = keyMouse
            keep.hostMaySleep = maySleep
            keep.hostKeepRoomAsleep = keepAsleep
            PlaySettings.noPicture = onTv
            PlaySettings.noSound = onTv
        }
        val setup = HostSetup(
            policy = door, listed = publicRoom, title = title, game = if (game) gameName else "", lang = lang,
            console = if (game) chosen.kind else "", gameComputer = gc, device = device,
            titleId = if (game && gameName.trim() == chosen.running.trim()) chosen.titleId else "",
            preview = preview && !talk, maxGuests = size - 1, mode = if (game) shownMode else 0, talk = talk,
        )
        onStart(chosen.source, setup)
    }

    val firstCard = remember { FocusRequester() }
    FirstFocus(firstCard)
    PageFrame(
        title = if (switching) "Share something else" else "Host a session",
        onBack = onClose,
        bar = {
            TitleRow(if (switching) "Share something else" else "Host a session", onClose) {
                Spacer(Modifier.weight(1f))
                HostingAs(hostName, avatar, showName = screen.width >= 520.dp)
            }
        },
        footer = {
            val summary = buildList {
                if (publicRoom) {
                    add("Public room “$roomTitle”")
                    if (lang.isNotEmpty()) add(languageName(lang))
                } else add("Private session")
                add("$size players")
                add(if (talk) "Just talk" else if (device) "Only me" else controlNames[shownMode])
            }.joinToString("  ·  ")
            if (switching)
                HostFooter("The room and everybody in it stay. Your friends see the new picture as soon as it comes.",
                    if (chosen.wakes) "Wake up & share it instead" else "Share it instead", if (chosen.wakes) "power" else "play", canStart, ::start, onClose)
            else HostFooter(summary, chosen.setUp.ifEmpty { if (chosen.wakes) "Wake up & start" else "Start" },
                if (chosen.setUp.isNotEmpty()) "link" else if (chosen.wakes) "power" else "play", canStart, ::start, onClose)
        },
    ) {
        BoxWithConstraints(Modifier.fillMaxSize()) {
            val gutter = pageGutter(screen)
            val inner = (maxWidth - gutter * 2).coerceAtMost(1336.dp)
            val wide = screen.twoColumns
            val side = if (wide) (inner * 0.3f).coerceIn(360.dp, 440.dp) else inner
            val main = if (wide) inner - side - 24.dp else inner
            val left: @Composable () -> Unit = {
                Column(Modifier.width(main), verticalArrangement = Arrangement.spacedBy(18.dp)) {
                    // ---- console
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        SectionLabel("Console")
                        if (playing == null && cards.all { it.source is HostSource.Device || it.source is HostSource.Talk })
                            Text("No console found yet. Switch your PS5 or PS4 on, in the same network as this device: it shows up here by itself. Or share this device.",
                                color = Color(0xFFFBD98C), style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 19.sp))
                        Grid(cards, columns = ((main.value + 10) / 270).toInt().coerceIn(1, cards.size)) { c, m ->
                            ChoiceCard(c.title, c.line, chosen = c.key == chosenKey, onClick = { picked = c.key }, modifier = m,
                                subtitleColor = c.lineColor, tick = true, enabled = c.enabled,
                                focus = if (c === cards.first()) firstCard else null, subtitleLines = if (screen.short) 2 else Int.MAX_VALUE) { c.art() }
                        }
                    }
                    // ---- who can join (not while switching: the room stays as it is)
                    if (!switching) Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        SectionLabel("Who can join")
                        Grid(listOf(false, true), columns = if (main >= 540.dp) 2 else 1) { pub, m ->
                            if (!pub) ChoiceCard("Private", "Only friends I send my invite to", !publicRoom, { publicRoom = false }, m) { IconTile("lock") }
                            else ChoiceCard("Public room", "Listed for everybody under Join", publicRoom, { publicRoom = true }, m) {
                                IconTile("globe", tint = Ct.heading.copy(alpha = 0.18f), color = Color(0xFFB9BFFF))
                            }
                        }
                        val doors: @Composable () -> Unit = {
                            Column {
                                FieldLabel("Who gets in")
                                val items = listOfNotNull(
                                    Triple(2, "door", "You approve each player first"),
                                    Triple(1, "eye", "They play once you allow it"),
                                    if (device) null else Triple(0, "people", "No approval, they play right away"),
                                )
                                Grid(items, columns = if (main >= 600.dp) items.size else 1, spacing = 8.dp) { (p, icon, line), m ->
                                    ChoiceCard(doorNames.getValue(p), line, door == p, { policy = p }, m, compact = true) {
                                        CtIcon(icon, Modifier.size(18.dp), color = if (door == p) Color(0xFFCDB6FF) else Ct.textSoft)
                                    }
                                }
                                // "Only me" leaves nobody else at the controller, whatever the door says
                                if (game && shownMode == 2) Text("While only you control (Who controls: Only me), everybody watches either way.",
                                    color = Ct.textDim, modifier = Modifier.padding(top = 6.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp))
                            }
                        }
                        if (publicRoom) PageCard(Modifier.padding(top = 2.dp)) {
                            Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                                if (!roomsOn) NoteBox(
                                    if (options.roomsUrl.isNullOrEmpty()) "Public rooms are switched off in Settings › Network & invites."
                                    else "A public room needs the meeting point, which is switched off in Settings › Network & invites.",
                                    BadgeTone.Wait,
                                )
                                Grid(listOf(0, 1), columns = if (main >= 560.dp) 2 else 1, spacing = 12.dp, weights = listOf(1.6f, 1f)) { i, m ->
                                    Column(m) {
                                        if (i == 0) {
                                            FieldLabel("Title")
                                            PageField(title, { title = it.take(60) }, "$hostName's room", Modifier.fillMaxWidth())
                                        } else {
                                            FieldLabel("Language")
                                            ChoiceField("Language", listOf("" to "Any language") + RoomLanguages, lang, { lang = it }, Modifier.fillMaxWidth())
                                        }
                                    }
                                }
                                if (game) Column {
                                    FieldLabel("Game")
                                    PageField(gameName, { gameName = it.take(60) }, "What you play", Modifier.fillMaxWidth())
                                }
                                doors()
                                // A picture of the game now and then (HostShare's pictures); none in streamer mode
                                if (roomsOn && !talk) ToggleRow(
                                    "Live picture in the list",
                                    when {
                                        Streamer.on -> "Off while streamer mode is on."
                                        game && onTv -> "Needs the picture on this device: “I play on the TV” is on."
                                        else -> "A small picture of your game every 45 seconds, so that people see what you play."
                                    },
                                    preview && !Streamer.on, { preview = it }, icon = "monitor", enabled = !Streamer.on,
                                )
                                if (roomsOn) Row(verticalAlignment = Alignment.Top) {
                                    CtIcon("shield", Modifier.padding(top = 1.dp).size(16.dp), color = Ct.headingSoft)
                                    Spacer(Modifier.width(8.dp))
                                    Text("Players connect to your device directly and so learn its internet address; in a public room, anybody who reads the list. Your private invites stay private.",
                                        color = Ct.textSoft, style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 18.sp))
                                }
                            }
                        } else PageCard(Modifier.padding(top = 2.dp)) { doors() }
                    }
                    // ---- players (not while switching)
                    if (!switching) Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        SectionLabel("Players")
                        val sideBySide = main >= 600.dp && game
                        val sizeCard: @Composable (Modifier) -> Unit = { m ->
                            PageCard(m, padding = 14.dp) {
                                Row(verticalAlignment = Alignment.CenterVertically) {
                                    Text("Room size", color = Ct.text, modifier = Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.Ellipsis,
                                        style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold))
                                    RoomStepper(size, 2, most, { roomSize = it }, "Fewer players", "More players")
                                }
                                Text(if (size - 1 == 1) "You and 1 friend" else "You and up to ${size - 1} friends", color = Ct.textDim,
                                    modifier = Modifier.padding(top = 2.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp))
                            }
                        }
                        val controlCard: @Composable (Modifier) -> Unit = { m ->
                            PageCard(m, padding = 14.dp) {
                                Text("Who controls", color = Ct.text, style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold))
                                Segmented(controlNames.take(if (gc) 4 else 3), shownMode, { mode = it }, Modifier.padding(top = 6.dp))
                                Text(
                                    when (shownMode) {
                                        1 -> "Whoever moves takes over; the others rest."
                                        2 -> "Your friends watch."
                                        3 -> "Every player is a player of their own: you 1, your friends 2, 3 and 4. For games with local multiplayer."
                                        else -> "Everybody's buttons count at the same time."
                                    },
                                    color = Ct.textDim, modifier = Modifier.padding(top = 6.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, lineHeight = 16.sp),
                                )
                            }
                        }
                        // Who controls a game: there is none in Just talk, and on this device only you can press
                        if (sideBySide) Row(Modifier.height(IntrinsicSize.Min), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                            sizeCard(Modifier.width(230.dp).fillMaxHeight())
                            controlCard(Modifier.weight(1f).fillMaxHeight())
                        } else Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                            sizeCard(Modifier.fillMaxWidth())
                            if (game) controlCard(Modifier.fillMaxWidth())
                        }
                        // The switches, as many side by side as fit
                        val toggles = buildList<@Composable (Modifier) -> Unit> {
                            add { m -> ToggleRow("Browsers allowed", "Friends without the app", web, { web = it }, m, icon = "browser") }
                            if (gc) add { m ->
                                ToggleRow("Mouse and keyboard", if (keyMouse) "Friends you allow use theirs in the game: the mouse one at a time, keys together."
                                    else "Off: friends play with controllers only", keyMouse, { keyMouse = it }, m, icon = "monitor")
                            }
                            if (game) add { m -> ToggleRow("Last one out may rest it", "For lending it while you’re out", maySleep, { maySleep = it }, m, icon = "moon") }
                            // Only one's own console sleeps and wakes from here
                            if (game && !gc) add { m -> ToggleRow("Room stays while it sleeps", "Friends can wake the console", keepAsleep, { keepAsleep = it }, m, icon = "power") }
                            if (game) add { m -> ToggleRow("I play on the TV", "No picture or sound here", onTv, { onTv = it }, m, icon = "tv") }
                        }
                        Grid(toggles, columns = ((main.value + 10) / 270).toInt().coerceIn(1, minOf(3, toggles.size)), spacing = 10.dp) { t, m -> t(m) }
                        RelayCard(relay, offered, supporter, keep) { relay = it }
                    }
                }
            }
            val right: @Composable () -> Unit = {
                Column(Modifier.width(side), verticalArrangement = Arrangement.spacedBy(16.dp)) {
                    if (publicRoom) Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        SectionLabel("Your room in the list")
                        RoomPreview(roomTitle, hostName, if (game) gameName.trim() else "", supporter,
                            listOfNotNull(
                                consoleName(if (game) chosen.kind else "").takeIf { it.isNotEmpty() }?.let { it to BadgeTone.System },
                                "1 / $size players" to BadgeTone.Neutral,
                                (if (lang.isEmpty()) "Any language" else languageName(lang)) to BadgeTone.Neutral,
                                (if (talk) "Just talk" else if (device) "Only me" else controlNames[shownMode]) to BadgeTone.Play,
                                doorNames.getValue(door) to BadgeTone.Door,
                                if (web) "Browsers welcome" to BadgeTone.Web else null,
                            ))
                        Text(
                            "The list shows the title, the language, the game and how many play, and with the live picture on a small picture of your game. " +
                                "It names no address: players find you through the meeting point. A public room has an invite of its own, which changes when the " +
                                "room closes, so that strangers cannot come back later; your private invite does not lead into it. While playing, the menu shows " +
                                "who knocks, and lets you close the room to newcomers and remove and block a player.",
                            color = Ct.textDim, style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, lineHeight = 17.sp),
                        )
                    }
                    InvitesCard(publicRoom, web, keep.meet, relay)
                    // The way a friend comes, tried alone first
                    if (onTry != null) PillButton(TRY_IT, onTry, kind = "ghost", small = true, icon = "gamepad")
                }
            }
            Column(
                Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = gutter).padding(top = if (screen.short) 12.dp else 20.dp, bottom = 28.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                // Switching: the room's list entry and invites stay as they are, not on this page
                if (wide) Row(Modifier.width(inner), horizontalArrangement = Arrangement.spacedBy(24.dp), verticalAlignment = Alignment.Top) {
                    left()
                    if (!switching) right()
                } else Column(Modifier.width(inner), verticalArrangement = Arrangement.spacedBy(18.dp)) {
                    left()
                    if (!switching) right()
                }
            }
        }
    }
}

/** Items in rows of `columns`, each row as high as its highest (the desktop's GridLayout); `weights` for uneven columns. */
@Composable
private fun <T> Grid(
    items: List<T>, columns: Int, spacing: Dp = 10.dp, weights: List<Float>? = null, cell: @Composable (T, Modifier) -> Unit,
) {
    val n = columns.coerceAtLeast(1)
    Column(verticalArrangement = Arrangement.spacedBy(spacing)) {
        items.chunked(n).forEach { row ->
            if (n == 1) cell(row.first(), Modifier.fillMaxWidth())
            else Row(Modifier.fillMaxWidth().height(IntrinsicSize.Min), horizontalArrangement = Arrangement.spacedBy(spacing)) {
                row.forEachIndexed { i, item -> cell(item, Modifier.weight(weights?.getOrNull(i) ?: 1f).fillMaxHeight()) }
                repeat(n - row.size) { Spacer(Modifier.weight(1f)) }
            }
        }
    }
}

/** Hosting as Alex, with your picture, at the right of the title bar. */
@Composable
private fun HostingAs(name: String, avatar: ByteArray?, showName: Boolean) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        val image = remember(avatar) { avatar?.let { runCatching { android.graphics.BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
        Box(Modifier.size(28.dp).clip(CircleShape).background(Ct.raised), contentAlignment = Alignment.Center) {
            if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.size(28.dp))
            else Text(name.take(1).uppercase(), color = Ct.text, style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, fontWeight = FontWeight.Bold))
        }
        if (showName) Text(
            buildAnnotatedString {
                append("Hosting as ")
                withStyle(SpanStyle(color = Ct.text, fontWeight = FontWeight.Bold)) { append(name) }
            },
            color = Ct.textSoft, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(start = 10.dp).widthIn(max = 220.dp),
            style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp),
        )
    }
}

/** What is about to start, Cancel and Start, as the desktop's bar at the bottom; narrow: the line above the buttons. */
@Composable
private fun HostFooter(summary: String, startText: String, icon: String, enabled: Boolean, onStart: () -> Unit, onCancel: () -> Unit) {
    val screen = LocalCtScreen.current
    val narrow = screen.width < 640.dp
    val line: @Composable (Modifier) -> Unit = { m ->
        Text(summary, color = Ct.textSoft, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = m,
            style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp))
    }
    val buttons: @Composable () -> Unit = {
        Row(horizontalArrangement = Arrangement.spacedBy(14.dp), verticalAlignment = Alignment.CenterVertically) {
            PillButton("Cancel", onClick = onCancel, kind = "ghost")
            PillButton(startText, onClick = onStart, kind = "brand", enabled = enabled, icon = icon)
        }
    }
    val pad = Modifier.fillMaxWidth().padding(horizontal = pageGutter(screen), vertical = if (screen.short) 8.dp else 14.dp)
    if (narrow) Column(pad, verticalArrangement = Arrangement.spacedBy(10.dp), horizontalAlignment = Alignment.End) {
        if (!screen.short) line(Modifier.fillMaxWidth())
        buttons()
    } else Row(pad, verticalAlignment = Alignment.CenterVertically) {
        line(Modifier.weight(1f).padding(end = 14.dp))
        buttons()
    }
}

/** Your room in the list, as the desktop's dashed preview: the game's letter, the title (and the heart), who hosts, its labels. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun RoomPreview(title: String, host: String, game: String, supporter: Boolean, badges: List<Pair<String, BadgeTone>>) {
    Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(18.dp)).background(Ct.ground).dashedFrame(Ct.heading.copy(alpha = 0.55f), 18.dp).padding(14.dp),
        verticalAlignment = Alignment.Top,
    ) {
        LetterTile(game.ifBlank { title }, 64.dp)
        Spacer(Modifier.width(14.dp))
        Column(Modifier.weight(1f)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(title, color = Ct.text, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false),
                    style = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold))
                if (supporter) Text(" ♥", color = Color(0xFFFF8A87), style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.Bold))
            }
            Text(if (game.isNotEmpty()) "$host plays $game" else "Hosted by $host", color = Ct.textSoft, maxLines = 1, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(top = 2.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp))
            FlowRow(Modifier.padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                badges.forEach { (text, tone) -> Badge(text, tone, small = false) }
            }
        }
    }
}

/**
 * The invites, as the desktop's card has them in its order. They come once sharing starts (this
 * device makes a new key for every session): each says what it is for, and where to find it then.
 */
@Composable
private fun InvitesCard(publicRoom: Boolean, web: Boolean, meet: Boolean, relay: Int) {
    PageCard(padding = 16.dp) {
        SectionLabel("Invites")
        Text(
            if (publicRoom) "Players find your room in the list. To send friends straight to it, copy its invite once it runs: it is new for every public session."
            else "Your invites come as you start, each to copy or share from the room's menu while you play. They are new for every session.",
            color = Ct.textSoft, modifier = Modifier.padding(top = 4.dp, bottom = 4.dp),
            style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 18.sp),
        )
        val rows = buildList {
            // The link everybody can open comes first, then the code to say; the others are for the app only
            if (web && meet) add(Triple("Your link", Ct.good, "Opens in any browser, on a phone too: nothing to install. Friends with the app can open it there."))
            if (meet) add(Triple("Room code", Ct.wait, "To say out loud: friends type it at play.controltogether.com or under Join in the app. It works while you host."))
            add(Triple("Internet", Color(0xFFA77BFF), when {
                relay != 0 -> "For friends anywhere, also at home: they join through the relay."
                meet -> "For friends anywhere. With most routers they get in by themselves, through the meeting point."
                else -> "For friends anywhere. The UDP port has to reach this device: forward it in your router."
            }))
            if (relay == 0) add(Triple("Same network", Ct.focus, "For friends in your home network or in the same VPN. Works right away."))
        }
        rows.forEach { (title, dot, line) ->
            Row(Modifier.fillMaxWidth().padding(top = 10.dp).clip(RoundedCornerShape(14.dp)).background(Color.White.copy(alpha = 0.03f))
                .padding(12.dp), verticalAlignment = Alignment.Top) {
                Box(Modifier.padding(top = 6.dp).size(9.dp).clip(CircleShape).background(dot))
                Spacer(Modifier.width(12.dp))
                Column(Modifier.weight(1f)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Text(title, color = Ct.text, modifier = Modifier.weight(1f), style = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold))
                        Text("When you start", color = Ct.textDim, style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.SemiBold))
                    }
                    Text(line, color = Ct.textSoft, modifier = Modifier.padding(top = 2.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 18.sp))
                }
            }
        }
    }
}

/**
 * The relay, as the desktop's card: off, the project's for supporters, or one's own, and what that
 * means; the key and the link are kept in Settings › Hosting.
 */
@Composable
private fun RelayCard(relay: Int, offered: Boolean, supporter: Boolean, keep: Keep, onRelay: (Int) -> Unit) {
    PageCard(padding = 14.dp) {
        Text("Relay", color = Ct.text, style = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold))
        Text(
            when (relay) {
                1 -> "For supporters of the project: its server sends the game to every friend, so this device sends it only once, and a room holds up to 16 players, you included."
                2 -> "A server of yours sends the game to every friend, so this device sends it only once, and a room holds up to 16 players, you included."
                else -> "Friends join this device directly, and its upload carries them all. A relay helps when it cannot."
            },
            color = Ct.textDim, modifier = Modifier.padding(top = 2.dp, bottom = 8.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, lineHeight = 16.sp),
        )
        val modes = if (offered) listOf(0, 1, 2) else listOf(0, 2)
        val names = mapOf(0 to "Off", 1 to "The project's relay", 2 to "Your own relay")
        Segmented(modes.map { names.getValue(it) }, modes.indexOf(relay).coerceAtLeast(0), { onRelay(modes[it]) })
        val note = when (relay) {
            1 -> if (supporter || keep.relayKey.isNotBlank()) "♥ With your ${if (keep.relayKey.isNotBlank()) "access key" else "supporter key"}. If the relay does not take it, friends join this device directly."
                else "Needs your supporter key or an access key, under Settings › Hosting."
            2 -> if (keep.relayLink.isNotBlank()) "Friends join through your relay." else "Paste your relay's link (controltogether-relay://…) under Settings › Hosting."
            else -> ""
        }
        if (note.isNotEmpty()) Text(note, color = if (note.startsWith("♥") || relay == 2 && keep.relayLink.isNotBlank()) Ct.headingSoft else Color(0xFFFBD98C),
            modifier = Modifier.padding(top = 8.dp), style = TextStyle(fontFamily = Jakarta, fontSize = 12.sp, lineHeight = 16.sp))
    }
}
