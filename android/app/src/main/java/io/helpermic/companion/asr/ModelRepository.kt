package io.helpermic.companion.asr

import android.content.Context
import io.helpermic.companion.BuildConfig
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileOutputStream
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URL
import java.security.MessageDigest
import java.util.concurrent.ConcurrentHashMap
import javax.net.ssl.HttpsURLConnection

data class ModelSpec(
    val id: String,
    val title: String,
    val description: String,
    val bytes: Long,
    val sha256: String,
    val url: String,
    val fileName: String,
)

/** Downloaded model bytes never become selectable until length and SHA-256 both match. */
class ModelRepository(context: Context) {
    private val directory = File(context.applicationContext.filesDir, "speech-models").apply { mkdirs() }

    fun isInstalled(id: String): Boolean = installedFile(id) != null

    fun installedFile(id: String): File? {
        val model = spec(id)
        return File(directory, model.fileName).takeIf { it.isFile && it.length() == model.bytes }
    }

    /** Called on the inference executor; catches disk corruption before native model parsing. */
    internal fun verifiedFile(id: String): File {
        val model = spec(id)
        val file = installedFile(id) ?: error("Сначала скачай модель «${model.title}» в разделе «Голос»")
        val stamp = "${file.absolutePath}:${file.length()}:${file.lastModified()}"
        if (verifiedFiles[stamp] != model.sha256) {
            val hash = file.inputStream().use { input ->
                val digest = MessageDigest.getInstance("SHA-256")
                val buffer = ByteArray(64 * 1024)
                while (true) {
                    val read = input.read(buffer)
                    if (read < 0) break
                    digest.update(buffer, 0, read)
                }
                hex(digest.digest())
            }
            check(hash == model.sha256) { "Модель повреждена. Удали её и скачай заново" }
            verifiedFiles[stamp] = hash
        }
        return file
    }

    suspend fun download(id: String, onProgress: (Long, Long) -> Unit = { _, _ -> }): File =
        withContext(Dispatchers.IO) {
            writes.withLock {
                val model = spec(id)
                if (isInstalled(id)) {
                    val file = verifiedFile(id)
                    onProgress(model.bytes, model.bytes)
                    return@withLock file
                }
                val connection = connect(URL(model.url))
                try {
                    val length = connection.contentLengthLong
                    check(length < 0 || length == model.bytes) { "Сервер вернул неверный размер модели" }
                    connection.inputStream.use { stream -> install(model, stream, onProgress) }
                } finally {
                    connection.disconnect()
                }
            }
        }

    /** Imports exactly a catalog model, never executes arbitrary downloaded models. Closes [input]. */
    suspend fun importModel(id: String, input: InputStream, onProgress: (Long, Long) -> Unit = { _, _ -> }): File {
        try {
            return withContext(Dispatchers.IO) {
                writes.withLock { install(spec(id), input, onProgress) }
            }
        } finally {
            input.close()
        }
    }

    suspend fun delete(id: String): Unit = withContext(Dispatchers.IO) {
        writes.withLock {
            val file = File(directory, spec(id).fileName)
            check(!file.exists() || file.delete()) { "Не удалось удалить модель" }
            verifiedFiles.keys.removeAll { it.startsWith(file.absolutePath + ":") }
            Unit
        }
    }

    private suspend fun install(model: ModelSpec, input: InputStream, progress: (Long, Long) -> Unit): File {
        check(directory.usableSpace > model.bytes + 16L * 1024 * 1024) { "Недостаточно места для модели" }
        val temporary = File.createTempFile("${model.id}-", ".part", directory)
        val destination = File(directory, model.fileName)
        val digest = MessageDigest.getInstance("SHA-256")
        var total = 0L
        var reported = 0L
        try {
            progress(0, model.bytes)
            FileOutputStream(temporary).use { output ->
                val buffer = ByteArray(64 * 1024)
                while (true) {
                    currentCoroutineContext().ensureActive()
                    val read = input.read(buffer)
                    if (read < 0) break
                    total += read
                    check(total <= model.bytes) { "Файл модели больше ожидаемого" }
                    output.write(buffer, 0, read)
                    digest.update(buffer, 0, read)
                    if (total - reported >= 256 * 1024) {
                        progress(total, model.bytes)
                        reported = total
                    }
                }
                output.fd.sync()
            }
            currentCoroutineContext().ensureActive()
            check(total == model.bytes) { "Загрузка оборвалась: получено $total из ${model.bytes} байт" }
            check(hex(digest.digest()) == model.sha256) { "Контрольная сумма модели не совпала. Повтори загрузку" }
            // Same-directory rename is atomic. An interrupted or invalid download leaves the old model intact.
            check(temporary.renameTo(destination)) { "Не удалось сохранить модель" }
            verifiedFiles["${destination.absolutePath}:${destination.length()}:${destination.lastModified()}"] = model.sha256
            progress(model.bytes, model.bytes)
            return destination
        } finally {
            temporary.delete()
        }
    }

    private suspend fun connect(start: URL): HttpsURLConnection {
        var url = start
        repeat(7) {
            currentCoroutineContext().ensureActive()
            check(url.protocol == "https") { "Ссылка на модель должна использовать HTTPS" }
            val connection = (url.openConnection() as HttpsURLConnection).apply {
                connectTimeout = 20_000
                readTimeout = 30_000
                instanceFollowRedirects = false
                setRequestProperty("User-Agent", "HelperMic-Android/${BuildConfig.VERSION_NAME}")
                setRequestProperty("Accept-Encoding", "identity")
            }
            try {
                when (connection.responseCode) {
                    HttpURLConnection.HTTP_OK -> return connection
                    301, 302, 303, 307, 308 -> {
                        val location = connection.getHeaderField("Location") ?: error("Пустой адрес перенаправления")
                        url = URL(url, location)
                        connection.disconnect()
                    }
                    else -> error("Не удалось скачать модель: HTTP ${connection.responseCode}")
                }
            } catch (failure: Throwable) {
                connection.disconnect()
                throw failure
            }
        }
        error("Слишком много перенаправлений при загрузке модели")
    }

    companion object {
        private const val REVISION = "c521a4b02f422512d734391fdf08bb08c0862f68"
        private val writes = Mutex()
        private val verifiedFiles = ConcurrentHashMap<String, String>()
        val catalog = listOf(
            model(
                "base-q5_1", "Whisper Base", "Русский и другие языки · основной вариант · 59,7 МБ",
                59_707_625, "422f1ae452ade6f30a004d7e5c6a43195e4433bc370bf23fac9cc591f01a8898",
            ),
            model(
                "small-q5_1", "Whisper Small", "Более крупная модель · больше памяти и времени · 190,1 МБ",
                190_085_487, "ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb",
            ),
            model(
                "tiny-q5_1", "Whisper Tiny", "Меньше и быстрее · точность ниже · 32,2 МБ",
                32_152_673, "818710568da3ca15689e31a743197b520007872ff9576237bda97bd1b469c3d7",
            ),
        )

        fun spec(id: String): ModelSpec = catalog.firstOrNull { it.id == id }
            ?: throw IllegalArgumentException("Неизвестная модель распознавания")

        private fun model(id: String, title: String, description: String, size: Long, hash: String): ModelSpec {
            val name = "ggml-$id.bin"
            return ModelSpec(id, title, description, size, hash,
                "https://huggingface.co/ggerganov/whisper.cpp/resolve/$REVISION/$name", name)
        }
        private fun hex(bytes: ByteArray) = bytes.joinToString("") { "%02x".format(it.toInt() and 255) }
    }
}
