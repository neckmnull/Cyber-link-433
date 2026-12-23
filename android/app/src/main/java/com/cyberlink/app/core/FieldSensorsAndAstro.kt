package com.cyberlink.app.core

import java.text.SimpleDateFormat
import java.util.Calendar
import java.util.Date
import java.util.Locale
import java.util.TimeZone
import kotlin.math.PI
import kotlin.math.acos
import kotlin.math.asin
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.pow
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.math.tan

/**
 * Pure-Kotlin offline NOAA Solar calculator: sunrise, sunset, civil twilight,
 * remaining daylight, and solar azimuth/elevation for optical compass calibration.
 */
object AstronomicalCalc {
    data class SolarSnapshot(
        val sunriseHhMm: String,
        val sunsetHhMm: String,
        val civilDuskHhMm: String,
        val remainingDaylightMin: Int,
        val isDaylight: Boolean,
        val solarAzimuthDeg: Double,
        val solarElevationDeg: Double,
    )

    private fun formatMin(totalMin: Double): String {
        val m = (((totalMin.roundToInt()) % 1440) + 1440) % 1440
        return String.format(Locale.US, "%02d:%02d", m / 60, m % 60)
    }

    fun compute(
        lat: Double,
        lon: Double,
        epochMs: Long = System.currentTimeMillis(),
        tzOffsetHours: Double = TimeZone.getDefault().getOffset(epochMs) / 3_600_000.0,
    ): SolarSnapshot {
        val cal = Calendar.getInstance(TimeZone.getTimeZone("UTC")).apply { timeInMillis = epochMs }
        val dayOfYear = cal.get(Calendar.DAY_OF_YEAR)
        val utcMin = cal.get(Calendar.HOUR_OF_DAY) * 60.0 + cal.get(Calendar.MINUTE) + cal.get(Calendar.SECOND) / 60.0
        val localMin = ((utcMin + tzOffsetHours * 60.0) % 1440.0 + 1440.0) % 1440.0

        // Fractional year gamma (radians)
        val gamma = (2.0 * PI / 365.0) * (dayOfYear - 1 + (utcMin / 60.0 - 12.0) / 24.0)
        // Equation of time (minutes)
        val eqTime = 229.18 * (
            0.000075 + 0.001868 * cos(gamma) - 0.032077 * sin(gamma) -
                0.014615 * cos(2 * gamma) - 0.040849 * sin(2 * gamma)
            )
        // Solar declination (radians)
        val decl = 0.006918 - 0.399912 * cos(gamma) + 0.070257 * sin(gamma) -
            0.006758 * cos(2 * gamma) + 0.000907 * sin(2 * gamma) -
            0.002697 * cos(3 * gamma) + 0.00148 * sin(3 * gamma)

        val latRad = Math.toRadians(lat)
        val solarNoonMin = 720.0 - 4.0 * lon - eqTime + tzOffsetHours * 60.0

        fun hourAngleDeg(zenithDeg: Double): Double {
            val zenithRad = Math.toRadians(zenithDeg)
            val cosHa = (cos(zenithRad) / (cos(latRad) * cos(decl))) - tan(latRad) * tan(decl)
            return Math.toDegrees(acos(cosHa.coerceIn(-1.0, 1.0)))
        }

        val haRise = hourAngleDeg(90.833)
        val haCivil = hourAngleDeg(96.0)
        val sunriseMin = solarNoonMin - 4.0 * haRise
        val sunsetMin = solarNoonMin + 4.0 * haRise
        val duskMin = solarNoonMin + 4.0 * haCivil

        // Instantaneous solar azimuth & elevation
        val trueSolarMin = (localMin + eqTime + 4.0 * lon - 60.0 * tzOffsetHours)
        val haDeg = (trueSolarMin / 4.0) - 180.0
        val haRad = Math.toRadians(haDeg)
        val sinElev = (sin(latRad) * sin(decl) + cos(latRad) * cos(decl) * cos(haRad)).coerceIn(-1.0, 1.0)
        val elevRad = asin(sinElev)
        val elevDeg = Math.toDegrees(elevRad)
        val azRad = atan2(
            -sin(haRad) * cos(decl),
            sin(decl) * cos(latRad) - cos(decl) * sin(latRad) * cos(haRad),
        )
        val azDeg = (Math.toDegrees(azRad) + 360.0) % 360.0

        val isDay = localMin in sunriseMin..sunsetMin
        val remMin = if (isDay) (sunsetMin - localMin).roundToInt().coerceAtLeast(0) else 0

        return SolarSnapshot(
            sunriseHhMm = formatMin(sunriseMin),
            sunsetHhMm = formatMin(sunsetMin),
            civilDuskHhMm = formatMin(duskMin),
            remainingDaylightMin = remMin,
            isDaylight = isDay,
            solarAzimuthDeg = azDeg,
            solarElevationDeg = elevDeg,
        )
    }
}

/** Barometric altitude & pressure trend calculations (hypsometric formula). */
object BarometerMath {
    fun pressureToAltitudeMeters(pressureHpa: Double, qnhHpa: Double = 1013.25): Double {
        if (pressureHpa <= 100.0 || qnhHpa <= 100.0) return 0.0
        return 44330.0 * (1.0 - (pressureHpa / qnhHpa).pow(0.19029495))
    }

    fun weatherTrendLabel(pressureHpa: Double): String = when {
        pressureHpa < 998.0 -> "Низкое давление · возможен шторм"
        pressureHpa < 1008.0 -> "Пониженное давление · переменчиво"
        pressureHpa <= 1022.0 -> "Нормальное давление · стабильно"
        else -> "Высокое давление · ясно"
    }
}

/** Valid GPX 1.1 XML builder & Naismith mountain hiking time estimator. */
object GpxExporter {
    fun routeDistanceMeters(points: List<GpsPoint>): Double {
        if (points.size < 2) return 0.0
        var sum = 0.0
        for (i in 1 until points.size) {
            sum += RfLabMath.distanceMeters(points[i - 1], points[i])
        }
        return sum
    }

    /** Naismith's rule: 5 km/h horizontal + 10 min per 100 m ascent. */
    fun naismithMinutes(distanceMeters: Double, ascentMeters: Double): Int {
        val walkMin = (distanceMeters / 1000.0) * 12.0
        val climbMin = (ascentMeters / 100.0) * 10.0
        return (walkMin + climbMin).roundToInt().coerceAtLeast(1)
    }

    fun buildGpxXml(
        trackName: String,
        markers: List<FieldMarker>,
        routePoints: List<GpsPoint>,
        breadcrumbTrail: List<Triple<Double, Double, Int>> = emptyList(),
    ): String {
        val iso = SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss'Z'", Locale.US).apply {
            timeZone = TimeZone.getTimeZone("UTC")
        }.format(Date())
        val sb = StringBuilder(1024)
        sb.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n")
        sb.append("<gpx version=\"1.1\" creator=\"CyberLink-433\" xmlns=\"http://www.topografix.com/GPX/1/1\">\n")
        sb.append("  <metadata><name>${escapeXml(trackName)}</name><time>$iso</time></metadata>\n")
        for (m in markers) {
            val label = HumanCopy.fieldMarkLabels[m.kind] ?: m.kind
            sb.append(
                String.format(
                    Locale.US,
                    "  <wpt lat=\"%.6f\" lon=\"%.6f\"><name>%s</name></wpt>\n",
                    m.lat, m.lon, escapeXml(label),
                )
            )
        }
        if (routePoints.isNotEmpty()) {
            sb.append("  <rte><name>Маршрут CyberLink</name>\n")
            routePoints.forEachIndexed { idx, p ->
                sb.append(
                    String.format(
                        Locale.US,
                        "    <rtept lat=\"%.6f\" lon=\"%.6f\"><name>WP%d</name></rtept>\n",
                        p.lat, p.lon, idx + 1,
                    )
                )
            }
            sb.append("  </rte>\n")
        }
        if (breadcrumbTrail.isNotEmpty()) {
            sb.append("  <trk><name>Трек сигнала 433 МГц</name><trkseg>\n")
            for ((lat, lon, _) in breadcrumbTrail) {
                sb.append(String.format(Locale.US, "    <trkpt lat=\"%.6f\" lon=\"%.6f\" />\n", lat, lon))
            }
            sb.append("  </trkseg></trk>\n")
        }
        sb.append("</gpx>\n")
        return sb.toString()
    }

    private fun escapeXml(s: String): String =
        s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\"", "&quot;")
}

/**
 * Exact ITU-T Q.23 16-key DTMF dual-tone synthesizer + 2800-3100 Hz Mountain Rescue Whistle.
 */
object DtmfAndSirenSynth {
    private val DTMF_TABLE: Map<Char, Pair<Double, Double>> = mapOf(
        '1' to (697.0 to 1209.0), '2' to (697.0 to 1336.0), '3' to (697.0 to 1477.0), 'A' to (697.0 to 1633.0),
        '4' to (770.0 to 1209.0), '5' to (770.0 to 1336.0), '6' to (770.0 to 1477.0), 'B' to (770.0 to 1633.0),
        '7' to (852.0 to 1209.0), '8' to (852.0 to 1336.0), '9' to (852.0 to 1477.0), 'C' to (852.0 to 1633.0),
        '*' to (941.0 to 1209.0), '0' to (941.0 to 1336.0), '#' to (941.0 to 1477.0), 'D' to (941.0 to 1633.0),
    )

    fun dtmfFreqPair(key: Char): Pair<Double, Double>? = DTMF_TABLE[key.uppercaseChar()]

    fun synthesizeDtmf(key: Char, durationMs: Int = 180, sampleRate: Int = 16000): ShortArray {
        val (fLow, fHigh) = dtmfFreqPair(key) ?: return ShortArray(0)
        val n = ((sampleRate * durationMs) / 1000).coerceAtLeast(128)
        val ramp = minOf(n / 6, sampleRate / 200)
        return ShortArray(n) { i ->
            val env = when {
                i < ramp -> i.toDouble() / ramp
                i > n - ramp -> (n - i).toDouble() / ramp
                else -> 1.0
            }
            val v = (sin(2.0 * PI * fLow * i / sampleRate) + sin(2.0 * PI * fHigh * i / sampleRate)) * 0.5
            (v * 20000.0 * env).roundToInt().toShort()
        }
    }

    /** 2800-3100 Hz dual-harmonic rescue whistle (peak human ear-canal sensitivity for alpine search). */
    fun synthesizeRescueWhistleBurst(durationMs: Int = 900, sampleRate: Int = 16000): ShortArray {
        val n = ((sampleRate * durationMs) / 1000).coerceAtLeast(256)
        val ramp = sampleRate / 80
        var phase1 = 0.0
        var phase2 = 0.0
        return ShortArray(n) { i ->
            val t = i.toDouble() / sampleRate
            val env = when {
                i < ramp -> i.toDouble() / ramp
                i > n - ramp -> (n - i).toDouble() / ramp
                else -> 1.0
            }
            val sweep = 2850.0 + 250.0 * sin(2.0 * PI * 6.5 * t)
            phase1 += 2.0 * PI * sweep / sampleRate
            phase2 += 2.0 * PI * (sweep * 1.06) / sampleRate
            ((sin(phase1) * 0.65 + sin(phase2) * 0.35) * 24000.0 * env).roundToInt().toShort()
        }
    }
}
