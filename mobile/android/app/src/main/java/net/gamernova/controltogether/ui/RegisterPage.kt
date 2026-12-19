// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.ConsoleStore
import net.gamernova.controltogether.FoundConsole
import net.gamernova.controltogether.MyConsole
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.OwnSettings
import net.gamernova.controltogether.Psn
import net.gamernova.controltogether.PsnAway
import net.gamernova.controltogether.Streamer
import org.json.JSONObject

/** The UI pictures' ways into the Register page's steps: signed in already, the account knows the console, More open. */
object RegisterTest {
    @Volatile var signedIn = false
    @Volatile var known = false
    @Volatile var more = false
}

/** The console's kinds as registering knows them (the library's targets): a PS5; a PS4 by its system software, 8.0 or newer, 7.x. */
private const val TARGET_PS5 = 1000100
private const val TARGET_PS4_8 = 1000
private const val TARGET_PS4_7 = 900

/**
 * Registering this app with a console, once, as the desktop's page (RegistDialog.qml): three steps in the
 * order they are done, the PlayStation account, the page on the console, the number it shows (or none,
 * where the account signed in knows the console). What the app knows by itself is behind More. While it
 * registers the page says so, and why it did not work; opened from the Host page, it goes back there.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun RegisterScreen(console: FoundConsole, store: ConsoleStore, onDone: (MyConsole) -> Unit, onClose: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val own = remember { OwnSettings(context) }
    val away = PsnAway.get(context)
    var host by remember { mutableStateOf(console.host) }
    /** Which console it is; what the network said of it until another is chosen under More. */
    var ps5 by remember { mutableStateOf(console.ps5) }
    var target by remember { mutableIntStateOf(console.target) }
    var pin by remember { mutableStateOf("") }
    var loginPin by remember { mutableStateOf("") }
    var account by remember { mutableStateOf(if (RegisterTest.signedIn) "aBcD1234eFg=" else store.accountId) }
    /** The rest of the fields: shown at once where the address is still missing. */
    var more by remember { mutableStateOf(console.host.isBlank() || RegisterTest.more) }
    var signingIn by remember { mutableStateOf(false) }
    var signInError by remember { mutableStateOf("") }
    /** Look it up by my PSN name: its field under the step. */
    var lookUp by remember { mutableStateOf(false) }
    /** Registering with the number, or by itself through PSN, and why that did not work. */
    var busy by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf("") }
    var autoBusy by remember { mutableStateOf(false) }
    var autoError by remember { mutableStateOf("") }
    /** Change: the account's field under More gets the focus. */
    var toAccount by remember { mutableIntStateOf(0) }
    val accountFocus = remember { FocusRequester() }
    LaunchedEffect(toAccount) {
        if (toAccount == 0) return@LaunchedEffect
        withFrameNanos { } // shown first
        runCatching { accountFocus.requestFocus() }
    }
    // The account's consoles anew: with them the app may know this one
    LaunchedEffect(away.signedIn) { away.update() }
    if (signingIn) {
        PsnSignIn(
            onAccount = { account = it; store.accountId = it; signingIn = false; signInError = ""; lookUp = false },
            onError = { signInError = it; signingIn = false },
            onClose = { signingIn = false },
        )
        return
    }

    val address = host.trim()
    /** Still the one the network showed (no other address or kind chosen). */
    val found = address.isNotEmpty() && address == console.host && ps5 == console.ps5
    val name = if (found) console.name else ""
    val signedIn = Psn.isAccountId(account)
    // Signed in to PSN and PSN knows it: it registers by itself, without the number
    val known = found && (RegisterTest.known || away.registerDuid(console) != null)
    val working = busy || autoBusy
    val ready = !working && address.isNotEmpty() && pin.length == 8 && signedIn && (loginPin.isEmpty() || loginPin.length == 4)

    /** Registered: kept under the id the network shows for it, which is its network card's number; with its login PIN. */
    fun registered(answer: String) {
        val o = runCatching { JSONObject(answer) }.getOrDefault(JSONObject())
        val id = if (address == console.host) console.id else o.optString("mac").uppercase()
        if (loginPin.length == 4) own.setConsolePin(id.ifEmpty { address }, loginPin)
        onDone(MyConsole(id, address, o.optString("nickname").ifBlank { name }, ps5, answer))
    }
    val register: () -> Unit = {
        if (ready) {
            busy = true
            error = ""
            store.accountId = account
            val which = target
            scope.launch {
                val answer = withContext(Dispatchers.IO) { Native.consoleRegister(address, ps5, which, account, pin) }
                busy = false
                if (answer.startsWith("!")) error = answer.substring(1) else registered(answer)
            }
        }
    }
    val byItself: () -> Unit = {
        if (!working) {
            autoBusy = true
            autoError = ""
            scope.launch {
                val r = withContext(Dispatchers.IO) { runCatching { away.register(console) } }
                autoBusy = false
                r.onSuccess { registered(it) }.onFailure { autoError = it.message ?: "Registering through PSN did not work." }
            }
        }
    }

    CtPage(if (name.isNotBlank()) "Set up $name" else "Register a console", onBack = onClose, layer = "registering",
        button = if (working) "Registering…" else "Register", buttonEnabled = ready, onButton = register) {
        // ---- 1: the PlayStation account
        StepCard(1, "Sign in to PlayStation", done = signedIn) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                StepText(if (signedIn) "Done: the app has your account ID, never your password."
                    else "On Sony's own page: the app gets your account ID, never your password.", Modifier.weight(1f))
                if (signedIn) {
                    Spacer(Modifier.width(12.dp))
                    PillButton("Change", { more = true; toAccount++ }, kind = "ghost", small = true)
                }
            }
            if (!signedIn) {
                ButtonRow {
                    PillButton("Sign in", { signInError = ""; signingIn = true }, small = true)
                    PillButton("Look it up by my PSN name", { lookUp = !lookUp }, kind = "ghost", small = true)
                }
                if (lookUp) LookUpAccount { account = it; store.accountId = it; lookUp = false; signInError = "" }
            }
            if (signInError.isNotEmpty()) StepText(signInError, color = Ct.bad)
        }
        // ---- the account knows this console: no number needed
        if (known) StepCard(2, "Your account knows this console") {
            Row(verticalAlignment = Alignment.CenterVertically) {
                StepText(if (ps5) "The app registers it by itself. Or use the number below."
                    else "The app registers it by itself, if it is the main PS4 of your account. Or use the number below.", Modifier.weight(1f))
                if (autoBusy) {
                    Spacer(Modifier.width(12.dp))
                    CircularProgressIndicator(color = Ct.focus, strokeWidth = 3.dp, modifier = Modifier.size(22.dp))
                }
            }
            PillButton(if (autoBusy) "Registering…" else "Register by itself", byItself, small = true, enabled = !working)
            if (autoError.isNotEmpty()) StepText(autoError, color = Ct.bad)
        }
        // ---- 2: where the console shows the number
        StepCard(if (known) 0 else 2, if (ps5) "On the PS5, open this page" else "On the PS4, open this page") {
            val path = if (ps5) listOf("Settings", "System", "Remote Play", "Enable Remote Play: on", "Link Device")
                else listOf("Settings", "Remote Play Connection Settings", "Enable Remote Play: on", "Add Device")
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                path.forEachIndexed { i, stop ->
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        CapKey(stop)
                        if (i < path.lastIndex) {
                            Spacer(Modifier.width(8.dp))
                            CtIcon("chevron-right", Modifier.size(14.dp), color = Ct.textDim)
                        }
                    }
                }
            }
            StepText("It shows an 8-digit number, valid for a few minutes.")
        }
        // ---- 3: the number
        StepCard(if (known) 0 else 3, "Type the number here", done = pin.length == 8) {
            // The last thing to do: the keyboard's Done goes on, as the button above
            StepField(pin, { pin = it.filter(Char::isDigit).take(8) }, "8 digits", keyboard = KeyboardType.Number, big = true, onGo = register)
            if (error.isNotEmpty()) StepText(error, color = Ct.bad)
            if (busy) Row(verticalAlignment = Alignment.CenterVertically) {
                CircularProgressIndicator(color = Ct.focus, strokeWidth = 3.dp, modifier = Modifier.size(22.dp))
                Spacer(Modifier.width(12.dp))
                StepText("Registering the console…")
            }
        }
        // ---- everything the app usually knows by itself
        PillButton("More: address, PS4, login PIN", { more = !more }, kind = "ghost", small = true, icon = if (more) "chevron-down" else "chevron-right")
        if (more) PageCard(padding = 20.dp) {
            Column(verticalArrangement = Arrangement.spacedBy(14.dp)) {
                Column {
                    FieldLabel("Console address")
                    StepField(host, { host = it }, "IP address or host name")
                }
                Column {
                    FieldLabel("Console")
                    Segmented(listOf("PS5", "PS4"), if (ps5) 0 else 1, {
                        ps5 = it == 0
                        // The one the network showed keeps what it said of itself
                        target = if (ps5 == console.ps5) console.target else if (ps5) TARGET_PS5 else TARGET_PS4_8
                    })
                }
                // The PS4 registers differently by its system software
                if (!ps5) Column {
                    FieldLabel("PS4 system software")
                    Segmented(listOf("8.0 or newer", "7.0 to 7.55"), when (target) { TARGET_PS4_7 -> 1; 0, TARGET_PS4_8 -> 0; else -> -1 },
                        { target = if (it == 1) TARGET_PS4_7 else TARGET_PS4_8 })
                    StepText("The version is in Settings → System → System Information on the PS4. This app registers a PS4 from 7.0 on.",
                        Modifier.padding(top = 6.dp), color = Ct.textDim)
                }
                Column {
                    FieldLabel("PSN account ID")
                    StepField(account, { account = it.trim() }, "Filled in by signing in", focus = accountFocus)
                    if (signedIn) PillButton("Sign in again", { signInError = ""; signingIn = true }, Modifier.padding(top = 8.dp), kind = "ghost", small = true)
                }
                Column {
                    FieldLabel("Login PIN, if you use one")
                    StepField(loginPin, { loginPin = it.filter(Char::isDigit).take(4) }, "4 digits, or empty", keyboard = KeyboardType.Number)
                }
            }
        }
        Text("Needed once per console.", color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp, modifier = Modifier.padding(start = 4.dp))
    }
}

/** One step: its number (0: none, for another way to do the same), or a tick once it is done. */
@Composable
private fun StepCard(number: Int, title: String, done: Boolean = false, content: @Composable ColumnScope.() -> Unit) {
    val shape = RoundedCornerShape(18.dp)
    val narrow = LocalCtScreen.current.narrow
    Row(
        Modifier.fillMaxWidth().clip(shape).background(Ct.card).border(1.dp, PageLine, shape)
            .padding(start = if (narrow) 14.dp else 20.dp, end = if (narrow) 14.dp else 22.dp, top = 18.dp, bottom = 20.dp),
    ) {
        Box(
            Modifier.size(32.dp).clip(CircleShape)
                .background(if (done) Color(0xFF1F9D6F) else if (number > 0) Ct.brandFrom.copy(alpha = 0.22f) else Color.Transparent),
            contentAlignment = Alignment.Center,
        ) {
            if (done) CtIcon("check", Modifier.size(16.dp))
            else if (number > 0) Text("$number", color = Color(0xFFD9C9FF), fontFamily = Jakarta, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold)
        }
        Spacer(Modifier.width(if (narrow) 12.dp else 16.dp))
        Column(Modifier.weight(1f).padding(top = 4.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(title, color = Ct.text, fontFamily = Jakarta, fontSize = 17.sp, lineHeight = 21.sp, fontWeight = FontWeight.ExtraBold)
            content()
        }
    }
}

@Composable
private fun StepText(text: String, modifier: Modifier = Modifier, color: Color = Ct.textSoft) {
    Text(text, color = color, fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 19.sp, modifier = modifier)
}

/** A field of the page; in streamer mode its text does not show (the account, the address, the numbers). */
@Composable
private fun StepField(
    value: String, onChange: (String) -> Unit, hint: String, modifier: Modifier = Modifier, keyboard: KeyboardType = KeyboardType.Text,
    big: Boolean = false, focus: FocusRequester? = null, onGo: (() -> Unit)? = null,
) {
    CtTextField(
        value = value, onValueChange = onChange, singleLine = true, placeholder = { Text(hint, color = Ct.textDim, fontFamily = Jakarta) },
        keyboardOptions = KeyboardOptions(autoCorrectEnabled = false, keyboardType = keyboard, imeAction = if (onGo != null) ImeAction.Done else ImeAction.Next),
        keyboardActions = if (onGo != null) KeyboardActions(onDone = { onGo() }) else KeyboardActions.Default,
        visualTransformation = if (Streamer.on) PasswordVisualTransformation() else VisualTransformation.None,
        colors = pageFieldColors(), shape = RoundedCornerShape(14.dp),
        textStyle = if (big) TextStyle(fontFamily = Jakarta, fontSize = 20.sp, fontWeight = FontWeight.ExtraBold, letterSpacing = 4.sp, color = Ct.text)
            else TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
        modifier = modifier.fillMaxWidth().then(if (focus != null) Modifier.focusRequester(focus) else Modifier),
    )
}

/** Look it up by my PSN name, as the desktop's page (PSNLoginDialog's look-up): the account's id without signing in. */
@Composable
private fun LookUpAccount(onAccount: (String) -> Unit) {
    val scope = rememberCoroutineScope()
    var onlineId by remember { mutableStateOf("") }
    var looking by remember { mutableStateOf(false) }
    var problem by remember { mutableStateOf("") }
    val look: () -> Unit = {
        val id = onlineId.trim()
        if (id.isNotEmpty() && !looking) {
            looking = true
            problem = ""
            scope.launch {
                val r = withContext(Dispatchers.IO) { runCatching { Psn.lookUp(id) } }
                looking = false
                r.onSuccess(onAccount).onFailure { problem = it.message ?: "" }
            }
        }
    }
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        StepText("Looks up the account ID that belongs to a PSN online ID, without logging in. It works only if your PSN privacy settings let anyone find you when they search.",
            color = Ct.textDim)
        StepField(onlineId, { onlineId = it.take(32) }, "Your PSN name", onGo = look)
        PillButton(if (looking) "Looking…" else "Look up", look, small = true, icon = "search", enabled = !looking && onlineId.isNotBlank())
        if (problem.isNotEmpty()) StepText("That did not work: $problem", color = Ct.bad)
    }
}
