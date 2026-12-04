// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.PI
import kotlin.math.sin

/**
 * Your profile, as the desktop's (gui/src/qml/settings/ProfilePage.qml): the name and picture the
 * others see, whether you host or join; With my controller only for joining; and how the others see
 * you, in the players panel, on the game picture and in the room list and the chat. Two cards side by
 * side where there is room. The start page's You play as opens it.
 */
@Composable
internal fun ProfilePage() {
    val env = LocalSettingsEnv.current ?: return
    val collecting = LocalSettingsCollect.current != null
    val shown = env.name.trim().ifEmpty { "Host" }
    if (collecting) {
        NameAndPicture(env, shown)
        WhenYouJoin()
        return
    }
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        if (maxWidth >= 740.dp) Row(horizontalArrangement = Arrangement.spacedBy(20.dp)) {
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(18.dp)) {
                NameAndPicture(env, shown)
                WhenYouJoin()
            }
            Column(Modifier.weight(1f)) { SeenBy(env, shown) }
        } else Column(verticalArrangement = Arrangement.spacedBy(18.dp)) {
            NameAndPicture(env, shown)
            SeenBy(env, shown)
            WhenYouJoin()
        }
    }
}

@Composable
private fun NameAndPicture(env: SettingsEnv, shown: String) {
    SGroup("Name and picture") {
        SItem("Your picture", "A square picture works best. Without one, the others see your initial.", "avatar photo image profile picture choose remove") {
            Column(Modifier.fillMaxWidth().padding(start = 22.dp, end = 22.dp, top = 26.dp, bottom = 6.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                Box(Modifier.padding(top = 8.dp).size(144.dp), contentAlignment = Alignment.Center) {
                    Box(Modifier.size(144.dp).border(2.dp, Ct.brandFrom.copy(alpha = 0.55f), CircleShape))
                    ProfilePicture(env.avatar, shown, 128.dp)
                    // The same as Choose picture…, for a finger: the button below has the remote
                    Box(
                        Modifier.align(Alignment.BottomEnd).offset(x = (-6).dp, y = (-6).dp).size(40.dp).clip(CircleShape)
                            .background(Ct.buttonFrom).border(3.dp, Ct.card, CircleShape)
                            .focusProperties { canFocus = false }
                            .clickable(role = Role.Button, onClickLabel = "Choose a picture") { env.onPickAvatar() }
                            .semantics { contentDescription = "Choose a picture" },
                        contentAlignment = Alignment.Center,
                    ) { CtIcon("camera", Modifier.size(17.dp)) }
                }
                Row(Modifier.padding(top = 18.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    CtButton("Choose picture…", onClick = env.onPickAvatar, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
                    if (env.avatar != null) CtButton("Remove", primary = false, onClick = env.onClearAvatar, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                }
            }
        }
        SItem("Your name", "No name? The others see “Host” when you host, and “Guest” when you join.", "nickname player name gamertag") {
            Column(Modifier.fillMaxWidth().padding(start = 22.dp, end = 22.dp, top = 14.dp, bottom = 22.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("Your name", color = Ct.textSoft, fontSize = 13.sp, fontWeight = FontWeight.Bold, fontFamily = Jakarta)
                SField(env.name, { env.onName(it.take(32)) }, "Your name, for the other players", Modifier.fillMaxWidth())
                Text("No name? The others see “Host” when you host, and “Guest” when you join.", color = Ct.textDim, fontSize = 12.sp,
                    lineHeight = 16.sp, fontFamily = Jakarta)
            }
        }
    }
}

/** As the desktop's Join page: playing in front of the host's own screen. */
@Composable
private fun WhenYouJoin() {
    val context = LocalContext.current
    val options = remember { net.gamernova.controltogether.Options(context) }
    var only by remember { mutableStateOf(options.controllerOnly) }
    SGroup("When you join") {
        SToggle("With my controller only", "No picture or sound: I sit in front of the same TV", only,
            keywords = "controller only no picture no sound same tv couch") { only = it; options.controllerOnly = it }
    }
}

/** How the others see you: a tile of the players panel (talking), a player on the game picture, a room and a line of the chat. */
@Composable
private fun SeenBy(env: SettingsEnv, shown: String) {
    SGroup("How the others see you") {
        SBlock(Modifier.padding(vertical = 6.dp)) {
            Column(verticalArrangement = Arrangement.spacedBy(16.dp)) {
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Caption("In the players panel")
                    PlayerTile(env, shown)
                }
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Caption("On the game picture and in OBS")
                    Row(
                        Modifier.widthIn(max = 320.dp).height(36.dp).clip(RoundedCornerShape(18.dp)).background(Color.Black.copy(alpha = 0.45f))
                            .border(1.dp, Color.White.copy(alpha = 0.10f), RoundedCornerShape(18.dp)).padding(start = 3.dp, end = 13.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Box(Modifier.size(30.dp).border(2.dp, Ct.good, CircleShape).padding(2.dp)) { ProfilePicture(env.avatar, shown, 26.dp) }
                        Text(shown, color = Ct.text, fontSize = 13.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta, maxLines = 1,
                            overflow = TextOverflow.Ellipsis)
                    }
                }
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Caption("In public rooms and the chat")
                    val bold = SpanStyle(fontWeight = FontWeight.ExtraBold, color = Ct.text)
                    Text(buildAnnotatedString {
                        append("Hosted by ")
                        withStyle(bold) { append(shown) }
                    }, color = Color(0xFFE7E4FA), fontSize = 13.sp, fontFamily = Jakarta)
                    Text(buildAnnotatedString {
                        withStyle(SpanStyle(fontWeight = FontWeight.ExtraBold, color = Color(0xFFB18CFF))) { append(shown) }
                        append("  hi everyone, ready when you are")
                    }, color = Color(0xFFE7E4FA), fontSize = 13.sp, fontFamily = Jakarta)
                }
            }
        }
    }
}

@Composable
private fun Caption(text: String) {
    Text(text, color = Ct.textDim, fontSize = 12.sp, fontWeight = FontWeight.Bold, fontFamily = Jakarta)
}

/** A tile of the players panel while you talk: a green frame and glow, your picture, your name with the bars. */
@Composable
private fun PlayerTile(env: SettingsEnv, shown: String) {
    Box(Modifier.padding(5.dp)) {
        Box(
            Modifier.size(210.dp, 122.dp).border(4.dp, Ct.good.copy(alpha = 0.22f), RoundedCornerShape(17.dp)).padding(3.dp)
                .clip(RoundedCornerShape(14.dp)).background(Ct.good).padding(2.dp)
                .clip(RoundedCornerShape(12.dp)).background(Brush.verticalGradient(listOf(Color(0xFF3B2A73), Color(0xFF1A1538)))),
        ) {
            ProfilePicture(env.avatar, shown, 54.dp, Modifier.align(Alignment.TopCenter).padding(top = 16.dp))
            Row(
                Modifier.align(Alignment.BottomCenter).fillMaxWidth().height(26.dp).background(Color.Black.copy(alpha = 0.62f)).padding(horizontal = 9.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(shown, color = Ct.text, fontSize = 13.sp, fontWeight = FontWeight.ExtraBold, fontFamily = Jakarta, maxLines = 1,
                    overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                Spacer(Modifier.width(6.dp))
                TalkBars()
            }
        }
    }
}

/** Three bars going up and down: somebody is talking (as in the players panel). */
@Composable
private fun TalkBars() {
    val t = rememberInfiniteTransition(label = "talk")
    val phase by t.animateFloat(0f, 1f, infiniteRepeatable(tween(700, easing = LinearEasing), RepeatMode.Restart), label = "phase")
    Row(Modifier.size(13.dp, 11.dp).semantics { contentDescription = "Talking" }, horizontalArrangement = Arrangement.spacedBy(2.dp),
        verticalAlignment = Alignment.Bottom) {
        repeat(3) { i ->
            val k = 0.45f + 0.55f * (0.5f + 0.5f * sin(2 * PI * (phase - i * 0.29f)).toFloat())
            Box(Modifier.width(3.dp).fillMaxHeight(k).clip(RoundedCornerShape(1.5.dp)).background(Ct.good))
        }
    }
}
