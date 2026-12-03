// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.BitmapFactory
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.delay
import net.gamernova.controltogether.GuestSession

/**
 * The webcams over the game, at the right: every player who has one on, ourselves mirrored (the
 * front camera's picture); a tap opens one big (`onOpen` with its slot).
 */
@Composable
fun WebcamTiles(session: GuestSession, modifier: Modifier = Modifier, onOpen: ((Int) -> Unit)? = null) {
    val cams by session.cams.collectAsState()
    val own by session.ownCam.collectAsState()
    val camera by session.camera.collectAsState()
    val room by session.room.collectAsState()
    // The display on the game picture shows them (Overlays › Webcams, which can be moved and hidden)
    val displayOn by session.displayOn.collectAsState()
    if (displayOn) return
    val context = androidx.compose.ui.platform.LocalContext.current
    val mirrorOwn = remember { net.gamernova.controltogether.Keep(context).camFacing != "back" }
    val players = room?.players.orEmpty()
    val shown = players.filter { it.slot != room?.you && it.media and 4 != 0 && cams[it.slot] != null }
    if (shown.isEmpty() && !(camera && own != null)) return
    Column(modifier, verticalArrangement = Arrangement.spacedBy(6.dp)) {
        val you = room?.you
        shown.forEach { p ->
            val open: (() -> Unit)? = if (onOpen != null) ({ onOpen(p.slot) }) else null
            CamTile(cams[p.slot]!!, p.name, mirror = false, onClick = open)
        }
        if (camera) own?.let {
            val open: (() -> Unit)? = if (onOpen != null && you != null) ({ onOpen(you) }) else null
            CamTile(it, "You", mirror = mirrorOwn, onClick = open)
        }
    }
}

@Composable
internal fun CamTile(jpeg: ByteArray, name: String, mirror: Boolean, onClick: (() -> Unit)? = null) {
    val image = remember(jpeg) { runCatching { BitmapFactory.decodeByteArray(jpeg, 0, jpeg.size)?.asImageBitmap() }.getOrNull() } ?: return
    Box(Modifier.width(128.dp).height(96.dp).clip(RoundedCornerShape(10.dp)).border(1.dp, Ct.lineStrong, RoundedCornerShape(10.dp))
        .then(if (onClick != null) Modifier.clickable(onClick = onClick) else Modifier)) {
        Image(image, null, contentScale = ContentScale.Crop,
            modifier = Modifier.width(128.dp).height(96.dp).graphicsLayer { if (mirror) scaleX = -1f })
        Text(name, style = MaterialTheme.typography.labelMedium, color = Color.White, maxLines = 1, overflow = TextOverflow.Ellipsis,
            modifier = Modifier.align(Alignment.BottomStart).background(Color.Black.copy(alpha = 0.45f)).padding(horizontal = 6.dp, vertical = 2.dp))
    }
}

private fun clock(ms: Long) = "%d:%02d".format(ms / 60000, ms / 1000 % 60)

/**
 * The room's music, as the desktop's music player shows it to guests: cover, song, progress, the
 * controls the host allows, its list; and one's own music where the host lets guests play theirs
 * (`onOwnMusic` opens the player).
 */
@Composable
fun MusicCard(session: GuestSession, onOwnMusic: (() -> Unit)? = null) {
    val music by session.music.collectAsState()
    val blobs by session.blobs.collectAsState()
    val room by session.room.collectAsState()
    // Ours plays to the room (or may): the player is a tap away
    val own = session.ownMusic?.state?.collectAsState()?.value
    val ownOn = own?.on == true
    val mayOwn = onOwnMusic != null && (music?.guestsPlay == true || ownOn)
    val m = music
    if (m == null || m.kind == 0) {
        if (mayOwn) OwnMusicEntry(session, ownOn, onOwnMusic!!, Modifier.padding(top = 14.dp))
        // The host's Spotify Jam, also while nothing plays to the room (RoomMusicMore.kt)
        m?.let { JamRow(it.jam, modifier = Modifier.padding(top = 14.dp)) }
        return
    }
    var position by remember(m.track, m.positionMs) { mutableLongStateOf(m.positionMs) }
    LaunchedEffect(m.track, m.positionMs, m.playing) {
        while (m.playing) { delay(1000); position += 1000 }
    }
    val pad = PaddingValues(horizontal = 14.dp, vertical = 8.dp)
    Column(Modifier.fillMaxWidth().padding(top = 14.dp).clip(RoundedCornerShape(14.dp)).background(Ct.raised).padding(12.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            val cover = blobs[m.cover]
            val image = remember(cover) { cover?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
            Box(Modifier.size(54.dp).clip(RoundedCornerShape(8.dp)).background(Ct.cardHigh), contentAlignment = Alignment.Center) {
                if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.size(54.dp)) else Text("♪", color = Ct.headingSoft)
            }
            Spacer(Modifier.size(12.dp))
            Column(Modifier.weight(1f)) {
                Text(m.title.ifBlank { "Music" }, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                val who = if (m.dj != 0 && m.dj == room?.you) "you" else room?.players?.firstOrNull { it.slot == m.dj }?.name
                Text(listOfNotNull(m.artist.ifBlank { null }, who?.let { "from $it" }).joinToString(" · "),
                    style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        }
        if (m.durationMs > 0) {
            LinearProgressIndicator(
                progress = { (position.toFloat() / m.durationMs).coerceIn(0f, 1f) }, color = Ct.focus, trackColor = Ct.cardHigh,
                modifier = Modifier.fillMaxWidth().padding(top = 10.dp),
            )
            Row(Modifier.fillMaxWidth().padding(top = 2.dp)) {
                Text(clock(minOf(position, m.durationMs)), style = MaterialTheme.typography.bodySmall)
                Spacer(Modifier.weight(1f))
                Text(clock(m.durationMs), style = MaterialTheme.typography.bodySmall)
            }
        }
        if (mayOwn) OwnMusicButtons(session, ownOn, onOwnMusic!!, Modifier.padding(top = 10.dp))
        JamRow(m.jam, modifier = Modifier.padding(top = 10.dp))
        if (m.guestsControl) {
            Row(Modifier.padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                CtButton("⏮", primary = false, onClick = { session.music(4, m.track) }, padding = pad)
                CtButton(if (m.playing) "Pause" else "Play", onClick = { session.music(if (m.playing) 2 else 1, m.track) }, padding = pad)
                CtButton("⏭", primary = false, onClick = { session.music(3, m.track) }, padding = pad)
            }
            if (m.list.isNotEmpty()) {
                Text("THE HOST'S LIST", style = MaterialTheme.typography.labelMedium, color = Ct.heading, modifier = Modifier.padding(top = 12.dp, bottom = 4.dp))
                m.list.take(30).forEachIndexed { i, song ->
                    Row(Modifier.fillMaxWidth().clickable { session.music(6, i) }.padding(vertical = 5.dp), verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f)) {
                            Text(song.title, style = MaterialTheme.typography.bodyMedium.copy(color = Ct.text), maxLines = 1, overflow = TextOverflow.Ellipsis)
                            if (song.artist.isNotBlank()) Text(song.artist, style = MaterialTheme.typography.bodySmall, maxLines = 1)
                        }
                        Text("Next", style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft,
                            modifier = Modifier.clip(RoundedCornerShape(999.dp)).clickable { session.music(7, i) }.padding(horizontal = 10.dp, vertical = 4.dp))
                    }
                }
            }
        }
    }
}

/** While nothing plays and the host lets guests play their own: a small card that opens one's player. */
@Composable
private fun OwnMusicEntry(session: GuestSession, ownOn: Boolean, onOpen: () -> Unit, modifier: Modifier) {
    Column(modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Ct.raised).padding(12.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(36.dp).clip(RoundedCornerShape(11.dp)).background(androidx.compose.ui.graphics.Brush.horizontalGradient(
                listOf(Color(0xFF8C52FF), Color(0xFF00C8E0)))), contentAlignment = Alignment.Center) {
                Text("♪", color = Color.White)
            }
            Spacer(Modifier.size(12.dp))
            Column(Modifier.weight(1f)) {
                Text("Music", style = MaterialTheme.typography.titleSmall)
                Text("Music files from this device, played to everybody: the last who starts plays", style = MaterialTheme.typography.bodySmall)
            }
        }
        OwnMusicButtons(session, ownOn, onOpen, Modifier.padding(top = 10.dp))
    }
}

@Composable
private fun OwnMusicButtons(session: GuestSession, ownOn: Boolean, onOpen: () -> Unit, modifier: Modifier) {
    val pad = PaddingValues(horizontal = 14.dp, vertical = 8.dp)
    Row(modifier, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        CtButton("Your own music…", primary = !ownOn, onClick = onOpen, padding = pad)
        if (ownOn) CtButton("Stop playing your music", primary = false, onClick = { session.ownMusic?.stop() }, padding = pad)
    }
}

/** What plays now, for a few seconds over the game when it changes. */
@Composable
fun NowPlaying(session: GuestSession, modifier: Modifier = Modifier) {
    val music by session.music.collectAsState()
    val m = music ?: return
    var shownTrack by remember { mutableLongStateOf(-1L) }
    var visible by remember { mutableLongStateOf(0L) }
    LaunchedEffect(m.track, m.kind) {
        if (m.kind != 0 && m.track.toLong() != shownTrack) {
            shownTrack = m.track.toLong()
            visible = 1
            delay(5000)
            visible = 0
        }
    }
    if (visible == 0L || m.kind == 0) return
    Text("♪ " + listOf(m.title, m.artist).filter { it.isNotBlank() }.joinToString(" · "),
        style = MaterialTheme.typography.bodyMedium.copy(color = Ct.text), maxLines = 1, overflow = TextOverflow.Ellipsis,
        modifier = modifier.clip(RoundedCornerShape(999.dp)).background(Ct.popup.copy(alpha = 0.92f)).padding(horizontal = 14.dp, vertical = 6.dp))
}
