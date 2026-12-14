package cz.lcars47.communicator

import org.junit.Assert.*
import org.junit.Test

class MqttTest {
    @Test fun publishIsQos0NoRetain() {
        val payload = ByteArray(44) { it.toByte() }; val topic = "lcars47/deadbeef/phone"
        val p = MqttPacket.publish(topic, payload)
        assertEquals(0x30, p[0].toInt() and 0xFF)                 // PUBLISH, dup0 qos0 retain0
        assertEquals(2 + topic.length + 44, p[1].toInt())
        assertEquals(topic, String(p, 4, topic.length)); assertArrayEquals(payload, p.copyOfRange(p.size - 44, p.size))
    }
    @Test fun remainingLengthEncoding() {
        assertArrayEquals(byteArrayOf(0), MqttPacket.remainingLength(0))
        assertArrayEquals(byteArrayOf(0x7F), MqttPacket.remainingLength(127))
        assertArrayEquals(byteArrayOf(0x80.toByte(), 1), MqttPacket.remainingLength(128))
        assertArrayEquals(byteArrayOf(0xC1.toByte(), 2), MqttPacket.remainingLength(321))
    }
    @Test fun connectFlags() {
        assertEquals(0x02, MqttPacket.connect("c", "", "", 60)[9].toInt())          // clean session only
        assertEquals(0xC2, MqttPacket.connect("c", "u", "p", 60)[9].toInt() and 0xFF)
    }
    @Test fun noCredentialsOverPlaintext() {
        assertTrue(MqttPolicy.credentialsOk(false, "", ""))
        assertFalse(MqttPolicy.credentialsOk(false, "u", "p")); assertFalse(MqttPolicy.credentialsOk(false, "u", ""))
        assertTrue(MqttPolicy.credentialsOk(true, "u", "p")); assertFalse(MqttPolicy.credentialsOk(true, "", "p"))
    }
    @Test fun onlyLocalBrokers() {
        for (h in listOf("192.168.1.5", "10.0.0.1", "172.16.9.9", "172.31.0.1", "broker.local", "mqtt.lan", "nas", "fd12::1", "127.0.0.1")) assertTrue(h, MqttPolicy.isLocalHost(h))
        for (h in listOf("8.8.8.8", "172.32.0.1", "example.com", "broker.cz", "", "300.1.1.1", "2001:db8::1")) assertFalse(h, MqttPolicy.isLocalHost(h))
    }
}
