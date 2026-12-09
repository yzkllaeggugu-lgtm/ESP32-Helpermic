package io.helpermic.companion.core

/** Accept exactly PCM16 mono / 16 kHz, with bounded RIFF chunks and no trailing data. */
object WavValidator {
    const val SAMPLE_RATE = 16_000
    const val MAX_SAMPLES = SAMPLE_RATE * 30
    const val MAX_BYTES = MAX_SAMPLES * 2 + 44
    const val MIN_SAMPLES = SAMPLE_RATE / 4

    data class Pcm(val offset: Int, val samples: Int)

    fun validate(bytes: ByteArray): Pcm {
        require(bytes.size in 44..MAX_BYTES) { "WAV должен содержать от 0,25 до 30 секунд звука" }
        require(tag(bytes, 0) == "RIFF" && tag(bytes, 8) == "WAVE") { "Ожидается файл WAV" }
        require(u32(bytes, 4) + 8 == bytes.size.toLong()) { "Неверная длина WAV" }
        var pos = 12
        var formatSeen = false
        var result: Pcm? = null
        while (pos + 8 <= bytes.size) {
            val name = tag(bytes, pos)
            val length = u32(bytes, pos + 4)
            require(length <= bytes.size.toLong() - pos - 8) { "Повреждён блок WAV" }
            val start = pos + 8
            when (name) {
                "fmt " -> {
                    require(!formatSeen && length >= 16) { "Неверный формат WAV" }
                    require(u16(bytes, start) == 1 && u16(bytes, start + 2) == 1 &&
                        u32(bytes, start + 4) == SAMPLE_RATE.toLong() &&
                        u32(bytes, start + 8) == SAMPLE_RATE.toLong() * 2 &&
                        u16(bytes, start + 12) == 2 && u16(bytes, start + 14) == 16) {
                        "Нужен PCM WAV: 16 кГц, моно, 16 бит"
                    }
                    formatSeen = true
                }
                "data" -> {
                    require(formatSeen && result == null && length % 2 == 0L) { "Неверный аудиоблок WAV" }
                    val samples = (length / 2).toInt()
                    require(samples in MIN_SAMPLES..MAX_SAMPLES) { "Запись должна длиться от 0,25 до 30 секунд" }
                    result = Pcm(start, samples)
                }
            }
            val next = start.toLong() + length + (length and 1L)
            require(next <= bytes.size) { "Повреждён отступ WAV" }
            pos = next.toInt()
        }
        require(pos == bytes.size && formatSeen && result != null) { "В WAV нет корректного звука" }
        return result
    }

    private fun tag(b: ByteArray, offset: Int) = String(b, offset, 4, Charsets.US_ASCII)
    private fun u16(b: ByteArray, p: Int) = (b[p].toInt() and 255) or ((b[p + 1].toInt() and 255) shl 8)
    private fun u32(b: ByteArray, p: Int) = (0..3).fold(0L) { n, i -> n or ((b[p + i].toLong() and 255L) shl (i * 8)) }
}
