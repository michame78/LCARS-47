package cz.lcars47.communicator

import java.nio.ByteBuffer
import java.security.GeneralSecurityException
import javax.crypto.Cipher
import javax.crypto.spec.GCMParameterSpec
import javax.crypto.spec.SecretKeySpec

/** Validated device reply (read of the same characteristic after a successful write). receivedAt = SystemClock.elapsedRealtime(). */
class DeviceReply(
    val cmd: Int, val result: Int, val page: Int, val overlay: Int,
    val brightness: Int, val flags: Int, val theme: Int, val desk: Int,
    val receivedAt: Long
) {
    val sound: Boolean get() = flags and 1 != 0
    val night: Boolean get() = flags and 2 != 0
    val auto: Boolean get() = flags and 4 != 0
    val ok: Boolean get() = result == RESULT_OK

    companion object { const val RESULT_OK = 0; const val RESULT_BLOCKED = 1; const val RESULT_NVS = 2 }
}

/**
 * Reply frame: nonce(12, random, device) || AES-128-GCM ciphertext(16) || tag(16), same key as the request.
 * AAD = ASCII "R83!" || nonce of the original write (exactly 16 bytes).
 * Plaintext (big endian): ts(8) cmd result page overlay brightness flags theme desk.
 */
object DeviceReplyCodec {
    private val AAD_MAGIC = "R83!".toByteArray(Charsets.US_ASCII)

    fun aad(requestNonce: ByteArray): ByteArray {
        require(requestNonce.size == Lcars.NONCE_SIZE)
        return AAD_MAGIC + requestNonce
    }

    fun inRange(cmd: Int, result: Int, page: Int, overlay: Int, brightness: Int, flags: Int, theme: Int, desk: Int): Boolean =
        cmd in 0..255 && result in 0..2 && page in 0..6 && overlay in 0..255 &&
            brightness in 10..100 && flags in 0..7 && theme in 0..6 && desk in 0..2

    /** Used by tests / simulators; the app itself only decodes. */
    fun encode(key: ByteArray, requestNonce: ByteArray, requestTs: Long, cmd: Int, result: Int, page: Int, overlay: Int,
               brightness: Int, flags: Int, theme: Int, desk: Int, replyNonce: ByteArray = LcarsCodec.randomNonce()): ByteArray {
        require(key.size == 16 && replyNonce.size == Lcars.NONCE_SIZE)
        val pt = ByteBuffer.allocate(Lcars.PLAIN_SIZE).putLong(requestTs)
            .put(cmd.toByte()).put(result.toByte()).put(page.toByte()).put(overlay.toByte())
            .put(brightness.toByte()).put(flags.toByte()).put(theme.toByte()).put(desk.toByte()).array()
        val c = Cipher.getInstance("AES/GCM/NoPadding")
        c.init(Cipher.ENCRYPT_MODE, SecretKeySpec(key, "AES"), GCMParameterSpec(128, replyNonce))
        c.updateAAD(aad(requestNonce))
        return replyNonce + c.doFinal(pt)
    }

    /** Returns null for anything that is not an authentic, matching (timestamp + cmd), in-range reply to THIS write. */
    fun decode(key: ByteArray, frame: ByteArray?, requestNonce: ByteArray, requestTs: Long, expectedCmd: Int, receivedAt: Long): DeviceReply? {
        if (frame == null || frame.size != Lcars.FRAME_SIZE || key.size != 16 || requestNonce.size != Lcars.NONCE_SIZE) return null
        if (frame.copyOfRange(0, Lcars.NONCE_SIZE).contentEquals(requestNonce)) return null // echo of our own write
        val p = try {
            val c = Cipher.getInstance("AES/GCM/NoPadding")
            c.init(Cipher.DECRYPT_MODE, SecretKeySpec(key, "AES"), GCMParameterSpec(128, frame, 0, Lcars.NONCE_SIZE))
            c.updateAAD(aad(requestNonce))
            c.doFinal(frame, Lcars.NONCE_SIZE, frame.size - Lcars.NONCE_SIZE)
        } catch (e: GeneralSecurityException) { return null }
        if (p.size != Lcars.PLAIN_SIZE) return null
        val bb = ByteBuffer.wrap(p)
        val ts = bb.long
        val v = IntArray(8) { bb.get().toInt() and 0xFF }
        if (ts != requestTs || v[0] != expectedCmd) return null
        if (!inRange(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7])) return null
        return DeviceReply(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], receivedAt)
    }
}

enum class ReplyOutcome { CONFIRMED, UNSUPPORTED, NO_REPLY }

/** Read schedule after a successful write: first read ~300 ms, on a stale answer max 3 more reads, all within 3 s of the write ack. Never re-sends the command. */
class ReplyPoller(private val ackAt: Long) {
    companion object {
        const val FIRST_DELAY_MS = 300L
        const val INTERVAL_MS = 700L
        const val MAX_EXTRA_READS = 3
        const val WINDOW_MS = 3000L
        const val MAX_READ_TIMEOUT_MS = 2000L
        const val MIN_READ_TIMEOUT_MS = 500L
    }
    var extraReads = 0; private set
    /** Delay before the next read after a stale answer, or null = give up. */
    fun onStale(now: Long): Long? {
        if (extraReads >= MAX_EXTRA_READS || now + INTERVAL_MS - ackAt > WINDOW_MS) return null
        extraReads++; return INTERVAL_MS
    }
    fun readTimeoutMs(now: Long): Long = (ackAt + WINDOW_MS - now).coerceIn(MIN_READ_TIMEOUT_MS, MAX_READ_TIMEOUT_MS)
}

/** Merges count changes requested while the link is busy into one send after it goes idle. */
class SendGate {
    private var dirty = false
    /** true = send now; false = deferred (remembered). */
    @Synchronized fun request(busy: Boolean): Boolean { if (busy) { dirty = true; return false }; dirty = false; return true }
    /** true = a deferred change is waiting, send a fresh snapshot now. */
    @Synchronized fun onIdle(): Boolean { val d = dirty; dirty = false; return d }
    @Synchronized fun clear() { dirty = false }
}
