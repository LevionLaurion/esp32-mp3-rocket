// Start panel and start button, the same in all games

#pragma once
#include "schirm.h"

#define START_R  44                    // radius, plus 6 pixels glow
#define START_Y  140                   // center on the start panel
#define ENDE_Y   176                   // ... and on the end panel

static void startKnopf(int cx, int cy, bool rot = false) {      // rot: red instead of green
  uint16_t *p = tft.getBuffer();
  const int R = START_R + 7;
  const int x0 = max(0, cx - R), x1 = min(LCD_B - 1, cx + R), y0 = max(0, cy - R), y1 = min(LCD_H - 1, cy + R);
  auto grenze = [](float a) { return a < 0 ? 0.0f : a > 1 ? 1.0f : a; };
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      const float u = x - cx, v = y - cy, d = sqrtf(u * u + v * v) - START_R;
      if (d > 6) continue;
      uint16_t &z = p[y * LCD_B + x];
      float f[3] = { (float)((z >> 11) * 255 / 31), (float)((z >> 5 & 63) * 255 / 63), (float)((z & 31) * 255 / 31) };
      if (rot) { const float t = f[0]; f[0] = f[1]; f[1] = t; }
      auto misch = [&](float r, float g, float b, float a) { f[0] += (r - f[0]) * a; f[1] += (g - f[1]) * a; f[2] += (b - f[2]) * a; };
      const float s = grenze(1 - d / 6), h = 0.5f - v / (2 * START_R);                 // h: 1 top, 0 bottom
      misch(40, 255, 110, 0.55f * s * s);
      misch(205 + 50 * h, 255, 215 + 40 * h, grenze(0.5f - d));
      misch(8, 70 + 40 * h, 30, grenze(-3.0f - d));
      misch(14 + 50 * h, 135 + 105 * h, 45 + 60 * h, grenze(-5.0f - d));
      const float gx = u / 33, gy = (v + 22) / 15, g = 1 - gx * gx - gy * gy;
      if (g > 0) misch(255, 255, 255, 0.30f * g * grenze(-6.0f - d));
      auto pfeil = [](float a, float b) { const float w = 0.866f * fabsf(b) + 0.5f * a - 10; return max(-a - 10, w); };   // distance to the triangle, negative inside
      misch(0, 60, 20, 0.45f * grenze((4.5f - pfeil(u - 5, v - 3)) / 4) * grenze(-6.0f - d));
      misch(255, 255, 255, grenze(4.5f - pfeil(u - 3, v)));
      z = rot ? rgb565((int)f[1], (int)f[0], (int)f[2]) : rgb565((int)f[0], (int)f[1], (int)f[2]);
    }
  tft.neu(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

// start: zahl = nullptr, zeile = record or "". End: big number, line below, button = again
static void spielTafel(const char *zahl, const char *zeile, bool jubel = false) {
  const int y = zahl ? 48 : START_Y - 56, h = zahl ? 186 : *zeile ? 138 : 112;
  tft.fillRoundRect(44, y, 152, h, 18, ST77XX_BLACK);
  tft.drawRoundRect(44, y, 152, h, 18, ST77XX_WHITE);
  if (zahl) textMitte(zahl, MITTE_X, 92, strlen(zahl) > 4 ? &FreeSansBold12pt7b : &FreeSansBold24pt7b, ST77XX_WHITE);
  if (*zeile) textMitte(zeile, MITTE_X, zahl ? 117 : 212, jubel ? &FreeSansBold12pt7b : &FreeSansBold9pt7b, jubel ? rgb565(255, 220, 40) : C_VOL_FG);
  startKnopf(MITTE_X, zahl ? ENDE_Y : START_Y);
}
