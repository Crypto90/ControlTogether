// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * Closing the stream with Ask me (General › When a session ends): one's own console, or as a guest
 * the host's where the host lets us decide (its Last one out may rest it). The desktop's
 * SessionStopDialog: the session ends either way; Back keeps playing.
 */
data class StopAsk(val guest: Boolean, val alone: Boolean, val hostName: String, val consoleName: String)

@Composable
fun StopDialog(ask: StopAsk, onRest: () -> Unit, onLeave: () -> Unit, onKeepPlaying: () -> Unit) {
    val host = ask.hostName
    val others = ask.guest && !ask.alone
    // In the desktop's box: the moon, the kicker, its words; the ×, Back and B keep playing (B gives no answer here)
    CtDialogLayer(DialogSpec(
        title = if (ask.guest) (if (host.isNotEmpty()) "Put $host’s console into rest mode?" else "Put the host’s console into rest mode?")
            else "Put ${ask.consoleName} into rest mode?",
        text = when {
            !ask.guest -> "The session ends either way. In rest mode the console uses little power, and this app wakes it the next time you play."
            ask.alone -> "You’re the last one here. Rest mode ends the session for ${host.ifEmpty { "the host" }} too."
            else -> "That ends the session for everybody in the room. Just leave, and the others play on without you."
        },
        kind = if (others) DialogKind.Warning else DialogKind.Question, icon = "moon",
        kicker = if (ask.guest) (if (host.isNotEmpty()) "Leaving $host’s room" else "Leaving the room") else "Ending the session",
        primary = "Rest mode", onPrimary = onRest,
        secondary = if (others) "Just leave" else "Leave it on", onSecondary = onLeave,
        danger = others, cancelIsSecondary = false, secondaryGlyph = false, onDismiss = onKeepPlaying,
    ))
}

/**
 * An invite from outside the app: whose it is, and whether to join (OutsideInvite). `microphone` and `webcam`: what
 * Settings switch on at the start of a session, which happens only with the answer that says so. Back and B close it.
 */
@Composable
fun OutsideInviteDialog(invite: net.gamernova.controltogether.OutsideInvite, microphone: Boolean, webcam: Boolean, playing: Boolean, session: Boolean,
    onJoin: (quiet: Boolean) -> Unit, onClose: () -> Unit) {
    CtDialog(DialogSpec(
        title = invite.title, text = invite.words(webcam, playing, session), kicker = "Invite", icon = "people",
        primary = invite.join, onPrimary = { onJoin(true) },
        secondary = invite.joinWith(microphone, webcam).ifEmpty { null }, onSecondary = { onJoin(false) },
        tertiary = "Not now", onTertiary = onClose,
        cancelIsSecondary = false, onDismiss = onClose,
    ))
}

/**
 * Reconnect by itself: what it waits for, and Leave (a guest) or Cancel (one's own console), as the
 * desktop's banner at the top of the game (StreamView's reconnectBanner); Back does the same.
 * `active` false: the stream menu is open over it: Back and the remote stay the menu's (Remote.kt).
 */
@Composable
fun ReconnectNote(text: String, button: String, active: Boolean = true, onStop: () -> Unit) {
    BackHandler(enabled = active) { onStop() }
    Box(Modifier.fillMaxSize().statusBarsPadding().padding(top = 20.dp, start = 16.dp, end = 16.dp), contentAlignment = Alignment.TopCenter) {
        Row(
            Modifier.clip(RoundedCornerShape(999.dp)).background(Color(0.04f, 0.04f, 0.08f, 0.88f))
                .border(1.dp, Color.White.copy(alpha = 0.18f), RoundedCornerShape(999.dp))
                .remoteLayer("reconnecting", active).padding(start = 16.dp, end = 8.dp, top = 8.dp, bottom = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            DotPulse()
            Spacer(Modifier.size(10.dp))
            Text(text, color = Color.White, fontFamily = Jakarta, fontSize = 14.sp, maxLines = 2, modifier = Modifier.weight(1f, fill = false).widthIn(max = 460.dp))
            Spacer(Modifier.size(12.dp))
            CtButton(button, primary = false, onClick = onStop, padding = PaddingValues(horizontal = 14.dp, vertical = 6.dp))
        }
    }
}

/** The desktop's three dots that light one after the other (Connect.DotPulse): something is under way. */
@Composable
fun DotPulse(color: Color = Ct.focus) {
    val t = rememberInfiniteTransition(label = "dots")
    val phase by t.animateFloat(0f, 3f, infiniteRepeatable(tween(1200, easing = LinearEasing)), label = "phase")
    Row(horizontalArrangement = Arrangement.spacedBy(5.dp), verticalAlignment = Alignment.CenterVertically) {
        repeat(3) { i ->
            val d = (phase - i + 3f) % 3f
            val lit = if (d < 1f) 1f - d * 0.6f else 0.35f
            Box(Modifier.size(7.dp).graphicsLayer { alpha = lit; scaleX = 0.8f + 0.2f * lit; scaleY = 0.8f + 0.2f * lit }
                .clip(CircleShape).background(color))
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
