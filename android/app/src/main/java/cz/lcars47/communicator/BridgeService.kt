package cz.lcars47.communicator

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.SystemClock
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors

object BridgeStatus {
    @Volatile var running = false
    @Volatile var ble = BleLink.State.STOPPED
    @Volatile var lastOkAt = 0L
    @Volatile var lastTransport = 0     // 1 BLE, 2 MQTT
    @Volatile var lastFailTransport = 0
    @Volatile var errorRes = 0
    /** Latest validated device reply (counts or command). Null until validated; reset on disconnect / key change. */
    @Volatile var reply: DeviceReply? = null
    /** Latest validated reply to a remote command (cmd != 0); kept next to [reply]. */
    @Volatile var lastCommand: DeviceReply? = null
    @Volatile var pendingCmd = 0        // remote command written, reply awaited (0 = none)
    @Volatile var unconfirmedCmd = 0    // remote command written but no valid reply (timeout / old FW / link lost); 0 = none
    @Volatile var pendingCounts = false
    @Volatile var unconfirmedCounts = false
    @Volatile var legacyFw = false      // device did not support the reply read on this connection

    @Synchronized fun beginRequest(cmd: Int) {
        if (cmd == 0) { pendingCounts = true; unconfirmedCounts = false } else { pendingCmd = cmd; unconfirmedCmd = 0 }
    }
    @Synchronized fun confirm(r: DeviceReply) {
        reply = r; if (r.cmd != 0) lastCommand = r
        if (r.cmd == 0) { pendingCounts = false; unconfirmedCounts = false } else { pendingCmd = 0; unconfirmedCmd = 0 }
    }
    /** Pending request ended without a validated reply. */
    @Synchronized fun failRequest(legacy: Boolean) {
        if (pendingCmd != 0) { unconfirmedCmd = pendingCmd; pendingCmd = 0 }
        if (pendingCounts) { unconfirmedCounts = true; pendingCounts = false }
        if (legacy) legacyFw = true
    }
    /** Disconnect: drop replies, an in-flight request becomes unconfirmed. */
    @Synchronized fun resetLink() { failRequest(false); reply = null; lastCommand = null }
    @Synchronized fun onLinkReady() { unconfirmedCmd = 0; unconfirmedCounts = false; legacyFw = false }
    @Synchronized fun resetAll() { reply = null; lastCommand = null; pendingCmd = 0; unconfirmedCmd = 0; pendingCounts = false; unconfirmedCounts = false; legacyFw = false }
    fun mark(ok: Boolean, transport: Int) { if (ok) { lastOkAt = System.currentTimeMillis(); lastTransport = transport; lastFailTransport = 0 } else lastFailTransport = transport }
}

class BridgeService : Service(), BleLink.Listener, CountStore.Listener {
    companion object {
        private const val CHANNEL = "bridge"
        private const val NOTIF_ID = 47
        const val ACTION_TEST = "cz.lcars47.communicator.action.TEST"
        const val ACTION_REMOTE = "cz.lcars47.communicator.action.REMOTE"
        const val INTERVAL_MS = 30_000L
        private const val MQTT_GRACE_MS = 15_000L
        val TEST_COUNTS = intArrayOf(1, 2, 3, 4, 5, 6, 7, 8)
        fun start(ctx: Context) { ctx.startForegroundService(Intent(ctx, BridgeService::class.java)) }
        fun test(ctx: Context) { ctx.startForegroundService(Intent(ctx, BridgeService::class.java).setAction(ACTION_TEST)) }
        fun remote(ctx: Context, command: Int) { ctx.startForegroundService(Intent(ctx, BridgeService::class.java).setAction(ACTION_REMOTE).putExtra("command", command)) }
        fun stop(ctx: Context) { ctx.stopService(Intent(ctx, BridgeService::class.java)) }
    }

    private val handler = Handler(Looper.getMainLooper())
    private lateinit var prefs: Prefs
    private lateinit var secrets: SecretStore
    private lateinit var ble: BleLink
    private lateinit var clock: MonotonicClock
    private var executor: ExecutorService? = null
    private var key: ByteArray? = null
    private var topic = ""
    private var clientId = ""
    private var mqtt: MqttConfig? = null
    private var publisher: MqttPublisher? = null
    private var started = false
    private var bleDownSince = 0L
    private class Req(val ts: Long, val nonce: ByteArray, val cmd: Int)
    private var inflight: Req? = null
    private val gate = SendGate()

    private val tick = object : Runnable { override fun run() { sendSnapshot(); handler.postDelayed(this, INTERVAL_MS) } }
    private val changed = Runnable { sendSnapshot() }

    override fun onCreate() {
        super.onCreate()
        prefs = Prefs(this); secrets = SecretStore(this); ble = BleLink(this, this); clock = MonotonicClock(prefs.lastTs)
        executor = Executors.newSingleThreadExecutor()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (!startFg()) { stopSelf(); return START_NOT_STICKY }
        if (!prefs.bridgeEnabled) return fail(R.string.err_disabled)
        if (Perms.missingBle(this).isNotEmpty()) return fail(R.string.err_perm)
        if (intent?.action == ACTION_REMOTE) {
            val sent = sendRemote(intent.getIntExtra("command", 0))
            android.widget.Toast.makeText(this, when {
                sent -> R.string.remote_sent
                ble.isBusy -> R.string.remote_busy
                else -> R.string.remote_ble_unavailable
            }, android.widget.Toast.LENGTH_SHORT).show()
            if (!started) stopSelf()
            return START_NOT_STICKY
        }
        if (!reloadConfig()) return fail(R.string.err_key)
        BridgeStatus.errorRes = 0
        if (!started) {
            started = true; BridgeStatus.running = true
            bleDownSince = SystemClock.elapsedRealtime()
            CountStore.setAllowed(prefs.allowedSlots()); CountStore.addListener(this)
            ble.start(); handler.postDelayed(tick, INTERVAL_MS)
            CountListener.refreshNow()
        }
        when (intent?.action) {
            ACTION_TEST -> sendFrame(TEST_COUNTS)
            else -> sendSnapshot()
        }
        return START_NOT_STICKY
    }

    private fun fail(res: Int): Int { BridgeStatus.errorRes = res; stopSelf(); return START_NOT_STICKY }

    private fun startFg(): Boolean = try {
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(CHANNEL, getString(R.string.notif_channel), NotificationManager.IMPORTANCE_LOW))
        val pi = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
        val n = Notification.Builder(this, CHANNEL).setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
            .setContentTitle(getString(R.string.notif_title)).setContentText(getString(R.string.notif_text)).setOngoing(true).setContentIntent(pi).build()
        if (Build.VERSION.SDK_INT >= 29) startForeground(NOTIF_ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE) else startForeground(NOTIF_ID, n)
        true
    } catch (e: Exception) { false }

    private fun reloadConfig(): Boolean {
        val k = KeyUtil.parse(secrets.get(SecretStore.KEY) ?: return false) ?: return false
        val old = key
        if (old != null && !old.contentEquals(k)) { BridgeStatus.resetAll(); inflight = null; gate.clear() }
        key = k
        val id = KeyUtil.id(k); topic = KeyUtil.topic(id); clientId = "lcars47ph-$id"
        publisher?.let { p -> executor?.execute { p.close() } }; publisher = null
        mqtt = if (prefs.mqttEnabled) MqttConfig(prefs.mqttHost, prefs.mqttPort, prefs.mqttTls, prefs.mqttUser, secrets.get(SecretStore.MQTT_PASS) ?: "") else null
        return true
    }

    private fun sendSnapshot() = sendFrame(CountStore.snapshot())

    private fun sendRemote(command: Int): Boolean {
        if (!RemoteCommandCodec.isValid(command) || !started || !ble.isReady || ble.isBusy) return false
        val k = key ?: return false
        val ts = clock.next(System.currentTimeMillis()); prefs.lastTs = ts
        val frame = RemoteCommandCodec.encode(k, ts, command)
        return writeTracked(frame, ts, command)
    }

    private fun writeTracked(frame: ByteArray, ts: Long, cmd: Int): Boolean {
        if (!ble.write(frame)) return false
        inflight = Req(ts, frame.copyOfRange(0, Lcars.NONCE_SIZE), cmd)
        BridgeStatus.beginRequest(cmd)
        return true
    }

    private fun sendFrame(counts: IntArray) {
        val k = key ?: return
        if (!started) return
        // BLE busy (write + reply read in flight): remember the change, a fresh snapshot goes out when idle.
        if (ble.isReady && !gate.request(ble.isBusy)) return
        val ts = clock.next(System.currentTimeMillis()); prefs.lastTs = ts
        val frame = LcarsCodec.encode(k, ts, counts)
        if (ble.isReady) { writeTracked(frame, ts, 0); return }
        if (bleDownSince == 0L || SystemClock.elapsedRealtime() - bleDownSince < MQTT_GRACE_MS) return
        val cfg = mqtt ?: return
        if (!MqttPolicy.credentialsOk(cfg) || !MqttPolicy.isLocalHost(cfg.host)) return
        val net = NetUtil.trustedWifi(this) ?: return
        var pub = publisher
        if (pub == null || pub.network != net) { pub?.let { p -> executor?.execute { p.close() } }; pub = MqttPublisher(cfg, clientId, net); publisher = pub }
        val p = pub; val t = topic
        executor?.execute { BridgeStatus.mark(p.publish(t, frame), 2) }
    }

    override fun onBleState(state: BleLink.State) {
        BridgeStatus.ble = state
        if (state == BleLink.State.READY) { BridgeStatus.onLinkReady(); bleDownSince = 0L; sendSnapshot() }
        else {
            BridgeStatus.resetLink(); inflight = null; gate.clear()
            if (bleDownSince == 0L) bleDownSince = SystemClock.elapsedRealtime()
        }
    }
    override fun onBleWrite(ok: Boolean) {
        BridgeStatus.mark(ok, 1)
        if (!ok) { BridgeStatus.failRequest(false); inflight = null }
    }
    override fun onBleReply(value: ByteArray?): Boolean {
        val r = inflight ?: return false
        val k = key ?: return false
        val rep = DeviceReplyCodec.decode(k, value, r.nonce, r.ts, r.cmd, SystemClock.elapsedRealtime()) ?: return false
        BridgeStatus.confirm(rep)
        if (!rep.ok) BridgeStatus.mark(false, 1)
        return true
    }
    override fun onBleReplyDone(outcome: ReplyOutcome) {
        if (inflight != null && outcome != ReplyOutcome.CONFIRMED) BridgeStatus.failRequest(outcome == ReplyOutcome.UNSUPPORTED)
        inflight = null
        handler.post { if (gate.onIdle()) sendSnapshot() }
    }
    override fun onCountsChanged() { handler.removeCallbacks(changed); handler.postDelayed(changed, 250L) }

    override fun onDestroy() {
        handler.removeCallbacksAndMessages(null)
        CountStore.removeListener(this)
        if (started) ble.stop()
        val p = publisher; publisher = null
        executor?.execute { p?.close() }; executor?.shutdown()
        key?.fill(0); key = null; inflight = null; gate.clear(); BridgeStatus.resetAll()
        started = false; BridgeStatus.running = false; BridgeStatus.ble = BleLink.State.STOPPED
        super.onDestroy()
    }
}
