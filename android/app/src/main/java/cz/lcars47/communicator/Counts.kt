package cz.lcars47.communicator

import java.util.concurrent.CopyOnWriteArraySet

internal fun dashboardCounts(raw: IntArray, allowed: Set<AppSlot>, available: Boolean): Map<AppSlot, Int> =
    if (!available) emptyMap() else AppSlot.entries.filter { it in allowed }.associateWith { raw[it.ordinal] }

object CountEngine {
    private val index: Map<String, AppSlot> = buildMap { for (s in AppSlot.entries) for (p in s.packages) put(p, s) }
    fun slotFor(pkg: String): AppSlot? = index[pkg]

    /** Counts package names only; apps not in [allowed] are never counted. */
    fun count(packages: Iterable<String>, allowed: Set<AppSlot>): IntArray {
        val r = IntArray(AppSlot.entries.size)
        for (p in packages) { val s = index[p] ?: continue; if (s in allowed) r[s.ordinal]++ }
        return r
    }
}

/** In-memory only. Nothing here is ever persisted or logged. */
object CountStore {
    fun interface Listener { fun onCountsChanged() }

    private val lock = Any()
    private var raw = IntArray(AppSlot.entries.size)
    private var allowed: Set<AppSlot> = emptySet()
    private val listeners = CopyOnWriteArraySet<Listener>()

    fun addListener(l: Listener) { listeners.add(l) }
    fun removeListener(l: Listener) { listeners.remove(l) }

    private fun view(): IntArray = IntArray(raw.size) { i -> if (AppSlot.entries[i] in allowed) raw[i].coerceIn(0, Lcars.MAX_COUNT) else 0 }

    private fun mutate(block: () -> Unit) {
        var before = IntArray(0); var after = IntArray(0)
        synchronized(lock) { before = view(); block(); after = view() }
        if (!before.contentEquals(after)) for (l in listeners) l.onCountsChanged()
    }

    fun setAllowed(a: Set<AppSlot>) = mutate { allowed = a.toSet(); for (s in AppSlot.entries) if (s !in allowed) raw[s.ordinal] = 0 }
    fun setRaw(counts: IntArray) = mutate { raw = counts.copyOf(AppSlot.entries.size) }
    fun clear() = mutate { raw = IntArray(AppSlot.entries.size) }
    fun snapshot(): IntArray = synchronized(lock) { view() }
}