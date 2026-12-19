// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/** Clips, the native side (cpp/clip_jni.cpp over the core's ctclip.h). Texts go as UTF-8 bytes. */
object ClipNative {
    init {
        Native.version() // the library is loaded with Native
    }

    /** The core keeps the last 30 seconds from now on; off, it forgets them. */
    external fun setOn(on: Boolean)
    /** Playing alone: whose name and picture are in a clip; null: nobody's. */
    external fun alone(name: ByteArray?, picture: ByteArray?)
    /** The last seconds as a file: how many; 0 nothing to keep yet, -1 it could not be written. */
    external fun save(path: ByteArray, game: ByteArray, madeMs: Long): Int
    external fun tellGuest(handle: Long, seconds: Int)
    external fun tellHost(handle: Long, seconds: Int)

    /** A video of a kept clip: its pictures in order (H.264 Annex B), then the sound and the file. 0: it is no clip. */
    external fun videoNew(clip: ByteArray, fromMs: Int, toMs: Int, voices: Boolean, width: Int, height: Int): Long
    external fun videoPicture(video: Long, data: ByteArray, us: Long, key: Boolean): Boolean
    external fun videoFinish(video: Long, path: ByteArray, endUs: Long): Boolean
    external fun videoFree(video: Long)
}
