package io.helpermic.companion.net

import io.helpermic.companion.BuildConfig
import io.helpermic.companion.data.StickInfo
import okhttp3.HttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.io.IOException
import java.net.Proxy

/** One selected Wi-Fi client. No default-network fallback and no replay of a settings write. */
internal class StickSetupExchange(
    client: OkHttpClient,
    private val baseUrl: HttpUrl = "http://192.168.4.1/".toHttpUrl(),
    private val ensureSelectedNetwork: () -> Unit = {},
) {
    private val transport = client.newBuilder().proxy(Proxy.NO_PROXY)
        .followRedirects(false).followSslRedirects(false).retryOnConnectionFailure(false).build()

    suspend fun inspect(): StickInfo {
        ensureSelectedNetwork()
        val result = HttpTransport.execute(transport, request("api/info").get().build(), 8_192)
        if (result.code != 200) throw IOException("Не удалось прочитать данные стика (HTTP ${result.code})")
        val json = runCatching { JSONObject(result.text) }.getOrElse { throw IOException("По этому адресу нет HelperMic") }
        val protocol = json.opt("protocol") as? Number
        require(protocol?.toDouble() == 1.0 && json.optString("device") == "HelperMic" &&
            json.optString("mode") == "setup" && json.optString("device_id").matches(MAC)) {
            "Устройство не подтвердило режим настройки HelperMic. Удерживай B 5 секунд и подключись к его Wi-Fi."
        }
        return StickInfo(1, "HelperMic", json.optString("version"))
    }

    suspend fun provision(ssid: String, password: String, token: String): StickInfo {
        val info = inspect()
        ensureSelectedNetwork()
        val payload = JSONObject().put("protocol", 1).put("ssid", ssid).put("password", password)
            .put("phone_port", 8765).put("token", token)
        val result = HttpTransport.execute(transport, request("api/provision")
            .post(payload.toString().toRequestBody("application/json; charset=utf-8".toMediaType())).build(), 8_192)
        if (result.code !in 200..299) {
            val detail = runCatching { JSONObject(result.text).optString("error") }.getOrNull()
            throw IOException("Стик не принял настройки (HTTP ${result.code})" + if (!detail.isNullOrBlank()) ": ${detail.take(180)}" else "")
        }
        val ack = runCatching { JSONObject(result.text) }.getOrNull()
        if (ack?.optBoolean("ok") != true || ack?.optInt("protocol") != 1) {
            throw IOException("Стик не подтвердил сохранение. Включи точку доступа и проверь связь; автоматической повторной отправки не будет.")
        }
        return info
    }

    private fun request(path: String) = Request.Builder().url(baseUrl.resolve(path)!!)
        .header("User-Agent", "HelperMic-Android/${BuildConfig.VERSION_NAME}")

    private companion object {
        val MAC = Regex("(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}")
    }
}
