package cz.lcars47.communicator

import android.Manifest.permission.*
import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.net.*
import android.net.wifi.WifiNetworkSpecifier
import android.os.Build
import android.os.Bundle
import android.provider.OpenableColumns
import android.text.InputType
import android.view.View
import android.view.WindowManager
import android.widget.*
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.Proxy
import java.net.URL
import java.util.UUID
import java.util.concurrent.Executors

internal class PanelFailure(val reason: String) : Exception()

private fun InputStream.bounded(max: Int): ByteArray = use {
    val out = ByteArrayOutputStream()
    val buf = ByteArray(8192)
    while (true) {
        val n = read(buf)
        if (n < 0) break
        if (out.size() + n > max) throw PanelFailure("Soubor nebo odpověď překračuje limit.")
        out.write(buf, 0, n)
    }
    out.toByteArray()
}

private class Board(val network: Network) {
    fun request(path: String, data: ByteArray? = null, type: String = "application/json", expected: Int = 200): String {
        val c = network.openConnection(URL("http://192.168.4.1/$path"), Proxy.NO_PROXY) as HttpURLConnection
        try {
            c.instanceFollowRedirects = false
            c.useCaches = false
            c.connectTimeout = 5000
            c.readTimeout = if (path == "ota") 90000 else 8000
            c.setRequestProperty("Connection", "close")
            if (data != null) {
                c.requestMethod = "POST"
                c.doOutput = true
                c.setRequestProperty("X-LCARS", "47")
                c.setRequestProperty("Content-Type", type)
                c.setFixedLengthStreamingMode(data.size)
                c.outputStream.use { it.write(data) }
            }
            val code = c.responseCode
            if (code != expected) {
                val detail = if (path == "ota") c.errorStream?.bounded(128)?.decodeToString()?.takeIf {
                    it.matches(Regex("OTA [0-9]+ [A-Z_0-9]+"))
                } else null
                throw PanelFailure(detail ?: when (code) {
                    403 -> "Servisní režim skončil. Otevři SETUP znovu."
                    503 -> "Deska je zaneprázdněná. Obnov stav."
                    else -> "Deska požadavek odmítla (HTTP $code)."
                })
            }
            return c.inputStream.bounded(8192).decodeToString().trim()
        } finally { c.disconnect() }
    }

    fun status() = JSONObject(request("status")).also {
        check(it.getInt("warp") in 1..9 && it.getJSONArray("tasks").length() <= 4)
        it.getString("city")
    }

    fun upload(bytes: ByteArray) {
        if (!Panel.image(bytes)) throw PanelFailure("Neplatný balíček LCARS .ota47.")
        val boundary = "LCARS${UUID.randomUUID()}"
        val head = "--$boundary\r\nContent-Disposition: form-data; name=\"fw\"; filename=\"fw.ota47\"\r\nContent-Type: application/octet-stream\r\n\r\n"
        val body = head.toByteArray() + bytes + "\r\n--$boundary--\r\n".toByteArray()
        check(request("ota", body, "multipart/form-data; boundary=$boundary") == "OTA 0 OK")
    }
}

class PanelActivity : Activity() {
    private val cm by lazy { getSystemService(ConnectivityManager::class.java) }
    private val worker = Executors.newSingleThreadExecutor()
    private var callback: ConnectivityManager.NetworkCallback? = null
    private var board: Board? = null
    private var busy = false
    private lateinit var root: LinearLayout
    private lateinit var tools: LinearLayout
    private lateinit var tasks: LinearLayout
    private lateinit var code: EditText
    private lateinit var state: TextView
    private lateinit var connect: Button
    private val gold = 0xffff9900.toInt()
    private val lilac = 0xffcc99cc.toInt()
    private val blue = 0xff9999ff.toInt()
    private val red = 0xffff8888.toInt()
    private fun dp(n: Int) = (resources.displayMetrics.density * n).toInt()
    private fun <T: View> add(v: T, parent: LinearLayout = root): T {
        parent.addView(v, LinearLayout.LayoutParams(-1,-2).apply { topMargin = dp(8) })
        return v
    }
    private fun label(t: String, size: Float = 16f) = add(TextView(this).apply {
        text = t; textSize = size; setTextColor(0xffffcc99.toInt())
    })
    private fun field(t: String, secret: Boolean = false) = add(EditText(this).apply {
        hint = t; isSingleLine = true; isSaveEnabled = false
        setTextColor(Color.WHITE); setHintTextColor(0xffbbbbaa.toInt())
        inputType = InputType.TYPE_CLASS_TEXT or if (secret) InputType.TYPE_TEXT_VARIATION_PASSWORD else InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
        importantForAutofill = View.IMPORTANT_FOR_AUTOFILL_NO
    })
    private fun button(t: String, color: Int = gold, parent: LinearLayout = root, action: () -> Unit) = add(Button(this).apply {
        text = t; setTextColor(Color.BLACK)
        background = GradientDrawable().apply { setColor(color); cornerRadius = dp(24).toFloat() }
        setOnClickListener {
            if (busy) note("Počkej na dokončení příkazu.") else try { action() }
            catch (e: IllegalArgumentException) { note(e.message ?: "Zkontroluj vstup.") }
        }
    }, parent)
    private fun note(t: String) {
        state.text = t
        Toast.makeText(this,t,Toast.LENGTH_LONG).show()
    }
    private fun confirm(t: String, action: () -> Unit) {
        AlertDialog.Builder(this).setMessage(t).setNegativeButton("Zrušit",null)
            .setPositiveButton("Potvrdit") { _,_ -> action() }.show()
    }
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(16),dp(10),dp(16),dp(32)) }
        setContentView(ScrollView(this).apply { fitsSystemWindows = true; setBackgroundColor(Color.BLACK); addView(root) })
        label("LCARS 47   /   TERMINÁL",24f)
        button("Zpět k oznámením",blue) { finish() }
        label("Na displeji otevři SYSTEM → jas v % → SETUP. Síť LCARS-Setup je aktivní 5 minut. Použij kód z displeje, ne heslo domácí Wi-Fi.")
        code = field("Kód z displeje • 12 znaků",true)
        connect = button("Připojit k LCARS-Setup") { join() }
        state = label("Odpojeno")
        tools = add(LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; visibility = View.GONE })
        root = tools
        button("Obnovit stav",blue) { refresh() }
        label("01   /   KOMUNIKÁTOR",20f)
        label("Pro samotné BLE nech adresu prázdnou. Klíč se uloží přímo v telefonu. Potom zapni přenos na hlavní obrazovce.")
        val broker = field("MQTT • volitelná místní IPv4 brokeru")
        button("Spárovat tento telefon") {
            val payload = Panel.pair(broker.text.toString())
            confirm("Nahradit předchozí klíč a restartovat desku? Přenos se vypne.") { pair(payload) }
        }
        button("Zrušit párování",red) { confirm("Vymazat párování na desce i v telefonu a restartovat desku?") { pair("off") } }
        label("02   /   MŮSTEK",20f)
        button("WARP +") { command(Panel.command("warp")) }
        button("ALERT",red) { command(Panel.command("alert")) }
        button("NORM",blue) { command(Panel.command("normal")) }
        label("03   /   DENÍK A ÚKOLY",20f)
        val body = field("Text zprávy nebo úkolu")
        button("Odeslat zprávu",lilac) { command(Panel.command("message",body.text.toString())) }
        button("Přidat úkol") { command(Panel.command("add",body.text.toString())) }
        tasks = add(LinearLayout(this).apply { orientation = LinearLayout.VERTICAL })
        label("04   /   WI-FI A POČASÍ",20f)
        label("Vyplň síť, polohu nebo obojí. Prázdná skupina se nezmění.")
        val ssid = field("Domácí Wi-Fi 2,4 GHz")
        val pass = field("Heslo domácí Wi-Fi",true)
        val city = field("Město"); val lat = field("Zeměpisná šířka"); val lon = field("Zeměpisná délka")
        button("Uložit a restartovat") {
            val data = Panel.config(ssid.text.toString(),pass.text.toString(),city.text.toString(),lat.text.toString(),lon.text.toString())
            confirm("Uložit vyplněné nastavení a restartovat desku?") {
                pass.setText("")
                perform("Uloženo. Deska se restartuje.",true) {
                    check(request("command",JSONObject(data).toString().toByteArray()) == "Ulozeno, restart")
                }
            }
        }
        label("05   /   FIRMWARE",20f)
        button("Vybrat podepsaný soubor .ota47",lilac) {
            startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"),47)
        }
    }

    private fun release() {
        callback?.let { runCatching { cm.unregisterNetworkCallback(it) } }
        callback = null; board = null; tools.visibility = View.GONE
        tasks.removeAllViews(); tasks.tag = null; connect.isEnabled = true
    }
    private fun join() {
        if (Build.VERSION.SDK_INT < 29) { note("Terminál potřebuje Android 10 nebo novější. Použij web desky."); return }
        val password = code.text.toString().trim().uppercase()
        require(password.matches(Regex("[A-HJ-NP-Z2-9]{12}"))) { "Zadej 12 znaků z displeje SETUP." }
        val permissions = if (Build.VERSION.SDK_INT >= 33) arrayOf(NEARBY_WIFI_DEVICES) else arrayOf(ACCESS_COARSE_LOCATION, ACCESS_FINE_LOCATION)
        if (permissions.any { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }) {
            requestPermissions(permissions, 47); return
        }
        release()
        val spec = WifiNetworkSpecifier.Builder().setSsid("LCARS-Setup").setWpa2Passphrase(password).build()
        val req = NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET).setNetworkSpecifier(spec).build()
        val cb = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) = runOnUiThread {
                if (callback === this && !isDestroyed) {
                    code.setText(""); board = Board(network); refresh()
                }
            }
            override fun onUnavailable() = runOnUiThread {
                if (callback === this) { release(); note("Připojení selhalo. Zkontroluj kód, Wi-Fi a čas SETUP.") }
            }
            override fun onLost(network: Network) = runOnUiThread {
                if (callback === this && board?.network == network && !busy) {
                    release(); note("Servisní Wi-Fi odpojena.")
                }
            }
        }
        callback = cb; connect.isEnabled = false; state.text = "Potvrď připojení v Androidu…"
        try { cm.requestNetwork(req,cb,45000) }
        catch (_: RuntimeException) { release(); note("Android nepovolil připojení. Ověř oprávnění a Wi-Fi.") }
    }
    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == 47 && grantResults.isNotEmpty() && grantResults.all { it == PackageManager.PERMISSION_GRANTED }) {
            connect.performClick()
        } else note("Pro připojení je nutné oprávnění k Wi-Fi.")
    }

    private val poll = object : Runnable {
        override fun run() {
            if (!busy && board != null && tools.visibility == View.VISIBLE && hasWindowFocus()) perform("") { }
            state.postDelayed(this,4500)
        }
    }
    override fun onResume() { super.onResume(); state.postDelayed(poll,4500) }
    override fun onPause() { state.removeCallbacks(poll); super.onPause() }
    private fun refresh() = perform("Stav načten.") { }
    private fun perform(success: String, restart: Boolean = false, action: Board.() -> Unit) {
        val current = board ?: return note("Nejdřív se připoj k desce.")
        if (busy) return
        busy = true; if (success.isNotEmpty()) state.text = "Komunikuji s deskou…"
        worker.execute {
            val result = runCatching {
                current.action()
                if (restart) null else current.status()
            }
            runOnUiThread {
                if (isDestroyed || isFinishing) return@runOnUiThread
                busy = false
                val error = result.exceptionOrNull()
                val snapshot = result.getOrNull()
                when {
                    error != null -> {
                        if (tools.visibility != View.VISIBLE || error !is PanelFailure || cm.getNetworkCapabilities(current.network) == null) release()
                        note((error as? PanelFailure)?.reason ?: "Výsledek nelze potvrdit. Zkontroluj displej a SETUP.")
                    }
                    restart -> { release(); note(success) }
                    snapshot != null -> {
                        tools.visibility = View.VISIBLE
                        val summary = "WARP ${snapshot.optInt("warp")}  /  ${snapshot.optString("city")}"
                        if (success.isEmpty()) state.text = summary else note("$success  •  $summary")
                        val list = snapshot.getJSONArray("tasks")
                        if (tasks.tag == list.toString()) return@runOnUiThread
                        tasks.tag = list.toString()
                        tasks.removeAllViews()
                        for (i in 0 until list.length()) {
                            val item = list.optJSONObject(i) ?: continue
                            val title = item.optString("text")
                            val mark = if (item.optBoolean("done")) "✓" else "○"
                            button("$mark  $title",lilac,tasks) { command(Panel.command("toggle",index=i),list.toString()) }
                            button("Smazat úkol ${i+1}",red,tasks) {
                                confirm("Smazat úkol „$title“?") { command(Panel.command("del",index=i),list.toString()) }
                            }
                        }
                    }
                }
            }
        }
    }
    private fun command(data: Map<String,Any>, previous: String? = null) = perform("Příkaz přijat do fronty.") {
        if (previous != null || data["op"] == "add") {
            val list = status().getJSONArray("tasks")
            if (previous != null && previous != list.toString()) throw PanelFailure("Úkoly se změnily. Obnov stav.")
            if (data["op"] == "add" && list.length() >= 4) throw PanelFailure("Všechny čtyři úkoly jsou obsazené.")
        }
        request("command", JSONObject(data).toString().toByteArray(), expected = 202)
        Thread.sleep(650)
    }
    private fun pair(payload: String) {
        val off = payload == "off"
        perform(if (off) "Párování zrušeno." else "Klíč uložen. Po restartu zapni přenos na hlavní obrazovce.",true) {
            val result = request("comm",payload.toByteArray(),"text/plain")
            check(if (off) result == "OFF" else result.matches(Regex("[a-f0-9]{32}")))
            Prefs(applicationContext).bridgeEnabled = false
            BridgeService.stop(applicationContext)
            val store = SecretStore(applicationContext)
            if (off) store.remove(SecretStore.KEY)
            else if (!store.put(SecretStore.KEY,result)) throw PanelFailure("Deska se restartuje, ale telefon neuložil klíč. Opakuj párování.")
        }
    }
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode,resultCode,data)
        if (requestCode != 47 || resultCode != RESULT_OK) return
        val uri = data?.data ?: return
        if (uri.scheme != "content") return
        confirm("Odeslat vybraný firmware? Deska ověří podpis a při úspěchu se restartuje. Nevypínej napájení ani nezavírej aplikaci.") {
            note("Nahrávám firmware…")
            perform("Firmware přijat. Zkontroluj restart na displeji.",true) {
                val col = OpenableColumns.DISPLAY_NAME
                val name = contentResolver.query(uri,arrayOf(col),null,null,null)?.use { if (it.moveToFirst()) it.getString(0) else null }
                if (name?.endsWith(".ota47",true) != true) throw PanelFailure("Vyber soubor .ota47.")
                upload(contentResolver.openInputStream(uri)?.bounded(Panel.MAX) ?: throw PanelFailure("Soubor nelze otevřít."))
            }
        }
    }
    override fun onDestroy() {
        release(); worker.shutdown(); super.onDestroy()
    }
}