package io.helpermic.companion.core

import android.content.Context
import android.content.Intent
import android.os.PowerManager
import android.os.SystemClock
import io.helpermic.companion.BuildConfig
import io.helpermic.companion.asr.ModelRepository
import io.helpermic.companion.asr.OfflineRecognizer
import io.helpermic.companion.asr.AndroidSpeechRecognizer
import io.helpermic.companion.data.AppSettings
import io.helpermic.companion.data.BondedStick
import io.helpermic.companion.data.BridgeState
import io.helpermic.companion.data.JobStatus
import io.helpermic.companion.data.LinkTransport
import io.helpermic.companion.data.ChatStore
import io.helpermic.companion.data.ChatLimits
import io.helpermic.companion.data.SavedChat
import io.helpermic.companion.data.NoteStore
import io.helpermic.companion.data.NoteLimits
import io.helpermic.companion.data.RecognitionMode
import io.helpermic.companion.data.SettingsStore
import io.helpermic.companion.data.StickInfo
import io.helpermic.companion.data.VoiceJob
import io.helpermic.companion.net.ApiUrls
import io.helpermic.companion.net.BridgeHttpServer
import io.helpermic.companion.net.DeviceProvisioner
import io.helpermic.companion.net.OpenAiClient
import io.helpermic.companion.net.bluetooth.BluetoothRfcommLink
import io.helpermic.companion.service.CompanionService
import io.helpermic.companion.service.BackgroundConnectionPrefs
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Deferred
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.delay
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeout
import org.json.JSONObject
import java.io.IOException
import java.security.MessageDigest
import java.util.UUID
import javax.net.ssl.SSLException

/** Process-wide owner of settings, the authenticated bridge and one audio-processing job. */
class CompanionManager private constructor(context: Context) {
    private val app = context.applicationContext
    private val store = SettingsStore(app)
    private val modelRepository = ModelRepository(app)
    private val recognizer = OfflineRecognizer(app)
    private val androidRecognizer = AndroidSpeechRecognizer(app)
    val diagnostics = DiagnosticStore(app)
    val noteStore = NoteStore(app)
    private val chatStore = ChatStore(app)
    val chats = chatStore.state
    private val api = OpenAiClient()
    private val provisioner = DeviceProvisioner(app)
    private val workScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val settingsMutex = Mutex()
    private val monitor = Any()
    private val serverMonitor = Any()
    private val pairingMonitor = Any()
    private var expectedPin: String? = null
    private var pinExpiresAt = 0L
    private var failedPinCount = 0
    private val jobs = linkedMapOf<String, VoiceJob>()
    private val inbox = ArrayDeque<String>()
    private var activeWorker: Job? = null
    private var liveSession: LiveSpeechSession? = null
    private var server: BridgeHttpServer? = null
    private var bluetooth: BluetoothRfcommLink? = null
    private var linkEpoch = 0L
    private val _settings = MutableStateFlow(store.initial)
    val settings: StateFlow<AppSettings> = _settings.asStateFlow()
    private val _bridge = MutableStateFlow(BridgeState(error = store.loadError))
    val bridge: StateFlow<BridgeState> = _bridge.asStateFlow()

    suspend fun saveSettings(value: AppSettings) = withContext(Dispatchers.IO) {
        settingsMutex.withLock {
            val previous = _settings.value
            val linkChanged = value.linkTransport != previous.linkTransport || value.bluetoothAddress != previous.bluetoothAddress
            val cleaned = cleanSettings(value).copy(paired = !linkChanged && previous.paired)
            validateSettings(cleaned)
            if (linkChanged) {
                check(_bridge.value.activeJob?.status?.finished != false) { "Дождись завершения записи перед сменой подключения" }
                stop()
            }
            store.save(cleaned)
            _settings.value = cleaned
            _bridge.update { it.copy(error = null) }
        }
    }

    suspend fun inspectStick(): StickInfo = provisioner.inspect()

    fun hasBluetoothPermission(): Boolean = BluetoothRfcommLink.hasPermission(app)

    suspend fun bondedBluetoothDevices(): List<BondedStick> = withContext(Dispatchers.IO) { BluetoothRfcommLink.bondedDevices(app) }

    suspend fun selectBluetoothDevice(address: String) {
        require(bondedBluetoothDevices().any { it.address == address }) { "Устройство должно быть сопряжено в настройках Bluetooth" }
        saveSettings(_settings.value.copy(linkTransport = LinkTransport.BLUETOOTH, bluetoothAddress = address))
    }

    suspend fun provisionStick(ssid: String, password: String): StickInfo {
        DeviceProvisioner.validateWifi(ssid, password)
        if (_settings.value.linkTransport != LinkTransport.WIFI) {
            saveSettings(_settings.value.copy(linkTransport = LinkTransport.WIFI))
        }
        // Persist the token before sending it: a killed activity cannot leave an unknown token on the stick.
        settingsMutex.withLock {
            withContext(Dispatchers.IO) {
                val next = _settings.value.copy(linkTransport = LinkTransport.WIFI, hotspotSsid = ssid, hotspotPassword = password)
                store.save(next)
                _settings.value = next
            }
        }
        val info = provisioner.provision(ssid, password, store.pairingToken)
        settingsMutex.withLock {
            withContext(Dispatchers.IO) {
                if (_settings.value.linkTransport == LinkTransport.WIFI) {
                    val next = _settings.value.copy(paired = true)
                    store.save(next)
                    _settings.value = next
                }
            }
        }
        return info
    }

    fun armCodePairing(rawPin: String) {
        val pin = rawPin.trim()
        require(pin.matches(Regex("[0-9]{8}"))) { "Введи 8 цифр с экрана стика" }
        synchronized(pairingMonitor) {
            expectedPin = pin; pinExpiresAt = System.currentTimeMillis() + 180_000; failedPinCount = 0
        }
        start()
    }
    fun start() {
        try {
            BackgroundConnectionPrefs.setConnectionRequested(app, true)
            _bridge.update { if (!it.running) it.copy(phase = "Запускаю связь…", error = null) else it }
            app.startForegroundService(Intent(app, CompanionService::class.java))
        } catch (e: Exception) {
            BackgroundConnectionPrefs.setConnectionRequested(app, false)
            reportServiceError("Не удалось запустить связь: ${friendlyError(e)}")
        }
    }

    fun stop() {
        BackgroundConnectionPrefs.setConnectionRequested(app, false)
        app.stopService(Intent(app, CompanionService::class.java))
        stopServer()
    }

    fun clearHistory() = synchronized(monitor) {
        jobs.entries.removeAll { it.value.status.finished }
        inbox.clear()
        _bridge.update {
            val active = it.activeJob?.takeIf { job -> !job.status.finished }
            it.copy(
                history = emptyList(), activeJob = active,
                error = if (active == null) null else it.error,
                phase = if (active == null) (if (it.running) "Ожидаю стик" else "Связь выключена") else it.phase,
            )
        }
    }

    suspend fun testApi(): String {
        val config = _settings.value
        ApiUrls.base(config.apiBaseUrl)
        ApiUrls.validateKey(config.apiKey)
        return api.test(config)
    }

    // Serialize chat mutations with admission to the single inference worker.
    private fun <T> mutateChat(action: () -> T): T = synchronized(monitor) {
        check(liveSession == null && _bridge.value.activeJob?.status?.finished != false) { "Дождись завершения записи и ответа" }
        action()
    }
    fun newChat(): SavedChat = mutateChat { chatStore.create() }
    fun selectChat(id: String): SavedChat = mutateChat { chatStore.select(id) }
    fun resumeChat(): SavedChat = mutateChat { chatStore.resume() }
    fun quickChat() = mutateChat { chatStore.quick() }
    fun changeChat(id: String, title: String, depth: Int, prompt: String) = mutateChat {
        chatStore.settings(id, title, depth, prompt)
    }
    fun deleteChat(id: String) = mutateChat { chatStore.delete(id) }

    // Phone-only text entry needs neither a live stick nor its audio model.
    fun submitChatText(chatId: String?, text: String, regenerate: Boolean = false): String = synchronized(monitor) {
        val config = _settings.value
        require(config.chatEnabled) { "Сначала включи ответ ИИ во вкладке API" }
        validateChat(config)
        check(_bridge.value.activeJob?.status?.finished != false) { "Дождись завершения ответа" }
        val chat = if (chatId == null) null else chatStore.find(chatId) ?: error("Чат не найден")
        val last = if (regenerate) chat?.turns?.lastOrNull() ?: error("Нет ответа для повтора") else null
        val value = (last?.question ?: text).trim()
        require(value.isNotEmpty() && value.length <= 6_000 && value.toByteArray(Charsets.UTF_8).size <= 12_000) {
            "Введите от 1 до 6000 символов (до 12 КБ)"
        }
        enqueue(config, null, value, manual = false, targetChat = chat, replaceId = last?.id)
    }

    /** Optional programmatic diagnostic; the production voice path receives audio from the stick. */
    suspend fun submitText(text: String): String {
        val value = text.trim()
        require(value.isNotEmpty() && value.length <= 6_000) { "Введите от 1 до 6000 символов" }
        val config = _settings.value
        if (config.chatEnabled) validateChat(config)
        start()
        return enqueue(config, null, value, manual = true)
    }

    internal suspend fun startServer() = withContext(Dispatchers.IO) {
        // The token must survive a process kill before it is sent in the first Bluetooth hello.
        settingsMutex.withLock { store.save(_settings.value) }
        synchronized(serverMonitor) {
            if (server != null || bluetooth != null) return@synchronized
            val epoch = synchronized(monitor) { ++linkEpoch }
            val config = _settings.value
            if (config.linkTransport == LinkTransport.BLUETOOTH) {
                require(config.bluetoothAddress.isNotBlank()) { "Выбери стик в списке Bluetooth-устройств" }
                check(hasBluetoothPermission()) { "Разреши HelperMic доступ к Bluetooth-устройствам" }
                lateinit var created: BluetoothRfcommLink
                created = BluetoothRfcommLink(app, config.bluetoothAddress, store.pairingToken, workScope,
                    handler = { dispatchFromLink(it, epoch) },
                    onState = { connected, message, error ->
                        synchronized(serverMonitor) {
                            if (bluetooth === created) {
                                if (_bridge.value.linkStatus != message || _bridge.value.error != error)
                                    diagnostics.event("BLUETOOTH", if (connected) "Link authenticated" else "Connection state changed; errorType=" +
                                        (if (error == null) "none" else "connection"))
                                _bridge.update { it.copy(linkStatus = message, phase = message,
                                    lastDeviceSeenAt = if (connected) System.currentTimeMillis() else 0, error = error) }
                            }
                        }
                    },
                    onAuthenticated = {
                        settingsMutex.withLock {
                            if (synchronized(serverMonitor) { bluetooth === created } &&
                                _settings.value.linkTransport == LinkTransport.BLUETOOTH && _settings.value.bluetoothAddress == config.bluetoothAddress && !_settings.value.paired) {
                                val paired = _settings.value.copy(paired = true)
                                store.save(paired)
                                _settings.value = paired
                            }
                        }
                    })
                bluetooth = created
                _bridge.update { it.copy(running = true, linkStatus = "Подключаю Bluetooth…", phase = "Подключаю Bluetooth…", error = null, lastDeviceSeenAt = 0) }
                diagnostics.event("LINK", "Starting Bluetooth foreground link")
                created.start()
                return@synchronized
            }
            val created = BridgeHttpServer(store.pairingToken, handler = { dispatchFromLink(it, epoch) },
                onFailure = ::reportServiceError)
            try {
                created.start()
                diagnostics.event("LINK", "Wi-Fi listener started")
                server = created
                _bridge.update { it.copy(running = true, linkStatus = "Ожидаю стик по Wi-Fi", phase = "Ожидаю стик", error = null) }
            } catch (e: Exception) {
                created.close()
                throw e
            }
        }
    }

    internal fun stopServer() {
        diagnostics.event("LINK", "Link stopped")
        synchronized(serverMonitor) {
            synchronized(monitor) {
                // Close the admission gate before cancelling: an already-read HTTP request
                // must not start a new inference after the foreground service has stopped.
                ++linkEpoch
                _bridge.update { it.copy(running = false, linkStatus = "Связь выключена", phase = "Связь выключена", lastDeviceSeenAt = 0) }
                activeWorker?.cancel()
                liveSession?.cancel()
                liveSession = null
            }
            server?.close()
            server = null
            bluetooth?.close()
            bluetooth = null
        }
        recognizer.release()
    }

    internal fun reportServiceError(message: String) {
        _bridge.update { it.copy(error = message, phase = message, linkStatus = message) }
    }

    private fun dispatchFromLink(request: BridgeHttpServer.Request, epoch: Long): BridgeHttpServer.Response = synchronized(monitor) {
        if (epoch != linkEpoch || !_bridge.value.running) return@synchronized response(503, JSONObject().put("error", "Связь остановлена"))
        _bridge.update { it.copy(lastDeviceSeenAt = System.currentTimeMillis()) }
        handleRequest(request)
    }

    private fun handleRequest(request: BridgeHttpServer.Request): BridgeHttpServer.Response {
        if (request.path.startsWith("/v1/live/")) return handleLive(request)
        if (request.method == "POST" && request.path == "/v1/pair") {
            if (_settings.value.linkTransport != LinkTransport.WIFI)
                return response(403, JSONObject().put("error", "Switch HelperMic to Wi-Fi"))
            val data = runCatching { JSONObject(request.body.toString(Charsets.UTF_8)) }.getOrNull()
                ?: return response(400, JSONObject().put("error", "Invalid pairing JSON"))
            val pin = data.optString("pin")
            val token = data.optString("token")
            if (!pin.matches(Regex("[0-9]{8}")) || !token.matches(Regex("[0-9a-f]{64}")) ||
                data.optInt("protocol", -1) != 1)
                return response(400, JSONObject().put("error", "Invalid pairing fields"))
            val accepted = synchronized(pairingMonitor) {
                val expected = expectedPin
                val inWindow = System.currentTimeMillis() <= pinExpiresAt
                val same = expected != null && inWindow && failedPinCount < 8 &&
                    MessageDigest.isEqual(expected.toByteArray(Charsets.US_ASCII), pin.toByteArray(Charsets.US_ASCII))
                if (same) expectedPin = null else if (inWindow) failedPinCount++
                same
            }
            if (!accepted) return response(403, JSONObject().put("error", "Pairing PIN mismatch or expired"))
            return try {
                val next = _settings.value.copy(paired = true)
                store.adoptPairingToken(token, next)
                server?.updatePairingToken(token)
                _settings.value = next
                _bridge.update { it.copy(lastDeviceSeenAt = System.currentTimeMillis(), error = null, phase = "Стик сопряжён") }
                response(200, JSONObject().put("ok", true).put("protocol", 1))
            } catch (_: Exception) {
                response(500, JSONObject().put("error", "Cannot save pairing"))
            }
        }
        // All of these routes pass through the existing authenticated link.
        if (request.method == "GET" && request.path == "/v1/chats") {
            return try { response(200, chatStore.listForStick()) }
            catch (e: Exception) { response(500, JSONObject().put("error", friendlyError(e))) }
        }
        if (request.method == "POST" && (request.path in listOf("/v1/chats/new", "/v1/chats/resume", "/v1/chats/quick") ||
                request.path.matches(Regex("/v1/chats/[0-9a-f]{32}/select")))) {
            if (request.body.isNotEmpty()) return response(400, JSONObject().put("error", "Expected empty body"))
            return try {
                val json = when (request.path) {
                    "/v1/chats/new" -> chatStore.detailForStick(newChat())
                    "/v1/chats/resume" -> chatStore.detailForStick(resumeChat())
                    "/v1/chats/quick" -> { quickChat(); JSONObject().put("quick", true) }
                    else -> chatStore.detailForStick(selectChat(request.path.removePrefix("/v1/chats/").removeSuffix("/select")))
                }
                response(200, json)
            } catch (e: Exception) {
                response(409, JSONObject().put("error", friendlyError(e)))
            }
        }
        if (request.method == "GET" && request.path == "/v1/notes") {
            return response(200, noteStore.listForStick())
        }
        if (request.method == "GET" && request.path.startsWith("/v1/notes/")) {
            val id = request.path.removePrefix("/v1/notes/")
            if (!NoteLimits.ID.matches(id)) return response(400, JSONObject().put("error", "Invalid note ID"))
            return noteStore.noteForStick(id)?.let { response(200, it) }
                ?: response(404, JSONObject().put("error", "Note no longer exists on phone"))
        }
        if (request.method == "GET" && request.path == "/v1/health") {
            val reason = readinessError(_settings.value)
            return response(200, JSONObject().put("protocol", 1).put("ready", reason == null)
                .put("version", BuildConfig.VERSION_NAME).put("reason", reason ?: "")
                .put("chatTitle", chats.value.active?.title.orEmpty())
                .put("liveSpeech", canLiveSpeech(_settings.value))
                .put("liveAi", _settings.value.liveAi)
                .put("busy", _bridge.value.activeJob?.status?.finished == false))
        }
        if (request.method == "POST" && request.path == "/v1/jobs") {
            try {
                if (!_bridge.value.running) return response(503, JSONObject().put("error", "Связь выключена"))
                val pcm = WavValidator.validate(request.body)
                // Full WAV is the explicit fallback; discard an unfinished preview first.
                liveSession?.cancel(); liveSession = null
                diagnostics.event("WAV_RX", "Received valid PCM16 mono 16kHz; bytes=${request.body.size}; samples=${pcm.samples}")
                val config = _settings.value
                readinessError(config)?.let { return response(503, JSONObject().put("error", it)) }
                if (config.chatEnabled) check(chats.value.error == null) { chats.value.error ?: "Чаты недоступны" }
                // Snapshot the active conversation when the WAV is accepted.
                val id = enqueue(config, request.body, null, manual = false,
                    targetChat = if (config.chatEnabled) chats.value.active else null)
                return response(202, JSONObject().put("id", id))
            } catch (e: IllegalStateException) {
                return response(429, JSONObject().put("error", e.message ?: "Дождитесь предыдущей записи"))
            } catch (e: IllegalArgumentException) {
                return response(400, JSONObject().put("error", e.message ?: "Некорректная запись"))
            }
        }
        if (request.method == "GET" && request.path.matches(Regex("/v1/jobs/[0-9a-f]{32}"))) {
            val id = request.path.substringAfterLast('/')
            val job = synchronized(monitor) { pruneJobs(); jobs[id] }
                ?: return response(404, JSONObject().put("error", "Запись не найдена или устарела"))
            return response(200, wireJob(job))
        }
        if (request.method == "GET" && request.path == "/v1/inbox") {
            val next = synchronized(monitor) { inbox.firstOrNull()?.let { jobs[it] } }
            return response(200, JSONObject().apply { next?.let { put("job", wireJob(it)) } })
        }
        if (request.method == "POST" && request.path.matches(Regex("/v1/inbox/[0-9a-f]{32}/ack"))) {
            val id = request.path.removePrefix("/v1/inbox/").removeSuffix("/ack")
            synchronized(monitor) { inbox.remove(id) }
            return response(200, JSONObject().put("ok", true))
        }
        return response(404, JSONObject().put("error", "Unknown endpoint"))
    }

    private fun canLiveSpeech(config: AppSettings): Boolean =
        config.liveSpeech && config.recognitionMode == RecognitionMode.ANDROID &&
            config.linkTransport == LinkTransport.BLUETOOTH && android.os.Build.VERSION.SDK_INT >= 33

    // Called only under monitor by the authenticated bridge. No pipe writes or
    // inference on the RFCOMM thread; the bounded session owns its input channel.
    private fun handleLive(request: BridgeHttpServer.Request): BridgeHttpServer.Response {
        fun fail(status: Int, reason: String) = response(status, JSONObject().put("error", reason))
        if (request.method != "POST" || _settings.value.linkTransport != LinkTransport.BLUETOOTH)
            return fail(403, "Bluetooth live speech only")
        if (request.path == "/v1/live/start") {
            val config = _settings.value
            if (request.body.isNotEmpty() || !canLiveSpeech(config)) return fail(409, "Live speech disabled")
            readinessError(config)?.let { return fail(503, it) }
            if (_bridge.value.activeJob?.status?.finished == false) return fail(429, "Previous job still active")
            // Replacing an uncommitted preview cannot submit a duplicate AI request.
            liveSession?.cancel()
            val id = UUID.randomUUID().toString().replace("-", "")
            val session = LiveSpeechSession(id, config, workScope, androidRecognizer)
            liveSession = session
            workScope.launch {
                delay(75_000)
                synchronized(monitor) {
                    if (liveSession === session) { liveSession = null; session.cancel() }
                }
            }
            return response(201, JSONObject().put("id", id))
        }
        val parts = request.path.removePrefix("/v1/live/").split('/')
        val id = parts.firstOrNull().orEmpty()
        if (!id.matches(Regex("[0-9a-f]{32}"))) return fail(400, "Invalid live ID")
        val action = parts.getOrNull(1)
        // The committed job uses the live session ID. Retrying FINISH after
        // a lost ACK returns the existing job, even on a new RFCOMM connection.
        if (action == "finish" && parts.size == 3 && request.body.isEmpty() && jobs.containsKey(id))
            return response(202, JSONObject().put("id", id))
        val session = liveSession?.takeIf { it.id == id } ?: return fail(404, "Live session expired")
        return try {
            when {
                action == "chunk" && parts.size == 3 -> {
                    val offset = parts[2].toIntOrNull() ?: return fail(400, "Invalid PCM offset")
                    session.append(offset, request.body)
                    response(200, JSONObject().put("received", session.size).put("partial", clippedUtf8(session.text, 1600)))
                }
                action == "cancel" && parts.size == 2 && request.body.isEmpty() -> {
                    liveSession = null; session.cancel()
                    response(200, JSONObject().put("ok", true))
                }
                action == "finish" && parts.size == 3 && request.body.isEmpty() -> {
                    val expected = parts[2].toIntOrNull() ?: return fail(400, "Invalid PCM size")
                    if (_bridge.value.activeJob?.status?.finished == false) return fail(429, "Previous job still active")
                    val wav = session.finish(expected)
                    liveSession = null
                    try {
                        val jobId = enqueue(session.config, wav, null, manual = false,
                            targetChat = if (session.config.chatEnabled) chats.value.active else null,
                            fixedId = id, liveResult = session.result)
                        response(202, JSONObject().put("id", jobId))
                    } catch (e: Exception) { session.cancel(); throw e }
                }
                else -> fail(400, "Invalid live route")
            }
        } catch (e: IllegalArgumentException) { fail(400, e.message ?: "Invalid PCM") }
          catch (e: IllegalStateException) { fail(429, e.message ?: "Cannot accept live audio") }
    }

    private fun enqueue(config: AppSettings, wav: ByteArray?, text: String?, manual: Boolean,
        targetChat: SavedChat? = null, replaceId: String? = null,
        fixedId: String? = null, liveResult: Deferred<String>? = null): String {
        val job: VoiceJob
        val worker: Job
        synchronized(monitor) {
            check(wav == null || _bridge.value.running) { "Связь выключена. Включите HelperMic на телефоне." }
            check(liveSession == null && _bridge.value.activeJob?.status?.finished != false) { "Уже обрабатывается запись. Дождитесь ответа." }
            check(!manual || inbox.size < 10) { "Стик ещё не получил предыдущие ответы. Подключите его." }
            targetChat?.let { chatStore.checkCapacity(it, replaceId != null) }
            val id = fixedId ?: UUID.randomUUID().toString().replace("-", "")
            check(!jobs.containsKey(id)) { "Job already exists" }
            job = VoiceJob(id, System.currentTimeMillis(), chatId = targetChat?.id)
            jobs[id] = job
            diagnostics.event("JOB", "Queued job=${id.take(8)}; audioBytes=${wav?.size ?: 0}; offlineModel=${config.offlineModelId}; mode=${config.recognitionMode}")
            _bridge.update { it.copy(activeJob = job, phase = job.status.label, error = null) }
            worker = workScope.launch(start = CoroutineStart.LAZY) { process(job.id, config, wav, text, manual, targetChat, replaceId, liveResult) }
            activeWorker = worker
            pruneJobs()
        }
        worker.start()
        return job.id
    }

    private suspend fun process(id: String, config: AppSettings, wav: ByteArray?, text: String?, manual: Boolean,
        targetChat: SavedChat?, replaceId: String?, liveResult: Deferred<String>?) {
        val beganAt = SystemClock.elapsedRealtime()
        fun trace(stage: String, detail: String = "") {
            diagnostics.event(stage, "job=${id.take(8)} elapsed=${SystemClock.elapsedRealtime() - beganAt}ms ${detail}")
        }
        val wakeLock = app.getSystemService(PowerManager::class.java)
            .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "HelperMic:voice-job").apply { setReferenceCounted(false) }
        try {
            wakeLock.acquire(300_000)
            trace("PROCESS_START", "wakeLock acquired")
            if (wav != null) {
                try {
                    val saved = diagnostics.save(id, wav)
                    trace("WAV_SAVED", "bytes=${saved.bytes}; duration=${"%.2f".format(java.util.Locale.ROOT, saved.seconds)}s")
                } catch (e: Exception) {
                    trace("SAVE_FAILED", "type=${e.javaClass.simpleName}")
                }
            }
            withTimeout(270_000) {
                val transcript = if (wav != null) {
                    updateJob(id) { it.copy(status = JobStatus.TRANSCRIBING) }
                    trace("ASR_START", "mode=${config.recognitionMode} model=${config.offlineModelId}")
                    val liveText = if (liveResult != null) {
                        try { withTimeoutOrNull(12_000) { liveResult.await() } }
                        catch (e: CancellationException) { currentCoroutineContext().ensureActive(); null }
                        catch (e: Exception) { trace("LIVE_STT_FALLBACK", e.javaClass.simpleName); null }
                        finally { if (!liveResult.isCompleted) liveResult.cancel() }
                    } else null
                    if (!liveText.isNullOrBlank()) {
                        updateJob(id) { it.copy(recognitionSource = "Android · Live") }
                        liveText
                    } else recognize(id, config, wav) { stage, detail -> trace(stage, detail) }
                } else text.orEmpty()
                require(transcript.isNotBlank()) { "Речь не распознана. Поднесите стик ближе и попробуйте ещё раз." }
                trace("ASR_DONE", "textChars=${transcript.length}")
                updateJob(id) { it.copy(transcript = clippedUtf8(transcript.trim(), 12_000)) }
                if (config.chatEnabled) {
                    updateJob(id) { it.copy(status = JobStatus.THINKING) }
                    trace("API_START", "chat request")
                    var lastPreviewAt = 0L
                    val answer = api.chat(transcript, config, ChatLimits.context(targetChat, replaceId != null), targetChat?.prompt.orEmpty()) { preview ->
                        val now = SystemClock.elapsedRealtime()
                        if (now - lastPreviewAt >= 180) {
                            lastPreviewAt = now
                            updateJob(id) { it.copy(answer = clippedUtf8(preview, 24_000)) }
                        }
                    }
                    trace("API_DONE", "answerChars=${answer.length}")
                    // Persist the successful turn before publishing DONE.
                    if (targetChat != null) chatStore.complete(targetChat.id, transcript.trim(), answer, replaceId)
                    updateJob(id) { it.copy(status = JobStatus.DONE, answer = clippedUtf8(answer, 24_000)) }
                } else updateJob(id) { it.copy(status = JobStatus.DONE) }
            }
            trace("JOB_DONE", "status=ok")
        } catch (_: TimeoutCancellationException) {
            trace("TIMEOUT", "timeout=270000ms")
            updateJob(id) { it.copy(status = JobStatus.ERROR, error = "Обработка заняла больше 4,5 минут. Попробуйте короткую запись или модель Tiny.") }
        } catch (e: CancellationException) {
            trace("CANCEL", "cancelled")
            updateJob(id) { it.copy(status = JobStatus.ERROR, error = "Обработка остановлена") }
            throw e
        } catch (e: Exception) {
            trace("JOB_ERROR", "errorType=${e.javaClass.simpleName}")
            updateJob(id) { it.copy(status = JobStatus.ERROR, error = friendlyError(e)) }
        } finally {
            liveResult?.cancel()
            if (wakeLock.isHeld) wakeLock.release()
            trace("PROCESS_END")
            synchronized(monitor) {
                if (manual && jobs[id]?.status?.finished == true && !inbox.contains(id)) inbox.addLast(id)
                if (_bridge.value.activeJob?.id == id) activeWorker = null
            }
        }
    }

    private suspend fun recognize(id: String, config: AppSettings, wav: ByteArray, trace: (String, String) -> Unit): String {
        if (config.recognitionMode == RecognitionMode.ANDROID) {
            updateJob(id) { it.copy(recognitionSource = "Android · встроенный") }
            trace("ANDROID_START", "Sending stick WAV as PCM to Android on-device STT")
            try {
                val answer = androidRecognizer.transcribe(wav) { stage -> trace("ANDROID", stage) }
                trace("ANDROID_DONE", "textChars=${answer.length}")
                return answer
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                trace("ANDROID_FAIL", "errorType=${e.javaClass.simpleName}")
                throw IllegalStateException(
                    "Встроенный Android-декодер не обработал WAV со стика: ${e.message}. Выбери Whisper в разделе «Голос».", e)
            }
        }
        if (config.recognitionMode == RecognitionMode.API) {
            updateJob(id) { it.copy(recognitionSource = "Speech API") }
            trace("STT_API", "Sending WAV to configured server")
            try {
                val result = api.transcribe(wav, config)
                trace("STT_API_DONE", "textChars=${result.length}")
                return result
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                trace("STT_FALLBACK", "reasonType=${e.javaClass.simpleName}")
                if (!modelRepository.isInstalled(config.offlineModelId)) throw e
                updateJob(id) { it.copy(warning = "Сервер распознавания недоступен. Использована локальная модель. ${friendlyError(e)}") }
            }
        }
        updateJob(id) { it.copy(recognitionSource = "Whisper · ${config.offlineModelId}") }
        return recognizer.transcribe(wav, config.offlineModelId) { stage ->
            trace("WHISPER", stage)
        }
    }

    private fun updateJob(id: String, transform: (VoiceJob) -> VoiceJob) = synchronized(monitor) {
        val previous = jobs[id] ?: return@synchronized
        val next = transform(previous)
        jobs[id] = next
        _bridge.update { state ->
            state.copy(
                activeJob = if (state.activeJob?.id == id) next else state.activeJob,
                phase = if (state.running || !next.status.finished) next.status.label else "Связь выключена",
                history = if (next.status.finished) (listOf(next) + state.history.filterNot { it.id == id }).take(20) else state.history,
                error = next.error.takeIf(String::isNotBlank),
            )
        }
    }

    private fun pruneJobs() {
        val cutoff = System.currentTimeMillis() - 30 * 60_000
        val active = _bridge.value.activeJob?.id
        val visible = _bridge.value.history.map { it.id }.toSet()
        jobs.entries.removeAll { (id, value) ->
            id != active && !inbox.contains(id) && value.status.finished &&
                (value.createdAt < cutoff || (jobs.size > 32 && id !in visible))
        }
    }

    private fun readinessError(config: AppSettings): String? = try {
        validateSettings(config)
        if (config.recognitionMode == RecognitionMode.OFFLINE && !modelRepository.isInstalled(config.offlineModelId)) {
            "Скачайте локальную модель в приложении на телефоне"
        } else null
    } catch (e: Exception) { e.message ?: "Проверьте настройки приложения" }

    private fun validateSettings(config: AppSettings) {
        require(config.offlineModelId in ModelRepository.catalog.map { it.id }) { "Неизвестная локальная модель" }
        if (config.chatEnabled) validateChat(config)
        if (config.recognitionMode == RecognitionMode.API) {
            ApiUrls.base(config.sttBaseUrl)
            ApiUrls.validateKey(config.sttApiKey)
            require(config.sttModel.isNotBlank() && config.sttModel.length <= 256) { "Введите ID модели распознавания API" }
        }
    }

    private fun validateChat(config: AppSettings) {
        ApiUrls.base(config.apiBaseUrl)
        ApiUrls.validateKey(config.apiKey)
        require(config.chatModel.isNotBlank() && config.chatModel.length <= 256) { "Введите точный ID модели в вашем API" }
    }

    private fun cleanSettings(value: AppSettings) = value.copy(
        apiBaseUrl = value.apiBaseUrl.trim(), apiKey = value.apiKey.trim(), chatModel = value.chatModel.trim(),
        sttBaseUrl = value.sttBaseUrl.trim(), sttApiKey = value.sttApiKey.trim(), sttModel = value.sttModel.trim(),
    )

    private fun wireJob(job: VoiceJob): JSONObject {
        var transcriptLimit = 4_000
        var answerLimit = 6_000
        while (true) {
            val transcript = clippedUtf8(job.transcript, transcriptLimit)
            val answer = clippedUtf8(job.answer, answerLimit)
            val json = JSONObject().put("id", job.id).put("status", job.status.wire)
                .put("transcript", transcript).put("answer", answer).put("error", clippedUtf8(job.error, 600))
                .put("source", job.recognitionSource).put("warning", clippedUtf8(job.warning, 600))
                .put("truncated", transcript != job.transcript || answer != job.answer)
            if (json.toString().toByteArray(Charsets.UTF_8).size <= 14_000) return json
            transcriptLimit /= 2
            answerLimit /= 2
        }
    }

    private fun response(status: Int, json: JSONObject) = BridgeHttpServer.Response(status, json.toString())

    companion object {
        @Volatile private var instance: CompanionManager? = null
        fun get(context: Context): CompanionManager = instance ?: synchronized(this) {
            instance ?: CompanionManager(context).also { instance = it }
        }

        private fun friendlyError(error: Exception): String = when (error) {
            is SSLException -> "Не удалось проверить HTTPS-сертификат сервера. Проверьте адрес и сертификат."
            is java.net.SocketTimeoutException -> "Сервер не ответил вовремя. Проверьте интернет и адрес API."
            is java.net.UnknownHostException -> "Не удалось найти сервер. Проверьте адрес API и подключение к интернету."
            is java.net.ConnectException -> "Не удалось подключиться к серверу. Проверьте адрес, порт и доступность сети."
            else -> error.message?.take(500) ?: "Не удалось обработать запись"
        }

        private fun clippedUtf8(value: String, maxBytes: Int): String {
            val result = StringBuilder()
            var used = 0
            var pos = 0
            while (pos < value.length) {
                var cp = Character.codePointAt(value, pos)
                pos += Character.charCount(cp)
                if (cp < 32 && cp != 10 && cp != 9) cp = 32
                val size = when { cp < 128 -> 1; cp < 2048 -> 2; cp < 65536 -> 3; else -> 4 }
                if (used + size > maxBytes) break
                result.appendCodePoint(cp)
                used += size
            }
            return result.toString()
        }
    }
}
