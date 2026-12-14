from pathlib import Path
import unittest,re
root=Path(__file__).parent/'WaveshareDeskBot'
def source(name):return (root/(name+'.cpp')).read_text(encoding='utf8')
class Check(unittest.TestCase):
 def test_no_default(self):
  self.assertFalse(re.search(r'wifi(?:Pass|Ssid)\[\d+\]\s*=\s*"[^"]+', (root/'DeskBotState.h').read_text()))
  self.assertFalse(re.search(r'getString\("(?:pass|ssid)",\s*"[^"]+',source('DeskBotState')))
 def test_private(self):
  s=source('DeskBotWeb');self.assertFalse(any(t in s for t in ['setInsecure','innerHTML','Bearer ','softAP("LCARS-Setup");','gRuntime.','gConfig.']))
  for token in ['setCACert','WIFI_AP','esp_fill_random','X-LCARS','xQueue','WIFI_STA','pdMS_TO_TICKS']:self.assertIn(token,s)
 def test_display(self):
  s=source('DeskBotUi')+source('DeskBotWowRenderer');self.assertNotIn('lv_disp_draw_buf_init',s);self.assertNotIn('esp_random()',s)
  for t in ['BRIDGE CORE','TRICORDER','ASTROMETRICS','OPS CYCLE','COMPUTER LOG','SYSTEM','PEAK','UNDO','ENGAGE','LCD_addWindow','Touch_DiscardPending','millis()','lv_font_get_glyph_bitmap']:self.assertIn(t,s)
 def test_persistence(self):
  s=source('DeskBotState');self.assertTrue('putBytes' in s and 'getBytes' in s)
 def test_imu(self):self.assertIn('if (!writeReg(',source('ImuQmi8658'))
 def test_clock(self):self.assertIn('tm_yday',source('RtcPcf85063'))
 def test_boot_checks(self):
  s=source('DeskBotUi');self.assertTrue('pageMask' in s and 'timerCheck' in s and 'boot=%u' in s)
 def test_no_spurious_commands(self):
  self.assertFalse('else if (gesture == SINGLE_CLICK)' in source('DeskBotUi'))
 def test_tasks(self):
  self.assertTrue('netStack=' in source('DeskBotUi') and '4096' in source('Touch_CST820') and '4096' in source('BuzzerTone'))
 def test_no_double_init(self):
  self.assertNotIn('Touch_Init();',source('Display_ST7701'))
 def test_coordinates(self):
  self.assertTrue('validLocation' in source('DeskBotWeb') and 'validLocation' in source('DeskBotState'))
 def test_usb_monitor(self):
  self.assertIn('USBMode=hwcdc,CDCOnBoot=cdc', (root.parent/'build.py').read_text())
 def test_one_wifi_retry_owner(self):
  s=source('DeskBotWeb');self.assertFalse('setAutoReconnect(true)' in s and 'WiFi.reconnect()' in s)
if __name__=='__main__':unittest.main()
