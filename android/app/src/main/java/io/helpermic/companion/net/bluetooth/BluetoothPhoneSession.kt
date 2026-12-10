package io.helpermic.companion.net.bluetooth

import io.helpermic.companion.data.StickInfo
import io.helpermic.companion.net.BridgeHttpServer
import org.json.JSONObject

/** Authenticated RFCOMM connection state. A new connection gets a fresh instance, never old requests. */
internal class BluetoothPhoneSession(private val token: String, private val expectedDeviceAddress: String) {
    private var authenticated = false
    private var lastRequestId = 0

    init {
        require(token.matches(Regex("[0-9a-f]{64}")))
        require(expectedDeviceAddress.matches(MAC))
    }

    fun hello(): BluetoothFrame {
        if (authenticated) fail("Bluetooth-сеанс уже подтверждён")
        return BluetoothFrame(JSONObject().put("v", 1).put("type", "hello").put("id", 0).put("length", 0).put("token", token))
    }

    fun validateHelloAckHeader(header: JSONObject, length: Int) {
        BluetoothFrameCodec.validate(header)
        if (authenticated || BluetoothFrameCodec.string(header, "type") != "hello_ack" || length != 0)
            fail("Ожидается подтверждение Bluetooth-подключения")
        val ok = header.opt("ok") as? Boolean ?: fail("Нет подтверждения Bluetooth-подключения")
        if (ok) {
            if (BluetoothFrameCodec.string(header, "device") != "HelperMic") fail("Подключённое устройство не HelperMic")
            val version = BluetoothFrameCodec.string(header, "version")
            if (version.isBlank() || version.length > 32) fail("Некорректная версия прошивки")
            val address = BluetoothFrameCodec.string(header, "device_id")
            if (!address.matches(MAC) || !address.equals(expectedDeviceAddress, ignoreCase = true))
                fail("Адрес стика не совпадает с выбранным Bluetooth-устройством")
        }
    }

    fun acceptHelloAck(frame: BluetoothFrame): StickInfo {
        if (frame.body.isNotEmpty()) fail("Неожиданное тело Bluetooth-рукопожатия")
        validateHelloAckHeader(frame.header, frame.body.size)
        if (frame.header.opt("ok") != true) {
            fail("Стик не подтвердил подключение. Удерживай B 5 секунд для настройки Bluetooth и попробуй снова.")
        }
        authenticated = true
        return StickInfo(1, "HelperMic", BluetoothFrameCodec.string(frame.header, "version"))
    }

    fun validateRequestHeader(header: JSONObject, length: Int) {
        if (!authenticated) fail("Bluetooth-сеанс не подтверждён")
        if (BluetoothFrameCodec.validate(header) != length || BluetoothFrameCodec.string(header, "type") != "request")
            fail("Ожидается Bluetooth-запрос стика")
        val id = BluetoothFrameCodec.integer(header, "id", 1, Int.MAX_VALUE)
        if (id <= lastRequestId) fail("Повторный или устаревший Bluetooth-запрос")
        val method = BluetoothFrameCodec.string(header, "method")
        val path = BluetoothFrameCodec.string(header, "path")
        val contentType = BluetoothFrameCodec.string(header, "content_type")
        val getAllowed = path == "/v1/health" || path == "/v1/inbox" || path == "/v1/notes" ||
            path == "/v1/chats" || NOTE_PATH.matches(path) || JOB_PATH.matches(path)
        val ackAllowed = ACK_PATH.matches(path)
        val chatAction = path in listOf("/v1/chats/new", "/v1/chats/resume", "/v1/chats/quick") || CHAT_SELECT_PATH.matches(path)
        when {
            method == "GET" && getAllowed -> if (length != 0 || contentType.isNotEmpty()) fail("GET Bluetooth-запрос должен быть пустым")
            method == "POST" && LIVE_CHUNK.matches(path) -> if (contentType != "audio/pcm" || length !in 2..8192 || length % 2 != 0) fail("Неверный PCM-блок")
            method == "POST" && LIVE_CONTROL.matches(path) -> if (length != 0 || contentType.isNotEmpty()) fail("Неверная команда live STT")
            method == "POST" && path == "/v1/jobs" -> if (contentType != "audio/wav") fail("Ожидается WAV со стика")
            method == "POST" && (ackAllowed || chatAction) -> if (length != 0 || contentType.isNotEmpty()) fail("Подтверждение должно быть пустым")
            else -> fail("Неизвестный маршрут Bluetooth-запроса")
        }
    }

    fun handle(frame: BluetoothFrame, handler: (BridgeHttpServer.Request) -> BridgeHttpServer.Response): BluetoothFrame {
        validateRequestHeader(frame.header, frame.body.size)
        val id = BluetoothFrameCodec.integer(frame.header, "id", 1, Int.MAX_VALUE)
        // Consume before dispatch: even a handler error must never cause a POST to run twice.
        lastRequestId = id
        val response = handler(BridgeHttpServer.Request(
            BluetoothFrameCodec.string(frame.header, "method"), BluetoothFrameCodec.string(frame.header, "path"),
            mapOf("content-type" to BluetoothFrameCodec.string(frame.header, "content_type")), frame.body,
        ))
        val body = response.json.toByteArray(Charsets.UTF_8)
        if (response.status !in 200..599 || body.size > BluetoothFrameCodec.MAX_RESPONSE_BYTES) fail("Bluetooth-ответ слишком большой или некорректный")
        return BluetoothFrame(JSONObject().put("v", 1).put("type", "response").put("id", id)
            .put("status", response.status).put("content_type", "application/json").put("length", body.size), body)
    }

    private fun fail(message: String): Nothing = throw BluetoothProtocolException(message)

    private companion object {
        val MAC = Regex("(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}")
        val LIVE_CHUNK = Regex("/v1/live/[0-9a-f]{32}/chunk/[0-9]{1,6}")
        val LIVE_CONTROL = Regex("/v1/live/start|/v1/live/[0-9a-f]{32}/(?:cancel|finish/[0-9]{1,6})")
        val JOB_PATH = Regex("/v1/jobs/[0-9a-f]{32}")
        val NOTE_PATH = Regex("/v1/notes/[0-9a-f]{32}")
        val CHAT_SELECT_PATH = Regex("/v1/chats/[0-9a-f]{32}/select")
        val ACK_PATH = Regex("/v1/inbox/[0-9a-f]{32}/ack")
    }
}
