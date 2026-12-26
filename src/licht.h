// speakerrocket - Fuss: vier Taster und die Lichtkette
//
// Taster:  Widerstandsleiter an einem Analogstift. Gruen 90, Weiss 210,
//          Rot 330, dazu der Metalltaster. Die drei Flossentaster sind auch
//          zusammen erkennbar, der Metalltaster zaehlt immer allein.
// Licht:   47 -> 100 Ohm -> WS2811 Nr. 1 (Taster-LEDs) -> WS2811 Nr. 2
//          (Metalltaster) -> Ring mit 20 LEDs WS2813.
//          42 -> 100 Ohm -> WS2811 in der Kuppel, folgt gedimmt dem Ring
//          (kuppelSchritt, doku/anschluss_kuppel_led_v1).
//
// Beides laeuft in einem eigenen Task auf Kern 1, damit der Ring nicht stockt,
// waehrend loop() ein Bild zum Display schickt. loop() sagt ueber lichtModus,
// was zu zeigen ist, und holt die Tastendruecke aus tastenQ ab. Uebernommen
// aus tools/stufentest_n16r8, dort am Geraet geprueft (20.12.2026).

#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <soc/gpio_struct.h>
#include <soc/gpio_sig_map.h>
#include "pins.h"
#include "merkspiel.h"
#include "knack.h"
#include "echo.h"

#define T_GRUEN   1            // Flosse 90
#define T_WEISS   2            // Flosse 210
#define T_ROT     4            // Flosse 330
#define T_METALL  8

#define RING_N    20
#define RING_HELL 60           // von 255; ueber 128 wird es am USB-Anschluss viel Strom

enum LichtModus : uint8_t {
  LICHT_AUS,                   // alles dunkel, blendet weich aus
  LICHT_BOGEN,                 // Regenbogen, Taster leuchten
  LICHT_ZAHL,                  // Countdown: lichtWert 10..0
  LICHT_RAKETE,                // Feuer
  LICHT_SPIEL,                 // Tastenspiele
  LICHT_ECHO,                  // nichts laeuft: der Ring spiegelt die Taster
  LICHT_STANDBY,               // Wetter/Uhr: alles dunkel, nur der Metalltaster atmet gruen
  LICHT_RENNEN,                // Autorennen (main.cpp)
  LICHT_LAMPE,                 // alles warmweiss, Gruen heller, Rot dunkler
  LICHT_LAVA,                  // Lavalampe (lava.h)
  LICHT_FEUER                  // Lagerfeuer (feuer.h)
};
// Lampe: Hoechstwert des Rings von 255. Warmweiss sind das rund 0,5 A nur fuer
// den Ring (gerechnet mit 20 mA je Farbe, NICHT GEMESSEN); mehr nur am Netzteil.
#define LAMPE_RING   180
#define LAMPE_STUFEN 10
static const uint8_t LAMPE_RGB[3] = { 255, 200, 120 };   // vor der Gammakurve
static volatile bool    lampeAn    = false;
static volatile uint8_t lampeStufe = LAMPE_STUFEN;       // 1..LAMPE_STUFEN
// Von der Webseite einstellbar (main.cpp, do=lampe): Farbe, Effekt, Ring und Kuppel
// einzeln. Der Strom bleibt bei jeder Farbe hoechstens der von Warmweiss (LAMPE_RGB).
enum LampeEffekt : uint8_t { LAMPE_FEST, LAMPE_ATMEN, LAMPE_WECHSEL, LAMPE_KERZE, LAMPE_EFFEKTE };
static volatile uint8_t lampeRgb[3] = { 255, 200, 120 }; // vor der Gammakurve
static volatile uint8_t lampeEffekt = LAMPE_FEST;
static volatile bool    lampeRing   = true;
static volatile bool    lampeKuppel = true;
static float            lampeJetzt[3];                   // was gerade leuchtet, fuer die Kuppel
static volatile uint8_t lavaStufe  = 6;                  // 1..LAMPE_STUFEN
static uint8_t          lavaRgb[2][3];                   // Wachs am Rand und im Kern
#define LAVA_RING    120
static volatile uint8_t feuerStufe = 6;                  // 1..LAMPE_STUFEN, Groesse des Feuers
static volatile float   feuerHell  = 0.8f;               // flackert mit den Flammen im Bild
static Knack            knack;                           // Knackser im Ton des Lagerfeuers
static uint8_t          feuerRgb[3][3];                  // Glut, Flamme, heisse Flamme
static uint8_t          ringHell   = RING_HELL;          // gilt fuer das naechste Bild

// loop() -> Task
static volatile uint8_t  lichtModus     = LICHT_BOGEN;
static volatile uint8_t  lichtWert      = 0;
static volatile uint8_t  lichtVol       = 0;    // 0..12, steht 1,4 s am Ring
static volatile uint32_t lichtVolBis    = 0;
static volatile uint32_t lichtBlitzSeit = 0;    // Karte erkannt: zweimal weiss
static volatile int8_t   lichtSpul      = 0;    // gespult: -1 zurueck, 1 vor
static volatile uint32_t lichtBlitzRgb  = 0xFFFFFF; // Farbe dazu: gruen OK, rot Fehler
static volatile uint8_t  lichtFort      = 0;    // Fortschritt der Folge 1..255, 0 = keiner
static volatile bool     lichtPause     = false; // pausiert: Ring atmet orange
static volatile bool     lichtSchlaf    = false; // Einschlafmodus: gedimmt, warm
static volatile uint8_t  lichtAusFort   = 0;    // Metalltaster gehalten: roter Kreis waechst
static volatile uint32_t lichtSpulSeit  = 0;    // ... dann laeuft ein Komet rum
static volatile uint32_t lichtStartSeit = 0;    // Raketenstart: Zuendung (Blitz, dann Feuer)
#define LICHT_SPUL_MS 500
// Ambilight: beim Abspielen zeigt der Ring die Farben des Bildes, was sich im
// Film bewegt, auch am Ring (main.cpp, ambiBild/ambiFilm). Index 0 = vorne.
static volatile bool     ambiAn = false;
static uint8_t           ambiZiel[RING_N][3];
static uint8_t           ambiKnopf[3];          // Metalltaster: kraeftigste bewegte Farbe
static volatile bool     merkStart = false, merkStopp = false;
// Autorennen: Phase (0 bereit, 1 zaehlen, 2 fahren, 3 Unfall), Tempo 0..255,
// beim Zaehlen 3, 2, 1, 0 = los; rennSeit = Beginn der Phase; rennPolizei =
// die Polizei ist hinter einem her
static volatile uint8_t  rennPhase = 0, rennTempo = 0, rennZahl = 0, rennPolizei = 0;
static volatile uint32_t rennSeit  = 0;
static volatile uint32_t rennBummSeit = 0;      // Unfall beim Fahren, es geht weiter (0 = keiner)
static volatile bool     rennSchild = false;    // Schild liegt bereit: Weiss blinkt
static volatile uint8_t  rennRgb[3] = { 0, 0, 0 };   // Steinespiel: Farbe des fallenden Steins

// Task -> loop()
struct TastenWechsel { uint8_t bits, vorher; };
static QueueHandle_t     tastenQ = nullptr;
static volatile uint8_t  tastenJetzt  = 0;      // gerade gedrueckt, entprellt
static volatile uint16_t tastenMv     = 0;
static volatile bool     justierung   = false;  // Ring wird gerade ausgerichtet
static volatile uint8_t  spielPhase   = 0;      // Merkspiel::Phase
static volatile uint8_t  spielRunde   = 0;
static volatile uint8_t  spielBest    = 0;
static volatile uint8_t  spielZeig    = 0;      // Farben, die der Ring gerade zeigt

// Tastendruck von aussen (Web), wirkt wie ein echter
static volatile uint8_t  tastenSim    = 0;
static volatile uint32_t tastenSimBis = 0;

// -------------------------------------------------------------- Taster
// Schwellen zwischen den acht Spannungsstufen, in mV. Gemessen am Geraet:
// Rot 164, nichts 527, Weiss 1862, Gruen 2174, Metalltaster 3153.
static const uint16_t STUFE_MV[8]   = { 359, 733, 1073, 1398, 1723, 2024, 2333, 2688 };
static const uint8_t  STUFE_BITS[9] = { 4, 0, 6, 5, 7, 2, 1, 3, 8 };

static uint8_t tasterRoh() {
  uint32_t s = 0;
  for (int k = 0; k < 16; k++) s += analogReadMilliVolts(PIN_TASTER);
  uint16_t mv = s / 16;
  tastenMv = mv;
  if (mv < 100) return 0;                  // Leitung offen oder an GND
  int i = 0;
  while (i < 8 && mv >= STUFE_MV[i]) i++;
  return STUFE_BITS[i];
}

// --------------------------------------------------------------- Kette
static Preferences lichtNvs;
static rmt_obj_t  *rmtKette = nullptr, *rmtBoard = nullptr;
static rmt_data_t  ketteBits[(2 + RING_N) * 24];
static uint8_t     gamma8[256];
static uint8_t     wsFarbe[2][3];          // Nr. 1: Gruen, Weiss, Rot; Nr. 2: Rot, Blau, Gruen
static uint8_t     ringPix[RING_N][3];     // Rot, Gruen, Blau
// Hoechstwert je Ausgang: die drei Taster-LEDs sind verschieden hell.
static uint8_t     wsMax[2][3] = { { 255, 70, 120 }, { 255, 255, 255 } };
static uint8_t     ringVorne = 5;          // diese Ring-LED liegt vorne (0..19)

static const uint8_t TASTER_FARBE[3][3] = { { 0, 255, 0 }, { 255, 255, 255 }, { 255, 0, 0 } };
#define GEDRUECKT 110                      // so hell bleibt die LED beim Druecken
#define LAUSCHEN  90                       // Ring, waehrend er zuhoert

static int ketteByte(int k, uint8_t w) {   // Takt 25 ns
  for (int b = 7; b >= 0; b--, k++) {
    bool eins = (w >> b) & 1;
    ketteBits[k].level0 = 1;
    ketteBits[k].duration0 = eins ? 26 : 12;
    ketteBits[k].level1 = 0;
    ketteBits[k].duration1 = eins ? 20 : 36;
  }
  return k;
}

// RGB-LED auf dem Board (WS2812: Gruen, Rot, Blau) und Kuppel (WS2811: Rot,
// Gruen, Blau). Der RMT hat keinen Speicher mehr frei, deshalb teilen sich
// beide einen Kanal: der Ausgang wird je Bild nacheinander an 48 und 42 gelegt,
// der jeweils andere Stift liegt fest auf 0. Takt 25 ns.
static uint32_t boardSignal = SIG_GPIO_OUT_IDX;

// Fehlersuche 22.12.2026: 1 = Kuppel immer weiss, alle 3 Kanaele, atmet in 3 s
// hell und dunkel, egal was die Box zeigt; dazu Messung von Stift 42 beim Start.
// 0 = normal, folgt dem Ring.
#define KUPPEL_TEST 0
// 0 = Kuppel dunkel, 1 = folgt dem Ring. An seit 23.12.2026,
// braucht RGB-LEDs mit gemeinsamem Pluspol.
#define KUPPEL_AN   1
// Die LEDs oben sitzen offen und blenden, deshalb sparsam. Hoechstwerte von 255
// (Strom, nicht Augeneindruck):
#define KUPPEL_LEISE   10      // Regenbogen, Hoerspiel, Steinespiel: nur ein Schimmer
#define KUPPEL_MUSIK   20      // Musikplayer (Club, Kinderlieder)
#define KUPPEL_SPIEL   25      // Tastenspiele, Countdown, Startampel, Blaulicht
#define KUPPEL_EFFEKT  60      // kurz: Raketenstart, Unfall, Explosion, volle Reihe
static volatile bool lichtMusik = false;   // Musikplayer laeuft (main.cpp)
static float kuppelRgb[3];                 // 0..255, schon gedimmt

static void einePixel(uint8_t pin, const uint8_t *farbe, bool ws2811) {
  rmt_data_t d[24];
  for (int i = 0; i < 24; i++) {
    bool eins = farbe[i / 8] & (0x80 >> (i % 8));
    d[i].level0 = 1;
    d[i].duration0 = ws2811 ? (eins ? 26 : 12) : (eins ? 32 : 16);   // WS2811 wie die Kette
    d[i].level1 = 0;
    d[i].duration1 = ws2811 ? (eins ? 20 : 36) : (eins ? 16 : 32);
  }
  gpio_matrix_out(pin, boardSignal, false, false);
  rmtWriteBlocking(rmtBoard, d, 24);
  gpio_matrix_out(pin, SIG_GPIO_OUT_IDX, false, false);
}

static void boardUndKuppel(uint8_t r, uint8_t g, uint8_t b) {
  if (!rmtBoard) return;
  const uint8_t board[3]  = { (uint8_t)(g * RING_HELL / 255), (uint8_t)(r * RING_HELL / 255),
                              (uint8_t)(b * RING_HELL / 255) };
#if KUPPEL_TEST
  float welle = 0.5f - 0.5f * cosf(2.0f * PI * (float)(millis() % 3000) / 3000.0f);
  const uint8_t w = 20 + (uint8_t)(235 * welle);
  const uint8_t kuppel[3] = { w, w, w };
#else
  uint8_t kuppel[3];
  for (int c = 0; c < 3; c++) kuppel[c] = KUPPEL_AN ? (uint8_t)(kuppelRgb[c] + 0.5f) : 0;
#endif
  einePixel(PIN_LED_BOARD, board, false);
  einePixel(PIN_KUPPEL, kuppel, true);
}

static void ketteZeigen(uint8_t pegel) {   // pegel: alles gemeinsam dimmen
  int k = 0;
  uint8_t ws[2][3];
  for (int n = 0; n < 2; n++)
    for (int c = 0; c < 3; c++) {
      ws[n][c] = (uint32_t)gamma8[wsFarbe[n][c] * pegel / 255] * wsMax[n][c] / 255;
      k = ketteByte(k, ws[n][c]);
    }
  for (int i = 0; i < RING_N; i++) {
    uint8_t w[3];
    for (int c = 0; c < 3; c++)
      w[c] = (uint32_t)gamma8[ringPix[i][c] * pegel / 255] * ringHell / 255;
    k = ketteByte(k, w[1]);
    k = ketteByte(k, w[0]);
    k = ketteByte(k, w[2]);
  }
  rmtWriteBlocking(rmtKette, ketteBits, k);
  boardUndKuppel(ws[1][0], ws[1][2], ws[1][1]);
  delayMicroseconds(300);                  // Pause, danach uebernehmen alle Chips
}

static void ringAlle(uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < RING_N; i++) { ringPix[i][0] = r; ringPix[i][1] = g; ringPix[i][2] = b; }
}

// Farbton 0..1535 als Rot, Gruen, Blau
static void tonRgb(uint16_t h, uint8_t *f) {
  uint8_t x = h & 255, y = 255 - x;
  switch (h >> 8) {
    case 0:  f[0] = 255; f[1] = x;   f[2] = 0;   break;
    case 1:  f[0] = y;   f[1] = 255; f[2] = 0;   break;
    case 2:  f[0] = 0;   f[1] = 255; f[2] = x;   break;
    case 3:  f[0] = 0;   f[1] = y;   f[2] = 255; break;
    case 4:  f[0] = x;   f[1] = 0;   f[2] = 255; break;
    default: f[0] = 255; f[1] = 0;   f[2] = y;   break;
  }
}

static void ringBogen(uint16_t ton, uint8_t hell) {
  for (int i = 0; i < RING_N; i++) {
    tonRgb((ton + i * 1536 / RING_N) % 1536, ringPix[i]);
    for (int c = 0; c < 3; c++) ringPix[i][c] = ringPix[i][c] * hell / 255;
  }
}

// Ring in den Farben der Taster, mehrere teilen sich den Kreis
static void ringTaster(uint8_t bits) {
  int f[3], n = 0;
  for (int c = 0; c < 3; c++) if ((bits >> c) & 1) f[n++] = c;
  if (!n) { ringAlle(0, 0, 0); return; }
  for (int i = 0; i < RING_N; i++)
    for (int c = 0; c < 3; c++) ringPix[i][c] = TASTER_FARBE[f[i * n / RING_N]][c];
}

// die ersten n LEDs ab vorne in einer Farbe, der Rest dunkel
static void ringBalken(int n, uint8_t r, uint8_t g, uint8_t b) {
  ringAlle(0, 0, 0);
  for (int i = 0; i < n && i < RING_N; i++) {
    uint8_t *p = ringPix[(ringVorne + i) % RING_N];
    p[0] = r; p[1] = g; p[2] = b;
  }
}

// Lautstaerke: n von RING_N im Verlauf von Gruen nach Rot, der Rest schwach
static void ringSkala(int n) {
  for (int i = 0; i < RING_N; i++) {
    uint8_t *p = ringPix[(ringVorne + i) % RING_N];
    if (i < n) { p[0] = 255 * i / (RING_N - 1); p[1] = 255 - p[0]; p[2] = 0; }
    else       { p[0] = 26;  p[1] = 22;  p[2] = 18; }
  }
}

// Fortschritt der Folge: so weit gehoert leuchtet der Ring, der Rest schwach.
// Im Einschlafmodus warm statt bunt.
static void ringFortschritt(uint16_t ton, uint8_t fort, bool schlaf) {
  int n = 1 + fort * (RING_N - 1) / 255;
  for (int i = 0; i < RING_N; i++) {
    uint8_t *p = ringPix[(ringVorne + i) % RING_N];
    if (schlaf) { p[0] = 255; p[1] = 90; p[2] = 10; }
    else        tonRgb((ton + i * 1536 / RING_N) % 1536, p);
    if (i >= n) for (int c = 0; c < 3; c++) p[c] = p[c] / 12;
  }
}

// Ambilight: dem Bild weich folgen, der Fortschritt als heller Punkt darueber
static void ringAmbi(uint8_t fort) {
  static float glatt[RING_N][3];
  for (int j = 0; j < RING_N; j++) {
    uint8_t *p = ringPix[(ringVorne + j) % RING_N];
    for (int c = 0; c < 3; c++) {
      glatt[j][c] += (ambiZiel[j][c] - glatt[j][c]) * 0.6f;
      p[c] = (uint8_t)glatt[j][c];
    }
  }
  uint8_t *p = ringPix[(ringVorne + fort * RING_N / 256) % RING_N];
  for (int c = 0; c < 3; c++) p[c] = (p[c] + 255) / 2;
}

// Pause: der ganze Ring atmet langsam orange
static void ringAtmen(uint32_t ms) {
  float w = 0.5f - 0.5f * cosf(2.0f * PI * (float)(ms % 2600) / 2600.0f);
  uint8_t h = 30 + (uint8_t)(225 * w);
  ringAlle(h, h * 110 / 255, 0);
}

// Komet einmal rund um den Ring, im Uhrzeigersinn vor, dagegen zurueck
static void ringKomet(uint32_t d, int richtung) {
  ringAlle(0, 0, 0);
  int kopf = (int)(d * RING_N / LICHT_SPUL_MS);
  for (int k = 0; k < 5; k++) {
    int i = kopf - k;
    if (i < 0) break;
    uint8_t *p = ringPix[((int)ringVorne + richtung * i + 2 * RING_N) % RING_N];
    uint8_t h = 255 >> k;
    p[0] = h; p[1] = h; p[2] = h;
  }
}

// ------------------------------------------------------------- Spiele
// Zwei Spiele im Modus LICHT_SPIEL: von selbst laeuft das Echo (der Ring
// spielt die eigenen Drucke mit gleicher Dauer zurueck), merkStart beginnt
// das Merkspiel (der Ring gibt die Folge vor). LICHT_ECHO ist nur das Echo,
// so laeuft es, wenn keine Musik spielt.
static Echo      echo;
static Merkspiel merk;

static void spielSchritt(uint32_t ms, uint8_t bits, uint16_t ton) {
  if (merkStart) { merkStart = false; merk.start(ms, esp_random()); echo = Echo(); }
  if (merkStopp) { merkStopp = false; merk.stopp(); }

  uint8_t vorher = merk.phase;
  merk.takt(ms, bits, esp_random());
  if (merk.phase != vorher && merk.geschafft > spielBest) {
    spielBest = merk.geschafft;
    lichtNvs.putUChar("merkbest", spielBest);
  }
  spielPhase = merk.phase;
  if (merk.phase != Merkspiel::AUS) {
    spielRunde = merk.phase == Merkspiel::FALSCH ? merk.geschafft : merk.runde;
    spielZeig  = merk.licht;
    if (merk.phase == Merkspiel::RICHTIG) ringBogen(ms * 3 % 1536, 255);
    else                                  ringTaster(merk.licht);
    // die Taster zeigen mit: nur der leuchtet, der gerade dran ist
    if (merk.phase != Merkspiel::EINGABE)
      for (int c = 0; c < 3; c++) wsFarbe[0][c] = (merk.licht >> c) & 1 ? 255 : 0;
    return;
  }

  echo.takt(ms, vorher == Merkspiel::AUS ? bits : 0, 0);
  switch (echo.zustand) {
    case Echo::SPIELEN:
      spielZeig = echo.folge[echo.stelle].bits;
      ringTaster(spielZeig);
      break;
    case Echo::VOR:
    case Echo::NACH:
      spielZeig = 0;
      ringAlle(0, 0, 0);
      break;
    default:
      spielZeig = bits;
      if (lichtPause && echo.zustand != Echo::ZUHOEREN) ringAtmen(ms);
      else ringBogen(ton, echo.zustand == Echo::ZUHOEREN ? LAUSCHEN : 255);
  }
}

// Autorennen: vor dem Start Regenbogen, beim Zaehlen rot, orange, gelb und
// dann gruen wie eine Startampel, beim Fahren kreisen zwei Lichter so schnell
// wie das Auto und werden dabei von gruen nach rot, nach dem Unfall blinkt
// der Ring rot. Beim Fahren leuchten nur Gruen (links) und Rot (rechts).
// Ist die Polizei hinter einem her, blinkt der Ring blau.
// Phasen 10 bis 12 gehoeren dem Abrissspiel: Kraft, Explosion, Regenbogen,
// 13 und 14 dem Steinespiel: Farbe des Steins, volle Reihen (Zahl in rennZahl).
static void rennenLicht(uint32_t ms, uint16_t ton) {
  static float    lauf = 0;
  static uint32_t vor = 0;
  float dt = (ms - vor) / 1000.0f;
  vor = ms;
  if (dt > 0.1f) dt = 0.1f;
  uint32_t d = ms - rennSeit;
  switch (rennPhase) {
    case 1: {
      int z = rennZahl;
      if (z >= 3)      ringAlle(255, 0, 0);
      else if (z == 2) ringAlle(255, 80, 0);
      else if (z == 1) ringAlle(255, 190, 0);
      else             ringAlle(0, 255, 0);
      break;
    }
    case 2: {
      uint8_t t = rennTempo;
      const uint8_t weiss = rennSchild ? ((ms / 160) % 2 ? 255 : 0) : 70;   // Schild zuenden, sonst Hupe
      if (d < 500) { ringAlle(0, 255, 0); break; }          // los!
      uint32_t seit = rennBummSeit;
      if (seit && ms - seit < 450) {                         // Unfall: dreimal kurz rot
        if ((ms - seit) % 150 < 90) ringAlle(255, 0, 0); else ringAlle(0, 0, 0);
        wsFarbe[0][1] = weiss;
        break;
      }
      if (rennPolizei) {                                     // Blaulicht: zwei Haelften im Wechsel
        bool a = (ms / 140) % 2;
        for (int i = 0; i < RING_N; i++) {
          ringPix[i][0] = ringPix[i][1] = 0;
          ringPix[i][2] = ((i < RING_N / 2) == a) ? 255 : 0;
        }
        wsFarbe[0][1] = weiss;
        break;
      }
      lauf += dt * (0.7f + t * 2.8f / 255.0f) * RING_N;      // Umdrehungen je Sekunde
      if (lauf >= RING_N) lauf -= RING_N * (int)(lauf / RING_N);
      ringAlle(0, 0, 0);
      for (int k = 0; k < 2; k++)
        for (int s = 0; s < 4; s++) {                          // Kopf und Schweif
          int i = ((int)lauf + k * RING_N / 2 - s + RING_N) % RING_N;
          int h = 255 >> s;
          ringPix[i][0] = t * h / 255;
          ringPix[i][1] = (255 - t) * h / 255;
          ringPix[i][2] = 0;
        }
      wsFarbe[0][1] = weiss;
      break;
    }
    case 3:
      if (d < 1200) { if (d % 300 < 150) ringAlle(255, 0, 0); else ringAlle(0, 0, 0); }
      else ringAlle(70, 0, 0);
      break;
    case 10: {                                               // Abrissspiel (burg.h): Kraft des Katapults
      int t = rennTempo, n = (t * RING_N + 127) / 255;
      if (!t) { uint8_t h = 40 + 30 * sinf(ms / 700.0f); ringAlle(h, h * 2 / 3, 0); break; }
      for (int i = 0; i < RING_N; i++) {
        ringPix[i][0] = i < n ? min(255, i * 2 * 255 / RING_N) : 0;
        ringPix[i][1] = i < n ? min(255, (RING_N - i) * 2 * 255 / RING_N) : 0;
        ringPix[i][2] = 0;
      }
      break;
    }
    case 11: {                                               // Explosion
      uint8_t h = d < 500 ? 255 - d * 255 / 500 : 0;
      ringAlle(h, h / 3, 0);
      break;
    }
    case 13: {                                               // Steinespiel (steine.h): Farbe des Steins, atmet leicht
      float h = 0.34f + 0.08f * sinf(ms / 600.0f);
      ringAlle(rennRgb[0] * h, rennRgb[1] * h, rennRgb[2] * h);
      break;
    }
    case 14:                                                 // volle Reihen: weiss, bei vier Regenbogen
      if (rennZahl >= 4) { if (d % 140 < 90) ringBogen(ton, 255); else ringAlle(255, 255, 255); }
      else { uint8_t h = d < 400 ? 255 - d * 200 / 400 : 55; ringAlle(h, h, h); }
      break;
    default:
      ringBogen(ton, 255);
  }
}

// ------------------------------------------------------------- Kuppel
// Laeuft mit dem Ring mit: dessen mittlere Farbe, so hell wie seine hellste LED.
// Mischt sich der Ring zu Grau (Regenbogen), zaehlt die LED vorne. Beim Bild und
// beim Musikplayer die Farbe des Metalltasters. Weich, damit oben nichts blitzt.
static void kuppelSchritt(uint32_t ms, uint8_t modus, bool ambi, uint8_t pegel) {
  int  hell = KUPPEL_LEISE;
  bool flott = false;                      // Ereignis: schnell an, langsam aus
  uint32_t d = ms - rennSeit;
  if (justierung) hell = 0;
  else if (modus == LICHT_LAMPE && !lichtAusFort) { hell = lampeKuppel ? 255 : 0; flott = true; }
  else if (modus == LICHT_LAVA && !lichtAusFort) hell = KUPPEL_EFFEKT;   // beleuchtet die Figur
  else if (modus == LICHT_FEUER && !lichtAusFort) { hell = KUPPEL_EFFEKT; flott = true; }
  else if (lichtAusFort || modus == LICHT_ZAHL || modus == LICHT_SPIEL || modus == LICHT_ECHO) {
    hell = KUPPEL_SPIEL; flott = true;
    if (!lichtAusFort && modus != LICHT_ZAHL && spielPhase == Merkspiel::AUS && !spielZeig) {
      hell = KUPPEL_LEISE; flott = false;  // Regenbogen, keiner drueckt
    }
  } else if (modus == LICHT_RAKETE) { hell = KUPPEL_EFFEKT; flott = true; }
  else if (modus == LICHT_RENNEN) {
    flott = true;
    switch (rennPhase) {
      case 1:  hell = KUPPEL_SPIEL; break;
      case 2:                              // beim Fahren dunkel, nur wenn etwas passiert
        if (rennBummSeit && ms - rennBummSeit < 450) hell = KUPPEL_EFFEKT;
        else hell = d < 500 || rennPolizei ? KUPPEL_SPIEL : 0;
        break;
      case 3:  hell = d < 1200 ? KUPPEL_EFFEKT : 0; break;
      case 10: hell = 0; break;            // Zielen: dunkel
      case 11: hell = KUPPEL_EFFEKT; break;
      case 14: hell = KUPPEL_EFFEKT; break;
      default: flott = false;              // Stein, Regenbogen
    }
  } else if (ambi && lichtMusik) hell = KUPPEL_MUSIK;

  float f[3] = { 0, 0, 0 };
  if (ambi && !lichtAusFort) for (int c = 0; c < 3; c++) f[c] = ambiKnopf[c];
  else if (modus == LICHT_RENNEN && rennPhase == 13) for (int c = 0; c < 3; c++) f[c] = rennRgb[c];
  else if (modus == LICHT_LAMPE && !lichtAusFort) for (int c = 0; c < 3; c++) f[c] = lampeJetzt[c];   // auch bei dunklem Ring
  else {
    float spitze = 0;
    for (int i = 0; i < RING_N; i++)
      for (int c = 0; c < 3; c++) { f[c] += ringPix[i][c]; spitze = max(spitze, (float)ringPix[i][c]); }
    float hi = max(f[0], max(f[1], f[2])), lo = min(f[0], min(f[1], f[2]));
    if (hi > 0 && hi - lo < hi * 0.3f) for (int c = 0; c < 3; c++) f[c] = ringPix[ringVorne][c];
    else if (hi > 0)                   for (int c = 0; c < 3; c++) f[c] *= spitze / hi;
  }
  for (int c = 0; c < 3; c++) {
    float z = (float)gamma8[(int)constrain(f[c], 0.0f, 255.0f)] * hell / 255.0f * pegel / 255.0f;
    kuppelRgb[c] += (z - kuppelRgb[c]) * (flott ? (z > kuppelRgb[c] ? 0.35f : 0.12f) : 0.08f);
  }
}

// --------------------------------------------------------- Ausrichten
// Rot und Gruen 3 s zusammen halten: nur noch eine Ring-LED leuchtet weiss.
// Rot und Gruen schieben sie weiter, der Metalltaster speichert sie als
// "vorne". Ohne Druck ist nach einer Minute Schluss, dann bleibt alles.
static uint8_t  justAlt = 5;
static uint32_t justSeit = 0;

static void justSchritt(uint32_t ms, uint8_t bits, uint8_t vorher, bool *losWarten) {
  static uint32_t wdh = 0;
  bool schieb = false;
  if (bits != vorher) { justSeit = wdh = ms; schieb = bits; }
  else if ((bits == T_ROT || bits == T_GRUEN) && ms - justSeit >= 500 && ms - wdh >= 150) {
    wdh = ms;
    schieb = true;
  }
  if (schieb && bits == T_ROT)   ringVorne = (ringVorne + 1) % RING_N;
  if (schieb && bits == T_GRUEN) ringVorne = (ringVorne + RING_N - 1) % RING_N;
  bool fertig = schieb && bits == T_METALL;
  if (fertig) lichtNvs.putUChar("vorne", ringVorne);
  else if (!bits && ms - justSeit >= 60000) { ringVorne = justAlt; fertig = true; }
  if (fertig) { justierung = false; *losWarten = true; }
}

// ---------------------------------------------------------------- Task
static void lichtTask(void *) {
  uint8_t  kand = 0, stabil = 0, vorher = 0, pegel = 0;
  uint32_t kandSeit = 0, bildZeit = 0, halteSeit = 0;
  uint8_t  modusAlt = 255;                 // Modus des vorigen Bildes
  bool     losWarten = true;               // Taster zaehlen erst, wenn alle einmal los waren

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(10));
    uint32_t ms = millis();

    uint8_t roh = (int32_t)(tastenSimBis - ms) > 0 ? (uint8_t)tastenSim : tasterRoh();
    if (roh != kand) { kand = roh; kandSeit = ms; }
    if (ms - kandSeit >= 50) stabil = kand;
    uint8_t bits = stabil;
    if (losWarten) { if (!bits) losWarten = false; bits = 0; }

    uint8_t modus = lichtModus;
    if (justierung) {
      justSchritt(ms, bits, vorher, &losWarten);
    } else {
      if (bits != vorher) {
        TastenWechsel w = { bits, vorher };
        xQueueSend(tastenQ, &w, 0);
      }
      // Ring ausrichten: Gruen, Weiss und Rot zusammen 5 s halten
      // (Gruen + Rot allein ist der Einschlafmodus, siehe main.cpp)
      if (modus == LICHT_AUS || modus == LICHT_SPIEL || modus == LICHT_RENNEN ||
          bits != (T_ROT | T_GRUEN | T_WEISS)) halteSeit = ms;
      else if (ms - halteSeit >= 5000) {
        justierung = losWarten = true;
        justAlt = ringVorne;
        justSeit = ms;
      }
    }
    bool wechsel = bits != vorher;
    vorher = bits;
    tastenJetzt = bits;

    if (!wechsel && ms - bildZeit < 20) continue;
    bildZeit = ms;

    uint16_t ton = ms / 20 * 6 % 1536;     // eine Umdrehung in 5,1 s
    for (int c = 0; c < 3; c++) wsFarbe[0][c] = (bits >> c) & 1 ? GEDRUECKT : 255;
    uint8_t m[3];                          // Metalltaster: die Farbe, die vorne ist
    tonRgb((ton + ringVorne * 1536 / RING_N) % 1536, m);
    bool ambi = ambiAn && lichtFort && !lichtSchlaf && modus == LICHT_BOGEN;
    if (ambi) memcpy(m, ambiKnopf, 3);
    if (bits & T_METALL) for (int c = 0; c < 3; c++) m[c] = m[c] * GEDRUECKT / 255;
    wsFarbe[1][0] = m[0];
    wsFarbe[1][1] = m[2];
    wsFarbe[1][2] = m[1];

    bool spiel = modus == LICHT_SPIEL || modus == LICHT_ECHO;
    if (modus == LICHT_ECHO && spielPhase) { merk.stopp(); spielPhase = 0; }
    if (!spiel && (spielPhase || echo.zustand != Echo::RUHE)) {
      merk.stopp();
      echo = Echo();
      spielPhase = spielZeig = 0;
    }
    if (justierung) {
      wsFarbe[0][1] = 0;                   // Weiss tut hier nichts
      memset(wsFarbe[1], 255, 3);
      ringAlle(0, 0, 0);
      memset(ringPix[ringVorne], 255, 3);
    } else if (spiel) {
      spielSchritt(ms, bits & 7, ton);
    } else if (modus == LICHT_RENNEN) {
      rennenLicht(ms, ton);
    } else if (modus == LICHT_LAMPE) {
      static float    h = 0, kerze = 1, kerzeZiel = 1;
      static uint32_t kerzeSeit = 0;
      if (modusAlt != LICHT_LAMPE) h = 0;              // weich angehen
      h += (0.25f + 0.75f * (lampeStufe - 1) / (LAMPE_STUFEN - 1) - h) * 0.12f;
      uint8_t f[3] = { lampeRgb[0], lampeRgb[1], lampeRgb[2] };
      float   e = h;
      switch (lampeEffekt) {
        case LAMPE_ATMEN:                              // 6 s je Atemzug, nie ganz dunkel
          e *= 0.6f - 0.4f * cosf(2.0f * PI * (float)(ms % 6000) / 6000.0f);
          break;
        case LAMPE_WECHSEL:                            // einmal durch alle Farben in rund einer Minute
          tonRgb(ms / 40 % 1536, f);
          break;
        case LAMPE_KERZE:
          if (ms - kerzeSeit >= 90) { kerzeSeit = ms; kerzeZiel = 0.55f + 0.45f * (float)random(1000) / 1000.0f; }
          kerze += (kerzeZiel - kerze) * 0.25f;
          e *= kerze;
          break;
        default: break;
      }
      // Strom: nicht mehr als Warmweiss. Die Gammakurve ist x^2,2, also skaliert
      // der Faktor k vor der Kurve den Strom um k^2,2.
      const int strom = gamma8[f[0]] + gamma8[f[1]] + gamma8[f[2]];
      const int grenze = gamma8[LAMPE_RGB[0]] + gamma8[LAMPE_RGB[1]] + gamma8[LAMPE_RGB[2]];
      if (strom > grenze) e *= powf((float)grenze / strom, 1.0f / 2.2f);
      for (int c = 0; c < 3; c++) lampeJetzt[c] = f[c] * e;
      if (lampeRing) ringAlle(lampeJetzt[0], lampeJetzt[1], lampeJetzt[2]);
      else           ringAlle(0, 0, 0);
      wsFarbe[1][0] = lampeJetzt[0];                   // Metalltaster: Rot, Blau, Gruen
      wsFarbe[1][1] = lampeJetzt[2];
      wsFarbe[1][2] = lampeJetzt[1];
    } else if (modus == LICHT_LAVA) {                  // zwei traege Wellen aus Rand- und Kernfarbe
      const float h = 0.35f + 0.65f * (lavaStufe - 1) / (LAMPE_STUFEN - 1), t = ms / 1000.0f;
      for (int i = 0; i < RING_N; i++) {
        const float a = 2.0f * PI * i / RING_N;
        const float k = 0.5f + 0.25f * sinf(a + t * 0.5f) + 0.25f * sinf(2 * a - t * 0.33f);
        const float l = h * (0.72f + 0.28f * sinf(a - t * 0.41f));
        for (int c = 0; c < 3; c++)
          ringPix[i][c] = (lavaRgb[0][c] + ((int)lavaRgb[1][c] - lavaRgb[0][c]) * k * k) * l;
      }
      memset(wsFarbe[0], 0, 3);                        // Flossentaster aus
      const uint8_t *v = ringPix[ringVorne];
      wsFarbe[1][0] = v[0]; wsFarbe[1][1] = v[2]; wsFarbe[1][2] = v[1];
    } else if (modus == LICHT_FEUER) {                 // wie Fire2012: abkuehlen, zum Nachbarn wandern, Funken zuenden
      static float hitze[RING_N];
      const float  g = (feuerStufe - 1) / (float)(LAMPE_STUFEN - 1);
      static Knack::Leser leser;
      static float    schub = 0;                       // ganzer Ring etwas heller, hoechstens 2 mal je Sekunde
      static uint32_t schubSeit = 0;
      const float     kn = knack.hole(leser, ms);      // Knackser ist jetzt zu hoeren: an einer Stelle auflodern
      if (kn > 0) {
        const int wo = random(RING_N), weit = kn > 0.6f ? 2 : 1;
        for (int i = -weit; i <= weit; i++) {
          float &h = hitze[(wo + i + RING_N) % RING_N];
          h = max(h, (0.6f + 0.4f * kn) * (i ? 0.75f : 1.0f));
        }
        if (kn > 0.5f && ms - schubSeit > 500) { schub = 0.14f * kn; schubSeit = ms; }
      }
      schub *= 0.93f;
      const float  grund = (0.22f + 0.30f * g) * feuerHell + schub;
      if ((int)random(1000) < 90 + 130 * g) hitze[random(RING_N)] = 0.75f + 0.25f * random(1000) / 1000.0f;
      float vor = hitze[RING_N - 1];
      for (int i = 0; i < RING_N; i++) {
        const float jetzt = hitze[i], nach = i + 1 < RING_N ? hitze[i + 1] : hitze[0];
        hitze[i] = (0.80f * jetzt + 0.10f * vor + 0.10f * nach) * 0.965f;
        vor = jetzt;
        const float h = min(1.0f, grund + hitze[i] * (0.45f + 0.55f * g));
        for (int c = 0; c < 3; c++) {
          const float w = h < 0.5f ? feuerRgb[0][c] + ((int)feuerRgb[1][c] - feuerRgb[0][c]) * h * 2
                                   : feuerRgb[1][c] + ((int)feuerRgb[2][c] - feuerRgb[1][c]) * (h - 0.5f) * 2;
          ringPix[i][c] = w * (0.35f + 0.65f * h);
        }
      }
      memset(wsFarbe[0], 0, 3);                        // Flossentaster aus wie bei der Lava
      const uint8_t *v = ringPix[ringVorne];
      wsFarbe[1][0] = v[0]; wsFarbe[1][1] = v[2]; wsFarbe[1][2] = v[1];
    } else if (modus == LICHT_STANDBY) {
      ringAlle(0, 0, 0);
      memset(wsFarbe[0], 0, 3);                        // Flossentaster aus
      float w = 0.5f - 0.5f * cosf(2.0f * PI * (float)(ms % 4000) / 4000.0f);
      wsFarbe[1][0] = 0; wsFarbe[1][1] = 0;            // Metalltaster: Rot, Blau, Gruen
      wsFarbe[1][2] = 35 + (uint8_t)(220 * w);
    } else if (modus == LICHT_ZAHL) {
      int n = lichtWert;
      ringBalken(n * 2, n <= 4 ? 255 : 0, n <= 4 ? 0 : 255, 0);
    } else if (modus == LICHT_RAKETE) {
      uint32_t d = ms - lichtStartSeit;
      if (d < 180) ringAlle(255, 255, 255);            // Zuendblitz
      else {                                           // Feuer, eine heisse Stelle kreist
        int kopf = (ms / 30) % RING_N;
        for (int i = 0; i < RING_N; i++) {
          int a = abs(i - kopf);
          if (a > RING_N / 2) a = RING_N - a;
          uint32_t z = esp_random();
          int h = 150 + z % 106 - a * 9;
          if (h < 60) h = 60;
          ringPix[i][0] = h;
          ringPix[i][1] = h * (40 + (z >> 8) % 120) / 255;
          ringPix[i][2] = a == 0 ? h / 2 : 0;
        }
      }
      uint32_t z = esp_random();                       // Metalltaster flackert mit
      wsFarbe[1][0] = 255; wsFarbe[1][1] = 0; wsFarbe[1][2] = 50 + z % 140;
    } else if (ambi) {
      ringAmbi(lichtFort);
    } else if (lichtFort) {
      ringFortschritt(ton, lichtFort, lichtSchlaf);
    } else {
      ringBogen(ton, 255);
    }
    if (!justierung && modus != LICHT_AUS && modus != LICHT_SPIEL && modus != LICHT_STANDBY &&
        modus != LICHT_RENNEN && modus != LICHT_LAMPE && modus != LICHT_LAVA && modus != LICHT_FEUER) {
      if (lichtSpul && ms - lichtSpulSeit < LICHT_SPUL_MS) ringKomet(ms - lichtSpulSeit, lichtSpul);
      if ((int32_t)(lichtVolBis - ms) > 0) ringSkala((lichtVol * RING_N + 6) / 12);
      uint32_t d = ms - lichtBlitzSeit;
      if (lichtBlitzSeit && d < 600) {
        uint32_t f = d % 300 < 150 ? lichtBlitzRgb : 0;
        ringAlle(f >> 16, (f >> 8) & 255, f & 255);
      }
    }
    // Metalltaster gehalten: roter Kreis waechst bis zum Ausschalten
    if (!justierung && lichtAusFort) {
      ringAlle(0, 0, 0);
      int n = 1 + lichtAusFort * (RING_N - 1) / 255;
      for (int i = 0; i < n; i++) { uint8_t *p = ringPix[(ringVorne + i) % RING_N]; p[0] = 255; }
    }

    int ziel = modus == LICHT_AUS && !justierung ? 0 : lichtSchlaf && !lichtAusFort && modus != LICHT_LAMPE && modus != LICHT_LAVA && modus != LICHT_FEUER ? 90 : 255;
    if (pegel < ziel) pegel = min(255, pegel + 15);
    if (pegel > ziel) pegel = max(0, pegel - 10);
    ringHell = justierung || lichtAusFort ? RING_HELL : modus == LICHT_LAMPE ? LAMPE_RING : modus == LICHT_LAVA || modus == LICHT_FEUER ? LAVA_RING : RING_HELL;
    modusAlt = modus;
    kuppelSchritt(ms, modus, ambi, pegel);
    ketteZeigen(pegel);
  }
}

#if KUPPEL_TEST
#include <soc/io_mux_reg.h>
// Zaehlt die gesendeten Impulse direkt am Stift (nur GPIO 32 bis 48)
static void messImpulse(uint8_t pin) {
  rmt_data_t d[24];
  for (int i = 0; i < 24; i++) { d[i].level0 = 1; d[i].duration0 = 26; d[i].level1 = 0; d[i].duration1 = 20; }
  PIN_INPUT_ENABLE(GPIO_PIN_MUX_REG[pin]);
  gpio_matrix_out(pin, boardSignal, false, false);
  uint32_t bit = 1u << (pin - 32), n = 0, hoch = 0, proben = 0, vor = 0;
  portDISABLE_INTERRUPTS();
  rmtWrite(rmtBoard, d, 24);
  uint32_t t0 = ESP.getCycleCount();
  while (ESP.getCycleCount() - t0 < 240 * 60) {
    uint32_t x = GPIO.in1.val & bit;
    if (x && !vor) n++;
    if (x) hoch++;
    proben++;
    vor = x;
  }
  portENABLE_INTERRUPTS();
  delay(2);
  gpio_matrix_out(pin, SIG_GPIO_OUT_IDX, false, false);
  logbuch.printf("Messung %u: %u von 24 Impulsen, hoch %u von %u Proben\n", (unsigned)pin,
                 (unsigned)n, (unsigned)hoch, (unsigned)proben);
}

// Pegel mit Pull-down und Pull-up (Kurzschluss?) und Ladezeit ueber den
// Pull-up: mit Ader und Platine dran dauert sie laenger als am leeren Stift.
static void messLeitung(uint8_t pin) {
  pinMode(pin, INPUT_PULLDOWN); delay(3); int ab = digitalRead(pin);
  pinMode(pin, INPUT_PULLUP);   delay(3); int auf = digitalRead(pin);
  volatile uint32_t *ein = pin < 32 ? &GPIO.in : &GPIO.in1.val;
  uint32_t bit = 1u << (pin & 31), summe = 0;
  bool ende = false;
  for (int k = 0; k < 32; k++) {
    digitalWrite(pin, LOW);
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT_OUTPUT);
    delayMicroseconds(50);
    portDISABLE_INTERRUPTS();
    if (pin < 32) GPIO.enable_w1tc = bit; else GPIO.enable1_w1tc.val = bit;
    uint32_t t0 = ESP.getCycleCount(), t = 0;
    while (!(*ein & bit)) {
      t = ESP.getCycleCount() - t0;
      if (t > 240 * 100) { ende = true; break; }
    }
    portENABLE_INTERRUPTS();
    summe += t;
  }
  // Schwach treiben (rund 5 mA): mit 100 Ohm direkt an GND bleibt der Stift auf 0
  gpio_set_drive_capability((gpio_num_t)pin, GPIO_DRIVE_CAP_0);
  digitalWrite(pin, HIGH);
  gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT_OUTPUT);
  delayMicroseconds(200);
  int schwach = digitalRead(pin);
  digitalWrite(pin, LOW);
  gpio_set_drive_capability((gpio_num_t)pin, GPIO_DRIVE_CAP_DEFAULT);
  pinMode(pin, INPUT);
  logbuch.printf("Messung %u: schwach getrieben %d\n", (unsigned)pin, schwach);
  logbuch.printf("Messung %u: Pull-down %d, Pull-up %d, Ladezeit %u ns%s\n", (unsigned)pin, ab, auf,
                 (unsigned)(summe / 32 * 1000 / 240), ende ? " (kommt nicht hoch)" : "");
}
#endif

static bool lichtBegin() {
  for (int i = 0; i < 256; i++) gamma8[i] = (uint8_t)(powf(i / 255.0f, 2.2f) * 255.0f + 0.5f);
  lichtNvs.begin("licht", false);
  ringVorne = lichtNvs.getUChar("vorne", ringVorne) % RING_N;
  spielBest = lichtNvs.getUChar("merkbest", 0);
  tastenQ = xQueueCreate(16, sizeof(TastenWechsel));
#if KUPPEL_TEST
  messLeitung(9);                          // Vergleich: Stift ohne Buchse, nichts dran
  messLeitung(PIN_LICHT);                  // Vergleich: gleiche Platine, laeuft
  messLeitung(PIN_KUPPEL);
#endif
  // 3 der 4 Speicherbloecke fuer die Kette, der vierte fuer die LED am Board und die Kuppel
  rmtKette = rmtInit(PIN_LICHT, RMT_TX_MODE, RMT_MEM_192);
  rmtBoard = rmtInit(PIN_LED_BOARD, RMT_TX_MODE, RMT_MEM_64);
  if (!rmtKette) { logbuch.println("Licht: RMT startet nicht"); return false; }
  rmtSetTick(rmtKette, 25);
  if (rmtBoard) {
    rmtSetTick(rmtBoard, 25);
    boardSignal = GPIO.func_out_sel_cfg[PIN_LED_BOARD].func_sel;   // welchen Kanal rmtInit genommen hat
    gpio_matrix_out(PIN_LED_BOARD, SIG_GPIO_OUT_IDX, false, false);
    digitalWrite(PIN_LED_BOARD, LOW);
    pinMode(PIN_KUPPEL, OUTPUT);
    digitalWrite(PIN_KUPPEL, LOW);
#if KUPPEL_TEST
    messImpulse(PIN_LED_BOARD);
    messImpulse(PIN_KUPPEL);
#endif
    logbuch.printf("Licht: Board-LED und Kuppel an RMT-Signal %u\n", (unsigned)boardSignal);
  } else logbuch.println("Licht: kein RMT fuer Board-LED und Kuppel");
  xTaskCreatePinnedToCore(lichtTask, "licht", 4096, nullptr, 2, nullptr, 1);
  return true;
}

// Taster von aussen druecken (Web), wirkt ms lang
static void tasteSimulieren(uint8_t bits, uint32_t ms) {
  tastenSim = bits;
  tastenSimBis = millis() + ms;
}
