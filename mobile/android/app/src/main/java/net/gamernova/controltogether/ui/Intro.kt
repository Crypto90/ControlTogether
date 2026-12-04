// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Context
import android.media.MediaPlayer
import android.net.Uri
import android.widget.VideoView
import androidx.activity.compose.BackHandler
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.delay
import net.gamernova.controltogether.R

/** The film's chapters, as the desktop's (IntroFilm.qml): where each starts (ms) and what it is called. */
private val CHAPTERS = listOf(
    0 to "Welcome", 4_800 to "Play together", 12_000 to "What you share", 19_200 to "Invite friends",
    26_400 to "Who plays", 33_600 to "Talk and see", 40_800 to "Streaming", 48_000 to "Get started",
)
/** Where the film's last chapter ends (IntroFilm.qml: the end's start and 2.6 s), and where its doors are there. */
private const val FILM_END = 50_600
private const val DOORS = 48_500

/**
 * Whether the intro film was ever seen (or skipped): until then How it works on the start page has the
 * desktop's cyan dot. Read once from the settings, set as the film closes.
 */
object IntroSeen {
    private var known by mutableStateOf<Boolean?>(null)

    fun seen(context: Context): Boolean = known ?: (context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
        .getString("intro", null).let { it == "seen" || (it == null && context.getSharedPreferences("controltogether", Context.MODE_PRIVATE).let { p -> p.contains("name") || p.contains("recent") }) })
        .also { known = it }

    fun mark() { known = true }
}

/**
 * The intro film, as the desktop app's (gui/src/qml/intro, IntroPlayer.qml): what the app is for and
 * how it works, at the first start of a new installation and from "How it works" on the start page.
 * Rendered from the desktop's own film for the apps (scripts/intro, mobile=1): upright on a phone held
 * upright, wide everywhere else. As the desktop's player: Skip (Close at the end) and the sound at the
 * top, the chapters under the film (a tap goes there) with Pause beside them, a tap on the film pauses;
 * at its end the doors of the film are pressed where they are drawn: Host a game, Join a friend, Watch
 * again.
 *
 * The remote and the controller: OK or A pauses and plays, Left and Right (L1, R1) go a chapter back and
 * on, Up reaches the sound and Skip, Y switches the sound, Back or B leaves; at the end the doors.
 */
@Composable
fun IntroScreen(onDone: (door: String) -> Unit) {
    val context = LocalContext.current
    val prefs = remember { context.getSharedPreferences("controltogether", Context.MODE_PRIVATE) }
    fun leave(door: String) {
        IntroSeen.mark()
        onDone(door)
    }
    BackHandler { leave("skip") }
    val config = LocalConfiguration.current
    // Chosen once: turning the phone midway keeps the film it started with
    val tall = remember { config.screenHeightDp > config.screenWidthDp }
    var view by remember { mutableStateOf<VideoView?>(null) }
    var media by remember { mutableStateOf<MediaPlayer?>(null) }
    var at by remember { mutableIntStateOf(0) }
    var playing by remember { mutableStateOf(true) }
    var muted by remember { mutableStateOf(prefs.getBoolean("intro_muted", false)) }
    var round by remember { mutableIntStateOf(0) }
    val atEnd = at >= DOORS
    // Where the film is, for the chapters (a little more often than a frame of it)
    LaunchedEffect(view, round) {
        while (true) {
            val v = view
            if (v != null) at = runCatching { v.currentPosition }.getOrDefault(at)
            delay(80)
        }
    }
    LaunchedEffect(muted, media) {
        runCatching { media?.setVolume(if (muted) 0f else 1f, if (muted) 0f else 1f) }
        prefs.edit().putBoolean("intro_muted", muted).apply()
    }
    DisposableEffect(Unit) { onDispose { view?.stopPlayback() } }
    fun toggle() {
        val v = view ?: return
        if (atEnd) return
        if (v.isPlaying) { v.pause(); playing = false } else { v.start(); playing = true }
    }
    fun seek(ms: Int) {
        val v = view ?: return
        v.seekTo(ms.coerceIn(0, FILM_END))
        at = ms
        if (playing && !v.isPlaying) v.start()
    }
    val chapter = CHAPTERS.indexOfLast { at >= it.first }.coerceAtLeast(0)
    fun step(forward: Boolean) {
        if (forward) { if (chapter < CHAPTERS.size - 1) seek(CHAPTERS[chapter + 1].first); return }
        seek(if (at - CHAPTERS[chapter].first > 1500 || chapter == 0) CHAPTERS[chapter].first else CHAPTERS[chapter - 1].first)
    }
    // The remote: on the film itself while it plays (OK pauses), on the first door once they come
    val moves = remoteMoves()
    val filmFocus = remember { FocusRequester() }
    val skip = remember { FocusRequester() }
    val pause = remember { FocusRequester() }
    val firstDoor = remember { FocusRequester() }
    // The film has the keys from the start (a focusable takes the focus with a finger too, without a ring): the remote's
    // first OK already pauses, a keyboard's Space too
    LaunchedEffect(moves) { withFrameNanos { }; if (!atEnd) runCatching { filmFocus.requestFocus() } }
    LaunchedEffect(atEnd, moves) {
        if (!atEnd || !moves) return@LaunchedEffect
        withFrameNanos { }
        runCatching { firstDoor.requestFocus() }
    }
    Box(
        Modifier.fillMaxSize().background(Ct.ground).remoteLayer("the intro")
            .onPreviewKeyEvent { e ->
                // The controller's and the keyboard's own keys, wherever the focus is: Y and M the sound, Space pauses
                if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
                when (e.key) {
                    Key.ButtonY, Key.M -> { muted = !muted; true }
                    Key.Spacebar, Key.MediaPlayPause -> { toggle(); true }
                    Key.ButtonL1, Key.PageUp, Key.MediaPrevious -> { if (!atEnd) step(false); true }
                    Key.ButtonR1, Key.PageDown, Key.MediaNext -> { if (!atEnd) step(true); true }
                    else -> false
                }
            },
        contentAlignment = Alignment.Center,
    ) {
        Box(Modifier.aspectRatio(if (tall) 9f / 16f else 16f / 9f)) {
            AndroidView(
                factory = { context ->
                    VideoView(context).apply {
                        // The remote stays on the app's buttons, never on the film's view
                        isFocusable = false
                        isFocusableInTouchMode = false
                        setVideoURI(Uri.parse("android.resource://${context.packageName}/${if (tall) R.raw.intro_tall else R.raw.intro_wide}"))
                        setOnPreparedListener { mp ->
                            mp.isLooping = false
                            media = mp
                            if (muted) mp.setVolume(0f, 0f)
                            start()
                        }
                        setOnCompletionListener { playing = false }
                        // A device that cannot play it: straight on to the app
                        setOnErrorListener { _, _, _ -> leave("skip"); true }
                        view = this
                    }
                },
                modifier = Modifier.fillMaxSize(),
            )
            // The film itself: a tap (or OK) pauses and plays, as in every player; Left and Right go through the chapters
            Box(
                Modifier.fillMaxSize()
                    .pointerInput(atEnd) { if (!atEnd) detectTapGestures { toggle() } }
                    .focusRequester(filmFocus)
                    .focusProperties { canFocus = !atEnd }
                    .onPreviewKeyEvent { e ->
                        if (atEnd) return@onPreviewKeyEvent false
                        val ok = e.key == Key.DirectionCenter || e.key == Key.Enter || e.key == Key.NumPadEnter || e.key == Key.ButtonA
                        val side = e.key == Key.DirectionLeft || e.key == Key.DirectionRight
                        // Up to the sound and Skip, down to Pause and the chapters
                        if (e.key == Key.DirectionUp || e.key == Key.DirectionDown) {
                            if (e.type == KeyEventType.KeyDown) runCatching { (if (e.key == Key.DirectionUp) skip else pause).requestFocus() }
                            return@onPreviewKeyEvent true
                        }
                        if (!ok && !side) return@onPreviewKeyEvent false
                        if (e.type == KeyEventType.KeyUp) {
                            if (ok) toggle() else step(e.key == Key.DirectionRight)
                        }
                        true
                    }
                    .focusable()
                    .semantics { contentDescription = "The intro film" },
            )
            if (atEnd) BoxWithConstraints(Modifier.fillMaxSize()) {
                val w = maxWidth
                val h = maxHeight
                // Where the film draws its doors, as parts of the picture (IntroFilm.qml at its end)
                val doors = if (tall) listOf(
                    Triple("host", floatArrayOf(0.217f, 0.365f, 0.782f, 0.508f), "Host a game"),
                    Triple("join", floatArrayOf(0.217f, 0.521f, 0.782f, 0.664f), "Join a friend"),
                    Triple("again", floatArrayOf(0.404f, 0.693f, 0.596f, 0.722f), "Watch again"),
                ) else listOf(
                    Triple("host", floatArrayOf(0.245f, 0.542f, 0.489f, 0.736f), "Host a game"),
                    Triple("join", floatArrayOf(0.510f, 0.542f, 0.755f, 0.736f), "Join a friend"),
                    Triple("again", floatArrayOf(0.446f, 0.782f, 0.554f, 0.833f), "Watch again"),
                )
                doors.forEachIndexed { i, (door, r, label) ->
                    Door(
                        label,
                        Modifier.offset(w * r[0], h * r[1]).size(w * (r[2] - r[0]), h * (r[3] - r[1]))
                            .then(if (i == 0) Modifier.focusRequester(firstDoor) else Modifier),
                    ) {
                        if (door == "again") {
                            view?.let { it.seekTo(0); it.start() }
                            at = 0
                            playing = true
                            round++
                        } else leave(door)
                    }
                }
            }
        }
        // Paused: says so in the middle
        if (!playing && !atEnd)
            Row(
                Modifier.clip(RoundedCornerShape(28.dp)).background(Color(0.05f, 0.04f, 0.12f, 0.82f))
                    .border(1.dp, Color.White.copy(alpha = 0.16f), RoundedCornerShape(28.dp)).height(56.dp).padding(horizontal = 22.dp),
                verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                PauseBars(Ct.text, 5.dp, 18.dp)
                Text("Paused", color = Ct.text, fontFamily = Jakarta, fontSize = 16.sp, fontWeight = FontWeight.ExtraBold)
            }
        // The way out, and the sound: at the top right
        Row(
            Modifier.fillMaxSize().statusBarsPadding().padding(top = 18.dp, end = 20.dp)
                // Down: back to the film
                .onPreviewKeyEvent { e ->
                    if (e.key != Key.DirectionDown || atEnd) return@onPreviewKeyEvent false
                    if (e.type == KeyEventType.KeyDown) runCatching { filmFocus.requestFocus() }
                    true
                },
            horizontalArrangement = Arrangement.End, verticalAlignment = Alignment.Top,
        ) {
            RoundButton(if (muted) "Sound on" else "Sound off", onClick = { muted = !muted }) {
                CtIcon(if (muted) "speaker-off" else "speaker", Modifier.size(16.dp), color = Color(0xFFD9D5F2))
            }
            Spacer(Modifier.width(10.dp))
            CtButton(if (atEnd) "Close" else "Skip", primary = false, onClick = { leave("skip") },
                trailingIcon = if (atEnd) "close" else "forward",
                padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 8.dp),
                modifier = Modifier.focusRequester(skip))
        }
        // The chapters under the film, Pause beside them
        BoxWithConstraints(Modifier.fillMaxSize().navigationBarsPadding().padding(bottom = 18.dp), contentAlignment = Alignment.BottomCenter) {
            val barWidth = minOf(maxWidth - 120.dp, 860.dp)
            if (barWidth > 200.dp) Row(verticalAlignment = Alignment.Bottom) {
                RoundButton(if (playing) "Pause" else "Play", enabled = !atEnd, onClick = { toggle() },
                    modifier = Modifier.focusRequester(pause).onPreviewKeyEvent { e ->
                        // On Pause: Left and Right go through the chapters, Up back to the film
                        when (e.key) {
                            Key.DirectionLeft, Key.DirectionRight -> { if (e.type == KeyEventType.KeyUp) step(e.key == Key.DirectionRight); true }
                            Key.DirectionUp -> { if (e.type == KeyEventType.KeyDown) runCatching { filmFocus.requestFocus() }; true }
                            else -> false
                        }
                    }) {
                    if (playing && !atEnd) PauseBars(Color(0xFFD9D5F2), 4.dp, 12.dp)
                    else CtIcon("play", Modifier.size(15.dp), color = Color(0xFFD9D5F2))
                }
                Spacer(Modifier.width(18.dp))
                ChapterBar(barWidth, at, chapter, onSeek = { seek(it) })
            }
        }
    }
}

/** Pause's two bars. */
@Composable
private fun PauseBars(color: Color, width: androidx.compose.ui.unit.Dp, height: androidx.compose.ui.unit.Dp) {
    Row(horizontalArrangement = Arrangement.spacedBy(width * 0.9f)) {
        repeat(2) { Box(Modifier.size(width, height).clip(RoundedCornerShape(2.dp)).background(color)) }
    }
}

/** The player's round buttons (the sound, Pause), as the desktop's: quiet until the remote is on them. */
@Composable
private fun RoundButton(label: String, enabled: Boolean = true, onClick: () -> Unit, modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    Box(
        modifier.remoteReturn().size(36.dp).alpha(if (enabled) 1f else 0.35f).clip(CircleShape)
            .background(Color.White.copy(alpha = if (focused) 0.14f else 0.06f))
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.1f), CircleShape)
            .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClickLabel = label, onClick = onClick)
            .semantics { contentDescription = label },
        contentAlignment = Alignment.Center,
    ) { content() }
}

/**
 * The desktop's chapter bar: the chapter's name over it, one segment for each, filled as the film goes
 * (purple to pink from the first to the last); a tap on one goes there.
 */
@Composable
private fun ChapterBar(width: androidx.compose.ui.unit.Dp, at: Int, chapter: Int, onSeek: (Int) -> Unit) {
    val gap = 8.dp
    val count = CHAPTERS.size
    var touched by remember { mutableIntStateOf(-1) }
    Column(Modifier.width(width)) {
        Text(CHAPTERS[if (touched >= 0) touched else chapter].second, color = Ct.textDim, fontFamily = Jakarta, fontSize = 12.sp,
            fontWeight = FontWeight.Bold, modifier = Modifier.padding(bottom = 6.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            CHAPTERS.forEachIndexed { i, (start, _) ->
                val end = if (i < count - 1) CHAPTERS[i + 1].first else FILM_END
                val done = ((at - start).toFloat() / (end - start)).coerceIn(0f, 1f)
                val tint = lerp(Color(0xFFA77BFF), Ct.brandTo, if (count > 1) i / (count - 1f) else 0f)
                val big by animateDpAsState(if (touched == i) 7.dp else 4.dp, label = "segment")
                Box(
                    Modifier.weight(1f).height(22.dp)
                        .pointerInput(i) {
                            detectTapGestures(onPress = { touched = i; tryAwaitRelease(); touched = -1 }, onTap = { onSeek(start) })
                        },
                    contentAlignment = Alignment.CenterStart,
                ) {
                    Canvas(Modifier.fillMaxWidth().height(big)) {
                        val r = CornerRadius(size.height / 2)
                        drawRoundRect(Color.White.copy(alpha = 0.16f), cornerRadius = r)
                        if (done > 0f) drawRoundRect(tint, size = Size(maxOf(size.height, size.width * done), size.height), cornerRadius = r)
                    }
                }
            }
        }
    }
}

/** A door the film draws: pressed where it is, with a ring where the remote's focus is. */
@Composable
private fun Door(label: String, modifier: Modifier, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(14.dp)
    Box(
        modifier.clip(shape)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClickLabel = label, onClick = onClick),
    )
}
