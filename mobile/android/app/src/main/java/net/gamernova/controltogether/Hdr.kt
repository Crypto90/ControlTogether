// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.hardware.display.DisplayManager
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.os.Build
import android.view.Display

/**
 * The HDR picture. The decoder (jni.cpp's Video, cpp/hdr.cpp) shows what the stream says it is: an
 * H.265 HDR10 or HLG picture goes to the screen as HDR where the screen shows HDR (Android maps it
 * to SDR elsewhere). Whether to ask one's own PS5 for HDR is a setting, offered where this screen
 * shows HDR and a decoder here takes 10-bit H.265. Friends' sessions come as their host sends them.
 */
object Hdr {
    private var app: Context? = null

    fun attach(context: Context) {
        app = context.applicationContext
    }

    /** This screen shows HDR10 (or HLG) now (a TV's screen may change) and a decoder here takes H.265 Main 10. */
    val supported: Boolean get() = main10 && screenHdr()

    /** Settings: ask one's own PS5 for HDR (on where supported, unless switched off). */
    var wanted: Boolean
        get() = app?.getSharedPreferences("controltogether", Context.MODE_PRIVATE)?.getBoolean("console_hdr", true) ?: false
        set(v) {
            app?.getSharedPreferences("controltogether", Context.MODE_PRIVATE)?.edit()?.putBoolean("console_hdr", v)?.apply()
        }

    /** The codec to ask one's own console for (ctmobile.h's CT_CODEC_*): H.265 HDR, H.265 (a PS5), H.264 (a PS4). */
    fun consoleCodec(ps5: Boolean): Int = when {
        !ps5 -> 0
        wanted && supported -> 2
        else -> 1
    }

    private fun screenHdr(): Boolean {
        val display = runCatching { app?.getSystemService(DisplayManager::class.java)?.getDisplay(Display.DEFAULT_DISPLAY) }.getOrNull()
            ?: return false
        if (Build.VERSION.SDK_INT >= 26 && !display.isHdr) return false
        @Suppress("DEPRECATION")
        val types = runCatching { display.hdrCapabilities?.supportedHdrTypes }.getOrNull() ?: return false
        return types.any {
            it == Display.HdrCapabilities.HDR_TYPE_HDR10 || it == Display.HdrCapabilities.HDR_TYPE_HLG ||
                it == Display.HdrCapabilities.HDR_TYPE_HDR10_PLUS
        }
    }

    private val main10: Boolean by lazy {
        runCatching {
            MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos.any { info ->
                !info.isEncoder && info.supportedTypes.any { it.equals("video/hevc", ignoreCase = true) } &&
                    info.getCapabilitiesForType("video/hevc").profileLevels.any {
                        it.profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain10 ||
                            it.profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain10HDR10
                    }
            }
        }.getOrDefault(false)
    }
}
