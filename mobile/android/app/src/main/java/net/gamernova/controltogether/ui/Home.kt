// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.ClipboardManager
import android.content.Context
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.BuildConfig
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.PublicRoom
import net.gamernova.controltogether.R
import net.gamernova.controltogether.Rooms

/**
 * The start: the desktop's start page (HomeWide.kt) with Join… (a friend's link or room code), public
 * rooms, You play as (your name and picture), Host… and your consoles. On a TV all of it works with
 * the remote's d-pad.
 */
@Composable
fun HomeScreen(
    name: String,
    onName: (String) -> Unit,
    link: String,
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
    consoleGrid: @Composable (narrow: Boolean, onAdd: () -> Unit) -> Unit = { _, _ -> },
    /** Add console's page over the start page (AddConsoleSheet). */
    addConsole: @Composable (onClose: () -> Unit) -> Unit = {},
    /** Host…: what to share (HostChooser). */
    onHost: () -> Unit = {},
) {
    val scope = rememberCoroutineScope()
    var text by remember(link) { mutableStateOf(link) }
    var error by remember { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }
    val context = LocalContext.current
    val options = remember { net.gamernova.controltogether.Options(context) }

    fun join(input: String) {
        val t = input.trim()
        error = ""
        when {
            t.isEmpty() -> error = "Paste the link your friend sent, or type their room code."
            Rooms.isRoomCode(t) -> {
                busy = true
                scope.launch {
                    val result = withContext(Dispatchers.IO) { runCatching { Rooms.resolveCode(t, options.roomsUrl ?: "") } }
                    busy = false
                    result.onSuccess { onJoin(it) }.onFailure { error = it.message ?: "The room code could not be looked up." }
                }
            }
            // A supporter's room link: where it leads right now (as the desktop's Join, before an invite)
            net.gamernova.controltogether.RoomLinks.nameIn(t).isNotEmpty() -> {
                busy = true
                scope.launch {
                    val name = net.gamernova.controltogether.RoomLinks.nameIn(t)
                    val result = withContext(Dispatchers.IO) { runCatching { net.gamernova.controltogether.RoomLinks.resolve(name) } }
                    busy = false
                    // Joined by the link, so that Recent sessions keep it (it leads to whatever its owner hosts then)
                    result.onSuccess { onJoin(t) }.onFailure { error = it.message ?: "The room link could not be looked up." }
                }
            }
            Native.readInvite(t) != null -> onJoin(t)
            else -> error = "That is neither an invite link nor a room code (twelve digits)."
        }
    }

    val joinCard: @Composable () -> Unit = { JoinFriendCard(text, { text = it; error = "" }, error, busy, tv, ::join) }
    val youCard: @Composable () -> Unit = { YouCard(name, onName, avatar, onPickAvatar, onClearAvatar, options) }
    androidx.compose.foundation.layout.BoxWithConstraints(Modifier.fillMaxSize()) {
        // The desktop's start page (HomeWide.kt): two columns on a TV or a tablet, one on a phone
        HomeWide(
            name = name, avatar = avatar, friendsNews = friendsNews, tv = tv, narrow = !tv && maxWidth < 720.dp,
            onIntro = onIntro, onFriends = onFriends, onSettings = onSettings, onHost = onHost,
            recent = recent, onJoin = onJoin, onForgetRecent = onForgetRecent,
            joinCard = joinCard, youCard = youCard, consoleGrid = consoleGrid, addConsole = addConsole,
        )
    }
}

/** Join a friend: their link or room code (Join… on the start page). */
@Composable
private fun JoinFriendCard(text: String, onText: (String) -> Unit, error: String, busy: Boolean, tv: Boolean, join: (String) -> Unit) {
    val context = LocalContext.current
    CtCard {
        Text("Join a friend", style = MaterialTheme.typography.titleMedium)
        Text(
            "Paste the invite link they sent you, or type the room code from their screen.",
            style = MaterialTheme.typography.bodyMedium,
            modifier = Modifier.padding(top = 4.dp, bottom = 12.dp),
        )
        CtTextField(
            value = text,
            onValueChange = onText,
            singleLine = true,
            placeholder = { Text("controltogether://…  or  1234 5678 9012", color = Ct.textDim) },
            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Go),
            keyboardActions = KeyboardActions(onGo = { join(text) }),
            // Streamer mode: an invite on the screen is no invite on the stream
            visualTransformation = if (net.gamernova.controltogether.Streamer.on) androidx.compose.ui.text.input.PasswordVisualTransformation()
                else androidx.compose.ui.text.input.VisualTransformation.None,
            colors = fieldColors(),
            textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
            modifier = Modifier.fillMaxWidth(),
        )
        if (error.isNotEmpty())
            Text(error, color = Ct.bad, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 8.dp))
        Row(Modifier.padding(top = 14.dp), horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.CenterVertically) {
            CtButton(if (busy) "Looking up…" else "Join", onClick = { join(text) }, enabled = !busy)
            if (!tv) {
                CtButton("Paste", primary = false, onClick = {
                    val clip = (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).primaryClip
                    val pasted = clip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(context)?.toString().orEmpty()
                    if (pasted.isNotBlank()) {
                        onText(pasted.trim())
                        join(pasted.trim())
                    }
                })
            }
        }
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
