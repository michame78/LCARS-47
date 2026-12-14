#include "ImuQmi8658.h"
#include "I2C_Driver.h"
#include <Arduino.h>
#include <math.h>

namespace {
constexpr uint8_t QMI_ADDR_PRIMARY = 0x6B;
constexpr uint8_t QMI_ADDR_ALT = 0x6A;

constexpr uint8_t REG_WHO_AM_I = 0x00;
constexpr uint8_t REG_CTRL1 = 0x02;
constexpr uint8_t REG_CTRL2 = 0x03;
constexpr uint8_t REG_CTRL3 = 0x04;
constexpr uint8_t REG_CTRL5 = 0x06;
constexpr uint8_t REG_CTRL7 = 0x08;
constexpr uint8_t REG_AX_L = 0x35;

ImuData state;
uint8_t imuAddr = 0;
float prevMag = 1.0f;
float filteredTiltX = 0.0f;
float filteredTiltY = 0.0f;
uint32_t lastShakeMs = 0;
uint32_t lastUpdateMs = 0;
uint8_t shakeHits = 0;
uint32_t shakeWindowStart = 0;

bool writeReg(uint8_t addr, uint8_t reg, uint8_t val) {
  I2CBusGuard guard;
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission(true) == 0;
}

bool readRegs(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len) {
  I2CBusGuard guard;
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, static_cast<uint8_t>(len)) != len) return false;
  for (size_t i = 0; i < len; ++i) {
    buf[i] = Wire.read();
  }
  return true;
}

bool probeAddress(uint8_t addr) {
  uint8_t who = 0;
  if (!readRegs(addr, REG_WHO_AM_I, &who, 1)) return false;
  return who == 0x05;
}
}  // namespace

bool imuInit() {
  if (probeAddress(QMI_ADDR_PRIMARY)) {
    imuAddr = QMI_ADDR_PRIMARY;
  } else if (probeAddress(QMI_ADDR_ALT)) {
    imuAddr = QMI_ADDR_ALT;
  } else {
    state.ready = false;
    return false;
  }

  // CTRL1: auto-increment address (bit 6 = 1), big/little endian default
  if (!writeReg(imuAddr, REG_CTRL1, 0x40)) return false;
  // CTRL2: Accel +/- 4g (0x10), ODR 125Hz (0x05)
  if (!writeReg(imuAddr, REG_CTRL2, 0x15)) return false;
  // CTRL3: Gyro +/- 512 dps (0x50), ODR 125Hz (0x05)
  if (!writeReg(imuAddr, REG_CTRL3, 0x55)) return false;
  // CTRL5: Low-pass filter enable for accel & gyro
  if (!writeReg(imuAddr, REG_CTRL5, 0x11)) return false;
  // CTRL7: Enable Accel (bit 0) + Gyro (bit 1)
  if (!writeReg(imuAddr, REG_CTRL7, 0x03)) return false;

  state.ready = true;
  state.address = imuAddr;
  lastUpdateMs = millis();
  return true;
}

void imuUpdate() {
  if (!state.ready) return;
  const uint32_t now = millis();
  if (now - lastUpdateMs < 25) return;  // 40 Hz polling
  lastUpdateMs = now;

  uint8_t raw[12] = {};
  if (!readRegs(imuAddr, REG_AX_L, raw, sizeof(raw))) return;

  const int16_t rawAx = static_cast<int16_t>(raw[0] | (raw[1] << 8));
  const int16_t rawAy = static_cast<int16_t>(raw[2] | (raw[3] << 8));
  const int16_t rawAz = static_cast<int16_t>(raw[4] | (raw[5] << 8));
  const int16_t rawGx = static_cast<int16_t>(raw[6] | (raw[7] << 8));
  const int16_t rawGy = static_cast<int16_t>(raw[8] | (raw[9] << 8));
  const int16_t rawGz = static_cast<int16_t>(raw[10] | (raw[11] << 8));

  // +/- 4g -> 8192 LSB/g; +/- 512 dps -> 64 LSB/dps
  state.sampleMs = now;
  state.ax = rawAx / 8192.0f;
  state.ay = rawAy / 8192.0f;
  state.az = rawAz / 8192.0f;
  state.gx = rawGx / 64.0f;
  state.gy = rawGy / 64.0f;
  state.gz = rawGz / 64.0f;

  // Waveshare 2.1" PCB mounts QMI8658 rotated 90 deg:
  // +X points DOWN (upright => ax ~ +1.0g), +Y points LEFT =>
  // screenRight = -ay, screenDown = +ax
  const float screenX = -state.ay;
  const float screenY = state.ax;

  // Slowly adapt resting baseline so robot eyes & chrono stay centered
  // whether the board is standing upright on a desk or lying flat.
  static float baseX = 0.0f, baseY = 0.0f;
  static bool baseInit = false;
  if (!baseInit) {
    baseX = screenX;
    baseY = screenY;
    baseInit = true;
  } else {
    baseX = baseX * 0.992f + screenX * 0.008f;
    baseY = baseY * 0.992f + screenY * 0.008f;
  }

  const float tx = constrain((screenX - baseX) * 1.8f, -1.0f, 1.0f);
  const float ty = constrain((screenY - baseY) * 1.8f, -1.0f, 1.0f);
  filteredTiltX = filteredTiltX * 0.78f + tx * 0.22f;
  filteredTiltY = filteredTiltY * 0.78f + ty * 0.22f;
  state.tiltX = filteredTiltX;
  state.tiltY = filteredTiltY;

  // Shake detection via acceleration delta & gyro speed
  const float mag = sqrtf(state.ax * state.ax + state.ay * state.ay + state.az * state.az);
  const float delta = fabsf(mag - prevMag);
  const float gyroSpeed = sqrtf(state.gx * state.gx + state.gy * state.gy + state.gz * state.gz);
  prevMag = mag;

  state.shakeLevel = state.shakeLevel * 0.85f + delta * 0.15f;

  if (delta > 0.45f || gyroSpeed > 260.0f) {
    if (now - shakeWindowStart > 900) {
      shakeWindowStart = now;
      shakeHits = 0;
    }
    ++shakeHits;
    if (shakeHits >= 3 && (now - lastShakeMs > 2500)) {
      state.shakeEvent = true;
      lastShakeMs = now;
      shakeHits = 0;
    }
  } else if (gyroSpeed > 95.0f && (now - lastShakeMs > 1800)) {
    state.pickupEvent = true;
  }
}

ImuData imuGetData() {
  return state;
}

void imuConsumeEvents(bool &shaken, bool &pickedUp) {
  shaken = state.shakeEvent;
  pickedUp = state.pickupEvent;
  state.shakeEvent = false;
  state.pickupEvent = false;
}