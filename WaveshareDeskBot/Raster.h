#pragma once
#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "DeskBotWowRenderer.h"
#include "RtcPcf85063.h"

namespace {
constexpr int W = 480;
constexpr int H = 480;
constexpr int CX = 240;
constexpr int CY = 240;
constexpr float PI_F = 3.14159265f;

inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Authentic Star Trek LCARS palette
constexpr uint16_t LCARS_AMBER =
    ((0xFF & 0xF8) << 8) | ((0x99 & 0xFC) << 3) | (0x00 >> 3);
constexpr uint16_t LCARS_PEACH =
    ((0xFF & 0xF8) << 8) | ((0xCC & 0xFC) << 3) | (0x99 >> 3);
constexpr uint16_t LCARS_LILAC =
    ((0xCC & 0xF8) << 8) | ((0x99 & 0xFC) << 3) | (0xCC >> 3);
constexpr uint16_t LCARS_BLUE =
    ((0x99 & 0xF8) << 8) | ((0x99 & 0xFC) << 3) | (0xFF >> 3);
constexpr uint16_t LCARS_CYAN =
    ((0x33 & 0xF8) << 8) | ((0xCC & 0xFC) << 3) | (0xFF >> 3);
constexpr uint16_t LCARS_RED =
    ((0xFF & 0xF8) << 8) | ((0x2E & 0xFC) << 3) | (0x2E >> 3);
constexpr uint16_t LCARS_YELLOW =
    ((0xFF & 0xF8) << 8) | ((0xD4 & 0xFC) << 3) | (0x28 >> 3);
constexpr uint16_t LCARS_WHITE = 0xFFFF;

inline uint16_t scale565(uint16_t c, uint8_t alpha) {
  uint32_t r = ((c >> 11) & 0x1F) * alpha >> 8;
  uint32_t g = ((c >> 5) & 0x3F) * alpha >> 8;
  uint32_t b = (c & 0x1F) * alpha >> 8;
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

inline uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t alpha) {
  const uint32_t inv = 255 - alpha;
  uint32_t r = (((bg >> 11) & 0x1F) * inv + ((fg >> 11) & 0x1F) * alpha) >> 8;
  uint32_t g = (((bg >> 5) & 0x3F) * inv + ((fg >> 5) & 0x3F) * alpha) >> 8;
  uint32_t b = ((bg & 0x1F) * inv + (fg & 0x1F) * alpha) >> 8;
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

inline void putPx(uint16_t* fb, int x, int y, uint16_t c) {
  if (static_cast<unsigned>(x) < W && static_cast<unsigned>(y) < H)
    fb[y * W + x] = c;
}

void drawHLine(uint16_t* fb, int x0, int x1, int y, uint16_t c) {
  if (y < 0 || y >= H) return;
  if (x0 > x1) {
    int t = x0;
    x0 = x1;
    x1 = t;
  }
  if (x1 < 0 || x0 >= W) return;
  if (x0 < 0) x0 = 0;
  if (x1 >= W) x1 = W - 1;
  uint16_t* row = fb + y * W;
  for (int x = x0; x <= x1; ++x) row[x] = c;
}

void fillCircle(uint16_t* fb, int cx, int cy, int r, uint16_t c) {
  if (r <= 0) return;
  const int r2 = r * r;
  for (int dy = -r; dy <= r; ++dy) {
    const int dx = static_cast<int>(sqrtf(static_cast<float>(r2 - dy * dy)));
    drawHLine(fb, cx - dx, cx + dx, cy + dy, c);
  }
}

void fillRoundRect(uint16_t* fb, int x, int y, int w, int h, int r,
                   uint16_t c) {
  if (w <= 0 || h <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  if (r < 0) r = 0;
  const int r2 = r * r;
  for (int dy = 0; dy < h; ++dy) {
    int inset = 0;
    if (dy < r) {
      const int cy = r - dy;
      inset = r - static_cast<int>(sqrtf(static_cast<float>(r2 - cy * cy)));
    } else if (dy >= h - r) {
      const int cy = dy - (h - r - 1);
      inset = r - static_cast<int>(sqrtf(static_cast<float>(r2 - cy * cy)));
    }
    drawHLine(fb, x + inset, x + w - 1 - inset, y + dy, c);
  }
}

void drawThickLineSolid(uint16_t* fb, int x0, int y0, int x1, int y1,
                        int radius, uint16_t c) {
  const float dx = static_cast<float>(x1 - x0);
  const float dy = static_cast<float>(y1 - y0);
  const int steps = max(1, static_cast<int>(fmaxf(fabsf(dx), fabsf(dy))));
  for (int i = 0; i <= steps; ++i) {
    const int px = x0 + static_cast<int>(dx * i / steps);
    const int py = y0 + static_cast<int>(dy * i / steps);
    if (radius <= 0)
      putPx(fb, px, py, c);
    else
      fillCircle(fb, px, py, radius, c);
  }
}

void drawArcSolid(uint16_t* fb, int cx, int cy, float r, float a0, float a1,
                  int thickness, uint16_t c) {
  const float span = fabsf(a1 - a0);
  const int steps = max(10, static_cast<int>(span * r * 0.95f));
  const int halfT = max(0, thickness / 2);
  for (int i = 0; i <= steps; ++i) {
    const float a = a0 + (a1 - a0) * i / steps;
    const float cs = cosf(a);
    const float sn = sinf(a);
    for (int t = -halfT; t <= halfT; ++t) {
      const float rr = r + t;
      putPx(fb, cx + static_cast<int>(cs * rr), cy + static_cast<int>(sn * rr),
            c);
    }
  }
}

}  // namespace
