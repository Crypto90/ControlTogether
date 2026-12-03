// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import org.json.JSONObject
import java.lang.ref.WeakReference
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/**
 * Going live's settings, as the desktop keeps them (live/…, scenes/…, alerts/…, twitch/…,
 * twitch_elements/…, viewer_actions/…: the same keys, web/js/live/bridge.js): one JSON object in
 * the app's preferences (one for each setting set, as the desktop's profiles), handed to every live
 * page whenever anything changes. The secrets (the
 * stream keys, the Twitch login) never go there: they are encrypted with a key that lives in the
 * Android Keystore and never leaves it, and the settings only note that one is saved
 * ("live/<name>_saved"), as the desktop's LiveController does. Nothing secret is ever logged.
 */
object LiveSettings {
    /** The secrets' place: this installation's, whatever the setting set. */
    private const val PREFS = "controltogether_live"
    /** The settings: in the app's own preferences, so that each setting set has its own (Sets.kt). */
    private const val SETTINGS = "controltogether"
    private const val STORE = "live_settings"
    private val lock = Any()
    private val main = Handler(Looper.getMainLooper())

    /** What the app reads itself, with the desktop's defaults (gui/src/livecontroller.cpp kKeys). */
    val defaults: Map<String, Any> = mapOf(
        "live/service" to "twitch",
        "live/server" to "",
        "live/quality" to "720p30",
        "live/video_kbps" to 0,
        "live/overlays" to true,
        "live/voices" to true,
        "live/own_mic" to true,
        "live/game_level" to 100,
        "live/voices_level" to 100,
        "live/mic_level" to 100,
        "live/leave_me_out" to false,
        "scenes/look" to "",
    )

    /** Where the keys are kept, in the words of the desktop's settings page ("Kept in %1"). */
    const val keyStore = "the Android Keystore"

    /** Live pages and the app's own parts that want every change (on the main thread). */
    private val pages = ArrayList<WeakReference<LivePage>>()
    private val watchers = ArrayList<() -> Unit>()

    private fun stored(context: Context): JSONObject {
        val text = context.getSharedPreferences(SETTINGS, Context.MODE_PRIVATE).getString(STORE, null) ?: return JSONObject()
        return runCatching { JSONObject(text) }.getOrDefault(JSONObject())
    }

    /** The defaults and what was changed. */
    private fun merged(context: Context): JSONObject {
        val out = JSONObject()
        synchronized(lock) {
            defaults.forEach { (k, v) -> out.put(k, v) }
            val s = stored(context)
            s.keys().forEach { out.put(it, s.get(it)) }
        }
        return out
    }

    /** Every setting: the defaults, what was changed, and what the app knows itself. */
    fun all(context: Context): JSONObject {
        val out = merged(context)
        // The scenes' app name may be hidden only by a supporter (scenes/show_brand)
        out.put("live/supporter", supporterValid(context))
        return out
    }

    fun get(context: Context, key: String): Any? =
        if (key == "live/supporter") supporterValid(context) else merged(context).opt(key)?.takeIf { it != JSONObject.NULL }

    fun string(context: Context, key: String): String = get(context, key)?.toString() ?: ""

    fun bool(context: Context, key: String): Boolean = when (val v = get(context, key)) {
        is Boolean -> v
        is Number -> v.toInt() != 0
        is String -> v == "true"
        else -> false
    }

    fun int(context: Context, key: String): Int = when (val v = get(context, key)) {
        is Number -> v.toInt()
        is String -> v.toDoubleOrNull()?.toInt() ?: 0
        is Boolean -> if (v) 1 else 0
        else -> 0
    }

    /** Keeps a setting (null removes it: the default again) and tells every live page. */
    fun set(context: Context, key: String, value: Any?) {
        if (key.isEmpty() || key.length > 160) return
        synchronized(lock) {
            val o = stored(context)
            if (value == null || value == JSONObject.NULL) o.remove(key) else o.put(key, value)
            context.getSharedPreferences(SETTINGS, Context.MODE_PRIVATE).edit().putString(STORE, o.toString()).apply()
        }
        changed(context)
    }

    /** Every live page gets the settings anew, and the app's parts hear of it. */
    fun changed(context: Context) {
        val app = context.applicationContext
        main.post {
            val now = all(app)
            pages.removeAll { it.get() == null }
            pages.forEach { it.get()?.settings(now) }
            watchers.toList().forEach { it() }
        }
    }

    fun listen(page: LivePage) {
        pages.removeAll { it.get() == null || it.get() === page }
        pages.add(WeakReference(page))
    }

    fun watch(f: () -> Unit) {
        watchers.add(f)
    }

    // The supporter key checked offline (its signature and date), at most once a minute or when it changes
    private var supporterKeySeen = ""
    private var supporterAt = 0L
    private var supporterOk = false

    private fun supporterValid(context: Context): Boolean = synchronized(lock) {
        val key = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE).getString("supporter_key", "") ?: ""
        val now = System.currentTimeMillis()
        if (key != supporterKeySeen || now - supporterAt > 60_000) {
            supporterKeySeen = key
            supporterAt = now
            supporterOk = key.isNotEmpty() && runCatching { JSONObject(Native.supporterCheck(key)).optBoolean("valid") }.getOrDefault(false)
        }
        supporterOk
    }

    // ---- the secrets: AES-GCM with a key in the Android Keystore

    /** The store's name for a secret of the pages ("stream-key-twitch" -> "live-stream-key-twitch"). */
    private fun account(name: String): String? = when (name) {
        "stream-key-twitch" -> "live-stream-key-twitch"
        "stream-key-custom" -> "live-stream-key-custom"
        "twitch" -> "twitch-login"
        else -> null
    }

    private const val KEY_ALIAS = "controltogether-live"

    private fun secretKey(): SecretKey {
        val ks = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        (ks.getEntry(KEY_ALIAS, null) as? KeyStore.SecretKeyEntry)?.let { return it.secretKey }
        val gen = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore")
        gen.init(
            KeyGenParameterSpec.Builder(KEY_ALIAS, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setKeySize(256)
                .build()
        )
        return gen.generateKey()
    }

    /** Keeps a secret ("" removes it) and notes whether one is saved. False if the store refused it. */
    fun saveSecret(context: Context, name: String, value: String): Boolean {
        val account = account(name) ?: return false
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val trimmed = value.trim()
        var ok = true
        if (trimmed.isEmpty()) {
            prefs.edit().remove("secret_$account").apply()
        } else {
            ok = runCatching {
                val cipher = Cipher.getInstance("AES/GCM/NoPadding")
                cipher.init(Cipher.ENCRYPT_MODE, secretKey())
                val sealed = cipher.doFinal(trimmed.toByteArray(Charsets.UTF_8))
                val text = Base64.encodeToString(cipher.iv, Base64.NO_WRAP) + ":" + Base64.encodeToString(sealed, Base64.NO_WRAP)
                prefs.edit().putString("secret_$account", text).apply()
            }.isSuccess
        }
        set(context, "live/${name}_saved", trimmed.isNotEmpty() && ok)
        return ok
    }

    fun secret(context: Context, name: String): String {
        val account = account(name) ?: return ""
        val text = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString("secret_$account", null) ?: return ""
        return runCatching {
            val (iv, sealed) = text.split(":", limit = 2).map { Base64.decode(it, Base64.NO_WRAP) }
            val cipher = Cipher.getInstance("AES/GCM/NoPadding")
            cipher.init(Cipher.DECRYPT_MODE, secretKey(), GCMParameterSpec(128, iv))
            String(cipher.doFinal(sealed), Charsets.UTF_8)
        }.getOrDefault("")
    }
}
