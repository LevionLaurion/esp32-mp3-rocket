// speakerrocket - Lagerfeuer
//
// Karte oder Figur "feuer" auflegen: Feuer im Bild, Ring und Kuppel flackern mit, dazu
// leises Knistern in der eingestellten Lautstaerke. Laeuft Musik, bleibt das Knistern weg,
// in der Ruhezeit auch. Abnehmen = Standby.
//   Gruen = groesser, Rot = kleiner, Weiss = andere Farbe, Bild antippen = Knistern an oder
//   aus, Metalltaster kurz = zurueck zur Musik
//
// Bei jedem Knackser im Ton (knack.h) spritzen Funken und eine Stelle am Ring lodert auf.
//
// Gemalt wird in feuerbild.h, das Knistern macht tools/sounds/feuer.py.

#pragma once
#include "feuer_farben.h"
#include "zweikern.h"

#define FEUER_TAKT_MS 40
#define FEUER_KNISTERN "/system/feuer.wav"

static uint8_t    feuerFarbe = 0;
static bool       feuerTonFehlt = false;
static uint32_t   feuerBild  = 0;
static FeuerBild *feuer      = nullptr;                // erst beim ersten Auflegen angelegt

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
  beideKerne([](bool oben) {                           // unten ist mehr zu tun: Grenze unter der Mitte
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
    void *platz = szene ? heap_caps_malloc(sizeof(FeuerBild), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) : nullptr;   // im PSRAM viel langsamer
    feuer = platz ? new (platz) FeuerBild() : nullptr;
    if (feuer) feuer->start(esp_random(), szene);
    else { free(szene); logbuch.println("Lagerfeuer: kein Speicher"); tft.fillScreen(0); }
  }
  feuerTonFehlt = false;
  feuerFarbeSetzen(feuerFarbe);
  feuerBild = millis();
  feuerZeichne();
  logbuch.println("Lagerfeuer an");
  if (wecken) blkBlende(BLK_HELL);
}

// Zurueck zum Player. Erst ANZ_IDLE, sonst laesst zeigePlayer() bei der Webseite das Feuer stehen
static void feuerEnde() {
  if (anzeige != ANZ_FEUER) return;
  logbuch.println("Lagerfeuer aus");
  anzeige = ANZ_IDLE;
  zeigePlayer();
}

static void feuerHeller(int d) { feuerStufe = constrain((int)feuerStufe + d, 1, LAMPE_STUFEN); }

static void feuerTonSetzen(bool an) {
  if (an == feuerTon) return;
  feuerTon = an;
  nvs.putUChar("feuerTon", an);
}

// Von der Webseite: an, aus, Groesse 1..LAMPE_STUFEN, Farbe und Knistern (-1 = lassen)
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
  tonSpielen(FEUER_KNISTERN);                          // von vorn, auch wenn es zu Ende war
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
  static uint32_t summe = 0, n = 0;                    // Messwert einmal ins Logbuch
  static bool gemeldet = false;
  summe += micros() - t0;
  if (++n >= 200 && !gemeldet) { logbuch.printf("Lagerfeuer: %u us je Bild gerechnet\n", (unsigned)(summe / n)); gemeldet = true; }
}
