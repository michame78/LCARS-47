#include "RtcPcf85063.h"
#include "I2C_Driver.h"

namespace {
constexpr uint8_t PCF85063_ADDR = 0x51;
constexpr uint8_t REG_CTRL1 = 0x00;
constexpr uint8_t REG_SECONDS = 0x04;

bool ready = false;

uint8_t bcdToDec(uint8_t val) {
  return ((val >> 4) * 10) + (val & 0x0F);
}

uint8_t decToBcd(uint8_t val) {
  return ((val / 10) << 4) | (val % 10);
}

bool readRegs(uint8_t reg, uint8_t *buf, size_t len) {
  I2CBusGuard guard;
  Wire.beginTransmission(PCF85063_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(PCF85063_ADDR, static_cast<uint8_t>(len)) != len) return false;
  for (size_t i = 0; i < len; ++i) buf[i] = Wire.read();
  return true;
}

bool writeRegs(uint8_t reg, const uint8_t *buf, size_t len) {
  I2CBusGuard guard;
  Wire.beginTransmission(PCF85063_ADDR);
  Wire.write(reg);
  for (size_t i = 0; i < len; ++i) Wire.write(buf[i]);
  return Wire.endTransmission(true) == 0;
}
}  // namespace

bool rtcInit() {
  uint8_t ctrl1 = 0;
  if (!readRegs(REG_CTRL1, &ctrl1, 1)) {
    ready = false;
    return false;
  }
  // Ensure clock is running (STOP bit 5 = 0) and 24-hour mode (12_24 bit 1 = 0)
  ctrl1 &= ~((1 << 5) | (1 << 1));
  if (!writeRegs(REG_CTRL1, &ctrl1, 1)) return false;
  ready = true;
  return true;
}

bool rtcIsReady() {
  return ready;
}

bool rtcReadTime(struct tm &outTm) {
  if (!ready) return false;
  uint8_t buf[7] = {};
  if (!readRegs(REG_SECONDS, buf, sizeof(buf))) return false;

  // OS flag (bit 7 of seconds) means clock integrity lost
  if (buf[0] & 0x80) return false;

  outTm = {};
  outTm.tm_sec = bcdToDec(buf[0] & 0x7F);
  outTm.tm_min = bcdToDec(buf[1] & 0x7F);
  outTm.tm_hour = bcdToDec(buf[2] & 0x3F);
  outTm.tm_mday = bcdToDec(buf[3] & 0x3F);
  outTm.tm_wday = bcdToDec(buf[4] & 0x07);
  outTm.tm_mon = bcdToDec(buf[5] & 0x1F) - 1;
  outTm.tm_year = bcdToDec(buf[6]) + 100;  // 2000-based -> 1900-based

  if (outTm.tm_year < 120 || outTm.tm_mon < 0 || outTm.tm_mon > 11 || outTm.tm_hour > 23 || outTm.tm_min > 59 || outTm.tm_sec > 59) return false;
  int day = outTm.tm_mday;
  outTm.tm_isdst = -1;
  // mktime also computes tm_yday for offline Stardate.
  return mktime(&outTm) != (time_t)-1 && outTm.tm_mday == day;
}

bool rtcWriteTime(const struct tm &inTm) {
  if (!ready) return false;
  uint8_t buf[7] = {};
  buf[0] = decToBcd(inTm.tm_sec) & 0x7F;
  buf[1] = decToBcd(inTm.tm_min);
  buf[2] = decToBcd(inTm.tm_hour);
  buf[3] = decToBcd(inTm.tm_mday);
  buf[4] = decToBcd(inTm.tm_wday);
  buf[5] = decToBcd(inTm.tm_mon + 1);
  buf[6] = decToBcd(inTm.tm_year >= 100 ? (inTm.tm_year - 100) : 25);
  return writeRegs(REG_SECONDS, buf, sizeof(buf));
}