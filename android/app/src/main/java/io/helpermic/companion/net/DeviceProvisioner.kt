package io.helpermic.companion.net

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import io.helpermic.companion.data.StickInfo
import kotlinx.coroutines.CancellationException
import okhttp3.ConnectionPool
import okhttp3.Dns
import okhttp3.OkHttpClient
import java.io.IOException
import java.net.Inet4Address
import java.net.InetAddress
import java.util.concurrent.TimeUnit

internal class DeviceProvisioner(context: Context) {
    private val connectivity = context.getSystemService(ConnectivityManager::class.java)

    suspend fun inspect(): StickInfo = withSelectedWifi { it.inspect() }

    suspend fun provision(ssid: String, password: String, token: String): StickInfo {
        validateWifi(ssid, password)
        return withSelectedWifi { it.provision(ssid, password, token) }
    }

    private suspend fun <T> withSelectedWifi(action: suspend (StickSetupExchange) -> T): T {
        try {
            // Select a fresh Network for every user-initiated retry, including after a VPN toggle.
            val network = wifi()
            return action(StickSetupExchange(client(network), ensureSelectedNetwork = {
                check(isSetupWifi(network)) { "Сеть стика изменилась. Подключись к HelperMic-Setup ещё раз." }
            }))
        } catch (cancelled: CancellationException) {
            throw cancelled
        } catch (error: Exception) {
            throw SetupNetworkErrors.explain(error, vpnActive())
        }
    }

    private fun wifi(): Network = connectivity.allNetworks.firstOrNull(::isSetupWifi)
        ?: throw IOException("Не найдена Wi-Fi сеть HelperMic-Setup. Пароль показан на экране стика.")

    private fun isSetupWifi(network: Network): Boolean {
        val capabilities = connectivity.getNetworkCapabilities(network) ?: return false
        if (!capabilities.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ||
            capabilities.hasTransport(NetworkCapabilities.TRANSPORT_VPN) ||
            !capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_VPN)) return false
        return connectivity.getLinkProperties(network)?.linkAddresses?.any {
            it.address is Inet4Address && it.address.hostAddress?.startsWith("192.168.4.") == true
        } == true
    }

    private fun vpnActive(): Boolean = runCatching {
        connectivity.activeNetwork?.let { connectivity.getNetworkCapabilities(it) }
            ?.hasTransport(NetworkCapabilities.TRANSPORT_VPN) == true
    }.getOrDefault(false)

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
