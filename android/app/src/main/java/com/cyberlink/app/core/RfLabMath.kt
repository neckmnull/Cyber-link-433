package com.cyberlink.app.core

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import java.util.Locale
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.ceil
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.log10
import kotlin.math.max
import kotlin.math.pow
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.math.sqrt

/**
 * SX1268 RF math (AN1200.13 ToA, Fresnel 433.125 MHz, FSPL, LPD 69 channels),
 * geodesy (Haversine, bearing, UTM WGS-84), CRC-16/CCITT, SAS 6x6 identicon, and VCO foxhunt audio.
 */
object RfLabMath {
    const val FREQ_MHZ = 433.125
    const val BW_KHZ = 125.0
    const val E2EE_OVERHEAD = 18

    val SENS: Map<Int, Double> = mapOf(
        7 to -124.0,
        8 to -127.0,
        9 to -129.5,
        10 to -132.0,
        11 to -134.5,
        12 to -137.0,
    )

    val SNR_MIN: Map<Int, Double> = mapOf(
        7 to -7.5,
        8 to -10.0,
        9 to -12.5,
        10 to -15.0,
        11 to -17.5,
        12 to -20.0,
    )

    val LPD_CHANNELS: List<Double> = List(69) { k -> ((433.075 + 0.025 * k) * 1000.0).roundToInt() / 1000.0 }

    private val CELL_CURVE = listOf(
        4200 to 100.0, 4100 to 92.0, 4000 to 82.0, 3900 to 70.0, 3800 to 56.0,
        3700 to 40.0, 3600 to 24.0, 3500 to 13.0, 3400 to 7.0, 3300 to 3.0, 3000 to 0.0,
    )

    fun toaMs(payloadBytes: Int, sf: Int, bwKhz: Double = BW_KHZ): Double {
        val tSym = 2.0.pow(sf) / bwKhz
        val de = if (tSym > 16.0) 1 else 0
        val n = ceil((8.0 * payloadBytes - 4.0 * sf + 28.0 + 16.0) / (4.0 * (sf - 2 * de)))
        val symbols = 8.0 + max(n * 5.0, 0.0)
        return (8.0 + 4.25) * tSym + symbols * tSym
    }

    fun fsplDb(km: Double, freqMhz: Double = FREQ_MHZ): Double =
        20.0 * log10(max(km, 0.001)) + 20.0 * log10(freqMhz) + 32.44

    fun fresnelFirstZoneM(km: Double, freqMhz: Double = FREQ_MHZ): Double =
        if (km <= 0.0) 0.0 else 17.32 * sqrt((km / 2.0) * (km / 2.0) / ((freqMhz / 1000.0) * km))

    data class LinkBudgetResult(
        val sensitivityDbm: Double,
        val eirpDbm: Double,
        val maxRangeKm: Double,
        val rxDbm: Double,
        val marginDb: Double,
        val snrMinDb: Double,
    )

    fun linkBudget(
        sf: Int,
        txDbm: Double = 10.0,
        gtxDbi: Double = 2.15,
        grxDbi: Double = 2.15,
        lossDb: Double = 1.5,
        fadeMarginDb: Double = 10.0,
        distanceKm: Double = 2.0,
    ): LinkBudgetResult {
        val sens = SENS[sf] ?: -129.5
        val eirp = txDbm + gtxDbi - lossDb
        val allowed = eirp + grxDbi - sens - fadeMarginDb
        val maxKm = 10.0.pow((allowed - 20.0 * log10(FREQ_MHZ) - 32.44) / 20.0)
        val rx = eirp + grxDbi - fsplDb(distanceKm)
        return LinkBudgetResult(sens, eirp, maxKm, rx, rx - sens, SNR_MIN[sf] ?: -12.5)
    }

    fun quantile(sorted: List<Double>, q: Double): Double {
        if (sorted.isEmpty()) return 0.0
        val pos = (sorted.size - 1) * q
        val lo = floor(pos).toInt()
        val hi = ceil(pos).toInt()
        return sorted[lo] + (sorted[hi] - sorted[lo]) * (pos - lo)
    }

    data class BenchSummary(
        val sent: Int,
        val ok: Int,
        val pdrPct: Double,
        val medianRttMs: Double,
        val p95RttMs: Double,
        val dutyCyclePct: Double,
    )

    fun benchStats(rows: List<BenchRow>, elapsedMs: Long): BenchSummary {
        val okRows = rows.filter { it.delivered && it.rttMs.isFinite() }
        val rtts = okRows.map { it.rttMs }.sorted()
        val totalAir = rows.sumOf { it.toaMs }
        return BenchSummary(
            sent = rows.size,
            ok = okRows.size,
            pdrPct = if (rows.isEmpty()) 0.0 else 100.0 * okRows.size / rows.size,
            medianRttMs = quantile(rtts, 0.5),
            p95RttMs = quantile(rtts, 0.95),
            dutyCyclePct = if (elapsedMs > 0L) 100.0 * totalAir / elapsedMs.toDouble() else 0.0,
        )
    }

    fun benchCsv(rows: List<BenchRow>, meta: String): String = buildString {
        append("# Cyber-Link 433 bench; ").append(meta).append('\n')
        append("seq,delivered,rtt_ms,rssi_dbm,snr_db,toa_ms\n")
        for (r in rows) {
            append(r.seq).append(',')
            append(if (r.delivered) 1 else 0).append(',')
            append(if (r.rttMs.isFinite()) String.format(Locale.US, "%.1f", r.rttMs) else "").append(',')
            append(if (r.rssi.isFinite()) String.format(Locale.US, "%.1f", r.rssi) else "").append(',')
            append(if (r.snr.isFinite()) String.format(Locale.US, "%.1f", r.snr) else "").append(',')
            append(String.format(Locale.US, "%.1f", r.toaMs)).append('\n')
        }
    }

    fun noiseFloor(row: List<Double>): Double =
        if (row.isEmpty()) -118.0 else quantile(row.sorted(), 0.5)

    fun pickCleanChannel(history: List<List<Double>>): Int {
        if (history.isEmpty()) return -1
        val n = history.first().size
        if (n < 3) return -1
        val avg = DoubleArray(n) { k -> history.sumOf { it.getOrElse(k) { -118.0 } } / history.size }
        var best = 1
        var bestV = Double.POSITIVE_INFINITY
        for (k in 1 until n - 1) {
            val v = avg[k - 1] + 2.0 * avg[k] + avg[k + 1]
            if (v < bestV) {
                bestV = v
                best = k
            }
        }
        return best
    }

    fun cellPct(mv: Double): Double {
        if (mv >= CELL_CURVE.first().first) return 100.0
        for (i in 1 until CELL_CURVE.size) {
            val (m1, p1) = CELL_CURVE[i]
            if (mv >= m1) {
                val (m0, p0) = CELL_CURVE[i - 1]
                return p1 + (mv - m1) * (p0 - p1) / (m0 - m1)
            }
        }
        return 0.0
    }

    fun distanceMeters(a: GpsPoint, b: GpsPoint): Double {
        val r = 6_371_000.0
        val rad = PI / 180.0
        val x = (b.lon - a.lon) * rad * cos((a.lat + b.lat) * 0.5 * rad)
        val y = (b.lat - a.lat) * rad
        return hypot(x, y) * r
    }

    fun bearingDeg(a: GpsPoint, b: GpsPoint): Double {
        val rad = PI / 180.0
        val dLon = (b.lon - a.lon) * rad
        val la = a.lat * rad
        val lb = b.lat * rad
        val y = sin(dLon) * cos(lb)
        val x = cos(la) * sin(lb) - sin(la) * cos(lb) * cos(dLon)
        return ((atan2(y, x) * 180.0 / PI) + 360.0) % 360.0
    }

    data class UtmCoord(val zone: Int, val band: Char, val easting: Int, val northing: Int)

    fun toUtm(lat: Double, lon: Double): UtmCoord {
        val zone = (floor((lon + 180.0) / 6.0).toInt() + 1).coerceIn(1, 60)
        val bands = "CDEFGHJKLMNPQRSTUVWX"
        val band = bands[((floor((lat + 80.0) / 8.0).toInt()).coerceIn(0, bands.lastIndex))]
        val a = 6378137.0
        val e2 = 0.00669437999014
        val k0 = 0.9996
        val phi = Math.toRadians(lat)
        val lam = Math.toRadians(lon)
        val lam0 = Math.toRadians(((zone - 1) * 6 - 180 + 3).toDouble())
        val sinP = sin(phi)
        val cosP = cos(phi)
        val tanP = sinP / cosP
        val n = a / sqrt(1.0 - e2 * sinP * sinP)
        val t = tanP * tanP
        val c = (e2 / (1.0 - e2)) * cosP * cosP
        val aa = cosP * (lam - lam0)
        val m = a * (
            (1 - e2 / 4 - 3 * e2 * e2 / 64) * phi -
                (3 * e2 / 8 + 3 * e2 * e2 / 32) * sin(2 * phi) +
                (15 * e2 * e2 / 256) * sin(4 * phi)
            )
        val easting = k0 * n * (aa + (1 - t + c) * aa.pow(3) / 6 + (5 - 18 * t + t * t) * aa.pow(5) / 120) + 500_000.0
        var northing = k0 * (m + n * tanP * (aa * aa / 2 + (5 - t + 9 * c + 4 * c * c) * aa.pow(4) / 24))
        if (lat < 0) northing += 10_000_000.0
        return UtmCoord(zone, band, easting.roundToInt(), northing.roundToInt())
    }

    fun crc16Ccitt(bytes: ByteArray): Int {
        var c = 0xFFFF
        for (raw in bytes) {
            c = c xor ((raw.toInt() and 0xFF) shl 8)
            repeat(8) {
                c = if ((c and 0x8000) != 0) ((c shl 1) xor 0x1021) and 0xFFFF else (c shl 1) and 0xFFFF
            }
        }
        return c
    }

    fun fnv1a32(str: String): Long {
        var h = 0x811c9dc5L
        for (b in str.toByteArray(Charsets.UTF_8)) {
            h = h xor (b.toLong() and 0xFFL)
            h = (h * 0x01000193L) and 0xFFFFFFFFL
        }
        return h
    }

    /** 6x6 4-tone (0..3) deterministic SAS Identicon grid compatible with web companion. */
    fun identiconGrid(sasCode: String): List<List<Int>> = List(6) { y ->
        var x = fnv1a32("CL433-KEY|$sasCode|$y")
        List(6) {
            val tone = (x and 3L).toInt()
            x = x ushr 2
            tone
        }
    }

    fun sasPairs(sas: String): String =
        sas.chunked(2).joinToString(" · ")

    /** Continuous shortest-arc angle unwrapper so compass needles never spin 358 deg backwards across North. */
    fun unwrapAngleShortestArc(previousAngle: Float, targetDeg: Float): Float {
        val normTarget = ((targetDeg % 360f) + 360f) % 360f
        val normPrev = ((previousAngle % 360f) + 360f) % 360f
        var delta = normTarget - normPrev
        if (delta > 180f) delta -= 360f
        if (delta < -180f) delta += 360f
        return previousAngle + delta
    }
}

/**
 * Geiger-style RF foxhunt audio tone generator (frequency and cadence rise with signal strength).
 */
class AudioVcoBeeper {
    @Volatile private var running = false
    @Volatile private var strength = 0.0
    private var thread: Thread? = null

    fun setStrength(value: Double) {
        strength = value.coerceIn(0.0, 1.0)
    }

    fun start() {
        if (running) return
        running = true
        thread = Thread {
            val sr = 16_000
            val minBuf = AudioTrack.getMinBufferSize(
                sr,
                AudioFormat.CHANNEL_OUT_MONO,
                AudioFormat.ENCODING_PCM_16BIT,
            ).coerceAtLeast(1600)
            val track = runCatching {
                AudioTrack.Builder()
                    .setAudioAttributes(
                        AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_ASSISTANCE_SONIFICATION)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build()
                    )
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setSampleRate(sr)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                            .build()
                    )
                    .setBufferSizeInBytes(minBuf)
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .build()
            }.getOrNull() ?: return@Thread

            try {
                track.play()
                val beepSamples = (sr * 0.055).toInt()
                val pcm = ShortArray(beepSamples)
                while (running) {
                    val s = strength
                    val freq = 340.0 + s * 760.0
                    for (i in pcm.indices) {
                        val env = when {
                            i < 80 -> i / 80.0
                            i > pcm.size - 120 -> (pcm.size - i) / 120.0
                            else -> 1.0
                        }
                        pcm[i] = (sin(2.0 * PI * freq * i / sr) * env * 12_000.0).toInt().toShort()
                    }
                    track.write(pcm, 0, pcm.size)
                    val gapMs = (750.0 - s * 610.0).toLong().coerceIn(90L, 850L)
                    try {
                        Thread.sleep(gapMs)
                    } catch (_: InterruptedException) {
                        break
                    }
                }
            } finally {
                runCatching { track.stop() }
                runCatching { track.release() }
            }
        }.apply {
            name = "cl-vco-beeper"
            isDaemon = true
            start()
        }
    }

    fun stop() {
        running = false
        thread?.interrupt()
        thread = null
    }
}
