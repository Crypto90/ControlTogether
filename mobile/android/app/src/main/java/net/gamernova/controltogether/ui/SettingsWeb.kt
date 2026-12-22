// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.view.ViewGroup
import android.webkit.WebView
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.key
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import net.gamernova.controltogether.LiveStream

/*
 * The pages of Settings whose content is one of the app's own web pages, shown as pages of Settings, as the
 * desktop's Settings has them: under Settings' heading, beside its sidebar, with its search and Back. Going
 * live (web/livesettings.html: Live streaming, Stream scenes, Browser sources, Twitch, Alerts, Viewer
 * actions, Twitch elements, one page for the seven), Controller skins (looks.html), Keyboard & mouse (keys.html), Friends &
 * chats (friends.html, the Friends panel's settings), Overlays (hud.html, the display's options) and Companion
 * (companionsettings.html). Each
 * is asked for with ?in=settings (web/js/insettings.js): its own title, Done and tabs give way to Settings'.
 * The app makes them (MainActivity.settingsWeb); without it each page is a row with a button, as before.
 */

/** One of them, shown: its web view, and what lets it go once the page is left. */
class SettingsWeb(val view: WebView, val release: () -> Unit)

/** The going-live pages and the part of livesettings.html each is (its hash). */
internal val LiveSettingsPages = mapOf(
    "live" to "streaming", "scenes" to "scenes", "sources" to "sources", "twitch" to "twitch", "chat" to "chat",
    "alerts" to "alerts", "actions" to "actions", "elements" to "elements",
)

/** Settings' pages that are web pages. */
internal val SettingsWebPages = LiveSettingsPages.keys + setOf("skins", "style", "keyboard", "friends", "overlays", "companion")

/**
 * Made once Settings opens and let go as it closes: the going-live page, which its eight pages share (a
 * page of the eight to another only changes its hash). The others are made each time their page shows.
 */
internal class SettingsWebHolder(private val make: (String) -> SettingsWeb?) {
    private var live: SettingsWeb? = null

    fun live(key: String): SettingsWeb? = live ?: make(key).also { live = it }

    fun page(key: String): SettingsWeb? = make(key)

    fun release() {
        live?.release()
        live = null
    }
}

/** A web page as a page of Settings: the heading (only the title where the screen is short), then the page down to the bottom. */
@Composable
internal fun SettingsWebPage(def: SettingsPageDef, holder: SettingsWebHolder, start: Dp, gutter: Dp, short: Boolean) {
    val hash = LiveSettingsPages[def.key]
    val web = remember(def.key) { if (hash != null) holder.live(def.key) else holder.page(def.key) }
    if (hash == null) DisposableEffect(web) { onDispose { web?.release() } }
    // The going-live page made for another of the eight: on to this one
    else LaunchedEffect(def.key) { LiveStream.settingsPage?.js("location.hash='#$hash'") }
    // Above the keyboard, where that leaves some of the page: it scrolls to the field that is typed in. On a phone held
    // sideways or a TV nothing would be left, and the page would lose the field
    val screen = LocalCtScreen.current
    val room = !screen.tv && screen.height >= 640.dp
    Column(Modifier.fillMaxSize().then(if (room) Modifier.imePadding() else Modifier).padding(start = start, end = gutter, top = if (short) 12.dp else 18.dp)) {
        Column(Modifier.widthIn(max = 920.dp).fillMaxWidth().weight(1f)) {
            SettingsHeading(def.title, if (short) "" else def.description, short)
            Spacer(Modifier.height(if (short) 8.dp else 12.dp))
            if (web != null) key(web) {
                AndroidView(
                    factory = {
                        (web.view.parent as? ViewGroup)?.removeView(web.view)
                        // Settings' ground and its glow show through (the page's own ground is clear in Settings)
                        web.view.setBackgroundColor(android.graphics.Color.TRANSPARENT)
                        web.view
                    },
                    modifier = Modifier.fillMaxWidth().weight(1f),
                )
            }
        }
    }
}
