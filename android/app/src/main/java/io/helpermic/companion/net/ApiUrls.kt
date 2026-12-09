package io.helpermic.companion.net

import okhttp3.HttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull

object ApiUrls {
    fun base(value: String): HttpUrl {
        val raw = value.trim()
        require(raw.isNotEmpty() && raw.length <= 2048) { "Введите адрес API: http://… или https://…" }
        require(!raw.any { it.isWhitespace() || it.code < 32 }) { "В адресе API не должно быть пробелов" }
        val url = raw.toHttpUrlOrNull() ?: throw IllegalArgumentException("Неверный адрес API")
        require(raw.startsWith("http://", true) || raw.startsWith("https://", true)) {
            "Укажите http:// для локального сервера или https:// для защищённого API"
        }
        require(url.username.isEmpty() && url.password.isEmpty() && url.query == null && url.fragment == null) {
            "Адрес API не должен содержать логин, пароль, параметры или #. Ключ вводится отдельно."
        }
        var path = url.encodedPath.trimEnd('/')
        for (suffix in listOf("/audio/transcriptions", "/chat/completions", "/models")) {
            if (path.endsWith(suffix)) path = path.removeSuffix(suffix)
        }
        if (path.isEmpty()) path = "/v1"
        return url.newBuilder().encodedPath(path).build()
    }

    fun endpoint(value: String, route: String): HttpUrl {
        require(route in listOf("models", "chat/completions", "audio/transcriptions"))
        val base = base(value)
        return base.newBuilder().encodedPath(base.encodedPath.trimEnd('/') + "/" + route).build()
    }

    fun validateKey(key: String) {
        require(key.length <= 4096 && key.all { it.code in 32..126 }) { "Некорректный API-ключ" }
    }
}
