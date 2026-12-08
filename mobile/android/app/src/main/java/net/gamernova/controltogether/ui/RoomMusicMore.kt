// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.heightIn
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
    // Opens it, or says so where no browser takes it (a TV without one)
    val linkContext = androidx.compose.ui.platform.LocalContext.current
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
            onClick = { if (mine) onChange() else openLink(linkContext, jam) },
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
        Text("Friends listen along in Spotify, from a button in the room", style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 4.dp))
    } else {
        JamRow(jam, mine = true, onChange = { open = true }, modifier = Modifier.padding(top = 10.dp))
    }
    if (open) JamDialog(jam, onSave = { host.jam(it) }, onClose = { open = false })
}

/** The other app whose sound plays to the room now, while sharing (one at a time). */
private object AppSoundNow {
    @Volatile var capture: net.gamernova.controltogether.AppSound? = null
    fun stop() {
        capture?.stop()
        capture = null
    }
}

/**
 * Hosting one's console or game computer: another app's sound as the room's music, as the desktop
 * shares a program's sound (Android 10 and newer). The app is chosen here; Android asks once to let
 * this app record (only that app's sound is taken), and the microphone's permission, which Android
 * wants for any recording.
 */
@Composable
fun HostAppSound(host: HostShare) {
    if (!net.gamernova.controltogether.AppSound.possible || host.device) return
    val context = androidx.compose.ui.platform.LocalContext.current
    val state by host.music.state.collectAsState()
    var picking by remember { mutableStateOf(false) }
    var chosen by remember { mutableStateOf<net.gamernova.controltogether.SoundApp?>(null) }
    var problem by remember { mutableStateOf("") }
    // Ours stopped (Stop the music, a song of the list, the end of sharing): the capture stops too
    androidx.compose.runtime.LaunchedEffect(state.program) {
        if (state.program.isEmpty()) {
            kotlinx.coroutines.delay(4000)
            if (host.music.state.value.program.isEmpty()) AppSoundNow.stop()
        }
    }
    val screen = androidx.activity.compose.rememberLauncherForActivityResult(androidx.activity.result.contract.ActivityResultContracts.StartActivityForResult()) { r ->
        val app = chosen ?: return@rememberLauncherForActivityResult
        val data = r.data
        if (r.resultCode != android.app.Activity.RESULT_OK || data == null) { problem = "Android did not let the app take the sound."; return@rememberLauncherForActivityResult }
        net.gamernova.controltogether.HostingService.onProjection = { projection ->
            net.gamernova.controltogether.HostingService.onProjection = null
            when {
                projection == null -> { problem = "Android did not let the app take the sound." }
                android.os.Build.VERSION.SDK_INT >= 29 -> {
                    AppSoundNow.stop()
                    val capture = net.gamernova.controltogether.AppSound(projection, app.uid) { pcm, frames -> host.music.programFeed(pcm, frames) }
                    if (capture.start()) {
                        AppSoundNow.capture = capture
                        host.music.program(app.name)
                        net.gamernova.controltogether.AppLog.i("Room music: another app's sound")
                    } else {
                        projection.stop()
                        problem = "${app.name} does not let its sound be taken."
                    }
                }
                else -> projection.stop()
            }
            Unit
        }
        net.gamernova.controltogether.HostingService.startAppSound(context, r.resultCode, data)
    }
    fun askScreen() {
        val mpm = context.getSystemService(android.media.projection.MediaProjectionManager::class.java)
        if (mpm == null || runCatching { screen.launch(mpm.createScreenCaptureIntent()) }.isFailure) problem = "This device cannot take another app's sound."
    }
    val mic = androidx.activity.compose.rememberLauncherForActivityResult(androidx.activity.result.contract.ActivityResultContracts.RequestPermission()) { granted ->
        if (granted) askScreen() else problem = "Android wants the microphone's permission for taking any sound."
    }
    Column(Modifier.fillMaxWidth().padding(top = 8.dp)) {
        if (state.program.isNotEmpty()) {
            Text("Now playing: the sound of ${state.program}", style = MaterialTheme.typography.bodySmall)
        }
        ButtonRow(Modifier.padding(top = 4.dp)) {
            CtButton(if (state.program.isNotEmpty()) "Another app…" else "Another app's sound…", primary = false,
                onClick = { problem = ""; picking = true }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
        if (problem.isNotEmpty()) Text(problem, color = Ct.bad, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
    }
    if (picking) {
        val apps = remember { net.gamernova.controltogether.AppSound.apps(context) }
        Dialog(onDismissRequest = { picking = false }) {
            Column(Modifier.widthIn(max = 460.dp).clip(RoundedCornerShape(20.dp)).background(Ct.popup).border(1.dp, Ct.lineStrong, RoundedCornerShape(20.dp)).remoteLayer("another app's sound").padding(20.dp)) {
                Text("Another app's sound", style = MaterialTheme.typography.titleMedium)
                Text(
                    "Its sound plays to the room instead of your list. Android asks to let ControlTogether record the screen: only that app's sound is taken. Some apps do not let theirs be taken.",
                    style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp, bottom = 10.dp),
                )
                androidx.compose.foundation.lazy.LazyColumn(Modifier.heightIn(max = 380.dp)) {
                    items(apps.size) { i ->
                        val a = apps[i]
                        Row(
                            Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).clickable {
                                picking = false
                                chosen = a
                                if (androidx.core.content.ContextCompat.checkSelfPermission(context, android.Manifest.permission.RECORD_AUDIO) ==
                                    android.content.pm.PackageManager.PERMISSION_GRANTED) askScreen()
                                else mic.launch(android.Manifest.permission.RECORD_AUDIO)
                            }.padding(horizontal = 10.dp, vertical = 10.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(a.name, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
                            if (a.music) Text("Music", style = MaterialTheme.typography.labelSmall, color = Ct.headingSoft)
                        }
                    }
                }
                ButtonRow(Modifier.padding(top = 12.dp)) {
                    CtButton("Cancel", primary = false, onClick = { picking = false }, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                }
            }
        }
    }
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
        Column(Modifier.widthIn(max = 460.dp).clip(RoundedCornerShape(20.dp)).background(Ct.popup).border(1.dp, Ct.lineStrong, RoundedCornerShape(20.dp)).remoteLayer("the Jam").padding(20.dp)) {
            Text("Your Spotify Jam", style = MaterialTheme.typography.titleMedium)
            Text(
                "Start a Jam in Spotify (Premium), choose Share → Copy link, and paste it here. Everybody in the room gets Join the Jam, and listens along in Spotify on their own account.",
                style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 8.dp, bottom = 10.dp),
            )
            CtTextField(
                value = text, onValueChange = { text = it; problem = "" }, singleLine = true,
                placeholder = { Text("https://spotify.link/…", color = Ct.textDim) },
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
                if (current.isNotEmpty()) CtButton("Remove", primary = false, onClick = { save("") }, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                CtButton("Cancel", primary = false, onClick = onClose, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                CtButton("Share", onClick = { save(text) }, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
            }
        }
    }
}
