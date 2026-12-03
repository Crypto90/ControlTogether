// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.content.Context
import android.os.Build
import android.util.Log
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.Executors

/**
 * The app's log, as the desktop's log folder (Settings › Updates & logs): what happens (joining,
 * hosting, updates, what went wrong, a crash's trace) in a file of its own, the last run's kept as
 * well, and Android's own lines about this app (logcat) put next to it when it is read. "Hide
 * personal details" leaves addresses, invites and IDs out of what is shown and shared; "Detailed
 * logs" writes much more.
 */
object AppLog {
    private const val TAG = "ControlTogether"
    private const val MAX = 512 * 1024
    private val writer = Executors.newSingleThreadExecutor { r -> Thread(r, "ct-log").apply { isDaemon = true } }
    private val time = SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US)
    @Volatile private var file: File? = null
    @Volatile var verbose = false

    /** At the start: the last run's log moves aside, a crash is written down before the app goes. */
    fun start(context: Context) {
        if (file != null) return
        val dir = File(context.filesDir, "logs").apply { mkdirs() }
        val now = File(dir, "controltogether.log")
        if (now.exists()) now.renameTo(File(dir, "controltogether.previous.log"))
        file = now
        verbose = Options(context).logVerbose
        i("ControlTogether ${BuildConfig.VERSION_NAME} (core ${runCatching { Native.version() }.getOrDefault("?")}) on " +
            "${Build.MANUFACTURER} ${Build.MODEL}, Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})")
        val before = Thread.getDefaultUncaughtExceptionHandler()
        Thread.setDefaultUncaughtExceptionHandler { thread, e ->
            // Written at once, on this thread: the app is about to go
            runCatching { append("E", "The app stopped: ${Log.getStackTraceString(e)} (thread ${thread.name})") }
            before?.uncaughtException(thread, e)
        }
    }

    fun i(text: String) = write("I", text)
    fun w(text: String) = write("W", text)
    fun e(text: String) = write("E", text)
    /** Only with Detailed logs. */
    fun d(text: () -> String) {
        if (verbose) write("D", text())
    }

    private fun write(level: String, text: String) {
        when (level) {
            "E" -> Log.e(TAG, text)
            "W" -> Log.w(TAG, text)
            "D" -> Log.d(TAG, text)
            else -> Log.i(TAG, text)
        }
        writer.execute { runCatching { append(level, text) } }
    }

    @Synchronized
    private fun append(level: String, text: String) {
        val f = file ?: return
        if (f.length() > MAX) {
            // Too long: its newer half stays
            val keep = f.readText().takeLast(MAX / 2)
            f.writeText("… (older lines left out)\n" + keep.substringAfter('\n'))
        }
        f.appendText("${time.format(Date())} $level $text\n")
    }

    /**
     * The log to read or send: this run's lines, Android's own about this app, then the last run's;
     * with `sanitize`, without addresses, invites and IDs.
     */
    fun read(context: Context, sanitize: Boolean): String {
        val dir = File(context.filesDir, "logs")
        val out = StringBuilder()
        out.append("ControlTogether ${BuildConfig.VERSION_NAME} · ${Build.MANUFACTURER} ${Build.MODEL} · Android ${Build.VERSION.RELEASE}\n\n")
        out.append("== This run ==\n")
        out.append(runCatching { File(dir, "controltogether.log").readText() }.getOrDefault("(empty)\n"))
        out.append("\n== Android about this app ==\n")
        out.append(systemLines())
        runCatching { File(dir, "controltogether.previous.log").readText() }.getOrNull()?.let {
            out.append("\n== The run before ==\n").append(it)
        }
        return if (sanitize) sanitized(out.toString()) else out.toString()
    }

    /** The newest of Android's lines of this app's process (its own: no permission needed). */
    private fun systemLines(): String = runCatching {
        val p = ProcessBuilder("logcat", "-d", "-v", "time", "-t", if (verbose) "2000" else "600",
            "--pid=${android.os.Process.myPid()}", if (verbose) "*:V" else "*:I").redirectErrorStream(true).start()
        val text = p.inputStream.bufferedReader().readText()
        p.waitFor()
        text.ifBlank { "(nothing)\n" }
    }.getOrDefault("(Android did not say)\n")

    private val ipv4 = Regex("""\b(?:\d{1,3}\.){3}\d{1,3}\b""")
    private val ipv6 = Regex("""\b(?:[0-9a-fA-F]{1,4}:){2,7}[0-9a-fA-F]{1,4}\b""")
    private val mac = Regex("""\b(?:[0-9a-fA-F]{2}[:-]){5}[0-9a-fA-F]{2}\b""")
    private val link = Regex("""(?:controltogether|psrpt|controltogether-relay|psrpt-relay)://\S+""")
    private val pageKey = Regex("""(https?://\S*?)#\S+""")
    private val email = Regex("""\b[\w.+-]+@[\w-]+\.[\w.-]+\b""")
    private val longNumber = Regex("""\b\d{10,}\b""")
    private val longHex = Regex("""\b[0-9a-fA-F]{24,}\b""")

    /** What can be shared: addresses, invites and links' keys, e-mail addresses and long IDs left out. */
    fun sanitized(text: String): String = text
        .replace(link) { m -> m.value.substringBefore("://") + "://(hidden)" }
        .replace(pageKey) { m -> m.groupValues[1] + "#(hidden)" }
        .replace(mac, "(device ID)")
        .replace(ipv6, "(address)")
        .replace(ipv4, "(address)")
        .replace(email, "(e-mail)")
        .replace(longHex, "(ID)")
        .replace(longNumber, "(number)")
}
