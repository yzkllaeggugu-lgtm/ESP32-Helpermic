package io.helpermic.companion

import android.app.Application
import android.net.Uri
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import io.helpermic.companion.asr.ModelRepository
import io.helpermic.companion.core.CompanionManager
import io.helpermic.companion.data.AppSettings
import io.helpermic.companion.data.BondedStick
import io.helpermic.companion.data.LinkTransport
import io.helpermic.companion.net.SetupConnectionException
import io.helpermic.companion.net.SetupConnectionProblem
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asSharedFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch

data class DownloadState(val id: String = "", val done: Long = 0, val total: Long = 1, val active: Boolean = false)

class HelperViewModel(application: Application) : AndroidViewModel(application) {
    val manager = CompanionManager.get(application)
    val settings = manager.settings
    val bridge = manager.bridge
    val models = ModelRepository(application)
    val diagnostics = manager.diagnostics
    val savedAudio = diagnostics.audio
    val notes = manager.noteStore.notes
    val chats = manager.chats
    val diagnosticEvents = diagnostics.events
    private val _operation = MutableStateFlow<String?>(null)
    val operation = _operation.asStateFlow()
    private val _notice = MutableSharedFlow<String>(extraBufferCapacity = 8)
    val notice = _notice.asSharedFlow()
    private val _download = MutableStateFlow(DownloadState())
    val download = _download.asStateFlow()
    private val _modelRevision = MutableStateFlow(0)
    val modelRevision = _modelRevision.asStateFlow()
    private val _stick = MutableStateFlow<String?>(null)
    val stick = _stick.asStateFlow()
    private val _setupProblem = MutableStateFlow<SetupConnectionProblem?>(null)
    val setupProblem = _setupProblem.asStateFlow()
    private val _bluetoothDevices = MutableStateFlow<List<BondedStick>>(emptyList())
    val bluetoothDevices = _bluetoothDevices.asStateFlow()
    private val _bluetoothChecked = MutableStateFlow(false)
    val bluetoothChecked = _bluetoothChecked.asStateFlow()
    private var downloadJob: Job? = null

    fun announce(message: String) { _notice.tryEmit(message) }
    fun start() = operation("Включаем связь…") { manager.start() }
    fun stop() { manager.stop() }
    fun selectTransport(transport: LinkTransport) = operation("Меняем подключение…") {
        manager.saveSettings(settings.value.copy(linkTransport = transport))
        _setupProblem.value = null
        _stick.value = null
    }
    fun refreshBluetoothDevices() = operation("Читаем сопряжённые устройства…") {
        _bluetoothDevices.value = manager.bondedBluetoothDevices()
        _bluetoothChecked.value = true
        if (_bluetoothDevices.value.isEmpty()) announce("Сначала выполни сопряжение в настройках Bluetooth телефона")
    }
    fun selectBluetoothDevice(address: String) = operation("Сохраняем выбранный стик…") {
        manager.selectBluetoothDevice(address)
        announce("Стик выбран. Теперь включи связь")
    }
    fun pairByCode(code: String) = operation("Сопрягаем стик…") {
        manager.saveSettings(settings.value.copy(linkTransport = LinkTransport.WIFI))
        manager.armCodePairing(code)
        announce("Код принят. Ожидаю стик в течение 3 минут. Оставь точку доступа включённой.")
    }
    fun inspect() = operation("Ищем HelperMic…") {
        _setupProblem.value = null
        _stick.value = null
        val device = manager.inspectStick()
        _stick.value = "${device.device} · ${device.version}"
        announce("Стик найден. Теперь передай ему данные точки доступа")
    }
    fun provision(ssid: String, password: String) = operation("Передаём настройки стику…") {
        _setupProblem.value = null
        _stick.value = null
        val device = manager.provisionStick(ssid, password)
        _stick.value = "${device.device} · ${device.version}"
        announce("Сохранено. Включи точку доступа телефона и связь с HelperMic")
    }
    fun save(value: AppSettings) = operation("Сохраняем…") {
        manager.saveSettings(value)
        announce("Настройки сохранены")
    }
    fun testApi(value: AppSettings) = operation("Проверяем API…") {
        manager.saveSettings(value)
        announce(manager.testApi())
    }
    fun selectModel(id: String) = operation("Выбираем модель…") {
        check(models.isInstalled(id)) { "Сначала скачай модель" }
        manager.saveSettings(settings.value.copy(offlineModelId = id))
        announce("Выбрана ${ModelRepository.spec(id).title}")
    }
    fun downloadModel(id: String) = modelOperation(id) {
        models.download(id) { done, total -> _download.value = DownloadState(id, done, total, true) }
    }
    fun importModel(id: String, uri: Uri) = modelOperation(id) {
        val input = getApplication<Application>().contentResolver.openInputStream(uri)
            ?: error("Не удалось открыть выбранный файл")
        models.importModel(id, input) { done, total -> _download.value = DownloadState(id, done, total, true) }
    }
    fun cancelDownload() { downloadJob?.cancel() }
    fun deleteModel(id: String) = operation("Удаляем модель…") {
        check(bridge.value.activeJob?.status?.finished != false) { "Дождись завершения распознавания" }
        models.delete(id)
        _modelRevision.value++
        announce("Модель удалена")
    }
    fun clearHistory() { manager.clearHistory() }
    fun newChat(onOpen: (String) -> Unit = {}) = operation("Создаём чат…") {
        val chat = withContext(Dispatchers.IO) { manager.newChat() }
        onOpen(chat.id)
    }
    fun selectChat(id: String, onOpen: (String) -> Unit = {}) = operation("Открываем чат…") {
        val chat = withContext(Dispatchers.IO) { manager.selectChat(id) }
        onOpen(chat.id)
    }
    fun quickChat(onOpen: () -> Unit = {}) = operation("Быстрый режим…") {
        withContext(Dispatchers.IO) { manager.quickChat() }
        onOpen()
    }
    fun updateChat(id: String, title: String, depth: Int, prompt: String, onSaved: () -> Unit = {}) =
        operation("Сохраняем чат…") {
            withContext(Dispatchers.IO) { manager.changeChat(id, title, depth, prompt) }
            onSaved()
        }
    fun removeChat(id: String, onDeleted: () -> Unit = {}) = operation("Удаляем чат…") {
        withContext(Dispatchers.IO) { manager.deleteChat(id) }
        onDeleted()
    }
    fun sendChat(id: String?, text: String, regenerate: Boolean = false, onAccepted: () -> Unit = {}) =
        operation("Отправляем запрос…") {
            withContext(Dispatchers.IO) { manager.submitChatText(id, text, regenerate) }
            onAccepted()
        }
    fun saveNote(id: String?, title: String, text: String, onSaved: () -> Unit = {}) = operation("Сохраняем заметку…") {
        withContext(Dispatchers.IO) { manager.noteStore.upsert(id, title, text) }
        onSaved()
        announce("Заметка сохранена на телефоне")
    }
    fun deleteNote(id: String) = operation("Удаляем заметку…") {
        withContext(Dispatchers.IO) { manager.noteStore.delete(id) }
        announce("Заметка удалена")
    }
    fun deleteAudio(id: String) = operation("Удаляем WAV…") {
        withContext(Dispatchers.IO) { diagnostics.remove(id) }
        announce("WAV удалён")
    }
    fun clearAudio() = operation("Удаляем записи…") {
        withContext(Dispatchers.IO) { diagnostics.clearAudio() }
        announce("Сохранённые WAV удалены")
    }
    fun clearDiagnostics() { diagnostics.clearEvents() }
    fun exportAudio(id: String, uri: Uri) = operation("Экспортируем WAV…") {
        withContext(Dispatchers.IO) {
            diagnostics.file(id).inputStream().use { input ->
                getApplication<Application>().contentResolver.openOutputStream(uri, "w")?.use { output ->
                    input.copyTo(output)
                } ?: error("Не удалось создать WAV")
            }
        }
        announce("WAV сохранён")
    }
    fun exportDiagnostics(uri: Uri) = operation("Экспортируем журнал…") {
        withContext(Dispatchers.IO) {
            getApplication<Application>().contentResolver.openOutputStream(uri, "w")?.use {
                it.write(diagnostics.exportText().toByteArray(Charsets.UTF_8))
            } ?: error("Не удалось создать файл журнала")
        }
        announce("Журнал экспортирован")
    }

    private fun modelOperation(id: String, action: suspend () -> Unit) {
        if (downloadJob?.isActive == true) return
        downloadJob = viewModelScope.launch {
            _download.value = DownloadState(id, 0, ModelRepository.spec(id).bytes, true)
            try {
                action()
                _modelRevision.value++
                manager.saveSettings(settings.value.copy(offlineModelId = id))
                announce("${ModelRepository.spec(id).title} готова к работе")
            } catch (cancelled: CancellationException) {
                announce("Загрузка остановлена")
                throw cancelled
            } catch (error: Exception) {
                announce(error.message ?: "Не удалось загрузить модель")
            } finally {
                _download.value = _download.value.copy(active = false)
            }
        }
    }

    private fun operation(label: String, action: suspend () -> Unit) {
        if (_operation.value != null) return
        viewModelScope.launch {
            _operation.value = label
            try { action() }
            catch (cancelled: CancellationException) { throw cancelled }
            catch (error: Exception) {
                if (error is SetupConnectionException) {
                    _setupProblem.value = error.problem
                    announce(error.problem.title)
                } else announce(error.message ?: "Не удалось выполнить действие")
            }
            finally { _operation.value = null }
        }
    }
}
