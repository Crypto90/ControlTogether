// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONObject
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit

/** What has been seen so far, or not yet ("Picture and sound arrive"). */
data class TryCheck(val text: String, val done: Boolean)

/** What "Try it with another device" shows now: the words come from the core (coplay/tryroom.h), the same in every app. */
data class TryCard(
    /** "scan", "here", "works", "home", "failed" or "offline". */
    val kind: String = "scan",
    val title: String = "Be your own first friend",
    val text: String = "",
    /** The link to open on the other device, and its QR code, row by row ("0101…"); empty until the room is open. */
    val link: String = "",
    val qr: List<String> = emptyList(),
    val steps: List<HelpStep> = emptyList(),
    val checks: List<TryCheck> = emptyList(),
    /** Why it could not start; empty while all is well. */
    val problem: String = "",
) {
    /** It got in, over the internet or at home. */
    val good: Boolean get() = problem.isEmpty() && (kind == "works" || kind == "home")
    /** There is a code to scan (or one that has done its work). */
    val scans: Boolean get() = problem.isEmpty() && kind != "failed" && kind != "offline"

    companion object {
        /** The core's state (ct_host_try), or null for another one. */
        fun parse(o: JSONObject): TryCard? {
            if (!o.optBoolean("try")) return null
            val rows = o.optJSONArray("qr")
            val checks = o.optJSONArray("checks")
            return TryCard(
                kind = o.optString("kind").ifEmpty { "scan" }, title = o.optString("title"), text = o.optString("text"), link = o.optString("link"),
                qr = (0 until (rows?.length() ?: 0)).map { rows!!.optString(it) },
                steps = helpSteps(o.optJSONArray("steps")),
                checks = (0 until (checks?.length() ?: 0)).mapNotNull { checks!!.optJSONObject(it) }.map { TryCheck(it.optString("text"), it.optBoolean("done")) },
            )
        }
    }
}

/**
 * "Try it with another device", as the desktop's "Try it with your phone" (phonetry.h): a small room of
 * its own with a test picture (ct_host_try), which another phone or a computer joins in its web browser
 * as a friend would. It is made and set up as sharing is (setUpHost: the servers, the relay, the ports,
 * the router), so what works here works for friends. Never beside a room or a session: those have the
 * ports. One of these is one room; close() closes it.
 *
 * @param demo for the UI pictures: what it shows, with no room and no network
 */
class TryOut(private val context: Context, private val keep: Keep, private val name: String, private val demo: TryCard? = null) : HostListener {
    private val _card = MutableStateFlow(demo ?: TryCard())
    val card: StateFlow<TryCard> = _card
    /** The core's host; only `work` touches it. */
    private var handle = 0L
    @Volatile private var closed = false

    fun start() {
        if (demo != null) return
        work {
            if (closed) return@work
            val h = Native.hostNew(name, null, 1, 0, this)
            if (h == 0L) {
                _card.value = TryCard(problem = "This cannot be tried here.")
                return@work
            }
            handle = h
            // A relay that cannot be used is no reason not to try: sharing goes on without it too
            setUpHost(context, keep, h)?.let { AppLog.w("Try it: the relay: $it") }
            val why = HostNative.text(HostNative.tryStart(h))
            if (why.isNotEmpty()) _card.value = TryCard(problem = why)
        }
    }

    fun close() {
        if (closed) return
        closed = true
        if (demo != null) return
        work {
            val h = handle
            handle = 0L
            if (h != 0L) Native.hostFree(h) // no news after this
        }
    }

    override fun onState(json: ByteArray) {
        if (closed) return
        val o = runCatching { JSONObject(String(json, Charsets.UTF_8)) }.getOrNull() ?: return
        TryCard.parse(o)?.let { _card.value = it }
    }

    override fun httpPost(url: String, body: String, timeoutMs: Int): ByteArray? = SettingsNative.httpPoster.httpPost(url, body, timeoutMs)

    // It is no session: nobody writes, talks or plays in it
    override fun onChat(json: ByteArray) {}
    override fun onAudio(stream: Int, pcm: ShortArray, count: Int, channels: Int, rate: Int) {}
    override fun onBlob(hash: String, data: ByteArray) {}
    override fun onKeyframe() {}
    override fun onCam(slot: Int, jpeg: ByteArray) {}
    override fun onPointer(slot: Int, buttons: Int, x: Int, y: Int, wheel: Int, gone: Boolean) {}
    override fun onMarks(json: ByteArray) {}
    override fun onEvent(json: ByteArray) {}
    override fun onEmote(json: ByteArray) {}

    companion object {
        @Volatile private var worker: ExecutorService? = null

        /** One after the other: the next try, and sharing after it, find the ports let go by the one before. */
        private fun work(f: () -> Unit) {
            val w = worker ?: synchronized(this) {
                worker ?: Executors.newSingleThreadExecutor { r -> Thread(r, "ct-try").apply { isDaemon = true } }.also { worker = it }
            }
            w.execute(f)
        }

        /** Before sharing takes the ports: waits until a try just closed has let go of them. Not on the main thread. */
        fun waitClosed() {
            val w = worker ?: return
            runCatching { w.submit(Runnable { }).get(5, TimeUnit.SECONDS) }
        }

        /** The UI pictures' states, in the core's words (coplay/src/tryroom.cpp for a device); nothing of it leads anywhere. */
        fun demoCard(kind: String): TryCard = when (kind) {
            "works" -> TryCard(
                kind = "works", title = "It works: your friends can get in", link = DEMO_LINK, qr = DEMO_QR,
                text = "Your other device saw the test picture, and its buttons arrived here. A friend comes in the same way.",
                checks = listOf(TryCheck("Joined over the internet", true), TryCheck("Picture and sound arrive", true), TryCheck("Its buttons arrive here", true)),
            )
            "failed" -> TryCard(
                kind = "failed", title = "Your other device could not get in", link = DEMO_LINK, qr = DEMO_QR,
                text = "It found this device, but could not connect. Mobile networks are the hardest case: a friend at home often gets in all the same. What helps:",
                steps = DEMO_STEPS.drop(1),
            )
            else -> TryCard(
                title = "Be your own first friend", link = DEMO_LINK, qr = DEMO_QR,
                text = "No game and no friend needed. A test picture runs here, and another phone or a computer of yours joins it as a friend would.",
                steps = listOf(
                    HelpStep("Take another phone and switch off its Wi-Fi", "Then it comes over the internet, like a friend."),
                    HelpStep("Scan the code with its camera", "Or open the link on a computer."),
                    HelpStep("Press Join, then any button on its screen", ""),
                ),
            )
        }

        /** A link in the right form that leads to nobody. */
        const val DEMO_LINK = "https://play.controltogether.com/#AbCdEfGh?n=Alex"

        /** What helps a friend who could not get in, as the core says it to a host without a key whose router did not answer. */
        val DEMO_STEPS = listOf(
            HelpStep("Are they on mobile data?", "Home Wi-Fi usually works."),
            HelpStep("Open two ports on your router", "UDP 9410 and 9411 to this device. Your router did not do it by itself."),
            HelpStep("Share through a relay", "Then everybody gets in, whatever the routers do. The project's is for supporters."),
        )

        /** DEMO_LINK as the core draws it (third-party/qrcodegen). */
        private val DEMO_QR = """
            111111100010111001100010001111111
            100000101110000000100010101000001
            101110101100101010001111001011101
            101110101111001110101001001011101
            101110100111101111001101101011101
            100000100111010101010100101000001
            111111101010101010101010101111111
            000000001101001110011011000000000
            100000101011111001011011111001110
            001110001001111111110011100011100
            000011111101011101000100010010100
            011010010110110101101010110111111
            110101110000010101000000101110000
            001101001100110000100101001100111
            010010111110011111001010011101010
            101000010100010010001001010111101
            101101111101001111000011010110101
            100011011100001110111101011001101
            011001111101011101110101001101111
            001111010001011010011000101011110
            010011100100111100110010010111011
            110110000101011000000111101110100
            100100111000001000010010100011110
            100010010101010110011000100001110
            111101110101101010001000111111011
            000000001110111111011010100010101
            111111100100000101000111101010110
            100000100001001011111001100011110
            101110100100001010000010111111011
            101110100111011000100010110110111
            101110100011000101011100010111011
            100000100101101000100000010111100
            111111101110000101011011111100110
        """.trimIndent().lines()
    }
}
