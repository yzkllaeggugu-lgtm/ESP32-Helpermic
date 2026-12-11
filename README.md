# HelperMic 0.7.1 — Rich Text

Native bold, italic and bold-italic fonts; HTML underline and strike, inline code, links, highlights, combining underline/strike, checkboxes and UTF-8 wrapping. Missing common symbols get a small monochrome fallback; unsupported Unicode is shown as [U+code] rather than disappearing. Superscript/subscript digits share a consistent baseline. Existing LaTeX display retained. AI live preview strips completed inline markup; full styles are drawn on completion. This is a bounded Markdown subset, not a full CommonMark/HTML implementation. No new table grid or geometry engine in this patch.

# HelperMic 0.7.0 — Live Engine (experimental)

Install both BIN and APK. Android 13+: select System Android in Speech, enable Live Speech and save. Live AI in API enables SSE. PCM is sent in 8192-byte chunks; original recording retained on stick. A failed preview before FINISH falls back to WAV; FINISH is idempotent and never replays AI. Partial words animate with RGB565 fade, vertical motion and scrolling. Final response uses existing math layout. No phone microphone permission. Vendor STT external input and real Bluetooth latency require physical device testing. No new geometry/table engine in this release.

# HelperMic 0.6.2 — Bluetooth stability and unit layout

Firmware: keep the normal CPU clock (remove the experimental 80 MHz switch), keep adaptive backlight/refresh and Bluetooth-only mode. Maintain a health request even in menu screens, including when dark; never overlap recording or an active job. Keep inbox delivery deferred while browsing. Android: separate five-minute idle wait from 90-second partial-frame processing deadline; connected badge follows the authenticated RFCOMM connection instead of a 25-second last-request window. Handshake deadlines extended. Firmware: merge adjacent Cyrillic/Latin length and area/volume units with inline superscripts and punctuation before wrapping. Regression tests cover the reported split unit and menu polling. Actual radio drop cause and endurance still need a device test. Update both APK and BIN; use app-only flash at 0x10000 without erase-all to keep the pairing.

## Previous: HelperMic firmware 0.6.1 — Fluid HUD / Bluetooth-only

New firmware for M5StickC Plus2 (240×135). Existing Android 0.6.0 remains compatible; use Bluetooth in the phone app. Boot logo/particles and real initialization statuses; nonblocking 750 ms audio upload → waveform → AI core → response transitions; 480 ms menu slide with dimmed/scaled backdrop and 270 ms highlight tween. Original microphone capture and math layout retained. Long M5 records; double M5 opens menu; B next, M5 select, hold B back. Hold B 2.5 s outside lists to enter Bluetooth pairing. Previous Bluetooth token is retained, legacy Wi-Fi users must pair again. Firmware no longer initializes Wi-Fi, scans hotspots, hosts a setup AP or calls cloud APIs directly. All cloud operations remain in Android.

Power: default 145/255 backlight, dim to 24 after 20 s idle, turn off after 60 s (toggle in Settings); input and new answers wake the screen. Eco CPU optionally runs at 80 MHz after 20 s idle, restores 240 MHz for interaction; no clock changes during active worker/mic/confirmation. Idle refresh falls to 15–30 s and inbox/health poll slows to 15/60 s when dark. Bluetooth remains connected (no forced deep/light sleep). IMU initialization disabled. These are engineering targets, not measured battery-life or FPS claims; device testing required. For most users use the app-only BIN at 0x10000 with erase-all OFF. Android UI still includes legacy Wi-Fi controls for older firmware; do not use them with 0.6.1.

## Previous release: HelperMic 0.6.0

Android and firmware 0.6.0: double M5 opens the main menu. Continue, New chat, My chats, Quick request, Notes, Settings and Back. B cycles, M5 selects, hold B returns. Chats are stored only in Android private storage; the stick retrieves temporary summaries and the most recent exchange. Android Chats tab supports text input, editing, deletion, regeneration, per-chat prompt and context depth. Quick mode sends no previous turns. Limits: 50 chats, 200 turns per chat, 500 total, context up to 16 KB. Existing math rendering is retained. Install both updated components. Hardware validation is required.

## Firmware 0.5.8 — compact, readable formulas

Feedback from the physical 240×135 display: the previous 24 px math text was too large. Main math symbols now use a native 16 px font; superscripts, subscripts, fraction contents and vertical arrows use native 12 px sizing (same as ordinary body text). No fractional scaling is used. Short equations may use 12 px throughout to fit on one row; longer equations prefer breaks at operators/spaces. Postfix gas/precipitate arrows and Unicode scripts remain attached to their preceding atom when wrapping. Android APK and transport are unchanged. Physical validation of the revised layout remains required.


## Firmware 0.5.7 — readable formulas

Math now uses 24-pixel main glyphs, bold native 16-pixel fraction glyphs, and a 12-pixel minimum, without fractional bitmap downscaling. Formula rows are centered in high-contrast white on black, with two-pixel vector strokes. Long expressions wrap rather than shrink below the minimum. The previous firmware's math parser, authenticated transport, microphone recording, and notes protocol are unchanged. Physical LCD validation remains required.

## Firmware 0.5.6 — native 2-D math

The result and note viewer now lays out common LaTeX formulas with stacked/nested fractions, superscripts and subscripts, indexed roots, geometry symbols, Greek letters, operators, reaction and equilibrium arrows, and basic `\ce{...}` chemical formulas. Math delimiters `$..., `$...$`, `\(...\)` and `\[...\]` are recognized; common bare math is also detected. Math gets its own variable-height row on the small screen. Wide expressions wrap at atom boundaries, and a single oversized expression is reduced in size or shown as source. Code fences and inline code are not interpreted as math. This is a bounded embedded math subset, not a full TeX engine: custom macros, complex environments and advanced typesetting are not guaranteed. The original source is preserved on the phone.


## Notes on phone and stick: Android 0.5.8 + firmware 0.5.5

Android 0.5.8 restores the missing Notes navigation tab, connects the editor to the existing private note store, and fixes the invalid History shortcut index. Firmware 0.5.5 is unchanged.

Create, name, edit, and delete notes in the Android Notes tab. Each note has a title up to 64 characters / 100 UTF-8 bytes and body up to 8,000 UTF-8 bytes (80 notes maximum). Notes are kept only in the Android app's private storage, atomically saved, with no cloud sync and no replication to the stick. Uninstalling the app deletes them; back up your notes before uninstalling. Notes support the existing Markdown, inline code, code blocks, and LaTeX renderer on the phone. The stick uses its existing compact Markdown / math presentation.

M5StickC Plus2 controls: double-tap the big M5 button twice quickly (two short taps within 370 ms) to load the list directly from the phone through the already authenticated Bluetooth connection or the authenticated Wi-Fi link. In the list, tap B for the next note and M5 to load its body. In the note, tap M5 to scroll up and B to scroll down. Hold B for about one second in a note to return to its list, and hold B in the list to exit to the main screen. Long hold M5 (350ms) still records speech normally. The list is freshly fetched whenever you double-tap M5, so recent phone edits are visible without flashing the stick or copying files.

The phone serves read-only authenticated GET /v1/notes and GET /v1/notes/{id} endpoints. They share the original Bluetooth/Wi-Fi authentication and its 16-KiB response limit; note texts are never transferred until opened. API keys, model settings and microphone recordings are not part of this feature. When HelperMic's foreground connection is stopped, notes cannot be opened on the stick. Upgrading the Android APK over an existing installation preserves all previous settings and installed models. Firmware 0.5.5 is an application-only BIN at offset 0x10000, erase-all OFF.


## Android 0.5.6: Bluetooth/STT with phone locked or app off-screen

The companion runs a foreground connected-device service with a visible, persistent notification. Once the user taps **Enable connection**, it now persists explicit user intent for system START_STICKY restarts, including process recreation after memory pressure. A partial CPU wake lock is maintained while the foreground link service is enabled (default ON, user can switch OFF) with 10-minute bounded acquisition renewed every 5 minutes. This can consume additional battery, but is intended to keep RFCOMM data and Android on-device recognition processing while the display is locked.

The **Stick** tab's **Background operation** section provides **Start after reboot** (opt-in), **Keep CPU awake** and a shortcut to Android's battery optimization settings. On iQOO/OriginOS, users must additionally permit automatic launch/background activity and set battery mode to unrestricted. A BOOT_COMPLETED receiver only restores an explicitly enabled connection and only when auto-start is opted in. The notification's Stop action or the app's Stop button clears the active intent so the service is not unexpectedly resurrected.

Android can still block a foreground service through OEM battery/task management, user force-stop, or restricted background-start policies. In particular, force-stop is not bypassed. Android system SpeechRecognizer support for an external PCM source while locked depends on the vendor's STT implementation. The app does not request microphone access from the phone and does not change the Bluetooth protocol, firmware, WDTT VPN configuration or speech models.

Install APK 0.5.6 over 0.5.5. Keep firmware 0.5.4. Reopen HelperMic once, tap Enable connection, then grant requested runtime permissions. This preserves existing settings and model files with an APK signed using the same key.


## Firmware 0.5.4: gapless microphone capture (audio boundary repair)

Two diagnostic WAV samples from the stick showed repeatable sudden amplitude jumps at nearly every 320-sample (20 ms) boundary. The actual spoken portions were far below the clipping threshold (about 4-17% peak), while large peaks appeared primarily at start/stop. The previous application called M5Unified `record(..., 320, 16000)`, waited for all capture slots to drain and then requested another 320-sample block. M5Unified 0.2.29 resets its oversampling/filter state when the queue drains, explaining the periodic audible clicking and missing continuity.

This firmware change switches to **two prequeued 1024-sample buffers (64 ms)** and refills released slots directly from M5Unified's documented buffer-release callback. The background capture task never waits for the UI loop to issue another block. The callback tracks exact numbers of fully written samples, and the final upload never includes uninitialized/partial samples. Startup and stop ramps reduce transient pops. Gain is unchanged: reducing it would weaken already-quiet speech. Bluetooth and the Android app (0.5.5) are unchanged.

Install **HelperMic-0.5.4.bin** at **0x10000**, erase-all **OFF**, to keep the current pairing and settings. Do not use the full image unless you intend to reset ESP32 settings. Compare WAV files from normal speaking volume in Android History before and after flashing. CI verifies firmware compilation and the queue's scheduling model; only on-device recording can confirm acoustic improvement.


## Rich answer formatting (Android 0.5.5 + firmware 0.5.3)

AI answers are preserved as Markdown and presented using Markwon on Android: headings, strong/emphasis, strikethrough, quotes, numbered/bulleted/task lists, links, code spans, fenced code blocks, tables, and offline-rendered LaTeX formulas. Common LaTeX notations `$..., `$...$`, `\\(...\\)`, and `\\[...\\]` are normalized for Markwon. Fonts, colors, and code blocks render on the phone without downloading assets. Embedded network images are not fetched. The original, unmodified answer is copied to clipboard using the existing button.

On M5StickC Plus2 the formatting is intentionally compact: headings use blue text, code snippets use a dark strip and green text, math snippets use a separate green highlight, block quotes use muted text, lists and task checkboxes retain bullet markers; common LaTeX operators, Greek letters, simple fractions and roots are converted to Unicode or readable plain text. The 240x135 screen cannot typeset arbitrary two-dimensional LaTeX. The full response remains available on Android. Long answers wrap by UTF-8 code point without splitting Russian characters; scroll with M5 and B.

The app's AI system prompt asks models to use concise Markdown and LaTeX and preserves the existing speech model, Bluetooth protocol, WDTT VPN path, and API settings. Install the Android APK over the previous release, and flash the firmware app BIN at **0x10000** with **erase-all off**. Full merged firmware BIN at 0x0000 clears stick preferences.


## Android 0.5.4: select system Android vs local AI vs cloud STT

Open the **Speech / Речь** tab to select your speech-to-text engine. Options:

- **Android system on-device recognition** uses the OS `SpeechRecognizer` and passes raw 16-kHz mono PCM from the stick using Android 13+ `RecognizerIntent.EXTRA_AUDIO_SOURCE`. This does **not** capture the phone microphone, and the app does **not** request `RECORD_AUDIO`. The chosen system recognition service must support this audio source; some vendor services will reject the request. The app shows a clear error if that happens. Availability is not guaranteed on iQOO or any other Android vendor.
- **Whisper local AI** uses the verified Tiny / Base / Small model already downloaded in HelperMic. Existing short-audio performance optimizations remain enabled.
- **Cloud STT API** uploads audio to the user-provided OpenAI-compatible speech endpoint. If the cloud STT API fails and a local model is installed, existing Whisper fallback applies. Chat answers from OmniRoute remain separate from the speech-to-text engine and use Android's VPN routing as configured.

To switch, select an engine and tap the confirmation button. No changes to the ESP32 Bluetooth firmware or WDTT are required. The selected engine persists across restarts. Android system ASR has a 20-second request deadline, and recognition status/errors appear in History → diagnostics. The app retains the incoming WAV for reproducible debugging.


## Android 0.5.3: faster Whisper encoder for short recordings

Diagnosis from an actual 1.24-second recording: Bluetooth WAV transfer succeeded, the 59.7-MB Base model loaded in 0.46 seconds and Whisper was still within the encoder callback at 24 seconds. This does **not** prove a deadlock, since the user's trace ended before the existing 45-second native timeout. Whisper's default audio context evaluates up to 30 seconds even for very short inputs. This build sets `whisper_full_params.audio_ctx` to **768** for up to 12 seconds (~15-second encoder context), **1152** for 12-20 seconds and the full default for longer recordings. The upstream maintainer recommends avoiding contexts below 768 because they can degrade accuracy. The context value is shown in ASR diagnostics, and the previous 45-130-second native timeout is retained. The change should reduce CPU work, but performance and recognition quality must be verified on the user's actual Android device. The previously downloaded model is reused; firmware 0.5.2 is unchanged. For an even faster option, install/select **Whisper Tiny** in the app.


## Android 0.5.2: native Whisper decode diagnosis and bounds

The previous ASR diagnostics proved a 1.40-second WAV arrived over Bluetooth, the Base model loaded in ~0.45 seconds and then the native whisper_full() call never returned in the observation window. This release adds native stage information, four-second liveness messages, a cooperative native deadline (~45 to 130 seconds depending on audio length), less thread contention (2 threads), bounded token generation for short commands and disables expensive temperature retries. The Android screen no longer relies solely on the 270-second coroutine timeout. The native abort callback must be reached for the deadline to interrupt an inference, so a GGML hard deadlock could still hang. Keep the 0.5.2 ESP32 firmware: only the Android APK needs an update. WAV files and diagnostic logs continue to be saved in the History tab.


## Android 0.5.1: WAV recordings and ASR diagnostic log

The **History** tab now saves validated incoming PCM16 mono 16 kHz WAV files in app-private storage (up to 30 most recent files). Playback, individual export to the Downloads/document picker and deletion are supported. All local files are removed by uninstalling the app; the model selection/API settings are otherwise preserved when upgrading with the matching Android signing certificate. WAV recording retention is enabled by design in this diagnostic build. Recordings are not uploaded anywhere except an optional configured STT service when API mode is enabled. Users should avoid recording others without consent.

The diagnostic journal contains step timings, audio byte counts, selected local model, native load and inference start/end, Bluetooth status transitions, API request markers and error class names, but does **not** contain API keys, raw speech, recognized text or URLs. A user can copy/export the journal, inspect the last 65 entries on screen or clear it. A maximum of 400 entries (100 KB persistent file) are retained.

If the stick remains on **TRANSCRIBING**, open History on the phone and inspect which event is last. `WAV_SAVED` proves that the recording reached the phone; `WHISPER: Native inference started` with no matching completed entry means the local model is still computing (or native inference stalled), rather than a Bluetooth upload issue. The existing overall job timeout is 4.5 minutes; native operations are cooperatively cancellable, not forcibly killed.

For this Android-only fix, keep **M5StickC PLUS2 firmware 0.5.2**. No ESP32 reflashing is needed.


## Bluetooth controller memory startup fix (v0.5.2)

Arduino-ESP32 2.0.17 calls a weak `btInUse()` flag in `initArduino()`, before the application `setup()`. Our direct ESP-IDF Bluetooth controller code did not provide this marker, so Arduino released Bluetooth memory during startup. This makes `esp_bt_controller_init()` fail with `ESP_ERR_INVALID_STATE` (0x0103, `CTRL INIT`). v0.5.2 supplies a strong, C-linkage `btInUse()` returning true. CI now inspects the final ELF with Xtensa `nm` to make sure the application overrides Arduino's weak fallback. 

Unlike the earlier 0.5.1 SPP initialization race fix, **this** addresses the controller initialization failure. Use the 0.5.2 application BIN at offset **0x10000**, with erase-all **OFF** to keep saved Wi-Fi and pairing settings. The Android app stays at 0.5.0. There is no need to change the WDTT VPN. 


## Bluetooth startup fix (firmware 0.5.1)

Bluetooth discovery is deferred until the SPP server reports ready; transient scan-mode failures are retried without tearing down the controller. On-device BT errors now identify the failing stage (such as SCAN MODE, SPP START, or PAIR AUTH). The old 0x0103 display could also mean a generic authentication failure, so this diagnostic is important. A new 0xA0xx pairing code reports the real Classic Bluetooth auth status in its low byte; remove an existing Android Bluetooth bond and pair again when that appears. Pairing is confirmed by comparing the six digits on both devices, pressing M5 on the stick. The Android companion app remains version 0.5.0 and does not need updating.

Firmware update: flash HelperMic-0.5.1.bin at 0x10000 with erase-all OFF. Full image flashes at 0x0000 and resets the stored settings.


## Wi-Fi scanner and on-device hotspot selection (0.5.0)

1. Set the phone hotspot to 2.4 GHz. Configure it with the fixed password requested for this custom build. The password is compiled into the firmware and is publicly visible in the repository; do not use it as an account password or share the hotspot with untrusted users.
2. Hold **B** for 2.5 seconds (or boot without a saved network). ESP32 scans nearby 2.4 GHz SSIDs and shows a list on its display. **B** cycles; **M5** selects. **Hold B** to close the menu. The list also includes **SCAN AGAIN**, **PAIR PHONE AGAIN**, **BLUETOOTH SETUP**, and **LEGACY APP SETUP**.
3. Choose your phone hotspot SSID. It is saved in NVS and retried after reconnect/reboot. `Last 201: HOTSPOT NOT FOUND` indicates the name is not detected, not a password error. Scan again after enabling the hotspot.
4. If previously paired in HelperMic, the existing authentication token survives Wi-Fi changes. Otherwise the stick displays an eight-digit code after connecting. In Android 0.5.0 select **Wi-Fi** and enter this code under **Pair by code**. Pairing is enabled for 3 minutes, only after the user enters the code in the app. No HelperMic-Setup Wi-Fi connection is required. 
5. Keep HelperMic's background service running and your hotspot on. When needed, the app sends AI API traffic through the phone's normal network stack (and its VPN, if enabled). Inbound hotspot traffic may still be blocked by Android/VPN policy; this cannot be overridden by ESP32.

The ESP32 only supports 2.4 GHz, not 5 GHz. Firmware `HelperMic-0.5.0.bin` is an application-only update at 0x10000 with erase-all **off**. A full merged image flashes at 0x0000 and replaces ESP32 settings.


Голосовой помощник для **M5StickC PLUS2** и Android. Ты записываешь голос на стике; телефон принимает запись по Bluetooth или Wi-Fi, распознаёт русский и, если включён ответ ИИ, отправляет полученный текст в OpenAI-совместимый API. Результат появляется на экране стика.

Настройка находится в Android-приложении на **Kotlin + Jetpack Compose**. Микрофон телефона не используется: разрешения `RECORD_AUDIO` в приложении нет.

## Bluetooth и VPN в 0.4.2

Основной вариант подключения — **Bluetooth**. Точка доступа телефона в этом режиме не нужна. Звук и результат передаются по защищённому Bluetooth Classic SPP; обращения телефона к серверу нейросети используют обычное интернет-соединение Android, включая действующий **WDTT VPN**. Код WDTT менять не требуется, HelperMic нужно оставить внутри VPN.

Первое сопряжение подтверждается одинаковыми шестизначными числами на стике и телефоне. Приложение дополнительно проверяет сохранённый ключ сопряжения. После разрыва связи телефон повторяет подключение каждые 10 секунд, пока включён фоновый сервис. Потеря подтверждения отправленной записи не вызывает её автоматическую повторную отправку.

Сохранённое Wi-Fi-подключение при обновлении остаётся выбранным. Для перехода на Bluetooth обнови **и APK, и BIN до 0.4.2**, затем выполни шаги ниже. Локальная модель речи и настройки API сохраняются при установке APK поверх версии с той же подписью. Старые версии APK поддерживают только Wi-Fi.

### Исправления Wi-Fi из 0.4.1 сохранены

Прошивка 0.4.0 каждые 10 секунд принудительно начинала соединение заново, пока `WiFi.status()` не показывал готовность. Это могло обрывать уже установленное радиосоединение во время получения IP. Кроме того, в Arduino ESP32 2.0.17 отдельный код разрыва (`AUTH_EXPIRE`) мог оставлять устаревший статус подключения, из-за которого наша прошивка не начинала восстановление.

В 0.4.1 состояние определяется по событиям Wi-Fi. Попытка соединения получает до 30 секунд на завершение, а после успешной ассоциации получение IP получает отдельные 30 секунд. Когда попытка завершилась неудачно, следующее подключение начинается не чаще раза в 10 секунд. На экране видны этап подключения и код последнего разрыва. Отсутствие точки, получение IP и недоступность приложения различаются.

Wi-Fi-протокол совместим с APK 0.4.0 и 0.4.1. Для обновления стика с 0.4.x используйте обычный BIN по адресу `0x10000` без полного стирания, чтобы сохранить настройки. Эти изменения исправляют обнаруженные ошибки логики; причину конкретного радиосбоя на телефоне устанавливают по коду на экране и проверке устройства.

| Что видно на стике | Что это означает |
|---|---|
| `CONNECTING TO HOTSPOT` | Выполняется попытка соединения с сохранённой точкой |
| `WAITING FOR IP` | Радиосоединение установлено; стик ждёт IP-адрес |
| `Last 201: HOTSPOT NOT FOUND` | Последняя неудачная попытка не нашла подходящую точку; проверь SSID, доступность сети 2,4 ГГц и настройки защиты |
| `Last 202: AUTH REJECTED` | Последняя попытка получила отказ аутентификации; проверь пароль и режим защиты |
| `WiFi OK` и `OPEN HELPERMIC APP` | Стик получил IP, но сервис HelperMic на телефоне не отвечает; включи связь в приложении и проверь влияние VPN |

`Last` обозначает последнюю причину разрыва и может сохраняться после восстановления сети. Число не всегда однозначно определяет причину: например, тайм-аут аутентификации не равен доказанно неверному паролю.

## Что реализовано

- Bluetooth-сопряжение через системные настройки Android и выбор стика в приложении; работа с активным VPN без точки доступа.
- Дополнительный Wi-Fi-режим: настройка подключения к точке доступа телефона через приложение, без веб-формы.
- Повторная попытка подключения стика к сохранённой сети **каждые 10 секунд**, пока сети нет.
- Запись по удержанию M5, до 30 секунд; анимация уровня звука и индикация обработки.
- Локальное распознавание русского через **whisper.cpp**: Base Q5_1, Small Q5_1 и Tiny Q5_1, загрузка или импорт файла модели с проверкой SHA-256.
- Фоновая связь с телефоном через сервис с уведомлением; экран приложения во время работы можно закрыть.
- Настройка адреса API, ключа и точного ID модели; поддержка **HTTP и HTTPS**.
- Дополнительный OpenAI-совместимый API распознавания. При его ошибке используется установленная локальная модель, если она есть.
- Просмотр распознанного текста, ответа, ошибок и источника распознавания в истории текущего сеанса.
- Две рабочие кнопки для записи и прокрутки; отдельное поведение кнопки питания C не переопределяется.

## Установка

Нужны M5StickC **PLUS2**, Android **10 или новее** с процессором **ARM64** и Bluetooth. Для дополнительного Wi-Fi-режима нужна точка доступа **2,4 ГГц**. APK этой сборки не содержит библиотек для 32-битных телефонов или x86-эмулятора.

### Файлы сборки

| Файл | Назначение | Адрес прошивки |
|---|---|---|
| `HelperMic-0.4.2.apk` | Android-приложение; установить на телефон | — |
| `HelperMic-0.4.2-full.bin` | Полный образ: загрузчик, таблица разделов и приложение | **`0x0000`** |
| `HelperMic-0.4.2.bin` | Только приложение; обновление при уже установленной совместимой таблице `huge_app` | **`0x10000`** |

Не путай два BIN: у них разные адреса записи. Полный образ подходит для первой установки или восстановления разделов. Он записывает в том числе диапазон NVS, поэтому после него следует **повторить сопряжение**, даже без отдельного полного стирания памяти. Если Android сохранил старое Bluetooth-сопряжение, а стик его потерял, удали устройство в системных настройках Bluetooth и выполни сопряжение заново.

Чтобы сохранить настройки при обновлении существующей совместимой прошивки, используй файл приложения по адресу `0x10000` с выключенным полным стиранием. Если совместимость старой таблицы разделов неизвестна, используй полный образ и настрой соединение заново. В архиве сборки есть контрольные суммы и инструкция `FLASH.txt`.

На Android открой APK и разреши установку из того приложения, которым открываешь файл, если система об этом попросит. Это сборка для самостоятельной установки, а не публикация в Google Play.

## Подключение по Bluetooth

1. На стике удерживай **маленькую кнопку B 5 секунд**, чтобы открыть Bluetooth-настройку. При первом запуске без настроек она открывается автоматически.
2. Включи Bluetooth телефона и открой его системные настройки. Выбери устройство `HelperMic-XXXXXX` с именем, показанным на стике. Сравни шестизначный код на телефоне и стике. Подтверди его на телефоне и нажми **большую M5** на стике. Маленькая B отклоняет запрос, пока показан код.
3. Во вкладке **«Стик»** приложения выбери **Bluetooth**, разреши доступ к устройствам поблизости, если Android его запросит, и выбери сопряжённый HelperMic. Включи связь. Дождись подтверждения подключения: только после обмена ключом стик и приложение сохранят настройку.
4. Во вкладке **«Речь»** установи локальную модель, во вкладке **«API»** задай свой сервер и модель ответа. WDTT оставь включённым, а HelperMic — среди приложений, трафик которых проходит через него.

При последующих запусках открывать окно сопряжения не нужно: включённый сервис подключается к сохранённому стику автоматически. Если телефон не видит стик после обновления с Wi-Fi, сначала открой Bluetooth-настройку кнопкой B. Приложение показывает уже сопряжённые устройства; поиск новых выполняется в системных настройках Android.

Короткое нажатие B в Bluetooth-настройке переключает стик на Wi-Fi-настройку; короткое B в Wi-Fi-настройке возвращает Bluetooth. Это не относится к экрану сравнения кода, где B означает отказ. Переключение способа связи в приложении закрывает прежнее соединение.

Разрешение на уведомления позволяет видеть состояние фоновой связи и останавливать её из уведомления. После настройки экран телефона можно заблокировать. Принудительная остановка приложения в Android останавливает сервис; после неё открой HelperMic снова. Ограничения фоновой работы оболочки телефона проверяются на устройстве.

## Дополнительное подключение по Wi-Fi

### 1. Подключи телефон к стику

Удерживай **маленькую кнопку B 5 секунд**, затем коротко нажми B для выбора Wi-Fi. На экране появится сеть `HelperMic-Setup` и её случайный восьмизначный пароль. В приложении выбери способ связи **Wi-Fi**.

В приложении открой вкладку **«Стик»**, раздел **«Первая настройка»**, затем **«Wi-Fi телефона»**. Подключись к `HelperMic-Setup` с паролем с экрана. Если Android сообщает, что в сети нет интернета, выбери остаться в ней. Вернись в HelperMic и нажми **«Найти стик»**.

Сеть нужна только для первичной передачи настроек. Сайт открывать не надо.

### 2. Передай данные точки доступа телефона

Введи **имя и пароль своей точки доступа**, которую затем включишь на телефоне. Нажми **«Передать настройки стику»**. Имя должно занимать 1–32 байта UTF-8; пароль — 8–63 байта, либо быть пустым для открытой сети. Для обычных латинских символов число байт равно числу символов.

Приложение передаст эти данные и случайный ключ сопряжения. После подтверждения стик закроет свою сеть примерно через 1,8 секунды и начнёт искать указанную точку доступа. Не нужно успевать включить её до истечения какого-либо короткого таймера: стик продолжит попытки каждые 10 секунд.

### 3. Включи точку доступа и связь

Отключись от `HelperMic-Setup`. В системных настройках телефона включи точку доступа **2,4 ГГц** с теми же именем и паролем. Используй совместимый режим WPA2, если телефон предлагает выбор защиты.

Вернись в HelperMic и нажми **«Включить связь»**. Разрешение на уведомления позволяет видеть состояние фонового соединения и останавливать его из уведомления. Приложение открывает локальный порт `8765`; стик получает адрес телефона из шлюза Wi-Fi, поэтому вручную вводить IP телефона не надо.

Вкладка **«Речь»** нужна для установки модели, вкладка **«API»** — для настройки ответа ИИ. После этого телефон можно заблокировать: работа идёт в фоновом сервисе. Принудительное завершение приложения в настройках Android останавливает связь; после него приложение нужно открыть снова. Ограничения фоновой работы конкретной оболочки Android проверяются на самом телефоне.

Если изменились имя или пароль точки доступа либо приложение было переустановлено с удалением данных, повтори сопряжение. После обновления с 0.3.x прежний прямой режим API может сохраниться: удержи B и выполни эти три шага, чтобы перейти на приложение.

### VPN и ошибка `Binding socket to network … failed: EPERM`

На этапе настройки HelperMic привязывает только запросы к стику к физической Wi-Fi-сети `192.168.4.*`. VPN не всегда разрешает приложениям выбирать другую сеть; системная настройка «Блокировать соединения без VPN» также может запрещать такой доступ. [Документация Android](https://developer.android.com/develop/connectivity/vpn#bypass-vpn) описывает это ограничение.

В APK 0.4.1 виртуальная VPN-сеть не принимается за сеть стика, setup-запросы не используют HTTP-прокси, а отказ привязки получает отдельное объяснение с переходом в настройки VPN и повторной проверкой устройства. Повторная проверка читает только данные стика; пароль точки доступа автоматически заново не отправляется. Запросы к API нейросети продолжают пользоваться обычной системной маршрутизацией, включая VPN, если он применяется к HelperMic.

Если VPN запрещает локальные подключения, разреши их в его настройках либо временно отключи VPN для первичной передачи настроек. При настроенном обязательном VPN может понадобиться изменить системную блокировку соединений без VPN; HelperMic сам её не меняет. Исключение всего HelperMic из VPN затрагивает и его запросы к нейросети, поэтому это не равно исключению только локального адреса стика.

Исходный Android-клиент WDTT: [amurcanov/proxy-turn-vk-android](https://github.com/amurcanov/proxy-turn-vk-android). Названия и возможности его форков могут отличаться; наличие одной настройки в исходниках не подтверждает её наличие в установленной версии.

В проверенном исходнике WDTT 1.2.4 есть вкладка **«Исключ.»**. Чтобы зарубежный API HelperMic продолжал идти через VPN: в режиме **ЧС** HelperMic должен быть **не отмечен**, а в режиме **БС** — **отмечен**. Это следует из [WireGuardHelper.kt](https://github.com/amurcanov/proxy-turn-vk-android/blob/7355598eae4a359d6874409f3437768f3548565b/app/src/main/java/com/wdtt/client/WireGuardHelper.kt). Не исключай всё приложение из VPN ради соединения со стиком. Если VPN запрещает локальный Wi-Fi, используй Bluetooth-режим 0.4.2: его локальный канал не вызывает привязку IP-сокета к Wi-Fi и не требует изменений WDTT.

## Распознавание речи на телефоне

Открой **«Речь»**, скачай модель и дождись завершения проверки. При первой загрузке оставь приложение открытым. После установки интернет для локального распознавания не нужен.

| Модель | Размер файла | Когда выбирать |
|---|---:|---|
| **Whisper Base Q5_1** | 59 707 625 байт, около 59,7 МБ | Основной вариант |
| **Whisper Small Q5_1** | 190 085 487 байт, около 190,1 МБ | Дополнительная более крупная модель; сравни качество и время на своих записях |
| **Whisper Tiny Q5_1** | 32 152 673 байта, около 32,2 МБ | Более компактный вариант; сравни качество на своих записях |

Выбраны многоязычные модели, не варианты `.en`; распознавание настроено на русский. Скорость зависит от телефона. Шёпот модель может распознать, но отдельной гарантии качества шёпота нет: положение стика, громкость и шум нужно проверить на настоящем микрофоне. Для начала запиши короткую фразу обычным голосом.

Если загрузка из приложения недоступна, скачай соответствующий файл по одной из ссылок ниже и выбери **«У меня уже есть файл модели»** на карточке этой же модели. Импорт принимает точный файл из каталога, с совпадающими размером и SHA-256.

- [Base Q5_1 — скачать модель](https://huggingface.co/ggerganov/whisper.cpp/resolve/c521a4b02f422512d734391fdf08bb08c0862f68/ggml-base-q5_1.bin).
- [Small Q5_1 — скачать модель](https://huggingface.co/ggerganov/whisper.cpp/resolve/c521a4b02f422512d734391fdf08bb08c0862f68/ggml-small-q5_1.bin).
- [Tiny Q5_1 — скачать модель](https://huggingface.co/ggerganov/whisper.cpp/resolve/c521a4b02f422512d734391fdf08bb08c0862f68/ggml-tiny-q5_1.bin).

Контрольные суммы:

```text
422f1ae452ade6f30a004d7e5c6a43195e4433bc370bf23fac9cc591f01a8898  ggml-base-q5_1.bin
ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb  ggml-small-q5_1.bin
818710568da3ca15689e31a743197b520007872ff9576237bda97bd1b469c3d7  ggml-tiny-q5_1.bin
```

Файлы закреплены за ревизией `c521a4b02f422512d734391fdf08bb08c0862f68` в [репозитории моделей автора whisper.cpp](https://huggingface.co/ggerganov/whisper.cpp/tree/c521a4b02f422512d734391fdf08bb08c0862f68). Незавершённая загрузка не заменяет установленную модель.

### Полностью без интернета

Скачай локальную модель заранее, оставь режим распознавания на телефоне и выключи **«Ответ ИИ»** во вкладке API. В Bluetooth-режиме интернет и точка доступа не нужны. В Wi-Fi-режиме точка доступа нужна только для связи стика с телефоном и может быть без интернета. На экране стика появится распознанный текст.

### Собственный сервер распознавания

Во вкладке **«Речь»** можно выбрать дополнительный серверный режим. Он требует OpenAI-совместимого `POST /audio/transcriptions`: отдельный адрес, ключ, если сервер его требует, и ID модели.

В этом режиме **запись отправляется на указанный STT-сервер**. Если запрос завершится ошибкой, приложение попробует установленную локальную модель; предупреждение об этом будет видно в истории. Если локальной модели нет, будет показана ошибка сервера. В стандартном локальном режиме приложение не отправляет звук во внешний STT автоматически.

Обычный Vosk WebSocket-сервер имеет другой протокол: для этого поля ему нужен OpenAI-совместимый HTTP-адаптер.

### Почему здесь нет голосового ввода Яндекс-клавиатуры

Клавиатура получает речь через свой ввод на телефоне; подтверждённого публичного интерфейса для передачи ей WAV со стика нет. Системный Android `SpeechRecognizer` тоже не даёт общей гарантии чтения переданного файла: [документация `EXTRA_AUDIO_SOURCE`](https://developer.android.com/reference/android/speech/RecognizerIntent#EXTRA_AUDIO_SOURCE) прямо предусматривает открытие микрофона телефона, если реализация не поддерживает внешний источник.

Поэтому HelperMic не подменяет запись стика диктовкой в телефон. Автоматический путь для микрофона стика — локальный Whisper либо явно выбранный совместимый STT API. Локальная модель скачивается отдельно, как и в приложениях с автономным распознаванием, но Telegram и его движок в этот APK не включены.

## API ответов: OmniRoute и совместимые серверы

Во вкладке **«API»** включи **«Ответ ИИ»** и заполни:

| Поле | Что ввести |
|---|---|
| Адрес API | Базовый OpenAI-совместимый адрес, например `https://your-server.example/v1` или `http://192.168.1.10:8000/v1` |
| API-ключ | Ключ твоего сервера; для сервера без авторизации поле можно оставить пустым |
| Модель | **Точный ID из твоего OmniRoute**, включая префикс провайдера, если он входит в ID |

Показанное название модели и её API ID могут отличаться. Приложение не подставляет выдуманное имя для DeepSeek: скопируй ID из своего сервера. Адрес должен быть доступен **самому телефону**; `127.0.0.1` означает телефон, а не удалённый сервер.

Нажми **«Сохранить настройки»**, затем **«Проверить API»**. При заданном ID проверка отправляет короткий настоящий запрос к модели. Без ID проверяется список `/models`. Текстовые запросы идут на `/chat/completions`, без стриминга.

HTTP поддерживается намеренно для своих серверов. Он передаёт ключ и запрос без TLS. HTTPS проверяет имя и сертификат сервера по системным доверенным центрам Android; отключения проверки сертификата нет. Самоподписанный сертификат без системного доверия не пройдёт. Перенаправления API автоматически не выполняются: вводи конечный адрес.

## Управление стиком

| Кнопка | Действие |
|---|---|
| **Большая M5 / A: удерживать** | Начать запись примерно через 0,35 секунды; продолжать держать, пока говоришь |
| **Отпустить M5** | Закончить запись и отправить её на телефон |
| **M5: короткое нажатие** | Прокрутить текст вверх |
| **Маленькая B: короткое нажатие** | Прокрутить текст вниз |
| **B: удерживать 5 секунд** | Открыть Bluetooth-настройку |
| **B: коротко в настройке** | Переключить Bluetooth / Wi-Fi; при показанном коде — отклонить сопряжение |
| **M5: коротко при показанном коде** | Подтвердить Bluetooth-сопряжение после сравнения чисел |
| **C / питание** | Стандартное поведение питания устройства |

Максимум — 30 секунд на запись; минимум — 0,25 секунды уже записанного звука. Во время сетевой обработки анимация продолжается. Удержание B прерывает ожидание на стике и переводит его в настройку после завершения текущего сетевого вызова. Уже отправленная задача на телефоне при этом может продолжить работу; её результат ищи в истории приложения. Кнопка **«Остановить связь»** в приложении останавливает обработку на телефоне.

Статусы на экране: `WAITING FOR HOTSPOT` — стик ждёт сеть; `OPEN HELPERMIC APP` — нет ответа фонового сервиса; `CHECK MODEL IN APP` — приложение отвечает, но настройка не закончена; `PHONE READY` — можно записывать. Эти статусы обновляются периодически, не мгновенно.

## Данные и ограничения

Настройки приложения, API-ключи и ключ сопряжения сохраняются в приватном хранилище, зашифрованном AES-GCM с ключом Android Keystore. Резервное копирование данных приложения отключено. На стике сохраняются данные Wi-Fi и ключ сопряжения в NVS; это не защищённое от физического чтения хранилище. API-ключи из приложения на стик не передаются. Старые настройки прямого API от 0.3.x при обновлении только приложения не стираются.

Звук обрабатывается в оперативной памяти и не записывается приложением в файл. История содержит до 20 завершённых задач текущего процесса и не сохраняется после его завершения. Скачанные модели и настройки сохраняются. Bluetooth использует аутентификацию и шифрование RFCOMM/SPP и отдельный случайный токен приложения. Дополнительный Wi-Fi-канал — HTTP внутри точки доступа с токеном; дополнительного TLS поверх Wi-Fi в нём нет.

Wi-Fi-сценарий использует именно **точку доступа этого телефона**. Просто подключить телефон и стик к домашнему роутеру недостаточно: стик обращается к шлюзу сети, которым в нужном сценарии является телефон. Bluetooth от этого ограничения не зависит. Автоматический поиск телефона в произвольной LAN, OTA-прошивка и воспроизведение записей не реализованы в этом приложении.

Одна запись обрабатывается за раз. Повторная отправка того же WAV автоматически не выполняется, чтобы при потерянном подтверждении не создавать второй запрос к API. При ошибке связи проверь историю телефона перед повторением.

## Сборка и проверки

### Прошивка

Требуется Python и PlatformIO. Из корня репозитория:

```bash
python -m pip install platformio==6.1.18
python scripts/test_wifi_connection.py
pio run
python scripts/test_bluetooth_protocol.py
python scripts/package_firmware.py
```

Результат — `dist/firmware/`: приложение, полный образ, контрольные суммы и инструкция записи. Скрипт проверяет заголовки ESP32 и фактическое размещение приложения в полном образе по адресу `0x10000`. Версия имён BIN берётся из прошивки. Для тестов переподключения нужен `g++`: они запускают ту же логику состояний на компьютере, включая задержку IP, разрыв уже установленной связи и переполнение таймера.

### Android

Требуются JDK 17, Android SDK 35, NDK `27.2.12479018`, CMake `3.22.1`. Из каталога `android`:

```bash
./gradlew --no-daemon :app:assembleDebug :app:testDebugUnitTest :app:lintDebug
```

APK: `android/app/build/outputs/apk/debug/app-debug.apk`. Первая сборка скачивает зависимости и закреплённый исходник whisper.cpp. Модели речи в APK не зашиты.

GitHub Actions выполняет тесты переподключения, сборку прошивки и Android, тесты Bluetooth-протокола с общими C++/Kotlin примерами кадров, JVM-тесты и Android lint. Артефакты называются `HelperMic-0.4.2-firmware`, `HelperMic-0.4.2-android` и `HelperMic-0.4.2-checks`.

Тесты проверяют разбор WAV, преобразование PCM, обработку HTTP, авторизацию, лимиты входных данных, тайм-ауты и адреса API. Дополнительно выполнен реальный тест нашей JNI-библиотеки на CPU со всеми тремя скачанными моделями: русская запись распознана, отмена и повторное использование контекста проверены. Воспроизведение такого теста описано в `scripts/asr_smoke.py`.

**Сборка и тесты не заменяют проверку на физическом стике и телефоне.** Захват микрофона, качество шёпота, Bluetooth-сопряжение и скорость передачи, диапазон радиосвязи, скорость на конкретном процессоре и работа при блокировке телефона требуют проверки на устройстве. Статус конкретного запуска CI нужно смотреть в GitHub Actions.

## Исходники и лицензии

- `src/main.cpp` — прошивка, настройка Wi-Fi, запись и протокол телефона.
- `android/app/src/main/java/io/helpermic/companion/` — Compose-интерфейс, фоновый сервис, API и распознавание.
- [Описание сетевого протокола](docs/PROTOCOL.md).
- [Bluetooth-протокол, сопряжение и обработка обрывов](docs/BLUETOOTH.md).
- [whisper.cpp v1.8.2](https://github.com/ggml-org/whisper.cpp/tree/4979e04f5dcaccb36057e059bbaed8a2f5288315) и включённый ggml — MIT; исходник закреплён по commit и SHA-256 архива.
- [OpenAI Whisper](https://github.com/openai/whisper) и выбранные веса — MIT.
- [Полные уведомления о лицензиях движка и моделей](android/app/src/main/cpp/THIRD_PARTY_NOTICES.md).
