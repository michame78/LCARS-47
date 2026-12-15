package cz.lcars47.communicator

import android.annotation.SuppressLint
import android.bluetooth.*
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import android.os.SystemClock
import java.util.UUID

/**
 * BLE central: scan for LCARS47 service, request MTU 185, need MTU >= 47, write 44 bytes with response, then read the same
 * characteristic (~300 ms later, max 3 more reads inside 3 s on stale data) for the device reply. One GATT op at a time.
 * A failing/unsupported read (old firmware, cached GATT without READ) is a safe fallback; the command is never re-sent. Main thread only.
 */
@SuppressLint("MissingPermission")
class BleLink(private val ctx: Context, private val listener: Listener) {
    enum class State { STOPPED, BT_OFF, SCANNING, CONNECTING, READY, MTU_LOW, FAILED }
    interface Listener {
        fun onBleState(state: State); fun onBleWrite(ok: Boolean)
        /** Raw bytes of one reply read. Return true if they are a valid reply to the last write (stops polling). */
        fun onBleReply(value: ByteArray?): Boolean = false
        /** Exactly once per acknowledged write, after the link is idle again. */
        fun onBleReplyDone(outcome: ReplyOutcome) {}
    }
    private enum class Op { IDLE, WRITING, WAIT_READ, READING }

    private val svcUuid = UUID.fromString(Lcars.SERVICE_UUID)
    private val chUuid = UUID.fromString(Lcars.CHAR_UUID)
    private val handler = Handler(Looper.getMainLooper())
    private var running = false
    private var gatt: BluetoothGatt? = null
    private var ch: BluetoothGattCharacteristic? = null
    private var op = Op.IDLE
    private var poller: ReplyPoller? = null
    private var legacyFw = false   // read unsupported on this connection: skip reads until reconnect
    val isBusy: Boolean get() = op != Op.IDLE
    private var backoff = 2000L
    private var mtu = 23
    @Volatile var isReady = false; private set
    private var scanning = false

    private val retry = Runnable { scan() }
    private val scanTimeout = Runnable { stopScan(); scheduleRetry(State.FAILED) }
    private val connectWatchdog = Runnable { teardown(); scheduleRetry(State.FAILED) }
    private val writeTimeout = Runnable { if (op != Op.WRITING) return@Runnable; op = Op.IDLE; listener.onBleWrite(false); teardown(); scheduleRetry(State.FAILED) }
    private val readStart = Runnable { startRead() }
    private val readTimeout = Runnable {
        if (op != Op.READING) return@Runnable
        finish(ReplyOutcome.NO_REPLY); teardown(); scheduleRetry(State.FAILED) // unknown stack state: drop connection so late callbacks are ignored
    }

    private fun finish(o: ReplyOutcome) {
        handler.removeCallbacks(readStart); handler.removeCallbacks(readTimeout)
        op = Op.IDLE; poller = null
        listener.onBleReplyDone(o)
    }

    @Suppress("DEPRECATION")
    private fun startRead() {
        val g = gatt; val c = ch
        if (op != Op.WAIT_READ || g == null || c == null) return
        val ok = try { g.readCharacteristic(c) } catch (e: Exception) { false }
        if (!ok) { legacyFw = true; finish(ReplyOutcome.UNSUPPORTED); return }
        op = Op.READING
        handler.removeCallbacks(readTimeout)
        handler.postDelayed(readTimeout, poller?.readTimeoutMs(SystemClock.elapsedRealtime()) ?: ReplyPoller.MAX_READ_TIMEOUT_MS)
    }

    private fun onRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray?, status: Int) {
        if (g !== gatt || op != Op.READING || c.uuid != chUuid) return // stale / unrelated callback
        handler.removeCallbacks(readTimeout)
        if (status != BluetoothGatt.GATT_SUCCESS) { legacyFw = true; finish(ReplyOutcome.UNSUPPORTED); return }
        if (listener.onBleReply(value)) { finish(ReplyOutcome.CONFIRMED); return }
        val next = poller?.onStale(SystemClock.elapsedRealtime())
        if (next == null) { finish(ReplyOutcome.NO_REPLY); return }
        op = Op.WAIT_READ; handler.postDelayed(readStart, next)
    }

    private fun set(s: State) = listener.onBleState(s)

    fun start() { if (running) return; running = true; backoff = 2000L; scan() }
    fun stop() {
        running = false
        for (r in listOf(retry, scanTimeout, connectWatchdog, writeTimeout, readStart, readTimeout)) handler.removeCallbacks(r)
        stopScan(); teardown(); set(State.STOPPED)
    }

    private fun scheduleRetry(s: State) {
        if (!running) return
        set(s); handler.removeCallbacks(retry); handler.postDelayed(retry, backoff); backoff = minOf(backoff * 2, 30_000L)
    }

    private val scanCb = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            if (gatt != null || !running) return
            stopScan(); connect(result.device)
        }
        override fun onScanFailed(errorCode: Int) { scanning = false; handler.removeCallbacks(scanTimeout); scheduleRetry(State.FAILED) }
    }

    private fun scan() {
        if (!running || gatt != null) return
        val adapter = (ctx.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager)?.adapter
        if (adapter == null || !adapter.isEnabled) { scheduleRetry(State.BT_OFF); return }
        val scanner = adapter.bluetoothLeScanner
        if (scanner == null) { scheduleRetry(State.BT_OFF); return }
        val filters = listOf(
            ScanFilter.Builder().setServiceUuid(ParcelUuid(svcUuid)).build(),
            ScanFilter.Builder().setDeviceName(Lcars.DEVICE_NAME).build())
        try {
            scanner.startScan(filters, ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_BALANCED).build(), scanCb)
            scanning = true; set(State.SCANNING)
            handler.removeCallbacks(scanTimeout); handler.postDelayed(scanTimeout, 30_000L)
        } catch (e: SecurityException) { scheduleRetry(State.FAILED) }
    }

    private fun stopScan() {
        handler.removeCallbacks(scanTimeout)
        if (!scanning) return
        scanning = false
        try { (ctx.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager)?.adapter?.bluetoothLeScanner?.stopScan(scanCb) } catch (_: Exception) {}
    }

    private fun connect(dev: BluetoothDevice) {
        set(State.CONNECTING); mtu = 23; legacyFw = false
        gatt = dev.connectGatt(ctx, false, gattCb, BluetoothDevice.TRANSPORT_LE)
        handler.removeCallbacks(connectWatchdog); handler.postDelayed(connectWatchdog, 20_000L)
    }

    private fun teardown() {
        isReady = false; op = Op.IDLE; poller = null; legacyFw = false; ch = null
        handler.removeCallbacks(connectWatchdog); handler.removeCallbacks(writeTimeout)
        handler.removeCallbacks(readStart); handler.removeCallbacks(readTimeout)
        val g = gatt; gatt = null
        if (g != null) { try { g.disconnect() } catch (_: Exception) {}; try { g.close() } catch (_: Exception) {} }
    }

    private val gattCb = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            handler.post {
                if (g !== gatt) { try { g.close() } catch (_: Exception) {}; return@post }
                if (status == BluetoothGatt.GATT_SUCCESS && newState == BluetoothProfile.STATE_CONNECTED) {
                    if (!g.requestMtu(Lcars.REQUEST_MTU)) { teardown(); scheduleRetry(State.FAILED) }
                } else { teardown(); scheduleRetry(State.FAILED) }
            }
        }
        override fun onMtuChanged(g: BluetoothGatt, newMtu: Int, status: Int) {
            handler.post {
                if (g !== gatt) return@post
                if (status == BluetoothGatt.GATT_SUCCESS) mtu = newMtu
                if (mtu < Lcars.MIN_MTU) { teardown(); scheduleRetry(State.MTU_LOW) }
                else if (!g.discoverServices()) { teardown(); scheduleRetry(State.FAILED) }
            }
        }
        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            handler.post {
                if (g !== gatt) return@post
                val c = if (status == BluetoothGatt.GATT_SUCCESS) g.getService(svcUuid)?.getCharacteristic(chUuid) else null
                if (c == null || (c.properties and BluetoothGattCharacteristic.PROPERTY_WRITE) == 0) { teardown(); scheduleRetry(State.FAILED); return@post }
                ch = c; isReady = true; backoff = 2000L
                handler.removeCallbacks(connectWatchdog); set(State.READY)
            }
        }
        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            handler.post {
                if (g !== gatt) return@post
                if (op != Op.WRITING) return@post
                handler.removeCallbacks(writeTimeout)
                val ok = status == BluetoothGatt.GATT_SUCCESS
                if (!ok) { op = Op.IDLE; listener.onBleWrite(false); teardown(); scheduleRetry(State.FAILED); return@post }
                if (legacyFw) { op = Op.IDLE; listener.onBleWrite(true); listener.onBleReplyDone(ReplyOutcome.UNSUPPORTED); return@post }
                val now = SystemClock.elapsedRealtime()
                op = Op.WAIT_READ; poller = ReplyPoller(now)
                listener.onBleWrite(true)
                handler.removeCallbacks(readStart); handler.postDelayed(readStart, ReplyPoller.FIRST_DELAY_MS)
            }
        }
        @Suppress("DEPRECATION", "OVERRIDE_DEPRECATION")
        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            if (Build.VERSION.SDK_INT >= 33) return // delivered via the value overload
            val v = c.value?.copyOf() // copy on the binder thread, before the stack reuses it
            handler.post { onRead(g, c, v, status) }
        }
        override fun onCharacteristicRead(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray, status: Int) {
            val v = value.copyOf()
            handler.post { onRead(g, c, v, status) }
        }
    }

    /** Single 44-byte write WITH response. Returns true if the stack accepted it. */
    @Suppress("DEPRECATION")
    fun write(frame: ByteArray): Boolean {
        val g = gatt; val c = ch
        if (!isReady || g == null || c == null || op != Op.IDLE || frame.size != Lcars.FRAME_SIZE || mtu < Lcars.MIN_MTU) return false
        val ok = if (Build.VERSION.SDK_INT >= 33) g.writeCharacteristic(c, frame, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) == BluetoothStatusCodes.SUCCESS
        else { c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT; c.value = frame; g.writeCharacteristic(c) }
        if (ok) { op = Op.WRITING; handler.removeCallbacks(writeTimeout); handler.postDelayed(writeTimeout, 5000L) }
        return ok
    }
}
