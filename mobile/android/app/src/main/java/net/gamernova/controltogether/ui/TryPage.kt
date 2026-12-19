// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import net.gamernova.controltogether.TryCard
import net.gamernova.controltogether.TryOut

/** What the button that opens it says, on the start page and on the Host page. */
internal const val TRY_IT = "Try it with another device…"

/**
 * "Try it with another device", as the desktop's "Try it with your phone" (PhoneTryDialog.qml): the way a
 * friend comes in, tried alone. A code to scan, then what has arrived so far, and in the end that it
 * works, or what helps. What it says comes from the core, in the same words in every app. The desktop's
 * box; on a short screen (a phone sideways, the AYN Thor) a page, so that the whole code is in sight.
 */
@Composable
internal fun TryPage(
    out: TryOut,
    /** Try again: a new room with a new link (the one that failed has said all it can). */
    onAgain: () -> Unit,
    /** It works: on to the Host page. */
    onHost: () -> Unit,
    onClose: () -> Unit,
) {
    val card by out.card.collectAsState()
    val screen = LocalCtScreen.current
    // The code has to stay in sight while the other device is fetched and scans it
    val view = LocalView.current
    DisposableEffect(view) {
        view.keepScreenOn = true
        onDispose { view.keepScreenOn = false }
    }
    val kicker = "Try it with another device"
    val title = if (card.problem.isNotEmpty()) "This cannot be tried right now" else card.title
    val next: Pair<String, () -> Unit>? = when {
        card.problem.isNotEmpty() -> null
        card.kind == "works" -> "Host a game…" to onHost
        card.kind == "failed" -> "Try again" to onAgain
        else -> null
    }
    val close = if (card.good) "Done" else "Close"
    if (screen.short) {
        CtPage(kicker, onBack = onClose, layer = kicker, button = next?.first, onButton = { next?.second?.invoke() }, width = 760.dp) {
            // As high as what the page has under its title bar, at most the box's size and a little
            TryBody(card, code = minOf(230.dp, screen.height - 64.dp - 32.dp), heading = title) {
                PillButton(close, onClose, kind = "ghost", small = true)
            }
        }
    } else CtDialogLayer(DialogSpec(
        title = title, kicker = kicker, size = DialogSize.Wide, icon = if (card.good) "check" else "gamepad",
        kind = when {
            card.problem.isNotEmpty() || card.kind == "failed" || card.kind == "offline" -> DialogKind.Warning
            card.good -> DialogKind.Done
            else -> DialogKind.Question
        },
        primary = next?.first, onPrimary = { next?.second?.invoke() },
        secondary = close, onSecondary = onClose, onDismiss = onClose, bodyBesideBadge = false,
    )) { TryBody(card, code = 200.dp) }
}

/** The code with what to do, what has arrived or what helps beside it; narrow: under it. */
@Composable
private fun TryBody(
    card: TryCard, code: Dp,
    /** The box has its title itself; the page has it here. */
    heading: String = "",
    /** After the buttons for the link (the page's Close). */
    more: @Composable () -> Unit = {},
) {
    val context = LocalContext.current
    val tv = LocalCtScreen.current.tv
    var copied by remember { mutableStateOf(false) }
    LaunchedEffect(copied) { if (copied) { delay(1500); copied = false } }
    val words: @Composable (Modifier) -> Unit = { m ->
        Column(m, verticalArrangement = Arrangement.spacedBy(12.dp)) {
            if (heading.isNotEmpty())
                Text(heading, color = Ct.text, fontFamily = Jakarta, fontSize = 19.sp, lineHeight = 23.sp, fontWeight = FontWeight.ExtraBold)
            val text = card.problem.ifEmpty { card.text }
            if (text.isNotEmpty()) Text(text, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 19.sp)
            if (card.problem.isEmpty()) {
                card.steps.forEachIndexed { i, s -> TryStep(i + 1, s.title, s.text) }
                card.checks.forEach { TryTick(it.text, it.done) }
            }
            ButtonRow {
                if (card.problem.isEmpty() && !card.good && card.link.isNotEmpty()) {
                    PillButton(if (copied) "Copied" else "Copy the link", { copyText(context, "Link", card.link); copied = true }, kind = "ghost", small = true,
                        icon = if (copied) "check" else "copy")
                    if (!tv) PillButton("Share…", {
                        shareText(context, card.link, "Try it with another device", "Nothing here can share it. Copy the link instead.")
                    }, kind = "ghost", small = true, icon = "forward")
                }
                more()
            }
        }
    }
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        // Read here: inside the box around the code it would be that box's own question
        val room = maxWidth
        if (room >= 440.dp) Row(horizontalArrangement = Arrangement.spacedBy(22.dp), verticalAlignment = Alignment.Top) {
            if (card.scans) TryCode(card, code)
            words(Modifier.weight(1f))
        } else Column(verticalArrangement = Arrangement.spacedBy(16.dp)) {
            if (card.scans) Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) { TryCode(card, minOf(code, room)) }
            words(Modifier.fillMaxWidth())
        }
    }
}

/**
 * The QR code on a light card, from its rows of modules: each module whole pixels wide (no seams, even
 * edges), with the four modules of white around it that scanners want. Once the other device is in it
 * has done its work; at home it stays, to be scanned once more without Wi-Fi.
 */
@Composable
private fun TryCode(card: TryCard, side: Dp) {
    Box(
        Modifier.size(side).clip(RoundedCornerShape(14.dp)).background(Color.White).semantics { contentDescription = "QR code of the link" },
        contentAlignment = Alignment.Center,
    ) {
        if (card.qr.isEmpty()) CircularProgressIndicator(color = Ct.brandFrom, strokeWidth = 4.dp, modifier = Modifier.size(34.dp))
        else Canvas(Modifier.fillMaxSize()) {
            val n = card.qr.size
            val cell = kotlin.math.floor(size.minDimension / (n + 8)).coerceAtLeast(1f)
            val at = kotlin.math.floor((size.minDimension - cell * n) / 2f)
            card.qr.forEachIndexed { y, row ->
                var x = 0
                while (x < row.length) {
                    val from = x
                    while (x < row.length && row[x] == '1') x++
                    if (x > from) drawRect(Color(0xFF15122B), Offset(at + from * cell, at + y * cell), Size((x - from) * cell, cell))
                    else x++
                }
            }
        }
        if (card.kind == "here" || card.kind == "works") Box(Modifier.fillMaxSize().background(Color(13, 11, 32, 224)), contentAlignment = Alignment.Center) {
            CtIcon(if (card.good) "check" else "gamepad", Modifier.size(64.dp), color = if (card.good) Ct.good else Ct.headingSoft)
        }
    }
}

/** What to do, or what helps: its number in the brand's colours, the title, a line about it. */
@Composable
private fun TryStep(number: Int, title: String, text: String) {
    Row {
        Box(Modifier.size(24.dp).clip(CircleShape).background(Brush.horizontalGradient(listOf(Ct.brandFrom, Ct.brandTo))), contentAlignment = Alignment.Center) {
            Text("$number", color = Color.White, fontFamily = Jakarta, fontSize = 12.sp, fontWeight = FontWeight.ExtraBold)
        }
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f).padding(top = 2.dp)) {
            Text(title, color = Ct.text, fontFamily = Jakarta, fontSize = 14.sp, lineHeight = 18.sp, fontWeight = FontWeight.Bold)
            if (text.isNotEmpty()) Text(text, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 13.sp, lineHeight = 17.sp)
        }
    }
}

/** What has been seen so far, or not yet. */
@Composable
private fun TryTick(text: String, done: Boolean) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Box(
            Modifier.size(22.dp).clip(CircleShape).background(if (done) Color(0xFF1F9D6F) else Color.Transparent)
                .border(2.dp, if (done) Color.Transparent else Color.White.copy(alpha = 0.28f), CircleShape),
            contentAlignment = Alignment.Center,
        ) { if (done) CtIcon("check", Modifier.size(12.dp)) }
        Spacer(Modifier.width(10.dp))
        Text(text, color = if (done) Ct.text else Ct.textSoft, fontFamily = Jakarta, fontSize = 15.sp, lineHeight = 19.sp, fontWeight = FontWeight.Bold)
    }
}
