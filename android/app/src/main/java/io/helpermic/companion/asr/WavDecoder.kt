package io.helpermic.companion.asr

import io.helpermic.companion.core.WavValidator

/** Convert the same validated format accepted by the HTTP bridge to whisper's [-1, 1] input. */
object WavDecoder {
    fun decode(bytes: ByteArray): FloatArray {
        val pcm = WavValidator.validate(bytes)
        return FloatArray(pcm.samples) { i ->
            val at = pcm.offset + i * 2
            ((bytes[at].toInt() and 0xff) or (bytes[at + 1].toInt() shl 8)).toShort() / 32768.0f
        }
    }
}
