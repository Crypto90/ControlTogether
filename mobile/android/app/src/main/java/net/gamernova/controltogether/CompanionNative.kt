// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

/**
 * The companion of the core (mobile/core/include/ctcompanion.h, cpp/jni_companion.cpp): who gets in, what each device
 * may do, and what changed since it heard last. Texts go as UTF-8. AppCompanion has the only one.
 */
object CompanionNative {
    init { Native.version() }

    /** The core's calls, on a thread of the companion's (httpPost on several). */
    interface Listener {
        fun onState(json: ByteArray)
        fun onKeep(kept: ByteArray)
        fun onSeen(what: ByteArray)
        fun onAct(press: Long, what: ByteArray, with: ByteArray)
        /** "status\nbody", or null when no answer came. */
        fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray?
    }

    external fun create(kept: ByteArray, on: Boolean, listener: Listener): Long
    external fun setOn(handle: Long, on: Boolean)
    external fun network(handle: Long, useMeet: Boolean, stun: String, meet: String, page: String)
    external fun page(handle: Long, json: ByteArray)
    external fun look(handle: Long, json: ByteArray)
    external fun picture(handle: Long, see: String, name: String, data: ByteArray)
    external fun done(handle: Long, press: Long, error: ByteArray)

    fun utf8(s: String) = s.toByteArray(Charsets.UTF_8)
}
