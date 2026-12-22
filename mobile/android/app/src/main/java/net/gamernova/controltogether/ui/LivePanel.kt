// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.Bitmap
import android.os.Build
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.delay
import net.gamernova.controltogether.LiveNative
import net.gamernova.controltogether.LivePlace
import net.gamernova.controltogether.LivePlaceNow
import net.gamernova.controltogether.LivePlaces
import net.gamernova.controltogether.LiveStream

// Going live from the stream menu, under its button, as the desktop's LivePanel.qml: every place of Settings › Live
// streaming with what it does right now, on and off one by one (also while live: the others go on), a new key pasted
// where one stopped working, and while live what viewers get of each picture, here instead of in a window of its own.

private val amber = Color(0xFFF5B942)

@Composable
fun LivePanel(panel: LivePanelState) {
    if (!panel.open) return
    val context = LocalContext.current
    val live = LiveStream.live
    val places = LiveStream.places
    val on = places.filter { it.on }
    val onAir = on.count { LiveStream.placesNow[it.id]?.state == "live" }
    // The remote and a controller start at Go live (or at Settings, while there is no place)
    val start = remember { FocusRequester() }
    val moves = remoteMoves()
    LaunchedEffect(Unit) {
        if (!moves) return@LaunchedEffect
        repeat(2) { withFrameNanos { } }
        runCatching { start.requestFocus() }
    }
    BackHandler { panel.open = false }
    val wide = LocalCtScreen.current.menuWide
    val shape = RoundedCornerShape(22.dp)
    Box(Modifier.fillMaxWidth().padding(top = if (wide) 10.dp else 0.dp), contentAlignment = Alignment.TopEnd) {
        Column(
            Modifier.then(if (wide) Modifier.widthIn(max = 440.dp).heightIn(max = 600.dp) else Modifier).fillMaxWidth().clip(shape)
                .background(Color(14, 11, 30, 247)).border(1.dp, Ct.lineStrong, shape).keepTaps().remoteLayer("Go live")
                .then(if (wide) Modifier.verticalScroll(rememberScrollState()) else Modifier).padding(if (wide) 18.dp else 14.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(LivePlaces.title(LiveStream.state, live, on.size, onAir, LivePlaces.where(places)), color = Ct.text, fontSize = 18.sp,
                    fontWeight = FontWeight.ExtraBold, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                if (live && onAir > 0) Text(LivePlaces.time(LiveStream.stats.optInt("seconds")), color = Ct.textDim, fontSize = 13.sp)
            }
            if (places.isEmpty())
                Text("Say once where your stream goes: Twitch, YouTube, TikTok or another service, one or several at the same time.",
                    color = Ct.textSoft, fontSize = 14.sp)
            places.forEach { p -> key(p.id) { PlaceRow(p, if (live && p.on) LiveStream.placesNow[p.id] else null, live, LiveStream.keys[p.id], onAir) } }
            if (live && LiveStream.stage != null) ViewersChat { panel.open = false }
            if (live && Build.VERSION.SDK_INT >= 26) Previews(places)
            if (LiveStream.problem.isNotEmpty())
                Text(LiveStream.problem, color = Sm.dangerText, fontSize = 13.sp, fontWeight = FontWeight.Bold)
            Row(Modifier.fillMaxWidth().padding(top = 2.dp), verticalAlignment = Alignment.CenterVertically) {
                PanelButton("Settings", if (places.isEmpty()) PanelKind.Primary else PanelKind.Ghost, small = false,
                    modifier = if (places.isEmpty()) Modifier.focusRequester(start) else Modifier) { LiveStream.openSettings(context) }
                Spacer(Modifier.weight(1f))
                if (places.isNotEmpty())
                    PanelButton(
                        if (!live) "Go live" else if (on.size > 1) "Stop all" else "Stop live", if (live) PanelKind.Danger else PanelKind.Primary, small = false,
                        icon = "broadcast", enabled = live || on.isNotEmpty(), modifier = Modifier.focusRequester(start),
                        hint = if (live) "" else "Streams what you see and hear to ${LivePlaces.where(places)}",
                    ) { if (LiveStream.live) LiveStream.stop() else LiveStream.start() }
            }
        }
    }
}

/** One place: its picture's shape, what it does or needs, and what can be done about it. */
@Composable
private fun PlaceRow(p: LivePlace, now: LivePlaceNow?, live: Boolean, keyAt: Long?, onAir: Int) {
    val keySaved = keyAt != null
    val dead = now?.dead == true
    val needs = LivePlaces.missing(p, keySaved)
    val warns = dead || (p.on && needs.isNotEmpty())
    val needsKey = LivePlaces.needsKey(p, now, live, keySaved)
    // TikTok may want a new key for every stream: one from another day is said, and its page is a press away
    val tiktok = p.service == "tiktok"
    val oldKey = LivePlaces.oldKey(p, live, keySaved, keyAt ?: 0, System.currentTimeMillis())
    // What was wrong with what was pasted, for a moment
    var note by remember { mutableStateOf("") }
    LaunchedEffect(note) {
        if (note.isEmpty()) return@LaunchedEffect
        delay(8000)
        note = ""
    }
    val shape = RoundedCornerShape(16.dp)
    Row(
        Modifier.fillMaxWidth().heightIn(min = 60.dp).clip(shape).background(if (warns) amber.copy(alpha = 0.08f) else Color.White.copy(alpha = 0.04f))
            .border(1.dp, if (warns) amber.copy(alpha = 0.6f) else Ct.line, shape).padding(start = 14.dp, end = 12.dp, top = 10.dp, bottom = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.width(28.dp), contentAlignment = Alignment.Center) {
            val picture = RoundedCornerShape(4.dp)
            Box(Modifier.size(if (p.upright) 16.dp else 28.dp, if (p.upright) 28.dp else 16.dp)
                .background(if (p.on) Ct.brandFrom.copy(alpha = 0.35f) else Color.Transparent, picture).border(2.dp, if (p.on) Ct.nameFrom else Ct.textDim, picture))
        }
        Column(Modifier.weight(1f).padding(start = 14.dp, end = 10.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(p.name, color = Ct.text, fontSize = 15.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(note.ifEmpty { LivePlaces.line(p, now, needs, onAir, oldKey) }, fontSize = 13.sp, maxLines = 4, overflow = TextOverflow.Ellipsis,
                color = if (note.isEmpty() && now?.state == "live") Ct.good else if (warns || note.isNotEmpty()) Ct.wait else Ct.textDim)
            if (tiktok && (needsKey || oldKey)) PageLink("Get it on TikTok", LivePlaces.TIKTOK_PAGE)
        }
        // TikTok gives a URL and a key: whichever was copied
        if (needsKey || oldKey) PanelButton(if (tiktok) "Paste" else if (keySaved) "Paste new key" else "Paste key", if (needsKey) PanelKind.Primary else PanelKind.Ghost,
            hint = "The stream key you copied, for ${p.name}") { note = LiveStream.paste(p.id, if (tiktok) "any" else "key") }
        else if (live) {
            val does = if (dead) "Try again" else if (p.on) "Stop" else "Start"
            PanelButton(does, says = "$does ${p.name}") { if (dead) LiveStream.retry(p.id) else LiveStream.setPlaceOn(p.id, !p.on) }
        }
        if (!live) {
            val interaction = remember { MutableInteractionSource() }
            val focused by interaction.collectIsFocusedAsState()
            Box(Modifier.padding(start = 8.dp).focusRing(focused, 13.dp)
                .toggleable(p.on, interactionSource = interaction, indication = null, role = Role.Switch) { LiveStream.setPlaceOn(p.id, it) }
                .semantics { contentDescription = "Stream to ${p.name}" }) { SmSwitchLook(p.on) }
        }
    }
}

/** The chat of every place in one, beside the game (LiveStream.openChat). */
@Composable
private fun ViewersChat(onOpened: () -> Unit) {
    val context = LocalContext.current
    val open = LiveStream.chatPage != null
    Row(Modifier.fillMaxWidth().padding(top = 2.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Column(Modifier.weight(1f)) {
            Text("Chat", color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold)
            Text("What viewers write, beside the game", color = Ct.textDim, fontSize = 12.sp)
        }
        PanelButton(if (open) "Close" else "Open", if (open) PanelKind.Light else PanelKind.Ghost, icon = "chat", says = if (open) "Close the chat" else "Open the chat") {
            if (open) LiveStream.closeChat() else {
                LiveStream.openChat(context)
                onOpened()
            }
        }
    }
}

/** What viewers get of each picture, drawn here while one is chosen. */
@Composable
private fun Previews(places: List<LivePlace>) {
    var chosen by remember { mutableStateOf(-1) }
    val there = places.filter { it.on }.map { it.shape }.toSet()
    val shown = if (chosen in there) chosen else -1
    Row(Modifier.fillMaxWidth().padding(top = 2.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Column(Modifier.weight(1f)) {
            Text("Preview", color = Ct.text, fontSize = 14.sp, fontWeight = FontWeight.ExtraBold)
            Text("What viewers get", color = Ct.textDim, fontSize = 12.sp)
        }
        for ((shape, name) in listOf(LiveNative.WIDE to "Wide", LiveNative.UPRIGHT to "Upright")) {
            if (shape in there) PanelButton(name, if (shown == shape) PanelKind.Light else PanelKind.Ghost, says = "Preview of the ${name.lowercase()} stream") {
                chosen = if (shown == shape) -1 else shape
            }
        }
    }
    if (shown < 0) return
    val upright = shown == LiveNative.UPRIGHT
    var picture by remember(shown) { mutableStateOf<Bitmap?>(null) }
    LaunchedEffect(shown) {
        while (true) {
            val next = CompletableDeferred<Bitmap?>()
            LiveStream.preview(shown, if (upright) 432 else 768) { next.complete(it) }
            next.await()?.let { picture = it }
            delay(80)
        }
    }
    Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
        val frame = RoundedCornerShape(10.dp)
        Box(Modifier.then(if (upright) Modifier.height(360.dp).aspectRatio(9f / 16f) else Modifier.fillMaxWidth().aspectRatio(16f / 9f))
            .clip(frame).background(Color.Black).border(1.dp, Ct.lineStrong, frame)) {
            picture?.let { Image(it.asImageBitmap(), "What viewers get", Modifier.matchParentSize(), contentScale = ContentScale.Fit) }
        }
    }
}

/** A page of a service, in the browser. */
@Composable
private fun PageLink(text: String, url: String) {
    val context = LocalContext.current
    // A TV often has no browser: the address, to be typed elsewhere
    if (LocalCtScreen.current.tv) return Text("$text: ${shownAddress(url)}", color = Ct.headingSoft, fontSize = 13.sp, fontWeight = FontWeight.Bold)
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    Row(
        Modifier.focusRing(focused, 6.dp).clickable(interactionSource = interaction, indication = null, role = Role.Button) { openLink(context, url) }
            .padding(vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Text(text, color = Ct.headingSoft, fontSize = 13.sp, fontWeight = FontWeight.Bold)
        CtIcon("external", Modifier.size(13.dp), color = Ct.headingSoft)
    }
}

private enum class PanelKind { Ghost, Primary, Danger, Light }

/** The panel's buttons, the desktop's PillButton (small in the rows). */
@Composable
private fun PanelButton(
    text: String, kind: PanelKind = PanelKind.Ghost, small: Boolean = true, icon: String? = null, enabled: Boolean = true, modifier: Modifier = Modifier,
    says: String = text, hint: String = "", onClick: () -> Unit,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val shape = RoundedCornerShape(999.dp)
    val height = if (small) 34.dp else 42.dp
    val fill: Brush = when (kind) {
        PanelKind.Primary -> Ct.buttonGradient
        PanelKind.Danger -> SolidColor(Color(240, 70, 110, if (pressed) 70 else 41))
        PanelKind.Light -> SolidColor(Ct.text)
        PanelKind.Ghost -> SolidColor(Color.White.copy(alpha = if (pressed) 0.14f else 0.06f))
    }
    val ink = when (kind) { PanelKind.Danger -> Sm.dangerText; PanelKind.Light -> Sm.onLight; else -> Ct.text }
    Row(
        modifier.focusRing(focused, height / 2).remoteReturn().height(height).alpha(if (enabled) 1f else 0.45f).clip(shape).background(fill)
            .border(1.dp, if (kind == PanelKind.Danger) Color(240, 70, 110, 140) else if (kind == PanelKind.Ghost) Sm.edgeStrong else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
            .semantics { contentDescription = if (hint.isEmpty()) says else "$says. $hint" }
            .padding(horizontal = if (small) 14.dp else 18.dp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        if (icon != null) CtIcon(icon, Modifier.size(17.dp), color = ink)
        Text(text, color = ink, fontSize = if (small) 13.sp else 14.sp, fontWeight = FontWeight.ExtraBold, maxLines = 1, softWrap = false)
    }
}
