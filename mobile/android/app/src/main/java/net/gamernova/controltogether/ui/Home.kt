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
import androidx.compose.material3.OutlinedTextField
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
 * The start: join a friend with their link or room code, or a public room; your name. On a TV
 * all of it works with the remote's d-pad.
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
    /** Your PS5 or PS4 (ConsolesCard), under joining a friend. */
    consoles: (@Composable () -> Unit)? = null,
) {
    val scope = rememberCoroutineScope()
    var text by remember(link) { mutableStateOf(link) }
    var error by remember { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }
    var rooms by remember { mutableStateOf<List<PublicRoom>?>(null) }
    var roomsError by remember { mutableStateOf("") }
    var loading by remember { mutableStateOf(false) }
    val context = LocalContext.current

    fun refresh() {
        loading = true
        scope.launch {
            val result = withContext(Dispatchers.IO) { runCatching { Rooms.list() } }
            rooms = result.getOrNull()
            roomsError = if (result.isFailure) "The list of public rooms could not be reached." else ""
            loading = false
        }
    }
    LaunchedEffect(Unit) { refresh() }

    fun join(input: String) {
        val t = input.trim()
        error = ""
        when {
            t.isEmpty() -> error = "Paste the link your friend sent, or type their room code."
            Rooms.isRoomCode(t) -> {
                busy = true
                scope.launch {
                    val result = withContext(Dispatchers.IO) { runCatching { Rooms.resolveCode(t) } }
                    busy = false
                    result.onSuccess { onJoin(it) }.onFailure { error = it.message ?: "The room code could not be looked up." }
                }
            }
            Native.readInvite(t) != null -> onJoin(t)
            else -> error = "That is neither an invite link nor a room code (twelve digits)."
        }
    }

    LazyColumn(
        Modifier
            .fillMaxSize()
            .background(Brush.verticalGradient(listOf(Ct.ground, Ct.field)))
            .statusBarsPadding()
            .navigationBarsPadding(),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        item {
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp, vertical = 18.dp)) {
                // Friends at the top right, as the desktop's people button on its start page, with what is new
                Row(Modifier.fillMaxWidth().padding(bottom = 6.dp), horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.End)) {
                    CtButton("How it works", primary = false, onClick = onIntro,
                        padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 9.dp))
                    CtButton("Settings", primary = false, onClick = onSettings,
                        padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 9.dp))
                    Box {
                        CtButton("Friends", primary = false, onClick = onFriends,
                            padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 9.dp))
                        if (friendsNews > 0)
                            Text(if (friendsNews > 99) "99+" else "$friendsNews", style = MaterialTheme.typography.labelMedium, color = androidx.compose.ui.graphics.Color.White,
                                modifier = Modifier.align(Alignment.TopEnd).clip(androidx.compose.foundation.shape.RoundedCornerShape(999.dp))
                                    .background(Ct.brandTo).padding(horizontal = 6.dp, vertical = 1.dp))
                    }
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Image(painterResource(R.drawable.logo), contentDescription = null, modifier = Modifier.size(if (tv) 72.dp else 56.dp))
                    Spacer(Modifier.size(14.dp))
                    androidx.compose.foundation.layout.BoxWithConstraints(Modifier.weight(1f)) {
                      val room = maxWidth
                      Column {
                        // One line always: smaller on a narrow phone
                        Text(
                            "ControlTogether",
                            style = MaterialTheme.typography.displaySmall.copy(
                                brush = Ct.nameGradient,
                                fontSize = if (room < 300.dp) 24.sp else if (room < 380.dp) 28.sp else 34.sp,
                            ),
                            maxLines = 1,
                            softWrap = false,
                        )
                        Text("Play your friends' games with them, from here.", style = MaterialTheme.typography.bodyMedium)
                      }
                    }

                }
            }
        }
        item {
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
                CtCard {
                    Text("Join a friend", style = MaterialTheme.typography.titleMedium)
                    Text(
                        "Paste the invite link they sent you, or type the room code from their screen.",
                        style = MaterialTheme.typography.bodyMedium,
                        modifier = Modifier.padding(top = 4.dp, bottom = 12.dp),
                    )
                    OutlinedTextField(
                        value = text,
                        onValueChange = { text = it; error = "" },
                        singleLine = true,
                        placeholder = { Text("controltogether://…  or  1234 5678 9012", color = Ct.textDim) },
                        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Go),
                        keyboardActions = KeyboardActions(onGo = { join(text) }),
                        colors = fieldColors(),
                        textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                        modifier = Modifier.fillMaxWidth(),
                    )
                    if (error.isNotEmpty())
                        Text(error, color = Ct.bad, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 8.dp))
                    // Sitting in front of the same TV: the controller only, no picture or sound here (kept)
                    val keep = remember { net.gamernova.controltogether.Keep(context) }
                    var controllerOnly by remember { mutableStateOf(keep.controllerOnly) }
                    Row(Modifier.fillMaxWidth().padding(top = 14.dp), verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f).padding(end = 12.dp)) {
                            Text("With my controller only", style = MaterialTheme.typography.titleSmall)
                            Text("No picture or sound: I sit in front of the same TV", style = MaterialTheme.typography.bodySmall,
                                modifier = Modifier.padding(top = 2.dp))
                        }
                        androidx.compose.material3.Switch(
                            checked = controllerOnly,
                            onCheckedChange = { controllerOnly = it; keep.controllerOnly = it },
                            colors = androidx.compose.material3.SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom,
                                checkedThumbColor = androidx.compose.ui.graphics.Color.White, uncheckedTrackColor = Ct.raised),
                        )
                    }
                    Row(Modifier.padding(top = 14.dp), horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.CenterVertically) {
                        CtButton(if (busy) "Looking up…" else "Join", onClick = { join(text) }, enabled = !busy)
                        if (!tv) {
                            CtButton("Paste", primary = false, onClick = {
                                val clip = (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).primaryClip
                                val pasted = clip?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(context)?.toString().orEmpty()
                                if (pasted.isNotBlank()) {
                                    text = pasted.trim()
                                    join(text)
                                }
                            })
                        }
                    }
                }
            }
        }
        item {
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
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
                        OutlinedTextField(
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
                }
            }
        }
        if (consoles != null) item {
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) { consoles() }
        }
        if (recent.isNotEmpty()) item {
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
                SectionTitle("Recent sessions")
                recent.forEach { r ->
                    CtCard(Modifier.padding(bottom = 10.dp)) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Column(Modifier.weight(1f)) {
                                Text(r.host.ifBlank { "A friend" } + "'s session", style = MaterialTheme.typography.titleSmall)
                                Text(android.text.format.DateUtils.getRelativeTimeSpanString(r.time).toString(), style = MaterialTheme.typography.bodySmall)
                            }
                            CtButton("Join", onClick = { onJoin(r.invite) },
                                padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                        }
                    }
                }
            }
        }
        item {
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
                SectionTitle("Public rooms") {
                    CtButton(if (loading) "Looking…" else "Refresh", primary = false, enabled = !loading, onClick = { refresh() },
                        padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 14.dp, vertical = 7.dp))
                }
                when {
                    rooms == null && loading -> Box(Modifier.fillMaxWidth().padding(24.dp), contentAlignment = Alignment.Center) {
                        CircularProgressIndicator(color = Ct.focus)
                    }
                    roomsError.isNotEmpty() -> Text(roomsError, style = MaterialTheme.typography.bodyMedium)
                    rooms.isNullOrEmpty() -> Text("No public rooms right now. Ask a friend for their link.", style = MaterialTheme.typography.bodyMedium)
                }
            }
        }
        items(rooms.orEmpty(), key = { it.id }) { room ->
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
                RoomCard(room, onJoin = { onJoin(room.invite) })
            }
        }
        item {
            Text(
                "Version ${BuildConfig.VERSION_NAME} · controltogether.com",
                style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(top = 10.dp, bottom = 28.dp),
            )
        }
    }
}

@Composable
private fun RoomCard(room: PublicRoom, onJoin: () -> Unit) {
    CtCard {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(
                Modifier.size(46.dp).clip(RoundedCornerShape(12.dp)).background(Ct.raised).border(1.dp, Ct.line, RoundedCornerShape(12.dp)),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    when (room.console) { "ps4" -> "PS4"; "pc" -> "PC"; "xbox" -> "XB"; else -> "PS5" },
                    style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft, fontWeight = FontWeight.ExtraBold,
                )
            }
            Spacer(Modifier.size(12.dp))
            Column(Modifier.weight(1f)) {
                Text(room.title.ifBlank { "${room.host}'s room" }, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                Text(
                    listOf(room.host, room.game).filter { it.isNotBlank() }.joinToString(" · "),
                    style = MaterialTheme.typography.bodyMedium, maxLines = 1, overflow = TextOverflow.Ellipsis,
                )
                Row(Modifier.padding(top = 6.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    Pill("${room.players}/${room.max}", Ct.focus)
                    Pill(
                        when (room.policy) { "ask" -> "Ask to join"; "watch" -> "Join as viewer"; else -> "Join and play" },
                        if (room.policy == "open") Ct.good else Ct.headingSoft,
                    )
                    if (room.supporter) Pill("♥", Ct.brandTo)
                }
            }
            Spacer(Modifier.size(10.dp))
            CtButton("Join", onClick = onJoin, padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 10.dp))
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
