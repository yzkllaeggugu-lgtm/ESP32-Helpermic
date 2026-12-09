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
}
