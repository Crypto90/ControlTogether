// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.net.Uri
import android.widget.VideoView
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import kotlinx.coroutines.delay
import net.gamernova.controltogether.R

/**
 * The intro film, as the desktop app's (gui/src/qml/intro): what the app is for and how it works,
 * at the first start of a new installation and from "How it works" on the start page. Rendered
 * from the desktop's own film for the apps (scripts/intro, mobile=1): upright on a phone held
 * upright, wide everywhere else. Skip at any time; at its end the doors of the film are pressed
 * where they are drawn, as on the desktop: Host a game, Join a friend, Watch again.
 */
@Composable
fun IntroScreen(onDone: (door: String) -> Unit) {
    BackHandler { onDone("skip") }
    val config = LocalConfiguration.current
    // Chosen once: turning the phone midway keeps the film it started with
    val tall = remember { config.screenHeightDp > config.screenWidthDp }
    var view by remember { mutableStateOf<VideoView?>(null) }
    var atEnd by remember { mutableStateOf(false) }
    var round by remember { mutableIntStateOf(0) }
    // The doors come at 48 s and stay; the film rests from 54 s on
    LaunchedEffect(view, round) {
        atEnd = false
        while (true) {
            delay(250)
            val v = view ?: continue
            if (v.currentPosition >= 48_500) {
                atEnd = true
                break
            }
        }
    }
    DisposableEffect(Unit) { onDispose { view?.stopPlayback() } }
    // The remote: on Skip while the film plays (OK skips it), on the first door once they come
    val moves = remoteMoves()
    val skip = remember { FocusRequester() }
    val firstDoor = remember { FocusRequester() }
    LaunchedEffect(moves) { if (moves) runCatching { skip.requestFocus() } }
    LaunchedEffect(atEnd, moves) {
        if (!atEnd || !moves) return@LaunchedEffect
        withFrameNanos { }
        runCatching { firstDoor.requestFocus() }
    }
    Box(Modifier.fillMaxSize().background(Ct.ground).remoteLayer("the intro"), contentAlignment = Alignment.Center) {
        Box(Modifier.aspectRatio(if (tall) 9f / 16f else 16f / 9f)) {
            AndroidView(
                factory = { context ->
                    VideoView(context).apply {
                        // The remote stays on the app's buttons (Skip, the doors), never on the film
                        isFocusable = false
                        isFocusableInTouchMode = false
                        setVideoURI(Uri.parse("android.resource://${context.packageName}/${if (tall) R.raw.intro_tall else R.raw.intro_wide}"))
                        setOnPreparedListener { it.isLooping = false; start() }
                        // A device that cannot play it: straight on to the app
                        setOnErrorListener { _, _, _ -> onDone("skip"); true }
                        view = this
                    }
                },
                modifier = Modifier.fillMaxSize(),
            )
            if (atEnd) BoxWithConstraints(Modifier.fillMaxSize()) {
                val w = maxWidth
                val h = maxHeight
                // Where the film draws its doors, as parts of the picture (IntroFilm.qml at its end)
                val doors = if (tall) listOf(
                    Triple("host", floatArrayOf(0.217f, 0.365f, 0.782f, 0.508f), "Host a game"),
                    Triple("join", floatArrayOf(0.217f, 0.521f, 0.782f, 0.664f), "Join a friend"),
                    Triple("again", floatArrayOf(0.404f, 0.693f, 0.596f, 0.722f), "Watch again"),
                ) else listOf(
                    Triple("host", floatArrayOf(0.245f, 0.542f, 0.489f, 0.736f), "Host a game"),
                    Triple("join", floatArrayOf(0.510f, 0.542f, 0.755f, 0.736f), "Join a friend"),
                    Triple("again", floatArrayOf(0.446f, 0.782f, 0.554f, 0.833f), "Watch again"),
                )
                doors.forEachIndexed { i, (door, r, label) ->
                    Door(
                        label,
                        Modifier.offset(w * r[0], h * r[1]).size(w * (r[2] - r[0]), h * (r[3] - r[1]))
                            .then(if (i == 0) Modifier.focusRequester(firstDoor) else Modifier),
                    ) {
                        if (door == "again") {
                            view?.let { it.seekTo(0); it.start() }
                            round++
                        } else onDone(door)
                    }
                }
            }
        }
        Box(Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding().padding(16.dp), contentAlignment = Alignment.TopEnd) {
            CtButton("Skip", primary = false, onClick = { onDone("skip") }, padding = PaddingValues(horizontal = 16.dp, vertical = 8.dp),
                modifier = Modifier.focusRequester(skip))
        }
    }
}

/** A door the film draws: pressed where it is, with a ring where the remote's focus is. */
@Composable
private fun Door(label: String, modifier: Modifier, onClick: () -> Unit) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(14.dp)
    Box(
        modifier.clip(shape)
            .border(if (focused) 2.dp else 0.dp, if (focused) Ct.focus else Color.Transparent, shape)
            .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClickLabel = label, onClick = onClick),
    )
}
