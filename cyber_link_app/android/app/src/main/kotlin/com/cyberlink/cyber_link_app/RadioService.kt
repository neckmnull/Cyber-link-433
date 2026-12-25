package com.cyberlink.cyber_link_app

import android.app.*
import android.content.Context
import android.content.Intent
import android.os.*
import io.flutter.plugin.common.MethodChannel

// The Flutter engine owns the in-memory session and the 32-entry receive
// window. Drive that same poller while the activity has no visible frames.
class RadioService : Service() {
    companion object {
        var channel: MethodChannel? = null
        var background = false
        const val MESSAGE = 42
        const val SOS = 43
        private const val WATCH = "radio"
        private const val INBOX = "messages"
        private const val ALERTS = "sos"

        private fun notification(context: Context, id: String, text: String): Notification {
            val open = PendingIntent.getActivity(context, 0, Intent(context, MainActivity::class.java),
                PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
            @Suppress("DEPRECATION")
            val builder = if (Build.VERSION.SDK_INT >= 26) Notification.Builder(context, id)
                else Notification.Builder(context)
            return builder.setSmallIcon(
                if (id == ALERTS) android.R.drawable.stat_sys_warning
                else android.R.drawable.stat_notify_chat
            )
                .setContentTitle(text).setContentIntent(open)
                .setVisibility(Notification.VISIBILITY_PRIVATE)
                .setOngoing(id == WATCH).setAutoCancel(id != WATCH).build()
        }

        fun notifyMessage(context: Context, text: String = "Новое сообщение") {
            val manager = context.getSystemService(NotificationManager::class.java)
            if (manager.areNotificationsEnabled()) {
                manager.notify(MESSAGE, notification(context, INBOX, text))
            }
        }

        fun notifySos(context: Context) {
            val manager = context.getSystemService(NotificationManager::class.java)
            if (manager.areNotificationsEnabled()) {
                manager.notify(SOS, notification(context, ALERTS, "Получен сигнал SOS"))
            }
        }
    }

    private val handler = Handler(Looper.getMainLooper())
    private val cpu by lazy {
        getSystemService(PowerManager::class.java)
            .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "CyberLink:Radio").apply {
                setReferenceCounted(false)
            }
    }
    private var lastResponse = SystemClock.elapsedRealtime()
    private var pending = false

    private val tick = object : Runnable {
        override fun run() {
            val bridge = channel
            if (bridge == null || SystemClock.elapsedRealtime() - lastResponse >= 120_000) {
                stopSelf()
                return
            }
            if (!background) {
                if (cpu.isHeld) cpu.release()
                lastResponse = SystemClock.elapsedRealtime()
            } else if (!pending) {
                cpu.acquire(30_000)
                pending = true
                bridge.invokeMethod("poll", null, object : MethodChannel.Result {
                    override fun success(result: Any?) {
                        pending = false
                        if (result == true) lastResponse = SystemClock.elapsedRealtime()
                    }
                    override fun error(code: String, message: String?, details: Any?) = stopSelf()
                    override fun notImplemented() = stopSelf()
                })
            }
            handler.postDelayed(this, 2500)
        }
    }

    override fun onCreate() {
        super.onCreate()
        if (Build.VERSION.SDK_INT >= 26) {
            val manager = getSystemService(NotificationManager::class.java)
            manager.createNotificationChannel(NotificationChannel(WATCH, "Связь с рацией", NotificationManager.IMPORTANCE_LOW))
            manager.createNotificationChannel(NotificationChannel(INBOX, "Сообщения", NotificationManager.IMPORTANCE_DEFAULT))
            manager.createNotificationChannel(NotificationChannel(ALERTS, "Сигналы SOS", NotificationManager.IMPORTANCE_HIGH))
        }
        startForeground(41, notification(this, WATCH, "Опрос рации включён"))
        handler.post(tick)
    }

    override fun onStartCommand(intent: Intent?, flags: Int, id: Int) = START_NOT_STICKY
    override fun onBind(intent: Intent?) = null

    override fun onDestroy() {
        handler.removeCallbacksAndMessages(null)
        if (cpu.isHeld) cpu.release()
        super.onDestroy()
    }
}
