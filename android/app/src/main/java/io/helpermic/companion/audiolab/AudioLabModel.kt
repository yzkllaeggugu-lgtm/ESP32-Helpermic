package io.helpermic.companion.audiolab

import android.app.Application
import android.media.AudioAttributes
import android.media.MediaPlayer
import android.net.Uri
import androidx.compose.runtime.*
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import io.helpermic.companion.asr.ModelRepository
import io.helpermic.companion.asr.OfflineRecognizer
import io.helpermic.companion.asr.AndroidSpeechRecognizer
import io.helpermic.companion.core.WavValidator
import io.helpermic.companion.data.AppSettings
import io.helpermic.companion.net.OpenAiClient
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.MutableStateFlow
import java.io.ByteArrayOutputStream
import java.io.File

enum class Engine(val label: String) {
    WHISPER("Whisper офлайн"), ANDROID("Android STT (эксперимент)"), API("Облачный API")
}

class AudioLabModel(application: Application) : AndroidViewModel(application) {
    private val app = application
    private val whisper = OfflineRecognizer(app)
    private val androidStt = AndroidSpeechRecognizer(app)
    private val api = OpenAiClient()
    private val models = ModelRepository(app)
    var original by mutableStateOf<AudioResult?>(null); private set
    var processed by mutableStateOf<AudioResult?>(null); private set
    var controls by mutableStateOf(AudioControls())
    var applied by mutableStateOf<AudioControls?>(null); private set
    var engine by mutableStateOf(Engine.WHISPER)
    var modelId by mutableStateOf("base-q5_1")
    var modelRevision by mutableIntStateOf(0); private set
    var apiUrl by mutableStateOf("")
    var apiKey by mutableStateOf("")
    var apiModel by mutableStateOf("whisper-1")
    var rawText by mutableStateOf(""); private set
    var processedText by mutableStateOf(""); private set
    var rawEngine by mutableStateOf(""); private set
    var processedEngine by mutableStateOf(""); private set
    var busy by mutableStateOf(false); private set
    var error by mutableStateOf(""); private set
    var playing by mutableStateOf(""); private set
    val progress = MutableStateFlow("Выбери WAV со стика")
    private var task: Job? = null
    private var player: MediaPlayer? = null
    private var playbackFile: File? = null

    fun installed(id: String): Boolean {
        @Suppress("UNUSED_VARIABLE") val revision = modelRevision
        return models.isInstalled(id)
    }

    private fun launch(label: String, block: suspend () -> Unit) {
        if (busy) return
        busy = true; error = ""; progress.value = label
        task = viewModelScope.launch {
            try { block() }
            catch (_: CancellationException) { progress.value = "Отменено" }
            catch (e: Exception) { error = e.message ?: e.javaClass.simpleName; progress.value = "Ошибка" }
            finally { busy = false }
        }
    }

    fun load(uri: Uri) = launch("Чтение WAV…") {
        stopPlayback()
        val source = withContext(Dispatchers.IO) {
            app.contentResolver.openInputStream(uri)?.use { input ->
                val out = ByteArrayOutputStream()
                val block = ByteArray(8192)
                while (true) {
                    ensureActive()
                    val n = input.read(block)
                    if (n < 0) break
                    require(out.size() + n <= WavValidator.MAX_BYTES) { "Нужен PCM WAV до 30 секунд" }
                    out.write(block, 0, n)
                }
                AudioDsp.describe(out.toByteArray())
            } ?: error("Не удалось открыть файл")
        }
        original = source; processed = null; applied = null
        rawText = ""; processedText = ""; rawEngine = ""; processedEngine = ""
        progress.value = "Исходная запись загружена"
        val config = controls
        processed = withContext(Dispatchers.Default) { AudioDsp.process(source.wav, config) }
        applied = config
        progress.value = "Обработка готова"
    }

    fun apply() {
        val source = original ?: return
        val config = controls
        launch("Обработка сигнала…") {
            stopPlayback()
            processed = withContext(Dispatchers.Default) { AudioDsp.process(source.wav, config) }
            applied = config; processedText = ""; processedEngine = ""
            progress.value = "Обработка готова"
        }
    }

    fun download() {
        val id = modelId
        launch("Загрузка модели…") {
            models.download(id) { done, total ->
                progress.value = "Модель: " + (100L * done / total) + "%"
            }
            modelRevision++
            progress.value = "Модель готова"
        }
    }

    fun importModel(uri: Uri) {
        val id = modelId
        launch("Импорт модели…") {
            withContext(Dispatchers.IO) {
                val input = app.contentResolver.openInputStream(uri) ?: error("Не удалось открыть модель")
                models.importModel(id, input) { done, total -> progress.value = "Импорт: " + (100L * done / total) + "%" }
            }
            modelRevision++
            progress.value = "Модель готова"
        }
    }

    fun transcribe(raw: Boolean, enhanced: Boolean) {
        val a = original ?: return
        val b = processed
        if (enhanced && (b == null || applied != controls)) { error = "Сначала примени текущие настройки"; return }
        val mode = engine; val id = modelId
        val config = AppSettings(sttBaseUrl = apiUrl, sttApiKey = apiKey, sttModel = apiModel)
        launch("Распознавание…") {
            stopPlayback()
            if (mode == Engine.WHISPER) check(models.isInstalled(id)) { "Скачай или импортируй выбранную модель" }
            if (mode == Engine.API) require(config.sttBaseUrl.isNotBlank() && config.sttModel.isNotBlank()) { "Введи адрес и модель API" }
            val label = if (mode == Engine.WHISPER) ModelRepository.spec(id).title else if (mode == Engine.API) config.sttModel else mode.label
            suspend fun recognize(bytes: ByteArray): String = when (mode) {
                Engine.WHISPER -> whisper.transcribe(bytes, id) { progress.value = it }
                Engine.ANDROID -> androidStt.transcribe(bytes) { progress.value = it }
                Engine.API -> api.transcribe(bytes, config)
            }
            if (raw) {
                rawText = ""; rawEngine = ""
                progress.value = "Распознавание оригинала…"
                rawText = recognize(a.wav); rawEngine = label
            }
            if (enhanced && b != null) {
                processedText = ""; processedEngine = ""
                progress.value = "Распознавание обработанной записи…"
                processedText = recognize(b.wav); processedEngine = label
            }
            progress.value = "Распознавание завершено"
        }
    }

    fun play(enhanced: Boolean) {
        val result = (if (enhanced) processed else original) ?: return
        val label = if (enhanced) "После" else "До"
        if (playing == label) { stopPlayback(); return }
        launch("Подготовка воспроизведения…") {
            stopPlayback()
            val file = withContext(Dispatchers.IO) {
                File.createTempFile("audio-lab-", ".wav", app.cacheDir).apply { writeBytes(result.wav) }
            }
            playbackFile = file
            val media = MediaPlayer()
            player = media
            try {
                media.setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build())
                media.setDataSource(file.absolutePath)
                media.setOnCompletionListener { if (player === it) stopPlayback() }
                media.setOnErrorListener { p, _, _ ->
                    if (player === p) { stopPlayback(); error = "Не удалось воспроизвести WAV" }; true
                }
                media.prepare()
                playing = label
                media.start()
                progress.value = "Воспроизведение"
            } catch (e: Exception) { stopPlayback(); throw e }
        }
    }
    fun stopPlayback() {
        val p = player; player = null
        p?.release()
        playbackFile?.delete(); playbackFile = null
        playing = ""
    }
    fun save(uri: Uri, enhanced: Boolean) {
        val result = (if (enhanced) processed else original) ?: return
        launch("Сохранение WAV…") {
            withContext(Dispatchers.IO) {
                app.contentResolver.openOutputStream(uri, "w")?.use { it.write(result.wav) } ?: error("Не удалось создать файл")
            }
            progress.value = "WAV сохранён"
        }
    }
    fun cancel() { task?.cancel(); whisper.cancel(); stopPlayback() }
    override fun onCleared() {
        stopPlayback()
        whisper.close()
        super.onCleared()
    }
}
