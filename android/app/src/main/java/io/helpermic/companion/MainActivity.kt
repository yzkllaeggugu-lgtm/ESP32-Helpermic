package io.helpermic.companion

import android.Manifest
import android.content.ActivityNotFoundException
import android.content.Intent
import android.media.MediaPlayer
import android.media.AudioAttributes
import android.widget.TextView
import android.graphics.Typeface
import io.helpermic.companion.format.AnswerMarkdown
import io.noties.markwon.Markwon
import io.noties.markwon.ext.latex.JLatexMathPlugin
import io.noties.markwon.inlineparser.MarkwonInlineParserPlugin
import io.noties.markwon.ext.tables.TablePlugin
import io.noties.markwon.ext.tasklist.TaskListPlugin
import io.noties.markwon.ext.strikethrough.StrikethroughPlugin
import io.noties.markwon.linkify.LinkifyPlugin
import androidx.compose.ui.viewinterop.AndroidView
import io.helpermic.companion.core.RecordedAudio
import android.os.Build
import android.os.Bundle
import android.os.PowerManager
import android.content.Context
import io.helpermic.companion.service.BackgroundConnectionPrefs
import io.helpermic.companion.service.CompanionService
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateContentSize
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Edit
import io.helpermic.companion.icons.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import io.helpermic.companion.asr.ModelRepository
import io.helpermic.companion.data.*
import kotlinx.coroutines.delay
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.sin

private val Ink = Color(0xFF0B100E)
private val Panel = Color(0xFF141C17)
private val Raised = Color(0xFF1D2821)
private val Lime = Color(0xFFC6F57B)
private val Cream = Color(0xFFF3F5E9)
private val Muted = Color(0xFF98A99C)
private val Outline = Color(0xFF2C3930)
private val Warm = Color(0xFFFFCC8A)
private val Danger = Color(0xFFFFA99B)

class MainActivity : ComponentActivity() {
    private val model: HelperViewModel by viewModels()
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent { HelperTheme { HelperApp(model) } }
    }
}

@Composable
private fun HelperTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = darkColorScheme(
            primary = Lime, onPrimary = Ink, secondary = Muted, background = Ink,
            onBackground = Cream, surface = Panel, onSurface = Cream,
            surfaceVariant = Raised, onSurfaceVariant = Muted, outline = Outline,
            error = Danger, onError = Ink,
        ),
        typography = Typography(
            headlineLarge = MaterialTheme.typography.headlineLarge.copy(fontSize = 34.sp, lineHeight = 38.sp, fontWeight = FontWeight.SemiBold, letterSpacing = (-1).sp),
            titleLarge = MaterialTheme.typography.titleLarge.copy(fontWeight = FontWeight.SemiBold, letterSpacing = (-0.5).sp),
            bodyLarge = MaterialTheme.typography.bodyLarge.copy(lineHeight = 24.sp),
            labelLarge = MaterialTheme.typography.labelLarge.copy(fontWeight = FontWeight.SemiBold),
        ),
        content = content,
    )
}

private enum class Tab(val title: String, val icon: ImageVector) {
    DEVICE("Стик", Icons.Rounded.Sensors), SPEECH("Речь", Icons.Rounded.GraphicEq),
    API("API", Icons.Rounded.Tune), HISTORY("История", Icons.Rounded.History),
    NOTES("Заметки", Icons.Filled.Edit), CHATS("Чаты", Icons.Rounded.History)
}

@Composable
private fun HelperApp(vm: HelperViewModel) {
    val settings by vm.settings.collectAsStateWithLifecycle()
    val bridge by vm.bridge.collectAsStateWithLifecycle()
    val operation by vm.operation.collectAsStateWithLifecycle()
    val download by vm.download.collectAsStateWithLifecycle()
    val revision by vm.modelRevision.collectAsStateWithLifecycle()
    val stick by vm.stick.collectAsStateWithLifecycle()
    val audioFiles by vm.savedAudio.collectAsStateWithLifecycle()
    val diagnosticLines by vm.diagnosticEvents.collectAsStateWithLifecycle()
    val notes by vm.notes.collectAsStateWithLifecycle()
    val chats by vm.chats.collectAsStateWithLifecycle()
    var tab by rememberSaveable { mutableIntStateOf(Tab.DEVICE.ordinal) }
    val currentTab = Tab.entries.getOrElse(tab) { Tab.DEVICE }
    var showHelp by rememberSaveable { mutableStateOf(false) }
    var importId by rememberSaveable { mutableStateOf("base-q5_1") }
    val snackbar = remember { SnackbarHostState() }
    val context = LocalContext.current
    val permission = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { vm.start() }
    val importFile = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) vm.importModel(importId, uri)
    }
    var exportWavId by rememberSaveable { mutableStateOf("") }
    val exportWav = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("audio/wav")) { uri ->
        if (uri != null && exportWavId.isNotBlank()) vm.exportAudio(exportWavId, uri)
    }
    val exportLogs = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { uri ->
        if (uri != null) vm.exportDiagnostics(uri)
    }
    fun startWithNotification() {
        if (Build.VERSION.SDK_INT >= 33 && context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != android.content.pm.PackageManager.PERMISSION_GRANTED)
            permission.launch(Manifest.permission.POST_NOTIFICATIONS)
        else vm.start()
    }
    var startAfterBluetoothPermission by remember { mutableStateOf(false) }
    val bluetoothPermission = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
        if (granted) {
            if (startAfterBluetoothPermission) startWithNotification() else vm.refreshBluetoothDevices()
        } else vm.announce("Для связи со стиком разреши доступ к Bluetooth-устройствам в настройках HelperMic")
        startAfterBluetoothPermission = false
    }
    fun startBridge() {
        if (settings.linkTransport == LinkTransport.BLUETOOTH && !vm.manager.hasBluetoothPermission() && Build.VERSION.SDK_INT >= 31) {
            startAfterBluetoothPermission = true
            bluetoothPermission.launch(Manifest.permission.BLUETOOTH_CONNECT)
        } else startWithNotification()
    }
    fun refreshBluetooth() {
        if (!vm.manager.hasBluetoothPermission() && Build.VERSION.SDK_INT >= 31) {
            startAfterBluetoothPermission = false
            bluetoothPermission.launch(Manifest.permission.BLUETOOTH_CONNECT)
        } else vm.refreshBluetoothDevices()
    }
    LaunchedEffect(vm) { vm.notice.collect { snackbar.showSnackbar(it, duration = SnackbarDuration.Long) } }
    Scaffold(
        containerColor = Ink,
        snackbarHost = { SnackbarHost(snackbar) },
        topBar = {
            Row(Modifier.fillMaxWidth().statusBarsPadding().padding(horizontal = 24.dp, vertical = 13.dp), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(33.dp).clip(RoundedCornerShape(11.dp)).background(Lime), contentAlignment = Alignment.Center) {
                    Icon(Icons.Rounded.GraphicEq, null, tint = Ink, modifier = Modifier.size(22.dp))
                }
                Text("helpermic", Modifier.padding(start = 9.dp), fontSize = 21.sp, fontWeight = FontWeight.Bold, letterSpacing = (-0.8).sp)
                Spacer(Modifier.weight(1f))
                Text(BuildConfig.VERSION_NAME, color = Muted, fontSize = 12.sp)
                IconButton(onClick = { showHelp = true }, modifier = Modifier.size(40.dp)) {
                    Icon(Icons.AutoMirrored.Rounded.HelpOutline, "Как пользоваться", tint = Muted, modifier = Modifier.size(21.dp))
                }
            }
        },
        bottomBar = {
            NavigationBar(containerColor = Ink, tonalElevation = 0.dp) {
                Tab.entries.forEach { item ->
                    NavigationBarItem(
                        selected = currentTab == item, onClick = { tab = item.ordinal },
                        icon = { Icon(item.icon, null, modifier = Modifier.size(22.dp)) },
                        label = { Text(item.title, fontSize = 11.sp) },
                        colors = NavigationBarItemDefaults.colors(selectedIconColor = Lime, selectedTextColor = Lime,
                            indicatorColor = Raised, unselectedIconColor = Muted, unselectedTextColor = Muted),
                    )
                }
            }
        },
    ) { padding ->
        Box(Modifier.padding(padding).fillMaxSize().imePadding(), contentAlignment = Alignment.TopCenter) {
            Column(Modifier.widthIn(max = 680.dp).fillMaxSize()) {
                if (operation != null) LinearProgressIndicator(Modifier.fillMaxWidth(), color = Lime, trackColor = Raised)
                when (currentTab) {
                    Tab.DEVICE -> DeviceScreen(settings, bridge, operation, stick, vm,
                        onStart = { startBridge() }, onSpeech = { tab = Tab.SPEECH.ordinal }, onHistory = { tab = Tab.HISTORY.ordinal }, onRefreshBluetooth = { refreshBluetooth() })
                    Tab.SPEECH -> SpeechScreen(settings, download, revision, vm, onImport = { id ->
                        importId = id; importFile.launch(arrayOf("application/octet-stream", "*/*"))
                    })
                    Tab.API -> ApiScreen(settings, operation, vm)
                    Tab.HISTORY -> HistoryScreen(bridge.history, audioFiles, diagnosticLines, vm,
                        onSaveWav = { id ->
                            exportWavId = id
                            exportWav.launch("helpermic-$id.wav")
                        }, onExportLogs = {
                            exportLogs.launch("helpermic-diagnostics.txt")
                        })
                    Tab.NOTES -> NotesScreen(notes, operation, vm)
                    Tab.CHATS -> ChatsScreen(chats, bridge, operation, vm)
                }
            }
        }
    }
    if (showHelp) AlertDialog(
        onDismissRequest = { showHelp = false },
        title = { Text("Всё начинается со стика") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(14.dp)) {
                Text("Удерживай большую M5, пока говоришь. Отпусти — запись уйдёт на телефон, а текст или ответ появится на стике.")
                Text("Короткое M5 — вверх по тексту, B — вниз. Удержи B 2,5 секунды для настройки Bluetooth в новой прошивке.")
                Text("Bluetooth передаёт запись со стика на телефон без точки доступа. Телефон распознаёт речь и отправляет текст в API через свою обычную сеть, включая VPN. WDTT менять не нужно.")
                Text("Для первого сопряжения удерживай B 2,5 секунды (0.6.1 и новее). В настройках Bluetooth телефона выбери HelperMic и сравни код на обоих экранах: M5 — подтвердить, B — отклонить. Затем выбери стик в приложении и включи связь.")
                Text("Wi-Fi доступен только на старых прошивках; начиная с 0.6.1 используется Bluetooth. Для работы без интернета скачай модель речи и отключи ответ ИИ.")
                Text("Заметки можно создавать и редактировать во вкладке «Заметки». Два коротких нажатия M5 открывают меню чатов и заметок.")
                Text("Яндекс-клавиатура не принимает запись стика через публичный API. Локальный Whisper работает с самой записью; микрофон телефона приложению не нужен.", color = Muted)
                Text("HelperMic ${BuildConfig.VERSION_NAME} · Android 10+ · ARM64\nWhisper.cpp / GGML — MIT. Модели Whisper — MIT. Лицензии включены в APK.", fontSize = 12.sp, color = Muted)
            }
        },
        confirmButton = { TextButton(onClick = { showHelp = false }) { Text("Понятно") } },
    )
}

@Composable
private fun DeviceScreen(settings: AppSettings, bridge: BridgeState, operation: String?, stick: String?, vm: HelperViewModel,
                         onStart: () -> Unit, onSpeech: () -> Unit, onHistory: () -> Unit, onRefreshBluetooth: () -> Unit) {
    val context = LocalContext.current
    var now by remember { mutableLongStateOf(System.currentTimeMillis()) }
    LaunchedEffect(bridge.running) { while (true) { now = System.currentTimeMillis(); delay(2000) } }
    val connected = bridge.running && bridge.lastDeviceSeenAt > 0 &&
        (settings.linkTransport == LinkTransport.BLUETOOTH || now - bridge.lastDeviceSeenAt < 25_000)
    val processing = bridge.activeJob?.status?.finished == false
    val bluetoothMode = settings.linkTransport == LinkTransport.BLUETOOTH
    val modelReady = vm.models.isInstalled(settings.offlineModelId)
    var setupOpen by rememberSaveable(settings.paired) { mutableStateOf(!settings.paired) }
    var pairingCode by rememberSaveable { mutableStateOf("") }
    var rebootStart by remember { mutableStateOf(BackgroundConnectionPrefs.bootEnabled(context)) }
    var keepAwake by remember { mutableStateOf(BackgroundConnectionPrefs.keepCpuAwake(context)) }
    LazyColumn(contentPadding = PaddingValues(start = 22.dp, end = 22.dp, top = 14.dp, bottom = 24.dp), verticalArrangement = Arrangement.spacedBy(18.dp)) {
        item {
            Eyebrow("ТВОЙ ГОЛОС. ТВОЙ ПОМОЩНИК.")
            Text(if (settings.paired) "Маленький стик.\nБольшие идеи." else "Начнём\nс подключения.",
                style = MaterialTheme.typography.headlineLarge, modifier = Modifier.padding(top = 9.dp, bottom = 4.dp))
        }
        item {
            Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                FilterChip(selected = bluetoothMode, onClick = { vm.selectTransport(LinkTransport.BLUETOOTH) },
                    enabled = !processing && operation == null, label = { Text("Bluetooth") }, modifier = Modifier.weight(1f))
                FilterChip(selected = !bluetoothMode, onClick = { vm.selectTransport(LinkTransport.WIFI) },
                    enabled = !processing && operation == null, label = { Text("Wi-Fi") }, modifier = Modifier.weight(1f))
            }
        }
        item {
            Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(28.dp))
                .background(Brush.linearGradient(listOf(Color(0xFF263B28), Color(0xFF18261D), Panel))).padding(22.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    StatusPill(if (connected) "СТИК НА СВЯЗИ" else if (bridge.running) "ЖДЁМ СТИК" else "СВЯЗЬ ВЫКЛЮЧЕНА", connected)
                    Spacer(Modifier.weight(1f))
                    Icon(Icons.Rounded.Sensors, null, tint = Lime, modifier = Modifier.size(22.dp))
                }
                Waveform(processing, Modifier.fillMaxWidth().height(104.dp).padding(vertical = 16.dp))
                Text(if (processing) bridge.activeJob!!.status.label else if (connected) "Можно говорить" else if (bridge.running && bluetoothMode) "Подключаем стик" else if (bridge.running) "Включи точку доступа" else "Телефон — на подхвате",
                    style = MaterialTheme.typography.titleLarge)
                Text(if (processing) "Запись со стика обрабатывается на телефоне" else if (connected) "Зажми M5 на стике. Говори. Отпусти." else if (bridge.running && bluetoothMode) bridge.linkStatus else if (bridge.running) "Стик ищет сохранённую сеть каждые 10 секунд" else if (bluetoothMode && settings.bluetoothAddress.isBlank()) "Выбери сопряжённый стик ниже" else "Включи связь, чтобы принимать записи со стика",
                    color = Muted, fontSize = 13.sp, lineHeight = 19.sp, modifier = Modifier.padding(top = 7.dp, bottom = 20.dp))
                Button(onClick = if (bridge.running) vm::stop else onStart, modifier = Modifier.fillMaxWidth().height(52.dp),
                    colors = ButtonDefaults.buttonColors(containerColor = if (bridge.running) Raised else Lime, contentColor = if (bridge.running) Cream else Ink),
                    shape = RoundedCornerShape(17.dp), enabled = operation == null && (bridge.running || !bluetoothMode || settings.bluetoothAddress.isNotBlank())) {
                    Icon(if (bridge.running) Icons.Rounded.Stop else Icons.Rounded.PlayArrow, null, modifier = Modifier.size(21.dp))
                    Spacer(Modifier.width(8.dp))
                    Text(if (bridge.running) "Остановить связь" else "Включить связь")
                }
            }
        }
        item {
            SurfaceCard {
                Text("Работа в фоне", fontSize = 17.sp, fontWeight = FontWeight.SemiBold)
                Text("Для записи со стика при заблокированном экране связь должна оставаться включённой. После запуска в уведомлениях будет HelperMic · связь активна.",
                    fontSize = 12.sp, color = Muted, lineHeight = 18.sp)
                ToggleRow("Автозапуск после перезагрузки",
                    "Включать соединение после перезапуска телефона, если оно работало до выключения",
                    rebootStart) { enabled ->
                    runCatching { BackgroundConnectionPrefs.setBootEnabled(context, enabled) }
                        .onSuccess { rebootStart = enabled }
                        .onFailure { vm.announce("Не удалось сохранить автозапуск") }
                }
                ToggleRow("Не давать процессору засыпать",
                    "Поддерживать Bluetooth и распознавание при заблокированном экране. Увеличивает расход батареи.",
                    keepAwake) { enabled ->
                    runCatching {
                        BackgroundConnectionPrefs.setKeepCpuAwake(context, enabled)
                        if (bridge.running) context.startService(Intent(context, CompanionService::class.java)
                            .setAction(CompanionService.ACTION_REFRESH_POWER))
                    }.onSuccess { keepAwake = enabled }
                     .onFailure { vm.announce("Не удалось обновить настройки энергосбережения") }
                }
                val power = context.getSystemService(Context.POWER_SERVICE) as PowerManager
                val unrestricted = power.isIgnoringBatteryOptimizations(context.packageName)
                Text(if (unrestricted) "Android: ограничение батареи снято"
                    else "Android может остановить связь при заблокированном экране.",
                    fontSize = 12.sp, color = if (unrestricted) Lime else Warm)
                OutlinedButton(onClick = {
                    openSettings(context, Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS, vm)
                }, modifier = Modifier.fillMaxWidth()) { Text("Настроить батарею HelperMic") }
                Text("На iQOO / OriginOS также разреши фоновую активность и автозапуск в системных настройках приложений. Принудительная остановка Android запрещает самовосстановление.",
                    fontSize = 11.sp, color = Muted, lineHeight = 17.sp)
            }
        }
        if (bluetoothMode) item { NoticeCard("Стик → Bluetooth → телефон. API-запросы идут через сеть телефона, включая VPN. Точка доступа не нужна.", Icons.Rounded.Sensors, Lime) }
        else item { NoticeCard("Если API нужен через VPN, выбери Bluetooth. Wi-Fi режим требует доступа к локальной сети телефона.", Icons.Rounded.Wifi, Warm) }
        if (bridge.error != null) item { NoticeCard(bridge.error!!, Icons.Rounded.ErrorOutline, Danger) }
        if (!modelReady && settings.recognitionMode == RecognitionMode.OFFLINE) item {
            SurfaceCard {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Rounded.Download, null, tint = Warm)
                    Column(Modifier.weight(1f).padding(horizontal = 13.dp)) {
                        Text("Скачай модель речи", fontWeight = FontWeight.SemiBold)
                        Text("Один раз — дальше без интернета", fontSize = 12.sp, color = Muted, modifier = Modifier.padding(top = 4.dp))
                    }
                    IconButton(onClick = onSpeech) { Icon(Icons.AutoMirrored.Rounded.ArrowForward, "Выбрать модель", tint = Lime) }
                }
            }
        }
        item {
            Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                MetricCard("РАСПОЗНАВАНИЕ", when (settings.recognitionMode) {
                    RecognitionMode.ANDROID -> "Android"
                    RecognitionMode.OFFLINE -> "Whisper"
                    RecognitionMode.API -> "Через API"
                }, Icons.Rounded.Memory, Modifier.weight(1f), onSpeech)
                MetricCard("ОТВЕТ ИИ", if (settings.chatEnabled) "Включён" else "Только текст", Icons.Rounded.AutoAwesome, Modifier.weight(1f))
            }
        }
        if (!bluetoothMode) item {
            SurfaceCard {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Rounded.Wifi, null, tint = Lime)
                    Column(Modifier.weight(1f).padding(start = 13.dp)) {
                        Text("Сопряжение по коду", fontWeight = FontWeight.SemiBold)
                        Text("Без подключения к сети HelperMic-Setup", fontSize = 12.sp, color = Muted)
                    }
                }
                Text("На стике удерживай B 2,5 секунды, выбери Wi-Fi точку телефона через M5. Подожди подключения и введи сюда 8-значный код с экрана. Включи раздачу 2,4 ГГц.", color = Muted, fontSize = 12.sp, lineHeight = 18.sp)
                Input("Код с экрана стика", pairingCode, { pairingCode = it.filter(Char::isDigit).take(8) }, placeholder = "12345678")
                Button(onClick = { vm.pairByCode(pairingCode) }, enabled = operation == null && pairingCode.length == 8,
                    modifier = Modifier.fillMaxWidth(), shape = RoundedCornerShape(14.dp)) {
                    Text("Сопрячь со стиком через точку доступа")
                }
                Text("Код действует 3 минуты. Старое сопряжение сохраняется при смене сети; для другого телефона выбери PAIR PHONE AGAIN в меню стика.",
                    fontSize = 11.sp, color = Muted, lineHeight = 16.sp)
            }
        }
        item {
            SurfaceCard {
                Row(Modifier.fillMaxWidth().clickable { setupOpen = !setupOpen }, verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Rounded.WifiTethering, null, tint = Lime)
                    Column(Modifier.weight(1f).padding(horizontal = 13.dp)) {
                        Text("Резервная настройка через HelperMic-Setup", fontWeight = FontWeight.SemiBold)
                        Text(if (bluetoothMode) (settings.bluetoothAddress.ifBlank { "Сопряжение по Bluetooth" }) else if (settings.paired) settings.hotspotSsid else "Три шага — и готово", color = Muted, fontSize = 12.sp, modifier = Modifier.padding(top = 4.dp))
                    }
                    Icon(if (setupOpen) Icons.Rounded.ExpandLess else Icons.Rounded.ExpandMore, "Настройка", tint = Muted)
                }
                AnimatedVisibility(setupOpen) {
                    if (bluetoothMode) BluetoothSetupContent(settings, operation, bridge.running, processing, vm,
                        onRefresh = onRefreshBluetooth, openBluetooth = { openSettings(context, Settings.ACTION_BLUETOOTH_SETTINGS, vm) })
                    else SetupContent(settings, operation, stick, vm, openWifi = { openSettings(context, Settings.ACTION_WIFI_SETTINGS, vm) },
                        openHotspot = { openSettings(context, "android.settings.TETHER_SETTINGS", vm) })
                }
            }
        }
        if (bridge.running && !bluetoothMode) item {
            TextButton(onClick = { openSettings(context, "android.settings.TETHER_SETTINGS", vm) }, modifier = Modifier.fillMaxWidth()) {
                Icon(Icons.Rounded.WifiTethering, null, modifier = Modifier.size(18.dp)); Spacer(Modifier.width(7.dp)); Text("Открыть настройки точки доступа")
            }
        }
        val last = bridge.history.firstOrNull()
        if (last != null) item {
            Column {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text("Последняя запись", fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
                    TextButton(onClick = onHistory) { Text("Все") }
                }
                JobCard(last, compact = true)
            }
        }
        item { Text("Настройки — здесь. Запись и ответы — на стике.", color = Muted, fontSize = 12.sp, modifier = Modifier.fillMaxWidth().padding(top = 2.dp)) }
    }
}

@Composable
private fun BluetoothSetupContent(settings: AppSettings, operation: String?, running: Boolean, processing: Boolean,
                                  vm: HelperViewModel, onRefresh: () -> Unit, openBluetooth: () -> Unit) {
    val devices by vm.bluetoothDevices.collectAsStateWithLifecycle()
    val checked by vm.bluetoothChecked.collectAsStateWithLifecycle()
    Column(Modifier.padding(top = 24.dp), verticalArrangement = Arrangement.spacedBy(15.dp)) {
        SetupStep("01", "Сопряги телефон и стик", "Удерживай B 5 секунд: на стике откроется настройка Bluetooth. Открой Bluetooth телефона и выбери HelperMic. Сравни шестизначный код на обоих экранах; на стике M5 подтверждает, B отклоняет.")
        OutlinedButton(onClick = openBluetooth, modifier = Modifier.fillMaxWidth()) { Text("Bluetooth телефона") }
        HorizontalDivider(color = Outline)
        SetupStep("02", "Выбери сопряжённый стик", "Вернись сюда и обнови список. Приложение использует уже сопряжённые устройства; поиск и доступ к местоположению ему не нужны.")
        OutlinedButton(onClick = onRefresh, enabled = operation == null, modifier = Modifier.fillMaxWidth()) { Text("Обновить список устройств") }
        if (checked && devices.isEmpty()) Text("Сопряжённых устройств пока нет. Заверши первый шаг и обнови список.", color = Warm, fontSize = 12.sp, lineHeight = 18.sp)
        devices.forEach { device ->
            val selected = settings.bluetoothAddress == device.address
            Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(if (selected) Raised else Panel)
                .clickable(enabled = operation == null && !processing) { vm.selectBluetoothDevice(device.address) }.padding(11.dp),
                verticalAlignment = Alignment.CenterVertically) {
                RadioButton(selected = selected, onClick = { vm.selectBluetoothDevice(device.address) }, enabled = operation == null && !processing)
                Column(Modifier.weight(1f).padding(start = 8.dp)) {
                    Text(device.name, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
                    Text(device.address, color = Muted, fontSize = 11.sp)
                }
            }
        }
        if (settings.bluetoothAddress.isNotBlank() && devices.none { it.address == settings.bluetoothAddress })
            Text("Сохранённый стик: ${settings.bluetoothAddress}", color = Muted, fontSize = 12.sp)
        HorizontalDivider(color = Outline)
        SetupStep("03", "Включи связь", "Нажми «Включить связь» выше. После первого подтверждённого подключения стик запомнит телефон. При обрыве приложение повторяет подключение каждые 10 секунд; повторно отправлять запись оно не будет.")
        Text(if (running) "Связь работает в фоне. VPN и раздачу интернета для Bluetooth настраивать не требуется." else "VPN остаётся включённым для API. В HelperMic не нужно исключать приложение из VPN.", color = Muted, fontSize = 12.sp, lineHeight = 18.sp)
    }
}

@Composable
private fun SetupContent(settings: AppSettings, operation: String?, stick: String?, vm: HelperViewModel,
                         openWifi: () -> Unit, openHotspot: () -> Unit) {
    val context = LocalContext.current
    val setupProblem by vm.setupProblem.collectAsStateWithLifecycle()
    var ssid by rememberSaveable(settings.hotspotSsid) { mutableStateOf(settings.hotspotSsid) }
    var password by remember(settings.hotspotPassword) { mutableStateOf(settings.hotspotPassword) }
    Column(Modifier.padding(top = 24.dp), verticalArrangement = Arrangement.spacedBy(15.dp)) {
        SetupStep("01", "Подключись к стику", "Удерживай B на стике 5 секунд. Подключи телефон к HelperMic-Setup. Пароль показан на экране стика.")
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = openWifi, modifier = Modifier.weight(1f)) { Text("Wi-Fi телефона", fontSize = 12.sp) }
            OutlinedButton(onClick = vm::inspect, enabled = operation == null, modifier = Modifier.weight(1f)) { Text("Найти стик", fontSize = 12.sp) }
        }
        setupProblem?.let { problem ->
            Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(Danger.copy(alpha = 0.08f)).padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(11.dp)) {
                Text(problem.title, color = Danger, fontWeight = FontWeight.SemiBold)
                Text(problem.message, color = Cream, fontSize = 12.sp, lineHeight = 18.sp)
                if (problem.showVpnSettings) OutlinedButton(
                    onClick = { openSettings(context, Settings.ACTION_VPN_SETTINGS, vm) }, modifier = Modifier.fillMaxWidth(),
                ) { Text("Настройки VPN") }
                OutlinedButton(onClick = vm::inspect, enabled = operation == null, modifier = Modifier.fillMaxWidth()) {
                    Text("Проверить снова")
                }
                Text("Проверка только читает сведения о стике. Для сохранения данных нажми «Передать настройки стику».",
                    color = Muted, fontSize = 11.sp, lineHeight = 16.sp)
            }
        }
        if (stick != null) Text("✓ $stick", color = Lime, fontSize = 12.sp)
        HorizontalDivider(color = Outline)
        SetupStep("02", "Передай свою точку доступа", "Введи имя и пароль точки доступа телефона. Стик сохранит их и будет пробовать подключиться каждые 10 секунд.")
        Input("Имя точки доступа · SSID", ssid, { ssid = it }, placeholder = "My phone")
        Input("Пароль точки доступа", password, { password = it }, secret = true, placeholder = "Не меньше 8 символов")
        Button(onClick = { vm.provision(ssid, password) }, enabled = operation == null && ssid.isNotBlank(), modifier = Modifier.fillMaxWidth(), shape = RoundedCornerShape(14.dp)) {
            Text("Передать настройки стику")
        }
        HorizontalDivider(color = Outline)
        SetupStep("03", "Включи раздачу интернета", "Отключись от сети стика и включи точку доступа 2,4 ГГц с теми же данными. Затем нажми «Включить связь» в HelperMic.")
        OutlinedButton(onClick = openHotspot, modifier = Modifier.fillMaxWidth()) { Text("Настройки точки доступа") }
        Text("Телефон включает точку доступа через системные настройки. При смене имени или пароля повтори шаги 1–2.", color = Muted, fontSize = 11.sp, lineHeight = 16.sp)
    }
}

@Composable
private fun SpeechScreen(settings: AppSettings, download: DownloadState, revision: Int, vm: HelperViewModel, onImport: (String) -> Unit) {
    var mode by remember(settings.recognitionMode) { mutableStateOf(settings.recognitionMode) }
    var liveSpeech by rememberSaveable(settings.liveSpeech) { mutableStateOf(settings.liveSpeech) }
    var sttUrl by remember(settings.sttBaseUrl) { mutableStateOf(settings.sttBaseUrl) }
    var sttKey by remember(settings.sttApiKey) { mutableStateOf(settings.sttApiKey) }
    var sttModel by remember(settings.sttModel) { mutableStateOf(settings.sttModel) }
    LazyColumn(contentPadding = PaddingValues(22.dp, 14.dp, 22.dp, 24.dp), verticalArrangement = Arrangement.spacedBy(18.dp)) {
        item {
            Eyebrow("СЛЫШИТ СТИК. ПОНИМАЕТ ТЕЛЕФОН.")
            Text("Речь становится\nтекстом.", style = MaterialTheme.typography.headlineLarge, modifier = Modifier.padding(top = 9.dp))
            Text("Русский язык. Выбирай встроенное Android SpeechRecognizer, локальную модель Whisper или STT API.", color = Muted,
                fontSize = 14.sp, lineHeight = 21.sp, modifier = Modifier.padding(top = 13.dp))
        }
        item {
            SurfaceCard {
                Text("Движок распознавания", fontWeight = FontWeight.SemiBold, fontSize = 17.sp)
                Text("Микрофон телефона не используется: запись приходит со стика по Bluetooth или Wi-Fi.",
                    fontSize = 12.sp, color = Muted, lineHeight = 18.sp)
                Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    listOf(
                        RecognitionMode.ANDROID to ("Системный Android" to "Встроенное распознавание с передачей PCM (Android 13+). Зависит от прошивки."),
                        RecognitionMode.OFFLINE to ("Whisper · локальный AI" to "Скачанная модель работает на процессоре телефона без сети."),
                        RecognitionMode.API to ("Облачный STT API" to "Запись отправляется на указанный сервер через сеть телефона и VPN.")
                    ).forEach { (option, title) ->
                        Row(Modifier.fillMaxWidth().clickable { mode = option },
                            verticalAlignment = Alignment.CenterVertically) {
                            RadioButton(selected = mode == option, onClick = { mode = option })
                            Column(Modifier.weight(1f).padding(start = 7.dp)) {
                                Text(title.first, fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
                                Text(title.second, fontSize = 11.sp, color = Muted, lineHeight = 16.sp)
                            }
                        }
                    }
                }
                if (mode == RecognitionMode.ANDROID) {
                    ToggleRow("Live Speech", "Текст на стике во время записи (Android 13+)", liveSpeech) { liveSpeech = it }
                    Text("Некоторые системные движки игнорируют внешний PCM. При отказе появится ошибка — переключись на Whisper. Микрофон телефона не активируется.",
                        fontSize = 12.sp, color = Warm, lineHeight = 17.sp)
                }
                if (mode == RecognitionMode.API) {
                    Input("Адрес STT API", sttUrl, { sttUrl = it }, "https://speech.example/v1", keyboard = KeyboardType.Uri)
                    Input("API-ключ STT", sttKey, { sttKey = it }, "Ключ сервера распознавания", secret = true)
                    Input("Модель STT", sttModel, { sttModel = it }, "whisper-1")
                }
                Button(onClick = { vm.save(settings.copy(recognitionMode = mode, sttBaseUrl = sttUrl,
                    sttApiKey = sttKey, sttModel = sttModel, liveSpeech = liveSpeech)) }, modifier = Modifier.fillMaxWidth()) {
                    Text(if (settings.recognitionMode == mode) "Сохранить настройки" else "Выбрать движок")
                }
            }
        }
        item { NoticeCard("Для шёпота держи микрофон стика ближе. Точность зависит от шума и громкости.", Icons.Rounded.GraphicEq, Lime) }
        items(ModelRepository.catalog, key = { it.id }) { spec ->
            val installed = remember(spec.id, revision, download.active) { vm.models.isInstalled(spec.id) }
            val selected = settings.offlineModelId == spec.id
            val downloading = download.active && download.id == spec.id
            Surface(shape = RoundedCornerShape(24.dp), color = Panel, border = BorderStroke(1.dp, if (selected) Lime.copy(alpha = 0.55f) else Outline)) {
                Column(Modifier.padding(21.dp).animateContentSize(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Box(Modifier.size(43.dp).clip(RoundedCornerShape(14.dp)).background(if (selected) Lime else Raised), contentAlignment = Alignment.Center) {
                            Icon(Icons.Rounded.Memory, null, tint = if (selected) Ink else Muted)
                        }
                        Column(Modifier.weight(1f).padding(start = 13.dp)) {
                            Text(spec.title, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
                            Text(when {
                                spec.id.startsWith("base") -> "Основной вариант"
                                spec.id.startsWith("small") -> "Более крупная модель"
                                else -> "Меньше и быстрее"
                            }, color = Muted, fontSize = 12.sp)
                        }
                        if (selected) Icon(Icons.Rounded.CheckCircle, "Выбрана", tint = Lime, modifier = Modifier.size(21.dp))
                    }
                    Text(spec.description, color = Muted, fontSize = 13.sp, lineHeight = 19.sp)
                    Row(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                        MiniTag("РУССКИЙ"); MiniTag("ОФЛАЙН"); if (installed) MiniTag("СКАЧАНА", Lime)
                    }
                    if (downloading) {
                        LinearProgressIndicator(progress = { download.done.toFloat() / download.total.coerceAtLeast(1) }, modifier = Modifier.fillMaxWidth(), color = Lime, trackColor = Raised)
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text("${download.done / 1_000_000} / ${download.total / 1_000_000} МБ", fontSize = 12.sp, color = Muted, modifier = Modifier.weight(1f))
                            TextButton(onClick = vm::cancelDownload) { Text("Отмена") }
                        }
                    } else if (installed) {
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            OutlinedButton(onClick = { vm.selectModel(spec.id) }, enabled = !selected, modifier = Modifier.weight(1f)) { Text(if (selected) "Выбрана" else "Использовать") }
                            IconButton(onClick = { vm.deleteModel(spec.id) }, enabled = !download.active) { Icon(Icons.Rounded.DeleteOutline, "Удалить модель", tint = Muted) }
                        }
                    } else {
                        Button(onClick = { vm.downloadModel(spec.id) }, enabled = !download.active, modifier = Modifier.fillMaxWidth(), shape = RoundedCornerShape(14.dp)) {
                            Icon(Icons.Rounded.Download, null, modifier = Modifier.size(19.dp)); Spacer(Modifier.width(7.dp)); Text("Скачать · ${String.format(Locale.ROOT, "%.1f", spec.bytes / 1_000_000.0)} МБ")
                        }
                        TextButton(onClick = { onImport(spec.id) }, enabled = !download.active, modifier = Modifier.fillMaxWidth()) { Text("У меня уже есть файл модели", fontSize = 12.sp) }
                    }
                }
            }
        }
        item { Text("При первой загрузке оставь приложение открытым. Файл проверяется по размеру и SHA-256. После загрузки интернет для распознавания не нужен.", fontSize = 12.sp, color = Muted, lineHeight = 18.sp) }

    }
}

@Composable
private fun ApiScreen(settings: AppSettings, operation: String?, vm: HelperViewModel) {
    var enabled by rememberSaveable(settings.chatEnabled) { mutableStateOf(settings.chatEnabled) }
    var liveAi by rememberSaveable(settings.liveAi) { mutableStateOf(settings.liveAi) }
    var url by rememberSaveable(settings.apiBaseUrl) { mutableStateOf(settings.apiBaseUrl) }
    var key by remember(settings.apiKey) { mutableStateOf(settings.apiKey) }
    var model by rememberSaveable(settings.chatModel) { mutableStateOf(settings.chatModel) }
    fun value() = settings.copy(chatEnabled = enabled, apiBaseUrl = url, apiKey = key, chatModel = model, liveAi = liveAi)
    LazyColumn(contentPadding = PaddingValues(22.dp, 14.dp, 22.dp, 24.dp), verticalArrangement = Arrangement.spacedBy(18.dp)) {
        item {
            Eyebrow("ПОДКЛЮЧИ СВОЮ МОДЕЛЬ")
            Text("Текст — в API.\nОтвет — на стик.", style = MaterialTheme.typography.headlineLarge, modifier = Modifier.padding(top = 9.dp))
            Text("OmniRoute и другие OpenAI-совместимые серверы. Введи точное имя модели из своего сервера.", color = Muted, fontSize = 14.sp, lineHeight = 21.sp, modifier = Modifier.padding(top = 13.dp))
        }
        item {
            SurfaceCard {
                ToggleRow("Отвечать через ИИ", "Выключено — на стике только распознанный текст", enabled) { enabled = it }
                ToggleRow("Live AI", "Показывать ответ по мере получения SSE", liveAi) { liveAi = it }
            }
        }
        item {
            SurfaceCard {
                Column(verticalArrangement = Arrangement.spacedBy(17.dp)) {
                    Input("Адрес API", url, { url = it }, "https://your-server.example/v1", keyboard = KeyboardType.Uri)
                    Input("API-ключ", key, { key = it }, "Можно оставить пустым, если сервер разрешает", secret = true)
                    Input("Модель", model, { model = it }, "Точный ID модели в OmniRoute")
                    if (url.trim().startsWith("http://", ignoreCase = true)) Text("HTTP передаёт текст и ключ без шифрования. Для сервера в интернете используй HTTPS.", color = Warm, fontSize = 12.sp, lineHeight = 18.sp)
                    Button(onClick = { vm.save(value()) }, enabled = operation == null, modifier = Modifier.fillMaxWidth().height(50.dp), shape = RoundedCornerShape(15.dp)) {
                        Icon(Icons.Rounded.Check, null, modifier = Modifier.size(18.dp)); Spacer(Modifier.width(7.dp)); Text("Сохранить настройки")
                    }
                    OutlinedButton(onClick = { vm.testApi(value()) }, enabled = operation == null && url.isNotBlank(), modifier = Modifier.fillMaxWidth()) {
                        Icon(Icons.Rounded.NetworkCheck, null, modifier = Modifier.size(18.dp)); Spacer(Modifier.width(7.dp)); Text("Проверить API")
                    }
                }
            }
        }
        item { NoticeCard("Поддерживаются HTTP и HTTPS. Ключ хранится на телефоне и не передаётся стику. В локальном режиме распознавания в API отправляется только текст.", Icons.Rounded.Lock, Lime) }
        item {
            SurfaceCard {
                Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Eyebrow("КАК ПРОХОДИТ ЗАПРОС")
                    Text("01   Стик записывает твой голос", fontSize = 13.sp)
                    Text("02   Телефон распознаёт русский", fontSize = 13.sp)
                    Text("03   Твоя модель формирует ответ", fontSize = 13.sp)
                    Text("04   Ответ появляется на экране стика", fontSize = 13.sp, color = Lime)
                }
            }
        }
    }
}



@Composable
private fun ChatsScreen(state: ChatState, bridge: BridgeState, operation: String?, vm: HelperViewModel) {
    var opened by rememberSaveable { mutableStateOf<String?>(null) }
    var quick by rememberSaveable { mutableStateOf(false) }
    var draft by rememberSaveable { mutableStateOf("") }
    var editing by rememberSaveable { mutableStateOf(false) }
    var deleting by rememberSaveable { mutableStateOf(false) }
    var name by rememberSaveable { mutableStateOf("") }
    var prompt by rememberSaveable { mutableStateOf("") }
    var depth by rememberSaveable { mutableIntStateOf(8) }
    val chat = state.chats.firstOrNull { it.id == opened }
    val busy = operation != null || bridge.activeJob?.status?.finished == false
    val current = bridge.activeJob
    val configured by vm.settings.collectAsStateWithLifecycle()
    Column(Modifier.fillMaxSize().padding(12.dp)) {
        if (state.error != null) Text(state.error, color = Danger)
        if (chat == null && !quick) {
            Text("Чаты", style = MaterialTheme.typography.headlineLarge)
            Text("Активный на стике: " + (state.active?.title ?: "Быстрый режим"), color = Muted)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(enabled = !busy && state.error == null, onClick = { vm.newChat { opened = it; draft = "" } }) { Text("Новый чат") }
                OutlinedButton(enabled = !busy, onClick = { vm.quickChat { quick = true; draft = "" } }) { Text("Быстрый") }
            }
            if (state.chats.isEmpty()) Text("Создай чат, чтобы ИИ запоминал предыдущие сообщения.", color = Muted)
            LazyColumn(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                items(state.chats, key = { it.id }) { item ->
                    SurfaceCard {
                        Text(item.title, fontWeight = FontWeight.Bold)
                        Text(item.turns.size.toString() + " диалогов · " + (if (state.activeId == item.id) "Активный" else "Сохранён"), color = Muted)
                        TextButton(enabled = !busy, onClick = { vm.selectChat(item.id) { opened = it; draft = "" } }) { Text("Открыть") }
                    }
                }
            }
        } else {
            Row(verticalAlignment = Alignment.CenterVertically) {
                TextButton(onClick = { opened = null; quick = false; draft = "" }) { Text("Назад") }
                Text(chat?.title ?: "Быстрый запрос", Modifier.weight(1f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (chat != null) {
                    TextButton(enabled = !busy, onClick = { name = chat.title; prompt = chat.prompt; depth = chat.depth; editing = true }) { Text("Правка") }
                    IconButton(enabled = !busy, onClick = { deleting = true }) { Icon(Icons.Rounded.DeleteOutline, "Удалить") }
                }
            }
            if (chat != null && state.activeId != chat.id) {
                TextButton(enabled = !busy, onClick = { vm.selectChat(chat.id) }) { Text("Выбрать этот чат на стике") }
            }
            val listState = androidx.compose.foundation.lazy.rememberLazyListState()
            val showJob = current != null && current.chatId == chat?.id && (quick || !current.status.finished || current.status == JobStatus.ERROR)
            val itemCount = (chat?.turns?.size ?: 0) + if (showJob) 1 else 0
            LaunchedEffect(opened, itemCount, current?.status) {
                if (itemCount > 0) listState.scrollToItem(itemCount - 1)
            }
            LazyColumn(Modifier.weight(1f).fillMaxWidth(), state = listState, verticalArrangement = Arrangement.spacedBy(10.dp)) {
                items(chat?.turns.orEmpty(), key = { it.id }) { turn ->
                    SurfaceCard {
                        Text(turn.question, color = Lime)
                        Spacer(Modifier.height(6.dp))
                        FormattedAnswer(turn.answer, compact = false)
                    }
                }
                if (current != null && showJob) {
                    item {
                        Text(current.status.label, color = Muted)
                        if (current.transcript.isNotBlank()) Text(current.transcript)
                        if (current.answer.isNotBlank()) FormattedAnswer(current.answer, compact = false)
                        if (current.error.isNotBlank()) Text(current.error, color = Danger)
                    }
                }
            }
            if (!configured.chatEnabled) Text("Включи ответ ИИ во вкладке API.", color = Danger)
            if (chat != null && chat.turns.isNotEmpty()) TextButton(enabled = !busy && configured.chatEnabled, onClick = { vm.sendChat(chat.id, "", true) }) { Text("Повторить последний ответ") }
            OutlinedTextField(draft, { if (it.length <= 6000) draft = it }, Modifier.fillMaxWidth(), label = { Text("Сообщение") }, maxLines = 4)
            Button(enabled = !busy && configured.chatEnabled && draft.isNotBlank(), onClick = { vm.sendChat(chat?.id, draft) { draft = "" } }, modifier = Modifier.fillMaxWidth()) { Text("Отправить") }
        }
    }
    if (editing && chat != null) AlertDialog(
        onDismissRequest = { editing = false }, title = { Text("Настройки чата") },
        text = { Column(Modifier.verticalScroll(rememberScrollState())) {
            OutlinedTextField(name, { name = it }, label = { Text("Название") })
            Text("Глубина контекста: " + depth)
            Slider(depth.toFloat(), { depth = it.toInt().coerceIn(1,20) }, valueRange = 1f..20f, steps = 18)
            OutlinedTextField(prompt, { if (it.length <= 1500) prompt = it }, label = { Text("Системный промпт") })
        } },
        confirmButton = { TextButton(enabled = !busy && name.isNotBlank(), onClick = { vm.updateChat(chat.id, name, depth, prompt) { editing = false } }) { Text("Сохранить") } },
        dismissButton = { TextButton(onClick = { editing = false }) { Text("Отмена") } }
    )
    if (deleting && chat != null) AlertDialog(
        onDismissRequest = { deleting = false }, title = { Text("Удалить чат?") },
        text = { Text("Переписка будет удалена с телефона.") },
        confirmButton = { TextButton(enabled = !busy, onClick = { vm.removeChat(chat.id) { deleting = false; opened = null } }) { Text("Удалить") } },
        dismissButton = { TextButton(onClick = { deleting = false }) { Text("Отмена") } }
    )
}

@Composable
private fun NotesScreen(notes: List<HelperNote>, operation: String?, vm: HelperViewModel) {
    var editorOpen by rememberSaveable { mutableStateOf(false) }
    var editingId by rememberSaveable { mutableStateOf<String?>(null) }
    var draftTitle by rememberSaveable { mutableStateOf("") }
    var draftBody by rememberSaveable { mutableStateOf("") }
    var viewingId by rememberSaveable { mutableStateOf<String?>(null) }
    var deletingId by rememberSaveable { mutableStateOf<String?>(null) }
    val clipboard = LocalClipboardManager.current
    val busy = operation != null

    fun edit(note: HelperNote?) {
        editingId = note?.id
        draftTitle = note?.title.orEmpty()
        draftBody = note?.body.orEmpty()
        viewingId = null
        editorOpen = true
    }

    LazyColumn(
        contentPadding = PaddingValues(22.dp, 14.dp, 22.dp, 24.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        item {
            Eyebrow("ЛИЧНОЕ ХРАНИЛИЩЕ")
            Text("Заметки.", style = MaterialTheme.typography.headlineLarge,
                modifier = Modifier.padding(top = 9.dp))
            Text("Заметки хранятся на телефоне. Чтобы открыть их на стике, включи связь и дважды коротко нажми M5.",
                color = Muted, fontSize = 13.sp, lineHeight = 20.sp,
                modifier = Modifier.padding(top = 12.dp))
        }
        item {
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Text("${notes.size} / ${NoteLimits.MAX_NOTES}", color = Muted,
                    modifier = Modifier.weight(1f), fontSize = 13.sp)
                Button(onClick = { edit(null) }, enabled = !busy && notes.size < NoteLimits.MAX_NOTES) {
                    Text("Новая заметка")
                }
            }
        }
        if (notes.isEmpty()) item {
            SurfaceCard {
                Text("Пока нет заметок", fontWeight = FontWeight.SemiBold)
                Text("Создай первую заметку, чтобы она появилась здесь и на подключённом стике.",
                    color = Muted, fontSize = 13.sp, lineHeight = 20.sp, modifier = Modifier.padding(top = 8.dp))
            }
        }
        items(notes, key = { it.id }) { note ->
            SurfaceCard {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(note.title, modifier = Modifier.weight(1f), fontSize = 17.sp,
                        fontWeight = FontWeight.SemiBold, maxLines = 2, overflow = TextOverflow.Ellipsis)
                    IconButton(onClick = { edit(note) }, enabled = !busy) {
                        Icon(Icons.Filled.Edit, "Изменить заметку", tint = Muted)
                    }
                    IconButton(onClick = { deletingId = note.id }, enabled = !busy) {
                        Icon(Icons.Rounded.DeleteOutline, "Удалить заметку", tint = Danger)
                    }
                }
                Text(SimpleDateFormat("dd.MM.yyyy HH:mm", Locale.getDefault()).format(Date(note.updatedAt)),
                    fontSize = 11.sp, color = Muted)
                Text(note.body.ifBlank { "Пустая заметка" }, fontSize = 13.sp, lineHeight = 19.sp,
                    color = Muted, maxLines = 3, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.padding(top = 9.dp))
                TextButton(onClick = { viewingId = note.id }) { Text("Открыть") }
            }
        }
    }

    val viewed = notes.firstOrNull { it.id == viewingId }
    if (viewed != null && !editorOpen) {
        AlertDialog(
            onDismissRequest = { viewingId = null },
            title = { Text(viewed.title) },
            text = {
                Column(Modifier.fillMaxWidth().verticalScroll(rememberScrollState())) {
                    if (viewed.body.isBlank()) Text("Пустая заметка", color = Muted)
                    else FormattedAnswer(viewed.body, compact = false)
                    TextButton(onClick = {
                        clipboard.setText(AnnotatedString(viewed.body))
                        vm.announce("Текст заметки скопирован")
                    }) { Text("Копировать текст") }
                }
            },
            confirmButton = {
                TextButton(onClick = { edit(viewed) }, enabled = !busy) { Text("Изменить") }
            },
            dismissButton = { TextButton(onClick = { viewingId = null }) { Text("Закрыть") } },
        )
    }

    if (editorOpen) {
        val cleanTitle = draftTitle.trim()
        val titleBytes = cleanTitle.toByteArray(Charsets.UTF_8).size
        val bodyBytes = draftBody.toByteArray(Charsets.UTF_8).size
        val titleTooLong = cleanTitle.length > NoteLimits.MAX_TITLE_CHARS || titleBytes > NoteLimits.MAX_TITLE_BYTES
        val bodyTooLong = bodyBytes > NoteLimits.MAX_BODY_BYTES
        val validation = runCatching { NoteLimits.check(cleanTitle, draftBody) }.exceptionOrNull()?.message
        AlertDialog(
            onDismissRequest = { if (!busy) editorOpen = false },
            title = { Text(if (editingId == null) "Новая заметка" else "Изменить заметку") },
            text = {
                Column(Modifier.fillMaxWidth().verticalScroll(rememberScrollState()),
                    verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    OutlinedTextField(
                        value = draftTitle, onValueChange = { draftTitle = it },
                        modifier = Modifier.fillMaxWidth(), singleLine = true,
                        label = { Text("Название") }, enabled = !busy, isError = titleTooLong,
                        supportingText = {
                            Text("${cleanTitle.length}/${NoteLimits.MAX_TITLE_CHARS} симв. · $titleBytes/${NoteLimits.MAX_TITLE_BYTES} Б")
                        },
                    )
                    OutlinedTextField(
                        value = draftBody, onValueChange = { draftBody = it },
                        modifier = Modifier.fillMaxWidth(), minLines = 5, maxLines = 10,
                        label = { Text("Текст") }, enabled = !busy, isError = bodyTooLong,
                        supportingText = { Text("$bodyBytes/${NoteLimits.MAX_BODY_BYTES} Б · Markdown / LaTeX") },
                    )
                    if (validation != null && (draftTitle.isNotEmpty() || bodyTooLong)) {
                        Text(validation, fontSize = 12.sp, color = Danger)
                    }
                }
            },
            confirmButton = {
                TextButton(
                    enabled = !busy && validation == null && (editingId != null || notes.size < NoteLimits.MAX_NOTES),
                    onClick = {
                        vm.saveNote(editingId, cleanTitle, draftBody) {
                            editorOpen = false
                            editingId = null
                            draftTitle = ""
                            draftBody = ""
                        }
                    },
                ) { Text("Сохранить") }
            },
            dismissButton = { TextButton(onClick = { editorOpen = false }, enabled = !busy) { Text("Отмена") } },
        )
    }

    val deleting = notes.firstOrNull { it.id == deletingId }
    if (deleting != null) {
        AlertDialog(
            onDismissRequest = { deletingId = null },
            title = { Text("Удалить заметку?") },
            text = { Text("«${deleting.title}» будет удалена с телефона без возможности восстановления.") },
            confirmButton = {
                TextButton(enabled = !busy, onClick = {
                    vm.deleteNote(deleting.id)
                    deletingId = null
                }) { Text("Удалить", color = Danger) }
            },
            dismissButton = { TextButton(onClick = { deletingId = null }) { Text("Отмена") } },
        )
    }
}


@Composable
private fun HistoryScreen(
    history: List<VoiceJob>,
    audio: List<RecordedAudio>,
    diagnostics: List<String>,
    vm: HelperViewModel,
    onSaveWav: (String) -> Unit,
    onExportLogs: () -> Unit,
) {
    val context = LocalContext.current
    val clipboard = LocalClipboardManager.current
    var confirm by remember { mutableStateOf(false) }
    var confirmAudio by remember { mutableStateOf(false) }
    var playingId by remember { mutableStateOf<String?>(null) }
    val player = remember { MediaPlayer() }
    DisposableEffect(player) {
        onDispose { runCatching { player.release() } }
    }
    fun play(id: String) {
        try {
            player.reset()
            player.setAudioAttributes(AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build())
            player.setDataSource(vm.diagnostics.file(id).absolutePath)
            player.prepare()
            player.setOnCompletionListener { playingId = null }
            player.start()
            playingId = id
        } catch (_: Exception) {
            playingId = null
            vm.announce("Не удалось воспроизвести WAV")
        }
    }
    LazyColumn(contentPadding = PaddingValues(22.dp, 14.dp, 22.dp, 24.dp), verticalArrangement = Arrangement.spacedBy(16.dp)) {
        item {
            Eyebrow("ЗВУК И ДИАГНОСТИКА")
            Text("Записи и логи.", style = MaterialTheme.typography.headlineLarge, modifier = Modifier.padding(top = 9.dp))
            Text("WAV сохраняются в памяти приложения автоматически после получения со стика. До 30 последних записей. Распознавание выполняется на телефоне. Диагностика не содержит сам звук, текст речи и API-ключи.",
                color = Muted, fontSize = 13.sp, lineHeight = 20.sp, modifier = Modifier.padding(top = 12.dp))
        }
        item {
            SurfaceCard {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Rounded.GraphicEq, null, tint = Lime)
                    Text("Сохранённые WAV · ${audio.size}", modifier = Modifier.weight(1f).padding(start = 11.dp), fontWeight = FontWeight.SemiBold)
                    if (audio.isNotEmpty()) TextButton(onClick = { confirmAudio = true }) { Text("Удалить все") }
                }
                if (audio.isEmpty()) Text("Здесь появятся записи, пришедшие со стика.", color = Muted, fontSize = 13.sp)
            }
        }
        items(audio, key = { "wav-${it.id}" }) { file ->
            SurfaceCard {
                Text(SimpleDateFormat("dd.MM.yyyy HH:mm:ss", Locale.ROOT).format(Date(file.timestamp)), color = Cream, fontWeight = FontWeight.Medium)
                Text("${"%.2f".format(Locale.ROOT, file.seconds)} с · ${file.bytes / 1024} КБ · WAV 16 кГц", color = Muted, fontSize = 12.sp)
                Row(horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    TextButton(onClick = {
                        if (playingId == file.id) { player.stop(); playingId = null } else play(file.id)
                    }) { Text(if (playingId == file.id) "Стоп" else "Слушать") }
                    TextButton(onClick = { onSaveWav(file.id) }) { Text("Сохранить") }
                    TextButton(onClick = {
                        if (playingId == file.id) { player.stop(); playingId = null }
                        vm.deleteAudio(file.id)
                    }) { Text("Удалить", color = Danger) }
                }
            }
        }
        item {
            SurfaceCard {
                Text("Журнал обработки", fontWeight = FontWeight.SemiBold, fontSize = 17.sp)
                Text("Этапы Bluetooth, приём WAV, проверка и загрузка Whisper, распознавание, запрос к ИИ и ошибки. По времени между записями можно определить зависший этап.",
                    color = Muted, fontSize = 12.sp, lineHeight = 18.sp)
                Row(horizontalArrangement = Arrangement.spacedBy(7.dp)) {
                    TextButton(onClick = onExportLogs) { Text("Экспорт .txt") }
                    TextButton(onClick = { clipboard.setText(AnnotatedString(vm.diagnostics.exportText())); vm.announce("Журнал скопирован") }) { Text("Копировать") }
                    TextButton(onClick = vm::clearDiagnostics) { Text("Очистить") }
                }
                if (diagnostics.isEmpty()) Text("Пока нет событий.", fontSize = 12.sp, color = Muted)
                else SelectionContainer {
                    Text(diagnostics.takeLast(65).asReversed().joinToString("\n"),
                        fontSize = 10.sp, lineHeight = 16.sp, color = Muted)
                }
            }
        }
        item {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("История ответов", fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
                if (history.isNotEmpty()) TextButton(onClick = { confirm = true }) { Text("Очистить тексты") }
            }
        }
        if (history.isEmpty()) item { Text("Текстов пока нет.", color = Muted, fontSize = 13.sp) }
        items(history, key = { it.id }) { JobCard(it) }
    }
    if (confirm) AlertDialog(onDismissRequest = { confirm = false }, title = { Text("Очистить историю?") },
        text = { Text("Тексты завершённых записей этого сеанса будут удалены. WAV и журнал останутся.") },
        confirmButton = { TextButton(onClick = { vm.clearHistory(); confirm = false }) { Text("Очистить") } },
        dismissButton = { TextButton(onClick = { confirm = false }) { Text("Отмена") } })
    if (confirmAudio) AlertDialog(onDismissRequest = { confirmAudio = false }, title = { Text("Удалить сохранённые WAV?") },
        text = { Text("Все сохранённые в приложении звуковые файлы будут удалены без возможности восстановления.") },
        confirmButton = { TextButton(onClick = { vm.clearAudio(); confirmAudio = false }) { Text("Удалить") } },
        dismissButton = { TextButton(onClick = { confirmAudio = false }) { Text("Отмена") } })
}

@Composable
private fun JobCard(job: VoiceJob, compact: Boolean = false) {
    val clipboard = LocalClipboardManager.current
    SurfaceCard {
        Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(SimpleDateFormat("HH:mm", Locale.ROOT).format(Date(job.createdAt)), color = Muted, fontSize = 12.sp)
                Spacer(Modifier.width(10.dp))
                MiniTag(job.status.label.uppercase(Locale.getDefault()), if (job.status == JobStatus.ERROR) Danger else Lime)
                Spacer(Modifier.weight(1f))
                if (job.transcript.isNotBlank() || job.answer.isNotBlank()) IconButton(
                    onClick = { clipboard.setText(AnnotatedString(listOf(job.transcript, job.answer).filter { it.isNotBlank() }.joinToString("\n\n"))) }, modifier = Modifier.size(32.dp)
                ) { Icon(Icons.Rounded.ContentCopy, "Скопировать", tint = Muted, modifier = Modifier.size(17.dp)) }
            }
            if (job.transcript.isNotBlank()) {
                Eyebrow("ТЫ СКАЗАЛ")
                SelectionContainer { Text(job.transcript, fontSize = 14.sp, lineHeight = 21.sp, maxLines = if (compact) 3 else Int.MAX_VALUE, overflow = TextOverflow.Ellipsis) }
            }
            if (job.answer.isNotBlank()) {
                HorizontalDivider(color = Outline)
                Eyebrow("ОТВЕТ")
                FormattedAnswer(job.answer, compact)
            }
            if (job.error.isNotBlank()) Text(job.error, color = Danger, fontSize = 13.sp, lineHeight = 20.sp)
            if (job.recognitionSource.isNotBlank()) Text(job.recognitionSource, color = Muted, fontSize = 11.sp)
            if (job.warning.isNotBlank()) Text(job.warning, color = Warm, fontSize = 12.sp, lineHeight = 18.sp)
            if (!job.status.finished) LinearProgressIndicator(Modifier.fillMaxWidth(), color = Lime, trackColor = Raised)
        }
    }
}

/**
 * Render AI responses as offline native Markdown (including mathematical notation).
 * Rich text lives in a TextView so tables and inline math can use their drawable spans.
 * Keep raw response available in the existing copy action.
 */
@Composable
private fun FormattedAnswer(markdown: String, compact: Boolean) {
    val context = LocalContext.current
    val markwon = remember(context) {
        Markwon.builder(context)
            .usePlugin(MarkwonInlineParserPlugin.create())
            .usePlugin(JLatexMathPlugin.create(14f * context.resources.displayMetrics.scaledDensity,
                JLatexMathPlugin.BuilderConfigure { builder ->
                    builder.inlinesEnabled(true)
                    builder.theme().textColor(android.graphics.Color.rgb(198, 245, 123))
                }))
            .usePlugin(TablePlugin.create(context))
            .usePlugin(TaskListPlugin.create(context))
            .usePlugin(StrikethroughPlugin.create())
            .usePlugin(LinkifyPlugin.create())
            .build()
    }
    val rendered = remember(markdown) { AnswerMarkdown.normalize(markdown) }
    AndroidView(
        modifier = Modifier.fillMaxWidth(),
        factory = { activity ->
            TextView(activity).apply {
                setTextColor(android.graphics.Color.rgb(198, 245, 123))
                setTextSize(android.util.TypedValue.COMPLEX_UNIT_SP, 14f)
                setLineSpacing(3f * resources.displayMetrics.density, 1.12f)
                setTextIsSelectable(true)
                setPadding(0, 3, 0, 3)
                typeface = Typeface.DEFAULT
                maxLines = if (compact) 5 else Int.MAX_VALUE
                ellipsize = if (compact) android.text.TextUtils.TruncateAt.END else null
            }
        },
        update = { tv ->
            tv.maxLines = if (compact) 5 else Int.MAX_VALUE
            markwon.setMarkdown(tv, rendered)
        }
    )
}

@Composable
private fun Input(label: String, value: String, change: (String) -> Unit, placeholder: String = "", secret: Boolean = false, keyboard: KeyboardType = KeyboardType.Text) {
    var visible by remember { mutableStateOf(false) }
    OutlinedTextField(
        value = value, onValueChange = change, label = { Text(label, fontSize = 12.sp) }, placeholder = { Text(placeholder, fontSize = 12.sp) },
        modifier = Modifier.fillMaxWidth(), singleLine = true, shape = RoundedCornerShape(14.dp),
        keyboardOptions = KeyboardOptions(keyboardType = if (secret) KeyboardType.Password else keyboard, autoCorrectEnabled = false),
        visualTransformation = if (secret && !visible) PasswordVisualTransformation() else VisualTransformation.None,
        trailingIcon = if (secret) ({ IconButton(onClick = { visible = !visible }) {
            Icon(if (visible) Icons.Rounded.VisibilityOff else Icons.Rounded.Visibility, if (visible) "Скрыть" else "Показать", modifier = Modifier.size(19.dp), tint = Muted)
        } }) else null,
        colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = Lime, unfocusedBorderColor = Outline, focusedLabelColor = Lime, unfocusedLabelColor = Muted),
    )
}

@Composable
private fun SurfaceCard(content: @Composable ColumnScope.() -> Unit) {
    Surface(shape = RoundedCornerShape(24.dp), color = Panel, border = BorderStroke(1.dp, Outline), modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(19.dp), content = content)
    }
}

@Composable
private fun ToggleRow(title: String, subtitle: String, checked: Boolean, change: (Boolean) -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f).padding(end = 12.dp)) {
            Text(title, fontWeight = FontWeight.SemiBold, fontSize = 15.sp)
            Text(subtitle, color = Muted, fontSize = 12.sp, lineHeight = 17.sp, modifier = Modifier.padding(top = 5.dp))
        }
        Switch(checked = checked, onCheckedChange = change, colors = SwitchDefaults.colors(checkedThumbColor = Ink, checkedTrackColor = Lime))
    }
}

@Composable
private fun SetupStep(number: String, title: String, text: String) {
    Row {
        Text(number, color = Lime, fontSize = 12.sp, fontWeight = FontWeight.Bold, modifier = Modifier.padding(top = 2.dp, end = 13.dp))
        Column {
            Text(title, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
            Text(text, color = Muted, fontSize = 12.sp, lineHeight = 18.sp, modifier = Modifier.padding(top = 5.dp))
        }
    }
}

@Composable
private fun MetricCard(label: String, value: String, icon: ImageVector, modifier: Modifier, click: (() -> Unit)? = null) {
    Column(modifier.clip(RoundedCornerShape(22.dp)).background(Panel).then(if (click != null) Modifier.clickable(onClick = click) else Modifier).padding(17.dp)) {
        Icon(icon, null, tint = Lime, modifier = Modifier.size(21.dp))
        Text(label, color = Muted, fontSize = 9.sp, letterSpacing = 0.6.sp, modifier = Modifier.padding(top = 14.dp))
        Text(value, fontSize = 14.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(top = 6.dp))
    }
}

@Composable
private fun NoticeCard(text: String, icon: ImageVector, color: Color) {
    Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(20.dp)).background(color.copy(alpha = 0.065f)).padding(17.dp)) {
        Icon(icon, null, tint = color, modifier = Modifier.size(20.dp))
        Text(text, color = Muted, fontSize = 12.sp, lineHeight = 18.sp, modifier = Modifier.padding(start = 12.dp))
    }
}

@Composable
private fun Eyebrow(text: String) { Text(text, fontSize = 10.sp, color = Muted, fontWeight = FontWeight.Medium, letterSpacing = 1.2.sp) }

@Composable
private fun MiniTag(text: String, color: Color = Muted) {
    Text(text, color = color, fontSize = 9.sp, letterSpacing = 0.4.sp, fontWeight = FontWeight.Medium,
        modifier = Modifier.clip(RoundedCornerShape(7.dp)).background(color.copy(alpha = 0.09f)).padding(horizontal = 8.dp, vertical = 5.dp))
}

@Composable
private fun StatusPill(text: String, connected: Boolean) {
    Row(Modifier.clip(CircleShape).background(Color.Black.copy(alpha = 0.16f)).padding(horizontal = 10.dp, vertical = 7.dp), verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(5.dp).clip(CircleShape).background(if (connected) Lime else Muted))
        Text(text, color = if (connected) Lime else Muted, fontSize = 9.sp, letterSpacing = 0.8.sp, modifier = Modifier.padding(start = 6.dp))
    }
}

@Composable
private fun Waveform(active: Boolean, modifier: Modifier = Modifier) {
    val transition = rememberInfiniteTransition(label = "processing")
    val phase by transition.animateFloat(0f, (2 * PI).toFloat(), infiniteRepeatable(tween(1900, easing = LinearEasing), RepeatMode.Restart), label = "wave")
    Canvas(modifier) {
        val count = 39
        val gap = size.width / (count + 1)
        for (i in 0 until count) {
            val envelope = sin(PI * (i + 1) / (count + 1)).toFloat()
            val motion = if (active) abs(sin(phase + i * 0.76f)) else abs(sin(i * 0.84f))
            val height = 5.dp.toPx() + envelope * (0.25f + motion * 0.75f) * size.height * if (active) 0.86f else 0.52f
            val x = gap * (i + 1)
            drawLine(Lime.copy(alpha = 0.3f + envelope * 0.7f), Offset(x, (size.height - height) / 2), Offset(x, (size.height + height) / 2), strokeWidth = 3.dp.toPx(), cap = StrokeCap.Round)
        }
    }
}

private fun openSettings(context: android.content.Context, action: String, vm: HelperViewModel) {
    try { context.startActivity(Intent(action).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
    catch (_: ActivityNotFoundException) {
        try { context.startActivity(Intent(Settings.ACTION_WIRELESS_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
        catch (_: Exception) { vm.announce("Открой настройки Wi-Fi и точки доступа вручную") }
    }
}
