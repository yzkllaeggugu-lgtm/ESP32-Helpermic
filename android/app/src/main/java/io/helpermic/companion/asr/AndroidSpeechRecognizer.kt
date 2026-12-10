package io.helpermic.companion.asr

import android.content.Context
import android.content.Intent
import android.media.AudioFormat
import android.os.Build
import android.os.Bundle
import android.os.ParcelFileDescriptor
import android.speech.RecognitionListener
import android.speech.RecognizerIntent
import android.speech.SpeechRecognizer
import android.system.ErrnoException
import android.system.Os
import android.system.OsConstants
import androidx.annotation.RequiresApi
import io.helpermic.companion.core.WavValidator
import kotlinx.coroutines.*
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.channels.ReceiveChannel
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import java.util.concurrent.atomic.AtomicBoolean

/** Both file and live input use exactly the stick's PCM. Never request phone microphone access. */
class AndroidSpeechRecognizer(private val context: Context) {
    private val lock = Mutex()

    suspend fun transcribe(wav: ByteArray, trace: (String) -> Unit): String {
        val pcm = WavValidator.validate(wav)
        val input = Channel<ByteArray>(1)
        input.trySend(wav.copyOfRange(pcm.offset, pcm.offset + pcm.samples * 2))
        input.close()
        return stream(input, 20_000, trace) {}
    }

    suspend fun stream(input: ReceiveChannel<ByteArray>, timeout: Long = 55_000,
        trace: (String) -> Unit = {}, partial: (String) -> Unit): String = lock.withLock {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
            throw IllegalStateException("Android 13+ required for external PCM")
        }
        streamExternalPcm(input, timeout, trace, partial)
    }

    @RequiresApi(Build.VERSION_CODES.TIRAMISU)
    private suspend fun streamExternalPcm(
        input: ReceiveChannel<ByteArray>, timeout: Long,
        trace: (String) -> Unit, partial: (String) -> Unit
    ): String = withTimeout(timeout) {
            withContext(Dispatchers.Main.immediate) {
                check(SpeechRecognizer.isOnDeviceRecognitionAvailable(context)) { "Android STT недоступен. Выбери Whisper." }
                val pipe = ParcelFileDescriptor.createPipe()
                val readSide = pipe[0]
                val writeSide = pipe[1]
                var engine: SpeechRecognizer? = null
                val result = CompletableDeferred<String>()
                val eof = AtomicBoolean(false)
                val segments = ArrayList<String>()
                fun extract(bundle: Bundle?): String = bundle?.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)
                    ?.firstOrNull().orEmpty().trim()
                fun joined(tail: String = "") = (segments + listOf(tail)).filter { it.isNotBlank() }.joinToString(" ")
                fun finish(value: String) {
                    if (!eof.get()) result.completeExceptionally(IllegalStateException("Android STT завершил сеанс до конца записи"))
                    else if (value.isBlank()) result.completeExceptionally(IllegalStateException("Android STT не распознал речь"))
                    else result.complete(value)
                }
                try {
                    // A nonblocking pipe avoids a stuck writer if a vendor ignores EXTRA_AUDIO_SOURCE.
                    val fd = writeSide.fileDescriptor
                    Os.fcntlInt(fd, OsConstants.F_SETFL, Os.fcntlInt(fd, OsConstants.F_GETFL, 0) or OsConstants.O_NONBLOCK)
                    val recognizer = SpeechRecognizer.createOnDeviceSpeechRecognizer(context)
                    engine = recognizer
                    recognizer.setRecognitionListener(object : RecognitionListener {
                        override fun onReadyForSpeech(params: Bundle?) { trace("Android service ready") }
                        override fun onBeginningOfSpeech() {}
                        override fun onRmsChanged(rmsdB: Float) {}
                        override fun onBufferReceived(buffer: ByteArray?) {}
                        override fun onEndOfSpeech() {}
                        override fun onEvent(eventType: Int, params: Bundle?) {}
                        override fun onError(error: Int) {
                            result.completeExceptionally(IllegalStateException("Android speech service: code=" + error))
                        }
                        override fun onPartialResults(partialResults: Bundle?) {
                            if (!result.isCompleted) partial(joined(extract(partialResults)))
                        }
                        override fun onSegmentResults(segmentResults: Bundle) {
                            if (result.isCompleted) return
                            val text = extract(segmentResults)
                            if (text.isNotBlank()) segments.add(text)
                            partial(joined())
                        }
                        override fun onEndOfSegmentedSession() { finish(joined()) }
                        override fun onResults(results: Bundle?) {
                            // Non-segmented providers return a complete utterance; segmented
                            // providers may emit the final segment instead of a separate end event.
                            val tail = extract(results)
                            val committed = joined()
                            finish(if (segments.isEmpty() || tail.startsWith(committed)) tail
                                else if (tail == segments.lastOrNull()) committed else joined(tail))
                        }
                    })
                    recognizer.startListening(Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
                        putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
                        putExtra(RecognizerIntent.EXTRA_LANGUAGE, "ru-RU")
                        putExtra(RecognizerIntent.EXTRA_PREFER_OFFLINE, true)
                        putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS, true)
                        putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE, readSide)
                        putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_CHANNEL_COUNT, 1)
                        putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_ENCODING, AudioFormat.ENCODING_PCM_16BIT)
                        putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_SAMPLING_RATE, 16_000)
                        putExtra(RecognizerIntent.EXTRA_SEGMENTED_SESSION, RecognizerIntent.EXTRA_AUDIO_SOURCE)
                    })
                    // The Intent owns a duplicated descriptor in the service. Keeping our read end
                    // until cleanup is safe because writes are nonblocking and cancellable.
                    coroutineScope {
                        val writer = launch(Dispatchers.IO) {
                            try {
                                for (bytes in input) {
                                    var at = 0
                                    while (at < bytes.size) {
                                        ensureActive()
                                        val n = try { Os.write(fd, bytes, at, bytes.size - at) }
                                        catch (e: ErrnoException) {
                                            if (e.errno == OsConstants.EAGAIN || e.errno == OsConstants.EINTR) 0 else throw e
                                        }
                                        if (n == 0) delay(8) else at += n
                                    }
                                }
                                eof.set(true)
                                trace("Android PCM input closed")
                            } catch (e: CancellationException) { throw e }
                            catch (e: Exception) { result.completeExceptionally(e) }
                            finally { runCatching { writeSide.close() } }
                        }
                        try { result.await() } finally { writer.cancel() }
                    }
                } finally {
                    runCatching { engine?.cancel() }
                    runCatching { engine?.destroy() }
                    runCatching { readSide.close() }
                    runCatching { writeSide.close() }
                }
            }
        }
}
