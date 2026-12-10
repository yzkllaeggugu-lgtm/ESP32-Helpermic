package io.helpermic.companion.data

enum class RecognitionMode { OFFLINE, ANDROID, API }
enum class LinkTransport { BLUETOOTH, WIFI }

/** Values edited on the phone. API credentials are never sent to the stick. */
data class AppSettings(
    val linkTransport: LinkTransport = LinkTransport.BLUETOOTH,
    val bluetoothAddress: String = "",
    val hotspotSsid: String = "",
    val hotspotPassword: String = "",
    val apiBaseUrl: String = "",
    val apiKey: String = "",
    val chatModel: String = "",
    val chatEnabled: Boolean = false,
    val recognitionMode: RecognitionMode = RecognitionMode.OFFLINE,
    val offlineModelId: String = "base-q5_1",
    val sttBaseUrl: String = "",
    val sttApiKey: String = "",
    val sttModel: String = "whisper-1",
    val paired: Boolean = false,
    val liveSpeech: Boolean = true,
    val liveAi: Boolean = true,
)

enum class JobStatus(val wire: String, val label: String) {
    QUEUED("queued", "В очереди"),
    TRANSCRIBING("transcribing", "Распознавание"),
    THINKING("thinking", "Модель отвечает"),
    DONE("done", "Готово"),
    ERROR("error", "Ошибка");

    val finished: Boolean get() = this == DONE || this == ERROR
}

data class VoiceJob(
    val id: String,
    val createdAt: Long,
    val status: JobStatus = JobStatus.QUEUED,
    val transcript: String = "",
    val answer: String = "",
    val error: String = "",
    val recognitionSource: String = "",
    val warning: String = "",
    val chatId: String? = null,
)

data class BridgeState(
    val running: Boolean = false,
    val phase: String = "Связь выключена",
    val linkStatus: String = "Связь выключена",
    val lastDeviceSeenAt: Long = 0,
    val activeJob: VoiceJob? = null,
    val history: List<VoiceJob> = emptyList(),
    val error: String? = null,
)

data class StickInfo(val protocol: Int, val device: String, val version: String)

data class BondedStick(val name: String, val address: String)
