// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.view.ViewGroup
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.ConsoleSession
import net.gamernova.controltogether.GuestSession
import net.gamernova.controltogether.HostShare
import net.gamernova.controltogether.LiveSettings
import net.gamernova.controltogether.LiveStream

// Going live on the screen, with the desktop's words (gui/src/qml/StreamMenuContent.qml, StreamView.qml):
// Go live in the session's menu, which opens the panel with every place (LivePanel.kt), the line of how
// it goes, Scenes and Alerts as the desktop's dock has them, "Viewers see: …" at the top while a scene is
// up. The stream's page is drawn on the stream's own screen (LivePicture), never on this one; the live
// settings come over everything.

/**
 * The viewers' chat beside the game (livechat.html, LiveStream.chatPage): how much of the screen's right side it has.
 * The game, its display and the touch buttons keep to the rest, so nothing of them is ever under it.
 */
object LiveChatRoom {
    var end by mutableStateOf(0.dp)
        internal set
}

/** Leaves the room of the viewers' chat free. */
fun Modifier.besideLiveChat(): Modifier = composed { padding(end = LiveChatRoom.end) }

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
    /** The session's menu (or a panel of it) is open: it has the whole screen, and the viewers' chat waits. */
    menuUp: Boolean = false,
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

    LiveChatBeside(shown = !menuUp)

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

/** The viewers' chat: the right side of a wide screen, the part under the game's picture of an upright one. */
@Composable
private fun LiveChatBeside(shown: Boolean) {
    val screen = LocalCtScreen.current
    val page = LiveStream.chatPage.takeIf { shown }
    val across = screen.width > screen.height
    val width = (screen.width * 0.42f).coerceIn(300.dp, 420.dp)
    SideEffect { LiveChatRoom.end = if (page != null && across) width else 0.dp }
    DisposableEffect(Unit) { onDispose { LiveChatRoom.end = 0.dp } }
    if (page == null) return
    BackHandler { LiveStream.closeChat() }
    // Upright the game lies in the middle of the screen, as wide as it is
    val height = (screen.height / 2 - screen.width * (9f / 32f)).coerceAtLeast(320.dp)
    Box(Modifier.fillMaxSize().then(if (across) Modifier else Modifier.imePadding()), contentAlignment = if (across) Alignment.CenterEnd else Alignment.BottomCenter) {
        key(page) {
            AndroidView(
                factory = {
                    (page.view.parent as? ViewGroup)?.removeView(page.view)
                    // In a view as tall as its content (what Compose makes of none said) a page's 100 % is nothing
                    page.view.layoutParams = ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)
                    page.view
                },
                modifier = (if (across) Modifier.width(width).fillMaxHeight().imePadding() else Modifier.fillMaxWidth().height(height))
                    .background(Ct.ground)
                    // A TV's remote belongs to it while it is open; elsewhere the game keeps the controller
                    .remoteLayer("Chat", active = screen.tv),
            )
        }
    }
}

// ---- going live in the stream menu (StreamMenu.kt), as the desktop's top bar and dock

/** Going live's panel (LivePanel) in the stream menu: open or not. */
@Stable
class LivePanelState {
    var open by mutableStateOf(false)
}

/** One for a stream menu. It opens by itself with the menu when a place of the running stream needs something, as the desktop's. */
@Composable
fun rememberLivePanel(): LivePanelState {
    val state = remember { LivePanelState() }
    LaunchedEffect(Unit) { if (LiveStream.live && LiveStream.placesNow.values.any { it.dead }) state.open = true }
    return state
}

/** Go live in the top bar, beside Back to game: opens the panel under it, with every place. */
@Composable
fun GoLivePill(panel: LivePanelState) {
    val context = LocalContext.current
    remember { LiveStream.init(context); true }
    val live = LiveStream.live
    TopPill(
        if (LiveStream.state == "live") "Live" else if (live) "Going live…" else "Go live", "broadcast", danger = live,
        hint = if (live) "Every place you stream to, and Stop" else "Streams what you see and hear",
    ) { panel.open = !panel.open }
}

/** On air (red), on its way (amber), or why it stopped: in the connection pill. */
@Composable
fun LiveBadge() {
    val state = LiveStream.state
    if (!LiveStream.live && state != "failed") return
    SmBadge(badge(state), if (state == "live") SmTone.Bad else SmTone.Wait, dot = true)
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
