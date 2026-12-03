// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.util.Base64
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.security.KeyStore
import java.security.cert.X509Certificate
import kotlin.concurrent.thread

/** A console of the PSN account that allows Remote Play (ct_psn_consoles): its id on PSN, its name. */
data class PsnConsole(val duid: String, val name: String, val ps5: Boolean)

/**
 * One's own PS5 or PS4 away from home, through PSN, as the desktop app's "Play via PSN": the
 * sign-in's tokens kept (with the app's other settings, as it keeps its secrets), the access token
 * made anew from the refresh token when it runs out, the account's consoles from PSN, and which of
 * the consoles registered here PSN reaches: a PS5 of the same name that allows Remote Play, a PS4
 * as the account's main PS4 (the desktop's rules). One for the app ([get]); its state is Compose
 * state for the start page.
 */
class PsnAway private constructor(context: Context) {
    companion object {
        @Volatile private var one: PsnAway? = null
        fun get(context: Context): PsnAway = one ?: synchronized(this) { one ?: PsnAway(context.applicationContext).also { one = it } }

        const val EXPIRED = "Your PSN sign-in has run out. Sign in with PlayStation again."
    }

    private val prefs = context.getSharedPreferences("controltogether", Context.MODE_PRIVATE)
    private val caFile = File(context.filesDir, "psn-certificates.pem")
    private val main = Handler(Looper.getMainLooper())

    /** Signed in to PSN (a refresh token kept). */
    var signedIn by mutableStateOf((prefs.getString("psn_refresh_token", "") ?: "").isNotEmpty())
        private set
    /** The account's consoles that allow Remote Play, as PSN last listed them. */
    var consoles by mutableStateOf(loadConsoles())
        private set
    /** Why the list or the sign-in did not work just now; "" when it did. */
    var note by mutableStateOf("")
        private set

    private var listedAt = 0L
    @Volatile private var listing = false

    /** The account id (base64 of 8 bytes) of the account signed in, as registering keeps it too. */
    val accountId: String get() = prefs.getString("psn_account_id", "") ?: ""

    /** Signed in (Psn.signIn): the account id and the tokens kept, the account's consoles asked anew. */
    fun keep(s: Psn.SignedIn) {
        prefs.edit().putString("psn_account_id", s.accountId).apply()
        save(s.tokens)
        signedIn = true
        note = ""
        update(force = true)
    }

    /** Signs out of PSN here: the tokens and the list go (the account id stays for registering). */
    fun signOut() {
        prefs.edit().remove("psn_access_token").remove("psn_refresh_token").remove("psn_token_expiry").remove("psn_consoles").apply()
        signedIn = false
        consoles = emptyList()
        note = ""
    }

    private fun save(t: Psn.Tokens) {
        prefs.edit().putString("psn_access_token", t.access).putString("psn_refresh_token", t.refresh)
            .putLong("psn_token_expiry", t.expiresAt).apply()
    }

    /**
     * A fresh access token, made anew from the refresh token when it ends within a minute (as the
     * desktop's). Blocking. Throws with the words to show: not signed in, PSN unreachable, or the
     * sign-in run out (then it signs out, as the desktop does).
     */
    @Synchronized
    fun freshToken(): String {
        val refresh = prefs.getString("psn_refresh_token", "") ?: ""
        if (refresh.isEmpty()) throw IllegalStateException("Sign in with PlayStation first: away from home goes through PSN.")
        val access = prefs.getString("psn_access_token", "") ?: ""
        if (access.isNotEmpty() && prefs.getLong("psn_token_expiry", 0) - 60_000 > System.currentTimeMillis()) return access
        val t = try {
            Psn.refresh(refresh)
        } catch (e: Psn.Refused) {
            if (e.status == 400 || e.status == 401) {
                main.post { signOut(); note = EXPIRED }
                throw IllegalStateException(EXPIRED)
            }
            throw IllegalStateException("PSN did not make a new sign-in token (${e.status}). Try again in a moment.")
        } catch (e: Exception) {
            throw IllegalStateException("PSN could not be reached. Check the internet connection, then try again.")
        }
        save(t)
        return t.access
    }

    /** The account's consoles anew from PSN, in the background (at most once a minute unless forced). */
    fun update(force: Boolean = false) {
        if (!signedIn || listing || (!force && System.currentTimeMillis() - listedAt < 60_000)) return
        listing = true
        thread(name = "ct-psn-consoles") {
            val result = runCatching {
                certificates()
                val text = String(Native.psnConsoles(freshToken()), Charsets.UTF_8)
                if (text.startsWith("!")) throw IllegalStateException(text.substring(1))
                text
            }
            main.post {
                listing = false
                listedAt = System.currentTimeMillis()
                result.onSuccess { text ->
                    consoles = parse(text)
                    prefs.edit().putString("psn_consoles", text).apply()
                    note = ""
                }.onFailure { note = it.message ?: "" }
            }
        }
    }

    /** How PSN reaches a console registered here: the id of the PS5 of that name, "" for a PS4 (the account's main PS4), or null. */
    fun duidFor(c: MyConsole): String? {
        if (!signedIn) return null
        if (!c.ps5) return ""
        val name = c.name.trim()
        return consoles.firstOrNull { it.ps5 && name.isNotEmpty() && it.name.trim().equals(name, ignoreCase = true) }?.duid
    }

    /** Playing a console registered here away from home: the session (ConsoleSession.away), or null when PSN does not reach it. */
    fun session(c: MyConsole, q: OwnSettings.Quality, micAtStart: Boolean, onRumble: (Int, Int) -> Unit, onEffect: (JSONObject) -> Unit): ConsoleSession? {
        val duid = duidFor(c) ?: return null
        return ConsoleSession.away(c, duid, accountId, token = { certificates(); freshToken() }, q, micAtStart, onRumble, onEffect)
    }

    /**
     * How PSN registers a console found on this network by itself (the desktop's "Register by itself"):
     * the id of the PS5 of that name, "" for a PS4 (the account's main PS4), or null.
     */
    fun registerDuid(f: FoundConsole): String? {
        if (!signedIn) return null
        if (!f.ps5) return ""
        val name = f.name.trim()
        return consoles.firstOrNull { it.ps5 && name.isNotEmpty() && it.name.trim().equals(name, ignoreCase = true) }?.duid
    }

    /** Registers a console through PSN, without the PIN: its registration as JSON. Blocking; throws with the words to show. */
    fun register(f: FoundConsole): String {
        val duid = registerDuid(f) ?: throw IllegalStateException("PSN does not know this console. Check that Remote Play is allowed on it.")
        certificates()
        val answer = OwnNative.consoleRegisterPsn(freshToken(), accountId, duid, f.ps5, f.name)
        if (answer.startsWith("!")) throw IllegalStateException(answer.substring(1))
        return answer
    }

    private fun loadConsoles(): List<PsnConsole> = parse(prefs.getString("psn_consoles", "[]") ?: "[]")

    private fun parse(text: String): List<PsnConsole> = runCatching {
        val a = JSONArray(text)
        (0 until a.length()).map { a.getJSONObject(it) }.map { PsnConsole(it.optString("duid"), it.optString("name"), it.optBoolean("ps5", true)) }
    }.getOrDefault(emptyList())

    @Volatile private var certificatesSet = false

    /**
     * The certificates PSN's servers are checked against (the console library's curl with OpenSSL
     * finds none on Android by itself): the system's trusted ones (not the user's, as apps trust
     * them), written once a start as one PEM file.
     */
    @Synchronized
    private fun certificates() {
        if (certificatesSet) return
        runCatching {
            val store = KeyStore.getInstance("AndroidCAStore").apply { load(null) }
            val pem = StringBuilder()
            for (alias in store.aliases()) {
                if (!alias.startsWith("system:")) continue
                val cert = store.getCertificate(alias) as? X509Certificate ?: continue
                pem.append("-----BEGIN CERTIFICATE-----\n")
                pem.append(Base64.encodeToString(cert.encoded, Base64.NO_WRAP).chunked(64).joinToString("\n"))
                pem.append("\n-----END CERTIFICATE-----\n")
            }
            caFile.writeText(pem.toString())
            Native.psnCaFile(caFile.absolutePath)
            certificatesSet = true
        }
    }
}
