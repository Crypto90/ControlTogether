// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * The stream scenes' looks, the native side (cpp/looks_jni.cpp over the core's ctlooks.h): a look
 * pack checked as the desktop checks it and installed from a file, the installed looks listed, one
 * removed, and the looks this installation holds a proof of. JSON answers come as UTF-8 bytes.
 */
object LooksNative {
    init {
        Native.version() // the library is loaded with Native
    }

    /** Checks and installs the pack in `path` into `folder` (`expect`: the id asked for, or ""): {"ok", "meta" | "error"}. */
    external fun installPath(path: String, folder: String, expect: String): ByteArray

    /** {id: meta} of the looks installed in `folder` (ctlooks.h ct_looks_installed). */
    external fun installed(folder: String): ByteArray

    external fun remove(folder: String, id: String): Boolean

    /** The ids of the looks the proofs (one per line) cover for this installation, comma separated. */
    external fun proven(proofs: String, seed: ByteArray): String

    /** Whether the project's looks need their proof (or a supporter key) from now on. */
    external fun proofsNeeded(): Boolean
}
