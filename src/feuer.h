// Campfire: flames on the display, ring and dome flicker, quiet crackling
//   green / red = bigger / smaller, white = color, touch = crackling on or off,
//   metal button = back to the music
// Every crackle in the sound (knack.h) throws sparks. Drawing: feuerbild.h

#pragma once
#include "feuer_farben.h"
#include "zweikern.h"

#define FEUER_TAKT_MS 40
#define FEUER_KNISTERN "/system/feuer.wav"

static uint8_t    feuerFarbe = 0;
static bool       feuerTonFehlt = false;
static uint32_t   feuerBild  = 0;
static FeuerBild *feuer      = nullptr;                // created on first use

static void feuerFarbeSetzen(int f) {
  feuerFarbe = f % FEUER_FARBEN_N;
  const FeuerFarbe &l = FEUER_FARBEN[feuerFarbe];
  if (feuer) feuer->farben(l);
  for (int k = 0; k < 3; k++) { feuerRgb[0][k] = l.glut[k]; feuerRgb[1][k] = l.mitte[k]; feuerRgb[2][k] = l.hell[k]; }
}

static float feuerGross() { return (feuerStufe - 1) / (float)(LAMPE_STUFEN - 1); }

static void feuerZeichne() {
  if (!feuer) return;
  feuer->stelle();
  beideKerne([](bool oben) {
    static const int GRENZE = FeuerBild::GH * 3 / 5;
    feuer->teil(oben ? 0 : GRENZE, oben ? GRENZE : FeuerBild::GH - 1, [](int y, const uint16_t *p) { tft.zeileRoh(y, p); });
  });
  tft.ganzNeu();
}

static void zeigeFeuer() {
  animStop();
  const bool wecken = anzeige == ANZ_AUS;
  if (wecken) panelWecken();
  tft.lupeAus();
  lampeAn = false;
  anzeige = ANZ_FEUER;
  aktivSeit = millis();
  if (!feuer) {
    uint8_t *szene = (uint8_t *)ps_malloc(LCD_B * LCD_H * 3);
    void *platz = szene ? heap_caps_malloc(sizeof(FeuerBild), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) : nullptr;   // much slower in PSRAM
    feuer = platz ? new (platz) FeuerBild() : nullptr;
    if (feuer) feuer->start(esp_random(), szene);
    else { free(szene); logbuch.println("Campfire: out of memory"); tft.fillScreen(0); }
  }
  feuerTonFehlt = false;
  feuerFarbeSetzen(feuerFarbe);
  feuerBild = millis();
  feuerZeichne();
  logbuch.println("Campfire on");
  if (wecken) blkBlende(BLK_HELL);
}

// Back to the player
static void feuerEnde() {
  if (anzeige != ANZ_FEUER) return;
  logbuch.println("Campfire off");
  anzeige = ANZ_IDLE;
  zeigePlayer();
}

static void feuerHeller(int d) { feuerStufe = constrain((int)feuerStufe + d, 1, LAMPE_STUFEN); }

static void feuerTonSetzen(bool an) {
  if (an == feuerTon) return;
  feuerTon = an;
  nvs.putUChar("feuerTon", an);
}

// From the web page: on, off, size 1..LAMPE_STUFEN, color, crackling (-1 = keep)
static void feuerWeb(int an, int stufe, int farbe, int ton) {
  if (stufe >= 0) feuerStufe = constrain(stufe, 1, LAMPE_STUFEN);
  if (farbe >= 0) feuerFarbeSetzen(farbe);
  if (ton >= 0)   feuerTonSetzen(ton);
  if (an == 1 && anzeige != ANZ_FEUER) zeigeFeuer();
  if (an == 0) feuerEnde();
}

static void feuerTonUpdate() {
  static uint32_t seit = 0;
  const bool soll = anzeige == ANZ_FEUER && feuerTon && zustand != LAEUFT && !sperreAktiv && !debugAn;
  if (tonLaeuft(FEUER_KNISTERN)) { if (!soll) tonStop(); return; }
  if (!soll || feuerTonFehlt || audioTrack == TON_START || millis() - seit < 300) return;
  seit = millis();
  knack.neu();
  tonSpielen(FEUER_KNISTERN);
  feuerTonFehlt = !tonLaeuft(FEUER_KNISTERN);
}

static void feuerUpdate() {
  feuerTonUpdate();
  if (anzeige != ANZ_FEUER || debugAn || millis() - feuerBild < FEUER_TAKT_MS) return;
  const uint32_t jetzt = millis();
  static Knack::Leser leser;
  if (feuer) { feuer->knack(knack.hole(leser, jetzt + 40)); feuer->lauf(min(0.2f, (jetzt - feuerBild) / 1000.0f), feuerGross()); feuerHell = feuer->helligkeit(); }
  feuerBild = jetzt;
  const uint32_t t0 = micros();
  feuerZeichne();
  static uint32_t summe = 0, n = 0;
  static bool gemeldet = false;
  summe += micros() - t0;
  if (++n >= 200 && !gemeldet) { logbuch.printf("Campfire: %u us per frame\n", (unsigned)(summe / n)); gemeldet = true; }
}
