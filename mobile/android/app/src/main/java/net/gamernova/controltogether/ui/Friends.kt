// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.FriendsWeb

/**
 * Friends, chats, groups and plans: the whole screen at the start; beside the game in a session on
 * a wide screen (as the desktop's), over it on a phone.
 */
@Composable
fun FriendsScreen(web: FriendsWeb, inGame: Boolean, onClose: () -> Unit) {
    BackHandler { onClose() }
    BoxWithConstraints(Modifier.fillMaxSize().remoteLayer("Friends")) {
        val side = inGame && maxWidth >= 720.dp
        if (side) {
            Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.35f))
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { onClose() })
        }
        if (!web.webViewOk) {
            // An old web view would show a blank page: say what helps instead
            androidx.compose.foundation.layout.Column(
                Modifier.fillMaxSize().background(Ct.ground).padding(28.dp),
                verticalArrangement = androidx.compose.foundation.layout.Arrangement.Center,
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                androidx.compose.material3.Text("Friends need a newer web view", style = androidx.compose.material3.MaterialTheme.typography.headlineSmall)
                androidx.compose.material3.Text(
                    "This device's system web view is too old for them. Update “Android System WebView” or Chrome in the Play Store " +
                        "(on a Fire TV: Settings › My Fire TV › About › Check for updates), then open Friends again.",
                    style = androidx.compose.material3.MaterialTheme.typography.bodyMedium,
                    textAlign = androidx.compose.ui.text.style.TextAlign.Center,
                    modifier = Modifier.padding(top = 8.dp, bottom = 18.dp),
                )
                androidx.compose.material3.Text(web.webViewName, style = androidx.compose.material3.MaterialTheme.typography.bodySmall)
                androidx.compose.foundation.layout.Spacer(Modifier.padding(top = 12.dp))
                CtButton("Back", primary = false, onClick = onClose)
            }
            return@BoxWithConstraints
        }
        AndroidView(
            factory = { web.detached() },
            // The page cannot see Android's bars (no safe-area insets in a web view): room for them here
            modifier = (if (side) Modifier.align(Alignment.CenterEnd).fillMaxHeight().width(480.dp) else Modifier.fillMaxSize())
                .background(Ct.ground).systemBarsPadding().imePadding(),
        )
    }
}
