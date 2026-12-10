package io.helpermic.companion.core

import io.helpermic.companion.asr.AndroidSpeechRecognizer
import io.helpermic.companion.data.AppSettings
import kotlinx.coroutines.*
import kotlinx.coroutines.channels.Channel
import java.util.concurrent.atomic.AtomicReference

/** One bounded, disposable live session. It does NOT submit an AI job. */
internal class LiveSpeechSession(val id: String, val config: AppSettings,
    scope: CoroutineScope, recognizer: AndroidSpeechRecognizer) {
    private val pcm = LivePcmBuffer()
    private val chunks = Channel<ByteArray>(128)
    private val preview = AtomicReference("")
    val result = scope.async {
        recognizer.stream(chunks, 65_000, partial = { preview.set(it.take(1600)) })
    }
    val size: Int get() = pcm.size
    val text: String get() = preview.get()
    fun append(offset: Int, body: ByteArray) {
        if (pcm.append(offset, body) && !result.isCompleted) {
            // If the engine cannot keep up, retain PCM and fall back to file STT.
            if (chunks.trySend(body).isFailure) result.cancel()
        }
    }
    fun finish(expected: Int): ByteArray = pcm.wav(expected).also { chunks.close() }
    fun cancel() { chunks.cancel(); result.cancel() }
}
