// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.Phase

/**
 * The second screen of a dual-screen handheld (the AYN Thor) while the game is on the first: who
 * plays, the chat to read and write without covering the game, the numbers, and the buttons to
 * swap the screens or leave. Like the lower screen of a handheld console.
 */
@Composable
fun CompanionScreen(session: GuestSession, onSwap: () -> Unit, onLeave: () -> Unit) {
    val room by session.room.collectAsState()
    val chat by session.chat.collectAsState()
    val stats by session.stats.collectAsState()
    val phase by session.phase.collectAsState()

    LaunchedEffect(chat.size) { chat.lastOrNull()?.let { session.read(it.seq) } }

    Column(
        Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Ct.ground, Ct.field))).statusBarsPadding().padding(14.dp),
    ) {
        Row(verticalAlignment = androidx.compose.ui.Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text(room?.hostName?.takeIf { it.isNotBlank() }?.let { "$it's session" } ?: "ControlTogether",
                    style = MaterialTheme.typography.titleMedium)
                Text(
                    when (phase) {
                        Phase.Connecting -> "Joining…"
                        Phase.Waiting -> "Waiting to be let in"
                        is Phase.Failed, is Phase.Ended -> "Not in a session"
                        Phase.Playing -> modeText(room?.mode)
                    },
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            stats?.let { s ->
                Text("%.0f fps · %d ms".format(s.fps, s.rttMs), style = MaterialTheme.typography.bodySmall)
                Spacer(Modifier.size(10.dp))
            }
            // The buttons up here with the rest, so that the chat's input is the last thing at the bottom
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                CtButton("Swap screens", primary = false, onClick = onSwap, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                CtButton("Leave", primary = false, onClick = onLeave, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
        Column(Modifier.padding(top = 10.dp).verticalScroll(rememberScrollState()).weight(0.38f)) {
            room?.players?.forEach { PlayerRow(it, it.slot == room?.you) }
        }
        ChatPanel(
            chat = chat, you = room?.you ?: -1, onSend = { session.send(it) }, onClose = null,
            modifier = Modifier.fillMaxWidth().weight(0.62f).padding(top = 8.dp),
        )
    }
}
