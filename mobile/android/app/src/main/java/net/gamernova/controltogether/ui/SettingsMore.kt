// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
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
    SGroup("Devices", note = "also for the voice chat") {
        SDrop("Speakers", "", SoundDevices.shown(speakers, outputs), listOf("" to "System default") + outputs.map { it.key to it.name }, speakers,
            keywords = "audio output headphones speaker device") { speakers = it; SoundDevices.speakers = it }
        SDrop("Microphone", "", SoundDevices.shown(microphone, inputs), listOf("" to "System default") + inputs.map { it.key to it.name }, microphone,
            keywords = "audio input mic headset device") { microphone = it; SoundDevices.microphone = it }
    }
}

/** Picture › Window's pointer, and Decoding: first on the page, as on the desktop's. */
@Composable
fun PictureDecodingGroups() {
    val context = LocalContext.current
    remember { GamePicture.attach(context) }
    // Picture › Window on the desktop: a phone or tablet has no window, the pointer is the part that counts
    var hide by remember { mutableStateOf(GamePicture.hidePointer) }
    SGroup("Mouse pointer") {
        SToggle("Hide the mouse pointer while streaming", "Over the game picture, while nothing is open over it.", hide,
            keywords = "cursor mouse pointer hide") { hide = it; GamePicture.hidePointer = it }
    }
    var decoder by remember { mutableIntStateOf(GamePicture.decoder) }
    val names = listOf("Auto", "MediaCodec", "Off: the processor")
    SGroup("Decoding") {
        SDrop("Hardware decoder", "Auto picks the graphics chip when it can.", names[decoder.coerceIn(0, 2)], names.mapIndexed { i, n -> i to n },
            decoder.coerceIn(0, 2), keywords = "decoder hardware gpu mediacodec software") { decoder = it; GamePicture.decoder = it }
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
    SGroup("Colour") {
        SToggle("Adjust the colours", "Brightness, contrast, saturation, hue, gamma and temperature of the picture.", on,
            keywords = "colour color brightness contrast saturation hue gamma temperature") { on = it; GamePicture.colours = it }
        if (on) {
            val presets = listOf("Custom", "Neutral")
            SChoice("Preset", "Neutral leaves the picture as it comes; Custom uses the values below.", presets, preset.coerceIn(0, 1), sub = true,
                keywords = "colour preset neutral custom") { preset = it; GamePicture.preset = it }
        }
        if (on && preset == 0) {
            Amount("Brightness", "Darker to the left, brighter to the right; 0 leaves it.", brightness, -1f, 1f, "%.2f") { brightness = it; GamePicture.brightness = it }
            Amount("Contrast", "1 leaves it.", contrast, 0f, 100f, "%.1f", wide = true) { contrast = it; GamePicture.contrast = it }
            Amount("Saturation", "0 is grey, 1 leaves it.", saturation, 0f, 100f, "%.1f", wide = true) { saturation = it; GamePicture.saturation = it }
            Amount("Hue", "Turns every colour around the colour wheel; 0 leaves it.", hue, 0f, 6.28f, "%.2f") { hue = it; GamePicture.hue = it }
            Amount("Gamma", "Lifts or deepens the middle tones; 1 leaves it.", gamma, 0f, 100f, "%.1f", wide = true) { gamma = it; GamePicture.gamma = it }
            Amount("Temperature", "Warmer or cooler; 0 leaves it.", temperature, -1.143f, 5.286f, "%.3f") { temperature = it; GamePicture.temperature = it }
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
    SGroup("Automation") {
        SToggle(
            "Local automation",
            "Apps on this device, such as Tasker or a booking app, can run your sessions: lock, let in, remove, chat, who plays. Only with the key below, never from a web page or another device.",
            on, keywords = "automation tasker api intents broadcast",
        ) { on = it; net.gamernova.controltogether.Automation.setOn(context, it) }
        if (on) {
            SRow("Intents", "Broadcasts to net.gamernova.controltogether/.AutomationReceiver – how to use them: docs/automation.md", sub = true)
            SRow("Key", "Apps send it with every request. A new key shuts out every app that has the old one.", "automation key secret", sub = true) {
                CtButton(if (copied) "Copied" else "Copy key", onClick = {
                    val cm = context.getSystemService(android.content.ClipboardManager::class.java)
                    cm?.setPrimaryClip(android.content.ClipData.newPlainText("ControlTogether automation key", net.gamernova.controltogether.Automation.key(context)))
                    copied = true
                }, padding = SmallPad)
                CtButton("New key…", primary = false, onClick = { asking = true }, padding = SmallPad)
            }
        }
    }
    if (asking) {
        androidx.compose.material3.AlertDialog(
            onDismissRequest = { asking = false },
            modifier = Modifier.remoteLayer("a question"),
            containerColor = Ct.popup,
            title = { androidx.compose.material3.Text("Make a new key?") },
            text = { androidx.compose.material3.Text("Apps that have the old key cannot run your sessions any more.") },
            confirmButton = {
                CtButton("Make a new key", onClick = { net.gamernova.controltogether.Automation.newKey(context); copied = false; asking = false },
                    padding = SmallPad)
            },
            dismissButton = { CtButton("Cancel", primary = false, onClick = { asking = false }, padding = SmallPad) },
        )
    }
}

/** Over the game picture: the pointer hidden while nothing is open over it, as the desktop hides it while streaming. */
fun Modifier.gamePointer(playing: Boolean): Modifier =
    if (playing && GamePicture.hidePointer) pointerHoverIcon(HiddenPointer, overrideDescendants = true) else this

private val HiddenPointer = PointerIcon(android.view.PointerIcon.TYPE_NULL)

/**
 * One value on a slider, with the desktop's range. The wide ones (0 to 100, 1 neutral) put 0 to 1
 * on the slider's first half and 1 to 100 on the second, so the values that matter are not crammed
 * into its first hundredth. The remote moves it in fiftieths.
 */
@Composable
private fun Amount(title: String, subtitle: String, value: Float, from: Float, to: Float, format: String, wide: Boolean = false, onChange: (Float) -> Unit) {
    fun toSlider(v: Float): Float = if (!wide) v else if (v <= 1f) v / 2f else 0.5f + (ln(v.toDouble()) / ln(100.0)).toFloat() / 2f
    fun fromSlider(p: Float): Float = if (!wide) p else if (p <= 0.5f) p * 2f else 100.0.pow(((p - 0.5f) * 2f).toDouble()).toFloat()
    val lo = if (wide) 0f else from
    val hi = if (wide) 1f else to
    SSlider(title, subtitle, toSlider(value).coerceIn(lo, hi), lo..hi, (hi - lo) / 50f, format.format(value), sub = true, valueWidth = 56.dp,
        keywords = "colour color picture", width = 230.dp) { p -> onChange(fromSlider(p).coerceIn(from, to)) }
}
