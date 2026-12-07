// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.content.pm.ApplicationInfo
import android.media.AudioFormat
import android.media.AudioPlaybackCaptureConfiguration
import android.media.AudioRecord
import android.media.projection.MediaProjection
import android.os.Build
import androidx.annotation.RequiresApi
import kotlin.concurrent.thread

/** An app on this device whose sound can be the room's music. */
data class SoundApp(val name: String, val pkg: String, val uid: Int, val music: Boolean)

/**
 * Another app's sound as the room's music while sharing one's console or game computer, as the
 * desktop shares a program's sound (Android 10 and newer): Android's AudioPlaybackCapture of that
 * one app (it has to let its sound be captured, as most music and game apps do), through a screen
 * projection Android asks the user for. 48 kHz stereo, as it plays, to the core's player
 * (OwnMusic.programFeed).
 */
@RequiresApi(29)
class AppSound(private val projection: MediaProjection, private val uid: Int, private val onPcm: (ShortArray, Int) -> Unit) {
    @Volatile private var running = false

    @SuppressLint("MissingPermission")
    fun start(): Boolean {
        val r = runCatching {
            val capture = AudioPlaybackCaptureConfiguration.Builder(projection).addMatchingUid(uid).build()
            val format = AudioFormat.Builder().setSampleRate(48000).setChannelMask(AudioFormat.CHANNEL_IN_STEREO)
                .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()
            val min = AudioRecord.getMinBufferSize(48000, AudioFormat.CHANNEL_IN_STEREO, AudioFormat.ENCODING_PCM_16BIT)
            AudioRecord.Builder().setAudioFormat(format).setBufferSizeInBytes(maxOf(min, 48000 / 10 * 4))
                .setAudioPlaybackCaptureConfig(capture).build()
        }.getOrNull() ?: return false
        if (r.state != AudioRecord.STATE_INITIALIZED) {
            r.release()
            return false
        }
        running = true
        thread(name = "ct-app-sound") {
            val pcm = ShortArray(480 * 2) // 10 ms
            runCatching { r.startRecording() }
            while (running) {
                val n = r.read(pcm, 0, pcm.size)
                if (n > 0) onPcm(pcm, n / 2) else if (n < 0) break
            }
            runCatching { r.stop() }
            r.release()
            projection.stop()
        }
        return true
    }

    fun stop() {
        running = false
    }

    companion object {
        /** Whether this device can (Android 10 and newer). */
        val possible: Boolean get() = Build.VERSION.SDK_INT >= 29

        /** The apps one opens (music apps first), without this one. */
        fun apps(context: Context): List<SoundApp> {
            val pm = context.packageManager
            // A TV's apps open from its own launcher (LEANBACK_LAUNCHER), a phone's from the usual one
            @Suppress("DEPRECATION")
            val found = listOf(Intent.CATEGORY_LAUNCHER, Intent.CATEGORY_LEANBACK_LAUNCHER).flatMap { category ->
                runCatching { pm.queryIntentActivities(Intent(Intent.ACTION_MAIN).addCategory(category), 0) }.getOrDefault(emptyList())
            }
            return found.mapNotNull { ri ->
                val info = ri.activityInfo?.applicationInfo ?: return@mapNotNull null
                if (info.packageName == context.packageName) return@mapNotNull null
                val music = Build.VERSION.SDK_INT >= 26 && info.category == ApplicationInfo.CATEGORY_AUDIO
                SoundApp(ri.loadLabel(pm).toString(), info.packageName, info.uid, music)
            }.distinctBy { it.pkg }.sortedWith(compareByDescending<SoundApp> { it.music }.thenBy { it.name.lowercase() })
        }
    }
}
