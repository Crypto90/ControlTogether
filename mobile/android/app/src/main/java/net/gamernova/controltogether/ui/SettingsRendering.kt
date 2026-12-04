// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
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
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import net.gamernova.controltogether.Rendering
import java.text.NumberFormat
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToInt

// Settings › Picture › Rendering and Your screen, the desktop's (gui/src/qml/settings/PicturePage.qml),
// its custom renderer settings (PlaceboSettingsDialog.qml, from the core's pages: ctrender.h) and the
// stream menu's Quality and Smoother motion (StreamMenuContent.qml). The desktop's words. Its Renderer
// (Vulkan or OpenGL) and Vulkan deferred swap are the desktop's own: a phone draws with what it has.

private val ColourSpaces = listOf(
    "Auto", "BT.601 NTSC", "BT.601 PAL", "BT.709 (sRGB)", "BT.470 M", "EBU 3213-E", "BT.2020 (wide)", "Apple RGB (wide)",
    "Adobe RGB (wide)", "ProPhoto RGB (wide)", "CIE 1931 RGB (wide)", "DCI-P3 (wide)", "Display P3 (wide)", "V-Gamut (wide)",
    "S-Gamut (wide)", "Film C (wide)", "ACES AP0 (wide)", "ACES AP1 (wide)",
)
private val BrightnessCurves = listOf(
    "Auto", "BT.1886 (SDR)", "sRGB (SDR)", "Linear (SDR)", "Gamma 1.8 (SDR)", "Gamma 2.0 (SDR)", "Gamma 2.2 (SDR)",
    "Gamma 2.4 (SDR)", "Gamma 2.6 (SDR)", "Gamma 2.8 (SDR)", "ProPhoto RGB (SDR)", "Digital cinema (SDR)", "PQ (HDR)",
    "HLG (HDR)", "V-Log (HDR)", "S-Log1 (HDR)", "S-Log2 (HDR)",
)
/** What the sliders for a set peak brightness (nits) and contrast (:1) stop at, as the desktop's. */
private val PeakSteps = listOf(10, 50, 80, 100, 120, 150, 200, 250, 300, 350, 400, 450, 500, 600, 700, 800, 900, 1000, 1100,
    1200, 1400, 1500, 1600, 1800, 2000, 2500, 3000, 4000, 5000, 10000)
private val ContrastSteps = listOf(10, 20, 50, 100, 200, 300, 500, 700, 800, 1000, 1200, 1500, 2000, 2500, 3000, 4000, 5000,
    6000, 7000, 10000, 20000, 50000, 100000, 1000000)
private val Motion = listOf("Off", "Blend pictures", "Generate pictures (preview)")

private fun number(v: Int): String = NumberFormat.getIntegerInstance().format(v)

/** Rendering and Your screen, beside the picture's other settings; the custom renderer settings open from here. */
@Composable
fun RenderingGroups() {
    val context = LocalContext.current
    remember { Rendering.attach(context) }
    var preset by remember { mutableIntStateOf(Rendering.preset) }
    var vsync by remember { mutableStateOf(Rendering.vsync) }
    var queue by remember { mutableStateOf(Rendering.frameQueue) }
    var smooth by remember { mutableIntStateOf(Rendering.smooth) }
    var mixer by remember { mutableIntStateOf(Rendering.mixer) }
    var custom by remember { mutableStateOf(false) }
    Group("Rendering") {
        Line("Quality preset", "Upscaling and filters. Also in the stream menu.") {
            Drop(Rendering.presetNames[preset], Rendering.presetNames.mapIndexed { i, n -> i to n }) { preset = it; Rendering.preset = it }
        }
        if (preset == Rendering.CUSTOM) Line("Custom renderer settings", "Scaling, debanding, tone mapping and more.", sub = true) {
            CtButton("Open…", primary = false, onClick = { custom = true }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
        Line("Vertical sync", "Avoids tearing; can add a little delay.") {
            Switch(checked = vsync, onCheckedChange = { vsync = it; Rendering.vsync = it }, colors = switchColours())
        }
        Line(
            "Frame delivery",
            when {
                queue -> "Pictures wait in a short queue and are shown on time: steadier, a little later."
                smooth > 0 -> "Smoother motion is on, so the frame queue is used until you turn it off."
                else -> "Each picture is shown as soon as it arrives: the least delay."
            },
        ) {
            Segments(listOf("Direct", "Frame queue"), if (queue) 1 else 0) { queue = it == 1; Rendering.frameQueue = queue }
        }
        Line(
            "Smoother motion",
            when (smooth) {
                2 -> "Makes pictures in between, so a game at 30 frames a second moves like one at 60. Adds about half a picture of delay: best for slower games and watching. Only on this device."
                1 -> "Blends neighbouring pictures: softer motion, almost no delay."
                else -> "Every picture as it comes."
            },
        ) {
            Segments(Motion, smooth) { smooth = it; Rendering.smooth = it }
        }
        if (smooth == 1) Line("Blend with", sub = true) {
            Drop(Rendering.mixerNames[mixer], Rendering.mixerNames.mapIndexed { i, n -> i to n }) { mixer = it; Rendering.mixer = it }
        }
        if (!Rendering.available) Text(
            "This build of the app has no renderer: the picture goes to the screen as the system shows it.",
            style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 8.dp),
        )
    }
    Spacer(Modifier.height(14.dp))
    YourScreenGroup()
    if (custom) RendererDialog(onClose = { custom = false })
}

/** Your screen: what this screen is, for the renderer's colours and brightness. */
@Composable
private fun YourScreenGroup() {
    var prim by remember { mutableIntStateOf(Rendering.colourSpace) }
    var trc by remember { mutableIntStateOf(Rendering.brightnessCurve) }
    var peak by remember { mutableIntStateOf(Rendering.peak) }
    var contrast by remember { mutableIntStateOf(Rendering.contrast) }
    Group("Your screen") {
        Text(
            "Leave all on Auto unless colours or brightness look wrong. These describe this screen, not the console.",
            style = MaterialTheme.typography.bodySmall, color = Ct.textSoft, modifier = Modifier.padding(bottom = 6.dp),
        )
        val choices = listOf<@Composable () -> Unit>(
            {
                ScreenChoice("Colour space") {
                    Drop(ColourSpaces[prim.coerceIn(0, ColourSpaces.size - 1)], ColourSpaces.mapIndexed { i, n -> i to n }) {
                        prim = it; Rendering.colourSpace = it
                    }
                }
            },
            {
                ScreenChoice("Brightness curve") {
                    Drop(BrightnessCurves[trc.coerceIn(0, BrightnessCurves.size - 1)], BrightnessCurves.mapIndexed { i, n -> i to n }) {
                        trc = it; Rendering.brightnessCurve = it
                    }
                }
            },
            {
                ScreenChoice("Peak brightness") {
                    val names = listOf("Auto", "Set by hand")
                    Drop(names[if (peak == 0) 0 else 1], names.mapIndexed { i, n -> i to n }) {
                        peak = if (it == 0) 0 else if (peak == 0) 1000 else peak
                        Rendering.peak = peak
                    }
                }
            },
            {
                ScreenChoice("Contrast") {
                    val names = listOf("Auto", "Infinite (OLED)", "Set by hand")
                    Drop(names[when { contrast == 0 -> 0; contrast == -1 -> 1; else -> 2 }], names.mapIndexed { i, n -> i to n }) {
                        contrast = when (it) { 0 -> 0; 1 -> -1; else -> if (contrast <= 0) 1000 else contrast }
                        Rendering.contrast = contrast
                    }
                }
            },
        )
        // Two side by side where there is room, as the desktop's grid
        BoxWithConstraints(Modifier.fillMaxWidth()) {
            if (maxWidth >= 360.dp) Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                choices.chunked(2).forEach { pair ->
                    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                        pair.forEach { c -> Box(Modifier.weight(1f)) { c() } }
                    }
                }
            } else Column(verticalArrangement = Arrangement.spacedBy(10.dp)) { choices.forEach { it() } }
        }
        if (peak != 0) StepSlider("Peak brightness value", PeakSteps, peak, "${number(peak)} nits") { peak = it; Rendering.peak = it }
        if (contrast > 0) StepSlider("Contrast value", ContrastSteps, contrast, "${number(contrast)}:1") { contrast = it; Rendering.contrast = it }
    }
}

@Composable
private fun ScreenChoice(title: String, control: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Ct.field).border(1.dp, Ct.line, RoundedCornerShape(14.dp)).padding(12.dp)) {
        Text(title, style = MaterialTheme.typography.labelMedium, color = Ct.textSoft, modifier = Modifier.padding(bottom = 6.dp))
        control()
    }
}

/**
 * The stream menu's part, as the desktop's: Quality (without Fast), Placebo… with Custom, and
 * Smoother motion, each at once.
 */
@Composable
fun StreamPictureMenu(onPlacebo: () -> Unit) {
    val context = LocalContext.current
    remember { Rendering.attach(context) }
    var preset by remember { mutableIntStateOf(Rendering.preset) }
    var smooth by remember { mutableIntStateOf(Rendering.smooth) }
    var motionOpen by remember { mutableStateOf(false) }
    val pad = PaddingValues(horizontal = 14.dp, vertical = 8.dp)
    Text("Picture quality", style = MaterialTheme.typography.labelMedium, color = Ct.heading, modifier = Modifier.padding(top = 12.dp, bottom = 6.dp))
    ButtonRow(spacing = 6.dp) {
        val quality = Rendering.presetNames.drop(1)
        Drop(quality[(preset - 1).coerceAtLeast(0)], quality.mapIndexed { i, n -> i + 1 to n }) { preset = it; Rendering.preset = it }
        if (preset == Rendering.CUSTOM) CtButton("Placebo…", primary = false, onClick = onPlacebo, padding = pad)
        Box {
            CtButton("Smoother motion  ▾", primary = smooth > 0, onClick = { motionOpen = true }, padding = pad)
            DropdownMenu(motionOpen, onDismissRequest = { motionOpen = false }, modifier = Modifier.background(Ct.popup).remoteLayer("a menu")) {
                listOf(
                    "Every picture as it comes, no delay",
                    "Softer motion, almost no delay",
                    "Moves like 60 from 30, about half a picture later",
                ).forEachIndexed { i, detail ->
                    DropdownMenuItem(
                        text = {
                            Column {
                                Text(Motion[i], color = if (smooth == i) Ct.focus else Ct.text, fontWeight = if (smooth == i) FontWeight.Bold else FontWeight.Normal)
                                Text(detail, style = MaterialTheme.typography.bodySmall, color = Ct.textSoft)
                            }
                        },
                        onClick = { motionOpen = false; smooth = i; Rendering.smooth = i },
                    )
                }
            }
        }
    }
}

// ---- The custom renderer settings

/**
 * The desktop's Renderer dialog: its sections in a list beside the page where there is room (a
 * tablet, a TV), in a row of chips above it on a phone; Colour mapping's own page opens from its
 * section. A TV remote moves through the list, Right or Return goes into the page. Saved at once.
 */
@Composable
fun RendererDialog(onClose: () -> Unit) {
    val context = LocalContext.current
    remember { Rendering.attach(context) }
    val values = remember { mutableStateMapOf<String, String>().apply { putAll(Rendering.placeboAll()) } }
    var pageId by remember { mutableStateOf("renderer") }
    var section by remember { mutableIntStateOf(0) }
    val page = Rendering.pages.firstOrNull { it.id == pageId } ?: Rendering.pages.firstOrNull()
    fun shownValue(key: String): String = values[key] ?: Rendering.defaults[key] ?: ""
    fun write(key: String, value: String?) {
        if (value == null) values.remove(key) else values[key] = value
        Rendering.setPlacebo(key, value)
    }
    fun back() {
        if (pageId != "renderer") {
            // Back to the section it opened from
            val from = Rendering.pages.firstOrNull { it.id == "renderer" }
            pageId = "renderer"
            section = from?.sections?.indexOfFirst { s -> s.groups.any { g -> g.rows.any { it.kind == "open" } } }?.coerceAtLeast(0) ?: 0
        } else onClose()
    }
    Dialog(onDismissRequest = { back() }, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        BackHandler { back() }
        Column(Modifier.fillMaxSize().background(Ct.ground).statusBarsPadding().navigationBarsPadding().remoteLayer("the renderer")) {
            Row(Modifier.fillMaxWidth().padding(start = 20.dp, end = 20.dp, top = 16.dp, bottom = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(page?.title ?: "Renderer", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.ExtraBold)
                    Text("Advanced picture processing. Changes are saved at once", style = MaterialTheme.typography.bodySmall, color = Ct.textSoft)
                }
                if (pageId != "renderer") CtButton("Back", primary = false, onClick = { back() }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                Spacer(Modifier.width(8.dp))
                CtButton("Done", onClick = onClose, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
            }
            if (page == null) {
                Text("This build of the app has no renderer.", modifier = Modifier.padding(20.dp))
                return@Column
            }
            val shownSection = section.coerceIn(0, (page.sections.size - 1).coerceAtLeast(0))
            BoxWithConstraints(Modifier.fillMaxSize()) {
                val wide = maxWidth >= 640.dp
                if (wide) Row(Modifier.fillMaxSize()) {
                    LazyColumn(Modifier.width(220.dp).fillMaxHeight().padding(start = 12.dp, end = 4.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        itemsIndexed(page.sections) { i, s -> SectionEntry(s.title, i == shownSection, wide = true) { section = i } }
                    }
                    SectionPage(page.sections.getOrNull(shownSection), Modifier.weight(1f), ::shownValue, ::write) { pageId = it; section = 0 }
                } else Column(Modifier.fillMaxSize()) {
                    if (page.sections.size > 1) LazyRow(
                        Modifier.fillMaxWidth().padding(bottom = 6.dp), horizontalArrangement = Arrangement.spacedBy(6.dp),
                        contentPadding = PaddingValues(horizontal = 16.dp),
                    ) {
                        itemsIndexed(page.sections) { i, s -> SectionEntry(s.title, i == shownSection, wide = false) { section = i } }
                    }
                    SectionPage(page.sections.getOrNull(shownSection), Modifier.weight(1f), ::shownValue, ::write) { pageId = it; section = 0 }
                }
            }
        }
    }
}

@Composable
private fun SectionEntry(title: String, current: Boolean, wide: Boolean, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(if (wide) 12.dp else 999.dp)
    Box(
        Modifier.then(if (wide) Modifier.fillMaxWidth() else Modifier).clip(shape)
            .background(if (current) Ct.raised else if (wide) Color.Transparent else Ct.cardHigh)
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else if (current || !wide) Ct.lineStrong else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Tab, onClick = onClick)
            .padding(horizontal = 14.dp, vertical = if (wide) 11.dp else 8.dp),
    ) {
        Text(title, style = MaterialTheme.typography.labelLarge, color = if (current) Color.White else Ct.textSoft, maxLines = 1)
    }
}

@Composable
private fun SectionPage(
    section: Rendering.Section?,
    modifier: Modifier,
    value: (String) -> String,
    write: (String, String?) -> Unit,
    open: (String) -> Unit,
) {
    if (section == null) return
    val uri = LocalUriHandler.current
    LazyColumn(modifier.fillMaxHeight(), contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 4.dp, bottom = 24.dp)) {
        itemsIndexed(section.groups) { _, group ->
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(bottom = 14.dp)) {
                SectionTitle(group.title)
                CtCard {
                    if (group.text.isNotEmpty()) Text(group.text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(bottom = 6.dp))
                    group.rows.filter { Rendering.shown(it.shownWhen, value) }.forEach { row ->
                        when (row.kind) {
                            "choice" -> Line(row.title, row.text) {
                                val now = value(row.key)
                                Drop(row.choices.firstOrNull { it.second == now }?.first ?: now, row.choices.map { it.second to it.first }) {
                                    write(row.key, it.ifEmpty { null })
                                }
                            }
                            "toggle" -> Line(row.title, row.text) {
                                Switch(checked = value(row.key) == "yes", onCheckedChange = { write(row.key, if (it) "yes" else "no") }, colors = switchColours())
                            }
                            "amount", "count" -> AmountRow(row, value(row.key)) { write(row.key, it) }
                            "note" -> Text(row.text, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(vertical = 6.dp))
                            "link" -> Line(row.title, row.text) {
                                CtButton(row.title, primary = false, onClick = { runCatching { uri.openUri(row.key) } },
                                    padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                            }
                            "open" -> Line(row.title, row.text) {
                                CtButton("Open…", primary = false, onClick = { open(row.key) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                            }
                        }
                    }
                }
            }
        }
    }
}

/** A number as the desktop's: its range and steps, written with as many decimals; − and + for one step. */
@OptIn(androidx.compose.material3.ExperimentalMaterial3Api::class)
@Composable
private fun AmountRow(row: Rendering.Row, shown: String, onChange: (String) -> Unit) {
    val value = shown.toDoubleOrNull() ?: row.default.toDoubleOrNull() ?: row.from
    fun text(v: Double) = if (row.kind == "count") v.roundToInt().toString() else String.format(Locale.ROOT, "%.${row.decimals}f", v)
    fun put(v: Double) {
        val stepped = row.from + ((v - row.from) / row.step).roundToInt() * row.step
        onChange(text(stepped.coerceIn(row.from, row.to)))
    }
    Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f).padding(end = 8.dp)) {
                Text(row.title, style = MaterialTheme.typography.titleSmall)
                if (row.text.isNotEmpty()) Text(row.text, style = MaterialTheme.typography.bodySmall)
            }
            CtButton("−", primary = false, enabled = value > row.from, onClick = { put(value - row.step) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
            Text(text(value), style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft, modifier = Modifier.widthIn(min = 64.dp).padding(horizontal = 8.dp),
                textAlign = androidx.compose.ui.text.style.TextAlign.Center)
            CtButton("+", primary = false, enabled = value < row.to, onClick = { put(value + row.step) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
        }
        // The slider over the whole range; − and + (and a TV remote's left and right on it) for single steps
        val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised)
        Slider(
            value = value.toFloat().coerceIn(row.from.toFloat(), row.to.toFloat()),
            onValueChange = { put(it.toDouble()) },
            valueRange = row.from.toFloat()..row.to.toFloat(),
            colors = colors,
            thumb = { Box(Modifier.size(20.dp).clip(RoundedCornerShape(999.dp)).background(Color.White).border(2.dp, Ct.brandFrom, RoundedCornerShape(999.dp))) },
            track = { state ->
                SliderDefaults.Track(sliderState = state, colors = colors, thumbTrackGapSize = 0.dp, drawStopIndicator = null, modifier = Modifier.height(6.dp))
            },
            modifier = Modifier.fillMaxWidth().onKeyEvent { e ->
                if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
                when (e.key) {
                    Key.DirectionLeft -> { if (value > row.from) put(value - row.step); true }
                    Key.DirectionRight -> { if (value < row.to) put(value + row.step); true }
                    else -> false
                }
            },
        )
    }
}

/** A slider over named steps (the desktop's ValueSlider for nits and n:1). */
@OptIn(androidx.compose.material3.ExperimentalMaterial3Api::class)
@Composable
private fun StepSlider(title: String, steps: List<Int>, value: Int, shown: String, onChange: (Int) -> Unit) {
    val index = steps.indices.minByOrNull { abs(steps[it] - value) } ?: 0
    Column(Modifier.fillMaxWidth().padding(top = 10.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(title, style = MaterialTheme.typography.titleSmall, modifier = Modifier.weight(1f))
            Text(shown, style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft)
        }
        val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised,
            activeTickColor = Color.Transparent, inactiveTickColor = Color.Transparent)
        Slider(
            value = index.toFloat(),
            onValueChange = { onChange(steps[it.roundToInt().coerceIn(0, steps.size - 1)]) },
            valueRange = 0f..(steps.size - 1).toFloat(),
            steps = (steps.size - 2).coerceAtLeast(0),
            colors = colors,
            thumb = { Box(Modifier.size(20.dp).clip(RoundedCornerShape(999.dp)).background(Color.White).border(2.dp, Ct.brandFrom, RoundedCornerShape(999.dp))) },
            track = { state ->
                SliderDefaults.Track(sliderState = state, colors = colors, thumbTrackGapSize = 0.dp, drawStopIndicator = null, modifier = Modifier.height(6.dp))
            },
            modifier = Modifier.fillMaxWidth().onKeyEvent { e ->
                if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
                when (e.key) {
                    Key.DirectionLeft -> { onChange(steps[(index - 1).coerceAtLeast(0)]); true }
                    Key.DirectionRight -> { onChange(steps[(index + 1).coerceAtMost(steps.size - 1)]); true }
                    else -> false
                }
            },
        )
    }
}

// ---- Parts, as SettingsMore.kt draws its own

/** One setting: its title, the line that explains it (where there is one), its control below. */
@Composable
private fun Line(title: String, text: String = "", sub: Boolean = false, control: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth().padding(start = if (sub) 12.dp else 0.dp, top = 6.dp, bottom = 6.dp)) {
        Text(title, style = MaterialTheme.typography.titleSmall)
        if (text.isNotEmpty()) Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
        Box(Modifier.padding(top = 8.dp)) { control() }
    }
}

/** The choices side by side, the chosen one lit (the desktop's segmented control). */
@Composable
private fun Segments(names: List<String>, chosen: Int, onPick: (Int) -> Unit) {
    ButtonRow(spacing = 6.dp) {
        names.forEachIndexed { i, n ->
            CtButton(n, primary = chosen == i, onClick = { onPick(i) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
}

/** A dropdown as the desktop's: what is chosen, the list when pressed. */
@Composable
private fun <T> Drop(shown: String, choices: List<Pair<T, String>>, onPick: (T) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        CtButton("$shown  ▾", primary = false, onClick = { open = true }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        DropdownMenu(open, onDismissRequest = { open = false }, modifier = Modifier.background(Ct.popup).remoteLayer("a menu")) {
            choices.forEach { (key, name) ->
                DropdownMenuItem(text = { Text(name, color = if (name == shown) Ct.focus else Ct.text) }, onClick = { open = false; onPick(key) })
            }
        }
    }
}

@Composable
private fun switchColours() = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised)
