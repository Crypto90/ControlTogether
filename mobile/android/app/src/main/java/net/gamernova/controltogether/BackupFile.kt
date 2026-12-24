// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import java.io.FileOutputStream
import java.io.IOException
import java.io.OutputStream

/** A backup of the friends on its way into the file chosen in the system's window (MainActivity.saveBackup). */
internal object BackupFile {
    /**
     * Writes `text` and says whether all of it is there (null: Android ended the app behind the window, and the text
     * is gone). If not, nothing is left that only looks like a backup: what was written in part and the empty file
     * the window made go. A file from before that was chosen again stays while nothing was written to it, also
     * where a longer one cannot be made empty first: its end would stay behind the backup.
     * `size`: the file's, null where the place it is in does not say.
     */
    fun write(text: String?, open: () -> OutputStream?, size: () -> Long?, delete: () -> Unit): Boolean {
        var opened = false
        val done = text != null && runCatching {
            val bytes = text.toByteArray(Charsets.UTF_8)
            open()!!.use {
                if (it is FileOutputStream && left(it) > bytes.size) throw IOException("the file from before stays")
                opened = true
                it.write(bytes)
            }
        }.isSuccess
        if (!done && (opened || runCatching(size).getOrNull() == 0L)) runCatching(delete)
        return done
    }

    /** What is left of a file from before once it was made empty: not every place does that when it opens one. 0 for a pipe, which has none. */
    private fun left(file: FileOutputStream): Long {
        runCatching { file.channel.truncate(0) }
        return runCatching { file.channel.size() }.getOrDefault(0)
    }
}
