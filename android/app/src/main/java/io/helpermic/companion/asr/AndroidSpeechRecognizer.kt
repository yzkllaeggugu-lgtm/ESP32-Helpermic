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
import io.helpermic.companion.core.WavValidator
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.launch
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeout
import java.io.FileOutputStream
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException

/**
 * Attempts Android's ON-DEVICE recognizer with PCM supplied from the M5StickC Plus2,
 * never records the phone microphone. Some vendor recognizers ignore EXTRA_AUDIO_SOURCE;
 * without RECORD_AUDIO permission they must fail rather than opening the phone mic.
 */
class AndroidSpeechRecognizer(private val context: Context) {
    suspend fun transcribe(wav: ByteArray, trace: (String) -> Unit): String {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
            error("Для системного распознавания файла со стика нужен Android 13 или новее")
        }
        val pcm = WavValidator.validate(wav)
        return withTimeout(20_000) {
            withContext(Dispatchers.Main.immediate) {
                check(SpeechRecognizer.isOnDeviceRecognitionAvailable(context)) {
                    "На телефоне нет доступного офлайн-распознавания Android. Выбери Whisper."
                }
                trace("Android on-device recognition requested; samples=${pcm.samples}")
                val descriptors = ParcelFileDescriptor.createPipe()
                val readSide = descriptors[0]
                val writeSide = descriptors[1]
                var recognizer: SpeechRecognizer? = null
                try {
                    val result = coroutineScope {
                        val writer = launch(Dispatchers.IO) {
                            try {
                                FileOutputStream(writeSide.fileDescriptor).use { output ->
                                    output.write(wav, pcm.offset, pcm.samples * 2)
                                    output.flush()
                                }
                                trace("Android PCM file sent")
                            } catch (e: Exception) {
                                trace("Android PCM writer stopped: ${e.javaClass.simpleName}")
                            } finally {
                                runCatching { writeSide.close() }
                            }
                        }
                        val recognized = try {
                            suspendCancellableCoroutine<String> { continuation ->
                                try {
                                    val engine = SpeechRecognizer.createOnDeviceSpeechRecognizer(context)
                                    recognizer = engine
                                    engine.setRecognitionListener(object : RecognitionListener {
                                        override fun onReadyForSpeech(params: Bundle?) { trace("Android service ready") }
                                        override fun onBeginningOfSpeech() { trace("Android speech beginning") }
                                        override fun onRmsChanged(rmsdB: Float) {}
                                        override fun onBufferReceived(buffer: ByteArray?) {}
                                        override fun onEndOfSpeech() { trace("Android speech ended") }
                                        override fun onError(error: Int) {
                                            if (continuation.isActive) continuation.resumeWithException(
                                                IllegalStateException("Android speech service failed: code=$error. " +
                                                    "Сервис мог не поддержать внешний PCM; выбери Whisper."))
                                        }
                                        override fun onResults(results: Bundle?) { finish(results) }
                                        override fun onPartialResults(partialResults: Bundle?) {}
                                        override fun onEvent(eventType: Int, params: Bundle?) {}
                                        override fun onSegmentResults(segmentResults: Bundle) { finish(segmentResults) }
                                        override fun onEndOfSegmentedSession() {}
                                        private fun finish(result: Bundle?) {
                                            val text = result?.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)
                                                ?.firstOrNull().orEmpty().trim()
                                            if (continuation.isActive) {
                                                if (text.isNotEmpty()) continuation.resume(text)
                                                else continuation.resumeWithException(IllegalStateException(
                                                    "Системный Android-декодер не распознал речь из WAV"))
                                            }
                                        }
                                    })
                                    val intent = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
                                        putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
                                        putExtra(RecognizerIntent.EXTRA_LANGUAGE, "ru-RU")
                                        putExtra(RecognizerIntent.EXTRA_PREFER_OFFLINE, true)
                                        putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE, readSide)
                                        putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_CHANNEL_COUNT, 1)
                                        putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_ENCODING, AudioFormat.ENCODING_PCM_16BIT)
                                        putExtra(RecognizerIntent.EXTRA_AUDIO_SOURCE_SAMPLING_RATE, 16_000)
                                        putExtra(RecognizerIntent.EXTRA_SEGMENTED_SESSION, RecognizerIntent.EXTRA_AUDIO_SOURCE)
                                    }
                                    engine.startListening(intent)
                                    trace("Android service started with stick PCM")
                                } catch (e: Exception) {
                                    if (continuation.isActive) continuation.resumeWithException(e)
                                }
                            }
                        } finally {
                            runCatching { writeSide.close() }
                            writer.cancel()
                        }
                        recognized
                    }
                    trace("Android transcription finished chars=${result.length}")
                    result
                } finally {
                    recognizer?.cancel()
                    recognizer?.destroy()
                    runCatching { readSide.close() }
                    runCatching { writeSide.close() }
                }
            }
        }
    }
}
