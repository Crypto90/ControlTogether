// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.RadioButton
import androidx.compose.material3.RadioButtonDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.ConsoleSession
import net.gamernova.controltogether.MyGameComputer
import net.gamernova.controltogether.OwnNative
import net.gamernova.controltogether.OwnSettings
import org.json.JSONArray
import org.json.JSONObject

/**
 * A question before something that ends or changes the session, as the desktop's boxes ask it: a
 * title, what happens, and the answer that does it (red where it cannot be undone). The desktop's
 * dialog (Dialogs.kt); [kicker] and [icon] as its ConfirmDialog's options.
 */
@Composable
fun OwnQuestion(title: String, text: String, yes: String, onYes: () -> Unit, onNo: () -> Unit, danger: Boolean = false, no: String = "Cancel",
    kicker: String = "", icon: String? = null, kind: DialogKind = if (danger) DialogKind.Danger else DialogKind.Question) {
    CtQuestion(title, text, yes, onYes, onNo, danger = danger, no = no, kind = kind, kicker = kicker, icon = icon)
}

/** A notice that stays until OK, as the desktop's info box: a small heading, a title, what it says. */
@Composable
fun OwnInfo(kicker: String, title: String, text: String, onClose: () -> Unit, icon: String? = null, kind: DialogKind? = null) {
    // A game computer's answer to Update (gcUpdateWords), in the desktop's kinds: on its way, how to, or what went wrong
    val k = kind ?: when {
        kicker != "Game computer" -> DialogKind.Info
        title.startsWith("Updating ") -> DialogKind.Done
        text.startsWith("It has ") -> DialogKind.Info
        else -> DialogKind.Warning
    }
    CtNotice(title, text, onClose, kicker = kicker, kind = k, icon = icon)
}

/**
 * A game computer's answer to Update on its card, in the desktop's words (Main.qml's
 * onGameComputerUpdateAnswer and showGameComputerUpdateHelp): a kicker, a title and the text.
 */
fun gcUpdateWords(name: String, system: String, version: String, answer: Int, text: String): Triple<String, String, String> {
    val kicker = "Game computer"
    return when (answer) {
        1 -> Triple(kicker, "Updating $name",
            if (system == "linux" || system.isEmpty())
                "$name looks for the newest version now and puts it in place once nobody plays on it. Then it starts anew, which takes a moment: its card shows the new version."
            else "$name looks for the newest version of the app now and puts it in place once nobody plays on it, as the app's own Update does there. Then it starts anew, which takes a moment: its card shows the new version.")
        2 -> Triple(kicker, "Update $name",
            "It has ${version.ifEmpty { "?" }} · This app is ${net.gamernova.controltogether.Native.version()}\n\n" +
                if (system == "linux")
                    "Its game computer came with the app there. Open ControlTogether on $name (on a Steam Deck or Steam Machine: in Desktop Mode) and update it under Settings › Updates & logs. From 0.9.8 on, Update here does that from afar."
                else "Its game computer came with the app there. Open ControlTogether on $name and update it under Settings › Updates & logs. From 0.9.8 on, Update here does that from afar.")
        -1 -> Triple(kicker, "Update $name", "$name does not know this app any more: pair again, then Update.")
        0 -> Triple(kicker, "Update $name", "$name does not answer. Is controltogether-host running there?")
        else -> Triple(kicker, "Update $name", text.ifBlank { "$name cannot update itself right now." })
    }
}

/**
 * The rest of the session's menu for one's own console or game computer, as the desktop's stream
 * menu has it: its microphone; a SteamOS game computer's Game Mode and Desktop Mode; Big Picture,
 * Steam's games, sleep, restart and shut down.
 */
@Composable
fun OwnMenuExtras(session: ConsoleSession, onMic: (Boolean) -> Unit, onClose: () -> Unit, onGames: () -> Unit,
    onAsk: (OwnAsk) -> Unit, wakes: Boolean = false, several: Boolean = false) {
    val mic by session.mic.collectAsState()
    val takesMic by session.takesMic.collectAsState()
    val mode by session.gcMode.collectAsState()
    val switching by session.gcSwitching.collectAsState()
    val features by session.gcFeatures.collectAsState()
    val there = session.name
    val canLaunch = session.computer && (features and OwnNative.GC_LAUNCH) != 0
    val canPower = session.computer && (features and OwnNative.GC_POWER) != 0
    val off by session.controllerOff.collectAsState()
    ButtonRow(Modifier.padding(top = 10.dp)) {
        // The desktop's: the controller(s) here out of the game until connected again
        CtButton(
            when {
                off && several -> "Connect controllers"
                off -> "Connect controller"
                several -> "Disconnect controllers"
                else -> "Disconnect controller"
            },
            primary = false, onClick = { session.setControllerOff(!off) },
        )
        // The console's own microphone; a game computer's "ControlTogether microphone" where it has one (the voice chat has its own switch)
        if (!session.computer || takesMic)
            CtButton(
                when {
                    session.computer -> if (mic) "Microphone on $there: on" else "Microphone on $there: off"
                    else -> if (mic) "Console mic on" else "Console mic off"
                },
                primary = false, onClick = { onMic(!mic) },
            )
        // A SteamOS game computer: to Desktop Mode and back (not while it switches; while its desktop waits for a choice, back to Game Mode)
        if (session.computer && mode > 0)
            CtButton(if (mode == 1) "Desktop Mode" else "Game Mode", primary = false, enabled = switching == 0 || switching == 3,
                onClick = { onAsk(OwnAsk.Mode(toDesktop = mode == 1)) })
    }
    // The desktop's "Game computer" menu: each entry with its line
    if (canLaunch || canPower) {
        Text("Game computer", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 12.dp))
        Column(Modifier.padding(top = 6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            if (canLaunch) {
                MenuEntry("Start Big Picture", "Steam's big screen on $there") { session.launch(0); onClose() }
                MenuEntry("Start a game…", "One of Steam's games installed there", onClick = onGames)
            }
            if (canPower) {
                MenuEntry("Sleep", if (wakes) "Ends the session; the app wakes it next time" else "Ends the session; wake it there to play again") {
                    onAsk(OwnAsk.Power(1))
                }
                MenuEntry("Restart", "Ends the session; back in a minute or two") { onAsk(OwnAsk.Power(2)) }
                MenuEntry("Shut down", "Ends the session; switch it on there to play again", danger = true) { onAsk(OwnAsk.Power(3)) }
            }
        }
    }
}

@Composable
private fun MenuEntry(text: String, detail: String, danger: Boolean = false, onClick: () -> Unit) {
    Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).background(Ct.cardHigh).clickable(onClick = onClick)
        .padding(horizontal = 12.dp, vertical = 8.dp)) {
        Text(text, style = MaterialTheme.typography.titleSmall, color = if (danger) Ct.bad else Ct.text)
        Text(detail, style = MaterialTheme.typography.bodySmall, color = Ct.textDim)
    }
}

/** A question the menu asks before it does it. */
sealed class OwnAsk {
    data class Mode(val toDesktop: Boolean) : OwnAsk()
    data class Power(val action: Int) : OwnAsk()
}

/** The desktop's questions for switching modes and for sleep, restart and shut down (GameComputerModeDialog, GameComputerPowerDialog). */
@Composable
fun OwnAskDialog(ask: OwnAsk, session: ConsoleSession, wakes: Boolean, friends: Boolean, onDone: () -> Unit) {
    val there = session.name
    val friendsLine = if (friends) "\n\nYour friends leave the room with the session." else ""
    when (ask) {
        is OwnAsk.Mode -> OwnQuestion(
            if (ask.toDesktop) "Switch $there to Desktop Mode?" else "Switch $there to Game Mode?",
            if (ask.toDesktop) "Steam closes on $there, and with it the game that runs there. You stay connected: the desktop comes in a few seconds.\n\n" +
                "The first time, somebody at $there chooses on its screen what to share; it remembers it after that."
            else "The desktop closes on $there, with the programs open there, and Steam starts in Game Mode. You stay connected: the game screen comes in a few seconds.",
            if (ask.toDesktop) "Switch to Desktop Mode" else "Switch to Game Mode",
            onYes = { session.switchMode(if (ask.toDesktop) 2 else 1); onDone() }, onNo = onDone,
            kicker = there, icon = if (ask.toDesktop) "monitor" else "gamepad",
        )
        is OwnAsk.Power -> OwnQuestion(
            when (ask.action) { 1 -> "Put $there to sleep?"; 2 -> "Restart $there?"; else -> "Shut down $there?" },
            when (ask.action) {
                1 -> if (wakes) "The session ends, and $there sleeps. Play on it again and the app wakes it."
                    else "The session ends, and $there sleeps. Wake it there to play again: it was not set up to wake over the network (controltogether-host wake)."
                2 -> "The session ends, and $there restarts. Programs open there are closed, so what is not saved there is lost. Play on it again in a minute or two."
                else -> "The session ends, and $there shuts down. Programs open there are closed, so what is not saved there is lost. Somebody there switches it on again."
            } + friendsLine,
            when (ask.action) { 1 -> "Sleep"; 2 -> "Restart"; else -> "Shut down" },
            onYes = { session.power(ask.action); onDone() }, onNo = onDone,
            // The desktop's GameComputerPowerDialog: a question for sleep, a warning for the others, shut down red
            danger = ask.action == 3, kicker = there, icon = when (ask.action) { 1 -> "moon"; 2 -> "refresh"; else -> "power" },
            kind = if (ask.action == 1) DialogKind.Question else DialogKind.Warning,
        )
    }
}

/**
 * Over the game while it is woken, or while a game computer switches modes, in the desktop's words
 * (StreamView): the session stays, the picture comes back.
 */
@Composable
fun OwnSwitchingLayer(session: ConsoleSession, onMenu: () -> Unit) {
    val switching by session.gcSwitching.collectAsState()
    if (switching == 0) return
    val there = session.name
    val (title, text) = when (switching) {
        1 -> "Switching to Desktop Mode" to "$there changes modes. You stay connected: the picture comes back in a moment."
        2 -> "Switching to Game Mode" to "$there changes modes. You stay connected: the picture comes back in a moment."
        3 -> "Choose what to share" to "$there is in Desktop Mode and asks on its own screen what to share. Somebody there chooses once; it remembers it."
        5 -> "Reconnecting to $there" to "The connection to $there dropped. You and your friends stay in the room: the picture comes back as soon as it answers, within a minute."
        else -> "Switching modes" to "$there changes modes. You stay connected: the picture comes back in a moment."
    }
    // The desktop's steps of it, the first one under way
    val steps = when (switching) {
        5 -> listOf("Reaching it again", "The picture comes")
        3 -> listOf("Somebody chooses there", "The picture comes")
        else -> listOf("Switching modes", "The picture comes")
    }
    Box(Modifier.fillMaxSize().background(Ct.ground.copy(alpha = 0.92f)).remoteLayer("switching modes"), contentAlignment = Alignment.Center) {
        Column(Modifier.widthIn(max = 480.dp).padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            CircularProgressIndicator(color = Ct.focus)
            Text(title, style = MaterialTheme.typography.titleMedium, modifier = Modifier.padding(top = 14.dp))
            Text(text, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
            Text(steps.joinToString("  ›  "), style = MaterialTheme.typography.bodySmall, color = Ct.textDim, modifier = Modifier.padding(top = 6.dp))
            CtButton("Menu", primary = false, onClick = onMenu, modifier = Modifier.padding(top = 14.dp))
        }
    }
}

/** The connection loses packets now (over Settings' share): the desktop's note in the corner. */
@Composable
fun WeakConnectionNote(session: ConsoleSession, modifier: Modifier = Modifier) {
    val weak by session.weak.collectAsState()
    if (!weak) return
    Row(
        modifier.clip(RoundedCornerShape(20.dp)).background(Color(14 / 255f, 11 / 255f, 30 / 255f, 0.88f))
            .border(1.dp, Color(245 / 255f, 185 / 255f, 66 / 255f, 0.55f), RoundedCornerShape(20.dp))
            .padding(horizontal = 16.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(10.dp).clip(RoundedCornerShape(5.dp)).background(Ct.wait))
        Spacer(Modifier.size(8.dp))
        Text("Weak connection", color = Color(0xFFFDE4A8), style = MaterialTheme.typography.labelLarge)
    }
}

/**
 * The passcode of the user on a console, saved so that the app enters it on connecting, as the
 * desktop's page (ConsolePinDialog): Save in its title bar.
 */
@Composable
fun ConsolePinScreen(name: String, pin: String, onSave: (String) -> Unit, onClose: () -> Unit) {
    var text by remember { mutableStateOf(pin) }
    val ok = text.length == 4
    CtPage("Console login PIN", onBack = onClose, layer = "the console's PIN", header = name,
        button = "Save", buttonEnabled = ok, onButton = { if (ok) onSave(text) }) {
        FormCard(
            title = "Log in without typing",
            text = "If your user on the console is protected with a 4-digit passcode, the console asks for it every time you connect. Save it here and the app enters it for you.",
            footnote = "This is the passcode of your PlayStation user, not the 8-digit number used to register the console.",
        ) {
            FieldLabel("Login PIN")
            CtTextField(
                value = text, onValueChange = { text = it.filter(Char::isDigit).take(4) }, singleLine = true,
                placeholder = { Text("4 digits", color = Ct.textDim) },
                keyboardOptions = androidx.compose.foundation.text.KeyboardOptions(keyboardType = androidx.compose.ui.text.input.KeyboardType.NumberPassword,
                    imeAction = androidx.compose.ui.text.input.ImeAction.Done),
                keyboardActions = androidx.compose.foundation.text.KeyboardActions(onDone = { if (ok) onSave(text) }),
                colors = pageFieldColors(),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 24.sp, fontWeight = androidx.compose.ui.text.font.FontWeight.ExtraBold, letterSpacing = 12.sp, color = Ct.text),
                shape = RoundedCornerShape(14.dp),
                modifier = Modifier.widthIn(max = 260.dp).fillMaxWidth(),
            )
        }
    }
}

/** A notice from one's own game computer (it cannot restart now, a game did not start), for a few seconds. */
@Composable
fun OwnNotice(session: ConsoleSession, modifier: Modifier = Modifier) {
    val notice by session.notice.collectAsState()
    if (notice.isEmpty()) return
    LaunchedEffect(notice) {
        delay(6000)
        session.clearNotice()
    }
    Text(notice, style = MaterialTheme.typography.bodyMedium, color = Ct.text,
        modifier = modifier.padding(top = 14.dp).widthIn(max = 520.dp).clip(RoundedCornerShape(12.dp)).background(Ct.popup)
            .border(1.dp, Ct.lineStrong, RoundedCornerShape(12.dp)).padding(horizontal = 14.dp, vertical = 8.dp)
            .clickable { session.clearNotice() })
}

/**
 * Starting a game on one's own game computer, as the desktop's (GameComputerGamesDialog): Steam's
 * games installed there, a field to find one, and Big Picture.
 */
@Composable
fun GcGamesDialog(session: ConsoleSession, onClose: () -> Unit) {
    val games by session.games.collectAsState()
    val problem by session.gamesProblem.collectAsState()
    var filter by remember { mutableStateOf("") }
    LaunchedEffect(Unit) { session.listGames() }
    val there = session.name
    val list = games.orEmpty()
    val shown = filter.trim().lowercase().let { f -> if (f.isEmpty()) list else list.filter { it.second.lowercase().contains(f) } }
    // In the desktop's box (GameComputerGamesDialog): its games under the text, Big Picture the primary answer
    CtDialog(DialogSpec(
        title = "Start a game on $there",
        text = when {
            games == null -> "Asking Steam there for its games…"
            problem.isNotEmpty() -> problem
            else -> "Steam starts the game there; it comes up in your picture in a moment."
        },
        kind = DialogKind.Question, icon = "play", kicker = there, size = DialogSize.Wide,
        primary = "Big Picture", onPrimary = { session.launch(0); onClose() },
        secondary = "Cancel", onSecondary = onClose, bodyBesideBadge = false,
    )) {
        if (list.size > 8)
            CtTextField(
                value = filter, onValueChange = { filter = it }, singleLine = true,
                placeholder = { Text("Find a game", color = Ct.textDim) },
                colors = pageFieldColors(), shape = RoundedCornerShape(14.dp),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, color = Ct.text),
                modifier = Modifier.fillMaxWidth(),
            )
        if (games == null) CircularProgressIndicator(color = Ct.focus, strokeWidth = 3.dp, modifier = Modifier.size(24.dp))
        Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
            shown.forEach { (appid, name) -> GameRow(name) { session.launch(appid); onClose() } }
        }
        if (games != null && list.isNotEmpty() && shown.isEmpty())
            Text("No game there is called like that.", color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp)
    }
}

/** A game of the list: its name, the whole row starts it, with the focus ring on a TV. */
@Composable
private fun GameRow(name: String, onClick: () -> Unit) {
    val interaction = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(12.dp)
    Row(
        Modifier.fillMaxWidth().clip(shape).background(if (focused) Ct.raised else Color.White.copy(alpha = 0.03f))
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Ct.line, shape)
            .clickable(interactionSource = interaction, indication = null, role = androidx.compose.ui.semantics.Role.Button, onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 11.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        CtIcon("play", Modifier.size(14.dp), color = Ct.textSoft)
        Spacer(Modifier.size(10.dp))
        Text(name, color = Ct.text, fontFamily = Jakarta, fontSize = 15.sp, fontWeight = androidx.compose.ui.text.font.FontWeight.Bold, maxLines = 1,
            overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis)
    }
}

/**
 * What a game computer shares, as the desktop's page (GameComputerShareDialog): its whole screen, as a
 * console does, or one of its windows or screens from the list it gives. Save in its title bar.
 */
@Composable
fun GcShareScreen(computer: MyGameComputer, appId: String, own: OwnSettings, onClose: () -> Unit) {
    var targets by remember { mutableStateOf<List<JSONObject>?>(null) }
    var error by remember { mutableStateOf("") }
    var choice by remember { mutableIntStateOf(-1) }
    val name = computer.name.ifBlank { "the game computer" }
    LaunchedEffect(Unit) {
        val answer = withContext(Dispatchers.IO) { String(OwnNative.gcTargets(computer.address, appId, computer.pairing), Charsets.UTF_8) }
        if (answer.startsWith("!")) {
            error = answer.substring(1)
            targets = emptyList()
            return@LaunchedEffect
        }
        val list = runCatching { JSONArray(answer).let { a -> (0 until a.length()).map { a.getJSONObject(it) } } }.getOrDefault(emptyList())
        targets = list
        // What it shares now, if it still has it
        val now = runCatching { JSONObject(own.gcTarget(computer.id)) }.getOrNull()
        if (now != null && now.optString("kind").isNotEmpty())
            choice = list.indexOfFirst { t ->
                t.optString("kind") == now.optString("kind") &&
                    (t.optString("handle") == now.optString("handle") || (t.optString("kind") == "window" && t.optString("app").isNotEmpty() && t.optString("app") == now.optString("app")))
            }
    }
    fun line(t: JSONObject): String = when {
        t.optString("kind") == "screen" -> "Whole screen · ${t.optInt("width")} × ${t.optInt("height")}"
        t.optString("kind") == "node" -> "Steam's Game Mode picture, without asking"
        t.optString("kind") == "virtual" -> "An extra screen made for the picture, at its size · what you move onto it, or everything when its TV is off"
        t.optString("kind") == "portal" -> "This desktop asks on its own screen once what to share, then remembers it"
        t.optString("kind") == "test" -> "Moving test picture and a beep, for trying it out"
        t.optBoolean("xbox") -> "Xbox app · Remote Play or cloud gaming"
        else -> t.optString("app")
    }
    val canSave = choice < 0 || (targets != null && choice < targets!!.size)
    CtPage("What $name shares", onBack = onClose, layer = "what it shares", header = "Game computer",
        button = "Save", buttonEnabled = canSave, onButton = {
            if (canSave) {
                own.setGcTarget(computer.id, if (choice < 0) "" else targets!![choice].toString())
                onClose()
            }
        }) {
        FormCard(
            title = "Its picture",
            text = "A game computer shares its whole screen, as a console does: whatever runs there, Steam Big Picture or a game in full screen. Or one window or screen of it.",
            footnote = if (error.isEmpty()) "A window of your choice follows it when it moves. It has to be open when you start." else "",
        ) {
            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                ShareRow("Its whole screen (as a console)", "", choice < 0) { choice = -1 }
                val list = targets
                if (list == null) Row(Modifier.padding(12.dp), verticalAlignment = Alignment.CenterVertically) {
                    CircularProgressIndicator(color = Ct.focus, strokeWidth = 3.dp, modifier = Modifier.size(22.dp))
                    Spacer(Modifier.size(12.dp))
                    Text("Asking $name what it can share…", color = Ct.textSoft, fontFamily = Jakarta, fontSize = 14.sp)
                }
                else list.forEachIndexed { i, t ->
                    ShareRow((t.optString("title").ifBlank { t.optString("app").ifBlank { "Window" } }) + if (t.optBoolean("game")) "  ·  game" else "",
                        line(t), choice == i) { choice = i }
                }
            }
            if (error.isNotEmpty()) Text(error, color = Ct.bad, fontFamily = Jakarta, fontSize = 13.sp)
        }
    }
}

/** A choice of what it shares: the round mark, its name and line; the whole row chooses it, with the focus ring on a TV. */
@Composable
private fun ShareRow(title: String, line: String, chosen: Boolean, onChoose: () -> Unit) {
    val interaction = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(14.dp)
    Row(
        Modifier.fillMaxWidth().clip(shape)
            .background(if (chosen) Color(140 / 255f, 82 / 255f, 1f, 0.12f) else if (focused) Ct.raised else Color.Transparent)
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else if (chosen) Ct.brandFrom.copy(alpha = 0.55f) else Ct.line, shape)
            .clickable(interactionSource = interaction, indication = null, role = androidx.compose.ui.semantics.Role.RadioButton, onClick = onChoose)
            .padding(horizontal = 14.dp, vertical = 11.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(20.dp).clip(androidx.compose.foundation.shape.CircleShape)
            .border(2.dp, if (chosen) Ct.brandFrom else Ct.textDim, androidx.compose.foundation.shape.CircleShape), contentAlignment = Alignment.Center) {
            if (chosen) Box(Modifier.size(10.dp).clip(androidx.compose.foundation.shape.CircleShape).background(Ct.brandFrom))
        }
        Spacer(Modifier.size(12.dp))
        Column(Modifier.weight(1f)) {
            Text(title, color = Ct.text, fontFamily = Jakarta, fontSize = 15.sp, fontWeight = androidx.compose.ui.text.font.FontWeight.Bold)
            if (line.isNotEmpty()) Text(line, color = Ct.textDim, fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 17.sp)
        }
    }
}

/** Whether a game computer's version is older than this app's ("0.9.8" before "1.0.1"): its card offers Update. */
fun olderThanApp(version: String): Boolean {
    if (version.isBlank()) return false
    fun parts(v: String) = v.trim().split('.', '-').mapNotNull { it.toIntOrNull() }
    val app = parts(net.gamernova.controltogether.Native.version())
    val it = parts(version)
    for (i in 0 until maxOf(app.size, it.size)) {
        val a = app.getOrElse(i) { 0 }
        val b = it.getOrElse(i) { 0 }
        if (a != b) return b < a
    }
    return false
}
