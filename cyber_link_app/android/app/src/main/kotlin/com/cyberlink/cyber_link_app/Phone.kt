package com.cyberlink.cyber_link_app

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.hardware.GeomagneticField
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.AudioTrack
import android.media.MediaRecorder
import android.speech.tts.TextToSpeech
import io.flutter.plugin.common.BinaryMessenger
import io.flutter.plugin.common.EventChannel
import io.flutter.plugin.common.MethodCall
import io.flutter.plugin.common.MethodChannel
import java.util.Locale
import kotlin.concurrent.thread

/** Compass, sound, voice and files of the phone; the other side is lib/core/phone.dart. */
internal class Phone(private val activity: Activity, messenger: BinaryMessenger) :
    MethodChannel.MethodCallHandler, EventChannel.StreamHandler, SensorEventListener {
    private val sensors = activity.getSystemService(SensorManager::class.java)
    private var headings: EventChannel.EventSink? = null
    private var lastHeading = 0L

    private var track: AudioTrack? = null
    private var pendingListen: Pair<Int, MethodChannel.Result>? = null
    private var pendingFile: Pair<String, MethodChannel.Result>? = null
    @Volatile private var recording = false

    private var voice: TextToSpeech? = null
    private var voiceReady = false
    private val waitingForVoice = mutableListOf<() -> Unit>()

    init {
        MethodChannel(messenger, "cyberlink/phone").setMethodCallHandler(this)
        EventChannel(messenger, "cyberlink/compass").setStreamHandler(this)
    }

    override fun onMethodCall(call: MethodCall, result: MethodChannel.Result) {
        try {
            when (call.method) {
                "declination" -> result.success(GeomagneticField(call.argument<Double>("lat")!!.toFloat(),
                    call.argument<Double>("lon")!!.toFloat(), 0f, System.currentTimeMillis()).declination.toDouble())
                "play" -> {
                    play(call.argument<ByteArray>("pcm")!!, call.argument<Int>("rate")!!, call.argument<Boolean>("loop") == true)
                    result.success(null)
                }
                "stop" -> {
                    stopSound()
                    result.success(null)
                }
                "listen" -> listen(call.argument<Int>("seconds")!!, result)
                "speak" -> speak(call.argument<String>("text")!!, result)
                "hush" -> {
                    voice?.stop()
                    result.success(null)
                }
                "saveGpx" -> saveGpx(call.argument<String>("gpx")!!, result)
                else -> result.notImplemented()
            }
        } catch (_: RuntimeException) {
            result.error("phone", "Телефон не выполнил команду", null)
        }
    }

    // ---------------------------------------------------------------- compass

    override fun onListen(arguments: Any?, events: EventChannel.EventSink) {
        val sensor = sensors.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)
        if (sensor == null || !sensors.registerListener(this, sensor, SensorManager.SENSOR_DELAY_UI)) {
            events.error("compass", "В телефоне нет компаса", null)
            return
        }
        headings = events
    }

    override fun onCancel(arguments: Any?) {
        headings = null
        sensors.unregisterListener(this)
    }

    override fun onSensorChanged(event: SensorEvent) {
        if (event.timestamp - lastHeading < 100_000_000L) return
        lastHeading = event.timestamp
        val matrix = FloatArray(9)
        // Some phones refuse the fifth number, the possible error.
        SensorManager.getRotationMatrixFromVector(matrix, event.values.copyOf(4))
        val azimuth = Math.toDegrees(SensorManager.getOrientation(matrix, FloatArray(3))[0].toDouble())
        // The sensor speaks of the long side of the phone, the picture turns with the screen.
        @Suppress("DEPRECATION")
        val turned = activity.windowManager.defaultDisplay.rotation * 90
        val error = event.values.getOrNull(4)?.takeIf { it >= 0 }?.let { Math.toDegrees(it.toDouble()) }
        headings?.success(mapOf("heading" to (azimuth + turned + 720) % 360, "error" to error))
    }

    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) = Unit

    // ------------------------------------------------------------------ sound

    private fun play(pcm: ByteArray, rate: Int, loop: Boolean) {
        stopSound()
        val next = AudioTrack.Builder()
            .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
            .setAudioFormat(AudioFormat.Builder().setSampleRate(rate).setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                .setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
            .setTransferMode(AudioTrack.MODE_STATIC)
            .setBufferSizeInBytes(pcm.size)
            .build()
        track = next
        check(next.write(pcm, 0, pcm.size) == pcm.size)
        if (loop) check(next.setLoopPoints(0, pcm.size / 2, -1) == AudioTrack.SUCCESS)
        next.play()
    }

    private fun stopSound() {
        track?.release()
        track = null
        recording = false
    }

    private fun listen(seconds: Int, result: MethodChannel.Result) {
        if (recording || pendingListen != null) {
            result.error("phone", "Запись уже идёт", null)
        } else if (activity.checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            pendingListen = seconds to result
            activity.requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), MICROPHONE)
        } else record(seconds, result)
    }

    /** The answer to the question about the microphone; false: it was another question. */
    fun onPermission(code: Int, granted: Boolean): Boolean {
        if (code != MICROPHONE) return false
        val (seconds, result) = pendingListen ?: return true
        pendingListen = null
        if (granted) record(seconds, result) else result.error("phone", "Нет разрешения на микрофон", null)
        return true
    }

    @SuppressLint("MissingPermission") // checked in listen()
    private fun record(seconds: Int, result: MethodChannel.Result) {
        recording = true
        thread {
            val pcm = ByteArray(MODEM_RATE * 2 * seconds)
            var size = 0
            val done = runCatching {
                val least = AudioRecord.getMinBufferSize(MODEM_RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT)
                val input = AudioRecord(MediaRecorder.AudioSource.VOICE_RECOGNITION, MODEM_RATE,
                    AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, maxOf(least, MODEM_RATE))
                try {
                    check(input.state == AudioRecord.STATE_INITIALIZED)
                    input.startRecording()
                    while (recording && size < pcm.size) {
                        val read = input.read(pcm, size, minOf(4800, pcm.size - size))
                        check(read > 0)
                        size += read
                    }
                } finally {
                    input.release()
                }
            }
            recording = false
            activity.runOnUiThread {
                if (done.isSuccess) result.success(pcm.copyOf(size))
                else result.error("phone", "Микрофон занят или недоступен", null)
            }
        }
    }

    // ------------------------------------------------------------------ voice

    private fun speak(text: String, result: MethodChannel.Result) {
        val say = {
            val engine = voice
            if (engine != null && engine.setLanguage(Locale.forLanguageTag("ru")) >= TextToSpeech.LANG_AVAILABLE &&
                engine.speak(text, TextToSpeech.QUEUE_ADD, null, "cyberlink") == TextToSpeech.SUCCESS) result.success(null)
            else result.error("phone", "В телефоне нет русского голоса", null)
        }
        if (voiceReady) return say()
        waitingForVoice += say
        if (voice != null) return
        voice = TextToSpeech(activity.applicationContext) { status ->
            activity.runOnUiThread {
                voiceReady = status == TextToSpeech.SUCCESS
                if (!voiceReady) voice = null
                waitingForVoice.toList().also { waitingForVoice.clear() }.forEach { it() }
            }
        }
    }

    // ------------------------------------------------------------------ files

    private fun saveGpx(gpx: String, result: MethodChannel.Result) {
        if (pendingFile != null) return result.error("phone", "Файл уже сохраняется", null)
        activity.startActivityForResult(Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "application/gpx+xml"
            putExtra(Intent.EXTRA_TITLE, "cyber-link.gpx")
        }, GPX)
        pendingFile = gpx to result
    }

    /** False: the result belongs to somebody else. */
    fun onResult(code: Int, resultCode: Int, data: Intent?): Boolean {
        if (code != GPX) return false
        val (gpx, result) = pendingFile ?: return true
        pendingFile = null
        val file = data?.data
        if (resultCode != Activity.RESULT_OK || file == null) {
            result.success(false)
            return true
        }
        thread {
            val done = runCatching { activity.contentResolver.openOutputStream(file, "wt")!!.use { it.write(gpx.toByteArray()) } }
            activity.runOnUiThread {
                if (done.isSuccess) result.success(true) else result.error("phone", "Файл не записался", null)
            }
        }
        return true
    }

    /** The screen went away: nothing sounds, nothing listens. */
    fun quiet() {
        stopSound()
        voice?.stop()
    }

    fun close() {
        quiet()
        onCancel(null)
        voice?.shutdown()
        voice = null
    }

    private companion object {
        const val MICROPHONE = 414
        const val GPX = 415
        const val MODEM_RATE = 24_000 // AcousticModem.sampleRate
    }
}
