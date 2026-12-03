// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.AppRelease
import net.gamernova.controltogether.ReleaseChange
import net.gamernova.controltogether.UpdateState
import net.gamernova.controltogether.Updater
import java.util.Locale
import kotlin.reflect.KClass

/**
 * Settings › Updates, as the desktop's Updates & logs: whether a newer version is out, what it
 * brings, and Update, which downloads it here and hands it to Android to install (Updater). It
 * asks GitHub when the page opens; everything works with a TV's remote.
 */
@Composable
fun UpdatesGroup(updater: Updater = Updater.get(LocalContext.current)) {
    val state by updater.state.collectAsState()
    val context = LocalContext.current
    val fireTv = remember { context.packageManager.hasSystemFeature("amazon.hardware.fire_tv") }
    LaunchedEffect(Unit) { updater.checkSoon() }

    // Back from Android's setting for installing apps (the window has the focus again): on with the update
    val windowFocused = LocalWindowInfo.current.isWindowFocused
    LaunchedEffect(windowFocused) { if (windowFocused) updater.resume() }

    // The remote's place: when the button that had it goes (Update turns into the download's
    // progress), the next state's main button takes it, so the remote is never lost on the page
    val main = remember { FocusRequester() }
    var remoteOn by remember { mutableStateOf<KClass<*>?>(null) }
    val kind: KClass<*> = state::class
    LaunchedEffect(kind) {
        if (remoteOn != null && remoteOn != kind) runCatching { main.requestFocus() }
    }
    fun mainButton(): Modifier = Modifier.focusRequester(main).onFocusChanged { f ->
        if (f.isFocused) remoteOn = kind
        // Moved on to something else on the page (not taken away by a new state)
        else if (remoteOn == kind && updater.state.value::class == kind) remoteOn = null
    }
    val small = PaddingValues(horizontal = 14.dp, vertical = 8.dp)

    Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
        SectionTitle("Updates")
        CtCard {
            when (val s = state) {
                is UpdateState.Idle, is UpdateState.Checking -> {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Line("ControlTogether ${updater.version}", "Looking for a newer version…", Modifier.weight(1f))
                        CircularProgressIndicator(Modifier.size(20.dp), color = Ct.focus, strokeWidth = 2.dp, trackColor = Ct.raised)
                    }
                }

                is UpdateState.UpToDate -> {
                    Line(
                        "Up to date",
                        "You have the newest version, ${updater.version}." +
                            if (s.elsewhere.isNotEmpty()) " Version ${s.elsewhere} is out for computers; the app for Android follows with a later version." else "",
                    )
                    ButtonRow(Modifier.padding(top = 10.dp)) {
                        CtButton("Check now", primary = false, onClick = { updater.check() }, padding = small, modifier = mainButton())
                    }
                }

                is UpdateState.Available -> {
                    val r = s.release
                    Line(
                        "Version ${r.version} is out",
                        if (!updater.canUpdate)
                            "This copy is a test build, signed with a key of its own, so Android cannot put the update over it. " +
                                "Uninstall ControlTogether once and install ${r.version} from github.com/Crypto90/ControlTogether/releases: " +
                                "from then on it updates itself."
                        else if (s.downloaded) "You have ${updater.version}. It is downloaded: Android asks you to confirm the install."
                        else "You have ${updater.version}. Update downloads it here (${mb(r.size)}), then Android asks you to confirm the install.",
                    )
                    Changes(r)
                    if (updater.canUpdate) ButtonRow(Modifier.padding(top = 12.dp)) {
                        CtButton(if (s.downloaded) "Install" else "Update", onClick = { updater.update(r) }, modifier = mainButton())
                    }
                }

                is UpdateState.Downloading -> {
                    Line("Downloading version ${s.release.version}…", "${mb(s.done)} of ${mb(s.total)}")
                    Bar(if (s.total > 0) s.done.toFloat() / s.total else 0f)
                    ButtonRow(Modifier.padding(top = 12.dp)) {
                        CtButton("Stop", primary = false, onClick = { updater.cancel() }, padding = small, modifier = mainButton())
                    }
                }

                is UpdateState.NeedsPermission -> {
                    Line(
                        "Allow ControlTogether to install its update",
                        "Android asks for this once. In the setting that opens, switch on Allow from this source for " +
                            "ControlTogether, then come back: the update goes on by itself." +
                            if (fireTv) " On a Fire TV it is under Settings › My Fire TV › Developer options › Install unknown apps." else "",
                    )
                    ButtonRow(Modifier.padding(top = 12.dp)) {
                        CtButton("Open the setting", onClick = { updater.openInstallSetting(context) }, modifier = mainButton())
                    }
                }

                is UpdateState.Installing -> {
                    Line(
                        "Installing version ${s.release.version}",
                        "Confirm it on Android's screen. Android closes the app to update it: open ControlTogether again afterwards.",
                    )
                    ButtonRow(Modifier.padding(top = 12.dp)) {
                        // In case Android's screen did not come up, or was put away
                        CtButton("Ask again", primary = false, onClick = { updater.update(s.release) }, padding = small, modifier = mainButton())
                    }
                }

                is UpdateState.Failed -> {
                    Line(if (s.release == null) "Could not look for updates" else "The update did not work", s.why, color = Ct.bad)
                    ButtonRow(Modifier.padding(top = 12.dp)) {
                        CtButton("Try again", onClick = { val r = s.release; if (r != null) updater.update(r) else updater.check() }, modifier = mainButton())
                    }
                }
            }

            // As the desktop's Settings › Updates & logs › Check for updates
            var automatic by remember { mutableStateOf(updater.automatic) }
            Row(Modifier.fillMaxWidth().padding(top = 18.dp), verticalAlignment = Alignment.CenterVertically) {
                Line(
                    "Check for updates",
                    "Asks GitHub once a day, when the app starts, whether a newer version is out. Nothing is downloaded by itself.",
                    Modifier.weight(1f).padding(end = 12.dp),
                )
                Switch(
                    checked = automatic,
                    onCheckedChange = { automatic = it; updater.automatic = it },
                    colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                )
            }
            // Support the project, Community (SettingsMore.kt)
            HelpRows()
        }
    }
}

/** A clear title and the line that explains it, as the other settings' options. */
@Composable
private fun Line(title: String, text: String, modifier: Modifier = Modifier, color: Color = Color.Unspecified) {
    Column(modifier.padding(vertical = 4.dp)) {
        Text(title, style = MaterialTheme.typography.titleSmall)
        Text(text, style = MaterialTheme.typography.bodySmall, color = color, modifier = Modifier.padding(top = 2.dp))
    }
}

/** The download's progress, in the app's gradient. */
@Composable
private fun Bar(fraction: Float) {
    Spacer(Modifier.height(10.dp))
    Box(Modifier.fillMaxWidth().height(8.dp).clip(RoundedCornerShape(999.dp)).background(Ct.raised)) {
        Box(
            Modifier.fillMaxWidth(fraction.coerceIn(0f, 1f)).height(8.dp).clip(RoundedCornerShape(999.dp)).background(Ct.buttonGradient),
        )
    }
}

/** What the release brings: its first changes, all of them on request. */
@Composable
private fun Changes(release: AppRelease) {
    val changes = release.changes
    if (changes.isEmpty()) return
    var all by remember(release.version) { mutableStateOf(false) }
    Column(
        Modifier.fillMaxWidth().padding(top = 12.dp)
            .clip(RoundedCornerShape(14.dp)).background(Ct.field).border(1.dp, Ct.line, RoundedCornerShape(14.dp))
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Text("WHAT'S NEW", style = MaterialTheme.typography.labelMedium, color = Ct.heading)
        (if (all) changes else changes.take(FIRST)).forEach { Change(it, all) }
        if (changes.size > FIRST) {
            CtButton(
                if (all) "Only the first ones" else "All ${changes.size} changes",
                primary = false,
                onClick = { all = !all },
                padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp),
            )
        }
    }
}

private const val FIRST = 3

@Composable
private fun Change(change: ReleaseChange, whole: Boolean) {
    Column {
        if (change.title.isNotEmpty() || change.isNew) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (change.isNew) {
                    Pill("NEW", Ct.focus)
                    Spacer(Modifier.width(8.dp))
                }
                Text(noteLine(change.title), style = MaterialTheme.typography.titleSmall, modifier = Modifier.weight(1f, fill = false))
            }
        }
        if (change.text.isNotEmpty()) {
            Text(
                noteLine(change.text),
                style = MaterialTheme.typography.bodySmall,
                maxLines = if (whole) Int.MAX_VALUE else 3,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(top = 2.dp),
            )
        }
    }
}

/**
 * A line of the notes for showing: **bold** and `code` as such, a [link](…) as its words. Nothing
 * else of Markdown, on purpose, as the desktop's (appupdate::InlineHtml): it comes from the internet
 * and is shown, not followed.
 */
private fun noteLine(text: String): AnnotatedString {
    val plain = text.replace(Regex("\\[([^\\]]+)]\\([^)]*\\)"), "\$1")
    val bold = SpanStyle(fontWeight = FontWeight.Bold, color = Ct.text)
    val code = SpanStyle(fontFamily = FontFamily.Monospace, color = Ct.headingSoft)
    return buildAnnotatedString {
        var boldFrom = -1
        var codeFrom = -1
        var i = 0
        while (i < plain.length) {
            val c = plain[i]
            if (c == '`') {
                if (codeFrom >= 0) { addStyle(code, codeFrom, length); codeFrom = -1 } else { codeFrom = length }
            } else if (codeFrom < 0 && c == '*' && i + 1 < plain.length && plain[i + 1] == '*') {
                if (boldFrom >= 0) { addStyle(bold, boldFrom, length); boldFrom = -1 } else { boldFrom = length }
                i++
            } else {
                append(c)
            }
            i++
        }
        // Whatever was left open ends with the line
        if (codeFrom >= 0) addStyle(code, codeFrom, length)
        if (boldFrom >= 0) addStyle(bold, boldFrom, length)
    }
}

private fun mb(bytes: Long): String = String.format(Locale.US, "%.1f MB", bytes / 1_048_576.0)
