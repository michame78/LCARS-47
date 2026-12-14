#include <Arduino.h>
#include "I2C_Driver.h"
#include "TCA9554PWR.h"
#include "Display_ST7701.h"
#include "Touch_CST820.h"
#include "ImuQmi8658.h"
#include "RtcPcf85063.h"
#include "BuzzerTone.h"
#include "DeskBotState.h"
#include "DeskBotUi.h"
#include "DeskBotWeb.h"

void setup() {
  Serial.begin(115200);
  delay(250);
  Serial.println("\r\n=== Waveshare ESP32-S3 DeskBot Boot ===");

  // 1. Load saved settings from NVS
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  deskbotLoadConfig();

  // 2. Initialize I2C & TCA9554 IO Expander
  I2C_Init();
  TCA9554PWR_Init(0x00);

  // 3. Initialize Buzzer (off by default)
  buzzerInit();
  buzzerSetEnabled(gConfig.soundEnabled);

  // 4. Initialize ST7701 480x480 Round RGB Display & Backlight
  Backlight_Init();
  LCD_Init();
  Set_Backlight(gConfig.brightness);

  // 5. Initialize Capacitive Touch (CST820)
  const bool touchOk = Touch_Init();
  Serial.printf("[DeskBot] Touch CST820: %s\r\n", touchOk ? "OK" : "FAIL");

  // 6. Initialize 6-Axis IMU (QMI8658)
  gRuntime.imuReady = imuInit();
  Serial.printf("[DeskBot] IMU QMI8658: %s (addr 0x%02X)\r\n",
                gRuntime.imuReady ? "OK" : "NOT FOUND", imuGetData().address);

  // 7. Initialize Hardware RTC (PCF85063)
  gRuntime.rtcReady = rtcInit();
  Serial.printf("[DeskBot] RTC PCF85063: %s\r\n", gRuntime.rtcReady ? "OK" : "NOT FOUND");

  // 8. Initialize LVGL Robot & Assistant UI
  deskbotUiInit();
  buzzerPlay(RobotSound::BOOT);

  // 9. Start Wi-Fi / AP / Web Panel / NTP / Weather on Core 0
  deskbotNetStart();
  baseStart();

  Serial.println("LCARS47 R3 READY");
}

void loop() {
  imuUpdate();
  deskbotUiLoop();
  delay(5);
}