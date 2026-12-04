// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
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
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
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
import androidx.compose.ui.input.pointer.PointerIcon
import androidx.compose.ui.input.pointer.pointerHoverIcon
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.GamePicture
import net.gamernova.controltogether.SoundDevices
import kotlin.math.ln
import kotlin.math.pow

// Settings the desktop app has and the phone's lacked: the speakers and the microphone (Sound & Wi-Fi
// › Devices), the decoder (Picture › Decoding), the picture's colours (Picture › Rendering › Custom
// renderer settings › Colour) and the mouse pointer (Picture › Window). The desktop's words.

/** Sound & Wi-Fi › Devices: speakers and microphone, the system's default or one of the device's. */
@Composable
fun DevicesGroup() {
    val context = LocalContext.current
    remember { SoundDevices.attach(context) }
    var outputs by remember { mutableStateOf(SoundDevices.outputs()) }
    var inputs by remember { mutableStateOf(SoundDevices.inputs()) }
    DisposableEffect(Unit) {
        val stop = SoundDevices.watch { outputs = SoundDevices.outputs(); inputs = SoundDevices.inputs() }
        onDispose { stop() }
    }
    var speakers by remember { mutableStateOf(SoundDevices.speakers) }
    var microphone by remember { mutableStateOf(SoundDevices.microphone) }
    MoreGroup("Devices", note = "also for the voice chat") {
        MoreRow("Speakers") {
            Pick(SoundDevices.shown(speakers, outputs), listOf("" to "System default") + outputs.map { it.key to it.name }) {
                speakers = it; SoundDevices.speakers = it
            }
        }
        MoreRow("Microphone") {
            Pick(SoundDevices.shown(microphone, inputs), listOf("" to "System default") + inputs.map { it.key to it.name }) {
                microphone = it; SoundDevices.microphone = it
            }
        }
    }
}

/** Picture › Window's pointer, and Decoding: before the picture's size, as on the desktop's page. */
@Composable
fun PictureDecodingGroups() {
    val context = LocalContext.current
    remember { GamePicture.attach(context) }
    // Picture › Window on the desktop: a phone or tablet has no window, the pointer is the part that counts
    var hide by remember { mutableStateOf(GamePicture.hidePointer) }
    MoreGroup("Mouse pointer") {
        MoreRow("Hide the mouse pointer while streaming") {
            MoreSwitch(hide) { hide = it; GamePicture.hidePointer = it }
        }
    }
    var decoder by remember { mutableIntStateOf(GamePicture.decoder) }
    val names = listOf("Auto", "MediaCodec", "Off: the processor")
    MoreGroup("Decoding") {
        MoreRow("Hardware decoder", "Auto picks the graphics chip when it can.") {
            Pick(names[decoder.coerceIn(0, 2)], names.mapIndexed { i, n -> i.toString() to n }) {
                decoder = it.toInt(); GamePicture.decoder = decoder
            }
        }
    }
}

/** Picture › Rendering › Custom renderer settings › Colour, as its page in the desktop's dialog. */
@Composable
fun ColourGroup() {
    val context = LocalContext.current
    remember { GamePicture.attach(context) }
    var on by remember { mutableStateOf(GamePicture.colours) }
    var preset by remember { mutableIntStateOf(GamePicture.preset) }
    var brightness by remember { mutableFloatStateOf(GamePicture.brightness) }
    var contrast by remember { mutableFloatStateOf(GamePicture.contrast) }
    var saturation by remember { mutableFloatStateOf(GamePicture.saturation) }
    var hue by remember { mutableFloatStateOf(GamePicture.hue) }
    var gamma by remember { mutableFloatStateOf(GamePicture.gamma) }
    var temperature by remember { mutableFloatStateOf(GamePicture.temperature) }
    MoreGroup("Colour", text = "Brightness, contrast, saturation, hue, gamma and temperature of the picture.") {
        MoreRow("Adjust the colours") { MoreSwitch(on) { on = it; GamePicture.colours = it } }
        if (on) {
            MoreRow("Preset") {
                val presets = listOf("Custom", "Neutral")
                Pick(presets[preset.coerceIn(0, 1)], presets.mapIndexed { i, n -> i.toString() to n }) {
                    preset = it.toInt(); GamePicture.preset = preset
                }
            }
        }
        if (on && preset == 0) {
            Amount("Brightness", brightness, -1f, 1f, "%.2f") { brightness = it; GamePicture.brightness = it }
            Amount("Contrast", contrast, 0f, 100f, "%.1f", wide = true) { contrast = it; GamePicture.contrast = it }
            Amount("Saturation", saturation, 0f, 100f, "%.1f", wide = true) { saturation = it; GamePicture.saturation = it }
            Amount("Hue", hue, 0f, 6.28f, "%.2f") { hue = it; GamePicture.hue = it }
            Amount("Gamma", gamma, 0f, 100f, "%.1f", wide = true) { gamma = it; GamePicture.gamma = it }
            Amount("Temperature", temperature, -1.143f, 5.286f, "%.3f") { temperature = it; GamePicture.temperature = it }
        }
    }
}

/**
 * Network & invites › Automation: other apps on this device run one's sessions with the key, as
 * programs on the desktop's computer do (Automation.kt; broadcasts instead of its HTTP port).
 */
@Composable
fun AutomationGroup() {
    val context = LocalContext.current
    var on by remember { mutableStateOf(net.gamernova.controltogether.Automation.isOn(context)) }
    var copied by remember { mutableStateOf(false) }
    var asking by remember { mutableStateOf(false) }
    MoreGroup("Automation") {
        MoreRow(
            "Local automation",
            "Apps on this device, such as Tasker or a booking app, can run your sessions: lock, let in, remove, chat, who plays. Only with the key below, never from a web page or another device.",
        ) {
            MoreSwitch(on) { on = it; net.gamernova.controltogether.Automation.setOn(context, it) }
        }
        if (on) {
            MoreRow("Intents", "Broadcasts to net.gamernova.controltogether/.AutomationReceiver – how to use them: docs/automation.md") {}
            MoreRow("Key", "Apps send it with every request. A new key shuts out every app that has the old one.") {
                ButtonRow(spacing = 6.dp) {
                    CtButton(if (copied) "Copied" else "Copy key", onClick = {
                        val cm = context.getSystemService(android.content.ClipboardManager::class.java)
                        cm?.setPrimaryClip(android.content.ClipData.newPlainText("ControlTogether automation key", net.gamernova.controltogether.Automation.key(context)))
                        copied = true
                    }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                    CtButton("New key…", primary = false, onClick = { asking = true }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
        }
    }
    if (asking) {
        androidx.compose.material3.AlertDialog(
            onDismissRequest = { asking = false },
            modifier = Modifier.remoteLayer("a question"),
            containerColor = Ct.popup,
            title = { Text("Make a new key?") },
            text = { Text("Apps that have the old key cannot run your sessions any more.") },
            confirmButton = {
                CtButton("Make a new key", onClick = { net.gamernova.controltogether.Automation.newKey(context); copied = false; asking = false },
                    padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            },
            dismissButton = { CtButton("Cancel", primary = false, onClick = { asking = false }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp)) },
        )
    }
}

/** Over the game picture: the pointer hidden while nothing is open over it, as the desktop hides it while streaming. */
fun Modifier.gamePointer(playing: Boolean): Modifier =
    if (playing && GamePicture.hidePointer) pointerHoverIcon(HiddenPointer, overrideDescendants = true) else this

private val HiddenPointer = PointerIcon(android.view.PointerIcon.TYPE_NULL)

// ---- Parts, as Settings.kt draws its own

@Composable
private fun MoreGroup(title: String, note: String = "", text: String = "", content: @Composable () -> Unit) {
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        SectionTitle(title, trailing = note.takeIf { it.isNotEmpty() }?.let { n ->
            @Composable { Text(n, style = MaterialTheme.typography.bodySmall, color = Ct.textDim) }
        })
        CtCard {
            if (text.isNotEmpty()) Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(bottom = 6.dp))
            content()
        }
    }
}

@Composable
private fun MoreRow(title: String, text: String = "", control: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Text(title, style = MaterialTheme.typography.titleSmall)
        if (text.isNotEmpty()) Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
        Box(Modifier.padding(top = 8.dp)) { control() }
    }
}

@Composable
private fun MoreSwitch(checked: Boolean, onChange: (Boolean) -> Unit) {
    Switch(
        checked = checked, onCheckedChange = onChange,
        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
    )
}

/** A dropdown as the desktop's: what is chosen, the list when pressed. */
@Composable
private fun Pick(shown: String, choices: List<Pair<String, String>>, onPick: (String) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        CtButton("$shown  ▾", primary = false, onClick = { open = true }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        DropdownMenu(open, onDismissRequest = { open = false }, modifier = Modifier.background(Ct.popup).remoteLayer("a menu")) {
            choices.forEach { (key, name) ->
                DropdownMenuItem(text = { Text(name, color = Ct.text) }, onClick = { open = false; onPick(key) })
            }
        }
    }
}

/**
 * One value on a slider, with the desktop's range. The wide ones (0 to 100, 1 neutral) put 0 to 1
 * on the slider's first half and 1 to 100 on the second, so the values that matter are not crammed
 * into its first hundredth.
 */
@OptIn(androidx.compose.material3.ExperimentalMaterial3Api::class)
@Composable
private fun Amount(title: String, value: Float, from: Float, to: Float, format: String, wide: Boolean = false, onChange: (Float) -> Unit) {
    fun toSlider(v: Float): Float = if (!wide) v else if (v <= 1f) v / 2f else 0.5f + (ln(v.toDouble()) / ln(100.0)).toFloat() / 2f
    fun fromSlider(p: Float): Float = if (!wide) p else if (p <= 0.5f) p * 2f else 100.0.pow(((p - 0.5f) * 2f).toDouble()).toFloat()
    val lo = if (wide) 0f else from
    val hi = if (wide) 1f else to
    Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(title, style = MaterialTheme.typography.titleSmall, modifier = Modifier.weight(1f))
            Text(format.format(value), style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft)
        }
        val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised)
        val step = (hi - lo) / 50f
        Slider(
            value = toSlider(value).coerceIn(lo, hi),
            onValueChange = { p -> onChange(fromSlider(p).coerceIn(from, to)) },
            valueRange = lo..hi,
            colors = colors,
            thumb = {
                Box(Modifier.size(20.dp).clip(RoundedCornerShape(999.dp)).background(Color.White).border(2.dp, Ct.brandFrom, RoundedCornerShape(999.dp)))
            },
            track = { state ->
                SliderDefaults.Track(sliderState = state, colors = colors, thumbTrackGapSize = 0.dp, drawStopIndicator = null, modifier = Modifier.height(6.dp))
            },
            // A TV remote's left and right in fiftieths of the slider
            modifier = Modifier.fillMaxWidth().onKeyEvent { e ->
                if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
                val p = toSlider(value)
                when (e.key) {
                    Key.DirectionLeft -> { onChange(fromSlider((p - step).coerceAtLeast(lo)).coerceIn(from, to)); true }
                    Key.DirectionRight -> { onChange(fromSlider((p + step).coerceAtMost(hi)).coerceIn(from, to)); true }
                    else -> false
                }
            },
        )
    }
}
