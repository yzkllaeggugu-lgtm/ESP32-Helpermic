package io.helpermic.companion.net.bluetooth

import io.helpermic.companion.net.BridgeHttpServer
import org.json.JSONObject
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder

class BluetoothPhoneSessionTest {
    private val token = "ab".repeat(32)
    private val address = "AA:BB:CC:DD:EE:FF"

    @Test fun helloContainsOnlyThePairingTokenAndProtocolMetadata() {
        val frame = BluetoothPhoneSession(token, address).hello()
        assertEquals(setOf("v", "type", "id", "length", "token"), frame.header.keys().asSequence().toSet())
        assertEquals(token, frame.header.getString("token"))
        assertEquals("hello", frame.header.getString("type"))
        assertEquals(0, frame.body.size)
    }

    @Test fun aBluetoothBondCannotSubstituteForTheCorrectApplicationHandshake() {
        val session = BluetoothPhoneSession(token, address)
        val health = request(1)
        assertThrows(IOException::class.java) { session.validateRequestHeader(health.header, 0) }
        assertThrows(IOException::class.java) { session.acceptHelloAck(ack("11:22:33:44:55:66")) }
        assertThrows(IOException::class.java) { session.validateRequestHeader(health.header, 0) }

        val denied = ack().also { it.header.put("ok", false).put("error", "Hold B for Bluetooth setup") }
        assertThrows(IOException::class.java) { session.acceptHelloAck(denied) }
        assertThrows(IOException::class.java) { session.validateRequestHeader(health.header, 0) }
    }

    @Test fun theAcknowledgedDeviceMustMatchTheSelectedBondRegardlessOfMacCase() {
        val session = BluetoothPhoneSession(token, address.lowercase())
        session.validateHelloAckHeader(ack().header, 0)
        assertEquals("HelperMic", session.acceptHelloAck(ack()).device)
        session.validateRequestHeader(request(1).header, 0)
    }

    @Test fun unauthenticatedAudioIsRejectedBeforeItsBodyIsRead() {
        val header = request(1, "POST", "/v1/jobs", "audio/wav", ByteArray(0)).header.put("length", 960044)
        val encoded = header.toString().toByteArray()
        val prefix = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(encoded.size).array()
        val input = ByteArrayInputStream(prefix + encoded + byteArrayOf(1, 2, 3))
        val session = BluetoothPhoneSession(token, address)
        assertThrows(IOException::class.java) {
            BluetoothFrameCodec.read(input, session::validateRequestHeader)
        }
        assertEquals(3, input.available())
    }

    @Test fun audioIsDispatchedOnceAndAnOldRequestIdCannotReplayThePost() {
        val session = authenticated()
        val hex = javaClass.getResourceAsStream("/bluetooth/wav_request.hex")!!.bufferedReader().use { it.readText() }
            .filterNot(Char::isWhitespace)
        val body = BluetoothFrameCodec.read(ByteArrayInputStream(hex.chunked(2).map { it.toInt(16).toByte() }.toByteArray())).body
        val frame = request(1, "POST", "/v1/jobs", "audio/wav", body)
        var calls = 0
        val handler: (BridgeHttpServer.Request) -> BridgeHttpServer.Response = {
            calls++
            assertEquals("POST", it.method)
            assertEquals("/v1/jobs", it.path)
            assertArrayEquals(body, it.body)
            BridgeHttpServer.Response(202, "{\"id\":\"${"a".repeat(32)}\"}")
        }
        val response = session.handle(frame, handler)
        assertEquals(1, calls)
        assertEquals(1, response.header.getInt("id"))
        assertEquals(202, response.header.getInt("status"))
        assertEquals(response.body.size, response.header.getInt("length"))
        assertThrows(IOException::class.java) { session.handle(frame, handler) }
        assertEquals(1, calls)
    }

    @Test fun invalidRoutesAndPayloadDeclarationsNeverReachTheJobHandler() {
        val invalid = listOf(
            request(1, "GET", "/v1/health", "", byteArrayOf(1)),
            request(1, "POST", "/v1/jobs", "application/json", byteArrayOf(1)),
            request(1, "POST", "/v1/health"),
            request(1, "GET", "/v1/jobs/not-an-id"),
            request(1, "GET", "https://external.example/v1/jobs"),
            request(1, "POST", "/v1/inbox/${"a".repeat(32)}/ack", "", byteArrayOf(1)),
        )
        for (frame in invalid) {
            val session = authenticated()
            var called = false
            assertThrows(IOException::class.java) {
                session.handle(frame) { called = true; BridgeHttpServer.Response(200, "{}") }
            }
            assertFalse(called)
        }
    }

    @Test fun aNewSessionRequiresAFreshHandshakeAndCannotInheritOldAuthorization() {
        val previous = authenticated()
        previous.handle(request(1)) { BridgeHttpServer.Response(200, "{}") }
        val reconnected = BluetoothPhoneSession(token, address)
        assertThrows(IOException::class.java) {
            reconnected.handle(request(1)) { BridgeHttpServer.Response(200, "{}") }
        }
        reconnected.acceptHelloAck(ack())
        val response = reconnected.handle(request(1)) { BridgeHttpServer.Response(200, "{}") }
        assertEquals(200, response.header.getInt("status"))
        assertTrue(response.body.isNotEmpty())
    }

    @Test fun authenticatedNotesEndpointsAreReadOnlyAndHaveValidatedIds() {
        val session = authenticated()
        val list = session.handle(request(1, "GET", "/v1/notes")) { incoming ->
            assertEquals("/v1/notes", incoming.path)
            BridgeHttpServer.Response(200, """{"notes":[]}""")
        }
        assertEquals(200, list.header.getInt("status"))
        val id = "a".repeat(32)
        val note = session.handle(request(2, "GET", "/v1/notes/$id")) { incoming ->
            assertEquals("/v1/notes/$id", incoming.path)
            BridgeHttpServer.Response(200, """{"id":"$id","title":"Test","body":"hello"}""")
        }
        assertEquals(200, note.header.getInt("status"))
        for (invalid in listOf(
            request(3, "GET", "/v1/notes/nothex"),
            request(3, "GET", "/v1/notes/$id", "", byteArrayOf(1)),
            request(3, "POST", "/v1/notes/$id")
        )) {
            assertThrows(IOException::class.java) {
                session.handle(invalid) { BridgeHttpServer.Response(200, "{}") }
            }
        }
    }

    private fun authenticated() = BluetoothPhoneSession(token, address).also { it.acceptHelloAck(ack()) }

    private fun ack(mac: String = address) = BluetoothFrame(JSONObject()
        .put("v", 1).put("type", "hello_ack").put("id", 0).put("length", 0)
        .put("ok", true).put("device", "HelperMic").put("version", "0.4.2").put("device_id", mac))

    private fun request(
        id: Int,
        method: String = "GET",
        path: String = "/v1/health",
        contentType: String = "",
        body: ByteArray = byteArrayOf(),
    ) = BluetoothFrame(JSONObject().put("v", 1).put("type", "request").put("id", id)
        .put("method", method).put("path", path).put("content_type", contentType).put("length", body.size), body)
}
