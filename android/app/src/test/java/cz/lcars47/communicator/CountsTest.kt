package cz.lcars47.communicator

import org.junit.Assert.*
import org.junit.Before
import org.junit.Test

class CountsTest {
    @Before fun reset() { CountStore.setAllowed(emptySet()); CountStore.clear() }
    private val all = AppSlot.entries.toSet()

    @Test fun dashboardNeverShowsRevokedCounts() {
        val raw = intArrayOf(3, 5, 0, 0, 0, 0, 0, 1)
        val allowed = setOf(AppSlot.WHATSAPP, AppSlot.CALENDAR, AppSlot.TEAMS)
        assertTrue(dashboardCounts(raw, allowed, false).isEmpty())
        assertEquals(mapOf(AppSlot.WHATSAPP to 3, AppSlot.TEAMS to 0, AppSlot.CALENDAR to 1),
            dashboardCounts(raw, allowed, true))
        assertTrue(dashboardCounts(raw, emptySet(), true).isEmpty())
    }

    @Test fun wireOrder() {
        assertEquals(listOf("WHATSAPP", "OUTLOOK", "TEAMS", "GMAIL", "MESSENGER", "TELEGRAM", "PHONE", "CALENDAR"), AppSlot.entries.map { it.name })
    }
    @Test fun mapsPackagesAndIgnoresUnknown() {
        val r = CountEngine.count(listOf("com.whatsapp", "com.whatsapp.w4b", "com.google.android.gm", "evil.app", "com.google.android.calendar"), all)
        assertArrayEquals(intArrayOf(2, 0, 0, 1, 0, 0, 0, 1), r)
    }
    @Test fun allowlistDefaultsToNothing() {
        assertArrayEquals(IntArray(8), CountEngine.count(listOf("com.whatsapp"), emptySet()))
        assertArrayEquals(intArrayOf(1, 0, 0, 0, 0, 0, 0, 0), CountEngine.count(listOf("com.whatsapp", "com.google.android.gm"), setOf(AppSlot.WHATSAPP)))
    }
    @Test fun storeClampsTo99AndClearsOnRemoval() {
        CountStore.setAllowed(all)
        CountStore.setRaw(intArrayOf(150, 2, 0, 0, 0, 0, 0, 0)); assertArrayEquals(intArrayOf(99, 2, 0, 0, 0, 0, 0, 0), CountStore.snapshot())
        CountStore.setRaw(intArrayOf(0, 1, 0, 0, 0, 0, 0, 0)); assertEquals(0, CountStore.snapshot()[0])
        CountStore.clear(); assertArrayEquals(IntArray(8), CountStore.snapshot())
    }
    @Test fun disablingToggleZerosThatApp() {
        CountStore.setAllowed(all); CountStore.setRaw(intArrayOf(4, 5, 0, 0, 0, 0, 0, 0))
        CountStore.setAllowed(all - AppSlot.OUTLOOK)
        assertArrayEquals(intArrayOf(4, 0, 0, 0, 0, 0, 0, 0), CountStore.snapshot())
        CountStore.setAllowed(all); assertEquals(0, CountStore.snapshot()[1]) // not resurrected without a fresh count
    }
    @Test fun notifiesOnlyOnChange() {
        var n = 0; val l = CountStore.Listener { n++ }; CountStore.addListener(l)
        CountStore.setAllowed(all); CountStore.setRaw(intArrayOf(1, 0, 0, 0, 0, 0, 0, 0)); CountStore.setRaw(intArrayOf(1, 0, 0, 0, 0, 0, 0, 0))
        assertEquals(1, n); CountStore.removeListener(l)
    }
}