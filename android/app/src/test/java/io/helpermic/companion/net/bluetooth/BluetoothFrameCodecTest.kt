package io.helpermic.companion.net.bluetooth

import org.json.JSONObject
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertSame
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.io.InputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

class BluetoothFrameCodecTest {
    @Test fun readsTheSameGoldenFramesAsTheFirmware() {
        val hello = BluetoothFrameCodec.read(ByteArrayInputStream(fixture("hello")))
        assertEquals("hello", hello.header.getString("type"))
        assertEquals("ab".repeat(32), hello.header.getString("token"))
        assertEquals(0, hello.body.size)

        val ack = BluetoothFrameCodec.read(ByteArrayInputStream(fixture("hello_ack")))
        assertTrue(ack.header.getBoolean("ok"))
        assertEquals("AA:BB:CC:DD:EE:FF", ack.header.getString("device_id"))

        val health = BluetoothFrameCodec.read(ByteArrayInputStream(fixture("health_request")))
        assertEquals("/v1/health", health.header.getString("path"))
        assertEquals(1, health.header.getInt("id"))

        val response = BluetoothFrameCodec.read(ByteArrayInputStream(fixture("response_ru")))
        assertEquals("Привет, мир. Проверка шёпота.", JSONObject(response.body.toString(Charsets.UTF_8)).getString("transcript"))
        assertEquals(response.body.size, response.header.getInt("length"))

        val wav = BluetoothFrameCodec.read(ByteArrayInputStream(fixture("wav_request")))
        assertEquals(8044, wav.body.size)
        assertEquals("RIFF", wav.body.copyOfRange(0, 4).toString(Charsets.US_ASCII))
        assertEquals("audio/wav", wav.header.getString("content_type"))
    }

    @Test fun fragmentedReadsAndConsecutiveFramesDoNotLoseBoundaries() {
        val input = FragmentedInput(fixture("health_request") + fixture("response_ru"))
        val first = BluetoothFrameCodec.read(input)
        val second = BluetoothFrameCodec.read(input)
        assertEquals("request", first.header.getString("type"))
        assertEquals("response", second.header.getString("type"))
        assertEquals(-1, input.read())
    }

    @Test fun writingGoldenFramesPreservesMetadataAndExactBodyBytes() {
        for (name in listOf("hello", "hello_ack", "health_request", "response_ru", "wav_request")) {
            val original = BluetoothFrameCodec.read(ByteArrayInputStream(fixture(name)))
            val output = ByteArrayOutputStream()
            BluetoothFrameCodec.write(output, original)
            val actual = BluetoothFrameCodec.read(ByteArrayInputStream(output.toByteArray()))
            val keys = original.header.keys().asSequence().toSet()
            assertEquals(keys, actual.header.keys().asSequence().toSet())
            keys.forEach { assertEquals(original.header.get(it), actual.header.get(it)) }
            assertArrayEquals(original.body, actual.body)
        }
    }

    @Test fun aFullThirtySecondWavFitsWithoutTruncation() {
        val body = ByteArray(960044)
        ByteBuffer.wrap(body).order(ByteOrder.LITTLE_ENDIAN)
            .put("RIFF".toByteArray()).putInt(body.size - 8).put("WAVEfmt ".toByteArray())
            .putInt(16).putShort(1).putShort(1).putInt(16000).putInt(32000)
            .putShort(2).putShort(16).put("data".toByteArray()).putInt(body.size - 44)
        val output = ByteArrayOutputStream()
        BluetoothFrameCodec.write(output, BluetoothFrame(header(body.size), body))
        val decoded = BluetoothFrameCodec.read(ByteArrayInputStream(output.toByteArray()))
        assertEquals(BluetoothFrameCodec.MAX_BODY_BYTES, decoded.body.size)
        assertArrayEquals(body, decoded.body)
    }

    @Test fun oversizedOrEmptyHeaderLengthsAreRejectedBeforeReadingHeaders() {
        for (length in listOf(0, 1025, Int.MAX_VALUE, -1)) {
            val input = CountingInput(prefix(length))
            assertThrows(IOException::class.java) { BluetoothFrameCodec.read(input) }
            assertEquals(4, input.bytesRead)
        }
    }

    @Test fun malformedBodyLengthsAreRejectedBeforeReadingBodies() {
        for (length in listOf<Any>(-1, 960045, 4294967296L, 0.5, "4", true, JSONObject.NULL)) {
            val encoded = header(0).put("length", length).toString().toByteArray()
            val input = CountingInput(wire(encoded, ByteArray(4)))
            assertThrows(IOException::class.java) { BluetoothFrameCodec.read(input) }
            assertEquals(4 + encoded.size, input.bytesRead)
        }
    }

    @Test fun truncatedPrefixHeaderAndBodyAreNeverAcceptedAsFrames() {
        val valid = fixture("wav_request")
        val headerLength = ByteBuffer.wrap(valid, 0, 4).order(ByteOrder.LITTLE_ENDIAN).int
        for (end in listOf(0, 1, 3, 4, 4 + headerLength - 1, valid.size - 1)) {
            assertThrows(IOException::class.java) {
                BluetoothFrameCodec.read(ByteArrayInputStream(valid.copyOf(end)))
            }
        }
    }

    @Test fun malformedJsonAndInvalidUtf8DoNotReachHeaderAuthorization() {
        val invalidUtf8 = "{\"length\":0,\"x\":\"".toByteArray() + byteArrayOf(0xC3.toByte(), 0x28) + "\"}".toByteArray()
        val nulBeforeTrailingData = header(0).toString().toByteArray() + byteArrayOf(0) + "unparsed data".toByteArray()
        for (encoded in listOf("not JSON".toByteArray(), "[]".toByteArray(), invalidUtf8, nulBeforeTrailingData)) {
            var guardCalled = false
            assertThrows(IOException::class.java) {
                BluetoothFrameCodec.read(ByteArrayInputStream(wire(encoded))) { _, _ -> guardCalled = true }
            }
            assertTrue(!guardCalled)
        }
    }

    @Test fun authorizationAndRoleChecksRunBeforeAnyDeclaredBodyIsRead() {
        val encoded = header(960044).toString().toByteArray()
        val input = CountingInput(wire(encoded, byteArrayOf(1, 2, 3)))
        val rejected = IOException("Unauthenticated or mismatched session")
        val actual = assertThrows(IOException::class.java) {
            BluetoothFrameCodec.read(input) { _, length ->
                assertEquals(960044, length)
                throw rejected
            }
        }
        assertSame(rejected, actual)
        assertEquals(4 + encoded.size, input.bytesRead)
    }

    @Test fun invalidOutboundLengthsCannotWriteAPartialFrame() {
        val output = ByteArrayOutputStream()
        assertThrows(IOException::class.java) {
            BluetoothFrameCodec.write(output, BluetoothFrame(header(4), byteArrayOf(1, 2)))
        }
        assertEquals(0, output.size())
        assertThrows(IOException::class.java) {
            BluetoothFrameCodec.write(output, BluetoothFrame(header(0).put("extra", "x".repeat(1024))))
        }
        assertEquals(0, output.size())
    }

    @Test fun metadataIntegersAndResponseBoundsCannotBeCoercedOrTruncated() {
        for ((key, value) in listOf("v" to 1.5, "id" to 1.5, "id" to "1", "id" to true, "id" to 2147483648L)) {
            val encoded = header(0).put(key, value).toString().toByteArray()
            assertThrows(IOException::class.java) { BluetoothFrameCodec.read(ByteArrayInputStream(wire(encoded))) }
        }
        val response = JSONObject().put("v", 1).put("type", "response").put("id", 1)
            .put("status", 200).put("content_type", "application/json").put("length", 16385)
        assertThrows(IOException::class.java) {
            BluetoothFrameCodec.read(ByteArrayInputStream(wire(response.toString().toByteArray())))
        }
    }

    private fun header(length: Int) = JSONObject().put("v", 1).put("type", "request").put("id", 3)
        .put("method", "POST").put("path", "/v1/jobs").put("content_type", "audio/wav").put("length", length)

    private fun prefix(length: Int): ByteArray = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(length).array()
    private fun wire(header: ByteArray, body: ByteArray = byteArrayOf()) = prefix(header.size) + header + body

    private fun fixture(name: String): ByteArray {
        val hex = javaClass.getResourceAsStream("/bluetooth/$name.hex")!!.bufferedReader().use { it.readText() }
            .filterNot(Char::isWhitespace)
        return hex.chunked(2).map { it.toInt(16).toByte() }.toByteArray()
    }

    private class FragmentedInput(bytes: ByteArray) : ByteArrayInputStream(bytes) {
        override fun read(buffer: ByteArray, offset: Int, length: Int): Int = super.read(buffer, offset, minOf(1, length))
    }

    private class CountingInput(bytes: ByteArray) : InputStream() {
        private val input = ByteArrayInputStream(bytes)
        var bytesRead = 0
            private set
        override fun read(): Int = input.read().also { if (it >= 0) bytesRead++ }
        override fun read(buffer: ByteArray, offset: Int, length: Int): Int = input.read(buffer, offset, length)
            .also { if (it > 0) bytesRead += it }
    }
}
