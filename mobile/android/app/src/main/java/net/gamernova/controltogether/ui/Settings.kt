// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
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
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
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
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.BuildConfig
import net.gamernova.controltogether.Keep
import net.gamernova.controltogether.Native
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
 * Settings, as the desktop app's for someone who joins: Picture, Sound, Controllers, Network &
 * invites, and what this app is. Each change is kept at once; sound and rumble change at once
 * in a session too, the network from the next join on.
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
    onClose: () -> Unit,
) {
    BackHandler { onClose() }
    LazyColumn(
        Modifier
            .fillMaxSize()
            .background(Brush.verticalGradient(listOf(Ct.ground, Ct.field)))
            .statusBarsPadding()
            .navigationBarsPadding(),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        item {
            Row(
                Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(start = 20.dp, end = 20.dp, top = 18.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Column(Modifier.weight(1f)) {
                    Text("Settings", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.ExtraBold)
                    Text("Kept on this device. Sound and rumble change at once.", style = MaterialTheme.typography.bodyMedium)
                }
                CtButton("Done", onClick = onClose, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
            }
        }

        // The desktop's Picture › Window (the pointer) and Decoding, before the picture's size (SettingsMore.kt)
        item { PictureDecodingGroups() }

        item {
            Group("Picture") {
                Option("Picture size", "Auto takes the smaller picture when the connection is too slow for the original.") {
                    ButtonRow(spacing = 6.dp) {
                        listOf(0 to "Auto", 1 to "Original", 2 to "Smaller").forEach { (c, label) ->
                            CtButton(label, primary = picture == c, onClick = { onPicture(c) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                        }
                    }
                }
                // HDR from one's own PS5, where this screen shows it (Hdr.kt)
                val hdrShown = remember { net.gamernova.controltogether.Hdr.supported }
                var hdr by remember { mutableStateOf(net.gamernova.controltogether.Hdr.wanted) }
                Option(
                    "HDR",
                    if (hdrShown) "Your own PS5 sends its picture in HDR: brighter highlights, richer colours. Friends' sessions come as their host sends them."
                    else "This screen does not show HDR, so your own PS5 sends its picture without it, and HDR from friends is shown in SDR.",
                ) {
                    Switch(
                        checked = hdrShown && hdr,
                        enabled = hdrShown,
                        onCheckedChange = { hdr = it; net.gamernova.controltogether.Hdr.wanted = it },
                        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                    )
                }
                if (inGame) Note("The picture size changes at the next join.")
            }
        }

        // Picture › Rendering's Colour (SettingsMore.kt)
        item { ColourGroup() }

        // Stream quality, as the desktop's page after Picture: consoles' and game computers' (OwnSettings.kt)
        ownSettings()

        // Sound & Wi-Fi › Devices before the volumes (SettingsMore.kt)
        item { DevicesGroup() }

        item {
            Group("Sound") {
                var game by remember { mutableIntStateOf(keep.gameVolume) }
                var voices by remember { mutableIntStateOf(keep.voiceVolume) }
                var music by remember { mutableIntStateOf(keep.musicVolume) }
                Volume("Game sound", "What the console or computer plays.", game) { game = it; keep.gameVolume = it; onVolumes() }
                ConsoleMicOptions() // the console microphone at the start (OwnSettings.kt)
                Volume("Voices", "Everyone in the voice chat.", voices) { voices = it; keep.voiceVolume = it; onVolumes() }
                Volume("Room music", "The music the host plays to the room.", music) { music = it; keep.musicVolume = it; onVolumes() }
            }
        }

        item {
            Group("Chat") {
                var previews by remember { mutableStateOf(keep.linkPreviews) }
                Option("Preview links I post", "In sessions. Your app opens the link once to make the preview; the others never open it.") {
                    Switch(
                        checked = previews, onCheckedChange = { previews = it; keep.linkPreviews = it; onVolumes() },
                        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                    )
                }
            }
        }

        item { StatsGroup(keep) }
        item { WeakConnectionGroup() } // the desktop's Sound & Wi-Fi › Weak connection (OwnSettings.kt)

        item {
            Group("Controllers") {
                Option("Test", if (padName.isBlank()) "Press a button or move a stick on your controller." else padName) {}
                PadTest(pad, padKind)
                var level by remember { mutableIntStateOf(keep.rumbleLevel) }
                Option("Rumble strength", "How strongly your controller rumbles when the game asks for it.") {
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                        Stepper(level, 0, 5, RumbleNames[level]) { level = it; keep.rumbleLevel = it }
                        CtButton("Try", primary = false, enabled = level > 0, onClick = onTryRumble, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                    }
                }
                // What a DualSense gets over Bluetooth, and what only with the cable (DualSense.kt)
                var cable by remember { mutableStateOf(net.gamernova.controltogether.DualSense.cableWanted) }
                Option(
                    "DualSense on a cable",
                    "Plugged in with USB, your DualSense plays the game's haptics and adaptive triggers (Android asks once). " +
                        "Over Bluetooth Android lets apps only rumble it: the haptics become rumble, the triggers stay plain.",
                ) {
                    Switch(
                        checked = cable,
                        onCheckedChange = { cable = it; net.gamernova.controltogether.DualSense.cableWanted = it },
                        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                    )
                }
            }
        }

        item {
            Group("Controller skins") {
                Option(
                    "Your controller's look",
                    "How your controller looks to everybody in your sessions: a free colour, or one of the project's skins. " +
                        "Your supporter key and codes from Ko-fi are there too.",
                ) {
                    CtButton("Choose your look", onClick = onLooks, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                }
            }
        }

        item {
            Group("Network & invites") {
                var meet by remember { mutableStateOf(keep.meet) }
                var stun by remember { mutableStateOf(keep.stun) }
                var own by remember { mutableStateOf(keep.stun.takeIf { it != "off" }.orEmpty()) }
                var ownOpen by remember { mutableStateOf(keep.stun.isNotEmpty() && keep.stun != "off") }
                var ownError by remember { mutableStateOf("") }
                Option(
                    "Meeting point",
                    if (meet) "Lets you in without a forwarded port on your friend's side. Each side leaves a short sealed note with its address there; nothing else passes through it."
                    else "Off: you join only through the address in the invite, so your friend needs a forwarded port.",
                ) {
                    Switch(
                        checked = meet,
                        onCheckedChange = { meet = it; keep.meet = it },
                        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                    )
                }
                Option(
                    "Address lookup (STUN)",
                    when {
                        stun == "off" -> "Never asked: your internet address is not looked up, so only the invite's address is tried."
                        stun.isNotEmpty() -> "Your own server: $stun"
                        else -> "Asked only for your internet address, so the meeting point can connect you. Google's, then Cloudflare's."
                    },
                ) {
                    ButtonRow(spacing = 6.dp) {
                        CtButton("Default", primary = stun.isEmpty() && !ownOpen, onClick = { stun = ""; keep.stun = ""; ownOpen = false; ownError = "" },
                            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                        CtButton("Never", primary = stun == "off", onClick = { stun = "off"; keep.stun = "off"; ownOpen = false; ownError = "" },
                            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                        CtButton("Use my own…", primary = ownOpen, onClick = { ownOpen = true },
                            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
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
                            colors = OutlinedTextFieldDefaults.colors(
                                focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
                                focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
                                cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
                            ),
                            textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                            modifier = Modifier.weight(1f),
                        )
                        Spacer(Modifier.width(8.dp))
                        CtButton("Use", onClick = { save() }, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                    }
                    if (ownError.isNotEmpty()) Text(ownError, color = Ct.bad, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
                }
                if (inGame) Note("Network settings count from the next join.")
            }
        }

        // Network & invites › Automation, as the desktop's (SettingsMore.kt)
        item { AutomationGroup() }

        item { YourConsolesGroup() } // the consoles hidden from the start page (OwnSettings.kt)

        item {
            Group("Hosting") {
                var web by remember { mutableStateOf(keep.hostWeb) }
                Option("Friends in a web browser", "Friends without the app join in their web browser with a link.") {
                    Switch(
                        checked = web,
                        onCheckedChange = { web = it; keep.hostWeb = it },
                        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                    )
                }
                val offered = remember { Native.relayOffered() }
                var relay by remember { mutableIntStateOf(keep.relayMode.let { if (it == 1 && !offered) 0 else it }) }
                var key by remember { mutableStateOf(keep.relayKey) }
                var link by remember { mutableStateOf(keep.relayLink) }
                Option(
                    "Relay",
                    when (relay) {
                        1 -> "For supporters: friends join through the project's server, so this device sends the game only once, and up to 16 can play."
                        2 -> "Paste your relay's link (controltogether-relay://…). Friends join through it, up to 16 with you."
                        else -> "Off: friends join this device directly, up to 8 with you."
                    },
                ) {
                    ButtonRow(spacing = 6.dp) {
                        CtButton("Off", primary = relay == 0, onClick = { relay = 0; keep.relayMode = 0 }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                        if (offered) CtButton("The project's relay", primary = relay == 1, onClick = { relay = 1; keep.relayMode = 1 },
                            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                        CtButton("Your own relay", primary = relay == 2, onClick = { relay = 2; keep.relayMode = 2 }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                    }
                }
                if (relay == 1) {
                    SettingField(key, { key = it; keep.relayKey = it.trim() }, "Access key")
                    Note(if (keep.supporterKey.isBlank()) "Empty: your supporter key (Settings › Controller skins), which you do not have here yet."
                        else "Empty: your supporter key.")
                }
                if (relay == 2) SettingField(link, { link = it; keep.relayLink = it.trim() }, "controltogether-relay://…")
                HostingNetwork(keep, web)
                if (inGame) Note("Hosting settings count from the next time you share.")
            }
        }

        item { NotificationsGroup() }

        item { UpdatesGroup() }

        item {
            Group("About") {
                val uri = LocalUriHandler.current
                Text("ControlTogether ${BuildConfig.VERSION_NAME}", style = MaterialTheme.typography.titleSmall)
                Text("Core ${Native.version()} · free software under the GNU AGPL 3.0", style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
                ButtonRow(Modifier.padding(top = 12.dp)) {
                    CtButton("controltogether.com", primary = false, onClick = { runCatching { uri.openUri("https://controltogether.com") } },
                        padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                    CtButton("Source code", primary = false, onClick = { runCatching { uri.openUri("https://github.com/Crypto90/ControlTogether") } },
                        padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
        }
        item { Spacer(Modifier.height(24.dp)) }
    }
}

/**
 * The stream statistics, as the desktop's (Settings › Sound & Wi-Fi): off, a compact line of what
 * is chosen here, or every number; the stats button in the session's menu steps through them too.
 */
@Composable
private fun StatsGroup(keep: Keep) {
    Group("Stream statistics") {
        var level by remember { mutableIntStateOf(keep.statsLevel) }
        var items by remember { mutableIntStateOf(keep.statsItems) }
        Option(
            "Stream statistics while playing",
            when (level) {
                1 -> "One small line of what you choose below."
                2 -> "Every number on a card."
                else -> "The stats button in the stream menu steps through these too."
            },
        ) {
            ButtonRow(spacing = 6.dp) {
                listOf(0 to "Off", 1 to "Compact", 2 to "Detailed").forEach { (l, label) ->
                    CtButton(label, primary = level == l, onClick = { level = l; keep.statsLevel = l }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
        }
        if (level == 1) {
            // What this app measures: no game computer's encoder here
            val choices = remember {
                runCatching {
                    val a = org.json.JSONArray(net.gamernova.controltogether.RoomNative.text(net.gamernova.controltogether.RoomNative.statsItems(net.gamernova.controltogether.RoomNative.STATS_ENCODER)))
                    (0 until a.length()).map { a.getJSONObject(it) }.map { Triple(it.optInt("bit"), it.optString("title"), it.optString("text")) }
                }.getOrDefault(emptyList())
            }
            choices.forEach { (bit, title, text) ->
                Row(Modifier.fillMaxWidth().padding(start = 12.dp, top = 6.dp, bottom = 2.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f).padding(end = 12.dp)) {
                        Text(title, style = MaterialTheme.typography.titleSmall)
                        Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
                    }
                    Switch(
                        checked = items and bit != 0,
                        onCheckedChange = { on -> items = if (on) items or bit else items and bit.inv(); keep.statsItems = items },
                        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                    )
                }
            }
        }
    }
}

/**
 * Hosting's part of the desktop's Network page (its "Your connection", in its order): one's own address
 * on the internet, the UDP ports, and the router opening them by itself (UPnP), for friends who cannot
 * get in through the meeting point.
 */
@Composable
private fun HostingNetwork(keep: Keep, web: Boolean) {
    var upnp by remember { mutableStateOf(keep.hostUpnp) }
    var address by remember { mutableStateOf(keep.hostAddress) }
    Option("Own internet address", "Only for a name of your own, such as myhome.dyndns.org, that stays valid when your address changes.") {
        SettingField(address, { address = it; keep.hostAddress = it.trim() }, "Found by itself")
    }
    var port by remember { mutableStateOf(keep.hostPort.takeIf { it > 0 }?.toString() ?: "") }
    var webPort by remember { mutableStateOf(keep.hostWebPort.takeIf { it > 0 }?.toString() ?: "") }
    fun valid(text: String) = text.isEmpty() || text.toIntOrNull()?.let { it in 1..65535 } == true
    Option("UDP port", "Forward it in your router only if a friend cannot connect.") {
        SettingField(port, { t ->
            port = t.filter(Char::isDigit).take(5)
            if (valid(port)) keep.hostPort = port.toIntOrNull() ?: 0
        }, "Any")
    }
    if (web) Option("UDP port for browsers", "Friends in a web browser come in on a port of their own. Forward it as well if one cannot connect.") {
        SettingField(webPort, { t ->
            webPort = t.filter(Char::isDigit).take(5)
            if (valid(webPort)) keep.hostWebPort = webPort.toIntOrNull() ?: 0
        }, port.toIntOrNull()?.takeIf { it in 1..65534 }?.let { (it + 1).toString() } ?: "Any")
    }
    if (!valid(port) || !valid(webPort)) Text("That is no port: 1 to 65535, or empty for any.", color = Ct.bad, style = MaterialTheme.typography.bodySmall)
    Option(
        "Open the ports on the router by itself",
        if (web) "While you share, the app asks your router (UPnP) to forward these two ports, and closes them when you stop. Some routers have this turned off."
        else "While you share, the app asks your router (UPnP) to forward this port, and closes it when you stop. Some routers have this turned off.",
    ) {
        Switch(
            checked = upnp,
            onCheckedChange = { upnp = it; keep.hostUpnp = it },
            colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
        )
    }
}

@Composable
private fun Group(title: String, content: @Composable () -> Unit) {
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        SectionTitle(title)
        CtCard { content() }
    }
}

/** One option: a clear title, a line that explains it, and its control. */
@Composable
private fun Option(title: String, text: String, control: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                Text(title, style = MaterialTheme.typography.titleSmall)
                Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
            }
        }
        Box(Modifier.padding(top = 8.dp)) { control() }
    }
}

@Composable
private fun SettingField(value: String, onChange: (String) -> Unit, placeholder: String) {
    OutlinedTextField(
        value = value,
        onValueChange = onChange,
        singleLine = true,
        placeholder = { Text(placeholder, color = Ct.textDim) },
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
        colors = OutlinedTextFieldDefaults.colors(
            focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
            focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
            cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
        ),
        textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
        modifier = Modifier.fillMaxWidth().padding(top = 6.dp),
    )
}

@Composable
private fun Note(text: String) {
    Text(text, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 8.dp))
}

/** A volume from 0 to 100 %: a slider, which a TV remote's left and right move in steps of five. */
@OptIn(androidx.compose.material3.ExperimentalMaterial3Api::class)
@Composable
private fun Volume(title: String, text: String, value: Int, onChange: (Int) -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text(title, style = MaterialTheme.typography.titleSmall)
                Text(text, style = MaterialTheme.typography.bodySmall)
            }
            Text(if (value == 0) "Off" else "$value %", style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft)
        }
        val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised)
        Slider(
            value = value.toFloat(),
            onValueChange = { onChange(it.toInt().coerceIn(0, 100)) },
            valueRange = 0f..100f,
            colors = colors,
            // A round knob on a plain track, as the desktop's sliders
            thumb = {
                Box(Modifier.size(20.dp).clip(RoundedCornerShape(999.dp)).background(Color.White).border(2.dp, Ct.brandFrom, RoundedCornerShape(999.dp)))
            },
            track = { state ->
                SliderDefaults.Track(sliderState = state, colors = colors, thumbTrackGapSize = 0.dp, drawStopIndicator = null,
                    modifier = Modifier.height(6.dp))
            },
            modifier = Modifier.fillMaxWidth().onKeyEvent { e ->
                if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
                when (e.key) {
                    Key.DirectionLeft -> { onChange((value - 5).coerceAtLeast(0)); true }
                    Key.DirectionRight -> { onChange((value + 5).coerceAtMost(100)); true }
                    else -> false
                }
            },
        )
    }
}

/** − value + : for a few named steps. */
@Composable
private fun Stepper(value: Int, min: Int, max: Int, label: String, onChange: (Int) -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        CtButton("−", primary = false, enabled = value > min, onClick = { onChange(value - 1) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        Text(label, style = MaterialTheme.typography.labelLarge, modifier = Modifier.width(96.dp).padding(horizontal = 8.dp),
            textAlign = androidx.compose.ui.text.style.TextAlign.Center)
        CtButton("+", primary = false, enabled = value < max, onClick = { onChange(value + 1) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
    }
}

/** What the app reads from the controller in hand: its buttons light up, the sticks and triggers move. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun PadTest(pad: PadState, kind: Int) {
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
    Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Ct.field).border(1.dp, Ct.line, RoundedCornerShape(14.dp)).padding(14.dp)) {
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
        Text(label, style = MaterialTheme.typography.labelMedium, color = if (down) Color.White else Ct.textSoft, fontWeight = FontWeight.Bold)
    }
}

@Composable
private fun Trigger(label: String, value: Int) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(label, style = MaterialTheme.typography.labelMedium, color = Ct.textSoft, modifier = Modifier.width(30.dp))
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
