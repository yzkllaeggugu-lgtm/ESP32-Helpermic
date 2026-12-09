package io.helpermic.companion.core

import android.content.Context
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import java.io.File
import java.io.FileOutputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** App-private WAV files and bounded diagnostics. Never logs speech, credentials or URLs. */
data class RecordedAudio(val id: String, val timestamp: Long, val bytes: Long) {
    val seconds: Double get() = (bytes - 44L).coerceAtLeast(0) / 32_000.0
}

class DiagnosticStore(context: Context) {
    private val lock = Any()
    private val directory = File(context.applicationContext.filesDir, "voice-recordings").apply { mkdirs() }
    private val journal = File(context.applicationContext.filesDir, "helpermic-diagnostics.txt")
    private val _audio = MutableStateFlow<List<RecordedAudio>>(emptyList())
    val audio: StateFlow<List<RecordedAudio>> = _audio.asStateFlow()
    private val _events = MutableStateFlow<List<String>>(emptyList())
    val events: StateFlow<List<String>> = _events.asStateFlow()

    init {
        synchronized(lock) {
            _events.value = runCatching { if (journal.exists()) journal.readLines().takeLast(MAX_EVENTS) else emptyList() }
                .getOrDefault(emptyList())
            refreshAudio()
        }
        event("APP", "Diagnostic journal opened")
    }

    /** Controlled stage strings only: no user text, audio samples, IPs or API keys. */
    fun event(stage: String, details: String) {
        val safeStage = stage.filter { it.isLetterOrDigit() || it == '_' || it == '-' }.take(24)
        val safeDetails = details.replace('\n', ' ').replace('\r', ' ').take(180)
        val timestamp = SimpleDateFormat("MM-dd HH:mm:ss.SSS", Locale.ROOT).format(Date())
        val line = "$timestamp [$safeStage] $safeDetails"
        synchronized(lock) {
            val next = (_events.value + line).takeLast(MAX_EVENTS)
            _events.value = next
            runCatching {
                journal.appendText(line + "\n")
                if (journal.length() > MAX_JOURNAL_BYTES) journal.writeText(next.joinToString("\n", postfix = "\n"))
            }
        }
    }

    /** Saves the accepted 16-kHz mono WAV before inference begins. */
    fun save(id: String, wav: ByteArray): RecordedAudio = synchronized(lock) {
        require(ID.matches(id)) { "Invalid audio ID" }
        require(wav.size in 8_044..960_044) { "Invalid WAV length" }
        val destination = File(directory, "$id.wav")
        val staging = File(directory, "$id.tmp")
        try {
            FileOutputStream(staging).use { stream ->
                stream.write(wav)
                stream.fd.sync()
            }
            check(staging.renameTo(destination)) { "Cannot save audio recording" }
            refreshAudio()
            _audio.value.first { it.id == id }
        } finally {
            staging.delete()
        }
    }

    fun file(id: String): File {
        require(ID.matches(id)) { "Invalid audio ID" }
        return File(directory, "$id.wav").also { check(it.isFile) { "Recording not found" } }
    }

    fun remove(id: String) = synchronized(lock) {
        val chosen = file(id)
        check(chosen.delete()) { "Could not delete recording" }
        refreshAudio()
    }

    fun clearAudio() = synchronized(lock) {
        directory.listFiles()?.filter { it.isFile && it.extension == "wav" }?.forEach { check(it.delete()) }
        refreshAudio()
    }

    fun clearEvents() = synchronized(lock) {
        _events.value = emptyList()
        journal.delete()
    }

    fun exportText(): String = synchronized(lock) {
        "# HelperMic diagnostic log (no audio or API credentials)\n" + _events.value.joinToString("\n") + "\n"
    }

    private fun refreshAudio() {
        val saved = directory.listFiles().orEmpty().filter {
            it.isFile && it.extension == "wav" && ID.matches(it.nameWithoutExtension)
        }.sortedByDescending { it.lastModified() }
        saved.drop(MAX_AUDIO_FILES).forEach { it.delete() }
        _audio.value = saved.take(MAX_AUDIO_FILES).map {
            RecordedAudio(it.nameWithoutExtension, it.lastModified(), it.length())
        }
    }

    companion object {
        private val ID = Regex("[0-9a-f]{32}")
        const val MAX_AUDIO_FILES = 30 // ~29 MB worst-case; oldest recordings are rotated out.
        const val MAX_EVENTS = 400
        private const val MAX_JOURNAL_BYTES = 100_000L
    }
}
