// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.annotation.SuppressLint
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.webkit.WebResourceRequest
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.wrapContentSize
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.ConsoleSession
import net.gamernova.controltogether.ConsoleStore
import net.gamernova.controltogether.FoundConsole
import net.gamernova.controltogether.FoundGameComputer
import net.gamernova.controltogether.MyGameComputer
import net.gamernova.controltogether.MyConsole
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.PadState
import net.gamernova.controltogether.Psn
import net.gamernova.controltogether.PsnAway
import org.json.JSONObject

@Composable
private fun fieldColors() = OutlinedTextFieldDefaults.colors(
    focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
    focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
    cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
)

/**
 * Your PS5 or PS4, on the start page as the desktop's Your consoles: the consoles this app is
 * registered with (resting or ready), the ones the network shows, one added by its address; away
 * from home, the registered ones PSN reaches (PsnAway), as the desktop's "Play via PSN" entries
 * for consoles not on the network.
 */
@Composable
fun ConsolesCard(
    mine: List<MyConsole>,
    found: Map<String, FoundConsole>,
    onPlay: (MyConsole) -> Unit,
    onWake: (MyConsole) -> Unit,
    onRegister: (FoundConsole) -> Unit,
    onForget: (MyConsole) -> Unit,
    onAddress: (String) -> Unit,
    /** Playing it away from home, through PSN. */
    onPlayAway: (MyConsole) -> Unit = {},
    /** Consoles on this network that are not one's own, hidden from here (Settings › Your consoles shows them again). */
    hidden: List<net.gamernova.controltogether.OwnSettings.Hidden> = emptyList(),
    onHide: (FoundConsole) -> Unit = {},
    /** Its login PIN, entered for it when it asks (the desktop's PIN on the card). */
    onPin: (MyConsole) -> Unit = {},
) {
    val away = PsnAway.get(LocalContext.current)
    var hiding by remember { mutableStateOf<FoundConsole?>(null) }
    LaunchedEffect(away.signedIn) { away.update() }
    CtCard {
        Text("Your PS5 or PS4", style = MaterialTheme.typography.titleMedium)
        Text(
            "Play your own console here, as with Sony's Remote Play: on the same network, or by its address.",
            style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 4.dp, bottom = 10.dp),
        )
        mine.forEach { c ->
            val seen = found.values.firstOrNull { it.id == c.id && c.id.isNotEmpty() } ?: found[c.host]
            // Not on this network and PSN reaches it: away from home (on the network it plays directly)
            val reachable = seen == null && away.duidFor(c) != null
            val resting = seen?.state == "standby"
            ConsoleRow(
                name = c.name.ifBlank { if (c.ps5) "PS5" else "PS4" },
                line = when (seen?.state) {
                    "ready" -> if (seen.running.isNotBlank()) "On · ${seen.running}" else "On"
                    "standby" -> "Rest mode"
                    else -> if (reachable) "Through PSN" else "Not seen on this network · ${if (net.gamernova.controltogether.Streamer.on) "address hidden" else c.host}"
                },
                ps5 = c.ps5,
            ) {
                if (reachable) CtButton("Play via PSN", onClick = { onPlayAway(c) }, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
                // Resting: woken first, played once it is up (the desktop's Wake up & play)
                CtButton(if (resting) "Wake up & play" else "Play", primary = !reachable, onClick = { onPlay(c) },
                    padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
                // Not seen here: woken at its address, as the desktop's Wake
                if (seen == null) CtButton("Wake", primary = false, onClick = { onWake(c) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                // Its login PIN, as the desktop's card (deleting it is under Settings › Your consoles, as there)
                CtButton("PIN", primary = false, onClick = { onPin(c) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
        found.values.filter { f -> mine.none { (it.id.isNotEmpty() && it.id == f.id) || it.host == f.host } }
            .filter { f -> hidden.none { it.id == f.id.ifEmpty { f.host } } }.forEach { f ->
                // Signed in to PSN and PSN knows it: it registers by itself
                val auto = away.registerDuid(f) != null
                ConsoleRow(f.name.ifBlank { if (f.ps5) "PS5" else "PS4" },
                    if (auto) "Automatic registration available · on this network" else "Not registered yet · on this network", f.ps5) {
                    CtButton("Register", onClick = { onRegister(f) }, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
                    CtButton("Hide", primary = false, onClick = { hiding = f }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                }
            }
        hiding?.let { f ->
            OwnQuestion("Hide this console?", "You can show it again under Settings › Your consoles › Hidden from the start page.", "Hide",
                onYes = { hiding = null; onHide(f) }, onNo = { hiding = null })
        }
        if (mine.isEmpty() && found.isEmpty())
            Text("Looking on this network… A console resting or switched off with Remote Play allowed shows up too.",
                style = MaterialTheme.typography.bodySmall, color = Ct.textDim)
        AddConsoleParts(mine, onAddress)
    }
}

/**
 * Adding a console by its address, and playing them away from home through PSN (signing in): under
 * the phone's console card, and the TV's and tablet's Add console page.
 */
@Composable
internal fun AddConsoleParts(mine: List<MyConsole>, onAddress: (String) -> Unit) {
    var address by remember { mutableStateOf("") }
    val away = PsnAway.get(LocalContext.current)
    var signingIn by remember { mutableStateOf(false) }
    var signInError by remember { mutableStateOf("") }
    LaunchedEffect(away.signedIn) { away.update() }
    Row(Modifier.padding(top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
        CtTextField(
            value = address, onValueChange = { address = it }, singleLine = true,
            placeholder = { Text("Its address, such as 192.168.1.20", color = Ct.textDim) },
            colors = fieldColors(), textStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, color = Ct.text),
            modifier = Modifier.weight(1f),
        )
        Spacer(Modifier.size(8.dp))
        CtButton("Look", primary = false, enabled = address.isNotBlank(), onClick = { onAddress(address.trim()) },
            padding = PaddingValues(horizontal = 14.dp, vertical = 10.dp))
    }
    // Away from home: signed in to PSN or not (the desktop's Settings › Away from home (PSN))
    if (mine.isNotEmpty() || away.signedIn) {
        Text("Away from home", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 16.dp))
        Text(
            if (away.signedIn) "Signed in to PSN. A console registered here that is not on this network plays through PSN: Play via PSN."
            else "Play the consoles registered here from anywhere, through PSN. Sign in once with the PlayStation account that plays on them.",
            style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 2.dp),
        )
        val problem = signInError.ifEmpty { away.note }
        if (problem.isNotEmpty())
            Text(problem, style = MaterialTheme.typography.bodySmall, color = Ct.bad, modifier = Modifier.padding(top = 4.dp))
        ButtonRow(Modifier.padding(top = 8.dp)) {
            if (away.signedIn) CtButton("Sign out of PSN", primary = false, onClick = { signInError = ""; away.signOut() },
                padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            else CtButton("Sign in with PlayStation", primary = false, onClick = { signInError = ""; signingIn = true },
                padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
        }
    }
    if (signingIn) {
        Dialog(onDismissRequest = { signingIn = false }, properties = DialogProperties(usePlatformDefaultWidth = false)) {
            PsnSignIn(
                onAccount = { signingIn = false },
                onError = { signInError = it; signingIn = false },
                onClose = { signingIn = false },
            )
        }
    }
}

@Composable
private fun ConsoleRow(name: String, line: String, ps5: Boolean, badge: String = "", buttons: @Composable () -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(42.dp).clip(RoundedCornerShape(12.dp)).background(Ct.raised), contentAlignment = Alignment.Center) {
                Text(badge.ifEmpty { if (ps5) "PS5" else "PS4" }, style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft)
            }
            Spacer(Modifier.size(12.dp))
            Column(Modifier.weight(1f)) {
                Text(name, style = MaterialTheme.typography.titleSmall)
                Text(line, style = MaterialTheme.typography.bodySmall)
            }
        }
        ButtonRow(Modifier.padding(top = 8.dp, start = 54.dp), spacing = 6.dp) { buttons() }
    }
}

/**
 * Registering this app with a console, once: the PIN the console shows (Settings › System ›
 * Remote Play › Pair device) and the PSN account that plays (signing in, or its id typed).
 */
@Composable
fun RegisterScreen(console: FoundConsole, store: ConsoleStore, onDone: (MyConsole) -> Unit, onClose: () -> Unit) {
    BackHandler { onClose() }
    val scope = rememberCoroutineScope()
    var pin by remember { mutableStateOf("") }
    var account by remember { mutableStateOf(store.accountId) }
    var signingIn by remember { mutableStateOf(false) }
    var busy by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf("") }
    if (signingIn) {
        PsnSignIn(
            onAccount = { account = it; store.accountId = it; signingIn = false; error = "" },
            onError = { error = it; signingIn = false },
            onClose = { signingIn = false },
        )
        return
    }
    // Signed in to PSN and PSN knows it: it registers by itself, without the PIN (the desktop's "Register by itself")
    val away = PsnAway.get(LocalContext.current)
    val auto = away.registerDuid(console) != null
    var autoBusy by remember { mutableStateOf(false) }
    /** The desktop's question answered with "Register by hand": the PIN's form. */
    var byHand by remember { mutableStateOf(false) }
    Column(
        Modifier.fillMaxSize().background(Ct.ground).systemBarsPadding().remoteLayer("registering").padding(20.dp)
            .verticalScroll(androidx.compose.foundation.rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        if (auto && !byHand) {
            // As the desktop asks it (Main.qml's onRegistDialogRequested)
            Text("Your consoles", style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft)
            Text("Register it by itself?", style = MaterialTheme.typography.headlineSmall)
            Text(
                if (console.ps5) "With your PSN account the app registers the console by itself. Or register it by hand, with the number the console shows."
                else "With your PSN account the app registers the console by itself, if it is the main PS4 of that account. Or register it by hand, with the number the console shows.",
                style = MaterialTheme.typography.bodyMedium,
            )
            ButtonRow {
                CtButton(if (autoBusy) "Registering…" else "Register by itself", enabled = !autoBusy, onClick = {
                    autoBusy = true
                    error = ""
                    scope.launch {
                        val r = withContext(Dispatchers.IO) { runCatching { away.register(console) } }
                        autoBusy = false
                        r.onSuccess { answer ->
                            val name = runCatching { JSONObject(answer).optString("nickname") }.getOrDefault("").ifBlank { console.name }
                            onDone(MyConsole(console.id, console.host, name, console.ps5, answer))
                        }.onFailure { error = it.message ?: "Registering through PSN did not work." }
                    }
                })
                CtButton("Register by hand", primary = false, enabled = !autoBusy, onClick = { byHand = true; error = "" })
                CtButton("Cancel", primary = false, onClick = onClose)
            }
            if (error.isNotEmpty()) Text(error, color = Ct.bad, style = MaterialTheme.typography.bodyMedium)
            if (autoBusy) CircularProgressIndicator(color = Ct.focus, modifier = Modifier.size(28.dp))
            return@Column
        }
        Text("Register ${console.name.ifBlank { "the console" }}", style = MaterialTheme.typography.headlineSmall)
        Text(
            "Once for this device. On the console: Settings › System › Remote Play › Pair device, then type the number it shows.",
            style = MaterialTheme.typography.bodyMedium,
        )
        CtTextField(
            value = pin, onValueChange = { pin = it.filter(Char::isDigit).take(8) }, singleLine = true,
            label = { Text("The console's number (8 digits)") },
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
            colors = fieldColors(), textStyle = TextStyle(fontFamily = Jakarta, fontSize = 18.sp, color = Ct.text),
            modifier = Modifier.fillMaxWidth(),
        )
        Text("Your PlayStation Network account", style = MaterialTheme.typography.titleSmall)
        Text(
            if (account.isNotEmpty()) "Its id: $account" else "The console wants to know who plays. Sign in once with PlayStation, or type the account id.",
            style = MaterialTheme.typography.bodySmall,
        )
        ButtonRow {
            CtButton(if (account.isEmpty()) "Sign in with PlayStation" else "Sign in again", primary = account.isEmpty(),
                onClick = { signingIn = true }, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
        }
        CtTextField(
            value = account, onValueChange = { account = it.trim() }, singleLine = true,
            label = { Text("Or the account id (such as aBcD1234eFg=)") },
            colors = fieldColors(), textStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, color = Ct.text),
            modifier = Modifier.fillMaxWidth(),
        )
        if (error.isNotEmpty()) Text(error, color = Ct.bad, style = MaterialTheme.typography.bodyMedium)
        ButtonRow {
            CtButton(if (busy) "Registering…" else "Register", enabled = !busy && pin.length == 8 && Psn.isAccountId(account), onClick = {
                busy = true
                error = ""
                store.accountId = account
                scope.launch {
                    val answer = withContext(Dispatchers.IO) { Native.consoleRegister(console.host, console.ps5, console.target, account, pin) }
                    busy = false
                    if (answer.startsWith("!")) {
                        error = answer.substring(1)
                    } else {
                        val name = runCatching { JSONObject(answer).optString("nickname") }.getOrDefault("").ifBlank { console.name }
                        onDone(MyConsole(console.id, console.host, name, console.ps5, answer))
                    }
                }
            })
            CtButton("Cancel", primary = false, onClick = onClose)
        }
        if (busy) CircularProgressIndicator(color = Ct.focus, modifier = Modifier.size(28.dp))
    }
}

/**
 * Sony's own sign-in page; its redirect's code becomes the tokens and the account id (Psn), kept
 * for away from home too (PsnAway).
 */
@SuppressLint("SetJavaScriptEnabled")
@Composable
private fun PsnSignIn(onAccount: (String) -> Unit, onError: (String) -> Unit, onClose: () -> Unit) {
    BackHandler { onClose() }
    val scope = rememberCoroutineScope()
    val away = PsnAway.get(LocalContext.current)
    var working by remember { mutableStateOf(false) }
    Box(Modifier.fillMaxSize().background(Color.White).systemBarsPadding().remoteLayer("PSN sign-in")) {
        AndroidView(factory = { context ->
            WebView(context).apply {
                settings.javaScriptEnabled = true
                settings.domStorageEnabled = true
                webViewClient = object : WebViewClient() {
                    override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
                        val url = request.url.toString()
                        if (!url.startsWith(Psn.REDIRECT)) return false
                        val code = request.url.getQueryParameter("code")
                        if (code.isNullOrEmpty()) {
                            onError("Signing in did not finish.")
                            return true
                        }
                        working = true
                        scope.launch {
                            val r = withContext(Dispatchers.IO) { runCatching { Psn.signIn(code) } }
                            r.onSuccess { away.keep(it); onAccount(it.accountId) }
                                .onFailure { onError(it.message ?: "The account id could not be found.") }
                        }
                        return true
                    }
                }
                loadUrl(Psn.loginUrl())
            }
        }, modifier = Modifier.fillMaxSize())
        if (working) Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.5f)), contentAlignment = Alignment.Center) {
            CircularProgressIndicator(color = Ct.focus)
        }
    }
}

/** Playing on one's own console: the picture, the touch controls or a controller, a small menu. */
@Composable
fun ConsolePlayScreen(
    session: ConsoleSession,
    tv: Boolean,
    padInUse: Boolean,
    onTouchPad: (PadState) -> Unit,
    onLeave: () -> Unit,
    /** Sharing it with friends from here (HostShare), while it does. */
    host: net.gamernova.controltogether.HostShare? = null,
    onShare: () -> Unit = {},
    onStopSharing: () -> Unit = {},
    /** The host's own voice chat (the app asks for the microphone first). */
    onHostTalk: (Boolean) -> Unit = {},
    /** The host's webcam (the app asks for the camera first); null without one. */
    onHostCamera: ((Boolean) -> Unit)? = null,
    /** The controller's menu buttons or Ctrl+O (a count: each new one opens or closes the menu). */
    menuAsk: Int = 0,
    /** The microphone the console or game computer hears (the app asks for the microphone first). */
    onMic: (Boolean) -> Unit = {},
    /** A game computer wakes over the network (sleeping is no goodbye). */
    wakes: Boolean = false,
    /** Several controllers here, each its own player (the desktop's "Disconnect controllers"). */
    several: () -> Boolean = { false },
    /** The console sleeps and the room stays (Room stays while it sleeps); being woken; wake it. */
    asleepRoom: Boolean = false,
    waking: Boolean = false,
    onWakeRoom: () -> Unit = {},
    /** The menu or the friends' panel is in front of the game, or not (the controller moves around it meanwhile). */
    onFront: (Boolean) -> Unit = {},
) {
    var hostOpen by remember { mutableStateOf(false) }
    var gamesOpen by remember { mutableStateOf(false) }
    var asking by remember { mutableStateOf<OwnAsk?>(null) }
    /** Wake up & play: the console or game computer woken before the session (not the room's sleeping console). */
    val ownWaking by session.waking.collectAsState()
    BackHandler { onLeave() }
    val state by session.state.collectAsState()
    val stats by session.stats.collectAsState()
    var menu by remember { mutableStateOf(false) }
    // The controller's menu buttons or Ctrl+O open and close the menu (General › Stream menu on the controller)
    val menuSeen = remember { intArrayOf(menuAsk) }
    LaunchedEffect(menuAsk) { if (menuAsk != menuSeen[0]) { menuSeen[0] = menuAsk; if (state is ConsoleSession.State.Playing && !hostOpen) menu = !menu } }
    LaunchedEffect(menu, hostOpen) { onFront(menu || hostOpen) }
    // General › While streaming › On this device (PlaySettings): read again when it changes
    val playSettings by net.gamernova.controltogether.PlaySettings.version.collectAsState()
    var touch by remember { mutableStateOf(true) }
    /** The statistics as for a friend's session: 0 off, 1 the compact line, 2 every number (kept). */
    val keepContext = androidx.compose.ui.platform.LocalContext.current
    val keep = remember { net.gamernova.controltogether.Keep(keepContext) }
    var showStats by remember { mutableStateOf(keep.statsLevel) }
    var pin by remember { mutableStateOf("") }
    var desktop by remember { mutableStateOf(false) }
    var placebo by remember { mutableStateOf(false) }
    // The renderer fits the picture into the 16:9 view (a friend's session may have left Zoom or Stretch)
    androidx.compose.runtime.SideEffect { net.gamernova.controltogether.Rendering.place("fit", 0f) }
    // The pointer hidden over the game while nothing is open over it (Settings › Mouse pointer, SettingsMore.kt)
    Box(Modifier.fillMaxSize().background(Color.Black).gamePointer(state is ConsoleSession.State.Playing && !menu && !hostOpen)) {
        AndroidView(
            factory = { context ->
                SurfaceView(context).apply {
                    net.gamernova.controltogether.GamePicture.prepare(this) // the decoder and colours chosen (GamePicture.kt)
                    holder.addCallback(object : SurfaceHolder.Callback {
                        override fun surfaceCreated(h: SurfaceHolder) = session.setSurface(h.surface)
                        override fun surfaceChanged(h: SurfaceHolder, format: Int, width: Int, height: Int) {}
                        override fun surfaceDestroyed(h: SurfaceHolder) = session.surfaceGone(h.surface)
                    })
                }
            },
            modifier = Modifier.fillMaxSize().wrapContentSize(Alignment.Center).aspectRatio(16f / 9f),
        )
        val playing = state is ConsoleSession.State.Playing
        if (playing) androidx.compose.runtime.key(playSettings) {
            PictureOffNote(net.gamernova.controltogether.PlaySettings.noPicture, net.gamernova.controltogether.PlaySettings.noSound, host != null)
        }
        if (desktop && playing)
            DesktopLayer(16f / 9f, send = { b, x, y, w, keys -> session.desktop(b, x, y, w, keys) }, onDone = { desktop = false })
        if (!tv && playing && !(touch && !padInUse) && !desktop)
            Box(Modifier.fillMaxSize().clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { menu = !menu })
        if (playing && touch && !padInUse && !tv && !desktop) {
            TouchControls(playstation = session.playstation, onPad = onTouchPad)
            Box(Modifier.fillMaxSize().padding(top = 56.dp), contentAlignment = Alignment.TopCenter) {
                CtButton("☰", primary = false, onClick = { menu = true }, padding = PaddingValues(horizontal = 14.dp, vertical = 6.dp))
            }
        }
        if (showStats > 0) stats?.let { s ->
            val text = if (showStats == 1) net.gamernova.controltogether.RoomNative.text(net.gamernova.controltogether.RoomNative.statsLine(s.values(), keep.statsItems))
                else listOfNotNull(
                    "%.1f frames a second".format(s.fps),
                    if (s.shownFps >= 0) "%.0f shown a second".format(s.shownFps) else null,
                    "%d ms there and back".format(s.rttMs),
                    "%.2f Mbit/s".format(s.kbps / 1000),
                    "%d frames lost, %d repaired".format(s.lost, s.recovered),
                    if (s.decodeMs >= 0) "%.1f ms in the decoder".format(s.decodeMs) else null,
                ).joinToString("\n")
            Column(Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                if (text.isNotEmpty()) Text(text,
                    color = Color.White, style = MaterialTheme.typography.labelMedium,
                    modifier = Modifier.clip(RoundedCornerShape(8.dp)).background(Color.Black.copy(alpha = 0.55f)).padding(horizontal = 8.dp, vertical = 4.dp))
                // While shared: the guests too, as the desktop's statistics (HostTurns.kt)
                host?.let { GuestStatsOverlay(it, showStats) }
            }
        }
        when (val s = state) {
            is ConsoleSession.State.Connecting -> Centre {
                CircularProgressIndicator(color = Ct.focus)
                Text(
                    when {
                        !ownWaking -> "Connecting to ${session.name}…"
                        session.computer -> "Waking ${session.name}"
                        else -> "Waking ${session.name}…"
                    },
                    style = MaterialTheme.typography.titleMedium, modifier = Modifier.padding(top = 14.dp),
                )
                // Wake up & play, in the desktop's words, with its steps
                if (ownWaking) {
                    Text(
                        if (session.computer) "It was asleep: the app woke it over the network. It connects by itself as soon as it is up."
                        else "A console in rest mode takes a few seconds to wake.",
                        style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp),
                    )
                    Text(if (session.computer) "Waking it  ›  Reaching it  ›  Starting the picture" else "Waking it  ›  Reaching the console  ›  Starting the picture",
                        style = MaterialTheme.typography.bodySmall, color = Ct.textDim, modifier = Modifier.padding(top = 4.dp))
                }
                if (session.away) {
                    // As the desktop's PSN view: over the internet, its three steps
                    val step by session.step.collectAsState()
                    Text("Over the internet, through PSN. This takes a few seconds.", style = MaterialTheme.typography.bodyMedium,
                        modifier = Modifier.padding(top = 6.dp))
                    Text(when (step) { "console" -> "Linking the console…"; "connecting" -> "Connecting to it…"; else -> "Reaching PSN…" },
                        style = MaterialTheme.typography.bodySmall, color = Ct.textDim, modifier = Modifier.padding(top = 4.dp))
                }
                CtButton("Cancel", primary = false, onClick = onLeave, modifier = Modifier.padding(top = 14.dp))
            }
            is ConsoleSession.State.Pin -> Centre {
                Text(if (s.incorrect) "That was not the console's login PIN. Again:" else "The console asks for its login PIN.", style = MaterialTheme.typography.titleMedium)
                CtTextField(
                    value = pin, onValueChange = { pin = it.filter(Char::isDigit).take(4) }, singleLine = true,
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.NumberPassword),
                    colors = fieldColors(), textStyle = TextStyle(fontFamily = Jakarta, fontSize = 20.sp, color = Ct.text),
                    modifier = Modifier.padding(top = 10.dp).widthIn(max = 200.dp),
                )
                ButtonRow(Modifier.padding(top = 12.dp)) {
                    CtButton("OK", enabled = pin.length == 4, onClick = { session.loginPin(pin); pin = "" })
                    CtButton("Leave", primary = false, onClick = onLeave)
                }
            }
            is ConsoleSession.State.Ended -> if (asleepRoom) Centre {
                // The room stays while the console sleeps: friends wait in it, and wake it where the host lets them
                // The desktop's words (its stream view), with the button where it names the stream menu's keys
                Text(if (waking) "Waking the console…" else "The console is asleep", style = MaterialTheme.typography.headlineSmall)
                Text(
                    if (waking) "The room stays while it wakes." else "The room stays. To play on, wake the console.",
                    style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp, bottom = 14.dp),
                )
                ButtonRow {
                    if (!waking) CtButton("Wake the console", onClick = onWakeRoom)
                    if (host != null) CtButton("Friends here", primary = false, onClick = { hostOpen = true })
                    CtButton("Leave", primary = false, onClick = onLeave)
                }
            } else Centre {
                Text(
                    when {
                        session.away && !session.played -> "Couldn't connect over the internet"
                        session.woken && !session.played && !session.computer -> "The console didn’t wake up"
                        s.error -> "The session ended"
                        else -> "The session is over"
                    },
                    style = MaterialTheme.typography.headlineSmall,
                )
                Text(s.why, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp, bottom = 14.dp))
                CtButton(if (session.woken && !session.played && !session.computer) "Back to your consoles" else "Back", onClick = onLeave)
            }
            is ConsoleSession.State.Playing -> {}
        }
        // A game computer switching modes: the session stays, the picture comes back (the menu goes over it)
        if (playing) OwnSwitchingLayer(session, onMenu = { menu = true })
        if (menu && playing) {
            Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.45f)).clickable { menu = false }.remoteLayer("the menu"), contentAlignment = Alignment.Center) {
                Column(Modifier.widthIn(max = 480.dp).padding(20.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                    .verticalScroll(androidx.compose.foundation.rememberScrollState()).padding(20.dp)) {
                    Text(session.name, style = MaterialTheme.typography.headlineSmall)
                    Text("Your own ${if (session.label == "Game computer") "game computer" else session.label}", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(bottom = 12.dp))
                    // Quality and smoother motion, as the desktop's stream menu (SettingsRendering.kt)
                    StreamPictureMenu(onPlacebo = { menu = false; placebo = true })
                    Spacer(Modifier.size(10.dp))
                    ButtonRow {
                        if (!tv) CtButton(if (touch) "Hide touch" else "Touch controls", primary = false, onClick = { touch = !touch })
                        CtButton(when (showStats) { 0 -> "Stats"; 1 -> "Every number"; else -> "Hide stats" }, primary = false,
                            onClick = { showStats = (showStats + 1) % 3; keep.statsLevel = showStats })
                        if (session.label == "Game computer" && !tv) CtButton("Its desktop", primary = false, onClick = { menu = false; desktop = true })
                    }
                    // Its microphone, a game computer's modes, Steam and power (the desktop's stream menu)
                    OwnMenuExtras(session, onMic = onMic, onClose = { menu = false }, onGames = { menu = false; gamesOpen = true },
                        onAsk = { menu = false; asking = it }, wakes = wakes, several = session.computer && several())
                    Spacer(Modifier.size(10.dp))
                    ButtonRow(Modifier.padding(bottom = 10.dp)) {
                        CtButton(if (host == null) "Share with friends" else "Friends here", onClick = {
                            menu = false
                            if (host == null) onShare()
                            hostOpen = true
                        })
                    }
                    LiveMenuSection(close = { menu = false })
                    Spacer(Modifier.size(10.dp))
                    ButtonRow {
                        CtButton("Back to the game", primary = false, onClick = { menu = false })
                        // A game computer sleeps from its own menu above, asked first
                        if (!session.computer) CtButton("Put it to rest", primary = false, onClick = { menu = false; session.sleep() })
                        CtButton("Leave", primary = false, onClick = onLeave)
                    }
                }
            }
        }
        OwnNotice(session, Modifier.align(Alignment.TopCenter))
        if (playing) WeakConnectionNote(session, Modifier.align(Alignment.TopStart).padding(start = 24.dp, top = if (showStats > 0) 120.dp else 24.dp))
        if (gamesOpen) GcGamesDialog(session, onClose = { gamesOpen = false })
        asking?.let { a ->
            OwnAskDialog(a, session, wakes = wakes, friends = (host?.room?.value?.players?.count { !it.host } ?: 0) > 0,
                onDone = { asking = null })
        }
        // The custom renderer settings from the menu's Placebo… (SettingsRendering.kt)
        if (placebo) RendererDialog(onClose = { placebo = false })
        // Friends' webcams over the game while it is shared, as in a session
        if (host != null && state is ConsoleSession.State.Playing && !hostOpen)
            HostCams(host, Modifier.align(Alignment.TopEnd).padding(top = 12.dp, end = 12.dp))
        // Somebody knocks: a note on the game picture, as the desktop's; the answer is in the panel
        if (host != null && !hostOpen) {
            val knock by host.knocked.collectAsState()
            knock?.let { k ->
                LaunchedEffect(k) {
                    kotlinx.coroutines.delay(8000)
                    host.knockShown()
                }
                Box(Modifier.fillMaxSize().padding(top = 14.dp), contentAlignment = Alignment.TopCenter) {
                    Text(
                        "${k.name.ifBlank { "?" }} wants to join · open the menu to answer",
                        color = Color.White, style = MaterialTheme.typography.labelLarge,
                        modifier = Modifier.clip(RoundedCornerShape(999.dp)).background(Ct.card.copy(alpha = 0.94f))
                            .clickable { host.knockShown(); menu = true }.padding(horizontal = 16.dp, vertical = 9.dp),
                    )
                }
            }
        }
        if (hostOpen && host != null) {
            Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.5f)).remoteLayer("sharing"), contentAlignment = Alignment.Center) {
                HostPanel(host, onStop = { hostOpen = false; onStopSharing() }, onClose = { hostOpen = false }, onTalk = onHostTalk,
                    onCamera = onHostCamera)
            }
        }
    }
}

@Composable
private fun Centre(content: @Composable () -> Unit) {
    Box(Modifier.fillMaxSize().background(Ct.ground.copy(alpha = 0.92f)).remoteLayer("a note"), contentAlignment = Alignment.Center) {
        Column(Modifier.widthIn(max = 480.dp).padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally) { content() }
    }
}

/**
 * Your game computer (a computer that runs controltogether-host), on the start page as on the
 * desktop's Your consoles: paired ones, found ones, pairing with the PIN it shows.
 */
@Composable
fun GameComputersCard(
    mine: List<MyGameComputer>,
    found: Map<String, FoundGameComputer>,
    onPlay: (MyGameComputer) -> Unit,
    onPair: (FoundGameComputer) -> Unit,
    onForget: (MyGameComputer) -> Unit,
    /** It said which adapters wake it: not found, it is asleep and Play wakes it first. */
    wakes: (MyGameComputer) -> Boolean = { false },
    /** Older than this app: its card's Update asks it to update. */
    onUpdate: (MyGameComputer) -> Unit = {},
    /** What it shares: its whole screen, or one of its windows or screens. */
    onShares: (MyGameComputer) -> Unit = {},
) {
    if (mine.isEmpty() && found.isEmpty()) return
    var forgetting by remember { mutableStateOf<MyGameComputer?>(null) }
    CtCard(Modifier.padding(top = 14.dp)) {
        Text("Your game computer", style = MaterialTheme.typography.titleMedium)
        Text(
            "A computer that runs ControlTogether's host service: its screen and games here, your controller there.",
            style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 4.dp, bottom = 10.dp),
        )
        mine.forEach { g ->
            val seen = found[g.id]
            val asleep = seen == null && wakes(g)
            val outdated = seen != null && olderThanApp(seen.version)
            ConsoleRow(g.name.ifBlank { "Game computer" },
                when {
                    // The desktop's badges: Ready, "%1 plays" or In use, Asleep, Not found; the game it runs; Update available
                    asleep -> "Asleep"
                    seen == null -> "Not found"
                    seen.busy -> if (seen.busyWith.isNotBlank()) "${seen.busyWith} plays" else "In use"
                    seen.game.isNotBlank() -> "Ready · ${seen.game}"
                    else -> "Ready"
                } + (if (outdated) " · Update available" else "") +
                    // Streamer mode hides its address (Settings › Streamer mode)
                    " · ${if (net.gamernova.controltogether.Streamer.on) "address hidden" else g.address}", ps5 = false, badge = "PC") {
                CtButton(if (asleep) "Wake up & play" else "Play", onClick = { onPlay(g) }, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
                if (outdated) CtButton("Update", primary = false, onClick = { onUpdate(g) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                CtButton("What it shares…", primary = false, onClick = { onShares(g) }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
                CtButton("Forget", primary = false, onClick = { forgetting = g }, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp))
            }
        }
        forgetting?.let { g ->
            OwnQuestion("Forget ${g.name.ifBlank { "the game computer" }}?", "To play on it again, pair it again with the PIN it shows.", "Forget",
                onYes = { forgetting = null; onForget(g) }, onNo = { forgetting = null }, danger = true)
        }
        found.values.filter { f -> mine.none { it.id == f.id } }.forEach { f ->
            ConsoleRow(f.name.ifBlank { "Game computer" }, "Not paired yet · ${if (net.gamernova.controltogether.Streamer.on) "address hidden" else f.address}", ps5 = false, badge = "PC") {
                CtButton("Pair", onClick = { onPair(f) }, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
            }
        }
    }
}

/** Pairing with a game computer: it shows a PIN on its screen, typed here. */
@Composable
fun PairScreen(computer: FoundGameComputer, appId: String, appName: String, onDone: (MyGameComputer) -> Unit, onClose: () -> Unit) {
    BackHandler { onClose() }
    val scope = rememberCoroutineScope()
    var pin by remember { mutableStateOf("") }
    var asked by remember { mutableStateOf(false) }
    var busy by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf("") }
    androidx.compose.runtime.LaunchedEffect(Unit) {
        val shown = withContext(Dispatchers.IO) { Native.gcAskPin(computer.address, appId, appName) }
        asked = true
        if (!shown) error = "It shows no PIN. On the computer: controltogether-host pair, or the notification of its service."
    }
    Column(
        Modifier.fillMaxSize().background(Ct.ground).systemBarsPadding().remoteLayer("pairing").padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text("Pair with ${computer.name.ifBlank { "the game computer" }}", style = MaterialTheme.typography.headlineSmall)
        Text(if (asked) "Type the PIN it shows on its screen." else "Asking it to show a PIN…", style = MaterialTheme.typography.bodyMedium)
        CtTextField(
            value = pin, onValueChange = { pin = it.filter(Char::isDigit).take(8) }, singleLine = true,
            label = { Text("The PIN (8 digits)") },
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
            colors = fieldColors(), textStyle = TextStyle(fontFamily = Jakarta, fontSize = 18.sp, color = Ct.text),
            modifier = Modifier.fillMaxWidth(),
        )
        if (error.isNotEmpty()) Text(error, color = Ct.bad, style = MaterialTheme.typography.bodyMedium)
        ButtonRow {
            CtButton(if (busy) "Pairing…" else "Pair", enabled = !busy && pin.length == 8, onClick = {
                busy = true
                error = ""
                scope.launch {
                    val answer = withContext(Dispatchers.IO) { Native.gcPair(computer.address, appId, appName, computer.id, pin) }
                    busy = false
                    if (answer.startsWith("!")) error = answer.substring(1)
                    else {
                        val o = JSONObject(answer)
                        onDone(MyGameComputer(o.optString("hostId").ifBlank { computer.id }, computer.address,
                            o.optString("name").ifBlank { computer.name }, o.optString("kind"), answer))
                    }
                }
            })
            CtButton("Ask again", primary = false, onClick = {
                scope.launch { withContext(Dispatchers.IO) { Native.gcAskPin(computer.address, appId, appName) } }
            })
            CtButton("Cancel", primary = false, onClick = onClose)
        }
    }
}
