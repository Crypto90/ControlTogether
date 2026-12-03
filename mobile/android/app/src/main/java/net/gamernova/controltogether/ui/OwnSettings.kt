// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.Hdr
import net.gamernova.controltogether.OwnSettings

/**
 * One's own console and game computer in Settings, as the desktop's pages and in their order:
 * Stream quality (after Picture: a PS5's or PS4's values for at home and away, then game
 * computers'), the console microphone (in Sound, as the desktop's Sound & Wi-Fi › Game sound), and
 * Your consoles' hidden ones (after Network & invites).
 */
fun LazyListScope.ownSettings() {
    item { StreamQualityGroup() }
    item { GameComputersGroup() }
}

@Composable
private fun rememberOwn(): OwnSettings {
    val context = LocalContext.current
    return remember { OwnSettings(context) }
}

@Composable
private fun OwnGroup(title: String, note: String = "", content: @Composable () -> Unit) {
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        SectionTitle(title)
        if (note.isNotEmpty()) Text(note, style = MaterialTheme.typography.bodySmall, color = Ct.textDim, modifier = Modifier.padding(bottom = 8.dp))
        CtCard { content() }
    }
}

/** One option: a clear title, a line that explains it, and its control. */
@Composable
private fun OwnOption(title: String, text: String, control: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Text(title, style = MaterialTheme.typography.titleSmall)
        if (text.isNotEmpty()) Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
        Column(Modifier.padding(top = 8.dp)) { control() }
    }
}

@Composable
private fun Choices(options: List<String>, chosen: Int, enabled: Boolean = true, onChoose: (Int) -> Unit) {
    ButtonRow(spacing = 6.dp) {
        options.forEachIndexed { i, label ->
            CtButton(label, primary = chosen == i, enabled = enabled, onClick = { onChoose(i) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
}

@Composable
private fun OwnSwitch(checked: Boolean, enabled: Boolean = true, onChange: (Boolean) -> Unit) {
    Switch(
        checked = checked, enabled = enabled, onCheckedChange = onChange,
        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
    )
}

/** In Mbit/s, 2 to 100, as the desktop's slider: its value, and under it what the resolution uses by itself. */
@Composable
private fun MbpsSlider(mbps: Int, onChange: (Int) -> Unit, note: String = "") {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Slider(
            value = mbps.toFloat(), onValueChange = { onChange(Math.round(it)) }, valueRange = 2f..100f, steps = 97,
            colors = SliderDefaults.colors(thumbColor = Ct.focus, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised),
            modifier = Modifier.weight(1f),
        )
        Column(Modifier.width(110.dp).padding(start = 12.dp)) {
            Text("$mbps Mbit/s", style = MaterialTheme.typography.titleSmall)
            if (note.isNotEmpty()) Text(note, style = MaterialTheme.typography.bodySmall, color = Ct.textDim)
        }
    }
}

/** The tile of a column, as the desktop's: cyan for at home, violet for away. */
@Composable
private fun ColumnTile(home: Boolean, size: Int = 24) {
    Box(
        Modifier.size(size.dp).clip(RoundedCornerShape((size * 0.31f).dp))
            .background(if (home) Color(0f, 242 / 255f, 1f, 0.12f) else Color(140 / 255f, 82 / 255f, 1f, 0.18f)),
        contentAlignment = Alignment.Center,
    ) {
        Text(if (home) "⌂" else "◍", color = if (home) Color(0xFF9EF7FF) else Color(0xFFCDB6FF), style = MaterialTheme.typography.labelMedium)
    }
}

/** The heads of the two columns, as the desktop's table: its tile, its name, and where it applies. */
@Composable
private fun ColumnHeads() {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.padding(vertical = 6.dp)) {
        for (home in listOf(true, false)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                ColumnTile(home, 32)
                Column(Modifier.padding(start = 10.dp)) {
                    Text(if (home) "At home" else "Away", style = MaterialTheme.typography.titleSmall)
                    Text(if (home) "Same network as the console" else "Over the internet, also through PSN", style = MaterialTheme.typography.bodySmall)
                }
            }
        }
    }
}

/** At home and Away, one under the other, each with its caption, as the desktop's table when it is narrow. */
@Composable
private fun HomeAway(content: @Composable (home: Boolean) -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        for (home in listOf(true, false)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                ColumnTile(home)
                Text(if (home) "At home" else "Away", style = MaterialTheme.typography.labelLarge, color = Ct.textSoft,
                    modifier = Modifier.padding(start = 8.dp))
            }
            content(home)
        }
    }
}

@Composable
private fun StreamQualityGroup() {
    val own = rememberOwn()
    // Starts on the PS4 when all consoles here are PS4s
    val context = LocalContext.current
    var ps5 by remember { mutableStateOf(net.gamernova.controltogether.ConsoleStore(context).list().let { l -> l.isEmpty() || l.any { it.ps5 } }) }
    val kind = if (ps5) "PS5" else "PS4"
    // Read anew after each change (and after Back to the defaults)
    var version by remember { mutableIntStateOf(0) }
    var resetting by remember { mutableStateOf(false) }
    OwnGroup("Stream quality",
        "What your consoles and game computers send you. Each kind of console keeps its own values, for at home and away; game computers have theirs at the end.") {
        OwnOption("Values for", "The kind of console the values below are for.") {
            Choices(listOf("PS5", "PS4"), if (ps5) 0 else 1) { ps5 = it == 0 }
        }
        ColumnHeads()
        key(version, kind) {
            OwnOption("Resolution", if (ps5) "1080p: PS5 and PS4 Pro" else "1080p only on a PS4 Pro") {
                HomeAway { home ->
                    val r = own.resolution(kind, home)
                    Choices(OwnSettings.NAMES, r - 1) { own.setResolution(kind, home, it + 1); version++ }
                }
            }
            OwnOption("Frame rate", "Pictures per second") {
                HomeAway { home ->
                    Choices(listOf("30 fps", "60 fps"), if (own.fps(kind, home) >= 60) 1 else 0) { own.setFps(kind, home, (it + 1) * 30); version++ }
                }
            }
            OwnOption("Bitrate", "More is sharper, needs a steadier line") {
                HomeAway { home ->
                    val res = own.resolution(kind, home)
                    val standard = OwnSettings.STANDARD_MBPS[res - 1]
                    var mbps by remember { mutableIntStateOf(own.bitrate(kind, home).let { if (it > 0) it / 1000 else standard }) }
                    MbpsSlider(mbps, { mbps = it; own.setBitrate(kind, home, it * 1000) }, "${OwnSettings.NAMES[res - 1]} alone: $standard")
                }
            }
            // The PS4 always sends H264. HDR is Settings › Picture › HDR here: a phone has no renderer to choose
            if (ps5) OwnOption("Video codec", "HDR needs Picture › HDR, and H265") {
                HomeAway { home ->
                    Choices(listOf("H264", "H265"), own.codec(home)) { own.setCodec(home, it); version++ }
                }
            }
        }
    }
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp, vertical = 8.dp)) {
        Text("Friends who join get what the console sends you. A shaky picture for everybody? Lower the bitrate for Away first. A browser's connection slows down when packets get lost: if the picture stutters for a friend in a web browser, try 720p and 6 to 8 Mbit/s.",
            style = MaterialTheme.typography.bodySmall, color = Ct.textSoft)
        ButtonRow(Modifier.padding(top = 10.dp)) {
            CtButton("Back to the defaults", primary = false, onClick = { resetting = true }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
    if (resetting)
        OwnQuestion("Back to the defaults?",
            if (ps5) "The PS5 values for at home and away go back to the defaults." else "The PS4 values for at home and away go back to the defaults.",
            "Back to the defaults", onYes = { own.resetDefaults(kind); version++; resetting = false }, onNo = { resetting = false }, danger = true)
}

@Composable
private fun GameComputersGroup() {
    val own = rememberOwn()
    var height by remember { mutableIntStateOf(own.gcHeight) }
    var fps by remember { mutableIntStateOf(own.gcFps) }
    var kbps by remember { mutableIntStateOf(own.gcBitrate) }
    var codec by remember { mutableIntStateOf(own.gcCodec) }
    var hdr by remember { mutableStateOf(own.gcHdr) }
    var match by remember { mutableStateOf(own.gcMatchScreen) }
    OwnGroup("Game computers") {
        OwnOption("Picture", "Its height; the width follows the shape of what the game computer shares.") {
            Choices(listOf("720p", "1080p", "1440p", "4K"), OwnSettings.GC_HEIGHTS.indexOf(height).coerceAtLeast(0)) {
                height = OwnSettings.GC_HEIGHTS[it]; own.gcHeight = height
            }
        }
        OwnOption("Frame rate", "Pictures per second. 120 wants a game, a graphics card and a network there that keep up.") {
            Choices(listOf("30 fps", "60 fps", "120 fps"), OwnSettings.GC_FPS.indexOf(fps).coerceAtLeast(0)) {
                fps = OwnSettings.GC_FPS[it]; own.gcFps = fps
            }
        }
        val (start, max) = remember(height, fps) { own.gcAuto() }
        OwnOption(
            "Bit rate",
            if (kbps <= 0) "Adapts to the network as you play: about $start Mbit/s at first, up to $max for this picture, at most ${minOf(max, 40)} while friends are there."
            else "Stays at what you choose, up to 100 Mbit/s; at most 40 while friends are there, as each gets a copy.",
        ) {
            // Fixed starts where Auto would start
            Choices(listOf("Auto", "Fixed"), if (kbps > 0) 1 else 0) { kbps = if (it == 0) 0 else start * 1000; own.gcBitrate = kbps }
            if (kbps > 0) MbpsSlider(kbps / 1000, { kbps = it * 1000; own.gcBitrate = kbps })
        }
        OwnOption(
            "Video codec",
            when (codec) {
                3 -> "AV1 where its graphics card encodes it and this device decodes it. With friends in your room HEVC instead: their apps and browsers decode H.264 and HEVC."
                2 -> "HEVC where its graphics card encodes it: sharper than H.264 at the same bit rate."
                1 -> "H.264 always, as before: every computer and phone decodes it."
                else -> "HEVC or AV1 where both can, else H.264. AV1 only while you play alone."
            },
        ) {
            // 0 Automatic, 1 H.264, 2 HEVC, 3 AV1 (where this device does not decode it: HEVC instead, as the desktop's)
            Choices(listOf("Automatic", "H.264", "HEVC", "AV1"), codec) { codec = it; own.gcCodec = it }
        }
        OwnOption(
            "HDR",
            when {
                !Hdr.supported -> "Needs a screen that shows HDR (Settings, Picture)."
                codec == 1 -> "Needs HEVC or AV1."
                else -> "HDR10 where its screen shows HDR and it captures it: a Mac with Apple silicon so far. Elsewhere the picture stays SDR."
            },
        ) {
            OwnSwitch(hdr && Hdr.supported, enabled = Hdr.supported && codec != 1) { hdr = it; own.gcHdr = it }
        }
        OwnOption("Match its screen to this one",
            "Its screen gets your picture's height and frame rate while you play, and goes back after. Not in Steam's Game Mode, where Steam sets the screen.") {
            OwnSwitch(match) { match = it; own.gcMatchScreen = it }
        }
    }
}

/**
 * In Sound, after Game sound's volume (the desktop's Sound & Wi-Fi › Game sound): the console
 * microphone at the start, and where it goes on a game computer.
 */
@Composable
fun ConsoleMicOptions() {
    val own = rememberOwn()
    var mic by remember { mutableStateOf(own.micAtStart) }
    Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text("Console microphone on at the start", style = MaterialTheme.typography.titleSmall)
            Text("The microphone the console or a game computer hears, not the voice chat.", style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(top = 2.dp))
        }
        OwnSwitch(mic) { mic = it; own.micAtStart = it }
    }
    Column(Modifier.fillMaxWidth().padding(start = 16.dp, top = 2.dp, bottom = 6.dp)) {
        Text("On a game computer", style = MaterialTheme.typography.titleSmall)
        Text("The microphone button of the stream sends it there, as “ControlTogether microphone” for its games, Steam and Discord. On Linux and SteamOS; Windows and macOS have no such microphone without a driver for it.",
            style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
    }
}

/**
 * Your consoles (the desktop's settings page): the registered ones (Start right away, their login PIN,
 * Delete) and the ones hidden from the start page, to show them again.
 */
@Composable
fun YourConsolesGroup() {
    val own = rememberOwn()
    val context = LocalContext.current
    val store = remember { net.gamernova.controltogether.ConsoleStore(context) }
    var hidden by remember { mutableStateOf(own.hidden()) }
    var registered by remember { mutableStateOf(store.list()) }
    var rightAway by remember { mutableStateOf(own.startRightAway) }
    var pinFor by remember { mutableStateOf<net.gamernova.controltogether.MyConsole?>(null) }
    var deleting by remember { mutableStateOf<net.gamernova.controltogether.MyConsole?>(null) }
    OwnGroup("Your consoles", "The consoles this app can play, and the ones you hid from the start page.") {
        Text("Registered", style = MaterialTheme.typography.titleSmall)
        Text("Start right away: plays that console as soon as the app opens", style = MaterialTheme.typography.bodySmall, color = Ct.textDim,
            modifier = Modifier.padding(bottom = 6.dp))
        if (registered.isEmpty())
            OwnOption("No console registered yet", "Register one on the start page. Logged in to PSN, yours register by themselves.") {}
        registered.forEach { c ->
            val id = c.id.ifEmpty { c.host }
            val name = c.name.ifBlank { "Console" }
            Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
                Text(name, style = MaterialTheme.typography.titleSmall)
                Text((if (c.ps5) "PS5" else "PS4") + (if (rightAway == id) " · starts right away" else ""), style = MaterialTheme.typography.bodySmall)
                Row(Modifier.padding(top = 6.dp), verticalAlignment = Alignment.CenterVertically) {
                    Text("Start right away", style = MaterialTheme.typography.labelLarge, modifier = Modifier.padding(end = 8.dp))
                    OwnSwitch(rightAway == id) { on -> rightAway = if (on) id else ""; own.startRightAway = rightAway }
                }
                ButtonRow(Modifier.padding(top = 6.dp), spacing = 6.dp) {
                    CtButton("PIN", primary = false, onClick = { pinFor = c }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                    CtButton("Delete", primary = false, onClick = { deleting = c }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
        }
        Text("Hidden from the start page", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 12.dp))
        Text("consoles on this network that are not yours", style = MaterialTheme.typography.bodySmall, color = Ct.textDim,
            modifier = Modifier.padding(bottom = 6.dp))
        if (hidden.isEmpty())
            OwnOption("None hidden", "A console you hide on the start page shows up here, to show it again.") {}
        hidden.forEach { h ->
            Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(h.name.ifBlank { "Console" }, style = MaterialTheme.typography.titleSmall, color = Ct.textSoft)
                    Text("Not registered", style = MaterialTheme.typography.bodySmall)
                }
                CtButton("Show again", primary = false, onClick = { hidden = own.unhide(h.id) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
    }
    deleting?.let { c ->
        OwnQuestion("Delete ${c.name.ifBlank { "Console" }}?", "To play it again, you register it again.", "Delete",
            onYes = {
                registered = store.forget(c)
                if (own.startRightAway == c.id.ifEmpty { c.host }) { own.startRightAway = ""; rightAway = "" }
                deleting = null
            }, onNo = { deleting = null }, danger = true)
    }
    pinFor?.let { c ->
        val id = c.id.ifEmpty { c.host }
        androidx.compose.ui.window.Dialog(onDismissRequest = { pinFor = null },
            properties = androidx.compose.ui.window.DialogProperties(usePlatformDefaultWidth = false)) {
            ConsolePinScreen(c.name.ifBlank { "Console" }, own.consolePin(id), onSave = { own.setConsolePin(id, it); pinFor = null }, onClose = { pinFor = null })
        }
    }
}

/**
 * Weak connection, as the desktop's (Sound & Wi-Fi): the note when the connection loses packets, the
 * loss told to the console, a fresh picture after a failed repair.
 */
@Composable
fun WeakConnectionGroup() {
    val own = rememberOwn()
    var warn by remember { mutableIntStateOf(own.wifiWarn) }
    var loss by remember { mutableIntStateOf(own.lossReported) }
    var fresh by remember { mutableStateOf(own.freshPicture) }
    OwnGroup("Weak connection") {
        OwnOption("Warn about weak Wi-Fi", "From this share of lost packets on.") {
            PercentSlider(warn) { warn = it; own.wifiWarn = it }
        }
        OwnOption("Loss told to the console", "At most this, so the console keeps the quality up.") {
            PercentSlider(loss) { loss = it; own.lossReported = it }
        }
        Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                Text("Fresh picture after a failed repair", style = MaterialTheme.typography.titleSmall)
                Text("When error correction cannot fix the picture, asks the console for a key frame.", style = MaterialTheme.typography.bodySmall,
                    modifier = Modifier.padding(top = 2.dp))
            }
            OwnSwitch(fresh) { fresh = it; own.freshPicture = it }
        }
    }
}

@Composable
private fun PercentSlider(value: Int, onChange: (Int) -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Slider(
            value = value.toFloat(), onValueChange = { onChange(Math.round(it)) }, valueRange = 0f..100f, steps = 99,
            colors = SliderDefaults.colors(thumbColor = Ct.focus, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised),
            modifier = Modifier.weight(1f),
        )
        Text("$value %", style = MaterialTheme.typography.titleSmall, modifier = Modifier.width(56.dp).padding(start = 12.dp))
    }
}
