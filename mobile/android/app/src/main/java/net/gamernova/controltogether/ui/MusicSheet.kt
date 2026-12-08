// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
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
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.scale
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.OwnMusic
import net.gamernova.controltogether.OwnMusicState

/** The player's colours, as the desktop's music window (gui/src/qml/StreamMusicWindow.qml). */
private val Purple = Color(0xFF8C52FF)
private val Teal = Color(0xFF00C8E0)
private val Cyan = Color(0xFF00F2FF)
private val Ground = Color(0xFF0C0A1D)
private val NowText = Color(0xFFBFF8FF)

private fun clockOf(ms: Long): String {
    val s = maxOf(0L, ms / 1000)
    val h = s / 3600
    val m = s % 3600 / 60
    val r = s % 60
    return if (h > 0) "%d:%02d:%02d".format(h, m, r) else "%d:%02d".format(m, r)
}

/** "12 songs · 47 min", as the desktop says it. */
private fun listLine(s: OwnMusicState): String {
    val songs = if (s.list.size == 1) "1 song" else "${s.list.size} songs"
    val total = s.list.sumOf { it.durationMs }
    if (total <= 0) return songs
    val minutes = Math.round(total / 60000.0)
    return if (minutes >= 60) "$songs · ${minutes / 60} h ${minutes % 60} min" else "$songs · $minutes min"
}

private fun bitmapOf(bytes: ByteArray?): Bitmap? = bytes?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size) }.getOrNull() }

/**
 * "Your music" over the game (a guest) or in the host's panel: what plays, big, on a wash of its
 * cover's colours, the bar to move along it, shuffle, previous, play and pause, next and repeat,
 * and the list: add songs or a whole folder, play one, play one next, take one out. As the
 * desktop's music window, in its words.
 */
@Composable
fun MusicPlayer(music: OwnMusic, onClose: () -> Unit, modifier: Modifier = Modifier) {
    BackHandler { onClose() }
    val s by music.state.collectAsState()
    val covers by music.covers.collectAsState()
    val shown = s.shown
    val coverBytes = shown?.let { covers[it.uri] }
    val bitmap = remember(coverBytes) { bitmapOf(coverBytes) }
    val cover = remember(bitmap) { bitmap?.asImageBitmap() }
    // The cover's colours: the picture made tiny, then stretched over the top
    val wash = remember(bitmap) { bitmap?.let { runCatching { Bitmap.createScaledBitmap(it, 6, 6, true).asImageBitmap() }.getOrNull() } }
    val pickFiles = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { music.addFiles(it) }
    val pickFolder = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { it?.let { u -> music.addFolder(u) } }
    val context = LocalContext.current
    val addSongs = { if (runCatching { pickFiles.launch(arrayOf("audio/*")) }.isFailure) noApp(context, "This device has no app to choose music with.") }
    val addFolder = { if (runCatching { pickFolder.launch(null) }.isFailure) noApp(context, "This device has no app to choose a folder with.") }
    // A TV has no file chooser: songs cannot be added there, so it offers none
    val canAdd = !LocalCtScreen.current.tv
    val ours = s.on
    val playing = ours && s.playing

    // Where the song is: counted on while it plays
    var position by remember { mutableLongStateOf(0L) }
    LaunchedEffect(s.track, s.playing, s.on, s.positionMs) {
        position = music.positionMs()
        while (playing) {
            delay(250)
            position = music.positionMs()
        }
    }
    var dragging by remember { mutableFloatStateOf(-1f) }
    val duration = shown?.durationMs ?: 0L

    // What the core says once (another's music took over, the host stopped it): for a few seconds
    var notice by remember { mutableStateOf("") }
    var noticeSeen by remember { mutableIntStateOf(s.noticeSeq) }
    LaunchedEffect(s.noticeSeq) {
        if (s.noticeSeq != noticeSeen && s.notice.isNotEmpty()) {
            noticeSeen = s.noticeSeq
            notice = s.notice
            delay(6000)
            notice = ""
        }
    }

    BoxWithConstraints(
        modifier.clip(RoundedCornerShape(22.dp)).background(Ground.copy(alpha = 0.97f))
            .border(1.dp, Color.White.copy(alpha = 0.1f), RoundedCornerShape(22.dp)),
    ) {
        val tall = maxHeight
        // Wide and low (a phone on its side): what plays on the left, the list on the right
        val wide = maxWidth >= 600.dp && maxWidth > maxHeight
        // The cover's colours over the top, fading into the ground
        Box(Modifier.fillMaxWidth().fillMaxHeight(if (wide) 1f else 0.62f)) {
            if (wash != null)
                Image(wash, null, contentScale = ContentScale.FillBounds, filterQuality = FilterQuality.Low,
                    modifier = Modifier.fillMaxSize().alpha(0.75f))
            else
                Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Purple.copy(alpha = 0.35f), Cyan.copy(alpha = 0.06f)))))
            Box(Modifier.fillMaxSize().background(
                if (wide) Brush.horizontalGradient(0f to Ground.copy(alpha = 0.3f), 0.55f to Ground.copy(alpha = 0.8f), 1f to Ground.copy(alpha = 0.97f))
                else Brush.verticalGradient(0f to Ground.copy(alpha = 0.25f), 0.7f to Ground.copy(alpha = 0.75f), 1f to Ground.copy(alpha = 0.97f))))
        }

        // ---- what plays: the cover, the song, the bar, the controls
        val nowPlaying: @Composable (Dp) -> Unit = { coverSize ->
            if (coverSize > 0.dp)
                Box(Modifier.fillMaxWidth().padding(top = 14.dp), contentAlignment = Alignment.Center) {
                    CoverArt(cover, coverSize, 18.dp, glow = true)
                }
            Text(shown?.title?.ifBlank { null } ?: "Nothing chosen yet", fontSize = 20.sp, fontWeight = FontWeight.ExtraBold, color = Ct.text,
                textAlign = TextAlign.Center, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.fillMaxWidth().padding(top = 12.dp))
            val sub = shown?.let { listOf(it.artist, it.album).filter { t -> t.isNotBlank() }.joinToString(" · ") }.orEmpty()
            if (sub.isNotEmpty())
                Text(sub, fontSize = 13.sp, color = Ct.textSoft, textAlign = TextAlign.Center, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.fillMaxWidth())
            val at = if (dragging >= 0) (dragging * duration).toLong() else if (ours) minOf(position, if (duration > 0) duration else position) else 0L
            SeekBar(
                fraction = if (duration > 0) (at.toFloat() / duration).coerceIn(0f, 1f) else 0f,
                enabled = ours && duration > 0,
                onDrag = { dragging = it ?: -1f },
                onSeek = { f -> music.seek((f * duration).toLong()); dragging = -1f },
                // The remote's Left and Right: ten seconds a press
                step = if (duration > 0) (10_000f / duration).coerceIn(0.01f, 0.25f) else 0.05f,
                modifier = Modifier.padding(top = 8.dp),
            )
            Row(Modifier.fillMaxWidth()) {
                Text(clockOf(at), fontSize = 11.sp, color = Ct.textDim, style = MaterialTheme.typography.bodySmall.copy(fontFeatureSettings = "tnum"))
                Spacer(Modifier.weight(1f))
                Text(clockOf(duration), fontSize = 11.sp, color = Ct.textDim, style = MaterialTheme.typography.bodySmall.copy(fontFeatureSettings = "tnum"))
            }
            Row(Modifier.fillMaxWidth().padding(top = 4.dp), horizontalArrangement = Arrangement.Center, verticalAlignment = Alignment.CenterVertically) {
                RoundIcon(Glyph.SHUFFLE, if (s.shuffle) "Shuffle: on" else "Shuffle: off", small = true, on = s.shuffle, enabled = s.may) {
                    music.shuffle(!s.shuffle)
                }
                Spacer(Modifier.width(12.dp))
                RoundIcon(Glyph.PREVIOUS, "Previous", enabled = s.may) { music.previous() }
                Spacer(Modifier.width(12.dp))
                BigPlay(playing, enabled = s.may) { music.toggle() }
                Spacer(Modifier.width(12.dp))
                RoundIcon(Glyph.NEXT, "Next", enabled = s.may) { music.next() }
                Spacer(Modifier.width(12.dp))
                RoundIcon(if (s.repeat == 2) Glyph.REPEAT_ONE else Glyph.REPEAT,
                    when (s.repeat) { 2 -> "Repeat: this song"; 1 -> "Repeat: the whole list"; else -> "Repeat: off" },
                    small = true, on = s.repeat > 0, enabled = s.may) { music.repeat((s.repeat + 1) % 3) }
            }
        }

        // ---- the list
        val upNext: @Composable (Modifier) -> Unit = { listModifier ->
            Row(Modifier.fillMaxWidth().padding(top = 10.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text("UP NEXT", fontSize = 11.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 1.4.sp, color = Ct.headingSoft)
                    Text(listLine(s), fontSize = 12.sp, color = Ct.textDim)
                }
                AddPill(canAdd, onSongs = { addSongs() }, onFolder = { addFolder() }, onClear = { music.clear() })
            }
            val listState = rememberLazyListState()
            LaunchedEffect(s.current) { if (s.current >= 0) runCatching { listState.animateScrollToItem(maxOf(0, s.current - 1)) } }
            LazyColumn(listModifier.padding(top = 6.dp), state = listState, verticalArrangement = Arrangement.spacedBy(2.dp)) {
                itemsIndexed(s.list, key = { i, t -> "$i:${t.uri}" }) { i, t ->
                    TrackRow(
                        index = i, title = t.title, artist = t.artist, durationMs = t.durationMs, cover = covers[t.uri],
                        current = i == s.current, playing = playing && i == s.current,
                        onPlay = { if (i == s.current && ours) music.toggle() else music.play(i) },
                        onPlayNext = { music.playNext(i) }, onRemove = { music.remove(i) }, enabled = s.may,
                    )
                }
            }
        }

        // ---- what may be, and stopping
        val footer: @Composable () -> Unit = {
            if (!s.may && !s.host)
                Text("The host lets friends play music to the room in Music…; it is off now.", fontSize = 12.sp, color = Ct.wait,
                    textAlign = TextAlign.Center, modifier = Modifier.fillMaxWidth().padding(top = 8.dp))
            if (ours)
                Box(Modifier.fillMaxWidth().padding(top = 10.dp), contentAlignment = Alignment.Center) {
                    CtButton(if (s.host) "Stop the music" else "Stop playing your music", primary = false, onClick = { music.stop() },
                        padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
                }
            Text(
                when {
                    !s.host -> "While yours plays, only you play, pause and skip it. The host can take over."
                    s.guestsControl -> "Your friends can play, pause and skip too."
                    else -> "Only you play, pause and skip it. Music… in the room lets friends do it too."
                },
                fontSize = 11.sp, color = Ct.textDim, textAlign = TextAlign.Center, modifier = Modifier.fillMaxWidth().padding(top = 8.dp),
            )
        }

        Column(Modifier.fillMaxSize().padding(20.dp)) {
            // ---- the head
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(36.dp).clip(RoundedCornerShape(11.dp)).background(Brush.horizontalGradient(listOf(Purple, Teal))),
                    contentAlignment = Alignment.Center) {
                    Text("♪", color = Color.White, fontSize = 18.sp, fontWeight = FontWeight.Bold)
                }
                Spacer(Modifier.width(12.dp))
                Column(Modifier.weight(1f)) {
                    Text("Your music", fontSize = 20.sp, fontWeight = FontWeight.ExtraBold, color = Ct.text)
                    Text(if (s.host) "Played to everybody in the room" else "Played to everybody: the last who starts plays",
                        style = MaterialTheme.typography.bodySmall.copy(color = Ct.textSoft), maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
                RoundIcon(Glyph.CLOSE, "Close", small = true, onClick = onClose)
            }

            // A friend's music while hosting, and what the core said last
            if (s.dj != 0 && s.djNow != null)
                Banner("Now playing · ${s.djName}: " + listOf(s.djNow!!.title, s.djNow!!.artist).filter { it.isNotBlank() }.joinToString(" · "))
            AnimatedVisibility(notice.isNotEmpty(), enter = fadeIn(), exit = fadeOut()) { Banner(notice, warm = true) }

            when {
                s.list.isEmpty() -> {
                    Empty(Modifier.weight(1f).padding(top = 14.dp), canAdd, onSongs = { addSongs() }, onFolder = { addFolder() })
                    footer()
                }
                wide -> Row(Modifier.weight(1f).padding(top = 4.dp)) {
                    Column(Modifier.weight(0.95f).fillMaxHeight().verticalScroll(rememberScrollState())) {
                        nowPlaying(minOf(150.dp, tall * 0.3f))
                        footer()
                    }
                    Spacer(Modifier.width(18.dp))
                    Column(Modifier.weight(1.05f).fillMaxHeight()) { upNext(Modifier.weight(1f)) }
                }
                else -> {
                    // Low: the big cover gives way to the list
                    nowPlaying(if (tall < 520.dp) 0.dp else minOf(184.dp, tall * 0.25f))
                    upNext(Modifier.weight(1f))
                    footer()
                }
            }
        }
    }
}

/** The player over the game, for a guest: the game dimmed behind it. */
@Composable
fun MusicOverlay(music: OwnMusic, onClose: () -> Unit) {
    Box(
        Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.55f))
            .tapToClose(onClose)
            .statusBarsPadding().navigationBarsPadding().remoteLayer("the music"),
        contentAlignment = Alignment.Center,
    ) {
        MusicPlayer(
            music, onClose,
            Modifier.widthIn(max = 880.dp).fillMaxWidth().fillMaxHeight().padding(12.dp)
                .keepTaps(),
        )
    }
}

/**
 * Hosting: the room's music in the host's panel, as the desktop's Music… menu: one's own music,
 * whether friends control it and play their own, stopping it, and a friend's while it plays.
 */
@Composable
fun HostMusicSection(host: HostShare, onOpen: () -> Unit) {
    val s by host.music.state.collectAsState()
    val covers by host.music.covers.collectAsState()
    SectionTitle("Music", Modifier.padding(top = 14.dp))
    if (s.dj != 0) s.djNow?.let { now ->
        val cover = remember(covers[now.cover]) { bitmapOf(covers[now.cover])?.asImageBitmap() }
        Row(Modifier.fillMaxWidth().padding(bottom = 8.dp).clip(RoundedCornerShape(14.dp)).background(Ct.raised).padding(10.dp),
            verticalAlignment = Alignment.CenterVertically) {
            CoverArt(cover, 44.dp, 9.dp)
            Spacer(Modifier.width(10.dp))
            Column(Modifier.weight(1f)) {
                Text("Now playing · ${s.djName}", fontSize = 11.sp, fontWeight = FontWeight.ExtraBold, color = Ct.headingSoft)
                Text(now.title.ifBlank { "Music" }, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (now.artist.isNotBlank()) Text(now.artist, style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            MusicBars(now.playing)
        }
    }
    ButtonRow(spacing = 6.dp) {
        CtButton("Your own music…", primary = !s.on, onClick = onOpen, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        if (s.on) CtButton("Stop the music", primary = false, onClick = { host.music.stop() }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
    }
    if (s.on && s.program.isEmpty()) s.shown?.let { t ->
        Text("Now playing: " + listOf(t.title, t.artist).filter { it.isNotBlank() }.joinToString(" · "), style = MaterialTheme.typography.bodySmall,
            maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = 6.dp))
    }
    // Another app's sound, Share your Spotify Jam… (RoomMusicMore.kt)
    HostAppSound(host)
    HostJam(host)
    MusicOption("Guests play music to the room",
        if (s.guestsPlay) "On: friends play their own music to everybody, the last who starts" else "Off: only you play music to the room",
        s.guestsPlay) { host.musicGuests(s.guestsControl, it) }
    MusicOption("Guests control the music",
        if (s.guestsControl) "On: friends play, pause and skip your music too" else "Off: only you play, pause and skip it",
        s.guestsControl) { host.musicGuests(it, s.guestsPlay) }
}

@Composable
private fun MusicOption(title: String, text: String, on: Boolean, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth().padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text(title, style = MaterialTheme.typography.titleSmall)
            Text(text, style = MaterialTheme.typography.bodySmall)
        }
        Switch(
            checked = on, onCheckedChange = onChange,
            colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
        )
    }
}

@Composable
private fun Banner(text: String, warm: Boolean = false) {
    Text(text, fontSize = 12.sp, color = if (warm) Ct.wait else Ct.headingSoft, maxLines = 2, overflow = TextOverflow.Ellipsis,
        modifier = Modifier.fillMaxWidth().padding(top = 10.dp).clip(RoundedCornerShape(10.dp))
            .background(Color.White.copy(alpha = 0.06f)).padding(horizontal = 12.dp, vertical = 7.dp))
}

/** A cover, or the place for one: the brand's gradient with a note. */
@Composable
internal fun CoverArt(image: ImageBitmap?, size: Dp, radius: Dp, glow: Boolean = false) {
    val shape = RoundedCornerShape(radius)
    Box(
        Modifier.size(size)
            .then(if (glow) Modifier.shadow(28.dp, shape, ambientColor = Cyan, spotColor = Purple) else Modifier)
            .clip(shape)
            .background(Brush.linearGradient(listOf(Purple.copy(alpha = 0.55f), Teal.copy(alpha = 0.35f)))),
        contentAlignment = Alignment.Center,
    ) {
        if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.size(size))
        else Text("♪", color = Color.White.copy(alpha = 0.85f), fontSize = (size.value * 0.36f).sp, fontWeight = FontWeight.Bold)
    }
}

/** Nothing yet: where to start (`canAdd` false: this device cannot choose music files, a TV). */
@Composable
private fun Empty(modifier: Modifier, canAdd: Boolean, onSongs: () -> Unit, onFolder: () -> Unit) {
    Box(
        modifier.fillMaxWidth().clip(RoundedCornerShape(18.dp)).background(Color.White.copy(alpha = 0.025f))
            .border(1.dp, Color.White.copy(alpha = 0.12f), RoundedCornerShape(18.dp)),
        contentAlignment = Alignment.Center,
    ) {
        Column(Modifier.widthIn(max = 320.dp).padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            CoverArt(null, 88.dp, 22.dp)
            Text("Play your music to the room", fontSize = 18.sp, fontWeight = FontWeight.ExtraBold, color = Ct.text, textAlign = TextAlign.Center,
                modifier = Modifier.padding(top = 12.dp))
            Text(
                if (canAdd) "Add songs or a whole folder. MP3, FLAC, M4A, Ogg and WAV; the covers come along."
                else "A TV cannot choose music files. Play yours to the room from a phone, a tablet or a computer.",
                fontSize = 13.sp, color = Ct.textSoft, textAlign = TextAlign.Center, modifier = Modifier.padding(top = 6.dp),
            )
            if (canAdd) ButtonRow(Modifier.padding(top = 14.dp), spacing = 8.dp) {
                CtButton("Add songs…", onClick = onSongs, padding = PaddingValues(horizontal = 16.dp, vertical = 9.dp))
                CtButton("Add a folder…", primary = false, onClick = onFolder, padding = PaddingValues(horizontal = 16.dp, vertical = 9.dp))
            }
        }
    }
}

@Composable
private fun AddPill(canAdd: Boolean, onSongs: () -> Unit, onFolder: () -> Unit, onClear: () -> Unit) {
    var open by remember { mutableStateOf(false) }
    var more by remember { mutableStateOf(false) }
    Row(verticalAlignment = Alignment.CenterVertically) {
        if (canAdd) Box {
            Row(
                Modifier.clip(RoundedCornerShape(999.dp)).background(Color.White.copy(alpha = 0.08f))
                    .border(1.dp, Color.White.copy(alpha = 0.14f), RoundedCornerShape(999.dp))
                    .clickable(role = Role.Button) { open = true }.padding(horizontal = 12.dp, vertical = 6.dp)
                    .semantics { contentDescription = "Add songs or a folder" },
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Canvas(Modifier.size(12.dp)) { glyph(Glyph.PLUS, Ct.text) }
                Spacer(Modifier.width(6.dp))
                Text("Add", fontSize = 13.sp, fontWeight = FontWeight.Bold, color = Ct.text)
            }
            DropdownMenu(expanded = open, onDismissRequest = { open = false }) { MenuLayer {
                DropdownMenuItem(text = { Text("Add songs…") }, onClick = { open = false; onSongs() })
                DropdownMenuItem(text = { Text("Add a folder…") }, onClick = { open = false; onFolder() })
            } }
        }
        if (canAdd) Spacer(Modifier.width(6.dp))
        Box {
            RoundIcon(Glyph.MORE, "More", small = true) { more = true }
            DropdownMenu(expanded = more, onDismissRequest = { more = false }) { MenuLayer {
                DropdownMenuItem(text = { Text("Clear the list") }, onClick = { more = false; onClear() })
            } }
        }
    }
}

/** One song of the list: its number (or the bars while it plays), cover, title, artist, length, and its ⋯. */
@Composable
private fun TrackRow(
    index: Int, title: String, artist: String, durationMs: Long, cover: ByteArray?, current: Boolean, playing: Boolean,
    onPlay: () -> Unit, onPlayNext: () -> Unit, onRemove: () -> Unit, enabled: Boolean,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    var menu by remember { mutableStateOf(false) }
    val image = remember(cover) { bitmapOf(cover)?.asImageBitmap() }
    val shape = RoundedCornerShape(12.dp)
    Row(
        Modifier.fillMaxWidth().height(54.dp).clip(shape)
            .background(if (current) Purple.copy(alpha = 0.16f) else if (focused) Color.White.copy(alpha = 0.06f) else Color.Transparent)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onPlay)
            .padding(horizontal = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(22.dp), contentAlignment = Alignment.Center) {
            if (current) MusicBars(playing)
            else Text("${index + 1}", fontSize = 12.sp, color = Ct.textDim, style = MaterialTheme.typography.bodySmall.copy(fontFeatureSettings = "tnum"))
        }
        Spacer(Modifier.width(10.dp))
        CoverArt(image, 40.dp, 8.dp)
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(title.ifBlank { "Song" }, fontSize = 14.sp, fontWeight = if (current) FontWeight.ExtraBold else FontWeight.SemiBold,
                color = if (current) NowText else Ct.text, maxLines = 1, overflow = TextOverflow.Ellipsis)
            if (artist.isNotBlank()) Text(artist, fontSize = 12.sp, color = Ct.textSoft, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        if (durationMs > 0)
            Text(clockOf(durationMs), fontSize = 12.sp, color = Ct.textDim, style = MaterialTheme.typography.bodySmall.copy(fontFeatureSettings = "tnum"),
                modifier = Modifier.padding(horizontal = 6.dp))
        Box {
            RoundIcon(Glyph.MORE, "More", small = true) { menu = true }
            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) { MenuLayer {
                DropdownMenuItem(text = { Text("Play now") }, enabled = enabled, onClick = { menu = false; onPlay() })
                DropdownMenuItem(text = { Text("Play next") }, onClick = { menu = false; onPlayNext() })
                DropdownMenuItem(text = { Text("Take out of the list") }, onClick = { menu = false; onRemove() })
            } }
        }
    }
}

/** Level bars that dance while the music plays, and rest low when it does not. */
@Composable
internal fun MusicBars(playing: Boolean, height: Dp = 12.dp) {
    val t = rememberInfiniteTransition(label = "bars")
    val a by t.animateFloat(0.25f, 1f, infiniteRepeatable(tween(420, easing = FastOutSlowInEasing), RepeatMode.Reverse), label = "a")
    val b by t.animateFloat(0.9f, 0.3f, infiniteRepeatable(tween(560, easing = FastOutSlowInEasing), RepeatMode.Reverse), label = "b")
    val c by t.animateFloat(0.4f, 0.95f, infiniteRepeatable(tween(350, easing = FastOutSlowInEasing), RepeatMode.Reverse), label = "c")
    Canvas(Modifier.size(width = height * 1.2f, height = height)) {
        val levels = if (playing) listOf(a, b, c) else listOf(0.3f, 0.3f, 0.3f)
        val w = size.width / 5
        levels.forEachIndexed { i, l ->
            val h = size.height * l
            drawRoundRect(Brush.verticalGradient(listOf(Cyan, Purple)), topLeft = Offset(i * 2 * w, size.height - h), size = Size(w, h),
                cornerRadius = CornerRadius(w / 2))
        }
    }
}

/**
 * How far the song is: the bar fills from purple to cyan; tap or drag along it to go elsewhere. The
 * remote stops on it too (the focus ring round its knob): Left and Right move it a `step`, and at
 * either end the key goes on to what is beside it, as the settings' sliders.
 */
@Composable
private fun SeekBar(fraction: Float, enabled: Boolean, onDrag: (Float?) -> Unit, onSeek: (Float) -> Unit, step: Float, modifier: Modifier = Modifier) {
    var width by remember { mutableIntStateOf(1) }
    var active by remember { mutableStateOf(false) }
    var last by remember { mutableFloatStateOf(0f) }
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    // Pressed again before the player has caught up: on from where the last press went, not from where it still shows
    var keyed by remember { mutableFloatStateOf(-1f) }
    var keyedAt by remember { mutableLongStateOf(0L) }
    val thumb by animateFloatAsState(if (active || focused) 7f else 5f, label = "thumb")
    Box(
        modifier.fillMaxWidth().height(24.dp).onSizeChanged { width = maxOf(1, it.width) }
            .onPreviewKeyEvent { e ->
                if (!enabled || e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
                val dir = when (e.key) {
                    Key.DirectionLeft -> -1
                    Key.DirectionRight -> 1
                    else -> return@onPreviewKeyEvent false
                }
                val now = android.os.SystemClock.uptimeMillis()
                val from = if (keyed >= 0f && now - keyedAt < 1000) keyed else fraction
                if ((dir < 0 && from <= 0f) || (dir > 0 && from >= 1f)) return@onPreviewKeyEvent false
                val to = (from + dir * step).coerceIn(0f, 1f)
                keyed = to
                keyedAt = now
                onSeek(to)
                true
            }
            .focusable(enabled, interaction)
            .semantics { contentDescription = "Where the song is" }
            .pointerInput(enabled) {
                if (!enabled) return@pointerInput
                detectTapGestures { o -> onSeek((o.x / width).coerceIn(0f, 1f)) }
            }
            .pointerInput(enabled) {
                if (!enabled) return@pointerInput
                detectHorizontalDragGestures(
                    onDragStart = { o -> active = true; last = (o.x / width).coerceIn(0f, 1f); onDrag(last) },
                    onHorizontalDrag = { change, _ -> last = (change.position.x / width).coerceIn(0f, 1f); onDrag(last) },
                    onDragEnd = { active = false; onSeek(last) },
                    onDragCancel = { active = false; onDrag(null) },
                )
            },
    ) {
        Canvas(Modifier.fillMaxSize()) {
            val y = size.height / 2
            val h = 5.dp.toPx()
            drawRoundRect(Color.White.copy(alpha = 0.14f), topLeft = Offset(0f, y - h / 2), size = Size(size.width, h), cornerRadius = CornerRadius(h / 2))
            if (fraction > 0f)
                drawRoundRect(Brush.horizontalGradient(listOf(Purple, Cyan), 0f, size.width), topLeft = Offset(0f, y - h / 2),
                    size = Size(size.width * fraction, h), cornerRadius = CornerRadius(h / 2))
            if (enabled) {
                val c = Offset(size.width * fraction, y)
                drawCircle(Cyan.copy(alpha = 0.45f), radius = (thumb + 3f).dp.toPx(), center = c)
                drawCircle(Color.White, radius = thumb.dp.toPx(), center = c)
                if (focused) drawCircle(Ct.focus, radius = (thumb + 6f).dp.toPx(), center = c, style = Stroke(2.dp.toPx()))
            }
        }
    }
}

/** Play and pause: the big round one, with a faint ring that brightens while it plays. */
@Composable
private fun BigPlay(playing: Boolean, enabled: Boolean, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val pressed by interaction.collectIsPressedAsState()
    val focused by interaction.collectIsFocusedAsState()
    val scale by animateFloatAsState(if (pressed) 0.94f else if (focused) 1.05f else 1f, tween(140), label = "scale")
    val ring by animateColorAsState(Cyan.copy(alpha = if (playing) 0.14f else 0.06f), tween(300), label = "ring")
    Box(Modifier.size(80.dp), contentAlignment = Alignment.Center) {
        Box(Modifier.size(80.dp).border(8.dp, if (focused) Ct.focus.copy(alpha = 0.5f) else ring, CircleShape))
        Box(
            Modifier.size(64.dp).scale(scale).clip(CircleShape)
                .background(if (enabled) Brush.horizontalGradient(listOf(Purple, Teal)) else Brush.horizontalGradient(listOf(Ct.raised, Ct.raised)))
                .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
                .semantics { contentDescription = if (playing) "Pause" else "Play" },
            contentAlignment = Alignment.Center,
        ) {
            Canvas(Modifier.size(28.dp).padding(start = if (playing) 0.dp else 2.dp)) { glyph(if (playing) Glyph.PAUSE else Glyph.PLAY, Color.White) }
        }
    }
}

/** A round button with a drawn symbol; `on`: a dot under it (shuffle, repeat). */
@Composable
private fun RoundIcon(g: Glyph, label: String, small: Boolean = false, on: Boolean = false, enabled: Boolean = true, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val size = if (small) 36.dp else 44.dp
    Box(contentAlignment = Alignment.Center) {
        Box(
            Modifier.size(size).clip(CircleShape)
                .background(if (focused) Color.White.copy(alpha = 0.14f) else Color.White.copy(alpha = 0.06f))
                .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.1f), CircleShape)
                .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
                .semantics { contentDescription = label }
                .alpha(if (!enabled) 0.4f else if (g == Glyph.SHUFFLE || g == Glyph.REPEAT || g == Glyph.REPEAT_ONE) (if (on) 1f else 0.6f) else 1f),
            contentAlignment = Alignment.Center,
        ) {
            Canvas(Modifier.size(size * 0.46f)) { glyph(g, Ct.text) }
            if (g == Glyph.REPEAT_ONE)
                Text("1", fontSize = 8.sp, fontWeight = FontWeight.ExtraBold, color = Ct.text)
        }
        if (on)
            Box(Modifier.align(Alignment.BottomCenter).offset(y = 7.dp).size(4.dp).clip(CircleShape).background(Ct.focus))
    }
}

internal enum class Glyph { PLAY, PAUSE, NEXT, PREVIOUS, SHUFFLE, REPEAT, REPEAT_ONE, MORE, PLUS, CLOSE }

/** The player's symbols, drawn (the app carries no icon font). */
internal fun DrawScope.glyph(g: Glyph, color: Color) {
    val w = size.width
    val h = size.height
    val line = Stroke(width = w * 0.11f, cap = StrokeCap.Round, join = StrokeJoin.Round)
    when (g) {
        Glyph.PLAY -> drawPath(Path().apply { moveTo(w * 0.24f, h * 0.14f); lineTo(w * 0.24f, h * 0.86f); lineTo(w * 0.86f, h * 0.5f); close() }, color)
        Glyph.PAUSE -> {
            drawRoundRect(color, Offset(w * 0.22f, h * 0.16f), Size(w * 0.2f, h * 0.68f), CornerRadius(w * 0.06f))
            drawRoundRect(color, Offset(w * 0.58f, h * 0.16f), Size(w * 0.2f, h * 0.68f), CornerRadius(w * 0.06f))
        }
        Glyph.NEXT -> {
            drawPath(Path().apply { moveTo(w * 0.14f, h * 0.18f); lineTo(w * 0.14f, h * 0.82f); lineTo(w * 0.66f, h * 0.5f); close() }, color)
            drawRoundRect(color, Offset(w * 0.7f, h * 0.18f), Size(w * 0.14f, h * 0.64f), CornerRadius(w * 0.05f))
        }
        Glyph.PREVIOUS -> {
            drawPath(Path().apply { moveTo(w * 0.86f, h * 0.18f); lineTo(w * 0.86f, h * 0.82f); lineTo(w * 0.34f, h * 0.5f); close() }, color)
            drawRoundRect(color, Offset(w * 0.16f, h * 0.18f), Size(w * 0.14f, h * 0.64f), CornerRadius(w * 0.05f))
        }
        Glyph.SHUFFLE -> {
            drawPath(Path().apply {
                moveTo(w * 0.06f, h * 0.28f); lineTo(w * 0.3f, h * 0.28f)
                cubicTo(w * 0.55f, h * 0.28f, w * 0.5f, h * 0.72f, w * 0.75f, h * 0.72f); lineTo(w * 0.92f, h * 0.72f)
            }, color, style = line)
            drawPath(Path().apply {
                moveTo(w * 0.06f, h * 0.72f); lineTo(w * 0.3f, h * 0.72f)
                cubicTo(w * 0.55f, h * 0.72f, w * 0.5f, h * 0.28f, w * 0.75f, h * 0.28f); lineTo(w * 0.92f, h * 0.28f)
            }, color, style = line)
            drawPath(Path().apply { moveTo(w * 0.8f, h * 0.14f); lineTo(w * 0.94f, h * 0.28f); lineTo(w * 0.8f, h * 0.42f) }, color, style = line)
            drawPath(Path().apply { moveTo(w * 0.8f, h * 0.58f); lineTo(w * 0.94f, h * 0.72f); lineTo(w * 0.8f, h * 0.86f) }, color, style = line)
        }
        Glyph.REPEAT, Glyph.REPEAT_ONE -> {
            drawPath(Path().apply {
                moveTo(w * 0.12f, h * 0.56f); lineTo(w * 0.12f, h * 0.42f)
                cubicTo(w * 0.12f, h * 0.3f, w * 0.2f, h * 0.24f, w * 0.32f, h * 0.24f); lineTo(w * 0.86f, h * 0.24f)
            }, color, style = line)
            drawPath(Path().apply { moveTo(w * 0.74f, h * 0.1f); lineTo(w * 0.88f, h * 0.24f); lineTo(w * 0.74f, h * 0.38f) }, color, style = line)
            drawPath(Path().apply {
                moveTo(w * 0.88f, h * 0.44f); lineTo(w * 0.88f, h * 0.58f)
                cubicTo(w * 0.88f, h * 0.7f, w * 0.8f, h * 0.76f, w * 0.68f, h * 0.76f); lineTo(w * 0.14f, h * 0.76f)
            }, color, style = line)
            drawPath(Path().apply { moveTo(w * 0.26f, h * 0.62f); lineTo(w * 0.12f, h * 0.76f); lineTo(w * 0.26f, h * 0.9f) }, color, style = line)
        }
        Glyph.MORE -> listOf(0.2f, 0.5f, 0.8f).forEach { x -> drawCircle(color, radius = w * 0.08f, center = Offset(w * x, h * 0.5f)) }
        Glyph.PLUS -> {
            drawLine(color, Offset(w * 0.5f, h * 0.12f), Offset(w * 0.5f, h * 0.88f), strokeWidth = w * 0.16f, cap = StrokeCap.Round)
            drawLine(color, Offset(w * 0.12f, h * 0.5f), Offset(w * 0.88f, h * 0.5f), strokeWidth = w * 0.16f, cap = StrokeCap.Round)
        }
        Glyph.CLOSE -> {
            drawLine(color, Offset(w * 0.2f, h * 0.2f), Offset(w * 0.8f, h * 0.8f), strokeWidth = w * 0.12f, cap = StrokeCap.Round)
            drawLine(color, Offset(w * 0.8f, h * 0.2f), Offset(w * 0.2f, h * 0.8f), strokeWidth = w * 0.12f, cap = StrokeCap.Round)
        }
    }
}
