// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.Hdr
import net.gamernova.controltogether.OwnSettings

/**
 * One's own console and game computer in Settings, as the desktop's pages: Stream quality (a PS5's or
 * PS4's values for at home and away, then game computers'), the console microphone (Sound & Wi-Fi ›
 * Game sound), and Your consoles (the registered ones and the ones hidden from the start page).
 */
@Composable
private fun rememberOwn(): OwnSettings {
    val context = LocalContext.current
    return remember { OwnSettings(context) }
}

/** The tile of a column, as the desktop's: cyan for at home, violet for away. */
@Composable
private fun ColumnTile(home: Boolean, size: Int = 24) {
    Box(
        Modifier.size(size.dp).clip(RoundedCornerShape((size * 0.31f).dp))
            .background(if (home) Color(0f, 242 / 255f, 1f, 0.12f) else Color(140 / 255f, 82 / 255f, 1f, 0.18f)),
        contentAlignment = Alignment.Center,
    ) {
        Text(if (home) "⌂" else "◍", color = if (home) Color(0xFF9EF7FF) else Color(0xFFCDB6FF), fontSize = (size * 0.5f).sp, fontWeight = FontWeight.Bold)
    }
}

/** At home and Away, one under the other, each with its tile and name, then its control (the desktop's table, by rows). */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun HomeAway(content: @Composable (home: Boolean) -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
        for (home in listOf(true, false)) {
            // The control beside its name, or under it where the row is narrow (a phone)
            FlowRow(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Row(Modifier.align(Alignment.CenterVertically), verticalAlignment = Alignment.CenterVertically) {
                    ColumnTile(home)
                    Text(if (home) "At home" else "Away", color = Ct.textSoft, fontSize = 13.sp, fontWeight = FontWeight.Bold, fontFamily = Jakarta,
                        modifier = Modifier.padding(start = 8.dp, end = 10.dp).width(62.dp))
                }
                Box(Modifier.align(Alignment.CenterVertically)) { content(home) }
            }
        }
    }
}

/** Stream quality: consoles (PS5 or PS4, at home and away), then game computers. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun StreamQualityGroups() {
    val own = rememberOwn()
    // Starts on the PS4 when all consoles here are PS4s
    val context = LocalContext.current
    var ps5 by remember { mutableStateOf(net.gamernova.controltogether.ConsoleStore(context).list().let { l -> l.isEmpty() || l.any { it.ps5 } }) }
    val kind = if (ps5) "PS5" else "PS4"
    // Read anew after each change (and after Back to the defaults)
    var version by remember { mutableIntStateOf(0) }
    var resetting by remember { mutableStateOf(false) }
    SGroup("Consoles") {
        SChoice("Values for", "The kind of console the values below are for.", listOf("PS5", "PS4"), if (ps5) 0 else 1,
            keywords = "ps5 ps4 console kind") { ps5 = it == 0 }
        SItem("At home and away", "At home: on the same network as the console. Away: over the internet, also through PSN.", "home away remote network") {
            SBlock {
                FlowRow(horizontalArrangement = Arrangement.spacedBy(22.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    for (home in listOf(true, false)) Row(verticalAlignment = Alignment.CenterVertically) {
                        ColumnTile(home, 32)
                        Column(Modifier.padding(start = 10.dp)) {
                            Text(if (home) "At home" else "Away", color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta)
                            Text(if (home) "Same network as the console" else "Over the internet, also through PSN", color = Ct.textDim, fontSize = 12.sp,
                                fontFamily = Jakarta)
                        }
                    }
                }
            }
        }
        key(version, kind) {
            SRow("Resolution", if (ps5) "1080p: PS5 and PS4 Pro" else "1080p only on a PS4 Pro", "resolution 720p 1080p picture size", textMinimum = 170.dp) {
                HomeAway { home ->
                    CtSegmented(OwnSettings.NAMES, own.resolution(kind, home) - 1) { own.setResolution(kind, home, it + 1); version++ }
                }
            }
            SRow("Frame rate", "Pictures per second", "fps frames 30 60", textMinimum = 170.dp) {
                HomeAway { home ->
                    CtSegmented(listOf("30 fps", "60 fps"), if (own.fps(kind, home) >= 60) 1 else 0) { own.setFps(kind, home, (it + 1) * 30); version++ }
                }
            }
            SRow("Bitrate", "More is sharper, needs a steadier line. Each picture alone: " +
                OwnSettings.NAMES.zip(OwnSettings.STANDARD_MBPS).joinToString(", ") { (n, m) -> "$n $m" } + " Mbit/s.",
                "bitrate mbit quality sharp", textMinimum = 170.dp) {
                HomeAway { home ->
                    val standard = OwnSettings.STANDARD_MBPS[own.resolution(kind, home) - 1]
                    var mbps by remember { mutableIntStateOf(own.bitrate(kind, home).let { if (it > 0) it / 1000 else standard }) }
                    CtSlider(mbps.toFloat(), { mbps = it.toInt(); own.setBitrate(kind, home, mbps * 1000) }, 2f..100f, 1f,
                        valueText = "$mbps Mbit/s", valueWidth = 84.dp, label = if (home) "Bitrate at home" else "Bitrate away", width = 240.dp)
                }
            }
            // The PS4 always sends H264. HDR is Settings › Picture › HDR here: a phone has no renderer to choose
            if (ps5) SRow("Video codec", "HDR needs Picture › Your screen › HDR, and H265", "codec h264 h265 hevc hdr", textMinimum = 170.dp) {
                HomeAway { home ->
                    CtSegmented(listOf("H264", "H265"), own.codec(home)) { own.setCodec(home, it); version++ }
                }
            }
        }
        SRow("Back to the defaults", if (ps5) "The PS5 values for at home and away go back to the defaults." else "The PS4 values for at home and away go back to the defaults.",
            "reset defaults") {
            CtButton("Back to the defaults", primary = false, onClick = { resetting = true }, padding = SmallPad)
        }
        SNote("Friends who join get what the console sends you. A shaky picture for everybody? Lower the bitrate for Away first. A browser's connection slows down when packets get lost: if the picture stutters for a friend in a web browser, try 720p and 6 to 8 Mbit/s.",
            Ct.textSoft)
    }
    if (resetting)
        OwnQuestion("Back to the defaults?",
            if (ps5) "The PS5 values for at home and away go back to the defaults." else "The PS4 values for at home and away go back to the defaults.",
            "Back to the defaults", onYes = { own.resetDefaults(kind); version++; resetting = false }, onNo = { resetting = false }, danger = true)
    GameComputersGroup()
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
    SGroup("Game computers") {
        SChoice("Picture", "Its height; the width follows the shape of what the game computer shares.", listOf("720p", "1080p", "1440p", "4K"),
            OwnSettings.GC_HEIGHTS.indexOf(height).coerceAtLeast(0), keywords = "game computer resolution") {
            height = OwnSettings.GC_HEIGHTS[it]; own.gcHeight = height
        }
        SChoice("Frame rate", "Pictures per second. 120 wants a game, a graphics card and a network there that keep up.", listOf("30 fps", "60 fps", "120 fps"),
            OwnSettings.GC_FPS.indexOf(fps).coerceAtLeast(0), keywords = "game computer fps 120") {
            fps = OwnSettings.GC_FPS[it]; own.gcFps = fps
        }
        val (start, max) = remember(height, fps) { own.gcAuto() }
        SChoice(
            "Bit rate",
            if (kbps <= 0) "Adapts to the network as you play: about $start Mbit/s at first, up to $max for this picture, at most ${minOf(max, 40)} while friends are there."
            else "Stays at what you choose, up to 100 Mbit/s; at most 40 while friends are there, as each gets a copy.",
            listOf("Auto", "Fixed"), if (kbps > 0) 1 else 0, keywords = "game computer bitrate",
        ) {
            // Fixed starts where Auto would start
            kbps = if (it == 0) 0 else start * 1000; own.gcBitrate = kbps
        }
        if (kbps > 0) SSlider("Fixed bit rate", "At most this much.", (kbps / 1000).toFloat(), 2f..100f, 1f, "${kbps / 1000} Mbit/s", sub = true,
            valueWidth = 84.dp, keywords = "game computer bitrate fixed") { kbps = it.toInt() * 1000; own.gcBitrate = kbps }
        SChoice(
            "Video codec",
            when (codec) {
                3 -> "AV1 where its graphics card encodes it and this device decodes it. With friends in your room HEVC instead: their apps and browsers decode H.264 and HEVC."
                2 -> "HEVC where its graphics card encodes it: sharper than H.264 at the same bit rate."
                1 -> "H.264 always, as before: every computer and phone decodes it."
                else -> "HEVC or AV1 where both can, else H.264. AV1 only while you play alone."
            },
            // 0 Automatic, 1 H.264, 2 HEVC, 3 AV1 (where this device does not decode it: HEVC instead, as the desktop's)
            listOf("Automatic", "H.264", "HEVC", "AV1"), codec, keywords = "codec h264 hevc av1 game computer", textMinimum = 180.dp,
        ) { codec = it; own.gcCodec = it }
        SToggle(
            "HDR",
            when {
                !Hdr.supported -> "Needs a screen that shows HDR (Settings › Picture)."
                codec == 1 -> "Needs HEVC or AV1."
                else -> "HDR10 where its screen shows HDR and it captures it: a Mac with Apple silicon so far. Elsewhere the picture stays SDR."
            },
            hdr && Hdr.supported, enabled = Hdr.supported && codec != 1, keywords = "hdr game computer",
        ) { hdr = it; own.gcHdr = it }
        SToggle("Match its screen to this one",
            "Its screen gets your picture's height and frame rate while you play, and goes back after. Not in Steam's Game Mode, where Steam sets the screen.",
            match, keywords = "resolution match screen game computer steam") { match = it; own.gcMatchScreen = it }
    }
}

/**
 * In Sound & Wi-Fi › Game sound, after its volume and buffer: the console microphone at the start,
 * and where it goes on a game computer.
 */
@Composable
fun ConsoleMicOptions() {
    val own = rememberOwn()
    var mic by remember { mutableStateOf(own.micAtStart) }
    SToggle("Console microphone on at the start", "The microphone the console or a game computer hears, not the voice chat.", mic,
        keywords = "mic unmuted muted start") { mic = it; own.micAtStart = it }
    SRow("On a game computer",
        "The microphone button of the stream sends it there, as “ControlTogether microphone” for its games, Steam and Discord. On Linux and SteamOS; Windows and macOS have no such microphone without a driver for it.",
        "microphone mic voice game computer steam discord", sub = true)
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
    SGroup("Registered", note = "Start right away: plays that console as soon as the app opens") {
        if (registered.isEmpty())
            SRow("No console registered yet", "Register one on the start page. Logged in to PSN, yours register by themselves.", "register console add")
        registered.forEach { c ->
            val id = c.id.ifEmpty { c.host }
            val name = c.name.ifBlank { "Console" }
            SRow(name, (if (c.ps5) "PS5" else "PS4") + (if (rightAway == id) " · starts right away" else ""), "registered console start right away pin delete",
                textMinimum = 160.dp) {
                Text("Start right away", color = Ct.textSoft, fontSize = 13.sp, fontWeight = FontWeight.Bold, fontFamily = Jakarta)
                CtToggle(rightAway == id, { on -> rightAway = if (on) id else ""; own.startRightAway = rightAway }, label = "Start $name right away")
                CtButton("PIN", primary = false, onClick = { pinFor = c }, padding = SmallPad)
                CtButton("Delete", primary = false, onClick = { deleting = c }, padding = SmallPad)
            }
        }
    }
    SGroup("Hidden from the start page", note = "consoles on this network that are not yours") {
        if (hidden.isEmpty())
            SRow("None hidden", "A console you hide on the start page shows up here, to show it again.", "hidden consoles show again")
        hidden.forEach { h ->
            SRow(h.name.ifBlank { "Console" }, "Not registered", "hidden console show again", titleColor = Ct.textSoft) {
                CtButton("Show again", primary = false, onClick = { hidden = own.unhide(h.id) }, padding = SmallPad)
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
