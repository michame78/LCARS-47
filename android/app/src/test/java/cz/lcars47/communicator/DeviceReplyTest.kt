package cz.lcars47.communicator

import org.junit.Assert.*
import org.junit.Test
import java.nio.ByteBuffer
import javax.crypto.Cipher
import javax.crypto.spec.GCMParameterSpec
import javax.crypto.spec.SecretKeySpec

class DeviceReplyTest {
    private val key = "000102030405060708090a0b0c0d0e0f".hexToBytes()
    private val reqNonce = "a0a1a2a3a4a5a6a7a8a9aaab".hexToBytes()
    private val repNonce = "b0b1b2b3b4b5b6b7b8b9babb".hexToBytes()
    private val ts = 1_800_000_000_123L

    private fun frame(cmd: Int = 0, result: Int = 0, page: Int = 3, overlay: Int = 200, br: Int = 55, flags: Int = 5, theme: Int = 6, desk: Int = 2,
                      t: Long = ts, k: ByteArray = key, n: ByteArray = reqNonce) =
        DeviceReplyCodec.encode(k, n, t, cmd, result, page, overlay, br, flags, theme, desk, repNonce)
    private fun dec(f: ByteArray?, cmd: Int = 0, n: ByteArray = reqNonce, t: Long = ts) = DeviceReplyCodec.decode(key, f, n, t, cmd, 42L)

    @Test fun aadIsExactly16BytesMagicPlusRequestNonce() {
        val aad = DeviceReplyCodec.aad(reqNonce)
        assertEquals(16, aad.size)
        assertEquals("52383321" + reqNonce.toHex(), aad.toHex())
    }

    @Test fun independentDecryptionMatchesBigEndianLayout() {
        val f = frame(cmd = 7, result = 1, page = 6, overlay = 255, br = 100, flags = 7, theme = 0, desk = 1)
        assertEquals(44, f.size)
        assertEquals(repNonce.toHex(), f.copyOfRange(0, 12).toHex())
        val c = Cipher.getInstance("AES/GCM/NoPadding")
        c.init(Cipher.DECRYPT_MODE, SecretKeySpec(key, "AES"), GCMParameterSpec(128, repNonce))
        c.updateAAD("R83!".toByteArray(Charsets.US_ASCII) + reqNonce)
        assertEquals("000001a3185c507b" + "07" + "01" + "06" + "ff" + "64" + "07" + "00" + "01", c.doFinal(f, 12, 32).toHex())
        val r = dec(f, cmd = 7)!!
        assertEquals(listOf(7, 1, 6, 255, 100, 7, 0, 1), listOf(r.cmd, r.result, r.page, r.overlay, r.brightness, r.flags, r.theme, r.desk))
        assertEquals(42L, r.receivedAt)
        assertTrue(r.sound && r.night && r.auto && !r.ok)
    }

    @Test fun countsReplyDecodes() {
        val r = dec(frame())!!
        assertEquals(0, r.cmd); assertTrue(r.ok); assertEquals(3, r.page); assertEquals(5, r.flags)
    }

    @Test fun rejectsWrongKeyTamperWrongAadSizeAndEcho() {
        val good = frame()
        assertNull(DeviceReplyCodec.decode("ffffffffffffffffffffffffffffffff".hexToBytes(), good, reqNonce, ts, 0, 0))
        for (i in good.indices) { val b = good.copyOf(); b[i] = (b[i].toInt() xor 1).toByte(); assertNull("byte $i", dec(b)) }
        assertNull(dec(good, n = "000000000000000000000000".hexToBytes()))        // reply for another write (stale)
        assertNull(dec(null)); assertNull(dec(good.copyOf(43))); assertNull(dec(good + 0))
        assertNull(dec(ByteArray(44)))
        // the written frame read back (echo) must never validate
        assertNull(dec(LcarsCodec.encode(key, ts, IntArray(8), reqNonce)))
    }

    @Test fun rejectsTimestampAndCmdMismatchEvenWithValidTag() {
        assertNull(dec(frame(t = ts - 1)))
        assertNull(dec(frame(t = ts + 1)))
        assertNull(dec(frame(cmd = 7), cmd = 0))
        assertNull(dec(frame(cmd = 0), cmd = 7))
        assertNotNull(dec(frame(cmd = 39), cmd = 39))
    }

    @Test fun rangesEnforcedAtBoundaries() {
        assertNotNull(dec(frame(result = 0, page = 0, overlay = 0, br = 10, flags = 0, theme = 0, desk = 0)))
        assertNotNull(dec(frame(result = 2, page = 6, overlay = 255, br = 100, flags = 7, theme = 6, desk = 2)))
        assertNull(dec(frame(result = 3)))
        assertNull(dec(frame(page = 7)))
        assertNull(dec(frame(br = 9)))
        assertNull(dec(frame(br = 101)))
        assertNull(dec(frame(flags = 8)))
        assertNull(dec(frame(theme = 7)))
        assertNull(dec(frame(desk = 3)))
        assertNull(dec(frame(page = 255)))
    }

    @Test fun pollerAllowsThreeExtraReadsInsideThreeSeconds() {
        val p = ReplyPoller(ackAt = 1000)
        assertEquals(300L, ReplyPoller.FIRST_DELAY_MS)
        assertEquals(700L, p.onStale(1350)); assertEquals(700L, p.onStale(2100)); assertEquals(700L, p.onStale(2800))
        assertNull(p.onStale(3500))
        assertEquals(3, p.extraReads)
        val late = ReplyPoller(1000)
        assertNull(late.onStale(3400)) // next read would start after the 3 s window
        assertEquals(500L, ReplyPoller(1000).readTimeoutMs(3900))
        assertEquals(2000L, ReplyPoller(1000).readTimeoutMs(1300))
    }

    @Test fun gateMergesChangesWhileBusyAndSendsOnceWhenIdle() {
        val g = SendGate()
        assertTrue(g.request(busy = false))
        assertFalse(g.request(busy = true)); assertFalse(g.request(busy = true))
        assertTrue(g.onIdle()); assertFalse(g.onIdle())
        assertFalse(g.request(true)); g.clear(); assertFalse(g.onIdle())
        assertFalse(g.request(true)); assertTrue(g.request(false)); assertFalse(g.onIdle())
    }

    private fun rep(cmd: Int, result: Int = 0, at: Long = 1) = DeviceReply(cmd, result, 1, 0, 50, 0, 0, 0, at)

    @Test fun statusTracksPendingConfirmedUnconfirmedAndResets() {
        BridgeStatus.resetAll()
        BridgeStatus.beginRequest(7)
        assertEquals(7, BridgeStatus.pendingCmd); assertEquals(0, BridgeStatus.unconfirmedCmd)
        val r7 = rep(7, at = 10); BridgeStatus.confirm(r7)
        assertEquals(0, BridgeStatus.pendingCmd); assertSame(r7, BridgeStatus.reply); assertSame(r7, BridgeStatus.lastCommand)
        BridgeStatus.beginRequest(0); assertTrue(BridgeStatus.pendingCounts)
        val r0 = rep(0, at = 20); BridgeStatus.confirm(r0)
        assertSame(r0, BridgeStatus.reply); assertSame(r7, BridgeStatus.lastCommand); assertFalse(BridgeStatus.pendingCounts)
        BridgeStatus.beginRequest(9); BridgeStatus.failRequest(legacy = false)
        assertEquals(0, BridgeStatus.pendingCmd); assertEquals(9, BridgeStatus.unconfirmedCmd); assertSame(r7, BridgeStatus.lastCommand)
        BridgeStatus.beginRequest(0); BridgeStatus.failRequest(legacy = true)
        assertTrue(BridgeStatus.unconfirmedCounts); assertTrue(BridgeStatus.legacyFw)
        BridgeStatus.beginRequest(11); BridgeStatus.resetLink() // disconnect: in-flight becomes unconfirmed, replies dropped
        assertNull(BridgeStatus.reply); assertNull(BridgeStatus.lastCommand)
        assertEquals(0, BridgeStatus.pendingCmd); assertEquals(11, BridgeStatus.unconfirmedCmd)
        BridgeStatus.onLinkReady(); assertEquals(0, BridgeStatus.unconfirmedCmd); assertFalse(BridgeStatus.unconfirmedCounts)
        BridgeStatus.confirm(rep(5)); BridgeStatus.resetAll()
        assertNull(BridgeStatus.reply); assertNull(BridgeStatus.lastCommand)
    }

    @Test fun confirmedResultKeepsFailureVisible() {
        BridgeStatus.resetAll(); BridgeStatus.beginRequest(4); BridgeStatus.confirm(rep(4, result = 1))
        assertEquals(1, BridgeStatus.lastCommand!!.result); assertEquals(0, BridgeStatus.unconfirmedCmd)
    }
}
