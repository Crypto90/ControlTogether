// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.HostShare

/**
 * Sharing from this device, as the desktop's Host page in short: the invite to send, who is here,
 * who knocks, how everybody plays (the desktop's words: Together, One at a time, Only me), the chat.
 */
@Composable
fun HostPanel(host: HostShare, onStop: () -> Unit, onClose: () -> Unit) {
    val context = LocalContext.current
    val invite by host.invite.collectAsState()
    val problem by host.problem.collectAsState()
    val room by host.room.collectAsState()
    val chat by host.chat.collectAsState()
    var text by remember { mutableStateOf("") }
    Column(
        Modifier.widthIn(max = 520.dp).padding(16.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
            .heightIn(max = 640.dp).verticalScroll(rememberScrollState()).padding(20.dp),
    ) {
        Text("Sharing with friends", style = MaterialTheme.typography.headlineSmall)
        when {
            problem.isNotEmpty() -> Text(problem, color = Ct.bad, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
            invite.isEmpty() -> Text("Getting the invite ready…", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
            else -> {
                Text("Send them this invite: they join with the app, here or on a computer.", style = MaterialTheme.typography.bodyMedium,
                    modifier = Modifier.padding(top = 6.dp, bottom = 8.dp))
                Text(invite, style = MaterialTheme.typography.bodySmall, maxLines = 2, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).background(Ct.field).padding(10.dp))
                ButtonRow(Modifier.padding(top = 10.dp)) {
                    CtButton("Share", onClick = {
                        val i = Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, invite)
                        context.startActivity(Intent.createChooser(i, "Invite"))
                    }, padding = PaddingValues(horizontal = 16.dp, vertical = 9.dp))
                    CtButton("Copy", primary = false, onClick = {
                        (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText("Invite", invite))
                    }, padding = PaddingValues(horizontal = 14.dp, vertical = 9.dp))
                }
            }
        }
        SectionTitle("How everybody plays", Modifier.padding(top = 14.dp))
        ButtonRow(spacing = 6.dp) {
            listOf(0 to "together" to "Together", 1 to "turns" to "One at a time", 2 to "host" to "Only me").forEach { (mm, label) ->
                CtButton(label, primary = room.mode == mm.second, onClick = { host.mode(mm.first) },
                    padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
        SectionTitle("Who is here", Modifier.padding(top = 14.dp))
        room.players.forEach { p ->
            Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(p.name + if (p.host) " (you)" else "", style = MaterialTheme.typography.titleSmall)
                    Text(if (p.inControl) "Plays now" else if (p.canControl) "Plays" else "Watches", style = MaterialTheme.typography.bodySmall)
                }
                if (!p.host) CtButton("Remove", primary = false, onClick = { host.kick(p.slot) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
            }
        }
        room.pending.forEach { k ->
            Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("${k.name} would like to join", style = MaterialTheme.typography.titleSmall, modifier = Modifier.weight(1f))
                CtButton("Let in", onClick = { host.admit(k, true) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
                Spacer(Modifier.size(6.dp))
                CtButton("No", primary = false, onClick = { host.admit(k, false) }, padding = PaddingValues(horizontal = 12.dp, vertical = 6.dp))
            }
        }
        SectionTitle("Chat", Modifier.padding(top = 14.dp))
        chat.takeLast(6).forEach { m ->
            Text("${m.name}: ${m.text}", style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(vertical = 2.dp))
        }
        OutlinedTextField(
            value = text, onValueChange = { text = it }, singleLine = true,
            placeholder = { Text("Say something", color = Ct.textDim) },
            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
            keyboardActions = KeyboardActions(onSend = { host.say(text); text = "" }),
            colors = OutlinedTextFieldDefaults.colors(
                focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
                focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
            ),
            textStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, color = Ct.text),
            modifier = Modifier.fillMaxWidth().padding(top = 6.dp),
        )
        ButtonRow(Modifier.padding(top = 14.dp)) {
            CtButton(if (room.locked) "Open again" else "Close the room", primary = false, onClick = { host.lock(!room.locked) },
                padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            CtButton("Stop sharing", primary = false, onClick = onStop, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            CtButton("Back to the game", onClick = onClose, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
}
