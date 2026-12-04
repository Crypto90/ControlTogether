// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.Activity
import android.app.PendingIntent
import android.content.ActivityNotFoundException
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInfo
import android.content.pm.PackageInstaller
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.SystemClock
import android.provider.Settings
import androidx.core.content.IntentCompat
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.SocketTimeoutException
import java.net.URL
import java.net.UnknownHostException
import java.security.MessageDigest

/** One entry of a release's "What's new": its bold beginning, the rest, and whether it is marked New. */
data class ReleaseChange(val title: String, val text: String, val isNew: Boolean)

/** A release on GitHub that has the app for Android. */
data class AppRelease(
    val version: String,
    val changes: List<ReleaseChange>,
    val apkName: String,
    val apkUrl: String,
    val sumUrl: String,
    /** In bytes, as GitHub lists it. */
    val size: Long,
    /** GitHub's own SHA-256 of the file ("" where its list has none). */
    val digest: String,
)

/** Where the app stands with its updates. */
sealed interface UpdateState {
    /** Not asked yet. */
    data object Idle : UpdateState
    data object Checking : UpdateState
    /** Nothing newer for Android. `elsewhere`: a newer version that is out without an APK, "" if none. */
    data class UpToDate(val elsewhere: String) : UpdateState
    /** A newer version; `downloaded` once its APK is here and checked. */
    data class Available(val release: AppRelease, val downloaded: Boolean) : UpdateState
    data class Downloading(val release: AppRelease, val done: Long, val total: Long) : UpdateState
    /** Android 8 and newer: this app may not install apps until the user allows it once. */
    data class NeedsPermission(val release: AppRelease) : UpdateState
    /** Handed to Android, which shows its own confirmation and then closes the app to replace it. */
    data class Installing(val release: AppRelease) : UpdateState
    /** `release` is set when the update failed (Try again downloads again), null when the check did. */
    data class Failed(val why: String, val release: AppRelease?) : UpdateState
}

/**
 * The app updating itself, as the desktop app does (docs/releasing.md, "The app updating itself"):
 * the latest release of Crypto90/ControlTogether on GitHub, its `ControlTogether-<version>-android.apk`
 * and that file's `.sha256`. Nothing is installed whose SHA-256 is not the published one (and GitHub's
 * own digest of the file, where its list has one). Android installs it over this app only when both
 * are signed with the project's key (scripts/android-signing-key.sh), and asks the user first.
 *
 * One for the whole app ([get]); everything slow runs off the main thread, the state is for the UI.
 */
class Updater private constructor(context: Context) {
    private val app: Context = context.applicationContext
    private val prefs = app.getSharedPreferences("controltogether_update", Context.MODE_PRIVATE)
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val dir = File(app.cacheDir, "update")
    private val _state = MutableStateFlow<UpdateState>(UpdateState.Idle)
    private var job: Job? = null
    /** When the last check was answered (elapsedRealtime), 0 before. */
    private var checkedAt = 0L
    /** The APK of a version, downloaded and checked in this run of the app. */
    private var ready: Pair<String, File>? = null

    val state: StateFlow<UpdateState> = _state.asStateFlow()

    /** This app's version. */
    val version: String = BuildConfig.VERSION_NAME

    /**
     * Whether a release can be installed over this copy: only one signed with the project's key can
     * (a test build signed with a build machine's own key has to be removed first).
     */
    val canUpdate: Boolean = BuildConfig.PROJECT_KEY

    /** Whether the app asks GitHub by itself, once a day when it starts (Settings › Updates). */
    var automatic: Boolean
        get() = prefs.getBoolean("automatic", true)
        set(v) = prefs.edit().putBoolean("automatic", v).apply()

    init {
        // What an earlier run left: half a download, or the APK of the version that runs now
        dir.listFiles()?.forEach { f ->
            val v = f.name.removePrefix("ControlTogether-").substringBefore("-android")
            if (f.name.endsWith(".part") || releaseVersion(v).isEmpty() || !newer(v, version)) f.delete()
        }
    }

    /**
     * At the app's start: asks GitHub once a day at most (unless switched off), and calls
     * `onNewVersion` with a newer version the first time it is found, for a short note.
     */
    fun checkDaily(onNewVersion: (String) -> Unit = {}) {
        if (!automatic) return
        // At every start, as the desktop's (not twice within a minute: the activity made again)
        val since = System.currentTimeMillis() - prefs.getLong("checked", 0L)
        if (since in 0 until 60_000L) return
        check { found ->
            if (prefs.getString("told", "") != found) {
                prefs.edit().putString("told", found).apply()
                onNewVersion(found)
            }
        }
    }

    /** When Settings opens: asks again unless it knows already (an answer of the last minutes, an update going on). */
    fun checkSoon() {
        val s = _state.value
        val stale = checkedAt == 0L || SystemClock.elapsedRealtime() - checkedAt > 10 * 60_000L
        if (s is UpdateState.Idle || (s is UpdateState.Failed && s.release == null) || (s is UpdateState.UpToDate && stale))
            check()
    }

    /** Asks GitHub for the latest release now. */
    fun check(onNewVersion: ((String) -> Unit)? = null) {
        when (_state.value) {
            is UpdateState.Checking, is UpdateState.Downloading, is UpdateState.Installing -> return
            else -> {}
        }
        _state.value = UpdateState.Checking
        job = scope.launch {
            try {
                val (release, elsewhere) = withContext(Dispatchers.IO) { ask() }
                checkedAt = SystemClock.elapsedRealtime()
                prefs.edit().putLong("checked", System.currentTimeMillis()).apply()
                if (release == null) {
                    _state.value = UpdateState.UpToDate(elsewhere)
                } else {
                    val here = ready?.takeIf { it.first == release.version && it.second.isFile } != null
                    _state.value = UpdateState.Available(release, here)
                    onNewVersion?.invoke(release.version)
                }
            } catch (e: CancellationException) {
                _state.value = UpdateState.Idle
                throw e
            } catch (e: Exception) {
                _state.value = UpdateState.Failed(why(e, "Could not look for updates"), null)
            }
        }
    }

    /** Downloads the release's APK (once), checks it and hands it to Android to install. */
    fun update(release: AppRelease) {
        if (!canUpdate) return
        if (_state.value is UpdateState.Downloading || _state.value is UpdateState.Checking) return
        val have = ready?.takeIf { it.first == release.version }?.second?.takeIf { it.isFile }
        if (have != null) {
            install(release, have)
            return
        }
        _state.value = UpdateState.Downloading(release, 0, release.size)
        job = scope.launch {
            try {
                val file = fetch(release)
                val wrong = withContext(Dispatchers.IO) { fits(file, release) }
                if (wrong.isNotEmpty()) {
                    _state.value = UpdateState.Failed(wrong, release)
                    return@launch
                }
                ready = release.version to file
                install(release, file)
            } catch (e: CancellationException) {
                _state.value = UpdateState.Available(release, false)
                throw e
            } catch (e: Exception) {
                _state.value = UpdateState.Failed(why(e, "The download did not work"), release)
            }
        }
    }

    /** Stops a download. */
    fun cancel() {
        if (_state.value is UpdateState.Downloading) job?.cancel()
    }

    /** Whether Android lets this app install apps (always below Android 8, where the system's own setting asks). */
    fun mayInstall(): Boolean =
        if (Build.VERSION.SDK_INT >= 26) app.packageManager.canRequestPackageInstalls() else true

    /**
     * Opens Android's setting that lets this app install apps ("Install unknown apps"), from the
     * page that shows the update. Where a system has no such page for one app (some TVs), the
     * next closest one.
     */
    fun openInstallSetting(from: Context) {
        val tries = buildList {
            if (Build.VERSION.SDK_INT >= 26) {
                add(Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + app.packageName)))
                add(Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES))
            }
            add(Intent(Settings.ACTION_SECURITY_SETTINGS))
            add(Intent(Settings.ACTION_SETTINGS))
        }
        for (intent in tries) {
            if (from !is Activity) intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            try {
                from.startActivity(intent)
                return
            } catch (e: ActivityNotFoundException) {
                // the next one
            } catch (e: SecurityException) {
                // the next one
            }
        }
    }

    /** Back on the page (from Android's setting): on with the install once it is allowed. */
    fun resume() {
        val s = _state.value
        if (s is UpdateState.NeedsPermission && mayInstall()) {
            val file = ready?.takeIf { it.first == s.release.version }?.second?.takeIf { it.isFile }
            if (file != null) install(s.release, file) else update(s.release)
        }
    }

    private fun install(release: AppRelease, file: File) {
        if (!mayInstall()) {
            _state.value = UpdateState.NeedsPermission(release)
            return
        }
        _state.value = UpdateState.Installing(release)
        job = scope.launch {
            try {
                withContext(Dispatchers.IO) { commit(file) }
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                _state.value = UpdateState.Failed("Android did not take the update: ${e.message ?: e.javaClass.simpleName}", release)
            }
        }
    }

    /** Into a PackageInstaller session; Android answers through [UpdateReceiver]. */
    private fun commit(file: File) {
        val installer = app.packageManager.packageInstaller
        // An earlier try that was never confirmed
        installer.mySessions.forEach { runCatching { installer.abandonSession(it.sessionId) } }
        val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL).apply {
            setAppPackageName(app.packageName)
            setSize(file.length())
        }
        val id = installer.createSession(params)
        var committed = false
        try {
            installer.openSession(id).use { session ->
                file.inputStream().use { input ->
                    session.openWrite("ControlTogether.apk", 0, file.length()).use { out ->
                        input.copyTo(out, 1 shl 16)
                        session.fsync(out)
                    }
                }
                // Mutable: Android fills in the result
                val flags = PendingIntent.FLAG_UPDATE_CURRENT or (if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0)
                val answer = Intent(app, UpdateReceiver::class.java).setAction(ACTION_STATUS)
                session.commit(PendingIntent.getBroadcast(app, id, answer, flags).intentSender)
                committed = true
            }
        } finally {
            if (!committed) runCatching { installer.abandonSession(id) }
        }
    }

    /** Android's answer to the install ([UpdateReceiver]). */
    internal fun installEnded(status: Int, message: String?) {
        val release = (_state.value as? UpdateState.Installing)?.release ?: return
        val detail = message?.takeIf { it.isNotBlank() }?.let { " ($it)" }.orEmpty()
        _state.value = when (status) {
            // Android closes the app now to replace it
            PackageInstaller.STATUS_SUCCESS -> UpdateState.Installing(release)
            // "Cancel" on Android's confirmation: the update stays here for later
            PackageInstaller.STATUS_FAILURE_ABORTED -> UpdateState.Available(release, ready?.first == release.version)
            PackageInstaller.STATUS_FAILURE_STORAGE ->
                UpdateState.Failed("Not enough free space on this device for the update. Make some room, then try again.", release)
            PackageInstaller.STATUS_FAILURE_CONFLICT -> UpdateState.Failed(otherKey(release.version) + detail, release)
            PackageInstaller.STATUS_FAILURE_INCOMPATIBLE ->
                UpdateState.Failed("Android says this version does not fit this device$detail.", release)
            PackageInstaller.STATUS_FAILURE_BLOCKED ->
                UpdateState.Failed("Android blocked the install$detail. This device's own rules (a work profile, Play Protect) may allow no updates from outside a store.", release)
            else -> UpdateState.Failed("Android did not install the update$detail.", release)
        }
    }

    // GitHub

    private fun connect(url: String): HttpURLConnection {
        val c = URL(url).openConnection() as HttpURLConnection
        c.connectTimeout = 15_000
        c.readTimeout = 30_000
        c.instanceFollowRedirects = true // GitHub sends a release's files on to its storage, over https too
        c.setRequestProperty("User-Agent", "ControlTogether-Android/$version")
        return c
    }

    /** The latest release with an APK newer than this app, or null and a newer version without one. */
    private fun ask(): Pair<AppRelease?, String> {
        val c = connect(LATEST)
        c.setRequestProperty("Accept", "application/vnd.github+json")
        c.setRequestProperty("X-GitHub-Api-Version", "2022-11-28")
        try {
            when (val code = c.responseCode) {
                in 200..299 -> {}
                404 -> return null to "" // no release yet
                403, 429 -> throw UpdateError("GitHub asks this network to wait before it asks again. Try again in an hour.")
                else -> throw UpdateError("GitHub answered $code. Try again later.")
            }
            val json = c.inputStream.use { it.readAtMost(4 shl 20) }.decodeToString()
            return parseLatest(json, version)
        } finally {
            c.disconnect()
        }
    }

    /** Downloads the APK into the app's cache with its progress, and checks it against the release's .sha256. */
    private suspend fun fetch(release: AppRelease): File = withContext(Dispatchers.IO) {
        val sums = get(release.sumUrl, 64 shl 10).decodeToString()
        val want = sha256For(sums, release.apkName)
        if (want.isEmpty())
            throw UpdateError("The release's ${release.apkName}.sha256 names no sum for it. Nothing was installed.")
        if (release.digest.isNotEmpty() && release.digest != want)
            throw UpdateError("The release's .sha256 and GitHub's own list disagree about the file. Nothing was installed.")
        dir.mkdirs()
        val file = File(dir, release.apkName)
        // Downloaded before (the app was closed meanwhile): used if it is still the same
        if (file.isFile && file.length() == release.size && sha256(file) == want)
            return@withContext file
        dir.listFiles()?.forEach { it.delete() }
        val part = File(dir, release.apkName + ".part")
        val c = connect(release.apkUrl)
        try {
            if (c.responseCode !in 200..299)
                throw UpdateError("GitHub answered ${c.responseCode} for the file. Try again later.")
            val total = c.contentLengthLong.takeIf { it > 0 } ?: release.size
            val digest = MessageDigest.getInstance("SHA-256")
            var done = 0L
            var shown = 0L
            c.inputStream.use { input ->
                part.outputStream().use { out ->
                    val buffer = ByteArray(1 shl 16)
                    while (true) {
                        ensureActive()
                        val n = input.read(buffer)
                        if (n < 0) break
                        out.write(buffer, 0, n)
                        digest.update(buffer, 0, n)
                        done += n
                        if (done > MAX_APK) throw UpdateError("The file is far larger than the app. Nothing was installed.")
                        if (done - shown >= 256 shl 10 || done == total) {
                            shown = done
                            _state.value = UpdateState.Downloading(release, done, maxOf(total, done))
                        }
                    }
                }
            }
            if (hex(digest.digest()) != want) {
                part.delete()
                throw UpdateError("The download does not match the release's SHA-256 (cut short or changed on the way). Nothing was installed: try again.")
            }
            if (!part.renameTo(file)) throw IOException("could not keep the download")
            file
        } finally {
            c.disconnect()
        }
    }

    private fun get(url: String, limit: Int): ByteArray {
        val c = connect(url)
        try {
            if (c.responseCode !in 200..299) throw UpdateError("GitHub answered ${c.responseCode}. Try again later.")
            return c.inputStream.use { it.readAtMost(limit) }
        } finally {
            c.disconnect()
        }
    }

    /** "" if the APK is this app, newer, and signed as this one; else why not, for the user. */
    private fun fits(file: File, release: AppRelease): String {
        val pm = app.packageManager
        @Suppress("DEPRECATION")
        val theirs: PackageInfo = (if (Build.VERSION.SDK_INT >= 28) pm.getPackageArchiveInfo(file.path, PackageManager.GET_SIGNING_CERTIFICATES)
            else pm.getPackageArchiveInfo(file.path, 0))
            ?: return "Android cannot read the downloaded file as an app. Nothing was installed."
        if (theirs.packageName != app.packageName)
            return "The downloaded file is another app (${theirs.packageName}). Nothing was installed."
        if (Build.VERSION.SDK_INT >= 28) {
            @Suppress("DEPRECATION")
            val mine = pm.getPackageInfo(app.packageName, PackageManager.GET_SIGNING_CERTIFICATES).signingInfo
            val their = theirs.signingInfo
            if (mine != null && their != null) {
                // Its signer, and the ones before it if the project's key was ever replaced
                val known = their.apkContentsSigners.orEmpty().toSet() +
                    (if (their.hasMultipleSigners()) emptySet() else their.signingCertificateHistory.orEmpty().toSet())
                if (mine.apkContentsSigners.orEmpty().none { it in known })
                    return otherKey(release.version)
            }
        }
        return ""
    }

    private fun otherKey(newVersion: String): String =
        "This copy of the app is signed with another key than the releases (a test build, or one from before the app " +
            "updated itself), so Android cannot put the update over it. Uninstall ControlTogether once and install " +
            "$newVersion from github.com/Crypto90/ControlTogether/releases: from then on it updates itself."

    private fun why(e: Exception, what: String): String = when (e) {
        is UpdateError -> e.message.orEmpty()
        is UnknownHostException -> "No connection to GitHub. Is this device online?"
        is SocketTimeoutException -> "GitHub took too long to answer. Try again in a moment."
        else -> "$what: ${e.message ?: e.javaClass.simpleName}"
    }

    private class UpdateError(message: String) : Exception(message)

    companion object {
        const val ACTION_STATUS = "net.gamernova.controltogether.UPDATE_STATUS"
        private const val LATEST = "https://api.github.com/repos/Crypto90/ControlTogether/releases/latest"
        private const val DAY = 24L * 60 * 60 * 1000
        private const val MAX_APK = 512L shl 20

        @Volatile private var one: Updater? = null

        /** The app's one updater. */
        fun get(context: Context): Updater =
            one ?: synchronized(this) { one ?: Updater(context).also { one = it } }

        // What can be tried without a network or a device (as gui/src/appupdate.cpp for the desktop)

        /** A plain version ("1.0.2") from a release's tag ("v1.0.2"), "" for anything else (a pre-release, say). */
        fun releaseVersion(tag: String): String {
            val v = tag.removePrefix("v")
            if (v.isEmpty() || v.startsWith('.') || v.endsWith('.') || v.contains("..")) return ""
            return if (v.all { it.isDigit() || it == '.' }) v else ""
        }

        /** Whether version `a` is newer than `b`, part by part (1.0.9 < 1.0.10 < 1.1.0). */
        fun newer(a: String, b: String): Boolean {
            if (a.isEmpty() || b.isEmpty() || releaseVersion(a) != a || releaseVersion(b) != b) return false
            val x = a.split('.').map { it.take(9).toInt() }
            val y = b.split('.').map { it.take(9).toInt() }
            for (i in 0 until maxOf(x.size, y.size)) {
                val p = x.getOrElse(i) { 0 }
                val q = y.getOrElse(i) { 0 }
                if (p != q) return p > q
            }
            return false
        }

        /** The release file's name for Android. */
        fun apkName(version: String): String = "ControlTogether-$version-android.apk"

        /** Only the project's own release files, over https: nothing appended, no way out of the folder. */
        fun trusted(url: String): Boolean {
            val start = listOf(
                "https://github.com/Crypto90/ControlTogether/releases/download/",
                "https://github.com/Crypto90/PSRemotePlayTogether/releases/download/",
            ).firstOrNull { url.startsWith(it) } ?: return false
            val rest = url.substring(start.length)
            return rest.isNotEmpty() && !rest.contains("..") && rest.all { it.isLetterOrDigit() && it.code < 128 || it in "._-/" }
        }

        /** The sum for `name` in a .sha256 file ("<sum>  <name>" lines; one line without a name is the file's). */
        fun sha256For(sums: String, name: String): String {
            var only = ""
            var withSum = 0
            for (raw in sums.lines()) {
                val line = raw.trim()
                if (line.length < 64 || !isSum(line.substring(0, 64))) continue
                withSum++
                val sum = line.substring(0, 64).lowercase()
                val file = line.substring(64).trim().removePrefix("*")
                if (file.isEmpty()) only = sum
                else if (file.substringAfterLast('/').substringAfterLast('\\') == name) return sum
            }
            return if (withSum == 1) only else ""
        }

        /** GitHub's "sha256:<hex>" digest of a file as a plain sum, "" for anything else. */
        fun sha256FromDigest(digest: String): String {
            val sum = digest.removePrefix("sha256:")
            return if (digest.startsWith("sha256:") && isSum(sum)) sum.lowercase() else ""
        }

        /** The list under "## What's new" of a release's notes (scripts/ci/release-notes.sh), up to the next heading. */
        fun releaseChanges(body: String): List<ReleaseChange> {
            val lines = body.replace("\r", "").lines()
            val from = lines.indexOfFirst { it.trim() == "## What's new" }
            if (from < 0) return emptyList()
            val changes = mutableListOf<ReleaseChange>()
            var item: String? = null
            for (line in lines.drop(from + 1)) {
                if (line.startsWith("## ") || line.startsWith("# ")) break
                when {
                    line.startsWith("- ") -> {
                        item?.let { changes += changeOf(it) }
                        item = line.substring(2)
                    }
                    item != null && line.isNotBlank() -> {
                        item += " " + line.trim()
                    }
                    item != null -> {
                        changes += changeOf(item!!)
                        item = null
                    }
                }
            }
            item?.let { changes += changeOf(it) }
            return changes
        }

        /** GitHub's answer for the latest release: the APK's release if it is newer than `current`, else a newer version without one. */
        fun parseLatest(json: String, current: String): Pair<AppRelease?, String> {
            val o = JSONObject(json)
            val version = releaseVersion(if (o.isNull("tag_name")) "" else o.optString("tag_name"))
            if (version.isEmpty() || !newer(version, current)) return null to ""
            val name = apkName(version)
            var apk: JSONObject? = null
            var sum: JSONObject? = null
            val assets = o.optJSONArray("assets")
            for (i in 0 until (assets?.length() ?: 0)) {
                val a = assets?.optJSONObject(i) ?: continue
                when (a.optString("name")) {
                    name -> apk = a
                    "$name.sha256" -> sum = a
                }
            }
            if (apk == null || sum == null) return null to version
            val apkUrl = apk.optString("browser_download_url")
            val sumUrl = sum.optString("browser_download_url")
            if (!trusted(apkUrl) || !trusted(sumUrl)) return null to version
            val body = if (o.isNull("body")) "" else o.optString("body")
            val digest = if (apk.isNull("digest")) "" else sha256FromDigest(apk.optString("digest"))
            return AppRelease(version, releaseChanges(body), name, apkUrl, sumUrl, apk.optLong("size"), digest) to ""
        }

        private fun changeOf(item: String): ReleaseChange {
            var text = item.trim()
            var title = ""
            if (text.startsWith("**")) {
                val end = text.indexOf("**", 2)
                if (end >= 0) {
                    title = text.substring(2, end)
                    text = text.substring(end + 2).trim()
                }
            }
            val isNew = title.startsWith("New: ")
            if (isNew) title = title.removePrefix("New: ").replaceFirstChar { it.uppercaseChar() }
            return ReleaseChange(title, text, isNew)
        }

        private fun isSum(text: String): Boolean =
            text.length == 64 && text.all { it in '0'..'9' || it in 'a'..'f' || it in 'A'..'F' }

        private fun hex(bytes: ByteArray): String = bytes.joinToString("") { "%02x".format(it.toInt() and 0xff) }

        private fun sha256(file: File): String {
            val digest = MessageDigest.getInstance("SHA-256")
            file.inputStream().use { input ->
                val buffer = ByteArray(1 shl 16)
                while (true) {
                    val n = input.read(buffer)
                    if (n < 0) break
                    digest.update(buffer, 0, n)
                }
            }
            return hex(digest.digest())
        }

        private fun InputStream.readAtMost(limit: Int): ByteArray {
            val out = ByteArrayOutputStream()
            val buffer = ByteArray(16 shl 10)
            while (true) {
                val n = read(buffer)
                if (n < 0) break
                out.write(buffer, 0, n)
                if (out.size() > limit) throw IOException("the answer is larger than expected")
            }
            return out.toByteArray()
        }
    }
}

/**
 * Android's answers to an install (Updater.commit): first that the user has to confirm it (its
 * screen is opened here, over the app), then how it ended. Not exported: only the app's own
 * PendingIntent reaches it.
 */
class UpdateReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != Updater.ACTION_STATUS) return
        val status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            val confirm = IntentCompat.getParcelableExtra(intent, Intent.EXTRA_INTENT, Intent::class.java) ?: return
            try {
                context.startActivity(confirm.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            } catch (e: Exception) {
                Updater.get(context).installEnded(PackageInstaller.STATUS_FAILURE, "its confirmation did not open: ${e.message ?: e.javaClass.simpleName}")
            }
            return
        }
        Updater.get(context).installEnded(status, intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE))
    }
}
