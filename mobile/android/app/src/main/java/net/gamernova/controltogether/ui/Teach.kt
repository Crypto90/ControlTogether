// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.os.SystemClock
import android.view.InputDevice
import androidx.activity.compose.BackHandler
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import net.gamernova.controltogether.Native
import net.gamernova.controltogether.Pads

/** The PlayStation buttons, asked for in turn, named as the desktop app's Teach dialog names them. */
private val TEACH_BUTTONS = listOf(
    Native.CROSS to "Cross", Native.CIRCLE to "Circle", Native.SQUARE to "Square", Native.TRIANGLE to "Triangle",
    Native.L1 to "L1", Native.R1 to "R1", Pads.TARGET_L2 to "L2", Pads.TARGET_R2 to "R2", Native.L3 to "L3", Native.R3 to "R3",
    Native.UP to "D-pad up", Native.DOWN to "D-pad down", Native.LEFT to "D-pad left", Native.RIGHT to "D-pad right",
    Native.OPTIONS to "Options", Native.SHARE to "Create / Share", Native.PS to "PS button", Native.TOUCHPAD to "Touchpad",
)

/** The desktop's colour for "Waiting for a button…". */
private val Waiting = Color(0xFFFBD98C)

/**
 * Teaching a controller its buttons, as the desktop app's (ControllerMappingDialog.qml): the page
 * asks for each PlayStation button in turn and the controller's button pressed for it does it from
 * then on; Skip keeps the one it has; a tap on a button below asks for that one again. "Save the
 * buttons" keeps it for this model of controller, Cancel (or Back) leaves it as it was. With more
 * than one controller connected and none in use yet, the first button pressed picks the controller.
 *
 * While it is open every key and axis of the controllers comes here as it is (Pads.onRaw), before
 * any mapping; nothing of it goes anywhere else.
 */
@Composable
fun TeachScreen(pads: Pads, onClose: () -> Unit) {
    BackHandler { onClose() }
    val teaching = remember { Teaching(pads, pads.teachDevice()) }
    DisposableEffect(pads) {
        pads.onRaw = { device, source, down -> teaching.raw(device, source, down) }
        onDispose { pads.onRaw = null }
    }
    val device = teaching.device
    val padName = device?.name?.takeIf { it.isNotBlank() } ?: "controller"
    val step = teaching.step
    Column(
        Modifier
            .fillMaxSize()
            .background(Brush.verticalGradient(listOf(Ct.ground, Ct.field)))
            .statusBarsPadding()
            .navigationBarsPadding()
            .verticalScroll(rememberScrollState()),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(start = 20.dp, end = 20.dp, top = 18.dp)) {
            Text("Teach a controller its buttons", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.ExtraBold)
            Text(device?.name ?: "Which controller: press one of its buttons.", style = MaterialTheme.typography.bodyMedium)
            ButtonRow(Modifier.padding(top = 12.dp)) {
                CtButton("Save the buttons", enabled = teaching.altered, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp), onClick = {
                    teaching.save()
                    onClose()
                })
                CtButton("Cancel", primary = false, padding = PaddingValues(horizontal = 18.dp, vertical = 10.dp), onClick = onClose)
            }
        }

        // What is asked now
        Box(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
            CtCard {
                Text("CONTROLLER BUTTONS", style = MaterialTheme.typography.labelMedium, color = Ct.heading)
                val (title, text) = when {
                    device == null -> "Press a button on the controller" to
                        "Any button on the controller you want to teach. Then you show it which button is which."
                    step < TEACH_BUTTONS.size -> TEACH_BUTTONS[step].second.let { name ->
                        "Press the button for $name" to "Press the button on your $padName that should be $name. Skip keeps the one it has."
                    }
                    else -> "That was the last button" to "Save the buttons, or tap one below to teach it again."
                }
                Text(title, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.ExtraBold, modifier = Modifier.padding(top = 6.dp))
                Text(text, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.padding(top = 4.dp))
                if (device == null || step < TEACH_BUTTONS.size) {
                    Row(Modifier.padding(top = 12.dp), verticalAlignment = Alignment.CenterVertically) {
                        val pulse = rememberInfiniteTransition(label = "waiting")
                        val glow by pulse.animateFloat(1f, 0.25f, infiniteRepeatable(tween(650), RepeatMode.Reverse), label = "dot")
                        Box(Modifier.size(8.dp).alpha(glow).clip(CircleShape).background(Ct.wait))
                        Text(
                            "Waiting for a button…",
                            style = MaterialTheme.typography.labelLarge, color = Waiting, fontWeight = FontWeight.Bold,
                            modifier = Modifier.padding(start = 9.dp),
                        )
                    }
                }
                if (device != null && step < TEACH_BUTTONS.size) {
                    ButtonRow(Modifier.padding(top = 12.dp)) {
                        CtButton("Skip", primary = false, padding = PaddingValues(horizontal = 14.dp, vertical = 8.dp), onClick = { teaching.skip() })
                    }
                }
            }
        }

        // Every button and the controller's button that does it now
        if (device != null) {
            Column(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 20.dp)) {
                SectionTitle("Buttons")
                Text(
                    "Tap a button, then press the one on your controller that should do it. Save at the top.",
                    style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(bottom = 12.dp),
                )
                BoxWithConstraints(Modifier.fillMaxWidth()) {
                    val columns = if (maxWidth >= 560.dp) 2 else 1
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        TEACH_BUTTONS.indices.chunked(columns).forEach { row ->
                            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                                row.forEach { i ->
                                    ButtonTile(
                                        name = TEACH_BUTTONS[i].second,
                                        source = teaching.sourceOf(TEACH_BUTTONS[i].first),
                                        asked = i == step,
                                        onClick = { teaching.ask(i) },
                                        modifier = Modifier.weight(1f),
                                    )
                                }
                                repeat(columns - row.size) { Spacer(Modifier.weight(1f)) }
                            }
                        }
                    }
                }
            }
        }
        Spacer(Modifier.height(18.dp))
    }
}

/** One PlayStation button: its name, and the controller's button that does it ("Not set": none). */
@Composable
private fun ButtonTile(name: String, source: Int?, asked: Boolean, onClick: () -> Unit, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(12.dp)
    Row(
        modifier
            .clip(shape)
            .background(if (asked) Ct.raised else Color.White.copy(alpha = 0.03f))
            .border(if (asked) 2.dp else 1.dp, if (asked) Ct.focus else Ct.line, shape)
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null, role = Role.Button, onClick = onClick)
            .padding(start = 14.dp, end = 8.dp, top = 8.dp, bottom = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            name, style = MaterialTheme.typography.titleSmall, fontWeight = FontWeight.Bold,
            maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f),
        )
        val chip = RoundedCornerShape(10.dp)
        Box(
            Modifier
                .widthIn(min = 76.dp)
                .clip(chip)
                .background(if (source != null) Ct.field else Color.Transparent)
                .border(1.dp, Color.White.copy(alpha = if (source != null) 0.14f else 0.09f), chip)
                .padding(horizontal = 10.dp, vertical = 7.dp),
            contentAlignment = Alignment.Center,
        ) {
            Text(
                source?.let { Pads.sourceName(it) } ?: "Not set",
                style = MaterialTheme.typography.labelLarge,
                fontWeight = if (source != null) FontWeight.ExtraBold else FontWeight.Bold,
                color = if (source != null) Ct.text else Ct.textDim,
                maxLines = 1, overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

/**
 * The teaching under way: the controller, what was changed (its key or axis to what it does, 0
 * nothing), and which button is asked for. Main thread.
 */
private class Teaching(private val pads: Pads, first: InputDevice?) {
    var device by mutableStateOf<InputDevice?>(null)
        private set
    var step by mutableIntStateOf(0)
        private set
    var altered by mutableStateOf(false)
        private set
    private val table = mutableStateMapOf<Int, Int>()
    private var known: List<Int> = emptyList()
    /** The keys and axes held now: one press is one answer. */
    private val held = HashSet<Int>()
    /** A moment after the page opened and after each answer, nothing counts (a press still going through). */
    private var settleUntil = SystemClock.uptimeMillis() + 300
    /** The last answer (the button, then the key or axis) and when it came. */
    private var lastTarget = 0
    private var lastSource = 0
    private var lastAt = 0L

    init {
        first?.let { choose(it) }
    }

    private fun choose(d: InputDevice) {
        device = d
        table.clear()
        table.putAll(pads.teachTable(d))
        known = pads.knownSources(d)
        step = 0
        altered = false
    }

    /** What a key or axis does on the page now: as changed here, else as it was. */
    private fun does(source: Int): Int {
        val d = device ?: return 0
        return table[source] ?: pads.untaught(d, source) ?: 0
    }

    private fun sources(): List<Int> = (known + table.keys).distinct()

    /** The controller's key or axis that does a button now; null: none. */
    fun sourceOf(target: Int): Int? = sources().firstOrNull { does(it) and target != 0 }

    fun raw(d: InputDevice, source: Int, down: Boolean) {
        if (!down) {
            held.remove(source)
            return
        }
        if (!held.add(source)) return
        val now = SystemClock.uptimeMillis()
        val current = device
        if (current == null) {
            if (now < settleUntil) return
            // The first button picks the controller; the buttons come after it
            choose(d)
            lastTarget = 0
            lastAt = now
            settleUntil = now + 300
            return
        }
        if (d.id != current.id) return
        // What else comes while the answer is held belongs to it: a trigger that is a key and an
        // axis at once keeps its axis too (the axis says how far it is pressed)
        if (held.size > 1 && now - lastAt < 1500) {
            if (Pads.isAxis(source) && !Pads.isAxis(lastSource) && (lastTarget == Pads.TARGET_L2 || lastTarget == Pads.TARGET_R2))
                table[source] = lastTarget
            return
        }
        if (now < settleUntil || step >= TEACH_BUTTONS.size) return
        val target = TEACH_BUTTONS[step].first
        teach(target, source)
        lastTarget = target
        lastSource = source
        lastAt = now
        step++
        settleUntil = now + 250
    }

    /** The source does this button from now on, and only it; what did it before does nothing now. */
    private fun teach(target: Int, source: Int) {
        for (s in sources()) {
            if (s == source) continue
            val t = does(s)
            if (t and target != 0) table[s] = t and target.inv()
        }
        table[source] = target
        altered = true
    }

    fun skip() {
        if (step < TEACH_BUTTONS.size) step++
    }

    /** A tap on a button: it is the one asked for. */
    fun ask(index: Int) {
        step = index
        settleUntil = SystemClock.uptimeMillis() + 150
    }

    fun save() {
        val d = device ?: return
        pads.saveTeach(d, table.toMap())
    }
}
