package com.cyberlink.app

import com.cyberlink.app.core.AfskModem
import com.cyberlink.app.core.ApiReply
import com.cyberlink.app.core.AstronomicalCalc
import com.cyberlink.app.core.BarometerMath
import com.cyberlink.app.core.ChatChannel
import com.cyberlink.app.core.ClRuCodec
import com.cyberlink.app.core.CompassTargetKind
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
import com.cyberlink.app.core.QrMatrixEncoder
import com.cyberlink.app.core.RadioMessage
import com.cyberlink.app.core.RfLabMath
import com.cyberlink.app.core.SimAir
import com.cyberlink.app.core.TransportKind
import com.cyberlink.app.core.VaultState
import com.cyberlink.app.core.WireCompressor
import com.cyberlink.app.ui.RadioSessionController
import com.cyberlink.app.ui.screens.ChatWallpaperSpec
import com.cyberlink.app.ui.screens.ContactBookCodec
import com.cyberlink.app.ui.screens.ContactTrustState
import com.cyberlink.app.ui.screens.EmojiCatalog
import com.cyberlink.app.ui.screens.PersonalizationCopy
import com.cyberlink.app.ui.screens.UserProfileData
import com.cyberlink.app.ui.screens.WallpaperCatalog
import com.cyberlink.app.ui.screens.WallpaperKind
import com.cyberlink.app.ui.theme.AppFontChoice
import com.cyberlink.app.ui.theme.AutoLockTimeout
import com.cyberlink.app.ui.theme.ThemeSeed
import com.cyberlink.app.ui.theme.applyHighContrast
import com.cyberlink.app.ui.theme.contrastRatio
import com.cyberlink.app.ui.theme.staticColorSchemeFor
import kotlinx.coroutines.runBlocking
import okhttp3.mockwebserver.MockResponse
import okhttp3.mockwebserver.MockWebServer
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class CyberLinkAppTest {

    private class FakeWifiTransport(
        var currentState: NodeState = NodeState(
            node = 1,
            peer = 2,
            vault = VaultState.Armed,
            e2ee = true,
            range = "near",
            rangeState = "ok",
            peerFp = "A1B2-C3D4-E5F6",
            lastRxS = 15,
        ),
        var postHandler: (String, Map<String, String>) -> ApiReply = { _, _ -> ApiReply(true, 200, "OK") },
    ) : CyberLinkTransport {
        override val kind: TransportKind = TransportKind.Wifi
        override val label: String = "Wi-Fi (test)"
        override var hasSession: Boolean = true
        val posts = mutableListOf<Pair<String, Map<String, String>>>()
        var clearSessionCount = 0

        override suspend fun state(): NodeState = currentState
        override suspend fun post(path: String, params: Map<String, String>): ApiReply {
            posts.add(path to params)
            return postHandler(path, params)
        }

        override fun clearSession() {
            hasSession = false
            clearSessionCount++
        }
    }

    // ==================== Item 1: Real radio direct-only, no fake TxAck channels ====================

    @Test
    fun item1_realRadioAllowsOnlyDirectChatAndNeverFakesTxAck() = runBlocking {
        val fake = FakeWifiTransport(
            postHandler = { path, params ->
                if (path == "/api/send") ApiReply(true, 202, "Передано") else ApiReply(true, 200, "OK")
            },
        )
        val ctrl = RadioSessionController(
            createWifiTransport = { _, _ -> fake },
        )
        ctrl.pollOnce()

        // Non-direct channels and custom channels cannot be selected or created on a real radio.
        ctrl.selectChannel(ChatChannel.Squad)
        assertEquals(ChatChannel.Direct, ctrl.ui.value.activeChannel)
        assertNull(ctrl.createCustomChannel("Отряд 2", 5, true))
        assertTrue(ctrl.ui.value.customChannels.isEmpty())

        // Even if state somehow pointed at Squad, enqueueMessage routes to Direct outbox -> /api/send, never fake TxAck.
        ctrl.updateUi { it.copy(activeChannel = ChatChannel.Squad) }
        val shouldPump = ctrl.enqueueMessage("Привет по реальной рации")
        assertTrue("Real radio must enqueue to outbox, not fake local TxAck", shouldPump)
        assertEquals(ChatChannel.Direct, ctrl.ui.value.activeChannel)
        assertTrue(ctrl.ui.value.squadMsgs.isEmpty())
        assertTrue(ctrl.ui.value.dropMsgs.isEmpty())
        assertTrue(ctrl.ui.value.blackBoxMsgs.isEmpty())
        assertEquals(1, ctrl.ui.value.outbox.size)

        ctrl.pumpOutbox()
        assertEquals(listOf("/api/send" to mapOf("msg" to "Привет по реальной рации")), fake.posts)
        assertTrue(ctrl.ui.value.outbox.isEmpty())
        assertEquals("СТЕНД: сообщения не уходят в эфир", HumanCopy.SIM_BANNER)
    }

    // ==================== Item 2: Default Wi-Fi, remembered transport, switch clears & stops SOS ====================

    @Test
    fun item2_defaultTransportIsWifiAndSwitchingClearsStateAndStopsSos() = runBlocking {
        val persistedTransports = mutableListOf<TransportKind>()
        val wifiTransports = mutableListOf<FakeWifiTransport>()
        val ctrl = RadioSessionController(
            createWifiTransport = { _, _ -> FakeWifiTransport().also { wifiTransports.add(it) } },
            onPersistTransport = { persistedTransports.add(it) },
        )

        // App starts on real Wi-Fi radio with no pre-seeded simulator conversation.
        assertEquals(TransportKind.Wifi, ctrl.ui.value.transportKind)
        assertNull(ctrl.ui.value.nodeState)
        assertTrue(ctrl.ui.value.outbox.isEmpty())
        assertTrue(ctrl.ui.value.squadMsgs.isEmpty())

        // Switch to simulator -> remembered
        ctrl.switchToSimulator(1)
        assertEquals(TransportKind.Sim, ctrl.ui.value.transportKind)
        assertEquals(listOf(TransportKind.Sim), persistedTransports)
        assertNotNull(ctrl.ui.value.nodeState)
        assertTrue(ctrl.ui.value.squadMsgs.isNotEmpty())

        // Start SOS and queue an outbox item in simulator
        assertTrue(ctrl.startSos("Тест").ok)
        assertTrue(ctrl.ui.value.sosActive)
        ctrl.updateUi { it.copy(emconHold = true) }
        ctrl.enqueueMessage("В очереди")
        assertEquals(1, ctrl.ui.value.outbox.size)

        // Switching transport to Wi-Fi stops SOS, clears messages/outbox/node state, and persists choice.
        ctrl.switchToWifi("http://192.168.4.1")
        assertEquals(TransportKind.Wifi, ctrl.ui.value.transportKind)
        assertEquals(listOf(TransportKind.Sim, TransportKind.Wifi), persistedTransports)
        assertFalse("Sim SOS must be stopped on transport switch", ctrl.simAir.state(1).sos)
        assertFalse(ctrl.ui.value.sosActive)
        assertTrue(ctrl.ui.value.outbox.isEmpty())
        assertTrue(ctrl.ui.value.squadMsgs.isEmpty())
        assertTrue(ctrl.ui.value.dropMsgs.isEmpty())
        assertTrue(ctrl.ui.value.blackBoxMsgs.isEmpty())
        assertNull(ctrl.ui.value.peerState)
    }

    // ==================== Item 3: SOS via /api/sos, loud failure, range=near|far, no profile ====================

    @Test
    fun item3_sosUsesApiSosReflectsStateAndReportsFailureLoudly() = runBlocking {
        var sosRunning = false
        var sosSentCount = 0
        var refuseSos = false
        lateinit var fake: FakeWifiTransport
        fake = FakeWifiTransport(
            postHandler = { path, params ->
                if (path == "/api/sos") {
                    if (refuseSos) {
                        ApiReply(false, 409, "Радиоблок не отвечает")
                    } else if (params["active"] == "1") {
                        sosRunning = true
                        sosSentCount = 1
                        fake.currentState = fake.currentState.copy(sos = true, sosSent = sosSentCount)
                        ApiReply(true, 200, "Маяк SOS запущен")
                    } else {
                        sosRunning = false
                        fake.currentState = fake.currentState.copy(sos = false, sosSent = sosSentCount)
                        ApiReply(true, 200, "Маяк SOS остановлен")
                    }
                } else {
                    ApiReply(false, 501, "Не поддерживается")
                }
            },
        )
        val ctrl = RadioSessionController(createWifiTransport = { _, _ -> fake })
        ctrl.pollOnce()

        // Failure to start SOS must NOT mark sosActive and must set loud sosError
        refuseSos = true
        val failReply = ctrl.startSos("Помощь")
        assertFalse(failReply.ok)
        assertFalse(ctrl.ui.value.sosActive)
        assertNotNull(ctrl.ui.value.sosError)
        assertTrue(ctrl.ui.value.sosError!!.contains("SOS НЕ ЗАПУЩЕН"))
        assertTrue(ctrl.ui.value.sosError!!.contains("Радиоблок не отвечает"))
        assertTrue("Must never call /api/radio profile=rescue during SOS", fake.posts.none { it.first == "/api/radio" })
        assertTrue("Must never call /api/send during SOS", fake.posts.none { it.first == "/api/send" })

        // Success starts SOS via POST /api/sos active=1 and state reflects sos/sos_sent
        refuseSos = false
        val startReply = ctrl.startSos("Нужна помощь")
        assertTrue(startReply.ok)
        assertTrue(sosRunning)
        assertTrue(ctrl.ui.value.sosActive)
        assertEquals(1, ctrl.ui.value.sosSent)
        assertNull(ctrl.ui.value.sosError)
        assertEquals("/api/sos", fake.posts.last().first)
        assertEquals("1", fake.posts.last().second["active"])

        // Stop uses active=0
        val stopReply = ctrl.stopSos()
        assertTrue(stopReply.ok)
        assertFalse(ctrl.ui.value.sosActive)
        assertEquals("0", fake.posts.last().second["active"])
    }

    @Test
    fun item3_radioRangeUsesRangeNearFarAndNeverProfile() = runBlocking {
        lateinit var fake: FakeWifiTransport
        fake = FakeWifiTransport(
            postHandler = { path, params ->
                assertEquals("/api/radio", path)
                assertFalse("Must never send profile param", params.containsKey("profile"))
                val r = params["range"]
                assertTrue(r == "far" || r == "near")
                fake.currentState = fake.currentState.copy(range = r, rangeState = "asking")
                ApiReply(true, 200, "Запрос отправлен")
            },
        )
        val ctrl = RadioSessionController(createWifiTransport = { _, _ -> fake })
        ctrl.pollOnce()

        assertTrue(ctrl.setRadioRange(far = true).ok)
        assertEquals("far", ctrl.ui.value.nodeState?.range)
        assertEquals("asking", ctrl.ui.value.nodeState?.rangeState)
        assertEquals(mapOf("range" to "far"), fake.posts.last().second)

        assertTrue(ctrl.setRadioRange(far = false).ok)
        assertEquals("near", ctrl.ui.value.nodeState?.range)
        assertEquals(mapOf("range" to "near"), fake.posts.last().second)

        // Unknown / SOS message statuses must never be treated as delivered
        assertTrue(MsgStatus.fromWire("tx_ack").isDelivered)
        assertFalse(MsgStatus.fromWire("sos").isDelivered)
        assertFalse(MsgStatus.fromWire("sos_tx").isDelivered)
        assertFalse(MsgStatus.fromWire("mystery_status").isDelivered)
        assertEquals(MsgStatus.Unknown, MsgStatus.fromWire("mystery_status"))
    }

    // ==================== Item 4: No hardcoded SAS 905496, peer_fp, no fake contacts ====================

    @Test
    fun item4_sasShownOnlyWhenWaitingSasPeerFpFromRadioAndNoFakeContacts() {
        // When waiting_sas=false, sas must be blank even if JSON somehow carried stale digits
        val notWaiting = NodeState.fromJson("""{"vault":"Armed","e2ee":true,"waiting_sas":false,"sas":"905496","peer_fp":"AA11-BB22"}""")
        assertEquals("", notWaiting.sas)
        assertEquals("AA11-BB22", notWaiting.peerFp)

        // When waiting_sas=true, sas is shown
        val waiting = NodeState.fromJson("""{"vault":"Armed","e2ee":false,"waiting_sas":true,"sas":"482910","peer_fp":""}""")
        assertEquals("482910", waiting.sas)
        assertNull(waiting.peerFp)

        // No invented contacts or fingerprints
        assertTrue(ContactBookCodec.defaults().isEmpty())
        assertTrue(ContactBookCodec.decode("").isEmpty())
        val added = ContactBookCodec.addContact(emptyList(), "Иван", "", "Заметка")
        assertEquals(1, added.size)
        assertEquals("", added.first().fingerprint)
        assertEquals("", added.first().publicId)
    }

    // ==================== Item 5: Missing fields nullable, invalid coords ignored, last_rx_s ====================

    @Test
    fun item5_missingFieldsAreNullInvalidCoordsIgnoredAndPeerStatusUsesLastRxS() {
        val empty = NodeState.fromJson("{}")
        assertNull(empty.node)
        assertNull(empty.peer)
        assertNull(empty.pod)
        assertNull(empty.mtu)
        assertNull(empty.tamperText)
        assertNull(empty.tamperMv)
        assertNull(empty.tamperBaseMv)
        assertNull(empty.coldMv)
        assertNull(empty.batPresent)
        assertNull(empty.batPct)
        assertNull(empty.batMv)
        assertNull(empty.antennaOn)
        assertNull(empty.podOk)
        assertNull(empty.sf)
        assertNull(empty.ratchet)
        assertNull(empty.gps)
        assertNull(empty.lastRxS)
        assertEquals("Батарея: нет данных", HumanCopy.batterySummary(empty))

        // FieldSensorsState starts without invented barometer/lux/magnetic values
        val sensors = FieldSensorsState()
        assertFalse(sensors.hasRealBarometer)
        assertNull(sensors.pressureHpa)
        assertNull(sensors.lightLux)
        assertNull(sensors.magneticUt)

        // Coordinates outside |lat|<=90, |lon|<=180 are ignored
        val badGpsJson = NodeState.fromJson("""{"gps":{"lat":95.0,"lon":200.0,"acc":5.0}}""")
        assertNull(badGpsJson.gps)
        val badGeoWire = ClRuCodec.geoEncode(91.5, 181.0, 5.0)
        assertNull(ClRuCodec.geoDecode(badGeoWire))

        // Peer status strictly driven by last_rx_s
        val armed = NodeState(vault = VaultState.Armed, e2ee = true, lastRxS = null)
        assertEquals("ещё не слышали", HumanCopy.peerStatus(armed, null).second)
        assertEquals("на связи", HumanCopy.peerStatus(armed.copy(lastRxS = 45), null).second)
        assertEquals("слышали 3 мин назад", HumanCopy.peerStatus(armed.copy(lastRxS = 180), null).second)

        // Fake CLI commands (/ping, /scan, /mesh) are gone
        val ctrl = RadioSessionController(createWifiTransport = { _, _ -> FakeWifiTransport(currentState = empty) })
        for (removedCmd in listOf("/ping", "/scan", "/mesh")) {
            val (lines, _) = ctrl.executeCliCommand(removedCmd)
            assertTrue("Removed command $removedCmd must report unknown", lines.first().contains("Неизвестная команда"))
        }
    }

    // ==================== Item 7: 4-digit PIN + required duress + sid cookie handling ====================

    @Test
    fun item7_pinRequiresExactlyFourDigitsAndDistinctDuress() = runBlocking {
        val fake = FakeWifiTransport(currentState = NodeState(vault = VaultState.Uninitialized))
        val ctrl = RadioSessionController(createWifiTransport = { _, _ -> fake })

        assertFalse(HumanCopy.isValidPin("123"))
        assertFalse(HumanCopy.isValidPin("12345"))
        assertFalse(HumanCopy.isValidPin("99999999"))
        assertFalse(HumanCopy.isValidPin("12a4"))
        assertTrue(HumanCopy.isValidPin("1234"))

        // Rejects non-4-digit or equal duress PINs before calling radio
        assertTrue(ctrl.provisionVault("1234", "99999999").isNotEmpty())
        assertTrue(ctrl.provisionVault("1234", "1234").isNotEmpty())
        assertTrue(ctrl.provisionVault("123", "4567").isNotEmpty())
        assertTrue(fake.posts.isEmpty())

        // Accepts two distinct 4-digit PINs
        assertEquals("", ctrl.provisionVault("1234", "5678"))
        assertEquals("/api/provision" to mapOf("pin1" to "1234", "pin2" to "5678"), fake.posts.last())

        // Unlock rejects non-4-digit PINs
        assertTrue(ctrl.unlockVault("12345").isNotEmpty())
    }

    @Test
    fun item7_httpWifiTransportKeepsSidCookieAndHandlesLostSession() = runBlocking {
        val server = MockWebServer()
        var sessionLostCount = 0
        // 1. POST /api/pin sets sid cookie
        server.enqueue(
            MockResponse()
                .setResponseCode(200)
                .addHeader("Set-Cookie", "sid=0123456789abcdef0123456789abcdef; HttpOnly; SameSite=Strict; Path=/")
                .setBody("Открыто"),
        )
        // 2. GET /api/state returns Armed
        server.enqueue(
            MockResponse()
                .setResponseCode(200)
                .setBody("""{"node":1,"peer":2,"vault":"Armed","e2ee":true,"sos":false,"sos_sent":0,"last_rx_s":10,"range":"near","range_state":"ok","msgs":[]}"""),
        )
        // 3. POST /api/send returns 202
        server.enqueue(MockResponse().setResponseCode(202).setBody("Передано"))
        // 4. POST /api/send returns 403 (lost session!)
        server.enqueue(MockResponse().setResponseCode(403).setBody("Сначала разблокируйте PIN"))
        // 5. GET /api/state after lost session should NOT send stale sid cookie
        server.enqueue(
            MockResponse()
                .setResponseCode(200)
                .setBody("""{"node":1,"peer":2,"vault":"Locked","e2ee":false,"msgs":[]}"""),
        )
        server.start()
        try {
            val tp = HttpWifiTransport(
                baseUrl = server.url("/").toString(),
                onSessionLost = { sessionLostCount++ },
            )
            assertFalse(tp.hasSession)

            val pinReply = tp.post("/api/pin", mapOf("pin" to "1234"))
            assertTrue(pinReply.ok)
            assertTrue(tp.hasSession)

            val st = tp.state()
            assertEquals(VaultState.Armed, st.vault)
            assertEquals(10, st.lastRxS)

            val sendOk = tp.post("/api/send", mapOf("msg" to "Привет"))
            assertTrue(sendOk.ok)

            // Lost session on 403
            val send403 = tp.post("/api/send", mapOf("msg" to "После сброса"))
            assertEquals(403, send403.code)
            assertFalse("Session cookie must be cleared on 403", tp.hasSession)
            assertEquals(1, sessionLostCount)

            val locked = tp.state()
            assertEquals(VaultState.Locked, locked.vault)

            // Inspect wire requests
            val reqPin = server.takeRequest()
            assertEquals("1", reqPin.getHeader("X-CyberLink"))
            assertNull(reqPin.getHeader("Cookie"))

            val reqState1 = server.takeRequest()
            assertEquals("sid=0123456789abcdef0123456789abcdef", reqState1.getHeader("Cookie"))

            val reqSend1 = server.takeRequest()
            assertEquals("1", reqSend1.getHeader("X-CyberLink"))
            assertEquals("sid=0123456789abcdef0123456789abcdef", reqSend1.getHeader("Cookie"))

            val reqSend403 = server.takeRequest()
            assertEquals("sid=0123456789abcdef0123456789abcdef", reqSend403.getHeader("Cookie"))

            val reqStateAfterLoss = server.takeRequest()
            assertNull("Cleared sid cookie must not be resent", reqStateAfterLoss.getHeader("Cookie"))
        } finally {
            server.shutdown()
        }
    }

    // ==================== Item 8: Lock calls /api/lock; lock/zeroize/duress clear local messages & outbox ====================

    @Test
    fun item8_lockZeroizeAndDuressClearAllLocalMessagesAndOutbox() = runBlocking {
        lateinit var fake: FakeWifiTransport
        fake = FakeWifiTransport(
            currentState = NodeState(
                node = 1,
                peer = 2,
                vault = VaultState.Armed,
                e2ee = true,
                msgs = listOf(RadioMessage(1, MsgStatus.Rx, "Секретное сообщение")),
            ),
            postHandler = { path, _ ->
                when (path) {
                    "/api/lock" -> {
                        fake.currentState = fake.currentState.copy(vault = VaultState.Locked, e2ee = false, msgs = emptyList())
                        ApiReply(true, 200, "Заблокировано")
                    }
                    "/api/zeroize" -> {
                        fake.currentState = fake.currentState.copy(vault = VaultState.Zeroized, e2ee = false, msgs = emptyList())
                        ApiReply(true, 202, "Ключи уничтожаются")
                    }
                    "/api/pin" -> {
                        fake.currentState = fake.currentState.copy(vault = VaultState.Armed, e2ee = true, msgs = emptyList())
                        ApiReply(true, 200, "Открыто")
                    }
                    else -> ApiReply(true, 200, "OK")
                }
            },
        )
        val ctrl = RadioSessionController(createWifiTransport = { _, _ -> fake })
        ctrl.pollOnce()
        ctrl.updateUi { it.copy(emconHold = true) }
        ctrl.enqueueMessage("Черновик в очереди")
        assertEquals(1, ctrl.ui.value.outbox.size)
        assertEquals(1, ctrl.ui.value.nodeState?.msgs?.size)

        // 1. Lock calls POST /api/lock and clears local messages + outbox
        val lockReply = ctrl.lockSessionNow()
        assertTrue(lockReply.ok)
        assertTrue(fake.posts.any { it.first == "/api/lock" })
        assertEquals(VaultState.Locked, ctrl.ui.value.nodeState?.vault)
        assertTrue(ctrl.ui.value.outbox.isEmpty())
        assertTrue(ctrl.ui.value.nodeState?.msgs.orEmpty().isEmpty())
        assertTrue(fake.clearSessionCount >= 1)

        // 2. Duress / unlock clears any stale local outbox/messages before loading unlocked state
        ctrl.updateUi { it.copy(emconHold = true) }
        ctrl.enqueueMessage("Не должно пережить duress")
        assertEquals(1, ctrl.ui.value.outbox.size)
        assertEquals("", ctrl.unlockVault("9999"))
        assertTrue(ctrl.ui.value.outbox.isEmpty())

        // 3. Zeroize clears local messages + outbox
        ctrl.updateUi { it.copy(emconHold = true) }
        ctrl.enqueueMessage("Не должно пережить zeroize")
        assertEquals(1, ctrl.ui.value.outbox.size)
        val zReply = ctrl.executeZeroize()
        assertTrue(zReply.ok)
        assertEquals(VaultState.Zeroized, ctrl.ui.value.nodeState?.vault)
        assertTrue(ctrl.ui.value.outbox.isEmpty())
        assertTrue(ctrl.ui.value.nodeState?.msgs.orEmpty().isEmpty())
    }

    // ==================== Item 9: Line breaks sanitized (<0x20) + TalkBack descriptions ====================

    @Test
    fun item9_lineBreaksSanitizedBeforeSendAndSosAndTalkBackDescriptionsPresent() = runBlocking {
        val fake = FakeWifiTransport(
            postHandler = { _, params ->
                val text = params["msg"].orEmpty()
                if (text.any { it.code < 0x20 }) ApiReply(false, 400, "Управляющие символы")
                else ApiReply(true, 202, "OK")
            },
        )
        val ctrl = RadioSessionController(createWifiTransport = { _, _ -> fake })
        ctrl.pollOnce()

        // Message with \n, \r\n, \t must be sanitized with zero bytes < 0x20
        assertEquals("Первая вторая третья", ClRuCodec.sanitizeMessageText("Первая\nвторая\r\n\tтретья"))
        ctrl.enqueueMessage("Строка 1\nСтрока 2\r\nСтрока 3")
        ctrl.pumpOutbox()
        val sentMsg = fake.posts.last().second["msg"].orEmpty()
        assertFalse("Must contain no control chars < 0x20", sentMsg.any { it.code < 0x20 })
        assertEquals("Строка 1 Строка 2 Строка 3", sentMsg)

        // SOS message with line breaks and >96 UTF-8 bytes is sanitized & truncated safely
        val sosPayload = ctrl.buildSosPayload("Нужна\nпомощь\t" + "А".repeat(80))
        assertFalse(sosPayload.any { it.code < 0x20 })
        assertTrue("SOS msg must be <= 96 UTF-8 bytes, got ${ClRuCodec.utf8Len(sosPayload)}", ClRuCodec.utf8Len(sosPayload) <= 96)

        // TalkBack content descriptions for delivery ticks
        assertEquals("В очереди на отправку", HumanCopy.deliveryTickDescription(true, null))
        assertEquals("Отправлено, ждём подтверждение", HumanCopy.deliveryTickDescription(false, RadioMessage(1, MsgStatus.TxWait, "a")))
        assertEquals("Доставлено", HumanCopy.deliveryTickDescription(false, RadioMessage(2, MsgStatus.TxAck, "a")))
        assertEquals("Не доставлено", HumanCopy.deliveryTickDescription(false, RadioMessage(3, MsgStatus.TxFail, "a")))
        val sosDesc = HumanCopy.deliveryTickDescription(false, RadioMessage(4, MsgStatus.SosTx, "SOS"))
        assertNotNull(sosDesc)
        assertFalse("SOS beacon must never be called delivered", sosDesc!!.contains("Доставлено", ignoreCase = true))
        val unkDesc = HumanCopy.deliveryTickDescription(false, RadioMessage(5, MsgStatus.Unknown, "x"))
        assertNotNull(unkDesc)
        assertFalse("Unknown status must never be called delivered", unkDesc!!.contains("Доставлено", ignoreCase = true))
    }

    // ==================== Corrected Physics & Simulator Semantics ====================

    @Test
    fun simAirPhysicsEnforcesSfMatchAgreedRangeSosLockAndDuress() {
        val air = SimAir(seed = 7)
        // Provision enforces exactly 4 digits
        assertEquals(400, air.handle(1, "/api/provision", mapOf("pin1" to "1234", "pin2" to "99999999")).code)
        assertTrue(air.handle(1, "/api/provision", mapOf("pin1" to "1234", "pin2" to "9999")).ok)
        assertTrue(air.handle(2, "/api/provision", mapOf("pin1" to "4321", "pin2" to "8888")).ok)
        assertTrue(air.handle(1, "/api/pair", mapOf("mode" to "prox")).ok)
        assertTrue(air.handle(2, "/api/pair", mapOf("mode" to "prox")).ok)

        val sas1 = air.state(1).sas
        assertEquals(6, sas1.length)
        assertEquals(sas1, air.state(2).sas)
        assertTrue(air.handle(1, "/api/sas", mapOf("ok" to "1")).ok)
        assertTrue(air.handle(2, "/api/sas", mapOf("ok" to "1")).ok)
        assertTrue(air.state(1).e2ee && air.state(2).e2ee)
        assertNotNull(air.state(1).peerFp)

        // Control chars (<0x20) rejected by /api/send
        assertEquals(400, air.handle(1, "/api/send", mapOf("msg" to "строка1\nстрока2")).code)

        // Normal ACK delivery on matching SF7 (near)
        assertTrue(air.handle(1, "/api/send", mapOf("msg" to "Я в порядке")).ok)
        air.advance(9000L)
        assertEquals(MsgStatus.TxAck, air.state(1).msgs.last().status)
        assertEquals("Я в порядке", air.state(2).msgs.last().text)
        assertTrue((air.state(1).msgs.last().rttMs ?: 0) > 0)

        // Physics: another SF is NOT heard! Force node 1 to SF9 while node 2 stays on SF7 -> TxFail
        air.forceNodeSfForTest(1, 9)
        assertTrue(air.handle(1, "/api/send", mapOf("msg" to "разные SF")).ok)
        air.advance(15_000L)
        assertEquals("Mismatched SF must not be heard", MsgStatus.TxFail, air.state(1).msgs.last().status)
        air.forceNodeSfForTest(1, 7)

        // profile=... returns 501; negotiated range=far switches BOTH radios to SF9
        assertEquals(501, air.handle(1, "/api/radio", mapOf("profile" to "rescue")).code)
        assertTrue(air.handle(1, "/api/radio", mapOf("range" to "far")).ok)
        air.advance(4000L)
        assertEquals("far", air.state(1).range)
        assertEquals("ok", air.state(1).rangeState)
        assertEquals(9, air.state(1).sf)
        assertEquals(9, air.state(2).sf)

        // Behind mountain (-126.5 dBm): works on SF9 (far) when both radios agreed on far
        air.setFar(true)
        assertTrue(air.handle(1, "/api/send", mapOf("msg" to "за горой на SF9")).ok)
        air.advance(12_000L)
        assertEquals(MsgStatus.TxAck, air.state(1).msgs.last().status)
        air.setFar(false)

        // Open SOS beacon: transmitted on SF7+SF9, received as SosRx (unauthenticated), locking does not stop it
        assertTrue(air.handle(1, "/api/sos", mapOf("active" to "1", "msg" to "SOS проверка")).ok)
        air.advance(2000L)
        assertTrue(air.state(1).sos)
        assertEquals(1, air.state(1).sosSent)
        assertEquals(MsgStatus.SosTx, air.state(1).msgs.last().status)
        assertEquals(MsgStatus.SosRx, air.state(2).msgs.last().status)
        assertTrue(air.handle(1, "/api/lock").ok)
        assertEquals(VaultState.Locked, air.state(1).vault)
        assertTrue(air.handle(1, "/api/pin", mapOf("pin" to "1234")).ok)
        assertTrue("Locking must not stop SOS beacon", air.state(1).sos)
        assertTrue(air.handle(1, "/api/sos", mapOf("active" to "0")).ok)
        assertFalse(air.state(1).sos)

        // MTS-202 antenna lever hold & automatic release
        air.setAnt(1, false)
        assertTrue(air.handle(1, "/api/send", mapOf("msg" to "ждёт рычажка")).ok)
        air.advance(20_000L)
        assertEquals(MsgStatus.TxWait, air.state(1).msgs.last().status)
        assertEquals("ant", air.state(1).msgs.last().queueReason)
        air.setAnt(1, true)
        air.advance(9000L)
        assertEquals(MsgStatus.TxAck, air.state(1).msgs.last().status)

        // 20-packet benchmark
        assertTrue(air.handle(1, "/api/bench", mapOf("count" to "20", "bytes" to "32", "sf" to "7")).ok)
        air.advance(30_000L)
        val bench = air.state(1).bench
        assertNotNull(bench)
        assertFalse(bench!!.running)
        assertEquals(20, bench.rows.size)
        assertTrue(bench.rows.count { it.delivered } >= 16)

        // Duress PIN DecoyMode indistinguishability
        val armedJsonKeys = air.state(2).toJson().keys().asSequence().toList().sorted()
        air.reboot(1)
        assertEquals(VaultState.Locked, air.state(1).vault)
        val duressReply = air.handle(1, "/api/pin", mapOf("pin" to "9999"))
        assertTrue(duressReply.ok)
        val peerCountBefore = air.state(2).msgs.size
        assertTrue(air.handle(1, "/api/send", mapOf("msg" to "всё хорошо")).ok)
        air.advance(4000L)
        val decoyState = air.state(1)
        val decoyJson = decoyState.toJson()
        assertEquals(VaultState.Armed, decoyState.vault)
        assertFalse("Decoy state must never leak 'decoy' string", decoyJson.toString().contains("decoy", ignoreCase = true))
        assertEquals(armedJsonKeys, decoyJson.keys().asSequence().toList().sorted())
        assertEquals(peerCountBefore, air.state(2).msgs.size)

        // Real PIN no longer works after Duress wiped keys
        air.reboot(1)
        assertEquals(403, air.handle(1, "/api/pin", mapOf("pin" to "1234")).code)

        // Zeroize & reset
        assertTrue(air.handle(1, "/api/zeroize", mapOf("confirm" to "ZEROIZE")).ok)
        assertEquals(VaultState.Zeroized, air.state(1).vault)
        air.resetDemoStand()
        assertEquals(VaultState.Armed, air.state(1).vault)
    }

    // ==================== Existing Codec, Crypto, Modem, Astro & Theme Tests ====================

    @Test
    fun clRuCodecRoundtripAndCyrillicOneByte() {
        val sample = "Привет, Ёжик! №5 «ок» \uD83D\uDE00 test"
        val encoded = ClRuCodec.encode(sample)
        assertEquals(sample, ClRuCodec.decode(encoded))
        assertEquals(8, ClRuCodec.encode("АБВабвЁё").size)
        val st = ClRuCodec.stats("Привет, связь стабильна")
        assertTrue("Expected significant Cyrillic compression", st.wireBytes < st.rawBytes)
    }

    @Test
    fun clRuSplitGeoAndSketchEnvelopes() {
        val long = "Сообщение номер один, очень длинное. ".repeat(12)
        val parts = ClRuCodec.splitText(long, 160)
        assertTrue(parts.size > 1)
        assertTrue(parts.all { ClRuCodec.utf8Len(it) <= 160 })
        assertTrue(parts.first().startsWith("(1/"))

        val geoStr = ClRuCodec.geoEncode(43.40862, 39.95504, 12.0)
        assertEquals(18, ClRuCodec.utf8Len(geoStr))
        val decodedGeo = ClRuCodec.geoDecode("Я тут $geoStr")
        assertNotNull(decodedGeo)
        assertEquals(43.40862, decodedGeo!!.lat, 0.00001)
        assertEquals(39.95504, decodedGeo.lon, 0.00001)
        assertEquals(12, decodedGeo.accMeters)

        val stroke = List(200) { i -> i to (128 + (100 * kotlin.math.sin(i / 15.0)).toInt()) }
        val sketch = ClRuCodec.sketchEncode(listOf(stroke), 120)
        assertNotNull(sketch)
        assertTrue(sketch!!.length <= 120)
        assertEquals(1, ClRuCodec.sketchDecode(sketch)?.size)
    }

    @Test
    fun wireCompressorRoundtripAndBeatsRawUtf8OnRussianMessages() {
        val samples = listOf(
            "Я в порядке",
            "Жду на месте, батарея в норме, связь стабильна",
            "Принято! Иду к вам на точку лагерь, вода есть 🔋",
            "Привет, Ёжик! №5 «ок» test 12345",
            "ASCII only 1234567890",
            "@CHKok:85:3|Вышли на хребет",
            ClRuCodec.geoEncode(43.40862, 39.95504, 5.0),
        )
        for (s in samples) {
            val wire = WireCompressor.compress(s)
            assertEquals("Roundtrip failed for: $s", s, WireCompressor.decompress(wire))
        }
        val phraseReport = WireCompressor.inspect("Я в порядке! Связь стабильна, батарея в норме, жду на месте")
        assertTrue("Expected >= 50% saving on tactical Russian phrase, got ${phraseReport.savingPct}%", phraseReport.savingPct >= 50)
        assertTrue("Expected Smaz-RU to beat raw CL-RU", phraseReport.smazRuBytes < phraseReport.clRuBytes)
    }

    @Test
    fun tacticalEnvelopesReplyCheckInAndDeadDropRoundtrip() {
        val replyWire = ClRuCodec.encodeReply(42, "Где вы сейчас?", "Уже идём к лагерю")
        val parsedReply = ClRuCodec.parseEnvelope(replyWire)
        assertEquals(42, parsedReply.reply?.msgId)
        assertEquals("Где вы сейчас?", parsedReply.reply?.quote)
        assertEquals("Уже идём к лагерю", parsedReply.text)

        val chkWire = ClRuCodec.encodeCheckIn("move", 77, 4, "Переход через реку")
        val chk = ClRuCodec.parseEnvelope(chkWire).checkIn
        assertNotNull(chk)
        assertEquals("move", chk!!.statusCode)
        assertEquals("В пути", chk.statusLabel)
        assertEquals(77, chk.batteryPct)
        assertEquals(4, chk.peopleCount)
        assertEquals("Переход через реку", chk.note)

        val dropWire = ClRuCodec.encodeDeadDrop("A7", "Оставили запасные 18650")
        val parsedDrop = ClRuCodec.parseEnvelope(dropWire)
        assertEquals("A7", parsedDrop.deadDrop?.slot)
        assertEquals("Оставили запасные 18650", parsedDrop.deadDrop?.body)
    }

    @Test
    fun qrMatrixEncoderGeneratesValidFinderTimingAndReedSolomonMatrix() {
        val shortQr = QrMatrixEncoder.encode("CL433:FP=A1B2")
        assertEquals(21, shortQr.size)
        val geoQr = QrMatrixEncoder.encode("geo:55.75580,37.61730")
        assertEquals(25, geoQr.size)
        for (qr in listOf(shortQr, geoQr)) {
            val n = qr.size
            for ((tr, tc) in listOf(0 to 0, 0 to n - 7, n - 7 to 0)) {
                assertTrue(qr[tr][tc])
                assertTrue(qr[tr + 3][tc + 3])
                assertFalse(qr[tr + 1][tc + 1])
            }
            assertTrue(qr[n - 8][8])
            assertTrue(qr[6][8])
            assertFalse(qr[6][9])
            assertTrue(qr[6][10])
        }
        val ec = QrMatrixEncoder.rsComputeEc(byteArrayOf(0x10, 0x20, 0x30), 10)
        assertEquals(10, ec.size)
        assertTrue(ec.any { it != 0.toByte() })
    }

    @Test
    fun morseAndAfskAcousticModemFullPcmLoopback() {
        val sos = MorseModem.encode("SOS")
        assertEquals("... --- ...", sos)
        assertEquals("SOS", MorseModem.decodeLatin(sos))
        assertEquals("СОС", MorseModem.decodeRussian(sos))
        val pulses = MorseModem.buildTimings(sos, wpm = 14)
        assertTrue(pulses.count { it.on } == 9)

        val original = "Я в порядке, точка 433.125"
        val frame = AfskModem.encodeFrame(original)
        val pcm = AfskModem.modulatePcm(frame)
        assertTrue(pcm.isNotEmpty())
        val noisy = AfskModem.injectNoise(pcm, snrDb = 6.0, seed = 433125L)
        assertEquals(original, AfskModem.decodeFrameBytes(AfskModem.demodulatePcm(noisy)))
    }

    @Test
    fun compassShortestArcAngleUnwrapperNeverSpinsBackwardsAcrossNorth() {
        assertEquals(365f, RfLabMath.unwrapAngleShortestArc(355f, 5f), 0.01f)
        assertEquals(-5f, RfLabMath.unwrapAngleShortestArc(5f, 355f), 0.01f)
        assertEquals(723f, RfLabMath.unwrapAngleShortestArc(718f, 3f), 0.01f)
    }

    @Test
    fun simpleModeCopyContainsZeroBannedTechnicalJargon() {
        val banned = listOf(
            "SF7", "SF9", "SF11", "LoRa", "RSSI", "SNR", "dBm", "дБм", "MTU", "UART", "CRC-16", "AEAD",
            "X25519", "HKDF", "Ratchet", "Zero-TOFU", "SAS", "EMCON", "Payload", "UTF-8", "TTL", "NVS", "ADC",
            "AFSK", "FSK", "Smaz", "CL-RU", "Codec2",
        )
        for (phrase in HumanCopy.allSimplePhrasesForGuard()) {
            for (word in banned) {
                val rx = Regex("""(?<![\w-])${Regex.escape(word)}(?![\w])""")
                assertFalse("Banned term '$word' leaked into Simple copy: '$phrase'", rx.containsMatchIn(phrase))
            }
        }
    }

    @Test
    fun allBuiltInMaterialSchemesMeetWcagContrast() {
        val seeds = listOf(
            ThemeSeed.BaselineM3,
            ThemeSeed.CyberTactical,
            ThemeSeed.Ocean,
            ThemeSeed.MonoOrange,
            ThemeSeed.ForestOps,
            ThemeSeed.AmberRescue,
            ThemeSeed.NightVisionPnv,
        )
        for (seed in seeds) {
            for (dark in listOf(false, true)) {
                for (pureBlack in if (dark) listOf(false, true) else listOf(false)) {
                    for (hiContrast in listOf(false, true)) {
                        val base = staticColorSchemeFor(seed, dark, pureBlackDark = pureBlack)
                        val s = if (hiContrast && seed != ThemeSeed.NightVisionPnv) applyHighContrast(base, dark) else base
                        val pairs = listOf(
                            "primary" to (s.primary to s.onPrimary),
                            "primaryContainer" to (s.primaryContainer to s.onPrimaryContainer),
                            "secondary" to (s.secondary to s.onSecondary),
                            "secondaryContainer" to (s.secondaryContainer to s.onSecondaryContainer),
                            "tertiary" to (s.tertiary to s.onTertiary),
                            "tertiaryContainer" to (s.tertiaryContainer to s.onTertiaryContainer),
                            "error" to (s.error to s.onError),
                            "errorContainer" to (s.errorContainer to s.onErrorContainer),
                            "surface" to (s.surface to s.onSurface),
                            "surfaceContainer" to (s.surfaceContainer to s.onSurface),
                            "inverseSurface" to (s.inverseSurface to s.inverseOnSurface),
                        )
                        for ((name, pair) in pairs) {
                            val ratio = contrastRatio(pair.first, pair.second)
                            assertTrue(
                                "Low contrast ($ratio < 4.5) in $seed dark=$dark amoled=$pureBlack hiContrast=$hiContrast for $name",
                                ratio >= 4.5f,
                            )
                        }
                    }
                }
            }
        }
    }

    @Test
    fun identiconLinkBudgetAstroBarometerGpxDtmfAndPersonalizationWork() {
        val g1 = RfLabMath.identiconGrid("123456")
        assertEquals(6, g1.size)
        assertTrue(g1.all { it.size == 6 })
        assertEquals(g1, RfLabMath.identiconGrid("123456"))

        val lb7 = RfLabMath.linkBudget(sf = 7)
        val lb9 = RfLabMath.linkBudget(sf = 9)
        val lb11 = RfLabMath.linkBudget(sf = 11)
        assertTrue(lb11.maxRangeKm > lb9.maxRangeKm && lb9.maxRangeKm > lb7.maxRangeKm)

        val cal = java.util.Calendar.getInstance(java.util.TimeZone.getTimeZone("UTC")).apply {
            set(2026, java.util.Calendar.JUNE, 21, 9, 0, 0)
        }
        val sun = AstronomicalCalc.compute(55.7558, 37.6173, cal.timeInMillis, tzOffsetHours = 3.0)
        assertTrue(sun.isDaylight)
        assertTrue(sun.solarAzimuthDeg in 0.0..360.0)

        assertEquals(0.0, BarometerMath.pressureToAltitudeMeters(1013.25, 1013.25), 0.5)
        assertTrue(BarometerMath.weatherTrendLabel(990.0).contains("шторм", ignoreCase = true))

        val route = listOf(GpsPoint(55.75, 37.61), GpsPoint(55.77, 37.63))
        assertTrue(GpxExporter.routeDistanceMeters(route) > 1500.0)
        val xml = GpxExporter.buildGpxXml("Маршрут & Тест", listOf(FieldMarker("m1", "camp", 55.75, 37.61)), route)
        assertTrue(xml.contains("<gpx version=\"1.1\""))
        assertTrue(xml.contains("Маршрут &amp; Тест"))

        assertEquals(697.0 to 1209.0, DtmfAndSirenSynth.dtmfFreqPair('1'))
        assertTrue(DtmfAndSirenSynth.synthesizeRescueWhistleBurst(300).any { kotlin.math.abs(it.toInt()) > 10000 })

        assertEquals(4, MissionPreset.entries.size)
        assertEquals(3, CompassTargetKind.entries.size)
        assertEquals(2, TransportKind.entries.size)
        assertEquals(18, WallpaperCatalog.allBuiltInOptions.size)
        assertEquals(6, EmojiCatalog.categories.size)
        assertEquals(3, AppFontChoice.entries.size)
        assertEquals(5, AutoLockTimeout.entries.size)

        val sanitized = UserProfileData.sanitize("  Алексей Волков  ", "@Ops!@#99", "A".repeat(200), " /avatar.jpg ")
        assertEquals("Алексей Волков", sanitized.nickname)
        assertEquals("ops99", sanitized.username)
        assertEquals(160, sanitized.bio.length)
        assertEquals("АВ", sanitized.initials)

        val contacts = ContactBookCodec.addContact(emptyList(), "Иван", "NODE-2", "Перевал")
        val verified = ContactBookCodec.markVerified(contacts, contacts.first().id)
        assertEquals(ContactTrustState.Verified, verified.first().trust)
        val blocked = ContactBookCodec.toggleBlock(verified, verified.first().id)
        assertEquals(ContactTrustState.Blocked, blocked.first().trust)
        assertEquals(ContactTrustState.Blocked, ContactBookCodec.decode(ContactBookCodec.encode(blocked)).first().trust)

        val sunset = WallpaperCatalog.byId("gradient-sunset")!!
        val mapWithDirect = WallpaperCatalog.withChannelOverride("{}", "direct", sunset)
        assertEquals("gradient-sunset", WallpaperCatalog.resolveForChannel("topo", mapWithDirect, "direct").id)
        assertEquals(WallpaperKind.Gradient, ChatWallpaperSpec.decode(sunset.encode()).kind)

        assertTrue(PersonalizationCopy.allLabelsForGuard().isNotEmpty())
    }
}
