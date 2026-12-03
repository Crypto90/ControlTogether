// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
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
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.ButtonChoices
import net.gamernova.controltogether.PlayNative
import net.gamernova.controltogether.PlaySettings
import net.gamernova.controltogether.SoundDevices
import kotlin.concurrent.thread

// The desktop's settings for a session that the phone's lacked, with its words (gui/src/qml/settings):
// General › When a session ends and While streaming, Sound › Sound buffer, Voice chat › Microphone
// test and Speaker test, Controllers › Teach a controller its buttons, Buttons, and Touchpad from
// the D-pad. "This computer" is "this device" here.

/** General › When a session ends. */
@Composable
fun WhenSessionEndsGroup() {
    var closing by remember { mutableIntStateOf(PlaySettings.closing) }
    var locked by remember { mutableIntStateOf(PlaySettings.whenLocked) }
    var reconnect by remember { mutableStateOf(PlaySettings.reconnect) }
    PGroup("When a session ends") {
        PRow("Closing the stream", "What happens to the console when you leave.") {
            Segments(listOf(PlaySettings.CLOSE_ASK to "Ask me", PlaySettings.CLOSE_REST to "Rest mode", PlaySettings.CLOSE_LEAVE_ON to "Leave it on"), closing) {
                closing = it; PlaySettings.closing = it
            }
        }
        // A phone or tablet sleeps when its screen goes off: the closest to a computer's sleep
        PRow("When this device sleeps", "What happens to the console then: when the screen goes off or the device locks while you play on your own console.") {
            Segments(listOf(PlaySettings.CLOSE_REST to "Rest mode", PlaySettings.CLOSE_LEAVE_ON to "Leave it on"), locked) {
                locked = it; PlaySettings.whenLocked = it
            }
        }
        PRow("Reconnect by itself", "Gets a lost connection back without asking: to the console, or as a guest to the host.", inline = true) {
            PSwitch(reconnect) { reconnect = it; PlaySettings.reconnect = it }
        }
    }
}

/** General › While streaming: On this device, and the stream menu on the controller. */
@Composable
fun WhileStreamingGroup() {
    var picture by remember { mutableStateOf(!PlaySettings.noPicture) }
    var sound by remember { mutableStateOf(!PlaySettings.noSound) }
    var combo by remember { mutableStateOf(PlaySettings.menuCombo) }
    var buttons by remember { mutableStateOf(PlaySettings.menuButtons) }
    var changing by remember { mutableStateOf(false) }
    PGroup("While streaming") {
        PRow(
            "On this device",
            "Both off when you play on the TV and only use this device for your controller, with your own console or game computer. " +
                "Friends who join still get both. Sharing has the same as “I play on the TV”.",
        ) {
            ButtonRow(spacing = 6.dp) {
                Chip("Picture", picture) { picture = it; PlaySettings.noPicture = !it }
                Chip("Sound", sound) { sound = it; PlaySettings.noSound = !it }
            }
        }
        PRow("Stream menu on the controller", "Hold these buttons together.") {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                if (combo) {
                    Caps(buttons, Modifier.weight(1f, fill = false))
                    CtButton(if (changing) "Done" else "Change…", primary = false, onClick = { changing = !changing },
                        padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
                PSwitch(combo) { combo = it; PlaySettings.menuCombo = it }
            }
        }
        if (changing && combo) ButtonPickers(buttons) { buttons = it; PlaySettings.menuButtons = it }
    }
}

/** Sound › Sound buffer (in the Sound group, after the volumes). */
@Composable
fun SoundBufferRow() {
    var ms by remember { mutableIntStateOf(PlaySettings.soundBufferMs) }
    PSlider("Sound buffer", "Larger is smoother on a weak line, smaller has less delay.", ms / 10, 1, 10, "$ms ms") {
        ms = it * 10; PlaySettings.soundBufferMs = ms
    }
}

/** Voice chat › Microphone test and Speaker test, with the tip at the card's foot. */
@Composable
fun VoiceTestsGroup(inGame: Boolean) {
    PGroup("Voice chat") {
        MicTest(inGame)
        SpeakerTest(inGame)
        Text(
            "Use headphones. If a friend hears themselves, their voice is coming out of your speakers into your microphone.",
            style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft,
            modifier = Modifier.padding(top = 10.dp).fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(Color(0xFF1D1B3C)).padding(12.dp),
        )
    }
}

/** How loud the microphone hears you, with the mark from which the others hear you. Nothing is sent. */
@Composable
private fun MicTest(inGame: Boolean) {
    val context = LocalContext.current
    remember { SoundDevices.attach(context) }
    var testing by remember { mutableStateOf(false) }
    var opening by remember { mutableStateOf(false) }
    var level by remember { mutableIntStateOf(0) }
    var error by remember { mutableStateOf("") }
    val gate = remember { PlayNative.micGate() }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { ok ->
        if (ok) { error = ""; testing = true } else error = "Android does not let the app use it. Allow the microphone in the app's settings."
    }
    DisposableEffect(testing) {
        if (!testing) return@DisposableEffect onDispose {}
        var running = true
        opening = true
        val worker = thread(name = "ct-mic-test") {
            val rate = 48000
            val min = android.media.AudioRecord.getMinBufferSize(rate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT)
            // The voice chat's own path (MicIn): what friends would get
            val record = runCatching {
                @Suppress("MissingPermission")
                android.media.AudioRecord(android.media.MediaRecorder.AudioSource.VOICE_COMMUNICATION, rate,
                    AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, maxOf(min, rate / 10 * 2))
            }
            val r = record.getOrNull()
            if (r == null || r.state != android.media.AudioRecord.STATE_INITIALIZED) {
                r?.release()
                error = record.exceptionOrNull()?.message ?: "it is in use or missing"
                opening = false
                testing = false
                return@thread
            }
            val buf = ShortArray(960)
            runCatching { r.startRecording() }
            opening = false
            while (running) {
                SoundDevices.route(r) // Sound › Devices: the chosen microphone
                val n = r.read(buf, 0, buf.size)
                if (n > 0) level = PlayNative.micLevel(buf, n)
                else if (n < 0) { error = "it stopped ($n)"; break }
            }
            SoundDevices.done(r)
            runCatching { r.stop() }
            r.release()
            level = 0
        }
        onDispose { running = false; worker.join(500) }
    }
    val text = when {
        inGame -> "While you play, the session has the microphone: try it outside a session."
        error.isNotEmpty() -> "The microphone could not be opened: $error"
        testing && opening -> "The microphone is not open yet. Android may be asking whether this app may use it."
        testing -> if (level >= gate) "Your friends hear this. Talk as you would while playing." else "Talk: from the mark on, your friends hear you."
        else -> "See how loud your microphone hears you. Nothing is sent."
    }
    PRow("Microphone test", text) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            if (testing) Level(level, gate, Modifier.weight(1f))
            CtButton(if (testing) "Stop" else "Test", primary = false, enabled = !inGame, onClick = {
                if (testing) testing = false
                else if (androidx.core.content.ContextCompat.checkSelfPermission(context, android.Manifest.permission.RECORD_AUDIO) ==
                    android.content.pm.PackageManager.PERMISSION_GRANTED) { error = ""; testing = true }
                else ask.launch(android.Manifest.permission.RECORD_AUDIO)
            }, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
        }
    }
}

/** The level, 0..100 as on the desktop, and the voice chat's mark. */
@Composable
private fun Level(level: Int, gate: Int, modifier: Modifier) {
    var width by remember { mutableIntStateOf(0) }
    val density = LocalDensity.current
    Box(modifier.height(16.dp).onSizeChanged { width = it.width }, contentAlignment = Alignment.CenterStart) {
        Box(Modifier.fillMaxWidth().height(10.dp).clip(RoundedCornerShape(5.dp)).background(Color.White.copy(alpha = 0.08f)))
        if (level > 0) Box(
            Modifier.fillMaxWidth(level / 100f).height(10.dp).clip(RoundedCornerShape(5.dp))
                .background(Brush.horizontalGradient(listOf(Color(0xFF8C52FF), if (level >= gate) Color(0xFF4FE0B0) else Color(0xFFB48CFF)))),
        )
        val x = with(density) { (width * gate / 100f).toDp() }
        Box(Modifier.offset(x = x - 1.dp).width(2.dp).fillMaxHeight().clip(RoundedCornerShape(1.dp)).background(Color(0xCCE7E4FA)))
    }
}

/** A chime on the left, then on the right, then on both. */
@Composable
private fun SpeakerTest(inGame: Boolean) {
    val context = LocalContext.current
    remember { SoundDevices.attach(context) }
    var side by remember { mutableIntStateOf(0) }
    var error by remember { mutableStateOf("") }
    val sides = listOf("", "Playing on the left…", "Playing on the right…", "Playing on both…")
    PRow(
        "Speaker test",
        when {
            inGame -> "While you play, the game and your friends are the test."
            error.isNotEmpty() -> "The speakers could not be opened: $error"
            side > 0 -> sides[side]
            else -> "A chime on the left, then on the right, then on both."
        },
    ) {
        CtButton("Play", primary = false, enabled = !inGame && side == 0, onClick = {
            error = ""
            side = 1
            thread(name = "ct-speaker-test") {
                val pcm = PlayNative.chime()
                val track = runCatching {
                    AudioTrack.Builder()
                        .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
                        .setAudioFormat(AudioFormat.Builder().setSampleRate(48000).setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build())
                        .setBufferSizeInBytes(pcm.size * 2)
                        .setTransferMode(AudioTrack.MODE_STATIC)
                        .build()
                }
                val t = track.getOrNull()
                if (t == null || t.state == AudioTrack.STATE_UNINITIALIZED) {
                    t?.release()
                    error = track.exceptionOrNull()?.message ?: "they are in use or missing"
                    side = 0
                    return@thread
                }
                t.write(pcm, 0, pcm.size)
                SoundDevices.route(t) // Sound › Devices: the chosen speakers
                val start = android.os.SystemClock.uptimeMillis()
                runCatching { t.play() }
                while (true) {
                    val at = android.os.SystemClock.uptimeMillis() - start
                    if (at >= PlayNative.CHIME_MS) break
                    side = if (at < PlayNative.CHIME_RIGHT_MS) 1 else if (at < PlayNative.CHIME_BOTH_MS) 2 else 3
                    Thread.sleep(40)
                }
                runCatching { t.stop() }
                t.release()
                side = 0
            }
        }, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
    }
}

/** Controllers › Teach a controller its buttons (in the Controllers group): the dialog is TeachPad.kt's. */
@Composable
fun TeachRow(inGame: Boolean, otherPad: Boolean) {
    PRow(
        "Teach a controller its buttons",
        if (inGame) "Outside a session, under Settings → Controllers."
        else "For a controller whose buttons mix up: you show it which button is which. Reset gives it back the buttons it came with.",
    ) {
        ButtonRow(spacing = 6.dp) {
            CtButton("Teach…", primary = otherPad && !inGame, enabled = !inGame, onClick = { TeachPad.start(reset = false) },
                padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
            CtButton("Reset…", primary = false, enabled = !inGame, onClick = { TeachPad.start(reset = true) },
                padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
        }
    }
}

/** Controllers › Buttons: in the background, and by position. */
@Composable
fun ButtonsGroup() {
    var background by remember { mutableStateOf(PlaySettings.background) }
    var byPosition by remember { mutableStateOf(PlaySettings.byPosition) }
    PGroup("Buttons") {
        // Android gives a controller's buttons only to the app in front: what goes on is a DualSense on the app's cable
        PRow(
            "Also when another window is in front",
            "Keeps reading the controller in the background. On Android only a DualSense on the app's cable goes on: " +
                "other controllers reach only the app in front. Off, nothing is pressed meanwhile.",
            inline = true,
        ) { PSwitch(background) { background = it; PlaySettings.background = it } }
        PRow("Buttons by position", "By where they sit, not their label: for Nintendo-style layouts.", inline = true) {
            PSwitch(byPosition) { byPosition = it; PlaySettings.byPosition = it }
        }
    }
}

/** Controllers › Touchpad from the D-pad, for controllers without one. */
@Composable
fun DpadTouchGroup() {
    var on by remember { mutableStateOf(PlaySettings.dpadTouch) }
    var step by remember { mutableIntStateOf(PlaySettings.dpadStep) }
    var buttons by remember { mutableStateOf(PlaySettings.dpadButtons) }
    var changing by remember { mutableStateOf(false) }
    PGroup("Touchpad from the D-pad", note = "for controllers without one") {
        PRow("Swipe with the D-pad", "Switch the D-pad to swiping on the touchpad.", inline = true) {
            PSwitch(on) { on = it; PlaySettings.dpadTouch = it }
        }
        Column(Modifier.padding(start = 14.dp)) {
            PSlider("Swipe step", "How far one press moves.", step, 1, 1079, "${step / 100.0} mm", enabled = on, keyStep = 10) {
                step = it; PlaySettings.dpadStep = it
            }
            PRow("Switch between D-pad and touchpad", "Hold these together.") {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Caps(buttons, Modifier.weight(1f, fill = false))
                    CtButton(if (changing) "Done" else "Change…", primary = false, enabled = on, onClick = { changing = !changing },
                        padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
            if (changing && on) ButtonPickers(buttons) { buttons = it; PlaySettings.dpadButtons = it }
        }
    }
}

// ---- Parts, as the other settings draw theirs

@Composable
private fun PGroup(title: String, note: String = "", content: @Composable () -> Unit) {
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        SectionTitle(title, trailing = note.takeIf { it.isNotEmpty() }?.let { n ->
            @Composable { Text(n, style = MaterialTheme.typography.bodySmall, color = Ct.textDim) }
        })
        CtCard { content() }
    }
}

/** One option: a clear title, a line that explains it, its control below (or beside it: inline). */
@Composable
private fun PRow(title: String, text: String, inline: Boolean = false, control: @Composable () -> Unit) {
    if (inline) Row(Modifier.fillMaxWidth().padding(vertical = 6.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text(title, style = MaterialTheme.typography.titleSmall)
            Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
        }
        control()
    } else Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Text(title, style = MaterialTheme.typography.titleSmall)
        Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
        Box(Modifier.padding(top = 8.dp)) { control() }
    }
}

@Composable
private fun PSwitch(checked: Boolean, onChange: (Boolean) -> Unit) {
    Switch(
        checked = checked, onCheckedChange = onChange,
        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
    )
}

/** The desktop's segmented choice: one of a few, the chosen one lit. */
@Composable
private fun Segments(choices: List<Pair<Int, String>>, chosen: Int, onPick: (Int) -> Unit) {
    ButtonRow(spacing = 6.dp) {
        choices.forEach { (value, label) ->
            CtButton(label, primary = chosen == value, onClick = { onPick(value) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
}

/** The desktop's chip toggle (Picture, Sound): lit while on. */
@Composable
private fun Chip(label: String, on: Boolean, onChange: (Boolean) -> Unit) {
    CtButton(if (on) "✓ $label" else label, primary = on, onClick = { onChange(!on) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
}

/** The buttons of a combination as key caps, "+" between them. */
@Composable
private fun Caps(choices: List<Int>, modifier: Modifier = Modifier) {
    val shown = choices.filter { it in 1..16 }
    if (shown.isEmpty()) {
        Text("No buttons", style = MaterialTheme.typography.bodyMedium, color = Ct.textDim, modifier = modifier)
        return
    }
    Row(modifier, verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
        shown.forEachIndexed { i, c ->
            if (i > 0) Text("+", style = MaterialTheme.typography.labelMedium, color = Ct.textDim)
            Text(
                ButtonChoices.caps[c], style = MaterialTheme.typography.labelLarge, color = Ct.text,
                modifier = Modifier.clip(RoundedCornerShape(7.dp)).background(Ct.raised).border(1.dp, Ct.lineStrong, RoundedCornerShape(7.dp))
                    .padding(horizontal = 8.dp, vertical = 3.dp),
            )
        }
    }
}

/** Buttons: up to four, held together (the desktop's four dropdowns). */
@Composable
private fun ButtonPickers(choices: List<Int>, onChange: (List<Int>) -> Unit) {
    PRow("Buttons", "Up to four, held together.") {
        ButtonRow(spacing = 6.dp) {
            (0 until 4).forEach { i ->
                var open by remember { mutableStateOf(false) }
                Box {
                    CtButton("${ButtonChoices.names[choices.getOrElse(i) { 0 }]}  ▾", primary = false, onClick = { open = true },
                        padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                    DropdownMenu(open, onDismissRequest = { open = false }, modifier = Modifier.background(Ct.popup)) {
                        ButtonChoices.names.forEachIndexed { c, name ->
                            DropdownMenuItem(text = { Text(name, color = Ct.text) }, onClick = {
                                open = false
                                onChange((choices + listOf(0, 0, 0, 0)).take(4).toMutableList().also { it[i] = c })
                            })
                        }
                    }
                }
            }
        }
    }
}

/** A value on a slider with the desktop's range, a TV remote's left and right in steps. */
@OptIn(androidx.compose.material3.ExperimentalMaterial3Api::class)
@Composable
private fun PSlider(title: String, text: String, value: Int, from: Int, to: Int, shown: String, enabled: Boolean = true, keyStep: Int = 1,
    onChange: (Int) -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text(title, style = MaterialTheme.typography.titleSmall)
                Text(text, style = MaterialTheme.typography.bodySmall)
            }
            Text(shown, style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft)
        }
        val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised)
        Slider(
            value = value.toFloat(),
            onValueChange = { onChange(Math.round(it).coerceIn(from, to)) },
            valueRange = from.toFloat()..to.toFloat(),
            enabled = enabled,
            colors = colors,
            thumb = {
                Box(Modifier.size(20.dp).clip(RoundedCornerShape(999.dp)).background(Color.White).border(2.dp, Ct.brandFrom, RoundedCornerShape(999.dp)))
            },
            track = { state ->
                SliderDefaults.Track(sliderState = state, colors = colors, thumbTrackGapSize = 0.dp, drawStopIndicator = null, modifier = Modifier.height(6.dp))
            },
            modifier = Modifier.fillMaxWidth().onKeyEvent { e ->
                if (e.type != KeyEventType.KeyDown || !enabled) return@onKeyEvent false
                when (e.key) {
                    Key.DirectionLeft -> { onChange((value - keyStep).coerceAtLeast(from)); true }
                    Key.DirectionRight -> { onChange((value + keyStep).coerceAtMost(to)); true }
                    else -> false
                }
            },
        )
    }
}
