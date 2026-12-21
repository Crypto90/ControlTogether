// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import android.content.Context
import android.content.Intent
import android.content.res.Configuration
import android.net.Uri
import androidx.compose.foundation.ScrollState
import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.focusable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.relocation.BringIntoViewRequester
import androidx.compose.foundation.relocation.bringIntoViewRequester
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.LocalTextStyle
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.TextFieldColors
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.foundation.clickable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.layout.boundsInRoot
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.layout.positionInRoot
import kotlinx.coroutines.launch
import androidx.compose.ui.semantics.disabled
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.input.InputMode
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalInputModeManager
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.input.VisualTransformation

/*
 * The TV remote (and a controller's d-pad) on the app's own screens.
 *
 * - Whatever opens over the screen (a page such as Settings, a question, a sheet, a menu) is a layer:
 *   the remote goes into it as it opens, stays in it, and when it closes goes back to where it was on
 *   the layer underneath (Modifier.remoteLayer).
 * - A text field the remote moves onto only lights up; OK opens the keyboard (CtTextField). A touch
 *   opens it at once, as always, and with a keyboard connected one just types.
 *
 * The remote's way is logged ("remote: …"): the emulator check in .github/workflows/mobile.yml reads it.
 */

internal fun note(text: String) = android.util.Log.i("ControlTogether", "remote: $text")

/** The emulator check (intent extra remote_test): the emulator's keyboard counts as none, as on a TV with its remote only. */
object RemoteTest {
    @Volatile var noKeyboard = false
}

/** No finger on the screen: the remote, a controller or a keyboard moves around (Compose's input mode). */
@Composable
fun remoteMoves(): Boolean = LocalInputModeManager.current.inputMode == InputMode.Keyboard

/** The layers open now, the screen first, the one on top last. */
private object RemoteLayers {
    val open = mutableStateListOf<RemoteLayer>()
    fun top(): RemoteLayer? = open.lastOrNull()
    /** Sending the remote to the top layer ourselves (enter below): the layers it passes let it through. */
    var redirecting = false
    /** The button the remote was on last (Modifier.remoteReturn): what opened a layer, for when it closes. */
    var lastFocused: FocusRequester? = null
    /** A layer just closed: the button that opened it, where the remote goes back to. */
    var returnTo: FocusRequester? = null
}

/**
 * How many layers are open over the screen now (a page, a question, a sheet, a menu), whether the
 * remote is in use or not: 0 when nothing is (the card after a good session waits for that).
 */
fun layersOverScreen(): Int = (RemoteLayers.open.size - 1).coerceAtLeast(0)

/**
 * A button the remote can come back to: a layer opened from it gives the remote back to it when it
 * closes (CtButton has it; on other buttons that open a layer, before their clickable).
 */
@Composable
fun Modifier.remoteReturn(): Modifier {
    val me = remember { FocusRequester() }
    DisposableEffect(me) { onDispose { if (RemoteLayers.lastFocused === me) RemoteLayers.lastFocused = null } }
    return this.focusRequester(me).onFocusChanged {
        if (it.isFocused) RemoteLayers.lastFocused = me
        else if (RemoteLayers.lastFocused === me) RemoteLayers.lastFocused = null
    }
}

@Stable
private class RemoteLayer(val name: String) {
    val requester = FocusRequester()
    /** The remote is somewhere in this layer. */
    var hasFocus = false
    /** The button that opened it. */
    var opener: FocusRequester? = null

    /** In at the first thing at the top. */
    fun enter() { runCatching { requester.requestFocus() } }

    /** Where the remote is in this layer, kept for when the layers over it close. */
    @OptIn(ExperimentalComposeUiApi::class)
    fun save() { runCatching { requester.saveFocusedChild() } }

    /** Back where it was when a layer opened over this one. */
    @OptIn(ExperimentalComposeUiApi::class)
    fun restore(): Boolean = runCatching { requester.restoreFocusedChild() }.getOrDefault(false)
}

/**
 * This is a layer over what is underneath (or the screen itself, under all of them): while it is
 * the one on top the remote goes in and does not leave it. On the element that fills the layer:
 * the scrim of a question, the page of Settings, the content of a dialog or menu.
 *
 * `active` false: drawn under something that is open over it (a note on the game picture under the
 * stream menu): not a layer until that closes, so that it does not take the remote from what is on
 * top (the layer opened last is the top one, whatever is drawn over it).
 */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
fun Modifier.remoteLayer(name: String, active: Boolean = true): Modifier {
    val layer = remember { RemoteLayer(name) }
    // Set aside (something opened over it), not closed: the remote does not go back to its opener then
    val stillActive by androidx.compose.runtime.rememberUpdatedState(active)
    DisposableEffect(layer, active) {
        if (!active) return@DisposableEffect onDispose { }
        layer.opener = RemoteLayers.lastFocused
        RemoteLayers.open.add(layer)
        onDispose {
            RemoteLayers.open.remove(layer)
            if (stillActive) RemoteLayers.returnTo = layer.opener
        }
    }
    val top by remember { derivedStateOf { RemoteLayers.top() === layer } }
    val moves = remoteMoves()
    LaunchedEffect(top, moves) {
        // One opened over this: where the remote was here, for when it closes again
        if (!top) { if (layer.hasFocus) layer.save(); return@LaunchedEffect }
        val opener = RemoteLayers.returnTo
        RemoteLayers.returnTo = null
        if (!moves) return@LaunchedEffect
        // On top (just opened, or the one over it closed) with the remote in use: the remote comes in,
        // back where it was, else at the top (unless the layer took it itself: Teach, Updates)
        withFrameNanos { } // laid out first
        if (layer.hasFocus) return@LaunchedEffect
        note("$name on top, the remote comes in")
        // Back on the button that opened the layer that closed, else where it was, else at the top (through the layers
        // around this one, which would send it to its top: the stream menu is inside the screen)
        RemoteLayers.redirecting = true
        val back = try {
            if (opener != null) runCatching { opener.requestFocus() }
            !layer.hasFocus && layer.restore()
        } finally { RemoteLayers.redirecting = false }
        withFrameNanos { }
        if (!layer.hasFocus) layer.enter()
        if (layer.hasFocus) note(if (opener != null || back) "back in $name" else "into $name")
        else note("$name has nothing the remote could go to yet")
    }
    return this
        .onFocusChanged { f ->
            if (f.hasFocus == layer.hasFocus) return@onFocusChanged
            layer.hasFocus = f.hasFocus
            if (f.hasFocus) note("in $name")
        }
        .focusRequester(layer.requester)
        .focusProperties {
            // Out only to a layer opening over this one
            exit = {
                layer.save()
                if (RemoteLayers.top() === layer) FocusRequester.Cancel.also { note("kept in $name") } else FocusRequester.Default
            }
            // In only while on top (the remote's first move on a screen with nothing focused could
            // land underneath): else on to the layer on top
            enter = enter@{
                val top = RemoteLayers.top()
                if (top == null || top === layer || RemoteLayers.redirecting) return@enter FocusRequester.Default
                note("not into $name: on to ${top.name} on top")
                if (!top.hasFocus) {
                    RemoteLayers.redirecting = true
                    try { top.enter() } finally { RemoteLayers.redirecting = false }
                }
                if (top.hasFocus) FocusRequester.Cancel else FocusRequester.Default
            }
        }
        .focusGroup()
}

/**
 * A menu's items as a layer (DropdownMenu { MenuLayer { … } }): inside the menu, so that it is one
 * only while the menu is open (a modifier given to DropdownMenu itself is made with the page and
 * would count as an open menu while it is closed).
 */
@Composable
fun MenuLayer(content: @Composable androidx.compose.foundation.layout.ColumnScope.() -> Unit) {
    androidx.compose.foundation.layout.Column(Modifier.remoteLayer("a menu"), content = content)
}

/**
 * Taps on a panel stay on it (they do not reach the dimmed backdrop under it, which closes it),
 * without the panel being something the remote can stop on, as an empty clickable would be.
 */
fun Modifier.keepTaps(): Modifier = this.pointerInput(Unit) { detectTapGestures { } }

/**
 * A dimmed backdrop that closes what is over it at a finger's tap beside it. Not a clickable: that
 * would be something the remote stops on, and its OK, pressed on a field or a button over it, would
 * close it too (Back closes it on a TV).
 */
@Composable
fun Modifier.tapToClose(onClose: () -> Unit): Modifier {
    val close by androidx.compose.runtime.rememberUpdatedState(onClose)
    return this.pointerInput(Unit) { detectTapGestures { close() } }
}

/**
 * A text field the remote moves onto waits for OK before the keyboard comes up (it is read-only
 * until then, which keeps Android's keyboard away). A touch, or a keyboard connected to the device,
 * types at once, and goes on typing until the field is left.
 */
@Composable
internal fun remoteWaiting(): Pair<Modifier, Boolean> {
    var typing by remember { mutableStateOf(false) }
    val config = LocalConfiguration.current
    val keyboard = !RemoteTest.noKeyboard && config.keyboard == Configuration.KEYBOARD_QWERTY &&
        config.hardKeyboardHidden == Configuration.HARDKEYBOARDHIDDEN_NO
    val waits = remoteMoves() && !keyboard && !typing
    val modifier = Modifier
        .onFocusChanged { f ->
            if (!f.isFocused) typing = false
            else if (waits) note("a text field waits for OK")
            // Focused by a finger, or with a keyboard there: it is being typed into until it is left (a controller's
            // or a keyboard's key pressed meanwhile, which puts the app into the remote's mode, keeps it typing)
            else typing = true
        }
        .onPreviewKeyEvent { e ->
            if (!waits || e.type != KeyEventType.KeyDown || e.key !in OK_KEYS) return@onPreviewKeyEvent false
            typing = true
            note("typing")
            true
        }
    return modifier to waits
}

private val OK_KEYS = setOf(Key.DirectionCenter, Key.Enter, Key.NumPadEnter, Key.ButtonA)

/** The app's text field: Material's outlined one, which the remote passes over (remoteWaiting). */
@Composable
fun CtTextField(
    value: String,
    onValueChange: (String) -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    readOnly: Boolean = false,
    textStyle: TextStyle = LocalTextStyle.current,
    label: @Composable (() -> Unit)? = null,
    placeholder: @Composable (() -> Unit)? = null,
    leadingIcon: @Composable (() -> Unit)? = null,
    trailingIcon: @Composable (() -> Unit)? = null,
    prefix: @Composable (() -> Unit)? = null,
    suffix: @Composable (() -> Unit)? = null,
    supportingText: @Composable (() -> Unit)? = null,
    isError: Boolean = false,
    visualTransformation: VisualTransformation = VisualTransformation.None,
    keyboardOptions: KeyboardOptions = KeyboardOptions.Default,
    keyboardActions: KeyboardActions = KeyboardActions.Default,
    singleLine: Boolean = false,
    maxLines: Int = if (singleLine) 1 else Int.MAX_VALUE,
    minLines: Int = 1,
    interactionSource: MutableInteractionSource? = null,
    shape: Shape = OutlinedTextFieldDefaults.shape,
    colors: TextFieldColors = OutlinedTextFieldDefaults.colors(),
) {
    val (waiting, waits) = remoteWaiting()
    OutlinedTextField(
        value = value, onValueChange = onValueChange, modifier = modifier.then(waiting), enabled = enabled,
        readOnly = readOnly || waits, textStyle = textStyle, label = label, placeholder = placeholder,
        leadingIcon = leadingIcon, trailingIcon = trailingIcon, prefix = prefix, suffix = suffix,
        supportingText = supportingText, isError = isError, visualTransformation = visualTransformation,
        keyboardOptions = keyboardOptions, keyboardActions = keyboardActions, singleLine = singleLine,
        maxLines = maxLines, minLines = minLines, interactionSource = interactionSource, shape = shape, colors = colors,
    )
}

/** The same with the text and its selection (the chat's field). */
@Composable
fun CtTextField(
    value: TextFieldValue,
    onValueChange: (TextFieldValue) -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    readOnly: Boolean = false,
    textStyle: TextStyle = LocalTextStyle.current,
    label: @Composable (() -> Unit)? = null,
    placeholder: @Composable (() -> Unit)? = null,
    leadingIcon: @Composable (() -> Unit)? = null,
    trailingIcon: @Composable (() -> Unit)? = null,
    prefix: @Composable (() -> Unit)? = null,
    suffix: @Composable (() -> Unit)? = null,
    supportingText: @Composable (() -> Unit)? = null,
    isError: Boolean = false,
    visualTransformation: VisualTransformation = VisualTransformation.None,
    keyboardOptions: KeyboardOptions = KeyboardOptions.Default,
    keyboardActions: KeyboardActions = KeyboardActions.Default,
    singleLine: Boolean = false,
    maxLines: Int = if (singleLine) 1 else Int.MAX_VALUE,
    minLines: Int = 1,
    interactionSource: MutableInteractionSource? = null,
    shape: Shape = OutlinedTextFieldDefaults.shape,
    colors: TextFieldColors = OutlinedTextFieldDefaults.colors(),
) {
    val (waiting, waits) = remoteWaiting()
    OutlinedTextField(
        value = value, onValueChange = onValueChange, modifier = modifier.then(waiting), enabled = enabled,
        readOnly = readOnly || waits, textStyle = textStyle, label = label, placeholder = placeholder,
        leadingIcon = leadingIcon, trailingIcon = trailingIcon, prefix = prefix, suffix = suffix,
        supportingText = supportingText, isError = isError, visualTransformation = visualTransformation,
        keyboardOptions = keyboardOptions, keyboardActions = keyboardActions, singleLine = singleLine,
        maxLines = maxLines, minLines = minLines, interactionSource = interactionSource, shape = shape, colors = colors,
    )
}

/**
 * A box that scrolls itself with nothing in it the remote could stop on (the log, a row of names):
 * put before its verticalScroll (`down`) and horizontalScroll (`across`). The box is a stop of its
 * own, Up and Down (Left and Right) scroll it a step; at an edge, or the way it does not scroll, the
 * key goes on, so the remote can leave it. The caller shows the focus (`interaction`) as its frame allows.
 */
@Composable
fun Modifier.remoteScroll(
    down: ScrollState?, across: ScrollState? = null, interaction: MutableInteractionSource? = null, enabled: Boolean = true,
): Modifier {
    val scope = rememberCoroutineScope()
    val box = remember { IntArray(2) }
    return this
        .onSizeChanged { box[0] = it.width; box[1] = it.height }
        .onPreviewKeyEvent { e ->
            if (!enabled || e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
            val state: ScrollState
            val sign: Int
            val page: Int
            when (e.key) {
                Key.DirectionUp -> { state = down ?: return@onPreviewKeyEvent false; sign = -1; page = box[1] }
                Key.DirectionDown -> { state = down ?: return@onPreviewKeyEvent false; sign = 1; page = box[1] }
                Key.DirectionLeft -> { state = across ?: return@onPreviewKeyEvent false; sign = -1; page = box[0] }
                Key.DirectionRight -> { state = across ?: return@onPreviewKeyEvent false; sign = 1; page = box[0] }
                else -> return@onPreviewKeyEvent false
            }
            if ((sign < 0 && state.value <= 0) || (sign > 0 && state.value >= state.maxValue)) return@onPreviewKeyEvent false
            // A third of what is shown: the lines read last stay in sight
            val to = (state.value + sign * maxOf(page / 3, 48)).coerceIn(0, state.maxValue)
            val held = e.nativeKeyEvent.repeatCount > 0
            scope.launch { if (held) state.scrollTo(to) else state.animateScrollTo(to) }
            true
        }
        .focusable(enabled, interaction)
}

/**
 * Text inside a page or a box that scrolls (a license, a long question), with nothing in it the
 * remote could stop on: it is a stop of its own (the page brings it into view), and while part of it
 * is out of sight Up and Down bring the next part in; once its end on that side is in sight the key
 * goes on. The caller shows the focus (`interaction`).
 */
@OptIn(androidx.compose.foundation.ExperimentalFoundationApi::class)
@Composable
fun Modifier.remoteRead(interaction: MutableInteractionSource? = null, enabled: Boolean = true): Modifier {
    val scope = rememberCoroutineScope()
    val bring = remember { BringIntoViewRequester() }
    val at = remember { arrayOfNulls<LayoutCoordinates>(1) }
    return this
        .bringIntoViewRequester(bring)
        .onGloballyPositioned { at[0] = it }
        .onFocusChanged { if (it.isFocused) scope.launch { runCatching { bring.bringIntoView() } } }
        .onPreviewKeyEvent { e ->
            if (!enabled || e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
            val up = when (e.key) {
                Key.DirectionUp -> true
                Key.DirectionDown -> false
                else -> return@onPreviewKeyEvent false
            }
            val c = at[0]?.takeIf { it.isAttached } ?: return@onPreviewKeyEvent false
            val w = c.size.width.toFloat()
            val h = c.size.height.toFloat()
            // What of it is in sight now (cut by the boxes around it), in its own coordinates
            val shown = c.boundsInRoot()
            if (shown.height <= 0f) { scope.launch { runCatching { bring.bringIntoView() } }; return@onPreviewKeyEvent true }
            val y = c.positionInRoot().y
            val top = shown.top - y
            val bottom = shown.bottom - y
            val step = maxOf(shown.height * 0.6f, 48f)
            if (up) {
                if (top <= 2f) return@onPreviewKeyEvent false
                scope.launch { runCatching { bring.bringIntoView(Rect(0f, maxOf(0f, top - step), w, top)) } }
            } else {
                if (bottom >= h - 2f) return@onPreviewKeyEvent false
                scope.launch { runCatching { bring.bringIntoView(Rect(0f, bottom, w, minOf(h, bottom + step))) } }
            }
            true
        }
        .focusable(enabled, interaction)
}

/**
 * A link in the browser. A TV often has none: then a short note says so, on every device (on a TV
 * the app shows such links as their address instead, to be typed elsewhere).
 */
fun openLink(context: Context, url: String) {
    val i = Intent(Intent.ACTION_VIEW, Uri.parse(url))
    if (context !is android.app.Activity) i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
    if (runCatching { context.startActivity(i) }.isFailure) noApp(context, "This device has no browser to open it in.")
}

/** A short note where no app on this device takes what a button hands over (a browser, a file chooser, sharing). */
fun noApp(context: Context, text: String) {
    android.widget.Toast.makeText(context, text, android.widget.Toast.LENGTH_LONG).show()
}

/** A link's address as it can be typed elsewhere: without https:// and www. */
fun shownAddress(url: String): String = url.removePrefix("https://").removePrefix("http://").removePrefix("www.").trimEnd('/')

/**
 * Pressed as `clickable`, but a button that is off now keeps the remote's focus and only does nothing: a
 * focused button that turned itself off (−/+ at its end, Send once sent, Join while it connects) dropped
 * the focus, and the next press of the remote started over at the top of the page.
 */
fun Modifier.pressable(
    interaction: MutableInteractionSource, enabled: Boolean, role: androidx.compose.ui.semantics.Role? = androidx.compose.ui.semantics.Role.Button,
    onClickLabel: String? = null, onClick: () -> Unit,
): Modifier = this
    .clickable(interactionSource = interaction, indication = null, role = role, onClickLabel = onClickLabel) { if (enabled) onClick() }
    .then(if (enabled) Modifier else Modifier.semantics { disabled() })
