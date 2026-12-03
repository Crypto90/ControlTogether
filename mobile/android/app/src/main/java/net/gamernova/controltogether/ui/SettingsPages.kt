// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Intent
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.horizontalScroll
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
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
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
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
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
import net.gamernova.controltogether.Streamer

private val small = PaddingValues(horizontal = 14.dp, vertical = 8.dp)

@Composable
private fun MoreNote(text: String) {
    Text(text, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 8.dp))
}

@Composable
private fun CtSwitch(checked: Boolean, enabled: Boolean = true, onChange: (Boolean) -> Unit) {
    Switch(
        checked = checked,
        enabled = enabled,
        onCheckedChange = onChange,
        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
    )
}

@Composable
private fun fieldColors() = OutlinedTextFieldDefaults.colors(
    focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
    focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
    cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
)

private fun isOff(s: String) = s.trim().equals("off", ignoreCase = true)

// ==================================================================== Network & invites

/**
 * Settings › Network & invites, its Servers as the desktop's: the meeting point and the public rooms
 * (each on or off, the default server or one's own), the page for browsers, the address lookup
 * (STUN). Guests' sessions take them from the next join, hosting from the next time one shares.
 */
@Composable
fun NetworkGroup(keep: Keep, inGame: Boolean) {
    val context = LocalContext.current
    val options = remember { Options(context) }
    Group("Network & invites") {
        var meet by remember { mutableStateOf(keep.meet) }
        // How it stands, as the desktop's banner on top
        val good = meet
        val ink = if (good) Ct.good else Ct.wait
        Column(Modifier.fillMaxWidth().padding(bottom = 10.dp).clip(RoundedCornerShape(16.dp)).background(ink.copy(alpha = 0.10f))
            .border(1.dp, ink.copy(alpha = 0.40f), RoundedCornerShape(16.dp)).padding(14.dp)) {
            Text(
                if (good) "Friends get in through the meeting point. No port to open." else "The meeting point is off. Friends need a forwarded port.",
                style = MaterialTheme.typography.titleSmall, color = if (good) Color(0xFFD7FBE9) else Color(0xFFFDE9C0),
            )
            Text(
                when {
                    !good -> "Friends in a web browser and public rooms need the meeting point."
                    isOff(keep.stun) -> "Your internet address is not looked up, so the Internet invite works through the meeting point only."
                    else -> "Picture, sound and controllers go straight between you and your friends."
                },
                style = MaterialTheme.typography.bodySmall, color = if (good) Color(0xFFB5E8CF) else Color(0xFFF1D9A4), modifier = Modifier.padding(top = 2.dp),
            )
        }
        Option(
            "Meeting point",
            if (meet) "Lets friends in without a forwarded port. Each side leaves a short sealed note with its address there; nothing else passes through it."
            else "Off: friends need a forwarded port, friends in a web browser cannot come, and you cannot join others through it either.",
        ) { CtSwitch(meet) { meet = it; keep.meet = it } }
        ServerRow(
            value = options.meetServer, enabled = meet, defaultTitle = "Default server",
            defaultAddress = serverDefault(SettingsNative.SERVER_MEET), ownHint = serverDefault(SettingsNative.SERVER_MEET),
            problem = "This address does not work, so no meeting point is used.",
            valid = { SettingsNative.serverUrl(SettingsNative.SERVER_MEET, it).let { u -> u != null && u.isNotEmpty() } },
        ) { options.meetServer = it }

        var roomsOn by remember { mutableStateOf(!isOff(options.roomsServer)) }
        Option(
            "Public rooms",
            if (roomsOn) "The list under Join a friend and in Share with friends. It only lists rooms."
            else "Off: no list of public rooms under Join a friend, and no public room of your own.",
        ) {
            CtSwitch(roomsOn) { on ->
                roomsOn = on
                if (on) options.roomsServer = options.roomsServerKept
                else {
                    if (!isOff(options.roomsServer)) options.roomsServerKept = options.roomsServer
                    options.roomsServer = "off"
                }
            }
        }
        ServerRow(
            value = if (roomsOn) options.roomsServer else options.roomsServerKept, enabled = roomsOn, defaultTitle = "Default server",
            defaultAddress = serverDefault(SettingsNative.SERVER_ROOMS), ownHint = serverDefault(SettingsNative.SERVER_ROOMS),
            problem = "This address does not work. It needs https://, except on this device.",
            valid = { SettingsNative.serverUrl(SettingsNative.SERVER_ROOMS, it).let { u -> u != null && u.isNotEmpty() } },
        ) { if (roomsOn) options.roomsServer = it else options.roomsServerKept = it }

        Option("Page for browsers", "Where friends without the app open your link.") {}
        ServerRow(
            value = options.pageServer, enabled = true, defaultTitle = "Default page", ownTitle = "Your own copy of the page",
            defaultAddress = serverDefault(SettingsNative.SERVER_PAGE), ownHint = serverDefault(SettingsNative.SERVER_PAGE),
            problem = "This address does not work.",
            valid = { SettingsNative.serverUrl(SettingsNative.SERVER_PAGE, it) != null },
        ) { options.pageServer = it }

        Option("Address lookup (STUN)", "Asked only for your internet address, for the Internet invite.") {}
        ServerRow(
            value = keep.stun, enabled = true, defaultTitle = "Google's, then Cloudflare's",
            defaultAddress = "stun.l.google.com:19302, stun.cloudflare.com:3478", ownHint = "host:port, or “off”",
            offHere = true, offTitle = "Never asked",
            offText = "Your internet address is not looked up. Enter it yourself, or rely on the meeting point.",
            problem = "That is no server address. Write it as host:port, such as stun.example.org:3478.",
            valid = { isOff(it) || Native.checkStun(it) },
        ) { keep.stun = if (isOff(it)) "off" else it }
        if (inGame) MoreNote("Network settings count from the next join, and from the next time you share.")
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
    Column(Modifier.fillMaxWidth().padding(start = 14.dp, bottom = 8.dp).alpha(if (enabled) 1f else 0.5f)) {
        Text(if (off && offHere && !editing) offTitle else if (own && !editing) ownTitle else defaultTitle, style = MaterialTheme.typography.titleSmall)
        val line = if (off && offHere && !editing) offText else if (open) error else defaultAddress
        if (line.isNotEmpty()) Text(line, style = MaterialTheme.typography.bodySmall, color = if (open && error.isNotEmpty()) Ct.bad else Color.Unspecified,
            modifier = Modifier.padding(top = 2.dp))
        if (!open) {
            ButtonRow(Modifier.padding(top = 8.dp)) {
                CtButton("Use my own…", primary = false, enabled = enabled, onClick = { editing = true; text = ""; error = "" }, padding = small)
            }
        } else {
            OutlinedTextField(
                value = text,
                onValueChange = { text = it; error = "" },
                enabled = enabled,
                singleLine = true,
                placeholder = { Text(ownHint, color = Ct.textDim) },
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Uri, imeAction = ImeAction.Done),
                keyboardActions = KeyboardActions(onDone = { use() }),
                colors = fieldColors(),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                modifier = Modifier.fillMaxWidth().padding(top = 6.dp),
            )
            ButtonRow(Modifier.padding(top = 8.dp)) {
                CtButton("Use", enabled = enabled && text.trim() != saved, onClick = { use() }, padding = small)
                CtButton("Default", primary = false, enabled = enabled, onClick = { text = ""; use() }, padding = small)
            }
        }
    }
}

// ==================================================================== more groups

/**
 * The settings after the desktop's General, Sound & Wi-Fi (weak connection, cleaner voice), This
 * device's picture and Setting sets, as items of the settings' list.
 */
fun LazyListScope.moreSettings(sharingDevice: Boolean) {
    item { GeneralGroup() }
    // General › When a session ends and While streaming (SettingsSession.kt)
    item { WhenSessionEndsGroup() }
    item { WhileStreamingGroup() }
    item { WeakConnectionGroup() }
    item { CleanerVoiceGroup() }
    item { ThisDeviceGroup(sharingDevice) }
    item { SetsGroup() }
}

@Composable
private fun GeneralGroup() {
    val context = LocalContext.current
    val options = remember { Options(context) }
    Group("General") {
        Option("Streamer mode", "Hides addresses, invites and console IDs while your screen is on a stream.") {
            CtSwitch(Streamer.on) { options.streamerMode = it }
        }
    }
}

@Composable
private fun WeakConnectionGroup() {
    val context = LocalContext.current
    val options = remember { Options(context) }
    Group("Weak connection") {
        var percent by remember { mutableIntStateOf(options.weakWifi) }
        ValueSlider("Warn about weak Wi-Fi", "From this share of lost packets on.", percent, 0, 100, 1, "$percent %") {
            percent = it
            options.weakWifi = it
        }
        // Beside it, as the desktop's: one's own console's link (Own.kt), handed to it before each session starts
        val own = remember { net.gamernova.controltogether.OwnSettings(context) }
        var loss by remember { mutableIntStateOf(own.lossReported) }
        ValueSlider("Loss told to the console", "At most this, so the console keeps the quality up.", loss, 0, 100, 1, "$loss %") {
            loss = it
            own.lossReported = it
        }
        var fresh by remember { mutableStateOf(own.freshPicture) }
        Option("Fresh picture after a failed repair", "When error correction cannot fix the picture, asks the console for a key frame.") {
            CtSwitch(fresh) { fresh = it; own.freshPicture = it }
        }
    }
}

/**
 * Cleaner voice, as the desktop's: Remove noise and echo, then Noise and Echo. Android cleans the
 * voice chat's microphone with its own noise suppressor and echo canceller, each on or off: it has
 * no levels in dB to choose, as the desktop's Speex has.
 */
@Composable
private fun CleanerVoiceGroup() {
    val context = LocalContext.current
    val options = remember { Options(context) }
    val noiseThere = remember { android.media.audiofx.NoiseSuppressor.isAvailable() }
    val echoThere = remember { android.media.audiofx.AcousticEchoCanceler.isAvailable() }
    Group("Cleaner voice") {
        var clean by remember { mutableStateOf(options.voiceClean) }
        var noise by remember { mutableStateOf(options.voiceNoise) }
        var echo by remember { mutableStateOf(options.voiceEcho) }
        Option("Remove noise and echo", "Noise suppression and echo cancellation for your microphone in the voice chat.") {
            CtSwitch(clean) { clean = it; options.voiceClean = it }
        }
        Column(Modifier.padding(start = 14.dp).alpha(if (clean) 1f else 0.5f)) {
            Option("Noise", if (noiseThere) "Android sets how strongly." else "This device has no noise suppression of its own.") {
                CtSwitch(noise && noiseThere, enabled = clean && noiseThere) { noise = it; options.voiceNoise = it }
            }
            Option("Echo", if (echoThere) "Android sets how strongly." else "This device has no echo cancellation of its own.") {
                CtSwitch(echo && echoThere, enabled = clean && echoThere) { echo = it; options.voiceEcho = it }
            }
        }
    }
}

/**
 * This device, as the desktop's This computer on its Host page: the picture's size in the screen's
 * own shape, the frame rate, and the bit rate (Auto by the picture, or Fixed).
 */
@Composable
private fun ThisDeviceGroup(sharing: Boolean) {
    val context = LocalContext.current
    val options = remember { Options(context) }
    val keep = remember { Keep(context) }
    Group("This device") {
        var height by remember { mutableIntStateOf(options.deviceHeight) }
        var fps by remember { mutableIntStateOf(options.deviceFps) }
        var kbps by remember { mutableIntStateOf(options.deviceKbps) }
        val picture = remember(height, fps, kbps) { net.gamernova.controltogether.DevicePicture.of(context, height, fps, kbps) }
        Option("Picture", "${picture.width} × ${picture.height} in the screen's own shape, at ${picture.fps} frames a second.") {
            ButtonRow(spacing = 6.dp) {
                listOf(720 to "720p", 1080 to "1080p", 1440 to "1440p", 2160 to "4K").forEach { (h, label) ->
                    CtButton(label, primary = height == h, onClick = { height = h; options.deviceHeight = h }, padding = small)
                }
            }
        }
        Option("Frame rate", "Pictures per second") {
            ButtonRow(spacing = 6.dp) {
                listOf(30 to "30 fps", 60 to "60 fps").forEach { (f, label) ->
                    CtButton(label, primary = fps == f, onClick = { fps = f; options.deviceFps = f }, padding = small)
                }
            }
        }
        val relay = keep.relayMode != 0
        Option(
            "Bit rate",
            when {
                relay && picture.auto -> "About ${picture.mbps} Mbit/s. This device sends it once, and the relay sends each friend a copy. Less plays better for friends on a phone or a slow connection."
                relay -> "At most ${picture.mbps} Mbit/s. This device sends it once, and the relay sends each friend a copy."
                picture.auto -> "About ${picture.mbps} Mbit/s of your upload for each friend: each gets a copy of their own. Less plays better for friends on a phone or a slow connection."
                else -> "At most ${picture.mbps} Mbit/s of your upload for each friend: each gets a copy of their own."
            },
        ) {
            ButtonRow(spacing = 6.dp) {
                CtButton("Auto", primary = kbps <= 0, onClick = { kbps = 0; options.deviceKbps = 0 }, padding = small)
                // Fixed starts where Auto is for this picture
                CtButton("Fixed", primary = kbps > 0, onClick = { if (kbps <= 0) { kbps = maxOf(1, picture.mbps) * 1000; options.deviceKbps = kbps } }, padding = small)
            }
        }
        if (kbps > 0) ValueSlider("", "", kbps / 1000, 1, 100, 1, "${kbps / 1000} Mbit/s") {
            kbps = it * 1000
            options.deviceKbps = kbps
        }
        if (sharing) MoreNote("Counts from the next time you share this device.")
    }
}

/** A value on a slider, its number beside the title; a TV remote's left and right move it a step. */

@OptIn(androidx.compose.material3.ExperimentalMaterial3Api::class)
@Composable
private fun ValueSlider(title: String, text: String, value: Int, min: Int, max: Int, step: Int, valueText: String, onChange: (Int) -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                if (title.isNotEmpty()) Text(title, style = MaterialTheme.typography.titleSmall)
                if (text.isNotEmpty()) Text(text, style = MaterialTheme.typography.bodySmall)
            }
            Text(valueText, style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft)
        }
        val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised)
        Slider(
            value = value.toFloat(),
            onValueChange = { onChange(it.toInt().coerceIn(min, max)) },
            valueRange = min.toFloat()..max.toFloat(),
            colors = colors,
            thumb = {
                Box(Modifier.size(20.dp).clip(RoundedCornerShape(999.dp)).background(Color.White).border(2.dp, Ct.brandFrom, RoundedCornerShape(999.dp)))
            },
            track = { state ->
                SliderDefaults.Track(sliderState = state, colors = colors, thumbTrackGapSize = 0.dp, drawStopIndicator = null, modifier = Modifier.height(6.dp))
            },
            modifier = Modifier.fillMaxWidth().onKeyEvent { e ->
                if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
                when (e.key) {
                    Key.DirectionLeft -> { onChange((value - step).coerceAtLeast(min)); true }
                    Key.DirectionRight -> { onChange((value + step).coerceAtMost(max)); true }
                    else -> false
                }
            },
        )
    }
}

// ==================================================================== setting sets

/**
 * Setting sets, as the desktop's: complete sets of settings, each with its own consoles and PSN
 * sign-in, and taking the set in use to another device in a file. Switching starts the app again.
 */
@Composable
private fun SetsGroup() {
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

    Group("Setting sets") {
        Text(
            "Complete sets of settings, each with its own consoles and PSN login: for example one for each person who uses this device.",
            style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(bottom = 8.dp),
        )
        names.forEach { n ->
            val inUse = n == sets.current
            val s = remember(n, names) { sets.summary(n) }
            Column(
                Modifier.fillMaxWidth().padding(vertical = 4.dp).clip(RoundedCornerShape(14.dp))
                    .background(if (inUse) Ct.focus.copy(alpha = 0.10f) else Ct.field)
                    .border(1.dp, if (inUse) Ct.focus.copy(alpha = 0.5f) else Ct.line, RoundedCornerShape(14.dp)).padding(12.dp),
            ) {
                if (renaming == n) {
                    OutlinedTextField(
                        value = renameText, onValueChange = { renameText = it; problem = "" }, singleLine = true,
                        placeholder = { Text("New name of the set", color = Ct.textDim) }, colors = fieldColors(),
                        textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text), modifier = Modifier.fillMaxWidth(),
                    )
                    if (problem.isNotEmpty()) Text(problem, color = Ct.bad, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
                    ButtonRow(Modifier.padding(top = 8.dp)) {
                        CtButton("Rename", onClick = {
                            val p = sets.problem(renameText, except = n)
                            if (p != null) problem = p
                            else { sets.rename(n, renameText); renaming = null; names = sets.names() }
                        }, padding = small)
                        CtButton("Cancel", primary = false, onClick = { renaming = null; problem = "" }, padding = small)
                    }
                } else {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f)) {
                            Text(shown(n), style = MaterialTheme.typography.titleSmall)
                            Text(
                                (if (s.consoles == 0) "No consoles" else if (s.consoles == 1) "1 console" else "${s.consoles} consoles") + " · " +
                                    (if (s.psn) "PSN logged in" else "PSN not logged in") + (if (s.streamer) " · streamer mode on" else ""),
                                style = MaterialTheme.typography.bodySmall,
                            )
                        }
                        if (inUse) Pill("In use", Ct.good)
                    }
                    ButtonRow(Modifier.padding(top = 8.dp)) {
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
        }
        if (newOpen) {
            OutlinedTextField(
                value = newName, onValueChange = { newName = it; problem = "" }, singleLine = true,
                placeholder = { Text("Name of the new set", color = Ct.textDim) }, colors = fieldColors(),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text), modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
            )
            if (problem.isNotEmpty() && renaming == null) Text(problem, color = Ct.bad, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
            ButtonRow(Modifier.padding(top = 8.dp)) {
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
            Option("New set", "Starts with the usual settings, and the app switches to it.") {
                CtButton("New set", primary = false, onClick = { newOpen = true; newName = ""; problem = "" }, padding = small)
            }
        }
        Option("Take your settings along", "Saves the set in use in a file you open on the other device.") {
            ButtonRow {
                CtButton("Save to a file…", primary = false, onClick = {
                    runCatching { save.launch("ControlTogether-${shown(sets.current)}.json") }
                }, padding = small)
                CtButton("Open a file…", primary = false, onClick = {
                    runCatching { open.launch(arrayOf("application/json", "text/plain", "application/octet-stream")) }
                }, padding = small)
            }
        }
        if (fileNote.isNotEmpty()) MoreNote(fileNote)
    }
    asking?.let { a -> Confirm(a, onClose = { asking = null }) }
}

/** A question before something that cannot be taken back. */
private class Ask(val title: String, val text: String, val yes: String, val danger: Boolean = false, val action: () -> Unit)

@Composable
private fun Confirm(a: Ask, onClose: () -> Unit) {
    Dialog(onDismissRequest = onClose) {
        Column(Modifier.widthIn(max = 440.dp).clip(RoundedCornerShape(20.dp)).background(Ct.popup).border(1.dp, Ct.lineStrong, RoundedCornerShape(20.dp)).padding(20.dp)) {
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
 * Settings › Logs, as the desktop's Updates & logs: hide personal details, detailed logs, the log
 * itself (to read, send or save), and Report a problem.
 */
@Composable
fun LogsGroup() {
    val context = LocalContext.current
    val options = remember { Options(context) }
    val uri = LocalUriHandler.current
    var sanitize by remember { mutableStateOf(options.logSanitize) }
    var verbose by remember { mutableStateOf(options.logVerbose) }
    var showing by remember { mutableStateOf(false) }
    Group("Logs") {
        Option("Hide personal details", "Addresses, invites and account IDs are left out, so logs can be shared.") {
            CtSwitch(sanitize) { sanitize = it; options.logSanitize = it }
        }
        Option("Detailed logs", "Much more detail, for finding problems.") {
            CtSwitch(verbose) { verbose = it; options.logVerbose = it }
        }
        Option("The log", "What the app did, this time and the time before, with what Android says about it. To read, send or save.") {
            CtButton("See the log", primary = false, onClick = { showing = true }, padding = small)
        }
        Option("Report a problem", "On GitHub, opens in your browser. A log from above helps to find it.") {
            CtButton("GitHub", primary = false, onClick = { runCatching { uri.openUri("https://github.com/Crypto90/ControlTogether/issues") } }, padding = small)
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
        Column(Modifier.fillMaxSize().background(Ct.ground).statusBarsPadding().navigationBarsPadding().padding(16.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text("The log", style = MaterialTheme.typography.headlineSmall)
                    Text(if (sanitize) "Without addresses, invites and IDs." else "With everything: addresses and invites too.", style = MaterialTheme.typography.bodySmall)
                }
                CtButton("Close", primary = false, onClick = onClose, padding = small)
            }
            ButtonRow(Modifier.padding(vertical = 10.dp)) {
                CtButton("Share", enabled = text != null, onClick = {
                    val t = text ?: return@CtButton
                    // An intent carries only so much: the newest part, the whole in a file
                    val i = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_SUBJECT, "ControlTogether log")
                        .putExtra(Intent.EXTRA_TEXT, if (t.length > 90_000) "…\n" + t.takeLast(90_000) else t)
                    runCatching { context.startActivity(Intent.createChooser(i, "Send the log")) }
                }, padding = small)
                CtButton("Save to a file…", primary = false, enabled = text != null, onClick = {
                    runCatching { save.launch("ControlTogether-log.txt") }
                }, padding = small)
            }
            if (note.isNotEmpty()) Text(note, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(bottom = 6.dp))
            val t = text
            if (t == null) Box(Modifier.fillMaxWidth().padding(24.dp), contentAlignment = Alignment.Center) { CircularProgressIndicator(color = Ct.focus) }
            else Box(
                Modifier.fillMaxSize().clip(RoundedCornerShape(12.dp)).background(Ct.field).border(1.dp, Ct.line, RoundedCornerShape(12.dp))
                    .verticalScroll(rememberScrollState()).horizontalScroll(rememberScrollState()).padding(10.dp),
            ) {
                Text(t, style = TextStyle(fontFamily = FontFamily.Monospace, fontSize = 11.sp, color = Ct.textSoft), softWrap = false)
            }
        }
    }
}

/** In Updates, as the desktop's: Support the project, Community. */
@Composable
fun HelpRows() {
    val uri = LocalUriHandler.current
    Column(Modifier.fillMaxWidth().padding(top = 14.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Option("Support the project", "A coffee on Ko-fi, opens in your browser.") {
            KofiButton { runCatching { uri.openUri("https://ko-fi.com/crypto90") } }
        }
        Option("Community", "Questions, news and people to play with, on Reddit. Opens in your browser.") {
            CtButton("Reddit", primary = false, onClick = { runCatching { uri.openUri("https://www.reddit.com/r/ControlTogether/") } }, padding = small)
        }
    }
}

/** About, credits and licenses, as the desktop's. */
@Composable
fun CreditsRows() {
    Column(Modifier.fillMaxWidth().padding(top = 12.dp)) {
        listOf(
            "Built on chiaki-ng" to "by Street Pea",
            "Fork of Chiaki" to "by Florian Markl, at version 2.1.1",
            "License" to "This program is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General Public License version 3 as published by the Free Software Foundation.\n\n" +
                "This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.",
        ).forEach { (title, text) ->
            Text(title, style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
            Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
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
