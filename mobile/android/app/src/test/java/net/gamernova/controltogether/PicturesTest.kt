// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/** Pictures from other people: none larger than any device draws, and no larger than shown (Pictures). */
class PicturesTest {
    @Test
    fun whatTheAppsSendIsDrawnAsItIs() {
        assertEquals("a player's picture at 40 dp of a sharp screen", 1, Pictures.sample(256, 256, 140))
        assertEquals("a webcam's in its tile", 1, Pictures.sample(640, 360, 384))
        assertEquals("and filling the screen", 1, Pictures.sample(1920, 1080, 2400))
    }

    @Test
    fun largerThanShownIsReadSmaller() {
        assertEquals(2, Pictures.sample(1024, 1024, 400))
        assertEquals(8, Pictures.sample(1024, 1024, 100))
        assertEquals("its shorter side still fills the place", 1, Pictures.sample(4000, 200, 150))
        assertEquals("a place without a size", 1024, Pictures.sample(1024, 1024, 0))
    }

    @Test
    fun absurdSizesAreNotDecoded() {
        assertEquals(0, Pictures.sample(12000, 12000, 100))
        assertEquals(0, Pictures.sample(4097, 1, 100))
        assertEquals(0, Pictures.sample(1, 65535, 100))
        assertEquals("no picture: BitmapFactory says -1", 0, Pictures.sample(-1, -1, 100))
        assertEquals(0, Pictures.sample(0, 100, 100))
    }

    @Test
    fun nothingIsNoPicture() {
        assertNull(Pictures.decode(null, 100))
        assertNull(Pictures.decode(ByteArray(0), 100))
    }
}
