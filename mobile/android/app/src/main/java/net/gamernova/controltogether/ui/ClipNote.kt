// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.BitmapFactory
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.Clips
import net.gamernova.controltogether.ClipsWeb
import net.gamernova.controltogether.KeptClip

/** "Save clip" among the stream menu's ways out, as the desktop's: there while something plays and clips are on. */
@Composable
fun ClipPill(onSave: () -> Unit) {
    if (!Clips.on) return
    TopPill("Save clip", "clip", hint = "Keeps the last ${Clips.seconds} seconds, to make a video of them") { onSave() }
}

/**
 * The note that a clip was kept, as the desktop's ClipNote.qml: over the game right after Save clip, or on the start
 * page (`waiting`: how many) once the session is over. There the remote and the controller come to its Open.
 */
@Composable
fun ClipNote(clip: KeptClip, waiting: Int, onOpen: () -> Unit, onClose: () -> Unit, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(18.dp)
    val remote = waiting > 0 && remoteMoves()
    BackHandler(enabled = remote) { onClose() }
    val image = remember(clip.thumb) { clip.thumb?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    Row(
        modifier.remoteLayer("the clip's note", active = remote).clip(shape)
            .background(Brush.horizontalGradient(0f to Color(0xFF2B1F55), 0.6f to Ct.cardHigh)).border(1.dp, Color(0x668C52FF), shape)
            .padding(start = if (LocalCtScreen.current.width >= 480.dp) 10.dp else 16.dp, end = 6.dp, top = 8.dp, bottom = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        // A phone held upright has no room for the picture beside the words
        if (LocalCtScreen.current.width >= 480.dp) Box(Modifier.width(86.dp).height(48.dp).clip(RoundedCornerShape(10.dp)).background(Color(0xFF08061A))) {
            if (image != null) Image(image, contentDescription = null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
        }
        Column(Modifier.weight(1f, fill = false), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(
                when {
                    waiting > 1 -> "$waiting clips of this evening are waiting"
                    waiting == 1 -> "Your clip of this evening is waiting"
                    else -> "The last ${clip.seconds} seconds are saved"
                },
                color = Ct.text, fontFamily = Jakarta, fontWeight = FontWeight.Bold, fontSize = 14.sp, maxLines = 2, overflow = TextOverflow.Ellipsis,
            )
            Text(if (waiting > 0) "Cut it and make a video of it, wide or upright" else "Make a video of them now, or after the game",
                color = Ct.textSoft, fontFamily = Jakarta, fontSize = 12.sp, lineHeight = 15.sp, maxLines = 2, overflow = TextOverflow.Ellipsis)
        }
        CtButton("Open", onOpen, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
        CtIconButton("close", "Close", onClose, size = 40.dp)
    }
}

/** Your clip (web/clip.html), filling the screen over whatever is open. */
@Composable
fun ClipsScreen(web: ClipsWeb) {
    BackHandler { web.back() }
    Box(Modifier.fillMaxSize().background(Ct.ground).systemBarsPadding().remoteLayer("Your clip")) {
        // As high as the screen, said outright: without it the page's own full height (100dvh) is next to nothing
        AndroidView(factory = {
            web.detached().apply {
                layoutParams = android.view.ViewGroup.LayoutParams(android.view.ViewGroup.LayoutParams.MATCH_PARENT, android.view.ViewGroup.LayoutParams.MATCH_PARENT)
            }
        }, modifier = Modifier.fillMaxSize())
    }
}
