package io.helpermic.companion.net.bluetooth

import org.json.JSONObject
import org.json.JSONTokener
import java.io.EOFException
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.nio.ByteBuffer
import java.nio.charset.CodingErrorAction

internal data class BluetoothFrame(val header: JSONObject, val body: ByteArray = byteArrayOf())
internal class BluetoothProtocolException(message: String) : IOException(message)

/** Protocol v1 is length-prefixed. A bad frame always ends its session; never resynchronise in audio. */
internal object BluetoothFrameCodec {
    const val MAX_HEADER_BYTES = 1_024
    const val MAX_BODY_BYTES = 960_044
    const val MAX_RESPONSE_BYTES = 16_384

    fun read(input: InputStream, validateHeader: (JSONObject, Int) -> Unit = { _, _ -> }): BluetoothFrame {
        val prefix = readExactly(input, 4)
        val headerLength = (0..3).fold(0L) { value, i -> value or ((prefix[i].toLong() and 255) shl (i * 8)) }
        if (headerLength !in 1..MAX_HEADER_BYTES.toLong()) invalid("Неверный размер Bluetooth-заголовка")
        val text = try {
            Charsets.UTF_8.newDecoder().onMalformedInput(CodingErrorAction.REPORT)
                .onUnmappableCharacter(CodingErrorAction.REPORT).decode(ByteBuffer.wrap(readExactly(input, headerLength.toInt()))).toString()
        } catch (e: java.nio.charset.CharacterCodingException) {
            throw BluetoothProtocolException("Повреждён UTF-8 Bluetooth-заголовок")
        }
        // JSONTokener uses NUL as its end sentinel; a raw NUL could otherwise hide trailing bytes.
        if ('\u0000' in text) invalid("NUL недопустим в Bluetooth JSON")
        val header = try {
            val parser = JSONTokener(text)
            val objectValue = parser.nextValue() as? JSONObject ?: invalid("Bluetooth-заголовок должен быть объектом JSON")
            if (parser.nextClean() != '\u0000') invalid("Лишние данные после Bluetooth-заголовка")
            objectValue
        } catch (e: org.json.JSONException) {
            throw BluetoothProtocolException("Повреждён Bluetooth JSON")
        }
        val length = validate(header)
        // Session/role/authentication validation happens before allocating a potentially large WAV.
        validateHeader(header, length)
        return BluetoothFrame(header, readExactly(input, length))
    }

    fun write(output: OutputStream, frame: BluetoothFrame) {
        val length = validate(frame.header)
        if (length != frame.body.size) invalid("Длина Bluetooth-кадра не совпадает с телом")
        val header = frame.header.toString().toByteArray(Charsets.UTF_8)
        if (header.size !in 1..MAX_HEADER_BYTES) invalid("Bluetooth-заголовок слишком большой")
        output.write(ByteArray(4) { (header.size ushr (it * 8)).toByte() })
        output.write(header)
        output.write(frame.body)
        output.flush()
    }

    fun validate(header: JSONObject): Int {
        if (integer(header, "v", 1, 1) != 1) invalid("Неизвестная версия Bluetooth-протокола")
        val id = integer(header, "id", 0, Int.MAX_VALUE)
        val length = integer(header, "length", 0, MAX_BODY_BYTES)
        when (string(header, "type")) {
            "hello", "hello_ack" -> if (id != 0 || length != 0) invalid("Рукопожатие Bluetooth не должно содержать тело")
            "request" -> if (id == 0) invalid("Неверный ID Bluetooth-запроса")
            "response" -> {
                if (id == 0 || length > MAX_RESPONSE_BYTES) invalid("Неверный размер или ID Bluetooth-ответа")
                integer(header, "status", 200, 599)
                if (string(header, "content_type") != "application/json") invalid("Ожидается JSON Bluetooth-ответ")
            }
            else -> invalid("Неизвестный тип Bluetooth-кадра")
        }
        return length
    }

    fun integer(header: JSONObject, name: String, min: Int, max: Int): Int {
        val value = when (val raw = header.opt(name)) {
            is Int -> raw.toLong()
            is Long -> raw
            else -> invalid("Поле $name должно быть целым числом")
        }
        if (value < min || value > max) invalid("Поле $name выходит за допустимые пределы")
        return value.toInt()
    }

    fun string(header: JSONObject, name: String): String = header.opt(name) as? String
        ?: invalid("Поле $name должно быть строкой")

    private fun readExactly(input: InputStream, length: Int): ByteArray {
        val result = ByteArray(length)
        var offset = 0
        while (offset < length) {
            val count = input.read(result, offset, length - offset)
            if (count < 0) throw EOFException("Bluetooth-соединение прервано посреди кадра")
            if (count == 0) {
                val value = input.read()
                if (value < 0) throw EOFException("Bluetooth-соединение прервано посреди кадра")
                result[offset++] = value.toByte()
            } else offset += count
        }
        return result
    }

    private fun invalid(message: String): Nothing = throw BluetoothProtocolException(message)
}
