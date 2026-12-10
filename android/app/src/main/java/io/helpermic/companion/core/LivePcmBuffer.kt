package io.helpermic.companion.core

import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Bounded PCM assembler. Duplicate chunks are accepted only if byte-identical.
 * A missing or overlapping chunk can never produce a silently shortened WAV. */
internal class LivePcmBuffer {
    private val bytes = ByteArray(WavValidator.MAX_SAMPLES * 2)
    var size = 0
        private set
    fun append(offset: Int, chunk: ByteArray): Boolean {
        require(offset >= 0 && offset % 2 == 0 && chunk.size in 2..8192 && chunk.size % 2 == 0)
        require(offset <= size && offset + chunk.size <= bytes.size)
        if (offset < size) {
            require(offset + chunk.size <= size && chunk.indices.all { bytes[offset + it] == chunk[it] })
            return false
        }
        chunk.copyInto(bytes, offset)
        size += chunk.size
        return true
    }
    fun wav(expected: Int): ByteArray {
        require(expected == size && size >= WavValidator.MIN_SAMPLES * 2)
        return ByteBuffer.allocate(44 + size).order(ByteOrder.LITTLE_ENDIAN).apply {
            put("RIFF".toByteArray()); putInt(36 + size); put("WAVEfmt ".toByteArray())
            putInt(16); putShort(1); putShort(1); putInt(16000); putInt(32000)
            putShort(2); putShort(16); put("data".toByteArray()); putInt(size); put(bytes, 0, size)
        }.array().also { WavValidator.validate(it) }
    }
}
