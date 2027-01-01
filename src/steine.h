// Falling blocks: complete rows
//   green, red      left, right; hold = keep moving
//   green and red   turn
//   white           drop
//   touch           left, right = move, middle = turn, bottom = drop, note = music on or off
// The first button waits TS_WARTE_MS, so that pressing both does not move the block.
// Faster every TS_REIHEN rows. Music: tools/sounds/steine.py

#pragma once
#include "zweikern.h"
#include "spielbild.h"
#include "spielrahmen.h"

#define TS_B          10             // columns
#define TS_H          22             // rows, the top TS_VOR are hidden
#define TS_VOR        2
#define TS_Z          12             // cell size
#define TS_X0         26
#define TS_Y0         20
#define TS_PX         156            // right column: next block, points, level, help
#define TS_PB         66
#define TS_REIHEN     8              // rows per level
#define TS_WARTE_MS   45
#define TS_PAAR_MS    150
#define TS_HALT_MS    260            // held: time to the second step, then per step
#define TS_NOCH_MS    75
#define TS_LIEGT_MS   500            // a landed block can still be moved for this long
#define TS_WEG_MS     420            // full rows blink
#define TS_HELL_MS    90
#define TS_VOLL_MS    45

#define STEINE_MUSIK  "/system/steine_musik.wav"

enum TsPhase : uint8_t { TS_TAFEL, TS_SPIEL, TS_WEG, TS_VOLL, TS_ENDE };

// Shapes I O T S Z J L: size of the box they turn in, and four cells x, y
static const uint8_t TS_KASTEN[8] = { 0, 4, 2, 3, 3, 3, 3, 3 };
static const uint8_t TS_FORM[8][4][2] = {
  { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } }, { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } }, { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } },
  { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }, { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 } }, { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 } },
  { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }, { { 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } } };
static const uint8_t TS_FARBE[9][3] = { { 0, 0, 0 }, { 40, 200, 235 }, { 250, 205, 40 }, { 175, 85, 230 }, { 70, 205, 80 },
                                        { 235, 60, 55 }, { 65, 110, 240 }, { 250, 145, 35 }, { 120, 124, 136 } };
static const uint8_t TS_GRUND[6][3] = { { 24, 34, 92 }, { 64, 26, 92 }, { 14, 66, 76 }, { 92, 34, 40 }, { 24, 72, 40 }, { 88, 62, 20 } };

static uint8_t  tsFeld[TS_H][TS_B];
static uint8_t  tsGemalt[TS_H][TS_B];            // what is on screen, 255 = unknown
static uint8_t  tsPhase = TS_TAFEL, tsArt = 1, tsDreh = 0, tsNaechst = 1, tsBeutel[7], tsBeutelN = 0;
static int8_t   tsX = 0, tsY = 0, tsTief = 0;
static uint32_t tsSeit = 0, tsFall = 0, tsBoden = 0;         // landed since, 0 = falling
static uint8_t  tsNach = 0, tsVoll = 0;
static bool     tsReihe[TS_H];
static int8_t   tsHell[4][2];
static uint32_t tsHellSeit = 0;
static uint16_t tsReihen = 0, tsStufe = 1, tsRekord = 0;
static uint32_t tsPunkte = 0;
static bool     tsNeuRekord = false, tsHudNeu = false;
// buttons
static uint8_t  tsUnten = 0;
static int8_t   tsWarte = 0, tsLetzt = 0, tsZieht = 0;       // -1 left, 1 right: waiting, just moved, held
static bool     tsPaar = false;
static uint32_t tsDruck = 0, tsWieder = 0;
// music
static bool     tsMusikAn = true, tsMusikFehlt = false;


static void tsZellen(int art, int dreh, int x, int y, int8_t (*z)[2]) {
  int n = TS_KASTEN[art];
  for (int i = 0; i < 4; i++) {
    int a = TS_FORM[art][i][0], b = TS_FORM[art][i][1];
    for (int d = 0; d < dreh; d++) { int t = a; a = n - 1 - b; b = t; }
    z[i][0] = x + a;
    z[i][1] = y + b;
  }
}
static bool tsPasst(int art, int dreh, int x, int y) {
  int8_t z[4][2];
  tsZellen(art, dreh, x, y, z);
  for (auto &k : z) if (k[0] < 0 || k[0] >= TS_B || k[1] < 0 || k[1] >= TS_H || tsFeld[k[1]][k[0]]) return false;
  return true;
}
static uint32_t tsZeit(uint32_t t) { return t ? t : 1; }
static uint32_t tsFallMs() {
  static const uint16_t MS[] = { 900, 780, 670, 570, 480, 400, 335, 280, 235, 200, 170, 145 };
  return MS[min((int)tsStufe, 12) - 1];
}

// ---- Drawing: the still picture (sky, well, panels) lies in sbSchicht, the blocks are sprites on top of it
static SbSprite tsBild[18];                                  // as in tsZelleMalen: 1 to 7 block, 8 grey, 9 white, 11 to 17 shadow
static bool     tsBilderDa = false;
struct TsFunke { float x, y, vx, vy; uint32_t bis; uint8_t art; int16_t gx, gy; bool gemalt, an; };
static TsFunke  tsFunke[40];
static uint32_t tsFunkeVor = 0;
static const SbF TS_RAND = { 0.55f, 0.62f, 0.9f };           // edge of the glass panels

static void tsBildBauen(SbSprite &s, int w) {                // one cell, 4 x 4 samples per pixel
  if (!sbSpritePlatz(s, TS_Z, TS_Z)) return;
  const uint8_t *q = TS_FARBE[w > 9 ? w - 10 : w];
  const SbF f = { q[0] / 255.0f, q[1] / 255.0f, q[2] / 255.0f };
  for (int j = 0; j < TS_Z; j++)
    for (int i = 0; i < TS_Z; i++) {
      SbF c = { 0, 0, 0 };
      float a = 0;
      for (int k = 0; k < 16; k++) {
        const float x = i + (k % 4 + 0.5f) / 4 - 5.5f, y = j + (k / 4 + 0.5f) / 4 - 5.5f;      // from the middle of the 11 x 11 block
        const float d = Pinsel::kasten(x, y, 0, 0, 11, 11, 2.2f);
        if (d > 0) continue;
        SbF p = f;
        float t = 1;
        if (w > 9) t = d > -1.2f ? 0.85f : 0.14f;            // shadow: a frame, hardly filled
        else if (w == 9) p = SB_WEISS;
        else {
          const bool rand = d > -1.7f, hell = fabsf(y) > fabsf(x) ? y < 0 : x < 0;      // bevel, the light comes from the top left
          const float gl = (x + 2.0f) * (x + 2.0f) + (y + 2.2f) * (y + 2.2f);
          p = f * (1.06f - 0.20f * (x + y) / 11);
          if (rand) p = hell ? sbMix(p, SB_WEISS, 0.45f) : p * 0.55f;
          else if (gl < 2.2f) p = sbMix(p, SB_WEISS, 0.7f * (1 - gl / 2.2f));           // gloss
          if (d > -0.45f) p = p * 0.75f;
        }
        c = c + p * t; a += t;
      }
      s.px[j * TS_Z + i] = a > 0 ? sb565(c * (1 / a)) : 0;
      s.a[j * TS_Z + i] = (uint8_t)(a * 2 + 0.5f);
    }
}
// values: 0 empty, 1 to 7 block, 8 grey, 9 white, 10 + f shadow
static void tsZelleMalen(int r, int c, uint8_t w) {
  const int x = TS_X0 + c * TS_Z, y = TS_Y0 + (r - TS_VOR) * TS_Z;
  sbHolen(x, y, TS_Z, TS_Z);
  if (w) sbBild(tsBild[w], x, y);
}

static void tsNote(int x, int y, bool an) {
  uint16_t c = an ? rgb565(255, 220, 40) : rgb565(110, 114, 130);
  tft.fillCircle(x - 5, y + 5, 3, c);
  tft.fillCircle(x + 5, y + 3, 3, c);
  tft.fillRect(x - 3, y - 7, 2, 12, c);
  tft.fillRect(x + 7, y - 9, 2, 12, c);
  tft.fillTriangle(x - 3, y - 7, x + 8, y - 9, x + 8, y - 6, c);
  tft.fillTriangle(x - 3, y - 7, x - 3, y - 4, x + 8, y - 6, c);
  if (!an) for (int i = 0; i < 2; i++) tft.drawLine(x - 9, y - 8 + i, x + 10, y + 7 + i, ST77XX_RED);
}
static void tsNoteMalen() {                                  // after a tap on it
  sbHolen(TS_PX + 17, 237, 32, 22);
  tsNote(TS_PX + TS_PB / 2, 248, tsMusikAn);
}

static void tsHud() {                                        // what changes on the panels: next block, score, level
  char z[12];
  const int m = TS_PX + TS_PB / 2;
  const SbF oben = { 1, 1, 1 }, unten = { 0.75f, 0.85f, 1 }, schein = { 0.15f, 0.3f, 0.8f };
  sbHolen(TS_PX + 3, 31, TS_PB - 6, 42);
  int n = TS_KASTEN[tsNaechst], b = (tsNaechst == 2 ? 2 : n) * TS_Z, h = tsNaechst == 1 ? TS_Z : 2 * TS_Z;
  int8_t k[4][2];
  tsZellen(tsNaechst, 0, 0, tsNaechst == 1 ? -1 : 0, k);
  for (auto &q : k) sbBild(tsBild[tsNaechst], m - b / 2 + q[0] * TS_Z, 52 - h / 2 + q[1] * TS_Z);
  sbHolen(TS_PX + 3, 103, TS_PB - 6, 22);
  snprintf(z, sizeof(z), "%u", (unsigned)tsPunkte);
  sbText(z, m, 114, strlen(z) > 5 ? 8 : 10, oben, unten, schein);
  sbHolen(TS_PX + 3, 155, TS_PB - 6, 22);
  snprintf(z, sizeof(z), "%u", tsStufe);
  sbText(z, m, 166, 10, oben, unten, schein);
  sbAltN = 0;
}

static void tsGrundTeil(int y0, int y1) {                    // rows of the still picture: sky in the colour of the level, the well
  const uint8_t *g = TS_GRUND[(tsStufe - 1) % 6];
  const int X0 = TS_X0 - 1, Y0 = TS_Y0 - 1, X1 = TS_X0 + TS_B * TS_Z - 1, Y1 = TS_Y0 + (TS_H - TS_VOR) * TS_Z - 1;      // the well, its lines included
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < LCD_B; x++) {
      const int dx = x < X0 ? X0 - x : x > X1 ? x - X1 : 0, dy = y < Y0 ? Y0 - y : y > Y1 ? y - Y1 : 0, d = max(dx, dy);
      int r, gr, b;
      if (!d) {                                              // in the well: dark, faint lines between the cells
        const int tief = 8 * (y - Y0) / (Y1 - Y0);
        if ((x - X0) % TS_Z == 0 || (y - Y0) % TS_Z == 0) { r = 15; gr = 19; b = 38; }
        else { r = 9 - tief / 2; gr = 12 - tief / 2; b = 26 - tief; }
      } else if (d <= 2) {                                   // frame: light at the top and left, dark at the bottom and right
        const bool hell = (y < Y0 && x <= X1) || (x < X0 && y <= Y1);
        const int k = (hell ? 226 : 124) - (d == 2 ? 30 : 0);
        r = k - 6; gr = k; b = k + 22;
      } else {                                               // sky with haze, a glow around the well
        const float t = (1 - 0.7f * y / LCD_H) * (0.78f + 0.44f * sbWeich(x * 0.035f + tsStufe * 7, y * 0.035f));
        const float schein = d < 11 ? (11 - d) * (11 - d) * 0.016f : 0;
        r = (int)(g[0] * (t + schein)); gr = (int)(g[1] * (t + schein)); b = (int)(g[2] * (t + schein));
      }
      sbSchicht[y * LCD_B + x] = sbPacke(r, gr, b, x, y);
    }
}

static void tsAllesMalen() {
  if (!sbStart()) { tft.fillScreen(0); return; }
  sbDreh = 0; sbKlippY = LCD_H; sbAltN = 0;
  if (!tsBilderDa) { for (int w = 1; w <= 17; w++) if (w != 10) tsBildBauen(tsBild[w], w); tsBilderDa = true; }
  beideKerne([](bool oben) { tsGrundTeil(oben ? 0 : LCD_H / 2, oben ? LCD_H / 2 : LCD_H); });
  uint32_t s = 77;
  for (int i = 0; i < 60; i++) {                             // stars, none behind the well
    s = s * 1103515245u + 12345u;
    const int x = 1 + (s >> 8) % (LCD_B - 3), y = 1 + (s >> 16) % (LCD_H - 3), hell = 14 + (s >> 24 & 15);
    if (x > TS_X0 - 6 && x < TS_X0 + TS_B * TS_Z + 5 && y > TS_Y0 - 6 && y < TS_Y0 + (TS_H - TS_VOR) * TS_Z + 5) continue;
    uint16_t *p = sbSchicht + y * LCD_B + x;
    p[0] = sbMisch565(p[0], rgb565(200, 210, 255), hell);
    if (s >> 28 & 1) for (int k : { -1, 1, -LCD_B, LCD_B }) p[k] = sbMisch565(p[k], rgb565(200, 210, 255), hell / 3);
  }
  memcpy(tft.getBuffer(), sbSchicht, LCD_B * LCD_H * 2);
  tft.ganzNeu();
  // panels with what stays on them: they become part of the still picture
  const int m = TS_PX + TS_PB / 2;
  const SbF oben = { 0.8f, 0.86f, 1 }, unten = { 0.55f, 0.62f, 0.85f }, schein = { 0.1f, 0.15f, 0.4f };
  sbGlas(TS_PX, 28, TS_PB, 48, 8, TS_RAND);                  // next block
  sbGlas(TS_PX, 82, TS_PB, 46, 8, TS_RAND);
  sbText("SCORE", m, 94, 7, oben, unten, schein);
  sbGlas(TS_PX, 134, TS_PB, 46, 8, TS_RAND);
  sbText("LEVEL", m, 146, 7, oben, unten, schein);
  sbGlas(TS_PX, 186, TS_PB, 46, 8, TS_RAND);                 // help: green and red = turn, white = drop
  sbKnopf(TS_PX + 12, 199, 4.5f, { 0.15f, 0.95f, 0.25f });
  sbKnopf(TS_PX + 25, 199, 4.5f, { 1, 0.15f, 0.12f });
  for (int w = 40; w <= 320; w += 8) {
    const float a = w * 0.01745f;
    tft.fillRect(TS_PX + 50 + (int)lroundf(6.5f * sinf(a)), 199 - (int)lroundf(6.5f * cosf(a)), 2, 2, ST77XX_WHITE);
  }
  tft.fillTriangle(TS_PX + 52, 192, TS_PX + 58, 190, TS_PX + 57, 197, ST77XX_WHITE);
  sbKnopf(TS_PX + 18, 219, 4.5f, { 1, 1, 1 });
  tft.fillRect(TS_PX + 49, 211, 3, 8, ST77XX_WHITE);
  tft.fillTriangle(TS_PX + 44, 218, TS_PX + 56, 218, TS_PX + 50, 225, ST77XX_WHITE);
  sbGlas(TS_PX + 16, 236, 34, 24, 8, TS_RAND);
  for (int y = 20; y < 270; y++) memcpy(sbSchicht + y * LCD_B + TS_PX - 6, tft.getBuffer() + y * LCD_B + TS_PX - 6, (LCD_B - TS_PX + 6) * 2);
  sbAltN = 0;
  tsNote(m, 248, tsMusikAn);
  memset(tsGemalt, 255, sizeof(tsGemalt));
  for (auto &f : tsFunke) f.an = f.gemalt = false;
  tsHud();
  tsHudNeu = false;
}

// Sparks fly out of a full row. They lie on top of the blocks: the cells under them are painted again in the next frame
static void tsFunkenNeu(int reihe, uint32_t jetzt) {
  int n = 0;
  for (auto &f : tsFunke) {
    if (f.gemalt || f.an) continue;
    f = { (float)(TS_X0 + 3 + esp_random() % (TS_B * TS_Z - 7)), (float)(TS_Y0 + (reihe - TS_VOR) * TS_Z + 2 + esp_random() % 8), (float)((int)(esp_random() % 141) - 70),
          -(float)(20 + esp_random() % 90), jetzt + 380 + esp_random() % 380, (uint8_t)(esp_random() % 3), 0, 0, false, true };
    if (++n >= 10) break;
  }
}
static void tsFunkenWeg() {                                  // what lay under the sparks of the last frame is painted anew
  for (auto &f : tsFunke) {
    if (!f.gemalt) continue;
    f.gemalt = false;
    for (int r = (f.gy - 2 - TS_Y0) / TS_Z; r <= (f.gy + 2 - TS_Y0) / TS_Z; r++)
      for (int c = (f.gx - 2 - TS_X0) / TS_Z; c <= (f.gx + 2 - TS_X0) / TS_Z; c++)
        if (r >= 0 && r < TS_H - TS_VOR && c >= 0 && c < TS_B) tsGemalt[r + TS_VOR][c] = 255;
  }
}
static void tsFunkenMalen(uint32_t jetzt) {                  // move the sparks and add their light
  static const uint8_t F[3][3] = { { 31, 63, 31 }, { 31, 56, 8 }, { 14, 44, 31 } };
  const float dt = min(0.08f, (jetzt - tsFunkeVor) / 1000.0f);
  tsFunkeVor = jetzt;
  uint16_t *p = tft.getBuffer();
  for (auto &f : tsFunke) {
    if (!f.an) continue;
    if ((int32_t)(f.bis - jetzt) <= 0) { f.an = false; continue; }
    f.x += f.vx * dt; f.y += f.vy * dt; f.vy += 220 * dt;
    const int x = (int)f.x, y = (int)f.y, rest = min(32, (int)(f.bis - jetzt) / 8);
    if (x < TS_X0 + 2 || x > TS_X0 + TS_B * TS_Z - 4 || y < TS_Y0 + 2 || y > TS_Y0 + (TS_H - TS_VOR) * TS_Z - 4) { f.an = false; continue; }
    for (int j = -2; j <= 2; j++)
      for (int i = -2; i <= 2; i++) {
        const int k = (i || j ? abs(i) + abs(j) == 1 ? 18 : abs(i) + abs(j) == 2 ? 7 : 0 : 32) * rest;      // a bright point with a small cross of light, fading
        if (k) { uint16_t &z = p[(y + j) * LCD_B + x + i]; z = sbPlus565(z, F[f.art][0] * k >> 10, F[f.art][1] * k >> 10, F[f.art][2] * k >> 10); }
      }
    tft.neu(x - 2, y - 2, 5, 5);
    f.gx = x; f.gy = y; f.gemalt = true;
  }
}

static void tsFeldMalen(uint32_t jetzt) {
  static uint8_t w[TS_H][TS_B];
  memcpy(w, tsFeld, sizeof(w));
  if (tsPhase == TS_SPIEL) {
    int8_t z[4][2];
    if (tsHellSeit && jetzt - tsHellSeit < TS_HELL_MS) for (auto &k : tsHell) if (k[1] >= 0) w[k[1]][k[0]] = 9;
    int y = tsY;
    while (tsPasst(tsArt, tsDreh, tsX, y + 1)) y++;
    tsZellen(tsArt, tsDreh, tsX, y, z);
    for (auto &k : z) w[k[1]][k[0]] = 10 + tsArt;
    tsZellen(tsArt, tsDreh, tsX, tsY, z);
    for (auto &k : z) w[k[1]][k[0]] = tsArt;
  } else if (tsPhase == TS_WEG) {
    int d = jetzt - tsSeit;
    for (int r = 0; r < TS_H; r++)
      for (int c = 0; c < TS_B && tsReihe[r]; c++) {
        if (d < 200) { if (d / 50 % 2 == 0) w[r][c] = 9; }
        else if (abs(2 * c - (TS_B - 1)) < (d - 200) * 11 / (TS_WEG_MS - 200)) w[r][c] = 0;
        else w[r][c] = 9;
      }
  }
  if (!sbSchicht) return;
  tsFunkenWeg();
  for (int r = TS_VOR; r < TS_H; r++)
    for (int c = 0; c < TS_B; c++) if (w[r][c] != tsGemalt[r][c]) tsZelleMalen(r, c, tsGemalt[r][c] = w[r][c]);
  if (tsPhase == TS_SPIEL || tsPhase == TS_WEG) tsFunkenMalen(jetzt);
  sbAltN = 0;
}

static void tsTafelMalen(bool start) {
  if (!sbSchicht) return;
  for (auto &f : tsFunke) f.an = f.gemalt = false;
  if (start) sbStartTafel(tsRekord, TS_RAND);
  else sbEndeTafel(tsPunkte, tsRekord, tsNeuRekord, TS_RAND);
  sbAltN = 0;
}

// ---- Sound: mixed over the music
static void tsKlang(uint8_t art) {
  if (tonLaeuft(STEINE_MUSIK)) { effekt(art); return; }
  tonSpielen(art == EFF_LEGEN ? BURG_TON_TREFFER : art == EFF_VIER ? BURG_TON_FERTIG : RENN_TON_PLING);
}

static void tsMusik(uint32_t jetzt) {
  static uint32_t seit = 0;
  bool soll = anzeige == ANZ_STEINE && tsMusikAn && (tsPhase == TS_SPIEL || tsPhase == TS_WEG);
  if (tonLaeuft(STEINE_MUSIK)) { if (!soll) tonStop(); return; }
  if (!soll || tsMusikFehlt || jetzt - seit < 300) return;
  seit = jetzt;
  tonSpielen(STEINE_MUSIK);
  tsMusikFehlt = !tonLaeuft(STEINE_MUSIK);
}

// ---- Flow
static void tsPhaseSetzen(uint8_t p) {
  tsPhase = p;
  tsSeit = millis();
  rennPhase = p == TS_SPIEL ? 13 : p == TS_WEG ? 14 : p == TS_VOLL ? 3 : 12;
  rennSeit = tsSeit;
}

static uint8_t tsZiehen() {                                  // Next shape from the bag: each of the seven once, then shuffle again
  if (!tsBeutelN) {
    for (int i = 0; i < 7; i++) tsBeutel[i] = i + 1;
    for (int i = 6; i > 0; i--) { int j = esp_random() % (i + 1); uint8_t t = tsBeutel[i]; tsBeutel[i] = tsBeutel[j]; tsBeutel[j] = t; }
    tsBeutelN = 7;
  }
  return tsBeutel[--tsBeutelN];
}

static void tsNeu(uint32_t jetzt) {                          // New block at the top
  tsArt = tsNaechst;
  tsNaechst = tsZiehen();
  tsDreh = 0;
  tsX = tsArt == 2 ? 4 : 3;
  tsY = tsTief = 1;
  tsFall = jetzt;
  tsBoden = 0;
  tsNach = 0;
  tsLetzt = 0;
  if (tsZieht) tsWieder = jetzt + TS_HALT_MS;
  tsHudNeu = true;
  for (int i = 0; i < 3; i++) rennRgb[i] = TS_FARBE[tsArt][i];
  tsPhaseSetzen(TS_SPIEL);
  if (tsPasst(tsArt, tsDreh, tsX, tsY)) return;
  tsPhaseSetzen(TS_VOLL);
  tsHellSeit = 0;
  if (tonLaeuft(STEINE_MUSIK)) tonStop();
  tonSpielen(RENN_TON_BUMM);
}

static void zeigeSteine() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  tsRekord = nvs.isKey("steinbest") ? nvs.getUShort("steinbest", 0) : 0;
  tsMusikAn = !nvs.isKey("steinstumm") || !nvs.getUShort("steinstumm", 0);
  static const char *BILD[5] = { "7.........", "7...3...66", "77.333.556", "4411115526", ".442222.26" };
  memset(tsFeld, 0, sizeof(tsFeld));
  for (int r = 0; r < 5; r++) for (int c = 0; c < TS_B; c++) if (BILD[r][c] != '.') tsFeld[TS_H - 5 + r][c] = BILD[r][c] - '0';
  tsStufe = 1;
  tsPunkte = tsReihen = 0;
  tsNaechst = 3;
  anzeige = ANZ_STEINE;
  aktivSeit = millis();
  rennPolizei = 0;
  tsPhaseSetzen(TS_TAFEL);
  tsAllesMalen();
  tsFeldMalen(millis());
  tsTafelMalen(true);
  if (wecken) blkBlende(BLK_HELL);
}

static void tsStarten() {
  memset(tsFeld, 0, sizeof(tsFeld));
  tsStufe = 1;
  tsPunkte = tsReihen = 0;
  tsNeuRekord = tsMusikFehlt = false;
  tsBeutelN = 0;
  tsHellSeit = 0;
  tsWarte = tsZieht = 0;
  tsPaar = true;
  tsNaechst = tsZiehen();
  tsNeu(millis());
  tsAllesMalen();
  tsFeldMalen(millis());
}

static void tsBewegt(uint32_t jetzt) {
  if (tsBoden && tsNach < 12) { tsNach++; tsBoden = tsZeit(jetzt); }
}
static bool tsSchieben(int d) {
  if (tsPhase != TS_SPIEL || !tsPasst(tsArt, tsDreh, tsX + d, tsY)) return false;
  tsX += d;
  tsBewegt(millis());
  return true;
}
static void tsDrehen() {
  if (tsPhase != TS_SPIEL || tsArt == 2) return;
  static const int8_t P[9][2] = { { 0, 0 }, { -1, 0 }, { 1, 0 }, { 0, 1 }, { -1, 1 }, { 1, 1 }, { 0, -1 }, { -2, 0 }, { 2, 0 } };
  int d = (tsDreh + 1) % 4;
  for (auto &p : P)                                          // dodge a little at the wall or on the ground
    if (tsPasst(tsArt, d, tsX + p[0], tsY + p[1])) { tsX += p[0]; tsY += p[1]; tsDreh = d; tsBewegt(millis()); return; }
}

static void tsLegen(uint32_t jetzt) {
  int8_t z[4][2];
  tsZellen(tsArt, tsDreh, tsX, tsY, z);
  for (int i = 0; i < 4; i++) {
    tsFeld[z[i][1]][z[i][0]] = tsArt;
    tsHell[i][0] = z[i][0];
    tsHell[i][1] = z[i][1];
  }
  tsHellSeit = tsZeit(jetzt);
  tsVoll = 0;
  for (int r = 0; r < TS_H; r++) {
    tsReihe[r] = true;
    for (int c = 0; c < TS_B; c++) tsReihe[r] &= tsFeld[r][c] != 0;
    tsVoll += tsReihe[r];
  }
  if (!tsVoll) { tsKlang(EFF_LEGEN); tsNeu(jetzt); return; }
  rennZahl = tsVoll;
  for (int r = 0; r < TS_H; r++) if (tsReihe[r]) tsFunkenNeu(r, jetzt);
  tsPhaseSetzen(TS_WEG);
  tsKlang(tsVoll >= 4 ? EFF_VIER : EFF_REIHE);
}

static void tsReihenWeg(uint32_t jetzt) {
  static const uint16_t P[5] = { 0, 10, 30, 60, 100 };
  int z = TS_H - 1;
  for (int r = TS_H - 1; r >= 0; r--) if (!tsReihe[r]) { if (z != r) memcpy(tsFeld[z], tsFeld[r], TS_B); z--; }
  for (; z >= 0; z--) memset(tsFeld[z], 0, TS_B);
  tsPunkte += P[min((int)tsVoll, 4)] * tsStufe;
  tsReihen += tsVoll;
  tsHellSeit = 0;
  uint16_t s = 1 + tsReihen / TS_REIHEN;
  bool hoch = s != tsStufe;
  tsStufe = s;
  tsNeu(jetzt);
  if (hoch) { tsAllesMalen(); if (tsPhase == TS_SPIEL) tsKlang(EFF_STUFE); }
}

static void tsFallenLassen() {
  if (tsPhase != TS_SPIEL) return;
  while (tsPasst(tsArt, tsDreh, tsX, tsY + 1)) tsY++;
  tsLegen(millis());
}

static bool tsAnfang() {                                     // panel or end: any button starts
  if (tsPhase == TS_TAFEL || (tsPhase == TS_ENDE && millis() - tsSeit > 700)) { tsStarten(); return true; }
  return tsPhase != TS_SPIEL;
}

static void steineTaste(uint8_t neu) {
  const uint8_t beide = T_GRUEN | T_ROT;
  uint32_t jetzt = millis();
  uint8_t vorher = tsUnten & tastenJetzt;
  tsUnten = (vorher | neu) & beide;
  if (tsAnfang()) return;
  if (neu & T_WEISS) { tsWarte = 0; tsFallenLassen(); return; }
  if (!(neu & beide)) return;
  if (tsUnten == beide) {
    if (!tsWarte && tsLetzt && jetzt - tsDruck < TS_PAAR_MS && tsPasst(tsArt, tsDreh, tsX - tsLetzt, tsY)) tsX -= tsLetzt;
    tsWarte = tsLetzt = tsZieht = 0;
    tsPaar = true;
    tsDrehen();
    return;
  }
  tsPaar = false;
  tsWarte = neu & T_GRUEN ? -1 : 1;
  tsLetzt = tsZieht = 0;
  tsDruck = jetzt;
}

static void tsHalten(uint32_t jetzt) {                       // Every loop: waiting step, held button
  uint8_t h = tastenJetzt & (T_GRUEN | T_ROT);
  if (!h) tsPaar = false;
  if (tsWarte) {
    bool noch = h & (tsWarte < 0 ? T_GRUEN : T_ROT);
    if (noch && jetzt - tsDruck < TS_WARTE_MS) return;
    tsLetzt = tsSchieben(tsWarte) ? tsWarte : 0;
    tsZieht = tsWarte;
    tsWieder = tsDruck + TS_HALT_MS;
    tsWarte = 0;
  }
  if (!tsZieht) return;
  if (tsPaar || h != (tsZieht < 0 ? T_GRUEN : T_ROT)) { tsZieht = 0; return; }
  if ((int32_t)(jetzt - tsWieder) < 0) return;
  tsLetzt = 0;
  tsSchieben(tsZieht);
  tsWieder = jetzt + TS_NOCH_MS;
}

static void steineGeste(uint8_t art, int x, int y) {
  if (art == G_TIPP && x >= TS_PX && y >= 232) {
    if (tsPhase == TS_TAFEL || tsPhase == TS_ENDE || tsPhase == TS_SPIEL) {
      tsMusikAn = !tsMusikAn;
      nvs.putUShort("steinstumm", !tsMusikAn);
      tsMusikFehlt = false;
      tsNoteMalen();
    }
    return;
  }
  if (tsAnfang()) return;
  if (art == G_LINKS || art == G_RECHTS) { tsSchieben(art == G_LINKS ? -1 : 1); return; }
  if (art == G_RUNTER || (art == G_TIPP && y > 225)) { tsFallenLassen(); return; }
  if (art != G_TIPP || (x >= 62 && x <= 116)) { tsDrehen(); return; }
  tsSchieben(x < 62 ? -1 : 1);
}

static void steineUpdate() {
  uint32_t jetzt = millis();
  tsMusik(jetzt);
  if (anzeige != ANZ_STEINE || tsPhase == TS_TAFEL || tsPhase == TS_ENDE) return;
  if (tsPhase == TS_SPIEL) {
    tsHalten(jetzt);
    if (!tsPasst(tsArt, tsDreh, tsX, tsY + 1)) {
      if (!tsBoden) tsBoden = tsZeit(jetzt);
      else if (jetzt - tsBoden >= TS_LIEGT_MS) tsLegen(jetzt);
    } else if (tsBoden) {
      tsBoden = 0;
      tsFall = jetzt;
    } else if (jetzt - tsFall >= tsFallMs()) {
      tsY++;
      tsFall = jetzt;
      if (tsY > tsTief) { tsTief = tsY; tsNach = 0; }
    }
  } else if (tsPhase == TS_WEG) {
    if (jetzt - tsSeit >= TS_WEG_MS) tsReihenWeg(jetzt);
  } else {
    int n = (jetzt - tsSeit) / TS_VOLL_MS;
    for (int r = TS_H - 1; r >= TS_VOR && r >= TS_H - n; r--) for (int c = 0; c < TS_B; c++) if (tsFeld[r][c]) tsFeld[r][c] = 8;
    if (n > TS_H + 6) {
      logbuch.printf("Blocks: %u points, %u rows, level %u\n", (unsigned)tsPunkte, tsReihen, tsStufe);
      uint16_t p = min((uint32_t)65535, tsPunkte);
      tsNeuRekord = p > tsRekord;
      if (tsNeuRekord) { tsRekord = p; nvs.putUShort("steinbest", p); }
      tsPhaseSetzen(TS_ENDE);
      aktivSeit = jetzt;
      tsFeldMalen(jetzt);
      tsTafelMalen(false);
      if (tsNeuRekord) tonSpielen(BURG_TON_FERTIG);
      return;
    }
  }
  tsFeldMalen(jetzt);
  if (tsHudNeu) { tsHud(); tsHudNeu = false; }
}
