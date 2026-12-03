// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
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
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.SettingsNative

/**
 * The host's Spotify Jam, as the desktop's music card: a friend listens along in Spotify on their
 * own account (Join the Jam); the host's own card says friends can join it, with Change.
 * Only Spotify's own addresses are opened from a room.
 */
@Composable
fun JamRow(jam: String, mine: Boolean = false, onChange: () -> Unit = {}, modifier: Modifier = Modifier) {
    if (jam.isEmpty() || !SettingsNative.jamCheck(jam)) return
    val uri = LocalUriHandler.current
    Row(modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(30.dp).clip(CircleShape).background(Color(0xFF1ED760)), contentAlignment = Alignment.Center) {
            Text("♪", color = Color(0xFF0C0A1D), fontWeight = FontWeight.Bold)
        }
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(if (mine) "Your Spotify Jam" else "Spotify Jam", style = MaterialTheme.typography.titleSmall)
            Text(if (mine) "Your friends can join it from here" else "Listen along in Spotify, on your own account",
                style = MaterialTheme.typography.bodySmall)
        }
        CtButton(if (mine) "Change" else "Join the Jam", primary = !mine,
            onClick = { if (mine) onChange() else runCatching { uri.openUri(jam) } },
            padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
    }
}

/** Hosting: Share your Spotify Jam…, and the Jam as friends see it. */
@Composable
fun HostJam(host: HostShare) {
    val jam by host.jam.collectAsState()
    var open by remember { mutableStateOf(false) }
    if (jam.isEmpty()) {
        ButtonRow(Modifier.padding(top = 8.dp)) {
            CtButton("Share your Spotify Jam…", primary = false, onClick = { open = true }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    } else {
        JamRow(jam, mine = true, onChange = { open = true }, modifier = Modifier.padding(top = 10.dp))
    }
    if (open) JamDialog(jam, onSave = { host.jam(it) }, onClose = { open = false })
}

@Composable
private fun JamDialog(current: String, onSave: (String) -> Boolean, onClose: () -> Unit) {
    var text by remember { mutableStateOf(current) }
    var problem by remember { mutableStateOf("") }
    fun save(t: String) {
        if (onSave(t.trim())) onClose()
        else problem = "That is no Spotify link. In Spotify: Start a Jam, then Share → Copy link."
    }
    Dialog(onDismissRequest = onClose) {
        Column(Modifier.widthIn(max = 460.dp).clip(RoundedCornerShape(20.dp)).background(Ct.popup).border(1.dp, Ct.lineStrong, RoundedCornerShape(20.dp)).padding(20.dp)) {
            Text("Your Spotify Jam", style = MaterialTheme.typography.titleMedium)
            Text(
                "Start a Jam in Spotify (Premium), choose Share → Copy link, and paste it here. Everybody in the room gets Join the Jam, and listens along in Spotify on their own account.",
                style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 8.dp, bottom = 10.dp),
            )
            OutlinedTextField(
                value = text, onValueChange = { text = it; problem = "" }, singleLine = true,
                placeholder = { Text("https://open.spotify.com/…", color = Ct.textDim) },
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Uri, imeAction = ImeAction.Done),
                keyboardActions = KeyboardActions(onDone = { save(text) }),
                colors = OutlinedTextFieldDefaults.colors(
                    focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
                    focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
                    cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
                ),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                modifier = Modifier.fillMaxWidth(),
            )
            if (problem.isNotEmpty()) Text(problem, color = Ct.bad, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
            ButtonRow(Modifier.padding(top = 14.dp)) {
                CtButton("Save", onClick = { save(text) }, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
                if (current.isNotEmpty()) CtButton("No Jam", primary = false, onClick = { save("") }, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                CtButton("Cancel", primary = false, onClick = onClose, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
            }
        }
    }
}
