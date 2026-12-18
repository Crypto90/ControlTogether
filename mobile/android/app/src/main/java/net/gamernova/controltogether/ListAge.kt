// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * When a list of the looks server is worth asking for again (as web/js/friends/giftview.js GiftSource.stale()
 * and the desktop's releaseday::ListedBeforeToday()): a look comes out at 00:00 UTC of its day with its skin,
 * nameplate, emote pack and entrance, and the app runs for days, so a list from before the UTC day began, or
 * older than six hours, is old; never within a minute of a failed try.
 */
object ListAge {
    const val AGAIN_MS = 6L * 3600 * 1000
    const val RETRY_MS = 60L * 1000
    private const val DAY_MS = 24L * 3600 * 1000

    fun stale(listedAt: Long, failedAt: Long, now: Long = System.currentTimeMillis()): Boolean {
        if (now - failedAt < RETRY_MS) return false
        return listedAt <= 0 || now - listedAt > AGAIN_MS || Math.floorDiv(now, DAY_MS) != Math.floorDiv(listedAt, DAY_MS)
    }
}
