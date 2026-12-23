package com.cyberlink.app.core

import org.json.JSONArray
import org.json.JSONObject
import kotlin.math.abs

enum class VaultState(val wireName: String) {
    Uninitialized("Uninitialized"),
    Locked("Locked"),
    Armed("Armed"),
    Zeroized("Zeroized");

    companion object {
        fun fromWire(value: String?): VaultState = when (value) {
            "Locked" -> Locked
            "Armed" -> Armed
            "Zeroized" -> Zeroized
            else -> Uninitialized
        }
    }
}

enum class MsgStatus(val wireName: String) {
    Rx("rx"),
    TxWait("tx_wait"),
    TxAck("tx_ack"),
    TxFail("tx_fail"),
    SosRx("sos"),
    SosTx("sos_tx"),
    Unknown("unknown");

    val isDelivered: Boolean get() = this == TxAck
    val isOutgoing: Boolean get() = this == TxWait || this == TxAck || this == TxFail || this == SosTx

    companion object {
        fun fromWire(value: String?): MsgStatus = when (value) {
            "rx" -> Rx
            "tx_wait" -> TxWait
            "tx_ack" -> TxAck
            "tx_fail" -> TxFail
            "sos" -> SosRx
            "sos_tx" -> SosTx
            else -> Unknown
        }
    }
}

enum class TransportKind(val key: String, val label: String) {
    Wifi("wifi", "Wi-Fi рации"),
    Sim("sim", "Стенд 2 раций");

    companion object {
        fun fromKey(value: String?): TransportKind = when (value) {
            "sim" -> Sim
            else -> Wifi
        }
    }
}

enum class ChatChannel(val id: String, val title: String, val subtitle: String, val isGroup: Boolean) {
    Direct("direct", "Собеседник", "Личный защищённый чат", false),
    Squad("squad", "Отряд «Сириус»", "Стенд · локальный канал", true),
    RepeaterDrop("drop", "Тайник на хребте", "Стенд · локальные заметки", true),
    BlackBox("notes", "Чёрный ящик", "Стенд · локальный журнал", false),
}

enum class MissionPreset(val id: String, val title: String, val subtitle: String) {
    Camp("camp", "Лагерь", "Стандартное оформление, звук включён"),
    Trek("trek", "Поход", "Полевая палитра, звук включён"),
    Stealth("stealth", "Стелс", "Ночной ПНВ, тихий режим"),
    Rescue("rescue", "Спасение", "Янтарь SOS, озвучка входящих"),
}

data class CustomChannelSpec(
    val id: String,
    val title: String,
    val nodeNumber: Int,
    val isGroup: Boolean,
    val messages: List<RadioMessage> = emptyList(),
)

data class FieldSensorsState(
    val pressureHpa: Double? = null,
    val hasRealBarometer: Boolean = false,
    val lightLux: Float? = null,
    val magneticUt: Float? = null,
    val qnhHpa: Double = 1013.25,
)

enum class CompassTargetKind(val label: String) {
    Peer("Собеседник"),
    Sun("Солнце (калибровка)"),
    LastMarker("Последняя метка"),
}

data class RadioMessage(
    val id: Int,
    val status: MsgStatus,
    val text: String,
    val attempts: Int? = null,
    val toaMs: Int? = null,
    val rttMs: Int? = null,
    val rssi: Int? = null,
    val snr: Double? = null,
    val queueReason: String = "",
    val seenAtMs: Long = System.currentTimeMillis(),
)

data class OutboxItem(
    val localId: Int,
    val text: String,
    val hold: Boolean = false,
    val createdAtMs: Long = System.currentTimeMillis(),
    val error: String? = null,
)

data class GpsPoint(
    val lat: Double,
    val lon: Double,
    val accMeters: Double = 5.0,
    val isSimulated: Boolean = false,
    val timestampMs: Long = System.currentTimeMillis(),
) {
    companion object {
        fun isValidCoord(lat: Double, lon: Double): Boolean =
            lat.isFinite() && lon.isFinite() && abs(lat) <= 90.0 && abs(lon) <= 180.0
    }
}

data class RatchetInfo(
    val epoch: Int,
    val tx: Int,
    val rx: Int,
    val windowHex: String,
    val tag: String,
)

data class BenchRow(
    val seq: Int,
    val delivered: Boolean,
    val rttMs: Double,
    val rssi: Double,
    val snr: Double,
    val toaMs: Double,
)

data class BenchState(
    val running: Boolean,
    val total: Int,
    val bytes: Int,
    val sf: Int,
    val rows: List<BenchRow>,
    val elapsedMs: Long,
)

data class NeighborNode(
    val id: Int,
    val hops: Int,
    val rssi: Int?,
    val tag: String,
    val relay: Boolean = false,
)

data class FieldMarker(
    val id: String,
    val kind: String,
    val lat: Double,
    val lon: Double,
)

data class ApiReply(
    val ok: Boolean,
    val code: Int,
    val text: String,
)

data class NodeState(
    val seq: Int = 0,
    val node: Int? = null,
    val peer: Int? = null,
    val vault: VaultState = VaultState.Uninitialized,
    val e2ee: Boolean = false,
    val waitingSas: Boolean = false,
    val sas: String = "",
    val peerFp: String? = null,
    val sos: Boolean = false,
    val sosSent: Int = 0,
    val lastRxS: Int? = null,
    val range: String? = null,
    val rangeState: String? = null,
    val ssid: String? = null,
    val pod: String? = null,
    val mtu: Int? = null,
    val tamperText: String? = null,
    val batPresent: Boolean? = null,
    val batPct: Int? = null,
    val batMv: Int? = null,
    val batCharging: Boolean? = null,
    val batLow: Boolean? = null,
    val msgs: List<RadioMessage> = emptyList(),
    val antennaOn: Boolean? = null,
    val podOk: Boolean? = null,
    val sf: Int? = null,
    val silent: Boolean? = null,
    val rssi: Int? = null,
    val snr: Double? = null,
    val gps: GpsPoint? = null,
    val ratchet: RatchetInfo? = null,
    val tamperMv: Int? = null,
    val tamperBaseMv: Int? = null,
    val coldMv: Int? = null,
    val frames: List<String> = emptyList(),
    val spectrum: List<Double> = emptyList(),
    val bench: BenchState? = null,
    val neighbors: List<NeighborNode> = emptyList(),
    val ftmMeters: Int? = null,
) {
    fun toJson(): JSONObject {
        val obj = JSONObject()
        obj.put("seq", seq)
        obj.put("node", node ?: JSONObject.NULL)
        obj.put("peer", peer ?: JSONObject.NULL)
        obj.put("vault", vault.wireName)
        obj.put("e2ee", e2ee)
        obj.put("waiting_sas", waitingSas)
        obj.put("sas", sas)
        obj.put("peer_fp", peerFp ?: "")
        obj.put("sos", sos)
        obj.put("sos_sent", sosSent)
        obj.put("last_rx_s", lastRxS ?: JSONObject.NULL)
        obj.put("range", range ?: JSONObject.NULL)
        obj.put("range_state", rangeState ?: JSONObject.NULL)
        obj.put("ssid", ssid ?: JSONObject.NULL)
        obj.put("pod", pod ?: JSONObject.NULL)
        obj.put("mtu", mtu ?: JSONObject.NULL)
        obj.put("tamper", tamperText ?: JSONObject.NULL)
        obj.put("bat_present", batPresent ?: JSONObject.NULL)
        obj.put("bat_pct", batPct ?: JSONObject.NULL)
        obj.put("bat_mv", batMv ?: JSONObject.NULL)
        obj.put("bat_chg", batCharging ?: JSONObject.NULL)
        obj.put("bat_low", batLow ?: JSONObject.NULL)
        obj.put("bat_badge", batPct?.let { "$it%" } ?: JSONObject.NULL)
        val msgsArr = JSONArray()
        for (m in msgs) {
            msgsArr.put(
                JSONObject()
                    .put("id", m.id)
                    .put("st", m.status.wireName)
                    .put("text", m.text)
                    .put("att", m.attempts ?: JSONObject.NULL)
                    .put("toa", m.toaMs ?: JSONObject.NULL)
                    .put("rtt", m.rttMs ?: JSONObject.NULL)
                    .put("rssi", m.rssi ?: JSONObject.NULL)
                    .put("snr", m.snr ?: JSONObject.NULL)
                    .put("q", m.queueReason)
            )
        }
        obj.put("msgs", msgsArr)
        obj.put("ant", antennaOn ?: JSONObject.NULL)
        obj.put("pod_ok", podOk ?: JSONObject.NULL)
        obj.put("sf", sf ?: JSONObject.NULL)
        obj.put("silent", silent ?: JSONObject.NULL)
        obj.put("rssi", rssi ?: JSONObject.NULL)
        obj.put("snr", snr ?: JSONObject.NULL)
        obj.put(
            "gps",
            if (gps != null) {
                JSONObject()
                    .put("lat", gps.lat)
                    .put("lon", gps.lon)
                    .put("acc", gps.accMeters)
            } else {
                JSONObject.NULL
            }
        )
        obj.put(
            "ratchet",
            if (ratchet != null) {
                JSONObject()
                    .put("epoch", ratchet.epoch)
                    .put("tx", ratchet.tx)
                    .put("rx", ratchet.rx)
                    .put("win", ratchet.windowHex)
                    .put("tag", ratchet.tag)
            } else {
                JSONObject.NULL
            }
        )
        obj.put("tamper_mv", tamperMv ?: JSONObject.NULL)
        obj.put("tamper_base", tamperBaseMv ?: JSONObject.NULL)
        obj.put("cold_mv", coldMv ?: JSONObject.NULL)
        obj.put("frames", JSONArray(frames))
        obj.put("spectrum", JSONArray(spectrum))
        obj.put(
            "bench",
            if (bench != null) {
                val rowsArr = JSONArray()
                for (r in bench.rows) {
                    rowsArr.put(
                        JSONArray()
                            .put(r.seq)
                            .put(if (r.delivered) 1 else 0)
                            .put(if (r.rttMs.isFinite()) r.rttMs else JSONObject.NULL)
                            .put(if (r.rssi.isFinite()) r.rssi else JSONObject.NULL)
                            .put(if (r.snr.isFinite()) r.snr else JSONObject.NULL)
                            .put(r.toaMs)
                    )
                }
                JSONObject()
                    .put("running", bench.running)
                    .put("total", bench.total)
                    .put("bytes", bench.bytes)
                    .put("sf", bench.sf)
                    .put("rows", rowsArr)
                    .put("elapsed", bench.elapsedMs)
            } else {
                JSONObject.NULL
            }
        )
        val nArr = JSONArray()
        for (nb in neighbors) {
            nArr.put(
                JSONObject()
                    .put("id", nb.id)
                    .put("hops", nb.hops)
                    .put("rssi", nb.rssi ?: JSONObject.NULL)
                    .put("tag", nb.tag)
                    .put("relay", nb.relay)
            )
        }
        obj.put("neighbors", nArr)
        obj.put("ftm_m", ftmMeters ?: JSONObject.NULL)
        return obj
    }

    fun rxIds(): Set<Int> = msgs.filter { it.status == MsgStatus.Rx }.map { it.id }.toSet()

    fun unreadCount(read: Set<Int>?): Int = if (read == null) 0 else rxIds().count { it !in read }

    companion object {
        // Anything that is not a whole number of this size is no data, not a zero.
        private fun JSONObject.optIntOrNull(key: String): Int? {
            val value = (opt(key) as? Number)?.toDouble() ?: return null
            return value.toInt().takeIf { it.toDouble() == value }
        }

        private fun JSONObject.optDoubleOrNull(key: String): Double? {
            if (!has(key) || isNull(key)) return null
            val v = optDouble(key, Double.NaN)
            return if (v.isFinite()) v else null
        }

        private fun JSONObject.optBooleanOrNull(key: String): Boolean? =
            if (!has(key) || isNull(key)) null else optBoolean(key)

        private fun JSONObject.optStringOrNull(key: String): String? =
            if (!has(key) || isNull(key)) null else optString(key, "").ifBlank { null }

        fun fromJson(raw: String): NodeState = fromJsonObject(JSONObject(raw))

        fun fromJsonObject(o: JSONObject): NodeState {
            val msgsArr = o.optJSONArray("msgs") ?: JSONArray()
            val msgs = buildList(msgsArr.length()) {
                for (i in 0 until msgsArr.length()) {
                    val m = msgsArr.optJSONObject(i) ?: continue
                    add(
                        RadioMessage(
                            id = m.optInt("id"),
                            status = MsgStatus.fromWire(m.optString("st", "")),
                            text = m.optString("text", ""),
                            attempts = m.optIntOrNull("att"),
                            toaMs = m.optIntOrNull("toa"),
                            rttMs = m.optIntOrNull("rtt"),
                            rssi = m.optIntOrNull("rssi"),
                            snr = m.optDoubleOrNull("snr"),
                            queueReason = m.optString("q", ""),
                        )
                    )
                }
            }
            val gpsObj = o.optJSONObject("gps")
            val gps = if (gpsObj != null) {
                val lat = gpsObj.optDoubleOrNull("lat")
                val lon = gpsObj.optDoubleOrNull("lon")
                if (lat != null && lon != null && GpsPoint.isValidCoord(lat, lon)) {
                    GpsPoint(
                        lat = lat,
                        lon = lon,
                        accMeters = gpsObj.optDoubleOrNull("acc") ?: 0.0,
                    )
                } else {
                    null
                }
            } else {
                null
            }
            val rObj = o.optJSONObject("ratchet")
            val ratchet = if (rObj != null) {
                RatchetInfo(
                    epoch = rObj.optInt("epoch"),
                    tx = rObj.optInt("tx"),
                    rx = rObj.optInt("rx"),
                    windowHex = rObj.optString("win", ""),
                    tag = rObj.optString("tag", ""),
                )
            } else {
                null
            }
            val framesArr = o.optJSONArray("frames") ?: JSONArray()
            val frames = List(framesArr.length()) { framesArr.optString(it) }
            val specArr = o.optJSONArray("spectrum") ?: JSONArray()
            val spectrum = List(specArr.length()) { specArr.optDouble(it, Double.NaN) }.filter { it.isFinite() }
            val bObj = o.optJSONObject("bench")
            val bench = if (bObj != null) {
                val rArr = bObj.optJSONArray("rows") ?: JSONArray()
                val rows = buildList(rArr.length()) {
                    for (i in 0 until rArr.length()) {
                        val row = rArr.optJSONArray(i) ?: continue
                        add(
                            BenchRow(
                                seq = row.optInt(0),
                                delivered = row.optInt(1) != 0,
                                rttMs = if (row.isNull(2)) Double.NaN else row.optDouble(2, Double.NaN),
                                rssi = if (row.isNull(3)) Double.NaN else row.optDouble(3, Double.NaN),
                                snr = if (row.isNull(4)) Double.NaN else row.optDouble(4, Double.NaN),
                                toaMs = row.optDouble(5, 0.0),
                            )
                        )
                    }
                }
                BenchState(
                    running = bObj.optBoolean("running"),
                    total = bObj.optInt("total"),
                    bytes = bObj.optInt("bytes"),
                    sf = bObj.optInt("sf", 7),
                    rows = rows,
                    elapsedMs = bObj.optLong("elapsed"),
                )
            } else {
                null
            }
            val nArr = o.optJSONArray("neighbors") ?: JSONArray()
            val neighbors = buildList(nArr.length()) {
                for (i in 0 until nArr.length()) {
                    val nb = nArr.optJSONObject(i) ?: continue
                    add(
                        NeighborNode(
                            id = nb.optInt("id"),
                            hops = nb.optInt("hops", 1),
                            rssi = nb.optIntOrNull("rssi"),
                            tag = nb.optString("tag", ""),
                            relay = nb.optBoolean("relay", false),
                        )
                    )
                }
            }
            val waitingSas = o.optBoolean("waiting_sas", false)
            return NodeState(
                seq = o.optInt("seq", 0),
                node = o.optIntOrNull("node"),
                peer = o.optIntOrNull("peer"),
                vault = VaultState.fromWire(o.optString("vault")),
                e2ee = o.optBoolean("e2ee", false),
                waitingSas = waitingSas,
                sas = if (waitingSas) o.optString("sas", "") else "",
                peerFp = o.optStringOrNull("peer_fp"),
                sos = o.optBoolean("sos", false),
                sosSent = o.optInt("sos_sent", 0),
                lastRxS = o.optIntOrNull("last_rx_s")?.takeIf { it >= 0 },
                range = o.optStringOrNull("range"),
                rangeState = o.optStringOrNull("range_state"),
                ssid = o.optStringOrNull("ssid"),
                pod = o.optStringOrNull("pod"),
                mtu = o.optIntOrNull("mtu"),
                tamperText = o.optStringOrNull("tamper"),
                batPresent = o.optBooleanOrNull("bat_present"),
                batPct = o.optIntOrNull("bat_pct"),
                batMv = o.optIntOrNull("bat_mv"),
                batCharging = o.optBooleanOrNull("bat_chg"),
                batLow = o.optBooleanOrNull("bat_low"),
                msgs = msgs,
                antennaOn = o.optBooleanOrNull("ant"),
                podOk = o.optBooleanOrNull("pod_ok"),
                sf = o.optIntOrNull("sf"),
                silent = o.optBooleanOrNull("silent"),
                rssi = o.optIntOrNull("rssi"),
                snr = o.optDoubleOrNull("snr"),
                gps = gps,
                ratchet = ratchet,
                tamperMv = o.optIntOrNull("tamper_mv"),
                tamperBaseMv = o.optIntOrNull("tamper_base"),
                coldMv = o.optIntOrNull("cold_mv"),
                frames = frames,
                spectrum = spectrum,
                bench = bench,
                neighbors = neighbors,
                ftmMeters = o.optIntOrNull("ftm_m"),
            )
        }
    }
}
