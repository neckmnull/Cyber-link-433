package com.cyberlink.cyber_link_app

import android.Manifest
import android.app.NotificationManager
import android.content.Intent
import android.content.pm.PackageManager
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.os.Build
import android.os.Bundle
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodChannel
import java.net.HttpURLConnection
import java.net.Proxy
import java.net.URL
import java.util.concurrent.Executors

class MainActivity : FlutterActivity() {
    private val workers = Executors.newFixedThreadPool(3)
    private var permission: MethodChannel.Result? = null
    private var phone: Phone? = null
    private val service by lazy { Intent(this, RadioService::class.java) }
    private val manager by lazy { getSystemService(NotificationManager::class.java) }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (Build.VERSION.SDK_INT >= 33) setRecentsScreenshotEnabled(false)
    }

    override fun configureFlutterEngine(engine: FlutterEngine) {
        super.configureFlutterEngine(engine)
        val messenger = engine.dartExecutor.binaryMessenger
        phone = Phone(this, messenger)
        RadioService.channel = MethodChannel(messenger, "cyberlink/background").apply {
            setMethodCallHandler { call, result ->
                when (call.method) {
                    "permission" -> {
                        if (permission != null) result.success(false)
                        else if (Build.VERSION.SDK_INT >= 33 &&
                            checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                            permission = result
                            requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 413)
                        } else result.success(manager.areNotificationsEnabled())
                    }
                    "start" -> result.success(runCatching {
                        check(manager.areNotificationsEnabled())
                        if (Build.VERSION.SDK_INT >= 26) startForegroundService(service)
                        else startService(service)
                        true
                    }.getOrDefault(false))
                    "stop" -> {
                        stopService(service)
                        manager.cancel(RadioService.MESSAGE)
                        manager.cancel(RadioService.SOS)
                        result.success(null)
                    }
                    "message" -> {
                        if (RadioService.background) RadioService.notifyMessage(this@MainActivity)
                        result.success(null)
                    }
                    "group_message" -> {
                        if (RadioService.background) {
                            RadioService.notifyMessage(this@MainActivity, "Новое сообщение в группе")
                        }
                        result.success(null)
                    }
                    "sos" -> {
                        if (RadioService.background) RadioService.notifySos(this@MainActivity)
                        result.success(null)
                    }
                    else -> result.notImplemented()
                }
            }
        }
        MethodChannel(messenger, "cyberlink/http").setMethodCallHandler { call, result ->
            val path = call.argument<String>("path")!!
            val form = call.argument<String>("form")
            val cookie = call.argument<String>("cookie")
            workers.execute {
                try {
                    val response = request(path, form, cookie)
                    runOnUiThread { result.success(response) }
                } catch (_: Exception) {
                    runOnUiThread { result.error("offline", "Нет связи с рацией", null) }
                }
            }
        }
    }

    // Bind only the radio requests to its local Wi-Fi. The system may still
    // use mobile data as the default network for everything else.
    @Suppress("DEPRECATION")
    private fun request(path: String, form: String?, cookie: String?): Map<String, Any?> {
        val cm = getSystemService(ConnectivityManager::class.java)
        val wifi = cm.allNetworks.first { net ->
            cm.getNetworkCapabilities(net)?.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) == true &&
                cm.getLinkProperties(net)?.linkAddresses?.any {
                    it.address.hostAddress?.startsWith("192.168.4.") == true
                } == true
        }
        val url = URL("http://192.168.4.1$path")
        val conn = wifi.openConnection(url, Proxy.NO_PROXY) as HttpURLConnection
        try {
            conn.instanceFollowRedirects = false
            conn.connectTimeout = 3500
            conn.readTimeout = 4000
            conn.useCaches = false
            if (cookie != null) conn.setRequestProperty("Cookie", cookie)
            if (form != null) {
                val bytes = form.toByteArray()
                conn.requestMethod = "POST"
                conn.doOutput = true
                conn.setRequestProperty("X-CyberLink", "1")
                conn.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
                conn.setFixedLengthStreamingMode(bytes.size)
                conn.outputStream.use { it.write(bytes) }
            }
            val code = conn.responseCode
            val stream = if (code >= 400) conn.errorStream else conn.inputStream
            return mapOf("code" to code, "cookie" to conn.getHeaderField("Set-Cookie"),
                "body" to stream?.bufferedReader()?.use { it.readText() }.orEmpty())
        } finally {
            conn.disconnect()
        }
    }

    override fun onRequestPermissionsResult(code: Int, permissions: Array<out String>, results: IntArray) {
        if (code == 413) {
            permission?.success(results.firstOrNull() == PackageManager.PERMISSION_GRANTED)
            permission = null
        } else if (phone?.onPermission(code, results.firstOrNull() == PackageManager.PERMISSION_GRANTED) != true) {
            super.onRequestPermissionsResult(code, permissions, results)
        }
    }

    override fun onActivityResult(code: Int, result: Int, data: Intent?) {
        if (phone?.onResult(code, result, data) != true) super.onActivityResult(code, result, data)
    }

    override fun onPause() {
        phone?.quiet()
        super.onPause()
    }

    override fun onStop() {
        RadioService.background = true
        super.onStop()
    }

    override fun onResume() {
        super.onResume()
        RadioService.background = false
        manager.cancel(RadioService.MESSAGE)
        manager.cancel(RadioService.SOS)
    }

    override fun onDestroy() {
        RadioService.channel = null
        phone?.close()
        stopService(service)
        workers.shutdown()
        super.onDestroy()
    }
}
