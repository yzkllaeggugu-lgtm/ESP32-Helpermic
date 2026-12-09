package io.helpermic.companion.asr

import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.junit.Assert.assertEquals
import org.junit.Test

class WavDecoderTest {
    @Test fun signedLittleEndianPcmReachesWhisperWithoutClippingOrSignErrors() {
        val samples = 4_000
        val bytes = ByteArray(44 + samples * 2)
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        buffer.put("RIFF".toByteArray()).putInt(bytes.size - 8).put("WAVEfmt ".toByteArray())
        buffer.putInt(16).putShort(1).putShort(1).putInt(16_000).putInt(32_000)
        buffer.putShort(2).putShort(16).put("data".toByteArray()).putInt(samples * 2)
        buffer.putShort(Short.MIN_VALUE).putShort(-1).putShort(0).putShort(Short.MAX_VALUE)
        val decoded = WavDecoder.decode(bytes)
        assertEquals(samples, decoded.size)
        assertEquals(-1f, decoded[0], 0f)
        assertEquals(-1f / 32768, decoded[1], 0f)
        assertEquals(0f, decoded[2], 0f)
        assertEquals(32767f / 32768, decoded[3], 0f)
        assertEquals(0f, decoded.last(), 0f)
    }
}
