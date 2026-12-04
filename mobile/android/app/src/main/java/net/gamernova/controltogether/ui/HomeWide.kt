// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.BuildConfig
import net.gamernova.controltogether.R
import net.gamernova.controltogether.Recent

/**
 * The start page, as the desktop's (gui/src/qml/MainView.qml): the header with How it works, You
 * play as, Friends and Settings; Host and Join side by side; your consoles as cards (ConsoleGrid);
 * the footer. Join…, Browse public rooms and You play as open their page over it, as the desktop's
 * dialogs; Host… asks what to share (HostChooser). On a phone (narrow) the same, one under the other.
 */
@Composable
internal fun HomeWide(
    name: String,
    avatar: ByteArray?,
    friendsNews: Int,
    tv: Boolean,
    narrow: Boolean,
    onIntro: () -> Unit,
    onFriends: () -> Unit,
    onSettings: () -> Unit,
    onHost: () -> Unit,
    recent: List<Recent>,
    onJoin: (String) -> Unit,
    onForgetRecent: (String) -> Unit,
    joinCard: @Composable () -> Unit,
    youCard: @Composable () -> Unit,
    consoleGrid: @Composable (narrow: Boolean, onAdd: () -> Unit) -> Unit,
    /** Add console's page (AddConsoleSheet), over the start page. */
    addConsole: @Composable (onClose: () -> Unit) -> Unit,
) {
    /** The page over the start page: "join", "rooms", "you", "add" or none. */
    var sheet by rememberSaveable { mutableStateOf("") }
    val context = androidx.compose.ui.platform.LocalContext.current
    val meet = remember { net.gamernova.controltogether.Keep(context) }.meet
    // A TV's picture may be cut at its edges: the margins Android TV asks for
    val side = if (tv) 48.dp else if (narrow) 16.dp else 32.dp
    Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Ct.ground, Ct.field)))) {
        LazyColumn(
            Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding(),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            item {
                Column(Modifier.widthIn(max = 1280.dp).fillMaxWidth().padding(horizontal = side)) {
                    Header(name, avatar, friendsNews, tv, narrow, onIntro, onYou = { sheet = "you" }, onFriends, onSettings)
                }
                Box(Modifier.fillMaxWidth().height(1.dp).background(Color.White.copy(alpha = 0.06f)))
            }
            item {
                if (narrow) Column(
                    Modifier.fillMaxWidth().padding(horizontal = side).padding(top = 16.dp),
                    verticalArrangement = Arrangement.spacedBy(14.dp),
                ) {
                    HostDoor(Modifier.fillMaxWidth(), narrow, onHost)
                    JoinDoor(Modifier.fillMaxWidth(), tv, narrow, onJoin = { sheet = "join" }, onRooms = { sheet = "rooms" })
                } else Row(
                    Modifier.widthIn(max = 1280.dp).fillMaxWidth().padding(horizontal = side).padding(top = 28.dp)
                        .height(IntrinsicSize.Min),
                    horizontalArrangement = Arrangement.spacedBy(22.dp),
                ) {
                    HostDoor(Modifier.weight(1f).fillMaxHeight(), narrow, onHost)
                    JoinDoor(Modifier.weight(1f).fillMaxHeight(), tv, narrow, onJoin = { sheet = "join" }, onRooms = { sheet = "rooms" })
                }
            }
            item {
                Column(Modifier.widthIn(max = 1280.dp).fillMaxWidth().padding(horizontal = side).padding(top = if (narrow) 26.dp else 34.dp)) {
                    consoleGrid(narrow) { sheet = "add" }
                }
            }
            item {
                Column(Modifier.widthIn(max = 1280.dp).fillMaxWidth().padding(horizontal = side)) { Footer(narrow) }
            }
        }
        when (sheet) {
            "join" -> HomeSheet("Join a session", onClose = { sheet = "" }) {
                joinCard()
                if (recent.isNotEmpty()) Spacer(Modifier.size(18.dp))
                RecentSessions(recent, meet = meet, onJoin = { sheet = ""; onJoin(it) }, onForget = onForgetRecent)
            }
            "rooms" -> HomeSheet("Public rooms", onClose = { sheet = "" }) {
                PublicRoomsSection(tv) { room -> sheet = ""; onJoin(room.invite) }
            }
            "you" -> HomeSheet("You", onClose = { sheet = "" }) { youCard() }
            "add" -> addConsole { sheet = "" }
        }
    }
}

@Composable
private fun Header(
    name: String, avatar: ByteArray?, friendsNews: Int, tv: Boolean, narrow: Boolean,
    onIntro: () -> Unit, onYou: () -> Unit, onFriends: () -> Unit, onSettings: () -> Unit,
) {
    if (narrow) {
        // A phone: the name with You play as beside it, the buttons under them (the desktop's narrow header)
        Column(Modifier.fillMaxWidth().padding(top = 12.dp, bottom = 12.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Image(painterResource(R.drawable.logo), contentDescription = null, modifier = Modifier.size(40.dp))
                Spacer(Modifier.size(10.dp))
                Text(
                    "ControlTogether",
                    style = MaterialTheme.typography.titleMedium.copy(brush = Ct.nameGradient, fontSize = 20.sp, fontWeight = FontWeight.ExtraBold),
                    maxLines = 1, modifier = Modifier.weight(1f),
                )
                Profile(name, avatar, onYou, small = true)
            }
            ButtonRow(Modifier.padding(top = 12.dp), spacing = 6.dp) {
                CtButton("How it works", primary = false, onClick = onIntro, padding = PaddingValues(horizontal = 12.dp, vertical = 8.dp))
                FriendsButton(friendsNews, onFriends, PaddingValues(horizontal = 12.dp, vertical = 8.dp))
                CtButton("Settings", primary = false, onClick = onSettings, padding = PaddingValues(horizontal = 12.dp, vertical = 8.dp))
            }
        }
        return
    }
    Row(Modifier.fillMaxWidth().padding(top = if (tv) 22.dp else 14.dp, bottom = 14.dp), verticalAlignment = Alignment.CenterVertically) {
        Image(painterResource(R.drawable.logo), contentDescription = null, modifier = Modifier.size(46.dp))
        Spacer(Modifier.size(12.dp))
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text(
                "ControlTogether",
                style = MaterialTheme.typography.titleMedium.copy(brush = Ct.nameGradient, fontSize = 21.sp, fontWeight = FontWeight.ExtraBold),
                maxLines = 1,
            )
            Text("Experience a new way of playing together online.", style = MaterialTheme.typography.bodyMedium,
                color = Ct.textDim, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.CenterVertically) {
            CtButton("▶  How it works", primary = false, onClick = onIntro, padding = PaddingValues(horizontal = 18.dp, vertical = 11.dp))
            Profile(name, avatar, onYou)
            FriendsButton(friendsNews, onFriends, PaddingValues(horizontal = 18.dp, vertical = 11.dp))
            CtButton("Settings", primary = false, onClick = onSettings, padding = PaddingValues(horizontal = 18.dp, vertical = 11.dp))
        }
    }
}

/** Friends, with what is new for you on it, as the desktop's people button. */
@Composable
private fun FriendsButton(news: Int, onFriends: () -> Unit, padding: PaddingValues) {
    Box {
        CtButton("Friends", primary = false, onClick = onFriends, padding = padding)
        if (news > 0)
            Text(if (news > 99) "99+" else "$news", style = MaterialTheme.typography.labelMedium, color = Color.White,
                modifier = Modifier.align(Alignment.TopEnd).clip(RoundedCornerShape(999.dp))
                    .background(Ct.brandTo).padding(horizontal = 6.dp, vertical = 1.dp))
    }
}

/** You play as: your picture and name, as the desktop's profile button; your name and picture open from it. */
@Composable
private fun Profile(name: String, avatar: ByteArray?, onClick: () -> Unit, small: Boolean = false) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    val image = remember(avatar) { avatar?.let { runCatching { android.graphics.BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    Row(
        Modifier.remoteReturn().clip(shape).background(if (focused) Ct.raised else Color.White.copy(alpha = 0.05f))
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.09f), shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(start = 5.dp, end = if (small) 5.dp else 16.dp, top = 5.dp, bottom = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(32.dp).clip(CircleShape).background(Ct.raised), contentAlignment = Alignment.Center) {
            if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.size(32.dp))
            else Text(name.take(1).uppercase().ifEmpty { "?" }, style = MaterialTheme.typography.labelLarge)
        }
        if (!small) {
            Spacer(Modifier.size(9.dp))
            Column {
                Text("You play as", style = MaterialTheme.typography.bodySmall, color = Ct.textDim, fontSize = 11.sp, lineHeight = 13.sp)
                Text(name.ifBlank { "Player" }, style = MaterialTheme.typography.labelLarge, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.widthIn(max = 160.dp))
            }
        }
    }
}

/** Host: the gradient door, as the desktop's. */
@Composable
private fun HostDoor(modifier: Modifier, narrow: Boolean, onHost: () -> Unit) {
    val shape = RoundedCornerShape(24.dp)
    Column(
        modifier.clip(shape)
            .background(Brush.horizontalGradient(listOf(Color(0xFF6A32E8), Color(0xFF8A36D6), Color(0xFFC02F7D))))
            .drawBehind {
                // The desktop's soft rings over the gradient
                drawCircle(Color.White.copy(alpha = 0.06f), radius = size.height * 0.62f, center = Offset(size.width * 0.86f, size.height * 0.2f))
                drawCircle(Color.White.copy(alpha = 0.05f), radius = size.height * 0.42f, center = Offset(size.width * 0.66f, size.height * 1.05f))
            }
            .border(1.dp, Color.White.copy(alpha = 0.07f), shape)
            .padding(if (narrow) 22.dp else 30.dp),
    ) {
        DoorTitle("Host", Color.White.copy(alpha = 0.16f), narrow) { HostIcon() }
        Text(
            "Share your console, your game computer or this device. Privately with friends who have your invite, or as a public room anyone can find.",
            style = if (narrow) MaterialTheme.typography.bodyMedium else MaterialTheme.typography.bodyLarge, color = Color.White.copy(alpha = 0.88f),
            modifier = Modifier.padding(top = if (narrow) 10.dp else 14.dp, bottom = if (narrow) 16.dp else 22.dp).widthIn(max = 520.dp),
        )
        if (!narrow) Spacer(Modifier.weight(1f))
        if (narrow) {
            WhiteButton("Host…  →", onHost)
            Text("What to share, then your room and invites", style = MaterialTheme.typography.bodySmall,
                color = Color.White.copy(alpha = 0.86f), modifier = Modifier.padding(top = 10.dp))
        } else Row(verticalAlignment = Alignment.CenterVertically) {
            WhiteButton("Host…  →", onHost)
            Spacer(Modifier.size(16.dp))
            Text("What to share, then your room and invites", style = MaterialTheme.typography.bodyMedium,
                color = Color.White.copy(alpha = 0.86f), maxLines = 2)
        }
    }
}

/** Join: the quiet door, as the desktop's. */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun JoinDoor(modifier: Modifier, tv: Boolean, narrow: Boolean, onJoin: () -> Unit, onRooms: () -> Unit) {
    val shape = RoundedCornerShape(24.dp)
    Column(
        modifier.clip(shape).background(Ct.card)
            .drawBehind {
                drawCircle(
                    Brush.radialGradient(listOf(Ct.heading.copy(alpha = 0.16f), Color.Transparent),
                        center = Offset(size.width * 0.9f, size.height * 0.15f), radius = size.height * 0.9f),
                    radius = size.height * 0.9f, center = Offset(size.width * 0.9f, size.height * 0.15f),
                )
            }
            .border(1.dp, Ct.lineStrong, shape)
            .padding(if (narrow) 22.dp else 30.dp),
    ) {
        DoorTitle("Join", Ct.raised, narrow) { JoinIcon() }
        Text(
            if (tv) "Got an invite from a friend? Type their room code and you are in. No console of your own needed."
            else "Got an invite from a friend? Paste it and you are in. No console of your own needed.",
            style = if (narrow) MaterialTheme.typography.bodyMedium else MaterialTheme.typography.bodyLarge, color = Ct.textSoft,
            modifier = Modifier.padding(top = if (narrow) 10.dp else 14.dp, bottom = if (narrow) 16.dp else 22.dp).widthIn(max = 520.dp),
        )
        if (!narrow) Spacer(Modifier.weight(1f))
        androidx.compose.foundation.layout.FlowRow(
            horizontalArrangement = Arrangement.spacedBy(12.dp), verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            CtButton("Join…  →", onClick = onJoin, padding = PaddingValues(horizontal = 24.dp, vertical = 13.dp))
            CtButton("Browse public rooms", primary = false, onClick = onRooms, padding = PaddingValues(horizontal = 22.dp, vertical = 13.dp))
        }
    }
}

@Composable
private fun DoorTitle(title: String, tile: Color, narrow: Boolean, icon: @Composable () -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(if (narrow) 46.dp else 56.dp).clip(RoundedCornerShape(if (narrow) 14.dp else 16.dp)).background(tile),
            contentAlignment = Alignment.Center) { icon() }
        Spacer(Modifier.size(if (narrow) 14.dp else 18.dp))
        Text(title, style = MaterialTheme.typography.displaySmall.copy(fontSize = if (narrow) 28.sp else 34.sp), color = Color.White)
    }
}

/** The desktop's host icon: a point sending out rings. */
@Composable
private fun HostIcon() {
    Canvas(Modifier.size(28.dp)) {
        val c = center
        val w = size.width
        drawCircle(Color.White, radius = w * 0.09f, center = c)
        val stroke = Stroke(width = w * 0.075f, cap = StrokeCap.Round)
        for ((r, sweep) in listOf(0.26f to 70f, 0.44f to 70f)) {
            val tl = Offset(c.x - w * r, c.y - w * r)
            val sz = androidx.compose.ui.geometry.Size(w * r * 2, w * r * 2)
            drawArc(Color.White, 180f - sweep / 2, sweep, false, tl, sz, style = stroke)
            drawArc(Color.White, -sweep / 2, sweep, false, tl, sz, style = stroke)
        }
    }
}

/** The desktop's join icon: an arrow into a door. */
@Composable
private fun JoinIcon() {
    Canvas(Modifier.size(28.dp)) {
        val w = size.width
        val stroke = w * 0.075f
        val col = Ct.headingSoft
        // The door, open on the left
        drawLine(col, Offset(w * 0.55f, w * 0.14f), Offset(w * 0.84f, w * 0.14f), stroke, StrokeCap.Round)
        drawLine(col, Offset(w * 0.84f, w * 0.14f), Offset(w * 0.84f, w * 0.86f), stroke, StrokeCap.Round)
        drawLine(col, Offset(w * 0.84f, w * 0.86f), Offset(w * 0.55f, w * 0.86f), stroke, StrokeCap.Round)
        // The arrow into it
        drawLine(col, Offset(w * 0.12f, w * 0.5f), Offset(w * 0.64f, w * 0.5f), stroke, StrokeCap.Round)
        drawLine(col, Offset(w * 0.64f, w * 0.5f), Offset(w * 0.46f, w * 0.32f), stroke, StrokeCap.Round)
        drawLine(col, Offset(w * 0.64f, w * 0.5f), Offset(w * 0.46f, w * 0.68f), stroke, StrokeCap.Round)
    }
}

/** The white button on the Host door. */
@Composable
private fun WhiteButton(text: String, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    Box(
        Modifier.remoteReturn().clip(shape).background(Color.White)
            .border(if (focused) 3.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick)
            .padding(horizontal = 26.dp, vertical = 13.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(text, style = MaterialTheme.typography.labelLarge, color = Color(0xFF1B1340), maxLines = 1)
    }
}

/** controltogether.com, Support the project, the version: as the desktop's footer. */
@Composable
private fun Footer(narrow: Boolean) {
    val uri = LocalUriHandler.current
    if (narrow) {
        Column(Modifier.fillMaxWidth().padding(top = 18.dp, bottom = 26.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            CtButton("♥  Support the project", primary = false, onClick = { runCatching { uri.openUri("https://ko-fi.com/crypto90") } },
                padding = PaddingValues(horizontal = 16.dp, vertical = 9.dp))
            Text("Version ${BuildConfig.VERSION_NAME} · controltogether.com", style = MaterialTheme.typography.bodySmall,
                modifier = Modifier.padding(top = 12.dp))
        }
        return
    }
    Row(Modifier.fillMaxWidth().padding(top = 30.dp, bottom = 26.dp), verticalAlignment = Alignment.CenterVertically) {
        Text("controltogether.com", style = MaterialTheme.typography.bodyMedium, color = Ct.textDim, modifier = Modifier.weight(1f))
        CtButton("♥  Support the project", primary = false, onClick = { runCatching { uri.openUri("https://ko-fi.com/crypto90") } },
            padding = PaddingValues(horizontal = 18.dp, vertical = 9.dp))
        Text("Version ${BuildConfig.VERSION_NAME}", style = MaterialTheme.typography.bodyMedium, color = Ct.textDim,
            modifier = Modifier.weight(1f), textAlign = androidx.compose.ui.text.style.TextAlign.End)
    }
}

@Composable
private fun LocalConfigurationWidth(): Int = androidx.compose.ui.platform.LocalConfiguration.current.screenWidthDp

/**
 * A page over the start page (Join…, Browse public rooms, You play as, Host…, Add
 * console), as the desktop's dialogs: a panel over the dimmed page; Back or Close closes it.
 */
@Composable
fun HomeSheet(title: String, onClose: () -> Unit, wide: Dp = 760.dp, content: @Composable ColumnScope.() -> Unit) {
    val small = LocalConfigurationWidth() < 600
    BackHandler { onClose() }
    BoxWithConstraints(
        Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.62f))
            .tapToClose(onClose)
            .statusBarsPadding().navigationBarsPadding().remoteLayer(title),
        contentAlignment = Alignment.Center,
    ) {
        Column(
            Modifier.widthIn(max = wide).fillMaxWidth(if (small) 0.96f else 0.92f).heightIn(max = maxHeight * (if (small) 0.96f else 0.92f))
                .clip(RoundedCornerShape(24.dp)).background(Ct.ground).border(1.dp, Ct.lineStrong, RoundedCornerShape(24.dp))
                .keepTaps()
                .verticalScroll(rememberScrollState()).padding(if (small) 18.dp else 26.dp),
        ) {
            Row(Modifier.fillMaxWidth().padding(bottom = 16.dp), verticalAlignment = Alignment.CenterVertically) {
                Text(title, style = MaterialTheme.typography.headlineSmall, modifier = Modifier.weight(1f))
                CtButton("Close", primary = false, onClick = onClose, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
            }
            content()
        }
    }
}
