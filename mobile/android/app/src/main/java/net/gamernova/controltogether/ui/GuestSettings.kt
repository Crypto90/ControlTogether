// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.BitmapFactory
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaRecorder
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.systemBarsPadding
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
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.delay
import net.gamernova.controltogether.CtSound
import net.gamernova.controltogether.GuestNative
import net.gamernova.controltogether.Keep
import net.gamernova.controltogether.KeysWeb
import net.gamernova.controltogether.Pads
import net.gamernova.controltogether.PlaySettings
import net.gamernova.controltogether.SoundDevices
import net.gamernova.controltogether.Webcam
import kotlin.concurrent.thread

/**
 * What the settings' groups for joining need of the activity: the controllers (to teach one), the
 * Teach page and its Reset… (TeachScreen with reset), the keys page, and a change to apply at once
 * (in a session too).
 */
class GuestActions(
    val pads: Pads,
    val onTeach: () -> Unit,
    val onReset: () -> Unit,
    val onKeys: () -> Unit,
    val onChanged: () -> Unit,
)

/** Provided by the activity around Settings. */
val LocalGuestActions = staticCompositionLocalOf<GuestActions?> { null }

// ---------------------------------------------------------------- Picture (in Settings' Picture group)

/** Quality preset and Smoother motion, as the desktop's Picture settings (the stream menu has them too). */
@Composable
fun GuestPictureOptions(keep: Keep) {
    var quality by remember { mutableIntStateOf(keep.videoQuality) }
    var smooth by remember { mutableIntStateOf(keep.smoothMotion) }
    GOption("Quality preset", "Upscaling and filters. Also in the stream menu.") {
        ButtonRow(spacing = 6.dp) {
            listOf(0 to "Default", 1 to "High quality", 2 to "HQ + spatial").forEach { (q, label) ->
                CtButton(label, primary = quality == q, onClick = { quality = q; keep.videoQuality = q }, padding = Pad)
            }
        }
    }
    GOption("Smoother motion", if (smooth == 1) "Blends neighbouring pictures: softer motion, almost no delay." else "Every picture as it comes.") {
        ButtonRow(spacing = 6.dp) {
            listOf(0 to "Off", 1 to "Blend pictures").forEach { (s, label) ->
                CtButton(label, primary = smooth == s, onClick = { smooth = s; keep.smoothMotion = s }, padding = Pad)
            }
        }
    }
    // The desktop's sub row under Blend pictures: how neighbouring pictures are mixed
    if (smooth == 1) {
        var blend by remember { mutableIntStateOf(keep.blendWith) }
        Box(Modifier.padding(start = 16.dp)) {
            GOption("Blend with", "") {
                ButtonRow(spacing = 6.dp) {
                    listOf(0 to "Oversample", 1 to "Hermite", 2 to "Linear", 3 to "Cubic").forEach { (b, label) ->
                        CtButton(label, primary = blend == b, onClick = { blend = b; keep.blendWith = b }, padding = Pad)
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------- Controllers (in Settings' Controllers group)

/** Teaching a controller its buttons (lit for a controller the app does not know: `otherPad`). */
@Composable
fun GuestControllerOptions(inGame: Boolean, otherPad: Boolean) {
    val actions = LocalGuestActions.current
    val canTeach = !inGame && actions != null && actions.pads.canTeach()
    GOption(
        "Teach a controller its buttons",
        if (inGame) "Outside a session, under Settings → Controllers."
        else "For a controller whose buttons mix up: you show it which button is which. Reset gives it back the buttons it came with.",
        enabled = canTeach,
    ) {
        ButtonRow(spacing = 6.dp) {
            CtButton("Teach…", primary = otherPad && canTeach, enabled = canTeach, onClick = { actions?.onTeach?.invoke() }, padding = Pad)
            // As the desktop's: press a button of the controller that gets its own buttons back
            CtButton("Reset…", primary = false, enabled = canTeach, onClick = { actions?.onReset?.invoke() }, padding = Pad)
        }
    }
}

/** Buttons, Touchpad from the D-pad, and Keyboard & mouse: after the Controllers group, as the desktop's Controllers page. */
@Composable
fun GuestControllerGroups() {
    val actions = LocalGuestActions.current
    GColumn {
        GGroup("Buttons") {
            var background by remember { mutableStateOf(PlaySettings.background) }
            var byPosition by remember { mutableStateOf(PlaySettings.byPosition) }
            // Android gives a controller's buttons only to the app in front: what goes on is a DualSense on the app's cable
            GOption(
                "Also when another window is in front",
                "Keeps reading the controller in the background. On Android only a DualSense on the app's cable goes on: " +
                    "other controllers reach only the app in front. Off, nothing is pressed meanwhile.",
            ) {
                GSwitch(background) { background = it; PlaySettings.background = it }
            }
            GOption("Buttons by position", "By where they sit, not their label: for Nintendo-style layouts.") {
                GSwitch(byPosition) { byPosition = it; PlaySettings.byPosition = it }
            }
        }
        GGroup("Touchpad from the D-pad", note = "for controllers without one") {
            var on by remember { mutableStateOf(PlaySettings.dpadTouch) }
            var step by remember { mutableIntStateOf(PlaySettings.dpadStep) }
            GOption("Swipe with the D-pad", "Switch the D-pad to swiping on the touchpad.") {
                GSwitch(on) { on = it; PlaySettings.dpadTouch = it }
            }
            GOption("Swipe step", "How far one press moves.", enabled = on) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised)
                    Slider(
                        value = step.toFloat(), enabled = on, valueRange = 1f..1079f, colors = colors,
                        onValueChange = { step = it.toInt().coerceIn(1, 1079) },
                        onValueChangeFinished = { PlaySettings.dpadStep = step },
                        modifier = Modifier.weight(1f),
                    )
                    Text(
                        java.math.BigDecimal(step).movePointLeft(2).stripTrailingZeros().toPlainString() + " mm",
                        style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft,
                        modifier = Modifier.width(80.dp).padding(start = 10.dp),
                    )
                }
            }
            ButtonsHeld(
                title = "Switch between D-pad and touchpad", text = "Hold these together.", enabled = on,
                buttons = PlaySettings.dpadButtons, onButtons = { PlaySettings.dpadButtons = it },
            )
        }
        GGroup("Keyboard & mouse") {
            GOption(
                "Keyboard & mouse",
                "Play with the keyboard as a controller, and with the mouse too: walk with the keys and aim with the mouse, as in a game on a computer.",
            ) {
                CtButton("Open…", primary = false, enabled = actions != null, onClick = { actions?.onKeys?.invoke() }, padding = Pad)
            }
        }
    }
}

// ---------------------------------------------------------------- Sound (in Settings' Sound group)

/** Sound › Sound buffer, after the volumes: the game's sound waits for this much first (the desktop's 10..100 ms). */
@Composable
fun SoundBufferRow() {
    var ms by remember { mutableIntStateOf(PlaySettings.soundBufferMs) }
    GOption("Sound buffer", "Larger is smoother on a weak line, smaller has less delay.") {
        Row(verticalAlignment = Alignment.CenterVertically) {
            val colors = SliderDefaults.colors(thumbColor = Color.White, activeTrackColor = Ct.brandFrom, inactiveTrackColor = Ct.raised)
            Slider(
                value = ms / 10f, valueRange = 1f..10f, steps = 8, colors = colors,
                onValueChange = { ms = Math.round(it).coerceIn(1, 10) * 10 },
                onValueChangeFinished = { PlaySettings.soundBufferMs = ms },
                modifier = Modifier.weight(1f),
            )
            Text("$ms ms", style = MaterialTheme.typography.labelLarge, color = Ct.headingSoft, modifier = Modifier.width(80.dp).padding(start = 10.dp))
        }
    }
}

// ---------------------------------------------------------------- General: When a session ends, While streaming

/**
 * General › When a session ends and While streaming, as the desktop's General page: one's own
 * console's end and a guest's leaving alike (MainActivity asks the question: SessionDialogs.kt).
 */
@Composable
fun SessionGroups() {
    GColumn {
        GGroup("When a session ends") {
            var closing by remember { mutableIntStateOf(PlaySettings.closing) }
            var locked by remember { mutableIntStateOf(PlaySettings.whenLocked) }
            var reconnect by remember { mutableStateOf(PlaySettings.reconnect) }
            GOption("Closing the stream", "What happens to the console when you leave.") {
                ButtonRow(spacing = 6.dp) {
                    listOf(PlaySettings.CLOSE_ASK to "Ask me", PlaySettings.CLOSE_REST to "Rest mode", PlaySettings.CLOSE_LEAVE_ON to "Leave it on").forEach { (a, label) ->
                        CtButton(label, primary = closing == a, onClick = { closing = a; PlaySettings.closing = a }, padding = Pad)
                    }
                }
            }
            // A phone or tablet sleeps when its screen goes off: the closest to a computer's sleep
            GOption(
                "When this device sleeps",
                "What happens to the console then: when the screen goes off or the device locks while you play on your own console.",
            ) {
                ButtonRow(spacing = 6.dp) {
                    listOf(PlaySettings.CLOSE_REST to "Rest mode", PlaySettings.CLOSE_LEAVE_ON to "Leave it on").forEach { (a, label) ->
                        CtButton(label, primary = locked == a, onClick = { locked = a; PlaySettings.whenLocked = a }, padding = Pad)
                    }
                }
            }
            GOption("Reconnect by itself", "Gets a lost connection back without asking: to the console, or as a guest to the host.") {
                GSwitch(reconnect) { reconnect = it; PlaySettings.reconnect = it }
            }
        }
        GGroup("While streaming") {
            var picture by remember { mutableStateOf(!PlaySettings.noPicture) }
            var sound by remember { mutableStateOf(!PlaySettings.noSound) }
            var menuOn by remember { mutableStateOf(PlaySettings.menuCombo) }
            GOption(
                "On this device",
                "Both off when you play on the TV and only use this device for your controller, with your own console or game computer. " +
                    "Friends who join still get both. Sharing has the same as “I play on the TV”.",
            ) {
                ButtonRow(spacing = 6.dp) {
                    // The desktop's chips: lit while on
                    CtButton(if (picture) "✓ Picture" else "Picture", primary = picture, padding = Pad,
                        onClick = { picture = !picture; PlaySettings.noPicture = !picture })
                    CtButton(if (sound) "✓ Sound" else "Sound", primary = sound, padding = Pad,
                        onClick = { sound = !sound; PlaySettings.noSound = !sound })
                }
            }
            GOption("Stream menu on the controller", "Hold these buttons together. On the keyboard it is always Ctrl+O.") {
                GSwitch(menuOn) { menuOn = it; PlaySettings.menuCombo = it }
            }
            ButtonsHeld(title = "", text = "", enabled = menuOn, buttons = PlaySettings.menuButtons, onButtons = { PlaySettings.menuButtons = it })
        }
    }
}

// ---------------------------------------------------------------- Voice & webcam

/**
 * Voice & webcam as the desktop's settings page of that name (Voice chat, Music, Webcam, When
 * others go live). The tests (microphone, speakers, one's webcam) only outside a session: in one,
 * the stream menu shows them.
 */
@Composable
fun GuestSettingsGroups(keep: Keep, inGame: Boolean) {
    val actions = LocalGuestActions.current
    val changed = { actions?.onChanged?.invoke(); Unit }
    GColumn {
        GGroup("Voice chat") {
            var voice by remember { mutableStateOf(keep.voiceOn) }
            var startMuted by remember { mutableStateOf(keep.voiceStartMuted) }
            GOption("Take part in the voice chat", "The app asks for your microphone when you join.") {
                GSwitch(voice) { voice = it; keep.voiceOn = it }
            }
            GOption("Start with my microphone muted", "While you play, the stream menu mutes and unmutes you.", enabled = voice) {
                GSwitch(startMuted, enabled = voice) { startMuted = it; keep.voiceStartMuted = it }
            }
            MicTestRow(inGame)
            SpeakerTestRow(inGame)
            GNote("Use headphones. If a friend hears themselves, their voice is coming out of your speakers into your microphone.")
        }
        GGroup("Music") {
            var duck by remember { mutableStateOf(keep.musicDuck) }
            GOption("Lower the music while someone talks", "So you always hear your friends.") {
                GSwitch(duck) { duck = it; keep.musicDuck = it; changed() }
            }
        }
        GGroup("Webcam") { WebcamOptions(keep, inGame, changed) }
        GGroup("When others go live") {
            var noStreams by remember { mutableStateOf(keep.noStreams) }
            GOption(
                "Leave me out of their streams",
                "Your voice, webcam and name stay out of what the other players stream. Players with an older version of the app do not know this yet.",
            ) {
                GSwitch(noStreams) { noStreams = it; keep.noStreams = it; changed() }
            }
        }
    }
}

/** Keyboard & mouse (web/keys.html), filling the screen over whatever is open. */
@Composable
fun KeysScreen(web: KeysWeb, onClose: () -> Unit) {
    BackHandler { onClose() }
    Box(Modifier.fillMaxSize().background(Ct.ground).systemBarsPadding()) {
        AndroidView(factory = { web.detached() }, modifier = Modifier.fillMaxSize())
    }
}

// ---------------------------------------------------------------- the tests

/**
 * Microphone test: how loud the microphone hears one, with the mark from which friends hear one.
 * Nothing is sent; it stops after two minutes, or when the page goes.
 */
@Composable
private fun MicTestRow(inGame: Boolean) {
    val context = LocalContext.current
    remember { SoundDevices.attach(context) } // Sound › Devices: the chosen microphone
    val gate = remember { GuestNative.voiceGate() }
    var testing by remember { mutableStateOf(false) }
    var level by remember { mutableIntStateOf(0) }
    var error by remember { mutableStateOf("") }
    val test = remember {
        MicTest(onLevel = { level = it }, onError = { error = it }, onEnd = { testing = false; level = 0 })
    }
    DisposableEffect(Unit) { onDispose { test.stop() } }
    LaunchedEffect(inGame) { if (inGame) test.stop() }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
        if (granted) { error = ""; testing = true; test.start() } else error = "Android did not allow it."
    }
    GOption(
        "Microphone test",
        when {
            inGame -> "While you play, the stream menu shows how loud you are."
            error.isNotEmpty() -> "The microphone could not be opened: $error"
            testing -> if (level >= gate) "Your friends hear this. Talk as you would while playing." else "Talk: from the mark on, your friends hear you."
            else -> "See how loud your microphone hears you. Nothing is sent."
        },
        enabled = !inGame,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            CtButton(if (testing) "Stop" else "Test", primary = false, enabled = !inGame, padding = Pad, onClick = {
                if (testing) test.stop()
                else if (androidx.core.content.ContextCompat.checkSelfPermission(context, android.Manifest.permission.RECORD_AUDIO) ==
                    android.content.pm.PackageManager.PERMISSION_GRANTED) { error = ""; testing = true; test.start() }
                else ask.launch(android.Manifest.permission.RECORD_AUDIO)
            })
            if (testing) {
                // The level, and the mark from which the others hear you
                Box(Modifier.weight(1f).padding(start = 12.dp).height(10.dp).clip(RoundedCornerShape(999.dp)).background(Ct.raised)) {
                    Box(Modifier.fillMaxWidth(level.coerceIn(0, 100) / 100f).fillMaxHeight().clip(RoundedCornerShape(999.dp))
                        .background(if (level >= gate) Ct.good else Ct.brandFrom))
                    Box(Modifier.fillMaxWidth(gate.coerceIn(1, 100) / 100f).fillMaxHeight()) {
                        Box(Modifier.align(Alignment.CenterEnd).width(2.dp).fillMaxHeight().background(Color.White))
                    }
                }
            }
        }
    }
}

/** The microphone as the voice chat opens it, only to show its level; on a thread of its own. */
private class MicTest(
    private val onLevel: (Int) -> Unit,
    private val onError: (String) -> Unit,
    private val onEnd: () -> Unit,
) {
    private val main = Handler(Looper.getMainLooper())
    @Volatile private var running = false
    /** Each test its own number: one that ended late says nothing about the next. */
    @Volatile private var gen = 0

    fun start() {
        if (running) return
        running = true
        val mine = ++gen
        fun finish(why: String) {
            if (gen != mine) return
            running = false
            main.post {
                if (gen != mine) return@post
                if (why.isNotEmpty()) onError(why)
                onEnd()
            }
        }
        thread(name = "ct-mic-test") {
            val rate = 48000
            val min = AudioRecord.getMinBufferSize(rate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT)
            val record = try {
                @Suppress("MissingPermission")
                AudioRecord(MediaRecorder.AudioSource.VOICE_COMMUNICATION, rate, AudioFormat.CHANNEL_IN_MONO,
                    AudioFormat.ENCODING_PCM_16BIT, maxOf(min, rate / 10 * 2))
            } catch (e: Exception) {
                finish(e.message ?: "Android could not start it.")
                return@thread
            }
            if (record.state != AudioRecord.STATE_INITIALIZED) {
                record.release()
                finish("Android could not start it.")
                return@thread
            }
            val started = SystemClock.uptimeMillis()
            val buf = ShortArray(960)
            var why = ""
            try {
                record.startRecording()
                var shownAt = 0L
                var loudest = 0
                while (running && gen == mine && SystemClock.uptimeMillis() - started < 120_000) {
                    SoundDevices.route(record) // Sound › Devices: the chosen microphone, as the voice chat's
                    val n = record.read(buf, 0, buf.size)
                    if (n < 0) { why = "Android could not read it."; break }
                    if (n == 0) continue
                    loudest = maxOf(loudest, GuestNative.voiceLevel(buf, n))
                    // About twenty times a second is enough for the meter
                    val now = SystemClock.uptimeMillis()
                    if (now - shownAt >= 50) {
                        val l = loudest
                        main.post { if (running && gen == mine) onLevel(l) }
                        shownAt = now
                        loudest = 0
                    }
                }
            } catch (e: Exception) {
                why = e.message ?: "Android could not read it."
            }
            SoundDevices.done(record)
            runCatching { record.stop() }
            record.release()
            finish(why)
        }
    }

    fun stop() {
        running = false
    }
}

/** Speaker test: a chime on the left, then on the right, then on both. */
@Composable
private fun SpeakerTestRow(inGame: Boolean) {
    val context = LocalContext.current
    remember { SoundDevices.attach(context) } // Sound › Devices: the chosen speakers (CtSound)
    val main = remember { Handler(Looper.getMainLooper()) }
    var playingSince by remember { mutableLongStateOf(0L) }
    var step by remember { mutableIntStateOf(0) }
    var error by remember { mutableStateOf("") }
    val sound = remember { mutableStateOf<CtSound?>(null) }
    DisposableEffect(Unit) { onDispose { sound.value?.stop() } }
    LaunchedEffect(playingSince) {
        if (playingSince == 0L) return@LaunchedEffect
        val steps = GuestNative.speakerSteps()
        while (true) {
            val t = SystemClock.uptimeMillis() - playingSince
            step = when { t >= steps[2] -> 2; t >= steps[1] -> 1; else -> 0 }
            if (t >= steps[3]) break
            delay(50)
        }
    }
    GOption(
        "Speaker test",
        when {
            inGame -> "While you play, the game and your friends are the test."
            error.isNotEmpty() -> "The speakers could not be opened: $error"
            playingSince != 0L -> listOf("Playing on the left…", "Playing on the right…", "Playing on both…")[step.coerceIn(0, 2)]
            else -> "A chime on the left, then on the right, then on both."
        },
        enabled = !inGame,
    ) {
        CtButton("Play", primary = false, enabled = !inGame && playingSince == 0L, padding = Pad, onClick = {
            error = ""
            step = 0
            val s = CtSound(GuestNative.SOUND_SPEAKER_TEST)
            sound.value = s
            playingSince = SystemClock.uptimeMillis()
            s.play { ok ->
                main.post {
                    if (sound.value === s) {
                        sound.value = null
                        playingSince = 0L
                        if (!ok) error = "Android did not play it."
                    }
                }
            }
        })
    }
}

/** The webcam: which camera, how large its picture, one's own picture before playing, and the others'. */
@Composable
private fun WebcamOptions(keep: Keep, inGame: Boolean, changed: () -> Unit) {
    val context = LocalContext.current
    val activity = context as? ComponentActivity
    val main = remember { Handler(Looper.getMainLooper()) }
    var facing by remember { mutableStateOf(keep.camFacing) }
    var size by remember { mutableIntStateOf(keep.camSize) }
    var camOn by remember { mutableStateOf(keep.camOnStart) }
    var showCams by remember { mutableStateOf(keep.showCams) }
    var showing by remember { mutableStateOf(false) }
    var picture by remember { mutableStateOf<ImageBitmap?>(null) }
    val cam = remember { mutableStateOf<Webcam?>(null) }

    fun stopPreview() {
        cam.value?.stop()
        cam.value = null
        showing = false
        picture = null
    }

    fun startPreview() {
        val a = activity ?: return
        cam.value?.stop()
        picture = null
        showing = true
        // As the others would get it: the size chosen above, the camera chosen
        val w = Webcam(a, facing, size) { jpeg ->
            val bitmap = runCatching { BitmapFactory.decodeByteArray(jpeg, 0, jpeg.size)?.asImageBitmap() }.getOrNull()
            if (bitmap != null) main.post { if (showing) picture = bitmap }
        }
        cam.value = w
        w.start()
    }

    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { granted -> if (granted) startPreview() }
    DisposableEffect(Unit) { onDispose { cam.value?.stop() } }
    LaunchedEffect(inGame) { if (inGame && showing) stopPreview() }

    GOption("Camera", "") {
        ButtonRow(spacing = 6.dp) {
            listOf("front" to "Front", "back" to "Back").forEach { (f, label) ->
                CtButton(label, primary = facing == f, padding = Pad, onClick = {
                    facing = f
                    keep.camFacing = f
                    changed()
                    if (showing) startPreview()
                })
            }
        }
    }
    GOption("Picture size", listOf("320 × 180, about 0.4 Mbit/s", "480 × 270, about 1 Mbit/s", "640 × 360, about 2.5 Mbit/s")[size.coerceIn(0, 2)]) {
        ButtonRow(spacing = 6.dp) {
            listOf(0 to "Small", 1 to "Medium", 2 to "Large").forEach { (s, label) ->
                CtButton(label, primary = size == s, padding = Pad, onClick = {
                    size = s
                    keep.camSize = s
                    changed()
                    if (showing) startPreview()
                })
            }
        }
    }
    GOption(
        "Your picture",
        when {
            inGame -> "While you play, the stream menu shows it."
            showing -> "As your friends see it, at the size chosen above."
            else -> "See your webcam before you play. Nothing is sent."
        },
        enabled = !inGame && activity != null,
    ) {
        CtButton(if (showing) "Hide" else "Show", primary = false, enabled = !inGame && activity != null, padding = Pad, onClick = {
            if (showing) stopPreview()
            else if (androidx.core.content.ContextCompat.checkSelfPermission(context, android.Manifest.permission.CAMERA) ==
                android.content.pm.PackageManager.PERMISSION_GRANTED) startPreview()
            else ask.launch(android.Manifest.permission.CAMERA)
        })
    }
    if (showing) {
        // Rounded like the webcam tiles in a session; mirrored as in a mirror for the front camera
        Box(
            Modifier.padding(top = 4.dp, bottom = 6.dp).widthIn(max = 360.dp).fillMaxWidth().aspectRatio(16f / 9f)
                .clip(RoundedCornerShape(12.dp)).background(Ct.field).border(1.dp, Ct.lineStrong, RoundedCornerShape(12.dp)),
            contentAlignment = Alignment.Center,
        ) {
            val p = picture
            if (p != null)
                Image(p, contentDescription = "Your webcam", contentScale = ContentScale.Fit,
                    modifier = Modifier.fillMaxSize().graphicsLayer { if (facing != "back") scaleX = -1f })
            else
                Text("Starting the camera…", style = MaterialTheme.typography.bodySmall)
        }
    }
    GOption("On when a session starts", "While you play, the stream menu switches it on and off.") {
        GSwitch(camOn) { camOn = it; keep.camOnStart = it }
    }
    GOption("Show the other players' webcams", "") {
        GSwitch(showCams) { showCams = it; keep.showCams = it; changed() }
    }
}

// ---------------------------------------------------------------- buttons held together

/**
 * Buttons held together (the stream menu's, the D-pad's switch): their caps joined by "+", and
 * Change… for four lists of buttons, as the desktop's rows. `title` empty: the caps under the row before.
 */
@Composable
private fun ButtonsHeld(title: String, text: String, enabled: Boolean, buttons: List<Int>, onButtons: (List<Int>) -> Unit) {
    var chosen by remember { mutableStateOf(buttons) }
    var changing by remember { mutableStateOf(false) }
    val caps = chosen.filter { it in 1..16 }
    val row: @Composable () -> Unit = {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Row(Modifier.weight(1f, fill = false), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                caps.forEachIndexed { i, b ->
                    if (i > 0) Text("+", style = MaterialTheme.typography.bodySmall)
                    Keycap(GuestNative.BUTTON_CAPS[b])
                }
                if (caps.isEmpty()) Text("No buttons", style = MaterialTheme.typography.bodyMedium, color = Ct.textDim)
            }
            CtButton(if (changing) "Done" else "Change…", primary = false, enabled = enabled, onClick = { changing = !changing },
                padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp), modifier = Modifier.padding(start = 10.dp))
        }
    }
    if (title.isEmpty()) Box(Modifier.padding(top = 2.dp, bottom = 6.dp).alpha(if (enabled) 1f else 0.5f)) { row() }
    else GOption(title, text, enabled = enabled) { row() }
    if (changing && enabled) {
        GOption("Buttons", "Up to four, held together.") {
            ButtonRow(spacing = 8.dp) {
                (0 until 4).forEach { i ->
                    ButtonPicker(chosen.getOrElse(i) { 0 }) { pick ->
                        val next = (chosen + List(4) { 0 }).take(4).toMutableList().also { it[i] = pick }
                        chosen = next
                        onButtons(next)
                    }
                }
            }
        }
    }
}

/** One of the desktop's button lists (None, Cross … PS). */
@Composable
private fun ButtonPicker(value: Int, onPick: (Int) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        CtButton(GuestNative.BUTTON_NAMES.getOrElse(value) { "None" } + "  ▾", primary = false, onClick = { open = true },
            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            GuestNative.BUTTON_NAMES.forEachIndexed { i, name ->
                DropdownMenuItem(text = { Text(name, fontWeight = if (i == value) FontWeight.Bold else FontWeight.Normal) },
                    onClick = { open = false; onPick(i) })
            }
        }
    }
}

/** A button's cap, as the desktop's Keycap. */
@Composable
private fun Keycap(text: String) {
    Box(
        Modifier.clip(RoundedCornerShape(7.dp)).background(Ct.raised).border(1.dp, Ct.lineStrong, RoundedCornerShape(7.dp))
            .padding(horizontal = 8.dp, vertical = 3.dp),
    ) {
        Text(text, style = MaterialTheme.typography.labelMedium, color = Ct.text, fontWeight = FontWeight.Bold)
    }
}

// ---------------------------------------------------------------- the look of Settings (its own helpers, under other names)

private val Pad = PaddingValues(horizontal = 14.dp, vertical = 8.dp)

/** Several groups in one place of the settings' list, spaced as its items. */
@Composable
private fun GColumn(content: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(14.dp)) {
        content()
    }
}

@Composable
private fun GGroup(title: String, note: String = "", content: @Composable () -> Unit) {
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        if (note.isEmpty()) SectionTitle(title)
        else SectionTitle(title) { Text(note, style = MaterialTheme.typography.bodySmall) }
        CtCard { content() }
    }
}

/** One option: a clear title, a line that explains it, and its control. */
@Composable
private fun GOption(title: String, text: String, enabled: Boolean = true, control: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp).alpha(if (enabled) 1f else 0.5f)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                Text(title, style = MaterialTheme.typography.titleSmall)
                if (text.isNotEmpty()) Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
            }
        }
        Box(Modifier.padding(top = 8.dp)) { control() }
    }
}

@Composable
private fun GSwitch(checked: Boolean, enabled: Boolean = true, onChange: (Boolean) -> Unit) {
    Switch(
        checked = checked, enabled = enabled, onCheckedChange = onChange,
        colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
    )
}

@Composable
private fun GNote(text: String) {
    Text(text, style = MaterialTheme.typography.bodySmall, color = Ct.headingSoft, modifier = Modifier.padding(top = 8.dp))
}
