// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import net.gamernova.controltogether.FriendsNotify

/**
 * Settings › Notifications: friends' news while the app is not on the screen (FriendsNotify), as
 * the desktop's General › Notifications. On by default; Android 13 and newer ask for the
 * permission when it is switched on, and where Android does not allow them, its own page for the
 * app's notifications is one button away.
 */
@Composable
fun NotificationsGroup() {
    val context = LocalContext.current
    var wanted by remember { mutableStateOf(FriendsNotify.wanted(context)) }
    var allowed by remember { mutableStateOf(FriendsNotify.allowed(context)) }
    // Back from Android's page or its question: what it says now
    val windowFocused = LocalWindowInfo.current.isWindowFocused
    LaunchedEffect(windowFocused) { if (windowFocused) allowed = FriendsNotify.allowed(context) }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {
        allowed = FriendsNotify.allowed(context)
    }
    // Allowed or not any more: the looks in the background follow
    LaunchedEffect(allowed) { FriendsNotify.syncWork(context) }
    val on = wanted && allowed
    // Android 13 and newer ask once, the first time; after that (or where they were turned off) Android's own page
    fun allow() {
        if (Build.VERSION.SDK_INT >= 33 && !FriendsNotify.asked(context) &&
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            FriendsNotify.setAsked(context)
            ask.launch(Manifest.permission.POST_NOTIFICATIONS)
        } else {
            runCatching { context.startActivity(FriendsNotify.systemSettings(context)) }
        }
    }

    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        SectionTitle("Notifications")
        CtCard {
            Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f).padding(end = 12.dp)) {
                    Text("Notifications", style = MaterialTheme.typography.titleSmall)
                    Text(
                        when {
                            !wanted -> "Off: you see friends' news when you open the app."
                            !allowed -> "Android does not show ControlTogether's notifications yet. Allow them, and friends' news comes while the app is closed too."
                            else -> "Friend requests, new messages and friends who start hosting, also while the app is closed. " +
                                "Android lets the app look about every 15 minutes, less often while the device rests, so news can come that much later. " +
                                "Never while you are Busy."
                        },
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.padding(top = 2.dp),
                    )
                }
                Switch(
                    checked = on,
                    onCheckedChange = { want ->
                        wanted = want
                        FriendsNotify.setWanted(context, want)
                        if (want && !allowed) allow()
                    },
                    colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                )
            }
            if (wanted && !allowed) {
                ButtonRow(Modifier.padding(top = 10.dp)) {
                    CtButton("Allow notifications", onClick = { allow() }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
            // As the desktop's General › Show the words in notifications
            val options = remember { net.gamernova.controltogether.Options(context) }
            var words by remember { mutableStateOf(options.notifyWords) }
            Row(Modifier.fillMaxWidth().padding(top = 12.dp, start = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f).padding(end = 12.dp)) {
                    Text("Show the words in notifications", style = MaterialTheme.typography.titleSmall)
                    Text(
                        "Off, a notification says who wrote, not what. On, anyone who sees your screen can read it.",
                        style = MaterialTheme.typography.bodySmall,
                        modifier = Modifier.padding(top = 2.dp),
                    )
                }
                Switch(
                    checked = words,
                    enabled = on,
                    onCheckedChange = { words = it; options.notifyWords = it },
                    colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                )
            }
        }
    }
}
