// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Intent
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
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
 * Settings › Network & invites, as the desktop's: the meeting point and the list of public rooms,
 * each on or off and the project's server or one's own, the page for friends in a web browser, and
 * the address lookup (STUN). Guests' sessions take them from the next join, hosting from the next
 * time one shares.
 */
@Composable
fun NetworkGroup(keep: Keep, inGame: Boolean) {
    val context = LocalContext.current
    val options = remember { Options(context) }
    Group("Network & invites") {
        var meet by remember { mutableStateOf(keep.meet) }
        Option(
            "Meeting point",
            if (meet) "Lets friends in without a forwarded port. Each side leaves a short sealed note with its address there; nothing else passes through it."
            else "Off: friends need a forwarded port, friends in a web browser cannot come, and you cannot join others through it either.",
        ) { CtSwitch(meet) { meet = it; keep.meet = it } }
        ServerRow(
            kind = SettingsNative.SERVER_MEET, value = options.meetServer, enabled = meet,
            defaultTitle = "Default server", hint = "example.org/meet.php",
            problem = "This address does not work, so no meeting point is used.",
        ) { options.meetServer = it }

        var roomsOn by remember { mutableStateOf(!isOff(options.roomsServer)) }
        Option(
            "Public rooms",
            if (roomsOn) "The list on the start page, and where a public room of yours is listed. It only lists rooms."
            else "Off: no list of public rooms on the start page, and no public room of your own.",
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
            kind = SettingsNative.SERVER_ROOMS, value = if (roomsOn) options.roomsServer else options.roomsServerKept, enabled = roomsOn,
            defaultTitle = "Default server", hint = "example.org/rooms.php",
            problem = "This address does not work. It needs https://, except on this device.",
        ) { if (roomsOn) options.roomsServer = it else options.roomsServerKept = it }

        Option("Page for browsers", "Where friends without the app open your link.") {}
        ServerRow(
            kind = SettingsNative.SERVER_PAGE, value = options.pageServer, enabled = true,
            defaultTitle = "Default page", ownTitle = "Your own copy of the page", hint = "example.org/play/",
            problem = "This address does not work.",
        ) { options.pageServer = it }

        StunOption(keep)
        if (inGame) MoreNote("Network settings count from the next join, and from the next time you share.")
    }
}

/**
 * Which server a service uses: the default one (its address shown), or one's own, typed in when
 * wanted; under the row that names the service, as the desktop's.
 */
@Composable
private fun ServerRow(
    kind: Int,
    value: String,
    enabled: Boolean,
    defaultTitle: String,
    hint: String,
    problem: String,
    ownTitle: String = "Your own server",
    onCommit: (String) -> Unit,
) {
    var saved by remember(value) { mutableStateOf(value) }
    var text by remember(value) { mutableStateOf(value) }
    var editing by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf("") }
    val own = saved.isNotEmpty()
    val open = editing || own
    val defaultAddress = remember(kind) { SettingsNative.serverUrl(kind, "")?.removePrefix("https://").orEmpty() }
    fun use() {
        val t = text.trim()
        when {
            t.isEmpty() -> { saved = ""; editing = false; error = ""; onCommit("") }
            isOff(t) || SettingsNative.serverUrl(kind, t) == null -> error = problem
            else -> { saved = t; editing = false; error = ""; onCommit(t) }
        }
    }
    Column(Modifier.fillMaxWidth().padding(start = 14.dp, bottom = 8.dp).alpha(if (enabled) 1f else 0.5f)) {
        Text(if (own && !editing) ownTitle else defaultTitle, style = MaterialTheme.typography.titleSmall)
        if (!open) {
            Text(defaultAddress, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
            ButtonRow(Modifier.padding(top = 8.dp)) {
                CtButton("Use my own…", primary = false, enabled = enabled, onClick = { editing = true; text = ""; error = "" }, padding = small)
            }
        } else {
            Row(Modifier.padding(top = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                OutlinedTextField(
                    value = text,
                    onValueChange = { text = it; error = "" },
                    enabled = enabled,
                    singleLine = true,
                    placeholder = { Text(hint, color = Ct.textDim) },
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Uri, imeAction = ImeAction.Done),
                    keyboardActions = KeyboardActions(onDone = { use() }),
                    colors = fieldColors(),
                    textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                    modifier = Modifier.weight(1f),
                )
            }
            ButtonRow(Modifier.padding(top = 8.dp)) {
                CtButton("Use", enabled = enabled && text.trim() != saved, onClick = { use() }, padding = small)
                CtButton("Default", primary = false, enabled = enabled, onClick = { text = ""; use() }, padding = small)
            }
            if (error.isNotEmpty()) Text(error, color = Ct.bad, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
        }
    }
}

/** The address lookup (STUN): Google's, then Cloudflare's; never; or one's own. */
@Composable
private fun StunOption(keep: Keep) {
    var stun by remember { mutableStateOf(keep.stun) }
    var own by remember { mutableStateOf(keep.stun.takeIf { it != "off" }.orEmpty()) }
    var ownOpen by remember { mutableStateOf(keep.stun.isNotEmpty() && keep.stun != "off") }
    var ownError by remember { mutableStateOf("") }
    Option(
        "Address lookup (STUN)",
        when {
            stun == "off" -> "Never asked: your internet address is not looked up. Friends find you through the meeting point, or the address in the invite."
            stun.isNotEmpty() -> "Your own server: $stun"
            else -> "Asked only for your internet address, so the meeting point can connect you. Google's, then Cloudflare's."
        },
    ) {
        ButtonRow(spacing = 6.dp) {
            CtButton("Default", primary = stun.isEmpty() && !ownOpen, onClick = { stun = ""; keep.stun = ""; ownOpen = false; ownError = "" }, padding = small)
            CtButton("Never", primary = stun == "off", onClick = { stun = "off"; keep.stun = "off"; ownOpen = false; ownError = "" }, padding = small)
            CtButton("Use my own…", primary = ownOpen, onClick = { ownOpen = true }, padding = small)
        }
    }
    if (ownOpen) {
        fun save() {
            val t = own.trim()
            if (Native.checkStun(t)) { stun = t; keep.stun = t; ownError = "" }
            else ownError = "That is no server address. Write it as host:port, such as stun.example.org:3478."
        }
        Row(Modifier.padding(top = 4.dp), verticalAlignment = Alignment.CenterVertically) {
            OutlinedTextField(
                value = own,
                onValueChange = { own = it; ownError = "" },
                singleLine = true,
                placeholder = { Text("host:port", color = Ct.textDim) },
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                keyboardActions = KeyboardActions(onDone = { save() }),
                colors = fieldColors(),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                modifier = Modifier.weight(1f),
            )
            Spacer(Modifier.width(8.dp))
            CtButton("Use", onClick = { save() }, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
        }
        if (ownError.isNotEmpty()) Text(ownError, color = Ct.bad, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
    }
}

// ==================================================================== more groups

/**
 * The settings after the desktop's General, Sound & Wi-Fi (weak connection, cleaner voice), This
 * device's picture and Setting sets, as items of the settings' list.
 */
fun LazyListScope.moreSettings(sharingDevice: Boolean) {
    item { GeneralGroup() }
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
        Option(
            "Streamer mode",
            "Hides addresses, invites and room codes while your screen is on a stream, or shared with friends as This device.",
        ) { CtSwitch(Streamer.on) { options.streamerMode = it } }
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
    }
}

/**
 * The voice chat's microphone: Android's own noise suppressor and echo canceller, each on or off
 * (Android sets how strongly; there are no levels to choose, as the desktop's Speex has).
 */
@Composable
private fun CleanerVoiceGroup() {
    val context = LocalContext.current
    val options = remember { Options(context) }
    val noiseThere = remember { android.media.audiofx.NoiseSuppressor.isAvailable() }
    val echoThere = remember { android.media.audiofx.AcousticEchoCanceler.isAvailable() }
    Group("Cleaner voice") {
        var noise by remember { mutableStateOf(options.voiceNoise) }
        var echo by remember { mutableStateOf(options.voiceEcho) }
        Option(
            "Remove noise",
            if (noiseThere) "Android's noise suppression for your microphone in the voice chat. Android sets how strongly: it has no levels to choose."
            else "This device has no noise suppression of its own: Android's voice mode for calls cleans your voice as far as it can.",
        ) { CtSwitch(noise && noiseThere, enabled = noiseThere) { noise = it; options.voiceNoise = it } }
        Option(
            "Remove echo",
            if (echoThere) "So friends do not hear themselves from your speaker. Best left on without headphones."
            else "This device has no echo cancelling of its own: with headphones nobody hears an echo.",
        ) { CtSwitch(echo && echoThere, enabled = echoThere) { echo = it; options.voiceEcho = it } }
        MoreNote("From the next time you switch your microphone on. With both off your voice goes as the microphone hears it.")
    }
}

/** What friends get of this device's screen when you share it (This device), as the desktop's Picture and Quality. */
@Composable
private fun ThisDeviceGroup(sharing: Boolean) {
    val context = LocalContext.current
    val options = remember { Options(context) }
    Group("This device") {
        var height by remember { mutableIntStateOf(options.deviceHeight) }
        var fps by remember { mutableIntStateOf(options.deviceFps) }
        var mbps by remember { mutableIntStateOf(options.deviceMbps) }
        Option("Picture size", "What friends get of this device's screen, in its own shape. A bigger picture needs a faster upload.") {
            ButtonRow(spacing = 6.dp) {
                listOf(540 to "540p", 720 to "720p", 1080 to "1080p").forEach { (h, label) ->
                    CtButton(label, primary = height == h, onClick = { height = h; options.deviceHeight = h }, padding = small)
                }
            }
        }
        Option("Frame rate", "Pictures per second. 60 is smoother; 30 needs half the upload and less battery.") {
            ButtonRow(spacing = 6.dp) {
                listOf(30 to "30 fps", 60 to "60 fps").forEach { (f, label) ->
                    CtButton(label, primary = fps == f, onClick = { fps = f; options.deviceFps = f }, padding = small)
                }
            }
        }
        ValueSlider("Bit rate", "Stays at what you choose: more is sharper, and each friend gets a copy of it.", mbps, 1, 30, 1, "$mbps Mbit/s") {
            mbps = it
            options.deviceMbps = it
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
                Text(title, style = MaterialTheme.typography.titleSmall)
                Text(text, style = MaterialTheme.typography.bodySmall)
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
            "Complete sets of settings, each with its own consoles and PSN sign-in: for example one for each person who uses this device.",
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
                                    (if (s.psn) "PSN signed in" else "PSN not signed in") + (if (s.streamer) " · streamer mode on" else ""),
                                style = MaterialTheme.typography.bodySmall,
                            )
                        }
                        if (inUse) Pill("In use", Ct.good)
                    }
                    ButtonRow(Modifier.padding(top = 8.dp)) {
                        if (!inUse) CtButton("Switch to it", onClick = {
                            asking = Ask("Switch to “${shown(n)}”?", "The app starts again with its settings, consoles and PSN sign-in.", "Switch") { sets.switchTo(n); sets.restartApp() }
                        }, padding = small)
                        if (n.isNotEmpty()) CtButton("Rename", primary = false, onClick = { renaming = n; renameText = n; problem = "" }, padding = small)
                        if (!inUse) CtButton("Delete", primary = false, onClick = {
                            asking = Ask("Delete the set “${shown(n)}”?", "Its settings, consoles and PSN sign-in go with it.", "Delete", danger = true) {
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
        Option("Report a problem", "On GitHub, opens in your browser. The log above helps to find it: send it along.") {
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
            CtButton("Ko-fi", primary = false, onClick = { runCatching { uri.openUri("https://ko-fi.com/crypto90") } }, padding = small)
        }
        Option("Community", "Questions, news and people to play with, on Reddit. Opens in your browser.") {
            CtButton("Reddit", primary = false, onClick = { runCatching { uri.openUri("https://www.reddit.com/r/ControlTogether/") } }, padding = small)
        }
    }
}
