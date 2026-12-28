// Shared by pinball, breakout and bike: ring, panels, transitions, timing
#pragma once
#include "spielbild.h"
#include "klang.h"

static bool sbBeide(uint8_t t) { return (t & (T_GRUEN | T_ROT)) == (T_GRUEN | T_ROT); }      // green and red together
static void sbSpielStart() { klangAn = true; }

static void sbRingFarbe(SbF f) { rennRgb[0] = (uint8_t)(sbG(f.r) * 255); rennRgb[1] = (uint8_t)(sbG(f.g) * 255); rennRgb[2] = (uint8_t)(sbG(f.b) * 255); }
static void sbRingBlitz(SbF f) {
  rennBlitz[0] = (uint8_t)(sbG(f.r) * 255); rennBlitz[1] = (uint8_t)(sbG(f.g) * 255); rennBlitz[2] = (uint8_t)(sbG(f.b) * 255);
  rennBlitzSeit = millis() | 1;
}

// start and end panel: button from startknopf.h on glass
static void sbRekordText(uint32_t rekord, int x, int y, float hoch) {
  char z[20];
  snprintf(z, sizeof(z), "BEST %u", (unsigned)rekord);
  sbText(z, x, y, hoch, { 1, 0.95f, 0.7f }, { 1, 0.7f, 0.25f }, { 0.6f, 0.3f, 0.05f });
}
static void sbStartTafel(uint32_t rekord, SbF rand) {
  startKnopf(MITTE_X, START_Y);
  if (rekord) { sbGlas(44, 208, 152, 34, 15, rand, 0.68f); sbRekordText(rekord, 120, 225, 8); }
}
static void sbEndeTafel(uint32_t punkte, uint32_t rekord, bool neu, SbF rand) {
  char z[12];
  sbGlas(30, 40, 180, 196, 20, rand, 0.76f);
  snprintf(z, sizeof(z), "%u", (unsigned)punkte);
  sbText(z, 120, 72, punkte > 99999 ? 19 : 24, { 1, 1, 0.9f }, { 1, 0.75f, 0.2f }, { 1, 0.4f, 0.05f });
  if (neu) sbText("NEW BEST!", 120, 107, 13, { 1, 0.8f, 0.95f }, { 1, 0.25f, 0.6f }, { 1, 0.1f, 0.5f });
  else if (rekord) sbRekordText(rekord, 120, 107, 9);
  startKnopf(MITTE_X, ENDE_Y);
}

// new picture slides over the old one: sbBildMerken() first, then paint
static uint16_t *sbVorher = nullptr;
static void sbBildMerken() {
  free(sbVorher);
  sbVorher = (uint16_t *)ps_malloc(LCD_B * LCD_H * 2);
  if (sbVorher) memcpy(sbVorher, tft.getBuffer(), LCD_B * LCD_H * 2);
}
static void sbSchieben(int d) {                               // 1 = from the right, -1 = from the left
  uint16_t *neu = (uint16_t *)ps_malloc(LCD_B * LCD_H * 2), *p = tft.getBuffer();
  if (sbVorher && neu) {
    memcpy(neu, p, LCD_B * LCD_H * 2);
    static const uint8_t WEG[7] = { 40, 90, 140, 182, 210, 228, 236 };
    for (uint8_t w : WEG) {
      for (int y = 0; y < LCD_H; y++) {
        uint16_t *z = p + y * LCD_B;
        const uint16_t *a = sbVorher + y * LCD_B, *b = neu + y * LCD_B;
        if (d > 0) { memcpy(z, a + w / 2, (LCD_B - w) * 2); memcpy(z + LCD_B - w, b, w * 2); }
        else { memcpy(z + w, a + w / 2, (LCD_B - w) * 2); memcpy(z, b + LCD_B - w, w * 2); }
      }
      tft.ganzNeu();
      tft.zeigen();
    }
    memcpy(p, neu, LCD_B * LCD_H * 2);
    tft.ganzNeu();
  }
  free(neu);
  free(sbVorher);
  sbVorher = nullptr;
}

static uint32_t sbMessN = 0, sbMessSumme = 0, sbMessHoch = 0;
static uint32_t sbMessTon = 0;
static void sbMessNeu() { sbMessTon = tonLuecken; sbMessN = sbMessSumme = sbMessHoch = 0; }
static void sbMessen(const char *name, uint32_t us) {         // once per game into the log
  if (sbMessN > 600) return;
  sbMessSumme += us;
  if (us > sbMessHoch) sbMessHoch = us;
  if (++sbMessN == 600) logbuch.printf("%s: %u us per frame, at most %u, %u audio gaps\n", name, (unsigned)(sbMessSumme / 600), (unsigned)sbMessHoch, (unsigned)(tonLuecken - sbMessTon));
}
