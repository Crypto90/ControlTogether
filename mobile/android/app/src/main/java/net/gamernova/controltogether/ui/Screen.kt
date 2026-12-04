// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp

/**
 * The screen the app has now, in the desktop app's steps (gui/src/qml): one place for every layout's
 * decisions, the same in the iOS app (Screen.swift). A TV, a tablet either way, a phone upright or
 * sideways, the AYN Thor's top screen (about 640 x 360) and its lower one (about 413 x 360, `second`).
 * Read it with LocalCtScreen.current.
 */
@Immutable
data class CtScreen(val width: Dp, val height: Dp, val tv: Boolean, val second: Boolean = false) {
    /** Under 760: the desktop's compact header (MainView.qml), smaller margins. */
    val compact: Boolean get() = !tv && width < 760.dp
    /** Under 600: one column (a phone upright, the Thor's lower screen); the desktop stacks its doors there. */
    val narrow: Boolean get() = !tv && width < 600.dp
    /** Under 480 high: a phone sideways, the Thor's top screen. Rows rather than stacks; panels at the side, full height. */
    val short: Boolean get() = height < 480.dp
    /** From 860: Settings with its sidebar (SettingsView.qml); under it the desktop's icon rail; one column under 600. */
    val sidebar: Boolean get() = width >= 860.dp
    /** From 900: Join's and Host's two columns (JoinDialog.qml, HostDialog.qml). */
    val twoColumns: Boolean get() = width >= 900.dp
    /** From 800: the stream menu as the desktop's (top bar, room panel at the right, dock at the bottom); under it its narrow form. */
    val menuWide: Boolean get() = width >= 800.dp && !short
    /** Console cards side by side from 1100, as the desktop's start page. */
    val cardColumns: Int get() = if (width >= 1100.dp) 2 else 1
    /** A phone-sized screen (its smaller side under 600), whichever way it is held. */
    val phone: Boolean get() = !tv && minOf(width, height) < 600.dp
    /** Margins at the sides: Android TV's safe area on a TV. */
    val side: Dp get() = if (tv) 48.dp else if (narrow) 16.dp else if (compact) 22.dp else 32.dp
}

val LocalCtScreen = compositionLocalOf { CtScreen(411.dp, 800.dp, tv = false) }

/** The screen's size for everything inside (MainActivity's root, the second screen's SecondScreen). */
@Composable
fun ProvideCtScreen(tv: Boolean, second: Boolean = false, content: @Composable () -> Unit) {
    BoxWithConstraints(Modifier.fillMaxSize()) {
        CompositionLocalProvider(LocalCtScreen provides CtScreen(maxWidth, maxHeight, tv, second)) { content() }
    }
}
