// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.GuestSession

/**
 * Over the game picture, as the desktop's stream view: "Weak connection" while the connection is weak
 * by the rule of every app and the page (the core's "weak", coplay/weaknote.h: over the last ten
 * seconds more lost than Settings › Weak connection's share, and frames lost for it).
 */
@Composable
fun BoxScope.PlayNotes(session: GuestSession) {
    val stats by session.stats.collectAsState()
    if (stats?.weak == true) WeakNote(Modifier.align(Alignment.TopCenter).padding(top = 58.dp))
    // Controller only: the session screen says it (Play.kt), as long as Picture and sound is off
}

/** "Weak connection", as the desktop's note (StreamView.qml): a dark pill with an amber line, the Wi-Fi icon. */
@Composable
fun WeakNote(modifier: Modifier = Modifier) {
    Row(
        modifier.clip(RoundedCornerShape(20.dp)).background(Color(14 / 255f, 11 / 255f, 30 / 255f, 0.88f))
            .border(1.dp, Color(245 / 255f, 185 / 255f, 66 / 255f, 0.55f), RoundedCornerShape(20.dp))
            .height(40.dp).padding(horizontal = 16.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        CtIcon("wifi", Modifier.size(16.dp), color = Ct.wait)
        Spacer(Modifier.width(8.dp))
        Text("Weak connection", style = MaterialTheme.typography.labelLarge, color = Color(0xFFFDE4A8), fontWeight = FontWeight.Bold)
    }
}
