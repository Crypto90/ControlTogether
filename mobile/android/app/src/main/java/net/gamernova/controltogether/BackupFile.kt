// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import java.io.OutputStream

/** A backup of the friends on its way into the file chosen in the system's window (MainActivity.saveBackup). */
internal object BackupFile {
    /**
     * Writes `text` and says whether all of it is there (null: Android ended the app behind the window, and the text
     * is gone). If not, nothing is left that only looks like a backup: what was written in part and the empty file
     * the window made go. A file from before that was chosen again stays while nothing was written to it.
     * `size`: the file's, null where the place it is in does not say.
     */
    fun write(text: String?, open: () -> OutputStream?, size: () -> Long?, delete: () -> Unit): Boolean {
        var opened = false
        val done = text != null && runCatching {
            open()!!.use {
                opened = true
                it.write(text.toByteArray(Charsets.UTF_8))
            }
        }.isSuccess
        if (!done && (opened || runCatching(size).getOrNull() == 0L)) runCatching(delete)
        return done
    }
}
