// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import net.gamernova.controltogether.HostQueue
import net.gamernova.controltogether.QueueEntry
import net.gamernova.controltogether.QueueRunner
import net.gamernova.controltogether.QueueTexts
import net.gamernova.controltogether.QueueView
import org.json.JSONObject

/*
 * A streamer's viewer queue (docs/viewer-queue.md) in the app: the viewer's card while waiting in line, as
 * the page's (web/js/app.js renderQueue) and the desktop's (JoinDialog.qml queueCard) say it; and the
 * streamer's screen while hosting, as the desktop's ViewerQueueWindow.qml, also for a guest the host lets run
 * its queue for their stream ("A guest runs the queue"). There is no Round over key here.
 */

/** The queue's tint: the desktop's purple card. */
private val QueuePurple = Color(140, 82, 255)

/** The headline of the waiting card, word for word as the page's and the desktop's. */
internal fun queueTitle(q: QueueView): String {
    val host = q.host.ifEmpty { "the streamer" }
    return when (q.state) {
        "called" -> "Your turn: joining…"
        "next" -> "You're next"
        "playing" -> "You're playing"
        "missed" -> "You missed your turn"
        "done" -> "Your turn is over. Thanks for playing!"
        "removed" -> "You're no longer in line"
        "closed" -> "Nobody new gets in line right now"
        "gone" -> "This queue has ended"
        "full" -> "The line is full"
        else -> if (q.place > 0) "You're number ${q.place} in $host's line" else "Getting in line…"
    }
}

/**
 * Waiting in a streamer's viewer queue: the place, "You're next", the code to type in their Twitch chat (only
 * where their app reads it), who plays and who is next, what one may use while playing, Leave the line. The app
 * joins by itself when it is one's turn. Back leaves the app in the background, the place kept.
 */
@Composable
fun QueueWaitScreen(q: QueueView, viewerName: String, problem: String, onLeave: () -> Unit, onNewCode: () -> Unit, onBack: () -> Unit) {
    val context = LocalContext.current
    val screen = LocalCtScreen.current
    BackHandler { onBack() }
    val host = q.host.ifEmpty { "the streamer" }
    var copied by remember { mutableStateOf(false) }
    LaunchedEffect(copied) { if (copied) { delay(1500); copied = false } }
    Box(
        Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Ct.ground, Ct.field))).statusBarsPadding().navigationBarsPadding()
            .remoteLayer("the viewer queue"),
        contentAlignment = Alignment.Center,
    ) {
        Column(
            Modifier.verticalScroll(rememberScrollState()).padding(horizontal = pageGutter(screen), vertical = 18.dp).widthIn(max = 540.dp)
                .clip(RoundedCornerShape(18.dp)).background(QueuePurple.copy(alpha = 0.07f))
                .border(1.dp, QueuePurple.copy(alpha = 0.35f), RoundedCornerShape(18.dp)).padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(46.dp).clip(RoundedCornerShape(14.dp)).background(QueuePurple.copy(alpha = 0.18f)), contentAlignment = Alignment.Center) {
                    CtIcon("door", Modifier.size(22.dp), color = Color(0xFFCDB8FF))
                }
                Spacer(Modifier.width(14.dp))
                Column(Modifier.weight(1f)) {
                    PanelLabel(if (q.channel.isNotEmpty()) "$host · live on Twitch" else host)
                    Text(queueTitle(q), color = Ct.text, fontSize = 19.sp, fontWeight = FontWeight.ExtraBold, modifier = Modifier.padding(top = 2.dp))
                    if (!q.over && q.seats > 0 && q.state != "joining")
                        Text(listOf(q.title, (if (q.seats == 1) "1 viewer plays" else "${q.seats} viewers play") + " in each round", "${q.count} in line")
                            .filter { it.isNotEmpty() }.joinToString(" · "), color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(top = 2.dp))
                }
            }
            if (!q.over) {
                // The code proves the name in the chat (Twitch, YouTube, TikTok): shown until the streamer's app heard it (only where it reads its chat)
                if (!q.twitch && q.code.isNotEmpty() && q.chat) {
                    Text("Type this in $host's chat", color = Ct.textSoft, fontSize = 13.sp, fontWeight = FontWeight.Bold)
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                        Box(Modifier.clip(RoundedCornerShape(12.dp)).background(Ct.field).border(1.5.dp, Color(183, 155, 255, 153), RoundedCornerShape(12.dp))
                            .padding(horizontal = 14.dp, vertical = 8.dp)) {
                            Text("!join ${q.code}", color = Ct.text, fontSize = 20.sp, fontWeight = FontWeight.Black, fontFamily = FontFamily.Monospace)
                        }
                        CtButton(if (copied) "Copied" else "Copy", icon = if (copied) "check" else "copy", onClick = {
                            copyText(context, "Code", "!join ${q.code}")
                            copied = true
                        }, padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                    }
                    Text(if (q.onlyTwitch) "Only viewers with a name from the chat get a turn here. The code shows the queue which name is yours, so nobody can take your place."
                        else "The code shows the queue which name in the chat is yours, so nobody can take your place. Without it you wait as \"${q.name.ifEmpty { viewerName.ifEmpty { "Viewer" } }}\".",
                        color = Ct.textDim, fontSize = 12.5.sp)
                } else if (q.twitch) {
                    Text("In line as ${q.name}, proven in the chat.", color = Ct.textDim, fontSize = 12.5.sp)
                    if (q.newCode) CtButton("Not you? Get a new code", primary = false, onClick = onNewCode)
                }
                if (q.playing.isNotEmpty() || q.next.isNotEmpty())
                    Text("Playing: ${q.playing.joinToString(", ").ifEmpty { "–" }}   ·   Next: ${q.next.joinToString(", ").ifEmpty { "–" }}",
                        color = Ct.textSoft, fontSize = 12.5.sp)
                Text((if (q.rights.isNotEmpty()) "While you play: microphone ${if (q.microphone) "on" else "off"}, webcam ${if (q.camera) "on" else "off"}, " +
                    "chat ${if (q.chatOn) "on" else "off"}. " else "") +
                    "Keep the app open: you hear a sound when you're next, and it joins by itself when it's your turn.",
                    color = Ct.textDim, fontSize = 12.5.sp)
            }
            val error = problem.ifEmpty { q.error }
            if (error.isNotEmpty()) Text(error, color = if (q.over) Ct.textSoft else Ct.wait, fontSize = 12.5.sp)
            Row {
                CtButton(if (q.over) "OK" else "Leave the line", primary = false, icon = if (q.over) "check" else "leave", onClick = onLeave)
            }
        }
    }
}

/**
 * Opens the streamer's screen of the viewer queue over everything (MainActivity draws it while hosting, and for a
 * guest the host lets run its queue).
 */
object ViewerQueueNav {
    var open by mutableStateOf(false)
}

/** The room panel's row: the viewer queue, on or off, who runs it, and Open (for the host, and for a guest who runs the host's). */
@Composable
fun ColumnScope.ViewerQueueRow(queue: HostQueue) {
    PanelRow("Viewer queue", QueueTexts.row(queue), textColor = if (queue.on) Ct.good else Ct.textSoft) {
        PanelPill("Open", "people") { ViewerQueueNav.open = true }
    }
}

/** "Since 9 min · phone" and the like, under a name (the desktop's about()). */
private fun about(e: QueueEntry): String {
    val how = when (e.kind) { "phone" -> "phone"; "app" -> "app"; else -> "browser" }
    return when (e.state) {
        "called" -> "Called, coming in · $how"
        "playing" -> if (e.away) "Connection lost, may come back" else "Plays · $how"
        else -> (if (e.ready) "Controller ready" else "No controller yet") + " · " + how
    }
}

/** One right of one viewer: lit when allowed, struck through when not, an amber dot when changed for this one. */
@Composable
private fun RightButton(icon: String, allowed: Boolean, own: Boolean, label: String, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    Box(
        Modifier.focusRing(focused, 10.dp).size(width = 44.dp, height = 36.dp).clip(RoundedCornerShape(10.dp))
            .background(if (allowed) QueuePurple.copy(alpha = 0.26f) else Color.White.copy(alpha = 0.04f))
            .border(if (own) 1.5.dp else 0.dp, if (own) Ct.wait else Color.Transparent, RoundedCornerShape(10.dp))
            .pressable(interaction, true, role = Role.Checkbox, onClick = onClick)
            .semantics { contentDescription = label + if (allowed) ": on" else ": off" },
        contentAlignment = Alignment.Center,
    ) {
        CtIcon(icon, Modifier.size(17.dp), color = if (allowed) Color(0xFFE4D8FF) else Color(0xFF6D6790))
        if (!allowed) Box(Modifier.width(22.dp).height(2.dp).graphicsLayer { rotationZ = -45f }.background(Color(0xFF8D87B0)))
    }
}

/** One viewer: its place, its letter, its name, what it is doing, its three rights, and out. */
@Composable
private fun ViewerRow(host: QueueRunner, e: QueueEntry, numbered: Boolean) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        if (numbered) Text(if (e.place > 0) "${e.place}" else "", color = Ct.textDim, fontSize = 13.sp, fontWeight = FontWeight.ExtraBold,
            modifier = Modifier.width(22.dp), textAlign = androidx.compose.ui.text.style.TextAlign.Center)
        val letter = e.name.ifEmpty { "?" }
        Box(Modifier.size(32.dp).clip(CircleShape).background(Color.hsl(((letter[0].code * 37) % 360).toFloat(), 0.65f, 0.62f)), contentAlignment = Alignment.Center) {
            Text(letter.take(1).uppercase(), color = Color(0xFF120E26), fontSize = 14.sp, fontWeight = FontWeight.Black)
        }
        Column(Modifier.weight(1f)) {
            Text(e.name, color = Ct.text, fontSize = 14.5.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(about(e), fontSize = 11.5.sp, fontWeight = FontWeight.SemiBold, maxLines = 1, overflow = TextOverflow.Ellipsis,
                color = if (e.state == "playing" && e.away) Ct.wait else if (e.ready || e.state == "playing") Color(0xFF9CE9C8) else Color(0xFFF3CF86))
        }
        RightButton("mic", e.mic, e.ownMic, "Microphone for ${e.name}") { host.queueOwn(e.id, 0, !e.mic) }
        RightButton("camera", e.camera, e.ownCamera, "Webcam for ${e.name}") { host.queueOwn(e.id, 1, !e.camera) }
        RightButton("chat", e.chat, e.ownChat, "Chat for ${e.name}") { host.queueOwn(e.id, 2, !e.chat) }
        SquareButton("close", if (numbered) "Take ${e.name} out of the line" else "End ${e.name}'s turn", size = 36.dp) { host.queueRemove(e.id) }
    }
}

/** A box of the screen: who plays, who waits, everybody's rights. */
@Composable
private fun QueueBox(tint: Boolean, content: @Composable ColumnScope.() -> Unit) {
    Column(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp))
            .background(if (tint) QueuePurple.copy(alpha = 0.06f) else Color.White.copy(alpha = 0.025f))
            .border(1.dp, if (tint) QueuePurple.copy(alpha = 0.4f) else Ct.line, RoundedCornerShape(16.dp)).padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp), content = content,
    )
}

/**
 * The streamer's viewer queue while hosting, as the desktop's ViewerQueueWindow: through a relay or why not, On,
 * the link with Copy, what everybody from the queue may use, who plays now with Round over and Keep them a round,
 * who waits with each one's rights and a cross, and how the turns work. The same for a guest the host lets run
 * its queue for their stream (`host` is that guest's session then: its presses go to the host); the host sees
 * who runs it, with Take it back.
 */
@Composable
fun ViewerQueueScreen(host: QueueRunner, onClose: () -> Unit) {
    val context = LocalContext.current
    val q by host.queueNow.collectAsState()
    var copied by remember { mutableStateOf(false) }
    LaunchedEffect(copied) { if (copied) { delay(1500); copied = false } }
    // The round's clock goes on between states
    var tick by remember { mutableLongStateOf(0L) }
    LaunchedEffect(q.on) { while (q.on) { delay(1000); tick++ } }
    val since = remember(q, tick) { android.os.SystemClock.uptimeMillis() - q.receivedMs }
    fun choose(key: String, value: Any) = host.queueSet(JSONObject().put(key, value))
    PageFrame(
        title = "Viewer queue",
        onBack = onClose,
        bar = {
            TitleRow("Viewer queue", onClose) {
                Spacer(Modifier.weight(1f))
                val interaction = remember { MutableInteractionSource() }
                Row(
                    Modifier.clip(RoundedCornerShape(12.dp))
                        .pressable(interaction, q.allowed || q.on, role = Role.Switch) { host.queueOn(!q.on) }
                        .padding(horizontal = 8.dp, vertical = 6.dp),
                    verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp),
                ) {
                    Text(if (q.on) "On" else "Off", color = if (q.allowed || q.on) Ct.text else Ct.textDim, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold)
                    SmSwitchLook(q.on)
                }
            }
            Text(QueueTexts.subtitle(q), color = Ct.textSoft, fontSize = 12.sp, modifier = Modifier.padding(start = 60.dp))
        },
    ) {
        Column(
            Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = pageGutter(LocalCtScreen.current), vertical = 14.dp)
                .widthIn(max = 720.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            // Through a relay, or why not
            val good = q.allowed && q.error.isEmpty()
            Text(
                QueueTexts.relay(q),
                color = if (good) Color(0xFFBFF3DD) else Color(0xFFF6D28D), fontSize = 12.5.sp, fontWeight = FontWeight.SemiBold,
                modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp))
                    .background(if (good) Color(52, 211, 153, 18) else Color(245, 185, 66, 20))
                    .border(1.dp, if (good) Color(52, 211, 153, 71) else Color(245, 185, 66, 77), RoundedCornerShape(12.dp))
                    .padding(horizontal = 12.dp, vertical = 9.dp),
            )

            // A guest runs it for their stream: the host still may press everything, and take it back
            QueueTexts.banner(q)?.let { banner ->
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    Text(banner, color = Color(0xFFD9CBFF), fontSize = 13.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
                    PanelPill("Take it back", "people", height = 38.dp) { host.queueTakeBack() }
                }
            }

            // The way in
            PanelLabel("Your link")
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(
                    q.link.ifEmpty { "Turn the queue on to get its link" }, color = Color(0xFFE4DCFF), fontSize = 13.sp, fontWeight = FontWeight.Bold,
                    fontFamily = FontFamily.Monospace, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f).clip(RoundedCornerShape(10.dp)).background(Ct.field).border(1.dp, Ct.lineStrong, RoundedCornerShape(10.dp))
                        .padding(horizontal = 12.dp, vertical = 10.dp),
                )
                if (q.link.isNotEmpty()) PanelPill(if (copied) "Copied" else "Copy", if (copied) "check" else "copy", height = 38.dp) {
                    copyText(context, "Viewer queue", q.link)
                    copied = true
                }
            }
            PanelHint(if (q.roomLink) "Your room link leads to the queue while it is on; the stream shows it with a QR code for phones."
                else "Without a room link of your own (a membership) the link is a long one; the stream shows it with a QR code for phones.")

            PanelHint("Viewers type !join and the code their page shows in your chat while you are live: that proves their name.")

            // For everybody
            QueueBox(tint = false) {
                Text("For everybody from the queue", color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold)
                Text("What each one gets; a change here goes to all at once. In the lists, a tap changes it for one.", color = Ct.textDim, fontSize = 11.5.sp)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    listOf(Triple("mic", "Mic", q.mic), Triple("camera", "Webcam", q.camera), Triple("chat", "Chat", q.chat)).forEach { (key, title, on) ->
                        val interaction = remember { MutableInteractionSource() }
                        val focused by interaction.collectIsFocusedAsState()
                        Row(
                            Modifier.weight(1f).focusRing(focused, 12.dp).clip(RoundedCornerShape(12.dp)).background(Color.White.copy(alpha = 0.04f))
                                .border(1.dp, Ct.line, RoundedCornerShape(12.dp))
                                .pressable(interaction, true, role = Role.Switch) { choose(key, !on) }.padding(horizontal = 10.dp, vertical = 8.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(title, color = Ct.text, fontSize = 13.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f), maxLines = 1)
                            SmSwitchLook(on)
                        }
                    }
                }
            }

            if (q.on) {
                // Who plays
                QueueBox(tint = true) {
                    val round = QueueTexts.round(q, since)
                    Text("Playing now" + if (round.isNotEmpty()) "  ·  $round" else "",
                        color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold)
                    if (q.playing.isEmpty()) Text(if (q.waiting == 0) "Nobody yet. As soon as somebody is in line, they are called." else "Calling the first ones…",
                        color = Ct.textDim, fontSize = 12.5.sp)
                    q.playing.forEach { e -> androidx.compose.runtime.key(e.id) { ViewerRow(host, e, numbered = false) } }
                    ButtonRow(Modifier.padding(top = 4.dp), spacing = 10.dp) {
                        CtButton(if (q.waiting > 0) "Round over: next ${minOf(q.seats, q.waiting)}" else "Round over", icon = "skip",
                            enabled = q.waiting > 0 || q.playing.isNotEmpty(), onClick = { host.queueRoundOver() },
                            padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                        CtButton("Keep them a round", primary = false, icon = "clock", enabled = q.playing.isNotEmpty(), onClick = { host.queueKeepRound() },
                            padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                    }
                }
                // Who waits
                QueueBox(tint = false) {
                    Text("In line  ·  ${q.waiting}" + if (q.subscribersFirst) " · subscribers and VIPs first" else "", color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold)
                    if (q.waiting == 0) Text("Nobody waits. Put the link on your stream.", color = Ct.textDim, fontSize = 12.5.sp)
                    q.line.forEach { e -> androidx.compose.runtime.key(e.id) { ViewerRow(host, e, numbered = true) } }
                }
            }

            // How it works
            PanelLabel("Turns")
            val most = maxOf(1, q.seatsMost)
            val seats = q.seats.coerceIn(1, most)
            PanelRow("Viewers at once", if (seats > 4) "Many games only see 4 controllers. On a console, everybody plays on the one controller."
                else "How many play with you in one round; on a console they share your one controller.") {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    SquareButton("minus", "Fewer", enabled = seats > 1) { choose("seats", seats - 1) }
                    Text("$seats", color = Ct.text, fontSize = 18.sp, fontWeight = FontWeight.ExtraBold, modifier = Modifier.widthIn(min = 22.dp),
                        textAlign = androidx.compose.ui.text.style.TextAlign.Center)
                    SquareButton("plus", "More", enabled = seats < most) { choose("seats", seats + 1) }
                }
            }
            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("A turn lasts", color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold)
                val lengths = listOf(5, 15, 30, 0)
                SmSegmented(listOf("5 min", "15 min", "30 min", "No limit"), lengths.indexOf(q.turnMinutes).let { if (it < 0) 3 else it }) {
                    choose("turnMinutes", lengths[it])
                }
                PanelHint(if (q.turnMinutes == 0) "No limit: until you press Round over, for whole rounds of a game." else "The round ends by itself; Round over ends it sooner.")
            }
            PanelSwitch("Subscribers first", "Subscribers, VIPs and moderators go ahead of the others", q.subscribersFirst) { choose("subscribersFirst", it) }
            PanelSwitch("Skip who isn't there", "Who does not come in within a minute of being called loses the turn", q.skipAbsent) { choose("skipAbsent", it) }
            PanelSwitch("Only with a name from the chat", if (q.twitchOnly) "Only who typed !join and their code in your chat is called" else "Off: a name typed on the page gets a turn too",
                q.twitchOnly) { choose("twitchOnly", it) }
            if (q.on) PanelSwitch("Newcomers may get in line", if (q.open) "Switch off to let only who waits play" else "Closed: nobody new gets in line", q.open) {
                choose("open", it)
            }
            Spacer(Modifier.height(8.dp))
        }
    }
}
