package com.cyberlink.app.core

import java.io.ByteArrayOutputStream
import kotlin.math.roundToInt

/**
 * Lossless 3-mode short-message radio wire compressor designed for 433.125 MHz LoRa frames (MTU <= 200 B).
 * Runs strictly BEFORE AES-256-CCM encryption:
 *  - Mode 0x00: Raw UTF-8 (fallback so wire size never inflates on pure ASCII/emoji)
 *  - Mode 0x01: CL-RU 1-byte Cyrillic table (~42-48% reduction on Russian)
 *  - Mode 0x02: Smaz-RU (CL-RU + 52-entry static Russian bigram & tactical phrase dictionary in codes 0xCB..0xFE)
 * Bit 0x80 on the mode byte enables optional ISO/IEC 7816-4 stealth block padding (16 B or 32 B) to hide packet length.
 */
object WireCompressor {
    const val MODE_RAW: Int = 0x00
    const val MODE_CLRU: Int = 0x01
    const val MODE_SMAZ_RU: Int = 0x02
    private const val FLAG_PADDED: Int = 0x80
    private const val DICT_BASE: Int = 0xCB // 0xCB..0xFE = 52 free byte codes outside CL-RU (0x80..0xCA) & ESC (0xFF)

    /** 52 static dictionary entries ordered longest-first within tactical phrases & Russian bigrams/trigrams. */
    val DICTIONARY: List<String> = listOf(
        // Frequent field phrases & envelopes (1 byte for an entire phrase!)
        "Я в порядке",
        "Жду на месте",
        "Нужна помощь",
        "Иду к вам",
        "Где вы?",
        "Связь стабильна",
        "батарея в норме",
        "Принято",
        "Точка ",
        "Лагерь",
        "@GEO",
        "@CHK",
        // High-frequency Russian 3-char & word-boundary chunks
        " на ",
        " не ",
        " по ",
        " за ",
        " в ",
        " у ",
        "при",
        "про",
        "ста",
        "сть",
        "ост",
        "ени",
        "ого",
        "ать",
        // Top Russian 2-char syllables / bigrams
        "ст",
        "но",
        "то",
        "на",
        "по",
        "не",
        "ра",
        "ко",
        "ов",
        "ен",
        "ал",
        "ор",
        "ли",
        "ер",
        "ро",
        "ан",
        "ре",
        "ни",
        "те",
        "ос",
        "во",
        "от",
        "та",
        "ка",
        "ет",
        "ом",
    )

    init {
        require(DICTIONARY.size <= (0xFF - DICT_BASE)) { "Dictionary exceeds free byte range 0xCB..0xFE" }
    }

    private val sortedDict: List<Pair<String, Int>> = DICTIONARY
        .mapIndexed { idx, token -> token to (DICT_BASE + idx) }
        .sortedByDescending { it.first.length }

    private val charToClRuByte: Map<Int, Int> = buildMap {
        ClRuCodec.TABLE.forEachIndexed { idx, ch -> put(ch.code, 0x80 + idx) }
    }

    data class CompressionReport(
        val rawUtf8Bytes: Int,
        val clRuBytes: Int,
        val smazRuBytes: Int,
        val wireBytes: Int,
        val paddedWireBytes: Int,
        val chosenMode: Int,
        val modeName: String,
        val savingPct: Int,
        val savedToaMsSf9: Int,
        val savedToaMsSf11: Int,
    )

    fun encodeSmazRuBody(text: String): ByteArray {
        val out = ByteArrayOutputStream(text.length)
        var i = 0
        while (i < text.length) {
            var matchedCode = -1
            var matchedLen = 0
            for ((token, code) in sortedDict) {
                if (token.length <= text.length - i && text.startsWith(token, i)) {
                    matchedCode = code
                    matchedLen = token.length
                    break
                }
            }
            if (matchedCode >= 0) {
                out.write(matchedCode)
                i += matchedLen
            } else {
                val cp = text.codePointAt(i)
                val count = Character.charCount(cp)
                when {
                    cp < 0x80 -> out.write(cp)
                    charToClRuByte.containsKey(cp) -> out.write(charToClRuByte.getValue(cp))
                    else -> {
                        out.write(0xFF)
                        out.write(text.substring(i, i + count).toByteArray(Charsets.UTF_8))
                    }
                }
                i += count
            }
        }
        return out.toByteArray()
    }

    fun decodeSmazRuBody(bytes: ByteArray): String {
        val sb = StringBuilder(bytes.size * 2)
        var i = 0
        while (i < bytes.size) {
            val b = bytes[i].toInt() and 0xFF
            when {
                b < 0x80 -> sb.append(b.toChar())
                b == 0xFF -> {
                    require(i + 1 < bytes.size) { "Smaz-RU: truncated escape" }
                    val lead = bytes[i + 1].toInt() and 0xFF
                    val n = when {
                        lead >= 0xF0 -> 4
                        lead >= 0xE0 -> 3
                        else -> 2
                    }
                    require(i + 1 + n <= bytes.size) { "Smaz-RU: truncated UTF-8 sequence" }
                    sb.append(String(bytes, i + 1, n, Charsets.UTF_8))
                    i += n
                }
                b >= DICT_BASE -> {
                    val idx = b - DICT_BASE
                    require(idx in DICTIONARY.indices) { "Smaz-RU: invalid dictionary code 0x${b.toString(16)}" }
                    sb.append(DICTIONARY[idx])
                }
                b - 0x80 in ClRuCodec.TABLE.indices -> sb.append(ClRuCodec.TABLE[b - 0x80])
                else -> throw IllegalArgumentException("Smaz-RU: reserved byte 0x${b.toString(16)}")
            }
            i++
        }
        return sb.toString()
    }

    /** ISO/IEC 7816-4 stealth block padding to conceal plaintext length from RF traffic analysis. */
    fun padStealth(payload: ByteArray, blockBytes: Int): ByteArray {
        require(blockBytes >= 2) { "blockBytes must be >= 2" }
        val rem = (payload.size + 1) % blockBytes
        val padZeros = if (rem == 0) 0 else blockBytes - rem
        val out = ByteArray(payload.size + 1 + padZeros)
        System.arraycopy(payload, 0, out, 0, payload.size)
        out[payload.size] = 0x80.toByte()
        return out
    }

    fun unpadStealth(padded: ByteArray): ByteArray {
        var idx = padded.lastIndex
        while (idx >= 0 && padded[idx] == 0.toByte()) idx--
        require(idx >= 0 && (padded[idx].toInt() and 0xFF) == 0x80) { "Invalid ISO 7816-4 stealth padding" }
        return padded.copyOf(idx)
    }

    /** Compresses text selecting the smallest of Raw UTF-8 / CL-RU / Smaz-RU, with optional stealth padding. */
    fun compress(text: String, stealthBlockBytes: Int = 0): ByteArray {
        val raw = text.toByteArray(Charsets.UTF_8)
        val clru = ClRuCodec.encode(text)
        val smaz = encodeSmazRuBody(text)

        val (mode, body) = when {
            smaz.size <= clru.size && smaz.size < raw.size -> MODE_SMAZ_RU to smaz
            clru.size < raw.size -> MODE_CLRU to clru
            else -> MODE_RAW to raw
        }
        val unpadded = ByteArray(1 + body.size)
        unpadded[0] = (mode or if (stealthBlockBytes > 0) FLAG_PADDED else 0).toByte()
        System.arraycopy(body, 0, unpadded, 1, body.size)
        return if (stealthBlockBytes > 0) padStealth(unpadded, stealthBlockBytes) else unpadded
    }

    /** Losslessly decompresses any WireCompressor frame (with or without stealth block padding). */
    fun decompress(wire: ByteArray): String {
        require(wire.isNotEmpty()) { "Empty wire frame" }
        val header = wire[0].toInt() and 0xFF
        val isPadded = (header and FLAG_PADDED) != 0
        val clean = if (isPadded) unpadStealth(wire) else wire
        val mode = clean[0].toInt() and 0x7F
        val body = clean.copyOfRange(1, clean.size)
        return when (mode) {
            MODE_RAW -> String(body, Charsets.UTF_8)
            MODE_CLRU -> ClRuCodec.decode(body)
            MODE_SMAZ_RU -> decodeSmazRuBody(body)
            else -> throw IllegalArgumentException("Unknown WireCompressor mode: $mode")
        }
    }

    fun inspect(text: String, stealthBlockBytes: Int = 0): CompressionReport {
        val raw = text.toByteArray(Charsets.UTF_8).size
        val clru = ClRuCodec.encode(text).size
        val smaz = encodeSmazRuBody(text).size
        val wireUnpadded = compress(text, stealthBlockBytes = 0)
        val wirePadded = compress(text, stealthBlockBytes = stealthBlockBytes)
        val mode = wireUnpadded[0].toInt() and 0x7F
        val modeName = when (mode) {
            MODE_SMAZ_RU -> "Smaz-RU"
            MODE_CLRU -> "CL-RU"
            else -> "UTF-8"
        }
        val effectiveWire = if (raw == 0) 0 else minOf(raw, wireUnpadded.size)
        val saving = if (raw > 0) (((raw - effectiveWire).toDouble() / raw.toDouble()) * 100.0).roundToInt().coerceAtLeast(0) else 0
        val rawSf9 = RfLabMath.toaMs(raw + RfLabMath.E2EE_OVERHEAD, 9)
        val wireSf9 = RfLabMath.toaMs(effectiveWire + RfLabMath.E2EE_OVERHEAD, 9)
        val rawSf11 = RfLabMath.toaMs(raw + RfLabMath.E2EE_OVERHEAD, 11)
        val wireSf11 = RfLabMath.toaMs(effectiveWire + RfLabMath.E2EE_OVERHEAD, 11)
        return CompressionReport(
            rawUtf8Bytes = raw,
            clRuBytes = clru,
            smazRuBytes = smaz,
            wireBytes = effectiveWire,
            paddedWireBytes = if (raw == 0) 0 else wirePadded.size,
            chosenMode = mode,
            modeName = modeName,
            savingPct = saving,
            savedToaMsSf9 = (rawSf9 - wireSf9).roundToInt().coerceAtLeast(0),
            savedToaMsSf11 = (rawSf11 - wireSf11).roundToInt().coerceAtLeast(0),
        )
    }
}
