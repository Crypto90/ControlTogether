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
import androidx.compose.foundation.border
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
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.width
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
import androidx.compose.ui.text.font.FontWeight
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
import net.gamernova.controltogether.Emotes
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

/**
 * Registering this app with a console, once, as the desktop's page (RegistDialog): the number the
 * console shows (Settings › System › Remote Play › Link Device) and the PSN account that plays (signing
 * in, or its id typed). Signed in to PSN and PSN knows it: the desktop's question first, whether it
 * registers by itself.
 */
@Composable
fun RegisterScreen(console: FoundConsole, store: ConsoleStore, onDone: (MyConsole) -> Unit, onClose: () -> Unit) {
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
    // Signed in to PSN and PSN knows it: it registers by itself, without the number (the desktop's "Register by itself")
    val away = PsnAway.get(LocalContext.current)
    val auto = away.registerDuid(console) != null
    var autoBusy by remember { mutableStateOf(false) }
    /** The desktop's question answered with "Register by hand": the number's form. */
    var byHand by remember { mutableStateOf(false) }
    val name = console.name.ifBlank { if (console.ps5) "PS5" else "PS4" }
    if (auto && !byHand) {
        // As the desktop asks it (Main.qml's onRegistDialogRequested); the × only closes
        CtDialog(DialogSpec(
            title = if (autoBusy) "Registering $name…" else "Register it by itself?",
            text = if (console.ps5) "With your PSN account the app registers the console by itself. Or register it by hand, with the number the console shows."
                else "With your PSN account the app registers the console by itself, if it is the main PS4 of that account. Or register it by hand, with the number the console shows.",
            kicker = "Your consoles", icon = "console",
            primary = if (autoBusy) "Registering…" else "Register by itself", primaryEnabled = !autoBusy, onPrimary = {
                autoBusy = true
                error = ""
                scope.launch {
                    val r = withContext(Dispatchers.IO) { runCatching { away.register(console) } }
                    autoBusy = false
                    r.onSuccess { answer ->
                        val nick = runCatching { JSONObject(answer).optString("nickname") }.getOrDefault("").ifBlank { console.name }
                        onDone(MyConsole(console.id, console.host, nick, console.ps5, answer))
                    }.onFailure { error = it.message ?: "Registering through PSN did not work." }
                }
            },
            secondary = "Register by hand", onSecondary = { if (!autoBusy) { byHand = true; error = "" } },
            cancelIsSecondary = false, onDismiss = { if (!autoBusy) onClose() },
        )) {
            if (error.isNotEmpty()) Text(error, color = Ct.bad, fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 19.sp)
            if (autoBusy) CircularProgressIndicator(color = Ct.focus, strokeWidth = 3.dp, modifier = Modifier.size(24.dp))
        }
        return
    }
    val ready = !busy && pin.length == 8 && Psn.isAccountId(account)
    val register: () -> Unit = {
        if (ready) {
            busy = true
            error = ""
            store.accountId = account
            scope.launch {
                val answer = withContext(Dispatchers.IO) { Native.consoleRegister(console.host, console.ps5, console.target, account, pin) }
                busy = false
                if (answer.startsWith("!")) {
                    error = answer.substring(1)
                } else {
                    val nick = runCatching { JSONObject(answer).optString("nickname") }.getOrDefault("").ifBlank { console.name }
                    onDone(MyConsole(console.id, console.host, nick, console.ps5, answer))
                }
            }
        }
    }
    CtPage("Register a console", onBack = onClose, layer = "registering", header = name,
        button = if (busy) "Registering…" else "Register", buttonEnabled = ready, onButton = register) {
        FormCard(
            title = "Link this app to your console",
            text = "Needed once per console. The console shows an 8-digit number that proves you are sitting in front of it; together with your PSN account it lets this app connect from then on.",
            footnote = if (console.ps5) "Where the number is: on the PS5 open Settings → System → Remote Play → Link Device (switch on Enable Remote Play first). It is valid for a few minutes."
                else "Where the number is: on the PS4 open Settings → Remote Play Connection Settings → Add Device. It is valid for a few minutes.",
        ) {
            FormLabel("Console")
            Text(listOf(name, if (net.gamernova.controltogether.Streamer.on) "address hidden" else console.host, "on this network").joinToString("  ·  "),
                color = Ct.text, fontFamily = Jakarta, fontSize = 15.sp, modifier = Modifier.padding(bottom = 4.dp))
            FormLabel("Number from the console")
            CtTextField(
                value = pin, onValueChange = { pin = it.filter(Char::isDigit).take(8) }, singleLine = true,
                placeholder = { Text("8 digits", color = Ct.textDim) },
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = androidx.compose.ui.text.input.ImeAction.Next),
                colors = pageFieldColors(), textStyle = TextStyle(fontFamily = Jakarta, fontSize = 20.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 4.sp, color = Ct.text),
                shape = RoundedCornerShape(14.dp), modifier = Modifier.fillMaxWidth(),
            )
            FormLabel("PSN account ID")
            Text(
                if (account.isNotEmpty()) "The console wants to know who plays: this account. Log in again for another one."
                else "The console wants to know who plays. Log in once with PlayStation, or type the account ID.",
                color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 17.sp,
            )
            Row(verticalAlignment = Alignment.CenterVertically) {
                CtTextField(
                    value = account, onValueChange = { account = it.trim() }, singleLine = true,
                    placeholder = { Text("Log in or look it up", color = Ct.textDim) },
                    keyboardOptions = KeyboardOptions(imeAction = androidx.compose.ui.text.input.ImeAction.Done),
                    keyboardActions = androidx.compose.foundation.text.KeyboardActions(onDone = { register() }),
                    colors = pageFieldColors(), textStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, color = Ct.text),
                    shape = RoundedCornerShape(14.dp), modifier = Modifier.weight(1f),
                )
                Spacer(Modifier.size(10.dp))
                CtButton(if (account.isEmpty()) "Log in to PSN" else "Log in again", primary = account.isEmpty(),
                    onClick = { signingIn = true }, padding = PaddingValues(horizontal = 16.dp, vertical = 12.dp))
            }
            if (error.isNotEmpty()) Text(error, color = Ct.bad, fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 19.sp)
            if (busy) Row(verticalAlignment = Alignment.CenterVertically) {
                CircularProgressIndicator(color = Ct.focus, strokeWidth = 3.dp, modifier = Modifier.size(22.dp))
                Spacer(Modifier.size(12.dp))
                Text("Registering the console…", color = Ct.textSoft, fontFamily = Jakarta, fontSize = 14.sp)
            }
        }
    }
}

/**
 * Sony's own sign-in page; its redirect's code becomes the tokens and the account id (Psn), kept
 * for away from home too (PsnAway).
 */
@SuppressLint("SetJavaScriptEnabled")
@Composable
private fun PsnSignIn(onAccount: (String) -> Unit, onError: (String) -> Unit, onClose: () -> Unit) {
    val scope = rememberCoroutineScope()
    val away = PsnAway.get(LocalContext.current)
    var working by remember { mutableStateOf(false) }
    val page = remember { arrayOfNulls<WebView>(1) }
    var pageBefore by remember { mutableStateOf(false) }
    // Sony's own page under the desktop's title bar (PSNLoginDialog): its Back leaves it
    CtPage("Log in to PSN", onBack = onClose, layer = "PSN sign-in", header = "Sony's own page: this app gets your account ID, never your password",
        width = 760.dp, scrolls = false) {
    // The remote's Back on Sony's pages (a TV's remote has no other way back): a page back while there is one,
    // only then out (CtPage's Back; put in after it, this one is asked first)
    BackHandler(enabled = pageBefore && !working) { page[0]?.goBack() }
    Box(Modifier.fillMaxWidth().weight(1f).clip(RoundedCornerShape(18.dp)).background(Color.White)) {
        AndroidView(factory = { context ->
            WebView(context).apply {
                page[0] = this
                settings.javaScriptEnabled = true
                settings.domStorageEnabled = true
                webViewClient = object : WebViewClient() {
                    override fun doUpdateVisitedHistory(view: WebView, url: String?, isReload: Boolean) {
                        pageBefore = view.canGoBack()
                    }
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
}

/**
 * Playing on one's own console or game computer: the picture, the touch controls or a controller,
 * and the stream menu (StreamMenu.kt) as the desktop's for its host: Hosting on…, Go live, Back to
 * game and End session along the top; the room while it is shared (HostRoomPanel), else Share with
 * friends; sound, picture, the controller, the overlays and the game computer's own in the dock.
 */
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
    /** Settings (its Controllers and Voice & webcam), Keyboard & mouse, Friends. */
    onSettings: () -> Unit = {},
    onKeys: (() -> Unit)? = null,
    onFriends: () -> Unit = {},
    /** The display on the game picture while shared (Overlays › Arrange, Options…); null without it. */
    onDisplay: (() -> Unit)? = null,
    onArrange: (() -> Unit)? = null,
    /** Mouse aims (keyboard and mouse as a controller); null where there is no mouse to aim with. */
    mouseAims: Boolean? = null,
    onMouseAims: ((Boolean) -> Unit)? = null,
) {
    var gamesOpen by remember { mutableStateOf(false) }
    var asking by remember { mutableStateOf<OwnAsk?>(null) }
    /** Wake up & play: the console or game computer woken before the session (not the room's sleeping console). */
    val ownWaking by session.waking.collectAsState()
    val state by session.state.collectAsState()
    val stats by session.stats.collectAsState()
    var menu by remember { mutableStateOf(false) }
    /** The room's chat big, and one's own music's player, while shared. */
    var chatOpen by remember { mutableStateOf(false) }
    var musicOpen by remember { mutableStateOf(false) }
    val playing = state is ConsoleSession.State.Playing
    // Back as in a friend's session (Play.kt): what is open closes, while playing the menu opens (a TV
    // remote's way into it), before playing it leaves
    BackHandler {
        when {
            gamesOpen -> gamesOpen = false
            chatOpen -> chatOpen = false
            musicOpen -> musicOpen = false
            menu -> menu = false
            !playing && !asleepRoom -> onLeave()
            else -> menu = true
        }
    }
    // The controller's menu buttons or Ctrl+O open and close the menu (General › Stream menu on the controller)
    val menuSeen = remember { intArrayOf(menuAsk) }
    // Not under the chat or the music in front: the menu would open behind them with the remote in it
    LaunchedEffect(menuAsk) { if (menuAsk != menuSeen[0]) { menuSeen[0] = menuAsk; if ((playing || asleepRoom) && !chatOpen && !musicOpen) menu = !menu } }
    LaunchedEffect(menu, chatOpen, musicOpen) { onFront(menu || chatOpen || musicOpen) }
    // Sharing stopped: its chat and music go with it
    LaunchedEffect(host) { if (host == null) { chatOpen = false; musicOpen = false } }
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
    Box(Modifier.fillMaxSize().background(Color.Black).gamePointer(playing && !menu && !chatOpen && !musicOpen)) {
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
        if (playing) androidx.compose.runtime.key(playSettings) {
            PictureOffNote(net.gamernova.controltogether.PlaySettings.noPicture, net.gamernova.controltogether.PlaySettings.noSound, host != null)
        }
        if (desktop && playing)
            DesktopLayer(16f / 9f, send = { b, x, y, w, keys -> session.desktop(b, x, y, w, keys) }, onDone = { desktop = false })
        if (!tv && playing && !(touch && !padInUse) && !desktop)
            Box(Modifier.fillMaxSize().clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) { menu = !menu })
        if (playing && touch && !padInUse && !tv && !desktop && !menu) {
            TouchControls(playstation = session.playstation, onPad = onTouchPad)
            Box(Modifier.fillMaxSize().padding(top = 56.dp), contentAlignment = Alignment.TopCenter) {
                CtIconButton("more", "Menu", { menu = true }, size = 44.dp)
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
            // The desktop's passcode box (ui/Dialogs.kt) over the waiting picture
            is ConsoleSession.State.Pin -> PasscodeDialog(session.name, s.incorrect, { session.loginPin(it) }, onLeave, inline = true)
            is ConsoleSession.State.Ended -> if (asleepRoom) Centre(active = !menu) {
                // The room stays while the console sleeps: friends wait in it, and wake it where the host lets them
                // The desktop's words (its stream view), with the button where it names the stream menu's keys
                Text(if (waking) "Waking the console…" else "The console is asleep", style = MaterialTheme.typography.headlineSmall)
                Text(
                    if (waking) "The room stays while it wakes." else "The room stays. To play on, wake the console.",
                    style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp, bottom = 14.dp),
                )
                ButtonRow {
                    if (!waking) CtButton("Wake the console", onClick = onWakeRoom)
                    if (host != null) CtButton("Friends here", primary = false, onClick = { menu = true })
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
        if (playing) OwnSwitchingLayer(session, onMenu = { menu = true }, active = !menu)
        OwnNotice(session, Modifier.align(Alignment.TopCenter))
        // At the top in the middle, as a guest's (PlayNotes.kt), the desktop's and the page's: out of the statistics' corner
        if (playing) WeakConnectionNote(session, Modifier.align(Alignment.TopCenter).padding(top = 58.dp))
        // Friends' webcams over the game while it is shared, as in a session (the display shows them where it runs)
        if (host != null && playing && !menu && onDisplay == null)
            HostCams(host, Modifier.align(Alignment.TopEnd).padding(top = 12.dp, end = 12.dp))
        // Somebody knocks: a note on the game picture, as the desktop's, with Let in and No on it; a press on it opens the menu
        if (host != null && !menu) {
            val knock by host.knocked.collectAsState()
            knock?.let { k ->
                LaunchedEffect(k) {
                    kotlinx.coroutines.delay(12000)
                    host.knockShown()
                }
                KnockNote(k, onLetIn = { host.admit(k, true); host.knockShown() }, onNo = { host.admit(k, false); host.knockShown() },
                    onOpen = { host.knockShown(); menu = true })
            }
        }
        if (menu && (playing || asleepRoom)) OwnMenu(
            session = session, host = host, tv = tv, padInUse = padInUse, keep = keep,
            touch = touch, onTouch = { touch = !touch }, showStats = showStats,
            onStats = { showStats = (showStats + 1) % 3; keep.statsLevel = showStats },
            onClose = { menu = false }, onLeave = onLeave, onShare = { menu = false; onShare() }, onStopSharing = onStopSharing,
            onHostTalk = onHostTalk, onHostCamera = onHostCamera, onMic = onMic, wakes = wakes, several = several,
            onGames = { menu = false; gamesOpen = true }, onAsk = { menu = false; asking = it },
            onDesktop = { menu = false; desktop = true }, onPlacebo = { menu = false; placebo = true },
            onSettings = { menu = false; onSettings() }, onKeys = onKeys?.let { k -> { menu = false; k() } },
            onFriends = { menu = false; onFriends() },
            onDisplay = onDisplay?.let { d -> { menu = false; d() } }, onArrange = onArrange?.let { a -> { menu = false; a() } },
            mouseAims = mouseAims, onMouseAims = onMouseAims,
            onChat = { menu = false; chatOpen = true }, onMusic = { menu = false; musicOpen = true },
        )
        // The room's chat big, at the side (the whole width on a phone held upright)
        if (chatOpen && host != null) {
            val room by host.room.collectAsState()
            val screen = LocalCtScreen.current
            Box(Modifier.fillMaxSize().tapToClose { chatOpen = false }) {
                ChatPanel(host, 0, room.players, onClose = { chatOpen = false },
                    (if (screen.narrow) Modifier.fillMaxSize() else Modifier.align(Alignment.CenterEnd).fillMaxHeight().width(400.dp).padding(12.dp))
                        .remoteLayer("the chat"))
            }
        }
        if (musicOpen && host != null) MusicOverlay(host.music, onClose = { musicOpen = false })
        if (gamesOpen) GcGamesDialog(session, onClose = { gamesOpen = false })
        asking?.let { a ->
            OwnAskDialog(a, session, wakes = wakes, friends = (host?.room?.value?.players?.count { !it.host } ?: 0) > 0,
                onDone = { asking = null })
        }
        // The custom renderer settings from the menu's Placebo… (SettingsRendering.kt)
        if (placebo) RendererDialog(onClose = { placebo = false })
    }
}

/** Somebody knocks: who, Let in and No on the note itself; a press on its words opens the menu. */
@Composable
private fun KnockNote(k: net.gamernova.controltogether.Knock, onLetIn: () -> Unit, onNo: () -> Unit, onOpen: () -> Unit) {
    Box(Modifier.fillMaxSize().padding(top = 14.dp), contentAlignment = Alignment.TopCenter) {
        Row(
            Modifier.clip(RoundedCornerShape(999.dp)).background(Sm.pill).border(1.dp, Color(245, 185, 66, 140), RoundedCornerShape(999.dp))
                .padding(start = 16.dp, end = 6.dp, top = 6.dp, bottom = 6.dp),
            verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Text("${k.name.ifBlank { "?" }} wants to join" + if (k.web) " · from a web browser" else "", color = Color.White,
                style = MaterialTheme.typography.labelLarge, modifier = Modifier.clickable(onClick = onOpen))
            CtButton("Let in", onClick = onLetIn, padding = PaddingValues(horizontal = 14.dp, vertical = 7.dp))
            CtButton("No", primary = false, onClick = onNo, padding = PaddingValues(horizontal = 14.dp, vertical = 7.dp))
        }
    }
}

/** One's own console's or game computer's menu (the desktop's stream menu for its host). */
@Composable
private fun OwnMenu(
    session: ConsoleSession, host: net.gamernova.controltogether.HostShare?, tv: Boolean, padInUse: Boolean, keep: net.gamernova.controltogether.Keep,
    touch: Boolean, onTouch: () -> Unit, showStats: Int, onStats: () -> Unit,
    onClose: () -> Unit, onLeave: () -> Unit, onShare: () -> Unit, onStopSharing: () -> Unit,
    onHostTalk: (Boolean) -> Unit, onHostCamera: ((Boolean) -> Unit)?, onMic: (Boolean) -> Unit, wakes: Boolean, several: () -> Boolean,
    onGames: () -> Unit, onAsk: (OwnAsk) -> Unit, onDesktop: () -> Unit, onPlacebo: () -> Unit,
    onSettings: () -> Unit, onKeys: (() -> Unit)?, onFriends: () -> Unit,
    onDisplay: (() -> Unit)?, onArrange: (() -> Unit)?, mouseAims: Boolean?, onMouseAims: ((Boolean) -> Unit)?,
    onChat: () -> Unit, onMusic: () -> Unit,
) {
    val stats by session.stats.collectAsState()
    val state by session.state.collectAsState()
    val mic by session.mic.collectAsState()
    val takesMic by session.takesMic.collectAsState()
    val mode by session.gcMode.collectAsState()
    val switching by session.gcSwitching.collectAsState()
    val features by session.gcFeatures.collectAsState()
    val off by session.controllerOff.collectAsState()
    val there = session.name
    val canLaunch = session.computer && (features and net.gamernova.controltogether.OwnNative.GC_LAUNCH) != 0
    val canPower = session.computer && (features and net.gamernova.controltogether.OwnNative.GC_POWER) != 0
    val playing = state is ConsoleSession.State.Playing
    val s = stats
    val conn = Connection(
        text = when {
            !playing -> "${session.name} is asleep"
            host != null -> "Hosting on ${session.name}"
            else -> "Connected to ${session.name}"
        },
        waiting = !playing || switching != 0,
        mbps = if (playing) s?.let { it.kbps / 1000 } else null, loss = if (playing) s?.loss?.takeIf { it >= 0 } else null,
        dropped = s?.dropped?.takeIf { it > 0 } ?: 0,
    )
    var volume by remember { mutableStateOf(keep.gameVolume) }
    StreamMenu(
        onClose = onClose, exitText = "End session", onExit = onLeave, cap = menuCap(tv, padInUse),
        connection = { m -> ConnectionPill(conn, m) { LiveBadge() } },
        extraExits = { GoLivePill() },
        below = { LiveProblem() },
        madeBy = madeByLine(),
        panel = {
            if (host != null) HostRoomPanel(host, onTalk = onHostTalk, onCamera = onHostCamera, onVoiceSettings = { SettingsNav.at("voice"); onSettings() }, onFriends = onFriends,
                onChat = onChat, onMusic = onMusic, onStop = { onClose(); onStopSharing() },
                onReact = { onClose(); Emotes.react(host.emotePacks, host.keepPack(), true) })
            else {
                PanelHeader(null, null, "Play Together", "Only you play now.")
                Text("Share it: friends join with the app or in a web browser, play along with their own controllers, talk and use the webcam.",
                    color = Ct.textSoft, fontSize = 13.sp)
                CtButton("Share with friends", onClick = onShare, icon = "people", modifier = Modifier.padding(top = 4.dp))
                ButtonRow(spacing = 8.dp) { PanelPill("Friends", "people", onClick = onFriends) }
            }
        },
        dock = {
            if (playing) {
                VolumeGroup(volume) { v -> volume = v; keep.gameVolume = v; session.volume = v / 100f }
                DockLine()
                QualityGroup(onPlacebo)
                // A game computer's bit rate while playing (the desktop's room panel has it): 1.0.0 and newer take it at once
                if (session.computer && (features and net.gamernova.controltogether.OwnNative.GC_RATE) != 0) GcBitrateMenu(session)
                ControllerMenu(keep, onControllers = { SettingsNav.at("controllers"); onSettings() }, onKeys = onKeys)
                if (onDisplay != null) OverlaysMenu(onArrange, onDisplay)
            }
            LiveDockMenus()
            if (playing) {
                DockLine()
                // The console's own microphone; a game computer's "ControlTogether microphone" where it has one
                if (!session.computer || takesMic)
                    DockButton(if (mic) "mic" else "mic-off", checked = mic,
                        tip = if (session.computer) (if (mic) "Microphone on $there: on" else "Microphone on $there: off")
                        else if (mic) "Console mic on" else "Console mic off") { onMic(!mic) }
                val many = session.computer && several()
                DockButton("gamepad", when {
                    off && many -> "Connect controllers"
                    off -> "Connect controller"
                    many -> "Disconnect controllers"
                    else -> "Disconnect controller"
                }, checked = off, tip = when {
                    off -> "Your controller is disconnected: the game gets nothing from it, and nobody sees it. Connect it again to play."
                    many -> "All controllers here stop playing and leave everybody's display, until you connect them again."
                    else -> "Your controller stops playing and leaves everybody's display, until you connect it again."
                }) { session.setControllerOff(!off) }
                if (mouseAims != null && onMouseAims != null)
                    DockButton("keyboard", "Mouse aims", checked = mouseAims,
                        tip = if (mouseAims) "While you play, the mouse is caught and aims. This menu lets it go."
                        else "Aim with the mouse and walk with the keys, as in a game on a computer") { onMouseAims(!mouseAims) }
                // A SteamOS game computer: to Desktop Mode and back (not while it switches; while its desktop waits for a choice, back to Game Mode)
                if (session.computer && mode > 0)
                    DockButton(if (mode == 1) "monitor" else "gamepad", if (mode == 1) "Desktop Mode" else "Game Mode",
                        tip = if (mode == 1) "Switch $there to Desktop Mode" else "Switch $there to Game Mode",
                        enabled = switching == 0 || switching == 3) { onAsk(OwnAsk.Mode(toDesktop = mode == 1)) }
                if (canLaunch || canPower) DockMenu("power", "Game computer") { close ->
                    if (canLaunch) {
                        SmEntry("Start Big Picture", "Steam's big screen on $there", icon = "tv") { close(); session.launch(0); onClose() }
                        SmEntry("Start a game…", "One of Steam's games installed there", icon = "play") { close(); onGames() }
                    }
                    if (canLaunch && canPower) SmMenuLine()
                    if (canPower) {
                        SmEntry("Sleep", if (wakes) "Ends the session; the app wakes it next time" else "Ends the session; wake it there to play again",
                            icon = "moon") { close(); onAsk(OwnAsk.Power(1)) }
                        SmEntry("Restart", "Ends the session; back in a minute or two", icon = "refresh") { close(); onAsk(OwnAsk.Power(2)) }
                        SmEntry("Shut down", "Ends the session; switch it on there to play again", icon = "power", danger = true) {
                            close(); onAsk(OwnAsk.Power(3))
                        }
                    }
                }
                if (session.computer && !tv) DockButton("remote-desktop", "Its desktop", onClick = onDesktop)
                // A console rests from here (a game computer sleeps from its own menu above, asked first)
                if (!session.computer) DockButton("moon", "Put it to rest", tip = "The console goes to rest mode; the session ends") {
                    onClose(); session.sleep()
                }
                if (!tv) DockButton(null, if (touch) "Hide touch" else "Touch controls", checked = touch, onClick = onTouch)
                StatsButton(showStats, onStats)
            }
            DockButton("sliders", tip = "Settings", onClick = onSettings)
        },
    )
}

@Composable
private fun Centre(active: Boolean = true, content: @Composable () -> Unit) {
    // `active` false: under the stream menu, not a layer of the remote's until that closes (Remote.kt)
    Box(Modifier.fillMaxSize().background(Ct.ground.copy(alpha = 0.92f)).remoteLayer("a note", active), contentAlignment = Alignment.Center) {
        Column(Modifier.widthIn(max = 480.dp).padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally) { content() }
    }
}

/**
 * Pairing with a game computer, as the desktop's page (GameComputerPairDialog): it shows an 8-digit PIN
 * on its screen, typed here once.
 */
@Composable
fun PairScreen(computer: FoundGameComputer, appId: String, appName: String, onDone: (MyGameComputer) -> Unit, onClose: () -> Unit) {
    val scope = rememberCoroutineScope()
    var pin by remember { mutableStateOf("") }
    var asked by remember { mutableStateOf(false) }
    var shown by remember { mutableStateOf(true) }
    var busy by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf("") }
    val there = computer.name.ifBlank { "the game computer" }
    androidx.compose.runtime.LaunchedEffect(Unit) {
        shown = withContext(Dispatchers.IO) { Native.gcAskPin(computer.address, appId, appName) }
        asked = true
        if (!shown) error = "It shows no PIN. On the computer: controltogether-host pair, or the notification of its service."
    }
    val pair: () -> Unit = {
        if (!busy && pin.length == 8) {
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
        }
    }
    CtPage("Pair $there", onBack = onClose, layer = "pairing", header = "Game computer",
        button = if (busy) "Pairing…" else "Pair", buttonEnabled = !busy && pin.length == 8, onButton = pair) {
        FormCard(
            title = "Type the PIN it shows",
            text = if (!asked) "Asking $there to show a PIN…"
                else if (shown) "$there shows an 8-digit PIN on its screen now. Type it here to pair this app with it, once."
                else "$there has a PIN ready. Type it here to pair this app with it, once.",
            footnote = "On a Steam Deck in Game Mode it shows over the game. No PIN on its screen (a computer without a desktop)? Run controltogether-host pair on it, in a terminal or over SSH: it shows the same PIN. The PIN works for 5 minutes.",
        ) {
            FormLabel("PIN")
            CtTextField(
                value = pin, onValueChange = { pin = it.filter(Char::isDigit).take(8) }, singleLine = true,
                placeholder = { Text("8 digits", color = Ct.textDim) },
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = androidx.compose.ui.text.input.ImeAction.Done),
                keyboardActions = androidx.compose.foundation.text.KeyboardActions(onDone = { pair() }),
                colors = pageFieldColors(), textStyle = TextStyle(fontFamily = Jakarta, fontSize = 22.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 6.sp, color = Ct.text),
                shape = RoundedCornerShape(14.dp), modifier = Modifier.fillMaxWidth(),
            )
            if (error.isNotEmpty()) Text(error, color = Ct.bad, fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 19.sp)
            Row(verticalAlignment = Alignment.CenterVertically) {
                CtButton("Show a new PIN", primary = false, icon = "refresh", onClick = {
                    error = ""
                    scope.launch { shown = withContext(Dispatchers.IO) { Native.gcAskPin(computer.address, appId, appName) } }
                }, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp))
                if (busy) {
                    Spacer(Modifier.size(14.dp))
                    CircularProgressIndicator(color = Ct.focus, strokeWidth = 3.dp, modifier = Modifier.size(22.dp))
                }
            }
        }
    }
}
