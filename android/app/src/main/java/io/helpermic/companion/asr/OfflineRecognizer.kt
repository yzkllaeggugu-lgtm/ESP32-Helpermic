package io.helpermic.companion.asr

import android.content.Context
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.suspendCancellableCoroutine
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException

/** One native context, one inference thread. Neither model loading nor recognition touches the UI thread. */
class OfflineRecognizer(context: Context) : AutoCloseable {
    private val models = ModelRepository(context)
    private val executor = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "helpermic-whisper").apply { priority = Thread.NORM_PRIORITY - 1 }
    }
    private val closed = AtomicBoolean(false)
    private val activeCancellation = AtomicReference<AtomicBoolean?>(null)
    // Accessed only by executor, including destruction.
    private var nativeHandle = 0L
    private var loadedModel: String? = null

    suspend fun transcribe(wav: ByteArray, modelId: String): String = suspendCancellableCoroutine { continuation ->
        val cancelled = AtomicBoolean(false)
        continuation.invokeOnCancellation { cancelled.set(true) }
        if (closed.get()) {
            continuation.resumeWithException(IllegalStateException("Распознавание остановлено"))
            return@suspendCancellableCoroutine
        }
        try {
            executor.execute {
                if (!continuation.isActive) return@execute
                activeCancellation.set(cancelled)
                try {
                    check(!closed.get()) { "Распознавание остановлено" }
                    val samples = WavDecoder.decode(wav)
                    // Only exact digital silence is discarded; do not gate quiet/whispered speech by RMS.
                    if (samples.all { it == 0f }) error("Запись пустая: микрофон не передал звук")
                    val modelFile = models.verifiedFile(modelId)
                    if (cancelled.get()) throw CancellationException("Распознавание отменено")
                    if (loadedModel != modelFile.absolutePath) {
                        releaseNative()
                        nativeHandle = NativeWhisper.create(modelFile.absolutePath)
                        check(nativeHandle != 0L) { "Не удалось загрузить модель. Возможно, телефону не хватает памяти" }
                        loadedModel = modelFile.absolutePath
                    }
                    if (cancelled.get()) throw CancellationException("Распознавание отменено")
                    val threads = Runtime.getRuntime().availableProcessors().coerceIn(1, 4)
                    val result = NativeWhisper.transcribe(nativeHandle, samples, threads, cancelled).trim()
                    if (cancelled.get()) throw CancellationException("Распознавание отменено")
                    check(result.isNotBlank()) { "Речь не распознана. Попробуй говорить ближе к микрофону" }
                    if (continuation.isActive) continuation.resume(result)
                } catch (failure: Throwable) {
                    if (continuation.isActive) {
                        val error = if (failure is LinkageError) {
                            IllegalStateException("Движок распознавания недоступен для этого процессора", failure)
                        } else failure
                        continuation.resumeWithException(error)
                    }
                } finally {
                    activeCancellation.compareAndSet(cancelled, null)
                }
            }
        } catch (_: RejectedExecutionException) {
            if (continuation.isActive) continuation.resumeWithException(IllegalStateException("Распознавание остановлено"))
        }
    }

    fun cancel() { activeCancellation.get()?.set(true) }

    /** Stop work and free the cached model while keeping this recognizer restartable. */
    fun release() {
        cancel()
        if (closed.get()) return
        try {
            // Same executor as inference: whisper_free never races a native callback.
            executor.execute { releaseNative() }
        } catch (_: RejectedExecutionException) {
            // close() already queued releaseNative before shutting the executor down.
        }
    }

    override fun close() {
        if (!closed.compareAndSet(false, true)) return
        cancel()
        executor.execute { releaseNative() }
        executor.shutdown()
    }

    private fun releaseNative() {
        if (nativeHandle != 0L) NativeWhisper.destroy(nativeHandle)
        nativeHandle = 0L
        loadedModel = null
    }
}

/** Names used by JNI must be kept if release minification is enabled. */
internal object NativeWhisper {
    init { System.loadLibrary("helpermic_asr") }
    external fun create(path: String): Long
    external fun transcribe(handle: Long, samples: FloatArray, threads: Int, cancelled: AtomicBoolean): String
    external fun destroy(handle: Long)
}
