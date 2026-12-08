// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.LooksWeb

/**
 * Controller skins (web/looks.html), filling the screen over whatever is open. Back closes a window of
 * the page that is open first (a question, a code to type: a TV's remote has no Escape), then the page.
 */
@Composable
fun LooksScreen(web: LooksWeb, onClose: () -> Unit) {
    BackHandler { web.back(onClose) }
    Box(Modifier.fillMaxSize().background(Ct.ground).systemBarsPadding().remoteLayer("Looks")) {
        AndroidView(factory = { web.detached() }, modifier = Modifier.fillMaxSize())
    }
}
