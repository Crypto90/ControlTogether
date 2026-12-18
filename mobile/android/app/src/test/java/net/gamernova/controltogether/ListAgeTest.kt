// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.Instant

/** A look that came out while the app ran (Coffee House, 2026-12-18): its emotes and entrance listed at once. */
class ListAgeTest {
    private fun at(text: String) = Instant.parse(text).toEpochMilli()

    @Test
    fun newDayOrSixHours() {
        val listed = at("2026-12-17T23:50:00Z")
        assertFalse(ListAge.stale(listed, 0, at("2026-12-17T23:59:00Z")))
        assertTrue("a new UTC day: a look came out", ListAge.stale(listed, 0, at("2026-12-18T00:01:00Z")))
        assertTrue("six hours", ListAge.stale(at("2026-12-18T00:10:00Z"), 0, at("2026-12-18T06:11:00Z")))
        assertTrue("never listed", ListAge.stale(0, 0, at("2026-12-18T00:01:00Z")))
    }

    @Test
    fun aFailedTryWaitsAMinute() {
        val now = at("2026-12-18T00:01:00Z")
        assertFalse(ListAge.stale(0, now - 30_000, now))
        assertTrue(ListAge.stale(0, now - 61_000, now))
    }
}
