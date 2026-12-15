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
import java.util.UUID

/** BLE central: scan for LCARS47 service, request MTU 185, need MTU >= 47, write 44 bytes with response. Main thread only. */
@SuppressLint("MissingPermission")
class BleLink(private val ctx: Context, private val listener: Listener) {
    enum class State { STOPPED, BT_OFF, SCANNING, CONNECTING, READY, MTU_LOW, FAILED }
    interface Listener { fun onBleState(state: State); fun onBleWrite(ok: Boolean) }

    private val svcUuid = UUID.fromString(Lcars.SERVICE_UUID)
    private val chUuid = UUID.fromString(Lcars.CHAR_UUID)
    private val handler = Handler(Looper.getMainLooper())
    private var running = false
    private var gatt: BluetoothGatt? = null
    private var ch: BluetoothGattCharacteristic? = null
    private var writing = false
    val isBusy: Boolean get() = writing
    private var backoff = 2000L
    private var mtu = 23
    @Volatile var isReady = false; private set
    private var scanning = false

    private val retry = Runnable { scan() }
    private val scanTimeout = Runnable { stopScan(); scheduleRetry(State.FAILED) }
    private val connectWatchdog = Runnable { teardown(); scheduleRetry(State.FAILED) }
    private val writeTimeout = Runnable { writing = false; listener.onBleWrite(false); teardown(); scheduleRetry(State.FAILED) }

    private fun set(s: State) = listener.onBleState(s)

    fun start() { if (running) return; running = true; backoff = 2000L; scan() }
    fun stop() {
        running = false
        for (r in listOf(retry, scanTimeout, connectWatchdog, writeTimeout)) handler.removeCallbacks(r)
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
        set(State.CONNECTING); mtu = 23
        gatt = dev.connectGatt(ctx, false, gattCb, BluetoothDevice.TRANSPORT_LE)
        handler.removeCallbacks(connectWatchdog); handler.postDelayed(connectWatchdog, 20_000L)
    }

    private fun teardown() {
        isReady = false; writing = false; ch = null
        handler.removeCallbacks(connectWatchdog); handler.removeCallbacks(writeTimeout)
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
                writing = false; handler.removeCallbacks(writeTimeout)
                val ok = status == BluetoothGatt.GATT_SUCCESS
                listener.onBleWrite(ok)
                if (!ok) { teardown(); scheduleRetry(State.FAILED) }
            }
        }
    }

    /** Single 44-byte write WITH response. Returns true if the stack accepted it. */
    @Suppress("DEPRECATION")
    fun write(frame: ByteArray): Boolean {
        val g = gatt; val c = ch
        if (!isReady || g == null || c == null || writing || frame.size != Lcars.FRAME_SIZE || mtu < Lcars.MIN_MTU) return false
        val ok = if (Build.VERSION.SDK_INT >= 33) g.writeCharacteristic(c, frame, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) == BluetoothStatusCodes.SUCCESS
        else { c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT; c.value = frame; g.writeCharacteristic(c) }
        if (ok) { writing = true; handler.removeCallbacks(writeTimeout); handler.postDelayed(writeTimeout, 5000L) }
        return ok
    }
}