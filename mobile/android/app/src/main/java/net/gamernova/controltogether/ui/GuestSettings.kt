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
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.delay
import net.gamernova.controltogether.Clips
import net.gamernova.controltogether.CtSound
import net.gamernova.controltogether.GuestNative
import net.gamernova.controltogether.HidKeys
import net.gamernova.controltogether.KeysWeb
import net.gamernova.controltogether.Options
import net.gamernova.controltogether.Pads
import net.gamernova.controltogether.PlaySettings
import net.gamernova.controltogether.SoundDevices
import net.gamernova.controltogether.Streamer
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

// ---------------------------------------------------------------- Controllers

/** Controllers › Connected now: teaching a controller its buttons (lit for a controller the app does not know: `otherPad`). */
@Composable
fun GuestControllerOptions(inGame: Boolean, otherPad: Boolean) {
    val actions = LocalGuestActions.current
    val canTeach = !inGame && actions != null && actions.pads.canTeach()
    SRow(
        "Teach a controller its buttons",
        if (inGame) "Outside a session, under Settings › Controllers."
        else "For a controller whose buttons mix up: you show it which button is which. Reset gives it back the buttons it came with.",
        "teach map remap buttons mixed up wrong layout reset", enabled = canTeach,
    ) {
        CtButton("Teach…", primary = otherPad && canTeach, enabled = canTeach, onClick = { actions?.onTeach?.invoke() }, padding = SmallPad)
        // As the desktop's: press a button of the controller that gets its own buttons back
        CtButton("Reset…", primary = false, enabled = canTeach, onClick = { actions?.onReset?.invoke() }, padding = SmallPad)
    }
}

/** Controllers › Buttons: in the background, and by position. */
@Composable
fun ButtonsGroup() {
    var background by remember { mutableStateOf(PlaySettings.background) }
    var byPosition by remember { mutableStateOf(PlaySettings.byPosition) }
    SGroup("Buttons") {
        // Android gives a controller's buttons only to the app in front: what goes on is a DualSense on the app's cable
        SToggle(
            "Also when another window is in front",
            "Keeps reading the controller in the background. On Android only a DualSense on the app's cable goes on: " +
                "other controllers reach only the app in front. Off, nothing is pressed meanwhile.",
            background, keywords = "background focus window front",
        ) { background = it; PlaySettings.background = it }
        SToggle("Buttons by position", "By where they sit, not their label: for Nintendo-style layouts.", byPosition,
            keywords = "nintendo layout swap a b x y position") { byPosition = it; PlaySettings.byPosition = it }
    }
}

/** Controllers › Touchpad from the D-pad, for controllers without one. */
@Composable
fun TouchpadGroup() {
    var on by remember { mutableStateOf(PlaySettings.dpadTouch) }
    var step by remember { mutableIntStateOf(PlaySettings.dpadStep) }
    SGroup("Touchpad from the D-pad", note = "for controllers without one") {
        SToggle("Swipe with the D-pad", "Switch the D-pad to swiping on the touchpad.", on, keywords = "touchpad swipe dpad xbox") {
            on = it; PlaySettings.dpadTouch = it
        }
        SSlider("Swipe step", "How far one press moves.", step.toFloat(), 1f..1079f, 1f,
            java.math.BigDecimal(step).movePointLeft(2).stripTrailingZeros().toPlainString() + " mm", enabled = on, valueWidth = 72.dp,
            keywords = "touchpad swipe distance", onDone = { PlaySettings.dpadStep = step }) { step = it.toInt().coerceIn(1, 1079) }
        ButtonsHeld(
            title = "Switch between D-pad and touchpad", text = "Hold these together.", enabled = on,
            buttons = PlaySettings.dpadButtons, onButtons = { PlaySettings.dpadButtons = it },
        )
    }
}

/** Keyboard & mouse: its page (web/keys.html) with each button's key, walking and aiming with the mouse. */
@Composable
fun KeysGroup() {
    val actions = LocalGuestActions.current
    SGroup("Keys and mouse") {
        SRow(
            "Keyboard & mouse",
            "Each button's key, walking with the keys and aiming with the mouse, the mouse as the touchpad: on a page of their own, as the desktop's.",
            "keyboard mouse keys bindings wasd aim sensitivity",
        ) {
            CtButton("Open…", primary = false, enabled = actions != null, onClick = { actions?.onKeys?.invoke() }, padding = SmallPad, icon = "keyboard")
        }
    }
}

// ---------------------------------------------------------------- Sound

/** Sound & Wi-Fi › Game sound's Sound buffer: the game's sound waits for this much first (the desktop's 10..100 ms). */
@Composable
fun SoundBufferRow() {
    var ms by remember { mutableIntStateOf(PlaySettings.soundBufferMs) }
    SSlider("Sound buffer", "Larger is smoother on a weak line, smaller has less delay.", (ms / 10).toFloat(), 1f..10f, 1f, "$ms ms",
        keywords = "audio buffer size latency delay crackling", width = 210.dp, textMinimum = 140.dp,
        onDone = { PlaySettings.soundBufferMs = ms }) { ms = Math.round(it).coerceIn(1, 10) * 10 }
}

// ---------------------------------------------------------------- General: When a session ends, While streaming

/**
 * General › When a session ends and While streaming, as the desktop's General page: one's own
 * console's end and a guest's leaving alike (MainActivity asks the question: SessionDialogs.kt).
 */
@Composable
fun SessionGroups() {
    val context = LocalContext.current
    var closing by remember { mutableIntStateOf(PlaySettings.closing) }
    var locked by remember { mutableIntStateOf(PlaySettings.whenLocked) }
    var reconnect by remember { mutableStateOf(PlaySettings.reconnect) }
    SGroup("When a session ends") {
        val closes = listOf(PlaySettings.CLOSE_ASK, PlaySettings.CLOSE_REST, PlaySettings.CLOSE_LEAVE_ON)
        SChoice("Closing the stream", "What happens to the console when you leave.", listOf("Ask me", "Rest mode", "Leave it on"),
            closes.indexOf(closing).coerceAtLeast(0), keywords = "rest mode standby quit leave close console") {
            closing = closes[it]; PlaySettings.closing = closing
        }
        // A phone or tablet sleeps when its screen goes off: the closest to a computer's sleep
        val sleeps = listOf(PlaySettings.CLOSE_REST, PlaySettings.CLOSE_LEAVE_ON)
        SChoice("When this device sleeps", "What happens to the console then: when the screen goes off or the device locks while you play on your own console.",
            listOf("Rest mode", "Leave it on"), sleeps.indexOf(locked).coerceAtLeast(0), keywords = "sleep lock screen off rest") {
            locked = sleeps[it]; PlaySettings.whenLocked = locked
        }
        SToggle("Reconnect by itself", "Gets a lost connection back without asking: to the console, or as a guest to the host.", reconnect,
            keywords = "reconnect automatic lost connection rejoin") { reconnect = it; PlaySettings.reconnect = it }
    }
    var picture by remember { mutableStateOf(!PlaySettings.noPicture) }
    var sound by remember { mutableStateOf(!PlaySettings.noSound) }
    var menuOn by remember { mutableStateOf(PlaySettings.menuCombo) }
    val options = remember { Options(context) }
    SGroup("While streaming") {
        SRow(
            "On this device",
            "Both off when you play on the TV and only use this device for your controller, with your own console or game computer. " +
                "Friends who join still get both. Sharing has the same as “I play on the TV”.",
            "picture sound controller only tv",
        ) {
            // The desktop's chips: lit while on
            Chip("Picture", picture) { picture = !picture; PlaySettings.noPicture = !picture }
            Chip("Sound", sound) { sound = !sound; PlaySettings.noSound = !sound }
        }
        SToggle("Streamer mode", "Hides addresses, invites and console IDs while your screen is on a stream.", Streamer.on,
            keywords = "streamer privacy hide invite address obs twitch") { options.streamerMode = it }
        SToggle("Clips", "Keeps the last moments in memory while you play. Save clip in the stream menu, or Create held and R3 make a " +
            "clip of them. Nothing leaves this device.", Clips.wanted,
            keywords = "clip replay record recording video last seconds save highlight") { Clips.want(it) }
        SChoice("Clip length", "How far back a clip reaches. A minute takes about 110 MB of memory while you play; at a PS5’s best quality a clip can come out shorter.",
            Clips.LENGTHS.map { if (it < 60) "$it s" else "${it / 60} min" }, Clips.LENGTHS.indexOf(Clips.seconds), enabled = Clips.wanted, sub = true,
            keywords = "clip replay seconds minutes duration memory ram") { Clips.length(Clips.LENGTHS[it]) }
        ClipKeyRow()
        SToggle("Stream menu on the controller", "Hold these buttons together. On the keyboard it is always Ctrl+O.", menuOn,
            keywords = "menu combo buttons controller open") { menuOn = it; PlaySettings.menuCombo = it }
        ButtonsHeld(title = "Buttons", text = "Held together, they open the stream menu.", enabled = menuOn, sub = true,
            buttons = PlaySettings.menuButtons, onButtons = { PlaySettings.menuButtons = it })
    }
}

/** "Clip key" (the desktop's KeyButton.qml): press it, then the key. Only where a keyboard is there. */
@Composable
private fun ClipKeyRow() {
    val there = remember { HidKeys.keyboardThere() }
    if (!there) return
    var waiting by remember { mutableStateOf(false) }
    var hint by remember { mutableStateOf("") }
    DisposableEffect(waiting) {
        if (waiting) Clips.choosing = take@{ e ->
            val code = e.keyCode
            val key = HidKeys.shortcut(e)
            // A remote's and a controller's keys still move around
            if (key == 0 && !HidKeys.isKeyboard(e.device)) return@take false
            if (e.action != android.view.KeyEvent.ACTION_DOWN || e.repeatCount > 0 || android.view.KeyEvent.isModifierKey(code)) return@take true
            val use = HidKeys.shortcutUse(key)
            when {
                code == android.view.KeyEvent.KEYCODE_ESCAPE || code == android.view.KeyEvent.KEYCODE_BACK -> waiting = false
                code == android.view.KeyEvent.KEYCODE_DEL || code == android.view.KeyEvent.KEYCODE_FORWARD_DEL -> { waiting = false; Clips.useKey(0) }
                key == 0 -> hint = "That one cannot be it: Ctrl or Alt with a letter or a digit, or F1 to F24."
                use.isNotEmpty() -> hint = "${HidKeys.shortcutText(key)} is for $use already. Press another one."
                else -> { waiting = false; Clips.useKey(key) }
            }
            true
        }
        onDispose { Clips.choosing = null }
    }
    SRow("Clip key", when {
        waiting -> hint
        Clips.key == 0 -> "None: the stream menu, or Create held and R3."
        else -> "While you play, on a keyboard or a macro pad at this device."
    }, "clip hotkey shortcut key keyboard stream deck save", Clips.wanted, sub = true) {
        CtButton(if (waiting) "Press the key…" else HidKeys.shortcutText(Clips.key).ifEmpty { "None" }, primary = false, onClick = {
            waiting = !waiting
            hint = "Press it now. Escape keeps the one you have, Delete leaves none."
        }, padding = SmallPad)
    }
}

/** A chip that is on or off (the desktop's ChipToggle): lit with a tick while on. */
@Composable
private fun Chip(label: String, on: Boolean, onClick: () -> Unit) {
    CtButton(label, primary = on, onClick = onClick, padding = SmallPad, icon = if (on) "check" else null)
}

// ---------------------------------------------------------------- Voice & webcam

/**
 * Voice & webcam as the desktop's page of that name (Voice chat, Music, Chat, Webcam, When others go
 * live). The tests (microphone, speakers, one's webcam) only outside a session: in one, the stream
 * menu shows them.
 */
@Composable
fun VoiceGroups() {
    val env = LocalSettingsEnv.current ?: return
    val keep = env.keep
    val inGame = env.inGame
    val actions = LocalGuestActions.current
    val changed = { actions?.onChanged?.invoke(); Unit }
    var voice by remember { mutableStateOf(keep.voiceOn) }
    var startMuted by remember { mutableStateOf(keep.voiceStartMuted) }
    var voices by remember { mutableIntStateOf(keep.voiceVolume) }
    SGroup("Voice chat") {
        SToggle("Take part in the voice chat", "The app asks for your microphone when you join.", voice, keywords = "voice chat microphone talk") {
            voice = it; keep.voiceOn = it
        }
        SToggle("Start with my microphone muted", "While you play, the stream menu mutes and unmutes you.", startMuted, enabled = voice,
            keywords = "mute microphone start") { startMuted = it; keep.voiceStartMuted = it }
        SSlider("Volume of the others", "Everyone in the voice chat.", voices.toFloat(), 0f..100f, 5f, if (voices == 0) "Off" else "$voices %",
            enabled = voice, keywords = "voice loudness players friends", width = 210.dp, textMinimum = 140.dp) {
            voices = it.toInt(); keep.voiceVolume = voices; env.onVolumes()
        }
        MicTestRow(inGame)
        SpeakerTestRow(inGame)
        SNote("Use headphones. If a friend hears themselves, their voice is coming out of your speakers into your microphone.")
    }
    var music by remember { mutableIntStateOf(keep.musicVolume) }
    var duck by remember { mutableStateOf(keep.musicDuck) }
    SGroup("Music") {
        SSlider("Music volume", "When the host shares music with the room.", music.toFloat(), 0f..100f, 5f, if (music == 0) "Off" else "$music %",
            keywords = "music loudness room host song", width = 210.dp, textMinimum = 140.dp) {
            music = it.toInt(); keep.musicVolume = music; env.onVolumes()
        }
        SToggle("Lower the music while someone talks", "So you always hear your friends.", duck, keywords = "duck music voice lower") {
            duck = it; keep.musicDuck = it; changed()
        }
    }
    var previews by remember { mutableStateOf(keep.linkPreviews) }
    SGroup("Chat") {
        SToggle("Preview links I post", "In sessions. Your app opens the link once to make the preview; the others never open it.", previews,
            keywords = "link preview chat url") { previews = it; keep.linkPreviews = it; env.onVolumes() }
    }
    SGroup("Webcam") { WebcamOptions(keep, inGame, changed) }
    var noStreams by remember { mutableStateOf(keep.noStreams) }
    SGroup("When others go live") {
        SToggle(
            "Leave me out of their streams",
            "Your voice, webcam and name stay out of what the other players stream with the app or its OBS overlay. A recording of the app's window or of their computer's sound still has them. Players with an older version of the app do not know this yet.",
            noStreams, keywords = "privacy stream twitch live leave out",
        ) { noStreams = it; keep.noStreams = it; changed() }
    }
}

/** Keyboard & mouse (web/keys.html), filling the screen over whatever is open. */
@Composable
fun KeysScreen(web: KeysWeb, onClose: () -> Unit) {
    BackHandler { onClose() }
    Box(Modifier.fillMaxSize().background(Ct.ground).systemBarsPadding().remoteLayer("Keyboard & mouse")) {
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
    SRow(
        "Microphone test",
        when {
            inGame -> "While you play, the stream menu shows how loud you are."
            error.isNotEmpty() -> "The microphone could not be opened: $error"
            testing -> if (level >= gate) "Your friends hear this. Talk as you would while playing." else "Talk: from the mark on, your friends hear you."
            else -> "See how loud your microphone hears you. Nothing is sent."
        },
        "microphone test level loud quiet", enabled = !inGame, textMinimum = 180.dp,
    ) {
        if (testing) {
            // The level, and the mark from which the others hear you
            Box(Modifier.width(140.dp).height(10.dp).clip(RoundedCornerShape(999.dp)).background(Ct.raised)) {
                Box(Modifier.fillMaxWidth(level.coerceIn(0, 100) / 100f).fillMaxHeight().clip(RoundedCornerShape(999.dp))
                    .background(if (level >= gate) Ct.good else Ct.brandFrom))
                Box(Modifier.fillMaxWidth(gate.coerceIn(1, 100) / 100f).fillMaxHeight()) {
                    Box(Modifier.align(Alignment.CenterEnd).width(2.dp).fillMaxHeight().background(Color.White))
                }
            }
        }
        CtButton(if (testing) "Stop" else "Test", primary = false, enabled = !inGame, padding = SmallPad, onClick = {
            if (testing) test.stop()
            else if (androidx.core.content.ContextCompat.checkSelfPermission(context, android.Manifest.permission.RECORD_AUDIO) ==
                android.content.pm.PackageManager.PERMISSION_GRANTED) { error = ""; testing = true; test.start() }
            else ask.launch(android.Manifest.permission.RECORD_AUDIO)
        })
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
    SRow(
        "Speaker test",
        when {
            inGame -> "While you play, the game and your friends are the test."
            error.isNotEmpty() -> "The speakers could not be opened: $error"
            playingSince != 0L -> listOf("Playing on the left…", "Playing on the right…", "Playing on both…")[step.coerceIn(0, 2)]
            else -> "A chime on the left, then on the right, then on both."
        },
        "speaker headphones test left right stereo", enabled = !inGame,
    ) {
        CtButton("Play", primary = false, enabled = !inGame && playingSince == 0L, padding = SmallPad, icon = "speaker", onClick = {
            error = ""
            step = 0
            val s = CtSound(context, GuestNative.SOUND_SPEAKER_TEST)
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
private fun WebcamOptions(keep: net.gamernova.controltogether.Keep, inGame: Boolean, changed: () -> Unit) {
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

    val facings = listOf("front", "back")
    SChoice("Camera", "The one on the side of the screen, or the one on the back.", listOf("Front", "Back"), facings.indexOf(facing).coerceAtLeast(0),
        keywords = "camera front back selfie") {
        facing = facings[it]
        keep.camFacing = facing
        changed()
        if (showing) startPreview()
    }
    SChoice("Picture size", listOf("320 × 180, about 0.4 Mbit/s", "480 × 270, about 1 Mbit/s", "640 × 360, about 2.5 Mbit/s")[size.coerceIn(0, 2)],
        listOf("Small", "Medium", "Large"), size.coerceIn(0, 2), keywords = "webcam resolution size bitrate") {
        size = it
        keep.camSize = it
        changed()
        if (showing) startPreview()
    }
    SRow(
        "Your picture",
        when {
            inGame -> "While you play, the stream menu shows it."
            showing -> "As your friends see it, at the size chosen above."
            else -> "See your webcam before you play. Nothing is sent."
        },
        "webcam preview test camera", enabled = !inGame && activity != null,
    ) {
        CtButton(if (showing) "Hide" else "Show", primary = false, enabled = !inGame && activity != null, padding = SmallPad, icon = "camera", onClick = {
            if (showing) stopPreview()
            else if (androidx.core.content.ContextCompat.checkSelfPermission(context, android.Manifest.permission.CAMERA) ==
                android.content.pm.PackageManager.PERMISSION_GRANTED) startPreview()
            else ask.launch(android.Manifest.permission.CAMERA)
        })
    }
    if (showing) SBlock {
        // Rounded like the webcam tiles in a session; mirrored as in a mirror for the front camera
        Box(
            Modifier.widthIn(max = 360.dp).fillMaxWidth().aspectRatio(16f / 9f)
                .clip(RoundedCornerShape(12.dp)).background(Ct.field).border(1.dp, Ct.lineStrong, RoundedCornerShape(12.dp)),
            contentAlignment = Alignment.Center,
        ) {
            val p = picture
            if (p != null)
                Image(p, contentDescription = "Your webcam", contentScale = ContentScale.Fit,
                    modifier = Modifier.fillMaxSize().graphicsLayer { if (facing != "back") scaleX = -1f })
            else
                Text("Starting the camera…", color = Ct.textDim, fontSize = 12.sp, fontFamily = Jakarta)
        }
    }
    SToggle("On when a session starts", "While you play, the stream menu switches it on and off.", camOn, keywords = "webcam start automatic") {
        camOn = it; keep.camOnStart = it
    }
    SToggle("Show the other players' webcams", "Their tiles over the game and in the players panel.", showCams, keywords = "webcams others tiles hide") {
        showCams = it; keep.showCams = it; changed()
    }
}

// ---------------------------------------------------------------- buttons held together

@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
/**
 * Buttons held together (the stream menu's, the D-pad's switch): their caps joined by "+", and
 * Change… for four lists of buttons, as the desktop's rows.
 */
@Composable
private fun ButtonsHeld(title: String, text: String, enabled: Boolean, buttons: List<Int>, onButtons: (List<Int>) -> Unit, sub: Boolean = false) {
    var chosen by remember { mutableStateOf(buttons) }
    var changing by remember { mutableStateOf(false) }
    val caps = chosen.filter { it in 1..16 }
    SRow(title, text, "buttons combo hold together", enabled = enabled, sub = sub, textMinimum = 160.dp) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
            caps.forEachIndexed { i, b ->
                if (i > 0) Text("+", color = Ct.textDim, fontSize = 12.sp, fontFamily = Jakarta)
                Keycap(GuestNative.BUTTON_CAPS[b])
            }
            if (caps.isEmpty()) Text("No buttons", color = Ct.textDim, fontSize = 14.sp, fontFamily = Jakarta)
        }
        CtButton(if (changing) "Done" else "Change…", primary = false, enabled = enabled, onClick = { changing = !changing }, padding = SmallPad)
    }
    if (changing && enabled) {
        SRow("Buttons", "Up to four, held together.", sub = true, find = false) {
            androidx.compose.foundation.layout.FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                (0 until 4).forEach { i ->
                    val value = chosen.getOrElse(i) { 0 }
                    CtDropdown(GuestNative.BUTTON_NAMES.getOrElse(value) { "None" }, GuestNative.BUTTON_NAMES.mapIndexed { k, n -> k to n }, value,
                        onPick = { pick ->
                            val next = (chosen + List(4) { 0 }).take(4).toMutableList().also { it[i] = pick }
                            chosen = next
                            onButtons(next)
                        })
                }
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
        Text(text, color = Ct.text, fontSize = 12.sp, fontWeight = FontWeight.Bold, fontFamily = Jakarta)
    }
}
