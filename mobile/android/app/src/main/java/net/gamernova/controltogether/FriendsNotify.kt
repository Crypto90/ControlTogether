// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.ActivityManager
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.os.Build
import android.provider.Settings
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import androidx.work.Constraints
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.workDataOf
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import org.json.JSONArray
import org.json.JSONObject
import java.lang.ref.WeakReference
import java.util.concurrent.TimeUnit

/**
 * Friends' news as Android's notifications while the app is not in front: friend requests, new
 * messages and friends who start hosting, as the desktop's tray says them (the page's words,
 * web/js/friends/check.js). Two ways in:
 *
 * - the app's own Friends (FriendsWeb) while the app is in the background: what they tell comes
 *   here instead of the notice on the screen;
 * - with the app closed, or its process asleep: FriendsCheckWorker, Android's periodic work (every
 *   15 minutes at the most often, Android's limit; later in Doze and for apps seldom used), which
 *   has the page look into its inboxes once (FriendsCheck) and shows what came.
 *
 * Settings › Notifications switches it off (on by default; Android 13 and newer ask for the
 * permission once it is switched on). A tap opens Friends at that chat.
 */
object FriendsNotify {
    const val CHANNEL = "friends"
    /** On MainActivity's intent from a notification: the chat to open Friends at ("" for the lists). */
    const val EXTRA_CHAT = "friends_chat"
    private const val ID = 11
    private const val WORK = "friends-check"
    private const val PREF_WANTED = "friends_notify"
    private const val PREF_FRIENDS_ON = "friends_on"
    private const val MAX_LINES = 6
    /** A chat's notification keeps its lines and count, for the next one of the chat. */
    private const val EXTRA_LINES = "ct_lines"
    private const val EXTRA_COUNT = "ct_count"

    private fun prefs(c: Context) = c.getSharedPreferences("controltogether", Context.MODE_PRIVATE)

    /** Settings › Notifications: wanted (on by default). */
    fun wanted(c: Context): Boolean = prefs(c).getBoolean(PREF_WANTED, true)

    /** Android shows them (on Android 13 and newer only once the permission is given). */
    fun allowed(c: Context): Boolean = NotificationManagerCompat.from(c).areNotificationsEnabled()

    /** Android 13 and newer asked for the permission once already (Settings › Notifications): later, Android's own page. */
    fun asked(c: Context): Boolean = prefs(c).getBoolean("friends_notify_asked", false)
    fun setAsked(c: Context) = prefs(c).edit().putBoolean("friends_notify_asked", true).apply()

    fun setWanted(c: Context, on: Boolean) {
        prefs(c).edit().putBoolean(PREF_WANTED, on).apply()
        syncWork(c)
    }

    /** The app is on the screen: it shows friends' news itself. */
    fun inFront(): Boolean {
        val me = ActivityManager.RunningAppProcessInfo()
        ActivityManager.getMyMemoryState(me)
        return me.importance <= ActivityManager.RunningAppProcessInfo.IMPORTANCE_FOREGROUND
    }

    /** The name friends know this player by: mentions in muted chats are found by it. */
    fun name(c: Context): String =
        prefs(c).getString("name", null) ?: Build.MODEL?.takeIf { it.isNotBlank() && it.length <= 24 } ?: "Player"

    // ---------------------------------------------------------------- the checks in the background

    @Volatile private var friendsOnNow: Boolean? = null

    /** Friends are on (or off) on this device, as the page says: the checks run only while they are. */
    fun friendsOn(c: Context, on: Boolean) {
        if (friendsOnNow == on) return
        friendsOnNow = on
        prefs(c).edit().putBoolean(PREF_FRIENDS_ON, on).apply()
        syncWork(c)
    }

    /** The periodic look while friends are on, notifications wanted and allowed; else none (no waking for nothing). */
    fun syncWork(c: Context) {
        runCatching {
            val work = WorkManager.getInstance(c.applicationContext)
            if (wanted(c) && allowed(c) && prefs(c).getBoolean(PREF_FRIENDS_ON, false)) {
                val request = PeriodicWorkRequestBuilder<FriendsCheckWorker>(15, TimeUnit.MINUTES)
                    .setConstraints(Constraints.Builder().setRequiredNetworkType(NetworkType.CONNECTED).build())
                    .build()
                work.enqueueUniquePeriodicWork(WORK, ExistingPeriodicWorkPolicy.KEEP, request)
            } else {
                work.cancelUniqueWork(WORK)
            }
        }.onFailure { android.util.Log.w("ControlTogether", "friends: the checks in the background: $it") }
    }

    /**
     * The tests' way in (mobile.yml): a look of its own in a few seconds, through Android's work as
     * the periodic one, whatever the settings say; its answer goes into the log.
     */
    fun testCheck(c: Context) {
        val request = OneTimeWorkRequestBuilder<FriendsCheckWorker>()
            .setInitialDelay(3, TimeUnit.SECONDS)
            .setInputData(workDataOf(FriendsCheckWorker.TEST to true))
            .build()
        runCatching { WorkManager.getInstance(c.applicationContext).enqueue(request) }
    }

    // ---------------------------------------------------------------- the app's own Friends

    @Volatile private var live: WeakReference<FriendsWeb>? = null
    @Volatile private var liveDone: CompletableDeferred<Boolean>? = null

    /** The app's Friends web view: a check while it is there goes through it. */
    fun attach(web: FriendsWeb) {
        live = WeakReference(web)
    }

    /** The app's Friends finished a look (ctFriends.check()). */
    fun liveChecked() {
        liveDone?.complete(true)
    }

    /**
     * A look through the app's own Friends, while the app's process has them (in the background):
     * what came goes out as their events, which come here. False if there are none, or they did
     * not answer in time (their page gone), so that a page of its own looks instead.
     */
    suspend fun checkLive(timeoutMs: Long): Boolean {
        val web = live?.get() ?: return false
        val done = CompletableDeferred<Boolean>()
        liveDone = done
        val asked = withContext(Dispatchers.Main) { if (web.ready) { web.check(); true } else false }
        if (!asked) return false
        return withTimeoutOrNull(timeoutMs) { done.await() } ?: false
    }

    /**
     * An event of the app's Friends ({type: 'event', note, …}): a notification while the app is not
     * in front. True if the app is not in front (so it shows no notice of its own then).
     */
    fun fromPage(c: Context, m: JSONObject): Boolean {
        if (inFront()) return false
        m.optJSONObject("note")?.let { note ->
            show(c, note.put("lines", JSONArray().put(note.optString("body"))).put("count", 1))
        }
        return true
    }

    // ---------------------------------------------------------------- notifications

    /**
     * One notification ({kind, chat, tag, title, body, lines, count}, as check.js makes them): one
     * per chat, its newest messages as lines while it is still shown.
     */
    @Synchronized
    fun show(c: Context, item: JSONObject) {
        if (!wanted(c) || !allowed(c)) return
        val nm = c.getSystemService(NotificationManager::class.java) ?: return
        if (Build.VERSION.SDK_INT >= 26 && nm.getNotificationChannel(CHANNEL) == null)
            nm.createNotificationChannel(NotificationChannel(CHANNEL, "Friends", NotificationManager.IMPORTANCE_HIGH).apply {
                description = "Friend requests, new messages and friends who start hosting."
            })
        val kind = item.optString("kind")
        val tag = item.optString("tag").ifEmpty { "psrpt-friends" }
        val chat = item.optString("chat")
        val title = item.optString("title")
        // Show the words in notifications (Settings › Notifications): off, who wrote and not what
        val words = Options(c).notifyWords || kind != "message"
        val said = item.optString("body")
        val fresh = if (!words) emptyList()
            else item.optJSONArray("lines")?.let { a -> (0 until a.length()).map { a.optString(it) } }?.takeIf { it.isNotEmpty() } ?: listOf(said)
        // Still shown from before (by this process or an earlier one): its lines stay above the new ones
        val before = if (kind != "message") null
            else runCatching { nm.activeNotifications.firstOrNull { it.tag == tag && it.id == ID }?.notification?.extras }.getOrNull()
        val lines = if (!words) emptyList() else ((before?.getStringArray(EXTRA_LINES)?.toList() ?: emptyList()) + fresh).takeLast(MAX_LINES)
        val count = (before?.getInt(EXTRA_COUNT) ?: 0) + item.optInt("count", 1).coerceAtLeast(1)
        val body = if (words) said else if (count > 1) "$count new messages" else "New message"

        val flags = PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        val open = PendingIntent.getActivity(
            c, tag.hashCode(),
            Intent(c, MainActivity::class.java).setAction("net.gamernova.controltogether.FRIENDS.$tag").putExtra(EXTRA_CHAT, chat)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP),
            flags,
        )
        // On a locked screen, unless Android is set to show everything: who wrote, not what
        val hidden = NotificationCompat.Builder(c, CHANNEL)
            .setSmallIcon(R.drawable.ic_stat_friends)
            .setColor(0xFF8C52FF.toInt())
            .setContentTitle("ControlTogether")
            .setContentText(when (kind) {
                "request" -> "Friend request"
                "hosting" -> "A friend is hosting"
                else -> if (count > 1) "$count new messages" else "New message"
            })
            .build()
        val b = NotificationCompat.Builder(c, CHANNEL)
            .setSmallIcon(R.drawable.ic_stat_friends)
            .setColor(0xFF8C52FF.toInt())
            .setContentTitle(title)
            .setContentText(body)
            .setContentIntent(open)
            .setAutoCancel(true)
            .setShowWhen(true)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setCategory(if (kind == "message") NotificationCompat.CATEGORY_MESSAGE else NotificationCompat.CATEGORY_SOCIAL)
            .setVisibility(NotificationCompat.VISIBILITY_PRIVATE)
            .setPublicVersion(hidden)
            .addExtras(android.os.Bundle().apply {
                putStringArray(EXTRA_LINES, lines.toTypedArray())
                putInt(EXTRA_COUNT, count)
            })
        if (lines.size > 1) {
            b.setStyle(NotificationCompat.InboxStyle().also { s -> lines.forEach { s.addLine(it) } }.setSummaryText("$count new messages"))
            b.setNumber(count)
        } else {
            b.setStyle(NotificationCompat.BigTextStyle().bigText(body))
        }
        runCatching { nm.notify(tag, ID, b.build()) }
    }

    /** Android's own page for the app's notifications (where they were turned off, or the permission refused). */
    fun systemSettings(c: Context): Intent =
        if (Build.VERSION.SDK_INT >= 26)
            Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, c.packageName)
        else
            Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, android.net.Uri.parse("package:${c.packageName}"))
}
