package io.helpermic.companion.core

import org.junit.Assert.*
import org.junit.Test

class LivePcmBufferTest {
    @Test fun consecutiveAndDuplicateChunks() {
        val b = LivePcmBuffer()
        val a = ByteArray(4096) { it.toByte() }
        assertTrue(b.append(0,a)); assertFalse(b.append(0,a))
        assertTrue(b.append(4096,a))
        val wav = b.wav(8192)
        assertEquals(4096,WavValidator.validate(wav).samples)
        assertArrayEquals(a+a,wav.copyOfRange(44,wav.size))
    }
    @Test fun rejectsGapMismatchAndWrongLength() {
        val b = LivePcmBuffer()
        b.append(0,ByteArray(8192))
        assertThrows(IllegalArgumentException::class.java) { b.append(8194,ByteArray(2)) }
        assertThrows(IllegalArgumentException::class.java) { b.append(0,byteArrayOf(1,0)) }
        assertThrows(IllegalArgumentException::class.java) { b.wav(8000) }
        assertThrows(IllegalArgumentException::class.java) { b.append(8192,ByteArray(8193)) }
    }
}
