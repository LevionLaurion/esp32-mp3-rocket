// Foot: four buttons and the lights
// Buttons: resistor ladder on one analog pin. Green 90, white 210, red 330, metal button.
// Lights:  47 -> 100 Ohm -> WS2811 no. 1 (fin buttons) -> no. 2 (metal button) -> ring, 20 LEDs
//          42 -> 100 Ohm -> WS2811 in the dome, follows the ring
// Runs in its own task on core 1. loop() sets lichtModus and reads presses from tastenQ.

#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <soc/gpio_struct.h>
#include <soc/gpio_sig_map.h>
#include "pins.h"
#include "merkspiel.h"
#include "knack.h"
#include "echo.h"

#define T_GRUEN   1            // fin 90
#define T_WEISS   2            // fin 210
#define T_ROT     4            // fin 330
#define T_METALL  8

#define RING_N    20
#define RING_HELL 60           // of 255; above 128 it draws a lot of current from USB

enum LichtModus : uint8_t {
  LICHT_AUS,                   // all dark, fades out
  LICHT_BOGEN,                 // rainbow, buttons lit
  LICHT_ZAHL,                  // countdown: lichtWert 10..0
  LICHT_RAKETE,                // fire
  LICHT_SPIEL,                 // button games
  LICHT_ECHO,                  // idle: the ring mirrors the buttons
  LICHT_STANDBY,               // clock: all dark, the metal button breathes green
  LICHT_RENNEN,                // racing (main.cpp)
  LICHT_LAMPE,                 // all warm white
  LICHT_LAVA,                  // lava lamp (lava.h)
  LICHT_FEUER                  // campfire (feuer.h)
};
// Lamp: maximum of the ring, of 255. About 0.5 A in warm white (calculated).
#define LAMPE_RING   180
#define LAMPE_STUFEN 10
static const uint8_t LAMPE_RGB[3] = { 255, 200, 120 };   // before the gamma curve
static volatile bool    lampeAn    = false;
static volatile uint8_t lampeStufe = LAMPE_STUFEN;
// Set from the web page (do=lampe). No color draws more current than warm white.
enum LampeEffekt : uint8_t { LAMPE_FEST, LAMPE_ATMEN, LAMPE_WECHSEL, LAMPE_KERZE, LAMPE_EFFEKTE };
static volatile uint8_t lampeRgb[3] = { 255, 200, 120 };
static volatile uint8_t lampeEffekt = LAMPE_FEST;
static volatile bool    lampeRing   = true;
static volatile bool    lampeKuppel = true;
static float            lampeJetzt[3];
static volatile uint8_t lavaStufe  = 6;
static uint8_t          lavaRgb[2][3];                   // wax at the edge and in the core
#define LAVA_RING    120
static volatile uint8_t feuerStufe = 6;
static volatile float   feuerHell  = 0.8f;
static Knack            knack;                           // crackles in the campfire sound
static uint8_t          feuerRgb[3][3];                  // embers, flame, hot flame
static uint8_t          ringHell   = RING_HELL;

// loop() -> task
static volatile uint8_t  lichtModus     = LICHT_BOGEN;
static volatile uint8_t  lichtWert      = 0;
static volatile uint8_t  lichtVol       = 0;    // 0..12, shown for 1.4 s
static volatile uint32_t lichtVolBis    = 0;
static volatile uint32_t lichtBlitzSeit = 0;    // card detected
static volatile int8_t   lichtSpul      = 0;    // seek: -1 back, 1 forward
static volatile uint32_t lichtBlitzRgb  = 0xFFFFFF; // its color: green OK, red error
static volatile uint8_t  lichtFort      = 0;    // track progress 1..255, 0 = none
static volatile bool     lichtPause     = false; // paused: ring breathes orange
static volatile bool     lichtSchlaf    = false; // sleep mode: dimmed, warm
static volatile uint8_t  lichtAusFort   = 0;    // metal button held: red circle grows
static volatile uint32_t lichtSpulSeit  = 0;
static volatile uint32_t lichtStartSeit = 0;    // rocket launch: ignition
#define LICHT_SPUL_MS 500
// Ambilight: colors of the picture. Index 0 = front.
static volatile bool     ambiAn = false;
static uint8_t           ambiZiel[RING_N][3];
static uint8_t           ambiKnopf[3];          // metal button: strongest moving color
static volatile bool     merkStart = false, merkStopp = false;
// Racing: phase (0 ready, 1 countdown, 2 driving, 3 crash), speed 0..255,
// rennSeit = start of the phase, rennPolizei = police is chasing
static volatile uint8_t  rennPhase = 0, rennTempo = 0, rennZahl = 0, rennPolizei = 0;
static volatile uint32_t rennSeit  = 0;
static volatile uint32_t rennBummSeit = 0;
static volatile bool     rennSchild = false;    // shield ready: white blinks
static volatile uint8_t  rennRgb[3] = { 0, 0, 0 };   // falling blocks: color of the block or of the pinball/breakout/bike world
static volatile uint8_t  rennBlitz[3] = { 0, 0, 0 };  // hits in pinball, breakout, bike
static volatile uint32_t rennBlitzSeit = 0;

// task -> loop()
struct TastenWechsel { uint8_t bits, vorher; };
static QueueHandle_t     tastenQ = nullptr;
static volatile uint8_t  tastenJetzt  = 0;      // pressed now, debounced
static volatile uint16_t tastenMv     = 0;
static volatile bool     justierung   = false;  // ring alignment active
static volatile uint8_t  spielPhase   = 0;
static volatile uint8_t  spielRunde   = 0;
static volatile uint8_t  spielBest    = 0;
static volatile uint8_t  spielZeig    = 0;

// Button press from the web, works like a real one
static volatile uint8_t  tastenSim    = 0;
static volatile uint32_t tastenSimBis = 0;

// ---- Buttons
// Thresholds between the eight voltage steps, in mV. Measured:
// red 164, none 527, white 1862, green 2174, metal button 3153.
static const uint16_t STUFE_MV[8]   = { 359, 733, 1073, 1398, 1723, 2024, 2333, 2688 };
static const uint8_t  STUFE_BITS[9] = { 4, 0, 6, 5, 7, 2, 1, 3, 8 };

static uint8_t tasterRoh() {
  uint32_t s = 0;
  for (int k = 0; k < 16; k++) s += analogReadMilliVolts(PIN_TASTER);
  uint16_t mv = s / 16;
  tastenMv = mv;
  if (mv < 100) return 0;                  // wire open or at GND
  int i = 0;
  while (i < 8 && mv >= STUFE_MV[i]) i++;
  return STUFE_BITS[i];
}

// ---- LED chain
static Preferences lichtNvs;
static rmt_obj_t  *rmtKette = nullptr, *rmtBoard = nullptr;
static rmt_data_t  ketteBits[(2 + RING_N) * 24];
static uint8_t     gamma8[256];
static uint8_t     wsFarbe[2][3];          // no. 1: green, white, red; no. 2: red, blue, green
static uint8_t     ringPix[RING_N][3];     // red, green, blue
// Maximum per output: the three button LEDs differ in brightness.
static uint8_t     wsMax[2][3] = { { 255, 70, 120 }, { 255, 255, 255 } };
static uint8_t     ringVorne = 5;          // this ring LED is at the front (0..19)

static const uint8_t TASTER_FARBE[3][3] = { { 0, 255, 0 }, { 255, 255, 255 }, { 255, 0, 0 } };
#define GEDRUECKT 110
#define LAUSCHEN  90

static int ketteByte(int k, uint8_t w) {   // 25 ns clock
  for (int b = 7; b >= 0; b--, k++) {
    bool eins = (w >> b) & 1;
    ketteBits[k].level0 = 1;
    ketteBits[k].duration0 = eins ? 26 : 12;
    ketteBits[k].level1 = 0;
    ketteBits[k].duration1 = eins ? 20 : 36;
  }
  return k;
}

// LED on the board (GRB) and dome (RGB). They share one RMT channel, switched
// between pins 48 and 42 for each frame. 25 ns clock.
static uint32_t boardSignal = SIG_GPIO_OUT_IDX;

// Test mode: 1 = dome always white, 0 = normal
#define KUPPEL_TEST 0
// 0 = dome dark, 1 = follows the ring. Needs common anode RGB LEDs.
#define KUPPEL_AN   1
// The dome LEDs glare, so keep them low. Maximum of 255:
#define KUPPEL_LEISE   10      // rainbow, stories, falling blocks
#define KUPPEL_MUSIK   20      // music player
#define KUPPEL_SPIEL   25      // button games, countdown, police
#define KUPPEL_EFFEKT  60      // short: launch, crash, explosion
static volatile bool lichtMusik = false;
static float kuppelRgb[3];

static void einePixel(uint8_t pin, const uint8_t *farbe, bool ws2811) {
  rmt_data_t d[24];
  for (int i = 0; i < 24; i++) {
    bool eins = farbe[i / 8] & (0x80 >> (i % 8));
    d[i].level0 = 1;
    d[i].duration0 = ws2811 ? (eins ? 26 : 12) : (eins ? 32 : 16);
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

static void ketteZeigen(uint8_t pegel) {   // pegel: dim everything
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
  delayMicroseconds(300);                  // pause, then all chips take over
}

static void ringAlle(uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < RING_N; i++) { ringPix[i][0] = r; ringPix[i][1] = g; ringPix[i][2] = b; }
}

// Hue 0..1535 as red, green, blue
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

// Ring in the colors of the buttons
static void ringTaster(uint8_t bits) {
  int f[3], n = 0;
  for (int c = 0; c < 3; c++) if ((bits >> c) & 1) f[n++] = c;
  if (!n) { ringAlle(0, 0, 0); return; }
  for (int i = 0; i < RING_N; i++)
    for (int c = 0; c < 3; c++) ringPix[i][c] = TASTER_FARBE[f[i * n / RING_N]][c];
}

// First n LEDs from the front in one color
static void ringBalken(int n, uint8_t r, uint8_t g, uint8_t b) {
  ringAlle(0, 0, 0);
  for (int i = 0; i < n && i < RING_N; i++) {
    uint8_t *p = ringPix[(ringVorne + i) % RING_N];
    p[0] = r; p[1] = g; p[2] = b;
  }
}

// Volume: from green to red
static void ringSkala(int n) {
  for (int i = 0; i < RING_N; i++) {
    uint8_t *p = ringPix[(ringVorne + i) % RING_N];
    if (i < n) { p[0] = 255 * i / (RING_N - 1); p[1] = 255 - p[0]; p[2] = 0; }
    else       { p[0] = 26;  p[1] = 22;  p[2] = 18; }
  }
}

// Track progress, warm in sleep mode
static void ringFortschritt(uint16_t ton, uint8_t fort, bool schlaf) {
  int n = 1 + fort * (RING_N - 1) / 255;
  for (int i = 0; i < RING_N; i++) {
    uint8_t *p = ringPix[(ringVorne + i) % RING_N];
    if (schlaf) { p[0] = 255; p[1] = 90; p[2] = 10; }
    else        tonRgb((ton + i * 1536 / RING_N) % 1536, p);
    if (i >= n) for (int c = 0; c < 3; c++) p[c] = p[c] / 12;
  }
}

// Ambilight with the progress as a bright dot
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

// Pause: breathes orange
static void ringAtmen(uint32_t ms) {
  float w = 0.5f - 0.5f * cosf(2.0f * PI * (float)(ms % 2600) / 2600.0f);
  uint8_t h = 30 + (uint8_t)(225 * w);
  ringAlle(h, h * 110 / 255, 0);
}

// Comet around the ring, clockwise = forward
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

// ---- Games
// Echo plays your own presses back, merkStart begins the memory game.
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

// Phases 0 to 3 racing, 10 to 12 castle game (power, explosion, rainbow),
// 13 and 14 falling blocks (color, full rows in rennZahl).
// 15 to 17 pinball, breakout, bike, BMX: world color with hits, tilt, cheer.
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
      const uint8_t weiss = rennSchild ? ((ms / 160) % 2 ? 255 : 0) : 70;
      if (d < 500) { ringAlle(0, 255, 0); break; }
      uint32_t seit = rennBummSeit;
      if (seit && ms - seit < 450) {                         // crash
        if ((ms - seit) % 150 < 90) ringAlle(255, 0, 0); else ringAlle(0, 0, 0);
        wsFarbe[0][1] = weiss;
        break;
      }
      if (rennPolizei) {                                     // police light
        bool a = (ms / 140) % 2;
        for (int i = 0; i < RING_N; i++) {
          ringPix[i][0] = ringPix[i][1] = 0;
          ringPix[i][2] = ((i < RING_N / 2) == a) ? 255 : 0;
        }
        wsFarbe[0][1] = weiss;
        break;
      }
      lauf += dt * (0.7f + t * 2.8f / 255.0f) * RING_N;      // turns per second
      if (lauf >= RING_N) lauf -= RING_N * (int)(lauf / RING_N);
      ringAlle(0, 0, 0);
      for (int k = 0; k < 2; k++)
        for (int s = 0; s < 4; s++) {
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
    case 10: {                                               // castle game: power
      int t = rennTempo, n = (t * RING_N + 127) / 255;
      if (!t) { uint8_t h = 40 + 30 * sinf(ms / 700.0f); ringAlle(h, h * 2 / 3, 0); break; }
      for (int i = 0; i < RING_N; i++) {
        ringPix[i][0] = i < n ? min(255, i * 2 * 255 / RING_N) : 0;
        ringPix[i][1] = i < n ? min(255, (RING_N - i) * 2 * 255 / RING_N) : 0;
        ringPix[i][2] = 0;
      }
      break;
    }
    case 11: {                                               // explosion
      uint8_t h = d < 500 ? 255 - d * 255 / 500 : 0;
      ringAlle(h, h / 3, 0);
      break;
    }
    case 13: {                                               // falling blocks: color of the block
      float h = 0.34f + 0.08f * sinf(ms / 600.0f);
      ringAlle(rennRgb[0] * h, rennRgb[1] * h, rennRgb[2] * h);
      break;
    }
    case 14:                                                 // full rows
      if (rennZahl >= 4) { if (d % 140 < 90) ringBogen(ton, 255); else ringAlle(255, 255, 255); }
      else { uint8_t h = d < 400 ? 255 - d * 200 / 400 : 55; ringAlle(h, h, h); }
      break;
    case 15: {
      const uint32_t b = ms - rennBlitzSeit;
      const float h = 0.20f + 0.05f * sinf(ms / 700.0f), k = rennBlitzSeit && b < 420 ? 1 - b / 420.0f : 0;
      const int kopf = (rennBlitzSeit / 7 + b / 22) % RING_N;
      for (int i = 0; i < RING_N; i++) {
        const int a = (i - kopf + RING_N) % RING_N, weg = min(a, RING_N - a);
        const float t = k * max(0.35f, 1 - weg * 4.0f / RING_N);
        for (int c = 0; c < 3; c++) ringPix[i][c] = (uint8_t)min(255.0f, rennRgb[c] * h * (1 - k) + rennBlitz[c] * t);
      }
      wsFarbe[0][1] = rennSchild ? ((ms / 160) % 2 ? 255 : 0) : 70;      // white blinks: launch, laser
      break;
    }
    case 16:                                                 // tilt
      if (d < 1500 ? d % 200 < 110 : d % 900 < 450) ringAlle(255, 0, 0); else ringAlle(0, 0, 0);
      break;
    case 17:                                                 // cheer
      if (d % 160 < 110) ringBogen(ton + (uint16_t)(d * 180), 255); else ringAlle(255, 255, 255);
      break;
    default:
      ringBogen(ton, 255);
  }
}

// ---- Dome
// Follows the average color of the ring, softly
static void kuppelSchritt(uint32_t ms, uint8_t modus, bool ambi, uint8_t pegel) {
  int  hell = KUPPEL_LEISE;
  bool flott = false;
  uint32_t d = ms - rennSeit;
  if (justierung) hell = 0;
  else if (modus == LICHT_LAMPE && !lichtAusFort) { hell = lampeKuppel ? 255 : 0; flott = true; }
  else if (modus == LICHT_LAVA && !lichtAusFort) hell = KUPPEL_EFFEKT;
  else if (modus == LICHT_FEUER && !lichtAusFort) { hell = KUPPEL_EFFEKT; flott = true; }
  else if (lichtAusFort || modus == LICHT_ZAHL || modus == LICHT_SPIEL || modus == LICHT_ECHO) {
    hell = KUPPEL_SPIEL; flott = true;
    if (!lichtAusFort && modus != LICHT_ZAHL && spielPhase == Merkspiel::AUS && !spielZeig) {
      hell = KUPPEL_LEISE; flott = false;
    }
  } else if (modus == LICHT_RAKETE) { hell = KUPPEL_EFFEKT; flott = true; }
  else if (modus == LICHT_RENNEN) {
    flott = true;
    switch (rennPhase) {
      case 1:  hell = KUPPEL_SPIEL; break;
      case 2:
        if (rennBummSeit && ms - rennBummSeit < 450) hell = KUPPEL_EFFEKT;
        else hell = d < 500 || rennPolizei ? KUPPEL_SPIEL : 0;
        break;
      case 3:  hell = d < 1200 ? KUPPEL_EFFEKT : 0; break;
      case 10: hell = 0; break;
      case 11: hell = KUPPEL_EFFEKT; break;
      case 14: case 17: hell = KUPPEL_EFFEKT; break;
      case 15: if (rennBlitzSeit && ms - rennBlitzSeit < 260) hell = KUPPEL_SPIEL; else flott = false; break;
      case 16: hell = d < 1500 ? KUPPEL_EFFEKT : KUPPEL_LEISE; break;
      default: flott = false;              // block, rainbow
    }
  } else if (ambi && lichtMusik) hell = KUPPEL_MUSIK;

  float f[3] = { 0, 0, 0 };
  if (ambi && !lichtAusFort) for (int c = 0; c < 3; c++) f[c] = ambiKnopf[c];
  else if (modus == LICHT_RENNEN && rennPhase == 13) for (int c = 0; c < 3; c++) f[c] = rennRgb[c];
  else if (modus == LICHT_LAMPE && !lichtAusFort) for (int c = 0; c < 3; c++) f[c] = lampeJetzt[c];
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

// ---- Alignment
// One white LED: red and green move it, the metal button saves it as front.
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

// ---- Task
static void lichtTask(void *) {
  uint8_t  kand = 0, stabil = 0, vorher = 0, pegel = 0;
  uint32_t kandSeit = 0, bildZeit = 0, halteSeit = 0;
  uint8_t  modusAlt = 255;
  bool     losWarten = true;               // buttons count once all were released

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
      // align the ring: hold green, white and red for 5 s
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

    uint16_t ton = ms / 20 * 6 % 1536;
    for (int c = 0; c < 3; c++) wsFarbe[0][c] = (bits >> c) & 1 ? GEDRUECKT : 255;
    uint8_t m[3];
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
      wsFarbe[0][1] = 0;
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
      if (modusAlt != LICHT_LAMPE) h = 0;
      h += (0.25f + 0.75f * (lampeStufe - 1) / (LAMPE_STUFEN - 1) - h) * 0.12f;
      uint8_t f[3] = { lampeRgb[0], lampeRgb[1], lampeRgb[2] };
      float   e = h;
      switch (lampeEffekt) {
        case LAMPE_ATMEN:
          e *= 0.6f - 0.4f * cosf(2.0f * PI * (float)(ms % 6000) / 6000.0f);
          break;
        case LAMPE_WECHSEL:
          tonRgb(ms / 40 % 1536, f);
          break;
        case LAMPE_KERZE:
          if (ms - kerzeSeit >= 90) { kerzeSeit = ms; kerzeZiel = 0.55f + 0.45f * (float)random(1000) / 1000.0f; }
          kerze += (kerzeZiel - kerze) * 0.25f;
          e *= kerze;
          break;
        default: break;
      }
      // Current: not more than warm white. Gamma is x^2.2, so k scales it by k^2.2.
      const int strom = gamma8[f[0]] + gamma8[f[1]] + gamma8[f[2]];
      const int grenze = gamma8[LAMPE_RGB[0]] + gamma8[LAMPE_RGB[1]] + gamma8[LAMPE_RGB[2]];
      if (strom > grenze) e *= powf((float)grenze / strom, 1.0f / 2.2f);
      for (int c = 0; c < 3; c++) lampeJetzt[c] = f[c] * e;
      if (lampeRing) ringAlle(lampeJetzt[0], lampeJetzt[1], lampeJetzt[2]);
      else           ringAlle(0, 0, 0);
      wsFarbe[1][0] = lampeJetzt[0];                   // metal button: red, blue, green
      wsFarbe[1][1] = lampeJetzt[2];
      wsFarbe[1][2] = lampeJetzt[1];
    } else if (modus == LICHT_LAVA) {
      const float h = 0.35f + 0.65f * (lavaStufe - 1) / (LAMPE_STUFEN - 1), t = ms / 1000.0f;
      for (int i = 0; i < RING_N; i++) {
        const float a = 2.0f * PI * i / RING_N;
        const float k = 0.5f + 0.25f * sinf(a + t * 0.5f) + 0.25f * sinf(2 * a - t * 0.33f);
        const float l = h * (0.72f + 0.28f * sinf(a - t * 0.41f));
        for (int c = 0; c < 3; c++)
          ringPix[i][c] = (lavaRgb[0][c] + ((int)lavaRgb[1][c] - lavaRgb[0][c]) * k * k) * l;
      }
      memset(wsFarbe[0], 0, 3);
      const uint8_t *v = ringPix[ringVorne];
      wsFarbe[1][0] = v[0]; wsFarbe[1][1] = v[2]; wsFarbe[1][2] = v[1];
    } else if (modus == LICHT_FEUER) {                 // like Fire2012: cool, spread, spark
      static float hitze[RING_N];
      const float  g = (feuerStufe - 1) / (float)(LAMPE_STUFEN - 1);
      static Knack::Leser leser;
      static float    schub = 0;
      static uint32_t schubSeit = 0;
      const float     kn = knack.hole(leser, ms);      // flare up at one spot on a crackle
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
      memset(wsFarbe[0], 0, 3);
      const uint8_t *v = ringPix[ringVorne];
      wsFarbe[1][0] = v[0]; wsFarbe[1][1] = v[2]; wsFarbe[1][2] = v[1];
    } else if (modus == LICHT_STANDBY) {
      ringAlle(0, 0, 0);
      memset(wsFarbe[0], 0, 3);
      float w = 0.5f - 0.5f * cosf(2.0f * PI * (float)(ms % 4000) / 4000.0f);
      wsFarbe[1][0] = 0; wsFarbe[1][1] = 0;            // metal button: red, blue, green
      wsFarbe[1][2] = 35 + (uint8_t)(220 * w);
    } else if (modus == LICHT_ZAHL) {
      int n = lichtWert;
      ringBalken(n * 2, n <= 4 ? 255 : 0, n <= 4 ? 0 : 255, 0);
    } else if (modus == LICHT_RAKETE) {
      uint32_t d = ms - lichtStartSeit;
      if (d < 180) ringAlle(255, 255, 255);
      else {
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
      uint32_t z = esp_random();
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
// Counts the pulses at the pin (GPIO 32 to 48 only)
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
  logbuch.printf("Probe %u: %u of 24 pulses, high in %u of %u samples\n", (unsigned)pin,
                 (unsigned)n, (unsigned)hoch, (unsigned)proben);
}

// Level with pull-down and pull-up, and charge time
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
  // Drive weakly: with 100 Ohm to GND the pin stays at 0
  gpio_set_drive_capability((gpio_num_t)pin, GPIO_DRIVE_CAP_0);
  digitalWrite(pin, HIGH);
  gpio_set_direction((gpio_num_t)pin, GPIO_MODE_INPUT_OUTPUT);
  delayMicroseconds(200);
  int schwach = digitalRead(pin);
  digitalWrite(pin, LOW);
  gpio_set_drive_capability((gpio_num_t)pin, GPIO_DRIVE_CAP_DEFAULT);
  pinMode(pin, INPUT);
  logbuch.printf("Probe %u: weakly driven %d\n", (unsigned)pin, schwach);
  logbuch.printf("Probe %u: pull-down %d, pull-up %d, charge time %u ns%s\n", (unsigned)pin, ab, auf,
                 (unsigned)(summe / 32 * 1000 / 240), ende ? " (does not rise)" : "");
}
#endif

static bool lichtBegin() {
  for (int i = 0; i < 256; i++) gamma8[i] = (uint8_t)(powf(i / 255.0f, 2.2f) * 255.0f + 0.5f);
  lichtNvs.begin("licht", false);
  ringVorne = lichtNvs.getUChar("vorne", ringVorne) % RING_N;
  spielBest = lichtNvs.getUChar("merkbest", 0);
  tastenQ = xQueueCreate(16, sizeof(TastenWechsel));
#if KUPPEL_TEST
  messLeitung(9);
  messLeitung(PIN_LICHT);
  messLeitung(PIN_KUPPEL);
#endif
  // 3 of 4 memory blocks for the chain, the fourth for board LED and dome
  rmtKette = rmtInit(PIN_LICHT, RMT_TX_MODE, RMT_MEM_192);
  rmtBoard = rmtInit(PIN_LED_BOARD, RMT_TX_MODE, RMT_MEM_64);
  if (!rmtKette) { logbuch.println("Light: RMT does not start"); return false; }
  rmtSetTick(rmtKette, 25);
  if (rmtBoard) {
    rmtSetTick(rmtBoard, 25);
    boardSignal = GPIO.func_out_sel_cfg[PIN_LED_BOARD].func_sel;   // channel taken by rmtInit
    gpio_matrix_out(PIN_LED_BOARD, SIG_GPIO_OUT_IDX, false, false);
    digitalWrite(PIN_LED_BOARD, LOW);
    pinMode(PIN_KUPPEL, OUTPUT);
    digitalWrite(PIN_KUPPEL, LOW);
#if KUPPEL_TEST
    messImpulse(PIN_LED_BOARD);
    messImpulse(PIN_KUPPEL);
#endif
    logbuch.printf("Light: board LED and dome on RMT signal %u\n", (unsigned)boardSignal);
  } else logbuch.println("Light: no RMT for board LED and dome");
  xTaskCreatePinnedToCore(lichtTask, "licht", 4096, nullptr, 2, nullptr, 1);
  return true;
}

// Press buttons from outside (web) for ms
static void tasteSimulieren(uint8_t bits, uint32_t ms) {
  tastenSim = bits;
  tastenSimBis = millis() + ms;
}
