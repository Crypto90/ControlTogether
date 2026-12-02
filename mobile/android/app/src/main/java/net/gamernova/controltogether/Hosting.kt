// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.net.ConnectivityManager
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.Inet4Address
import java.net.URL
import kotlin.concurrent.thread

/** Somebody who knocks while friends are let in by hand. */
data class Knock(val id: String, val name: String)

/** Who is here while sharing from this device. */
data class HostRoom(
    val mode: String = "together",
    val locked: Boolean = false,
    val players: List<Player> = emptyList(),
    val pending: List<Knock> = emptyList(),
)

/**
 * Sharing one's own console or game computer with friends from this device (ct_host_*): the
 * desktop app's Host page in short. The session plays on as before; its picture and sound go to
 * the guests too, and everybody's controllers, mixed, go to the console.
 */
class HostShare(private val context: Context, name: String, avatar: ByteArray?, maxGuests: Int, ask: Boolean) : HostListener {
    private var handle = Native.hostNew(name, avatar, maxGuests, ask, this)
    private val _room = MutableStateFlow(HostRoom())
    val room: StateFlow<HostRoom> = _room
    private val _chat = MutableStateFlow<List<ChatLine>>(emptyList())
    val chat: StateFlow<List<ChatLine>> = _chat
    private val _invite = MutableStateFlow("")
    val invite: StateFlow<String> = _invite
    private val _problem = MutableStateFlow("")
    val problem: StateFlow<String> = _problem

    /** Starts sharing what `session` plays; the invite comes into `invite`. */
    fun start(session: ConsoleSession) {
        val h = handle
        if (h == 0L) {
            _problem.value = "Sharing could not start here."
            return
        }
        thread(name = "ct-host-start") {
            val answer = Native.hostStart(h, localAddress())
            if (answer.startsWith("!")) {
                _problem.value = answer.substring(1)
                return@thread
            }
            _invite.value = Rooms.shown(answer)
            session.shareWith(h)
        }
    }

    fun mode(m: Int) { if (handle != 0L) Native.hostMode(handle, m) }
    fun admit(k: Knock, allow: Boolean) { if (handle != 0L) Native.hostAdmit(handle, k.id, allow) }
    fun kick(slot: Int) { if (handle != 0L) Native.hostKick(handle, slot) }
    fun lock(on: Boolean) { if (handle != 0L) Native.hostLock(handle, on) }
    fun say(text: String) { if (handle != 0L && text.isNotBlank()) Native.hostChat(handle, text.trim()) }

    fun close() {
        val h = handle
        handle = 0L
        if (h != 0L) thread(name = "ct-host-end") { Native.hostFree(h) }
    }

    /** This device's address on its Wi-Fi or wired network, for friends at home; the meeting point finds it for the rest. */
    private fun localAddress(): String = runCatching {
        val cm = context.getSystemService(ConnectivityManager::class.java)
        val props = cm.getLinkProperties(cm.activeNetwork) ?: return ""
        props.linkAddresses.map { it.address }.firstOrNull { it is Inet4Address && !it.isLoopbackAddress }?.hostAddress ?: ""
    }.getOrDefault("")

    override fun onState(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val pl = o.optJSONArray("players")
        val players = (0 until (pl?.length() ?: 0)).map { pl!!.getJSONObject(it) }.map {
            Player(it.optInt("slot"), it.optString("name"), it.optBoolean("host"), it.optBoolean("inControl"), it.optBoolean("canControl"),
                it.optInt("controller"), it.optBoolean("web"), false, false, it.optInt("battery", 255), it.optInt("media"), "")
        }
        val pe = o.optJSONArray("pending")
        val pending = (0 until (pe?.length() ?: 0)).map { pe!!.getJSONObject(it) }.map { Knock(it.optString("id"), it.optString("name")) }
        _room.value = HostRoom(o.optString("mode"), o.optBoolean("locked"), players, pending)
    }

    override fun onChat(json: ByteArray) {
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        val line = ChatLine(seq = o.optInt("seq"), up = 0, slot = o.optInt("slot"), name = o.optString("name"), text = o.optString("text"),
            own = o.optBoolean("own"), history = false, reply = 0, embed = null)
        _chat.value = (_chat.value.filterNot { it.seq == line.seq } + line).takeLast(200)
    }

    override fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray? = runCatching {
        val c = URL(url).openConnection() as HttpURLConnection
        c.requestMethod = "POST"
        c.connectTimeout = timeoutMs
        c.readTimeout = timeoutMs
        c.doOutput = true
        c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
        c.setRequestProperty("User-Agent", "ControlTogether-Android/${BuildConfig.VERSION_NAME}")
        c.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
        val status = c.responseCode
        val stream = if (status >= 400) c.errorStream else c.inputStream
        val text = stream?.use { it.readBytes().take(64 * 1024).toByteArray() } ?: ByteArray(0)
        c.disconnect()
        "$status\n".toByteArray() + text
    }.getOrNull()
}
