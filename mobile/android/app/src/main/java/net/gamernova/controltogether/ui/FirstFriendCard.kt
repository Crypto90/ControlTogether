// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.app.Activity
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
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
import androidx.compose.ui.layout.SubcomposeLayout
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import net.gamernova.controltogether.FriendCard
import net.gamernova.controltogether.FriendCardState
import net.gamernova.controltogether.HelpStep
import net.gamernova.controltogether.HostRoom
import net.gamernova.controltogether.Invites
import net.gamernova.controltogether.Streamer
import net.gamernova.controltogether.TryOut
import net.gamernova.controltogether.friendsReach
import net.gamernova.controltogether.linkToSend

/*
 * For whoever hosts, as the desktop's (gui/src/qml/FirstFriendCard.qml): while nobody is here yet, the
 * link to send; and when a friend found the room but the two routers could not connect, what helps, the
 * easiest first. Over the game of one's own console or game computer (FriendCardOverGame), and on the
 * page of the running room for this device, Just talk and the second screen's room (HostPanel).
 */

/** How to open a port on a router, step by step. */
internal const val OPEN_A_PORT = "https://github.com/Crypto90/ControlTogether/blob/main/docs/open-a-port.md"

internal fun copyText(context: Context, label: String, text: String) {
    (context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText(label, text))
}

/** Hands a text to another app (the device's own share sheet); `nothing` is said where there is none. */
internal fun shareText(context: Context, text: String, title: String, nothing: String) {
    val sheet = Intent.createChooser(Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text), title)
    if (context !is Activity) sheet.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK) // the second screen's window
    if (runCatching { context.startActivity(sheet) }.isFailure) noApp(context, nothing)
}

/** Where the card goes over the game, in dp from the top left; where the whole of it is longer than `height` it shows less. */
internal data class CardPlace(val left: Float, val top: Float, val width: Float, val height: Float)

/**
 * The card's place on a game picture of `w` x `h` dp. Without the touch controls at the top right, as the
 * desktop's (inside a TV's safe area). With them where none of them is (Touch.kt's layout, in its own
 * unit), under the button that opens the menu: between the two sticks, on a small screen above the right
 * one; upright above the D-pad.
 */
internal fun friendCardPlace(w: Float, h: Float, touch: Boolean, tv: Boolean): CardPlace {
    if (!touch) {
        val small = w < 600f || h < 480f
        val side = if (tv) 48f else if (small) 12f else 24f
        val top = if (tv) 27f else if (small) 12f else 24f
        val width = minOf(470f, w - 2 * side)
        return CardPlace(w - side - width, top, width, h - 2 * top)
    }
    val u = minOf(1f, minOf(w, h) / 380f)
    val top = 108f // the menu's button ends at 100
    if (w < h) {
        val width = minOf(470f, w - 24f)
        return CardPlace((w - width) / 2f, top, width, maxOf(96f, h * 0.42f - 72f * u - top))
    }
    val between = w - 494f * u >= 300f
    val left = 212f * u
    val right = if (between) w - 282f * u else w - 174f * u
    val bottom = if (between) h - 12f else h - 126f * u
    val width = maxOf(160f, minOf(470f, right - left))
    // In the middle of the screen where that keeps clear of both sides
    return CardPlace(maxOf(left, minOf((w - width) / 2f, right - width)), top, width, maxOf(96f, bottom - top))
}

/**
 * How much of the card there is room for, the same on iOS (FirstFriend.swift): as the desktop's; with less
 * around it; the title, what to press and the line about the internet; or without that line. What to press
 * is on every one, and the menu has the rest.
 */
internal enum class CardForm { Full, Short, Line, Small }

/** The forms to try in a place, the largest first. */
internal fun cardForms(p: CardPlace, failed: Boolean, reachKnown: Boolean, words: Boolean): List<CardForm> {
    val first = if (p.width < 400f || p.height < 300f) CardForm.Short else CardForm.Full
    return CardForm.entries.filter { form ->
        form >= first && when (form) {
            CardForm.Line -> !failed && reachKnown && !words
            CardForm.Small -> !words
            else -> true
        }
    }
}

/** The first of the forms that is no higher than there is room; the last one in any case, which then scrolls. */
@Composable
private fun FirstThatFits(modifier: Modifier, forms: List<CardForm>, card: @Composable (form: CardForm, scrolls: Boolean) -> Unit) {
    SubcomposeLayout(modifier) { room ->
        var shown = emptyList<androidx.compose.ui.layout.Placeable>()
        for ((i, form) in forms.withIndex()) {
            val last = i == forms.lastIndex
            val most = room.copy(minHeight = 0, maxHeight = if (last) room.maxHeight else Constraints.Infinity)
            shown = subcompose(form) { card(form, last) }.map { it.measure(most) }
            if (shown.all { it.height <= room.maxHeight }) break
        }
        layout(shown.maxOfOrNull { it.width } ?: 0, shown.maxOfOrNull { it.height } ?: 0) { shown.forEach { it.place(0, 0) } }
    }
}

/**
 * The card over the game while one's own console or game computer is shared. It takes a finger's taps,
 * never the remote's, the controller's or the keyboard's focus: those stay with the game. On a TV
 * nothing on it can be pressed then, so it only says what there is to know; the stream menu has the
 * invites, and opening it closes the card (ConsolePlayScreen).
 */
@Composable
internal fun FriendCardOverGame(room: HostRoom, card: FriendCardState, touch: Boolean, tv: Boolean, onMenu: () -> Unit, onClose: () -> Unit) {
    val shown = card.shown(room)
    if (shown == FriendCard.None) return
    BoxWithConstraints(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.safeDrawing)) {
        val p = friendCardPlace(maxWidth.value, maxHeight.value, touch, tv)
        val failed = shown == FriendCard.Failed
        FirstThatFits(Modifier.offset(p.left.dp, p.top.dp).width(p.width.dp).heightIn(max = p.height.dp),
            cardForms(p, failed, friendsReach(room) != null, words = tv)) { form, scrolls ->
            FirstFriendCard(failed = failed, room = room, overGame = true, words = tv, form = form, scrolls = scrolls, onMenu = onMenu, onClose = onClose)
        }
    }
}

/** The card itself: over the game on its own dark ground, its heading and × always in sight; on a page a part of it. */
@Composable
internal fun FirstFriendCard(
    /** A friend could not get in: what helps. Else: nobody is here yet. */
    failed: Boolean,
    room: HostRoom,
    overGame: Boolean,
    modifier: Modifier = Modifier,
    /** Only words, nothing to press (a TV's game). */
    words: Boolean = false,
    /** How much of it: less where there is little room (between the touch controls). */
    form: CardForm = CardForm.Full,
    /** Over the game: what does not fit even so scrolls under the heading (it has a most height then). */
    scrolls: Boolean = false,
    /** The stream menu, which has the steps where the card has no room for them. */
    onMenu: () -> Unit = {},
    /** There is a game to keep playing (not while just talking). */
    game: Boolean = true,
    onClose: () -> Unit,
) {
    val context = LocalContext.current
    val small = form != CardForm.Full
    val tight = form == CardForm.Line || form == CardForm.Small
    val shares = !LocalCtScreen.current.tv
    var copied by remember(failed) { mutableStateOf(false) }
    LaunchedEffect(copied) { if (copied) { delay(1500); copied = false } }
    // Over the game no button is anything the remote, the controller or a keyboard can stop on
    val quiet = if (overGame) Modifier.focusProperties { canFocus = false } else Modifier
    val shape = RoundedCornerShape(if (tight) 16.dp else if (overGame) 22.dp else 14.dp)
    val ground = when {
        overGame -> Color(13, 11, 32, 245)
        failed -> Color(245, 185, 66, 26)
        else -> Color.White.copy(alpha = 0.04f)
    }
    val gap = if (tight) 6.dp else if (small) 8.dp else 12.dp
    Column(
        modifier.clip(shape).background(ground).border(1.dp, if (failed) Color(245, 185, 66, 140) else Ct.lineStrong, shape)
            .then(if (overGame) Modifier.keepTaps() else Modifier).padding(if (tight) 10.dp else if (small || !overGame) 14.dp else 20.dp),
        verticalArrangement = Arrangement.spacedBy(gap),
    ) {
        Row(verticalAlignment = if (tight) Alignment.CenterVertically else Alignment.Top) {
            Text(if (failed) "A friend could not get in" else "Your room is open: send the link", color = Ct.text, fontFamily = Jakarta,
                fontSize = if (tight) 13.sp else if (small) 15.sp else if (overGame) 19.sp else 16.sp, lineHeight = if (small) 19.sp else 23.sp,
                fontWeight = FontWeight.ExtraBold, maxLines = if (tight) 1 else Int.MAX_VALUE, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
            if (!words) {
                Spacer(Modifier.width(if (tight) 6.dp else 10.dp))
                CtIconButton("close", "Close", onClose, quiet, size = if (tight) 28.dp else 32.dp)
            }
        }
        val rest: @Composable (Modifier) -> Unit = { m ->
            Column(m, verticalArrangement = Arrangement.spacedBy(gap)) {
                if (failed) CouldNotGetIn(room, copied, words, small, quiet, if (tight) onMenu else null) {
                    copyText(context, "Message", room.helpMessage)
                    copied = true
                } else NobodyHereYet(
                    room, copied, words, form, overGame, game, quiet,
                    onCopy = { copyText(context, "Invite", linkToSend(room)); copied = true },
                    onShare = if (shares) ({ shareText(context, linkToSend(room), "Invite", "Nothing here can share it. Copy the invite instead.") }) else null,
                )
            }
        }
        // A page scrolls by itself
        if (scrolls) rest(Modifier.weight(1f, fill = false).verticalScroll(rememberScrollState())) else rest(Modifier)
    }
}

@Composable
private fun CardWords(text: String, small: Boolean, color: Color = Ct.textSoft) {
    Text(text, color = color, fontFamily = Jakarta, fontSize = if (small) 12.sp else 14.sp, lineHeight = if (small) 16.sp else 19.sp)
}

/** Nobody is here yet: the link, the room code to say out loud, whether friends over the internet can get in. */
@Composable
private fun NobodyHereYet(
    room: HostRoom, copied: Boolean, words: Boolean, form: CardForm, overGame: Boolean, game: Boolean, quiet: Modifier,
    onCopy: () -> Unit, onShare: (() -> Unit)?,
) {
    val small = form != CardForm.Full
    val tight = form == CardForm.Line || form == CardForm.Small
    val goes = "This goes when your first friend is here."
    if (!tight) CardWords(when {
        words -> "Keep playing. The link is in the stream menu (Back). $goes"
        game -> "Keep playing. $goes"
        else -> goes
    }, small)
    if (!words) ButtonRow(spacing = 10.dp) {
        PillButton(if (copied) "Copied" else if (room.webLink.isNotEmpty()) "Copy link" else "Copy invite", onCopy, quiet,
            small = small || !overGame, icon = if (copied) "check" else "copy")
        if (onShare != null) PillButton("Share…", onShare, quiet, kind = "ghost", small = small || !overGame, icon = "forward")
    }
    if (room.code.isNotEmpty() && !tight) Row(verticalAlignment = Alignment.CenterVertically) {
        Text(if (words) "Room code" else "or the code", color = Ct.textSoft, fontFamily = Jakarta, fontSize = 13.sp)
        Spacer(Modifier.width(10.dp))
        Text(Streamer.hideCode(room.code), color = Ct.focus, fontFamily = Jakarta, fontSize = if (small) 15.sp else 18.sp, fontWeight = FontWeight.ExtraBold,
            letterSpacing = 1.5.sp, maxLines = 1)
    }
    if (form != CardForm.Small) friendsReach(room)?.let { good ->
        Row {
            Box(Modifier.padding(top = 5.dp).size(8.dp).clip(CircleShape).background(if (good) Ct.good else Ct.wait))
            Spacer(Modifier.width(8.dp))
            Text(
                when {
                    good -> "Friends over the internet can get in"
                    overGame -> "Some friends over the internet may not get in: the stream menu says why"
                    else -> "Some friends over the internet may not get in: the lines below say why"
                },
                color = if (good) Color(0xFF9FF0CC) else Color(0xFFFBD98C), fontFamily = Jakarta, fontSize = if (small) 12.sp else 13.sp,
                lineHeight = if (small) 16.sp else 18.sp, fontWeight = FontWeight.Bold,
            )
        }
    }
}

/** A friend could not get in: what helps, a message to send them, and how to open a port where that can help. */
@Composable
private fun CouldNotGetIn(
    room: HostRoom, copied: Boolean, words: Boolean, small: Boolean, quiet: Modifier,
    /** No room for the steps: the menu that has them; null where they are here. */
    onMenu: (() -> Unit)?,
    onCopy: () -> Unit,
) {
    val context = LocalContext.current
    val message: @Composable () -> Unit = {
        // In the short form both are to be on one line, on the smallest screens too
        PillButton(if (copied) "Copied" else if (onMenu != null) "Copy a message" else "Copy a message for them", onCopy, quiet, small = true,
            icon = if (copied) "check" else "copy")
    }
    if (onMenu != null) {
        ButtonRow(spacing = 6.dp) {
            PillButton("What helps", onMenu, quiet, kind = "ghost", small = true)
            message()
        }
        return
    }
    CardWords("They found your room, but your two routers could not connect. Try these, easiest first:", small)
    HelpStepList(room.helpSteps, small)
    if (words) CardWords("Back opens the stream menu. This goes then.", small, Ct.textDim)
    else ButtonRow(spacing = 10.dp) {
        message()
        // Not where a port cannot help (no address of one's own on the internet)
        if (room.helpSteps.size > 2)
            PillButton("How to open a port", { openLink(context, OPEN_A_PORT) }, quiet, kind = "ghost", small = true, icon = "external", iconAfter = true)
    }
}

/** What helps, numbered: each step's title and its line. */
@Composable
internal fun HelpStepList(steps: List<HelpStep>, small: Boolean) {
    Column(verticalArrangement = Arrangement.spacedBy(if (small) 6.dp else 10.dp)) {
        steps.forEachIndexed { i, s ->
            Row {
                val circle: Dp = if (small) 20.dp else 26.dp
                Box(Modifier.size(circle).clip(CircleShape).background(Color(245, 185, 66, 41)), contentAlignment = Alignment.Center) {
                    Text("${i + 1}", color = Ct.wait, fontFamily = Jakarta, fontSize = if (small) 11.sp else 13.sp, fontWeight = FontWeight.ExtraBold)
                }
                Spacer(Modifier.width(if (small) 9.dp else 12.dp))
                Column(Modifier.weight(1f)) {
                    Text(s.title, color = Ct.text, fontFamily = Jakarta, fontSize = if (small) 13.sp else 14.sp, lineHeight = 18.sp, fontWeight = FontWeight.Bold)
                    if (s.text.isNotEmpty())
                        Text(s.text, color = Ct.textSoft, fontFamily = Jakarta, fontSize = if (small) 12.sp else 13.sp, lineHeight = if (small) 16.sp else 18.sp)
                }
            }
        }
    }
}

/**
 * The room panel's word of a friend who could not get in, once the card is closed (and on a TV, where its
 * menu has it): the same steps in short.
 */
@Composable
internal fun CouldNotGetInShort(steps: List<HelpStep>) {
    val shape = RoundedCornerShape(14.dp)
    Column(
        Modifier.fillMaxWidth().clip(shape).background(Color(245, 185, 66, 26)).border(1.dp, Color(245, 185, 66, 115), shape).padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("A friend could not get in", color = Ct.text, fontFamily = Jakarta, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold)
        HelpStepList(steps, small = true)
    }
}

/**
 * The UI pictures' card over a game (MainActivity's page "friend-waiting" and "friend-failed"): the touch
 * controls and the menu's button where the game has them, and a room made up for it, with no network.
 */
@Composable
internal fun FriendCardTest(failed: Boolean, tv: Boolean, touch: Boolean, onDone: () -> Unit) {
    BackHandler { onDone() }
    val room = remember(failed) {
        HostRoom(
            invite = "controltogether://192.168.1.20:9410/AbCdEfGhIjKlMnOp", web = TryOut.DEMO_LINK, code = "2718 2818 2845", meet = 2,
            invites = Invites(web = TryOut.DEMO_LINK), unreached = if (failed) 1 else 0,
            helpSteps = if (failed) TryOut.DEMO_STEPS else emptyList(),
        )
    }
    Box(Modifier.fillMaxSize().background(Brush.linearGradient(listOf(Color(0xFF24406B), Color(0xFF5B3A78), Color(0xFFB0603F)))).keepTaps()) {
        if (touch) {
            TouchControls(playstation = true, onPad = {})
            Box(Modifier.fillMaxSize().padding(top = 56.dp), contentAlignment = Alignment.TopCenter) { CtIconButton("more", "Menu", {}, size = 44.dp) }
        }
        FriendCardOverGame(room, FriendCardState(), touch = touch, tv = tv, onMenu = onDone, onClose = onDone)
    }
}
