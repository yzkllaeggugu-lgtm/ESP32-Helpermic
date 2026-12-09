package io.helpermic.companion.net

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import io.helpermic.companion.data.StickInfo
import okhttp3.ConnectionPool
import okhttp3.Dns
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.io.IOException
import java.net.InetAddress
import java.util.concurrent.TimeUnit

internal class DeviceProvisioner(context: Context) {
    private val connectivity = context.getSystemService(ConnectivityManager::class.java)

    suspend fun inspect(): StickInfo = inspect(client(wifi()))

    suspend fun provision(ssid: String, password: String, token: String): StickInfo {
        validateWifi(ssid, password)
        val client = client(wifi())
        val info = inspect(client)
        val payload = JSONObject().put("protocol", 1).put("ssid", ssid).put("password", password)
            .put("phone_port", 8765).put("token", token)
        val request = Request.Builder().url("http://192.168.4.1/api/provision")
            .post(payload.toString().toRequestBody("application/json; charset=utf-8".toMediaType())).build()
        val result = HttpTransport.execute(client, request, 8_192)
        if (result.code !in 200..299) {
            val detail = runCatching { JSONObject(result.text).optString("error") }.getOrNull()
            throw IOException("Стик не принял настройки (HTTP ${result.code})" + if (!detail.isNullOrBlank()) ": ${detail.take(180)}" else "")
        }
        return info
    }

    private suspend fun inspect(client: OkHttpClient): StickInfo {
        val result = HttpTransport.execute(client, Request.Builder().url("http://192.168.4.1/api/info").get().build(), 8_192)
        if (result.code != 200) throw IOException("Не удалось прочитать данные стика (HTTP ${result.code})")
        val json = runCatching { JSONObject(result.text) }.getOrElse { throw IOException("По этому адресу нет HelperMic") }
        val info = StickInfo(json.optInt("protocol"), json.optString("device"), json.optString("version"))
        require(info.protocol == 1 && info.device.startsWith("HelperMic")) {
            "Нужна прошивка HelperMic 0.4.0 или новее с протоколом приложения v1"
        }
        return info
    }

    private fun wifi(): Network {
        val networks = connectivity.allNetworks.filter {
            connectivity.getNetworkCapabilities(it)?.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) == true
        }
        return networks.firstOrNull { network ->
            connectivity.getLinkProperties(network)?.linkAddresses?.any {
                it.address.hostAddress?.startsWith("192.168.4.") == true
            } == true
        } ?: throw IOException("Подключитесь в настройках Wi-Fi к HelperMic-Setup. Пароль показан на экране стика. Если Android спросит, останьтесь в сети без интернета.")
    }

    private fun client(network: Network) = OkHttpClient.Builder()
        .socketFactory(network.socketFactory)
        .dns(object : Dns {
            override fun lookup(hostname: String): List<InetAddress> = network.getAllByName(hostname).toList()
        })
        .connectionPool(ConnectionPool(0, 1, TimeUnit.SECONDS))
        .connectTimeout(8, TimeUnit.SECONDS).readTimeout(8, TimeUnit.SECONDS)
        .writeTimeout(8, TimeUnit.SECONDS).callTimeout(15, TimeUnit.SECONDS)
        .followRedirects(false).followSslRedirects(false).retryOnConnectionFailure(false).build()

    companion object {
        fun validateWifi(ssid: String, password: String) {
            require(ssid.toByteArray(Charsets.UTF_8).size in 1..32 && ssid.none { it.code < 32 }) {
                "Имя точки доступа должно занимать от 1 до 32 байт и не содержать переносов строк"
            }
            val size = password.toByteArray(Charsets.UTF_8).size
            require((size == 0 || size in 8..63) && password.none { it.code < 32 }) {
                "Пароль точки доступа: 8–63 байта, либо пустой для открытой сети"
            }
        }
    }
}
