// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.graphics.BitmapFactory
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.SupportNotice
import net.gamernova.controltogether.SupportPending
import net.gamernova.controltogether.PadImage
import net.gamernova.controltogether.SupportPerson

/** The card's own pink: its kicker, and the light behind the app's icon. */
private val PINK = Color(0xFFFF6B8C)
/** The ring round each picture: the card's colour where the pictures sit (Dialogs.kt's card, between its top and middle). */
private val RING = Color(0xFF1F1A3D)

/** A way to help: its icon, words and colour (the tile's tint, the icon's ink), and what it opens. */
private class SupportWay(val icon: String, val title: String, val line: String, val tint: Color, val ink: Color, val go: () -> Unit)

/**
 * The card after a good session (SupportNotice.kt), as the desktop's SupportNotice.qml: who played and
 * for how long, their pictures, that the app is free, and the ways to help side by side, each its own
 * colour and none the one to pick: a supporter, a controller skin, a gift for one of them. Open Ko-fi
 * and the supporter open Ko-fi; Not now, the ×, Back and B only close it. Each way closes it first.
 */
@Composable
fun SupportCard(
    pending: SupportPending,
    onSupport: () -> Unit,
    onSkins: () -> Unit,
    onGift: () -> Unit,
    onClose: () -> Unit,
    /** The evening's pictures (GameNight.kt) where there are some: "See your game night" under the ways. */
    onNight: (() -> Unit)? = null,
) {
    val ways = listOf(
        SupportWay("heart", "Supporter", "4 € a month, everything included", PINK, Color(0xFFFFB3C4), onSupport),
        SupportWay("gamepad", "A controller skin", "From 3 €, yours for good", Color(0xFF8C52FF), Color(0xFFCDB6FF), onSkins),
        SupportWay("gift", "A gift", SupportNotice.giftLine(pending.people), Color(0xFFFFB84D), Color(0xFFFFD59A), onGift),
    )
    CtDialog(
        DialogSpec(
            title = "Hope you had a good time together",
            kind = DialogKind.App,
            kicker = SupportNotice.kicker(pending),
            size = DialogSize.Medium,
            primary = "Open Ko-fi", onPrimary = onSupport,
            secondary = "Not now", onSecondary = onClose,
            onDismiss = onClose,
            bodyBesideBadge = false,
            kickerColor = Color(0xFFFFB3C4),
            kickerLines = 2,
            glow = PINK.copy(alpha = 0.26f),
        ),
    ) {
        // Who was there: their pictures side by side, a little over each other; with their controllers
        // (the page's .support-who), a little apart, each one's controller in front of their picture
        val shown = pending.people.take(5)
        val pads = shown.any { it.pad != null }
        // (the controllers reach 8 into the space under the row: the card keeps its height on a short screen)
        if (shown.isNotEmpty()) Box(Modifier.height(44.dp)) {
            shown.forEachIndexed { i, p ->
                Box(Modifier.padding(start = ((if (pads) 74 else 34) * i).dp)) {
                    SupportFace(p)
                    if (pads) PadImage(p.pad, 38.dp, Modifier.offset(x = 26.dp, y = 22.dp), tilt = -10f, skin = p.skin, shadow = 3.dp)
                }
            }
        }
        Text("Free and without ads, and it stays that way. Every bit of support keeps it going, once or every month:",
            color = Ct.textSoft, fontFamily = Jakarta, fontSize = 15.sp, lineHeight = 19.5.sp)
        // The ways side by side, the same size; one under the other where three do not fit (a phone upright)
        BoxWithConstraints(Modifier.fillMaxWidth().padding(top = 2.dp)) {
            if (maxWidth >= 400.dp) Row(
                Modifier.fillMaxWidth().height(IntrinsicSize.Min),
                horizontalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                ways.forEach { SupportWayTile(it, stacked = false, Modifier.weight(1f).fillMaxHeight()) }
            } else Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                ways.forEach { SupportWayTile(it, stacked = true, Modifier.fillMaxWidth()) }
            }
        }
        // The evening's pictures, as the page's card offers them
        if (onNight != null) CtButton("See your game night", onNight, primary = false,
            padding = androidx.compose.foundation.layout.PaddingValues(horizontal = 16.dp, vertical = 8.dp))
    }
}

/** One of them: a picture (or their first letter) in a ring of the card's colour. */
@Composable
private fun SupportFace(person: SupportPerson, modifier: Modifier = Modifier) {
    val bytes = person.picture
    val image = remember(bytes) { bytes?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    Box(
        modifier.size(44.dp).clip(CircleShape).background(RING).padding(3.dp).clip(CircleShape).background(Ct.raised)
            .semantics { contentDescription = person.name },
        contentAlignment = Alignment.Center,
    ) {
        if (image != null)
            Image(image, contentDescription = null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
        else
            Text(person.name.trim().take(1).uppercase(), color = Color.White, fontFamily = Jakarta, fontWeight = FontWeight.ExtraBold, fontSize = 15.sp)
    }
}

/**
 * A way to help as a tile in its own colour: brighter while pressed or focused, with the focus colour's
 * edge where the remote or a controller is on it. Stacked: the icon at the left, the words beside it.
 */
@Composable
private fun SupportWayTile(way: SupportWay, stacked: Boolean, modifier: Modifier) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val pressed by interaction.collectIsPressedAsState()
    val shape = RoundedCornerShape(16.dp)
    val box = modifier
        .clip(shape)
        .background(way.tint.copy(alpha = if (focused || pressed) 0.17f else 0.09f))
        .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else way.tint.copy(alpha = if (pressed) 0.55f else 0.28f), shape)
        .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = way.go)
    val icon: @Composable () -> Unit = {
        Box(Modifier.size(34.dp).clip(CircleShape).background(way.tint.copy(alpha = 0.2f)), contentAlignment = Alignment.Center) {
            CtIcon(way.icon, Modifier.size(18.dp), color = way.ink)
        }
    }
    val title: @Composable () -> Unit = {
        Text(way.title, color = Ct.text, fontFamily = Jakarta, fontWeight = FontWeight.Bold, fontSize = 14.sp, lineHeight = 17.sp,
            maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
    val line: @Composable () -> Unit = {
        Text(way.line, color = Ct.textSoft, fontFamily = Jakarta, fontSize = 12.5.sp, lineHeight = 16.sp,
            maxLines = 3, overflow = TextOverflow.Ellipsis)
    }
    if (stacked) Row(box.padding(horizontal = 14.dp, vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
        icon()
        Spacer(Modifier.width(12.dp))
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            title()
            line()
        }
    } else Column(box.heightIn(min = 124.dp).padding(14.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        icon()
        Spacer(Modifier.height(2.dp))
        title()
        line()
    }
}
