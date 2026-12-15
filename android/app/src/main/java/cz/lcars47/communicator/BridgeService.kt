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
        key = k
        val id = KeyUtil.id(k); topic = KeyUtil.topic(id); clientId = "lcars47ph-$id"
        publisher?.let { p -> executor?.execute { p.close() } }; publisher = null
        mqtt = if (prefs.mqttEnabled) MqttConfig(prefs.mqttHost, prefs.mqttPort, prefs.mqttTls, prefs.mqttUser, secrets.get(SecretStore.MQTT_PASS) ?: "") else null
        return true
    }

    private fun sendSnapshot() = sendFrame(CountStore.snapshot())

    private fun sendRemote(command: Int): Boolean {
        if (!RemoteCommandCodec.isValid(command) || !started || !ble.isReady) return false
        val k = key ?: return false
        val ts = clock.next(System.currentTimeMillis()); prefs.lastTs = ts
        return ble.write(RemoteCommandCodec.encode(k, ts, command))
    }

    private fun sendFrame(counts: IntArray) {
        val k = key ?: return
        if (!started) return
        val ts = clock.next(System.currentTimeMillis()); prefs.lastTs = ts
        val frame = LcarsCodec.encode(k, ts, counts)
        if (ble.isReady) { ble.write(frame); return }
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
        if (state == BleLink.State.READY) { bleDownSince = 0L; sendSnapshot() }
        else if (bleDownSince == 0L) bleDownSince = SystemClock.elapsedRealtime()
    }
    override fun onBleWrite(ok: Boolean) { BridgeStatus.mark(ok, 1) }
    override fun onCountsChanged() { handler.removeCallbacks(changed); handler.postDelayed(changed, 250L) }

    override fun onDestroy() {
        handler.removeCallbacksAndMessages(null)
        CountStore.removeListener(this)
        if (started) ble.stop()
        val p = publisher; publisher = null
        executor?.execute { p?.close() }; executor?.shutdown()
        key?.fill(0); key = null
        started = false; BridgeStatus.running = false; BridgeStatus.ble = BleLink.State.STOPPED
        super.onDestroy()
    }
}