package cz.lcars47.communicator

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.os.Build
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/** Non-secret, opt-in settings. Everything defaults to OFF. */
class Prefs(ctx: Context) {
    private val sp = ctx.applicationContext.getSharedPreferences("lcars_prefs", Context.MODE_PRIVATE)
    var bridgeEnabled: Boolean get() = sp.getBoolean("bridge", false); set(v) { sp.edit().putBoolean("bridge", v).apply() }
    var notifOptIn: Boolean get() = sp.getBoolean("notif_optin", false); set(v) { sp.edit().putBoolean("notif_optin", v).apply() }
    var mqttEnabled: Boolean get() = sp.getBoolean("mqtt", false); set(v) { sp.edit().putBoolean("mqtt", v).apply() }
    var mqttHost: String get() = sp.getString("mqtt_host", "") ?: ""; set(v) { sp.edit().putString("mqtt_host", v).apply() }
    var mqttPort: Int get() = sp.getInt("mqtt_port", 8883); set(v) { sp.edit().putInt("mqtt_port", v).apply() }
    var mqttTls: Boolean get() = sp.getBoolean("mqtt_tls", true); set(v) { sp.edit().putBoolean("mqtt_tls", v).apply() }
    var mqttUser: String get() = sp.getString("mqtt_user", "") ?: ""; set(v) { sp.edit().putString("mqtt_user", v).apply() }
    var lastTs: Long get() = sp.getLong("last_ts", 0L); set(v) { sp.edit().putLong("last_ts", v).apply() }
    fun isAllowed(s: AppSlot) = sp.getBoolean("allow_" + s.name, false)
    fun setAllowed(s: AppSlot, v: Boolean) { sp.edit().putBoolean("allow_" + s.name, v).apply() }
    fun allowedSlots(): Set<AppSlot> = AppSlot.entries.filter { isAllowed(it) }.toSet()
    fun clearAll() { sp.edit().clear().commit() }
}

/** Secrets are AES-256-GCM encrypted with a non-exportable Android Keystore key before touching disk. */
class SecretStore(ctx: Context) {
    companion object { const val KEY = "lcars_key"; const val MQTT_PASS = "mqtt_pass"; private const val ALIAS = "lcars47_wrap_v1" }
    private val sp = ctx.applicationContext.getSharedPreferences("lcars_secrets", Context.MODE_PRIVATE)

    private fun wrapKey(): SecretKey {
        val ks = KeyStore.getInstance("AndroidKeyStore"); ks.load(null)
        (ks.getKey(ALIAS, null) as? SecretKey)?.let { return it }
        val g = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore")
        g.init(KeyGenParameterSpec.Builder(ALIAS, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).setKeySize(256).build())
        return g.generateKey()
    }

    fun put(name: String, value: String): Boolean = try {
        val c = Cipher.getInstance("AES/GCM/NoPadding"); c.init(Cipher.ENCRYPT_MODE, wrapKey())
        c.updateAAD(name.toByteArray())
        val blob = c.iv + c.doFinal(value.toByteArray(Charsets.UTF_8))
        sp.edit().putString(name, Base64.encodeToString(blob, Base64.NO_WRAP)).commit()
    } catch (e: Exception) { false }

    fun get(name: String): String? = try {
        val s = sp.getString(name, null)
        if (s == null) null else {
            val blob = Base64.decode(s, Base64.NO_WRAP)
            val c = Cipher.getInstance("AES/GCM/NoPadding")
            c.init(Cipher.DECRYPT_MODE, wrapKey(), GCMParameterSpec(128, blob, 0, 12))
            c.updateAAD(name.toByteArray())
            String(c.doFinal(blob, 12, blob.size - 12), Charsets.UTF_8)
        }
    } catch (e: Exception) { null }

    fun has(name: String) = sp.contains(name)
    fun remove(name: String) { sp.edit().remove(name).commit() }
    fun clearAll() {
        sp.edit().clear().commit()
        try { val ks = KeyStore.getInstance("AndroidKeyStore"); ks.load(null); ks.deleteEntry(ALIAS) } catch (_: Exception) {}
    }
}

object Perms {
    private fun required(): List<String> {
        val l = ArrayList<String>()
        if (Build.VERSION.SDK_INT >= 31) { l.add(Manifest.permission.BLUETOOTH_SCAN); l.add(Manifest.permission.BLUETOOTH_CONNECT) }
        else l.add(Manifest.permission.ACCESS_FINE_LOCATION)
        return l
    }
    fun missingBle(ctx: Context): List<String> = required().filter { ctx.checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }
    /** Bluetooth permissions plus (API 33+) the optional notification permission for the foreground notice. */
    fun toRequest(ctx: Context): List<String> {
        val l = missingBle(ctx).toMutableList()
        if (Build.VERSION.SDK_INT >= 33 && ctx.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) l.add(Manifest.permission.POST_NOTIFICATIONS)
        return l
    }
}

object NetUtil {
    /** Wi-Fi, unmetered, not VPN. Returns the network so the socket can be bound to it. */
    @Suppress("DEPRECATION")
    fun trustedWifi(ctx: Context): Network? {
        val cm = ctx.getSystemService(ConnectivityManager::class.java) ?: return null
        for (n in cm.allNetworks) {
            val c = cm.getNetworkCapabilities(n) ?: continue
            if (c.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) && c.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED)
                && !c.hasTransport(NetworkCapabilities.TRANSPORT_VPN)) return n
        }
        return null
    }
}
