// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.graphics.BitmapFactory
import android.os.Build
import android.provider.MediaStore
import android.widget.Toast
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.FileProvider
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import net.gamernova.controltogether.GameNight
import net.gamernova.controltogether.NightPending
import net.gamernova.controltogether.PadPictures
import net.gamernova.controltogether.SupportNotice
import org.json.JSONObject
import java.io.File

/** The sheet's own violet: its kicker, and the light behind the app's icon (the page's .game-night). */
private val VIOLET = Color(0xFF8C52FF)

/** One picture to pick: its words under it, and what ctPad.card draws (null: the evening's card). */
private class NightCard(val words: String, val moment: JSONObject?)

/**
 * "Your game night" (GameNight.kt), as the page's web/js/gamenight.js openGameNight(): the evening's pictures side
 * by side to pick from (the evening, in numbers, the best three moments; More moments: the others in the evening's
 * order), drawn by the page through PadPictures.card. Share… gives the picked one to the system's share sheet,
 * Save keeps it in Pictures; Not now, the ×, Back and B close. `night`: the evening as ctPad.card takes it
 * (GameNight.cardNight: oneself first).
 */
@Composable
fun GameNightSheet(pending: NightPending, night: JSONObject, onClose: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val first = remember(pending) {
        buildList {
            add(NightCard("The evening", null))
            GameNight.cardNumbers(pending)?.let { add(NightCard("In numbers", it)) }
            pending.moments.take(3).forEachIndexed { i, m -> add(NightCard(m.words, GameNight.cardMoment(m, i + 1))) }
        }
    }
    val more = remember(pending) {
        pending.moments.drop(3).sortedBy { it.minute }.mapIndexed { i, m -> NightCard(m.words, GameNight.cardMoment(m, 4 + i)) }
    }
    var showMore by remember { mutableStateOf(false) }
    val cards = if (showMore) first + more else first
    var chosen by remember { mutableIntStateOf(0) }
    // Each card's PNG once the page has drawn it, by its place
    val pngs = remember { mutableStateMapOf<Int, ByteArray>() }
    val best = minOf(3, pending.moments.size)
    val who = SupportNotice.names(pending.people)
    val kicker = if (who.isNotEmpty()) "${SupportNotice.duration(pending.minutes)} with $who" else SupportNotice.duration(pending.minutes)
    val fileName = "game-night-" + (pending.game.ifBlank { "controltogether" }).lowercase().replace(Regex("[^a-z0-9]+"), "-").trim('-') + ".png"
    CtDialog(
        DialogSpec(
            title = "Your game night",
            kind = DialogKind.App,
            kicker = kicker,
            size = DialogSize.Wide,
            primary = "Share…", onPrimary = { pngs[chosen]?.let { share(context, it, fileName) } },
            secondary = "Save", onSecondary = { pngs[chosen]?.let { scope.launch { save(context, it, fileName) } } },
            tertiary = "Not now", onTertiary = onClose,
            onDismiss = onClose,
            cancelIsSecondary = false,
            secondaryGlyph = false,
            bodyBesideBadge = false,
            kickerColor = Color(0xFFCDB6FF),
            kickerLines = 2,
            glow = VIOLET.copy(alpha = 0.26f),
        ),
        focusPrimary = false,
    ) {
        Text(
            if (best > 0) "Pick a picture to keep or to share: the evening, its numbers, or one of its ${if (best == 1) "best moment" else "$best best moments"}."
            else "A picture of the evening, to keep or to share.",
            color = Ct.textSoft, fontFamily = Jakarta, fontSize = 15.sp, lineHeight = 19.5.sp,
        )
        LazyRow(Modifier.fillMaxWidth().padding(top = 4.dp), horizontalArrangement = Arrangement.spacedBy(10.dp),
            contentPadding = PaddingValues(vertical = 4.dp)) {
            itemsIndexed(cards) { i, card ->
                NightTile(card.words, pngs[i], chosen == i, onPick = { chosen = i })
                LaunchedEffect(i, card.words) {
                    if (pngs[i] == null) PadPictures.card(context, night, card.moment)?.let { pngs[i] = it }
                }
            }
        }
        if (more.isNotEmpty() && !showMore) CtButton("More moments (${more.size})", { showMore = true }, primary = false,
            padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
    }
}

/** One picture: 4:5, its words under it; a white edge on the one picked, the focus colour's where the remote is. */
@Composable
private fun NightTile(words: String, png: ByteArray?, picked: Boolean, onPick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val image = remember(png) { png?.let { runCatching { BitmapFactory.decodeByteArray(it, 0, it.size)?.asImageBitmap() }.getOrNull() } }
    val shape = RoundedCornerShape(14.dp)
    Column(
        Modifier.width(132.dp)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClick = onPick)
            .semantics { contentDescription = words },
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Box(
            Modifier.fillMaxWidth().aspectRatio(4f / 5f).clip(shape).background(Ct.raised)
                .border(if (focused) 3.dp else if (picked) 2.dp else 1.dp,
                    if (focused) Ct.focus else if (picked) Color.White else Color.White.copy(alpha = 0.08f), shape),
            contentAlignment = Alignment.Center,
        ) {
            if (image != null) Image(image, contentDescription = null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
            else Text("…", color = Ct.textDim, fontFamily = Jakarta, fontSize = 18.sp)
        }
        Text(words, color = if (picked) Ct.text else Ct.textSoft, fontFamily = Jakarta,
            fontWeight = if (picked) FontWeight.Bold else FontWeight.SemiBold, fontSize = 12.5.sp, lineHeight = 15.sp,
            textAlign = TextAlign.Center, maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
}

/** The picture to the system's share sheet (a file of the app's own, through its FileProvider). */
private fun share(context: Context, png: ByteArray, name: String) {
    runCatching {
        val dir = File(context.cacheDir, "night").apply { mkdirs() }
        dir.listFiles()?.forEach { it.delete() }
        val file = File(dir, name).apply { writeBytes(png) }
        val uri = FileProvider.getUriForFile(context, "${context.packageName}.night", file)
        val i = Intent(Intent.ACTION_SEND).setType("image/png").putExtra(Intent.EXTRA_STREAM, uri)
            .putExtra(Intent.EXTRA_TEXT, "Our game night · controltogether.com").addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        context.startActivity(Intent.createChooser(i, "Share your game night"))
    }.onFailure { Toast.makeText(context, "The picture could not be shared.", Toast.LENGTH_LONG).show() }
}

/** The picture into Pictures/ControlTogether (Android 10 and later); before that, the share sheet saves it. */
private suspend fun save(context: Context, png: ByteArray, name: String) {
    if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) return share(context, png, name)
    val ok = withContext(Dispatchers.IO) {
        runCatching {
            val values = ContentValues().apply {
                put(MediaStore.Images.Media.DISPLAY_NAME, name)
                put(MediaStore.Images.Media.MIME_TYPE, "image/png")
                put(MediaStore.Images.Media.RELATIVE_PATH, "Pictures/ControlTogether")
            }
            val uri = context.contentResolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, values) ?: return@runCatching false
            context.contentResolver.openOutputStream(uri)?.use { it.write(png) } != null
        }.getOrDefault(false)
    }
    Toast.makeText(context, if (ok) "Saved in Pictures › ControlTogether" else "The picture could not be saved.", Toast.LENGTH_LONG).show()
}

/**
 * The note on the start page after a good evening, as the page's: "Your game night is ready", Open and a cross.
 * With the remote or a controller in use it is a layer of its own (the remote comes to Open; Back closes it), so
 * that a TV gets to it; with a finger it lies over the start page without holding anything.
 */
@Composable
fun GameNightNote(onOpen: () -> Unit, onClose: () -> Unit, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(18.dp)
    val remote = remoteMoves()
    androidx.activity.compose.BackHandler(enabled = remote) { onClose() }
    Row(
        modifier.remoteLayer("your game night's note", active = remote)
            .clip(shape).background(Ct.cardHigh).border(1.dp, VIOLET.copy(alpha = 0.4f), shape)
            .padding(start = 18.dp, end = 8.dp, top = 10.dp, bottom = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Column(Modifier.weight(1f, fill = false), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text("Your game night is ready", color = Ct.text, fontFamily = Jakarta, fontWeight = FontWeight.Bold, fontSize = 15.sp)
            Text("Pictures of the evening and its best moments, to keep or to share", color = Ct.textSoft, fontFamily = Jakarta,
                fontSize = 12.sp, lineHeight = 15.sp)
        }
        CtButton("Open", onOpen, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp))
        CtIconButton("close", "Close", onClose, size = 40.dp)
    }
}
