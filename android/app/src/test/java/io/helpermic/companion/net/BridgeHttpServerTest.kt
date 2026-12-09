package io.helpermic.companion.net

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import java.net.Socket
import java.util.concurrent.atomic.AtomicInteger

class BridgeHttpServerTest {
    private val token = "ab".repeat(32)
    private lateinit var server: BridgeHttpServer
    private val calls = AtomicInteger()

    @Before fun start() {
        server = BridgeHttpServer(token, port = 0, handler = {
            calls.incrementAndGet()
            BridgeHttpServer.Response(200, "{\"received\":${it.body.size}}")
        }, socketTimeoutMs = 250, requestDeadlineMs = 600)
        server.start()
    }

    @After fun stop() { server.close() }

    @Test fun permitsAuthenticatedHealthAndBoundedAudio() {
        assertTrue(send(get()).startsWith("HTTP/1.1 200"))
        val request = "POST /v1/jobs HTTP/1.1\r\nHost: phone\r\nAuthorization: Bearer $token\r\nContent-Type: audio/wav\r\nContent-Length: 4\r\n\r\ntest"
        val response = send(request)
        assertTrue(response.startsWith("HTTP/1.1 200"))
        assertTrue(response.endsWith("{\"received\":4}"))
        assertEquals(2, calls.get())
    }

    @Test fun rejectsWrongTokenBeforeReadingBody() {
        val response = send("POST /v1/jobs HTTP/1.1\r\nHost: phone\r\nAuthorization: Bearer wrong\r\nContent-Type: audio/wav\r\nContent-Length: 500000\r\n\r\n")
        assertTrue(response.startsWith("HTTP/1.1 401"))
        assertEquals(0, calls.get())
    }

    @Test fun rejectsOversizedBodyBeforeAllocatingOrWaitingForIt() {
        val response = send(postHeaders("Content-Length: 960045\r\n"))
        assertTrue(response.startsWith("HTTP/1.1 413"))
        assertEquals(0, calls.get())
    }

    @Test fun rejectsBrowserOriginAndUnsupportedMethod() {
        assertTrue(send(get("Origin: https://evil.example\r\n")).startsWith("HTTP/1.1 403"))
        assertTrue(send(get().replace("GET", "DELETE")).startsWith("HTTP/1.1 405"))
        assertEquals(0, calls.get())
    }

    @Test fun rejectsConflictingLengthAndTransferEncoding() {
        assertTrue(send(postHeaders("Content-Length: 0\r\nContent-Length: 1\r\n")).startsWith("HTTP/1.1 400"))
        assertTrue(send(postHeaders("Content-Length: 0\r\nTransfer-Encoding: chunked\r\n")).startsWith("HTTP/1.1 400"))
        assertTrue(send(postHeaders("Content-Length: -1\r\n")).startsWith("HTTP/1.1 400"))
        assertEquals(0, calls.get())
    }

    @Test fun rejectsMissingLengthAndWrongContentType() {
        assertTrue(send(postHeaders("")).startsWith("HTTP/1.1 411"))
        assertTrue(send(postHeaders("Content-Length: 0\r\n").replace("audio/wav", "application/json")).startsWith("HTTP/1.1 415"))
        assertEquals(0, calls.get())
    }

    @Test fun timesOutAnIncompleteBody() {
        val response = send(postHeaders("Content-Length: 20\r\n") + "short")
        assertTrue(response.startsWith("HTTP/1.1 408"))
        assertEquals(0, calls.get())
    }

    @Test fun rejectsOversizedHeaders() {
        assertTrue(send(get("X-Large: ${"x".repeat(2200)}\r\n")).startsWith("HTTP/1.1 431"))
        assertEquals(0, calls.get())
    }

    @Test fun supportsEmptyIdempotentAckAndClosesConnection() {
        val response = send("POST /v1/inbox/${"a".repeat(32)}/ack HTTP/1.1\r\nHost: phone\r\nAuthorization: Bearer $token\r\nContent-Length: 0\r\n\r\n")
        assertTrue(response.startsWith("HTTP/1.1 200"))
        assertTrue(response.contains("Connection: close\r\n"))
        assertFalse(response.contains(token))
    }

    private fun get(extra: String = "") = "GET /v1/health HTTP/1.1\r\nHost: phone\r\nAuthorization: Bearer $token\r\n$extra\r\n"
    private fun postHeaders(extra: String) = "POST /v1/jobs HTTP/1.1\r\nHost: phone\r\nAuthorization: Bearer $token\r\nContent-Type: audio/wav\r\n$extra\r\n"
    private fun send(request: String): String = Socket("127.0.0.1", server.boundPort).use { socket ->
        socket.soTimeout = 2_500
        socket.getOutputStream().apply { write(request.toByteArray(Charsets.US_ASCII)); flush() }
        socket.getInputStream().readBytes().toString(Charsets.UTF_8)
    }
}
