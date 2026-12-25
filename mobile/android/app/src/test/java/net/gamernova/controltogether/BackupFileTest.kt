// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.io.OutputStream
import java.io.RandomAccessFile
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** A backup of the friends is written as a whole, or nothing of it is left; an older one stays while nothing was written (BackupFile). */
class BackupFileTest {
    private var deleted = 0
    private val broken = object : OutputStream() {
        override fun write(b: Int) = throw IOException("full")
    }

    private fun write(text: String?, size: Long?, open: () -> OutputStream?) = BackupFile.write(text, open, { size }, { deleted++ })

    @Test
    fun writtenAsAWhole() {
        val out = ByteArrayOutputStream()
        assertTrue(write("sealed", 0) { out })
        assertEquals("sealed", out.toString("UTF-8"))
        assertEquals(0, deleted)
    }

    @Test
    fun whatWasWrittenInPartGoes() {
        assertFalse(write("sealed", 3) { broken })
        assertEquals(1, deleted)
    }

    @Test
    fun theEmptyFileTheWindowMadeGoes() {
        assertFalse(write(null, 0) { throw AssertionError("nothing to write") })
        assertFalse(write("sealed", 0) { throw IOException("offline") })
        assertFalse(write("sealed", 0) { null })
        assertEquals(3, deleted)
    }

    @Test
    fun anOlderBackupChosenAgainStays() {
        assertFalse(write(null, 4000) { throw AssertionError("nothing to write") })
        assertFalse(write("sealed", 4000) { throw IOException("offline") })
        assertFalse(write("sealed", 4000) { null })
        // The place does not say how large it is, or cannot be asked: not deleted either
        assertFalse(write(null, null) { null })
        assertFalse(BackupFile.write(null, { null }, { throw IOException("offline") }, { deleted++ }))
        assertEquals(0, deleted)
    }

    @Test
    fun nothingOfALongerOneStaysBehindIt() {
        val file = File.createTempFile("backup", null)
        try {
            file.writeText("an older and longer backup")
            // Opened where it begins, as it is: a place that does not know to write a file anew
            RandomAccessFile(file, "rw").use { f -> assertTrue(write("sealed", file.length()) { FileOutputStream(f.fd) }) }
            assertEquals("sealed", file.readText())
            // One that cannot be made empty stays as it was
            file.writeText("an older and longer backup")
            RandomAccessFile(file, "r").use { f -> assertFalse(write("sealed", file.length()) { FileOutputStream(f.fd) }) }
            assertEquals("an older and longer backup", file.readText())
            assertEquals(0, deleted)
        } finally {
            file.delete()
        }
    }
}
