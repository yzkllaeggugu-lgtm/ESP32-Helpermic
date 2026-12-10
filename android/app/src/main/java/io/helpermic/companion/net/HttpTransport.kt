package io.helpermic.companion.net

import kotlinx.coroutines.suspendCancellableCoroutine
import okhttp3.Call
import okhttp3.Callback
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import java.io.ByteArrayOutputStream
import java.io.IOException
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException

internal data class HttpResult(val code: Int, val text: String)

internal object HttpTransport {
    suspend fun execute(client: OkHttpClient, request: Request, limit: Int = 262_144): HttpResult =
        suspendCancellableCoroutine { continuation ->
            val call = client.newCall(request)
            continuation.invokeOnCancellation { call.cancel() }
            call.enqueue(object : Callback {
                override fun onFailure(call: Call, e: IOException) {
                    if (continuation.isActive) continuation.resumeWithException(e)
                }

                override fun onResponse(call: Call, response: Response) {
                    try {
                        response.use {
                            val body = it.body ?: throw IOException("Сервер вернул пустой ответ")
                            if (body.contentLength() > limit) throw IOException("Ответ сервера слишком большой")
                            val bytes = ByteArrayOutputStream()
                            val chunk = ByteArray(8_192)
                            body.byteStream().use { stream ->
                                while (true) {
                                    val count = stream.read(chunk)
                                    if (count < 0) break
                                    if (bytes.size() + count > limit) throw IOException("Ответ сервера слишком большой")
                                    bytes.write(chunk, 0, count)
                                }
                            }
                            if (continuation.isActive) continuation.resume(HttpResult(it.code, bytes.toString("UTF-8")))
                        }
                    } catch (e: Exception) {
                        if (continuation.isActive) continuation.resumeWithException(e)
                    }
                }
            })
        }

    /** One request, cancelled together with its job. A JSON response from a
     * non-streaming provider is accepted from the SAME call, never replayed. */
    suspend fun stream(client: OkHttpClient, request: Request,
        onPreview: (String) -> Unit): HttpResult =
        suspendCancellableCoroutine { continuation ->
            val call = client.newCall(request)
            continuation.invokeOnCancellation { call.cancel() }
            call.enqueue(object : Callback {
                override fun onFailure(call: Call, e: IOException) {
                    if (continuation.isActive) continuation.resumeWithException(e)
                }

                override fun onResponse(call: Call, response: Response) {
                    try {
                        val result = response.use {
                            val body = it.body ?: throw IOException("Сервер вернул пустой ответ")
                            val source = body.source()
                            val type = it.header("Content-Type").orEmpty()
                            val looksLikeSse = it.isSuccessful &&
                                (type.contains("text/event-stream", ignoreCase = true) ||
                                (source.request(5) && source.peek().readUtf8(5) == "data:"))
                            if (looksLikeSse) {
                                val parser = ChatSse { text -> if (continuation.isActive) onPreview(text) }
                                var total = 0
                                while (continuation.isActive && !parser.done && !source.exhausted()) {
                                    val line = try { source.readUtf8LineStrict(65_536) }
                                    catch (e: java.io.EOFException) {
                                        throw IOException("SSE line incomplete or too large", e)
                                    }
                                    total += line.length + 1
                                    if (total > 1_048_576) throw IOException("SSE stream too large")
                                    parser.line(line)
                                }
                                val answer = parser.finish()
                                // Normalize to the existing non-streaming decoder.
                                val json = org.json.JSONObject().put("choices", org.json.JSONArray().put(
                                    org.json.JSONObject().put("message", org.json.JSONObject().put("content", answer))))
                                HttpResult(it.code, json.toString())
                            } else {
                                val bytes = ByteArrayOutputStream()
                                val chunk = ByteArray(8192)
                                body.byteStream().use { input ->
                                    while (true) {
                                        val n = input.read(chunk)
                                        if (n < 0) break
                                        if (bytes.size() + n > 262_144) throw IOException("Ответ сервера слишком большой")
                                        bytes.write(chunk, 0, n)
                                    }
                                }
                                HttpResult(it.code, bytes.toString("UTF-8"))
                            }
                        }
                        if (continuation.isActive) continuation.resume(result)
                    } catch (e: Exception) {
                        if (continuation.isActive) continuation.resumeWithException(e)
                    }
                }
            })
        }

}
