package io.helpermic.companion.net

import io.helpermic.companion.data.AppSettings
import io.helpermic.companion.data.ChatTurn
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.MultipartBody
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONArray
import org.json.JSONObject
import java.io.IOException
import java.util.concurrent.TimeUnit

/** OpenAI-compatible endpoints; accepts HTTP explicitly and verifies normal TLS for HTTPS. */
internal class OpenAiClient {
    private val client = OkHttpClient.Builder()
        .connectTimeout(15, TimeUnit.SECONDS)
        .readTimeout(120, TimeUnit.SECONDS)
        .writeTimeout(30, TimeUnit.SECONDS)
        .callTimeout(150, TimeUnit.SECONDS)
        .followRedirects(false)
        .followSslRedirects(false)
        .retryOnConnectionFailure(false)
        .build()

    suspend fun transcribe(wav: ByteArray, settings: AppSettings): String {
        val body = MultipartBody.Builder().setType(MultipartBody.FORM)
            .addFormDataPart("model", settings.sttModel.trim())
            .addFormDataPart("language", "ru")
            .addFormDataPart("file", "voice.wav", wav.toRequestBody("audio/wav".toMediaType()))
            .build()
        val request = authorized(Request.Builder().url(ApiUrls.endpoint(settings.sttBaseUrl, "audio/transcriptions")), settings.sttApiKey)
            .post(body).build()
        val json = parse(HttpTransport.execute(client, request))
        return (json.opt("text") as? String)?.trim()?.takeIf { it.isNotBlank() }
            ?: throw IOException("Сервер распознавания не вернул текст")
    }

    suspend fun chat(text: String, settings: AppSettings, history: List<ChatTurn> = emptyList(),
        customPrompt: String = "", onPreview: (String) -> Unit = {}): String {
        val system = "Отвечай по-русски, ясно и кратко. Поддерживаются Markdown: заголовки, " +
            "жирный, курсив, <u>подчёркивание</u>, зачёркивание, списки, цитаты, ссылки, inline-код и блоки кода; " +
            "для математики используй LaTeX в \\(...\\) или \\[...\\]. " +
            "По возможности укладывайся в 1200 символов: ответ также виден на маленьком экране M5Stick."
        val messages = JSONArray().put(JSONObject().put("role", "system").put("content",
            system + if (customPrompt.isBlank()) "" else "\n\nНастройки этого чата:\n$customPrompt"))
        for (turn in history) {
            messages.put(JSONObject().put("role", "user").put("content", turn.question))
            messages.put(JSONObject().put("role", "assistant").put("content", turn.answer))
        }
        messages.put(JSONObject().put("role", "user").put("content", text))
        val payload = JSONObject().apply {
            put("model", settings.chatModel.trim())
            put("stream", settings.liveAi)
            put("max_tokens", 700)
            put("messages", messages)
        }
        val request = authorized(Request.Builder().url(ApiUrls.endpoint(settings.apiBaseUrl, "chat/completions")), settings.apiKey)
            .header("Accept", if (settings.liveAi) "text/event-stream, application/json" else "application/json")
            .post(payload.toString().toRequestBody("application/json; charset=utf-8".toMediaType())).build()
        val json = parse(if (settings.liveAi) HttpTransport.stream(client, request, onPreview)
            else HttpTransport.execute(client, request))
        val content = json.optJSONArray("choices")?.optJSONObject(0)?.optJSONObject("message")?.opt("content")
        val answer = when (content) {
            is String -> content
            is JSONArray -> (0 until content.length()).mapNotNull { content.optJSONObject(it)?.optString("text") }.joinToString("\n")
            else -> ""
        }.trim()
        if (answer.isBlank()) throw IOException("Модель вернула пустой ответ. Проверьте её идентификатор и совместимость API.")
        return answer
    }

    suspend fun test(settings: AppSettings): String {
        if (settings.chatModel.isNotBlank()) {
            val answer = chat("Ответь одним словом: Готово.", settings)
            return "API ответил: ${answer.take(180)}"
        }
        val request = authorized(Request.Builder().url(ApiUrls.endpoint(settings.apiBaseUrl, "models")), settings.apiKey).get().build()
        val json = parse(HttpTransport.execute(client, request))
        val count = json.optJSONArray("data")?.length()
        return if (count != null) "API доступен. В списке моделей: $count. Введите точный ID нужной модели." else "API доступен. Введите точный ID модели."
    }

    private fun authorized(builder: Request.Builder, key: String): Request.Builder {
        ApiUrls.validateKey(key)
        builder.header("Accept", "application/json")
        if (key.isNotBlank()) builder.header("Authorization", "Bearer ${key.trim()}")
        return builder
    }

    private fun parse(result: HttpResult): JSONObject {
        val json = runCatching { JSONObject(result.text) }.getOrNull()
        if (result.code !in 200..299) {
            val detail = json?.optJSONObject("error")?.optString("message")
                ?: (json?.opt("error") as? String)
                ?: json?.optString("message")
            throw IOException("HTTP ${result.code}" + if (!detail.isNullOrBlank()) ": ${detail.take(300)}" else ": сервер отклонил запрос")
        }
        return json ?: throw IOException("API вернул не JSON. Проверьте адрес с /v1 и нужный маршрут.")
    }
}
