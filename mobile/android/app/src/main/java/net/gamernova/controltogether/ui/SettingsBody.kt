// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.Manifest
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.focusable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.ContextCompat
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.BuildConfig
import net.gamernova.controltogether.FriendsNotify
import net.gamernova.controltogether.HostKeep
import net.gamernova.controltogether.HostNative
import net.gamernova.controltogether.LiveStream
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.Options
import net.gamernova.controltogether.PadState
import net.gamernova.controltogether.RoomLinks
import org.json.JSONObject

/*
 * Each page of Settings (Settings.kt's SettingsPageList), its groups in the desktop's order. The
 * groups that are long live in the files of their part: SettingsMore.kt and SettingsRendering.kt
 * (Picture), OwnSettings.kt (Stream quality, Your consoles), GuestSettings.kt (Controllers, Voice &
 * webcam, General's session parts), SettingsPages.kt (Sound & Wi-Fi, Network & invites, This device,
 * Setting sets, Logs), Updates.kt, SettingsProfile.kt.
 */

internal val SmallPad = PaddingValues(horizontal = 14.dp, vertical = 8.dp)

@Composable
internal fun SettingsPageBody(key: String) {
    when (key) {
        "profile" -> ProfilePage()
        "general" -> { NotificationsSettings(); SessionGroups() }
        "picture" -> { PictureDecodingGroups(); PlayingTogetherGroup(); RenderingGroups(); ColourGroup() }
        "quality" -> StreamQualityGroups()
        "sound" -> { DevicesGroup(); GameSoundGroup(); PressSoundsGroup(); CleanerVoiceGroup(); WeakConnectionGroup() }
        "controllers" -> { ConnectedNowGroup(); ButtonsGroup(); RumbleGroup(); TouchpadGroup() }
        "keyboard" -> KeysGroup()
        "companion" -> CompanionGroup()
        "voice" -> VoiceGroups()
        "friends" -> FriendsGroup()
        "overlays" -> OverlaysGroup()
        "live", "scenes", "sources", "twitch", "chat", "alerts", "actions", "elements" -> LivePageGroup(key)
        "skins" -> SkinsGroup()
        "style" -> StyleGroup()
        "network" -> { NetworkGroup(); HostingGroup(); YourConnectionGroup(); AutomationGroup() }
        "consoles" -> YourConsolesGroup()
        "device" -> ThisDeviceGroup()
        "sets" -> SetsGroup()
        "supporter" -> { SupporterKeyGroup(); RoomLinkGroup() }
        "updates" -> { UpdatesGroup(); LogsGroup(); AboutGroup() }
    }
}

// ==================================================================== General

/**
 * General › Notifications: friends' news while the app is not on the screen (FriendsNotify), as the
 * desktop's. On by default; Android 13 and newer ask for the permission when it is switched on, and
 * where Android does not allow them, its own page for the app's notifications is one button away.
 */
@Composable
private fun NotificationsSettings() {
    val context = LocalContext.current
    var wanted by remember { mutableStateOf(FriendsNotify.wanted(context)) }
    var allowed by remember { mutableStateOf(FriendsNotify.allowed(context)) }
    val windowFocused = LocalWindowInfo.current.isWindowFocused
    LaunchedEffect(windowFocused) { if (windowFocused) allowed = FriendsNotify.allowed(context) }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { allowed = FriendsNotify.allowed(context) }
    LaunchedEffect(allowed) { FriendsNotify.syncWork(context) }
    val on = wanted && allowed
    fun allow() {
        if (Build.VERSION.SDK_INT >= 33 && !FriendsNotify.asked(context) &&
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            FriendsNotify.setAsked(context)
            ask.launch(Manifest.permission.POST_NOTIFICATIONS)
        } else {
            runCatching { context.startActivity(FriendsNotify.systemSettings(context)) }
        }
    }
    val options = remember { Options(context) }
    var words by remember { mutableStateOf(options.notifyWords) }
    SGroup("Notifications") {
        SToggle(
            "Notifications",
            when {
                !wanted -> "Off: you see friends' news when you open the app."
                !allowed -> "Android does not show ControlTogether's notifications yet. Allow them, and friends' news comes while the app is closed too."
                else -> "Friend requests, new messages and friends who start hosting, also while the app is closed. " +
                    "Android lets the app look about every 15 minutes, less often while the device rests, so news can come that much later. " +
                    "Never while you are Busy."
            },
            on, keywords = "notify alerts friends messages news background",
        ) { want ->
            wanted = want
            FriendsNotify.setWanted(context, want)
            if (want && !allowed) allow()
        }
        if (wanted && !allowed) SBlock { CtButton("Allow notifications", onClick = { allow() }, padding = SmallPad) }
        SToggle("Show the words in notifications", "Off, a notification says who wrote, not what. On, anyone who sees your screen can read it.",
            words, enabled = on, keywords = "message text preview private", sub = true) { words = it; options.notifyWords = it }
    }
}

// ==================================================================== Picture

/** Picture › Playing together: the picture at a friend's (also in the stream menu). */
@Composable
private fun PlayingTogetherGroup() {
    val env = LocalSettingsEnv.current ?: return
    var picture by remember { mutableIntStateOf(env.picture) }
    SGroup("Playing together") {
        SChoice(
            "Picture at a friend's",
            "Auto takes the console's own picture while your connection carries it, else a smaller one the host makes. Also in the stream menu.",
            listOf("Auto", "Original", "Smaller"), picture, keywords = "resolution quality smaller original guest join",
        ) { picture = it; env.onPicture(it) }
        if (env.inGame) SNote("The picture size changes at the next join.")
    }
}

// ==================================================================== Sound & Wi-Fi

/** Sound & Wi-Fi › Game sound: its volume, the sound buffer, the console's microphone. */
@Composable
private fun GameSoundGroup() {
    val env = LocalSettingsEnv.current ?: return
    var game by remember { mutableIntStateOf(env.keep.gameVolume) }
    SGroup("Game sound") {
        SSlider("Volume", "What the console or computer plays.", game.toFloat(), 0f..100f, 5f, if (game == 0) "Off" else "$game %",
            keywords = "audio loudness game sound", width = 210.dp, textMinimum = 140.dp) {
            game = it.toInt(); env.keep.gameVolume = game; env.onVolumes()
        }
        SoundBufferRow() // GuestSettings.kt
        ConsoleMicOptions() // OwnSettings.kt
    }
}

/**
 * Sound & Wi-Fi › Friends' controllers: the others' button presses heard while a session shows everybody's
 * controller (web/js/presssounds.js, played by the display), and how loud, as the desktop's.
 */
@Composable
private fun PressSoundsGroup() {
    val env = LocalSettingsEnv.current ?: return
    var on by remember { mutableStateOf(env.keep.pressSounds) }
    var volume by remember { mutableIntStateOf(env.keep.pressVolume) }
    SGroup("Friends' controllers") {
        SToggle("Hear their button presses",
            "While a session shows everybody's controller: each friend's presses, from where their controller is drawn, as if they sat next to you. Yours stay silent. Also in your live stream.",
            on, keywords = "controller sounds clicks buttons presses friends") {
            on = it; env.keep.pressSounds = it; env.onVolumes()
        }
        SSlider("Volume", "", volume.toFloat(), 0f..100f, 5f, if (volume == 0) "Off" else "$volume %", enabled = on, sub = true,
            keywords = "controller sounds clicks loudness", width = 210.dp, textMinimum = 140.dp) {
            volume = it.toInt(); env.keep.pressVolume = volume; env.onVolumes()
        }
    }
}

/**
 * Sound & Wi-Fi's Stream statistics (in its Weak connection group, as the desktop's): off, a compact
 * line of what is chosen here, or every number; the stats button in the session's menu steps through
 * them too. While hosting, the guests' too.
 */
@Composable
internal fun StatsRows() {
    val env = LocalSettingsEnv.current ?: return
    val keep = env.keep
    var level by remember { mutableIntStateOf(keep.statsLevel) }
    var items by remember { mutableIntStateOf(keep.statsItems) }
    SChoice(
        "Stream statistics while playing",
        when (level) {
            1 -> "One small line of what you choose below."
            2 -> "Every number on a card."
            else -> "The stats button in the stream menu steps through these too."
        },
        listOf("Off", "Compact", "Detailed"), level, keywords = "stats bitrate latency fps packet loss numbers compact detailed", textMinimum = 180.dp,
    ) { level = it; keep.statsLevel = it }
    if (level == 1) {
        // What this app measures: no game computer's encoder here
        val choices = remember {
            runCatching {
                val a = org.json.JSONArray(net.gamernova.controltogether.RoomNative.text(net.gamernova.controltogether.RoomNative.statsItems(net.gamernova.controltogether.RoomNative.STATS_ENCODER)))
                (0 until a.length()).map { a.getJSONObject(it) }.map { Triple(it.optInt("bit"), it.optString("title"), it.optString("text")) }
            }.getOrDefault(emptyList())
        }
        choices.forEach { (bit, title, text) ->
            SToggle(title, text, items and bit != 0, sub = true) { on -> items = if (on) items or bit else items and bit.inv(); keep.statsItems = items }
        }
    }
    GuestStatsRows(level)
}

/** While hosting: the guests' statistics too, and in Compact what each guest's line shows (as the desktop's). */
@Composable
private fun GuestStatsRows(level: Int) {
    val context = LocalContext.current
    val hostKeep = remember { HostKeep(context) }
    var guests by remember { mutableStateOf(hostKeep.guestStats) }
    var items by remember { mutableIntStateOf(hostKeep.guestItems) }
    val choices = remember {
        runCatching {
            val a = org.json.JSONArray(HostNative.text(HostNative.guestStatsItems()))
            (0 until a.length()).map { a.getJSONObject(it) }.map { Triple(it.optInt("bit"), it.optString("title"), it.optString("text")) }
        }.getOrDefault(emptyList())
    }
    if (level <= 0) return
    SToggle("Your guests too", "While you host: a line for each guest, or in Detailed a card with every number and their frame times.", guests,
        keywords = "host guests statistics each guest") { guests = it; hostKeep.guestStats = it }
    if (level != 1 || !guests) return
    SRow("Each guest's line", "What it shows after the guest's name. A dot in front says how they do: green, amber or red.")
    choices.forEach { (bit, title, text) ->
        SToggle(title, text, items and bit != 0, sub = true) { on ->
            items = if (on) items or bit else items and bit.inv()
            hostKeep.guestItems = items
        }
    }
}

// ==================================================================== Controllers

/** Controllers › Connected now: the controller in hand and its test (every button lights up), teaching it its buttons. */
@Composable
private fun ConnectedNowGroup() {
    val env = LocalSettingsEnv.current ?: return
    SGroup("Connected now") {
        SItem("Controller test", "Press a button or move a stick on your controller: it lights up here.", "test buttons sticks triggers controller connected pad") {
            SBlock {
                Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                        Box(Modifier.size(40.dp).clip(RoundedCornerShape(12.dp)).background(Ct.raised), contentAlignment = Alignment.Center) {
                            CtIcon("gamepad", Modifier.size(20.dp), color = Color(0xFFCDB6FF))
                        }
                        Column(Modifier.weight(1f)) {
                            Text(env.padName.ifBlank { "No controller yet" }, color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold,
                                fontFamily = Jakarta, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            Text("Press a button or move a stick: it lights up below. Connect one by cable or Bluetooth.", color = Ct.textDim,
                                fontSize = 13.sp, lineHeight = 18.sp, fontFamily = Jakarta)
                        }
                    }
                    PadTest(LocalSettingsPad.current, env.padKind)
                }
            }
        }
        GuestControllerOptions(env.inGame, otherPad = env.padKind == Native.CONTROLLER_OTHER) // GuestSettings.kt
    }
}

/** Controllers › Rumble: its strength (the desktop's levels on a slider, Try), and a DualSense on a cable (haptics and triggers). */
@Composable
private fun RumbleGroup() {
    val env = LocalSettingsEnv.current ?: return
    var level by remember { mutableIntStateOf(env.keep.rumbleLevel) }
    var cable by remember { mutableStateOf(net.gamernova.controltogether.DualSense.cableWanted) }
    SGroup("Rumble") {
        SRow("Rumble strength", "For controllers without haptics.", "vibration vibrate force feedback intensity weak strong off", textMinimum = 150.dp) {
            CtSlider(level.toFloat(), { level = it.toInt().coerceIn(0, 5); env.keep.rumbleLevel = level }, 0f..5f, 1f, Modifier.weight(1f, fill = false),
                valueText = RumbleNames[level], valueWidth = 80.dp, label = "Rumble strength", width = 210.dp)
            CtButton("Try", primary = false, enabled = level > 0, onClick = env.onTryRumble, padding = SmallPad)
        }
        SToggle(
            "DualSense on a cable",
            "Connected by USB, your DualSense plays the game's haptics and adaptive triggers (Android asks once). " +
                "Over Bluetooth Android lets apps only rumble it: the haptics become rumble, the triggers stay plain.",
            cable, keywords = "dualsense haptics adaptive triggers usb cable bluetooth",
        ) { cable = it; net.gamernova.controltogether.DualSense.cableWanted = it }
    }
}

/**
 * What the app reads from the controller in hand: its buttons light up, the sticks and triggers move.
 * With the focus on it every button is the test's, B, L1 and R1 too (MainActivity: not Back, not the
 * page); the D-pad moves on.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun PadTest(pad: PadState, kind: Int) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    DisposableEffect(Unit) { onDispose { SettingsNav.testFocused = false } }
    val xbox = kind == Native.CONTROLLER_XBOX || kind == Native.CONTROLLER_OTHER
    val names = if (xbox) listOf(
        Native.CROSS to "A", Native.CIRCLE to "B", Native.SQUARE to "X", Native.TRIANGLE to "Y",
        Native.L1 to "LB", Native.R1 to "RB", Native.L3 to "LS", Native.R3 to "RS",
        Native.SHARE to "View", Native.OPTIONS to "Menu", Native.PS to "Guide",
    ) else listOf(
        Native.CROSS to "✕", Native.CIRCLE to "○", Native.SQUARE to "□", Native.TRIANGLE to "△",
        Native.L1 to "L1", Native.R1 to "R1", Native.L3 to "L3", Native.R3 to "R3",
        Native.SHARE to if (kind == Native.CONTROLLER_DUALSENSE) "Create" else "Share", Native.OPTIONS to "Options",
        Native.TOUCHPAD to "Touchpad", Native.PS to "PS",
    )
    val arrows = listOf(Native.UP to "↑", Native.DOWN to "↓", Native.LEFT to "←", Native.RIGHT to "→")
    val shape = RoundedCornerShape(14.dp)
    Column(
        Modifier.fillMaxWidth().clip(shape).background(Ct.field).border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Ct.line, shape)
            .onFocusChanged { SettingsNav.testFocused = it.isFocused }
            .focusable(interactionSource = interaction)
            .semantics { contentDescription = "Controller test" }
            .padding(14.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(14.dp)) {
            Stick(pad.lx, pad.ly, pad.buttons and Native.L3 != 0)
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Trigger(if (xbox) "LT" else "L2", pad.l2)
                Trigger(if (xbox) "RT" else "R2", pad.r2)
            }
            Stick(pad.rx, pad.ry, pad.buttons and Native.R3 != 0)
        }
        FlowRow(Modifier.padding(top = 12.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            (arrows + names).forEach { (bit, label) -> PadKey(label, pad.buttons and bit != 0) }
        }
        if (focused) Text("Every button is tested here, B, L1 and R1 too. The D-pad moves on.", color = Ct.headingSoft, fontSize = 12.sp,
            fontFamily = Jakarta, modifier = Modifier.padding(top = 10.dp))
    }
}

@Composable
private fun PadKey(label: String, down: Boolean) {
    Box(
        Modifier.clip(RoundedCornerShape(999.dp))
            .background(if (down) Ct.focus.copy(alpha = 0.22f) else Ct.raised)
            .border(1.dp, if (down) Ct.focus else Ct.lineStrong, RoundedCornerShape(999.dp))
            .padding(horizontal = 11.dp, vertical = 5.dp),
    ) {
        Text(label, color = if (down) Color.White else Ct.textSoft, fontSize = 12.sp, fontWeight = FontWeight.Bold, fontFamily = Jakarta)
    }
}

@Composable
private fun Trigger(label: String, value: Int) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(label, color = Ct.textSoft, fontSize = 12.sp, fontWeight = FontWeight.Bold, fontFamily = Jakarta, modifier = Modifier.width(30.dp))
        Box(Modifier.weight(1f).height(8.dp).clip(RoundedCornerShape(999.dp)).background(Ct.raised)) {
            Box(Modifier.fillMaxWidth(value.coerceIn(0, 255) / 255f).height(8.dp).clip(RoundedCornerShape(999.dp)).background(Ct.buttonGradient))
        }
    }
}

@Composable
private fun Stick(x: Int, y: Int, pressed: Boolean) {
    Canvas(Modifier.size(64.dp)) {
        val r = size.minDimension / 2
        val c = Offset(size.width / 2, size.height / 2)
        drawCircle(Ct.raised, r, c)
        drawCircle(if (pressed) Ct.focus else Ct.lineStrong, r - 1f, c, style = Stroke(width = 2f))
        val dot = Offset(c.x + x / 32767f * (r - 10f), c.y + y / 32767f * (r - 10f))
        drawCircle(if (pressed) Ct.focus else Color.White, 9.dp.toPx() / 1.6f, dot)
    }
}

// ==================================================================== Play Together

/** Friends & chats: the friends and their settings are in the friends panel; it opens from here. */
@Composable
private fun FriendsGroup() {
    val env = LocalSettingsEnv.current ?: return
    SGroup("Friends") {
        SRow(
            "Friends and chats",
            "Your friends, chats, groups and plans. Their settings (what friends see, your friend link, your devices, the backup) are in the panel, under its settings button.",
            "friends chats backup friend link status read receipts blocked devices",
        ) {
            CtButton("Open friends", onClick = { env.onFriends?.invoke() }, enabled = env.onFriends != null, padding = SmallPad, icon = "people")
        }
    }
}

/** Companion: its page is a web page (SettingsWeb.kt); these are its rows for the search. */
@Composable
private fun CompanionGroup() {
    SGroup("") {
        SRow("Companion", "Another phone, a tablet or a computer’s browser as a second screen that shows this app and works it.",
            "companion second screen phone tablet control panel remote browser") {}
        SRow("Connect a device", "Scan the code with its camera. No app is needed, it opens in the browser.", "qr code scan pair connect link") {}
        SRow("Your devices", "The ones you let in, and what each may do.", "devices rights forget rename") {}
    }
}

/** Overlays: the display on the game picture, whose options open over the game in a session. */
@Composable
private fun OverlaysGroup() {
    val env = LocalSettingsEnv.current ?: return
    SGroup("On your game picture", note = "only you see it") {
        SRow(
            "The display on the game picture",
            if (env.onDisplay != null) "Players, webcams and controllers over the game: what it shows, its style and where each sits. Opens over the game."
            else "Players, webcams and controllers over the game: what it shows, its style and where each sits. In a session, here or in the stream menu.",
            "overlay hud display players webcams controllers arrange style see-through",
        ) {
            CtButton("Options…", primary = false, enabled = env.onDisplay != null, onClick = { env.onDisplay?.invoke() }, padding = SmallPad)
        }
    }
}

/** The live pages (Live streaming, Stream scenes, Browser sources, Twitch, Chat, Alerts, Viewer actions, Twitch elements): their page of livesettings.html. */
@Composable
private fun LivePageGroup(key: String) {
    val context = LocalContext.current
    val (title, text, hash, words) = when (key) {
        "scenes" -> listOf("Stream scenes", "Starting soon, the lobby, be right back, play with us, technical difficulties and thanks for watching: their look, music and what they say.", "scenes",
            "scenes starting soon lobby brb be right back countdown music look")
        "sources" -> listOf("Browser sources", "Web pages in your stream: alerts, goals, chat, games. Where they lie, on which picture, and their sound.", "sources",
            "browser source web page overlay alerts goal chat widget obs url address sound streamelements streamlabs")
        "twitch" -> listOf("Twitch", "Log in with your channel, what the app may do there, and your stream in the room list.", "twitch",
            "twitch login channel account events room list")
        "chat" -> listOf("Chat", "Everything your viewers write in one chat: how each platform comes in, and what the stream shows of it.", "chat",
            "chat messages viewers twitch youtube tiktok merged sign links hidden words join queue write")
        "alerts" -> listOf("Alerts", "Which events show a card, its look and sound, how long each stays, and a test of each.", "alerts",
            "alerts follow sub cheer bits raid channel points sound test")
        "actions" -> listOf("Viewer actions", "Which button your viewers may press, for what, how long, and Stop all.", "actions",
            "viewer actions channel points press button bits raid")
        "elements" -> listOf("Twitch elements", "The latest follower, sub and cheer, goals and the chat on the game picture, each placed on its own.", "elements",
            "twitch elements latest follower goal chat overlay")
        else -> listOf("Live streaming", "Where to (Twitch or another service, the stream key), the quality, and what goes into the stream.", "streaming",
            "live stream twitch rtmp key bitrate go live obs")
    }
    SGroup("") {
        SRow(title, text, words) {
            CtButton("Open", onClick = {
                LiveStream.openSettings(context)
                LiveStream.settingsPage?.js("location.hash='#$hash'")
            }, padding = SmallPad, trailingIcon = "forward")
        }
    }
}

/** Controller skins: the looks page (looks.html), with the supporter key and codes from Ko-fi. */
@Composable
private fun SkinsGroup() {
    val env = LocalSettingsEnv.current ?: return
    SGroup("Your controller") {
        SRow(
            "Your controller's look",
            "A free colour, or one of the project's skins, and the controller's shape. Your supporter key and codes from Ko-fi are there too.",
            "skin colour color look shape supporter key kofi code redeem",
        ) {
            CtButton("Choose your look", onClick = env.onLooks, padding = SmallPad)
        }
    }
}

/** Your style without its web page: the same page as Controller skins' (looks.html), at your nameplate, entrance and emotes. */
@Composable
private fun StyleGroup() {
    val env = LocalSettingsEnv.current ?: return
    SGroup("Your style") {
        SRow(
            "Nameplate, entrance and emotes",
            "Your nameplate round your picture, how you arrive in a session, and your emotes.",
            "nameplate entrance emotes emote pack style",
        ) {
            CtButton("Open", onClick = env.onLooks, padding = SmallPad)
        }
    }
}

/** Network & invites › Hosting: friends in a web browser, and the relay. */
@Composable
private fun HostingGroup() {
    val env = LocalSettingsEnv.current ?: return
    val keep = env.keep
    var web by remember { mutableStateOf(keep.hostWeb) }
    val offered = remember { Native.relayOffered() }
    var relay by remember { mutableIntStateOf(keep.relayMode.let { if (it == 1 && !offered) 0 else it }) }
    var key by remember { mutableStateOf(keep.relayKey) }
    var link by remember { mutableStateOf(keep.relayLink) }
    SGroup("Hosting") {
        SToggle("Friends in a web browser", "Friends without the app join in their web browser with a link.", web,
            keywords = "browser web page link join without app") { web = it; keep.hostWeb = it }
        val names = if (offered) listOf("Off", "The project's relay", "Your own relay") else listOf("Off", "Your own relay")
        val modes = if (offered) listOf(0, 1, 2) else listOf(0, 2)
        SChoice(
            "Relay",
            when (relay) {
                1 -> "For supporters: friends join through the project's server, so this device sends the game only once, and up to 16 can play."
                2 -> "Paste your relay's link (controltogether-relay://…). Friends join through it, up to 16 with you."
                else -> "Off: friends join this device directly, up to 8 with you."
            },
            names, modes.indexOf(relay).coerceAtLeast(0), keywords = "relay server supporter 16 players upload",
        ) { relay = modes[it]; keep.relayMode = relay }
        if (relay == 1) SRow(
            "Access key",
            if (keep.supporterKey.isBlank()) "Empty: your supporter key (Settings › Controller skins), which you do not have here yet." else "Empty: your supporter key.",
            "relay access key supporter", sub = true,
        ) { SField(key, { key = it; keep.relayKey = it.trim() }, "Your supporter key", Modifier.widthIn(max = 300.dp)) }
        if (relay == 2) SRow("Your relay's link", "As your relay shows it.", "relay link own server", sub = true) {
            SField(link, { link = it; keep.relayLink = it.trim() }, "controltogether-relay://…", Modifier.widthIn(max = 300.dp), keyboardType = KeyboardType.Uri)
        }
        if (env.sharingDevice || env.inGame) SNote("Hosting settings count from the next time you share.")
    }
}

/**
 * Network & invites › Your connection, as the desktop's: one's own address on the internet, the UDP
 * ports, and the router opening them by itself (UPnP), for friends who cannot get in through the
 * meeting point.
 */
@Composable
private fun YourConnectionGroup() {
    val env = LocalSettingsEnv.current ?: return
    val keep = env.keep
    var upnp by remember { mutableStateOf(keep.hostUpnp) }
    var address by remember { mutableStateOf(keep.hostAddress) }
    var port by remember { mutableStateOf(keep.hostPort.takeIf { it > 0 }?.toString() ?: "") }
    var webPort by remember { mutableStateOf(keep.hostWebPort.takeIf { it > 0 }?.toString() ?: "") }
    val web = keep.hostWeb
    fun valid(text: String) = text.isEmpty() || text.toIntOrNull()?.let { it in 1..65535 } == true
    SGroup("Your connection") {
        SRow("Own internet address", "Only for a name of your own, such as myhome.dyndns.org, that stays valid when your address changes.",
            "dyndns ddns domain public ip address", textMinimum = 200.dp) {
            // Streamer mode (Settings › General): hidden unless it is being typed, as the desktop's
            SField(address, { address = it; keep.hostAddress = it.trim() }, "Found by itself", Modifier.width(230.dp),
                hidden = net.gamernova.controltogether.Streamer.on, keyboardType = KeyboardType.Uri)
        }
        SRow("UDP port", "Forward it in your router only if a friend cannot connect.", "port forwarding udp router nat") {
            SField(port, { t ->
                port = t.filter(Char::isDigit).take(5)
                if (valid(port)) keep.hostPort = port.toIntOrNull() ?: 0
            }, "Any", Modifier.width(120.dp), keyboardType = KeyboardType.Number)
        }
        if (web) SRow("UDP port for browsers", "Friends in a web browser come in on a port of their own. Forward it as well if one cannot connect.",
            "browser port forwarding udp") {
            SField(webPort, { t ->
                webPort = t.filter(Char::isDigit).take(5)
                if (valid(webPort)) keep.hostWebPort = webPort.toIntOrNull() ?: 0
            }, port.toIntOrNull()?.takeIf { it in 1..65534 }?.let { (it + 1).toString() } ?: "Any", Modifier.width(120.dp), keyboardType = KeyboardType.Number)
        }
        if (!valid(port) || !valid(webPort)) SNote("That is no port: 1 to 65535, or empty for any.", Ct.bad)
        SToggle(
            "Open the ports on the router by itself",
            if (web) "While you share, the app asks your router (UPnP) to forward these two ports, and closes them when you stop. Some routers have this turned off."
            else "While you share, the app asks your router (UPnP) to forward this port, and closes it when you stop. Some routers have this turned off.",
            upnp, keywords = "upnp router port forwarding automatic",
        ) { upnp = it; keep.hostUpnp = it }
    }
}

// ==================================================================== App

/** Supporter › Your supporter key: it is entered with the looks (Controller skins), with the codes from Ko-fi. */
@Composable
private fun SupporterKeyGroup() {
    val env = LocalSettingsEnv.current ?: return
    val uri = LocalUriHandler.current
    // Opens it, or says so where no browser takes it (a TV without one)
    val linkContext = androidx.compose.ui.platform.LocalContext.current
    val valid = remember(env.keep.supporterKey) {
        env.keep.supporterKey.isNotBlank() && runCatching { JSONObject(Native.supporterCheck(env.keep.supporterKey)).optBoolean("valid") }.getOrDefault(false)
    }
    SGroup("Your supporter key") {
        SRow(
            "Key",
            if (valid) "Yours is in. It is kept with your looks, under Controller skins, with your codes from Ko-fi."
            else "Entered with your looks, under Controller skins, with your codes from Ko-fi.",
            "supporter key heart relay extras kofi",
        ) {
            if (valid) Pill("Valid", Ct.good)
            // Settings › Controller skins, where keys and Ko-fi codes are entered (a screen of its own where the app has no such page)
            val go = LocalSettingsGo.current
            CtButton("Open", primary = false, onClick = { if (env.webPage != null) go("skins") else env.onLooks() }, padding = SmallPad)
        }
        // The memberships side by side, in the shop (its "Everything, every week", web/js/shopview.js renderMembers)
        SRow("Get a key", "Unlock everything for as long as your membership on Ko-fi runs, from 4 € a month (Supporter, Streamer or Venue), or for a year with 40 € at once.",
            "kofi support donate buy membership tiers subscription") {
            CtButton("See the memberships", primary = false, onClick = {
                net.gamernova.controltogether.LiveLooks.openShop?.invoke("", "memberships") ?: openLink(linkContext, "https://ko-fi.com/crypto90/tiers")
            }, padding = SmallPad, icon = "heart")
        }
    }
}

/**
 * Supporter › Your room link, as the desktop's: a name of one's own for a link that always leads to the
 * session one hosts (play.controltogether.com/r/name).
 */
@Composable
private fun RoomLinkGroup() {
    val env = LocalSettingsEnv.current ?: return
    val keep = env.keep
    val context = LocalContext.current
    val hostKeep = remember { HostKeep(context) }
    val scope = rememberCoroutineScope()
    val valid = remember(keep.supporterKey) {
        keep.supporterKey.isNotBlank() && runCatching { JSONObject(Native.supporterCheck(keep.supporterKey)).optBoolean("valid") }.getOrDefault(false)
    }
    var typed by remember { mutableStateOf(hostKeep.roomLinkSpelling.ifEmpty { hostKeep.roomLinkName }) }
    var saved by remember { mutableStateOf(hostKeep.roomLinkName) }
    /** "", "free", "yours", "taken", "busy", or what went wrong. */
    var state by remember { mutableStateOf("") }
    var copied by remember { mutableStateOf(false) }
    LaunchedEffect(copied) { if (copied) { delay(1500); copied = false } }
    fun use() {
        val t = typed.trim()
        val name = t.lowercase()
        if (t.isEmpty()) {
            hostKeep.roomLinkName = ""
            hostKeep.roomLinkSpelling = ""
            saved = ""
            state = ""
            return
        }
        if (!Regex("^[A-Za-z0-9-]{3,24}$").matches(t) || RoomLinks.nameIn("r/$name") != name) {
            state = "3 to 24 of a–z, A–Z, 0–9 and -, starting and ending with a letter or digit."
            return
        }
        state = "busy"
        scope.launch {
            val answer = withContext(Dispatchers.IO) { RoomLinks.check(name, keep.supporterKey) }
            state = answer
            if (answer == "free" || answer == "yours") {
                hostKeep.roomLinkName = name
                hostKeep.roomLinkSpelling = if (t != name) t else ""
                saved = name
            }
        }
    }
    SGroup("Your room link", note = if (valid) "" else "With a supporter key") {
        SRow(
            "Name",
            when (state) {
                "free" -> "Yours now. Your app keeps it pointing at the session you host."
                "yours" -> "Already yours."
                "taken" -> "Somebody else has this name. Try another one."
                "", "busy" -> "3 to 24 of a–z, 0–9 and -, with capitals as you like them in your room's previews; the link itself is in small letters. Whoever has the link can join like with an invite; with Ask to join you let each one in."
                else -> state
            },
            "room link name url supporter", enabled = valid, textMinimum = 200.dp,
        ) {
            SField(typed, { v -> if (v.length <= 24) { typed = v.filter { it.isLetterOrDigit() || it == '-' }; state = "" } }, "YourName",
                Modifier.width(200.dp), enabled = valid, onDone = { if (state != "busy") use() })
            CtButton(if (state == "busy") "Checking…" else "Use", enabled = valid && state != "busy" && typed.trim() != saved, onClick = { use() }, padding = SmallPad)
        }
        if (saved.isNotEmpty()) {
            val link = remember(saved) { RoomLinks.url(saved) }
            SRow(link, "Leads to the session you host right now; while you host none, it says so.", "room link copy") {
                CtButton(if (copied) "Copied" else "Copy", primary = false, onClick = {
                    (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText("Room link", link))
                    copied = true
                }, padding = SmallPad, icon = if (copied) "check" else null)
            }
        }
    }
}

/** Updates & logs › About: the version, the core, the project's page and source code, the credits and license. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun AboutGroup() {
    val uri = LocalUriHandler.current
    // Opens it, or says so where no browser takes it (a TV without one)
    val linkContext = androidx.compose.ui.platform.LocalContext.current
    SGroup("About") {
        SRow("ControlTogether ${BuildConfig.VERSION_NAME}", "Core ${Native.version()} · free software under the GNU AGPL 3.0", "version about license") {
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                CtButton("controltogether.com", primary = false, onClick = { openLink(linkContext, "https://controltogether.com") }, padding = SmallPad)
                CtButton("Source code", primary = false, onClick = { openLink(linkContext, "https://github.com/Crypto90/ControlTogether") }, padding = SmallPad)
            }
        }
        CreditsRows() // SettingsPages.kt
    }
}
