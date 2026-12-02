// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.wrapContentSize
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChange
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.HidKeys
import kotlin.math.abs

/**
 * Remote desktop over the picture: the finger is the pointer (where it touches, the pointer is,
 * over the picture), a tap clicks, a long touch clicks with the right button, two fingers up and
 * down turn the wheel; a field below types on the computer.
 * `send(buttons, x, y, wheelY, keys)` with x, y 0..65535 over the picture.
 */
@Composable
fun DesktopLayer(ratio: Float, send: (Int, Int, Int, Int, ByteArray) -> Unit, onDone: () -> Unit) {
    var text by remember { mutableStateOf("") }
    var last by remember { mutableStateOf(0 to 0) }
    Box(Modifier.fillMaxSize()) {
        Box(
            Modifier.fillMaxSize().wrapContentSize(Alignment.Center).aspectRatio(ratio)
                .pointerInput(Unit) {
                    fun at(x: Float, y: Float): Pair<Int, Int> =
                        ((x / size.width).coerceIn(0f, 1f) * 65535).toInt() to ((y / size.height).coerceIn(0f, 1f) * 65535).toInt()
                    awaitEachGesture {
                        val down = awaitFirstDown()
                        val start = down.uptimeMillis
                        var p = at(down.position.x, down.position.y)
                        last = p
                        send(0, p.first, p.second, 0, ByteArray(0))
                        var moved = 0f
                        var twoFingers = false
                        var wheel = 0f
                        var end = start
                        while (true) {
                            val e = awaitPointerEvent()
                            end = e.changes.firstOrNull()?.uptimeMillis ?: end
                            val pressed = e.changes.filter { it.pressed }
                            if (pressed.isEmpty()) break
                            if (pressed.size >= 2) {
                                twoFingers = true
                                // Two fingers up and down: the wheel, a notch (120) each 40 pixels
                                wheel += pressed.map { it.positionChange().y }.average().toFloat()
                                val notches = (wheel / 40f).toInt()
                                if (notches != 0) {
                                    wheel -= notches * 40f
                                    send(0, p.first, p.second, -notches * 120, ByteArray(0))
                                }
                            } else {
                                val c = pressed.first()
                                moved += abs(c.positionChange().x) + abs(c.positionChange().y)
                                p = at(c.position.x, c.position.y)
                                last = p
                                send(0, p.first, p.second, 0, ByteArray(0))
                            }
                            e.changes.forEach { it.consume() }
                        }
                        if (!twoFingers && moved < 24f) {
                            // A tap: a click; a touch held half a second: the right button
                            val button = if (end - start > 500) 2 else 1
                            send(button, p.first, p.second, 0, ByteArray(0))
                            send(0, p.first, p.second, 0, ByteArray(0))
                        }
                    }
                },
        )
        Row(Modifier.align(Alignment.BottomCenter).padding(12.dp).widthIn(max = 640.dp), verticalAlignment = Alignment.CenterVertically) {
            OutlinedTextField(
                value = text, onValueChange = { text = it }, singleLine = true,
                placeholder = { Text("Type on the computer", color = Ct.textDim) },
                keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                keyboardActions = KeyboardActions(onSend = {
                    typeText(text + "\n", last, send)
                    text = ""
                }),
                colors = OutlinedTextFieldDefaults.colors(
                    focusedContainerColor = Ct.field.copy(alpha = 0.92f), unfocusedContainerColor = Ct.field.copy(alpha = 0.92f),
                    focusedTextColor = Ct.text, unfocusedTextColor = Ct.text, focusedBorderColor = Ct.focus, unfocusedBorderColor = Ct.lineStrong,
                ),
                textStyle = TextStyle(fontFamily = Jakarta, fontSize = 15.sp, color = Ct.text),
                modifier = Modifier.weight(1f),
            )
            CtButton("Done", primary = false, onClick = onDone, padding = PaddingValues(horizontal = 14.dp, vertical = 10.dp),
                modifier = Modifier.padding(start = 8.dp).background(Color.Transparent))
        }
    }
}

/** Typed text as key presses: each character down and up again, with Shift where it needs it. */
private fun typeText(text: String, at: Pair<Int, Int>, send: (Int, Int, Int, Int, ByteArray) -> Unit) {
    for (c in text) {
        val (usage, shift) = HidKeys.ofChar(c) ?: continue
        val keys = if (shift) byteArrayOf(0xE1.toByte(), usage.toByte()) else byteArrayOf(usage.toByte())
        send(0, at.first, at.second, 0, keys)
        send(0, at.first, at.second, 0, ByteArray(0))
    }
}
