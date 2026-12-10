package io.helpermic.companion.audiolab

import io.helpermic.companion.asr.WavDecoder
import org.junit.Assert.*
import org.junit.Test
import kotlin.math.*

class AudioDspTest {
    private fun tone(level: Float) = FloatArray(16000) { level * sin(2 * PI * 440 * it / 16000).toFloat() }

    @Test fun pcmRoundTripAndMeasurements() {
        val input = tone(0.1f)
        val wav = AudioDsp.encode(input)
        val stats = AudioDsp.describe(wav).stats
        assertEquals(1f, stats.seconds, 0.001f)
        assertEquals(-20f, stats.peakDb, 0.02f)
        assertEquals(-23.01f, stats.rmsDb, 0.02f)
        assertEquals(0, stats.clipped)
        assertEquals(input.size, WavDecoder.decode(wav).size)
    }
    @Test fun manualGainAndCeiling() {
        val wav = AudioDsp.encode(tone(0.01f))
        val output = AudioDsp.process(wav, AudioControls(gainDb = 20f, agc = false, highPass = false, deClick = false))
        assertEquals(20f, output.stats.rmsDb - AudioDsp.describe(wav).stats.rmsDb, 0.15f)
        val loud = AudioDsp.process(AudioDsp.encode(tone(0.9f)), AudioControls(gainDb = 30f, agc = false, ceilingDb = -3f))
        assertTrue(loud.stats.peakDb <= -2.99f)
        assertEquals(0, loud.stats.clipped)
    }
    @Test fun agcWorksDespiteIsolatedPeakAndLeavesOriginalUntouched() {
        val x = tone(0.005f)
        x[1000] = 0.999f
        val wav = AudioDsp.encode(x)
        val copy = wav.clone()
        val output = AudioDsp.process(wav, AudioControls())
        assertArrayEquals(copy, wav)
        assertTrue(output.stats.rmsDb > AudioDsp.describe(wav).stats.rmsDb + 6f)
        assertTrue(output.stats.peakDb < -0.98f)
    }
    @Test fun digitalSilenceStaysSilent() {
        val out = AudioDsp.process(AudioDsp.encode(FloatArray(16000)), AudioControls())
        assertEquals(-120f, out.stats.rmsDb, 0.001f)
        assertTrue(WavDecoder.decode(out.wav).all { it == 0f })
    }
}
