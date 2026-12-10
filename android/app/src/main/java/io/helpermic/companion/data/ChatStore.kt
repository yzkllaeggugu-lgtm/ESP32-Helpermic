package io.helpermic.companion.data

import android.content.Context
import android.util.AtomicFile
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.UUID

data class ChatTurn(val id: String, val question: String, val answer: String, val createdAt: Long)
data class SavedChat(
    val id: String, val title: String, val updatedAt: Long,
    val automaticTitle: Boolean = true, val depth: Int = 8, val prompt: String = "",
    val turns: List<ChatTurn> = emptyList(),
)
data class ChatState(val chats: List<SavedChat> = emptyList(), val activeId: String? = null,
    val lastId: String? = null, val error: String? = null) {
    val active: SavedChat? get() = chats.firstOrNull { it.id == activeId }
}

object ChatLimits {
    const val MAX_CHATS = 50
    const val MAX_TURNS = 200
    const val TOTAL_TURNS = 500
    const val MAX_CONTEXT_BYTES = 16_000
    const val MAX_PROMPT = 1500
    const val MAX_TITLE_BYTES = 96
    val ID = Regex("[0-9a-f]{32}")
    fun clip(value: String, maxBytes: Int): String {
        var i = 0
        var bytes = 0
        while (i < value.length) {
            val cp = Character.codePointAt(value, i)
            val size = when { cp < 128 -> 1; cp < 2048 -> 2; cp < 65536 -> 3; else -> 4 }
            if (bytes + size > maxBytes) break
            bytes += size; i += Character.charCount(cp)
        }
        return value.substring(0, i)
    }
    fun title(value: String): String = clip(value.replace(Regex("[\\p{Cntrl}\\s]+"), " ").trim(), MAX_TITLE_BYTES).trim()
    fun context(chat: SavedChat?, regenerate: Boolean = false): List<ChatTurn> {
        if (chat == null) return emptyList()
        val candidates = if (regenerate) chat.turns.dropLast(1) else chat.turns
        val recent = mutableListOf<ChatTurn>()
        var bytes = 0
        for (turn in candidates.takeLast(chat.depth).asReversed()) {
            val cost = turn.question.toByteArray(Charsets.UTF_8).size + turn.answer.toByteArray(Charsets.UTF_8).size
            if (bytes + cost > MAX_CONTEXT_BYTES) break
            recent.add(turn); bytes += cost
        }
        return recent.asReversed()
    }
}

/** Only the Android process owns the persistent conversation state. */
class ChatStore(context: Context) {
    private val lock = Any()
    private val file = AtomicFile(File(context.applicationContext.filesDir, "helpermic-chats.json"))
    private val _state = MutableStateFlow(read())
    val state = _state.asStateFlow()

    private fun read(): ChatState {
        if (!file.baseFile.exists()) return ChatState()
        return try {
            val json = JSONObject(file.openRead().use { it.readBytes().toString(Charsets.UTF_8) })
            require(json.getInt("version") == 1)
            val arr = json.getJSONArray("chats")
            require(arr.length() <= ChatLimits.MAX_CHATS)
            val chats = (0 until arr.length()).map { i ->
                val row = arr.getJSONObject(i)
                val id = row.getString("id")
                val title = row.getString("title")
                val depth = row.getInt("depth")
                val prompt = row.getString("prompt")
                val turns = row.getJSONArray("turns")
                require(ChatLimits.ID.matches(id) && title.isNotBlank() && title == ChatLimits.title(title))
                require(depth in 1..20 && prompt.length <= ChatLimits.MAX_PROMPT && turns.length() <= ChatLimits.MAX_TURNS)
                val list = (0 until turns.length()).map { j ->
                    val turn = turns.getJSONObject(j)
                    val value = ChatTurn(turn.getString("id"), turn.getString("question"),
                        turn.getString("answer"), turn.getLong("createdAt"))
                    require(ChatLimits.ID.matches(value.id) && value.question.isNotBlank() && value.answer.isNotBlank())
                    require(value.question.toByteArray(Charsets.UTF_8).size <= 12_000 && value.answer.toByteArray(Charsets.UTF_8).size <= 24_000)
                    value
                }
                SavedChat(id, title, row.getLong("updatedAt"), row.getBoolean("automaticTitle"), depth, prompt, list)
            }
            require(chats.map { it.id }.distinct().size == chats.size && chats.sumOf { it.turns.size } <= ChatLimits.TOTAL_TURNS)
            val active = json.optString("activeId").takeIf { id -> chats.any { it.id == id } }
            val last = json.optString("lastId").takeIf { id -> chats.any { it.id == id } }
            ChatState(chats.sortedByDescending { it.updatedAt }, active, last)
        } catch (_: Exception) {
            ChatState(error = "Не удалось прочитать чаты. Файл не перезаписан.")
        }
    }

    private fun checkReadable() {
        check(_state.value.error == null) { _state.value.error ?: "Хранилище чатов недоступно" }
    }
    private fun save(next: ChatState) {
        checkReadable()
        val array = JSONArray()
        for (chat in next.chats) {
            val turns = JSONArray()
            for (turn in chat.turns) turns.put(JSONObject().put("id", turn.id).put("question", turn.question)
                .put("answer", turn.answer).put("createdAt", turn.createdAt))
            array.put(JSONObject().put("id", chat.id).put("title", chat.title).put("updatedAt", chat.updatedAt)
                .put("depth", chat.depth).put("prompt", chat.prompt).put("automaticTitle", chat.automaticTitle).put("turns", turns))
        }
        val bytes = JSONObject().put("version", 1).put("activeId", next.activeId ?: "")
            .put("lastId", next.lastId ?: "").put("chats", array).toString().toByteArray(Charsets.UTF_8)
        val out = file.startWrite()
        try { out.write(bytes); file.finishWrite(out) }
        catch (e: Exception) { file.failWrite(out); throw e }
        _state.value = next
    }
    private fun id() = UUID.randomUUID().toString().replace("-", "")
    fun create(): SavedChat = synchronized(lock) {
        checkReadable()
        val current = _state.value
        require(current.chats.size < ChatLimits.MAX_CHATS) { "Лимит 50 чатов. Удали ненужный чат." }
        val chat = SavedChat(id(), "Новый чат", System.currentTimeMillis())
        save(current.copy(chats = listOf(chat) + current.chats, activeId = chat.id, lastId = chat.id))
        chat
    }
    fun select(id: String): SavedChat = synchronized(lock) {
        checkReadable()
        val current = _state.value
        val chat = current.chats.firstOrNull { it.id == id } ?: error("Чат не найден")
        if (current.activeId != id || current.lastId != id) save(current.copy(activeId = id, lastId = id))
        chat
    }
    fun resume(): SavedChat = synchronized(lock) {
        checkReadable()
        val current = _state.value
        val id = current.activeId ?: current.lastId ?: current.chats.firstOrNull()?.id
        if (id == null) create() else select(id)
    }
    fun quick() = synchronized(lock) {
        checkReadable()
        val current = _state.value
        if (current.activeId != null) save(current.copy(activeId = null, lastId = current.activeId))
    }
    fun find(id: String): SavedChat? = state.value.chats.firstOrNull { it.id == id }
    fun settings(id: String, rawTitle: String, depth: Int, prompt: String) = synchronized(lock) {
        val current = _state.value
        val chat = current.chats.firstOrNull { it.id == id } ?: error("Чат не найден")
        val title = ChatLimits.title(rawTitle)
        require(title.isNotBlank() && depth in 1..20 && prompt.length <= ChatLimits.MAX_PROMPT) { "Проверь название, глубину контекста и промпт" }
        val next = chat.copy(title = title, depth = depth, prompt = prompt.trim(), automaticTitle = false)
        save(current.copy(chats = current.chats.map { if (it.id == id) next else it }))
    }
    fun delete(id: String) = synchronized(lock) {
        val current = _state.value
        require(current.chats.any { it.id == id }) { "Чат не найден" }
        save(current.copy(chats = current.chats.filterNot { it.id == id },
            activeId = current.activeId.takeUnless { it == id }, lastId = current.lastId.takeUnless { it == id }))
    }
    fun checkCapacity(chat: SavedChat, replacing: Boolean) {
        checkReadable()
        if (!replacing) require(chat.turns.size < ChatLimits.MAX_TURNS &&
            state.value.chats.sumOf { it.turns.size } < ChatLimits.TOTAL_TURNS) { "Лимит истории. Создай новый чат или удали ненужные." }
    }
    fun complete(chatId: String, question: String, answer: String, replaceId: String? = null) = synchronized(lock) {
        val current = _state.value
        val chat = current.chats.firstOrNull { it.id == chatId } ?: error("Чат не найден")
        checkCapacity(chat, replaceId != null)
        require(replaceId == null || chat.turns.lastOrNull()?.id == replaceId) { "История изменилась" }
        require(question.isNotBlank() && answer.isNotBlank())
        val now = System.currentTimeMillis()
        val turn = ChatTurn(id(), ChatLimits.clip(question, 12_000), ChatLimits.clip(answer, 24_000), now)
        val turns = (if (replaceId == null) chat.turns else chat.turns.dropLast(1)) + turn
        val title = if (chat.automaticTitle && chat.turns.isEmpty()) ChatLimits.title(question).ifBlank { "Новый чат" } else chat.title
        val next = chat.copy(title = title, turns = turns, updatedAt = now, automaticTitle = false)
        save(current.copy(chats = listOf(next) + current.chats.filterNot { it.id == chatId }))
    }
    fun listForStick(): JSONObject {
        checkReadable()
        val current = state.value
        val array = JSONArray()
        for (chat in current.chats) {
            // Escaped JSON is bounded even when the title consists of quotes.
            array.put(JSONObject().put("id", chat.id).put("title", chat.title).put("count", chat.turns.size))
        }
        return JSONObject().put("chats", array).put("active", current.activeId ?: "")
    }
    fun detailForStick(chat: SavedChat): JSONObject {
        val turn = chat.turns.lastOrNull()
        var q = 3_000; var a = 6_000
        while (true) {
            val json = JSONObject().put("id", chat.id).put("title", chat.title).put("count", chat.turns.size)
                .put("question", ChatLimits.clip(turn?.question.orEmpty(), q)).put("answer", ChatLimits.clip(turn?.answer.orEmpty(), a))
                .put("truncated", turn != null && (ChatLimits.clip(turn.question, q) != turn.question || ChatLimits.clip(turn.answer, a) != turn.answer))
            if (json.toString().toByteArray(Charsets.UTF_8).size <= 14_000) return json
            q /= 2; a /= 2
        }
    }
}
