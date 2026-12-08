// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.Presentation
import android.os.Bundle
import android.view.Display
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.LocalOnBackPressedDispatcherOwner
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.platform.ComposeView
import androidx.lifecycle.setViewTreeLifecycleOwner
import androidx.lifecycle.setViewTreeViewModelStoreOwner
import androidx.savedstate.setViewTreeSavedStateRegistryOwner
import net.gamernova.controltogether.ui.CtTheme

/**
 * What a second built-in screen shows (a dual-screen handheld such as the AYN Thor): the game or its
 * companion, as the activity decides. The controller's buttons pressed while it has the focus still
 * go to the game.
 */
class SecondScreen(
    private val activity: ComponentActivity,
    display: Display,
    private val content: @Composable () -> Unit,
) : Presentation(activity, display) {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window?.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        val view = ComposeView(context).apply {
            setViewTreeLifecycleOwner(activity)
            setViewTreeSavedStateRegistryOwner(activity)
            setViewTreeViewModelStoreOwner(activity)
            setContent {
                CompositionLocalProvider(LocalOnBackPressedDispatcherOwner provides activity) {
                    CtTheme { net.gamernova.controltogether.ui.ProvideCtScreen(tv = false, second = true) { content() } }
                }
            }
        }
        setContentView(view)
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean =
        if (isGamepad(event.source) && event.keyCode != KeyEvent.KEYCODE_BACK) activity.dispatchKeyEvent(event)
        else super.dispatchKeyEvent(event)

    /**
     * Back on this screen (its own Back, the controller's) is the app's Back, as on the main screen: what is
     * open closes, then the stream menu. The window's own way closed this screen's window instead.
     */
    @Deprecated("Dialog's own Back; the app's dispatcher decides", ReplaceWith("activity.onBackPressedDispatcher.onBackPressed()"))
    @Suppress("DEPRECATION")
    override fun onBackPressed() {
        activity.onBackPressedDispatcher.onBackPressed()
    }

    override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean =
        if (isGamepad(event.source)) activity.dispatchGenericMotionEvent(event) else super.dispatchGenericMotionEvent(event)

    private fun isGamepad(source: Int) =
        (source and android.view.InputDevice.SOURCE_GAMEPAD) == android.view.InputDevice.SOURCE_GAMEPAD ||
            (source and android.view.InputDevice.SOURCE_JOYSTICK) == android.view.InputDevice.SOURCE_JOYSTICK
}
