package io.helpermic.companion.core

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder

class WavValidatorTest {
    @Test fun acceptsRealMinimumAndMaximumDeviceRecordings() {
        for (samples in listOf(4_000, 16_000, 480_000)) {
            val pcm = WavValidator.validate(wav(samples))
            assertEquals(44, pcm.offset)
            assertEquals(samples, pcm.samples)
        }
    }

    @Test fun rejectsShortOrLongAudio() {
        rejected(wav(3_999))
        rejected(wav(480_001))
    }

    @Test fun rejectsStereoAndWrongSampleRate() {
        rejected(wav(8_000).also { it[22] = 2 })
        rejected(wav(8_000).also { ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(24, 44_100) })
    }

    @Test fun rejectsCompressedAndInconsistentPcmFormat() {
        rejected(wav(8_000).also { it[20] = 3 })
        rejected(wav(8_000).also { it[34] = 8 })
        rejected(wav(8_000).also { it[32] = 4 })
        rejected(wav(8_000).also { it[28] = 0 })
    }

    @Test fun rejectsTruncatedOrForgedContainerLengths() {
        rejected(wav(8_000).dropLast(2).toByteArray())
        rejected(wav(8_000).also { ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(40, Int.MAX_VALUE) })
        rejected(wav(8_000).also { ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(4, -1) })
    }

    @Test fun rejectsAudioWithoutFormatAndMultipleAudioChunks() {
        val noFormat = wav(8_000).also { "JUNK".toByteArray().copyInto(it, 12) }
        rejected(noFormat)
        val original = wav(8_000)
        val duplicate = original + byteArrayOf(100, 97, 116, 97, 2, 0, 0, 0, 0, 0)
        ByteBuffer.wrap(duplicate).order(ByteOrder.LITTLE_ENDIAN).putInt(4, duplicate.size - 8)
        rejected(duplicate)
    }

    @Test fun rejectsMalformedChunksWithoutIntegerOverflow() {
        rejected(wav(8_000).also { ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(16, -1) })
        rejected(wav(8_000).also { ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).putInt(40, 15_999) })
    }

    private fun rejected(bytes: ByteArray) {
        assertThrows(IllegalArgumentException::class.java) { WavValidator.validate(bytes) }
    }

    private fun wav(samples: Int): ByteArray = ByteBuffer.allocate(44 + samples * 2).order(ByteOrder.LITTLE_ENDIAN).apply {
        put("RIFF".toByteArray()); putInt(capacity() - 8); put("WAVE".toByteArray())
        put("fmt ".toByteArray()); putInt(16); putShort(1); putShort(1)
        putInt(16_000); putInt(32_000); putShort(2); putShort(16)
        put("data".toByteArray()); putInt(samples * 2)
    }.array()
}
