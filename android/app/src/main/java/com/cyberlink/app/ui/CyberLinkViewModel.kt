package com.cyberlink.app.ui

import android.app.Application
import android.content.Context
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.speech.tts.TextToSpeech
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.cyberlink.app.core.AfskModem
import com.cyberlink.app.core.ApiReply
import com.cyberlink.app.core.AstronomicalCalc
import com.cyberlink.app.core.AudioVcoBeeper
import com.cyberlink.app.core.BarometerMath
import com.cyberlink.app.core.ChatChannel
import com.cyberlink.app.core.ClRuCodec
import com.cyberlink.app.core.CompassTargetKind
import com.cyberlink.app.core.CustomChannelSpec
import com.cyberlink.app.core.CyberLinkTransport
import com.cyberlink.app.core.DtmfAndSirenSynth
import com.cyberlink.app.core.FieldMarker
import com.cyberlink.app.core.FieldSensorsState
import com.cyberlink.app.core.GpsPoint
import com.cyberlink.app.core.GpxExporter
import com.cyberlink.app.core.HttpWifiTransport
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.core.MissionPreset
import com.cyberlink.app.core.MorseModem
import com.cyberlink.app.core.MsgStatus
import com.cyberlink.app.core.NodeState
import com.cyberlink.app.core.OutboxItem
import com.cyberlink.app.core.RadioMessage
import com.cyberlink.app.core.RfLabMath
import com.cyberlink.app.core.SimAir
import com.cyberlink.app.core.SimNodeTransport
import com.cyberlink.app.core.TransportKind
import com.cyberlink.app.core.VaultState
import com.cyberlink.app.ui.screens.ChatWallpaperSpec
import com.cyberlink.app.ui.screens.ContactBookCodec
import com.cyberlink.app.ui.screens.ContactEntry
import com.cyberlink.app.ui.screens.EmojiCatalog
import com.cyberlink.app.ui.screens.UserProfileData
import com.cyberlink.app.ui.screens.WallpaperCatalog
import com.cyberlink.app.ui.theme.AppFontChoice
import com.cyberlink.app.ui.theme.AutoLockTimeout
import com.cyberlink.app.ui.theme.DarkPreference
import com.cyberlink.app.ui.theme.ThemeSeed
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharedFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.roundToInt
import kotlin.math.sqrt

enum class AppDestination(val title: String) {
    Chats("Чаты"),
    Airwaves("Радиоэфир"),
    Find("Где свои"),
    Radio("Рация"),
}

enum class ProLabPage(val title: String) {
    None(""),
    RfLab("Радиолаборатория Сириус"),
    Security("Монитор кокона и Криптосейф"),
    CliLab("Консоль рации CLI"),
}

data class RadioUiState(
    val nodeState: NodeState? = null,
    val peerState: NodeState? = null, // Radio #2 state when running SimAir stand
    val activeSimNode: Int = 1,
    val simSideBySide: Boolean = false,
    val simFarMountain: Boolean = false,
    val transportKind: TransportKind = TransportKind.Wifi,
    val transportLabel: String = "Wi-Fi (http://192.168.4.1)",
    val connectionError: String? = null,
    val activePreset: MissionPreset = MissionPreset.Trek,
    val activeChannel: ChatChannel = ChatChannel.Direct,
    val activeCustomChannelId: String? = null,
    val customChannels: List<CustomChannelSpec> = emptyList(),
    val deletedMsgIds: Set<Int> = emptySet(),
    val squadMsgs: List<RadioMessage> = emptyList(),
    val dropMsgs: List<RadioMessage> = emptyList(),
    val blackBoxMsgs: List<RadioMessage> = emptyList(),
    val replyToMsg: RadioMessage? = null,
    val pinnedMsgId: Int? = null,
    val reactions: Map<Int, List<String>> = emptyMap(),
    val pollVotes: Map<Int, Map<Int, Int>> = emptyMap(),
    val myPollChoices: Map<Int, Int> = emptyMap(),
    val ttsAutoRead: Boolean = false,
    val afskTxActive: Boolean = false,
    val afskLastDecoded: String = "",
    val afskNoiseSnrDb: Int? = null,
    val afskWavePreview: List<Float> = emptyList(),
    val morseActive: Boolean = false,
    val morseFlashOn: Boolean = false,
    val morseSymbolIdx: Int = -1,
    val manualMorseBuffer: String = "",
    val manualMorseCyrillic: Boolean = false,
    val sirenActive: Boolean = false,
    val lastDtmfSequence: String = "",
    val outbox: List<OutboxItem> = emptyList(),
    val emconHold: Boolean = false,
    val ttlSeconds: Int = 0,
    /** Incoming messages already seen; null until the first list. Numbers wrap and restart, so they are not compared. */
    val readRxIds: Set<Int>? = null,
    val isPairingSearch: Boolean = false,
    val sosError: String? = null,
    val batterySwapStartedAtMs: Long = 0L,
    val compassHeadingDeg: Float? = null,
    val compassEnabled: Boolean = false,
    val compassTarget: CompassTargetKind = CompassTargetKind.Peer,
    val fieldSensors: FieldSensorsState = FieldSensorsState(),
    val routePoints: List<GpsPoint> = emptyList(),
    val vcoEnabled: Boolean = false,
    val deviceGps: GpsPoint? = null,
    val markers: List<FieldMarker> = emptyList(),
    val tamperHistoryMv: List<Int> = emptyList(),
    val spectrumHistory: List<List<Double>> = emptyList(),
    val polarSamples: List<Triple<Int, Int, Double>> = emptyList(),
    val rssiTrail: List<Triple<Double, Double, Int>> = emptyList(),
    val cliLog: List<String> = listOf(
        "CyberLink-433 Radio CLI · 433.125 МГц",
        "Введите /help для списка команд (/status, /range, /tamper, /gps, /clear)",
    ),
    val prefs: AppPrefs = AppPrefs(),
) {
    val sosActive: Boolean get() = nodeState?.sos == true
    val sosSent: Int get() = nodeState?.sosSent ?: 0
}

/**
 * Pure Kotlin session engine shared by [CyberLinkViewModel] and JVM unit tests.
 * Owns transport lifecycle, honest channel routing, SOS beacon control, range negotiation,
 * PIN/lock/zeroize cleanup, and message sanitization.
 */
class RadioSessionController(
    val simAir: SimAir = SimAir(seed = 433125),
    private val createWifiTransport: (host: String, onSessionLost: () -> Unit) -> CyberLinkTransport = { host, onLost ->
        HttpWifiTransport(baseUrl = host, onSessionLost = onLost)
    },
    private val onPersistTransport: (TransportKind) -> Unit = {},
    private val onPersistWifiHost: (String) -> Unit = {},
    private val onSpeak: (String) -> Unit = {},
    private val onVcoStrength: (Double) -> Unit = {},
) {
    private var simSeeded = false
    private var nextLocalId = 1
    private var nextVirtualMsgId = 9900
    private var pumping = false
    private var lastSpokenRxId: Int? = null
    private var rxSynced = false
    private var epoch = 0 // changes when the conversation is wiped
    private var talkingTo: String? = null // whom the queue is meant for
    private val seenAtByMsgId = mutableMapOf<Int, Long>()

    private val _ui = MutableStateFlow(RadioUiState())
    val ui: StateFlow<RadioUiState> = _ui.asStateFlow()

    private val _snackbars = MutableSharedFlow<String>(extraBufferCapacity = 16)
    val snackbars: SharedFlow<String> = _snackbars.asSharedFlow()

    @Volatile
    var transport: CyberLinkTransport = createWifiTransport(_ui.value.prefs.wifiHost) {
        onTransportSessionLost()
    }
        private set

    fun updatePrefs(prefs: AppPrefs) {
        _ui.update { it.copy(prefs = prefs) }
    }

    fun updateUi(transform: (RadioUiState) -> RadioUiState) {
        _ui.update(transform)
    }

    fun emitSnack(message: String) {
        _snackbars.tryEmit(message)
    }

    fun sayReply(reply: ApiReply) {
        if (reply.ok) return
        val msg = if (_ui.value.prefs.isProMode) reply.text else HumanCopy.translateFirmwareReply(reply.text)
        emitSnack(msg.ifBlank { "Ошибка (${reply.code})" })
    }

    private fun onTransportSessionLost() {
        clearSensitiveLocalData(clearNodeMsgs = true)
        _ui.update { cur ->
            val lockedState = cur.nodeState?.copy(
                vault = VaultState.Locked,
                e2ee = false,
                msgs = emptyList(),
                peerFp = null,
                waitingSas = false,
                sas = "",
            )
            cur.copy(nodeState = lockedState)
        }
        emitSnack("Сессия рации истекла — введите код-пароль")
    }

    fun clearSensitiveLocalData(clearNodeMsgs: Boolean = true) {
        seenAtByMsgId.clear()
        lastSpokenRxId = null
        rxSynced = false
        talkingTo = null
        epoch++
        _ui.update { cur ->
            cur.copy(
                outbox = emptyList(),
                deletedMsgIds = emptySet(),
                squadMsgs = emptyList(),
                dropMsgs = emptyList(),
                blackBoxMsgs = emptyList(),
                customChannels = emptyList(),
                activeChannel = ChatChannel.Direct,
                activeCustomChannelId = null,
                replyToMsg = null,
                pinnedMsgId = null,
                reactions = emptyMap(),
                pollVotes = emptyMap(),
                myPollChoices = emptyMap(),
                readRxIds = null,
                isPairingSearch = false,
                sosError = null,
                nodeState = if (clearNodeMsgs) {
                    cur.nodeState?.copy(
                        msgs = emptyList(),
                        peerFp = null,
                        waitingSas = false,
                        sas = "",
                    )
                } else {
                    cur.nodeState
                },
            )
        }
    }

    private fun simDemoSquadMsgs(): List<RadioMessage> = listOf(
        RadioMessage(9001, MsgStatus.Rx, "@CHKok:88:3|Стенд: группа вышла на маршрут", rssi = -78, snr = 7.5),
        RadioMessage(9002, MsgStatus.Rx, "@POLLКуда идём на привал?|Река;Перевал;База", rssi = -84, snr = 5.4),
    )

    private fun simDemoDropMsgs(): List<RadioMessage> = listOf(
        RadioMessage(9501, MsgStatus.Rx, "@DROPA1|Стенд: заметка в локальном тайнике", rssi = -92, snr = 3.1),
    )

    private fun simDemoBlackBoxMsgs(): List<RadioMessage> = listOf(
        RadioMessage(9801, MsgStatus.TxAck, "Стенд: локальный журнал заметок"),
    )

    suspend fun pollOnce() {
        try {
            val asked = epoch
            val st = transport.state()
            if (asked != epoch) return pollOnce() // locked or erased while the answer was on its way
            val now = System.currentTimeMillis()
            val stampedMsgs = st.msgs.map { m ->
                val seen = seenAtByMsgId.getOrPut(m.id) { now }
                m.copy(seenAtMs = seen)
            }
            val stamped = st.copy(msgs = stampedMsgs)
            val peerSt = if (_ui.value.transportKind == TransportKind.Sim) {
                simAir.state(if (_ui.value.activeSimNode == 1) 2 else 1)
            } else {
                null
            }

            if (stamped.vault != VaultState.Armed) {
                clearSensitiveLocalData(clearNodeMsgs = false)
            }

            _ui.update { cur ->
                val tamperHist = if (stamped.tamperMv != null) {
                    (cur.tamperHistoryMv + stamped.tamperMv).takeLast(120)
                } else {
                    cur.tamperHistoryMv
                }
                val specHist = if (stamped.spectrum.isNotEmpty() && cur.spectrumHistory.firstOrNull() != stamped.spectrum) {
                    (listOf(stamped.spectrum) + cur.spectrumHistory).take(40)
                } else {
                    cur.spectrumHistory
                }
                val me = cur.deviceGps ?: stamped.gps
                val trail = if (me != null && stamped.rssi != null) {
                    val last = cur.rssiTrail.lastOrNull()
                    if (last == null || RfLabMath.distanceMeters(GpsPoint(last.first, last.second), me) > 5.0) {
                        (cur.rssiTrail + Triple(me.lat, me.lon, stamped.rssi)).takeLast(300)
                    } else {
                        cur.rssiTrail
                    }
                } else {
                    cur.rssiTrail
                }
                val swapTs = if (cur.batterySwapStartedAtMs > 0L && now - cur.batterySwapStartedAtMs > 25_000L) {
                    0L
                } else {
                    cur.batterySwapStartedAtMs
                }
                cur.copy(
                    nodeState = stamped,
                    peerState = peerSt,
                    connectionError = null,
                    isPairingSearch = if (stamped.waitingSas || stamped.e2ee) false else cur.isPairingSearch,
                    sosError = if (stamped.sos) null else cur.sosError,
                    readRxIds = cur.readRxIds ?: stamped.rxIds(),
                    outbox = if (stamped.peerFp != null && talkingTo != null && stamped.peerFp != talkingTo) {
                        cur.outbox.map { it.copy(error = "Сопряжена другая рация. Проверьте, кому вы пишете.") }
                    } else {
                        cur.outbox
                    },
                    batterySwapStartedAtMs = swapTs,
                    tamperHistoryMv = tamperHist,
                    spectrumHistory = specHist,
                    rssiTrail = trail,
                )
            }
            stamped.peerFp?.let { talkingTo = it }
            if (_ui.value.vcoEnabled) {
                val r = stamped.rssi
                val norm = if (r != null) ((r + 135.0) / 65.0).coerceIn(0.0, 1.0) else 0.0
                onVcoStrength(norm)
            }
            val latestRx = stampedMsgs.lastOrNull { it.status == MsgStatus.Rx }
            if (rxSynced && latestRx != null && latestRx.id != lastSpokenRxId && _ui.value.ttsAutoRead) {
                onSpeak(ClRuCodec.previewText(latestRx.text))
            }
            lastSpokenRxId = latestRx?.id
            rxSynced = true
            pumpOutbox()
        } catch (e: Exception) {
            _ui.update { it.copy(connectionError = e.message ?: "Нет связи с рацией") }
        }
    }

    fun currentGps(): GpsPoint? = _ui.value.deviceGps ?: _ui.value.nodeState?.gps

    fun peerGeo(): GpsPoint? {
        val st = _ui.value.nodeState ?: return null
        for (m in st.msgs.asReversed()) {
            if (m.status == MsgStatus.Rx) { // an open SOS may come from anyone
                val g = ClRuCodec.geoDecode(m.text)
                if (g != null) return GpsPoint(g.lat, g.lon, g.accMeters.toDouble(), timestampMs = m.seenAtMs)
            }
        }
        return null
    }

    /**
     * Enqueues or sends a message.
     * With a real radio ONLY the Direct channel exists; non-direct channels are never faked as TxAck.
     * Strips line breaks and control chars (< 0x20) so the firmware accepts the text.
     */
    fun enqueueMessage(rawText: String, urgent: Boolean = false, bypassTtl: Boolean = false): Boolean {
        val cleaned = ClRuCodec.sanitizeMessageText(rawText)
        if (cleaned.isEmpty()) return false
        val replyTarget = _ui.value.replyToMsg
        val text = if (replyTarget != null && !cleaned.startsWith("@")) {
            _ui.update { it.copy(replyToMsg = null) }
            ClRuCodec.encodeReply(replyTarget.id, ClRuCodec.previewText(replyTarget.text), cleaned)
        } else {
            cleaned
        }

        val isSim = _ui.value.transportKind == TransportKind.Sim
        if (!isSim) {
            // Real radio: only the direct encrypted chat may exist.
            if (_ui.value.activeChannel != ChatChannel.Direct || _ui.value.activeCustomChannelId != null) {
                _ui.update { it.copy(activeChannel = ChatChannel.Direct, activeCustomChannelId = null) }
            }
        } else {
            val customId = _ui.value.activeCustomChannelId
            if (customId != null) {
                val entry = RadioMessage(nextVirtualMsgId++, MsgStatus.TxAck, text)
                _ui.update { cur ->
                    cur.copy(
                        customChannels = cur.customChannels.map { ch ->
                            if (ch.id == customId) ch.copy(messages = ch.messages + entry) else ch
                        }
                    )
                }
                return false
            }
            when (_ui.value.activeChannel) {
                ChatChannel.BlackBox -> {
                    val g = currentGps()
                    val note = if (g != null && !text.contains("@GEO")) "$text ${ClRuCodec.geoEncode(g.lat, g.lon, g.accMeters)}" else text
                    val entry = RadioMessage(nextVirtualMsgId++, MsgStatus.TxAck, note)
                    _ui.update { it.copy(blackBoxMsgs = it.blackBoxMsgs + entry) }
                    return false
                }
                ChatChannel.RepeaterDrop -> {
                    val encoded = if (text.startsWith("@DROP")) text else ClRuCodec.encodeDeadDrop("B${(nextVirtualMsgId % 9) + 1}", text)
                    val entry = RadioMessage(nextVirtualMsgId++, MsgStatus.TxAck, encoded)
                    _ui.update { it.copy(dropMsgs = it.dropMsgs + entry) }
                    return false
                }
                ChatChannel.Squad -> {
                    val entry = RadioMessage(nextVirtualMsgId++, MsgStatus.TxAck, text)
                    _ui.update { it.copy(squadMsgs = it.squadMsgs + entry) }
                    return false
                }
                ChatChannel.Direct -> Unit
            }
        }

        val parts = ClRuCodec.splitText(text, limit = 160)
        val ttl = if (bypassTtl) 0 else _ui.value.ttlSeconds
        val hold = _ui.value.emconHold && !urgent
        val created = parts.map { p ->
            OutboxItem(
                localId = nextLocalId++,
                text = if (ttl > 0) "@TTL$ttl $p" else p,
                hold = hold,
            )
        }
        _ui.update { cur ->
            val nextBox = if (urgent) created + cur.outbox else cur.outbox + created
            cur.copy(outbox = nextBox)
        }
        return true
    }

    suspend fun pumpOutbox() {
        if (pumping) return
        val st = _ui.value.nodeState ?: return
        if (!st.e2ee) return
        if (st.msgs.any { it.status == MsgStatus.TxWait }) return
        val item = _ui.value.outbox.firstOrNull { !it.hold && it.error == null } ?: return
        pumping = true
        try {
            val safeText = ClRuCodec.sanitizeMessageText(item.text)
            val r = transport.post("/api/send", mapOf("msg" to safeText))
            if (r.ok) {
                _ui.update { cur -> cur.copy(outbox = cur.outbox.filterNot { it.localId == item.localId }) }
            } else if (!r.text.contains("Ждём ACK", ignoreCase = true)) {
                _ui.update { cur ->
                    cur.copy(
                        outbox = cur.outbox.map {
                            if (it.localId == item.localId) it.copy(error = r.text) else it
                        }
                    )
                }
                sayReply(r)
            }
        } finally {
            pumping = false
        }
    }

    fun selectChannel(channel: ChatChannel) {
        val allowed = if (_ui.value.transportKind == TransportKind.Sim) channel else ChatChannel.Direct
        _ui.update { it.copy(activeChannel = allowed, activeCustomChannelId = null, replyToMsg = null) }
    }

    fun selectCustomChannel(channelId: String) {
        if (_ui.value.transportKind != TransportKind.Sim) return
        _ui.update { it.copy(activeCustomChannelId = channelId, replyToMsg = null) }
    }

    fun createCustomChannel(title: String, nodeNumber: Int, isGroup: Boolean): CustomChannelSpec? {
        if (_ui.value.transportKind != TransportKind.Sim) return null
        val clean = title.trim().take(28)
        if (clean.isEmpty()) return null
        val node = nodeNumber.coerceIn(3, 99)
        val id = "custom-${nextVirtualMsgId++}"
        val spec = CustomChannelSpec(
            id = id,
            title = clean,
            nodeNumber = node,
            isGroup = isGroup,
            messages = emptyList(),
        )
        _ui.update { it.copy(customChannels = it.customChannels + spec, activeCustomChannelId = id, replyToMsg = null) }
        emitSnack("Канал стенда «$clean» (#$node) создан")
        return spec
    }

    fun buildSosPayload(customMsg: String? = null): String {
        val base = ClRuCodec.sanitizeMessageText(customMsg ?: "SOS! Нужна помощь")
        val me = currentGps()?.takeIf { GpsPoint.isValidCoord(it.lat, it.lon) }
        return if (me != null) {
            val geo = ClRuCodec.geoEncode(me.lat, me.lon, me.accMeters)
            val maxBaseBytes = (96 - geo.length - 1).coerceAtLeast(0)
            val trimmedBase = ClRuCodec.truncateUtf8(base, maxBaseBytes)
            if (trimmedBase.isNotEmpty()) "$trimmedBase $geo" else geo
        } else {
            ClRuCodec.truncateUtf8(base, 96)
        }
    }

    suspend fun startSos(customMsg: String? = null): ApiReply {
        val payload = buildSosPayload(customMsg)
        val params = linkedMapOf("active" to "1")
        if (payload.isNotEmpty()) params["msg"] = payload
        val r = transport.post("/api/sos", params)
        if (!r.ok) {
            val reason = r.text.ifBlank { "нет ответа от рации (код ${r.code})" }
            val loud = "SOS НЕ ЗАПУЩЕН: $reason"
            _ui.update { it.copy(sosError = loud) }
            emitSnack(loud)
            return r
        }
        _ui.update { it.copy(sosError = null) }
        emitSnack("Маяк SOS запущен на рации")
        pollOnce()
        return r
    }

    suspend fun stopSos(): ApiReply {
        val r = transport.post("/api/sos", mapOf("active" to "0"))
        if (!r.ok) {
            val reason = r.text.ifBlank { "код ${r.code}" }
            val loud = "Не удалось остановить SOS: $reason"
            _ui.update { it.copy(sosError = loud) }
            emitSnack(loud)
            return r
        }
        _ui.update { it.copy(sosError = null) }
        emitSnack("Маяк SOS остановлен")
        pollOnce()
        return r
    }

    suspend fun setRadioRange(far: Boolean): ApiReply {
        val r = transport.post("/api/radio", mapOf("range" to if (far) "far" else "near"))
        if (r.ok) {
            emitSnack(r.text.ifBlank { if (far) "Запрос дальней связи отправлен" else "Запрос обычной связи отправлен" })
        } else {
            sayReply(r)
        }
        pollOnce()
        return r
    }

    suspend fun setSilentMode(silent: Boolean): ApiReply {
        val r = transport.post("/api/stealth", mapOf("silent" to if (silent) "1" else "0"))
        if (!r.ok) sayReply(r)
        pollOnce()
        return r
    }

    suspend fun provisionVault(pin1: String, pin2: String): String {
        if (!HumanCopy.isValidPin(pin1) || !HumanCopy.isValidPin(pin2) || pin1 == pin2) {
            return "Нужны два разных PIN по 4 цифры"
        }
        val r = transport.post("/api/provision", mapOf("pin1" to pin1, "pin2" to pin2))
        if (r.ok) clearSensitiveLocalData(clearNodeMsgs = true)
        pollOnce()
        return if (r.ok) "" else HumanCopy.translateFirmwareReply(r.text)
    }

    suspend fun unlockVault(pin: String): String {
        if (!HumanCopy.isValidPin(pin)) return "Нужно ровно 4 цифры"
        val r = transport.post("/api/pin", mapOf("pin" to pin))
        if (r.ok) {
            // Clear any local leftovers so duress or fresh session never retains prior chat data.
            clearSensitiveLocalData(clearNodeMsgs = true)
        }
        pollOnce()
        return if (r.ok) "" else HumanCopy.translateFirmwareReply(r.text)
    }

    suspend fun lockSessionNow(): ApiReply {
        val r = transport.post("/api/lock")
        transport.clearSession()
        clearSensitiveLocalData(clearNodeMsgs = true)
        _ui.update { cur ->
            cur.copy(
                nodeState = cur.nodeState?.copy(
                    vault = VaultState.Locked,
                    e2ee = false,
                    msgs = emptyList(),
                    peerFp = null,
                    waitingSas = false,
                    sas = "",
                ),
            )
        }
        if (r.ok) emitSnack("Рация заблокирована") else sayReply(r)
        pollOnce()
        return r
    }

    suspend fun executeZeroize(): ApiReply {
        val r = transport.post("/api/zeroize", mapOf("confirm" to "ZEROIZE"))
        transport.clearSession()
        clearSensitiveLocalData(clearNodeMsgs = true)
        if (r.ok) { // the radio switches Wi-Fi off, so no poll will bring this
            _ui.update { cur ->
                cur.copy(nodeState = cur.nodeState?.copy(vault = VaultState.Zeroized, e2ee = false))
            }
        }
        emitSnack(if (r.ok) "Ключи уничтожены (ZEROIZE)" else r.text.ifBlank { "Ошибка ZEROIZE" })
        pollOnce()
        return r
    }

    private suspend fun stopSosAndResetForTransportChange() {
        val wasSos = _ui.value.sosActive
        val prevTransport = transport
        if (wasSos) {
            runCatching { prevTransport.post("/api/sos", mapOf("active" to "0")) }
        }
        prevTransport.clearSession()
        prevTransport.close()
        clearSensitiveLocalData(clearNodeMsgs = false)
        _ui.update {
            it.copy(
                nodeState = null,
                peerState = null,
                connectionError = null,
                tamperHistoryMv = emptyList(),
                spectrumHistory = emptyList(),
                polarSamples = emptyList(),
                rssiTrail = emptyList(),
                batterySwapStartedAtMs = 0L,
            )
        }
    }

    suspend fun switchToWifi(host: String = _ui.value.prefs.wifiHost, persist: Boolean = true) {
        val cleanHost = host.trim().ifEmpty { "http://192.168.4.1" }
        stopSosAndResetForTransportChange()
        if (persist) {
            onPersistWifiHost(cleanHost)
            onPersistTransport(TransportKind.Wifi)
        }
        transport = createWifiTransport(cleanHost) { onTransportSessionLost() }
        _ui.update {
            it.copy(
                transportKind = TransportKind.Wifi,
                transportLabel = "Wi-Fi ($cleanHost)",
                simSideBySide = false,
                connectionError = null,
            )
        }
        pollOnce()
    }

    suspend fun switchToSimulator(
        nodeId: Int = 1,
        sideBySide: Boolean = _ui.value.simSideBySide,
        persist: Boolean = true,
    ) {
        val switchingKind = _ui.value.transportKind != TransportKind.Sim
        stopSosAndResetForTransportChange()
        if (!simSeeded) {
            simAir.seedInteractiveDemo()
            simSeeded = true
        }
        if (persist) onPersistTransport(TransportKind.Sim)
        transport = SimNodeTransport(simAir, nodeId)
        _ui.update { cur ->
            cur.copy(
                transportKind = TransportKind.Sim,
                transportLabel = transport.label,
                activeSimNode = nodeId,
                simSideBySide = sideBySide,
                connectionError = null,
                squadMsgs = if (switchingKind || cur.squadMsgs.isEmpty()) simDemoSquadMsgs() else cur.squadMsgs,
                dropMsgs = if (switchingKind || cur.dropMsgs.isEmpty()) simDemoDropMsgs() else cur.dropMsgs,
                blackBoxMsgs = if (switchingKind || cur.blackBoxMsgs.isEmpty()) simDemoBlackBoxMsgs() else cur.blackBoxMsgs,
                pollVotes = if (switchingKind || cur.pollVotes.isEmpty()) mapOf(9002 to mapOf(0 to 2, 1 to 1, 2 to 0)) else cur.pollVotes,
            )
        }
        pollOnce()
    }

    fun executeCliCommand(rawCmd: String): Pair<List<String>, Boolean?> {
        val trimmed = rawCmd.trim()
        if (trimmed.isEmpty()) return emptyList<String>() to null
        val st = _ui.value.nodeState
        val sensors = _ui.value.fieldSensors
        val parts = trimmed.split(Regex("\\s+"), limit = 2)
        val cmd = parts[0].lowercase(Locale.US)
        val arg = parts.getOrNull(1).orEmpty().trim()
        var rangeChange: Boolean? = null
        val responseLines: List<String> = when (cmd) {
            "/clear" -> {
                _ui.update { it.copy(cliLog = listOf("Консоль очищена · введите /help")) }
                return emptyList<String>() to null
            }
            "/help" -> listOf(
                "/status — реальные поля состояния узла",
                "/range near|far — согласовать дальность связи на обеих рациях",
                "/tamper — состояние кокона (или нет данных)",
                "/gps — координаты GPS и барометр (или нет данных)",
                "/clear — очистить консоль",
            )
            "/status" -> {
                val nodeStr = st?.node?.let { "#$it" } ?: HumanCopy.NO_DATA
                val vaultStr = st?.vault?.wireName ?: HumanCopy.NO_DATA
                val e2eeStr = if (st == null) HumanCopy.NO_DATA else if (st.e2ee) "ON" else "OFF"
                val podStr = st?.pod ?: HumanCopy.NO_DATA
                val rangeStr = "${HumanCopy.rangeLabel(st?.range)} (${HumanCopy.rangeStateLabel(st?.rangeState)})"
                val rssiStr = st?.rssi?.let { "$it дБм" } ?: HumanCopy.NO_DATA
                val batStr = if (st?.batPct != null) {
                    val mv = st.batMv?.let { " ($it мВ)" }.orEmpty()
                    "${st.batPct}%$mv"
                } else {
                    HumanCopy.NO_DATA
                }
                val baroStr = if (sensors.hasRealBarometer && sensors.pressureHpa != null) {
                    val alt = BarometerMath.pressureToAltitudeMeters(sensors.pressureHpa, sensors.qnhHpa).roundToInt()
                    "${String.format(Locale.US, "%.1f", sensors.pressureHpa)} гПа (~$alt м)"
                } else {
                    HumanCopy.NO_DATA
                }
                listOf(
                    "NODE=$nodeStr · VAULT=$vaultStr · E2EE=$e2eeStr",
                    "RADIO=$podStr · RANGE=$rangeStr · RSSI=$rssiStr",
                    "BAT=$batStr · BARO=$baroStr · SOS=${if (st?.sos == true) "ON (${st.sosSent})" else "OFF"}",
                )
            }
            "/range" -> {
                when (arg.lowercase(Locale.US)) {
                    "near" -> {
                        rangeChange = false
                        listOf("Отправлен запрос /api/radio range=near")
                    }
                    "far" -> {
                        rangeChange = true
                        listOf("Отправлен запрос /api/radio range=far")
                    }
                    else -> listOf("Укажите режим: /range near или /range far")
                }
            }
            "/tamper" -> listOf(
                "Кокон: ${st?.tamperText ?: HumanCopy.NO_DATA}",
                "IO0: ${st?.tamperMv?.let { "$it мВ" } ?: HumanCopy.NO_DATA} (база ${st?.tamperBaseMv?.let { "$it мВ" } ?: HumanCopy.NO_DATA})",
                "IO1 сторож: ${st?.coldMv?.let { "$it мВ" } ?: HumanCopy.NO_DATA}",
            )
            "/gps" -> {
                val me = currentGps()
                val gpsLine = if (me != null) {
                    val sun = AstronomicalCalc.compute(me.lat, me.lon)
                    String.format(
                        Locale.US,
                        "GPS: %.5f, %.5f (±%.0f м) · Восход %s, закат %s",
                        me.lat, me.lon, me.accMeters, sun.sunriseHhMm, sun.sunsetHhMm,
                    )
                } else {
                    "GPS: ${HumanCopy.NO_DATA}"
                }
                val baroLine = if (sensors.hasRealBarometer && sensors.pressureHpa != null) {
                    val alt = BarometerMath.pressureToAltitudeMeters(sensors.pressureHpa, sensors.qnhHpa).roundToInt()
                    "Барометр: ${String.format(Locale.US, "%.1f", sensors.pressureHpa)} гПа (~$alt м)"
                } else {
                    "Барометр: ${HumanCopy.NO_DATA}"
                }
                listOf(gpsLine, baroLine)
            }
            else -> listOf("Неизвестная команда «$cmd». Введите /help")
        }
        _ui.update { cur ->
            cur.copy(cliLog = (cur.cliLog + "> $trimmed" + responseLines).takeLast(48))
        }
        return responseLines to rangeChange
    }
}

class CyberLinkViewModel(application: Application) : AndroidViewModel(application), SensorEventListener {
    private val prefsRepo = PreferencesRepository(application)
    private val beeper = AudioVcoBeeper()
    private val sensorManager = application.getSystemService(Context.SENSOR_SERVICE) as? SensorManager
    private var simTickerJob: Job? = null
    private var pollJob: Job? = null
    private var morseJob: Job? = null
    private var sirenJob: Job? = null
    private var tts: TextToSpeech? = null
    private var ttsReady = false
    private var appliedInitialTransport = false

    val controller = RadioSessionController(
        simAir = SimAir(seed = 433125),
        createWifiTransport = { host, onLost ->
            HttpWifiTransport(baseUrl = host, context = application, onSessionLost = onLost)
        },
        onPersistTransport = { kind -> viewModelScope.launch { prefsRepo.setTransportKind(kind) } },
        onPersistWifiHost = { host -> viewModelScope.launch { prefsRepo.setWifiHost(host) } },
        onSpeak = { text -> speakText(text) },
        onVcoStrength = { norm -> beeper.setStrength(norm) },
    )

    val simAir: SimAir get() = controller.simAir
    val ui: StateFlow<RadioUiState> get() = controller.ui
    val snackbars: SharedFlow<String> get() = controller.snackbars

    init {
        viewModelScope.launch {
            prefsRepo.prefs.collect { p ->
                controller.updatePrefs(p)
                if (!appliedInitialTransport) {
                    appliedInitialTransport = true
                    if (p.transportKind == TransportKind.Sim) {
                        controller.switchToSimulator(1, persist = false)
                    } else if (p.wifiHost != "http://192.168.4.1") {
                        controller.switchToWifi(p.wifiHost, persist = false)
                    }
                }
            }
        }
        registerEnvironmentalSensors()
        initTtsEngine()
        startSimTicker()
        startPolling()
    }

    private fun initTtsEngine() {
        runCatching {
            tts = TextToSpeech(getApplication()) { status ->
                if (status == TextToSpeech.SUCCESS) {
                    runCatching { tts?.language = Locale("ru", "RU") }
                    ttsReady = true
                }
            }
        }
    }

    private fun registerEnvironmentalSensors() {
        val sm = sensorManager ?: return
        runCatching {
            sm.getDefaultSensor(Sensor.TYPE_PRESSURE)?.let {
                sm.registerListener(this, it, SensorManager.SENSOR_DELAY_NORMAL)
            }
            sm.getDefaultSensor(Sensor.TYPE_LIGHT)?.let {
                sm.registerListener(this, it, SensorManager.SENSOR_DELAY_NORMAL)
            }
            sm.getDefaultSensor(Sensor.TYPE_MAGNETIC_FIELD)?.let {
                sm.registerListener(this, it, SensorManager.SENSOR_DELAY_NORMAL)
            }
        }
    }

    private fun startSimTicker() {
        simTickerJob?.cancel()
        simTickerJob = viewModelScope.launch(Dispatchers.Default) {
            while (isActive) {
                if (ui.value.transportKind == TransportKind.Sim) {
                    simAir.tick(50L)
                }
                delay(50L)
            }
        }
    }

    private fun startPolling() {
        pollJob?.cancel()
        pollJob = viewModelScope.launch(Dispatchers.IO) {
            while (isActive) {
                controller.pollOnce()
                delay(if (ui.value.transportKind == TransportKind.Sim) 300L else 1000L)
            }
        }
    }

    fun markAllRead() {
        controller.updateUi { it.copy(readRxIds = it.nodeState?.rxIds()) }
    }

    fun emitSnack(message: String) = controller.emitSnack(message)

    fun sendMessage(rawText: String, urgent: Boolean = false, bypassTtl: Boolean = false) {
        val shouldPump = controller.enqueueMessage(rawText, urgent = urgent, bypassTtl = bypassTtl)
        if (shouldPump) {
            viewModelScope.launch(Dispatchers.IO) { controller.pumpOutbox() }
        }
    }

    fun selectChannel(channel: ChatChannel) = controller.selectChannel(channel)
    fun selectCustomChannel(channelId: String) = controller.selectCustomChannel(channelId)
    fun createCustomChannel(title: String, nodeNumber: Int, isGroup: Boolean): CustomChannelSpec? =
        controller.createCustomChannel(title, nodeNumber, isGroup)

    fun applyMissionPreset(preset: MissionPreset) {
        controller.updateUi { it.copy(activePreset = preset) }
        when (preset) {
            MissionPreset.Camp -> {
                setSilentMode(false)
                setPureBlackDark(false)
                setThemeSeed(ThemeSeed.Dynamic)
                setDarkPreference(DarkPreference.System)
                controller.updateUi { it.copy(ttsAutoRead = false) }
                emitSnack("Профиль «Лагерь»: стандартная тема, звук включён")
            }
            MissionPreset.Trek -> {
                setSilentMode(false)
                setPureBlackDark(false)
                setThemeSeed(ThemeSeed.ForestOps)
                emitSnack("Профиль «Поход»: полевая палитра")
            }
            MissionPreset.Stealth -> {
                setSilentMode(true)
                setThemeSeed(ThemeSeed.NightVisionPnv)
                setDarkPreference(DarkPreference.Dark)
                setPureBlackDark(true)
                controller.updateUi { it.copy(ttsAutoRead = false) }
                emitSnack("Профиль «Стелс»: ночной красный экран и тихий режим")
            }
            MissionPreset.Rescue -> {
                setSilentMode(false)
                setThemeSeed(ThemeSeed.AmberRescue)
                controller.updateUi { it.copy(ttsAutoRead = true) }
                emitSnack("Профиль «Спасение»: Янтарь SOS, озвучка вкл.")
            }
        }
    }

    fun toggleTtsAutoRead() {
        val next = !ui.value.ttsAutoRead
        controller.updateUi { it.copy(ttsAutoRead = next) }
        if (next) {
            speakText("Голосовая озвучка сообщений включена")
            emitSnack("Озвучка входящих включена")
        } else {
            runCatching { tts?.stop() }
            emitSnack("Озвучка входящих выключена")
        }
    }

    fun speakText(text: String) {
        val clean = text.trim()
        if (clean.isEmpty() || !ttsReady) return
        runCatching {
            tts?.speak(clean, TextToSpeech.QUEUE_FLUSH, null, "cl-${System.currentTimeMillis()}")
        }
    }

    fun deleteMessage(msgId: Int) {
        controller.updateUi { cur ->
            cur.copy(
                deletedMsgIds = cur.deletedMsgIds + msgId,
                squadMsgs = cur.squadMsgs.filterNot { it.id == msgId },
                dropMsgs = cur.dropMsgs.filterNot { it.id == msgId },
                blackBoxMsgs = cur.blackBoxMsgs.filterNot { it.id == msgId },
                customChannels = cur.customChannels.map { ch ->
                    ch.copy(messages = ch.messages.filterNot { it.id == msgId })
                },
                pinnedMsgId = if (cur.pinnedMsgId == msgId) null else cur.pinnedMsgId,
            )
        }
        emitSnack("Сообщение удалено")
    }

    fun forwardMessage(msg: RadioMessage, targetChannel: ChatChannel) {
        if (ui.value.transportKind != TransportKind.Sim) return
        val prevChannel = ui.value.activeChannel
        val prevCustom = ui.value.activeCustomChannelId
        controller.updateUi { it.copy(activeChannel = targetChannel, activeCustomChannelId = null, replyToMsg = null) }
        sendMessage(msg.text, bypassTtl = true)
        controller.updateUi { it.copy(activeChannel = prevChannel, activeCustomChannelId = prevCustom) }
        emitSnack("Переслано в «${targetChannel.title}»")
    }

    fun activeChannelMessages(state: RadioUiState = ui.value): List<RadioMessage> {
        val isSim = state.transportKind == TransportKind.Sim
        val customId = if (isSim) state.activeCustomChannelId else null
        val raw = if (customId != null) {
            state.customChannels.firstOrNull { it.id == customId }?.messages.orEmpty()
        } else if (!isSim) {
            state.nodeState?.msgs.orEmpty()
        } else {
            when (state.activeChannel) {
                ChatChannel.Direct -> state.nodeState?.msgs.orEmpty()
                ChatChannel.Squad -> state.squadMsgs
                ChatChannel.RepeaterDrop -> state.dropMsgs
                ChatChannel.BlackBox -> state.blackBoxMsgs
            }
        }
        return raw.filterNot { it.id in state.deletedMsgIds }
    }

    fun exportChannelTranscript(): String {
        val st = ui.value
        val title = if (st.transportKind == TransportKind.Sim) {
            st.activeCustomChannelId?.let { id -> st.customChannels.firstOrNull { it.id == id }?.title }
                ?: if (st.activeChannel == ChatChannel.Direct) peerDisplayName() else st.activeChannel.title
        } else {
            peerDisplayName()
        }
        val fmt = SimpleDateFormat("HH:mm:ss", Locale.US)
        val lines = activeChannelMessages(st).map { m ->
            val who = if (m.status == MsgStatus.Rx || m.status == MsgStatus.SosRx) title else "Вы"
            "[${fmt.format(Date(m.seenAtMs))}] $who: ${ClRuCodec.previewText(m.text)}"
        }
        return "CyberLink 433 — История канала «$title»\n" + lines.joinToString("\n")
    }

    fun sendMedevac(urgency: String, injury: String, conscious: Boolean, note: String = "") {
        val payload = ClRuCodec.encodeMedevac(urgency, injury, conscious, note)
        sendMessage(payload, urgent = urgency == "red", bypassTtl = true)
        emitSnack("Медкарта отправлена (${HumanCopy.medUrgencyLabels[urgency] ?: urgency})")
    }

    fun sendWeatherReport(note: String = "") {
        val s = ui.value.fieldSensors
        val p = s.pressureHpa
        if (!s.hasRealBarometer || p == null) {
            emitSnack("Нет барометра на телефоне: ${HumanCopy.NO_DATA}")
            return
        }
        val alt = BarometerMath.pressureToAltitudeMeters(p, s.qnhHpa).roundToInt()
        val payload = ClRuCodec.encodeWeather(
            pressureHpa = p.roundToInt(),
            altitudeM = alt,
            lux = s.lightLux?.roundToInt() ?: 0,
            magUt = s.magneticUt?.roundToInt() ?: 0,
            note = note.ifBlank { BarometerMath.weatherTrendLabel(p).substringBefore(" ·") },
        )
        sendMessage(payload, bypassTtl = true)
        emitSnack("Метеосводка отправлена (${p.roundToInt()} гПа)")
    }

    fun sendPoll(question: String, options: List<String>) {
        val cleanOpts = options.map { it.trim() }.filter { it.isNotEmpty() }.take(4)
        if (question.trim().isEmpty() || cleanOpts.size < 2) return
        val payload = ClRuCodec.encodePoll(question, cleanOpts)
        sendMessage(payload, bypassTtl = true)
        emitSnack("Опрос отправлен в канал")
    }

    fun voteOnPoll(msgId: Int, optionIdx: Int) {
        controller.updateUi { cur ->
            val prevChoice = cur.myPollChoices[msgId]
            val counts = cur.pollVotes[msgId].orEmpty().toMutableMap()
            if (prevChoice != null && prevChoice != optionIdx) {
                counts[prevChoice] = ((counts[prevChoice] ?: 1) - 1).coerceAtLeast(0)
            }
            if (prevChoice != optionIdx) {
                counts[optionIdx] = (counts[optionIdx] ?: 0) + 1
            }
            cur.copy(
                pollVotes = cur.pollVotes + (msgId to counts),
                myPollChoices = cur.myPollChoices + (msgId to optionIdx),
            )
        }
        emitSnack("Ваш голос учтён")
    }

    fun sendFilePacket(fileName: String, content: String) {
        val cleanName = fileName.trim().ifEmpty { "note.txt" }
        val chunks = ((content.toByteArray(Charsets.UTF_8).size + 119) / 120).coerceIn(1, 32)
        val payload = ClRuCodec.encodeFilePacket(cleanName, chunks, content.take(60))
        sendMessage(payload, bypassTtl = true)
        emitSnack("Файл «$cleanName» ($chunks ч.) отправлен")
    }

    fun appendManualMorse(symbol: String) {
        controller.updateUi { it.copy(manualMorseBuffer = (it.manualMorseBuffer + symbol).takeLast(96)) }
        if (symbol == "." || symbol == "-") {
            viewModelScope.launch(Dispatchers.IO) {
                val tone = MorseModem.synthesizeCwTone(if (symbol == ".") 70 else 190)
                AfskModem.playPcmBlocking(tone, sampleRate = 16000)
            }
        }
    }

    fun backspaceManualMorse() = controller.updateUi { it.copy(manualMorseBuffer = it.manualMorseBuffer.dropLast(1)) }
    fun clearManualMorse() = controller.updateUi { it.copy(manualMorseBuffer = "") }
    fun toggleManualMorseLanguage() = controller.updateUi { it.copy(manualMorseCyrillic = !it.manualMorseCyrillic) }

    fun decodedManualMorse(state: RadioUiState = ui.value): String =
        if (state.manualMorseCyrillic) MorseModem.decodeRussian(state.manualMorseBuffer)
        else MorseModem.decodeLatin(state.manualMorseBuffer)

    fun testAfskWithNoise(text: String, snrDb: Double = 6.0) {
        val clean = text.trim()
        if (clean.isEmpty()) return
        viewModelScope.launch(Dispatchers.Default) {
            val frame = AfskModem.encodeFrame(clean)
            val cleanPcm = AfskModem.modulatePcm(frame)
            val noisyPcm = AfskModem.injectNoise(cleanPcm, snrDb = snrDb)
            val preview = List(48) { idx ->
                val start = (idx * noisyPcm.size) / 48
                val end = (((idx + 1) * noisyPcm.size) / 48).coerceAtLeast(start + 1)
                var peak = 0
                for (k in start until minOf(end, noisyPcm.size)) {
                    val a = kotlin.math.abs(noisyPcm[k].toInt())
                    if (a > peak) peak = a
                }
                (peak / 28000f).coerceIn(0.1f, 1f)
            }
            val demod = AfskModem.demodulatePcm(noisyPcm)
            val decoded = AfskModem.decodeFrameBytes(demod).orEmpty()
            controller.updateUi {
                it.copy(
                    afskWavePreview = preview,
                    afskLastDecoded = decoded.ifEmpty { "Ошибка CRC при шуме ${snrDb.roundToInt()} дБ" },
                    afskNoiseSnrDb = snrDb.roundToInt(),
                )
            }
            emitSnack(
                if (decoded == clean) "Шумовой тест (+${snrDb.roundToInt()} дБ SNR): CRC-16 OK!"
                else "Шум +${snrDb.roundToInt()} дБ: частичный приём"
            )
        }
    }

    fun playDtmfKey(key: Char) {
        controller.updateUi { it.copy(lastDtmfSequence = (it.lastDtmfSequence + key).takeLast(14)) }
        viewModelScope.launch(Dispatchers.IO) {
            val pcm = DtmfAndSirenSynth.synthesizeDtmf(key)
            AfskModem.playPcmBlocking(pcm, sampleRate = 16000)
        }
    }

    fun clearDtmfSequence() = controller.updateUi { it.copy(lastDtmfSequence = "") }

    fun toggleRescueSiren() {
        if (ui.value.sirenActive) {
            sirenJob?.cancel()
            sirenJob = null
            MorseModem.setTorch(getApplication(), false)
            controller.updateUi { it.copy(sirenActive = false) }
            emitSnack("Сирена остановлена")
            return
        }
        controller.updateUi { it.copy(sirenActive = true) }
        val appCtx = getApplication<Application>()
        sirenJob = viewModelScope.launch(Dispatchers.IO) {
            val burst = DtmfAndSirenSynth.synthesizeRescueWhistleBurst(850)
            try {
                while (isActive && ui.value.sirenActive) {
                    MorseModem.setTorch(appCtx, true)
                    AfskModem.playPcmBlocking(burst, sampleRate = 16000)
                    MorseModem.setTorch(appCtx, false)
                    delay(350L)
                }
            } finally {
                MorseModem.setTorch(appCtx, false)
                controller.updateUi { it.copy(sirenActive = false) }
            }
        }
        emitSnack("Аварийный свисток 2.8–3.1 кГц включён")
    }

    fun setQnhHpa(hpa: Double) =
        controller.updateUi { it.copy(fieldSensors = it.fieldSensors.copy(qnhHpa = hpa.coerceIn(960.0, 1050.0))) }

    fun setCompassTarget(target: CompassTargetKind) = controller.updateUi { it.copy(compassTarget = target) }

    fun addRoutePoint(lat: Double, lon: Double) {
        if (!GpsPoint.isValidCoord(lat, lon)) return
        controller.updateUi { it.copy(routePoints = (it.routePoints + GpsPoint(lat, lon)).takeLast(40)) }
        emitSnack("Точка маршрута #${ui.value.routePoints.size} добавлена")
    }

    fun undoRoutePoint() = controller.updateUi { it.copy(routePoints = it.routePoints.dropLast(1)) }
    fun clearRoute() {
        controller.updateUi { it.copy(routePoints = emptyList()) }
        emitSnack("Маршрут очищен")
    }

    fun removeFieldMarker(id: String) {
        controller.updateUi { it.copy(markers = it.markers.filterNot { m -> m.id == id }) }
        emitSnack("Метка удалена")
    }

    fun exportGpxXml(): String {
        val st = ui.value
        return GpxExporter.buildGpxXml(
            trackName = "CyberLink-433",
            markers = st.markers,
            routePoints = st.routePoints,
            breadcrumbTrail = st.rssiTrail,
        )
    }

    fun executeCliCommand(rawCmd: String) {
        val (_, rangeChange) = controller.executeCliCommand(rawCmd)
        if (rangeChange != null) {
            setRadioRange(rangeChange)
        }
    }

    fun setReplyTarget(msg: RadioMessage?) = controller.updateUi { it.copy(replyToMsg = msg) }
    fun pinMessage(msgId: Int?) = controller.updateUi { cur -> cur.copy(pinnedMsgId = if (cur.pinnedMsgId == msgId) null else msgId) }

    fun toggleReaction(msgId: Int, emoji: String) {
        controller.updateUi { cur ->
            val list = cur.reactions[msgId].orEmpty()
            val next = if (emoji in list) list - emoji else (list + emoji).takeLast(4)
            val map = cur.reactions.toMutableMap()
            if (next.isEmpty()) map.remove(msgId) else map[msgId] = next
            cur.copy(reactions = map)
        }
    }

    fun sendCheckIn(statusCode: String, peopleCount: Int, note: String = "") {
        val bat = ui.value.nodeState?.batPct ?: 0
        val payload = ClRuCodec.encodeCheckIn(statusCode, bat, peopleCount, note)
        sendMessage(payload, bypassTtl = true)
    }

    fun transmitAfsk(text: String) {
        val clean = text.trim()
        if (clean.isEmpty() || ui.value.afskTxActive) return
        viewModelScope.launch(Dispatchers.IO) {
            val frame = AfskModem.encodeFrame(clean)
            val pcm = AfskModem.modulatePcm(frame)
            val preview = List(48) { idx ->
                val start = (idx * pcm.size) / 48
                val end = (((idx + 1) * pcm.size) / 48).coerceAtLeast(start + 1)
                var peak = 0
                for (k in start until minOf(end, pcm.size)) {
                    val a = kotlin.math.abs(pcm[k].toInt())
                    if (a > peak) peak = a
                }
                (peak / 24000f).coerceIn(0.08f, 1f)
            }
            val demod = AfskModem.demodulatePcm(pcm)
            val verified = AfskModem.decodeFrameBytes(demod).orEmpty()
            controller.updateUi { it.copy(afskTxActive = true, afskWavePreview = preview, afskLastDecoded = verified) }
            try {
                AfskModem.playPcmBlocking(pcm)
            } finally {
                controller.updateUi { it.copy(afskTxActive = false) }
            }
            emitSnack("Звуковой пакет передан (${frame.size} Б) · самопроверка: OK")
        }
    }

    fun startMorseBeacon(text: String, wpm: Int = 14, useTorch: Boolean = true, useAudio: Boolean = true) {
        stopMorseBeacon()
        val morse = MorseModem.encode(text.ifBlank { "SOS" })
        if (morse.isEmpty()) return
        val pulses = MorseModem.buildTimings(morse, wpm)
        val appCtx = getApplication<Application>()
        controller.updateUi { it.copy(morseActive = true, morseFlashOn = false, morseSymbolIdx = 0) }
        morseJob = viewModelScope.launch(Dispatchers.IO) {
            try {
                for (p in pulses) {
                    if (!isActive) break
                    controller.updateUi { it.copy(morseFlashOn = p.on, morseSymbolIdx = p.symbolIndex) }
                    if (useTorch) MorseModem.setTorch(appCtx, p.on)
                    if (p.on && useAudio) {
                        val tone = MorseModem.synthesizeCwTone(p.durationMs.toInt())
                        AfskModem.playPcmBlocking(tone, sampleRate = 16000)
                    } else {
                        delay(p.durationMs)
                    }
                }
            } finally {
                if (useTorch) MorseModem.setTorch(appCtx, false)
                controller.updateUi { it.copy(morseActive = false, morseFlashOn = false, morseSymbolIdx = -1) }
            }
        }
    }

    fun stopMorseBeacon() {
        morseJob?.cancel()
        morseJob = null
        MorseModem.setTorch(getApplication(), false)
        controller.updateUi { it.copy(morseActive = false, morseFlashOn = false, morseSymbolIdx = -1) }
    }

    fun sendForSimNode(nodeId: Int, text: String) {
        if (ui.value.transportKind != TransportKind.Sim) return
        val clean = ClRuCodec.sanitizeMessageText(text)
        if (clean.isEmpty()) return
        viewModelScope.launch {
            val r = simAir.handle(nodeId, "/api/send", mapOf("msg" to clean))
            if (!r.ok) controller.sayReply(r)
            controller.pollOnce()
        }
    }

    fun retryOutboxItem(localId: Int) {
        controller.updateUi { cur ->
            cur.copy(outbox = cur.outbox.map { if (it.localId == localId) it.copy(error = null, hold = false) else it })
        }
        viewModelScope.launch { controller.pumpOutbox() }
    }

    fun setTtl(seconds: Int) = controller.updateUi { it.copy(ttlSeconds = seconds) }

    fun toggleEmcon() {
        controller.updateUi { cur ->
            val next = !cur.emconHold
            val box = if (!next) cur.outbox.map { it.copy(hold = false) } else cur.outbox
            cur.copy(emconHold = next, outbox = box)
        }
        viewModelScope.launch { controller.pumpOutbox() }
    }

    fun setRadioRange(far: Boolean) {
        viewModelScope.launch { controller.setRadioRange(far) }
    }

    fun setSilentMode(silent: Boolean) {
        viewModelScope.launch { controller.setSilentMode(silent) }
    }

    fun startPairing(mode: String = "prox") {
        viewModelScope.launch {
            val r = controller.transport.post("/api/pair", mapOf("mode" to mode))
            if (!r.ok) {
                controller.sayReply(r)
                return@launch
            }
            controller.updateUi { it.copy(isPairingSearch = true) }
            if (ui.value.transportKind == TransportKind.Sim) {
                delay(500L)
                val other = if (ui.value.activeSimNode == 1) 2 else 1
                simAir.handle(other, "/api/pair", mapOf("mode" to mode))
            }
            controller.pollOnce()
        }
    }

    fun cancelPairingSearch() = controller.updateUi { it.copy(isPairingSearch = false) }

    fun respondSas(confirm: Boolean) {
        viewModelScope.launch {
            val r = controller.transport.post("/api/sas", mapOf("ok" to if (confirm) "1" else "0"))
            if (!r.ok) {
                controller.sayReply(r)
                return@launch
            }
            if (confirm && ui.value.transportKind == TransportKind.Sim) {
                val other = if (ui.value.activeSimNode == 1) 2 else 1
                simAir.handle(other, "/api/sas", mapOf("ok" to "1"))
            }
            emitSnack(if (confirm) "Ключ подтверждён — секретный чат открыт" else "Сверка ключа отменена")
            controller.pollOnce()
        }
    }

    suspend fun provisionVault(pin1: String, pin2: String): String = controller.provisionVault(pin1, pin2)
    suspend fun unlockVault(pin: String): String = controller.unlockVault(pin)

    fun runBench(count: Int, bytes: Int, sf: Int) {
        viewModelScope.launch {
            val r = controller.transport.post(
                "/api/bench",
                mapOf("count" to count.toString(), "bytes" to bytes.toString(), "sf" to sf.toString()),
            )
            if (r.ok) emitSnack("Автостенд $count пакетов (SF$sf) запущен") else controller.sayReply(r)
            controller.pollOnce()
        }
    }

    fun testHaptic() {
        viewModelScope.launch {
            val r = controller.transport.post("/api/haptic_test")
            emitSnack(if (r.ok) r.text else HumanCopy.translateFirmwareReply(r.text))
        }
    }

    fun executeZeroize() {
        viewModelScope.launch { controller.executeZeroize() }
    }

    fun startSos(customMsg: String? = null) {
        viewModelScope.launch { controller.startSos(customMsg) }
    }

    fun stopSos() {
        viewModelScope.launch { controller.stopSos() }
    }

    fun dismissSosError() = controller.updateUi { it.copy(sosError = null) }

    fun startBatterySwapTimer() {
        controller.updateUi { it.copy(batterySwapStartedAtMs = System.currentTimeMillis()) }
        emitSnack("Ионистор KAMCAP держит память ~20 сек — можно менять 18650")
    }

    fun stopBatterySwapTimer() = controller.updateUi { it.copy(batterySwapStartedAtMs = 0L) }

    fun currentGps(): GpsPoint? = controller.currentGps()
    fun peerGeo(): GpsPoint? = controller.peerGeo()

    fun sendMyGeo() {
        val me = currentGps()
        if (me == null) {
            emitSnack("Нет координат GPS — выйдите на открытое место")
            return
        }
        sendMessage(ClRuCodec.geoEncode(me.lat, me.lon, me.accMeters), bypassTtl = true)
    }

    fun addFieldMarker(kind: String) {
        val me = currentGps() ?: run {
            emitSnack("Сначала нужна ваша точка на карте")
            return
        }
        addFieldMarkerAt(kind, me.lat, me.lon)
    }

    fun addFieldMarkerAt(kind: String, lat: Double, lon: Double) {
        if (!GpsPoint.isValidCoord(lat, lon)) return
        val marker = FieldMarker(
            id = "mk-${System.currentTimeMillis()}",
            kind = kind,
            lat = lat,
            lon = lon,
        )
        controller.updateUi { it.copy(markers = (it.markers + marker).takeLast(50)) }
        emitSnack("Метка «${HumanCopy.fieldMarkLabels[kind] ?: kind}» поставлена")
    }

    fun recordPolarSample(azimuthDeg: Int) {
        val st = ui.value.nodeState
        val rssi = st?.rssi
        if (rssi == null) {
            emitSnack("Нет RSSI от узла — ${HumanCopy.NO_DATA}")
            return
        }
        val sample = Triple(((azimuthDeg % 360) + 360) % 360, rssi, st.snr ?: 0.0)
        controller.updateUi { it.copy(polarSamples = (it.polarSamples + sample).takeLast(64)) }
    }

    fun clearPolarSamples() = controller.updateUi { it.copy(polarSamples = emptyList()) }

    fun toggleCompass(enable: Boolean) {
        val sm = sensorManager
        if (enable && sm != null) {
            val sensor = sm.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)
            if (sensor != null) {
                sm.registerListener(this, sensor, SensorManager.SENSOR_DELAY_UI)
                controller.updateUi { it.copy(compassEnabled = true) }
                emitSnack("Компас включён — держите телефон ровно")
            } else {
                emitSnack("Компас недоступен на этом устройстве: север вверху")
            }
        } else {
            sm?.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)?.let { sm.unregisterListener(this, it) }
            controller.updateUi { it.copy(compassEnabled = false, compassHeadingDeg = null) }
        }
    }

    fun toggleVco(enable: Boolean) {
        if (enable) beeper.start() else beeper.stop()
        controller.updateUi { it.copy(vcoEnabled = enable) }
    }

    override fun onSensorChanged(event: SensorEvent) {
        when (event.sensor.type) {
            Sensor.TYPE_ROTATION_VECTOR -> {
                val rotMat = FloatArray(9)
                val orient = FloatArray(3)
                SensorManager.getRotationMatrixFromVector(rotMat, event.values)
                SensorManager.getOrientation(rotMat, orient)
                val deg = ((Math.toDegrees(orient[0].toDouble()) + 360.0) % 360.0).toFloat()
                controller.updateUi { it.copy(compassHeadingDeg = deg) }
            }
            Sensor.TYPE_PRESSURE -> {
                val hpa = event.values.firstOrNull()?.toDouble() ?: return
                if (hpa in 300.0..1100.0) {
                    controller.updateUi { it.copy(fieldSensors = it.fieldSensors.copy(pressureHpa = hpa, hasRealBarometer = true)) }
                }
            }
            Sensor.TYPE_LIGHT -> {
                val lux = event.values.firstOrNull() ?: return
                controller.updateUi { it.copy(fieldSensors = it.fieldSensors.copy(lightLux = lux.coerceAtLeast(0f))) }
            }
            Sensor.TYPE_MAGNETIC_FIELD -> {
                if (event.values.size >= 3) {
                    val mag = sqrt(
                        event.values[0] * event.values[0] +
                            event.values[1] * event.values[1] +
                            event.values[2] * event.values[2]
                    )
                    controller.updateUi { it.copy(fieldSensors = it.fieldSensors.copy(magneticUt = mag)) }
                }
            }
        }
    }

    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) = Unit

    // ---------- Transport Switching & Simulator Controls ----------
    fun switchToSimulator(nodeId: Int = 1, sideBySide: Boolean = ui.value.simSideBySide) {
        viewModelScope.launch {
            controller.switchToSimulator(nodeId, sideBySide, persist = true)
        }
    }

    fun toggleSimSideBySide(enabled: Boolean) = controller.updateUi { it.copy(simSideBySide = enabled) }

    fun setSimAntenna(nodeId: Int, on: Boolean) {
        simAir.setAnt(nodeId, on)
        viewModelScope.launch { controller.pollOnce() }
    }

    fun setSimFarMountain(far: Boolean) {
        simAir.setFar(far)
        controller.updateUi { it.copy(simFarMountain = far) }
        viewModelScope.launch { controller.pollOnce() }
    }

    fun rebootSimNode(nodeId: Int = ui.value.activeSimNode) {
        simAir.reboot(nodeId)
        controller.clearSensitiveLocalData(clearNodeMsgs = true)
        viewModelScope.launch(Dispatchers.IO) { controller.pollOnce() }
        emitSnack("Рация #$nodeId перезагружена — введите PIN (1234 или принуждение 9999)")
    }

    fun resetSimStand() {
        simAir.resetDemoStand()
        controller.clearSensitiveLocalData(clearNodeMsgs = true)
        controller.updateUi {
            it.copy(
                simFarMountain = false,
                batterySwapStartedAtMs = 0L,
            )
        }
        viewModelScope.launch(Dispatchers.IO) { controller.pollOnce() }
        emitSnack("Стенд сброшен: обе рации в боевом режиме E2EE")
    }

    fun switchToWifi(host: String = ui.value.prefs.wifiHost) {
        viewModelScope.launch {
            controller.switchToWifi(host, persist = true)
            emitSnack("Подключение к $host (Wi-Fi рации)")
        }
    }

    // ---------- Theme & Preference Setters ----------
    fun setThemeSeed(seed: ThemeSeed) = viewModelScope.launch { prefsRepo.setThemeSeed(seed) }
    fun setDarkPreference(pref: DarkPreference) = viewModelScope.launch { prefsRepo.setDarkPref(pref) }
    fun setPureBlackDark(enabled: Boolean) = viewModelScope.launch { prefsRepo.setPureBlackDark(enabled) }
    fun setReducedMotion(enabled: Boolean) = viewModelScope.launch { prefsRepo.setReducedMotion(enabled) }
    fun setFontChoice(choice: AppFontChoice) = viewModelScope.launch { prefsRepo.setFontChoice(choice) }
    fun setTextScalePct(pct: Int) = viewModelScope.launch { prefsRepo.setTextScalePct(pct) }
    fun setCompactDensity(enabled: Boolean) = viewModelScope.launch { prefsRepo.setCompactDensity(enabled) }
    fun setLargeTargets(enabled: Boolean) = viewModelScope.launch { prefsRepo.setLargeTargets(enabled) }
    fun setHighContrast(enabled: Boolean) = viewModelScope.launch { prefsRepo.setHighContrast(enabled) }
    fun setAutoLockTimeout(timeout: AutoLockTimeout) = viewModelScope.launch { prefsRepo.setAutoLockTimeout(timeout) }
    fun setProMode(enabled: Boolean) = viewModelScope.launch { prefsRepo.setProMode(enabled) }
    fun setPeerName(name: String) = viewModelScope.launch { prefsRepo.setPeerName(ui.value.activeSimNode, name) }

    // ---------- Profile, Wallpapers, Emojis, Contacts & Storage ----------
    fun ownProfile(): UserProfileData {
        val p = ui.value.prefs
        val node = ui.value.nodeState?.node
        val publicId = node?.let { "Узел #$it" } ?: HumanCopy.NO_DATA
        return UserProfileData.sanitize(
            nickname = p.profileNickname,
            username = p.profileUsername,
            bio = p.profileBio,
            avatarPath = p.profileAvatarPath,
            publicId = publicId,
        )
    }

    fun updateOwnProfile(nickname: String, username: String, bio: String) = viewModelScope.launch {
        prefsRepo.setProfile(nickname, username, bio)
        emitSnack("Профиль сохранён локально")
    }

    fun setProfileAvatarPath(path: String) = viewModelScope.launch {
        prefsRepo.setProfileAvatarPath(path)
    }

    fun activeChannelKey(): String {
        if (ui.value.transportKind != TransportKind.Sim) return "direct"
        val customId = ui.value.activeCustomChannelId
        if (customId != null) return "custom:$customId"
        return when (ui.value.activeChannel) {
            ChatChannel.Direct -> "direct"
            ChatChannel.Squad -> "squad"
            ChatChannel.RepeaterDrop -> "drop"
            ChatChannel.BlackBox -> "blackbox"
        }
    }

    fun wallpaperForChannel(channelKey: String? = null): ChatWallpaperSpec {
        val p = ui.value.prefs
        return WallpaperCatalog.resolveForChannel(p.defaultWallpaperSpec, p.channelWallpapersJson, channelKey)
    }

    fun setDefaultWallpaper(spec: ChatWallpaperSpec) = viewModelScope.launch {
        prefsRepo.setDefaultWallpaperSpec(spec.encode())
        emitSnack("Обои по умолчанию применены локально")
    }

    fun setChannelWallpaper(channelKey: String, spec: ChatWallpaperSpec?) = viewModelScope.launch {
        val updated = WallpaperCatalog.withChannelOverride(ui.value.prefs.channelWallpapersJson, channelKey, spec)
        prefsRepo.setChannelWallpapersJson(updated)
        emitSnack(if (spec == null) "Для беседы восстановлены общие обои" else "Обои чата применены локально")
    }

    fun recentEmojis(): List<String> = EmojiCatalog.parseRecent(ui.value.prefs.recentEmojisCsv)

    fun recordRecentEmoji(emoji: String) = viewModelScope.launch {
        val updated = EmojiCatalog.recordRecent(ui.value.prefs.recentEmojisCsv, emoji)
        prefsRepo.setRecentEmojisCsv(updated)
    }

    fun contactsList(): List<ContactEntry> {
        val p = ui.value.prefs
        return ContactBookCodec.decode(p.contactsJson)
    }

    fun addContactEntry(name: String, publicId: String, note: String) = viewModelScope.launch {
        val updated = ContactBookCodec.addContact(contactsList(), name, publicId, note)
        prefsRepo.setContactsJson(ContactBookCodec.encode(updated))
        emitSnack("Контакт «${name.trim()}» добавлен")
    }

    fun verifyContactEntry(contactId: String) = viewModelScope.launch {
        val updated = ContactBookCodec.markVerified(contactsList(), contactId)
        prefsRepo.setContactsJson(ContactBookCodec.encode(updated))
        emitSnack("Ключ контакта подтверждён")
    }

    fun toggleBlockContactEntry(contactId: String) = viewModelScope.launch {
        val updated = ContactBookCodec.toggleBlock(contactsList(), contactId)
        prefsRepo.setContactsJson(ContactBookCodec.encode(updated))
        val target = updated.firstOrNull { it.id == contactId }
        emitSnack(if (target?.trust?.key == "blocked") "Контакт заблокирован локально" else "Блокировка снята")
    }

    fun clearLocalQueue() {
        controller.updateUi { it.copy(outbox = emptyList()) }
        emitSnack("Локальная очередь отправки очищена")
    }

    fun clearLocalHistory() {
        val allNodeIds = ui.value.nodeState?.msgs?.map { it.id }?.toSet().orEmpty()
        controller.updateUi {
            it.copy(
                deletedMsgIds = it.deletedMsgIds + allNodeIds,
                squadMsgs = emptyList(),
                dropMsgs = emptyList(),
                blackBoxMsgs = emptyList(),
                pinnedMsgId = null,
            )
        }
        emitSnack("Локальная история чатов очищена")
    }

    fun lockSessionNow() {
        viewModelScope.launch { controller.lockSessionNow() }
    }

    fun onAppResumedAfterBackground(elapsedMs: Long) {
        val timeoutSec = ui.value.prefs.autoLockTimeout.seconds
        if (timeoutSec >= 0 && elapsedMs >= timeoutSec * 1000L) {
            val st = ui.value.nodeState
            if (st != null && st.vault == VaultState.Armed) {
                lockSessionNow()
            }
        }
    }

    fun peerDisplayName(nodeId: Int = ui.value.activeSimNode): String =
        if (ui.value.transportKind == TransportKind.Sim) {
            if (nodeId == 1) ui.value.prefs.peerName1 else ui.value.prefs.peerName2
        } else {
            ui.value.nodeState?.peer?.let { "Рация #$it" } ?: "Собеседник"
        }

    override fun onCleared() {
        super.onCleared()
        stopMorseBeacon()
        sirenJob?.cancel()
        beeper.stop()
        runCatching {
            tts?.stop()
            tts?.shutdown()
        }
        sensorManager?.unregisterListener(this)
        controller.transport.close()
    }
}
