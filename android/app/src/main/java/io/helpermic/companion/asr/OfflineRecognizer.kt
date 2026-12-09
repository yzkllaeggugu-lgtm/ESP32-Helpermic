package io.helpermic.companion.asr

import android.content.Context
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.suspendCancellableCoroutine
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger
import android.os.SystemClock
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

    suspend fun transcribe(wav: ByteArray, modelId: String, onStage: (String) -> Unit = {}): String = suspendCancellableCoroutine { continuation ->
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
                    onStage("WAV decode started")
                    val samples = WavDecoder.decode(wav)
                    onStage("WAV decoded samples=${samples.size}")
                    // Only exact digital silence is discarded; do not gate quiet/whispered speech by RMS.
                    if (samples.all { it == 0f }) error("Запись пустая: микрофон не передал звук")
                    onStage("Checking model file")
                    val modelFile = models.verifiedFile(modelId)
                    onStage("Model verified bytes=${modelFile.length()}")
                    if (cancelled.get()) throw CancellationException("Распознавание отменено")
                    if (loadedModel != modelFile.absolutePath) {
                        releaseNative()
                        onStage("Loading native model")
                        nativeHandle = NativeWhisper.create(modelFile.absolutePath)
                        onStage("Native model loaded")
                        check(nativeHandle != 0L) { "Не удалось загрузить модель. Возможно, телефону не хватает памяти" }
                        loadedModel = modelFile.absolutePath
                    }
                    if (cancelled.get()) throw CancellationException("Распознавание отменено")
                    val threads = 2 // Mobile latency/heat often beats 4 contending threads.
                    val nativeStage = AtomicInteger(0)
                    val running = AtomicBoolean(true)
                    val monitor = Thread({
                        var previous = -1
                        val started = SystemClock.elapsedRealtime()
                        while (running.get() && !cancelled.get()) {
                            try { Thread.sleep(4000) } catch (_: InterruptedException) { break }
                            if (!running.get()) break
                            val state = nativeStage.get()
                            if (state != previous) {
                                previous = state
                                onStage("Native progress stage=$state elapsed=${SystemClock.elapsedRealtime() - started}ms")
                            } else {
                                onStage("Native still working stage=$state elapsed=${SystemClock.elapsedRealtime() - started}ms")
                            }
                        }
                    }, "helpermic-asr-monitor").apply { isDaemon = true }
                    monitor.start()
                    val durationSec = (samples.size + 15_999) / 16_000
                    val audioContext = when {
                        durationSec <= 12 -> 768
                        durationSec <= 20 -> 1152
                        else -> 1500
                    }
                    onStage("Native inference started threads=$threads audioContext=$audioContext")
                    val result = try {
                        NativeWhisper.transcribe(nativeHandle, samples, threads, cancelled, nativeStage).trim()
                    } finally {
                        running.set(false)
                        monitor.interrupt()
                    }
                    onStage("Native inference completed characters=${result.length}")
                    if (cancelled.get()) throw CancellationException("Распознавание отменено")
                    check(result.isNotBlank()) { "Речь не распознана. Попробуй говорить ближе к микрофону" }
                    if (continuation.isActive) continuation.resume(result)
                } catch (failure: Throwable) {
                    onStage("Failure type=${failure.javaClass.simpleName}")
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
    external fun transcribe(handle: Long, samples: FloatArray, threads: Int, cancelled: AtomicBoolean, stage: AtomicInteger): String
    external fun destroy(handle: Long)
}
