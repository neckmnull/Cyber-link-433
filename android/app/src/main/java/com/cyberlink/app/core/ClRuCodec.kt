package com.cyberlink.app.core

import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.hypot
import kotlin.math.roundToInt

/**
 * CL-RU: 1-byte Cyrillic wire codec + compact @GEO (18 B) / @SK (<= 120 B) / @TTL text envelopes.
 * Byte-for-byte compatible with frontend/companion/js/codec_clru.js.
 */
object ClRuCodec {
    const val TABLE = "АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдежзийклмнопрстуфхцчшщъыьэюяЁё«»—–…№°±·"
    private const val BASE = 0x80
    private const val ESC = 0xFF
    private const val B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"

    private val charToByte: Map<Int, Int> = buildMap {
        var i = 0
        for (ch in TABLE) {
            put(ch.code, BASE + i)
            i++
        }
    }

    data class CodecStats(val rawBytes: Int, val wireBytes: Int, val savingPct: Int)

    data class GeoPayload(val lat: Double, val lon: Double, val accMeters: Int)

    data class ReplyMeta(val msgId: Int, val quote: String)

    data class CheckInPayload(
        val statusCode: String,
        val statusLabel: String,
        val batteryPct: Int,
        val peopleCount: Int,
        val note: String,
    )

    data class DeadDropPayload(val slot: String, val body: String)

    data class MedevacPayload(
        val urgency: String, // "red" | "yellow" | "green"
        val urgencyLabel: String,
        val injury: String,
        val conscious: Boolean,
        val note: String,
    )

    data class WeatherPayload(
        val pressureHpa: Int,
        val altitudeM: Int,
        val lux: Int,
        val magUt: Int,
        val note: String,
    )

    data class PollPayload(
        val question: String,
        val options: List<String>,
    )

    data class FilePacketPayload(
        val fileName: String,
        val totalChunks: Int,
        val preview: String,
    )

    data class ParsedEnvelope(
        val ttlSeconds: Int,
        val text: String,
        val geo: GeoPayload?,
        val sketch: List<List<Pair<Int, Int>>>?,
        val label: String,
        val reply: ReplyMeta? = null,
        val checkIn: CheckInPayload? = null,
        val deadDrop: DeadDropPayload? = null,
        val medevac: MedevacPayload? = null,
        val weather: WeatherPayload? = null,
        val poll: PollPayload? = null,
        val filePacket: FilePacketPayload? = null,
    )

    private val controlCharsRegex = Regex("""[\u0000-\u001F]+""")

    fun utf8Len(str: String): Int = str.toByteArray(Charsets.UTF_8).size

    /** Replaces line breaks and control characters (< 0x20) with spaces so the firmware accepts the message. */
    fun sanitizeMessageText(raw: String): String =
        controlCharsRegex.replace(raw, " ").trim()

    /** Truncates a string to at most [maxBytes] UTF-8 bytes without splitting code points. */
    fun truncateUtf8(str: String, maxBytes: Int): String {
        if (maxBytes <= 0) return ""
        if (utf8Len(str) <= maxBytes) return str
        val sb = StringBuilder()
        var used = 0
        var i = 0
        while (i < str.length) {
            val cp = str.codePointAt(i)
            val count = Character.charCount(cp)
            val chunk = str.substring(i, i + count)
            val len = utf8Len(chunk)
            if (used + len > maxBytes) break
            sb.append(chunk)
            used += len
            i += count
        }
        return sb.toString().trimEnd()
    }

    fun encode(str: String): ByteArray {
        val out = ByteArrayOutputStream(str.length)
        var i = 0
        while (i < str.length) {
            val cp = str.codePointAt(i)
            val count = Character.charCount(cp)
            when {
                cp < 0x80 -> out.write(cp)
                charToByte.containsKey(cp) -> out.write(charToByte.getValue(cp))
                else -> {
                    out.write(ESC)
                    val utf8 = str.substring(i, i + count).toByteArray(Charsets.UTF_8)
                    out.write(utf8)
                }
            }
            i += count
        }
        return out.toByteArray()
    }

    fun decode(bytes: ByteArray): String {
        val sb = StringBuilder(bytes.size)
        var i = 0
        while (i < bytes.size) {
            val b = bytes[i].toInt() and 0xFF
            when {
                b < 0x80 -> sb.append(b.toChar())
                b == ESC -> {
                    require(i + 1 < bytes.size) { "CL-RU: truncated escape" }
                    val lead = bytes[i + 1].toInt() and 0xFF
                    val n = when {
                        lead >= 0xF0 -> 4
                        lead >= 0xE0 -> 3
                        else -> 2
                    }
                    require(i + 1 + n <= bytes.size) { "CL-RU: truncated UTF-8 sequence" }
                    sb.append(String(bytes, i + 1, n, Charsets.UTF_8))
                    i += n
                }
                b - BASE in TABLE.indices -> sb.append(TABLE[b - BASE])
                else -> throw IllegalArgumentException("CL-RU: reserved byte 0x${b.toString(16)}")
            }
            i++
        }
        return sb.toString()
    }

    fun stats(str: String): CodecStats {
        val raw = utf8Len(str)
        val wire = encode(str).size
        val saving = if (raw > 0) ((1.0 - wire.toDouble() / raw.toDouble()) * 100.0).roundToInt() else 0
        return CodecStats(raw, wire, saving)
    }

    fun splitText(input: String, limit: Int = 160): List<String> {
        val text = input.trim()
        if (utf8Len(text) <= limit) return listOf(text)
        val codePoints = buildList {
            var idx = 0
            while (idx < text.length) {
                val cp = text.codePointAt(idx)
                val len = Character.charCount(cp)
                add(text.substring(idx, idx + len))
                idx += len
            }
        }
        var n = maxOf(2, ceil(utf8Len(text).toDouble() / (limit - 8).coerceAtLeast(1)).toInt())
        while (true) {
            val parts = mutableListOf<String>()
            var cur = ""
            fun room(): Int = limit - utf8Len("(${parts.size + 1}/$n) ")
            for (ch in codePoints) {
                if (utf8Len(cur + ch) > room()) {
                    val sp = cur.lastIndexOf(' ')
                    val cut = if (sp > cur.length * 0.6) sp else cur.length
                    parts.add(cur.substring(0, cut).trim())
                    cur = cur.substring(cut).removePrefix(" ")
                }
                cur += ch
            }
            if (cur.trim().isNotEmpty()) parts.add(cur.trim())
            if (parts.size <= n) {
                return parts.mapIndexed { idx, part -> "(${idx + 1}/${parts.size}) $part" }
            }
            n = parts.size
        }
    }

    private fun b64Encode(bytes: ByteArray): String {
        val sb = StringBuilder((bytes.size * 4 + 2) / 3)
        var i = 0
        while (i < bytes.size) {
            val b0 = bytes[i].toInt() and 0xFF
            val b1 = if (i + 1 < bytes.size) bytes[i + 1].toInt() and 0xFF else 0
            val b2 = if (i + 2 < bytes.size) bytes[i + 2].toInt() and 0xFF else 0
            val v = (b0 shl 16) or (b1 shl 8) or b2
            val n = minOf(4, ceil(((bytes.size - i) * 8.0) / 6.0).toInt())
            for (k in 0 until n) {
                sb.append(B64[(v ushr (18 - 6 * k)) and 63])
            }
            i += 3
        }
        return sb.toString()
    }

    private fun b64Decode(s: String): ByteArray {
        val out = ByteArrayOutputStream((s.length * 3) / 4)
        var i = 0
        while (i < s.length) {
            var v = 0
            val n = minOf(4, s.length - i)
            for (k in 0 until 4) {
                val idx = if (k < n) B64.indexOf(s[i + k]).coerceAtLeast(0) else 0
                v = (v shl 6) or idx
            }
            val count = (n * 6) / 8
            if (count >= 1) out.write((v ushr 16) and 0xFF)
            if (count >= 2) out.write((v ushr 8) and 0xFF)
            if (count >= 3) out.write(v and 0xFF)
            i += 4
        }
        return out.toByteArray()
    }

    fun geoEncode(lat: Double, lon: Double, accMeters: Double = 0.0): String {
        val buf = ByteBuffer.allocate(10).order(ByteOrder.BIG_ENDIAN)
        buf.putInt((lat * 1e5).roundToInt())
        buf.putInt((lon * 1e5).roundToInt())
        val acc = accMeters.roundToInt().coerceIn(0, 65535)
        buf.putShort(acc.toShort())
        return "@GEO" + b64Encode(buf.array())
    }

    private val geoRegex = Regex("""@GEO([A-Za-z0-9_-]{14})""")
    private val ttlRegex = Regex("""^@TTL(\d{1,4}) """)
    private val sketchRegex = Regex("""^@SK[A-Za-z0-9_.-]+$""")
    private val replyRegex = Regex("""^@R(\d+)\|([^|]*)\|(.*)$""", RegexOption.DOT_MATCHES_ALL)
    private val checkInRegex = Regex("""^@CHK([a-z]+):(\d{1,3}):(\d{1,2})\|(.*)$""", RegexOption.DOT_MATCHES_ALL)
    private val dropRegex = Regex("""^@DROP([A-Za-z0-9_-]{1,8})\|(.*)$""", RegexOption.DOT_MATCHES_ALL)
    private val medRegex = Regex("""^@MED([a-z]+):([01]):([^|]*)\|(.*)$""", RegexOption.DOT_MATCHES_ALL)
    private val wxRegex = Regex("""^@WX(\d+):(-?\d+):(\d+):(\d+)\|(.*)$""", RegexOption.DOT_MATCHES_ALL)
    private val pollRegex = Regex("""^@POLL([^|]+)\|(.+)$""", RegexOption.DOT_MATCHES_ALL)
    private val fileRegex = Regex("""^@FILE([^:]+):(\d+)\|(.*)$""", RegexOption.DOT_MATCHES_ALL)

    fun encodeMedevac(urgency: String, injury: String, conscious: Boolean, note: String = ""): String {
        val u = if (urgency in setOf("red", "yellow", "green")) urgency else "red"
        val cleanInj = sanitizeMessageText(injury.replace('|', ' ').replace(':', ' ')).take(24)
        val cleanNote = sanitizeMessageText(note.replace('|', ' ')).take(48)
        return "@MED$u:${if (conscious) 1 else 0}:$cleanInj|$cleanNote"
    }

    fun encodeWeather(pressureHpa: Int, altitudeM: Int, lux: Int, magUt: Int, note: String = ""): String {
        val cleanNote = sanitizeMessageText(note.replace('|', ' ')).take(36)
        return "@WX${pressureHpa.coerceIn(500, 1100)}:${altitudeM.coerceIn(-400, 9000)}:${lux.coerceIn(0, 100000)}:${magUt.coerceIn(0, 500)}|$cleanNote"
    }

    fun encodePoll(question: String, options: List<String>): String {
        val q = sanitizeMessageText(question.replace('|', ' ')).take(48)
        val opts = options.map { sanitizeMessageText(it.replace(';', ' ').replace('|', ' ')).take(22) }.filter { it.isNotEmpty() }.take(4)
        return "@POLL$q|${opts.joinToString(";")}"
    }

    fun encodeFilePacket(fileName: String, totalChunks: Int, preview: String): String {
        val cleanName = sanitizeMessageText(fileName.replace(':', '_').replace('|', '_')).take(24)
        val cleanPrev = sanitizeMessageText(preview).take(60)
        return "@FILE$cleanName:${totalChunks.coerceIn(1, 32)}|$cleanPrev"
    }

    fun encodeReply(msgId: Int, quote: String, body: String): String {
        val cleanQuote = sanitizeMessageText(quote.replace('|', ' ')).take(28)
        return "@R$msgId|$cleanQuote|${sanitizeMessageText(body)}"
    }

    fun encodeCheckIn(statusCode: String, batteryPct: Int, peopleCount: Int, note: String = ""): String {
        val code = statusCode.lowercase().ifBlank { "ok" }
        val cleanNote = sanitizeMessageText(note.replace('|', ' ')).take(48)
        return "@CHK$code:${batteryPct.coerceIn(0, 100)}:${peopleCount.coerceIn(1, 20)}|$cleanNote"
    }

    fun encodeDeadDrop(slot: String, body: String): String {
        val cleanSlot = slot.filter { it.isLetterOrDigit() || it == '_' || it == '-' }.ifEmpty { "A1" }.take(8)
        return "@DROP$cleanSlot|${sanitizeMessageText(body)}"
    }

    fun geoDecode(text: String): GeoPayload? {
        val m = geoRegex.find(text) ?: return null
        val bytes = b64Decode(m.groupValues[1])
        if (bytes.size < 10) return null
        val buf = ByteBuffer.wrap(bytes).order(ByteOrder.BIG_ENDIAN)
        val lat = buf.int / 1e5
        val lon = buf.int / 1e5
        if (!GpsPoint.isValidCoord(lat, lon)) return null
        val acc = buf.short.toInt() and 0xFFFF
        return GeoPayload(lat, lon, acc)
    }

    private fun rdp(pts: List<Pair<Int, Int>>, eps: Double): List<Pair<Int, Int>> {
        if (pts.size < 3) return pts
        val (ax, ay) = pts.first()
        val (bx, by) = pts.last()
        val len = hypot((bx - ax).toDouble(), (by - ay).toDouble()).let { if (it == 0.0) 1.0 else it }
        var best = -1.0
        var bi = 0
        for (i in 1 until pts.lastIndex) {
            val (px, py) = pts[i]
            val d = abs((bx - ax) * (ay - py) - (ax - px) * (by - ay)) / len
            if (d > best) {
                best = d
                bi = i
            }
        }
        if (best <= eps) return listOf(pts.first(), pts.last())
        val left = rdp(pts.subList(0, bi + 1), eps)
        val right = rdp(pts.subList(bi, pts.size), eps)
        return left.dropLast(1) + right
    }

    fun sketchEncode(strokes: List<List<Pair<Int, Int>>>, maxBytes: Int = 120): String? {
        var eps = 1.0
        while (eps < 200.0) {
            val body = strokes.mapNotNull { stroke ->
                val encoded = buildString {
                    for ((x, y) in rdp(stroke, eps)) {
                        append(B64[(x shr 2).coerceIn(0, 63)])
                        append(B64[(y shr 2).coerceIn(0, 63)])
                    }
                }
                encoded.takeIf { it.length >= 4 }
            }.joinToString(".")
            if (body.isEmpty()) return null
            if (body.length + 3 <= maxBytes) return "@SK$body"
            eps *= 1.4
        }
        return null
    }

    fun sketchDecode(text: String): List<List<Pair<Int, Int>>>? {
        if (!sketchRegex.matches(text)) return null
        return text.drop(3).split('.').map { seg ->
            buildList {
                var i = 0
                while (i + 1 < seg.length) {
                    val x = B64.indexOf(seg[i]).coerceAtLeast(0) * 4 + 2
                    val y = B64.indexOf(seg[i + 1]).coerceAtLeast(0) * 4 + 2
                    add(x to y)
                    i += 2
                }
            }
        }
    }

    fun parseEnvelope(raw: String): ParsedEnvelope {
        var ttl = 0
        var body = raw
        ttlRegex.find(body)?.let { m ->
            ttl = m.groupValues[1].toIntOrNull() ?: 0
            body = body.substring(m.range.last + 1)
        }
        var reply: ReplyMeta? = null
        replyRegex.find(body)?.let { m ->
            reply = ReplyMeta(m.groupValues[1].toIntOrNull() ?: 0, m.groupValues[2])
            body = m.groupValues[3]
        }
        var deadDrop: DeadDropPayload? = null
        dropRegex.find(body)?.let { m ->
            deadDrop = DeadDropPayload(m.groupValues[1], m.groupValues[2])
            body = m.groupValues[2]
        }
        var checkIn: CheckInPayload? = null
        checkInRegex.find(body)?.let { m ->
            val code = m.groupValues[1]
            val lbl = HumanCopy.checkInStatusLabels[code] ?: "Отметка статуса"
            checkIn = CheckInPayload(
                statusCode = code,
                statusLabel = lbl,
                batteryPct = m.groupValues[2].toIntOrNull() ?: 80,
                peopleCount = m.groupValues[3].toIntOrNull() ?: 1,
                note = m.groupValues[4].trim(),
            )
        }
        var medevac: MedevacPayload? = null
        medRegex.find(body)?.let { m ->
            val u = m.groupValues[1]
            medevac = MedevacPayload(
                urgency = u,
                urgencyLabel = HumanCopy.medUrgencyLabels[u] ?: "Срочно",
                injury = m.groupValues[3].ifBlank { "Травма" },
                conscious = m.groupValues[2] == "1",
                note = m.groupValues[4].trim(),
            )
        }
        var weather: WeatherPayload? = null
        wxRegex.find(body)?.let { m ->
            weather = WeatherPayload(
                pressureHpa = m.groupValues[1].toIntOrNull() ?: 1013,
                altitudeM = m.groupValues[2].toIntOrNull() ?: 0,
                lux = m.groupValues[3].toIntOrNull() ?: 0,
                magUt = m.groupValues[4].toIntOrNull() ?: 48,
                note = m.groupValues[5].trim(),
            )
        }
        var poll: PollPayload? = null
        pollRegex.find(body)?.let { m ->
            val opts = m.groupValues[2].split(';').map { it.trim() }.filter { it.isNotEmpty() }
            if (opts.size >= 2) poll = PollPayload(m.groupValues[1].trim(), opts)
        }
        var filePacket: FilePacketPayload? = null
        fileRegex.find(body)?.let { m ->
            filePacket = FilePacketPayload(
                fileName = m.groupValues[1],
                totalChunks = m.groupValues[2].toIntOrNull() ?: 1,
                preview = m.groupValues[3].trim(),
            )
        }
        val geo = geoDecode(body)
        val sk = sketchDecode(body)
        val label = body.replace(geoRegex, "").trim()
        return ParsedEnvelope(
            ttlSeconds = ttl,
            text = body,
            geo = geo,
            sketch = sk,
            label = label,
            reply = reply,
            checkIn = checkIn,
            deadDrop = deadDrop,
            medevac = medevac,
            weather = weather,
            poll = poll,
            filePacket = filePacket,
        )
    }

    fun previewText(raw: String): String {
        val env = parseEnvelope(raw)
        return when {
            env.medevac != null -> "Медкарта: ${env.medevac.urgencyLabel} · ${env.medevac.injury}"
            env.weather != null -> "Метеосводка: ${env.weather.pressureHpa} гПа, ${env.weather.altitudeM} м"
            env.poll != null -> "Опрос: ${env.poll.question}"
            env.filePacket != null -> "Файл: ${env.filePacket.fileName}"
            env.checkIn != null -> "Отметка: ${env.checkIn.statusLabel}"
            env.sketch != null -> "Рисунок"
            env.geo != null -> "Геопозиция" + if (env.label.isNotEmpty()) ": ${env.label}" else ""
            env.deadDrop != null -> "Тайник ${env.deadDrop.slot}: ${env.deadDrop.body}"
            env.ttlSeconds > 0 -> "Исчезающее сообщение"
            else -> env.text
        }
    }
}
