// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxHeight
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
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val side = inGame && maxWidth >= 720.dp
        if (side) {
            Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.35f))
                .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { onClose() })
        }
        AndroidView(
            factory = { web.detached() },
            modifier = if (side) Modifier.align(Alignment.CenterEnd).fillMaxHeight().width(480.dp) else Modifier.fillMaxSize(),
        )
    }
}
