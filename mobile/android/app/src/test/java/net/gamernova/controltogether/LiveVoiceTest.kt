// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** The files Android's voices write (LiveVoice.kt), some of them without their length in it. */
class LiveVoiceTest {
    private fun wav(length: Int, bits: Int = 16, vararg samples: Short): ByteArray {
        val b = ByteBuffer.allocate(12 + 8 + 18 + 8 + samples.size * 2).order(ByteOrder.LITTLE_ENDIAN)
        b.put("RIFF".toByteArray()).putInt(-1).put("WAVE".toByteArray())
        b.put("fmt ".toByteArray()).putInt(18).putShort(1).putShort(1).putInt(24000).putInt(48000).putShort(2).putShort(bits.toShort()).putShort(0)
        b.put("data".toByteArray()).putInt(length)
        samples.forEach { b.putShort(it) }
        return b.array()
    }

    @Test fun `a voice's file is read, whatever it says of its length`() {
        for (length in listOf(6, -1, 0x7fffffff)) {
            val s = LiveVoice.Speech.read(wav(length, 16, 1, -2, 300))!!
            assertEquals(24000, s.rate)
            assertEquals(1, s.channels)
            assertArrayEquals(shortArrayOf(1, -2, 300), s.pcm)
        }
    }

    @Test fun `anything else is nothing`() {
        assertNull(LiveVoice.Speech.read(ByteArray(0)))
        assertNull(LiveVoice.Speech.read(ByteArray(60)))
        assertNull(LiveVoice.Speech.read(wav(0, 16)))
        assertNull(LiveVoice.Speech.read(wav(4, 8, 1, 2)))
        assertNull(LiveVoice.Speech.read(wav(4, 16, 1, 2).copyOf(30)))
    }
}
