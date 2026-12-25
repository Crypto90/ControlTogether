// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.net.wifi.WifiManager
import android.os.Build
import android.os.IBinder
import android.os.PowerManager
import androidx.core.app.NotificationCompat

/**
 * What the service asks Android to be, the best first (Android refuses some of it by throwing): `kinds`
 * is what is shared, or played (its sound), with the microphone's kind while one talks. Without the microphone where
 * Android 14 does not allow it (the app is behind another one, or may not record), and as a connected
 * device alone where the screen's projection is over (another app's sound that was stopped). Before
 * Android 11 there is no such kind, and a microphone needs none.
 */
internal fun sharingKinds(sdk: Int, kinds: Int, voice: Boolean): List<Int> {
    if (sdk < 30) return listOf(kinds)
    val microphone = if (voice) ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE else 0
    return listOf(kinds, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE).flatMap { listOf(it or microphone, it) }.distinct()
}

/** What the notification says of a friend's session, null once it is over and nothing goes on. */
internal fun guestTitle(phase: Phase, host: String): String? = when (phase) {
    is Phase.Failed, is Phase.Ended -> null
    Phase.Playing -> if (host.isBlank()) "In a friend's session" else "In $host's session"
    else -> "Joining a friend's session"
}

/** The same of one's own console or game computer (`again`: a lost connection is being got back). */
internal fun ownTitle(over: Boolean, name: String, again: Boolean): String? = if (over && !again) null else "Playing on $name"

/**
 * Keeps sharing going while the app is in the background (the game on this device, another app, the
 * screen off): Android's notification "Sharing with friends" with Stop sharing, the processor and the
 * Wi-Fi kept awake. For this device's own screen it is also where Android hands out the screen
 * (a MediaProjection may only be made once such a service runs, since Android 14). A friend's session
 * and one's own console or game computer go on the same way (play()): a notification to come back, with
 * Leave. While both go on, the notification is the sharing's.
 */
class HostingService : Service() {
    companion object {
        private const val CHANNEL = "sharing"
        private const val ID = 7
        private const val ACTION_STOP = "net.gamernova.controltogether.STOP_SHARING"
        private const val EXTRA_DEVICE = "device"
        private const val EXTRA_CODE = "code"
        private const val EXTRA_DATA = "data"
        /** The screen's projection while one's console is shared (another app's sound as the room's music): both kinds. */
        private const val EXTRA_KEEP = "keep_connected"
        private const val PLAYING = "playing"
        private const val ACTION_LEAVE = "net.gamernova.controltogether.LEAVE"
        private const val EXTRA_PLAY = "play"

        /** Stop sharing, from the notification's button (MainActivity sets it). */
        @Volatile var onStop: (() -> Unit)? = null
        /** Leave, from the notification of what plays here. */
        @Volatile var onLeave: (() -> Unit)? = null
        /** This device's screen, once the service runs: the projection, or null when Android gave none. */
        @Volatile var onProjection: ((MediaProjection?) -> Unit)? = null

        /** Something is shared; what plays here (its title, play()) and whether one is heard there. */
        @Volatile private var sharing = false
        @Volatile private var playing: String? = null
        @Volatile private var heard = false
        /** The host's voice chat is on (voice()); who is here, for the notification; the service while it runs. */
        @Volatile private var voice = false
        @Volatile private var people = 1
        private var running: HostingService? = null

        /** Sharing one's console or game computer. */
        fun startConsole(context: Context) {
            sharing = true
            start(context, Intent(context, HostingService::class.java))
        }

        /** Sharing this device's screen, with what Android's "Start now" answered. */
        fun startDevice(context: Context, code: Int, data: Intent) {
            sharing = true
            start(context, Intent(context, HostingService::class.java).putExtra(EXTRA_DEVICE, true).putExtra(EXTRA_CODE, code).putExtra(EXTRA_DATA, data))
        }

        /** Another app's sound for the room's music while one's console or game computer is shared (AppSound.kt). */
        fun startAppSound(context: Context, code: Int, data: Intent) =
            start(context, Intent(context, HostingService::class.java).putExtra(EXTRA_DEVICE, true).putExtra(EXTRA_KEEP, true)
                .putExtra(EXTRA_CODE, code).putExtra(EXTRA_DATA, data))

        private fun start(context: Context, intent: Intent) {
            runCatching {
                if (Build.VERSION.SDK_INT >= 26) context.startForegroundService(intent) else context.startService(intent)
            }
        }

        /**
         * The host's voice chat goes on or off. Android 11 and newer leave an app behind another one its
         * microphone only while a service like this one says that it uses it, and Android 14 lets it say so only
         * while the app is in front and may record: so from the panel's switch, and once more each time the app
         * comes to the front (MainActivity). The service itself goes on either way. On the main thread.
         */
        fun voice(on: Boolean) {
            voice = on
            if (Build.VERSION.SDK_INT < 30) return
            running?.let { if (it.kinds != 0 && it.microphone != (voice || heard)) it.front(it.kinds) }
        }

        fun stop(context: Context) {
            sharing = false
            voice = false
            people = 1
            // What plays here goes on, as itself again
            running?.takeIf { playing != null && it.fronted }?.front(PLAYS) ?: end(context)
        }

        /** What a service for sound alone is (before Android 10 it has no kinds). */
        private val PLAYS = if (Build.VERSION.SDK_INT >= 29) ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK else 0

        /**
         * A friend's session or one's own console or game computer plays here, `title` says which (null: none any
         * more), and `heard`: the microphone is on there. Android lets the service begin, and use the microphone,
         * only while the app is in front: so as it begins to play, and again as the app comes to the front. On the main thread.
         */
        fun play(context: Context, title: String?, heard: Boolean) {
            val same = title == playing && heard == this.heard
            playing = title
            this.heard = heard && title != null
            val s = running?.takeIf { it.fronted }
            when {
                s == null -> if (title != null) start(context, Intent(context, HostingService::class.java).putExtra(EXTRA_PLAY, true))
                sharing -> if (s.microphone != (voice || this.heard)) s.front(s.kinds)
                title == null -> end(context)
                !same || (Build.VERSION.SDK_INT >= 30 && s.microphone != this.heard) -> s.front(PLAYS)
            }
        }

        /** The app is in front again: what plays here, once more. */
        fun playAgain(context: Context) { playing?.let { play(context, it, heard) } }

        /**
         * Nothing shared and nothing played: the service goes. One that Android has not started yet ends by itself in
         * onStartCommand (Android ends an app whose service is stopped before it was in front).
         */
        private fun end(context: Context) {
            if (sharing || playing != null || running?.fronted != true) return
            runCatching { context.stopService(Intent(context, HostingService::class.java)) }
        }

        private const val KNOCKS = "knocks"
        private const val KNOCK_ID = 8

        /**
         * Sharing this device: somebody knocks while the app is behind the game, as the desktop's note
         * on the game picture says it. The panel lets them in (opening the app).
         */
        fun knock(context: Context, k: Knock) {
            val nm = context.getSystemService(NotificationManager::class.java) ?: return
            if (Build.VERSION.SDK_INT >= 26 && nm.getNotificationChannel(KNOCKS) == null)
                nm.createNotificationChannel(NotificationChannel(KNOCKS, "Somebody wants to join", NotificationManager.IMPORTANCE_HIGH).apply {
                    description = "While you share and friends ask to join (Ask to join)."
                })
            val open = PendingIntent.getActivity(context, 2,
                Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
            val n = NotificationCompat.Builder(context, KNOCKS)
                .setSmallIcon(R.drawable.ic_stat_sharing)
                .setContentTitle(k.words("Somebody"))
                .setContentText((if (k.web && k.more == 0) "From a web browser. " else "") + "Open ControlTogether to let them in.")
                .setContentIntent(open)
                .setAutoCancel(true)
                .setPriority(NotificationCompat.PRIORITY_HIGH)
                .setCategory(NotificationCompat.CATEGORY_MESSAGE)
                .build()
            runCatching { nm.notify(KNOCK_ID, n) }
        }

        /** Nobody waits any more: the knock's notification goes. */
        fun knocksAnswered(context: Context) {
            runCatching { context.getSystemService(NotificationManager::class.java)?.cancel(KNOCK_ID) }
        }

        /** The notification while something plays here and nothing is shared: back to it, and Leave. */
        private fun playNotification(context: Context, title: String, microphone: Boolean): Notification {
            val nm = context.getSystemService(NotificationManager::class.java)
            if (Build.VERSION.SDK_INT >= 26 && nm?.getNotificationChannel(PLAYING) == null)
                nm?.createNotificationChannel(NotificationChannel(PLAYING, "While you play", NotificationManager.IMPORTANCE_LOW).apply {
                    description = "While a friend's session, your console or your game computer goes on behind another app."
                    setShowBadge(false)
                })
            val flags = PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
            val open = PendingIntent.getActivity(context, 0,
                Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP), flags)
            val leave = PendingIntent.getService(context, 3, Intent(context, HostingService::class.java).setAction(ACTION_LEAVE), flags)
            return NotificationCompat.Builder(context, PLAYING)
                .setSmallIcon(R.drawable.ic_stat_sharing)
                .setContentTitle(title)
                .setContentText(when {
                    microphone -> "Your microphone is on. Tap to come back."
                    heard -> "Android keeps your microphone off until you come back."
                    else -> "It goes on behind other apps. Tap to come back."
                })
                .setContentIntent(open)
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .setCategory(NotificationCompat.CATEGORY_SERVICE)
                .addAction(0, "Leave", leave)
                .build()
        }

        /** What the notification says now: who is here. */
        fun update(context: Context, people: Int) {
            this.people = people
            if (!sharing) return // over meanwhile: the notification may be the one of what plays here
            val nm = context.getSystemService(NotificationManager::class.java) ?: return
            runCatching { nm.notify(ID, notification(context, people)) }
        }

        private fun notification(context: Context, people: Int): Notification {
            val nm = context.getSystemService(NotificationManager::class.java)
            if (Build.VERSION.SDK_INT >= 26 && nm?.getNotificationChannel(CHANNEL) == null)
                nm?.createNotificationChannel(NotificationChannel(CHANNEL, "Sharing with friends", NotificationManager.IMPORTANCE_LOW).apply {
                    description = "While friends can join what you share."
                    setShowBadge(false)
                })
            val flags = PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
            val open = PendingIntent.getActivity(context, 0,
                Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP), flags)
            val stop = PendingIntent.getService(context, 1, Intent(context, HostingService::class.java).setAction(ACTION_STOP), flags)
            val friends = people - 1
            val text = when {
                friends <= 0 -> "Friends can join with your invite or room code."
                friends == 1 -> "1 friend is here."
                else -> "$friends friends are here."
            }
            return NotificationCompat.Builder(context, CHANNEL)
                .setSmallIcon(R.drawable.ic_stat_sharing)
                .setContentTitle("Sharing with friends")
                .setContentText(text)
                .setContentIntent(open)
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .setCategory(NotificationCompat.CATEGORY_SERVICE)
                .addAction(0, "Stop sharing", stop)
                .build()
        }
    }

    private var wake: PowerManager.WakeLock? = null
    private var wifi: WifiManager.WifiLock? = null
    /** What Android took of what this service is (front()): the kinds without the microphone's, and whether that is with them. */
    private var kinds = 0
    private var microphone = false
    /** It is in the foreground: from then on Android may stop it. */
    private var fronted = false

    override fun onCreate() {
        super.onCreate()
        running = this
    }

    /** Into the foreground as these kinds of service, or again as others; false if Android took none of it. */
    private fun front(wanted: Int): Boolean {
        val talking = (voice || heard) && checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED
        val title = playing
        for (type in sharingKinds(Build.VERSION.SDK_INT, wanted, talking)) {
            val taken = runCatching {
                val heardNow = heard && (Build.VERSION.SDK_INT < 30 || type and ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE != 0)
                val n = if (sharing || title == null) notification(this, people) else playNotification(this, title, heardNow)
                if (Build.VERSION.SDK_INT >= 29) startForeground(ID, n, type) else startForeground(ID, n)
            }.isSuccess
            if (!taken) continue
            val had = microphone
            kinds = type and ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE.inv()
            microphone = type != kinds
            fronted = true
            val what = if (sharing || title == null) "Sharing" else "Playing"
            if (microphone != had) AppLog.i(if (microphone) "$what: the microphone stays on behind another app" else "$what: without the microphone behind another app")
            return true
        }
        return false
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_STOP) {
            onStop?.invoke()
            if (playing == null) stopSelf() // else it goes on for what plays here (stop())
            return START_NOT_STICKY
        }
        if (intent?.action == ACTION_LEAVE) {
            onLeave?.invoke() ?: stopSelf()
            return START_NOT_STICKY
        }
        val device = intent?.getBooleanExtra(EXTRA_DEVICE, false) == true
        val keep = intent?.getBooleanExtra(EXTRA_KEEP, false) == true
        val type = when {
            Build.VERSION.SDK_INT < 29 -> 0
            device && keep -> ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION or ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
            device -> ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION
            intent?.getBooleanExtra(EXTRA_PLAY, false) == true -> if (!sharing) PLAYS else if (kinds != 0) kinds else ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
            else -> ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
        }
        if (!front(type)) {
            if (device) onProjection?.invoke(null)
            // The console's sharing goes on without the other app's sound, and what plays here without the sharing
            if (!keep && !fronted) stopSelf()
            return START_NOT_STICKY
        }
        // Over before Android had started it (end())
        if (!sharing && playing == null) {
            stopSelf()
            return START_NOT_STICKY
        }
        if (device) {
            val code = intent?.getIntExtra(EXTRA_CODE, 0) ?: 0
            @Suppress("DEPRECATION")
            val data: Intent? = if (Build.VERSION.SDK_INT >= 33) intent?.getParcelableExtra(EXTRA_DATA, Intent::class.java) else intent?.getParcelableExtra(EXTRA_DATA)
            val projection = if (data != null) runCatching {
                getSystemService(MediaProjectionManager::class.java)?.getMediaProjection(code, data)
            }.getOrNull() else null
            onProjection?.invoke(projection)
        }
        hold()
        return START_NOT_STICKY
    }

    /** The processor and the Wi-Fi stay awake while friends get the game through this device, or it plays here. */
    private fun hold() {
        if (wake == null) wake = runCatching {
            getSystemService(PowerManager::class.java)?.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "ControlTogether:sharing")?.apply {
                setReferenceCounted(false)
                acquire(12 * 60 * 60 * 1000L)
            }
        }.getOrNull()
        if (wifi == null) wifi = runCatching {
            @Suppress("DEPRECATION")
            val mode = if (Build.VERSION.SDK_INT >= 29) WifiManager.WIFI_MODE_FULL_LOW_LATENCY else WifiManager.WIFI_MODE_FULL_HIGH_PERF
            applicationContext.getSystemService(WifiManager::class.java)?.createWifiLock(mode, "ControlTogether:sharing")?.apply {
                setReferenceCounted(false)
                acquire()
            }
        }.getOrNull()
    }

    override fun onDestroy() {
        if (running === this) running = null
        runCatching { wake?.release() }
        runCatching { wifi?.release() }
        wake = null
        wifi = null
        super.onDestroy()
    }

    /** The app swiped away from the recent apps: sharing ends with it, and what plays here. */
    override fun onTaskRemoved(rootIntent: Intent?) {
        onStop?.invoke()
        onLeave?.invoke()
        stopSelf()
        super.onTaskRemoved(rootIntent)
    }
}
