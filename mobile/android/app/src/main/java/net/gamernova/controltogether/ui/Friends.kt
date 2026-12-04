// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.FriendsWeb

/** The desktop's Friends panel width (FriendsPanel.qml: min(460, window)). */
private val PANEL = 460.dp

/**
 * Friends, chats, groups and plans, as the desktop's panel: at the right, 460 wide, over whatever is
 * open (the start page, a friend's session, one's own console, hosting), the rest dimmed; a tap on
 * the dimmed part, the panel's ×, Back or B close it. Under 720 wide (a phone upright, the Thor's
 * lower screen) it fills the screen. The remote moves through the page's buttons and rows with its
 * arrows (web/js/friendsapp.js) and OK presses them. [inGame] is kept for the callers; the panel is
 * the same everywhere now.
 */
@Composable
fun FriendsScreen(web: FriendsWeb, inGame: Boolean, onClose: () -> Unit) {
    // Back as the panel's Escape: its question or menu first, then the panel (the page says when it closes)
    BackHandler { if (!web.webViewOk || !web.back()) onClose() }
    BoxWithConstraints(Modifier.fillMaxSize().remoteLayer("Friends")) {
        val side = maxWidth >= 720.dp
        // The panel comes in from the right as the desktop's fades in: quick, never in the way
        val slide = remember { Animatable(if (side) 1f else 0f) }
        LaunchedEffect(side) { slide.animateTo(0f, tween(180, easing = FastOutSlowInEasing)) }
        if (side) {
            Box(Modifier.fillMaxSize().graphicsLayer { alpha = 1f - slide.value }
                .background(Color(4 / 255f, 3 / 255f, 12 / 255f, 0.55f)).tapToClose(onClose))
        }
        val panel = (if (side) Modifier.align(Alignment.CenterEnd).fillMaxHeight().width(PANEL) else Modifier.fillMaxSize())
            .graphicsLayer { translationX = slide.value * PANEL.toPx() * 0.25f; alpha = 1f - slide.value * 0.6f }
            .background(Ct.ground)
            // The desktop's fine line along its left edge
            .drawBehind { if (side) drawLine(Ct.lineStrong, Offset(0.5f, 0f), Offset(0.5f, size.height), 1.dp.toPx()) }
        if (!web.webViewOk) {
            // An old web view would show a blank page: say what helps instead
            Column(
                panel.padding(28.dp),
                verticalArrangement = Arrangement.Center,
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                Text("Friends need a newer web view", style = MaterialTheme.typography.headlineSmall, textAlign = TextAlign.Center)
                Text(
                    "This device's system web view is too old for them. Update “Android System WebView” or Chrome in the Play Store " +
                        "(on a Fire TV: Settings › My Fire TV › About › Check for updates), then open Friends again.",
                    style = MaterialTheme.typography.bodyMedium,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(top = 8.dp, bottom = 18.dp),
                )
                Text(web.webViewName, style = MaterialTheme.typography.bodySmall)
                Spacer(Modifier.padding(top = 12.dp))
                CtButton("Back", primary = false, onClick = onClose)
            }
            return@BoxWithConstraints
        }
        AndroidView(
            factory = { web.detached() },
            // The page cannot see Android's bars (no safe-area insets in a web view): room for them here
            modifier = panel.systemBarsPadding().imePadding(),
        )
    }
}
