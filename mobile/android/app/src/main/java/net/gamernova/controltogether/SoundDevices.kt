// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.media.AudioDeviceInfo
import android.media.AudioManager
import android.media.AudioRecord
import android.media.AudioTrack
import android.os.Build
import java.util.WeakHashMap

/**
 * Speakers and microphone, as the desktop's Settings › Sound & Wi-Fi › Devices (also for the voice
 * chat): the system's default, or one of what the device has now: its speaker, headphones,
 * Bluetooth, USB, or a TV's HDMI. Kept by kind and name (Android's ids change when a device comes
 * back); one that is not there now leaves the system's default until it is. Every sound
 * (AudioOut) and the microphone (MicIn) ask here as they play, so a change counts at once.
 */
object SoundDevices {
    /** One device as the lists show it; `key` is what is kept. */
    data class Device(val key: String, val name: String)

    private const val SPEAKERS = "sound_speakers"
    private const val MICROPHONE = "sound_microphone"

    private var app: Context? = null
    private val audio: AudioManager? get() = app?.getSystemService(AudioManager::class.java)
    /** Grows with each change of a choice: what was routed before routes again. */
    @Volatile private var generation = 1
    private val routed = WeakHashMap<Any, Int>()
    /** The microphone's Bluetooth headset as the call's device (Android 12+), or Bluetooth SCO before. */
    private var communication: Any? = null

    fun attach(context: Context) {
        if (app == null) app = context.applicationContext
    }

    private fun prefs() = app?.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    /** "" is the system's default. */
    var speakers: String
        get() = prefs()?.getString(SPEAKERS, "") ?: ""
        set(v) { prefs()?.edit()?.putString(SPEAKERS, v)?.apply(); generation++ }

    var microphone: String
        get() = prefs()?.getString(MICROPHONE, "") ?: ""
        set(v) { prefs()?.edit()?.putString(MICROPHONE, v)?.apply(); generation++ }

    private fun key(d: AudioDeviceInfo) = "${d.type}:${d.productName}"

    private val bluetooth = setOf(
        AudioDeviceInfo.TYPE_BLUETOOTH_A2DP, AudioDeviceInfo.TYPE_BLUETOOTH_SCO, 26 /* BLE_HEADSET */, 27 /* BLE_SPEAKER */, 30, /* BLE_BROADCAST */
    )

    /** A device's name as people know it: the kind for the device's own, the product's name for the rest. */
    private fun name(d: AudioDeviceInfo): String {
        val product = d.productName?.toString()?.trim().orEmpty()
        return when (d.type) {
            AudioDeviceInfo.TYPE_BUILTIN_SPEAKER -> "This device's speaker"
            AudioDeviceInfo.TYPE_BUILTIN_EARPIECE -> "Earpiece"
            AudioDeviceInfo.TYPE_BUILTIN_MIC -> "This device's microphone"
            AudioDeviceInfo.TYPE_WIRED_HEADPHONES -> "Headphones"
            AudioDeviceInfo.TYPE_WIRED_HEADSET -> "Headset"
            AudioDeviceInfo.TYPE_HDMI, AudioDeviceInfo.TYPE_HDMI_ARC, 29 /* HDMI_EARC */ ->
                if (product.isNotEmpty() && product != Build.MODEL) "HDMI: $product" else "HDMI"
            AudioDeviceInfo.TYPE_USB_DEVICE, AudioDeviceInfo.TYPE_USB_HEADSET, AudioDeviceInfo.TYPE_USB_ACCESSORY ->
                product.ifEmpty { "USB audio" }
            AudioDeviceInfo.TYPE_LINE_ANALOG, AudioDeviceInfo.TYPE_LINE_DIGITAL, AudioDeviceInfo.TYPE_AUX_LINE -> "Line out"
            AudioDeviceInfo.TYPE_DOCK -> "Dock"
            else -> if (d.type in bluetooth) product.ifEmpty { "Bluetooth" } else product.ifEmpty { "Sound device" }
        }
    }

    /** What plays sound now, one entry per device (a Bluetooth headset's call side is its microphone's). */
    fun outputs(): List<Device> {
        val all = audio?.getDevices(AudioManager.GET_DEVICES_OUTPUTS).orEmpty()
            .filter { it.type != AudioDeviceInfo.TYPE_TELEPHONY && it.type != AudioDeviceInfo.TYPE_BUS && it.type != AudioDeviceInfo.TYPE_REMOTE_SUBMIX }
            .filter { it.type != AudioDeviceInfo.TYPE_BLUETOOTH_SCO } // its music side (A2DP) is the one for the game
        return all.map { Device(key(it), name(it)) }.distinctBy { it.key }
    }

    /** The microphones there now. */
    fun inputs(): List<Device> {
        val all = audio?.getDevices(AudioManager.GET_DEVICES_INPUTS).orEmpty()
            .filter { it.type != AudioDeviceInfo.TYPE_TELEPHONY && it.type != AudioDeviceInfo.TYPE_REMOTE_SUBMIX && it.type != AudioDeviceInfo.TYPE_FM_TUNER && it.type != AudioDeviceInfo.TYPE_TV_TUNER }
        return all.map { Device(key(it), name(it)) }.distinctBy { it.key }
    }

    /** The chosen one when it is there; null: the system's default. */
    private fun find(key: String, flag: Int): AudioDeviceInfo? {
        if (key.isEmpty()) return null
        return audio?.getDevices(flag)?.firstOrNull { key(it) == key }
    }

    /** The name of what is chosen, for a session's menu; "System default" without a choice. */
    fun shown(key: String, list: List<Device>): String =
        if (key.isEmpty()) "System default" else list.firstOrNull { it.key == key }?.name ?: "System default (yours is not connected)"

    /** For each sound as it plays (AudioOut.write): the chosen speakers, again after each change. */
    fun route(track: AudioTrack) {
        val g = generation
        synchronized(routed) {
            if (routed[track] == g) return
            routed[track] = g
        }
        runCatching { track.setPreferredDevice(find(speakers, AudioManager.GET_DEVICES_OUTPUTS)) }
    }

    /** For the microphone as it records (MicIn): the chosen one, again after each change. */
    fun route(record: AudioRecord) {
        val g = generation
        synchronized(routed) {
            if (routed[record] == g) return
            routed[record] = g
        }
        val mic = find(microphone, AudioManager.GET_DEVICES_INPUTS)
        runCatching { record.setPreferredDevice(mic) }
        callDevice(mic)
    }

    /** The microphone stopped: a Bluetooth headset goes back to its music side. */
    fun done(record: AudioRecord) {
        synchronized(routed) { routed.remove(record) }
        callDevice(null)
    }

    /**
     * A Bluetooth headset's microphone works only while the headset is in its call mode (as in a
     * phone call): asked for while the voice chat's microphone is on, given back after.
     */
    @Synchronized
    @Suppress("DEPRECATION")
    private fun callDevice(mic: AudioDeviceInfo?) {
        val am = audio ?: return
        val wanted = mic != null && mic.type in bluetooth
        if (!wanted && communication != null) {
            runCatching {
                if (Build.VERSION.SDK_INT >= 31) {
                    am.clearCommunicationDevice()
                } else {
                    am.isBluetoothScoOn = false
                    am.stopBluetoothSco()
                }
            }
            communication = null
        }
        if (!wanted || mic == null) return
        if (Build.VERSION.SDK_INT >= 31) {
            val d = am.availableCommunicationDevices.firstOrNull { it.productName == mic.productName && it.type in bluetooth }
                ?: am.availableCommunicationDevices.firstOrNull { it.type in bluetooth }
            if (d != null && runCatching { am.setCommunicationDevice(d) }.getOrDefault(false)) communication = d
        } else {
            runCatching {
                am.startBluetoothSco()
                am.isBluetoothScoOn = true
                communication = true
            }
        }
    }

    /** Device lists change (a headset plugged in or out): `changed` runs on the main thread until `stop`. */
    fun watch(changed: () -> Unit): () -> Unit {
        val am = audio ?: return {}
        val cb = object : android.media.AudioDeviceCallback() {
            override fun onAudioDevicesAdded(added: Array<out AudioDeviceInfo>?) = changed()
            override fun onAudioDevicesRemoved(removed: Array<out AudioDeviceInfo>?) = changed()
        }
        am.registerAudioDeviceCallback(cb, android.os.Handler(android.os.Looper.getMainLooper()))
        return { am.unregisterAudioDeviceCallback(cb) }
    }
}
