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
 * is what is shared, with the microphone's kind while the host talks. Without the microphone where
 * Android 14 does not allow it (the app is behind another one, or may not record), and as a connected
 * device alone where the screen's projection is over (another app's sound that was stopped). Before
 * Android 11 there is no such kind, and a microphone needs none.
 */
internal fun sharingKinds(sdk: Int, kinds: Int, voice: Boolean): List<Int> {
    if (sdk < 30) return listOf(kinds)
    val microphone = if (voice) ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE else 0
    return listOf(kinds, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE).flatMap { listOf(it or microphone, it) }.distinct()
}

/**
 * Keeps sharing going while the app is in the background (the game on this device, another app, the
 * screen off): Android's notification "Sharing with friends" with Stop sharing, the processor and the
 * Wi-Fi kept awake. For this device's own screen it is also where Android hands out the screen
 * (a MediaProjection may only be made once such a service runs, since Android 14).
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

        /** Stop sharing, from the notification's button (MainActivity sets it). */
        @Volatile var onStop: (() -> Unit)? = null
        /** This device's screen, once the service runs: the projection, or null when Android gave none. */
        @Volatile var onProjection: ((MediaProjection?) -> Unit)? = null

        /** The host's voice chat is on (voice()); who is here, for the notification; the service while it runs. */
        @Volatile private var voice = false
        @Volatile private var people = 1
        private var running: HostingService? = null

        /** Sharing one's console or game computer. */
        fun startConsole(context: Context) = start(context, Intent(context, HostingService::class.java))

        /** Sharing this device's screen, with what Android's "Start now" answered. */
        fun startDevice(context: Context, code: Int, data: Intent) =
            start(context, Intent(context, HostingService::class.java).putExtra(EXTRA_DEVICE, true).putExtra(EXTRA_CODE, code).putExtra(EXTRA_DATA, data))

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
            running?.let { if (it.kinds != 0 && it.microphone != on) it.front(it.kinds) }
        }

        fun stop(context: Context) {
            voice = false
            people = 1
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
                .setContentTitle("${k.name.ifBlank { "Somebody" }} wants to join")
                .setContentText((if (k.web) "From a web browser. " else "") + "Open ControlTogether to let them in.")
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

        /** What the notification says now: who is here. */
        fun update(context: Context, people: Int) {
            this.people = people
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

    override fun onCreate() {
        super.onCreate()
        running = this
    }

    /** Into the foreground as these kinds of service, or again as others; false if Android took none of it. */
    private fun front(wanted: Int): Boolean {
        val talking = voice && checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED
        for (type in sharingKinds(Build.VERSION.SDK_INT, wanted, talking)) {
            val taken = runCatching {
                val n = notification(this, people)
                if (Build.VERSION.SDK_INT >= 29) startForeground(ID, n, type) else startForeground(ID, n)
            }.isSuccess
            if (!taken) continue
            val had = microphone
            kinds = type and ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE.inv()
            microphone = type != kinds
            if (microphone != had) AppLog.i(if (microphone) "Sharing: the microphone stays on behind another app" else "Sharing: without the microphone behind another app")
            return true
        }
        return false
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_STOP) {
            onStop?.invoke()
            stopSelf()
            return START_NOT_STICKY
        }
        val device = intent?.getBooleanExtra(EXTRA_DEVICE, false) == true
        val keep = intent?.getBooleanExtra(EXTRA_KEEP, false) == true
        val type = when {
            Build.VERSION.SDK_INT < 29 -> 0
            device && keep -> ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION or ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
            device -> ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION
            else -> ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
        }
        if (!front(type)) {
            if (device) onProjection?.invoke(null)
            // The console's sharing goes on without the other app's sound
            if (!keep) stopSelf()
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

    /** The processor and the Wi-Fi stay awake while friends get the game through this device. */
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

    /** The app swiped away from the recent apps: sharing ends with it. */
    override fun onTaskRemoved(rootIntent: Intent?) {
        onStop?.invoke()
        stopSelf()
        super.onTaskRemoved(rootIntent)
    }
}
