package cz.lcars47.communicator

import android.app.Activity
import android.app.AlertDialog
import android.app.NotificationManager
import android.content.ComponentName
import android.content.Intent
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.text.InputFilter
import android.text.InputType
import android.view.Gravity
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.view.WindowManager
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.Switch
import android.widget.TextView
import android.widget.Toast
import java.text.DateFormat
import java.util.Date

class MainActivity : Activity() {
    private val orange = 0xFFFF9900.toInt(); private val peach = 0xFFFFCC99.toInt(); private val violet = 0xFFCC99CC.toInt()
    private val blue = 0xFF9999CC.toInt(); private val red = 0xFFCC6666.toInt()

    private lateinit var prefs: Prefs
    private lateinit var secrets: SecretStore
    private val ui = Handler(Looper.getMainLooper())
    private lateinit var keySection: LinearLayout
    private lateinit var mqttSection: LinearLayout
    private lateinit var linkView: TextView
    private lateinit var countGrid: LinearLayout
    private lateinit var countNote: TextView
    private var displayed: Map<AppSlot, Int>? = null
    private lateinit var boardView: TextView
    private val colorNames by lazy { resources.getStringArray(R.array.profile_colors) }
    private var profileStatus: TextView? = null
    private var remoteTitle: TextView? = null
    private lateinit var statusView: TextView
    private lateinit var keyIdView: TextView
    private lateinit var keyInput: EditText
    private lateinit var notifSwitch: Switch
    private lateinit var bridgeSwitch: Switch
    private lateinit var mqttEnable: Switch
    private lateinit var mqttTls: Switch
    private lateinit var mqttHost: EditText
    private lateinit var mqttPort: EditText
    private lateinit var mqttUser: EditText
    private lateinit var mqttPass: EditText
    private val appSwitches = HashMap<AppSlot, Switch>()
    private var binding = false
    private val poll = object : Runnable { override fun run() { refreshStatus(); ui.postDelayed(this, 1000) } }

    private fun dp(v: Int) = (v * resources.displayMetrics.density).toInt()
    private fun pill(color: Int) = GradientDrawable().apply { setColor(color); cornerRadius = dp(22).toFloat() }
    private fun lp(top: Int = 8) = LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT).also { it.topMargin = dp(top) }

    private fun header(t: String, color: Int) = TextView(this).apply {
        text = t; setTextColor(Color.BLACK); typeface = Typeface.DEFAULT_BOLD; textSize = 16f
        gravity = Gravity.END or Gravity.CENTER_VERTICAL; setPadding(dp(16), dp(6), dp(16), dp(6)); background = pill(color); layoutParams = lp(18)
    }
    private fun label(t: String, size: Float = 14f, color: Int = peach) = TextView(this).apply { text = t; setTextColor(color); textSize = size; layoutParams = lp(6) }
    private fun button(t: String, color: Int, onClick: () -> Unit) = Button(this).apply {
        text = t; setTextColor(Color.BLACK); background = pill(color); layoutParams = lp(8); setOnClickListener { onClick() }
    }
    private fun edit(hintText: Int, type: Int) = EditText(this).apply {
        setHint(hintText); setHintTextColor(0xFF886644.toInt()); setTextColor(peach); inputType = type; maxLines = 1; layoutParams = lp(4)
    }
    private fun sw(t: String, checked: Boolean, onChange: (Boolean) -> Unit) = Switch(this).apply {
        text = t; setTextColor(peach); isChecked = checked; layoutParams = lp(6)
        setOnCheckedChangeListener { _, c -> if (!binding) onChange(c) }
    }
    private fun setChecked(s: Switch, v: Boolean) { binding = true; s.isChecked = v; binding = false }
    private fun toast(r: Int, vararg a: Any) = Toast.makeText(this, getString(r, *a), Toast.LENGTH_LONG).show()

    private fun appLabel(s: AppSlot) = when (s) {
        AppSlot.WHATSAPP -> R.string.app_whatsapp; AppSlot.OUTLOOK -> R.string.app_outlook; AppSlot.TEAMS -> R.string.app_teams
        AppSlot.GMAIL -> R.string.app_gmail; AppSlot.MESSENGER -> R.string.app_messenger; AppSlot.TELEGRAM -> R.string.app_telegram
        AppSlot.PHONE -> R.string.app_phone; AppSlot.CALENDAR -> R.string.app_calendar
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.setFlags(WindowManager.LayoutParams.FLAG_SECURE, WindowManager.LayoutParams.FLAG_SECURE) // no screenshots of key entry
        prefs = Prefs(this); secrets = SecretStore(this)
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(12), dp(8), dp(12), dp(24)) }
        val scroll = ScrollView(this).apply { setBackgroundColor(Color.BLACK); fitsSystemWindows = true; addView(root) }
        setContentView(scroll)

        root.addView(label("LCARS  /  47     •     KOMUNIKÁTOR", 21f, orange).apply {
            typeface = Typeface.create("sans-serif-condensed", Typeface.BOLD)
        })
        val bands = LinearLayout(this)
        for ((i, color) in listOf(orange, violet, blue, peach).withIndex()) {
            bands.addView(android.view.View(this).apply { background = pill(color) },
                LinearLayout.LayoutParams(0, dp(9), if (i == 0) 5f else 1f).apply { marginEnd = dp(4) })
        }
        root.addView(bands, lp(8))
        linkView = label("", 19f, blue).apply { typeface = Typeface.DEFAULT_BOLD }
        root.addView(linkView)
        boardView = label("", 15f, peach).apply {
            background = pill(0xff191527.toInt())
            setPadding(dp(16), dp(10), dp(16), dp(10))
        }
        root.addView(boardView)
        statusView = label("", 13f); root.addView(statusView)
        root.addView(button("Dálkové ovládání", orange) { showRemoteDialog() }.apply {
            minHeight = dp(58); textSize = 17f; isAllCaps = false
        })
        root.addView(header("01   /   OZNÁMENÍ V TELEFONU", blue))
        countNote = label("", 14f); root.addView(countNote)
        countGrid = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        root.addView(countGrid)
        root.addView(button(getString(R.string.profile_title), violet) { showProfiles() }.apply { isAllCaps = false })
        root.addView(header("02   /   NASTAVENÍ", violet))
        fun section(title: String, color: Int, opened: Boolean = false): LinearLayout {
            val box = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                visibility = if (opened) android.view.View.VISIBLE else android.view.View.GONE
            }
            fun caption() = (if (box.visibility == android.view.View.VISIBLE) "−    " else "+    ") + title
            lateinit var toggle: Button
            toggle = button(caption(), color) {
                if (box.visibility == android.view.View.VISIBLE) {
                    box.visibility = android.view.View.GONE
                    if (box === keySection) keyInput.setText("")
                    if (box === mqttSection) mqttPass.setText("")
                } else box.visibility = android.view.View.VISIBLE
                toggle.text = caption()
            }.apply { gravity = Gravity.START or Gravity.CENTER_VERTICAL; setPadding(dp(18), 0, dp(12), 0); isAllCaps = false }
            root.addView(toggle); root.addView(box)
            return box
        }
        keySection = section("Párování a klíč", peach, !secrets.has(SecretStore.KEY))
        keyIdView = label("", 14f); keySection.addView(keyIdView)
        keyInput = edit(R.string.key_hint, InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS or InputType.TYPE_TEXT_VARIATION_PASSWORD)
        keyInput.filters = arrayOf(InputFilter.LengthFilter(32)); keySection.addView(keyInput)
        keySection.addView(button(getString(R.string.key_save), violet) { saveKey() })

        val notifications = section("Oznámení a aplikace", blue)
        notifications.addView(label(getString(R.string.privacy_note), 12f))
        notifSwitch = sw(getString(R.string.notif_optin), prefs.notifOptIn) { on -> onNotifToggle(on) }; notifications.addView(notifSwitch)
        notifications.addView(button(getString(R.string.notif_open_settings), blue) { startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS)) })
        notifications.addView(label(getString(R.string.apps_hint)))
        for (s in AppSlot.entries) {
            val x = sw(getString(appLabel(s)), prefs.isAllowed(s)) { on ->
                prefs.setAllowed(s, on); CountStore.setAllowed(prefs.allowedSlots()); CountListener.refreshNow()
            }
            appSwitches[s] = x; notifications.addView(x)
        }

        val transport = section("Bluetooth a test přenosu", orange)
        bridgeSwitch = sw(getString(R.string.bridge_switch), prefs.bridgeEnabled) { on -> onBridgeToggle(on) }; transport.addView(bridgeSwitch)

        transport.addView(button(getString(R.string.test_button), orange) {
            if (!prefs.bridgeEnabled) toast(R.string.test_need_bridge) else { BridgeService.test(this); toast(R.string.test_sent) }
        })

        mqttSection = section("Záložní MQTT", violet)
        mqttSection.addView(label(getString(R.string.mqtt_note), 12f))
        mqttEnable = sw(getString(R.string.mqtt_enable), prefs.mqttEnabled) { on -> prefs.mqttEnabled = on; reloadIfRunning() }; mqttSection.addView(mqttEnable)
        mqttHost = edit(R.string.mqtt_host_hint, InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI); mqttHost.setText(prefs.mqttHost); mqttSection.addView(mqttHost)
        mqttPort = edit(R.string.mqtt_port_hint, InputType.TYPE_CLASS_NUMBER); mqttPort.setText(prefs.mqttPort.toString()); mqttSection.addView(mqttPort)
        mqttTls = sw(getString(R.string.mqtt_tls), prefs.mqttTls) { }; mqttSection.addView(mqttTls)
        mqttUser = edit(R.string.mqtt_user_hint, InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS); mqttUser.setText(prefs.mqttUser); mqttSection.addView(mqttUser)
        mqttPass = edit(R.string.mqtt_pass_hint, InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD)
        if (secrets.has(SecretStore.MQTT_PASS)) mqttPass.setHint(R.string.mqtt_pass_stored)
        mqttSection.addView(mqttPass)
        mqttSection.addView(button(getString(R.string.mqtt_save), violet) { saveMqtt() })

        val privacy = section("Soukromí a data", red)
        privacy.addView(button(getString(R.string.wipe_button), red) {
            AlertDialog.Builder(this).setMessage(R.string.wipe_confirm)
                .setPositiveButton(R.string.allow) { _, _ -> wipe() }.setNegativeButton(R.string.cancel, null).show()
        })
        root.addView(button("Palubní terminál  /  SETUP", peach) {
            keyInput.setText(""); mqttPass.setText("")
            startActivity(Intent(this, PanelActivity::class.java))
        })
        showKeyId()
        // Updating the APK stops the service, but preserves the user's opt-in.
        if (prefs.bridgeEnabled && !BridgeStatus.running && secrets.has(SecretStore.KEY) && Perms.missingBle(this).isEmpty()) {
            BridgeService.start(this)
        }
    }

    override fun onResume() { super.onResume(); showKeyId(); setChecked(bridgeSwitch, prefs.bridgeEnabled); ui.post(poll) }

    private fun showProfiles() {
        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.BLACK)
            setPadding(dp(14), dp(8), dp(14), dp(12))
        }
        content.addView(label(getString(R.string.profile_hint)))
        val defaultLabel = label("")
        var slot = AppSlot.WHATSAPP
        val choose = button("", blue) {}.apply { isAllCaps = false }
        fun select(s: AppSlot) {
            slot = s
            choose.text = getString(appLabel(s)) + "   ▾"
            defaultLabel.text = getString(R.string.profile_default, colorNames[s.ordinal])
        }
        select(slot)
        choose.setOnClickListener {
            val names = AppSlot.entries.map { getString(appLabel(it)) }.toTypedArray()
            AlertDialog.Builder(this).setItems(names) { _, i -> select(AppSlot.entries[i]) }.show()
        }
        content.addView(choose)
        content.addView(defaultLabel)
        val inks = intArrayOf(0x27ea, 0x459f, 0xab9f, 0xfd20, 0xfbb7, 0x07ff, 0xfa08, 0xffe0)
        val columns = if (resources.configuration.fontScale > 1.25f || resources.configuration.screenWidthDp < 350) 1 else 2
        for (pair in inks.indices.chunked(columns)) {
            val row = LinearLayout(this)
            for (i in pair) {
                val rgb = inks[i]
                val ink = Color.rgb((rgb shr 11) * 255 / 31, ((rgb shr 5) and 63) * 255 / 63, (rgb and 31) * 255 / 31)
                val pick = button(colorNames[i], ink) {
                    when {
                        !prefs.bridgeEnabled || !BridgeStatus.running -> toast(R.string.remote_bridge_unavailable)
                        BridgeStatus.ble != BleLink.State.READY -> toast(R.string.remote_ble_unavailable)
                        else -> BridgeService.remote(this, colorCommand(slot, i))
                    }
                }.apply { isAllCaps = false; minHeight = dp(50) }
                row.addView(pick, LinearLayout.LayoutParams(0, MATCH_PARENT, 1f).apply { setMargins(dp(3), 0, dp(3), 0) })
            }
            content.addView(row, lp(6))
        }
        val status = label("", 15f, orange).apply { minLines = 2 }
        content.addView(status)
        profileStatus = status
        refreshBoard()
        AlertDialog.Builder(this).setTitle(R.string.profile_title).setView(ScrollView(this).apply { addView(content) })
            .setNegativeButton(R.string.profile_close, null).create().apply {
                window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
                setOnDismissListener { profileStatus = null }
                show()
            }
    }

    private fun showRemoteDialog() {
        val content = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(16), dp(8), dp(16), dp(16)); setBackgroundColor(Color.BLACK) }
        val scroll = ScrollView(this).apply { addView(content) }
        fun section(title: String, color: Int, entries: List<Pair<Int, String>>) {
            content.addView(header(title, color))
            val columns = if (resources.configuration.screenWidthDp < 350 || resources.configuration.fontScale > 1.25f) 1 else 2
            entries.chunked(columns).forEach { group ->
                val row = LinearLayout(this@MainActivity)
                content.addView(row, lp(6))
                group.forEach { (command, titleText) -> row.addView(Button(this).apply {
                text = titleText; textSize = 17f; isAllCaps = false; minHeight = dp(54); setTextColor(Color.BLACK); background = pill(if (command == 9) red else color)
                layoutParams = LinearLayout.LayoutParams(0, MATCH_PARENT, 1f).apply { setMargins(dp(3), 0, dp(3), 0) }
                setOnClickListener {
                    when {
                        !prefs.bridgeEnabled || !BridgeStatus.running -> toast(R.string.remote_bridge_unavailable)
                        BridgeStatus.ble != BleLink.State.READY -> toast(R.string.remote_ble_unavailable)
                        else -> BridgeService.remote(this@MainActivity, command)
                    }
                }
            }) }
            }
        }
        section("HLAVNÍ POVELY", orange, listOf("BRIDGE", "TRI", "ASTRO", "OPS", "LOG", "SYSTEM", "SCAN", "WARP+", "RED ALERT", "NORM").mapIndexed { i, t -> i + 1 to t })
        section("REŽIMY", peach, listOf(11 to "Zvuk zap", 12 to "Zvuk vyp", 13 to "Noční jas zap", 14 to "Noční jas vyp", 15 to "Automatický návrat zap", 16 to "Automatický návrat vyp", 17 to "Zobrazit stolní hodiny"))
        section("DENNÍ JAS", violet, (20..29).map { it to "Jas ${((it - 19) * 10)} %" })
        section("BAREVNÁ PALETA", blue, listOf("CLASSIC", "VOYAGER", "DEEP SPACE", "TACTICAL", "CRIMSON", "NIGHT", "ICE BLUE").mapIndexed { i, n -> i + 30 to n })
        section("STYL HODIN", orange, listOf(37 to "Hodiny", 38 to "Hvězdy", 39 to "Warp"))
        val title = label("Dálkové ovládání", 16f, orange).apply {
            setPadding(dp(20), dp(12), dp(20), dp(8))
            setBackgroundColor(Color.BLACK)
            minLines = 2
        }
        remoteTitle = title
        refreshBoard()
        AlertDialog.Builder(this).setCustomTitle(title).setView(scroll).setNegativeButton("Zavřít", null).create().apply {
            setOnDismissListener { if (remoteTitle === title) remoteTitle = null }
            window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
            show()
        }
    }
    override fun onPause() { ui.removeCallbacks(poll); super.onPause() }

    private fun showKeyId() {
        val k = secrets.get(SecretStore.KEY)?.let { KeyUtil.parse(it) }
        keyIdView.text = if (k == null) getString(R.string.key_none) else getString(R.string.key_id, KeyUtil.id(k))
        k?.fill(0)
    }

    private fun saveKey() {
        val key = KeyUtil.parse(keyInput.text.toString())
        if (key == null) { toast(R.string.key_invalid); return }
        if (secrets.put(SecretStore.KEY, key.toHex())) {
            keyInput.setText(""); showKeyId(); toast(R.string.key_saved, KeyUtil.id(key)); reloadIfRunning()
        } else toast(R.string.key_failed)
        key.fill(0)
    }

    private fun reloadIfRunning() { if (prefs.bridgeEnabled && BridgeStatus.running) BridgeService.start(this) }

    private fun saveMqtt() {
        val host = mqttHost.text.toString().trim(); val user = mqttUser.text.toString().trim()
        val newPass = mqttPass.text.toString()
        val port = mqttPort.text.toString().toIntOrNull()?.takeIf { it in 1..65535 } ?: (if (mqttTls.isChecked) 8883 else 1883)
        val havePass = newPass.isNotEmpty() || secrets.has(SecretStore.MQTT_PASS)
        if (!MqttPolicy.isLocalHost(host)) { toast(R.string.mqtt_err_host); return }
        if (!MqttPolicy.credentialsOk(mqttTls.isChecked, user, if (havePass) "x" else "")) { toast(R.string.mqtt_err_cred); return }
        prefs.mqttHost = host; prefs.mqttPort = port; prefs.mqttTls = mqttTls.isChecked; prefs.mqttUser = user
        if (newPass.isNotEmpty()) { secrets.put(SecretStore.MQTT_PASS, newPass); mqttPass.setText(""); mqttPass.setHint(R.string.mqtt_pass_stored) }
        mqttPort.setText(port.toString()); toast(R.string.mqtt_saved); reloadIfRunning()
    }

    private fun onNotifToggle(on: Boolean) {
        if (!on) {
            prefs.notifOptIn = false; CountStore.clear(); CountListener.refreshNow(); toast(R.string.notif_off_done); return
        }
        AlertDialog.Builder(this).setTitle(R.string.notif_explain_title).setMessage(R.string.notif_explain)
            .setPositiveButton(R.string.allow) { _, _ ->
                prefs.notifOptIn = true; CountListener.refreshNow(); startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
            }
            .setNegativeButton(R.string.cancel) { _, _ -> setChecked(notifSwitch, false) }
            .setOnCancelListener { setChecked(notifSwitch, false) }.show()
    }

    private fun onBridgeToggle(on: Boolean) {
        if (!on) { prefs.bridgeEnabled = false; BridgeService.stop(this); return }
        if (!secrets.has(SecretStore.KEY)) { toast(R.string.bridge_need_key); setChecked(bridgeSwitch, false); return }
        val req = Perms.toRequest(this)
        if (req.isNotEmpty()) requestPermissions(req.toTypedArray(), 1) else enableBridge()
    }

    private fun enableBridge() { prefs.bridgeEnabled = true; BridgeService.start(this) }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (Perms.missingBle(this).isEmpty()) enableBridge() else { toast(R.string.bridge_perm_denied); setChecked(bridgeSwitch, false) }
    }

    private fun wipe() {
        BridgeService.stop(this); prefs.clearAll(); secrets.clearAll()
        CountStore.setAllowed(emptySet()); CountStore.clear(); CountListener.refreshNow(); recreate()
    }

    private fun refreshBoard() {
        val now = android.os.SystemClock.elapsedRealtime()
        val ready = BridgeStatus.ble == BleLink.State.READY
        val reply = BridgeStatus.reply?.takeIf { ready }
        val last = BridgeStatus.lastCommand?.takeIf { ready && now - it.receivedAt in 0L..30_000L }
        val id = listOf(BridgeStatus.pendingCmd, BridgeStatus.unconfirmedCmd, last?.cmd ?: 0).firstOrNull { it != 0 } ?: 0
        val tag = commandLabel(BridgeStatus.pendingCmd, BridgeStatus.unconfirmedCmd, last?.cmd ?: 0, last?.result ?: -1)
        val ack = if (id in 64..127) {
            val app = getString(appLabel(AppSlot.entries[(id - 64) / 8]))
            "$tag · $app / ${colorNames[id % 8]}"
        } else tag
        profileStatus?.text = if (id in 64..127) ack else linkView.text
        val summary = when {
            !ready -> "ESP  /  bez spojení"
            BridgeStatus.legacyFw -> "ESP  /  čtení stavu není dostupné"
            reply == null && BridgeStatus.unconfirmedCounts -> "ESP  /  bez ověřené odpovědi"
            reply == null -> "ESP  /  čekám na ověřený stav"
            now - reply.receivedAt !in 0L..45_000L -> "ESP  /  stav není aktuální"
            else -> {
                val palette = listOf("Classic", "Voyager", "Deep Space", "Tactical", "Crimson", "Night", "Ice Blue")[reply.theme]
                val mode = listOf("Hodiny", "Hvězdy", "Warp")[reply.desk]
                fun flag(bit: Int) = if (reply.flags and bit != 0) "zap" else "vyp"
                val age = (now - reply.receivedAt) / 1000
                "ESP  /  ${visiblePage(reply.page, reply.overlay)}  ·  před $age s\n" +
                    "Denní jas ${reply.brightness} %  ·  Zvuk ${flag(1)}\n" +
                    "Noční jas ${flag(2)}  ·  Návrat ${flag(4)}\n$palette  /  $mode"
            }
        }
        boardView.text = if (ack.isEmpty()) summary else "$summary\n$ack"
        remoteTitle?.text = summary.substringBefore('\n') + "\n" + ack.ifEmpty { "Dálkové ovládání" }
    }

    private fun refreshStatus() {
        refreshBoard()
        val sb = StringBuilder()
        sb.append(getString(if (prefs.bridgeEnabled) R.string.st_bridge_on else R.string.st_bridge_off)).append('\n')
        val ble = getString(when (BridgeStatus.ble) {
            BleLink.State.STOPPED -> R.string.ble_stopped; BleLink.State.BT_OFF -> R.string.ble_bt_off; BleLink.State.SCANNING -> R.string.ble_scanning
            BleLink.State.CONNECTING -> R.string.ble_connecting; BleLink.State.READY -> R.string.ble_ready
            BleLink.State.MTU_LOW -> R.string.ble_mtu_low; BleLink.State.FAILED -> R.string.ble_failed })
        linkView.text = getString(R.string.st_ble, ble)
        linkView.setTextColor(if (BridgeStatus.ble == BleLink.State.READY) blue else orange)
        val tr = { t: Int -> getString(if (t == 2) R.string.transport_mqtt else R.string.transport_ble) }
        if (BridgeStatus.lastOkAt == 0L) sb.append(getString(R.string.st_never)) else
            sb.append(getString(R.string.st_last, DateFormat.getTimeInstance().format(Date(BridgeStatus.lastOkAt)), tr(BridgeStatus.lastTransport)))
        if (BridgeStatus.lastFailTransport != 0) sb.append('\n').append(getString(R.string.st_last_fail, tr(BridgeStatus.lastFailTransport)))
        if (BridgeStatus.errorRes != 0) sb.append('\n').append(getString(BridgeStatus.errorRes))

        val granted = getSystemService(NotificationManager::class.java).isNotificationListenerAccessGranted(ComponentName(this, CountListener::class.java))
        val allowed = prefs.allowedSlots()
        val counts = dashboardCounts(CountStore.snapshot(), allowed, prefs.notifOptIn && granted && CountListener.connected)
        countNote.text = when {
            !prefs.notifOptIn -> "Přenos oznámení je vypnutý."
            !granted -> getString(R.string.st_listener_no)
            !CountListener.connected -> "Čekám na službu oznámení."
            allowed.isEmpty() -> "Vyber aplikace v nastavení oznámení."
            else -> "Aktivní oznámení: ${counts.values.sum()}"
        }
        if (counts != displayed) {
            displayed = counts
            countGrid.removeAllViews()
            val wide = resources.configuration.screenWidthDp >= 350 && resources.configuration.fontScale <= 1.2f
            for (group in counts.entries.chunked(if (wide) 2 else 1)) {
                val row = LinearLayout(this)
                for ((slot, count) in group) {
                    val cell = label("${getString(appLabel(slot))}   $count", 15f, if (count > 0) orange else violet)
                    cell.background = pill(0xff191527.toInt())
                    cell.setPadding(dp(14), dp(10), dp(8), dp(10))
                    row.addView(cell, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f).apply { marginEnd = dp(4) })
                }
                countGrid.addView(row, lp(5))
            }
        }
        statusView.text = sb.toString()
    }
}