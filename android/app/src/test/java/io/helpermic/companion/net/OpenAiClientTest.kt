package io.helpermic.companion.net

import io.helpermic.companion.data.AppSettings
import kotlinx.coroutines.runBlocking
import okhttp3.mockwebserver.MockResponse
import okhttp3.mockwebserver.MockWebServer
import org.json.JSONObject
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import java.io.IOException
import java.util.concurrent.TimeUnit

class OpenAiClientTest {
    private lateinit var server: MockWebServer
    private lateinit var settings: AppSettings
    private val api = OpenAiClient()

    @Before fun start() {
        server = MockWebServer().apply { start() }
        settings = AppSettings(
            apiBaseUrl = server.url("/v1").toString(), apiKey = "test-chat-key", chatModel = "my-russian-model",
            chatEnabled = true, sttBaseUrl = server.url("/speech/v1").toString(), sttApiKey = "test-speech-key", sttModel = "local-whisper",
        )
    }
    @After fun stop() { server.shutdown() }

    @Test fun chatUsesConfiguredRouteKeyModelAndUserText() = runBlocking {
        server.enqueue(MockResponse().setBody("{\"choices\":[{\"message\":{\"content\":\"Ответ по-русски\"}}]}"))
        assertEquals("Ответ по-русски", api.chat("Что такое Wi-Fi?", settings.copy(liveAi = false)))
        val request = server.takeRequest(2, TimeUnit.SECONDS)!!
        assertEquals("/v1/chat/completions", request.path)
        assertEquals("Bearer test-chat-key", request.getHeader("Authorization"))
        val payload = JSONObject(request.body.readUtf8())
        assertEquals("my-russian-model", payload.getString("model"))
        assertFalse(payload.getBoolean("stream"))
        assertEquals("Что такое Wi-Fi?", payload.getJSONArray("messages").getJSONObject(1).getString("content"))
    }

    @Test fun streamingChatDeliversPartialTextWithoutSecondRequest() = runBlocking {
        server.enqueue(MockResponse().setHeader("Content-Type", "text/event-stream")
            .setChunkedBody(
                "data: {\"choices\":[{\"delta\":{\"content\":\"Привет\"}}]}\n\n" +
                "data: {\"choices\":[{\"delta\":{\"content\":\" мир\"}}]}\n\n" +
                "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}]}\n\n" +
                "data: [DONE]\n\n", 7))
        val previews = mutableListOf<String>()
        val answer = api.chat("Вопрос", settings.copy(liveAi = true), onPreview = { previews.add(it) })
        assertEquals("Привет мир", answer)
        assertEquals(listOf("Привет", "Привет мир"), previews)
        val request = server.takeRequest(2, TimeUnit.SECONDS)!!
        assertTrue(JSONObject(request.body.readUtf8()).getBoolean("stream"))
        assertEquals(1, server.requestCount)
    }

    @Test fun speechUploadIsWavMultipartWithRussianLanguage() = runBlocking {
        server.enqueue(MockResponse().setBody("{\"text\":\"Привет, мир\"}"))
        assertEquals("Привет, мир", api.transcribe("RIFFtestaudio".toByteArray(), settings))
        val request = server.takeRequest(2, TimeUnit.SECONDS)!!
        assertEquals("/speech/v1/audio/transcriptions", request.path)
        assertEquals("Bearer test-speech-key", request.getHeader("Authorization"))
        assertTrue(request.getHeader("Content-Type")!!.startsWith("multipart/form-data; boundary="))
        val body = request.body.readUtf8()
        assertTrue(body.contains("name=\"model\""))
        assertTrue(body.contains("\r\n\r\nlocal-whisper\r\n"))
        assertTrue(body.contains("name=\"language\""))
        assertTrue(body.contains("\r\n\r\nru\r\n"))
        assertTrue(body.contains("filename=\"voice.wav\""))
        assertTrue(body.contains("Content-Type: audio/wav"))
        assertTrue(body.contains("RIFFtestaudio"))
    }

    @Test fun localServerWorksWithoutApiKey() = runBlocking {
        server.enqueue(MockResponse().setBody("{\"text\":\"Текст\"}"))
        assertEquals("Текст", api.transcribe(ByteArray(44), settings.copy(sttApiKey = "")))
        assertEquals(null, server.takeRequest(2, TimeUnit.SECONDS)!!.getHeader("Authorization"))
    }

    @Test fun neverForwardsCredentialsThroughRedirects() = runBlocking {
        server.enqueue(MockResponse().setResponseCode(307).addHeader("Location", "https://different.example/collect"))
        val failure = runCatching { api.chat("Вопрос", settings) }.exceptionOrNull()
        assertTrue(failure is IOException)
        assertTrue(failure!!.message!!.contains("HTTP 307"))
        assertEquals(1, server.requestCount)
    }

    @Test fun reportsApiErrorAndRejectsMissingTranscript() = runBlocking {
        server.enqueue(MockResponse().setResponseCode(401).setBody("{\"error\":{\"message\":\"Invalid token\"}}"))
        val error = runCatching { api.chat("Вопрос", settings) }.exceptionOrNull()
        assertTrue(error!!.message!!.contains("HTTP 401: Invalid token"))
        server.enqueue(MockResponse().setBody("{\"text\":null}"))
        assertTrue(runCatching { api.transcribe(ByteArray(44), settings) }.exceptionOrNull() is IOException)
        server.enqueue(MockResponse().setBody("<html>not an API</html>"))
        assertTrue(runCatching { api.chat("Вопрос", settings) }.exceptionOrNull() is IOException)
    }

    @Test fun boundsOversizedApiResponse() = runBlocking {
        server.enqueue(MockResponse().setBody("x".repeat(262_145)))
        val error = runCatching { api.chat("Вопрос", settings) }.exceptionOrNull()
        assertTrue(error is IOException)
        assertTrue(error!!.message!!.contains("слишком большой"))
    }
}
