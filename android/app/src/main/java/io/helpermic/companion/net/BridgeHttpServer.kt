package io.helpermic.companion.net

import java.io.BufferedInputStream
import java.io.ByteArrayOutputStream
import java.io.EOFException
import java.io.IOException
import java.net.InetSocketAddress
import java.net.ServerSocket
import java.net.Socket
import java.nio.charset.StandardCharsets
import java.security.MessageDigest
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit

/** Small one-request-per-connection HTTP endpoint with explicit limits at every boundary. */
class BridgeHttpServer(
    @Volatile private var token: String,
    private val port: Int = 8765,
    private val handler: (Request) -> Response,
    private val onAuthenticated: () -> Unit = {},
    private val onFailure: (String) -> Unit = {},
    private val socketTimeoutMs: Int = 8_000,
    private val requestDeadlineMs: Long = 20_000,
) : AutoCloseable {
    data class Request(val method: String, val path: String, val headers: Map<String, String>, val body: ByteArray)
    data class Response(val status: Int, val json: String)

    private val clients = ConcurrentHashMap.newKeySet<Socket>()
    private val workers = ThreadPoolExecutor(4, 4, 0, TimeUnit.SECONDS, ArrayBlockingQueue(8)) { task ->
        Thread(task, "HelperMic HTTP client").apply { isDaemon = true }
    }
    @Volatile private var listener: ServerSocket? = null
    val boundPort: Int get() = listener?.localPort ?: 0
    fun updatePairingToken(next: String) {
        require(next.matches(Regex("[0-9a-f]{64}")))
        token = next
    }

    @Synchronized fun start() {
        check(listener == null) { "Сервер уже запущен" }
        require(token.matches(Regex("[0-9a-f]{64}")))
        val server = ServerSocket().apply {
            reuseAddress = true
            bind(InetSocketAddress("0.0.0.0", port), 8)
        }
        listener = server
        Thread({
            while (!server.isClosed) {
                try {
                    val client = server.accept().apply { soTimeout = socketTimeoutMs; tcpNoDelay = true }
                    clients.add(client)
                    try {
                        workers.execute { client.use { serve(it) }; clients.remove(client) }
                    } catch (_: RejectedExecutionException) {
                        clients.remove(client)
                        client.close()
                    }
                } catch (_: IOException) {
                    if (!server.isClosed) onFailure("Прервано ожидание подключения стика")
                }
            }
        }, "HelperMic HTTP listener").apply { isDaemon = true; start() }
    }

    private fun serve(socket: Socket) {
        try {
            val input = BufferedInputStream(socket.getInputStream(), 8_192)
            val deadline = System.nanoTime() + TimeUnit.MILLISECONDS.toNanos(requestDeadlineMs)
            val first = readLine(input, 256, deadline)
            val parts = first.split(' ')
            if (parts.size != 3 || parts[2] !in listOf("HTTP/1.1", "HTTP/1.0")) throw HttpError(400)
            val method = parts[0]
            if (method !in listOf("GET", "POST")) throw HttpError(405)
            val path = parts[1]
            if (!path.matches(Regex("/[A-Za-z0-9/_-]*"))) throw HttpError(400)
            val headers = linkedMapOf<String, String>()
            var total = first.length
            while (true) {
                val line = readLine(input, 2_048, deadline)
                total += line.length + 2
                if (total > 8_192 || headers.size > 32) throw HttpError(431)
                if (line.isEmpty()) break
                val colon = line.indexOf(':')
                if (colon < 1 || line.first().isWhitespace()) throw HttpError(400)
                val name = line.substring(0, colon).lowercase(java.util.Locale.US)
                if (!name.matches(Regex("[a-z0-9-]+"))) throw HttpError(400)
                if (headers.containsKey(name)) throw HttpError(400)
                headers[name] = line.substring(colon + 1).trim()
            }
            // Browser-originated requests are never part of the device protocol.
            if (headers.containsKey("origin")) throw HttpError(403)
            if (headers.containsKey("transfer-encoding")) throw HttpError(400)
            val pairingRequest = method == "POST" && path == "/v1/pair"
            val authorization = headers["authorization"].orEmpty().toByteArray(StandardCharsets.US_ASCII)
            val expected = "Bearer $token".toByteArray(StandardCharsets.US_ASCII)
            if (!pairingRequest && !MessageDigest.isEqual(authorization, expected)) throw HttpError(401)
            val bodySize = headers["content-length"]?.let {
                if (!it.matches(Regex("[0-9]{1,9}"))) throw HttpError(400)
                it.toInt()
            } ?: if (method == "POST") throw HttpError(411) else 0
            if (bodySize > MAX_BODY) throw HttpError(413)
            if (method == "GET" && bodySize != 0) throw HttpError(400)
            if (method == "GET" && path.startsWith("/v1/notes/") && !path.matches(Regex("/v1/notes/[0-9a-f]{32}"))) throw HttpError(400)
            if (method == "POST") {
                val isAck = path.matches(Regex("/v1/inbox/[0-9a-f]{32}/ack"))
                val chatAction = path in listOf("/v1/chats/new", "/v1/chats/resume", "/v1/chats/quick") ||
                    path.matches(Regex("/v1/chats/[0-9a-f]{32}/select"))
                if (pairingRequest) {
                    if (bodySize > 512) throw HttpError(413)
                    if (headers["content-type"]?.substringBefore(';')?.trim()?.lowercase(java.util.Locale.US) != "application/json")
                        throw HttpError(415)
                } else if (isAck || chatAction) {
                    if (bodySize != 0) throw HttpError(400)
                } else if (path != "/v1/jobs" ||
                    headers["content-type"]?.substringBefore(';')?.trim()?.lowercase(java.util.Locale.US) != "audio/wav") {
                    throw HttpError(if (path != "/v1/jobs") 404 else 415)
                }
            }
            val expect = headers["expect"]
            if (expect != null) {
                if (!expect.equals("100-continue", ignoreCase = true)) throw HttpError(417)
                socket.getOutputStream().apply { write("HTTP/1.1 100 Continue\r\n\r\n".toByteArray()); flush() }
            }
            val body = ByteArray(bodySize)
            var at = 0
            while (at < body.size) {
                if (System.nanoTime() > deadline) throw HttpError(408)
                val count = input.read(body, at, body.size - at)
                if (count < 0) throw HttpError(400)
                at += count
            }
            onAuthenticated()
            respond(socket, handler(Request(method, path, headers, body)))
        } catch (error: HttpError) {
            runCatching { respond(socket, Response(error.status, "{\"error\":\"${errorMessage(error.status)}\"}")) }
        } catch (_: java.net.SocketTimeoutException) {
            runCatching { respond(socket, Response(408, "{\"error\":\"Request timed out\"}")) }
        } catch (_: EOFException) {
            // Peer closed a partial request; there is no useful response to write.
        } catch (_: IOException) {
            // A disconnected device will retry health/polling on its next connection.
        } catch (_: Exception) {
            runCatching { respond(socket, Response(500, "{\"error\":\"Internal bridge error\"}")) }
        }
    }

    private fun readLine(input: BufferedInputStream, limit: Int, deadline: Long): String {
        val out = ByteArrayOutputStream()
        while (true) {
            if (System.nanoTime() > deadline) throw HttpError(408)
            val value = input.read()
            if (value < 0) throw EOFException()
            if (value == 10) {
                val bytes = out.toByteArray()
                if (bytes.isEmpty() || bytes.last() != 13.toByte()) throw HttpError(400)
                return String(bytes, 0, bytes.size - 1, StandardCharsets.US_ASCII)
            }
            if (value == 0 || value > 127) throw HttpError(400)
            out.write(value)
            if (out.size() > limit) throw HttpError(431)
        }
    }

    private fun respond(socket: Socket, response: Response) {
        val body = response.json.toByteArray(StandardCharsets.UTF_8)
        require(body.size <= 16_384) { "Bridge response exceeds protocol limit" }
        val header = "HTTP/1.1 ${response.status} ${reason(response.status)}\r\n" +
            "Content-Type: application/json; charset=utf-8\r\nContent-Length: ${body.size}\r\n" +
            "Cache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n\r\n"
        socket.getOutputStream().apply { write(header.toByteArray(StandardCharsets.US_ASCII)); write(body); flush() }
    }

    @Synchronized override fun close() {
        runCatching { listener?.close() }
        listener = null
        clients.forEach { runCatching { it.close() } }
        clients.clear()
        workers.shutdownNow()
    }

    private class HttpError(val status: Int) : Exception()
    companion object {
        const val MAX_BODY = 960_044
        private fun reason(status: Int) = when (status) {
            200 -> "OK"; 202 -> "Accepted"; 400 -> "Bad Request"; 401 -> "Unauthorized"
            403 -> "Forbidden"; 404 -> "Not Found"; 405 -> "Method Not Allowed"; 408 -> "Request Timeout"
            409 -> "Conflict"; 411 -> "Length Required"; 413 -> "Payload Too Large"
            415 -> "Unsupported Media Type"; 417 -> "Expectation Failed"; 429 -> "Too Many Requests"
            431 -> "Request Header Fields Too Large"; 503 -> "Service Unavailable"; else -> "Server Error"
        }
        private fun errorMessage(status: Int) = when (status) {
            401 -> "Pairing required"; 403 -> "Browser requests are not supported"
            413 -> "Recording exceeds 30 seconds"; 415 -> "Expected audio/wav"
            else -> reason(status)
        }
    }
}
