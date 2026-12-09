package io.helpermic.companion.net

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.async
import kotlinx.coroutines.runBlocking
import okhttp3.OkHttpClient
import okhttp3.mockwebserver.MockResponse
import okhttp3.mockwebserver.MockWebServer
import okhttp3.mockwebserver.SocketPolicy
import org.json.JSONObject
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import java.io.IOException
import java.net.InetAddress
import java.net.Socket
import java.net.SocketException
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import javax.net.SocketFactory

class StickSetupExchangeTest {
    private lateinit var server: MockWebServer
    private val secret = "test-hotspot-password"
    private val token = "ab".repeat(32)

    @Before fun start() { server = MockWebServer().apply { start() } }
    @After fun stop() { server.shutdown() }

    @Test fun inspectingAndCheckingAgainNeverSubmitHotspotCredentials() = runBlocking {
        repeat(2) { server.enqueue(MockResponse().setBody(identity())) }
        val exchange = exchange()
        repeat(2) {
            assertEquals("HelperMic", exchange.inspect().device)
            val request = server.takeRequest(2, TimeUnit.SECONDS)!!
            assertEquals("GET", request.method)
            assertEquals("/api/info", request.path)
            assertEquals(0L, request.bodySize)
            assertNull(request.getHeader("Authorization"))
        }
        assertEquals(2, server.requestCount)
    }

    @Test fun provisioningChecksIdentityThenSendsCredentialsOnceToTheSameOrigin() = runBlocking {
        server.enqueue(MockResponse().setBody(identity()))
        server.enqueue(MockResponse().setBody("{\"ok\":true,\"protocol\":1}"))
        val guards = AtomicInteger()
        exchange(guard = { guards.incrementAndGet() }).provision("Phone hotspot", secret, token)

        val inspect = server.takeRequest(2, TimeUnit.SECONDS)!!
        val provision = server.takeRequest(2, TimeUnit.SECONDS)!!
        assertEquals("GET", inspect.method)
        assertEquals("/api/info", inspect.path)
        assertEquals(0L, inspect.bodySize)
        assertEquals("POST", provision.method)
        assertEquals("/api/provision", provision.path)
        assertEquals(inspect.requestUrl!!.host, provision.requestUrl!!.host)
        assertEquals(inspect.requestUrl!!.port, provision.requestUrl!!.port)
        val payload = JSONObject(provision.body.readUtf8())
        assertEquals("Phone hotspot", payload.getString("ssid"))
        assertEquals(secret, payload.getString("password"))
        assertEquals(token, payload.getString("token"))
        assertEquals(2, guards.get())
        assertEquals(2, server.requestCount)
    }

    @Test fun malformedOrWrongDeviceIdentityNeverReceivesCredentials() = runBlocking {
        val invalidIdentities = listOf(
            "not JSON",
            identity(device = "HelperMic-compatible"),
            identity(protocol = 2),
            identity(mode = "station"),
            identity(mac = "not-a-mac-address"),
            "{\"protocol\":\"1\",\"device\":\"HelperMic\",\"mode\":\"setup\",\"device_id\":\"AA:BB:CC:DD:EE:FF\"}",
            "{\"protocol\":1.5,\"device\":\"HelperMic\",\"mode\":\"setup\",\"device_id\":\"AA:BB:CC:DD:EE:FF\"}",
            "{\"protocol\":1,\"device\":\"HelperMic\"}",
        )
        for (body in invalidIdentities) {
            server.enqueue(MockResponse().setBody(body))
            assertTrue(runCatching { exchange().provision("Phone hotspot", secret, token) }.isFailure)
            val request = server.takeRequest(2, TimeUnit.SECONDS)!!
            assertEquals("GET", request.method)
            assertEquals(0L, request.bodySize)
        }
        assertEquals(invalidIdentities.size, server.requestCount)
    }

    @Test fun redirectsCannotMoveTheSetupExchangeToAnotherRoute() = runBlocking {
        server.enqueue(MockResponse().setResponseCode(307).addHeader("Location", server.url("/collect")))
        val error = runCatching { exchange().provision("Phone hotspot", secret, token) }.exceptionOrNull()
        assertTrue(error is IOException)
        val request = server.takeRequest(2, TimeUnit.SECONDS)!!
        assertEquals("/api/info", request.path)
        assertEquals("GET", request.method)
        assertEquals(1, server.requestCount)
    }

    @Test fun aLostSelectedNetworkDoesNotFallBackOrSendCredentials() = runBlocking {
        val lostNetwork = IOException("The selected setup network is gone")
        val firstFailure = runCatching {
            exchange(guard = { throw lostNetwork }).provision("Phone hotspot", secret, token)
        }.exceptionOrNull()
        assertSame(lostNetwork, firstFailure)
        assertEquals(0, server.requestCount)

        server.enqueue(MockResponse().setBody(identity()))
        val guards = AtomicInteger()
        val secondFailure = runCatching {
            exchange(guard = { if (guards.incrementAndGet() == 2) throw lostNetwork })
                .provision("Phone hotspot", secret, token)
        }.exceptionOrNull()
        assertSame(lostNetwork, secondFailure)
        assertEquals(2, guards.get())
        assertEquals(1, server.requestCount)
        assertEquals("GET", server.takeRequest(2, TimeUnit.SECONDS)!!.method)
    }

    @Test fun deniedBoundSocketDoesNotRetryWithAnUnboundClient() = runBlocking {
        val attempts = AtomicInteger()
        val denied = SocketException("socket failed: EPERM (Operation not permitted)")
        val boundFactory = object : SocketFactory() {
            private fun fail(): Nothing { attempts.incrementAndGet(); throw denied }
            override fun createSocket(): Socket = fail()
            override fun createSocket(host: String, port: Int): Socket = fail()
            override fun createSocket(host: String, port: Int, local: InetAddress, localPort: Int): Socket = fail()
            override fun createSocket(host: InetAddress, port: Int): Socket = fail()
            override fun createSocket(host: InetAddress, port: Int, local: InetAddress, localPort: Int): Socket = fail()
        }
        val client = OkHttpClient.Builder().socketFactory(boundFactory).build()
        val error = runCatching { exchange(client).provision("Phone hotspot", secret, token) }.exceptionOrNull()
        // Coroutine stack-trace recovery may copy a Throwable across the HTTP
        // callback boundary; its type, meaning and routing outcome are stable.
        assertTrue(error is SocketException)
        assertEquals(denied.message, error!!.message)
        assertTrue(SetupNetworkErrors.isPermissionDenied(error))
        assertEquals(1, attempts.get())
        assertEquals(0, server.requestCount)
    }

    @Test fun aLostPostResponseDoesNotRepeatCredentialSubmission() = runBlocking {
        server.enqueue(MockResponse().setBody(identity()))
        server.enqueue(MockResponse().setSocketPolicy(SocketPolicy.DISCONNECT_AFTER_REQUEST))
        val error = runCatching { exchange().provision("Phone hotspot", secret, token) }.exceptionOrNull()
        assertTrue(error is IOException)
        assertEquals("GET", server.takeRequest(2, TimeUnit.SECONDS)!!.method)
        assertEquals("POST", server.takeRequest(2, TimeUnit.SECONDS)!!.method)
        assertEquals(2, server.requestCount)
    }

    @Test fun cancellationWhileInspectingCannotContinueToCredentialSubmission() = runBlocking {
        server.enqueue(MockResponse().setSocketPolicy(SocketPolicy.NO_RESPONSE))
        val setup = async(start = CoroutineStart.UNDISPATCHED) {
            exchange().provision("Phone hotspot", secret, token)
        }
        val request = server.takeRequest(2, TimeUnit.SECONDS)!!
        assertEquals("GET", request.method)
        setup.cancel(CancellationException("user left setup"))
        assertTrue(runCatching { setup.await() }.exceptionOrNull() is CancellationException)
        assertEquals(1, server.requestCount)
    }

    private fun exchange(client: OkHttpClient = OkHttpClient(), guard: () -> Unit = {}) =
        StickSetupExchange(client, server.url("/"), guard)

    private fun identity(
        protocol: Int = 1,
        device: String = "HelperMic",
        mode: String = "setup",
        mac: String = "AA:BB:CC:DD:EE:FF",
    ): String = JSONObject().put("protocol", protocol).put("device", device)
        .put("version", "0.4.1").put("mode", mode).put("device_id", mac).toString()
}
