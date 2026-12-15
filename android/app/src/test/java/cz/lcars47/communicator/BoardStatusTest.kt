package cz.lcars47.communicator

import org.junit.Assert.*
import org.junit.Test

class BoardStatusTest {
    @Test fun resultIsNotInferredFromTransport() {
        assertEquals("", commandLabel(0, 0, 0, 0))
        assertEquals("Čekám na ESP · 03", commandLabel(3, 0, 1, 0))
        assertEquals("Bez potvrzení · 17", commandLabel(0, 17, 1, 0))
        assertEquals("Provedeno · 03", commandLabel(0, 0, 3, 0))
        assertEquals("Blokováno · 01", commandLabel(0, 0, 1, 1))
        assertEquals("Chyba uložení · 39", commandLabel(0, 0, 39, 2))
    }
    @Test fun visiblePageRespectsDeskOverlay() {
        assertEquals("ASTRO", visiblePage(2, 0))
        assertEquals("Stolní hodiny", visiblePage(2, 3))
        assertEquals("Další panel", visiblePage(2, 255))
    }
}
