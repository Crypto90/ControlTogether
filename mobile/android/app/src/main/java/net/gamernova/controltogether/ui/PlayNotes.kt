// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.Options

/**
 * Over the game picture, as the desktop's stream view: "Weak connection" while more of the packets
 * are lost than Settings › Weak connection allows, and what "With my controller only" means.
 */
@Composable
fun BoxScope.PlayNotes(session: GuestSession) {
    val context = LocalContext.current
    val limit = remember { Options(context).weakWifi }
    val stats by session.stats.collectAsState()
    val loss = stats?.loss ?: -1.0
    if (loss >= 0 && loss > limit) {
        Row(
            Modifier.align(Alignment.TopCenter).padding(top = 58.dp).clip(RoundedCornerShape(999.dp))
                .background(Ct.wait.copy(alpha = 0.18f)).border(1.dp, Ct.wait.copy(alpha = 0.5f), RoundedCornerShape(999.dp))
                .padding(horizontal = 14.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            androidx.compose.foundation.layout.Box(Modifier.size(8.dp).clip(CircleShape).background(Ct.wait))
            Spacer(Modifier.width(8.dp))
            Text("Weak connection", style = MaterialTheme.typography.labelLarge, color = Color(0xFFFDE4A8), fontWeight = FontWeight.Bold)
        }
    }
    if (session.controllerOnly) {
        Column(
            Modifier.align(Alignment.Center).widthIn(max = 420.dp).padding(24.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            Text("Controller only", style = MaterialTheme.typography.headlineSmall, textAlign = TextAlign.Center)
            Text(
                "Controller only: no picture and sound here. Your controller plays along.",
                style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center, modifier = Modifier.padding(top = 6.dp),
            )
        }
    }
}
