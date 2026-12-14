#include "BuzzerTone.h"
#include "TCA9554PWR.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace {
TaskHandle_t taskHandle = nullptr;
volatile bool soundEnabled = true;

void pulse(uint16_t onMs, uint16_t offMs) {
  if (!soundEnabled) return;
  Set_EXIO_Checked(EXIO_PIN8, High);
  vTaskDelay(pdMS_TO_TICKS(onMs));
  Set_EXIO_Checked(EXIO_PIN8, Low);
  if (offMs > 0) vTaskDelay(pdMS_TO_TICKS(offMs));
}

void buzzerTask(void *) {
  Set_EXIO_Checked(EXIO_PIN8, Low);
  for (;;) {
    uint32_t raw = 0;
    if (xTaskNotifyWait(0, UINT32_MAX, &raw, portMAX_DELAY) != pdTRUE) continue;
    if (!soundEnabled) {
      Set_EXIO_Checked(EXIO_PIN8, Low);
      continue;
    }
    const auto snd = static_cast<RobotSound>(raw);
    switch (snd) {
      case RobotSound::TAP:
        // Crisp Starfleet LCARS console tap chirp
        pulse(16, 0);
        break;
      case RobotSound::LCARS_OK:
        // Classic TNG double acknowledge chirp
        pulse(22, 32);
        pulse(36, 0);
        break;
      case RobotSound::COMPUTER_WORK:
        // "Working..." triple computer telemetry trill
        pulse(18, 28);
        pulse(18, 28);
        pulse(18, 0);
        break;
      case RobotSound::TRICORDER:
        // Tricorder rapid sensor sweep pulses
        for (int i = 0; i < 4; ++i) pulse(15, 25);
        break;
      case RobotSound::RED_ALERT:
        // Red Alert klaxon cadence
        pulse(130, 80);
        pulse(130, 0);
        break;
      case RobotSound::HAIL:
        // Incoming hail / comm badge chirp
        pulse(30, 45);
        pulse(65, 0);
        break;
      case RobotSound::TIMER_DONE:
        for (int i = 0; i < 3; ++i) {
          pulse(80, 60);
          pulse(80, 160);
        }
        break;
      case RobotSound::BOOT:
        pulse(20, 35);
        pulse(20, 35);
        pulse(55, 0);
        break;
      default:
        break;
    }
    Set_EXIO_Checked(EXIO_PIN8, Low);
  }
}
}  // namespace

void buzzerInit() {
  if (taskHandle) return;
  Set_EXIO_Checked(EXIO_PIN8, Low);
  xTaskCreate(buzzerTask, "lcars-audio", 4096, nullptr, 2, &taskHandle);
}

void buzzerSetEnabled(bool enabled) {
  soundEnabled = enabled;
  if (!enabled) Set_EXIO_Checked(EXIO_PIN8, Low);
}

bool buzzerIsEnabled() {
  return soundEnabled;
}

void buzzerPlay(RobotSound sound) {
  if (!taskHandle || !soundEnabled || sound == RobotSound::NONE) return;
  xTaskNotify(taskHandle, static_cast<uint32_t>(sound), eSetValueWithOverwrite);
}
unsigned audioStack(){return taskHandle?unsigned(uxTaskGetStackHighWaterMark(taskHandle)):0;}
