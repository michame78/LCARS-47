#pragma once
#include <stdint.h>

struct ImuData {
  uint32_t sampleMs = 0;
  bool ready = false;
  uint8_t address = 0;
  float ax = 0.0f;  // g
  float ay = 0.0f;  // g
  float az = 1.0f;  // g
  float gx = 0.0f;  // deg/s
  float gy = 0.0f;  // deg/s
  float gz = 0.0f;  // deg/s
  float tiltX = 0.0f;  // normalized -1..+1
  float tiltY = 0.0f;  // normalized -1..+1
  float shakeLevel = 0.0f;
  bool shakeEvent = false;
  bool pickupEvent = false;
};

bool imuInit();
void imuUpdate();
ImuData imuGetData();
void imuConsumeEvents(bool &shaken, bool &pickedUp);