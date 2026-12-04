// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * The start: the desktop's start page (HomeWide.kt) with Join… and Browse public rooms (the Join page,
 * JoinPage.kt), You play as (your name and picture), Host… (the Host page, HostPage.kt) and your
 * consoles. On a TV all of it works with the remote's d-pad.
 */
@Composable
fun HomeScreen(
    name: String,
    onName: (String) -> Unit,
    /** Joins from the Join page: it stays while the host is looked for and lets us in. */
    onJoin: (invite: String) -> Unit,
    tv: Boolean,
    avatar: ByteArray? = null,
    onPickAvatar: () -> Unit = {},
    onClearAvatar: () -> Unit = {},
    recent: List<net.gamernova.controltogether.Recent> = emptyList(),
    friendsNews: Int = 0,
    onFriends: () -> Unit = {},
    onSettings: () -> Unit = {},
    /** How it works: the intro film again. */
    onIntro: () -> Unit = {},
    /** Recent sessions: Remove from this list. */
    onForgetRecent: (String) -> Unit = {},
    /** Your consoles as the desktop's cards (ConsoleGrid): side by side, or one under the other on a phone (narrow). */
    consoleGrid: @Composable (narrow: Boolean, columns: Int, onAdd: () -> Unit) -> Unit = { _, _, _ -> },
    /** Add console's page over the start page (AddConsoleSheet). */
    addConsole: @Composable (onClose: () -> Unit) -> Unit = {},
    /** Host…: the Host page (HostPage.kt). */
    onHost: () -> Unit = {},
    /** Joining from the Join page now; why the last join did not work; Cancel while joining. */
    joining: JoinWait? = null,
    joinProblem: String = "",
    onCancelJoin: () -> Unit = {},
) {
    val context = LocalContext.current
    val options = remember { net.gamernova.controltogether.Options(context) }
    val youCard: @Composable () -> Unit = { YouCard(name, onName, avatar, onPickAvatar, onClearAvatar, options) }
    androidx.compose.foundation.layout.BoxWithConstraints(Modifier.fillMaxSize()) {
        // The desktop's start page (HomeWide.kt), in the desktop's steps by width
        HomeWide(
            name = name, avatar = avatar, friendsNews = friendsNews, tv = tv, width = maxWidth,
            onIntro = onIntro, onFriends = onFriends, onSettings = onSettings, onHost = onHost,
            recent = recent, onJoin = onJoin, onForgetRecent = onForgetRecent,
            joining = joining, joinProblem = joinProblem, onCancelJoin = onCancelJoin,
            youCard = youCard, consoleGrid = consoleGrid, addConsole = addConsole,
        )
    }
}

/** You: your name and picture, playing with your controller only (You play as, on the start page). */
@Composable
private fun YouCard(name: String, onName: (String) -> Unit, avatar: ByteArray?, onPickAvatar: () -> Unit, onClearAvatar: () -> Unit,
    options: net.gamernova.controltogether.Options) {
    CtCard {
        Text("You", style = MaterialTheme.typography.titleMedium)
        Text("Your name and picture, what the others see next to your controller.", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 4.dp, bottom = 12.dp))
        Row(verticalAlignment = Alignment.CenterVertically) {
            val image = remember(avatar) { avatar?.let { runCatching { android.graphics.BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
            Box(Modifier.size(52.dp).clip(androidx.compose.foundation.shape.CircleShape).background(Ct.raised), contentAlignment = Alignment.Center) {
                if (image != null) Image(image, null, contentScale = androidx.compose.ui.layout.ContentScale.Crop, modifier = Modifier.size(52.dp))
                else Text(name.take(1).uppercase().ifEmpty { "?" }, style = MaterialTheme.typography.titleMedium)
            }
            Spacer(Modifier.size(12.dp))
            CtTextField(
                value = name,
                onValueChange = { onName(it.take(32)) },
                singleLine = true,
                placeholder = { Text("Player", color = Ct.textDim) },
                colors = fieldColors(),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                modifier = Modifier.weight(1f),
            )
        }
        ButtonRow(Modifier.padding(top = 12.dp)) {
            CtButton(if (avatar == null) "Choose a picture" else "Another picture", primary = false, onClick = onPickAvatar,
                padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            if (avatar != null) CtButton("Remove", primary = false, onClick = onClearAvatar,
                padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
        // As the desktop's Join page: playing in front of the host's own screen
        var controllerOnly by remember { mutableStateOf(options.controllerOnly) }
        Row(Modifier.fillMaxWidth().padding(top = 14.dp), verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                Text("With my controller only", style = MaterialTheme.typography.titleSmall)
                Text("No picture or sound: I sit in front of the same TV", style = MaterialTheme.typography.bodySmall)
            }
            androidx.compose.material3.Switch(
                checked = controllerOnly,
                onCheckedChange = { controllerOnly = it; options.controllerOnly = it },
                colors = androidx.compose.material3.SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom,
                    checkedThumbColor = androidx.compose.ui.graphics.Color.White, uncheckedTrackColor = Ct.raised),
            )
        }
    }
}

@Composable
private fun fieldColors() = OutlinedTextFieldDefaults.colors(
    focusedBorderColor = Ct.focus,
    unfocusedBorderColor = Ct.lineStrong,
    focusedContainerColor = Ct.field,
    unfocusedContainerColor = Ct.field,
    cursorColor = Ct.focus,
    focusedTextColor = Ct.text,
    unfocusedTextColor = Ct.text,
)
