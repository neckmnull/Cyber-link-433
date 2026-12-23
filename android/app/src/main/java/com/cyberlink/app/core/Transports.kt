package com.cyberlink.app.core

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import okhttp3.Cookie
import okhttp3.CookieJar
import okhttp3.FormBody
import okhttp3.HttpUrl
import okhttp3.OkHttpClient
import okhttp3.Request
import java.io.IOException
import java.util.Locale
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.TimeUnit
import kotlin.math.floor
import kotlin.math.roundToInt

interface CyberLinkTransport {
    val kind: TransportKind
    val label: String
    val hasSession: Boolean get() = false
    suspend fun state(): NodeState
    suspend fun post(path: String, params: Map<String, String> = emptyMap()): ApiReply
    fun clearSession() {}
    fun close() {}
}

/**
 * Wi-Fi SoftAP HTTP client for firmware/src/device_web.cpp (default http://192.168.4.1).
 * Keeps and sends the `sid` PIN session cookie, clears it on lost session (403 or Locked/Zeroized state),
 * and optionally binds sockets to the active Wi-Fi Network on Android 10+.
 */
class HttpWifiTransport(
    private val baseUrl: String = "http://192.168.4.1",
    private val context: Context? = null,
    override val label: String = "Wi-Fi рации (192.168.4.1)",
    private val onSessionLost: (() -> Unit)? = null,
) : CyberLinkTransport {
    override val kind: TransportKind = TransportKind.Wifi
    @Volatile private var lastSeq: Int = 0
    private val cookiesByName = ConcurrentHashMap<String, Cookie>()

    override val hasSession: Boolean
        get() {
            val sid = cookiesByName["sid"] ?: return false
            return sid.value.isNotEmpty() && sid.expiresAt > System.currentTimeMillis()
        }

    private val cookieJar = object : CookieJar {
        override fun saveFromResponse(url: HttpUrl, cookies: List<Cookie>) {
            val now = System.currentTimeMillis()
            for (c in cookies) {
                if (c.value.isEmpty() || c.expiresAt <= now) {
                    cookiesByName.remove(c.name)
                } else {
                    cookiesByName[c.name] = c
                }
            }
        }

        override fun loadForRequest(url: HttpUrl): List<Cookie> {
            val now = System.currentTimeMillis()
            return cookiesByName.values.filter { c ->
                c.value.isNotEmpty() && c.expiresAt > now && c.matches(url)
            }
        }
    }

    private val baseClient = OkHttpClient.Builder()
        .connectTimeout(4, TimeUnit.SECONDS)
        .readTimeout(6, TimeUnit.SECONDS)
        .writeTimeout(6, TimeUnit.SECONDS)
        .cookieJar(cookieJar)
        .build()

    override fun clearSession() {
        cookiesByName.clear()
        lastSeq = 0
    }

    private fun resolveClient(): OkHttpClient {
        val ctx = context ?: return baseClient
        val cm = ctx.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager ?: return baseClient
        val wifiNet: Network? = cm.allNetworks.firstOrNull { net ->
            val caps = cm.getNetworkCapabilities(net)
            caps != null && caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)
        }
        return if (wifiNet != null) {
            baseClient.newBuilder().socketFactory(wifiNet.socketFactory).build()
        } else {
            baseClient
        }
    }

    override suspend fun state(): NodeState = withContext(Dispatchers.IO) {
        val cleanBase = baseUrl.trimEnd('/')
        val req = Request.Builder()
            .url("$cleanBase/api/state?since=$lastSeq")
            .header("Cache-Control", "no-store")
            .get()
            .build()
        val resp = resolveClient().newCall(req).execute()
        resp.use { r ->
            if (!r.isSuccessful) throw IOException("Рация ответила ${r.code}")
            val body = r.body.string()
            val parsed = NodeState.fromJson(body)
            if (parsed.vault != VaultState.Armed && hasSession) {
                clearSession()
                onSessionLost?.invoke()
            } else if (parsed.seq > 0) {
                lastSeq = parsed.seq
            }
            parsed
        }
    }

    override suspend fun post(path: String, params: Map<String, String>): ApiReply = withContext(Dispatchers.IO) {
        try {
            val cleanBase = baseUrl.trimEnd('/')
            val form = FormBody.Builder().apply {
                for ((k, v) in params) add(k, v)
            }.build()
            val req = Request.Builder()
                .url("$cleanBase$path")
                .header("X-CyberLink", "1")
                .post(form)
                .build()
            resolveClient().newCall(req).execute().use { r ->
                val text = r.body.string()
                val sessionProtected = path != "/api/pin" && path != "/api/provision"
                if (r.code == 403 && sessionProtected && hasSession) {
                    clearSession()
                    onSessionLost?.invoke()
                }
                if (path == "/api/lock" && r.isSuccessful) {
                    clearSession()
                }
                ApiReply(ok = r.isSuccessful, code = r.code, text = text)
            }
        } catch (e: Exception) {
            ApiReply(ok = false, code = 0, text = e.message ?: "Нет связи с рацией")
        }
    }
}

/**
 * Built-in two-node 433.125 MHz LoRa air simulator for testing without hardware.
 * Enforces orthogonal SF reception (radios on different SF do not hear each other),
 * negotiated range=near(SF7)|far(SF9), and autonomous 30s open SOS beacons on SF7+SF9.
 */
class SimAir(seed: Int = 433125) {
    companion object {
        private const val ACK_TIMEOUT_MS = 4000L
        private const val SOS_PERIOD_MS = 30_000L
        private const val MAX_ATTEMPTS = 3
        private const val MAX_TEXT = 200
        private const val MAX_SOS_TEXT = 96
        private val HOME = GpsPoint(43.40862, 39.95504, 5.0, isSimulated = true)
        private val DECOY_MESSAGES = listOf(
            "Мы у озера, всё спокойно",
            "Понял, догоню через час",
            "Возьми воды и фонарик",
        )
    }

    private var rngState: Int = seed
    private fun nextRand(): Double {
        rngState += 0x6d2b79f5
        var t = (rngState xor (rngState ushr 15)) * (1 or rngState)
        t = (t + (t xor (t ushr 7)) * (61 or t)) xor t
        return ((t xor (t ushr 14)).toLong() and 0xFFFFFFFFL).toDouble() / 4294967296.0
    }

    private data class ScheduledEvent(val at: Long, val fn: () -> Unit)

    private class SimMsg(
        val id: Int,
        var st: MsgStatus,
        val text: String,
        var att: Int = 0,
        var toa: Int = 0,
        var rtt: Int = 0,
        var rssi: Int? = null,
        var snr: Double? = null,
        var q: String = "",
        var sentAt: Long = 0L,
    )

    private class SimBench(
        var running: Boolean,
        val total: Int,
        val bytes: Int,
        val sf: Int,
        val start: Long,
        var elapsed: Long = 0L,
        var inflight: Boolean = false,
        val rows: MutableList<BenchRow> = mutableListOf(),
    )

    private class SimNode(
        val id: Int,
        val peer: Int,
        var gps: GpsPoint,
    ) {
        var vault: VaultState = VaultState.Uninitialized
        var pin: String = ""
        var duress: String = ""
        var shredded: Boolean = false
        var decoy: Boolean = false
        var fails: Int = 0
        var e2ee: Boolean = false
        var session: Boolean = false
        var peerFp: String = ""
        var pairingMode: String? = null
        var pairingUntil: Long = 0L
        var waitSas: Boolean = false
        var sasOk: Boolean = false
        var sas: String = ""
        val msgs: MutableList<SimMsg> = mutableListOf()
        var nextId: Int = 1
        var pending: SimMsg? = null
        val seen: MutableSet<String> = mutableSetOf()
        var ant: Boolean = true
        var pod: Boolean = true
        var sf: Int = 7
        var range: String = "near"
        var rangeState: String = "ok"
        var silent: Boolean = false
        var sos: Boolean = false
        var sosSent: Int = 0
        var sosText: String = ""
        var sosGen: Int = 0
        var lastRxAtMs: Long? = null
        var batMv: Double = 3990.0
        var tamperBase: Int = 1650
        var tamperMv: Int = 1650
        var coldMv: Int = 1220
        var epoch: Int = 0
        var rTx: Int = 0
        var rRx: Int = 0
        var rWin: Long = 0L
        val frames: MutableList<String> = mutableListOf()
        var rssi: Int? = null
        var snr: Double? = null
        var bench: SimBench? = null
        var seq: Int = 1
    }

    private var t: Long = 0L
    @Volatile var isFar: Boolean = false
        private set
    private val events = mutableListOf<ScheduledEvent>()
    private var spectrum: List<Double> = emptyList()
    private var lastSpec: Long = -1_000_000L
    private val nodes = mapOf(
        1 to SimNode(1, 2, HOME),
        2 to SimNode(2, 1, GpsPoint(HOME.lat + 0.0031, HOME.lon + 0.0024, 6.0, isSimulated = true)),
    )

    init {
        spectrum = generateSpectrumRow()
    }

    /** Seeds an already-paired demo conversation for the simulator stand only. */
    @Synchronized
    fun seedInteractiveDemo() {
        handle(1, "/api/provision", mapOf("pin1" to "1234", "pin2" to "9999"))
        handle(2, "/api/provision", mapOf("pin1" to "4321", "pin2" to "8888"))
        handle(1, "/api/pair", mapOf("mode" to "prox"))
        handle(2, "/api/pair", mapOf("mode" to "prox"))
        handle(1, "/api/sas", mapOf("ok" to "1"))
        handle(2, "/api/sas", mapOf("ok" to "1"))
        handle(2, "/api/send", mapOf("msg" to "Связь на 433.125 МГц стабильна, батарея в норме"))
        advance(2000L)
        val n2Gps = nodes.getValue(2).gps
        handle(2, "/api/send", mapOf("msg" to "База у набережной ${ClRuCodec.geoEncode(n2Gps.lat, n2Gps.lon, n2Gps.accMeters)}"))
        advance(2000L)
        handle(1, "/api/send", mapOf("msg" to "Принято, вижу точку на компасе!"))
        advance(2000L)
    }

    /** Resets both simulated radios to a clean armed, E2EE-paired state. */
    @Synchronized
    fun resetDemoStand() {
        events.clear()
        isFar = false
        for (n in nodes.values) {
            n.vault = VaultState.Uninitialized
            n.pin = ""
            n.duress = ""
            n.shredded = false
            n.decoy = false
            n.fails = 0
            n.e2ee = false
            n.session = false
            n.peerFp = ""
            n.pairingMode = null
            n.waitSas = false
            n.sasOk = false
            n.sas = ""
            n.msgs.clear()
            n.nextId = 1
            n.pending = null
            n.seen.clear()
            n.ant = true
            n.pod = true
            n.sf = 7
            n.range = "near"
            n.rangeState = "ok"
            n.silent = false
            n.sos = false
            n.sosSent = 0
            n.sosText = ""
            n.sosGen++
            n.lastRxAtMs = null
            n.batMv = 4020.0
            n.epoch = 0
            n.rTx = 0
            n.rRx = 0
            n.rWin = 0L
            n.frames.clear()
            n.bench = null
            n.seq++
        }
        nodes.getValue(1).gps = HOME
        nodes.getValue(2).gps = GpsPoint(HOME.lat + 0.0031, HOME.lon + 0.0024, 6.0, isSimulated = true)
        seedInteractiveDemo()
    }

    @Synchronized
    fun advance(totalMs: Long, stepMs: Long = 50L) {
        var left = totalMs
        while (left > 0L) {
            val dt = minOf(stepMs, left)
            tick(dt)
            left -= dt
        }
    }

    private fun at(ms: Long, fn: () -> Unit) {
        events.add(ScheduledEvent(t + ms, fn))
    }

    @Synchronized
    fun tick(dt: Long) {
        t += dt
        while (true) {
            events.sortBy { it.at }
            if (events.isEmpty() || events.first().at > t) break
            events.removeAt(0).fn()
        }
        for (n in nodes.values) {
            n.tamperMv = (n.tamperBase + (nextRand() - 0.5) * 16.0).roundToInt()
            n.coldMv = (1220.0 + (nextRand() - 0.5) * 8.0).roundToInt()
            n.batMv = maxOf(3300.0, n.batMv - dt / 20000.0)
            if (n.pairingMode != null && t > n.pairingUntil) n.pairingMode = null
            benchStep(n)
        }
        if (t - lastSpec >= 500L) {
            lastSpec = t
            spectrum = generateSpectrumRow()
        }
        val n2 = nodes.getValue(2)
        if (!isFar) {
            n2.gps = n2.gps.copy(
                lat = n2.gps.lat + (nextRand() - 0.5) * 0.00001,
                lon = n2.gps.lon + (nextRand() - 0.5) * 0.00001,
            )
        }
    }

    private fun generateSpectrumRow(): List<Double> = List(RfLabMath.LPD_CHANNELS.size) { k ->
        var v = -118.0 + (nextRand() - 0.5) * 6.0
        if (k == 12 && nextRand() < 0.7) v = -82.0 + nextRand() * 6.0
        if (k in 38..41) v = -100.0 + nextRand() * 8.0
        if (k == 2 && events.isNotEmpty()) v = -70.0 + nextRand() * 4.0
        (v * 10.0).roundToInt() / 10.0
    }

    private data class LinkSample(val ok: Boolean, val rssi: Int, val snr: Double)

    private fun link(sf: Int): LinkSample {
        // When far (behind obstacle): ~-127 dBm / -10 dB — fails SF7 (-124/-7.5), passes SF9 (-129.5/-12.5).
        val rssi = (if (isFar) -126.5 else -74.0) + (nextRand() - 0.5) * 3.0
        val snr = (if (isFar) -10.0 else 8.0) + (nextRand() - 0.5) * 2.0
        val sens = RfLabMath.SENS[sf] ?: -129.5
        val snrMin = RfLabMath.SNR_MIN[sf] ?: -12.5
        val ok = rssi >= sens && snr >= snrMin && nextRand() > 0.02
        return LinkSample(ok, rssi.roundToInt(), (snr * 10.0).roundToInt() / 10.0)
    }

    private fun pushFrame(n: SimNode, bytes: Int) {
        val sb = StringBuilder()
        sb.append(String.format(Locale.US, "%04Xs  A5 %02X 01", (t / 1000L) % 10000L, bytes and 0xFF))
        repeat(6) {
            sb.append(String.format(Locale.US, " %02X", (nextRand() * 256.0).toInt() and 0xFF))
        }
        sb.append(" … ($bytes B)")
        n.frames.add(sb.toString())
        if (n.frames.size > 14) n.frames.removeAt(0)
    }

    /**
     * Real LoRa physics: receiver only hears a packet if its configured SF matches [sf].
     */
    private fun tx(
        src: SimNode,
        bytes: Int,
        sf: Int,
        requireMatchingSf: Boolean = true,
        onReceive: (SimNode, LinkSample) -> Unit,
    ): Double {
        val toa = RfLabMath.toaMs(bytes, sf)
        pushFrame(src, bytes)
        val dst = nodes.getValue(src.peer)
        at(toa.roundToInt().toLong().coerceAtLeast(10L)) {
            if (!src.ant || !src.pod || !dst.ant || !dst.pod) return@at
            if (requireMatchingSf && dst.sf != sf) return@at
            val sample = link(sf)
            if (!sample.ok) return@at
            dst.rssi = sample.rssi
            dst.snr = sample.snr
            onReceive(dst, sample)
        }
        return toa
    }

    private fun attempt(n: SimNode, m: SimMsg) {
        if (!n.ant || !n.pod) {
            m.q = "ant"
            return
        }
        m.q = ""
        val bytes = ClRuCodec.utf8Len(m.text) + RfLabMath.E2EE_OVERHEAD
        m.sentAt = t
        n.rTx++
        m.toa = tx(n, bytes, n.sf) { dst, _ ->
            if (!dst.e2ee || dst.decoy || dst.vault != VaultState.Armed) return@tx
            val key = "${n.id}:${m.id}"
            if (key in dst.seen) return@tx
            dst.seen.add(key)
            dst.lastRxAtMs = t
            dst.msgs.add(
                SimMsg(
                    id = dst.nextId++,
                    st = MsgStatus.Rx,
                    text = m.text,
                    rssi = dst.rssi,
                    snr = dst.snr,
                )
            )
            dst.rRx++
            dst.rWin = (dst.rWin shl 1) or 1L
            if (dst.rRx % 16 == 0) dst.epoch++
            dst.seq++
            tx(dst, 4 + RfLabMath.E2EE_OVERHEAD, dst.sf) { back, s ->
                if (back.pending !== m || m.st != MsgStatus.TxWait) return@tx
                back.lastRxAtMs = t
                m.st = MsgStatus.TxAck
                m.rtt = (t - m.sentAt).toInt()
                m.rssi = s.rssi
                m.snr = s.snr
                back.pending = null
                back.seq++
            }
        }.roundToInt()
        val curAtt = m.att
        at(ACK_TIMEOUT_MS) {
            if (n.pending !== m || m.st != MsgStatus.TxWait || m.att != curAtt || m.q.isNotEmpty()) return@at
            if (m.att >= MAX_ATTEMPTS) {
                m.st = MsgStatus.TxFail
                n.pending = null
                n.seq++
                return@at
            }
            m.att++
            attempt(n, m)
        }
        n.seq++
    }

    private fun emitSosBeacon(n: SimNode, gen: Int) {
        if (!n.sos || n.sosGen != gen) return
        if (n.ant && n.pod) {
            n.sosSent++
            val payload = n.sosText.ifEmpty { "SOS" }
            val bytes = ClRuCodec.utf8Len(payload) + 6
            n.msgs.add(SimMsg(n.nextId++, MsgStatus.SosTx, payload))
            if (n.msgs.size > 40) n.msgs.removeAt(0)
            n.seq++
            // Per contract: open packet sent on SF7 and SF9 in turn, no pairing needed, no ACK.
            for (beaconSf in listOf(7, 9)) {
                tx(n, bytes, beaconSf, requireMatchingSf = true) { dst, s ->
                    if (dst.vault != VaultState.Armed || dst.decoy) return@tx
                    dst.msgs.add(SimMsg(dst.nextId++, MsgStatus.SosRx, payload, rssi = s.rssi, snr = s.snr))
                    if (dst.msgs.size > 40) dst.msgs.removeAt(0)
                    dst.seq++
                }
            }
        }
        at(SOS_PERIOD_MS) { emitSosBeacon(n, gen) }
    }

    private fun benchStep(n: SimNode) {
        val b = n.bench ?: return
        if (!b.running || b.inflight) return
        if (b.rows.size >= b.total) {
            b.running = false
            b.elapsed = t - b.start
            return
        }
        val seq = b.rows.size + 1
        val sent = t
        val toa = RfLabMath.toaMs(b.bytes, b.sf)
        b.inflight = true
        var done = false
        // Bench configures both radios to test SF during the bench run
        tx(n, b.bytes, b.sf, requireMatchingSf = false) { dst, _ ->
            tx(dst, 8, b.sf, requireMatchingSf = false) { _, s ->
                if (done) return@tx
                done = true
                b.inflight = false
                b.rows.add(BenchRow(seq, true, (t - sent).toDouble(), s.rssi.toDouble(), s.snr, toa))
                b.elapsed = t - b.start
            }
        }
        at((2.0 * toa + 600.0).roundToInt().toLong()) {
            if (done) return@at
            done = true
            b.inflight = false
            b.rows.add(BenchRow(seq, false, Double.NaN, Double.NaN, Double.NaN, toa))
            b.elapsed = t - b.start
        }
    }

    @Synchronized
    fun setAnt(id: Int, on: Boolean) {
        val n = nodes.getValue(id)
        n.ant = on
        n.seq++
        val p = n.pending
        if (on && p != null && p.q.isNotEmpty()) attempt(n, p)
    }

    @Synchronized
    fun setPod(id: Int, inserted: Boolean) {
        val n = nodes.getValue(id)
        n.pod = inserted
        n.seq++
        val p = n.pending
        if (inserted && n.ant && p != null && p.q.isNotEmpty()) attempt(n, p)
    }

    @Synchronized
    fun setFar(far: Boolean) {
        isFar = far
        nodes.getValue(2).gps = if (far) {
            GpsPoint(43.6431, 40.2775, 9.0, isSimulated = true)
        } else {
            GpsPoint(HOME.lat + 0.0031, HOME.lon + 0.0024, 6.0, isSimulated = true)
        }
        nodes.values.forEach { it.seq++ }
    }

    /** Forces a single node's SF for physics unit tests (e.g., verifying mismatched SF cannot communicate). */
    @Synchronized
    fun forceNodeSfForTest(id: Int, sf: Int) {
        val n = nodes.getValue(id)
        n.sf = sf
        n.range = if (sf >= 9) "far" else "near"
        n.seq++
    }

    @Synchronized
    fun reboot(id: Int) {
        val n = nodes.getValue(id)
        n.msgs.clear()
        n.pending = null
        n.pairingMode = null
        n.waitSas = false
        n.sasOk = false
        n.decoy = false
        n.e2ee = false
        n.sos = false
        n.sosSent = 0
        n.sosGen++
        n.seq++
        when (n.vault) {
            VaultState.Armed -> n.vault = VaultState.Locked
            VaultState.Zeroized -> n.vault = VaultState.Uninitialized
            else -> Unit
        }
    }

    private fun fakeLink(n: SimNode, text: String): SimMsg {
        val toa = RfLabMath.toaMs(ClRuCodec.utf8Len(text) + RfLabMath.E2EE_OVERHEAD, n.sf).roundToInt()
        val rtt = (2 * toa + 180 + nextRand() * 120).roundToInt()
        val rssi = (-74 + (nextRand() - 0.5) * 6).roundToInt()
        val snr = ((8.0 + (nextRand() - 0.5) * 3.0) * 10.0).roundToInt() / 10.0
        return SimMsg(n.nextId++, MsgStatus.TxAck, text, att = 1, toa = toa, rtt = rtt, rssi = rssi, snr = snr)
    }

    private fun zeroizeNode(n: SimNode) {
        n.vault = VaultState.Zeroized
        n.e2ee = false
        n.session = false
        n.peerFp = ""
        n.decoy = false
        n.shredded = true
        n.msgs.clear()
        n.pending = null
        n.waitSas = false
        n.pairingMode = null
        n.sos = false
        n.sosSent = 0
        n.sosGen++
        n.lastRxAtMs = null
        n.epoch = 0
        n.rTx = 0
        n.rRx = 0
        n.rWin = 0L
    }

    private fun hasControlChars(s: String): Boolean = s.any { it.code < 0x20 }

    @Synchronized
    fun handle(id: Int, path: String, params: Map<String, String> = emptyMap()): ApiReply {
        val n = nodes.getValue(id)
        val peer = nodes.getValue(n.peer)
        fun reply(code: Int, text: String): ApiReply {
            n.seq++
            return ApiReply(code in 200..299, code, text)
        }
        val armed = n.vault == VaultState.Armed && !n.decoy
        return when (path) {
            "/api/provision" -> {
                val p1 = params["pin1"].orEmpty()
                val p2 = params["pin2"].orEmpty()
                val ok = HumanCopy.isValidPin(p1) && HumanCopy.isValidPin(p2) && p1 != p2
                if (!ok || (n.vault != VaultState.Uninitialized && n.vault != VaultState.Zeroized)) {
                    return reply(400, "PIN: ровно 4 цифры и не равны")
                }
                n.vault = VaultState.Armed
                n.pin = p1
                n.duress = p2
                n.shredded = false
                n.fails = 0
                reply(200, "Хранилище создано и кокон взведён")
            }
            "/api/pin" -> {
                if (n.vault != VaultState.Locked) return reply(403, "Неверный PIN")
                val entered = params["pin"].orEmpty()
                if (entered.isNotEmpty() && entered == n.duress) {
                    n.vault = VaultState.Armed
                    n.decoy = true
                    n.shredded = true
                    n.fails = 0
                    n.session = false
                    n.msgs.clear()
                    DECOY_MESSAGES.forEachIndexed { idx, txt ->
                        val msg = fakeLink(n, txt)
                        msg.st = if (idx % 2 == 1) MsgStatus.TxAck else MsgStatus.Rx
                        n.msgs.add(msg)
                    }
                    return reply(200, "Хранилище открыто (ARMED)")
                }
                if (entered == n.pin && !n.shredded) {
                    n.vault = VaultState.Armed
                    n.fails = 0
                    n.e2ee = n.session
                    return reply(200, "Хранилище открыто (ARMED)")
                }
                n.fails++
                if (n.fails >= 5) {
                    zeroizeNode(n)
                    reply(403, "Превышен лимит PIN: ключи стёрты")
                } else {
                    reply(403, "Неверный PIN (${n.fails}/5)")
                }
            }
            "/api/lock" -> {
                if (n.vault != VaultState.Armed) return reply(409, "Уже заблокировано")
                n.vault = VaultState.Locked
                n.msgs.clear()
                n.pending = null
                n.decoy = false
                n.e2ee = false
                // Per contract: locking does NOT stop the SOS beacon on the radio.
                reply(200, "Рация заблокирована")
            }
            "/api/pair" -> {
                if (!armed) return reply(409, "Сначала разблокируйте PIN")
                val mode = if (params["mode"] == "radio") "radio" else "prox"
                n.pairingMode = mode
                n.pairingUntil = t + 30_000L
                n.e2ee = false
                n.waitSas = false
                n.sasOk = false
                val reach = if (mode == "prox") !isFar else (link(n.sf).ok && n.ant && peer.ant && n.sf == peer.sf)
                if (peer.pairingMode == mode && reach) {
                    val sas = String.format(Locale.US, "%06d", floor(nextRand() * 1_000_000.0).toInt())
                    for (x in listOf(n, peer)) {
                        x.waitSas = true
                        x.sas = sas
                        x.pairingMode = null
                        x.sasOk = false
                    }
                }
                reply(200, if (mode == "prox") "Спаривание 2.4 ГГц: ждём вторую рацию" else "Спаривание 433 МГц: ждём вторую рацию")
            }
            "/api/sas" -> {
                if (!n.waitSas) return reply(409, "Нет активной сверки SAS")
                if (params["ok"] != "1") {
                    for (x in listOf(n, peer)) {
                        x.waitSas = false
                        x.sasOk = false
                        x.sas = ""
                    }
                    return reply(200, "Спаривание отменено")
                }
                n.sasOk = true
                if (peer.sasOk) {
                    val fpHash = RfLabMath.fnv1a32("SIM-FP-${n.sas}-$t")
                    val fpHex = String.format(Locale.US, "%04X-%04X-%04X", (fpHash shr 16) and 0xFFFF, fpHash and 0xFFFF, (fpHash xor 0xA55A) and 0xFFFF)
                    for (x in listOf(n, peer)) {
                        x.waitSas = false
                        x.sasOk = false
                        x.e2ee = true
                        x.session = true
                        x.peerFp = fpHex
                        x.lastRxAtMs = t
                        x.epoch = 1
                        x.rTx = 0
                        x.rRx = 0
                        x.rWin = 0L
                        x.seen.clear()
                        x.seq++
                    }
                }
                reply(200, "SAS подтверждён")
            }
            "/api/send" -> {
                val text = params["msg"].orEmpty()
                if (hasControlChars(text)) return reply(400, "Недопустимый UTF-8 или управляющие символы")
                if (n.decoy) {
                    n.msgs.add(fakeLink(n, text))
                    return reply(202, "Отправлено")
                }
                if (!n.e2ee) return reply(409, "Нет E2EE сессии: сначала спарьте")
                if (n.pending != null) return reply(409, "Ждём ACK на прошлое сообщение")
                val len = ClRuCodec.utf8Len(text)
                if (len == 0 || len > MAX_TEXT) return reply(409, "Недопустимый UTF-8 или длина")
                val msg = SimMsg(n.nextId++, MsgStatus.TxWait, text, att = 1)
                n.msgs.add(msg)
                if (n.msgs.size > 40) n.msgs.removeAt(0)
                n.pending = msg
                attempt(n, msg)
                reply(202, "Передано в эфир #${msg.id}")
            }
            "/api/sos" -> {
                if (n.vault != VaultState.Armed) return reply(403, "Сначала разблокируйте PIN")
                val active = params["active"]
                when (active) {
                    "1" -> {
                        if (!n.pod) return reply(409, "Радиоблок не отвечает")
                        val msg = params["msg"].orEmpty()
                        if (hasControlChars(msg) || ClRuCodec.utf8Len(msg) > MAX_SOS_TEXT) {
                            return reply(400, "Текст SOS: до 96 байт UTF-8 без управляющих символов")
                        }
                        n.sos = true
                        n.sosSent = 0
                        n.sosText = msg
                        val gen = ++n.sosGen
                        emitSosBeacon(n, gen)
                        reply(200, "Маяк SOS запущен")
                    }
                    "0" -> {
                        n.sos = false
                        n.sosGen++
                        reply(200, "Маяк SOS остановлен")
                    }
                    else -> reply(400, "Укажите active=1 или active=0")
                }
            }
            "/api/radio" -> {
                if (params.containsKey("profile")) {
                    return reply(501, "profile не поддерживается; используйте range=near|far")
                }
                val targetRange = params["range"].orEmpty()
                if (targetRange != "near" && targetRange != "far") {
                    return reply(501, "Используйте range=near|far")
                }
                if (!armed || !n.e2ee) return reply(409, "Нет защищённого канала")
                if (!n.pod) return reply(409, "Радиоблок не отвечает")
                if (n.rangeState == "asking" || n.rangeState == "checking") {
                    return reply(409, "Смена дальности уже выполняется")
                }
                val oldSf = n.sf
                val oldRange = n.range
                val newSf = if (targetRange == "far") 9 else 7
                if (newSf == oldSf) {
                    n.range = targetRange
                    n.rangeState = "ok"
                    return reply(200, "Режим дальности уже активен")
                }
                n.rangeState = "asking"
                var agreed = false
                tx(n, 8 + RfLabMath.E2EE_OVERHEAD, oldSf) { dst, _ ->
                    if (!dst.e2ee || dst.decoy || dst.vault != VaultState.Armed) return@tx
                    agreed = true
                    n.sf = newSf
                    dst.sf = newSf
                    n.rangeState = "checking"
                    dst.rangeState = "checking"
                    n.seq++
                    dst.seq++
                    var confirmed = false
                    tx(dst, 8 + RfLabMath.E2EE_OVERHEAD, newSf) { back, _ ->
                        confirmed = true
                        back.lastRxAtMs = t
                        dst.lastRxAtMs = t
                        back.range = targetRange
                        dst.range = targetRange
                        back.rangeState = "ok"
                        dst.rangeState = "ok"
                        back.seq++
                        dst.seq++
                    }
                    at(2500L) {
                        if (!confirmed) {
                            n.sf = oldSf
                            dst.sf = oldSf
                            n.range = oldRange
                            dst.range = oldRange
                            n.rangeState = "failed"
                            dst.rangeState = "failed"
                            n.seq++
                            dst.seq++
                        }
                    }
                }
                at(2500L) {
                    if (!agreed && n.rangeState == "asking") {
                        n.rangeState = "failed"
                        n.seq++
                    }
                }
                reply(200, "Запрос смены дальности отправлен")
            }
            "/api/stealth" -> {
                n.silent = params["silent"] == "1"
                reply(200, if (n.silent) "Тихий режим включён" else "Звук и вибро включены")
            }
            "/api/bench" -> {
                if (!n.pod) return reply(409, "Radio Pod не отвечает")
                if (n.bench?.running == true) return reply(409, "Стенд уже идёт")
                val count = (params["count"]?.toIntOrNull() ?: 100).coerceIn(1, 1000)
                val bytes = (params["bytes"]?.toIntOrNull() ?: 32).coerceIn(1, 200)
                val sf = (params["sf"]?.toIntOrNull() ?: 7).coerceIn(7, 12)
                n.bench = SimBench(true, count, bytes, sf, t)
                reply(202, "Стенд запущен")
            }
            "/api/haptic_test" -> reply(200, "Тестовый сигнал вибро/зуммера подан")
            "/api/zeroize" -> {
                if (params["confirm"] != "ZEROIZE") return reply(400, "Нужно confirm=ZEROIZE")
                zeroizeNode(n)
                reply(202, "Ключи уничтожаются, Wi-Fi будет выключен")
            }
            else -> reply(404, "Нет такого маршрута")
        }
    }

    @Synchronized
    fun state(id: Int): NodeState {
        val n = nodes.getValue(id)
        val peer = nodes.getValue(n.peer)
        val tagVal = ((n.epoch * 2654435761L) xor (n.rTx * 40503L) xor (n.id.toLong() shl 8)) and 0xFFFFL
        val tag = String.format(Locale.US, "%04X", tagVal)
        val dist = RfLabMath.distanceMeters(n.gps, peer.gps)
        val pct = RfLabMath.cellPct(n.batMv).roundToInt()
        val b = n.bench
        val visible = n.vault == VaultState.Armed
        val lastRxS = if (visible && n.lastRxAtMs != null) ((t - n.lastRxAtMs!!) / 1000L).toInt().coerceAtLeast(0) else null
        return NodeState(
            seq = n.seq,
            node = n.id,
            peer = n.peer,
            vault = if (n.decoy) VaultState.Armed else n.vault,
            e2ee = visible && (n.e2ee || n.decoy),
            waitingSas = visible && n.waitSas,
            sas = if (visible && n.waitSas) n.sas else "",
            peerFp = if (visible && n.peerFp.isNotEmpty()) n.peerFp else null,
            sos = if (visible) n.sos else false,
            sosSent = if (visible) n.sosSent else 0,
            lastRxS = lastRxS,
            range = n.range,
            rangeState = n.rangeState,
            pod = if (n.pod) "E22-400MBH-SC" else "нет ответа",
            mtu = if (n.pod) 200 else 0,
            tamperText = "Кокон в норме",
            batPresent = true,
            batPct = pct,
            batMv = n.batMv.roundToInt(),
            batCharging = false,
            batLow = pct < 15,
            msgs = if (visible) {
                n.msgs.map { m ->
                    RadioMessage(
                        id = m.id,
                        status = m.st,
                        text = m.text,
                        attempts = m.att,
                        toaMs = m.toa,
                        rttMs = m.rtt,
                        rssi = m.rssi,
                        snr = m.snr,
                        queueReason = m.q,
                    )
                }
            } else {
                emptyList()
            },
            antennaOn = n.ant,
            podOk = n.pod,
            sf = n.sf,
            silent = n.silent,
            rssi = n.rssi,
            snr = n.snr,
            gps = n.gps.copy(
                lat = (n.gps.lat * 1e5).roundToInt() / 1e5,
                lon = (n.gps.lon * 1e5).roundToInt() / 1e5,
            ),
            ratchet = RatchetInfo(
                epoch = n.epoch,
                tx = n.rTx,
                rx = n.rRx,
                windowHex = String.format(Locale.US, "%016X", n.rWin),
                tag = tag,
            ),
            tamperMv = n.tamperMv,
            tamperBaseMv = n.tamperBase,
            coldMv = n.coldMv,
            frames = n.frames.toList(),
            spectrum = spectrum,
            bench = b?.let { BenchState(it.running, it.total, it.bytes, it.sf, it.rows.toList(), it.elapsed) },
            neighbors = if (visible && n.e2ee) {
                listOf(
                    NeighborNode(
                        id = n.peer,
                        hops = 1,
                        rssi = n.rssi,
                        tag = String.format(Locale.US, "%04X", (n.peer * 7919L + (t / 60000L) * 104729L) and 0xFFFFL),
                    ),
                )
            } else {
                emptyList()
            },
            ftmMeters = if (!isFar && dist < 50.0) dist.roundToInt() else null,
        )
    }
}

class SimNodeTransport(
    val air: SimAir,
    val nodeId: Int,
) : CyberLinkTransport {
    override val kind: TransportKind = TransportKind.Sim
    override val label: String = "Стенд · рация #$nodeId"
    override val hasSession: Boolean get() = air.state(nodeId).vault == VaultState.Armed
    override suspend fun state(): NodeState = air.state(nodeId)
    override suspend fun post(path: String, params: Map<String, String>): ApiReply = air.handle(nodeId, path, params)
}
