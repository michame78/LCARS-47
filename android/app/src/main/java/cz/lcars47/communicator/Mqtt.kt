package cz.lcars47.communicator

import android.net.Network
import java.io.DataInputStream
import java.io.IOException
import java.io.OutputStream
import java.net.InetSocketAddress
import java.net.Socket
import javax.net.ssl.SSLSocket
import javax.net.ssl.SSLSocketFactory

data class MqttConfig(val host: String, val port: Int, val tls: Boolean, val user: String, val pass: String)

object MqttPolicy {
    /** No credentials over plaintext. A password needs a username (MQTT 3.1.1). */
    fun credentialsOk(tls: Boolean, user: String, pass: String): Boolean =
        if (user.isEmpty() && pass.isEmpty()) true else tls && user.isNotEmpty()
    fun credentialsOk(c: MqttConfig) = credentialsOk(c.tls, c.user, c.pass)

    /** Private / link-local / loopback / local-name brokers only. */
    fun isLocalHost(host: String): Boolean {
        val h = host.trim().lowercase()
        if (h.isEmpty()) return false
        val v4 = Regex("^(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})$").matchEntire(h)
        if (v4 != null) {
            val o = v4.groupValues.drop(1).map { it.toInt() }
            if (o.any { it > 255 }) return false
            return o[0] == 10 || (o[0] == 172 && o[1] in 16..31) || (o[0] == 192 && o[1] == 168) || (o[0] == 169 && o[1] == 254) || o[0] == 127
        }
        if (h.contains(':')) return h == "::1" || h.startsWith("fe80:") || h.startsWith("fc") || h.startsWith("fd")
        return h == "localhost" || h.endsWith(".local") || h.endsWith(".lan") || h.endsWith(".home.arpa") || !h.contains('.')
    }
}

object MqttPacket {
    fun remainingLength(n: Int): ByteArray {
        val out = ArrayList<Byte>(); var x = n
        do { var d = x % 128; x /= 128; if (x > 0) d = d or 0x80; out.add(d.toByte()) } while (x > 0)
        return out.toByteArray()
    }
    private fun utf(s: String): ByteArray { val b = s.toByteArray(Charsets.UTF_8); return byteArrayOf((b.size shr 8).toByte(), b.size.toByte()) + b }

    fun connect(clientId: String, user: String, pass: String, keepAliveSec: Int): ByteArray {
        var flags = 0x02 // clean session
        if (user.isNotEmpty()) flags = flags or 0x80
        if (pass.isNotEmpty()) flags = flags or 0x40
        var body = utf("MQTT") + byteArrayOf(4, flags.toByte(), (keepAliveSec shr 8).toByte(), keepAliveSec.toByte()) + utf(clientId)
        if (user.isNotEmpty()) body += utf(user)
        if (pass.isNotEmpty()) body += utf(pass)
        return byteArrayOf(0x10) + remainingLength(body.size) + body
    }

    /** QoS 0, retain 0, dup 0 -> fixed header 0x30. */
    fun publish(topic: String, payload: ByteArray): ByteArray {
        val t = utf(topic)
        return byteArrayOf(0x30) + remainingLength(t.size + payload.size) + t + payload
    }
}

class MqttPublisher(private val cfg: MqttConfig, private val clientId: String, val network: Network?) {
    private var sock: Socket? = null
    private var out: OutputStream? = null

    @Synchronized fun publish(topic: String, payload: ByteArray): Boolean {
        if (!MqttPolicy.credentialsOk(cfg)) return false
        return try {
            if (sock == null) open()
            out!!.write(MqttPacket.publish(topic, payload)); out!!.flush(); true
        } catch (e: IOException) { close(); false }
        catch (e: RuntimeException) { close(); false }
    }

    private fun open() {
        val plain = network?.socketFactory?.createSocket() ?: Socket()
        try {
            plain.connect(InetSocketAddress(cfg.host, cfg.port), 5000)
            plain.soTimeout = 5000; plain.tcpNoDelay = true
            val s: Socket = if (cfg.tls) {
                val ss = (SSLSocketFactory.getDefault() as SSLSocketFactory).createSocket(plain, cfg.host, cfg.port, true) as SSLSocket
                val p = ss.sslParameters; p.endpointIdentificationAlgorithm = "HTTPS"; ss.sslParameters = p
                ss.startHandshake(); ss
            } else plain
            val o = s.getOutputStream()
            o.write(MqttPacket.connect(clientId, cfg.user, cfg.pass, 60)); o.flush()
            val ack = ByteArray(4); DataInputStream(s.getInputStream()).readFully(ack)
            if (ack[0] != 0x20.toByte() || ack[3] != 0.toByte()) throw IOException("connack")
            sock = s; out = o
        } catch (e: Exception) {
            try { plain.close() } catch (_: IOException) {}
            if (e is IOException) throw e else throw IOException("mqtt open")
        }
    }

    @Synchronized fun close() {
        try { out?.write(byteArrayOf(0xE0.toByte(), 0)) } catch (_: Exception) {}
        try { sock?.close() } catch (_: Exception) {}
        sock = null; out = null
    }
}
