// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.view.InputEvent
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.PadCapture
import net.gamernova.controltogether.PadMap
import net.gamernova.controltogether.PlaySettings

/**
 * Controllers › Teach a controller its buttons, as the desktop's: "Press a button on the controller"
 * picks the controller (or, for Reset…, gives it back the buttons it came with), then the dialog
 * shows each PlayStation button with the controller's one or two that do it; tapping one waits for
 * the button on the controller. Drawn over everything by MainActivity, which hands every
 * controller event to PadCapture first while it is open.
 */
object TeachPad {
    sealed class Step {
        data class Waiting(val reset: Boolean) : Step()
        data class Told(val title: String, val text: String) : Step()
        data class Teaching(val id: String, val name: String) : Step()
    }

    var step by mutableStateOf<Step?>(null)

    fun start(reset: Boolean) {
        step = Step.Waiting(reset)
    }
}

@Composable
fun TeachPadOverlay() {
    when (val s = TeachPad.step) {
        is TeachPad.Step.Waiting -> Waiting(s.reset)
        is TeachPad.Step.Told -> Card(s.title, s.text, kicker = "", busy = false, button = "OK") { TeachPad.step = null }
        is TeachPad.Step.Teaching -> Teaching(s.id, s.name)
        null -> {}
    }
}

/** Press a button on the controller: which one is taught (or reset). */
@Composable
private fun Waiting(reset: Boolean) {
    BackHandler { TeachPad.step = null }
    DisposableEffect(reset) {
        PadCapture.listener = listener@{ e: InputEvent ->
            val device = e.device ?: return@listener false
            if (!PadCapture.isPad(device)) return@listener false // a remote's Back cancels, as the button does
            PadCapture.sourceOf(e, whole = false) ?: return@listener true
            val id = PadMap.idOf(device)
            TeachPad.step = if (!reset) TeachPad.Step.Teaching(id, device.name ?: "")
            else if (PlaySettings.mapping(id).isEmpty())
                TeachPad.Step.Told("Nothing to reset", "This controller was never taught here: it has the buttons it came with.")
            else {
                PlaySettings.setMapping(id, "")
                TeachPad.Step.Told("Its buttons are back", "The controller has the buttons it came with again.")
            }
            true
        }
        onDispose { PadCapture.listener = null }
    }
    Card(
        "Press a button on the controller",
        if (reset) "Any button on the controller that should get back the buttons it came with."
        else "Any button on the controller you want to teach. Then you show it which button is which.",
        kicker = "", busy = true, button = "Cancel",
    ) { TeachPad.step = null }
}

/** The dialog: the controller's buttons for each PlayStation one, the sticks and L2 / R2 with the switch. */
@Composable
private fun Teaching(id: String, name: String) {
    val start = remember(id) { PadMap.read(PlaySettings.mapping(id)) }
    var sticks by remember(id) { mutableStateOf(start?.sticks ?: false) }
    val sources = remember(id) {
        mutableStateMapOf<Int, List<String>>().also { m -> m.putAll(start?.sources ?: PadMap.standard()) }
    }
    /** The slot waiting for a button: target, and 0 the first or 1 the second. */
    var asking by remember(id) { mutableStateOf<Pair<Int, Int>?>(null) }
    BackHandler { if (asking != null) asking = null else TeachPad.step = null }
    DisposableEffect(id) {
        PadCapture.listener = listener@{ e: InputEvent ->
            val (target, which) = asking ?: return@listener false // the controller moves around the dialog meanwhile
            val device = e.device ?: return@listener false
            if (!PadCapture.isPad(device) || PadMap.idOf(device) != id) return@listener false
            val src = PadCapture.sourceOf(e, whole = target in PadMap.LX..PadMap.RY) ?: return@listener true
            val list = sources[target].orEmpty().toMutableList()
            if (which == 0) { if (list.isEmpty()) list.add(src) else list[0] = src } else { if (list.size < 2) list.add(src) else list[1] = src }
            sources[target] = list.distinct()
            asking = null
            true
        }
        onDispose { PadCapture.listener = null }
    }
    val controller = name.ifBlank { "controller" }
    Box(
        Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Ct.ground, Ct.field))).statusBarsPadding().navigationBarsPadding(),
        contentAlignment = Alignment.TopCenter,
    ) {
        LazyVerticalGrid(
            columns = GridCells.Adaptive(260.dp),
            modifier = Modifier.widthIn(max = 980.dp).fillMaxSize(),
            contentPadding = PaddingValues(start = 20.dp, end = 20.dp, top = 18.dp, bottom = 28.dp),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            item(span = { GridItemSpan(maxLineSpan) }) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text("Teach a controller its buttons", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.ExtraBold)
                        if (name.isNotBlank()) Text(name, style = MaterialTheme.typography.bodyMedium)
                    }
                    ButtonRow(spacing = 6.dp) {
                        CtButton("Cancel", primary = false, onClick = { TeachPad.step = null }, padding = PaddingValues(horizontal = 14.dp, vertical = 9.dp))
                        CtButton("Save the buttons", onClick = {
                            val keep = PadMap.targets(sticks).associateWith { sources[it].orEmpty() }.filterValues { it.isNotEmpty() }
                            PlaySettings.setMapping(id, PadMap(sticks, keep).text())
                            TeachPad.step = null
                        }, padding = PaddingValues(horizontal = 16.dp, vertical = 9.dp))
                    }
                }
            }
            item(span = { GridItemSpan(maxLineSpan) }) {
                Column {
                    SectionTitle("Controller")
                    CtCard {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Column(Modifier.weight(1f).padding(end = 12.dp)) {
                                Text("Also the sticks and L2 / R2", style = MaterialTheme.typography.titleSmall)
                                Text("Teaches the sticks and the analogue triggers as well.", style = MaterialTheme.typography.bodySmall)
                            }
                            Switch(
                                checked = sticks, onCheckedChange = { sticks = it },
                                colors = SwitchDefaults.colors(checkedTrackColor = Ct.brandFrom, checkedThumbColor = Color.White, uncheckedTrackColor = Ct.raised),
                            )
                        }
                    }
                }
            }
            item(span = { GridItemSpan(maxLineSpan) }) {
                Column {
                    SectionTitle("Buttons")
                    Text("Tap a button, then press the one on your controller that should do it. A second one is optional. Save at the top right.",
                        style = MaterialTheme.typography.bodySmall)
                }
            }
            items(PadMap.targets(sticks)) { t ->
                val list = sources[t].orEmpty()
                Column(
                    Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(Ct.card).border(1.dp, Ct.line, RoundedCornerShape(14.dp))
                        .padding(horizontal = 14.dp, vertical = 10.dp),
                ) {
                    Text(PadMap.names[t], style = MaterialTheme.typography.titleSmall)
                    ButtonRow(Modifier.padding(top = 6.dp), spacing = 6.dp) {
                        CtButton(list.getOrNull(0)?.let { PadCapture.shown(it) } ?: "Not set", primary = false,
                            onClick = { asking = t to 0 }, padding = PaddingValues(horizontal = 12.dp, vertical = 7.dp))
                        CtButton(list.getOrNull(1)?.let { PadCapture.shown(it) } ?: "Add", primary = false,
                            onClick = { asking = t to 1 }, padding = PaddingValues(horizontal = 12.dp, vertical = 7.dp))
                    }
                }
            }
        }
        asking?.let { (t, which) ->
            val buttonName = PadMap.names[t]
            val set = sources[t].orEmpty().getOrNull(which) != null
            Card(
                if (which == 0) "Press the button for $buttonName" else "Press a second button for $buttonName",
                "Press the button on your $controller that should be $buttonName, or cancel.",
                kicker = "Controller buttons", busy = true, button = "Cancel",
                // A phone has no Delete key for it: clearing the slot is a button here
                extra = if (set) "Clear" to {
                    sources[t] = sources[t].orEmpty().filterIndexed { i, _ -> i != which }
                    asking = null
                } else null,
            ) { asking = null }
        }
    }
}

/** A box over everything in the look of the others: what to do, waiting for a button, its buttons. */
@Composable
private fun Card(title: String, text: String, kicker: String, busy: Boolean, button: String, extra: Pair<String, () -> Unit>? = null, onButton: () -> Unit) {
    Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.6f)), contentAlignment = Alignment.Center) {
        Column(
            Modifier.widthIn(max = 460.dp).padding(20.dp).clip(RoundedCornerShape(22.dp)).background(Ct.card)
                .border(1.dp, Ct.lineStrong, RoundedCornerShape(22.dp)).padding(22.dp),
        ) {
            if (kicker.isNotEmpty()) Text(kicker.uppercase(), style = MaterialTheme.typography.labelMedium, color = Ct.headingSoft)
            Text(title, style = MaterialTheme.typography.headlineSmall, modifier = Modifier.padding(top = 2.dp))
            Text(text, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 6.dp))
            if (busy) Row(Modifier.padding(top = 14.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                CircularProgressIndicator(color = Ct.focus, strokeWidth = 2.dp, modifier = Modifier.padding(2.dp))
                Text("Waiting for a button…", style = MaterialTheme.typography.bodySmall, color = Ct.textDim)
            }
            ButtonRow(Modifier.padding(top = 16.dp)) {
                CtButton(button, primary = !busy, onClick = onButton, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp))
                extra?.let { (label, act) -> CtButton(label, primary = false, onClick = act, padding = PaddingValues(horizontal = 16.dp, vertical = 10.dp)) }
            }
        }
    }
}
