// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.accessibilityservice.AccessibilityService
import android.accessibilityservice.GestureDescription
import android.content.ComponentName
import android.content.Context
import android.graphics.Path
import android.os.SystemClock
import android.provider.Settings
import android.view.accessibility.AccessibilityEvent

/** One friend's press, from where it went down to where it is now. */
internal class TouchStroke(val path: Path, val started: Long, var lastX: Float, var lastY: Float)

/**
 * Friends' control while this device is shared (This device): a friend the host lets control it points
 * at the shared picture from their app, desktop or browser, as with remote desktop, and this service
 * turns that into gestures on the screen. A press and its release make one gesture with the path
 * between them (a tap, a hold, a swipe), the right button a long press, the wheel a short swipe.
 * Android lets an app do this only as an accessibility service the user turns on in its settings;
 * it reads nothing on the screen.
 */
class RemoteTouch : AccessibilityService() {
    companion object {
        @Volatile private var running: RemoteTouch? = null

        /** Android runs it now (on in its settings is not always running: after the app was stopped or updated). */
        val active: Boolean get() = running != null

        /** Whether the user has turned it on in Android's accessibility settings. */
        fun on(context: Context): Boolean {
            if (running != null) return true
            val enabled = Settings.Secure.getString(context.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES) ?: return false
            val me = ComponentName(context, RemoteTouch::class.java).flattenToString()
            return enabled.split(':').any { it.equals(me, ignoreCase = true) }
        }

        private val strokes = HashMap<Int, TouchStroke>()
        private val held = HashMap<Int, Int>()

        /**
         * A friend's pointer (ct_callbacks pointer): x, y over the shared picture of `pw` x `ph`, which
         * shows this screen of `sw` x `sh` fitted into it.
         */
        fun pointer(slot: Int, buttons: Int, x: Int, y: Int, wheel: Int, gone: Boolean, pw: Int, ph: Int, sw: Int, sh: Int) {
            val service = running ?: return
            synchronized(strokes) {
                if (gone) {
                    strokes.remove(slot)?.let { service.finish(it) }
                    held.remove(slot)
                    return
                }
                // From the picture to the screen: the screen is fitted into the picture, centred
                val scale = minOf(pw.toFloat() / sw, ph.toFloat() / sh)
                val ox = (pw - sw * scale) / 2f
                val oy = (ph - sh * scale) / 2f
                val sx = ((x / 65535f * pw - ox) / scale).coerceIn(0f, sw - 1f)
                val sy = ((y / 65535f * ph - oy) / scale).coerceIn(0f, sh - 1f)
                val before = held[slot] ?: 0
                held[slot] = buttons
                val left = buttons and 1 != 0
                val wasLeft = before and 1 != 0
                when {
                    left && !wasLeft -> strokes[slot] = TouchStroke(Path().apply { moveTo(sx, sy) }, SystemClock.uptimeMillis(), sx, sy)
                    left -> strokes[slot]?.let { s ->
                        if (kotlin.math.abs(sx - s.lastX) + kotlin.math.abs(sy - s.lastY) >= 4f) {
                            s.path.lineTo(sx, sy)
                            s.lastX = sx
                            s.lastY = sy
                        }
                    }
                    !left && wasLeft -> strokes.remove(slot)?.let { s ->
                        if (s.lastX != sx || s.lastY != sy) s.path.lineTo(sx, sy)
                        service.finish(s)
                    }
                }
                // The right button: a long press where the pointer is
                if (buttons and 2 != 0 && before and 2 == 0)
                    service.gesture(Path().apply { moveTo(sx, sy) }, 650)
                // The wheel: a short swipe the other way, as a finger scrolls
                if (wheel != 0) {
                    val dy = (-wheel / 120f * sh / 6f).coerceIn(-sh / 2f, sh / 2f)
                    val fromY = (sy - dy / 2).coerceIn(0f, sh - 1f)
                    val toY = (sy + dy / 2).coerceIn(0f, sh - 1f)
                    service.gesture(Path().apply { moveTo(sx, fromY); lineTo(sx, toY) }, 180)
                }
            }
        }
    }

    private fun finish(s: TouchStroke) {
        gesture(s.path, (SystemClock.uptimeMillis() - s.started).coerceIn(40, 10_000))
    }

    private fun gesture(path: Path, ms: Long) {
        runCatching {
            dispatchGesture(GestureDescription.Builder().addStroke(GestureDescription.StrokeDescription(path, 0, ms)).build(), null, null)
        }
    }

    override fun onServiceConnected() {
        running = this
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent?) {}
    override fun onInterrupt() {}

    override fun onDestroy() {
        if (running === this) running = null
        super.onDestroy()
    }
}
