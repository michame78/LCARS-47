package cz.lcars47.communicator

import org.junit.Assert.*
import org.junit.Test

class LcarsCodecTest {
    @org.junit.Test fun remoteCommandVectorAndValidation() {
        val key = "000102030405060708090a0b0c0d0e0f".hexToBytes()
        val nonce = "a0a1a2a3a4a5a6a7a8a9aaab".hexToBytes()
        val expected = "000001a3185c507bf847010700000000"
        assertEquals(expected, RemoteCommandCodec.plaintext(1800000000123L, 7).toHex())
        val frame = RemoteCommandCodec.encode(key, 1800000000123L, 7, nonce)
        assertEquals(44, frame.size)
        val cipher = javax.crypto.Cipher.getInstance("AES/GCM/NoPadding")
        cipher.init(javax.crypto.Cipher.DECRYPT_MODE, javax.crypto.spec.SecretKeySpec(key, "AES"), javax.crypto.spec.GCMParameterSpec(128, nonce))
        assertEquals(expected, cipher.doFinal(frame, 12, 32).toHex())
        for (invalid in listOf(-1, 0, 18, 19, 40, 41, 256)) org.junit.Assert.assertThrows(IllegalArgumentException::class.java) {
            RemoteCommandCodec.plaintext(1, invalid)
        }
        assertEquals("0000000000000001f847010b00000000", RemoteCommandCodec.plaintext(1, 11).toHex())
        assertEquals("0000000000000001f847011400000000", RemoteCommandCodec.plaintext(1, 20).toHex())
        assertEquals("0000000000000001f847012700000000", RemoteCommandCodec.plaintext(1, 39).toHex())
    }
    @Test fun colorCommandsMatchFirmware() {
        val ids = AppSlot.entries.flatMap { slot -> (0..7).map { color -> colorCommand(slot,color) } }
        assertEquals((64..127).toList(), ids)
        assertEquals(118, colorCommand(AppSlot.PHONE,6))
        for (invalid in listOf(-1,8)) assertThrows(IllegalArgumentException::class.java) {
            colorCommand(AppSlot.OUTLOOK,invalid)
        }
    }
    @Test fun allRemoteIdsMatchFirmware() {
        for (cmd in 0..255) {
            val valid = cmd in 1..17 || cmd in 20..39 || cmd in 64..127
            assertEquals(valid, RemoteCommandCodec.isValid(cmd))
            if (valid) assertEquals(cmd, RemoteCommandCodec.plaintext(1, cmd)[11].toInt())
        }
    }
    private val keyHex = "000102030405060708090a0b0c0d0e0f"
    private val key = KeyUtil.parse(keyHex)!!
    private val nonce = "a0a1a2a3a4a5a6a7a8a9aaab".hexToBytes()
    private val counts = intArrayOf(3, 0, 12, 7, 0, 1, 2, 99)
    private val ts = 1_800_000_000_123L

    @Test fun testVectorMatchesIndependentJavaAndPythonGeneration() {
        val frame = LcarsCodec.encode(key, ts, counts, nonce)
        assertEquals(44, frame.size)
        assertEquals("a0a1a2a3a4a5a6a7a8a9aaabaa86391866d563718978b9074613b2039e50dd31fd4fcbc3c5c5f79cfef865b0", frame.toHex())
        assertEquals("000001a3185c507b03000c0700010263", LcarsCodec.plaintext(ts, counts).toHex())
        assertEquals("be45cb26", KeyUtil.id(key))
        assertEquals("lcars47/be45cb26/phone", KeyUtil.topic(KeyUtil.id(key)))
    }
    @Test fun roundTrip() {
        val d = LcarsCodec.decode(key, LcarsCodec.encode(key, ts, counts))!!
        assertEquals(ts, d.timestampMs); assertArrayEquals(counts, d.counts)
    }
    @Test fun randomNonceDiffers() {
        val a = LcarsCodec.encode(key, ts, counts); val b = LcarsCodec.encode(key, ts, counts)
        assertFalse(a.copyOfRange(0, 12).contentEquals(b.copyOfRange(0, 12))); assertFalse(a.contentEquals(b))
    }
    @Test fun tamperedOrWrongKeyRejected() {
        val frame = LcarsCodec.encode(key, ts, counts, nonce)
        for (i in intArrayOf(0, 12, 27, 43)) { val t = frame.copyOf(); t[i] = (t[i].toInt() xor 1).toByte(); assertNull(LcarsCodec.decode(key, t)) }
        assertNull(LcarsCodec.decode(ByteArray(16) { 9 }, frame)); assertNull(LcarsCodec.decode(key, frame.copyOf(43)))
    }
    @Test fun countsClampedAndBigEndianTimestamp() {
        val p = LcarsCodec.plaintext(0x0102030405060708L, intArrayOf(100, -5, 255, 99, 0, 1, 50, 98))
        assertEquals("0102030405060708", p.copyOfRange(0, 8).toHex())
        assertArrayEquals(intArrayOf(99, 0, 99, 99, 0, 1, 50, 98), IntArray(8) { p[8 + it].toInt() })
    }
    @Test(expected = IllegalArgumentException::class) fun needsEightCounts() { LcarsCodec.plaintext(1, IntArray(7)) }
    @Test fun keyParsingStrict() {
        assertNotNull(KeyUtil.parse("  000102030405060708090A0B0C0D0E0F "))
        assertNull(KeyUtil.parse("0001")); assertNull(KeyUtil.parse("zz0102030405060708090a0b0c0d0e0f")); assertNull(KeyUtil.parse("000102030405060708090a0b0c0d0e0f00"))
        assertEquals(KeyUtil.id(KeyUtil.parse("000102030405060708090A0B0C0D0E0F")!!), KeyUtil.id(key))
    }
    @Test fun monotonicClock() {
        val c = MonotonicClock(1000)
        assertEquals(2000, c.next(2000)); assertEquals(2001, c.next(2000)); assertEquals(2002, c.next(1500)); assertEquals(3000, c.next(3000))
    }
    @Test fun gattConstants() {
        assertEquals("47ca0001-1747-4000-8000-000000000047", Lcars.SERVICE_UUID)
        assertEquals("47ca0002-1747-4000-8000-000000000047", Lcars.CHAR_UUID)
        assertEquals(47, Lcars.MIN_MTU); assertTrue(Lcars.REQUEST_MTU >= 100)
    }
}