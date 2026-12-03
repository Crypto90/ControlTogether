// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyListScope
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
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.Decoders
import net.gamernova.controltogether.Hdr
import net.gamernova.controltogether.OwnSettings

/**
 * One's own console and game computer in Settings, as the desktop's: Stream quality (what a PS5 or
 * PS4 sends at home and away, and what game computers send), the console microphone at the start,
 * the consoles hidden from the start page.
 */
fun LazyListScope.ownSettings() {
    item { StreamQualityGroup() }
    item { GameComputersGroup() }
    item { YourConsolesGroup() }
}

@Composable
private fun rememberOwn(): OwnSettings {
    val context = LocalContext.current
    return remember { OwnSettings(context) }
}

@Composable
private fun OwnGroup(title: String, content: @Composable () -> Unit) {
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        SectionTitle(title)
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

/** In Mbit/s, 2 to 100, as the desktop's slider. */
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

/** At home and Away, one under the other, as the desktop's table when it is narrow. */
@Composable
private fun HomeAway(content: @Composable (home: Boolean) -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        for (home in listOf(true, false)) {
            Text(if (home) "At home · same network as the console" else "Away · over the internet, also through PSN",
                style = MaterialTheme.typography.labelMedium, color = if (home) Color(0xFF9EF7FF) else Color(0xFFCDB6FF))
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
    OwnGroup("Stream quality") {
        Text("What your consoles and game computers send you. Each kind of console keeps its own values, for at home and away; game computers have theirs below.",
            style = MaterialTheme.typography.bodySmall)
        OwnOption("Values for", "The kind of console the values below are for.") {
            Choices(listOf("PS5", "PS4"), if (ps5) 0 else 1) { ps5 = it == 0 }
        }
        key(version, kind) {
            OwnOption("Resolution", if (ps5) "1080p: PS5 and PS4 Pro" else "1080p only on a PS4 Pro") {
                HomeAway { home ->
                    var r by remember { mutableIntStateOf(own.resolution(kind, home)) }
                    Choices(OwnSettings.NAMES, r - 1) { r = it + 1; own.setResolution(kind, home, r); version++ }
                }
            }
            OwnOption("Frame rate", "Pictures per second") {
                HomeAway { home ->
                    var f by remember { mutableIntStateOf(own.fps(kind, home)) }
                    Choices(listOf("30 fps", "60 fps"), if (f >= 60) 1 else 0) { f = (it + 1) * 30; own.setFps(kind, home, f) }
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
            // The PS4 always sends H.264
            if (ps5) OwnOption("Video codec", if (Hdr.supported) "HDR is Settings › Picture › HDR, with H.265." else "H.265 gives the same picture in less data.") {
                HomeAway { home ->
                    var c by remember { mutableIntStateOf(own.codec(home)) }
                    Choices(listOf("H.264", "H.265"), c) { c = it; own.setCodec(home, it) }
                }
            }
        }
        Text("Friends who join get what the console sends you. A shaky picture for everybody? Lower the bitrate for Away first. A browser's connection slows down when packets get lost: if the picture stutters for a friend in a web browser, try 720p and 6 to 8 Mbit/s.",
            style = MaterialTheme.typography.bodySmall, color = Ct.textSoft, modifier = Modifier.padding(top = 8.dp))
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
        // What this device decodes: AV1 only on its own chip
        val codecs = listOf("Automatic", "H.264") + (if (Decoders.hevc) listOf("HEVC") else emptyList()) + (if (Decoders.av1) listOf("AV1") else emptyList())
        val values = listOf(0, 1) + (if (Decoders.hevc) listOf(2) else emptyList()) + (if (Decoders.av1) listOf(3) else emptyList())
        OwnOption(
            "Video codec",
            when (codec) {
                3 -> "AV1 where its graphics card encodes it and this device decodes it. With friends in your room HEVC instead: their apps and browsers decode H.264 and HEVC."
                2 -> "HEVC where its graphics card encodes it: sharper than H.264 at the same bit rate."
                1 -> "H.264 always, as before: every computer and phone decodes it."
                else -> if (Decoders.av1) "HEVC or AV1 where both can, else H.264. AV1 only while you play alone." else "HEVC where both can, else H.264."
            },
        ) {
            Choices(codecs, values.indexOf(codec).coerceAtLeast(0)) { codec = values[it]; own.gcCodec = codec }
        }
        OwnOption(
            "HDR",
            when {
                !Hdr.supported -> "This screen does not show HDR, so game computers send their picture without it."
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

@Composable
private fun YourConsolesGroup() {
    val own = rememberOwn()
    var mic by remember { mutableStateOf(own.micAtStart) }
    var hidden by remember { mutableStateOf(own.hidden()) }
    OwnGroup("Your consoles") {
        OwnOption("Console microphone on at the start", "The microphone the console or a game computer hears, not the voice chat.") {
            OwnSwitch(mic) { mic = it; own.micAtStart = it }
        }
        Text("On a game computer: the microphone button of the session's menu sends it there, as “ControlTogether microphone” for its games, Steam and Discord. On Linux and SteamOS; Windows and macOS have no such microphone without a driver for it.",
            style = MaterialTheme.typography.bodySmall, color = Ct.textDim, modifier = Modifier.padding(bottom = 6.dp))
        OwnOption("Hidden from the start page", "Consoles on this network that are not yours.") {
            if (hidden.isEmpty())
                Text("None hidden. A console you hide on the start page shows up here, to show it again.", style = MaterialTheme.typography.bodySmall)
            hidden.forEach { h ->
                Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text(h.name.ifBlank { "Console" }, style = MaterialTheme.typography.titleSmall)
                        Text("${if (h.ps5) "PS5" else "PS4"} · not registered", style = MaterialTheme.typography.bodySmall)
                    }
                    CtButton("Show again", primary = false, onClick = { hidden = own.unhide(h.id) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
        }
    }
}
