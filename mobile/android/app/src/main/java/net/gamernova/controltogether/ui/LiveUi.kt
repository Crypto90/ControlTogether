// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.view.ViewGroup
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.ConsoleSession
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.LiveSettings
import net.gamernova.controltogether.LiveStream

// Going live on the screen, with the desktop's words (gui/src/qml/StreamMenuContent.qml,
// StreamView.qml, settings/StreamingPage.qml, settings/VoicePage.qml): Go live and Stop live in the
// session's menu with the line of how it goes, what is missing for a moment under the buttons,
// Scenes and Alerts as the desktop's dock has them, "Viewers see: …" at the top while a scene is up,
// and the entries in Settings. The stream's page is drawn on the stream's own screen (LivePicture),
// never on this one; the live settings come over everything.

/**
 * Over everything (MainActivity's last): the stream follows what plays; the note of what viewers
 * see, and the live settings page. Also the system's file picker for the live pages.
 */
@Composable
fun LiveHost(
    session: GuestSession?,
    console: ConsoleSession?,
    host: HostShare?,
    name: String,
    game: () -> String,
    relay: Boolean,
    sendPad: () -> Unit,
) {
    val context = LocalContext.current
    remember { LiveStream.init(context); true }
    SideEffect {
        LiveStream.ownName = name
        LiveStream.game = game
        LiveStream.relay = relay
        LiveStream.resendPad = sendPad
    }
    LaunchedEffect(session) { LiveStream.setGuest(session) }
    LaunchedEffect(console) { LiveStream.setConsole(console) }
    LaunchedEffect(host) { LiveStream.setHost(host) }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { LiveStream.picked(it) }
    DisposableEffect(picker) {
        LiveStream.picker = { types -> runCatching { picker.launch(types) }.onFailure { LiveStream.picked(null) } }
        onDispose { LiveStream.picker = null }
    }
    val density = LocalDensity.current.density
    // The size of the display on this screen, for the stream's display (laid out as tall)
    Box(Modifier.fillMaxSize().onSizeChanged { LiveStream.setView(it.width / density.toDouble(), it.height / density.toDouble()) })

    val stage = LiveStream.stage
    val shown = LiveStream.sceneShown
    if (stage != null && shown != "game") {
        val title = LiveStream.scenes.firstOrNull { it.first == shown }?.second ?: shown
        Box(Modifier.fillMaxSize().statusBarsPadding().padding(top = 16.dp), contentAlignment = Alignment.TopCenter) {
            Box(
                Modifier
                    .clip(RoundedCornerShape(999.dp))
                    .background(Color(14, 11, 30).copy(alpha = 0.88f))
                    .border(1.dp, Color(245, 185, 66).copy(alpha = 0.55f), RoundedCornerShape(999.dp))
                    .height(40.dp)
                    .padding(horizontal = 20.dp),
                contentAlignment = Alignment.Center,
            ) {
                Text("Viewers see: $title", color = Color(0xFFFDE4A8), fontSize = 14.sp, fontWeight = FontWeight.Bold)
            }
        }
    }

    val page = LiveStream.settingsPage
    // A page of Settings (ui/SettingsWeb.kt) is shown there
    if (page != null && !LiveStream.settingsEmbedded) {
        BackHandler { LiveStream.closeSettings() }
        key(page) {
            AndroidView(
                factory = {
                    (page.view.parent as? ViewGroup)?.removeView(page.view)
                    page.view
                },
                modifier = Modifier.fillMaxSize().background(Ct.ground).statusBarsPadding().navigationBarsPadding().imePadding()
                    .remoteLayer("Live streaming"),
            )
        }
    }
}

/** Going live in the session's menu (a friend's session, one's own console or game computer, hosting it). */
@Composable
fun LiveMenuSection(close: () -> Unit = {}) {
    val context = LocalContext.current
    remember { LiveStream.init(context); true }
    var scenesOpen by remember { mutableStateOf(false) }
    var alertsOpen by remember { mutableStateOf(false) }
    val state = LiveStream.state
    val live = LiveStream.live
    val stage = LiveStream.stage
    val alerts = LiveStream.alerts
    val loggedIn = LiveSettings.string(context, "twitch/login").isNotEmpty()
    val waiting = alerts.optInt("waiting") + if (alerts.optJSONObject("current") != null) 1 else 0
    val paused = alerts.optBoolean("paused")
    val server = if (LiveSettings.string(context, "live/service") == "custom") LiveSettings.string(context, "live/server") else "Twitch"

    Column(Modifier.fillMaxWidth().padding(top = 10.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        if (live || state == "failed") {
            val colour = if (state == "live") Ct.bad else Ct.wait
            Row(
                Modifier.clip(RoundedCornerShape(999.dp)).background(colour.copy(alpha = 0.14f)).padding(horizontal = 12.dp, vertical = 6.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Box(Modifier.size(8.dp).clip(CircleShape).background(colour))
                Text(badge(state), color = colour, fontSize = 13.sp, fontWeight = FontWeight.Bold, maxLines = 2)
            }
        }
        ButtonRow {
            LiveButton(if (live) "Stop live" else "Go live", danger = live, hint = "Streams what you see and hear to $server") {
                if (LiveStream.live) LiveStream.stop() else LiveStream.start()
            }
            if (stage != null) {
                CtButton("Scenes", primary = LiveStream.sceneShown != "game", onClick = { scenesOpen = !scenesOpen; alertsOpen = false })
                if (loggedIn)
                    CtButton(if (waiting > 0) "Alerts · $waiting" else "Alerts", primary = paused, onClick = { alertsOpen = !alertsOpen; scenesOpen = false })
            }
            CtButton("Live streaming", primary = false, onClick = { close(); LiveStream.openSettings(context) })
        }
        val problem = LiveStream.problem
        if (problem.isNotEmpty()) {
            Text(
                problem,
                color = Color(0xFFFFC2D1), fontSize = 13.sp, fontWeight = FontWeight.Bold,
                modifier = Modifier
                    .clip(RoundedCornerShape(12.dp))
                    .background(Color(14, 11, 30).copy(alpha = 0.92f))
                    .border(1.dp, Color(0.94f, 0.27f, 0.43f).copy(alpha = 0.55f), RoundedCornerShape(12.dp))
                    .padding(horizontal = 14.dp, vertical = 8.dp),
            )
        }
        if (scenesOpen && stage != null) {
            LiveList {
                LiveStream.scenes.forEach { (id, title) ->
                    LiveEntry(if (id == "game" && LiveStream.talkOnly) "Plain view" else title, chosen = LiveStream.sceneChosen == id) {
                        LiveStream.showScene(id)
                        close()
                    }
                }
                if (LiveStream.sceneChosen == "lobby") {
                    // The lobby's switch (the desktop's, in its head on the screen): the stream follows it
                    HorizontalDivider(color = Ct.line, modifier = Modifier.padding(vertical = 4.dp))
                    LiveEntry("Grid") { LiveStream.lobbyLayout("grid") }
                    LiveEntry("Who talks") { LiveStream.lobbyLayout("talker") }
                }
                HorizontalDivider(color = Ct.line, modifier = Modifier.padding(vertical = 4.dp))
                LiveEntry("Start the countdown again") { LiveStream.restartCountdown() }
            }
        }
        if (alertsOpen && stage != null) {
            val current = alerts.optJSONObject("current") != null
            val actions = alerts.optJSONObject("actions")?.optBoolean("enabled") ?: false
            LiveList {
                LiveEntry("Skip this alert", enabled = current) { LiveStream.alertCommand("skip") }
                LiveEntry("Clear all ($waiting)", enabled = waiting > 0) { LiveStream.alertCommand("clear") }
                LiveEntry(if (paused) "Show alerts again" else "Hold alerts for now") { LiveStream.alertCommand(if (paused) "resume" else "pause") }
                if (actions) LiveEntry("Stop viewer actions") { LiveStream.alertCommand("stopActions") }
                HorizontalDivider(color = Ct.line, modifier = Modifier.padding(vertical = 4.dp))
                LiveEntry("Test an alert") { LiveStream.testAlert() }
            }
        }
    }
}

// ---- going live in the stream menu (StreamMenu.kt), as the desktop's top bar and dock

/** Go live (Stop live while live) in the top bar, beside Back to game. */
@Composable
fun GoLivePill() {
    val context = LocalContext.current
    remember { LiveStream.init(context); true }
    val live = LiveStream.live
    val server = if (LiveSettings.string(context, "live/service") == "custom") LiveSettings.string(context, "live/server") else "Twitch"
    TopPill(if (live) "Stop live" else "Go live", "broadcast", danger = live, hint = "Streams what you see and hear to $server") {
        if (LiveStream.live) LiveStream.stop() else LiveStream.start()
    }
}

/** On air (red), on its way (amber), or why it stopped: in the connection pill. */
@Composable
fun LiveBadge() {
    val state = LiveStream.state
    if (!LiveStream.live && state != "failed") return
    SmBadge(badge(state), if (state == "live") SmTone.Bad else SmTone.Wait, dot = true)
}

/** What is missing for going live, under the top bar for a moment. */
@Composable
fun LiveProblem() {
    val problem = LiveStream.problem
    if (problem.isEmpty()) return
    Text(
        problem,
        color = Color(0xFFFFC2D1), fontSize = 13.sp, fontWeight = FontWeight.Bold,
        modifier = Modifier
            .padding(top = 8.dp)
            .clip(RoundedCornerShape(12.dp))
            .background(Color(14, 11, 30).copy(alpha = 0.92f))
            .border(1.dp, Color(0.94f, 0.27f, 0.43f).copy(alpha = 0.55f), RoundedCornerShape(12.dp))
            .padding(horizontal = 14.dp, vertical = 8.dp),
    )
}

/**
 * Scenes and Alerts in the dock, as the desktop's: what viewers see instead of the game (Starting
 * soon, Be right back…), the lobby's layout; Twitch's alerts and a pause. Only while a stream page
 * is there (live, or the stream's display ready).
 */
@Composable
fun LiveDockMenus() {
    val context = LocalContext.current
    remember { LiveStream.init(context); true }
    if (LiveStream.stage == null) return
    DockMenu("broadcast", "Scenes", checked = LiveStream.sceneShown != "game") { close ->
        LiveStream.scenes.forEach { (id, title) ->
            SmEntry(if (id == "game" && LiveStream.talkOnly) "Plain view" else title, chosen = LiveStream.sceneChosen == id) {
                LiveStream.showScene(id)
                close()
            }
        }
        if (LiveStream.sceneChosen == "lobby") {
            SmMenuLine()
            SmEntry("Grid") { LiveStream.lobbyLayout("grid") }
            SmEntry("Who talks") { LiveStream.lobbyLayout("talker") }
        }
        SmMenuLine()
        SmEntry("Start the countdown again", icon = "refresh") { LiveStream.restartCountdown(); close() }
    }
    val loggedIn = LiveSettings.string(context, "twitch/login").isNotEmpty()
    if (!loggedIn) return
    val alerts = LiveStream.alerts
    val waiting = alerts.optInt("waiting") + if (alerts.optJSONObject("current") != null) 1 else 0
    val paused = alerts.optBoolean("paused")
    DockMenu("heart", if (waiting > 0) "Alerts · $waiting" else "Alerts", checked = paused) { close ->
        val current = alerts.optJSONObject("current") != null
        val actions = alerts.optJSONObject("actions")?.optBoolean("enabled") ?: false
        SmEntry("Skip this alert", icon = "forward", enabled = current) { LiveStream.alertCommand("skip") }
        SmEntry("Clear all ($waiting)", icon = "trash", enabled = waiting > 0) { LiveStream.alertCommand("clear") }
        SmEntry(if (paused) "Show alerts again" else "Hold alerts for now", icon = if (paused) "play" else "moon") {
            LiveStream.alertCommand(if (paused) "resume" else "pause")
        }
        if (actions) SmEntry("Stop viewer actions", icon = "close") { LiveStream.alertCommand("stopActions") }
        SmMenuLine()
        SmEntry("Test an alert", icon = "heart") { LiveStream.testAlert(); close() }
    }
}

/** The desktop's badge: "LIVE 12:34 · 4.5 Mbps · 3 left out", "Going live…", … */
private fun badge(state: String): String {
    val s = LiveStream.stats
    return when (state) {
        "live" -> {
            val secs = s.optInt("seconds")
            val parts = mutableListOf("LIVE ${secs / 60}:${"%02d".format(secs % 60)}", "%.1f Mbps".format(java.util.Locale.ROOT, s.optInt("kbps") / 1000.0))
            val dropped = s.optInt("dropped")
            if (dropped > 0) parts.add("$dropped left out")
            parts.joinToString(" · ")
        }
        "connecting" -> "Going live…"
        "reconnecting" -> "Live: connecting again…"
        else -> {
            val error = s.optString("error")
            "Not live: ${error.ifEmpty { "the stream stopped" }}"
        }
    }
}

/** The desktop's pill: red while live ("danger"), quiet otherwise, with the broadcast mark. */
@Composable
private fun LiveButton(text: String, danger: Boolean, hint: String, onClick: () -> Unit) {
    val shape = RoundedCornerShape(999.dp)
    // On a TV the focused one glows in the app's focus colour, as the app's own buttons
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    Row(
        Modifier
            .clip(shape)
            .background(if (danger) Ct.bad else if (focused) Ct.raised else Ct.cardHigh)
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else if (danger) Color.Transparent else Ct.lineStrong, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .semantics { contentDescription = "$text. $hint" }
            .padding(horizontal = 18.dp, vertical = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        BroadcastMark(Modifier.size(16.dp))
        Text(text, color = Color.White, fontSize = 15.sp, fontWeight = FontWeight.Bold, maxLines = 1)
    }
}

/** A dot with its waves to both sides: going live. */
@Composable
private fun BroadcastMark(modifier: Modifier) {
    Canvas(modifier) {
        val c = Offset(size.width / 2, size.height / 2)
        val stroke = Stroke(width = size.minDimension * 0.11f, cap = StrokeCap.Round)
        drawCircle(Color.White, radius = size.minDimension * 0.12f, center = c)
        for ((i, r) in listOf(0.27f, 0.45f).withIndex()) {
            val radius = size.minDimension * r
            val tl = Offset(c.x - radius, c.y - radius)
            val box = Size(radius * 2, radius * 2)
            val alpha = if (i == 0) 1f else 0.75f
            drawArc(Color.White.copy(alpha = alpha), startAngle = 140f, sweepAngle = 80f, useCenter = false, topLeft = tl, size = box, style = stroke)
            drawArc(Color.White.copy(alpha = alpha), startAngle = -40f, sweepAngle = 80f, useCenter = false, topLeft = tl, size = box, style = stroke)
        }
    }
}

@Composable
private fun LiveList(content: @Composable () -> Unit) {
    Column(
        Modifier
            .widthIn(max = 420.dp)
            .fillMaxWidth()
            .clip(RoundedCornerShape(14.dp))
            .background(Ct.popup)
            .border(1.dp, Ct.lineStrong, RoundedCornerShape(14.dp))
            .padding(6.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp),
    ) { content() }
}

@Composable
private fun LiveEntry(text: String, chosen: Boolean = false, enabled: Boolean = true, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    Row(
        Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(if (focused) Ct.raised else Color.Transparent)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, RoundedCornerShape(10.dp))
            .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            text, fontSize = 14.sp, fontWeight = if (chosen) FontWeight.Bold else FontWeight.Normal,
            color = if (enabled) Ct.text else Ct.textDim, modifier = Modifier.weight(1f),
        )
        if (chosen) {
            Spacer(Modifier.size(8.dp))
            Canvas(Modifier.size(13.dp)) {
                val p = Path().apply {
                    moveTo(size.width * 0.12f, size.height * 0.55f)
                    lineTo(size.width * 0.4f, size.height * 0.82f)
                    lineTo(size.width * 0.9f, size.height * 0.2f)
                }
                drawPath(p, Ct.focus, style = Stroke(width = size.minDimension * 0.16f, cap = StrokeCap.Round))
            }
        }
    }
}

/**
 * In Settings: Live streaming (its six pages, livesettings.html). "When others go live › Leave me out of
 * their streams" is Voice & webcam's (GuestSettings.kt), one place for it as in the desktop's.
 */
@Composable
fun LiveSettingsGroups() {
    val context = LocalContext.current
    remember { LiveStream.init(context); true }
    Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(14.dp)) {
        LiveGroup("Live streaming") {
            LiveOption(
                "Live streaming",
                "Stream what you see and hear to Twitch, straight from this device, without OBS. Host and guests each go live on their own; everybody in the session sees who is live.",
            ) {
                CtButton("Open", onClick = { LiveStream.openSettings(context) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
    }
}

@Composable
private fun LiveGroup(title: String, content: @Composable () -> Unit) {
    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        SectionTitle(title)
        CtCard { content() }
    }
}

/** One option: a clear title, a line that explains it, and its control (as Settings' own). */
@Composable
private fun LiveOption(title: String, text: String, control: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Text(title, style = MaterialTheme.typography.titleSmall)
        Text(text, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp))
        Box(Modifier.padding(top = 8.dp)) { control() }
    }
}
