// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.offset
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp

/** A card of the app: a slightly lighter panel with a fine edge. */
@Composable
fun CtCard(modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    Column(
        modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(18.dp))
            .background(Ct.card)
            .border(1.dp, Ct.line, RoundedCornerShape(18.dp))
            .padding(18.dp),
        content = content,
    )
}

/**
 * A button as the app's: the gradient one starts something, the quiet one is the rest. On a TV the
 * focused one glows in the app's focus colour, so it is clear where the remote is.
 */
@Composable
fun CtButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    primary: Boolean = true,
    enabled: Boolean = true,
    padding: PaddingValues = PaddingValues(horizontal = 20.dp, vertical = 12.dp),
    /** The desktop's icon before the words (CtIcon, gui/res/ui), and one after them (forward: the arrow of Host… and Join…). */
    icon: String? = null,
    trailingIcon: String? = null,
) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(999.dp)
    val fill: Brush = when {
        !enabled -> SolidColor(Ct.raised)
        primary -> Ct.buttonGradient
        else -> SolidColor(if (focused) Ct.raised else Ct.cardHigh)
    }
    Box(
        modifier
            .remoteReturn()
            // The emulator check follows the remote by the buttons' words
            .then(if (RemoteTest.noKeyboard) Modifier.onFocusChanged { if (it.isFocused) note("on $text") } else Modifier)
            .clip(shape)
            .background(fill)
            .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else if (primary) Color.Transparent else Ct.lineStrong, shape)
            .clickable(interactionSource = interaction, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(padding),
        contentAlignment = Alignment.Center,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            if (icon != null) {
                CtIcon(icon, Modifier.size(17.dp), color = if (enabled) Color.White else Ct.textDim)
                Spacer(Modifier.size(9.dp))
            }
            Text(
                text,
                style = MaterialTheme.typography.labelLarge,
                color = if (enabled) Color.White else Ct.textDim,
                maxLines = 1,
                softWrap = false,
            )
            if (trailingIcon != null) {
                Spacer(Modifier.size(9.dp))
                CtIcon(trailingIcon, Modifier.size(16.dp), color = if (enabled) Color.White else Ct.textDim)
            }
        }
    }
}

/**
 * One of the desktop's line icons (gui/res/ui, made into UiIcons.kt by art/ui-icons.py), drawn as
 * the desktop draws them: a round 2 px line in a 24 x 24 box, or filled.
 */
@Composable
fun CtIcon(name: String, modifier: Modifier = Modifier, color: Color = Color.White) {
    val shapes = remember(name) {
        UI_ICONS[name].orEmpty().map { androidx.compose.ui.graphics.vector.PathParser().parsePathString(it.path).toPath() to it.line }
    }
    androidx.compose.foundation.Canvas(modifier) {
        val k = size.minDimension / 24f
        translate((size.width - 24f * k) / 2f, (size.height - 24f * k) / 2f) {
            withTransform({ scale(k, k, androidx.compose.ui.geometry.Offset.Zero) }) {
                shapes.forEach { (path, line) ->
                    if (line > 0f) drawPath(path, color, style = androidx.compose.ui.graphics.drawscope.Stroke(
                        width = line, cap = androidx.compose.ui.graphics.StrokeCap.Round, join = androidx.compose.ui.graphics.StrokeJoin.Round))
                    else drawPath(path, color)
                }
            }
        }
    }
}

/**
 * A button that is only an icon, as the desktop's header (Friends, Settings): its words for screen
 * readers; on a TV the focused one has the app's focus ring. `badge`: what is new on it.
 */
@Composable
fun CtIconButton(icon: String, label: String, onClick: () -> Unit, modifier: Modifier = Modifier, badge: Int = 0, size: androidx.compose.ui.unit.Dp = 46.dp) {
    val interaction = remember { MutableInteractionSource() }
    val focused by interaction.collectIsFocusedAsState()
    val shape = RoundedCornerShape(14.dp)
    Box(modifier) {
        Box(
            Modifier
                .remoteReturn()
                .then(if (RemoteTest.noKeyboard) Modifier.onFocusChanged { if (it.isFocused) note("on $label") } else Modifier)
                .size(size)
                .clip(shape)
                .background(if (focused) Ct.raised else Color.White.copy(alpha = 0.05f))
                .border(if (focused) 2.dp else 1.dp, if (focused) Ct.focus else Color.White.copy(alpha = 0.09f), shape)
                .clickable(interactionSource = interaction, indication = null, role = Role.Button, onClickLabel = label, onClick = onClick)
                .semantics { contentDescription = label },
            contentAlignment = Alignment.Center,
        ) {
            CtIcon(icon, Modifier.size(size * 0.46f))
        }
        if (badge > 0)
            Text(if (badge > 99) "99+" else "$badge", style = MaterialTheme.typography.labelMedium, color = Color.White,
                modifier = Modifier.align(Alignment.TopEnd).offset(x = 6.dp, y = (-6).dp).clip(RoundedCornerShape(999.dp))
                    .background(Ct.brandTo).padding(horizontal = 6.dp, vertical = 1.dp))
    }
}

/** Buttons side by side; the ones that do not fit go on to the next line (a narrow phone). */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
fun ButtonRow(modifier: Modifier = Modifier, spacing: androidx.compose.ui.unit.Dp = 8.dp, content: @Composable () -> Unit) {
    androidx.compose.foundation.layout.FlowRow(
        modifier,
        horizontalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(spacing),
        verticalArrangement = androidx.compose.foundation.layout.Arrangement.spacedBy(spacing),
    ) { content() }
}

/** A small label in a pill: what a room lets you do, a count. */
@Composable
fun Pill(text: String, color: Color = Ct.headingSoft, modifier: Modifier = Modifier) {
    Box(
        modifier
            .clip(RoundedCornerShape(999.dp))
            .background(color.copy(alpha = 0.14f))
            .padding(horizontal = 10.dp, vertical = 4.dp),
    ) {
        Text(text, style = MaterialTheme.typography.labelMedium, color = color, fontWeight = FontWeight.Bold)
    }
}

@Composable
fun SectionTitle(text: String, modifier: Modifier = Modifier, trailing: (@Composable () -> Unit)? = null) {
    Row(modifier.fillMaxWidth().padding(top = 8.dp, bottom = 10.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(text.uppercase(), style = MaterialTheme.typography.labelMedium, color = Ct.heading, modifier = Modifier.weight(1f))
        trailing?.invoke()
    }
}
