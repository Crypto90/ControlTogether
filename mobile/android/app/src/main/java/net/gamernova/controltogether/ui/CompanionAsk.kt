// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.AppCompanion

/**
 * Somebody opened the companion with the code from this screen, and Settings › Companion is not on it any more (that
 * page asks itself): may they, and what. The desktop's CompanionAsk.qml in the app's box, in a window of its own over
 * the game and everything on it.
 */
@Composable
fun CompanionAsk() {
    val asks = AppCompanion.asking ?: return
    if (AppCompanion.page != null) return
    val (_, name, kind, number, another) = asks
    val who = when (kind) { "phone" -> "A phone"; "tablet" -> "A tablet"; else -> "A computer" }
    CtDialog(DialogSpec(
        title = "“$name” wants to be a companion${if (another) " too" else ""}",
        text = "${if (another) "Another device. " else ""}$who opened the code from this screen. Does it show the number $number? Then say what it may do.",
        kind = DialogKind.Question, icon = if (kind == "phone" || kind == "tablet") kind else "monitor", kicker = "Companion",
        primary = null, onPrimary = {}, secondary = "Not at all", onSecondary = { AppCompanion.allow(asks, 0) }, onDismiss = { AppCompanion.allow(asks, 0) },
    )) {
        Column(Modifier.fillMaxWidth().padding(top = 4.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Answer("Everything", "As if you sat here", most = true) { AppCompanion.allow(asks, 3) }
            Answer("Stream and chat", "Scenes, chat, alerts, queue") { AppCompanion.allow(asks, 2) }
            Answer("Only look", "Chat and numbers") { AppCompanion.allow(asks, 1) }
        }
    }
}

/** One of the answers: a card one can see is there to be pressed. */
@Composable
private fun Answer(title: String, line: String, most: Boolean = false, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val shape = RoundedCornerShape(14.dp)
    Column(
        Modifier.fillMaxWidth().clip(shape)
            .background(if (most) Ct.buttonFrom else Color.White.copy(alpha = if (focused || pressed) 0.13f else 0.07f))
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Ct.lineStrong, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text(title, color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold)
        Text(line, color = if (most) Color(0xFFDDD0FF) else Ct.textSoft, fontSize = 12.sp, textAlign = TextAlign.Center)
    }
}
