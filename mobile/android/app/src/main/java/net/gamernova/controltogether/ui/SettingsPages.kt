// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Intent
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.AppLog
import net.gamernova.controltogether.Keep
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.Options
import net.gamernova.controltogether.Sets
import net.gamernova.controltogether.SettingsNative

private val small = PaddingValues(horizontal = 14.dp, vertical = 8.dp)

private fun isOff(s: String) = s.trim().equals("off", ignoreCase = true)

// ==================================================================== Network & invites

/**
 * Network & invites › Servers, as the desktop's: how it stands, the meeting point and the public rooms
 * (each on or off, the default server or one's own), the page for browsers, the address lookup
 * (STUN). Guests' sessions take them from the next join, hosting from the next time one shares.
 */
@Composable
fun NetworkGroup() {
    val env = LocalSettingsEnv.current ?: return
    val keep = env.keep
    val context = LocalContext.current
    val options = remember { Options(context) }
    var meet by remember { mutableStateOf(keep.meet) }
    var roomsOn by remember { mutableStateOf(!isOff(options.roomsServer)) }
    // How it stands, as the desktop's banner on top
    if (LocalSettingsCollect.current == null) {
        val ink = if (meet) Ct.good else Ct.wait
        Column(
            Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(ink.copy(alpha = 0.10f))
                .border(1.dp, ink.copy(alpha = 0.40f), RoundedCornerShape(16.dp)).padding(14.dp),
        ) {
            Text(
                if (meet) "Friends get in through the meeting point. No port to open." else "The meeting point is off. Friends need a forwarded port.",
                color = if (meet) Color(0xFFD7FBE9) else Color(0xFFFDE9C0), fontSize = 15.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta,
            )
            Text(
                when {
                    !meet -> "Friends in a web browser and public rooms need the meeting point."
                    isOff(keep.stun) -> "Your internet address is not looked up, so the Internet invite works through the meeting point only."
                    else -> "Picture, sound and controllers go straight between you and your friends."
                },
                color = if (meet) Color(0xFFB5E8CF) else Color(0xFFF1D9A4), fontSize = 13.sp, fontFamily = Jakarta, modifier = Modifier.padding(top = 2.dp),
            )
        }
    }
    SGroup("Servers") {
        SToggle(
            "Meeting point",
            if (meet) "Lets friends in without a forwarded port. Each side leaves a short sealed note with its address there; nothing else passes through it."
            else "Off: friends need a forwarded port, friends in a web browser cannot come, and you cannot join others through it either.",
            meet, keywords = "meeting point server nat port forwarding signalling",
        ) { meet = it; keep.meet = it }
        ServerRow(
            value = options.meetServer, enabled = meet, defaultTitle = "Default server",
            defaultAddress = serverDefault(SettingsNative.SERVER_MEET), ownHint = serverDefault(SettingsNative.SERVER_MEET),
            problem = "This address does not work, so no meeting point is used.",
            valid = { SettingsNative.serverUrl(SettingsNative.SERVER_MEET, it).let { u -> u != null && u.isNotEmpty() } },
        ) { options.meetServer = it }
        SToggle(
            "Public rooms",
            if (roomsOn) "The list under Join a friend and in Share with friends. It only lists rooms."
            else "Off: no list of public rooms under Join a friend, and no public room of your own.",
            roomsOn, keywords = "public rooms list server browse",
        ) { on ->
            roomsOn = on
            if (on) options.roomsServer = options.roomsServerKept
            else {
                if (!isOff(options.roomsServer)) options.roomsServerKept = options.roomsServer
                options.roomsServer = "off"
            }
        }
        ServerRow(
            value = if (roomsOn) options.roomsServer else options.roomsServerKept, enabled = roomsOn, defaultTitle = "Default server",
            defaultAddress = serverDefault(SettingsNative.SERVER_ROOMS), ownHint = serverDefault(SettingsNative.SERVER_ROOMS),
            problem = "This address does not work. It needs https://, except on this device.",
            valid = { SettingsNative.serverUrl(SettingsNative.SERVER_ROOMS, it).let { u -> u != null && u.isNotEmpty() } },
        ) { if (roomsOn) options.roomsServer = it else options.roomsServerKept = it }
        SRow("Page for browsers", "Where friends without the app open your link.", "web page browser link server")
        ServerRow(
            value = options.pageServer, enabled = true, defaultTitle = "Default page", ownTitle = "Your own copy of the page",
            defaultAddress = serverDefault(SettingsNative.SERVER_PAGE), ownHint = serverDefault(SettingsNative.SERVER_PAGE),
            problem = "This address does not work.",
            valid = { SettingsNative.serverUrl(SettingsNative.SERVER_PAGE, it) != null },
        ) { options.pageServer = it }
        SRow("Address lookup (STUN)", "Asked only for your internet address, for the Internet invite.", "stun ip address lookup server")
        ServerRow(
            value = keep.stun, enabled = true, defaultTitle = "Google's, then Cloudflare's",
            defaultAddress = "stun.l.google.com:19302, stun.cloudflare.com:3478", ownHint = "host:port, or “off”",
            offHere = true, offTitle = "Never asked",
            offText = "Your internet address is not looked up. Enter it yourself, or rely on the meeting point.",
            problem = "That is no server address. Write it as host:port, such as stun.example.org:3478.",
            valid = { isOff(it) || Native.checkStun(it) },
        ) { keep.stun = if (isOff(it)) "off" else it }
        if (env.inGame) SNote("Network settings count from the next join, and from the next time you share.")
    }
}

/** A server's default address as the settings show it (without https://). */
private fun serverDefault(kind: Int) = SettingsNative.serverUrl(kind, "")?.removePrefix("https://").orEmpty()

/**
 * Which server a service uses, as the desktop's: the default one (its address shown), or one's own,
 * typed in when wanted ("Use my own…", and "Default" back); "off" where the service has no switch.
 */
@Composable
private fun ServerRow(
    value: String,
    enabled: Boolean,
    defaultTitle: String,
    defaultAddress: String,
    ownHint: String,
    problem: String,
    valid: (String) -> Boolean,
    ownTitle: String = "Your own server",
    offHere: Boolean = false,
    offTitle: String = "",
    offText: String = "",
    onCommit: (String) -> Unit,
) {
    var saved by remember(value) { mutableStateOf(value) }
    var text by remember(value) { mutableStateOf(value) }
    var editing by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf("") }
    val off = isOff(saved)
    val own = saved.isNotEmpty() && (!off || offHere)
    val open = editing || own
    fun use() {
        val t = text.trim()
        when {
            t.isEmpty() -> { saved = ""; editing = false; error = ""; onCommit("") }
            (isOff(t) && !offHere) || !valid(t) -> error = problem
            else -> { saved = t; editing = false; error = ""; onCommit(t) }
        }
    }
    val title = if (off && offHere && !editing) offTitle else if (own && !editing) ownTitle else defaultTitle
    val line = if (off && offHere && !editing) offText else if (open) error else defaultAddress
    SRow(title, line, enabled = enabled, sub = true, find = false, subtitleColor = if (open && error.isNotEmpty()) Ct.bad else Ct.textDim,
        textMinimum = 200.dp) {
        if (!open) {
            CtButton("Use my own…", primary = false, enabled = enabled, onClick = { editing = true; text = ""; error = "" }, padding = small)
        } else {
            SField(text, { text = it; error = "" }, ownHint, Modifier.widthIn(min = 160.dp, max = 260.dp).weight(1f, fill = false), enabled = enabled,
                keyboardType = KeyboardType.Uri, onDone = { use() })
            CtButton("Use", enabled = enabled && text.trim() != saved, onClick = { use() }, padding = small)
            CtButton("Default", primary = false, enabled = enabled, onClick = { text = ""; use() }, padding = small)
        }
    }
}

// ==================================================================== Sound & Wi-Fi

/** Sound & Wi-Fi › Weak connection: the warning, what the console is told, a fresh picture; then the stream statistics (SettingsBody.kt). */
@Composable
fun WeakConnectionGroup() {
    val context = LocalContext.current
    val options = remember { Options(context) }
    val own = remember { net.gamernova.controltogether.OwnSettings(context) }
    var percent by remember { mutableIntStateOf(options.weakWifi) }
    var loss by remember { mutableIntStateOf(own.lossReported) }
    var fresh by remember { mutableStateOf(own.freshPicture) }
    SGroup("Weak connection") {
        SSlider("Warn about weak Wi-Fi", "When more than this share of packets gets lost and the picture suffers from it.", percent.toFloat(), 0f..100f, 1f, "$percent %",
            keywords = "wifi warning packet loss weak signal", width = 210.dp, textMinimum = 160.dp) { percent = it.toInt(); options.weakWifi = percent }
        // As the desktop's: one's own console's link (Own.kt), handed to it before each session starts
        SSlider("Loss told to the console", "At most this, so the console keeps the quality up.", loss.toFloat(), 0f..100f, 1f, "$loss %",
            keywords = "packet loss console quality", width = 210.dp, textMinimum = 160.dp) { loss = it.toInt(); own.lossReported = loss }
        SToggle("Fresh picture after a failed repair", "When error correction cannot fix the picture, asks the console for a key frame.", fresh,
            keywords = "idr key frame fec error correction artifacts") { fresh = it; own.freshPicture = it }
        StatsRows()
    }
}

/**
 * Sound & Wi-Fi › Cleaner voice, as the desktop's: Remove noise and echo, then Noise and Echo. Android
 * cleans the voice chat's microphone with its own noise suppressor and echo canceller, each on or off:
 * it has no levels in dB to choose, as the desktop's Speex has.
 */
@Composable
fun CleanerVoiceGroup() {
    val context = LocalContext.current
    val options = remember { Options(context) }
    val noiseThere = remember { android.media.audiofx.NoiseSuppressor.isAvailable() }
    val echoThere = remember { android.media.audiofx.AcousticEchoCanceler.isAvailable() }
    var clean by remember { mutableStateOf(options.voiceClean) }
    var noise by remember { mutableStateOf(options.voiceNoise) }
    var echo by remember { mutableStateOf(options.voiceEcho) }
    SGroup("Cleaner voice") {
        SToggle("Remove noise and echo", "Noise suppression and echo cancellation for your microphone in the voice chat.", clean,
            keywords = "noise suppression echo cancellation microphone voice clean") { clean = it; options.voiceClean = it }
        SToggle("Noise", if (noiseThere) "Android sets how strongly." else "This device has no noise suppression of its own.", noise && noiseThere,
            enabled = clean && noiseThere, sub = true, keywords = "noise suppression") { noise = it; options.voiceNoise = it }
        SToggle("Echo", if (echoThere) "Android sets how strongly." else "This device has no echo cancellation of its own.", echo && echoThere,
            enabled = clean && echoThere, sub = true, keywords = "echo cancellation") { echo = it; options.voiceEcho = it }
    }
}

// ==================================================================== This device

/**
 * This device, as the desktop's This computer: what it sends friends when it is shared, the picture's
 * size in the screen's own shape, the frame rate, and the bit rate (Auto by the picture, or Fixed).
 */
@Composable
fun ThisDeviceGroup() {
    val env = LocalSettingsEnv.current ?: return
    val context = LocalContext.current
    val options = remember { Options(context) }
    var height by remember { mutableIntStateOf(options.deviceHeight) }
    var fps by remember { mutableIntStateOf(options.deviceFps) }
    var kbps by remember { mutableIntStateOf(options.deviceKbps) }
    val picture = remember(height, fps, kbps) { net.gamernova.controltogether.DevicePicture.of(context, height, fps, kbps) }
    val heights = listOf(720, 1080, 1440, 2160)
    SGroup("What it sends") {
        SChoice("Picture", "${picture.width} × ${picture.height} in the screen's own shape, at ${picture.fps} frames a second.",
            listOf("720p", "1080p", "1440p", "4K"), heights.indexOf(height).coerceAtLeast(0), keywords = "resolution share this device screen") {
            height = heights[it]; options.deviceHeight = height
        }
        SChoice("Frame rate", "Pictures per second", listOf("30 fps", "60 fps"), if (fps >= 60) 1 else 0, keywords = "fps frames share this device") {
            fps = if (it == 1) 60 else 30; options.deviceFps = fps
        }
        val relay = env.keep.relayMode != 0
        SChoice(
            "Bit rate",
            when {
                relay && picture.auto -> "About ${picture.mbps} Mbit/s. This device sends it once, and the relay sends each friend a copy. Less plays better for friends on a phone or a slow connection."
                relay -> "At most ${picture.mbps} Mbit/s. This device sends it once, and the relay sends each friend a copy."
                picture.auto -> "About ${picture.mbps} Mbit/s of your upload for each friend: each gets a copy of their own. Less plays better for friends on a phone or a slow connection."
                else -> "At most ${picture.mbps} Mbit/s of your upload for each friend: each gets a copy of their own."
            },
            listOf("Auto", "Fixed"), if (kbps > 0) 1 else 0, keywords = "bitrate mbit upload share this device",
        ) {
            // Fixed starts where Auto is for this picture
            if (it == 0) { kbps = 0; options.deviceKbps = 0 }
            else if (kbps <= 0) { kbps = maxOf(1, picture.mbps) * 1000; options.deviceKbps = kbps }
        }
        if (kbps > 0) SSlider("Fixed bit rate", "At most this much, whatever the picture.", (kbps / 1000).toFloat(), 1f..100f, 1f, "${kbps / 1000} Mbit/s",
            sub = true, valueWidth = 84.dp, keywords = "bitrate fixed") {
            kbps = it.toInt() * 1000
            options.deviceKbps = kbps
        }
        if (env.sharingDevice) SNote("Counts from the next time you share this device.")
    }
}

// ==================================================================== setting sets

/**
 * Setting sets, as the desktop's: complete sets of settings, each with its own consoles and PSN
 * sign-in, and taking the set in use to another device in a file. Switching starts the app again.
 */
@Composable
fun SetsGroup() {
    val context = LocalContext.current
    val sets = remember { Sets(context) }
    var names by remember { mutableStateOf(sets.names()) }
    var asking by remember { mutableStateOf<Ask?>(null) }
    var newOpen by remember { mutableStateOf(false) }
    var newName by remember { mutableStateOf("") }
    var renaming by remember { mutableStateOf<String?>(null) }
    var renameText by remember { mutableStateOf("") }
    var problem by remember { mutableStateOf("") }
    var fileNote by remember { mutableStateOf("") }
    fun shown(n: String) = n.ifEmpty { "Default" }

    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/json")) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        fileNote = runCatching {
            context.contentResolver.openOutputStream(uri)?.use { it.write(sets.export().toByteArray(Charsets.UTF_8)) }
            "Saved. Open the file on the other device: Settings › Setting sets › Open a file…"
        }.getOrElse { "The file could not be written." }
    }
    val open = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        val text = runCatching { context.contentResolver.openInputStream(uri)?.use { String(it.readBytes(), Charsets.UTF_8) } }.getOrNull()
        if (text == null) { fileNote = "The file could not be read."; return@rememberLauncherForActivityResult }
        asking = Ask(
            "Open these settings?",
            "They take the place of the set in use, “${shown(sets.current)}”, and the app starts again.",
            "Open them",
        ) {
            val why = sets.import(text)
            if (why != null) fileNote = why else sets.restartApp()
        }
    }

    SGroup("On this device") {
        names.forEach { n ->
            val inUse = n == sets.current
            val s = remember(n, names) { sets.summary(n) }
            if (renaming == n) {
                SRow(shown(n), problem.ifEmpty { "Its new name." }, subtitleColor = if (problem.isNotEmpty()) Ct.bad else Ct.textDim, find = false) {
                    SField(renameText, { renameText = it; problem = "" }, "New name of the set", Modifier.width(200.dp).weight(1f, fill = false))
                    CtButton("Rename", onClick = {
                        val p = sets.problem(renameText, except = n)
                        if (p != null) problem = p
                        else { sets.rename(n, renameText); renaming = null; names = sets.names() }
                    }, padding = small)
                    CtButton("Cancel", primary = false, onClick = { renaming = null; problem = "" }, padding = small)
                }
            } else {
                SRow(
                    shown(n),
                    (if (s.consoles == 0) "No consoles" else if (s.consoles == 1) "1 console" else "${s.consoles} consoles") + " · " +
                        (if (s.psn) "PSN logged in" else "PSN not logged in") + (if (s.streamer) " · streamer mode on" else ""),
                    "setting set profile switch",
                ) {
                    if (inUse) Pill("In use", Ct.good)
                    if (!inUse) CtButton("Switch to it", onClick = {
                        asking = Ask("Switch to “${shown(n)}”?", "The app starts again with its settings, consoles and PSN login.", "Switch") { sets.switchTo(n); sets.restartApp() }
                    }, padding = small)
                    if (n.isNotEmpty()) CtButton("Rename", primary = false, onClick = { renaming = n; renameText = n; problem = "" }, padding = small)
                    if (!inUse) CtButton("Delete", primary = false, onClick = {
                        asking = Ask("Delete the set “${shown(n)}”?", "Its settings, consoles and PSN login go with it.", "Delete", danger = true) {
                            sets.delete(n)
                            names = sets.names()
                        }
                    }, padding = small)
                }
            }
        }
        if (newOpen) {
            SRow("New set", problem.ifEmpty { "Starts with the usual settings, and the app switches to it." },
                subtitleColor = if (problem.isNotEmpty() && renaming == null) Ct.bad else Ct.textDim) {
                SField(newName, { newName = it; problem = "" }, "Name of the new set", Modifier.width(200.dp).weight(1f, fill = false))
                CtButton("Make it", onClick = {
                    val p = sets.problem(newName)
                    if (p != null) problem = p
                    else asking = Ask("Make the set “${newName.trim()}”?", "It starts with the usual settings, and the app starts again with it.", "Make it") {
                        sets.create(newName)
                        sets.restartApp()
                    }
                }, padding = small)
                CtButton("Cancel", primary = false, onClick = { newOpen = false; newName = ""; problem = "" }, padding = small)
            }
        } else {
            SRow("New set", "Starts with the usual settings, and the app switches to it.", "new setting set add") {
                CtButton("New set", primary = false, onClick = { newOpen = true; newName = ""; problem = "" }, padding = small)
            }
        }
    }
    // A TV has no file chooser to save to or open from: the group is left out there
    if (!LocalCtScreen.current.tv) SGroup("Take your settings along") {
        SRow("Take your settings along", "Saves the set in use in a file you open on the other device.", "export import file move settings another device") {
            CtButton("Save to a file…", primary = false, onClick = {
                if (runCatching { save.launch("ControlTogether-${shown(sets.current)}.json") }.isFailure)
                    noApp(context, "This device has no app to save a file with.")
            }, padding = small)
            CtButton("Open a file…", primary = false, onClick = {
                if (runCatching { open.launch(arrayOf("application/json", "text/plain", "application/octet-stream")) }.isFailure)
                    noApp(context, "This device has no app to open a file with.")
            }, padding = small)
        }
        if (fileNote.isNotEmpty()) SNote(fileNote)
    }
    asking?.let { a -> Confirm(a, onClose = { asking = null }) }
}

/** A question before something that cannot be taken back. */
private class Ask(val title: String, val text: String, val yes: String, val danger: Boolean = false, val action: () -> Unit)

@Composable
private fun Confirm(a: Ask, onClose: () -> Unit) {
    Dialog(onDismissRequest = onClose) {
        Column(Modifier.widthIn(max = 440.dp).clip(RoundedCornerShape(20.dp)).background(Ct.popup).border(1.dp, Ct.lineStrong, RoundedCornerShape(20.dp)).remoteLayer("a question").padding(20.dp)) {
            Text(a.title, style = MaterialTheme.typography.titleMedium)
            Text(a.text, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 8.dp))
            ButtonRow(Modifier.padding(top = 16.dp)) {
                CtButton(a.yes, onClick = { onClose(); a.action() }, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
                CtButton("Cancel", primary = false, onClick = onClose, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
            }
        }
    }
}

// ==================================================================== logs and help

/**
 * Updates & logs › Logs, as the desktop's: hide personal details, detailed logs, the log itself (to
 * read, send or save), and Report a problem.
 */
@Composable
fun LogsGroup() {
    val context = LocalContext.current
    val options = remember { Options(context) }
    // A TV has no browser, no file chooser and nothing to share with: the addresses to type elsewhere instead
    val tv = LocalCtScreen.current.tv
    var sanitize by remember { mutableStateOf(options.logSanitize) }
    var verbose by remember { mutableStateOf(options.logVerbose) }
    var showing by remember { mutableStateOf(false) }
    SGroup("Logs") {
        SToggle("Hide personal details", "Addresses, invites and account IDs are left out, so logs can be shared.", sanitize,
            keywords = "privacy log sanitize anonymous") { sanitize = it; options.logSanitize = it }
        SToggle("Detailed logs", "Much more detail, for finding problems.", verbose, keywords = "verbose debug log") { verbose = it; options.logVerbose = it }
        SRow("The log", "What the app did, this time and the time before, with what Android says about it." + if (tv) "" else " To read, send or save.",
            "log file share save bug") {
            CtButton("See the log", primary = false, onClick = { showing = true }, padding = small)
        }
        val issues = "https://github.com/Crypto90/ControlTogether/issues"
        if (tv) SRow("Report a problem", "On GitHub: ${shownAddress(issues)}. A log from above helps to find it.", "bug issue github report")
        else SRow("Report a problem", "On GitHub, opens in your browser. A log from above helps to find it.", "bug issue github report") {
            CtButton("GitHub", primary = false, onClick = { openLink(context, issues) }, padding = small)
        }
    }
    if (showing) LogScreen(sanitize, onClose = { showing = false })
}

/** The log over everything: Share, Save to a file, Close. */
@Composable
private fun LogScreen(sanitize: Boolean, onClose: () -> Unit) {
    val context = LocalContext.current
    var text by remember { mutableStateOf<String?>(null) }
    var note by remember { mutableStateOf("") }
    LaunchedEffect(sanitize) { text = withContext(Dispatchers.IO) { AppLog.read(context, sanitize) } }
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { u ->
        val t = text ?: return@rememberLauncherForActivityResult
        if (u == null) return@rememberLauncherForActivityResult
        note = runCatching {
            context.contentResolver.openOutputStream(u)?.use { it.write(t.toByteArray(Charsets.UTF_8)) }
            "Saved."
        }.getOrElse { "The file could not be written." }
    }
    Dialog(onDismissRequest = onClose, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Column(Modifier.fillMaxSize().background(Ct.ground).statusBarsPadding().navigationBarsPadding().remoteLayer("the log").padding(16.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text("The log", style = MaterialTheme.typography.headlineSmall)
                    Text(if (sanitize) "Without addresses, invites and IDs." else "With everything: addresses and invites too.", style = MaterialTheme.typography.bodySmall)
                }
                CtButton("Close", primary = false, onClick = onClose, padding = small)
            }
            // A TV has nothing to send the log with and no file chooser: there it is only read
            if (!LocalCtScreen.current.tv) ButtonRow(Modifier.padding(vertical = 10.dp)) {
                CtButton("Share", enabled = text != null, onClick = {
                    val t = text ?: return@CtButton
                    // An intent carries only so much: the newest part, the whole in a file
                    val i = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_SUBJECT, "ControlTogether log")
                        .putExtra(Intent.EXTRA_TEXT, if (t.length > 90_000) "…\n" + t.takeLast(90_000) else t)
                    if (runCatching { context.startActivity(Intent.createChooser(i, "Send the log")) }.isFailure)
                        noApp(context, "This device has no app to send the log with.")
                }, padding = small)
                CtButton("Save to a file…", primary = false, enabled = text != null, onClick = {
                    if (runCatching { save.launch("ControlTogether-log.txt") }.isFailure) noApp(context, "This device has no app to save a file with.")
                }, padding = small)
            } else Spacer(Modifier.height(10.dp))
            if (note.isNotEmpty()) Text(note, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(bottom = 6.dp))
            val t = text
            if (t == null) Box(Modifier.fillMaxWidth().padding(24.dp), contentAlignment = Alignment.Center) { CircularProgressIndicator(color = Ct.focus) }
            else {
                // Nothing in the log to stop on: the box itself is a stop, and the remote's arrows scroll it
                val down = rememberScrollState()
                val across = rememberScrollState()
                val interaction = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }
                val focused by interaction.collectIsFocusedAsState()
                val shape = RoundedCornerShape(12.dp)
                Box(
                    Modifier.fillMaxSize().clip(shape).background(Ct.field)
                        .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Ct.line, shape)
                        .remoteScroll(down, across, interaction)
                        .verticalScroll(down).horizontalScroll(across).padding(10.dp),
                ) {
                    Text(t, style = TextStyle(fontFamily = FontFamily.Monospace, fontSize = 11.sp, color = Ct.textSoft), softWrap = false)
                }
            }
        }
    }
}

/** In Updates, as the desktop's: Support the project, Community. */
@Composable
fun HelpRows() {
    val context = LocalContext.current
    val kofi = "https://ko-fi.com/crypto90"
    val reddit = "https://www.reddit.com/r/ControlTogether/"
    // A TV has no browser: the addresses, to be typed elsewhere
    if (LocalCtScreen.current.tv) {
        SRow("Support the project", "A coffee on Ko-fi: ${shownAddress(kofi)}", "kofi donate support coffee")
        SRow("Community", "Questions, news and people to play with, on Reddit: ${shownAddress(reddit)}", "reddit community help questions")
        return
    }
    SRow("Support the project", "A coffee on Ko-fi, opens in your browser.", "kofi donate support coffee") {
        KofiButton { openLink(context, kofi) }
    }
    SRow("Community", "Questions, news and people to play with, on Reddit. Opens in your browser.", "reddit community help questions") {
        CtButton("Reddit", primary = false, onClick = { openLink(context, reddit) }, padding = small)
    }
}

/** About, credits and licenses, as the desktop's. */
@Composable
fun CreditsRows() {
    SRow("Built on chiaki-ng", "by Street Pea", "credits chiaki-ng")
    SRow("Fork of Chiaki", "by Florian Markl, at version 2.1.1", "credits chiaki")
    val license = "This program is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General Public License version 3 as published by the Free Software Foundation.\n\n" +
        "This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details."
    // The page's last words, with nothing to stop on: the text itself is a stop, so the remote can scroll down to it and through it
    SItem("License", license, "license agpl gpl free software") {
        val interaction = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }
        val focused by interaction.collectIsFocusedAsState()
        Column(
            Modifier.fillMaxWidth().focusRing(focused, 10.dp).remoteRead(interaction),
            verticalArrangement = Arrangement.spacedBy(2.dp),
        ) {
            Text("License", color = Ct.text, fontSize = 15.sp, lineHeight = 20.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta)
            Text(license, color = Ct.textDim, fontSize = 13.sp, lineHeight = 18.sp, fontFamily = Jakarta)
        }
    }
}

/** Ko-fi's button as the desktop's: a heart and the name, in Ko-fi's coral; the remote's focus shows as the app's. */
@Composable
private fun KofiButton(onClick: () -> Unit) {
    val interaction = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    val coral = Color(0xFFFF5E5B)
    Row(
        Modifier.clip(shape).background(coral.copy(alpha = 0.1f))
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else coral.copy(alpha = 0.6f), shape)
            .clickable(interactionSource = interaction, indication = null, role = androidx.compose.ui.semantics.Role.Button, onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text("♥", color = Color(0xFFFFB3B1), style = MaterialTheme.typography.labelLarge)
        Spacer(Modifier.width(6.dp))
        Text("Ko-fi", color = Color(0xFFFFB3B1), style = MaterialTheme.typography.labelLarge)
    }
}
