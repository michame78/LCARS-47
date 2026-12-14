#pragma once
#include <stdint.h>
#include <time.h>

bool rtcInit();
bool rtcIsReady();
bool rtcReadTime(struct tm &outTm);
bool rtcWriteTime(const struct tm &inTm);
