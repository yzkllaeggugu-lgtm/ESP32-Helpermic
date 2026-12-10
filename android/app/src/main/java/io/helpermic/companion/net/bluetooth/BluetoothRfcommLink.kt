package io.helpermic.companion.net.bluetooth

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothSocket
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import io.helpermic.companion.data.BondedStick
import io.helpermic.companion.data.StickInfo
import io.helpermic.companion.net.BridgeHttpServer
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withTimeout
import kotlinx.coroutines.withTimeoutOrNull
import java.io.IOException
import java.io.EOFException
import java.io.PushbackInputStream
import java.util.UUID
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference
import kotlin.coroutines.resume
import kotlin.coroutines.resumeWithException

/** Local RFCOMM transport; never creates, binds or reroutes an IP socket. */
internal class BluetoothRfcommLink(
    context: Context,
    private val address: String,
    private val token: String,
    private val scope: CoroutineScope,
    private val handler: (BridgeHttpServer.Request) -> BridgeHttpServer.Response,
    private val onState: (connected: Boolean, message: String, error: String?) -> Unit,
    private val onAuthenticated: suspend (StickInfo) -> Unit,
) : AutoCloseable {
    private val app = context.applicationContext
    private val closed = AtomicBoolean(false)
    private val activeSocket = AtomicReference<BluetoothSocket?>(null)
    private val executor = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "helpermic-bluetooth").apply { isDaemon = true }
    }
    private var worker: Job? = null

    @Synchronized fun start() {
        check(worker == null && !closed.get())
        worker = scope.launch {
            while (isActive && !closed.get()) {
                onState(false, "Подключаю Bluetooth…", null)
                try {
                    connectAndServe()
                } catch (_: TimeoutCancellationException) {
                    if (!isActive || closed.get()) break
                    onState(false, "Повтор Bluetooth через 10 секунд", "Стик не ответил вовремя. Проверь питание и Bluetooth.")
                } catch (cancelled: CancellationException) {
                    throw cancelled
                } catch (error: Exception) {
                    if (!isActive || closed.get()) break
                    onState(false, "Повтор Bluetooth через 10 секунд", error.message?.take(350) ?: "Bluetooth-соединение прервано")
                }
                delay(RECONNECT_MS)
            }
        }
    }

    @SuppressLint("MissingPermission") // Every adapter/device access below follows the explicit permission check.
    private suspend fun connectAndServe() {
        requirePermission(app)
        val adapter = adapter(app)
        check(adapter.isEnabled) { "Включи Bluetooth в настройках телефона" }
        require(BluetoothAdapter.checkBluetoothAddress(address)) { "Выбери стик из сопряжённых Bluetooth-устройств" }
        val device = adapter.getRemoteDevice(address)
        check(device.bondState == BluetoothDevice.BOND_BONDED) {
            "Сначала выполни сопряжение HelperMic в системных настройках Bluetooth"
        }
        // Secure RFCOMM requires the existing authenticated Bluetooth bond.
        // Do not call cancelDiscovery(): on Android 12+ it would require unrelated SCAN permission.
        val socket = device.createRfcommSocketToServiceRecord(SERVICE_UUID)
        activeSocket.set(socket)
        try {
            if (closed.get()) throw CancellationException("Связь остановлена")
            withTimeout(CONNECT_MS) { io(socket) { socket.connect() } }
            val session = BluetoothPhoneSession(token, address)
            val info = withTimeout(HANDSHAKE_MS) {
                io(socket) {
                    BluetoothFrameCodec.write(socket.outputStream, session.hello())
                    session.acceptHelloAck(BluetoothFrameCodec.read(socket.inputStream, session::validateHelloAckHeader))
                }
            }
            onAuthenticated(info)
            onState(true, "Стик подключён по Bluetooth", null)
            val input = PushbackInputStream(socket.inputStream, 1)
            while (currentCoroutineContext().isActive && !closed.get()) {
                // Waiting for a NEW request is not a partial frame. Give an
                // idle stick time to sleep its screen and browse local menus.
                // Preserve the first byte for the existing length-prefix decoder.
                val started = withTimeoutOrNull(IDLE_MS) {
                    io(socket) {
                        val first = input.read()
                        if (first < 0) throw EOFException("Стик закрыл Bluetooth-соединение")
                        input.unread(first)
                        true
                    }
                }
                if (started != true) throw IOException("Нет Bluetooth-запросов 5 минут")
                val completed = withTimeoutOrNull(FRAME_MS) {
                    io(socket) {
                        val request = BluetoothFrameCodec.read(input, session::validateRequestHeader)
                        val response = session.handle(request, handler)
                        BluetoothFrameCodec.write(socket.outputStream, response)
                        true
                    }
                }
                if (completed != true) throw IOException("Истёк тайм-аут передачи Bluetooth-кадра")
            }
        } finally {
            activeSocket.compareAndSet(socket, null)
            runCatching { socket.close() }
        }
    }

    /** Closing BluetoothSocket interrupts both connect() and stream reads/writes. */
    private suspend fun <T> io(socket: BluetoothSocket, block: () -> T): T = suspendCancellableCoroutine { continuation ->
        continuation.invokeOnCancellation { runCatching { socket.close() } }
        try {
            executor.execute {
                if (!continuation.isActive) return@execute
                try {
                    val result = block()
                    if (continuation.isActive) continuation.resume(result)
                } catch (error: Exception) {
                    if (continuation.isActive) continuation.resumeWithException(error)
                }
            }
        } catch (_: RejectedExecutionException) {
            if (continuation.isActive) continuation.resumeWithException(IOException("Bluetooth-связь остановлена"))
        }
    }

    @Synchronized override fun close() {
        if (!closed.compareAndSet(false, true)) return
        // Close before cancellation/shutdown so a native blocked connect/read cannot hold the worker.
        runCatching { activeSocket.getAndSet(null)?.close() }
        worker?.cancel()
        executor.shutdownNow()
    }

    companion object {
        val SERVICE_UUID: UUID = UUID.fromString("00001101-0000-1000-8000-00805f9b34fb")
        const val RECONNECT_MS = 10_000L
        private const val CONNECT_MS = 25_000L
        private const val HANDSHAKE_MS = 30_000L
        private const val IDLE_MS = 300_000L
        private const val FRAME_MS = 90_000L

        fun hasPermission(context: Context): Boolean = Build.VERSION.SDK_INT < 31 ||
            context.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED

        private fun requirePermission(context: Context) {
            check(hasPermission(context)) { "Разреши HelperMic доступ к Bluetooth-устройствам" }
        }

        private fun adapter(context: Context): BluetoothAdapter = context.getSystemService(BluetoothManager::class.java)?.adapter
            ?: throw IllegalStateException("На этом телефоне Bluetooth недоступен")

        @SuppressLint("MissingPermission") // Runtime CONNECT checked before all protected properties.
        fun bondedDevices(context: Context): List<BondedStick> {
            requirePermission(context)
            val adapter = adapter(context)
            check(adapter.isEnabled) { "Включи Bluetooth в настройках телефона" }
            return adapter.bondedDevices.map { BondedStick(it.name?.takeIf(String::isNotBlank) ?: "Bluetooth-устройство", it.address) }
                .sortedWith(compareByDescending<BondedStick> { it.name.startsWith("HelperMic", ignoreCase = true) }.thenBy { it.name })
        }
    }
}
