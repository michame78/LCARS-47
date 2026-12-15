package cz.lcars47.communicator

import java.nio.ByteBuffer
import java.security.GeneralSecurityException
import java.security.MessageDigest
import java.security.SecureRandom
import javax.crypto.Cipher
import javax.crypto.spec.GCMParameterSpec
import javax.crypto.spec.SecretKeySpec

/** Wire order of the eight counters. Ordinal == position in the plaintext. */
enum class AppSlot(val packages: List<String>) {
    WHATSAPP(listOf("com.whatsapp", "com.whatsapp.w4b")),
    OUTLOOK(listOf("com.microsoft.office.outlook")),
    TEAMS(listOf("com.microsoft.teams")),
    GMAIL(listOf("com.google.android.gm")),
    MESSENGER(listOf("com.facebook.orca")),
    TELEGRAM(listOf("org.telegram.messenger", "org.telegram.messenger.web", "org.thunderdog.challegram")),
    PHONE(listOf("com.google.android.dialer", "com.android.dialer", "com.samsung.android.dialer", "com.android.server.telecom", "com.android.phone")),
    CALENDAR(listOf("com.google.android.calendar", "com.samsung.android.calendar", "com.android.calendar"));
}

object Lcars {
    const val SERVICE_UUID = "47ca0001-1747-4000-8000-000000000047"
    const val CHAR_UUID = "47ca0002-1747-4000-8000-000000000047"
    const val DEVICE_NAME = "LCARS47"
    const val NONCE_SIZE = 12
    const val PLAIN_SIZE = 16
    const val FRAME_SIZE = 44
    const val MIN_MTU = 47          // 44 byte payload + 3 byte ATT header
    const val REQUEST_MTU = 185
    const val MAX_COUNT = 99
}

fun ByteArray.toHex(): String {
    val sb = StringBuilder(size * 2)
    for (b in this) { val v = b.toInt() and 0xFF; sb.append("0123456789abcdef"[v shr 4]).append("0123456789abcdef"[v and 15]) }
    return sb.toString()
}

fun String.hexToBytes(): ByteArray {
    require(length % 2 == 0)
    return ByteArray(length / 2) { ((Character.digit(this[it * 2], 16) shl 4) or Character.digit(this[it * 2 + 1], 16)).toByte() }
}

object KeyUtil {
    /** Strict: exactly 32 hex chars (surrounding whitespace ignored). Returns 16 raw bytes or null. */
    fun parse(input: String): ByteArray? {
        val s = input.trim()
        if (s.length != 32) return null
        for (c in s) if (Character.digit(c, 16) < 0 || c.code > 127) return null
        return s.hexToBytes()
    }
    /** First 8 lowercase hex digits of SHA-256(raw key). */
    fun id(key: ByteArray): String = MessageDigest.getInstance("SHA-256").digest(key).toHex().substring(0, 8)
    fun topic(id: String): String = "lcars47/$id/phone"
}

class MonotonicClock(private var last: Long = 0L) {
    @Synchronized fun next(nowMs: Long): Long { val v = if (nowMs > last) nowMs else last + 1; last = v; return v }
}

object LcarsCodec {
    private val rng = SecureRandom()
    class Decoded(val timestampMs: Long, val counts: IntArray)

    fun randomNonce(): ByteArray = ByteArray(Lcars.NONCE_SIZE).also { rng.nextBytes(it) }

    fun plaintext(timestampMs: Long, counts: IntArray): ByteArray {
        require(counts.size == AppSlot.entries.size) { "need 8 counts" }
        require(timestampMs >= 0)
        val b = ByteBuffer.allocate(Lcars.PLAIN_SIZE) // big endian
        b.putLong(timestampMs)
        for (c in counts) b.put(c.coerceIn(0, Lcars.MAX_COUNT).toByte())
        return b.array()
    }

    /** nonce(12) || AES-128-GCM ciphertext(16) || tag(16), no AAD. */
    fun encode(key: ByteArray, timestampMs: Long, counts: IntArray, nonce: ByteArray = randomNonce()): ByteArray {
        require(key.size == 16 && nonce.size == Lcars.NONCE_SIZE)
        val c = Cipher.getInstance("AES/GCM/NoPadding")
        c.init(Cipher.ENCRYPT_MODE, SecretKeySpec(key, "AES"), GCMParameterSpec(128, nonce))
        val ct = c.doFinal(plaintext(timestampMs, counts))
        check(ct.size == Lcars.PLAIN_SIZE + 16)
        return nonce + ct
    }

    fun decode(key: ByteArray, frame: ByteArray): Decoded? {
        if (frame.size != Lcars.FRAME_SIZE) return null
        return try {
            val c = Cipher.getInstance("AES/GCM/NoPadding")
            c.init(Cipher.DECRYPT_MODE, SecretKeySpec(key, "AES"), GCMParameterSpec(128, frame, 0, Lcars.NONCE_SIZE))
            val p = c.doFinal(frame, Lcars.NONCE_SIZE, frame.size - Lcars.NONCE_SIZE)
            val bb = ByteBuffer.wrap(p)
            val ts = bb.long
            Decoded(ts, IntArray(8) { bb.get().toInt() and 0xFF })
        } catch (e: GeneralSecurityException) { null }
    }
}

internal fun colorCommand(slot: AppSlot, color: Int): Int {
    require(color in 0..7)
    return 64 + slot.ordinal * 8 + color
}

object RemoteCommandCodec {
    fun isValid(command: Int): Boolean = command in 1..17 || command in 20..39 || command in 64..127
    fun plaintext(timestampMs: Long, command: Int): ByteArray {
        require(timestampMs >= 0 && isValid(command))
        return ByteBuffer.allocate(Lcars.PLAIN_SIZE).putLong(timestampMs)
            .put(byteArrayOf(0xF8.toByte(), 0x47, 1, command.toByte(), 0, 0, 0, 0)).array()
    }
    fun encode(key: ByteArray, timestampMs: Long, command: Int, nonce: ByteArray = LcarsCodec.randomNonce()): ByteArray {
        require(key.size == 16 && nonce.size == Lcars.NONCE_SIZE)
        val cipher = Cipher.getInstance("AES/GCM/NoPadding")
        cipher.init(Cipher.ENCRYPT_MODE, SecretKeySpec(key, "AES"), GCMParameterSpec(128, nonce))
        return nonce + cipher.doFinal(plaintext(timestampMs, command))
    }
}