package io.helpermic.companion.audiolab

import io.helpermic.companion.core.WavValidator
import io.helpermic.companion.asr.WavDecoder
import kotlin.math.*

data class AudioControls(
    val gainDb: Float = 0f, val agc: Boolean = true, val targetDb: Float = -23f,
    val maxBoostDb: Float = 24f, val highPass: Boolean = true,
    val noiseGate: Boolean = false, val gateDb: Float = -55f,
    val deClick: Boolean = true, val ceilingDb: Float = -1f,
)
data class AudioStats(val rmsDb: Float, val peakDb: Float, val seconds: Float,
    val clipped: Int, val dc: Float, val quietPercent: Float)
data class WaveBar(val low: Float, val high: Float)
data class AudioResult(val wav: ByteArray, val stats: AudioStats, val wave: List<WaveBar>)

/** Deterministic offline PCM16 DSP; never modifies the caller's source array. */
object AudioDsp {
    const val RATE = 16000
    private const val FRAME = 320
    fun amplitude(db: Float): Float = 10.0.pow(db / 20.0).toFloat()
    fun db(value: Double): Float = (20.0 * log10(max(1e-6, value))).toFloat()

    fun measure(samples: FloatArray): AudioStats {
        require(samples.isNotEmpty())
        var sum = 0.0; var squares = 0.0; var peak = 0f; var clipped = 0; var quiet = 0
        for (x in samples) {
            sum += x; squares += x.toDouble() * x; peak = max(peak, abs(x))
            if (abs(x) >= 32767f / 32768f) clipped++
            if (abs(x) < 0.00316228f) quiet++
        }
        return AudioStats(db(sqrt(squares / samples.size)), db(peak.toDouble()),
            samples.size.toFloat() / RATE, clipped, (sum / samples.size).toFloat(), 100f * quiet / samples.size)
    }
    fun waveform(samples: FloatArray, columns: Int = 200): List<WaveBar> {
        require(samples.isNotEmpty() && columns > 0)
        val count = min(columns, samples.size)
        return List(count) { i ->
            var low = 1f; var high = -1f
            for (p in i * samples.size / count until (i + 1) * samples.size / count) {
                low = min(low, samples[p]); high = max(high, samples[p])
            }
            WaveBar(low, high)
        }
    }
    fun describe(wav: ByteArray): AudioResult {
        val x = WavDecoder.decode(wav)
        return AudioResult(wav, measure(x), waveform(x))
    }
    fun encode(samples: FloatArray): ByteArray {
        require(samples.size in WavValidator.MIN_SAMPLES..WavValidator.MAX_SAMPLES)
        val bytes = ByteArray(44 + samples.size * 2)
        fun tag(at: Int, value: String) { value.toByteArray(Charsets.US_ASCII).copyInto(bytes, at) }
        fun int(at: Int, value: Int, count: Int) { repeat(count) { bytes[at + it] = (value ushr (8 * it)).toByte() } }
        tag(0, "RIFF"); int(4, bytes.size - 8, 4); tag(8, "WAVE")
        tag(12, "fmt "); int(16, 16, 4); int(20, 1, 2); int(22, 1, 2)
        int(24, RATE, 4); int(28, RATE * 2, 4); int(32, 2, 2); int(34, 16, 2)
        tag(36, "data"); int(40, samples.size * 2, 4)
        samples.forEachIndexed { i, sample ->
            val quantized = (sample.coerceIn(-1f, 32767f / 32768f) * 32768f).roundToInt()
            int(44 + 2 * i, quantized, 2)
        }
        return bytes
    }
    fun process(wav: ByteArray, controls: AudioControls): AudioResult {
        val x = WavDecoder.decode(wav)
        require(controls.gainDb in -24f..36f && controls.targetDb in -36f..-12f &&
            controls.maxBoostDb in 0f..36f && controls.gateDb in -80f..-35f && controls.ceilingDb in -12f..-0.1f)
        if (controls.deClick) {
            // Repair only unmistakable isolated 1-3 sample impulses; don't erase normal speech attacks.
            var i = 3
            while (i < x.size - 6) {
                if (abs(x[i]) < 0.65f) { i++; continue }
                var end = i
                while (end < i + 4 && abs(x[end]) > 0.55f) end++
                if (end - i in 1..3 && (i - 3 until i).all { abs(x[it]) < 0.08f } &&
                    (end until end + 3).all { abs(x[it]) < 0.08f }) {
                    val left = x[i - 1]; val right = x[end]
                    for (p in i until end) x[p] = left + (right - left) * (p - i + 1f) / (end - i + 1f)
                }
                i = max(i + 1, end)
            }
        }
        if (controls.highPass) {
            // 80-Hz single-pole high pass removes DC and low frequency rumble.
            val a = exp(-2.0 * PI * 80 / RATE).toFloat()
            var oldX = x.first(); var oldY = 0f
            for (i in x.indices) {
                val input = x[i]; val y = a * (oldY + input - oldX)
                x[i] = y; oldX = input; oldY = y
            }
        }
        val count = (x.size + FRAME - 1) / FRAME
        val rms = FloatArray(count) { f ->
            val start = f * FRAME; val end = min(start + FRAME, x.size)
            var energy = 0.0
            for (i in start until end) energy += x[i].toDouble() * x[i]
            sqrt(energy / (end - start)).toFloat()
        }
        // Robust speech reference: 75th percentile of non-silent frames. A single loud click
        // does not prevent gain on the rest of the recording.
        val active = rms.filter { it > amplitude(-65f) }.sorted()
        val reference = if (active.isEmpty()) 0f else active[((active.size - 1) * 0.75).toInt()]
        val nominal = if (controls.agc && reference > 0f)
            (controls.targetDb - db(reference.toDouble())).coerceIn(-18f, controls.maxBoostDb) else 0f
        var gain = amplitude(controls.gainDb + nominal)
        val maxGain = amplitude(controls.gainDb + controls.maxBoostDb)
        val ceiling = amplitude(controls.ceilingDb)
        val gate = amplitude(controls.gateDb)
        var gateGain = 1f
        var limiter = 1f
        for (f in 0 until count) {
            val desiredDb = if (controls.agc && rms[f] > amplitude(-65f)) {
                val local = (controls.targetDb - db(rms[f].toDouble())).coerceIn(nominal - 12f, nominal + 8f)
                local.coerceIn(-18f, controls.maxBoostDb)
            } else nominal
            val wanted = min(maxGain, amplitude(controls.gainDb + desiredDb))
            val wantGate = if (controls.noiseGate && rms[f] < gate) 0.25f else 1f
            val start = f * FRAME; val end = min(start + FRAME, x.size)
            // Faster gain reduction than gain increase, continuous across block edges.
            for (i in start until end) {
                gain += (wanted - gain) * if (wanted < gain) 0.002f else 0.00025f
                gateGain += (wantGate - gateGain) * if (wantGate > gateGain) 0.006f else 0.0007f
                val y = x[i] * gain * gateGain
                val bound = if (abs(y) > ceiling) ceiling / abs(y) else 1f
                limiter = if (bound < limiter) bound else min(bound, limiter + (1f - limiter) * 0.0006f)
                x[i] = (y * limiter).coerceIn(-ceiling, ceiling)
            }
        }
        return describe(encode(x))
    }
}
