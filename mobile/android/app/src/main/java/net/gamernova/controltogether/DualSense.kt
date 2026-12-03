// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbInterface
import android.hardware.usb.UsbManager
import android.media.AudioAttributes
import android.media.AudioDeviceInfo
import android.media.AudioFormat
import android.media.AudioManager
import android.media.AudioTrack
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.os.VibrationEffect
import android.view.InputDevice
import androidx.core.content.ContextCompat
import org.json.JSONObject
import java.util.concurrent.Executors
import kotlin.concurrent.thread
import kotlin.math.abs
import kotlin.math.max

/**
 * What the console gives a DualSense beyond Android's own controller support, while playing.
 *
 * Android lets apps reach a controller over Bluetooth only through its rumble and (12 and newer)
 * its light bar. So over Bluetooth the console's haptics become rumble, as the desktop app does for
 * controllers without haptics, and the adaptive triggers stay off.
 *
 * On a USB cable the app takes the DualSense over for the session (Android asks once whether it
 * may): its haptics play on the controller's own sound device, channels 3 and 4, as the desktop
 * app plays them; its adaptive triggers, light bar, player lights and strength come as the
 * controller's output reports; and as Android no longer reads it then, its buttons and sticks, its
 * touchpad and its motion sensors are read here (the USB input report) and go to the game as the
 * controller in hand. Leaving the session gives it back to Android.
 */
object DualSense {
    private const val SONY = 0x054C
    /** DualSense, DualSense Edge. */
    private val DUALSENSE = setOf(0x0CE6, 0x0DF2)
    private const val PERMISSION = "net.gamernova.controltogether.DUALSENSE_PERMISSION"
    private val DEGREE = (Math.PI / 180).toFloat()
    /** The gyroscope's step without a calibration: 2048 degrees a second over the 16 bits' half (as Linux's driver). */
    private val GYRO_STEP = 2048f / 32767f * DEGREE
    /** The accelerometer's: 4 g over the 16 bits' half. */
    private val ACCEL_STEP = 4f / 32767f

    private var app: Context? = null
    private val main = Handler(Looper.getMainLooper())

    fun attach(context: Context) {
        app = context.applicationContext
    }

    private val prefs get() = app?.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    /** Settings: take a DualSense on a cable over for its haptics and triggers (on unless switched off). */
    var cableWanted: Boolean
        get() = prefs?.getBoolean("dualsense_cable", true) ?: true
        set(v) {
            prefs?.edit()?.putBoolean("dualsense_cable", v)?.apply()
            if (!v) dropCable() else if (active) lookForCable()
        }

    /** The rumble strength chosen in the settings (0 off … 3 normal … 5 very strong), for the haptics too. */
    private val level get() = prefs?.getInt("rumble_level", 3) ?: 3

    // ---- a session's time

    @Volatile private var active = false
    private var onPad: ((PadState) -> Unit)? = null
    private var asked: UsbDevice? = null
    private var refused: UsbDevice? = null
    private val poll = object : Runnable {
        override fun run() {
            if (!active) return
            if (cable == null) lookForCable()
            main.postDelayed(this, 2000)
        }
    }

    /** A session starts: a DualSense on a cable (now or plugged in later) is taken over; its state goes to onPad. */
    fun begin(onPad: (PadState) -> Unit) {
        this.onPad = onPad
        active = true
        hapticsOff = false
        triggersOff = false
        hapticsScale = 1f
        lastEffects.clear()
        main.removeCallbacks(poll)
        main.post(poll)
    }

    /** The session ends: the triggers freed, the controller given back to Android, the haptics stopped. */
    fun end() {
        active = false
        onPad = null
        main.removeCallbacks(poll)
        dropCable()
        synchronized(this) {
            track?.release()
            track = null
        }
        stopBluetoothRumble()
    }

    /** The controller on the cable, while it is ours. */
    val onCable: Boolean get() = cable != null

    /** What the controller on the cable does now (nothing pressed when there is none). */
    @Volatile var pad = PadState()
        private set

    /** Its touchpad's fingers: [id0, x0, y0, id1, x1, y1] (x 0..1919, y 0..1079 from the top left), id -1 for none. */
    @Volatile var touches = intArrayOf(-1, 0, 0, -1, 0, 0)
        private set

    /**
     * Its motion: [rotation x, y, z in radians a second, acceleration x, y, z in g, gravity in it],
     * in the controller's own axes, which are SDL's (x to the right, y up, z towards the player:
     * SDL's and Linux's DualSense drivers pass them on as they come). Null: none.
     */
    @Volatile var motion: FloatArray? = null
        private set

    /** When the motion was measured: microseconds of a steady clock (the controller's own, as it counts). */
    @Volatile var motionUs = 0L
        private set

    /** Called on the main thread when the touchpad or the motion changed (Pads hands it on). */
    @Volatile var onExtras: (() -> Unit)? = null
    private val extrasPosted = java.util.concurrent.atomic.AtomicBoolean(false)
    private val extrasRun = Runnable {
        extrasPosted.set(false)
        onExtras?.invoke()
    }

    /** At most one call waiting on the main thread: the reports come faster than it needs them. */
    private fun extrasChanged() {
        if (onExtras != null && extrasPosted.compareAndSet(false, true)) main.post(extrasRun)
    }

    // ---- the console's effects (any thread)

    private val lastEffects = java.util.concurrent.ConcurrentHashMap<String, JSONObject>()
    @Volatile private var hapticsOff = false
    @Volatile private var triggersOff = false
    /** The console's haptics strength as a factor (its own setting: strong, medium, weak). */
    @Volatile private var hapticsScale = 1f

    /**
     * An effect event of the console ("triggers", "led", "player", "intensity"): true when it was
     * done here (on the cable, or a strength), false for Android's own ways (the light bar).
     */
    fun effect(o: JSONObject): Boolean {
        val c = cable
        val event = o.optString("event")
        // Kept, for a controller plugged in later in the session (the console says only what changes)
        if (event == "triggers" || event == "led" || event == "player") lastEffects[event] = o
        if (event == "intensity") lastEffects["intensity-" + o.optString("kind")] = o
        when (event) {
            "intensity" -> {
                val v = o.optInt("value")
                if (o.optString("kind") == "haptics") {
                    hapticsOff = v == 0
                    hapticsScale = when (v) { 0 -> 0f; 2 -> 0.5f; 3 -> 0.33f; else -> 1f }
                    c?.strength(haptics = v)
                } else {
                    triggersOff = v == 0
                    c?.strength(triggers = v)
                }
                return true
            }
            "triggers" -> {
                if (c == null) return true // no adaptive triggers over Bluetooth
                fun ten(key: String) = ByteArray(10) { i -> (o.optJSONArray(key)?.optInt(i) ?: 0).toByte() }
                if (triggersOff) c.triggers(0x05, ByteArray(10), 0x05, ByteArray(10))
                else c.triggers(o.optInt("typeLeft"), ten("left"), o.optInt("typeRight"), ten("right"))
                return true
            }
            "led" -> {
                if (c == null) return false
                val a = o.optJSONArray("rgb") ?: return true
                c.light(a.optInt(0), a.optInt(1), a.optInt(2))
                return true
            }
            "player" -> {
                c?.player(o.optInt("index"))
                return c != null
            }
        }
        return false
    }

    /** The console's rumble: true when the controller on the cable took it. */
    fun rumble(left: Int, right: Int): Boolean {
        val c = cable ?: return false
        val l = net.gamernova.controltogether.ui.rumbleAt(level, left)
        val r = net.gamernova.controltogether.ui.rumbleAt(level, right)
        c.rumble(l, r)
        return true
    }

    // ---- the haptics (from the native side: the core's haptics callback, ~10 ms of 3 kHz stereo at a time)

    private var track: HapticsTrack? = null
    private var trackLookedAt = 0L
    private var envSum = 0L
    private var envCount = 0
    private var envLeft = 0L
    private var envRight = 0L
    private var rumbling = false

    @JvmStatic
    fun haptics(pcm: ShortArray, frames: Int, rate: Int) {
        if (!active || hapticsOff || frames <= 0 || pcm.size < frames * 2) return
        var gain = net.gamernova.controltogether.ui.rumbleAt(level, 100) / 100f
        if (gain <= 0f) return
        val out = synchronized(this) {
            // The controller's sound device is there whenever it is on the cable (its buttons need not be ours)
            if (track == null && cableWanted && SystemClock.uptimeMillis() - trackLookedAt > 1000) {
                trackLookedAt = SystemClock.uptimeMillis()
                track = soundDevice()?.let { HapticsTrack.open(it) }
            }
            track
        }
        if (out != null) {
            // The console's strength: the controller applies it when its reports are ours, else here
            if (cable == null) gain *= hapticsScale
            if (out.write(pcm, frames, rate, gain)) return
            synchronized(this) {
                if (track === out) {
                    out.release()
                    track = null
                }
            }
        }
        // No haptics device: the game's haptics as rumble, as the desktop app does for controllers
        // without them: each hand's strength over 30 ms
        synchronized(this) {
            for (i in 0 until frames) {
                envLeft += abs(pcm[2 * i].toInt())
                envRight += abs(pcm[2 * i + 1].toInt())
            }
            envCount += frames
            envSum++
            if (envSum < 3) return
            val l = (2 * envLeft / envCount / 256).toInt()
            val r = (2 * envRight / envCount / 256).toInt()
            envLeft = 0; envRight = 0; envCount = 0; envSum = 0
            fun strength(v: Int) = if (v * 256 <= 100) 0 else (v * hapticsScale).toInt().coerceIn(0, 255)
            val sl = net.gamernova.controltogether.ui.rumbleAt(level, strength(l))
            val sr = net.gamernova.controltogether.ui.rumbleAt(level, strength(r))
            if (sl == 0 && sr == 0 && !rumbling) return
            rumbling = sl > 0 || sr > 0
            val c = cable
            if (c != null) c.rumble(sl, sr) else bluetoothRumble(maxOf(sl, sr))
        }
    }

    /** The DualSense's own sound device on the cable (four channels: its speaker or headset, then the two actuators). */
    private fun soundDevice(): AudioDeviceInfo? {
        if (Build.VERSION.SDK_INT < 23) return null
        val am = app?.getSystemService(AudioManager::class.java) ?: return null
        return am.getDevices(AudioManager.GET_DEVICES_OUTPUTS).firstOrNull { d ->
            (d.type == AudioDeviceInfo.TYPE_USB_DEVICE || d.type == AudioDeviceInfo.TYPE_USB_HEADSET) &&
                d.productName?.toString()?.let { "DualSense" in it || "Wireless Controller" in it } == true &&
                (d.channelCounts.isEmpty() || d.channelCounts.any { it >= 4 } || d.channelIndexMasks.any { Integer.bitCount(it) >= 4 })
        }
    }

    // Over Bluetooth: the controllers' own rumble, 80 ms at a time while the haptics go on, renewed
    // when the strength changes or before it runs out (not with every packet: each is a message to the controller)
    private var vibrators: List<android.os.Vibrator> = emptyList()
    private var vibratorsAt = 0L
    private var vibratedAt = 0L
    private var vibrated = 0

    private fun bluetoothRumble(strength: Int) {
        val now = SystemClock.uptimeMillis()
        if (strength != 0 && abs(strength - vibrated) < 12 && now - vibratedAt < 50) return
        vibrated = strength
        vibratedAt = now
        if (now - vibratorsAt > 2000) {
            vibratorsAt = now
            vibrators = InputDevice.getDeviceIds().toList().mapNotNull { InputDevice.getDevice(it) }
                .filter { d ->
                    val s = d.sources
                    (s and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD || (s and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                }
                .mapNotNull { d ->
                    @Suppress("DEPRECATION")
                    val v = if (Build.VERSION.SDK_INT >= 31) d.vibratorManager.defaultVibrator else d.vibrator
                    v.takeIf { it.hasVibrator() }
                }
        }
        for (v in vibrators) runCatching {
            if (strength == 0) v.cancel()
            else if (Build.VERSION.SDK_INT >= 26) v.vibrate(VibrationEffect.createOneShot(80, strength.coerceIn(1, 255)))
            else @Suppress("DEPRECATION") v.vibrate(80)
        }
    }

    private fun stopBluetoothRumble() = synchronized(this) {
        if (rumbling) bluetoothRumble(0)
        rumbling = false
    }

    // ---- the cable

    @Volatile private var cable: Cable? = null
    private var receiver: BroadcastReceiver? = null

    private fun usb() = app?.getSystemService(Context.USB_SERVICE) as? UsbManager

    private fun lookForCable() {
        if (!active || cable != null || !cableWanted) return
        val usb = usb() ?: return
        val device = usb.deviceList.values.firstOrNull { it.vendorId == SONY && it.productId in DUALSENSE } ?: run {
            refused = null
            return
        }
        if (usb.hasPermission(device)) {
            take(usb, device)
            return
        }
        // Android asks the player once per plugging in; a "no" stands until it is plugged in again
        if (device.deviceName == refused?.deviceName || device.deviceName == asked?.deviceName) return
        val context = app ?: return
        asked = device
        if (receiver == null) {
            val r = object : BroadcastReceiver() {
                override fun onReceive(c: Context, intent: Intent) {
                    if (intent.action != PERMISSION) return
                    val granted = intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false)
                    val d = asked
                    asked = null
                    if (!granted) refused = d
                    main.post { if (granted) lookForCable() }
                }
            }
            ContextCompat.registerReceiver(context, r, IntentFilter(PERMISSION), ContextCompat.RECEIVER_NOT_EXPORTED)
            receiver = r
        }
        val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
        val pi = PendingIntent.getBroadcast(context, 0, Intent(PERMISSION).setPackage(context.packageName), flags)
        runCatching { usb.requestPermission(device, pi) }
    }

    private fun take(usb: UsbManager, device: UsbDevice) {
        val iface = (0 until device.interfaceCount).map { device.getInterface(it) }
            .firstOrNull { it.interfaceClass == UsbConstants.USB_CLASS_HID } ?: return
        val endpoints = (0 until iface.endpointCount).map { iface.getEndpoint(it) }
        val input = endpoints.firstOrNull { it.direction == UsbConstants.USB_DIR_IN && it.type == UsbConstants.USB_ENDPOINT_XFER_INT } ?: return
        val output = endpoints.firstOrNull { it.direction == UsbConstants.USB_DIR_OUT && it.type == UsbConstants.USB_ENDPOINT_XFER_INT } ?: return
        val connection = usb.openDevice(device) ?: return
        // Taken from Android's own driver: from now on the buttons are read here
        if (!connection.claimInterface(iface, true)) {
            connection.close()
            return
        }
        val c = Cable(device, connection, iface, input, output, edge = device.productId == 0x0DF2)
        cable = c
        c.start()
        app?.let { android.widget.Toast.makeText(it, "Your DualSense on the cable: its haptics and adaptive triggers are on.", android.widget.Toast.LENGTH_SHORT).show() }
        // What the console set before: the strengths first
        listOf("intensity-haptics", "intensity-triggers", "led", "player", "triggers").forEach { k -> lastEffects[k]?.let { effect(it) } }
    }

    private fun dropCable() {
        val c = cable ?: return
        cable = null
        pad = PadState()
        touches = intArrayOf(-1, 0, 0, -1, 0, 0)
        motion = null
        extrasChanged()
        synchronized(this) {
            track?.release()
            track = null
        }
        c.close()
    }

    /** The cable broke off (unplugged): the controller is gone. */
    private fun lost(c: Cable) {
        if (cable !== c) return
        main.post {
            if (cable === c) {
                dropCable()
                onPad?.invoke(PadState())
            }
        }
    }

    /** One DualSense on a USB cable, its HID interface ours: its input reports read, its output reports written. */
    private class Cable(
        val device: UsbDevice,
        val connection: UsbDeviceConnection,
        val iface: UsbInterface,
        val input: UsbEndpoint,
        val output: UsbEndpoint,
        val edge: Boolean,
    ) {
        @Volatile private var running = true
        private val writer = Executors.newSingleThreadExecutor { r -> Thread(r, "ct-dualsense-out") }
        private var reader: Thread? = null
        /** Firmware 2.24 and newer rumble with the newer emulation (as SDL's driver). */
        private var firmware = 0

        // What the controller should show; each report carries what changed since the last one
        // (sending the triggers again would start their effect anew)
        private val lock = Any()
        private var rightTrigger = byteArrayOf(0x05) + ByteArray(10)
        private var leftTrigger = byteArrayOf(0x05) + ByteArray(10)
        private var rgb: IntArray? = null
        private var lights = -1
        private var hapticsReduction = 0
        private var triggerReduction = 0
        private var rumbleLeft = 0
        private var rumbleRight = 0
        private var rumbleNew = false
        private var first = true
        private var triggersNew = true
        private var lightNew = false
        private var lightsNew = false
        private var strengthNew = true

        fun start() {
            // The firmware's version: feature report 0x20, bytes 44 and 45
            val info = ByteArray(64)
            val n = runCatching { connection.controlTransfer(0xA1, 0x01, 0x0320, iface.id, info, info.size, 500) }.getOrDefault(-1)
            if (n >= 46) firmware = (info[44].toInt() and 0xff) or ((info[45].toInt() and 0xff) shl 8)
            calibrate()
            send()
            reader = thread(name = "ct-dualsense-in") { read() }
        }

        // The motion sensors' steps: radians a second and g for one step of each axis, and where
        // the accelerometer's zero lies; Linux's hid-playstation's numbers until calibrated
        private val gyroScale = FloatArray(3) { GYRO_STEP }
        private val accelScale = FloatArray(3) { ACCEL_STEP }
        private val accelBias = FloatArray(3)
        /** The controller's own sensor clock (a third of a microsecond a step), and ours made of it. */
        private var stamp = -1L
        private var stampUs = 0L

        /**
         * The calibration (feature report 0x05), read as Linux's hid-playstation reads it: the
         * gyroscope's speed for its plus and minus steps of each axis (the firmware has taken the
         * bias off already), the accelerometer's plus and minus g. Numbers far from the usual (a
         * copy of a controller, or none) are left out: the usual steps then.
         */
        private fun calibrate() {
            val b = ByteArray(41)
            val n = runCatching { connection.controlTransfer(0xA1, 0x01, 0x0305, iface.id, b, b.size, 500) }.getOrDefault(-1)
            if (n < 35 || b[0].toInt() != 0x05) return
            fun s16(i: Int) = ((b[i].toInt() and 0xff) or (b[i + 1].toInt() shl 8)).toShort().toInt()
            val speed2x = (s16(19) + s16(21)).toFloat()
            fun gyro(i: Int, bias: Int, plus: Int, minus: Int) {
                val denominator = abs(plus - bias) + abs(minus - bias)
                if (denominator <= 0 || speed2x <= 0f) return
                val step = speed2x / denominator * DEGREE
                if (step > GYRO_STEP / 2 && step < GYRO_STEP * 2) gyroScale[i] = step
            }
            gyro(0, s16(1), s16(7), s16(9))
            gyro(1, s16(3), s16(11), s16(13))
            gyro(2, s16(5), s16(15), s16(17))
            fun accel(i: Int, plus: Int, minus: Int) {
                val range = plus - minus
                if (range <= 0) return
                val step = 2f / range
                if (step > ACCEL_STEP / 2 && step < ACCEL_STEP * 2) {
                    accelScale[i] = step
                    accelBias[i] = plus - range / 2f
                }
            }
            accel(0, s16(23), s16(25))
            accel(1, s16(27), s16(29))
            accel(2, s16(31), s16(33))
        }

        /** The touchpad and the motion sensors of an input report (USB: id 0x01 at 0, 64 bytes). */
        private fun extras(b: ByteArray) {
            fun u(i: Int) = b[i].toInt() and 0xff
            fun s16(i: Int) = (u(i) or (u(i + 1) shl 8)).toShort().toInt()
            // Two fingers of four bytes from 33: bit 7 of the first set when there is none, its
            // low seven bits the finger's number; then x and y of 12 bits each
            val t = IntArray(6)
            for (f in 0..1) {
                val o = 33 + 4 * f
                val contact = u(o)
                if (contact and 0x80 != 0) {
                    t[3 * f] = -1
                } else {
                    t[3 * f] = contact and 0x7f
                    t[3 * f + 1] = (u(o + 1) or ((u(o + 2) and 0x0f) shl 8)).coerceIn(0, 1919)
                    t[3 * f + 2] = ((u(o + 2) shr 4) or (u(o + 3) shl 4)).coerceIn(0, 1079)
                }
            }
            // From 16: the gyroscope's x, y, z, then the accelerometer's, 16 bits each
            val m = FloatArray(6)
            for (i in 0..2) m[i] = s16(16 + 2 * i) * gyroScale[i]
            for (i in 0..2) m[3 + i] = (s16(22 + 2 * i) - accelBias[i]) * accelScale[i]
            // When: the controller's clock from 28 (a third of a microsecond a step), else when it came
            val now = SystemClock.elapsedRealtimeNanos() / 1000
            val raw = u(28).toLong() or (u(29).toLong() shl 8) or (u(30).toLong() shl 16) or (u(31).toLong() shl 24)
            val steps = if (stamp < 0) -1L else (raw - stamp) and 0xFFFFFFFFL
            stamp = raw
            stampUs = if (steps in 1L..3_000_000L) stampUs + (steps + 1) / 3 else max(stampUs + 1, now)
            if (cable !== this) return
            if (!t.contentEquals(touches)) touches = t
            motionUs = stampUs
            motion = m
            extrasChanged()
        }

        private fun read() {
            val buf = ByteArray(64)
            var failures = 0
            var last = PadState()
            while (running) {
                val n = connection.bulkTransfer(input, buf, buf.size, 200)
                if (n < 0) {
                    // Nothing for a while is a still controller; the device gone is the end
                    if (++failures > 10 && usbGone()) break
                    continue
                }
                failures = 0
                if (n < 11 || buf[0].toInt() != 0x01) continue
                val p = parse(buf)
                if (p != last) {
                    last = p
                    pad = p
                    main.post { onPad?.invoke(p) }
                }
                // The touchpad and the motion (Pads hands them to the game)
                if (n >= 41) extras(buf)
            }
            if (running) lost(this)
        }

        private fun usbGone(): Boolean {
            val usb = app?.getSystemService(Context.USB_SERVICE) as? UsbManager ?: return true
            return usb.deviceList.values.none { it.deviceName == device.deviceName }
        }

        fun triggers(typeLeft: Int, left: ByteArray, typeRight: Int, right: ByteArray) {
            synchronized(lock) {
                leftTrigger = byteArrayOf(typeLeft.toByte()) + left
                rightTrigger = byteArrayOf(typeRight.toByte()) + right
                triggersNew = true
            }
            send()
        }

        fun light(r: Int, g: Int, b: Int) {
            synchronized(lock) {
                rgb = intArrayOf(r, g, b)
                lightNew = true
            }
            send()
        }

        /** The player lights as the PS5 shows them: one in the middle for player 1, and so on. */
        fun player(index: Int) {
            val patterns = intArrayOf(0x04, 0x0A, 0x15, 0x1B, 0x1F)
            synchronized(lock) {
                lights = if (index <= 0) 0 else patterns[(index - 1) % patterns.size]
                lightsNew = true
            }
            send()
        }

        /** The console's strength settings: haptics and triggers, 0 off, 1 strong, 2 medium, 3 weak (null: as before). */
        fun strength(haptics: Int? = null, triggers: Int? = null) {
            synchronized(lock) {
                haptics?.let { hapticsReduction = when (it) { 0 -> 0x0F; 2 -> 0x02; 3 -> 0x03; else -> 0x00 } }
                triggers?.let { triggerReduction = when (it) { 0 -> 0xF0; 2 -> 0x60; 3 -> 0x90; else -> 0x00 } }
                strengthNew = true
            }
            send()
        }

        fun rumble(left: Int, right: Int) {
            synchronized(lock) {
                if (left == rumbleLeft && right == rumbleRight) return
                rumbleLeft = left
                rumbleRight = right
                rumbleNew = true
            }
            send()
        }

        /** The output report (USB: id 0x02, 48 bytes), with what changed and the rumble. */
        private fun report(): ByteArray = synchronized(lock) {
            val r = ByteArray(48)
            r[0] = 0x02
            var flag0 = 0
            var flag1 = 0
            var flag2 = 0
            if (rumbleNew) {
                // The rumble as it changed, its stop too (the motors keep the last one they were sent);
                // a report without these bits leaves the haptics to the sound device, as the desktop app does
                rumbleNew = false
                if (!edge && firmware != 0 && firmware < 0x0224) {
                    flag0 = flag0 or 0x01
                    r[3] = (rumbleRight shr 1).toByte()
                    r[4] = (rumbleLeft shr 1).toByte()
                } else {
                    flag2 = flag2 or 0x04
                    r[3] = rumbleRight.toByte()
                    r[4] = rumbleLeft.toByte()
                }
                flag0 = flag0 or 0x02
            }
            if (triggersNew) {
                flag0 = flag0 or 0x04 or 0x08 // the right and the left trigger's effect
                rightTrigger.copyInto(r, 11)
                leftTrigger.copyInto(r, 22)
                triggersNew = false
            }
            if (strengthNew || flag0 != 0) {
                flag1 = flag1 or 0x40 // the motors' and triggers' strength
                r[37] = (triggerReduction or hapticsReduction).toByte()
                strengthNew = false
            }
            val c = rgb
            if (lightNew && c != null) {
                flag1 = flag1 or 0x04
                r[45] = c[0].toByte(); r[46] = c[1].toByte(); r[47] = c[2].toByte()
                lightNew = false
            }
            if (lightsNew && lights >= 0) {
                flag1 = flag1 or 0x10
                r[44] = (lights or 0x20).toByte()
                lightsNew = false
            }
            if (first) {
                // The light bar's start-up glow faded out, so that the game's colour shows
                first = false
                flag2 = flag2 or 0x02
                r[42] = 0x02
            }
            r[1] = flag0.toByte()
            r[2] = flag1.toByte()
            r[39] = flag2.toByte()
            r
        }

        private fun send() {
            if (!running) return
            val r = report()
            runCatching { writer.execute { if (running) connection.bulkTransfer(output, r, r.size, 200) } }
        }

        fun close() {
            // The triggers free and the rumble off before Android has it again
            synchronized(lock) {
                leftTrigger = byteArrayOf(0x05) + ByteArray(10)
                rightTrigger = byteArrayOf(0x05) + ByteArray(10)
                triggersNew = true
                if (rumbleLeft != 0 || rumbleRight != 0) rumbleNew = true
                rumbleLeft = 0
                rumbleRight = 0
            }
            val last = report()
            running = false
            writer.execute {
                runCatching { connection.bulkTransfer(output, last, last.size, 200) }
            }
            writer.shutdown()
            thread(name = "ct-dualsense-close") {
                runCatching { writer.awaitTermination(1, java.util.concurrent.TimeUnit.SECONDS) }
                runCatching { reader?.join(1000) }
                // Android's own driver takes it again
                runCatching { connection.releaseInterface(iface) }
                connection.close()
            }
        }

        /** The USB input report: sticks, triggers, buttons (as SDL's and Linux's DualSense drivers read it). */
        private fun parse(b: ByteArray): PadState {
            fun u(i: Int) = b[i].toInt() and 0xff
            fun axis(v: Int): Int {
                val d = v - 128
                if (abs(d) <= 5) return 0 // as Android's own reading leaves a stick at rest
                return if (d > 0) d * 32767 / 127 else d * 32768 / 128
            }
            val b0 = u(8)
            val b1 = u(9)
            val b2 = u(10)
            var buttons = 0
            if (b0 and 0x10 != 0) buttons = buttons or Native.SQUARE
            if (b0 and 0x20 != 0) buttons = buttons or Native.CROSS
            if (b0 and 0x40 != 0) buttons = buttons or Native.CIRCLE
            if (b0 and 0x80 != 0) buttons = buttons or Native.TRIANGLE
            when (b0 and 0x0f) {
                0 -> buttons = buttons or Native.UP
                1 -> buttons = buttons or Native.UP or Native.RIGHT
                2 -> buttons = buttons or Native.RIGHT
                3 -> buttons = buttons or Native.DOWN or Native.RIGHT
                4 -> buttons = buttons or Native.DOWN
                5 -> buttons = buttons or Native.DOWN or Native.LEFT
                6 -> buttons = buttons or Native.LEFT
                7 -> buttons = buttons or Native.UP or Native.LEFT
            }
            if (b1 and 0x01 != 0) buttons = buttons or Native.L1
            if (b1 and 0x02 != 0) buttons = buttons or Native.R1
            if (b1 and 0x10 != 0) buttons = buttons or Native.SHARE
            if (b1 and 0x20 != 0) buttons = buttons or Native.OPTIONS
            if (b1 and 0x40 != 0) buttons = buttons or Native.L3
            if (b1 and 0x80 != 0) buttons = buttons or Native.R3
            if (b2 and 0x01 != 0) buttons = buttons or Native.PS
            if (b2 and 0x02 != 0) buttons = buttons or Native.TOUCHPAD
            return PadState(
                buttons = buttons, l2 = u(5), r2 = u(6),
                lx = axis(u(1)), ly = axis(u(2)), rx = axis(u(3)), ry = axis(u(4)),
            )
        }
    }

    /** The haptics on the DualSense's sound device: four channels at 48 kHz, the hands on 3 and 4. */
    private class HapticsTrack(private val track: AudioTrack, private val device: AudioDeviceInfo) {
        private var lastLeft = 0
        private var lastRight = 0
        private var buf = ShortArray(0)

        companion object {
            fun open(device: AudioDeviceInfo): HapticsTrack? {
                if (Build.VERSION.SDK_INT < 23) return null
                val rate = 48000
                // About 40 ms at most waiting: the haptics stay with the picture
                val min = AudioTrack.getMinBufferSize(rate, AudioFormat.CHANNEL_OUT_QUAD, AudioFormat.ENCODING_PCM_16BIT)
                val builder = AudioTrack.Builder()
                    .setAudioAttributes(
                        AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build(),
                    )
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setSampleRate(rate)
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setChannelIndexMask(0xF) // by index: the controller's channels as they are
                            .build(),
                    )
                    .setBufferSizeInBytes(maxOf(min, rate / 25 * 4 * 2))
                    .setTransferMode(AudioTrack.MODE_STREAM)
                if (Build.VERSION.SDK_INT >= 26) builder.setPerformanceMode(AudioTrack.PERFORMANCE_MODE_LOW_LATENCY)
                val t = runCatching { builder.build() }.getOrNull() ?: return null
                if (t.state != AudioTrack.STATE_INITIALIZED) {
                    t.release()
                    return null
                }
                if (!t.setPreferredDevice(device)) {
                    t.release()
                    return null
                }
                t.play()
                return HapticsTrack(t, device)
            }
        }

        /**
         * 3 kHz stereo to 48 kHz on channels 3 and 4 (linear: the actuators' sound is low); false when
         * it cannot play. Never anywhere but the controller: once Android plays it elsewhere (the
         * controller unplugged), nothing more is written.
         */
        fun write(pcm: ShortArray, frames: Int, rate: Int, gain: Float): Boolean {
            if (track.state != AudioTrack.STATE_INITIALIZED) return false
            if (Build.VERSION.SDK_INT >= 24) {
                val routed = runCatching { track.routedDevice }.getOrNull()
                if (routed != null && routed.id != device.id) return false
            }
            val step = if (rate > 0) 48000 / rate else 16
            if (step < 1) return false
            val outFrames = frames * step
            if (buf.size < outFrames * 4) buf = ShortArray(outFrames * 4)
            var o = 0
            for (i in 0 until frames) {
                val l = (pcm[2 * i] * gain).toInt().coerceIn(-32768, 32767)
                val r = (pcm[2 * i + 1] * gain).toInt().coerceIn(-32768, 32767)
                for (k in 0 until step) {
                    buf[o++] = 0
                    buf[o++] = 0
                    buf[o++] = (lastLeft + (l - lastLeft) * (k + 1) / step).toShort()
                    buf[o++] = (lastRight + (r - lastRight) * (k + 1) / step).toShort()
                }
                lastLeft = l
                lastRight = r
            }
            // Never blocks: what does not fit (the device behind) is left out
            return runCatching { track.write(buf, 0, o, AudioTrack.WRITE_NON_BLOCKING) >= 0 }.getOrDefault(false)
        }

        fun release() {
            runCatching { track.stop() }
            track.release()
        }
    }
}
