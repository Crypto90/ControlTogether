// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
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
import androidx.compose.material3.OutlinedTextField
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
 * title, what happens, and the answer that does it (red where it cannot be undone).
 */
@Composable
fun OwnQuestion(title: String, text: String, yes: String, onYes: () -> Unit, onNo: () -> Unit, danger: Boolean = false, no: String = "Cancel") {
    Dialog(onDismissRequest = onNo) {
        Column(
            Modifier.widthIn(max = 460.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                .border(1.dp, Ct.lineStrong, RoundedCornerShape(22.dp)).padding(22.dp),
        ) {
            Text(title, style = MaterialTheme.typography.titleLarge)
            Text(text, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 8.dp, bottom = 16.dp))
            ButtonRow {
                if (danger)
                    Text(yes, style = MaterialTheme.typography.labelLarge, color = Color.White,
                        modifier = Modifier.clip(RoundedCornerShape(999.dp)).background(Ct.bad).clickable(onClick = onYes)
                            .padding(PaddingValues(horizontal = 20.dp, vertical = 12.dp)))
                else CtButton(yes, onClick = onYes)
                CtButton(no, primary = false, onClick = onNo)
            }
        }
    }
}

/**
 * The rest of the session's menu for one's own console or game computer, as the desktop's stream
 * menu has it: its microphone; a SteamOS game computer's Game Mode and Desktop Mode; Big Picture,
 * Steam's games, sleep, restart and shut down.
 */
@Composable
fun OwnMenuExtras(session: ConsoleSession, onMic: (Boolean) -> Unit, onClose: () -> Unit, onGames: () -> Unit,
    onAsk: (OwnAsk) -> Unit) {
    val mic by session.mic.collectAsState()
    val takesMic by session.takesMic.collectAsState()
    val mode by session.gcMode.collectAsState()
    val switching by session.gcSwitching.collectAsState()
    val features by session.gcFeatures.collectAsState()
    val there = session.name
    val canLaunch = session.computer && (features and OwnNative.GC_LAUNCH) != 0
    val canPower = session.computer && (features and OwnNative.GC_POWER) != 0
    ButtonRow(Modifier.padding(top = 10.dp)) {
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
    if (canLaunch || canPower) {
        Text("Game computer", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 12.dp))
        ButtonRow(Modifier.padding(top = 6.dp)) {
            if (canLaunch) {
                CtButton("Start Big Picture", primary = false, onClick = { session.launch(0); onClose() })
                CtButton("Start a game…", primary = false, onClick = onGames)
            }
            if (canPower) {
                CtButton("Sleep", primary = false, onClick = { onAsk(OwnAsk.Power(1)) })
                CtButton("Restart", primary = false, onClick = { onAsk(OwnAsk.Power(2)) })
                CtButton("Shut down", primary = false, onClick = { onAsk(OwnAsk.Power(3)) })
            }
        }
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
            onYes = { if (ask.action == 1) session.sleep() else session.power(ask.action); onDone() }, onNo = onDone,
            danger = ask.action == 3,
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
        5 -> "Reconnecting to $there" to "The connection to $there dropped. The picture comes back as soon as it answers, within a minute."
        else -> "Switching modes" to "$there changes modes. You stay connected: the picture comes back in a moment."
    }
    Box(Modifier.fillMaxSize().background(Ct.ground.copy(alpha = 0.92f)), contentAlignment = Alignment.Center) {
        Column(Modifier.widthIn(max = 480.dp).padding(24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            CircularProgressIndicator(color = Ct.focus)
            Text(title, style = MaterialTheme.typography.titleMedium, modifier = Modifier.padding(top = 14.dp))
            Text(text, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
            CtButton("Menu", primary = false, onClick = onMenu, modifier = Modifier.padding(top = 14.dp))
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
    Dialog(onDismissRequest = onClose, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Column(
            Modifier.widthIn(max = 560.dp).padding(20.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                .border(1.dp, Ct.lineStrong, RoundedCornerShape(22.dp)).padding(20.dp),
        ) {
            Text("Start a game on $there", style = MaterialTheme.typography.titleLarge)
            Text(
                when {
                    games == null -> "Asking Steam there for its games…"
                    problem.isNotEmpty() -> problem
                    else -> "Steam starts the game there; it comes up in your picture in a moment."
                },
                style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp, bottom = 10.dp),
            )
            val list = games.orEmpty()
            if (list.size > 8)
                OutlinedTextField(
                    value = filter, onValueChange = { filter = it }, singleLine = true,
                    placeholder = { Text("Find a game", color = Ct.textDim) },
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
                        focusedContainerColor = Ct.field, unfocusedContainerColor = Ct.field,
                        cursorColor = Ct.focus, focusedTextColor = Ct.text, unfocusedTextColor = Ct.text,
                    ),
                    textStyle = TextStyle(fontFamily = Jakarta, fontSize = 14.sp, color = Ct.text),
                    modifier = Modifier.fillMaxWidth().padding(bottom = 8.dp),
                )
            if (games == null) CircularProgressIndicator(color = Ct.focus, modifier = Modifier.size(26.dp))
            val shown = filter.trim().lowercase().let { f -> if (f.isEmpty()) list else list.filter { it.second.lowercase().contains(f) } }
            LazyColumn(Modifier.heightIn(max = 360.dp)) {
                items(shown) { (appid, name) ->
                    Text(name, style = MaterialTheme.typography.titleSmall,
                        modifier = Modifier.fillMaxWidth().clip(RoundedCornerShape(8.dp)).clickable { session.launch(appid); onClose() }
                            .padding(horizontal = 10.dp, vertical = 10.dp))
                }
            }
            if (games != null && list.isNotEmpty() && shown.isEmpty())
                Text("No game there is called like that.", style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 6.dp))
            ButtonRow(Modifier.padding(top = 14.dp)) {
                CtButton("Big Picture", onClick = { session.launch(0); onClose() })
                CtButton("Cancel", primary = false, onClick = onClose)
            }
        }
    }
}

/**
 * What a game computer shares, as the desktop's (GameComputerShareDialog): its whole screen, as a
 * console does, or one of its windows or screens from the list it gives.
 */
@Composable
fun GcShareScreen(computer: MyGameComputer, appId: String, own: OwnSettings, onClose: () -> Unit) {
    BackHandler { onClose() }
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
    Column(
        Modifier.fillMaxSize().background(Ct.ground).systemBarsPadding().padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Text("What $name shares", style = MaterialTheme.typography.headlineSmall)
        Text("A game computer shares its whole screen, as a console does: whatever runs there, Steam Big Picture or a game in full screen. Or one window or screen of it.",
            style = MaterialTheme.typography.bodyMedium)
        LazyColumn(Modifier.weight(1f)) {
            item { ShareRow("Its whole screen (as a console)", "", choice < 0) { choice = -1 } }
            val list = targets
            if (list == null) item { CircularProgressIndicator(color = Ct.focus, modifier = Modifier.padding(12.dp).size(24.dp)) }
            else list.forEachIndexed { i, t ->
                item {
                    ShareRow((t.optString("title").ifBlank { t.optString("app").ifBlank { "Window" } }) + if (t.optBoolean("game")) "  ·  game" else "",
                        line(t), choice == i) { choice = i }
                }
            }
        }
        Text(error.ifEmpty { "A window of your choice follows it when it moves. It has to be open when you start." },
            style = MaterialTheme.typography.bodySmall, color = if (error.isNotEmpty()) Ct.bad else Ct.textDim)
        ButtonRow {
            CtButton("Save", enabled = choice < 0 || (targets != null && choice < targets!!.size), onClick = {
                own.setGcTarget(computer.id, if (choice < 0) "" else targets!![choice].toString())
                onClose()
            })
            CtButton("Cancel", primary = false, onClick = onClose)
        }
    }
}

@Composable
private fun ShareRow(title: String, line: String, chosen: Boolean, onChoose: () -> Unit) {
    Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(10.dp)).clickable(onClick = onChoose).padding(vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically) {
        RadioButton(selected = chosen, onClick = onChoose, colors = RadioButtonDefaults.colors(selectedColor = Ct.focus, unselectedColor = Ct.textDim))
        Spacer(Modifier.size(6.dp))
        Column(Modifier.weight(1f)) {
            Text(title, style = MaterialTheme.typography.titleSmall)
            if (line.isNotEmpty()) Text(line, style = MaterialTheme.typography.bodySmall, color = Ct.textDim)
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
