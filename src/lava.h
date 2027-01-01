// Lava lamp: wax blobs on the display, ring and dome in the same colors
//   green / red = brighter / darker, white or touch = color,
//   metal button = back to the music
// Drawing: lavabild.h

#pragma once
#include "lavabild.h"
#include "zweikern.h"

#define LAVA_TAKT_MS 40

// liquid top and bottom, wax dark, rich and hot
static const LavaFarbe LAVA_FARBEN[] = {
  { { 20, 2, 34 }, { 120, 14, 62 },  { 92, 6, 10 },  { 236, 52, 8 },   { 255, 196, 52 } },     // red and yellow on violet
  { { 2, 8, 40 },  { 8, 62, 120 },   { 4, 60, 34 },  { 26, 190, 66 },  { 214, 255, 104 } },    // green on blue
  { { 8, 4, 40 },  { 66, 18, 130 },  { 88, 4, 62 },  { 232, 28, 138 }, { 255, 172, 216 } },    // pink on blue violet
  { { 1, 14, 28 }, { 4, 84, 104 },   { 6, 22, 110 }, { 26, 98, 252 },  { 148, 240, 255 } },    // blue on turquoise
};
static const int LAVA_FARBEN_N = sizeof(LAVA_FARBEN) / sizeof(LAVA_FARBEN[0]);
static uint8_t   lavaFarbe = 0;
static uint32_t  lavaBild  = 0;
static LavaBild *lava      = nullptr;                  // created on first use

static void lavaFarbeSetzen(int f) {
  lavaFarbe = f % LAVA_FARBEN_N;
  const LavaFarbe &l = LAVA_FARBEN[lavaFarbe];
  if (lava) lava->farben(l);
  for (int k = 0; k < 3; k++) { lavaRgb[0][k] = l.rand[k]; lavaRgb[1][k] = l.kern[k]; }
}

static void lavaZeichne() {
  if (!lava) return;
  lava->stelle();
  beideKerne([](bool oben) {
    static const int MITTE = LavaBild::GH / 2;
    lava->teil(oben ? 0 : MITTE, oben ? MITTE : LavaBild::GH - 1, [](int y, const uint16_t *p) { tft.zeileRoh(y, p); });
  });
  tft.ganzNeu();
}

#define LAVA_BAND 7                                   // grid rows per piece: ten pieces
static uint32_t lavaMessUs = 0, lavaMessMs = 0, lavaMessN = 0;     // measured once each time it is switched on, for the log
static uint16_t *lavaZiel = nullptr;                   // painted into this
static void lavaStueck(int k) {                        // piece k of the picture
  const int g0 = k * LAVA_BAND;
  lava->teil(g0, min(g0 + LAVA_BAND, LavaBild::GH - 1), [](int y, const uint16_t *p) { memcpy(lavaZiel + y * LCD_B, p, LCD_B * 2); });
}
// The buffer holds the last picture: it goes to the display while core 0 already paints the next one into the second buffer
static void lavaVoraus() {
  if (!lava) return;
  lava->stelle();
  lavaZiel = tft.hinten();
  beideKerneVoraus((LavaBild::GH - 1 + LAVA_BAND - 1) / LAVA_BAND, lavaStueck, []() { tft.zeigenGanz(); });
  tft.tauschen();
}

static void zeigeLava() {
  animStop();
  const bool wecken = anzeige == ANZ_AUS;
  if (wecken) panelWecken();
  tft.lupeAus();
  lampeAn = false;
  anzeige = ANZ_LAVA;
  aktivSeit = millis();
  if (!lava) {
    void *platz = heap_caps_malloc(sizeof(LavaBild), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);   // much slower in PSRAM
    lava = platz ? new (platz) LavaBild() : new (std::nothrow) LavaBild();
    if (lava) { lava->start(esp_random()); for (int i = 0; i < 400; i++) lava->schritt(0.05f); }
  }
  lavaFarbeSetzen(lavaFarbe);
  lavaBild = millis();
  lavaMessUs = lavaMessMs = lavaMessN = 0;
  lavaZeichne();
  logbuch.println("Lava lamp on");
  if (wecken) blkBlende(BLK_HELL);
}

// Back to the player
static void lavaEnde() {
  if (anzeige != ANZ_LAVA) return;
  logbuch.println("Lava lamp off");
  anzeige = ANZ_IDLE;
  zeigePlayer();
}

static void lavaHeller(int d) { lavaStufe = constrain((int)lavaStufe + d, 1, LAMPE_STUFEN); }

// From the web page: on, off, level 1..LAMPE_STUFEN, color (-1 = keep)
static void lavaWeb(int an, int stufe, int farbe) {
  if (stufe >= 0) lavaStufe = constrain(stufe, 1, LAMPE_STUFEN);
  if (farbe >= 0) lavaFarbeSetzen(farbe);
  if (an == 1 && anzeige != ANZ_LAVA) zeigeLava();
  if (an == 0) lavaEnde();
}

static void lavaUpdate() {
  if (anzeige != ANZ_LAVA || debugAn || millis() - lavaBild < LAVA_TAKT_MS) return;
  const uint32_t jetzt = millis();
  if (lava) lava->lauf(min(0.2f, (jetzt - lavaBild) / 1000.0f));
  const uint32_t dauer = jetzt - lavaBild;
  lavaBild = jetzt;
  const uint32_t t0 = micros();
  lavaVoraus();
  lavaMessUs += micros() - t0; lavaMessMs += dauer;
  if (++lavaMessN == 200) logbuch.printf("Lava lamp: %u ms per frame, %u us of it painting and sending\n", (unsigned)(lavaMessMs / 200), (unsigned)(lavaMessUs / 200));
}
