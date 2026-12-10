package io.helpermic.companion.data

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import org.json.JSONObject
import java.security.KeyStore
import java.security.SecureRandom
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/** App-private preferences encrypted with a non-exportable Android Keystore key. */
internal class SettingsStore(context: Context) {
    private val preferences = context.getSharedPreferences("helpermic_secure", Context.MODE_PRIVATE)
    private val alias = "io.helpermic.companion.settings.v1"
    private val lock = Any()
    var loadError: String? = null
        private set
    val initial: AppSettings
    @Volatile var pairingToken: String
        private set

    init {
        val saved = preferences.getString("payload", null)
        val json = if (saved == null) null else try {
            JSONObject(decrypt(saved))
        } catch (_: Exception) {
            // Do not write defaults over an unreadable backup until the user saves explicitly.
            loadError = "Не удалось открыть сохранённые настройки. Введите их заново и повторите сопряжение."
            null
        }
        initial = json?.let(::decodeSettings) ?: AppSettings()
        pairingToken = json?.optString("pairingToken")
            ?.takeIf { it.matches(Regex("[0-9a-f]{64}")) }
            ?: ByteArray(32).also { SecureRandom().nextBytes(it) }.joinToString("") { "%02x".format(it) }
    }

    fun save(settings: AppSettings) = synchronized(lock) {
        val json = JSONObject().apply {
            put("version", 1)
            put("pairingToken", pairingToken)
            put("linkTransport", settings.linkTransport.name)
            put("bluetoothAddress", settings.bluetoothAddress)
            put("hotspotSsid", settings.hotspotSsid)
            put("hotspotPassword", settings.hotspotPassword)
            put("apiBaseUrl", settings.apiBaseUrl)
            put("apiKey", settings.apiKey)
            put("chatModel", settings.chatModel)
            put("chatEnabled", settings.chatEnabled)
            put("recognitionMode", settings.recognitionMode.name)
            put("offlineModelId", settings.offlineModelId)
            put("sttBaseUrl", settings.sttBaseUrl)
            put("sttApiKey", settings.sttApiKey)
            put("sttModel", settings.sttModel)
            put("paired", settings.paired)
            put("liveSpeech", settings.liveSpeech)
            put("liveAi", settings.liveAi)
        }
        check(preferences.edit().putString("payload", encrypt(json.toString())).commit()) {
            "Не удалось сохранить настройки телефона"
        }
        loadError = null
    }

    fun adoptPairingToken(token: String, settings: AppSettings) = synchronized(lock) {
        require(token.matches(Regex("[0-9a-f]{64}")))
        val previous = pairingToken
        pairingToken = token
        try { save(settings) } catch (e: Exception) { pairingToken = previous; throw e }
    }
    private fun decodeSettings(json: JSONObject) = AppSettings(
        // Existing Wi-Fi installations retain their selected transport after an update.
        linkTransport = runCatching { LinkTransport.valueOf(json.optString("linkTransport",
            if (json.optBoolean("paired", false)) "WIFI" else "BLUETOOTH")) }.getOrDefault(LinkTransport.BLUETOOTH),
        bluetoothAddress = json.optString("bluetoothAddress"),
        hotspotSsid = json.optString("hotspotSsid"),
        hotspotPassword = json.optString("hotspotPassword"),
        apiBaseUrl = json.optString("apiBaseUrl"),
        apiKey = json.optString("apiKey"),
        chatModel = json.optString("chatModel"),
        chatEnabled = json.optBoolean("chatEnabled", false),
        recognitionMode = runCatching { RecognitionMode.valueOf(json.optString("recognitionMode")) }
            .getOrDefault(RecognitionMode.OFFLINE),
        offlineModelId = json.optString("offlineModelId", "base-q5_1"),
        sttBaseUrl = json.optString("sttBaseUrl"),
        sttApiKey = json.optString("sttApiKey"),
        sttModel = json.optString("sttModel", "whisper-1"),
        paired = json.optBoolean("paired", false),
        liveSpeech = json.optBoolean("liveSpeech", true),
        liveAi = json.optBoolean("liveAi", true),
    )

    private fun key(): SecretKey {
        val store = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        (store.getKey(alias, null) as? SecretKey)?.let { return it }
        return KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore").apply {
            init(KeyGenParameterSpec.Builder(alias, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setKeySize(256)
                .build())
        }.generateKey()
    }

    private fun encrypt(value: String): String {
        val cipher = Cipher.getInstance("AES/GCM/NoPadding")
        cipher.init(Cipher.ENCRYPT_MODE, key())
        val bytes = cipher.iv + cipher.doFinal(value.toByteArray(Charsets.UTF_8))
        return Base64.encodeToString(bytes, Base64.NO_WRAP)
    }

    private fun decrypt(value: String): String {
        val bytes = Base64.decode(value, Base64.NO_WRAP)
        require(bytes.size > 28)
        val cipher = Cipher.getInstance("AES/GCM/NoPadding")
        cipher.init(Cipher.DECRYPT_MODE, key(), GCMParameterSpec(128, bytes.copyOfRange(0, 12)))
        return cipher.doFinal(bytes, 12, bytes.size - 12).toString(Charsets.UTF_8)
    }
}
