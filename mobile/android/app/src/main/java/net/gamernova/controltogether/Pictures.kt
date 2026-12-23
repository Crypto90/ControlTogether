// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.graphics.Bitmap
import android.graphics.BitmapFactory

/**
 * Pictures that come from somebody else: a player's, a music cover, a webcam's, a link preview's,
 * one from the list of rooms. Read for their size first, and decoded no larger than their place needs. The
 * core looks at those that come from a player as well (coplay/imagecheck.h); this holds wherever they come from.
 */
object Pictures {
    /** No picture that is meant to be shown has more pixels a side. */
    const val MOST = 4096

    /** The picture, no larger than it takes to fill `shown` pixels each way; null when it is none, or absurdly large. */
    fun decode(bytes: ByteArray?, shown: Int): Bitmap? {
        if (bytes == null || bytes.isEmpty()) return null
        return try {
            val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeByteArray(bytes, 0, bytes.size, bounds)
            val sample = sample(bounds.outWidth, bounds.outHeight, shown)
            if (sample == 0) null
            else BitmapFactory.decodeByteArray(bytes, 0, bytes.size, BitmapFactory.Options().apply { inSampleSize = sample })
        } catch (_: Exception) {
            null
        } catch (_: OutOfMemoryError) {
            null // nothing is shown then
        }
    }

    /** BitmapFactory's inSampleSize for a picture of `width` x `height` shown at `shown` pixels; 0: not to be decoded. */
    fun sample(width: Int, height: Int, shown: Int): Int {
        if (width !in 1..MOST || height !in 1..MOST) return 0
        var sample = 1
        while (minOf(width, height) / (sample * 2) >= maxOf(shown, 1)) sample *= 2
        return sample
    }
}
