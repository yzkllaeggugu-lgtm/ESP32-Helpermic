package io.helpermic.companion.net

import kotlinx.coroutines.CancellationException
import java.io.IOException

data class SetupConnectionProblem(val title: String, val message: String, val showVpnSettings: Boolean)

class SetupConnectionException(val problem: SetupConnectionProblem, cause: Throwable? = null) :
    IOException(problem.message, cause)

/** These failures are classified only for the Wi-Fi-bound setup connection, never for model APIs. */
internal object SetupNetworkErrors {
    private val permission = Regex("\\bEPERM\\b|\\bEACCES\\b|operation not permitted|permission denied", RegexOption.IGNORE_CASE)

    fun isPermissionDenied(error: Throwable): Boolean = generateSequence(error) { it.cause }
        .take(12) // A malformed/cyclic cause chain must not hang error handling.
        .any { permission.containsMatchIn(it.message.orEmpty()) }

    fun explain(error: Exception, vpnActive: Boolean): SetupConnectionException {
        if (error is CancellationException) throw error
        if (error is SetupConnectionException) return error
        if (isPermissionDenied(error)) return SetupConnectionException(SetupConnectionProblem(
            title = "Доступ к стику запрещён",
            message = "Android не разрешил соединение через Wi-Fi стика (EPERM/EACCES). " +
                (if (vpnActive) "Сейчас активен VPN — он может запрещать прямое подключение. " else "Такое ограничение может задавать VPN. ") +
                "Разреши локальную сеть/LAN в настройках VPN. Если такого режима нет, временно отключи VPN для первой настройки.\n\n" +
                "Проверь системный параметр VPN «Блокировать соединения без VPN»: с ним прямой доступ к стику может быть запрещён. " +
                "Исключение HelperMic из VPN затронет всё приложение, включая запросы к API.\n\n" +
                "После изменения настроек снова подключись к HelperMic-Setup и нажми «Проверить снова». Приложение не обходит ограничения VPN.",
            showVpnSettings = true,
        ), error)
        return SetupConnectionException(SetupConnectionProblem(
            title = "Не удалось связаться со стиком",
            message = (error.message?.take(240) ?: "Стик не ответил") +
                "\n\nПодключись к HelperMic-Setup и останься в сети без интернета. " +
                "«Проверить снова» только ищет устройство — данные точки доступа повторно не отправляются.",
            showVpnSettings = false,
        ), error)
    }
}
