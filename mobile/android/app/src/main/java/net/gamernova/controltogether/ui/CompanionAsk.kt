// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.AppCompanion

/**
 * Somebody opened the companion with the code from this screen, and Settings › Companion is not on it any more (that
 * page asks itself): may they, and what. The desktop's CompanionAsk.qml in the app's box, in a window of its own over
 * the game and everything on it.
 */
@Composable
fun CompanionAsk() {
    val (name, kind) = AppCompanion.asking ?: return
    if (AppCompanion.page != null) return
    val who = when (kind) { "phone" -> "A phone"; "tablet" -> "A tablet"; else -> "A computer" }
    CtDialog(DialogSpec(
        title = "“$name” wants to be a companion",
        text = "$who opened the code from this screen. What may it do?",
        kind = DialogKind.Question, icon = if (kind == "phone" || kind == "tablet") kind else "monitor", kicker = "Companion",
        primary = null, onPrimary = {}, secondary = "Not at all", onSecondary = { AppCompanion.allow(0) }, onDismiss = { AppCompanion.allow(0) },
    )) {
        Column(Modifier.fillMaxWidth().padding(top = 4.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            SmEntry("Everything", "As if you sat here") { AppCompanion.allow(3) }
            SmEntry("Stream and chat", "Scenes, chat, alerts, queue") { AppCompanion.allow(2) }
            SmEntry("Only look", "Chat and numbers") { AppCompanion.allow(1) }
        }
    }
}
