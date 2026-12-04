// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp

/**
 * Closing the stream with Ask me (General › When a session ends): one's own console, or as a guest
 * the host's where the host lets us decide (its Last one out may rest it). The desktop's
 * SessionStopDialog: the session ends either way; Back keeps playing.
 */
data class StopAsk(val guest: Boolean, val alone: Boolean, val hostName: String, val consoleName: String)

@Composable
fun StopDialog(ask: StopAsk, onRest: () -> Unit, onLeave: () -> Unit, onKeepPlaying: () -> Unit) {
    BackHandler { onKeepPlaying() }
    val host = ask.hostName
    val kicker = if (ask.guest) (if (host.isNotEmpty()) "Leaving $host’s room" else "Leaving the room") else "Ending the session"
    val title = if (ask.guest) (if (host.isNotEmpty()) "Put $host’s console into rest mode?" else "Put the host’s console into rest mode?")
        else "Put ${ask.consoleName} into rest mode?"
    val text = when {
        !ask.guest -> "The session ends either way. In rest mode the console uses little power, and this app wakes it the next time you play."
        ask.alone -> "You’re the last one here. Rest mode ends the session for ${host.ifEmpty { "the host" }} too."
        else -> "That ends the session for everybody in the room. Just leave, and the others play on without you."
    }
    Box(
        Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.6f)).clickableNoRipple(onKeepPlaying).remoteLayer("ending the session"),
        contentAlignment = Alignment.Center,
    ) {
        Column(
            Modifier.widthIn(max = 480.dp).padding(20.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                .border(1.dp, if (ask.guest && !ask.alone) Ct.wait.copy(alpha = 0.6f) else Ct.lineStrong, RoundedCornerShape(22.dp))
                .clickableNoRipple {}.padding(22.dp),
        ) {
            Text("☾  " + kicker.uppercase(), style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft)
            Text(title, style = MaterialTheme.typography.headlineSmall, modifier = Modifier.padding(top = 4.dp))
            Text(text, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 8.dp))
            ButtonRow(Modifier.padding(top = 18.dp)) {
                CtButton("Rest mode", onClick = onRest, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
                CtButton(if (ask.guest && !ask.alone) "Just leave" else "Leave it on", primary = false, onClick = onLeave,
                    padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
            }
        }
    }
}

/** Reconnect by itself: what it waits for, and Leave (a guest) or Cancel (one's own console). */
@Composable
fun ReconnectNote(text: String, button: String, onStop: () -> Unit) {
    BackHandler { onStop() }
    Box(Modifier.fillMaxSize().background(Ct.ground.copy(alpha = 0.9f)).remoteLayer("reconnecting"), contentAlignment = Alignment.Center) {
        Column(Modifier.widthIn(max = 480.dp).padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            CircularProgressIndicator(color = Ct.focus)
            Text(text, style = MaterialTheme.typography.titleMedium, textAlign = TextAlign.Center, modifier = Modifier.padding(top = 14.dp))
            CtButton(button, primary = false, onClick = onStop, modifier = Modifier.padding(top = 14.dp))
        }
    }
}

/**
 * General › While streaming › On this device off, on one's own console or game computer: what it
 * means here, over the black where the picture would be.
 */
@Composable
fun PictureOffNote(noPicture: Boolean, noSound: Boolean, shared: Boolean) {
    if (!noPicture && !noSound) return
    if (!noPicture) {
        // Only the sound: a small note at the top, as the desktop's
        Box(Modifier.fillMaxSize().padding(top = 14.dp), contentAlignment = Alignment.TopCenter) {
            Text("Sound is switched off for this device", color = Color.White, style = MaterialTheme.typography.labelLarge,
                modifier = Modifier.clip(RoundedCornerShape(999.dp)).background(Ct.card.copy(alpha = 0.9f)).padding(horizontal = 14.dp, vertical = 7.dp))
        }
        return
    }
    val what = if (noSound) "The game is on your TV. This device sends your controller." else "The picture is switched off for this device."
    val friends = if (shared) "\nFriends who join still get picture and sound." else ""
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        Column(Modifier.widthIn(max = 480.dp).padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(what + friends, style = MaterialTheme.typography.titleMedium, color = Ct.text, textAlign = TextAlign.Center)
            Text("To get picture and sound back, switch them on under Settings › While streaming before you play.",
                style = MaterialTheme.typography.bodySmall, color = Ct.textDim, textAlign = TextAlign.Center)
        }
    }
}

/** A tap that does what it says without a ripple (a box's backdrop, the box itself). */
@Composable
private fun Modifier.clickableNoRipple(onClick: () -> Unit): Modifier =
    clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, onClick = onClick)
