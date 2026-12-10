package io.helpermic.companion.data

import android.content.Context
import android.util.AtomicFile
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.nio.charset.StandardCharsets
import java.util.UUID

/** Private phone-only notes. The stick receives only explicitly requested notes. */
data class HelperNote(val id: String, val title: String, val body: String, val updatedAt: Long)

object NoteLimits {
    const val MAX_NOTES = 80
    const val MAX_TITLE_CHARS = 64
    const val MAX_TITLE_BYTES = 100
    const val MAX_BODY_BYTES = 8_000
    val ID = Regex("[0-9a-f]{32}")

    fun check(title: String, body: String) {
        require(title.isNotBlank()) { "Введи название заметки" }
        require(title.length <= MAX_TITLE_CHARS &&
            title.toByteArray(StandardCharsets.UTF_8).size <= MAX_TITLE_BYTES) {
            "Название слишком длинное (максимум 64 символа / 100 байт)"
        }
        require(body.toByteArray(StandardCharsets.UTF_8).size <= MAX_BODY_BYTES) {
            "Текст заметки больше 8 КБ — сократи его"
        }
    }
}

class NoteStore(context: Context) {
    private val lock = Any()
    private val file = AtomicFile(File(context.applicationContext.filesDir, "helpermic-notes.json"))
    private var loadError: String? = null

    private val _notes = MutableStateFlow(read())
    val notes: StateFlow<List<HelperNote>> = _notes.asStateFlow()

    private fun read(): List<HelperNote> {
        if (!file.baseFile.exists()) return emptyList()
        return try {
            val text = file.openRead().use { it.readBytes().toString(Charsets.UTF_8) }
            val array = JSONObject(text).getJSONArray("notes")
            require(array.length() <= NoteLimits.MAX_NOTES)
            val loaded = buildList {
                for (i in 0 until array.length()) {
                    val entry = array.getJSONObject(i)
                    val value = HelperNote(entry.getString("id"), entry.getString("title"),
                        entry.getString("body"), entry.getLong("updatedAt"))
                    require(NoteLimits.ID.matches(value.id))
                    NoteLimits.check(value.title, value.body)
                    add(value)
                }
            }
            loaded.sortedWith(compareByDescending<HelperNote> { it.updatedAt }.thenBy { it.id })
        } catch (_: Exception) {
            // Never silently erase a corrupted document on the next save.
            loadError = "Не удалось прочитать файл заметок. Данные не перезаписаны."
            emptyList()
        }
    }

    fun upsert(id: String?, title: String, body: String): HelperNote = synchronized(lock) {
        check(loadError == null) { loadError ?: "Файл заметок недоступен" }
        val cleanTitle = title.trim()
        NoteLimits.check(cleanTitle, body)
        val current = _notes.value
        val newId = id ?: UUID.randomUUID().toString().replace("-", "")
        require(NoteLimits.ID.matches(newId)) { "Некорректный ID заметки" }
        require(id == null || current.any { it.id == id }) { "Заметка не найдена" }
        require(id != null || current.size < NoteLimits.MAX_NOTES) { "Достигнут лимит 80 заметок" }
        val updated = HelperNote(newId, cleanTitle, body, System.currentTimeMillis())
        val next = (current.filterNot { it.id == newId } + updated)
            .sortedWith(compareByDescending<HelperNote> { it.updatedAt }.thenBy { it.id })
        persist(next)
        _notes.value = next
        updated
    }

    fun delete(id: String) = synchronized(lock) {
        check(loadError == null) { loadError ?: "Файл заметок недоступен" }
        require(NoteLimits.ID.matches(id))
        val next = _notes.value.filterNot { it.id == id }
        require(next.size < _notes.value.size) { "Заметка не найдена" }
        persist(next)
        _notes.value = next
    }

    fun find(id: String): HelperNote? =
        if (NoteLimits.ID.matches(id)) _notes.value.firstOrNull { it.id == id } else null

    private fun persist(items: List<HelperNote>) {
        val array = JSONArray()
        for (note in items) {
            array.put(JSONObject().put("id", note.id).put("title", note.title)
                .put("body", note.body).put("updatedAt", note.updatedAt))
        }
        val bytes = JSONObject().put("version", 1).put("notes", array).toString().toByteArray(Charsets.UTF_8)
        val output = file.startWrite()
        try {
            output.write(bytes)
            file.finishWrite(output)
        } catch (e: Exception) {
            file.failWrite(output)
            throw e
        }
    }

    fun listForStick(): JSONObject {
        val array = JSONArray()
        for (note in _notes.value) array.put(JSONObject().put("id", note.id).put("title", note.title))
        return JSONObject().put("notes", array).put("total", _notes.value.size)
    }

    fun noteForStick(id: String): JSONObject? = find(id)?.let {
        JSONObject().put("id", it.id).put("title", it.title).put("body", it.body)
    }
}
