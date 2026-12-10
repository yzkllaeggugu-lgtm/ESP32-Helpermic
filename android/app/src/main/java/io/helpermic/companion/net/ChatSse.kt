package io.helpermic.companion.net

import org.json.JSONObject
import org.json.JSONArray
import java.io.IOException

/** SSE event parser. Does not expose hidden reasoning fields, tool calls or incomplete JSON. */
internal class ChatSse(private val onPreview: (String) -> Unit) {
    private val event = StringBuilder()
    private val answer = StringBuilder()
    private var finished = false
    var done = false
        private set

    fun line(value: String) {
        if (done) return
        if (value.isEmpty()) { dispatch(); return }
        if (!value.startsWith("data:")) return
        val data = value.substring(5).removePrefix(" ")
        if (event.length + data.length > 65_536) throw IOException("SSE event too large")
        if (event.isNotEmpty()) event.append('\n')
        event.append(data)
    }

    private fun dispatch() {
        if (event.isEmpty() || done) return
        val data = event.toString().trim()
        event.setLength(0)
        if (data == "[DONE]") { done = true; return }
        val json = JSONObject(data)
        if (json.has("error")) throw IOException("Ошибка API: " + json.optJSONObject("error")?.optString("message").orEmpty().take(300))
        val choice = json.optJSONArray("choices")?.optJSONObject(0) ?: return
        val delta = choice.optJSONObject("delta")?.opt("content")
        val text = when (delta) {
            is String -> delta
            is JSONArray -> (0 until delta.length()).mapNotNull { delta.optJSONObject(it)?.opt("text") as? String }.joinToString("")
            else -> ""
        }
        if (text.isNotEmpty()) {
            if (answer.length + text.length > 24_000) throw IOException("Ответ модели слишком большой")
            answer.append(text)
            onPreview(answer.toString())
        }
        val reason = choice.opt("finish_reason") as? String
        if (reason != null && reason.isNotBlank()) {
            if (reason != "stop" && reason != "length") throw IOException("Модель завершила ответ: " + reason.take(80))
            finished = true
        }
    }

    fun finish(): String {
        dispatch()
        if (!done && !finished) throw IOException("SSE-поток оборвался до завершения")
        return answer.toString().trim().takeIf { it.isNotBlank() }
            ?: throw IOException("Модель не вернула текст")
    }
}
