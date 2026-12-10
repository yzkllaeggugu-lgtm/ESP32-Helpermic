package io.helpermic.companion.audiolab

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import io.helpermic.companion.asr.ModelRepository
import java.util.Locale

private val Background = Color(0xFF0C1118)
private val Panel = Color(0xFF151D27)
private val Accent = Color(0xFF80E4CA)
private val Muted = Color(0xFFA4B2C4)
private val Orange = Color(0xFFFFB88A)

class AudioLabActivity : ComponentActivity() {
    private val model: AudioLabModel by viewModels()
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            MaterialTheme(colorScheme = darkColorScheme(primary = Accent, onPrimary = Background,
                background = Background, surface = Panel, onSurface = Color.White, onBackground = Color.White,
                surfaceVariant = Color(0xFF212D3A), onSurfaceVariant = Muted)) {
                LabScreen(model)
            }
        }
    }
    override fun onStop() { model.stopPlayback(); super.onStop() }
}

private fun number(value: Float, digits: Int = 1): String =
    String.format(Locale.US, "%." + digits + "f", value)

@Composable
private fun LabScreen(vm: AudioLabModel) {
    val progress by vm.progress.collectAsState()
    val open = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { it?.let(vm::load) }
    val import = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { it?.let(vm::importModel) }
    var exportEnhanced by rememberSaveable { mutableStateOf(true) }
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("audio/wav")) { uri ->
        if (uri != null) vm.save(uri, exportEnhanced)
    }
    val clipboard = LocalClipboardManager.current
    val controls = vm.controls
    val changed = vm.applied != controls
    Surface(color = Background, modifier = Modifier.fillMaxSize()) {
        Column(Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding().imePadding()
            .verticalScroll(rememberScrollState()).padding(16.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
            Text("AUDIO LAB", color = Accent, fontSize = 12.sp, fontWeight = FontWeight.Bold)
            Text("Лаборатория звука", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold)
            Text("PCM WAV · 16 кГц · моно · 16 бит · до 30 секунд", color = Muted, fontSize = 12.sp)
            Button(onClick = { open.launch(arrayOf("audio/*", "application/octet-stream", "*/*")) },
                enabled = !vm.busy, modifier = Modifier.fillMaxWidth()) { Text("Открыть WAV") }
            if (vm.busy) LinearProgressIndicator(Modifier.fillMaxWidth())
            Text(progress, color = Muted, fontSize = 12.sp)
            if (vm.error.isNotEmpty()) Text(vm.error, color = MaterialTheme.colorScheme.error)
            if (vm.busy || vm.playing.isNotEmpty()) OutlinedButton(onClick = { vm.cancel() }) { Text("Остановить") }
            vm.original?.let { result ->
                Section("Исходный сигнал") {
                    StatsAndWave(result, Orange)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedButton(onClick = { vm.play(false) }, enabled = !vm.busy) { Text(if (vm.playing == "До") "Стоп" else "Слушать до") }
                        TextButton(onClick = { exportEnhanced = false; save.launch("audio-original.wav") }, enabled = !vm.busy) { Text("Сохранить") }
                    }
                }
            }
            Section("Обработка") {
                Text("Настройки применяются к копии, оригинал не меняется.", color = Muted, fontSize = 12.sp)
                ControlSlider("Ручное усиление", controls.gainDb, -24f..36f, "дБ", !vm.busy) { vm.controls = controls.copy(gainDb = it) }
                Toggle("AGC · автоматическое усиление", controls.agc, !vm.busy) { vm.controls = controls.copy(agc = it) }
                if (controls.agc) {
                    ControlSlider("Целевой RMS", controls.targetDb, -36f..-12f, "дБFS", !vm.busy) { vm.controls = controls.copy(targetDb = it) }
                    ControlSlider("Макс. усиление AGC", controls.maxBoostDb, 0f..36f, "дБ", !vm.busy) { vm.controls = controls.copy(maxBoostDb = it) }
                }
                Toggle("Фильтр низких частот (80 Гц)", controls.highPass, !vm.busy) { vm.controls = controls.copy(highPass = it) }
                Toggle("Удаление одиночных цифровых щелчков", controls.deClick, !vm.busy) { vm.controls = controls.copy(deClick = it) }
                Toggle("Шумовой порог · мягкое ослабление", controls.noiseGate, !vm.busy) { vm.controls = controls.copy(noiseGate = it) }
                if (controls.noiseGate) ControlSlider("Порог шума", controls.gateDb, -80f..-35f, "дБFS", !vm.busy) { vm.controls = controls.copy(gateDb = it) }
                ControlSlider("Лимитер пиков", controls.ceilingDb, -12f..-0.1f, "дБFS", !vm.busy) { vm.controls = controls.copy(ceilingDb = it) }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(onClick = vm::apply, enabled = !vm.busy && vm.original != null) { Text("Обработать") }
                    TextButton(onClick = { vm.controls = AudioControls() }, enabled = !vm.busy) { Text("Сброс") }
                }
            }
            vm.processed?.let { result ->
                Section("Обработанный сигнал") {
                    if (changed) Text("Настройки изменились. Нажми «Обработать».", color = Orange)
                    StatsAndWave(result, Accent)
                    vm.original?.let { a -> Text("Изменение RMS: " + number(result.stats.rmsDb - a.stats.rmsDb) + " дБ", color = Accent, fontWeight = FontWeight.Bold) }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedButton(onClick = { vm.play(true) }, enabled = !vm.busy && !changed) { Text(if (vm.playing == "После") "Стоп" else "Слушать после") }
                        TextButton(onClick = { exportEnhanced = true; save.launch("audio-processed.wav") }, enabled = !vm.busy && !changed) { Text("Сохранить") }
                    }
                }
            }
            Section("Распознавание текста") {
                Engine.entries.forEach { engine ->
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        RadioButton(selected = vm.engine == engine, onClick = { vm.engine = engine }, enabled = !vm.busy)
                        Text(engine.label)
                    }
                }
                when (vm.engine) {
                    Engine.WHISPER -> {
                        ModelRepository.catalog.forEach { spec ->
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                RadioButton(selected = vm.modelId == spec.id, onClick = { vm.modelId = spec.id }, enabled = !vm.busy)
                                Column(Modifier.weight(1f)) {
                                    Text(spec.title + if (vm.installed(spec.id)) " ✓" else "")
                                    Text(spec.description, color = Muted, fontSize = 11.sp)
                                }
                            }
                        }
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            OutlinedButton(onClick = vm::download, enabled = !vm.busy && !vm.installed(vm.modelId)) { Text("Скачать") }
                            TextButton(onClick = { import.launch(arrayOf("application/octet-stream", "*/*")) }, enabled = !vm.busy) { Text("Импорт") }
                        }
                        Text("Модель скачивается один раз. Далее работает без интернета.", color = Muted, fontSize = 12.sp)
                    }
                    Engine.ANDROID -> Text("Android 13+. Поддержка внешнего PCM зависит от системного распознавателя.", color = Muted)
                    Engine.API -> {
                        OutlinedTextField(vm.apiUrl, { vm.apiUrl = it }, label = { Text("Base URL /v1") }, enabled = !vm.busy, modifier = Modifier.fillMaxWidth(), singleLine = true)
                        OutlinedTextField(vm.apiModel, { vm.apiModel = it }, label = { Text("STT Model") }, enabled = !vm.busy, modifier = Modifier.fillMaxWidth(), singleLine = true)
                        OutlinedTextField(vm.apiKey, { vm.apiKey = it }, label = { Text("API Key") }, enabled = !vm.busy, modifier = Modifier.fillMaxWidth(), visualTransformation = PasswordVisualTransformation(), singleLine = true)
                        Text("При выборе API запись будет отправлена на указанный сервер. Ключ не сохраняется на диск.", color = Orange, fontSize = 12.sp)
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    OutlinedButton(onClick = { vm.transcribe(true, false) }, enabled = !vm.busy && vm.original != null, modifier = Modifier.weight(1f)) { Text("До") }
                    OutlinedButton(onClick = { vm.transcribe(false, true) }, enabled = !vm.busy && vm.processed != null && !changed, modifier = Modifier.weight(1f)) { Text("После") }
                }
                Button(onClick = { vm.transcribe(true, true) }, enabled = !vm.busy && vm.processed != null && !changed, modifier = Modifier.fillMaxWidth()) { Text("Распознать обе записи") }
            }
            if (vm.rawText.isNotEmpty()) Section("Текст до · " + vm.rawEngine) {
                SelectionContainer { Text(vm.rawText) }
                TextButton(onClick = { clipboard.setText(AnnotatedString(vm.rawText)) }) { Text("Копировать") }
            }
            if (vm.processedText.isNotEmpty()) Section("Текст после · " + vm.processedEngine) {
                SelectionContainer { Text(vm.processedText) }
                TextButton(onClick = { clipboard.setText(AnnotatedString(vm.processedText)) }) { Text("Копировать") }
            }
            Text("Audio Lab 0.1.0 • локальная обработка • результаты распознавания не оценивают точность без эталонного текста.", color = Muted, fontSize = 11.sp)
        }
    }
}

@Composable
private fun Section(title: String, content: @Composable ColumnScope.() -> Unit) {
    Column(Modifier.fillMaxWidth().background(Panel, RoundedCornerShape(16.dp)).padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Text(title, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
        content()
    }
}

@Composable
private fun StatsAndWave(result: AudioResult, color: Color) {
    val s = result.stats
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
        Column { Text("RMS", color = Muted, fontSize = 11.sp); Text(number(s.rmsDb) + " дБFS", color = color, fontSize = 20.sp) }
        Column { Text("Пик", color = Muted, fontSize = 11.sp); Text(number(s.peakDb) + " дБFS", color = color, fontSize = 20.sp) }
    }
    Canvas(Modifier.fillMaxWidth().height(104.dp).background(Background, RoundedCornerShape(8.dp))) {
        val mid = size.height / 2
        drawLine(Muted.copy(alpha = 0.35f), Offset(0f, mid), Offset(size.width, mid))
        result.wave.forEachIndexed { index, bar ->
            val x = (index + 0.5f) * size.width / result.wave.size
            drawLine(color, Offset(x, mid - bar.high * mid), Offset(x, mid - bar.low * mid),
                strokeWidth = (size.width / result.wave.size * 0.75f).coerceAtLeast(1f))
        }
    }
    Text(number(s.seconds, 2) + " с · пиковых отсчётов: " + s.clipped + " · DC: " + number(s.dc, 5), fontSize = 12.sp, color = Muted)
    Text("Отсчёты тише −50 дБFS: " + number(s.quietPercent) + "%", fontSize = 12.sp, color = Muted)
}

@Composable
private fun ControlSlider(title: String, value: Float, range: ClosedFloatingPointRange<Float>, units: String, enabled: Boolean, onChange: (Float) -> Unit) {
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
        Text(title, modifier = Modifier.weight(1f), fontSize = 13.sp)
        Text(number(value) + " " + units, color = Accent, fontSize = 13.sp)
    }
    Slider(value = value, onValueChange = onChange, valueRange = range, enabled = enabled)
}

@Composable
private fun Toggle(title: String, value: Boolean, enabled: Boolean, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(title, modifier = Modifier.weight(1f), fontSize = 13.sp)
        Switch(checked = value, onCheckedChange = onChange, enabled = enabled)
    }
}
