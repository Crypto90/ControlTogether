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
import androidx.compose.foundation.layout.offset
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
import androidx.compose.runtime.collectAsState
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
import androidx.compose.foundation.layout.width
import androidx.compose.ui.graphics.TransformOrigin
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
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
 * the footer. Join… and Browse public rooms open the Join page (JoinPage.kt), You play as its page over it, as the desktop's
 * dialogs; Host… opens the Host page (HostPage.kt). On a phone (narrow) the same, one under the other.
 */
/** The tests' way in (intent extra page): a page over the start page opened at once, for the UI pictures. */
object HomeTest {
    @Volatile var page = ""
    fun take(): String = page.also { page = "" }
    /** What the Join page's field shows at first (the invite's preview in the UI pictures). */
    @Volatile var text = ""
    /** A page is open over the start page (Join, Browse rooms, You, Add console): no notice pops over it (LooksNotice). */
    var sheetOpen by androidx.compose.runtime.mutableStateOf(false)
}

@Composable
internal fun HomeWide(
    name: String,
    avatar: ByteArray?,
    friendsNews: Int,
    tv: Boolean,
    /** The page's width: the desktop's steps (MainView.qml) follow from it. */
    width: androidx.compose.ui.unit.Dp,
    onIntro: () -> Unit,
    onFriends: () -> Unit,
    onSettings: () -> Unit,
    onHost: () -> Unit,
    recent: List<Recent>,
    onJoin: (String) -> Unit,
    onForgetRecent: (String) -> Unit,
    /** Joining from the Join page now (it stays while the host is looked for and lets us in), why the last join did not work, Cancel. */
    joining: JoinWait?,
    joinProblem: String,
    onCancelJoin: () -> Unit,
    youCard: @Composable () -> Unit,
    consoleGrid: @Composable (narrow: Boolean, columns: Int, onAdd: () -> Unit) -> Unit,
    /** Add console's page (AddConsoleSheet), over the start page. */
    addConsole: @Composable (onClose: () -> Unit) -> Unit,
) {
    /** The page over the start page: "join", "rooms", "you", "add" or none. */
    var sheet by rememberSaveable { mutableStateOf(HomeTest.take()) }
    androidx.compose.runtime.DisposableEffect(sheet) {
        HomeTest.sheetOpen = sheet.isNotEmpty()
        onDispose { HomeTest.sheetOpen = false }
    }
    /** Your name and picture over the Join page (its You join as › Change…). */
    val context = androidx.compose.ui.platform.LocalContext.current
    val meet = remember { net.gamernova.controltogether.Keep(context) }.meet
    // The desktop's steps (MainView.qml): its compact header under 760, the doors one under the other
    // under 600 (a phone upright; the Thor's 640 keeps them side by side), two console columns from 1100
    val compact = !tv && width < 760.dp
    val narrow = !tv && width < 600.dp
    val columns = if (width >= 1100.dp) 2 else 1
    // A TV's picture may be cut at its edges: the margins Android TV asks for
    val side = if (tv) 48.dp else if (narrow) 16.dp else if (compact) 22.dp else 32.dp
    Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Ct.ground, Ct.field)))) {
        LazyColumn(
            Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding(),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            item {
                Column(Modifier.widthIn(max = 1280.dp).fillMaxWidth().padding(horizontal = side)) {
                    // The desktop's row needs more room than its other steps: a tablet upright has the compact one, and this
                    // week's look is in it only where nothing has to give way for it, else in a row of its own under it
                    val small = !tv && width < 960.dp
                    val week = width >= if (small) 780.dp else 1240.dp
                    Header(name, avatar, friendsNews, tv, compact = small, phone = !tv && width < 480.dp, week = week,
                        onIntro, onYou = { SettingsNav.at("profile"); onSettings() }, onFriends, onSettings)
                    if (!week) WeekPill(under = true)
                }
                Box(Modifier.fillMaxWidth().height(1.dp).background(Color.White.copy(alpha = 0.06f)))
            }
            item {
                if (narrow) Column(
                    Modifier.fillMaxWidth().padding(horizontal = side).padding(top = 16.dp),
                    verticalArrangement = Arrangement.spacedBy(14.dp),
                ) {
                    HostDoor(Modifier.fillMaxWidth(), true, onHost, stacked = true)
                    JoinDoor(Modifier.fillMaxWidth(), tv, true, onJoin = { sheet = "join" }, onRooms = if (meet) { { sheet = "rooms" } } else null, stacked = true)
                } else Row(
                    Modifier.widthIn(max = 1280.dp).fillMaxWidth().padding(horizontal = side).padding(top = if (compact) 18.dp else 28.dp)
                        .height(IntrinsicSize.Min),
                    horizontalArrangement = Arrangement.spacedBy(if (compact) 16.dp else 22.dp),
                ) {
                    HostDoor(Modifier.weight(1f).fillMaxHeight(), compact, onHost, stacked = false)
                    JoinDoor(Modifier.weight(1f).fillMaxHeight(), tv, compact, onJoin = { sheet = "join" }, onRooms = if (meet) { { sheet = "rooms" } } else null, stacked = false)
                }
            }
            item {
                Column(Modifier.widthIn(max = 1280.dp).fillMaxWidth().padding(horizontal = side).padding(top = if (narrow) 26.dp else 34.dp)) {
                    consoleGrid(narrow, columns) { sheet = "add" }
                }
            }
            item {
                Column(Modifier.widthIn(max = 1280.dp).fillMaxWidth().padding(horizontal = side)) { Footer(narrow, onUpdate = { SettingsNav.at("updates"); onSettings() }) }
            }
        }
        when (sheet) {
            // Join… and Browse public rooms: the one Join page, as the desktop's (JoinPage.kt), at the invite or at the rooms
            "join", "rooms" -> JoinPage(
                atRooms = sheet == "rooms", tv = tv, name = name, avatar = avatar, recent = recent, meet = meet,
                joining = joining, problem = joinProblem, onJoin = onJoin, onCancel = onCancelJoin, onForgetRecent = onForgetRecent,
                onChangeProfile = { SettingsNav.at("profile"); onSettings() }, onClose = { if (joining != null) onCancelJoin(); sheet = "" }, startText = HomeTest.text,
            )
            "add" -> addConsole { sheet = "" }
        }
    }
}

/** `week`: with this week's look in the row. */
@Composable
private fun Header(
    name: String, avatar: ByteArray?, friendsNews: Int, tv: Boolean, compact: Boolean, phone: Boolean, week: Boolean,
    onIntro: () -> Unit, onYou: () -> Unit, onFriends: () -> Unit, onSettings: () -> Unit,
) {
    // The shop (web/js/shopview.js in the app's looks page, LooksWeb): everything ControlTogether sells, at any time;
    // a supporter's own is marked Included there (the desktop's Shop button on its start page)
    val onShop = { net.gamernova.controltogether.LiveLooks.openShop?.invoke("", "") ?: Unit }
    if (compact && !phone) {
        // The desktop's compact header (under 760): one row, no tagline, How it works as its icon, You play as its picture
        Row(Modifier.fillMaxWidth().padding(top = 10.dp, bottom = 10.dp), verticalAlignment = Alignment.CenterVertically) {
            Image(painterResource(R.drawable.logo), contentDescription = null, modifier = Modifier.size(40.dp))
            Spacer(Modifier.size(10.dp))
            Text(
                "ControlTogether",
                style = MaterialTheme.typography.titleMedium.copy(brush = Ct.nameGradient, fontSize = 20.sp, fontWeight = FontWeight.ExtraBold),
                maxLines = 1, modifier = Modifier.weight(1f),
            )
            if (week) {
                WeekPill(short = true)
                Spacer(Modifier.size(8.dp))
            }
            CtIconButton("gift", "Shop", onShop, size = 42.dp)
            Spacer(Modifier.size(8.dp))
            YourClips(42.dp)
            NewDot { CtIconButton("play", "How it works", onIntro, size = 42.dp) }
            Spacer(Modifier.size(8.dp))
            Profile(name, avatar, onYou, small = true)
            Spacer(Modifier.size(8.dp))
            CtIconButton("people", "Friends", onFriends, badge = friendsNews, size = 42.dp)
            Spacer(Modifier.size(8.dp))
            CtIconButton("sliders", "Settings", onSettings, size = 42.dp)
        }
        return
    }
    if (compact) {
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
                // Up here: the row of buttons under it is full on a narrow phone
                YourClips(42.dp)
                Profile(name, avatar, onYou, small = true)
            }
            Row(Modifier.fillMaxWidth().padding(top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                NewDot { CtButton("How it works", primary = false, onClick = onIntro, icon = "play", padding = PaddingValues(horizontal = 14.dp, vertical = 10.dp)) }
                Spacer(Modifier.size(8.dp))
                Spacer(Modifier.weight(1f))
                CtIconButton("gift", "Shop", onShop, size = 42.dp)
                Spacer(Modifier.size(8.dp))
                CtIconButton("people", "Friends", onFriends, badge = friendsNews, size = 42.dp)
                Spacer(Modifier.size(8.dp))
                CtIconButton("sliders", "Settings", onSettings, size = 42.dp)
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
            if (week) WeekPill()
            CtButton("Shop", primary = false, onClick = onShop, icon = "gift", padding = PaddingValues(horizontal = 18.dp, vertical = 12.dp))
            NewDot { CtButton("How it works", primary = false, onClick = onIntro, icon = "play", padding = PaddingValues(horizontal = 18.dp, vertical = 12.dp)) }
            Profile(name, avatar, onYou)
            if (net.gamernova.controltogether.Clips.kept.isNotEmpty())
                CtIconButton("clip", "Your clips", { net.gamernova.controltogether.Clips.open?.invoke("") })
            CtIconButton("people", "Friends", onFriends, badge = friendsNews)
            CtIconButton("sliders", "Settings", onSettings)
        }
    }
}


/** The kept clips (Clips.kt), there once one was saved, with the space after it. */
@Composable
private fun YourClips(size: Dp) {
    if (net.gamernova.controltogether.Clips.kept.isEmpty()) return
    CtIconButton("clip", "Your clips", { net.gamernova.controltogether.Clips.open?.invoke("") }, size = size)
    Spacer(Modifier.size(8.dp))
}

/**
 * "New this week" (the desktop's WeekBanner.qml): this week's look as itself, a small banner of its own picture
 * (the motif's side, darkened where the words stand), its name in its colour, its controller skin standing at the
 * banner's edge like a sticker. Opens the look's window (ThisWeek, LooksNotice.kt). While that window was not seen
 * here, a light at its corner and a ring in the look's colour call in two calm steps. Nothing without a look of this
 * week. `short`: the name alone (in an upright tablet's row); `under`: in a row of its own under the header (a phone, a TV).
 */
@Composable
private fun WeekPill(short: Boolean = false, under: Boolean = false) {
    val week = net.gamernova.controltogether.ThisWeek.look ?: return
    val tint = remember(week.accent) {
        runCatching { Color(android.graphics.Color.parseColor(week.accent)) }.getOrDefault(Ct.focus)
    }
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    // Two calm steps, as the desktop's: no animation that keeps the screen drawing
    var lit by remember { mutableStateOf(true) }
    androidx.compose.runtime.LaunchedEffect(week.noticed) {
        lit = true
        while (!week.noticed) {
            kotlinx.coroutines.delay(900)
            lit = !lit
        }
    }
    val calling = !week.noticed
    val shape = RoundedCornerShape(999.dp)
    val ground = Color(0xFF080712)
    val skinRoom = if (week.skin != null) 40.dp else 0.dp
    Box(Modifier.padding(bottom = if (under) 12.dp else 0.dp).height(46.dp), contentAlignment = Alignment.CenterStart) {
        Row(
            Modifier.remoteReturn()
                .border(2.dp, if (focused) Ct.focus else if (calling && lit) tint.copy(alpha = 0.55f) else Color.Transparent, shape)
                .padding(3.dp)
                .clip(shape)
                .clickable(interactionSource = interaction, indication = null, role = Role.Button,
                    onClickLabel = "This week's look and its controller skin") { net.gamernova.controltogether.ThisWeek.open?.invoke() }
                .semantics { contentDescription = "New this week: ${week.name}" },
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(Modifier.height(40.dp)) {
                // The look's picture, the motif's side, large; dark where the words stand
                val picture = week.picture
                if (picture != null) Image(
                    picture, contentDescription = null, contentScale = ContentScale.Crop,
                    alignment = androidx.compose.ui.BiasAlignment(0.85f, -0.05f),
                    modifier = Modifier.matchParentSize()
                        .graphicsLayer(scaleX = 1.7f, scaleY = 1.7f, transformOrigin = TransformOrigin(0.86f, 0.46f)),
                ) else Box(Modifier.matchParentSize().background(tint.copy(alpha = 0.18f)))
                Box(Modifier.matchParentSize().background(Brush.horizontalGradient(
                    0f to ground.copy(alpha = 0.9f), 0.6f to ground.copy(alpha = 0.5f), 1f to ground.copy(alpha = 0f))))
                Box(Modifier.matchParentSize().border(1.dp, tint.copy(alpha = 0.5f), shape))
                Column(Modifier.padding(start = skinRoom + 16.dp, end = if (short) 26.dp else 60.dp).align(Alignment.CenterStart)) {
                    if (!short) Text("NEW THIS WEEK", color = androidx.compose.ui.graphics.lerp(tint, Color.White, 0.25f), fontSize = 9.sp,
                        fontWeight = FontWeight.ExtraBold, letterSpacing = 1.4.sp, lineHeight = 11.sp, maxLines = 1)
                    Text(week.name, maxLines = 1, overflow = TextOverflow.Ellipsis, fontSize = if (short) 14.sp else 15.sp, lineHeight = 18.sp,
                        style = MaterialTheme.typography.labelLarge.copy(fontWeight = FontWeight.ExtraBold,
                            brush = Brush.horizontalGradient(listOf(Color.White, androidx.compose.ui.graphics.lerp(tint, Color.White, 0.3f)))),
                        modifier = Modifier.widthIn(max = if (short) 130.dp else 220.dp))
                }
                if (calling) Box(Modifier.align(Alignment.TopEnd).padding(top = 7.dp, end = 9.dp).size(8.dp).clip(CircleShape)
                    .background(tint.copy(alpha = if (lit) 1f else 0.35f)))
            }
        }
        // Its controller skin, a sticker at the banner's edge
        week.skin?.let { skin ->
            Image(skin, contentDescription = null, modifier = Modifier.offset(x = (-5).dp).width(58.dp)
                .graphicsLayer(rotationZ = -14f))
        }
    }
}

/** How it works with the desktop's cyan dot at its corner while the intro film was never seen. */
@Composable
private fun NewDot(button: @Composable () -> Unit) {
    val seen = IntroSeen.seen(androidx.compose.ui.platform.LocalContext.current)
    Box {
        button()
        if (!seen) Box(Modifier.align(Alignment.TopEnd).offset(x = (-3).dp, y = 3.dp).size(10.dp).clip(CircleShape)
            .background(Ct.ground).padding(2.dp).clip(CircleShape).background(Ct.focus))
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
        // You as your friends see you: your picture in your nameplate, your controller beside your name (OwnStyle)
        Box(Modifier.size(32.dp), contentAlignment = Alignment.Center) {
            Box(Modifier.size(32.dp).clip(CircleShape).background(Ct.raised), contentAlignment = Alignment.Center) {
                if (image != null) Image(image, null, contentScale = ContentScale.Crop, modifier = Modifier.size(32.dp))
                else Text(name.take(1).uppercase().ifEmpty { "?" }, style = MaterialTheme.typography.labelLarge)
            }
            net.gamernova.controltogether.PlateImage(net.gamernova.controltogether.OwnStyle.plate, avatar, name, 32.dp)
        }
        if (!small) {
            Spacer(Modifier.size(9.dp))
            Column {
                Text("You play as", style = MaterialTheme.typography.bodySmall, color = Ct.textDim, fontSize = 11.sp, lineHeight = 13.sp)
                Text(name.ifBlank { "Player" }, style = MaterialTheme.typography.labelLarge, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.widthIn(max = 160.dp))
            }
            net.gamernova.controltogether.OwnStyle.pad?.let { pad ->
                Spacer(Modifier.size(10.dp))
                net.gamernova.controltogether.PadImage(pad, 34.dp, tilt = -9f, skin = net.gamernova.controltogether.OwnStyle.skin, shadow = 2.dp)
            }
        }
    }
}

/** Host: the gradient door, as the desktop's. */
@Composable
private fun HostDoor(modifier: Modifier, narrow: Boolean, onHost: () -> Unit, stacked: Boolean) {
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
        DoorTitle("Host", Color.White.copy(alpha = 0.16f), narrow) { CtIcon("broadcast", Modifier.size(28.dp)) }
        Text(
            "Share your console, your game computer or this device. Privately with friends who have your invite, or as a public room anyone can find.",
            style = if (narrow) MaterialTheme.typography.bodyMedium else MaterialTheme.typography.bodyLarge, color = Color.White.copy(alpha = 0.88f),
            modifier = Modifier.padding(top = if (narrow) 10.dp else 14.dp, bottom = if (narrow) 16.dp else 22.dp).widthIn(max = 520.dp),
        )
        if (!stacked) Spacer(Modifier.weight(1f))
        if (stacked) {
            WhiteButton("Host…", onHost)
            Text("Console, room and invites on one page", style = MaterialTheme.typography.bodySmall,
                color = Color.White.copy(alpha = 0.86f), modifier = Modifier.padding(top = 10.dp))
        } else Row(verticalAlignment = Alignment.CenterVertically) {
            WhiteButton("Host…", onHost)
            Spacer(Modifier.size(16.dp))
            Text("Console, room and invites on one page", style = MaterialTheme.typography.bodyMedium,
                color = Color.White.copy(alpha = 0.86f), maxLines = 2)
        }
    }
}

/** Join: the quiet door, as the desktop's. */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun JoinDoor(modifier: Modifier, tv: Boolean, narrow: Boolean, onJoin: () -> Unit, onRooms: (() -> Unit)?, stacked: Boolean) {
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
        DoorTitle("Join", Ct.raised, narrow) { CtIcon("enter", Modifier.size(28.dp), color = Ct.headingSoft) }
        Text(
            if (tv) "Got an invite from a friend? Type their room code and you are in. No console of your own needed."
            else "Got an invite from a friend? Paste it and you are in. No console of your own needed.",
            style = if (narrow) MaterialTheme.typography.bodyMedium else MaterialTheme.typography.bodyLarge, color = Ct.textSoft,
            modifier = Modifier.padding(top = if (narrow) 10.dp else 14.dp, bottom = if (narrow) 16.dp else 22.dp).widthIn(max = 520.dp),
        )
        if (!stacked) Spacer(Modifier.weight(1f))
        RowOrColumn(12.dp) {
            CtButton("Join…", onClick = onJoin, trailingIcon = "forward", padding = PaddingValues(horizontal = 24.dp, vertical = 13.dp))
            // A look at the public rooms, for whoever wants to play with somebody right now (with the meeting point on, as the desktop's)
            if (onRooms != null)
                CtButton("Browse public rooms", primary = false, onClick = onRooms, icon = "globe", padding = PaddingValues(horizontal = 22.dp, vertical = 13.dp))
        }
    }
}

/**
 * Side by side where they fit, else one under the other (the desktop's Flow wraps them so), and saying so
 * when asked how tall it is: the doors share one height (IntrinsicSize.Min), which a FlowRow's wrapped
 * second line was not part of, and the card cut Browse public rooms off (the AYN Thor's top screen).
 */
@Composable
private fun RowOrColumn(gap: androidx.compose.ui.unit.Dp, content: @Composable () -> Unit) {
    fun fits(widths: List<Int>, gapPx: Int, max: Int) = widths.sum() + gapPx * (widths.size - 1).coerceAtLeast(0) <= max
    androidx.compose.ui.layout.Layout(content, measurePolicy = object : androidx.compose.ui.layout.MeasurePolicy {
        override fun androidx.compose.ui.layout.MeasureScope.measure(
            measurables: List<androidx.compose.ui.layout.Measurable>, constraints: androidx.compose.ui.unit.Constraints,
        ): androidx.compose.ui.layout.MeasureResult {
            val g = gap.roundToPx()
            val ps = measurables.map { it.measure(constraints.copy(minWidth = 0, minHeight = 0)) }
            if (ps.isEmpty()) return layout(0, 0) {}
            return if (fits(ps.map { it.width }, g, constraints.maxWidth)) {
                val h = ps.maxOf { it.height }
                layout(ps.sumOf { it.width } + g * (ps.size - 1), h) {
                    var x = 0
                    ps.forEach { it.place(x, (h - it.height) / 2); x += it.width + g }
                }
            } else {
                layout(ps.maxOf { it.width }.coerceAtMost(constraints.maxWidth), ps.sumOf { it.height } + g * (ps.size - 1)) {
                    var y = 0
                    ps.forEach { it.place(0, y); y += it.height + g }
                }
            }
        }

        private fun androidx.compose.ui.layout.IntrinsicMeasureScope.height(
            measurables: List<androidx.compose.ui.layout.IntrinsicMeasurable>, width: Int,
        ): Int {
            if (measurables.isEmpty()) return 0
            val g = gap.roundToPx()
            val hs = measurables.map { it.maxIntrinsicHeight(Int.MAX_VALUE) }
            return if (fits(measurables.map { it.maxIntrinsicWidth(Int.MAX_VALUE) }, g, width)) hs.max() else hs.sum() + g * (hs.size - 1)
        }

        override fun androidx.compose.ui.layout.IntrinsicMeasureScope.minIntrinsicHeight(
            measurables: List<androidx.compose.ui.layout.IntrinsicMeasurable>, width: Int,
        ) = height(measurables, width)

        override fun androidx.compose.ui.layout.IntrinsicMeasureScope.maxIntrinsicHeight(
            measurables: List<androidx.compose.ui.layout.IntrinsicMeasurable>, width: Int,
        ) = height(measurables, width)

        override fun androidx.compose.ui.layout.IntrinsicMeasureScope.minIntrinsicWidth(
            measurables: List<androidx.compose.ui.layout.IntrinsicMeasurable>, height: Int,
        ) = measurables.maxOfOrNull { it.maxIntrinsicWidth(height) } ?: 0

        override fun androidx.compose.ui.layout.IntrinsicMeasureScope.maxIntrinsicWidth(
            measurables: List<androidx.compose.ui.layout.IntrinsicMeasurable>, height: Int,
        ) = measurables.sumOf { it.maxIntrinsicWidth(height) } + gap.roundToPx() * (measurables.size - 1).coerceAtLeast(0)
    })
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
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(text, style = MaterialTheme.typography.labelLarge, color = Color(0xFF1B1340), maxLines = 1)
            Spacer(Modifier.size(9.dp))
            CtIcon("forward", Modifier.size(16.dp), color = Color(0xFF1B1340))
        }
    }
}

/**
 * controltogether.com, Support the project, the version: as the desktop's footer. A newer version: the
 * desktop's cyan "Update available: X" pill beside the version, which opens Settings (its Updates).
 */
@Composable
private fun Footer(narrow: Boolean, onUpdate: () -> Unit) {
    val context = androidx.compose.ui.platform.LocalContext.current
    val updater = remember { net.gamernova.controltogether.Updater.get(context) }
    val state by updater.state.collectAsState()
    val newer = when (val s = state) {
        is net.gamernova.controltogether.UpdateState.Available -> s.release.version
        is net.gamernova.controltogether.UpdateState.Downloading -> s.release.version
        is net.gamernova.controltogether.UpdateState.NeedsPermission -> s.release.version
        else -> ""
    }
    // The desktop's support pill: Ko-fi's warm red. A TV has no browser: the address there, to be typed elsewhere
    val kofi = "https://ko-fi.com/crypto90"
    val tv = LocalCtScreen.current.tv
    val support: @Composable () -> Unit = {
        if (tv) TintPill("Support the project: ${shownAddress(kofi)}", Color(0xFFFF5E5B), Color(0xFFFFB3B1), 0.6f, icon = "heart", onClick = null)
        else TintPill("Support the project", Color(0xFFFF5E5B), Color(0xFFFFB3B1), 0.6f, icon = "heart", onClick = { openLink(context, kofi) })
    }
    val update: @Composable () -> Unit = {
        if (newer.isNotEmpty()) TintPill("Update available: $newer", Ct.focus, Color(0xFF8EF6FF), 0.55f, onClick = onUpdate)
    }
    if (narrow) {
        Column(Modifier.fillMaxWidth().padding(top = 18.dp, bottom = 26.dp), horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(12.dp)) {
            update()
            support()
            Text("Version ${BuildConfig.VERSION_NAME} · controltogether.com", style = MaterialTheme.typography.bodySmall)
        }
        return
    }
    Row(Modifier.fillMaxWidth().padding(top = 30.dp, bottom = 26.dp), verticalAlignment = Alignment.CenterVertically) {
        Text("controltogether.com", style = MaterialTheme.typography.bodyMedium, color = Ct.textDim, modifier = Modifier.weight(1f))
        support()
        Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(12.dp, Alignment.End), verticalAlignment = Alignment.CenterVertically) {
            update()
            Text("Version ${BuildConfig.VERSION_NAME}", style = MaterialTheme.typography.bodyMedium, color = Ct.textDim, maxLines = 1)
        }
    }
}

/** The desktop's small coloured pill (MainView.qml's TintPill): Support the project, Update available. `onClick` null: only shown. */
@Composable
private fun TintPill(text: String, tint: Color, ink: Color, edge: Float, icon: String? = null, onClick: (() -> Unit)?) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    Row(
        (if (onClick != null) Modifier.remoteReturn() else Modifier).height(34.dp).clip(shape).background(tint.copy(alpha = if (focused) 0.18f else 0.09f))
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else tint.copy(alpha = edge), shape)
            .then(if (onClick != null) Modifier.clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onClick) else Modifier)
            .padding(horizontal = 14.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (icon != null) {
            CtIcon(icon, Modifier.size(14.dp), color = ink)
            Spacer(Modifier.size(7.dp))
        }
        Text(text, color = ink, fontFamily = Jakarta, fontSize = 13.sp, fontWeight = FontWeight.Bold, maxLines = 1)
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
