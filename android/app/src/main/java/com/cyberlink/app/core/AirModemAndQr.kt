package com.cyberlink.app.core

import android.content.Context
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraManager
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import java.io.ByteArrayOutputStream
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin

/**
 * Pure-Kotlin ISO/IEC 18004 QR Code encoder (Byte Mode, Error Correction Level M, Versions 1..5).
 * Produces camera-scannable QR matrices with GF(256) 0x11D Reed-Solomon parity, mask selection,
 * and BCH(15,5) format bits — zero external dependencies.
 */
object QrMatrixEncoder {
    private data class VersionSpec(
        val version: Int,
        val size: Int,
        val totalDataCodewords: Int,
        val blocks: Int,
        val ecPerBlock: Int,
        val alignCenters: IntArray,
    )

    // EC Level M specifications (ISO/IEC 18004 Table 9)
    private val SPECS = listOf(
        VersionSpec(1, 21, 16, 1, 10, intArrayOf()),
        VersionSpec(2, 25, 28, 1, 16, intArrayOf(6, 18)),
        VersionSpec(3, 29, 44, 1, 26, intArrayOf(6, 22)),
        VersionSpec(4, 33, 64, 2, 18, intArrayOf(6, 26)),
        VersionSpec(5, 37, 86, 2, 24, intArrayOf(6, 30)),
    )

    private fun gfMul(a: Int, b: Int): Int {
        var x = a and 0xFF
        var y = b and 0xFF
        var res = 0
        repeat(8) {
            if ((y and 1) != 0) res = res xor x
            val hi = (x and 0x80) != 0
            x = (x shl 1) and 0xFF
            if (hi) x = x xor 0x1D // primitive polynomial x^8 + x^4 + x^3 + x^2 + 1 (0x11D)
            y = y ushr 1
        }
        return res
    }

    internal fun rsComputeEc(data: ByteArray, ecLen: Int): ByteArray {
        var gen = IntArray(1) { 1 }
        var root = 1
        repeat(ecLen) {
            val next = IntArray(gen.size + 1)
            for (i in gen.indices) {
                next[i] = next[i] xor gen[i]
                next[i + 1] = next[i + 1] xor gfMul(gen[i], root)
            }
            gen = next
            root = gfMul(root, 2)
        }
        val rem = IntArray(ecLen)
        for (b in data) {
            val factor = (b.toInt() and 0xFF) xor rem[0]
            System.arraycopy(rem, 1, rem, 0, ecLen - 1)
            rem[ecLen - 1] = 0
            for (i in 0 until ecLen) {
                rem[i] = rem[i] xor gfMul(gen[i + 1], factor)
            }
        }
        return ByteArray(ecLen) { rem[it].toByte() }
    }

    fun encode(text: String): Array<BooleanArray> {
        val raw = text.toByteArray(Charsets.UTF_8)
        val payload = if (raw.size > 84) raw.copyOf(84) else raw
        val spec = SPECS.firstOrNull { payload.size <= it.totalDataCodewords - 2 } ?: SPECS.last()

        // 1. Build Byte-mode bit stream: 0100 + 8-bit length + payload + terminator + 0xEC/0x11 pad bytes
        val bits = ArrayList<Boolean>(spec.totalDataCodewords * 8)
        fun pushBits(value: Int, count: Int) {
            for (i in count - 1 downTo 0) bits.add(((value ushr i) and 1) != 0)
        }
        pushBits(0b0100, 4)
        pushBits(payload.size, 8)
        for (b in payload) pushBits(b.toInt() and 0xFF, 8)
        val maxDataBits = spec.totalDataCodewords * 8
        repeat(min(4, maxDataBits - bits.size)) { bits.add(false) }
        while (bits.size % 8 != 0) bits.add(false)
        var padToggle = true
        while (bits.size < maxDataBits) {
            pushBits(if (padToggle) 0xEC else 0x11, 8)
            padToggle = !padToggle
        }

        val dataBytes = ByteArray(spec.totalDataCodewords) { i ->
            var v = 0
            for (b in 0 until 8) {
                v = (v shl 1) or if (bits[i * 8 + b]) 1 else 0
            }
            v.toByte()
        }

        // 2. Split into RS blocks & interleave data + EC codewords
        val blockLen = spec.totalDataCodewords / spec.blocks
        val dataBlocks = List(spec.blocks) { bi ->
            dataBytes.copyOfRange(bi * blockLen, (bi + 1) * blockLen)
        }
        val ecBlocks = dataBlocks.map { rsComputeEc(it, spec.ecPerBlock) }
        val codewords = ByteArrayOutputStream(spec.totalDataCodewords + spec.blocks * spec.ecPerBlock)
        for (i in 0 until blockLen) {
            for (blk in dataBlocks) codewords.write(blk[i].toInt() and 0xFF)
        }
        for (i in 0 until spec.ecPerBlock) {
            for (ec in ecBlocks) codewords.write(ec[i].toInt() and 0xFF)
        }
        val finalBytes = codewords.toByteArray()

        // 3. Draw function patterns & reserve maskable modules
        val n = spec.size
        val isFunc = Array(n) { BooleanArray(n) }
        val base = Array(n) { BooleanArray(n) }

        fun setFunc(r: Int, c: Int, dark: Boolean) {
            if (r in 0 until n && c in 0 until n) {
                isFunc[r][c] = true
                base[r][c] = dark
            }
        }

        fun drawFinder(top: Int, left: Int) {
            for (dr in -1..7) {
                for (dc in -1..7) {
                    val r = top + dr
                    val c = left + dc
                    if (r !in 0 until n || c !in 0 until n) continue
                    val dist = maxOf(kotlin.math.abs(dr - 3), kotlin.math.abs(dc - 3))
                    val dark = dr in 0..6 && dc in 0..6 && (dist == 0 || dist == 1 || dist == 3)
                    setFunc(r, c, dark)
                }
            }
        }

        drawFinder(0, 0)
        drawFinder(0, n - 7)
        drawFinder(n - 7, 0)

        // Alignment patterns
        for (cy in spec.alignCenters) {
            for (cx in spec.alignCenters) {
                val overlapsFinder = (cy <= 8 && cx <= 8) || (cy <= 8 && cx >= n - 8) || (cy >= n - 8 && cx <= 8)
                if (overlapsFinder) continue
                for (dr in -2..2) {
                    for (dc in -2..2) {
                        val d = maxOf(kotlin.math.abs(dr), kotlin.math.abs(dc))
                        setFunc(cy + dr, cx + dc, d != 1)
                    }
                }
            }
        }

        // Timing patterns
        for (i in 8 until n - 8) {
            setFunc(6, i, i % 2 == 0)
            setFunc(i, 6, i % 2 == 0)
        }

        // Reserve format info strips + fixed dark module
        for (i in 0..8) {
            if (!isFunc[8][i]) setFunc(8, i, false)
            if (!isFunc[i][8]) setFunc(i, 8, false)
        }
        for (i in 0..7) {
            setFunc(8, n - 1 - i, false)
            setFunc(n - 1 - i, 8, false)
        }
        setFunc(n - 8, 8, true)

        // 4. Zigzag data placement
        var bitIdx = 0
        val totalBits = finalBytes.size * 8
        var col = n - 1
        var upward = true
        while (col > 0) {
            if (col == 6) col--
            for (step in 0 until n) {
                val row = if (upward) n - 1 - step else step
                for (dx in 0..1) {
                    val c = col - dx
                    if (!isFunc[row][c]) {
                        val dark = if (bitIdx < totalBits) {
                            ((finalBytes[bitIdx ushr 3].toInt() ushr (7 - (bitIdx and 7))) and 1) != 0
                        } else false
                        base[row][c] = dark
                        bitIdx++
                    }
                }
            }
            col -= 2
            upward = !upward
        }

        // 5. Evaluate all 8 standard masks & pick lowest penalty
        var bestMatrix = base
        var bestPenalty = Int.MAX_VALUE
        for (mask in 0..7) {
            val candidate = Array(n) { r ->
                BooleanArray(n) { c ->
                    if (isFunc[r][c]) base[r][c]
                    else base[r][c] xor maskBit(mask, r, c)
                }
            }
            writeFormatBits(candidate, mask)
            val pen = penaltyScore(candidate)
            if (pen < bestPenalty) {
                bestPenalty = pen
                bestMatrix = candidate
            }
        }
        return bestMatrix
    }

    private fun maskBit(mask: Int, r: Int, c: Int): Boolean = when (mask) {
        0 -> (r + c) % 2 == 0
        1 -> r % 2 == 0
        2 -> c % 3 == 0
        3 -> (r + c) % 3 == 0
        4 -> ((r / 2) + (c / 3)) % 2 == 0
        5 -> ((r * c) % 2) + ((r * c) % 3) == 0
        6 -> (((r * c) % 2) + ((r * c) % 3)) % 2 == 0
        else -> (((r + c) % 2) + ((r * c) % 3)) % 2 == 0
    }

    private fun writeFormatBits(m: Array<BooleanArray>, mask: Int) {
        val n = m.size
        // EC Level M = 00 (2 bits) + 3-bit mask -> BCH(15, 5) with generator 0x537, XOR 0x5412
        val data = (0b00 shl 3) or (mask and 7)
        var rem = data shl 10
        for (i in 4 downTo 0) {
            if (((rem ushr (i + 10)) and 1) != 0) rem = rem xor (0x537 shl i)
        }
        val bits = ((data shl 10) or rem) xor 0x5412
        fun b(i: Int): Boolean = ((bits ushr i) and 1) != 0

        // Copy 1: around top-left finder
        for (i in 0..5) m[8][i] = b(14 - i)
        m[8][7] = b(8)
        m[8][8] = b(7)
        m[7][8] = b(6)
        for (i in 0..5) m[5 - i][8] = b(5 - i)

        // Copy 2: bottom-left + top-right
        for (i in 0..6) m[n - 1 - i][8] = b(14 - i)
        for (i in 0..7) m[8][n - 8 + i] = b(7 - i)
    }

    private fun penaltyScore(m: Array<BooleanArray>): Int {
        val n = m.size
        var score = 0
        // Adjacent modules in row/col
        for (r in 0 until n) {
            var run = 1
            for (c in 1 until n) {
                if (m[r][c] == m[r][c - 1]) run++ else {
                    if (run >= 5) score += 3 + (run - 5)
                    run = 1
                }
            }
            if (run >= 5) score += 3 + (run - 5)
        }
        for (c in 0 until n) {
            var run = 1
            for (r in 1 until n) {
                if (m[r][c] == m[r - 1][c]) run++ else {
                    if (run >= 5) score += 3 + (run - 5)
                    run = 1
                }
            }
            if (run >= 5) score += 3 + (run - 5)
        }
        // 2x2 blocks
        for (r in 0 until n - 1) {
            for (c in 0 until n - 1) {
                val v = m[r][c]
                if (m[r][c + 1] == v && m[r + 1][c] == v && m[r + 1][c + 1] == v) score += 3
            }
        }
        // Dark/light balance
        var dark = 0
        for (r in 0 until n) for (c in 0 until n) if (m[r][c]) dark++
        val pct = (dark * 100) / (n * n)
        score += (kotlin.math.abs(pct - 50) / 5) * 10
        return score
    }
}

/**
 * Optical Flashlight & CW Audio Morse Beacon (ITU Latin + Russian Cyrillic telegraph table).
 */
object MorseModem {
    data class MorsePulse(val on: Boolean, val durationMs: Long, val symbolIndex: Int)

    private val MAP: Map<Char, String> = mapOf(
        'A' to ".-", 'B' to "-...", 'C' to "-.-.", 'D' to "-..", 'E' to ".",
        'F' to "..-.", 'G' to "--.", 'H' to "....", 'I' to "..", 'J' to ".---",
        'K' to "-.-", 'L' to ".-..", 'M' to "--", 'N' to "-.", 'O' to "---",
        'P' to ".--.", 'Q' to "--.-", 'R' to ".-.", 'S' to "...", 'T' to "-",
        'U' to "..-", 'V' to "...-", 'W' to ".--", 'X' to "-..-", 'Y' to "-.--",
        'Z' to "--..",
        '0' to "-----", '1' to ".----", '2' to "..---", '3' to "...--", '4' to "....-",
        '5' to ".....", '6' to "-....", '7' to "--...", '8' to "---..", '9' to "----.",
        // Official Russian telegraph ITU/GOST Morse table
        'А' to ".-", 'Б' to "-...", 'В' to ".--", 'Г' to "--.", 'Д' to "-..",
        'Е' to ".", 'Ё' to ".", 'Ж' to "...-", 'З' to "--..", 'И' to "..",
        'Й' to ".---", 'К' to "-.-", 'Л' to ".-..", 'М' to "--", 'Н' to "-.",
        'О' to "---", 'П' to ".--.", 'Р' to ".-.", 'С' to "...", 'Т' to "-",
        'У' to "..-", 'Ф' to "..-.", 'Х' to "....", 'Ц' to "-.-.", 'Ч' to "---.",
        'Ш' to "----", 'Щ' to "--.-", 'Ъ' to "--.--", 'Ы' to "-.--", 'Ь' to "-..-",
        'Э' to "..-..", 'Ю' to "..--", 'Я' to ".-.-",
        '.' to ".-.-.-", ',' to "--..--", '?' to "..--..", '/' to "-..-.", '-' to "-....-",
    )

    private val REV_LATIN: Map<String, Char> = MAP.entries
        .filter { it.key in 'A'..'Z' || it.key in '0'..'9' || it.key in setOf('.', ',', '?', '/', '-') }
        .associate { it.value to it.key }

    private val REV_RUSSIAN: Map<String, Char> = MAP.entries
        .filter { it.key in 'А'..'Я' || it.key in '0'..'9' || it.key in setOf('.', ',', '?', '/', '-') }
        .associate { it.value to it.key }

    fun encode(text: String): String = text.uppercase().trim()
        .split(Regex("\\s+"))
        .filter { it.isNotEmpty() }
        .joinToString(" / ") { word ->
            word.mapNotNull { MAP[it] }.joinToString(" ")
        }

    fun decodeLatin(morse: String): String = morse.trim()
        .split("/")
        .joinToString(" ") { word ->
            word.trim().split(Regex("\\s+")).mapNotNull { REV_LATIN[it] }.joinToString("")
        }.trim()

    fun decodeRussian(morse: String): String = morse.trim()
        .split("/")
        .joinToString(" ") { word ->
            word.trim().split(Regex("\\s+")).mapNotNull { REV_RUSSIAN[it] }.joinToString("")
        }.trim()

    fun buildTimings(morse: String, wpm: Int = 14): List<MorsePulse> {
        val unitMs = (1200L / wpm.coerceIn(6, 28)).coerceAtLeast(35L)
        val out = mutableListOf<MorsePulse>()
        morse.forEachIndexed { idx, ch ->
            when (ch) {
                '.' -> {
                    out.add(MorsePulse(true, unitMs, idx))
                    out.add(MorsePulse(false, unitMs, idx))
                }
                '-' -> {
                    out.add(MorsePulse(true, unitMs * 3, idx))
                    out.add(MorsePulse(false, unitMs, idx))
                }
                ' ' -> out.add(MorsePulse(false, unitMs * 2, idx))
                '/' -> out.add(MorsePulse(false, unitMs * 4, idx))
            }
        }
        return out
    }

    /** Safely toggles Android rear camera flashlight (no CAMERA runtime permission needed on API 23+). */
    fun setTorch(context: Context, on: Boolean): Boolean = runCatching {
        val mgr = context.getSystemService(Context.CAMERA_SERVICE) as? CameraManager ?: return false
        val camId = mgr.cameraIdList.firstOrNull { id ->
            val chars = mgr.getCameraCharacteristics(id)
            val hasFlash = chars.get(CameraCharacteristics.FLASH_INFO_AVAILABLE) == true
            val back = chars.get(CameraCharacteristics.LENS_FACING) == CameraCharacteristics.LENS_FACING_BACK
            hasFlash && back
        } ?: mgr.cameraIdList.firstOrNull { id ->
            mgr.getCameraCharacteristics(id).get(CameraCharacteristics.FLASH_INFO_AVAILABLE) == true
        } ?: return false
        mgr.setTorchMode(camId, on)
        true
    }.getOrDefault(false)

    fun synthesizeCwTone(durationMs: Int, freqHz: Double = 720.0, sampleRate: Int = 16000): ShortArray {
        val count = ((sampleRate * durationMs) / 1000).coerceAtLeast(64)
        val ramp = min(count / 6, sampleRate / 250)
        return ShortArray(count) { i ->
            val env = when {
                i < ramp -> i.toDouble() / ramp
                i > count - ramp -> (count - i).toDouble() / ramp
                else -> 1.0
            }
            (sin(2.0 * PI * freqHz * i / sampleRate) * 18000.0 * env).roundToInt().toShort()
        }
    }
}

/**
 * Bell-202 Acoustic AFSK Air-Gap Modem (1200 Hz mark / 2200 Hz space, 600 baud, CRC-16/CCITT).
 * Uses WireCompressor before modulation so Russian text transmits in half the time over speaker/mic air-gap.
 */
object AfskModem {
    const val SAMPLE_RATE = 24000
    const val BAUD = 600
    private const val MARK_HZ = 1200.0
    private const val SPACE_HZ = 2200.0

    fun encodeFrame(text: String, stealthPadBytes: Int = 0): ByteArray {
        val payload = WireCompressor.compress(text, stealthBlockBytes = stealthPadBytes)
        val crc = RfLabMath.crc16Ccitt(payload)
        val out = ByteArrayOutputStream(8 + payload.size)
        repeat(4) { out.write(0x55) }
        out.write(0xA5)
        out.write(0x5A)
        out.write((payload.size ushr 8) and 0xFF)
        out.write(payload.size and 0xFF)
        out.write(payload)
        out.write((crc ushr 8) and 0xFF)
        out.write(crc and 0xFF)
        return out.toByteArray()
    }

    fun decodeFrameBytes(frame: ByteArray): String? {
        var sync = -1
        for (i in 0 until frame.size - 5) {
            if ((frame[i].toInt() and 0xFF) == 0xA5 && (frame[i + 1].toInt() and 0xFF) == 0x5A) {
                sync = i + 2
                break
            }
        }
        if (sync < 0 || sync + 2 > frame.size) return null
        val len = ((frame[sync].toInt() and 0xFF) shl 8) or (frame[sync + 1].toInt() and 0xFF)
        if (len <= 0 || sync + 2 + len + 2 > frame.size) return null
        val payload = frame.copyOfRange(sync + 2, sync + 2 + len)
        val gotCrc = ((frame[sync + 2 + len].toInt() and 0xFF) shl 8) or (frame[sync + 3 + len].toInt() and 0xFF)
        if (RfLabMath.crc16Ccitt(payload) != gotCrc) return null
        return runCatching { WireCompressor.decompress(payload) }.getOrNull()
    }

    /** Phase-continuous Bell-202 AFSK modulation (10-bit UART framing per byte: start 0, 8 LSB bits, stop 1). */
    fun modulatePcm(frame: ByteArray, sampleRate: Int = SAMPLE_RATE, baud: Int = BAUD): ShortArray {
        val spb = sampleRate / baud
        val bits = ArrayList<Boolean>(frame.size * 10 + 4)
        repeat(2) { bits.add(true) } // idle mark lead-in
        for (b in frame) {
            val v = b.toInt() and 0xFF
            bits.add(false) // start bit
            for (k in 0 until 8) bits.add(((v ushr k) and 1) != 0)
            bits.add(true) // stop bit
        }
        repeat(2) { bits.add(true) }

        val pcm = ShortArray(bits.size * spb)
        var phase = 0.0
        var idx = 0
        for (bit in bits) {
            val freq = if (bit) MARK_HZ else SPACE_HZ
            val dPhase = 2.0 * PI * freq / sampleRate
            repeat(spb) {
                pcm[idx++] = (sin(phase) * 20000.0).roundToInt().toShort()
                phase += dPhase
                if (phase >= 2.0 * PI) phase -= 2.0 * PI
            }
        }
        return pcm
    }

    /** Goertzel dual-tone (1200 Hz vs 2200 Hz) demodulator recovering the original framed bytes from PCM. */
    fun demodulatePcm(pcm: ShortArray, sampleRate: Int = SAMPLE_RATE, baud: Int = BAUD): ByteArray {
        val spb = sampleRate / baud
        val totalBits = pcm.size / spb
        val bitStream = BooleanArray(totalBits) { bi ->
            val start = bi * spb
            val eMark = goertzelPower(pcm, start, spb, MARK_HZ, sampleRate)
            val eSpace = goertzelPower(pcm, start, spb, SPACE_HZ, sampleRate)
            eMark >= eSpace
        }
        val out = ByteArrayOutputStream()
        var i = 0
        while (i + 9 < bitStream.size) {
            if (!bitStream[i] && bitStream[i + 9]) {
                var v = 0
                for (k in 0 until 8) if (bitStream[i + 1 + k]) v = v or (1 shl k)
                out.write(v)
                i += 10
            } else {
                i++
            }
        }
        return out.toByteArray()
    }

    private fun goertzelPower(pcm: ShortArray, offset: Int, len: Int, freqHz: Double, sampleRate: Int): Double {
        val w = 2.0 * PI * freqHz / sampleRate
        val coeff = 2.0 * cos(w)
        var s0: Double
        var s1 = 0.0
        var s2 = 0.0
        for (i in offset until offset + len) {
            s0 = pcm[i].toDouble() + coeff * s1 - s2
            s2 = s1
            s1 = s0
        }
        return s1 * s1 + s2 * s2 - coeff * s1 * s2
    }

    /** Injects deterministic pseudo-Gaussian noise into PCM to test acoustic demodulation at realistic SNR. */
    fun injectNoise(pcm: ShortArray, snrDb: Double = 6.0, seed: Long = 433125L): ShortArray {
        val rng = java.util.Random(seed)
        val signalRms = 14142.0 // ~20000 / sqrt(2)
        val noiseStd = signalRms / Math.pow(10.0, snrDb / 20.0)
        return ShortArray(pcm.size) { i ->
            val noisy = pcm[i] + rng.nextGaussian() * noiseStd
            noisy.roundToInt().coerceIn(Short.MIN_VALUE.toInt(), Short.MAX_VALUE.toInt()).toShort()
        }
    }

    fun playPcmBlocking(pcm: ShortArray, sampleRate: Int = SAMPLE_RATE) {
        if (pcm.isEmpty()) return
        runCatching {
            val minBuf = AudioTrack.getMinBufferSize(
                sampleRate,
                AudioFormat.CHANNEL_OUT_MONO,
                AudioFormat.ENCODING_PCM_16BIT,
            )
            val track = AudioTrack.Builder()
                .setAudioAttributes(
                    AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_MEDIA)
                        .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                        .build()
                )
                .setAudioFormat(
                    AudioFormat.Builder()
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                        .setSampleRate(sampleRate)
                        .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                        .build()
                )
                .setBufferSizeInBytes(maxOf(minBuf, pcm.size * 2))
                .setTransferMode(AudioTrack.MODE_STATIC)
                .build()
            track.write(pcm, 0, pcm.size)
            track.play()
            val durMs = (pcm.size * 1000L) / sampleRate + 60L
            Thread.sleep(durMs)
            track.stop()
            track.release()
        }
    }
}
