// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.wrapContentSize
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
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
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.delay
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.PadState
import net.gamernova.controltogether.Phase
import net.gamernova.controltogether.Player

/**
 * In a friend's session: the game fills the screen; joining, waiting to be let in and the end are
 * said over it. The menu (Back on a remote or controller, a tap on a phone) has the players, the
 * chat, the touch controls and Leave.
 */
@Composable
fun PlayScreen(
    session: GuestSession,
    tv: Boolean,
    padInUse: Boolean,
    onTouchPad: (PadState) -> Unit,
    onLeave: () -> Unit,
    onAgain: () -> Unit,
    onTalk: (Boolean) -> Unit = { session.talk(it) },
) {
    val phase by session.phase.collectAsState()
    val talking by session.talking.collectAsState()
    val muted by session.muted.collectAsState()
    val room by session.room.collectAsState()
    val chat by session.chat.collectAsState()
    val stats by session.stats.collectAsState()
    var menu by remember { mutableStateOf(false) }
    var chatOpen by remember { mutableStateOf(false) }
    var showStats by remember { mutableStateOf(false) }
    var touch by remember { mutableStateOf(!tv) }
    var lastSeen by remember { mutableStateOf(0) }
    var toast by remember { mutableStateOf<String?>(null) }

    BackHandler {
        when {
            chatOpen -> chatOpen = false
            menu -> menu = false
            phase !is Phase.Playing -> onLeave()
            else -> menu = true
        }
    }

    // A new message from somebody else shows for a few seconds while the chat is closed
    LaunchedEffect(chat.size) {
        val newest = chat.lastOrNull() ?: return@LaunchedEffect
        if (!chatOpen && !newest.own && !newest.history && newest.seq > lastSeen) {
            toast = "${newest.name}: ${newest.text}"
            delay(5000)
            toast = null
        }
    }
    LaunchedEffect(chatOpen, chat.size) {
        if (chatOpen) {
            chat.lastOrNull()?.let { lastSeen = it.seq; session.read(it.seq) }
        }
    }

    val ratio = room?.let { if (it.width > 0 && it.height > 0) it.width.toFloat() / it.height else null } ?: (16f / 9f)
    val playstation = room?.let { it.source == 0 } ?: true // a console; a computer's game has Xbox buttons

    Box(Modifier.fillMaxSize().background(Color.Black)) {
        // The picture, as large as it fits, never stretched
        AndroidView(
            factory = { context ->
                SurfaceView(context).apply {
                    holder.addCallback(object : SurfaceHolder.Callback {
                        override fun surfaceCreated(h: SurfaceHolder) = session.setSurface(h.surface)
                        override fun surfaceChanged(h: SurfaceHolder, format: Int, width: Int, height: Int) {}
                        override fun surfaceDestroyed(h: SurfaceHolder) = session.surfaceGone(h.surface)
                    })
                }
            },
            modifier = Modifier.fillMaxSize().wrapContentSize(Alignment.Center).aspectRatio(ratio),
        )

        // A tap on the picture opens the menu (phones and tablets)
        if (!tv && phase is Phase.Playing && !(touch && !padInUse)) {
            Box(Modifier.fillMaxSize().clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { menu = !menu })
        }

        if (phase is Phase.Playing && touch && !padInUse && !tv) {
            TouchControls(playstation = playstation, onPad = onTouchPad)
            // A small button in the touch layout for the menu
            Box(
                Modifier.align(Alignment.TopCenter).padding(top = 64.dp).size(44.dp).clip(CircleShape)
                    .background(Color.White.copy(alpha = 0.12f)).clickable { menu = true },
                contentAlignment = Alignment.Center,
            ) { Text("☰", color = Color.White, fontSize = 18.sp) }
        }

        // Joining, waiting, the end
        when (val p = phase) {
            Phase.Connecting -> Centre {
                CircularProgressIndicator(color = Ct.focus)
                Spacer(Modifier.size(16.dp))
                Text("Joining…", style = MaterialTheme.typography.titleMedium)
                Text("Looking for your friend's session", style = MaterialTheme.typography.bodyMedium)
                Spacer(Modifier.size(18.dp))
                CtButton("Cancel", primary = false, onClick = onLeave)
            }
            Phase.Waiting -> Centre {
                CircularProgressIndicator(color = Ct.wait)
                Spacer(Modifier.size(16.dp))
                Text("Waiting to be let in", style = MaterialTheme.typography.titleMedium)
                Text("The host lets guests in by hand. It can take a moment.", style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center)
                Spacer(Modifier.size(18.dp))
                CtButton("Cancel", primary = false, onClick = onLeave)
            }
            is Phase.Failed -> Centre {
                Text("Couldn't join", style = MaterialTheme.typography.headlineSmall)
                Text(p.why, style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center, modifier = Modifier.padding(top = 6.dp))
                Spacer(Modifier.size(18.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    CtButton("Try again", onClick = onAgain)
                    CtButton("Back", primary = false, onClick = onLeave)
                }
            }
            is Phase.Ended -> Centre {
                Text(
                    when (p.reason) {
                        Native.END_REMOVED -> "The host took you out of the session"
                        Native.END_LOST -> "The connection was lost"
                        Native.END_HOST_RECONNECTING -> "The host is getting the console back"
                        else -> "The session has ended"
                    },
                    style = MaterialTheme.typography.headlineSmall, textAlign = TextAlign.Center,
                )
                if (p.reason == Native.END_HOST_RECONNECTING || p.reason == Native.END_LOST)
                    Text("Join again in a moment.", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
                Spacer(Modifier.size(18.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    if (p.reason != Native.END_REMOVED) CtButton("Join again", onClick = onAgain)
                    CtButton("Back", primary = p.reason == Native.END_REMOVED, onClick = onLeave)
                }
            }
            Phase.Playing -> {}
        }

        if (phase is Phase.Playing && room?.asleep == true) {
            Centre {
                Text("The console is asleep", style = MaterialTheme.typography.headlineSmall)
                if (room?.me?.mayWake == true) {
                    Spacer(Modifier.size(14.dp))
                    CtButton("Wake the console", onClick = { session.wake() })
                } else {
                    Text("The host can wake it.", style = MaterialTheme.typography.bodyMedium)
                }
            }
        }

        if (showStats) stats?.let { s ->
            Text(
                "%.0f fps · %d ms · %.1f Mbps%s".format(s.fps, s.rttMs, s.kbps / 1000, if (s.lost > 0) " · ${s.lost} lost" else ""),
                color = Color.White, fontSize = 12.sp,
                modifier = Modifier.align(Alignment.TopStart).padding(12.dp).clip(RoundedCornerShape(8.dp))
                    .background(Color.Black.copy(alpha = 0.55f)).padding(horizontal = 8.dp, vertical = 4.dp),
            )
        }

        toast?.let {
            Text(
                it, color = Ct.text, style = MaterialTheme.typography.bodyMedium.copy(color = Ct.text), maxLines = 2, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.align(Alignment.TopCenter).padding(top = 14.dp).clip(RoundedCornerShape(12.dp))
                    .background(Ct.popup).border(1.dp, Ct.lineStrong, RoundedCornerShape(12.dp)).padding(horizontal = 14.dp, vertical = 8.dp),
            )
        }

        // The menu
        AnimatedVisibility(menu && phase is Phase.Playing, enter = fadeIn(), exit = fadeOut()) {
            Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.55f)).clickable(
                interactionSource = remember { MutableInteractionSource() }, indication = null) { menu = false }) {
                Column(
                    Modifier.align(Alignment.Center).width(420.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                        .border(1.dp, Ct.lineStrong, RoundedCornerShape(22.dp)).padding(20.dp),
                ) {
                    Text(room?.hostName?.let { "$it's session" } ?: "Session", style = MaterialTheme.typography.headlineSmall)
                    Text(modeText(room?.mode), style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 2.dp, bottom = 12.dp))
                    room?.players?.forEach { PlayerRow(it, it.slot == room?.you) }
                    Spacer(Modifier.size(14.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        CtButton("Chat", onClick = { chatOpen = true; menu = false })
                        if (!tv) CtButton(if (touch) "Hide touch" else "Touch controls", primary = false, onClick = { touch = !touch })
                        CtButton(if (showStats) "Hide stats" else "Stats", primary = false, onClick = { showStats = !showStats })
                    }
                    Spacer(Modifier.size(10.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        CtButton(if (talking) "Stop talking" else "Talk", primary = !talking, onClick = { onTalk(!talking) })
                        if (talking) CtButton(if (muted) "Unmute" else "Mute", primary = false, onClick = { session.mute(!muted) })
                    }
                    Spacer(Modifier.size(10.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        CtButton("Back to the game", primary = false, onClick = { menu = false })
                        CtButton("Leave", primary = false, onClick = onLeave)
                    }
                }
            }
        }

        // The chat, at the side
        AnimatedVisibility(
            chatOpen, modifier = Modifier.align(Alignment.CenterEnd),
            enter = slideInHorizontally { it }, exit = slideOutHorizontally { it },
        ) {
            ChatPanel(chat = chat, you = room?.you ?: -1, onSend = { session.send(it) }, onClose = { chatOpen = false })
        }
    }
}

internal fun modeText(mode: String?) = when (mode) {
    "together" -> "Together: everybody controls at once"
    "turns" -> "One at a time"
    "host" -> "Only the host plays: you watch"
    "each" -> "Each on their own controller"
    else -> ""
}

@Composable
private fun Centre(content: @Composable () -> Unit) {
    Box(Modifier.fillMaxSize().background(Ct.ground.copy(alpha = 0.92f)), contentAlignment = Alignment.Center) {
        Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = Modifier.padding(28.dp).width(440.dp)) { content() }
    }
}

@Composable
internal fun PlayerRow(p: Player, you: Boolean) {
    Row(Modifier.fillMaxWidth().padding(vertical = 5.dp), verticalAlignment = Alignment.CenterVertically) {
        Box(
            Modifier.size(34.dp).clip(CircleShape).background(if (p.host) Ct.buttonFrom else Ct.raised),
            contentAlignment = Alignment.Center,
        ) { Text(p.name.take(1).uppercase(), fontWeight = FontWeight.Bold, color = Color.White) }
        Spacer(Modifier.size(10.dp))
        Column(Modifier.weight(1f)) {
            Text(p.name + if (you) " (you)" else "", style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(
                listOfNotNull(
                    if (p.host) "Host" else null,
                    if (p.inControl) "Playing" else if (!p.host && !p.canControl) "Watching" else null,
                    when (p.controller) {
                        Native.CONTROLLER_DUALSENSE -> "DualSense"; Native.CONTROLLER_DUALSHOCK4 -> "DualShock 4"
                        Native.CONTROLLER_XBOX -> "Xbox controller"; Native.CONTROLLER_OTHER -> "Controller"; else -> null
                    },
                    if (p.web) "Browser" else null,
                ).joinToString(" · "),
                style = MaterialTheme.typography.bodySmall,
            )
        }
        if (p.supporter) Text("♥", color = Ct.brandTo)
    }
}

@Composable
internal fun ChatPanel(
    chat: List<net.gamernova.controltogether.ChatLine>, you: Int, onSend: (String) -> Unit, onClose: (() -> Unit)?,
    modifier: Modifier = Modifier.fillMaxHeight().width(360.dp),
) {
    var text by remember { mutableStateOf("") }
    val list = rememberLazyListState()
    LaunchedEffect(chat.size) { if (chat.isNotEmpty()) list.animateScrollToItem(chat.size - 1) }
    Column(
        modifier.background(Ct.card).border(1.dp, Ct.line).padding(14.dp).imePadding(),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Chat", style = MaterialTheme.typography.titleMedium, modifier = Modifier.weight(1f))
            if (onClose != null)
                CtButton("Close", primary = false, onClick = onClose, padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 14.dp, vertical = 7.dp))
        }
        LazyColumn(Modifier.weight(1f).padding(vertical = 10.dp), state = list, verticalArrangement = Arrangement.spacedBy(8.dp)) {
            items(chat, key = { "${it.seq}-${it.up}" }) { m ->
                val mine = m.own || m.slot == you
                Column(Modifier.fillMaxWidth(), horizontalAlignment = if (mine) Alignment.End else Alignment.Start) {
                    if (!mine) Text(m.name, style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft)
                    Text(
                        m.text, style = MaterialTheme.typography.bodyLarge,
                        modifier = Modifier.clip(RoundedCornerShape(14.dp)).background(if (mine) Ct.buttonFrom.copy(alpha = 0.55f) else Ct.raised)
                            .padding(horizontal = 12.dp, vertical = 7.dp),
                    )
                }
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            OutlinedTextField(
                value = text, onValueChange = { text = it.take(500) }, singleLine = true,
                placeholder = { Text("Write something", color = Ct.textDim) },
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                keyboardActions = KeyboardActions(onSend = { onSend(text); text = "" }),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong, cursorColor = Ct.focus),
                modifier = Modifier.weight(1f),
            )
            Spacer(Modifier.size(8.dp))
            CtButton("Send", onClick = { onSend(text); text = "" }, enabled = text.isNotBlank(),
                padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 12.dp))
        }
    }
}
