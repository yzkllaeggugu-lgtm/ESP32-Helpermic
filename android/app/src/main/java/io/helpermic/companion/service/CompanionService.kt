package io.helpermic.companion.service

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.content.pm.PackageManager
import android.os.Build
import android.os.IBinder
import android.os.PowerManager
import io.helpermic.companion.R
import io.helpermic.companion.core.CompanionManager
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch
import kotlinx.coroutines.delay

/** Keeps the local socket available while the user works with the stick or locks the phone. */
class CompanionService : Service() {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private lateinit var manager: CompanionManager
    private lateinit var notifications: NotificationManager
    private var foregroundStarted = false
    private var wakeLock: PowerManager.WakeLock? = null

    /** Held only while the user has enabled the connection; renewed with a bounded timeout. */
    private fun updateWakeLock() {
        val shouldHold = BackgroundConnectionPrefs.keepCpuAwake(this) &&
            BackgroundConnectionPrefs.connectionRequested(this) && foregroundStarted
        if (!shouldHold) {
            wakeLock?.let { if (it.isHeld) it.release() }
            wakeLock = null
            return
        }
        try {
            val current = wakeLock ?: (getSystemService(POWER_SERVICE) as PowerManager)
                .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "HelperMic:BackgroundBluetooth").apply {
                    setReferenceCounted(false)
                }.also { wakeLock = it }
            current.acquire(10 * 60 * 1000L)
        } catch (_: Exception) {
            manager.diagnostics.event("POWER", "Could not hold partial CPU wake lock")
        }
    }

    override fun onCreate() {
        super.onCreate()
        manager = CompanionManager.get(this)
        notifications = getSystemService(NotificationManager::class.java)
        notifications.createNotificationChannel(NotificationChannel(CHANNEL_ID, "Связь со стиком", NotificationManager.IMPORTANCE_LOW)
            .apply { description = "Фоновое подключение HelperMic и обработка записей"; setShowBadge(false) })
        try {
            startForeground(NOTIFICATION_ID, notification("Ожидаю стик"), ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
            foregroundStarted = true
            updateWakeLock()
            scope.launch {
                // Keep renewing the bounded lock while connection is explicitly enabled.
                while (foregroundStarted) {
                    delay(5 * 60 * 1000L)
                    updateWakeLock()
                }
            }
            scope.launch {
                manager.bridge.collect { state ->
                    if (Build.VERSION.SDK_INT < 33 || checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED) {
                        notifications.notify(NOTIFICATION_ID, notification(state.activeJob?.takeIf { !it.status.finished }?.status?.label ?: state.linkStatus))
                    }
                }
            }
        } catch (e: Exception) {
            manager.reportServiceError("Android не разрешил фоновую связь. Откройте приложение и запустите её ещё раз.")
            stopSelf()
        }
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_STOP) {
            BackgroundConnectionPrefs.setConnectionRequested(this, false)
            stopSelf()
            return START_NOT_STICKY
        }
        if (!foregroundStarted) {
            stopSelf()
            return START_NOT_STICKY
        }
        // START_STICKY system restart is allowed only if the user left the link enabled.
        if (!BackgroundConnectionPrefs.connectionRequested(this)) {
            stopSelf()
            return START_NOT_STICKY
        }
        updateWakeLock()
        if (intent?.action == ACTION_REFRESH_POWER) return START_STICKY
        scope.launch {
            try {
                manager.startServer()
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                manager.reportServiceError("Не удалось включить связь: ${e.message?.take(180) ?: "ошибка подключения"}")
                BackgroundConnectionPrefs.setConnectionRequested(this@CompanionService, false)
                stopSelf()
            }
        }
        return START_STICKY
    }

    override fun onDestroy() {
        scope.cancel()
        manager.stopServer()
        wakeLock?.let { if (it.isHeld) it.release() }
        wakeLock = null
        if (foregroundStarted) stopForeground(STOP_FOREGROUND_REMOVE)
        foregroundStarted = false
        super.onDestroy()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    private fun notification(text: String): Notification {
        val launch = packageManager.getLaunchIntentForPackage(packageName)
            ?: Intent().setClassName(packageName, "io.helpermic.companion.MainActivity")
        val content = PendingIntent.getActivity(this, 0, launch,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        val stop = PendingIntent.getService(this, 1, Intent(this, CompanionService::class.java).setAction(ACTION_STOP),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        return Notification.Builder(this, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_helpermic)
            .setContentTitle("HelperMic · связь активна")
            .setContentText(text)
            .setContentIntent(content)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setCategory(Notification.CATEGORY_SERVICE)
            .addAction(Notification.Action.Builder(null, "Остановить", stop).build())
            .apply { if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE) }
            .build()
    }

    companion object {
        const val ACTION_STOP = "io.helpermic.companion.STOP"
        const val ACTION_REFRESH_POWER = "io.helpermic.companion.REFRESH_POWER"
        private const val CHANNEL_ID = "helpermic_connection"
        private const val NOTIFICATION_ID = 4_000
    }
}
