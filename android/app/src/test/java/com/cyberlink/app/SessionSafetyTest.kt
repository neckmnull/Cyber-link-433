package com.cyberlink.app

import com.cyberlink.app.core.ApiReply
import com.cyberlink.app.core.ClRuCodec
import com.cyberlink.app.core.CyberLinkTransport
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.core.MsgStatus
import com.cyberlink.app.core.NodeState
import com.cyberlink.app.core.RadioMessage
import com.cyberlink.app.core.TransportKind
import com.cyberlink.app.core.VaultState
import com.cyberlink.app.ui.RadioSessionController
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.async
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** Late answers, other radios and odd numbers must not open, misdirect or misreport anything. */
class SessionSafetyTest {

    private class ScriptedRadio : CyberLinkTransport {
        override val kind = TransportKind.Wifi
        override val label = "Wi-Fi (test)"
        override var hasSession = true
        var now = NodeState(node = 1, peer = 2, vault = VaultState.Armed, e2ee = true, peerFp = "AAAA", lastRxS = 15)
        var down = false
        var hold: CompletableDeferred<Unit>? = null
        val posts = mutableListOf<String>()

        override suspend fun state(): NodeState {
            if (down) error("Wi-Fi off")
            val answer = now // written now, may arrive much later
            hold?.let { hold = null; it.await() }
            return answer
        }

        override suspend fun post(path: String, params: Map<String, String>): ApiReply {
            posts += path
            return ApiReply(true, 200, "OK")
        }

        override fun clearSession() {
            hasSession = false
        }

        fun receives(vararg messages: RadioMessage) {
            now = now.copy(msgs = messages.toList())
        }
    }

    private val radio = ScriptedRadio()
    private val controller = RadioSessionController(createWifiTransport = { _, _ -> radio })
    private val shown get() = controller.ui.value.nodeState!!
    private val unread get() = shown.unreadCount(controller.ui.value.readRxIds)
    private fun rx(id: Int, text: String) = RadioMessage(id, MsgStatus.Rx, text)

    @Test
    fun lateAnswerDoesNotUnlock() = runBlocking {
        radio.receives(rx(4, "private"))
        controller.pollOnce()
        val gate = CompletableDeferred<Unit>()
        radio.hold = gate
        val slow = async(start = CoroutineStart.UNDISPATCHED) { controller.pollOnce() }
        radio.now = NodeState(vault = VaultState.Locked)
        controller.lockSessionNow()
        gate.complete(Unit)
        slow.await()
        assertEquals(VaultState.Locked, shown.vault)
        assertTrue(shown.msgs.isEmpty())
    }

    @Test
    fun erasedRadioIsClosedEvenWithoutWifi() = runBlocking {
        controller.pollOnce()
        radio.down = true
        controller.executeZeroize()
        assertEquals(VaultState.Zeroized, shown.vault)
    }

    @Test
    fun queueNeverGoesToAnotherRadio() = runBlocking {
        controller.pollOnce()
        controller.enqueueMessage("A only")
        radio.now = radio.now.copy(peerFp = "BBBB")
        controller.pollOnce()
        controller.pollOnce()
        assertTrue(radio.posts.toString(), radio.posts.isEmpty())
        controller.enqueueMessage("B only")
        controller.pollOnce()
        assertEquals(listOf("/api/send"), radio.posts)
    }

    @Test
    fun openSosIsNotThePositionOfTheFriend() = runBlocking {
        radio.receives(
            rx(1, ClRuCodec.geoEncode(55.0, 37.0)),
            RadioMessage(2, MsgStatus.SosRx, ClRuCodec.geoEncode(11.0, 10.0)),
        )
        controller.pollOnce()
        assertEquals(55.0, controller.peerGeo()!!.lat, 0.0001)
    }

    @Test
    fun oddTimeIsNoData() {
        for (value in listOf("-1", "4294967296", "1.5", "\"bad\"", "true", "null")) {
            val state = NodeState.fromJson("""{"vault":"Armed","e2ee":true,"last_rx_s":$value}""")
            assertEquals(value, "ещё не слышали", HumanCopy.peerStatus(state, null).second)
        }
        val good = NodeState.fromJson("""{"vault":"Armed","e2ee":true,"last_rx_s":0}""")
        assertEquals("на связи", HumanCopy.peerStatus(good, null).second)
    }

    @Test
    fun unreadSurvivesFirstMessageAndNumberOverflow() = runBlocking {
        controller.pollOnce()
        radio.receives(rx(65535, "first"))
        controller.pollOnce()
        assertEquals(1, unread)
        controller.updateUi { it.copy(readRxIds = it.nodeState?.rxIds()) }
        radio.receives(rx(65535, "first"), rx(0, "second"), rx(1, "third"))
        controller.pollOnce()
        assertEquals(2, unread)
    }
}
