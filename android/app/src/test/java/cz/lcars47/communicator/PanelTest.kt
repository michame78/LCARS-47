package cz.lcars47.communicator
import org.junit.Test
import org.junit.Assert.*
class PanelTest {
    @Test fun wifiOnly() { assertEquals(setOf("op","ssid","pass"),Panel.config("wifi","12345678","","","").keys) }
    @Test fun cityOnly() { val c=Panel.config("","","Praha","50,1","14"); assertEquals(50.1,c["lat"]); assertFalse(c.containsKey("pass")) }
    @Test fun invalidSettings() {
        for (lat in listOf("","NaN","91","Infinity")) assertTrue(runCatching{Panel.config("","","X",lat,"0")}.isFailure)
        assertTrue(runCatching{Panel.config("","","","","")}.isFailure)
        assertTrue(runCatching{Panel.config("síť","short","","","")}.isFailure)
    }
    @Test fun bytes() { assertTrue(runCatching{Panel.command("add","ř".repeat(24))}.isFailure); assertEquals("a",Panel.command("message"," a ")["body"]) }
    @Test fun index() { assertEquals(3, Panel.command("toggle",index=3)["value"]); assertTrue(runCatching{Panel.command("del",index=4)}.isFailure) }
    @Test fun broker() { assertEquals("pair:",Panel.pair("")); assertEquals("pair:172.16.0.1",Panel.pair("172.16.0.1")); for(ip in listOf("172.32.0.1","10.0.0.256","localhost","8.8.8.8")) assertTrue(runCatching{Panel.pair(ip)}.isFailure) }
    @Test fun ota() { val b="LC47OTA1".toByteArray()+ByteArray(4280); assertTrue(Panel.image(b)); b[0]=0; assertFalse(Panel.image(b)); assertFalse(Panel.image(byteArrayOf())) }
}
