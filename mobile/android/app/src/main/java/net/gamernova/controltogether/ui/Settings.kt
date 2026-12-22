// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.res.Configuration
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Image
import androidx.compose.foundation.ScrollState
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isCtrlPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.layout.boundsInParent
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.launch
import net.gamernova.controltogether.Keep
import net.gamernova.controltogether.PadState

/** The rumble levels, as the desktop app names them. */
val RumbleNames = listOf("Off", "Very weak", "Weak", "Normal", "Strong", "Very strong")

/** A rumble value (0..255) at one of the levels above: as the desktop app scales it. */
fun rumbleAt(level: Int, value: Int): Int = when (level) {
    0 -> 0
    1 -> value / 5
    2 -> value / 2
    4 -> value * 2
    5 -> value * 5
    else -> value
}.let { if (value > 0 && it == 0 && level > 0) 1 else it.coerceAtMost(255) }

/**
 * Where Settings opens, and what the activity needs to know of it: the page to open at (the start
 * page's You play as opens Your profile; the tests' intent extras), and whether the controller test
 * has the focus (a controller's B and L1 / R1 are the test's then, not Back and the page).
 */
object SettingsNav {
    @Volatile var openAt = ""
    @Volatile var searchFor = ""
    @Volatile var testFocused = false

    /** Settings opens at this page next (its key, as SettingsPageList's). */
    fun at(page: String) { openAt = page }
    internal fun take(): String = openAt.also { openAt = "" }

    /** While Settings is open: to another of its pages now (a page's link, as the desktop's openPage). */
    @Volatile internal var goTo: ((String) -> Unit)? = null
    fun go(page: String) { goTo?.invoke(page) ?: at(page) }
}

/** One page of Settings: its key, its group in the sidebar, its title, the desktop's icon and the line about it. */
internal class SettingsPageDef(val key: String, val group: String, val title: String, val icon: String, val description: String)

/** The pages, in the desktop's groups and order (SettingsView.qml), with the ones only the apps have where they fit. */
internal val SettingsPageList = listOf(
    SettingsPageDef("profile", "", "Your profile", "", "How the other players see you, whether you host or join."),
    SettingsPageDef("style", "", "Your style", "sparkle",
        "How you show up to your friends and in every session: a nameplate round your picture and your name, how you arrive, and your emotes."),
    SettingsPageDef("general", "Playing", "General", "sliders",
        "Notifications, what happens when a session ends, and while you stream."),
    SettingsPageDef("picture", "Playing", "Picture", "monitor", "How the picture is made, and what your screen can show."),
    SettingsPageDef("quality", "Playing", "Stream quality", "gauge",
        "What your consoles and game computers send you. Each kind of console keeps its own values, for at home and away; game computers have theirs at the end."),
    SettingsPageDef("sound", "Playing", "Sound & Wi-Fi", "speaker", "Your speakers and microphone, the game sound, and how the app copes with a weak connection."),
    SettingsPageDef("controllers", "Playing", "Controllers", "gamepad", "The controllers on this device, how their buttons work, and how much they rumble."),
    SettingsPageDef("keyboard", "Playing", "Keyboard & mouse", "keyboard",
        "Play with the keyboard as a controller, and with the mouse too: walk with the keys and aim with the mouse, as in a game on a computer."),
    SettingsPageDef("companion", "Playing", "Companion", "tablet",
        "Another phone or a tablet beside the game as a second screen: scenes, chat, players and more, without the stream menu."),
    SettingsPageDef("voice", "Play Together", "Voice & webcam", "mic", "Everybody in a shared session can talk to and see each other, whether you host or join."),
    SettingsPageDef("friends", "Play Together", "Friends & chats", "people",
        "Friends see whether you are online and what you play, and chat with you outside of sessions. End-to-end encrypted, without an account."),
    SettingsPageDef("overlays", "Play Together", "Overlays", "layers", "What sits on top of the game for you: the players, their webcams and controllers."),
    SettingsPageDef("live", "Play Together", "Live streaming", "broadcast",
        "Stream what you see and hear, straight from this device and without OBS, to one place or several at once. Host and guests each go live on their own; everybody in the session sees who is live."),
    SettingsPageDef("scenes", "Play Together", "Stream scenes", "monitor",
        "Pictures for your stream that are not the game: starting soon, a lobby with everybody's webcams, be right back, play with us, technical difficulties and thanks for watching. Pick one in the stream menu under Scenes; the app fills in the players, the game and the room."),
    SettingsPageDef("sources", "Play Together", "Browser sources", "browser",
        "Put web pages into your stream, as in OBS but without it: alerts, goals, chat, games. On the wide picture, the upright one or both, with their sound."),
    SettingsPageDef("skins", "Play Together", "Controller skins", "gamepad",
        "How your controller looks to everybody in your sessions: on their game picture, in their stream and in OBS. A free colour, or one of the project's skins."),
    SettingsPageDef("twitch", "Play Together", "Twitch", "people",
        "Log in with your Twitch channel to show alerts for follows, subs, bits, raids, channel points and more, in your stream. The app talks to Twitch directly."),
    SettingsPageDef("chat", "Play Together", "Chat", "chat",
        "Everything your viewers write, from all places you stream to, in one chat. Each message carries the sign of its platform."),
    SettingsPageDef("alerts", "Play Together", "Alerts", "heart",
        "A card over your stream for every follow, sub, cheer, raid, channel point reward and more, one after the other, with a sound. Log in under Twitch; Test shows each one without it, and you hear it here."),
    SettingsPageDef("actions", "Play Together", "Viewer actions", "gamepad",
        "Your viewers press a button in the game: with channel points, bits, a sub, a follow or a raid. It is on your own controller, for a moment, one after the other. Off until you switch it on; Stop all is also in the stream menu, under Alerts."),
    SettingsPageDef("elements", "Play Together", "Twitch elements", "tv",
        "What shows on the game picture while you stream. Each one is placed on its own in the app's own stream."),
    SettingsPageDef("network", "Play Together", "Network & invites", "globe",
        "How friends reach this device when you host, and the servers that bring you together. With most routers nothing here has to change."),
    SettingsPageDef("consoles", "Consoles", "Your consoles", "console", "The consoles this app can play, and the ones you hid from the start page."),
    SettingsPageDef("device", "Consoles", "This device", "monitor",
        "Share this device's screen and sound with friends, as you share a console: the picture it sends them."),
    SettingsPageDef("sets", "App", "Setting sets", "copies",
        "Complete sets of settings, each with its own consoles and PSN login: for example one for each person who uses this device."),
    SettingsPageDef("supporter", "App", "Supporter", "heart",
        "Support the project on Ko-fi and get a supporter key: its extras, while the app stays free for everybody."),
    SettingsPageDef("updates", "App", "Updates & logs", "info", "Which version you have, newer ones, and logs for bug reports."),
)

/** What the pages need of the activity: the person, the session, and what opens elsewhere. */
class SettingsEnv(
    val keep: Keep,
    val inGame: Boolean,
    val padName: String,
    val padKind: Int,
    val picture: Int,
    val onPicture: (Int) -> Unit,
    val onVolumes: () -> Unit,
    val onTryRumble: () -> Unit,
    val onLooks: () -> Unit,
    val sharingDevice: Boolean,
    val name: String,
    val avatar: ByteArray?,
    val onName: (String) -> Unit,
    val onPickAvatar: () -> Unit,
    val onClearAvatar: () -> Unit,
    val onFriends: (() -> Unit)?,
    val onDisplay: (() -> Unit)?,
    /** The pages that are the app's web pages, made by the app (SettingsWeb.kt); null: rows with a button. */
    val webPage: ((String) -> SettingsWeb?)? = null,
)

internal val LocalSettingsEnv = staticCompositionLocalOf<SettingsEnv?> { null }
/** Another page of Settings, from a row on this one (the desktop's SettingsView.openPage). */
internal val LocalSettingsGo = staticCompositionLocalOf<(String) -> Unit> { {} }
/** The controller in hand, for the test (it changes with every press). */
internal val LocalSettingsPad = staticCompositionLocalOf { PadState() }

/**
 * Settings, as the desktop's (gui/src/qml/SettingsView.qml): a title bar (back, Saved as you go,
 * Search all settings), the sidebar with your profile on top and the pages in their groups, and the
 * page on the right, at most 920 wide. Under 860 the sidebar is the desktop's icon rail; under 600
 * (a phone upright, the Thor's lower screen) the list of pages comes first, then the page.
 *
 * The remote and a controller: the sidebar is one stop, Up and Down there go through the pages,
 * Right or OK goes into the page; L1 / R1 (Page Up / Page Down) change the page from anywhere; Back
 * goes from the page to the sidebar, then closes. Each change is kept at once.
 */
@Composable
fun SettingsScreen(
    keep: Keep,
    inGame: Boolean,
    pad: PadState,
    padName: String,
    padKind: Int,
    picture: Int,
    onPicture: (Int) -> Unit,
    onVolumes: () -> Unit,
    onTryRumble: () -> Unit,
    onLooks: () -> Unit = {},
    /** This device is shared now: its picture's settings count from the next time. */
    sharingDevice: Boolean = false,
    name: String = "",
    avatar: ByteArray? = null,
    onName: (String) -> Unit = {},
    onPickAvatar: () -> Unit = {},
    onClearAvatar: () -> Unit = {},
    /** Friends' panel over Settings (Friends & chats). */
    onFriends: (() -> Unit)? = null,
    /** The display's options on the game picture (in a friend's session). */
    onDisplay: (() -> Unit)? = null,
    /** Going live, Controller skins, Keyboard & mouse, Friends & chats and Overlays as pages of Settings (SettingsWeb.kt). */
    webPage: ((String) -> SettingsWeb?)? = null,
    onClose: () -> Unit,
) {
    val env = SettingsEnv(keep, inGame, padName, padKind, picture, onPicture, onVolumes, onTryRumble, onLooks, sharingDevice,
        name, avatar, onName, onPickAvatar, onClearAvatar, onFriends, onDisplay, webPage)
    val webs = remember { webPage?.let { SettingsWebHolder(it) } }
    DisposableEffect(webs) { onDispose { webs?.release() } }
    val screen = LocalCtScreen.current
    val narrow = screen.narrow
    val rail = !narrow && !screen.sidebar
    val short = screen.short
    val opened = remember { SettingsNav.take() }
    var page by rememberSaveable { mutableStateOf(SettingsPageList.firstOrNull { it.key == opened }?.key ?: "general") }
    /** A phone: the list of pages shows (rather than a page). */
    var listShown by rememberSaveable { mutableStateOf(opened.isEmpty()) }
    // A page's link to another (Controller skins' "Your style"): to it, on a phone out of the list too
    DisposableEffect(Unit) {
        val go: (String) -> Unit = { key -> if (SettingsPageList.any { it.key == key }) { page = key; listShown = false } }
        SettingsNav.goTo = go
        onDispose { if (SettingsNav.goTo === go) SettingsNav.goTo = null }
    }
    var search by remember { mutableStateOf(SettingsNav.searchFor.also { SettingsNav.searchFor = "" }) }
    /** Every page's rows, made once the search is first used (Collector). */
    var index by remember { mutableStateOf<List<SettingsHit>?>(null) }
    /** A row to show on the page just opened by the search: its title, and whether the keys opened it. */
    var reveal by remember { mutableStateOf<Pair<String, Boolean>?>(null) }
    var pageHasFocus by remember { mutableStateOf(false) }
    var searchHasFocus by remember { mutableStateOf(false) }
    val sideRequester = remember { FocusRequester() }
    val pageRequester = remember { FocusRequester() }
    val searchRequester = remember { FocusRequester() }
    val scope = rememberCoroutineScope()
    val moves = remoteMoves()
    val showingPage = !narrow || !listShown || search.isNotEmpty()
    DisposableEffect(Unit) { onDispose { SettingsNav.testFocused = false } }

    val focusManager = LocalFocusManager.current

    /**
     * The remote onto the page's first control (on a phone the list's first page), as the desktop's focus
     * chain: the next stop after the sidebar, or after the search field where there is no sidebar.
     */
    fun enterPage(fromSide: Boolean = false) {
        scope.launch {
            if (!fromSide) {
                withFrameNanos { }
                withFrameNanos { }
                runCatching { if (narrow) searchRequester.requestFocus() else sideRequester.requestFocus() }
                withFrameNanos { }
            }
            runCatching { focusManager.moveFocus(FocusDirection.Next) }
        }
    }

    fun focusSide() {
        if (narrow) { enterPage(); return }
        scope.launch {
            withFrameNanos { }
            runCatching { sideRequester.requestFocus() }
        }
    }

    fun show(key: String, keys: Boolean = false) {
        search = ""
        page = key
        listShown = false
        if (keys) enterPage()
    }

    fun step(by: Int) {
        val i = SettingsPageList.indexOfFirst { it.key == page }
        val next = SettingsPageList.getOrNull(i + by) ?: return
        val inPage = pageHasFocus
        search = ""
        page = next.key
        listShown = false
        // Off the page that goes: onto the sidebar (on a phone into the new page)
        if (inPage || narrow) focusSide()
    }

    fun back() {
        when {
            search.isNotEmpty() -> { search = ""; focusSide() }
            narrow && !listShown -> { listShown = true }
            !narrow && pageHasFocus -> { runCatching { sideRequester.requestFocus() } }
            else -> onClose()
        }
    }
    BackHandler { back() }

    // The remote comes in on the sidebar's page (the layer would take the first thing, the search field), on a
    // phone on the list: as Settings opens, or with the remote's first press (not while the search field is typed in)
    LaunchedEffect(moves) {
        if (!moves) return@LaunchedEffect
        withFrameNanos { }
        withFrameNanos { }
        if (!pageHasFocus && !searchHasFocus) { if (narrow) enterPage() else runCatching { sideRequester.requestFocus() } }
    }

    CompositionLocalProvider(LocalSettingsEnv provides env, LocalSettingsPad provides pad, LocalSettingsGo provides { key -> show(key, keys = moves) }) {
        Box(
            Modifier
                .fillMaxSize()
                .background(Ct.ground)
                .drawBehind {
                    // A soft purple glow from the top left corner
                    scale(1f, 380f / 900f, pivot = Offset.Zero) {
                        drawRect(Brush.radialGradient(
                            0f to Ct.brandFrom.copy(alpha = 0.14f), 0.7f to Ct.brandFrom.copy(alpha = 0f),
                            center = Offset(0f, -90.dp.toPx()), radius = 900.dp.toPx(),
                        ), size = Size(size.width, 900.dp.toPx()))
                    }
                }
                .remoteLayer("Settings")
                .onPreviewKeyEvent { e ->
                    if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
                    when {
                        (e.key == Key.ButtonL1 || e.key == Key.PageUp) && !SettingsNav.testFocused -> { step(-1); true }
                        (e.key == Key.ButtonR1 || e.key == Key.PageDown) && !SettingsNav.testFocused -> { step(1); true }
                        e.isCtrlPressed && e.key == Key.F -> { runCatching { searchRequester.requestFocus() }; true }
                        else -> false
                    }
                },
        ) {
            Column(Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding()) {
                val gutter = if (screen.tv) 48.dp else if (narrow) 16.dp else 32.dp
                TitleBar(
                    gutter, short, wide = screen.width >= 720.dp, narrow = narrow,
                    search = search, onSearch = { search = it },
                    searchRequester = searchRequester,
                    onSearchFocus = { searchHasFocus = it },
                    onBack = { if (narrow && !listShown && search.isEmpty()) listShown = true else if (search.isNotEmpty()) search = "" else onClose() },
                    onFirst = {
                        val hits = index?.let { found(it, search) }.orEmpty()
                        hits.firstOrNull()?.let { h -> show(h.page, keys = false); reveal = h.title to moves }
                    },
                    onDown = {
                        if (search.isNotEmpty() && !narrow) runCatching { pageRequester.requestFocus() }
                        else if (narrow) runCatching { focusManager.moveFocus(FocusDirection.Next) }
                        else runCatching { sideRequester.requestFocus() }
                    },
                )
                Row(Modifier.weight(1f).fillMaxWidth()) {
                    if (!narrow) Sidebar(
                        current = page, searching = search.isNotEmpty(), rail = rail, short = short,
                        modifier = Modifier.padding(start = if (rail) gutter - 6.dp else gutter).width(if (rail) 56.dp else 264.dp).fillMaxHeight(),
                        requester = sideRequester,
                        onPick = { key -> search = ""; page = key },
                        onEnter = { enterPage(fromSide = true) },
                        onUp = { runCatching { searchRequester.requestFocus() } },
                    )
                    Box(
                        Modifier
                            .weight(1f)
                            .fillMaxHeight()
                            .onFocusChanged { pageHasFocus = it.hasFocus }
                            .focusRequester(pageRequester)
                            .focusGroup(),
                    ) {
                        val start = if (narrow) gutter else if (rail) 18.dp else 28.dp
                        when {
                            search.isNotEmpty() -> SearchResults(search, index, start, gutter) { hit ->
                                show(hit.page)
                                reveal = hit.title to moves
                            }
                            narrow && listShown -> PageList(gutter, onPick = { show(it, keys = moves) })
                            else -> key(page) {
                                val def = SettingsPageList.first { it.key == page }
                                if (webs != null && def.key in SettingsWebPages) {
                                    // A web page has no rows of its own to show the search's
                                    LaunchedEffect(reveal) { if (reveal != null) reveal = null }
                                    SettingsWebPage(def, webs, start, gutter, short)
                                } else PageScroll(def, start, gutter, short, reveal) { reveal = null }
                            }
                        }
                    }
                }
            }
            // The search looks through every page once, out of sight, for their rows
            if (search.isNotEmpty() && index == null) Collector { index = it }
        }
    }
}

// ==================================================================== title bar

@Composable
private fun TitleBar(
    gutter: Dp, short: Boolean, wide: Boolean, narrow: Boolean,
    search: String, onSearch: (String) -> Unit, searchRequester: FocusRequester, onSearchFocus: (Boolean) -> Unit,
    onBack: () -> Unit, onFirst: () -> Unit, onDown: () -> Unit,
) {
    val screen = LocalCtScreen.current
    Column {
        Row(
            Modifier.fillMaxWidth().height(if (short) 54.dp else 64.dp).padding(horizontal = gutter),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            // Back does the same on the remote: out of its way, as the desktop's (Escape)
            val shape = RoundedCornerShape(12.dp)
            Box(
                Modifier
                    .size(if (short) 40.dp else 44.dp)
                    .clip(shape)
                    .background(Color.White.copy(alpha = 0.05f))
                    .border(1.dp, Color.White.copy(alpha = 0.09f), shape)
                    .focusProperties { canFocus = false }
                    .clickable(role = Role.Button, onClickLabel = "Back") { onBack() }
                    .semantics { contentDescription = "Back" },
                contentAlignment = Alignment.Center,
            ) { CtIcon("back", Modifier.size(20.dp)) }
            Text("Settings", color = Ct.text, fontSize = if (narrow) 20.sp else 22.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta, maxLines = 1)
            if (wide) Row(
                Modifier.clip(RoundedCornerShape(13.dp)).background(Ct.good.copy(alpha = 0.10f)).height(26.dp).padding(horizontal = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                CtIcon("check", Modifier.size(13.dp), color = Color(0xFF9FF0CC))
                Text("Saved as you go", color = Color(0xFF9FF0CC), fontSize = 12.sp, fontWeight = FontWeight.Bold, fontFamily = Jakarta, maxLines = 1)
            }
            Spacer(Modifier.weight(1f))
            val fieldWidth = minOf(320.dp, maxOf(150.dp, screen.width * 0.3f))
            SearchField(search, onSearch, searchRequester, Modifier.width(fieldWidth).onFocusChanged { onSearchFocus(it.isFocused) }, onFirst, onDown)
        }
        Box(Modifier.fillMaxWidth().height(1.dp).background(Color.White.copy(alpha = 0.06f)))
    }
}

private val OkKeys = setOf(Key.DirectionCenter, Key.Enter, Key.NumPadEnter, Key.ButtonA)

/**
 * Search all settings: a field with the desktop's magnifier. As the app's fields, the remote's OK
 * opens the keyboard (a touch or a keyboard types at once); Return opens the first setting found,
 * Down goes to what was found or the sidebar.
 */
@Composable
private fun SearchField(value: String, onChange: (String) -> Unit, requester: FocusRequester, modifier: Modifier, onFirst: () -> Unit, onDown: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    var typing by remember { mutableStateOf(false) }
    val config = LocalConfiguration.current
    val keyboard = !RemoteTest.noKeyboard && config.keyboard == Configuration.KEYBOARD_QWERTY &&
        config.hardKeyboardHidden == Configuration.HARDKEYBOARDHIDDEN_NO
    val waits = remoteMoves() && !keyboard && !typing
    val shape = RoundedCornerShape(12.dp)
    BasicTextField(
        value = value,
        onValueChange = onChange,
        singleLine = true,
        readOnly = waits,
        interactionSource = interaction,
        textStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.SemiBold, color = Ct.text),
        cursorBrush = SolidColor(Ct.focus),
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
        keyboardActions = KeyboardActions(onSearch = { onFirst() }),
        modifier = modifier
            .focusRequester(requester)
            .onFocusChanged { f ->
                if (!f.isFocused) typing = false
                else if (waits) note("a text field waits for OK")
            }
            .onPreviewKeyEvent { e ->
                if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
                when {
                    waits && e.key in OkKeys -> { typing = true; note("typing"); true }
                    e.key == Key.DirectionDown -> { onDown(); true }
                    e.key == Key.Escape && value.isNotEmpty() -> { onChange(""); true }
                    else -> false
                }
            }
            .semantics { contentDescription = "Search all settings" },
        decorationBox = { inner ->
            Row(
                Modifier.height(40.dp).clip(shape).background(Ct.field)
                    .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.12f), shape)
                    .padding(horizontal = 12.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                CtIcon("search", Modifier.size(16.dp), color = Ct.textSoft)
                Spacer(Modifier.width(9.dp))
                Box(Modifier.weight(1f), contentAlignment = Alignment.CenterStart) {
                    if (value.isEmpty()) Text("Search all settings", color = Ct.textDim, fontSize = 14.sp, fontFamily = Jakarta, maxLines = 1,
                        overflow = TextOverflow.Ellipsis)
                    inner()
                }
                if (value.isNotEmpty()) {
                    Spacer(Modifier.width(6.dp))
                    Box(Modifier.size(22.dp).clip(CircleShape).background(Color.White.copy(alpha = 0.08f))
                        .focusProperties { canFocus = false }
                        .clickable(role = Role.Button, onClickLabel = "Clear") { onChange("") },
                        contentAlignment = Alignment.Center) {
                        Text("×", color = Ct.textSoft, fontSize = 15.sp, fontWeight = FontWeight.Bold)
                    }
                }
            }
        },
    )
}

// ==================================================================== sidebar, icon rail, list of pages

/**
 * The sidebar (or under 860 its icon rail): your profile on top, then the pages in their groups. For
 * the remote it is one stop, as the desktop's: Up and Down go through the pages (Up from the first to
 * the search field), Right or OK goes into the page.
 */
@Composable
private fun Sidebar(
    current: String, searching: Boolean, rail: Boolean, short: Boolean, modifier: Modifier, requester: FocusRequester,
    onPick: (String) -> Unit, onEnter: () -> Unit, onUp: () -> Unit,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val scroll = rememberScrollState()
    val tops = remember { HashMap<String, Pair<Int, Int>>() }
    var viewport by remember { mutableIntStateOf(0) }
    val index = SettingsPageList.indexOfFirst { it.key == current }
    // The page with the keys on it stays on screen
    LaunchedEffect(current) {
        withFrameNanos { }
        val (top, h) = tops[current] ?: return@LaunchedEffect
        val margin = 8
        if (top - margin < scroll.value) scroll.animateScrollTo((top - margin).coerceAtLeast(0))
        else if (top + h + margin > scroll.value + viewport) scroll.animateScrollTo(top + h + margin - viewport)
    }
    Column(
        modifier
            .onSizeChanged { viewport = it.height }
            .focusRequester(requester)
            .onKeyEvent { e ->
                if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
                when (e.key) {
                    Key.DirectionUp -> { if (index > 0) onPick(SettingsPageList[index - 1].key) else onUp(); true }
                    Key.DirectionDown -> { SettingsPageList.getOrNull(index + 1)?.let { onPick(it.key) }; true }
                    Key.DirectionRight, Key.DirectionCenter, Key.Enter, Key.NumPadEnter, Key.ButtonA -> { onEnter(); true }
                    Key.DirectionLeft -> true
                    else -> false
                }
            }
            .focusable(interactionSource = interaction)
            .semantics { contentDescription = "Settings pages" }
            .verticalScroll(scroll)
            .padding(top = if (short) 12.dp else 18.dp, bottom = 24.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        SettingsPageList.forEachIndexed { i, def ->
            val profile = def.key == "profile"
            val groupStart = !profile && (i == 0 || SettingsPageList[i - 1].group != def.group)
            Column(Modifier.onGloballyPositioned { tops[def.key] = it.boundsInParent().top.toInt() to it.size.height }) {
                if (groupStart) {
                    if (rail) Box(Modifier.fillMaxWidth().height(13.dp), contentAlignment = Alignment.Center) {
                        Box(Modifier.padding(horizontal = 10.dp).fillMaxWidth().height(1.dp).background(Ct.line))
                    } else Box(Modifier.fillMaxWidth().height(if (i <= 1) 26.dp else 32.dp), contentAlignment = Alignment.BottomStart) {
                        Text(def.group.uppercase(), color = Ct.textDim, fontSize = 11.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 1.3.sp,
                            fontFamily = Jakarta, modifier = Modifier.padding(start = 10.dp, bottom = 4.dp))
                    }
                }
                val now = def.key == current && !searching
                val ring = focused && def.key == current
                if (profile) ProfileEntry(now, ring, rail) { onPick(def.key) }
                else PageEntry(def, now, ring, rail) { onPick(def.key) }
                if (profile) Spacer(Modifier.height(6.dp))
            }
        }
        // L1 / R1 change the page, once a controller is there
        val env = LocalSettingsEnv.current
        if (!rail && env != null && env.padName.isNotBlank()) Row(
            Modifier.padding(start = 10.dp, top = 14.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            Keycap("L1")
            Keycap("R1")
            Text("change the page", color = Ct.textDim, fontSize = 12.sp, fontFamily = Jakarta)
        }
    }
}

@Composable
private fun Keycap(text: String) {
    Box(
        Modifier.clip(RoundedCornerShape(6.dp)).background(Ct.raised).border(1.dp, Ct.lineStrong, RoundedCornerShape(6.dp))
            .padding(horizontal = 6.dp, vertical = 2.dp),
    ) { Text(text, color = Ct.text, fontSize = 11.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta) }
}

/** A page in the sidebar: its icon and title, the current one tinted, the remote's one in the focus ring. A tap opens it. */
@Composable
private fun PageEntry(def: SettingsPageDef, current: Boolean, ring: Boolean, rail: Boolean, onClick: () -> Unit) {
    val shape = RoundedCornerShape(10.dp)
    Row(
        Modifier
            .fillMaxWidth()
            .height(36.dp)
            .clip(shape)
            .background(if (current) Ct.brandFrom.copy(alpha = 0.20f) else Color.Transparent)
            .then(if (ring) Modifier.border(2.dp, Ct.focus, shape) else Modifier)
            .pointerInput(def.key) { detectTapGestures { onClick() } }
            .semantics { role = Role.Tab; contentDescription = def.title }
            .padding(horizontal = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = if (rail) Arrangement.Center else Arrangement.spacedBy(10.dp),
    ) {
        CtIcon(def.icon, Modifier.size(17.dp), color = if (current) Color(0xFFCDB6FF) else Color(0xFFA9A4C8))
        if (!rail) Text(def.title, color = if (current) Color.White else Color(0xFFD9D5F2), fontSize = 14.sp,
            fontWeight = if (current) FontWeight.ExtraBold else FontWeight.SemiBold, fontFamily = Jakarta, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** Your profile on top of the sidebar: picture, name, and what is set there. */
@Composable
private fun ProfileEntry(current: Boolean, ring: Boolean, rail: Boolean, onClick: () -> Unit) {
    val env = LocalSettingsEnv.current
    val name = env?.name?.trim().orEmpty()
    val shape = RoundedCornerShape(14.dp)
    Row(
        Modifier
            .fillMaxWidth()
            .height(if (rail) 48.dp else 58.dp)
            .clip(shape)
            .background(if (current) Ct.brandFrom.copy(alpha = 0.16f) else Ct.card)
            .border(if (ring || current) 2.dp else 1.dp, if (ring) Ct.focus else if (current) Ct.brandFrom else Ct.line, shape)
            .pointerInput(Unit) { detectTapGestures { onClick() } }
            .semantics { role = Role.Tab; contentDescription = "Your profile" }
            .padding(horizontal = if (rail) 0.dp else 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = if (rail) Arrangement.Center else Arrangement.spacedBy(10.dp),
    ) {
        ProfilePicture(env?.avatar, name.ifEmpty { "Guest" }, 36.dp)
        if (!rail) {
            Column(Modifier.weight(1f)) {
                Text(name.ifEmpty { "Your name" }, color = if (name.isEmpty()) Ct.textSoft else Ct.text, fontSize = 14.sp,
                    fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta, maxLines = 1, overflow = TextOverflow.Ellipsis)
                Text("Your name and picture", color = if (current) Color(0xFFCDC8EA) else Ct.textDim, fontSize = 12.sp, fontFamily = Jakarta,
                    maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            CtIcon("chevron-right", Modifier.size(16.dp), color = if (current) Color(0xFFCDB6FF) else Ct.textDim)
        }
    }
}

/** A round picture of someone, or their initial on the app's gradient (the desktop's Avatar). */
@Composable
internal fun ProfilePicture(bytes: ByteArray?, name: String, size: Dp, modifier: Modifier = Modifier) {
    val image = remember(bytes) { bytes?.let { runCatching { android.graphics.BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    Box(
        modifier.size(size).clip(CircleShape).background(Brush.linearGradient(listOf(Ct.brandFrom, Ct.brandTo))),
        contentAlignment = Alignment.Center,
    ) {
        if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.size(size))
        else Text(name.trim().take(1).uppercase().ifEmpty { "?" }, color = Color.White, fontSize = (size.value * 0.42f).sp,
            fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta)
    }
}

/** A phone: the pages one under the other in their groups, your profile on top; a tap (or OK) opens one. */
@Composable
private fun PageList(gutter: Dp, onPick: (String) -> Unit) {
    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = gutter).padding(top = 14.dp, bottom = 28.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        val env = LocalSettingsEnv.current
        val name = env?.name?.trim().orEmpty()
        ListEntry(
            onClick = { onPick("profile") }, tall = true,
            lead = { ProfilePicture(env?.avatar, name.ifEmpty { "Guest" }, 40.dp) },
            title = name.ifEmpty { "Your name" }, subtitle = "Your name and picture",
        )
        SettingsPageList.drop(1).groupBy { it.group }.forEach { (group, defs) ->
            if (group.isNotEmpty()) GroupLabel(group, Modifier.padding(start = 4.dp, top = 12.dp, bottom = 2.dp))
            val shape = RoundedCornerShape(18.dp)
            Column(Modifier.fillMaxWidth().clip(shape).background(Ct.card).border(1.dp, Ct.line, shape)) {
                defs.forEachIndexed { i, def ->
                    if (i > 0) Box(Modifier.fillMaxWidth().height(1.dp).background(Color.White.copy(alpha = 0.06f)))
                    ListEntry(onClick = { onPick(def.key) }, lead = { CtIcon(def.icon, Modifier.size(19.dp), color = Color(0xFFCDB6FF)) }, title = def.title)
                }
            }
        }
    }
}

@Composable
private fun ListEntry(onClick: () -> Unit, lead: @Composable () -> Unit, title: String, subtitle: String = "", tall: Boolean = false) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(if (tall) 16.dp else 18.dp)
    Row(
        Modifier
            .fillMaxWidth()
            .heightIn(min = if (tall) 62.dp else 52.dp)
            .then(if (tall) Modifier.clip(shape).background(Ct.card).border(1.dp, Ct.line, shape) else Modifier)
            .then(if (focused) Modifier.border(2.dp, Ct.focus, shape) else Modifier)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 16.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        Box(Modifier.width(if (tall) 40.dp else 22.dp), contentAlignment = Alignment.Center) { lead() }
        Column(Modifier.weight(1f)) {
            Text(title, color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta, maxLines = 1, overflow = TextOverflow.Ellipsis)
            if (subtitle.isNotEmpty()) Text(subtitle, color = Ct.textDim, fontSize = 12.sp, fontFamily = Jakarta, maxLines = 1)
        }
        CtIcon("chevron-right", Modifier.size(16.dp), color = Ct.textDim)
    }
}

// ==================================================================== a page

/** The page shown: its heading and groups, scrolled, at most 920 wide; a row found by the search is scrolled to and lit up. */
@Composable
private fun PageScroll(def: SettingsPageDef, start: Dp, gutter: Dp, short: Boolean, reveal: Pair<String, Boolean>?, onRevealed: () -> Unit) {
    val scroll = rememberScrollState()
    val state = remember { SettingsPageState() }
    var viewport by remember { mutableIntStateOf(0) }
    LaunchedEffect(reveal) {
        val (title, keys) = reveal ?: return@LaunchedEffect
        // Laid out first (a page just shown, and what it makes as it opens)
        repeat(3) { withFrameNanos { } }
        val row = state.rows[title]
        val content = state.content
        if (row != null && content != null && row.isAttached && content.isAttached) {
            val y = content.localPositionOf(row, Offset.Zero).y.toInt()
            scroll.animateScrollTo((y - viewport / 4).coerceIn(0, scroll.maxValue))
            if (keys) runCatching { state.requesters[title]?.requestFocus() }
            onRevealed()
            state.light(title)
        } else onRevealed()
    }
    Box(
        Modifier
            .fillMaxSize()
            .onSizeChanged { viewport = it.height }
            .scrollBar(scroll),
    ) {
        Column(
            Modifier
                .fillMaxSize()
                .verticalScroll(scroll)
                .onGloballyPositioned { state.content = it }
                .padding(start = start, end = gutter, top = if (short) 12.dp else 18.dp, bottom = 32.dp),
        ) {
            Column(Modifier.widthIn(max = 920.dp).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(if (short) 14.dp else 18.dp)) {
                SettingsHeading(def.title, def.description, short)
                CompositionLocalProvider(LocalSettingsPage provides state, LocalSettingsPageDef provides def) {
                    SettingsPageBody(def.key)
                }
            }
        }
    }
}

/** A thin bar at the right while the page is longer than the screen (the desktop's scroll bar). */
private fun Modifier.scrollBar(scroll: ScrollState): Modifier = drawWithContent {
    drawContent()
    val max = scroll.maxValue
    if (max <= 0 || max == Int.MAX_VALUE) return@drawWithContent
    val h = size.height
    val total = h + max
    val bar = (h * h / total).coerceAtLeast(32.dp.toPx())
    val y = (h - bar) * scroll.value / max
    val w = 4.dp.toPx()
    drawRoundRect(Color.White.copy(alpha = 0.16f), Offset(size.width - w - 3.dp.toPx(), y), Size(w, bar),
        androidx.compose.ui.geometry.CornerRadius(w / 2))
}

// ==================================================================== the search

/** The rows that have every word typed (in their title, line, keywords, group or page), the ones with the first word in their title first. */
private fun found(all: List<SettingsHit>, text: String): List<SettingsHit> {
    val words = text.lowercase().split(Regex("\\s+")).filter { it.isNotEmpty() }
    if (words.isEmpty()) return emptyList()
    val first = words[0]
    return all.filter { r -> words.all { r.words.contains(it) } }
        .distinctBy { it.page + "\u0000" + it.title }
        .sortedByDescending { it.title.lowercase().contains(first) }
        .take(40)
}

/** What the search found, as the desktop's: each setting with its page and group; a tap or OK opens its page at it. */
@Composable
private fun SearchResults(text: String, index: List<SettingsHit>?, start: Dp, gutter: Dp, onOpen: (SettingsHit) -> Unit) {
    val hits = remember(text, index) { index?.let { found(it, text) } }
    val scroll = rememberScrollState()
    Box(Modifier.fillMaxSize().scrollBar(scroll)) {
        Column(
            Modifier.fillMaxSize().verticalScroll(scroll).padding(start = start, end = gutter, top = 18.dp, bottom = 32.dp),
        ) {
            Column(Modifier.widthIn(max = 920.dp).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(16.dp)) {
                SettingsHeading(
                    "Search: “$text”",
                    when {
                        hits == null -> "Looking through every page…"
                        hits.isEmpty() -> "No setting goes by that. Try another word, or look through the pages."
                        hits.size == 1 -> "One setting."
                        else -> "${hits.size} settings."
                    },
                    short = false,
                )
                if (!hits.isNullOrEmpty()) {
                    val shape = RoundedCornerShape(18.dp)
                    Column(Modifier.fillMaxWidth().clip(shape).background(Ct.card).border(1.dp, Ct.line, shape)) {
                        hits.forEachIndexed { i, hit ->
                            if (i > 0) Box(Modifier.fillMaxWidth().height(1.dp).background(Color.White.copy(alpha = 0.06f)))
                            Hit(hit) { onOpen(hit) }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun Hit(hit: SettingsHit, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(18.dp)
    Row(
        Modifier
            .fillMaxWidth()
            .then(if (focused) Modifier.border(2.dp, Ct.focus, shape) else Modifier)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 18.dp, vertical = 11.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(hit.title, color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta)
            Text(if (hit.group.isNotEmpty()) "${hit.pageTitle}  ›  ${hit.group}" else hit.pageTitle, color = Ct.headingSoft, fontSize = 12.sp,
                fontWeight = FontWeight.Bold, fontFamily = Jakarta, maxLines = 1, overflow = TextOverflow.Ellipsis)
            if (hit.subtitle.isNotEmpty()) Text(hit.subtitle, color = Ct.textDim, fontSize = 13.sp, fontFamily = Jakarta, maxLines = 2,
                overflow = TextOverflow.Ellipsis)
        }
        Spacer(Modifier.width(14.dp))
        CtIcon("chevron-right", Modifier.size(16.dp), color = Ct.textDim)
    }
}

/**
 * Every page made once out of sight (nothing drawn, nothing the remote can reach), so that their
 * rows tell the search what they are called; then gone again.
 */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
private fun Collector(onDone: (List<SettingsHit>) -> Unit) {
    val rows = remember { mutableStateListOf<SettingsHit>() }
    LaunchedEffect(Unit) {
        repeat(3) { withFrameNanos { } }
        onDone(rows.toList())
    }
    Box(
        Modifier
            .size(1.dp)
            .alpha(0f)
            .clipToBounds()
            .clearAndSetSemantics { }
            .focusProperties { enter = { FocusRequester.Cancel } }
            .focusGroup(),
    ) {
        CompositionLocalProvider(LocalSettingsCollect provides rows) {
            SettingsPageList.forEach { def ->
                CompositionLocalProvider(LocalSettingsPageDef provides def) {
                    key(def.key) { SettingsPageBody(def.key) }
                }
            }
        }
    }
}
