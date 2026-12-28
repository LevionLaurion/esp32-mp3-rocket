// Breakout
//   panel   any button or tap = go
//   game    green, red or finger = move the paddle
//           white or both = launch; with laser: white = shoot
// Eight pictures in four worlds (welten.h), then again and faster. Best score in NVS "brkbest".
// Bricks: normal, hard (2 or 3 hits), bomb (takes the neighbors), star (always drops an extra).
// If the ball hits nothing for long, the paddle aims at a brick.

#pragma once
#include "spielrahmen.h"
#include "welten.h"
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define BO_S         10              // columns
#define BO_Z         9               // rows
#define BO_X0        10
#define BO_Y0        46
#define BO_PX        22              // pitch, the brick is 2 smaller
#define BO_PY        13
#define BO_WL        9.0f            // inner edges: left, right, top
#define BO_WR        231.0f
#define BO_WO        33.0f
#define BO_SY        248.0f          // paddle
#define BO_WALL_Y    266             // shield
#define BO_R         4.5f
#define BO_KUGELN    6
#define BO_EXTRAS    4
#define BO_LEBEN_MAX 5
#define BO_BILD_MS   15
#define BO_BILDER    8

enum BoPhase : uint8_t { BO_TAFEL, BO_BAU, BO_BEREIT, BO_SPIEL, BO_WEG, BO_FERTIG, BO_ENDE };
enum BoExtra : uint8_t { BX_BREIT, BX_DREI, BX_LANGSAM, BX_FEUER, BX_LASER, BX_WALL, BX_HERZ, BX_ZAHL };

// 1 to 8 color, H and M hard (2, 3 hits), B bomb, * star
static const char *const BO_BILD[BO_BILDER][BO_Z] = {
  { "..........", "1111*11111", "2222222222", "3333333333", ".44.44.44.", "..........", "..........", "..........", ".........." },      // rainbow
  { "..........", "...2222...", "6.222222..", "66222*2272", "6622222222", "66222B2222", "6.222222..", "...2222...", ".........." },      // fish
  { "....11....", "...B11*...", "....22....", "...H22H...", "...HMMH...", "..HHMMHH..", "..HHHHHH..", ".HHHH*HHH.", "HHHHHHHHHH" },      // volcano
  { ".11....11.", "1771..1111", "171111*111", "1111111111", "1111B11111", ".11111111.", "..111111..", "...1*11...", "....11...." },      // heart
  { "....88....", "...8888...", "...8558...", "..885588..", "..88*888..", "..888888..", ".18888881.", "11.B22B.11", "1...22...1" },      // rocket
  { "..666666..", ".66666666.", ".67766776.", ".67H66H76.", ".66666666.", "..66*666..", ".66.66.66.", "66.6BB6.66", "6..6..6..6" },      // octopus
  { "H.HH..HH.H", "HHHH..HHHH", "HMMHHHHMMH", "HM*MHHM*MH", "HMMHHHHMMH", "HHHB11BHHH", "HHH1221HHH", "HHH1221HHH", "HHH1221HHH" },    // castle
  { "..777777..", ".77111177.", "7711771177", "717*77*717", "7177777717", "5H5H5H5H5H", ".5H5BB5H5.", "..5H5H5H..", "....5H...." } };   // ice
static const SbF BO_FARBE[9] = { { 0, 0, 0 }, sbHex(0xFF3B52), sbHex(0xFF8C1E), sbHex(0xFFD02A), sbHex(0x38D65C), sbHex(0x26C6E8), sbHex(0x9A5CFF), sbHex(0xFF86C6), sbHex(0xE4ECFA) };
static const SbF BO_XF[BX_ZAHL] = { sbHex(0x2E7BFF), sbHex(0x1FD0E0), sbHex(0x36D060), sbHex(0xFF7A14), sbHex(0xF03048), sbHex(0xFFC81E), sbHex(0xFF5AA8) };

struct BoKugel { bool da; float x, y, vx, vy; float sx[7], sy[7]; };
struct BoDing  { bool da; uint8_t art; float x, y, vy; };                           // falling extra; shot: art 255
static SbTisch  boTisch;
static uint8_t  boFeld[BO_Z][BO_S], boRest[BO_Z][BO_S];       // character from BO_BILD, hits left; 0 = empty
static BoKugel  boKugel[BO_KUGELN];
static BoDing   boDing[BO_EXTRAS], boSchuss[6];
static uint8_t  boPhase = BO_TAFEL, boLeben = 3, boWelt = 255, boReihe = 0, boBombeN = 0;
static uint16_t boLevel = 1;
static uint32_t boPunkte = 0, boRekord = 0, boSeit = 0, boBildSeit = 0, boPunkteGemalt = 0, boLetzterTreffer = 0;
static uint32_t boLangsamBis = 0, boFeuerBis = 0, boLaserBis = 0, boBreitBis = 0, boSchussAb = 0;
static uint8_t  boWall = 0;
static bool     boNeuRekord = false, boFinger = false;
static float    boUhr = 0, boRestZeit = 0, boX = 120, boV = 0, boB = 60, boTempo = 140, boStoss = 0, boWallHell = 0;
static uint16_t boTreffer = 0, boSteine = 0;
static struct { uint8_t z, s; uint32_t wann; } boBombe[24];
static SbSprite boStein[9], boHart[3], boBombeBild, boSternBild, boSchattenBild, boKugelBild, boFeuerBild, boExtraBild[BX_ZAHL], boZahl[10], boHerz;

static int boSx(int s) { return BO_X0 + s * BO_PX; }
static int boSy(int z) { return BO_Y0 + z * BO_PY; }
static SbF boFarbeVon(uint8_t f) { return f >= '1' && f <= '8' ? BO_FARBE[f - '0'] : f == 'B' ? sbHex(0xFF6A20) : f == '*' ? sbHex(0xFFE060) : sbHex(0xB8C4DC); }

// ---- Sprites
static float boHerzD(float x, float y) {                      // distance to the heart, size 1
  x = fabsf(x);
  if (x + y > 1) { const float a = x - 0.25f, b = y - 0.75f; return sqrtf(a * a + b * b) - 0.3536f; }
  const float k = 0.5f * max(x + y, 0.0f), a = x - k, b = y - k;
  return sqrtf(min(x * x + (y - 1) * (y - 1), a * a + b * b)) * (x > y ? 1 : -1);
}
static void boFigurenBauen() {
  if (boKugelBild.px) return;
  sbZiffernBauen();
  const int B = BO_PX - 2, H = BO_PY - 2;
  // domed brick; stoff(x, y, c) may change the color
  auto stein = [&](SbSprite &s, SbF f, float glanz, void (*stoff)(int, int, SbF &)) {
    sbSpriteNeu(s, B, H, [&](int x, int y) -> SbFA {
      const float d = Pinsel::kasten(x, y, (B - 1) / 2.0f, (H - 1) / 2.0f, B, H, 3.2f), v = y / (float)(H - 1), t = sbG(1 + d / 3.0f);
      const float nx = (x - (B - 1) / 2.0f) / B * 0.35f + (x < 3 ? -0.55f : x > B - 4 ? 0.55f : 0) * t, ny = (v - 0.5f) * 0.7f + (y < 3 ? -0.5f : y > H - 4 ? 0.5f : 0) * t;
      SbF c = sbPlastik(nx, ny, sqrtf(max(0.05f, 1 - nx * nx - ny * ny)), f, 0.35f);
      if (v < 0.5f && d < -1.4f) c = c + SB_WEISS * (glanz * (0.34f - 0.4f * v));
      if (v > 0.6f && d < -1.0f) c = c + f * (0.35f * (v - 0.6f));
      if (stoff) stoff(x, y, c);
      return { c, sbG(0.6f - d) };
    });
  };
  for (int i = 1; i <= 8; i++) stein(boStein[i], BO_FARBE[i], 1, nullptr);
  static int riss;
  for (riss = 0; riss < 3; riss++)                            // steel, more cracks with every hit
    stein(boHart[riss], sbHex(0x9FB0CC), 0.8f, [](int x, int y, SbF &c) {
      static const int8_t R[2][6][2] = { { { 9, 0 }, { 11, 3 }, { 8, 5 }, { 10, 7 }, { 9, 10 }, { 9, 10 } }, { { 2, 1 }, { 5, 4 }, { 4, 8 }, { 14, 9 }, { 15, 5 }, { 18, 2 } } };
      if ((x == 3 || x == 16) && (y == 3 || y == 7)) c = c * 0.45f;
      if ((x == 2 || x == 15) && (y == 2 || y == 6)) c = c + SB_WEISS * 0.3f;
      for (int k = 0; k < riss; k++) for (int i = 0; i < 5; i++) {
        const float ax = R[k][i][0], ay = R[k][i][1], ux = R[k][i + 1][0] - ax, uy = R[k][i + 1][1] - ay, q = ux * ux + uy * uy + 0.01f, t = sbG(((x - ax) * ux + (y - ay) * uy) / q);
        const float dx = x - ax - ux * t, dy = y - ay - uy * t, d = dx * dx + dy * dy;
        if (d < 0.8f) c = c * 0.25f; else if (d < 2.4f && dy > 0) c = c + SB_WEISS * 0.18f;
      }
    });
  stein(boBombeBild, sbHex(0x3A2A34), 0.7f, [](int x, int y, SbF &c) {                              // glow
    const float d = sqrtf((x - 9.5f) * (x - 9.5f) + (y - 5) * (y - 5));
    c = c + sbMix(sbHex(0xFF3A08), sbHex(0xFFE890), sbG(1 - d / 3)) * sbG(1.15f - d / 5.2f);
    if ((x + y) % 6 < 2 && (x < 4 || x > 15)) c = c + sbHex(0xFFB010) * 0.7f;
  });
  stein(boSternBild, sbHex(0xFFB81E), 1, [](int x, int y, SbF &c) {
    const float u = x - 9.5f, v = y - 5, w = atan2f(v, u) + 1.571f, r = sqrtf(u * u + v * v), s = 2.7f + 1.7f * cosf(w * 5);
    c = sbMix(c, { 1, 1, 0.92f }, sbG(s - r + 0.7f));
  });
  sbSpriteNeu(boSchattenBild, B + 8, H + 8, [&](int x, int y) -> SbFA {
    return { { 0, 0, 0.03f }, 0.55f * (1 - sbStufe(-3, 3.5f, Pinsel::kasten(x, y, (B + 7) / 2.0f, (H + 7) / 2.0f, B, H, 4))) };
  });
  auto kugel = [](SbSprite &s, SbF hell, SbF dunkel) {
    sbSpriteNeu(s, 12, 12, [&](int x, int y) -> SbFA {
      const float nx = (x - 5.5f) / 4.9f, ny = (y - 5.5f) / 4.9f, q = nx * nx + ny * ny, nz = sqrtf(max(0.0f, 1 - q)), h = sbHoch32(nx * SB_HX + ny * SB_HY + nz * SB_HZ);
      return { sbMix(dunkel, hell, sbStufe(0.1f, 0.8f, 0.5f + 0.5f * (nx * SB_LX + ny * SB_LY + nz * SB_LZ))) + SB_WEISS * h, sbG((1.08f - sqrtf(q)) * 4.9f) };
    });
  };
  kugel(boKugelBild, { 0.97f, 0.98f, 1 }, { 0.25f, 0.3f, 0.45f });
  kugel(boFeuerBild, { 1, 0.95f, 0.55f }, { 1, 0.3f, 0.02f });
  static int art;
  for (art = 0; art < BX_ZAHL; art++)                         // falling capsule with a sign
    sbSpriteNeu(boExtraBild[art], 30, 18, [&](int x, int y) -> SbFA {
      const float t = constrain((x - 14.5f) / 7, -1.0f, 1.0f) * 7, u = x - 14.5f, v = y - 8.5f, dx = u - t, d = sqrtf(dx * dx + v * v), r = 7.6f;
      const float nx = dx / r, ny = v / r, nz = sqrtf(max(0.0f, 1 - nx * nx - ny * ny));
      SbF c = d > 6.3f ? sbChrom(nx, ny, nz, { 1, 1, 1.05f }) : sbPlastik(nx * 1.1f, ny * 1.1f, nz, BO_XF[art], 0.9f);
      float z = 9;                                            // distance to the sign
      auto linie = [&](float ax, float ay, float bx, float by, float dick) { const float p = bx - ax, q = by - ay, k = sbG(((u - ax) * p + (v - ay) * q) / (p * p + q * q)); const float e = u - ax - p * k, f = v - ay - q * k; z = min(z, sqrtf(e * e + f * f) - dick); };
      auto punkt = [&](float ax, float ay, float dick) { z = min(z, sqrtf((u - ax) * (u - ax) + (v - ay) * (v - ay)) - dick); };
      if (art == BX_BREIT) { linie(-8, 0, 8, 0, 0.9f); for (int s = -1; s <= 1; s += 2) { linie(s * 8, 0, s * 5, -3, 0.9f); linie(s * 8, 0, s * 5, 3, 0.9f); } }
      if (art == BX_DREI) { punkt(-6, 1.5f, 2.2f); punkt(0, -1.8f, 2.2f); punkt(6, 1.5f, 2.2f); }
      if (art == BX_LANGSAM) { for (int i = 0; i < 10; i++) { const float a = i * 0.7f, b = a + 0.7f; linie(2 + cosf(a) * (0.6f + a * 0.55f), -0.8f + sinf(a) * (0.6f + a * 0.55f), 2 + cosf(b) * (0.6f + b * 0.55f), -0.8f + sinf(b) * (0.6f + b * 0.55f), 0.55f); } linie(-7, 3.8f, 6, 3.8f, 1); linie(-7, 3.8f, -8, -1, 0.9f); }   // snail
      if (art == BX_FEUER) z = max(sqrtf(u * u + (v - 1.2f) * (v - 1.2f)) - 3.6f, -9.0f), z = min(z, fabsf(u) * 1.1f - (v + 5.5f) * 0.55f > 0 || v > 1 ? 9.0f : fabsf(u) * 0.9f - (v + 5.5f) * 0.5f);
      if (art == BX_LASER) { linie(-5, 4, -5, -1, 1); linie(5, 4, 5, -1, 1); linie(-5, -4.6f, -5, -4, 0.9f); linie(5, -4.6f, 5, -4, 0.9f); linie(-6, 4, 6, 4, 1); }
      if (art == BX_WALL) { linie(-8, 3.5f, 8, 3.5f, 1); punkt(0, -3.2f, 1.9f); linie(-3.5f, 0.8f, 0, 0.6f, 0.4f); linie(3.5f, 0.8f, 0, 0.6f, 0.4f); }
      if (art == BX_HERZ) z = boHerzD(u / 8.5f, (4.8f - v) / 8.5f) * 8.5f;
      if (z < 1.6f) c = sbMix(c, { 0, 0, 0.05f }, 0.45f * sbG(1.6f - z));
      c = sbMix(c, SB_WEISS, sbG(0.6f - z));
      return { c, sbG(r + 0.6f - d) };
    });
  char z[2] = { 0, 0 };
  for (int i = 0; i < 10; i++) { z[0] = '0' + i; sbSchrift(boZahl[i], z, 10, { 1, 1, 1 }, { 0.65f, 0.85f, 1 }, { 0.1f, 0.4f, 1 }, 1.2f); }
  sbSpriteNeu(boHerz, 13, 12, [](int x, int y) -> SbFA {
    const float u = (x - 6) / 10.5f, v = (10.8f - y) / 10.5f, d = boHerzD(u, v) * 10.5f, nx = u * 1.3f, ny = -(v - 0.55f) * 1.3f;
    return { sbPlastik(nx, ny, sqrtf(max(0.1f, 1 - nx * nx - ny * ny)), sbHex(0xFF2E50), 1), sbG(0.6f - d) };
  });
}

// ---- Background and bricks
static void boMalGrund(const Pinsel &p) {
  const int w = boWelt;
  weltGrund(p, w);
  p.feld(0, 0, LCD_B - 1, LCD_H - 1, [&](int x, int y) {
    p.misch(x, y, w == 3 ? sbHex(0xB03C9C) : sbHex(0x05060F), y > 40 ? 0.34f * (1 - sbStufe(150, 215, y)) + 0.10f : 0.44f);
    if (y < 27) {
      const float v = y / 26.0f;
      SbF c = sbMix(WELT_F[w].schein * 0.42f + SbF{ 0.05f, 0.05f, 0.09f }, SbF{ 0.03f, 0.03f, 0.07f }, v);
      p.misch(x, y, c, 1);
      return;
    }
    float d = 99, nx = 0, ny = 0;                             // tube left, top, right
    const float cx = x < 26 ? 26 - x : x > 214 ? x - 214 : 0, cy = 50 - y;
    if (cy > 0 && cx > 0) { const float r = sqrtf(cx * cx + cy * cy) + 1e-3f; d = r - 20; nx = (x < 120 ? -cx : cx) / r; ny = -cy / r; }
    else if (cy > 0 && cx <= 0) { d = 30 - y; ny = -1; }
    else { d = cx - 20; nx = x < 120 ? -1 : 1; }
    if (d > 3.4f) { p.misch(x, y, sbMix({ 0.02f, 0.02f, 0.05f }, WELT_F[w].schein, 0.16f), 1); return; }
    p.misch(x, y, { 0, 0, 0.02f }, 0.5f * sbStufe(-11, -3, d) * (x < 120 || y < 60 ? 1 : 0.4f));
    if (d > -3.5f) { const float t = d / 3.2f; p.misch(x, y, weltRohr(w, nx * t, ny * t, sqrtf(max(0.0f, 1 - t * t)), x, y), sbG(3.6f - fabsf(d))); }
  });
}

static void boFest(const SbSprite &s, int x, int y, int xa, int ya, int xe, int ye) {     // into sbSchicht, only xa..xe
  const int kx = max(x, max(xa, 0)), ky = max(y, max(ya, 0)), b = min(x + s.b, min(xe, LCD_B)) - kx, h = min(y + s.h, min(ye, LCD_H)) - ky;
  if (s.px && b > 0 && h > 0) sbBildAuf(sbSchicht, true, s, x, y, 32, kx, ky, b, h);
}
static const SbSprite &boSteinBild(int z, int s) {
  const uint8_t f = boFeld[z][s];
  if (f == 'H' || f == 'M') return boHart[constrain((f == 'H' ? 2 : 3) - boRest[z][s], 0, 2)];
  return f == 'B' ? boBombeBild : f == '*' ? boSternBild : boStein[f - '0'];
}
static void boSteineMalen(int za, int sa, int ze, int se, bool holen) {
  const int xa = boSx(sa) - 1, ya = boSy(za) - 1, xe = boSx(se) + BO_PX + 5, ye = boSy(ze) + BO_PY + 6;
  sbSchichtNeu(boTisch, xa, ya, xe - xa, ye - ya);
  for (int g = 0; g < 2; g++)
    for (int z = max(0, za - 1); z <= min(BO_Z - 1, ze + 1); z++)
      for (int s = max(0, sa - 1); s <= min(BO_S - 1, se + 1); s++) {
        if (!boRest[z][s]) continue;
        if (!g) boFest(boSchattenBild, boSx(s) - 1, boSy(z) + 1, xa, ya, xe, ye); else boFest(boSteinBild(z, s), boSx(s), boSy(z), xa, ya, xe, ye);
      }
  if (holen) sbHolen(xa, ya, xe - xa, ye - ya);
}

static void boHud() {
  sbSchichtNeu(boTisch, 0, 0, LCD_B, 27);
  for (int i = 0; i < boLeben; i++) sbBildFest(boHerz, 40 + i * 12, 8);
  char z[12];
  snprintf(z, sizeof(z), "%u", (unsigned)boPunkte);
  int b = 0;
  for (char *c = z; *c; c++) b += boZahl[*c - '0'].b - 9;
  int x = (boPunkte > 99999 ? 134 : 126) - (b + 9) / 2;
  for (char *c = z; *c; c++) { const SbSprite &s = boZahl[*c - '0']; boFest(s, x, 14 - s.h / 2, 0, 0, LCD_B, 27); x += s.b - 9; }
  snprintf(z, sizeof(z), "%u", boLevel);
  boFest(boStein[1 + (boLevel - 1) % 8], 166, 8, 0, 0, LCD_B, 27);
  x = 183;
  for (char *c = z; *c; c++) { const SbSprite &s = boZahl[*c - '0']; boFest(s, x, 14 - s.h / 2, 0, 0, LCD_B, 27); x += s.b - 9; }
  sbHolen(0, 0, LCD_B, 27);
  boPunkteGemalt = boPunkte;
}

static bool boGrundBauen(int welt) {
  if (!sbStart()) return false;
  if (!boTisch.bild) boTisch.bild = (uint8_t *)ps_malloc(LCD_B * LCD_H * 3);
  if (!boTisch.bild) return false;
  if (boWelt == welt) return true;
  boWelt = welt;
  sbL = boTisch.bild;
  sbLeinwandMalen(boMalGrund);
  return true;
}

static void boLevelLaden() {
  const char *const *b = BO_BILD[(boLevel - 1) % BO_BILDER];
  const int runde = (boLevel - 1) / BO_BILDER;
  boSteine = 0;
  for (int z = 0; z < BO_Z; z++)
    for (int s = 0; s < BO_S; s++) {
      uint8_t f = b[z][s];
      if (f == '.') { boFeld[z][s] = boRest[z][s] = 0; continue; }
      if (runde && f == 'H') f = 'M';
      if (runde && f >= '1' && f <= '8' && (z + s) % 3 == 0) f = 'H';
      boFeld[z][s] = f;
      boRest[z][s] = f == 'H' ? 2 : f == 'M' ? 3 : 1;
      boSteine++;
    }
}
static void boAllesMalen() {
  sbDreh = 0;
  sbSchichtNeu(boTisch, 0, 0, LCD_B, LCD_H);
  if (boPhase != BO_BAU) boSteineMalen(0, 0, BO_Z - 1, BO_S - 1, false);
  boHud();
  sbAltN = 0;
  sbHolen(0, 0, LCD_B, LCD_H);
}

// ---- Moving parts
static void boSchlaegerMalen(uint32_t jetzt) {
  const float h = boB / 2, y = BO_SY + boStoss * 2.5f, x = boX;
  const SbF f = boUhr < boLaserBis ? sbHex(0xFF3848) : WELT_F[boWelt].akzent;
  for (int i = 0; i <= 4; i++) sbSchatten(x + (i - 2) * h * 0.42f + 3, y + 7, h * 0.34f + 4, 6, 0.30f);
  sbKapsel(x - h + 6, y, x + h - 6, y, 6.2f, 6.2f, [&](float nx, float ny, float nz, float t) {
    const float u = fabsf(t - 0.5f) * (boB - 12);
    if (u > h - 15) return sbChrom(nx, ny, nz, { 1, 1, 1.08f });
    if (u > h - 17) return SbF{ 0.05f, 0.05f, 0.1f };
    return sbPlastik(nx, ny, nz, f, 1) + f * (0.25f + 0.5f * boStoss + 0.10f * sinf(jetzt / 180.0f)) * nz;
  });
  if (boUhr < boLaserBis && (boLaserBis - boUhr > 2000 || jetzt / 120 % 2))
    for (int s = -1; s <= 1; s += 2) sbKapsel(x + s * (h - 8), y - 4, x + s * (h - 8), y - 9, 2.6f, 1.8f, [](float nx, float ny, float nz, float) { return sbChrom(nx, ny, nz, { 1, 0.55f, 0.5f }); });
}
static void boKugelnMalen() {
  const bool feuer = boUhr < boFeuerBis;
  const SbF f = feuer ? sbHex(0xFF6A10) : WELT_F[boWelt].akzent;
  for (auto &k : boKugel) {
    if (!k.da) continue;
    if (boPhase == BO_SPIEL) for (int i = 1; i < 7; i++) sbGlut(k.sx[i], k.sy[i], (feuer ? 9 : 5.5f) - i * 0.6f, f, (feuer ? 0.75f : 0.36f) - i * 0.045f);
    sbGlut(k.x, k.y, feuer ? 15 : 10, f, 0.45f);
    sbSchatten(k.x + 3, k.y + 5, 6, 5.5f, 0.5f);
  }
  for (auto &k : boKugel) if (k.da) sbBild(feuer ? boFeuerBild : boKugelBild, (int)floorf(k.x - 5), (int)floorf(k.y - 5));
}
static void boWallMalen(uint32_t jetzt) {
  if (!boWall) return;
  const float a = 0.55f + 0.18f * sinf(jetzt / 200.0f) + boWallHell;
  const SbF f = boWall > 1 ? sbHex(0x50C8FF) : sbHex(0xFFB030);
  for (int i = 0; i < 9; i++) sbGlut(24 + i * 24, BO_WALL_Y, 16, f, 0.20f * a);
  sbKapsel(12, BO_WALL_Y, 228, BO_WALL_Y, 1.6f, 1.6f, [&](float, float, float nz, float) { return sbMix(f * a, SB_WEISS, 0.7f * nz * a); });
}
static void boBewegtesMalen(uint32_t jetzt) {
  sbKlippY = LCD_H;
  if (boPhase == BO_BAU) {                                    // bricks fall in row by row
    const float t = (jetzt - boSeit) / 1000.0f;
    for (int z = 0; z < BO_Z; z++)
      for (int s = 0; s < BO_S; s++) {
        if (!boRest[z][s]) continue;
        const float a = t * 2.4f - (BO_Z - 1 - z) * 0.13f - s * 0.03f;
        if (a <= 0) continue;
        const float k = min(a, 1.0f), h = a < 1 ? 1 - k * k : 0.10f * fabsf(sinf((a - 1) * 9)) * sbG(1.7f - a);
        const int y = boSy(z) - (int)(h * (boSy(z) - 20));
        if (y >= 28) sbBild(boSteinBild(z, s), boSx(s), y);
      }
  }
  boWallMalen(jetzt);
  boSchlaegerMalen(jetzt);
  for (auto &d : boSchuss) if (d.da) { sbGlut(d.x, d.y, 8, { 1, 0.25f, 0.2f }, 0.6f); sbKapsel(d.x, d.y - 4, d.x, d.y + 4, 1.4f, 1.4f, [](float, float, float nz, float) { return sbMix({ 1, 0.2f, 0.15f }, SB_WEISS, nz); }); }
  for (auto &d : boDing) if (d.da) {
    const float w = sinf(jetzt / 170.0f + d.x);
    sbGlut(d.x, d.y, 19, BO_XF[d.art], 0.40f + 0.15f * w);
    sbSchatten(d.x + 3, d.y + 7, 14, 8, 0.35f);
    sbBild(boExtraBild[d.art], (int)(d.x - 15), (int)(d.y - 9 + w));
  }
  boKugelnMalen();
  sbFunkenMalen();
  sbPunkteMalen(jetzt);
  sbAnsageMalen(jetzt);
}

// ---- Rules
static void boPhaseSetzen(uint8_t p) {
  boPhase = p;
  boSeit = millis();
  rennPhase = p == BO_TAFEL || p == BO_ENDE ? 12 : p == BO_FERTIG ? 17 : 15;
  rennSeit = boSeit;
  rennSchild = p == BO_BEREIT;                                // white blinks: launch
  if (boWelt < WELTEN) sbRingFarbe(WELT_F[boWelt].ring);
}
static float boBreite() { return max(40.0f, 62.0f - 2.0f * (boLevel - 1)) + (boUhr < boBreitBis ? 24 : 0); }
static float boTempoSoll() { return min(265.0f, 132.0f + 8.0f * (boLevel - 1) + 0.9f * min((int)boTreffer, 70)) * (boUhr < boLangsamBis ? 0.68f : 1); }

static void boDazu(float x, float y, uint32_t n, bool zeigen) {
  const uint32_t vor = boPunkte;
  boPunkte = min((uint32_t)9999990, boPunkte + n);
  if (zeigen) sbPunkteZeigen(x, y, n);
  if (vor / 10000 != boPunkte / 10000 && boLeben < BO_LEBEN_MAX) { boLeben++; klang(KL_EXTRA); sbAnsage("EXTRA LIFE!", 176, 1300, { 1, 0.9f, 0.95f }, { 1, 0.3f, 0.5f }, { 0.8f, 0.1f, 0.3f }, 16); }
}

static void boExtraWerfen(float x, float y, bool sicher) {
  if (!sicher && esp_random() % 100 >= 15) return;
  int offen = 0;
  for (auto &d : boDing) offen += d.da;
  if (offen >= 3) return;
  static const uint8_t WAHL[16] = { BX_BREIT, BX_BREIT, BX_BREIT, BX_DREI, BX_DREI, BX_DREI, BX_LANGSAM, BX_LANGSAM, BX_FEUER, BX_FEUER, BX_LASER, BX_LASER, BX_LASER, BX_WALL, BX_WALL, BX_HERZ };
  uint8_t a = WAHL[esp_random() % 16];
  if (a == BX_HERZ && boLeben >= BO_LEBEN_MAX) a = BX_DREI;
  for (auto &d : boDing) if (!d.da) { d = { true, a, constrain(x, 24.0f, 216.0f), y, 62.0f + 2 * min((int)boLevel, 15) }; return; }
}

// brick hit; ganz = gone at once (bomb, fireball)
static void boTreffen(int z, int s, bool ganz, bool nachbar = false) {
  if (z < 0 || z >= BO_Z || s < 0 || s >= BO_S || !boRest[z][s]) return;
  const uint8_t f = boFeld[z][s];
  const float x = boSx(s) + 9.5f, y = boSy(z) + 5.0f;
  const SbF c = boFarbeVon(f);
  boLetzterTreffer = (uint32_t)boUhr;
  if (!nachbar) boTreffer++;
  boRest[z][s] = ganz ? 0 : boRest[z][s] - 1;
  if (boRest[z][s]) {
    klang(KL_HART, 230, 256 + 20 * boRest[z][s]);
    sbFunken(x, y + 5, 4, 90, { 1, 0.95f, 0.8f }, 0.3f, 1.8f);
    boSteineMalen(z, s, z, s, true);
    return;
  }
  boSteine--;
  boSteineMalen(z, s, z, s, true);
  boReihe = min(boReihe + 1, 40);                             // without the paddle in between: every brick worth more
  boDazu(x, y, (f == 'H' ? 20 : f == 'M' ? 30 : 10) * min((int)boReihe, 10), boReihe > 2 || f == '*');
  sbFunken(x, y, 7, 120, c, 0.55f, 2.8f);
  sbRingBlitz(c);
  if (f == 'B') {
    if (boBombeN < 24) boBombe[boBombeN++] = { (uint8_t)z, (uint8_t)s, (uint32_t)boUhr + 60 };
  } else {
    static const uint16_t LEITER[11] = { 256, 287, 322, 384, 431, 512, 575, 645, 767, 861, 1024 };
    if (!nachbar) klang(KL_STEIN, 255, LEITER[min((int)boReihe - 1, 10)]);
  }
  if (f != 'B') boExtraWerfen(x, y, f == '*');
}
static void boBomben() {                                      // one after another, chains possible
  for (int i = 0; i < boBombeN;) {
    if (boUhr < boBombe[i].wann) { i++; continue; }
    const int z = boBombe[i].z, s = boBombe[i].s;
    boBombe[i] = boBombe[--boBombeN];
    klang(KL_BOMBE);
    sbRingBlitz({ 1, 0.55f, 0.1f });
    sbFunken(boSx(s) + 9.5f, boSy(z) + 5, 18, 210, { 1, 0.6f, 0.15f }, 0.6f, 4.5f);
    for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) if (a || b) boTreffen(z + b, s + a, true, true);
  }
}

static void boExtraNehmen(uint8_t a) {
  static const char *const NAME[BX_ZAHL] = { "WIDE!", "THREE BALLS!", "SLOW!", "FIREBALL!", "LASER!", "SHIELD!", "HEART!" };
  const uint32_t t = (uint32_t)boUhr;
  klang(KL_FANG);
  sbRingBlitz(BO_XF[a]);
  sbFunken(boX, BO_SY - 6, 12, 150, BO_XF[a]);
  sbAnsage(NAME[a], 176, 1000, SB_WEISS, BO_XF[a], BO_XF[a] * 0.7f, 16);
  boDazu(boX, BO_SY - 10, 50, false);
  if (a == BX_BREIT) boBreitBis = t + 20000;
  if (a == BX_LANGSAM) boLangsamBis = t + 12000;
  if (a == BX_FEUER) boFeuerBis = t + 9000;
  if (a == BX_LASER) boLaserBis = t + 12000;
  if (a == BX_WALL) boWall = 2;
  if (a == BX_HERZ && boLeben < BO_LEBEN_MAX) { boLeben++; boPunkteGemalt = ~boPunkte; }
  if (a == BX_DREI)
    for (auto &k : boKugel) if (k.da) {                       // splits in three
      for (int s = -1; s <= 1; s += 2)
        for (auto &n : boKugel) if (!n.da) { n = k; const float w = 0.38f * s, c = cosf(w), q = sinf(w); n.vx = k.vx * c - k.vy * q; n.vy = k.vx * q + k.vy * c; break; }
      break;
    }
}

static void boRichten(BoKugel &k) {                           // keep the speed, never nearly horizontal
  const float v = sqrtf(k.vx * k.vx + k.vy * k.vy) + 1e-3f, m = boTempo * 0.30f;
  k.vx *= boTempo / v; k.vy *= boTempo / v;
  if (fabsf(k.vy) < m) { k.vy = k.vy < 0 ? -m : m; k.vx = (k.vx < 0 ? -1 : 1) * sqrtf(boTempo * boTempo - m * m); }
}

static void boSchlagen(BoKugel &k) {                          // paddle: angle from the point of impact
  const float t = constrain((k.x - boX) / (boB / 2 + 2), -1.0f, 1.0f), w = t * 1.05f + constrain(boV / 900, -0.2f, 0.2f) + sbZuf(-0.03f, 0.03f);
  k.vx = sinf(w) * boTempo; k.vy = -cosf(w) * boTempo;
  k.y = BO_SY - 6.2f - BO_R;
  if (boUhr - boLetzterTreffer > 7000 && boSteine) {          // nothing hit for long: aim at a brick
    int n = esp_random() % boSteine;
    for (int z = 0; z < BO_Z; z++) for (int s = 0; s < BO_S; s++) if (boRest[z][s] && n-- == 0) { k.vx = boSx(s) + 9.5f - k.x; k.vy = boSy(z) + 5 - k.y; }
  }
  boRichten(k);
  boReihe = 0;
  boStoss = 1;
  klang(KL_SCHLAEGER, 255, 256 + (int)(fabsf(t) * 50));
  sbFunken(k.x, BO_SY - 6, 4, 80, WELT_F[boWelt].akzent, 0.3f, 2);
}

static __attribute__((noinline)) void boKugelSchritt(BoKugel &k, float dt) {
  k.x += k.vx * dt; k.y += k.vy * dt;
  bool wand = false;
  if (k.x < BO_WL + BO_R) { k.x = BO_WL + BO_R; if (k.vx < 0) { k.vx = -k.vx; wand = true; } }
  if (k.x > BO_WR - BO_R) { k.x = BO_WR - BO_R; if (k.vx > 0) { k.vx = -k.vx; wand = true; } }
  if (k.y < BO_WO + BO_R) { k.y = BO_WO + BO_R; if (k.vy < 0) { k.vy = -k.vy; wand = true; } }
  const float ex = k.x < 26 ? k.x - 26 : k.x > 214 ? k.x - 214 : 0, ey = k.y - 50;
  if (ey < 0 && ex != 0) {
    const float d = sqrtf(ex * ex + ey * ey), m = 17 - BO_R;
    if (d > m) {
      const float nx = -ex / d, ny = -ey / d, vn = k.vx * nx + k.vy * ny;
      k.x += nx * (d - m); k.y += ny * (d - m);
      if (vn < 0) { k.vx -= 2 * vn * nx; k.vy -= 2 * vn * ny; wand = true; }
    }
  }
  if (wand) { boRichten(k); klang(KL_BANDE, 170, 300); }
  // bricks: the deepest hit counts
  if (k.y < boSy(BO_Z) + BO_R) {
    int bz = -1, bs = 0;
    float bd = BO_R, bnx = 0, bny = 0;
    const int za = max(0, (int)(k.y - BO_R - BO_Y0) / BO_PY), ze = min(BO_Z - 1, (int)(k.y + BO_R - BO_Y0) / BO_PY);
    for (int z = za; z <= ze; z++)
      for (int s = max(0, (int)(k.x - BO_R - BO_X0) / BO_PX); s <= min(BO_S - 1, (int)(k.x + BO_R - BO_X0) / BO_PX); s++) {
        if (!boRest[z][s]) continue;
        const float x0 = boSx(s), y0 = boSy(z), x1 = x0 + BO_PX - 2, y1 = y0 + BO_PY - 2, nx = k.x - constrain(k.x, x0, x1), ny = k.y - constrain(k.y, y0, y1), d = sqrtf(nx * nx + ny * ny);
        if (d >= bd) continue;
        bd = d; bz = z; bs = s;
        if (d > 0.01f) { bnx = nx / d; bny = ny / d; }
        else {
          const float l = k.x - x0, r = x1 - k.x, o = k.y - y0, u = y1 - k.y, m = min(min(l, r), min(o, u));
          bnx = m == l ? -1 : m == r ? 1 : 0; bny = bnx != 0 ? 0 : m == o ? -1 : 1;
          bd = -m;
        }
      }
    if (bz >= 0) {
      if (boUhr < boFeuerBis) boTreffen(bz, bs, true);        // fire goes straight through
      else {
        if (fabsf(bnx) > 0.8f) { bnx = bnx < 0 ? -1 : 1; bny = 0; } else if (fabsf(bny) > 0.6f) { bny = bny < 0 ? -1 : 1; bnx = 0; }
        k.x += bnx * (BO_R - bd); k.y += bny * (BO_R - bd);
        const float vn = k.vx * bnx + k.vy * bny;
        if (vn < 0) { k.vx -= 2 * vn * bnx; k.vy -= 2 * vn * bny; }
        boTreffen(bz, bs, false);
        boRichten(k);
      }
    }
  }
  // paddle: round ends
  if (k.vy > 0 && k.y > BO_SY - 6.2f - BO_R && k.y < BO_SY + 7 && fabsf(k.x - boX) < boB / 2 + BO_R - 1) boSchlagen(k);
  if (boWall && k.vy > 0 && k.y > BO_WALL_Y - BO_R - 1.5f && k.y < BO_WALL_Y + 6) {
    k.y = BO_WALL_Y - BO_R - 1.5f; k.vy = -k.vy;
    boWall--;
    boWallHell = 1;
    klang(KL_RETTUNG);
    sbFunken(k.x, BO_WALL_Y - 2, 10, 140, sbHex(0x60D0FF));
  }
  if (k.y > LCD_H + 8) k.da = false;
}

static void boKugelAufSchlaeger() {
  for (auto &k : boKugel) k.da = false;
  BoKugel &k = boKugel[0];
  k = BoKugel();
  k.da = true;
  k.x = boX; k.y = BO_SY - 6.2f - BO_R;
  for (int i = 0; i < 7; i++) { k.sx[i] = k.x; k.sy[i] = k.y; }
}
static void boNeuesLeben() {
  boTreffer = 0;
  boReihe = 0;
  boLangsamBis = boFeuerBis = boLaserBis = boBreitBis = 0;
  for (auto &d : boDing) d.da = false;
  for (auto &d : boSchuss) d.da = false;
  boKugelAufSchlaeger();
  boPhaseSetzen(BO_BEREIT);
}
static void boBildAnfangen() {                                // next picture
  boGrundBauen((boLevel - 1) % WELTEN);
  boLevelLaden();
  boBombeN = 0;
  boX = 120;
  boV = 0;
  for (auto &k : boKugel) k.da = false;
  for (auto &d : boDing) d.da = false;
  for (auto &d : boSchuss) d.da = false;
  if (boLevel == 1) boWall = 2;
  boPhaseSetzen(BO_BAU);
  boAllesMalen();
  char z[12];
  snprintf(z, sizeof(z), "LEVEL %u", boLevel);
  sbAnsage(z, 196, 1500, WELT_F[boWelt].oben, WELT_F[boWelt].unten, WELT_F[boWelt].schein, 22);
}
static void boAbschuss() {
  if (boPhase != BO_BEREIT) return;
  boTempo = boTempoSoll();
  const float w = sbZuf(-0.5f, 0.5f);
  boKugel[0].vx = sinf(w) * boTempo; boKugel[0].vy = -cosf(w) * boTempo;
  boLetzterTreffer = (uint32_t)boUhr;
  boPhaseSetzen(BO_SPIEL);
  klang(KL_ABSCHUSS, 200, 330);
}
static void boSchiessen() {
  if (boPhase != BO_SPIEL || boUhr >= boLaserBis || boUhr < boSchussAb) return;
  boSchussAb = (uint32_t)boUhr + 260;
  int n = 0;
  for (auto &d : boSchuss) if (!d.da && n < 2) { d = { true, 255, boX + (n ? 1 : -1) * (boB / 2 - 8), BO_SY - 12, -330 }; n++; }
  if (n) klang(KL_LASER);
}

static void boSchritt(float dt) {
  for (auto &k : boKugel) if (k.da) boKugelSchritt(k, dt);
  for (auto &d : boSchuss) {
    if (!d.da) continue;
    d.y += d.vy * dt;
    if (d.y < BO_WO + 3) { d.da = false; continue; }
    const int z = d.y < BO_Y0 ? -1 : (int)(d.y - BO_Y0) / BO_PY, s = (int)(d.x - BO_X0) / BO_PX;
    if (z >= 0 && z < BO_Z && s >= 0 && s < BO_S && boRest[z][s] && d.y - boSy(z) < BO_PY - 2) { d.da = false; boTreffen(z, s, false); }
  }
}

// ---- Panel and flow

static void boTafelMalen() { sbStartTafel(boRekord, WELT_F[boWelt].akzent); }
static void boTafel() {
  tft.lupeAus();
  boLevel = 1;
  boLeben = 3;
  boPunkte = 0;
  boWall = 0;
  boUhr = 0;
  boLaserBis = boFeuerBis = 0;
  boGrundBauen(0);
  boPhaseSetzen(BO_TAFEL);
  boLevelLaden();
  for (auto &k : boKugel) k.da = false;
  for (auto &k : sbFunke) k.rest = 0;
  for (auto &k : sbPunkte) k.seit = 0;
  sbAnsageSeit = 0;
  boAllesMalen();
  boTafelMalen();
  boBildSeit = millis();
}

static void zeigeBreakout() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  const bool wecken = anzeige == ANZ_AUS;
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  boRekord = nvs.isKey("brkbest") ? nvs.getUInt("brkbest", 0) : 0;
  if (!boGrundBauen(0)) { blitz(BLITZ_FEHLER); zeigePlayer(); return; }
  boFigurenBauen();
  anzeige = ANZ_BREAKOUT;
  aktivSeit = millis();
  rennPolizei = 0;
  sbSpielStart();
  boTafel();
  if (wecken) blkBlende(BLK_HELL);
}

static void boStarten() {
  boLevel = 1;
  boLeben = 3;
  boPunkte = 0;
  boUhr = boRestZeit = 0;
  boNeuRekord = false;
  boBreitBis = boLangsamBis = boFeuerBis = boLaserBis = boSchussAb = 0;
  boWall = 0;
  boB = boBreite();
  for (auto &k : sbFunke) k.rest = 0;
  sbMessNeu();
  klang(KL_START);
  boBildAnfangen();
  boBildSeit = millis();
}

static void breakoutTaste(uint8_t neu) {
  if (boPhase == BO_TAFEL) { if (neu & (T_GRUEN | T_ROT | T_WEISS)) boStarten(); return; }
  if (boPhase == BO_ENDE) { if (millis() - boSeit > 700) { boTafel(); boStarten(); } return; }
  if (neu & T_WEISS) { if (boPhase == BO_BEREIT) boAbschuss(); else boSchiessen(); }
  else if (neu && boPhase == BO_BEREIT && sbBeide(neu | tastenJetzt)) boAbschuss();
}
static void breakoutGeste(uint8_t art, int x, int y) {
  if (boPhase == BO_TAFEL) {
    if (art != G_TIPP) return;
    boStarten();
    return;
  }
  if (boPhase == BO_ENDE) { if (millis() - boSeit > 700) { boTafel(); boStarten(); } return; }
  if (art == G_TIPP || art == G_HOCH) { if (boPhase == BO_BEREIT) boAbschuss(); else boSchiessen(); }
}

static void boSteuern(float dt) {
  const float ziel = boBreite();
  boB += constrain(ziel - boB, -90 * dt, 90 * dt);
  const bool l = tastenJetzt & T_GRUEN, r = tastenJetzt & T_ROT;
  const float alt = boX;
  if (l != r) {                                               // starts slowly, for fine moves
    const float s = l ? -1 : 1;
    if (boV * s < 0) boV = 0;
    boV = s * min(310.0f, fabsf(boV) + (fabsf(boV) < 90 ? 90 : 900 * dt));
    boX += boV * dt;
  } else if (tpUnten) {
    boX += constrain(tpX - boX, -900 * dt, 900 * dt);
    boV = dt > 0 ? (boX - alt) / dt : 0;
  } else boV = 0;
  boX = constrain(boX, BO_WL + 1 + boB / 2, BO_WR - 1 - boB / 2);
}

static void breakoutUpdate() {
  const uint32_t jetzt = millis();
  if (anzeige != ANZ_BREAKOUT || jetzt - boBildSeit < BO_BILD_MS) return;
  const float dt = min(0.05f, (jetzt - boBildSeit) / 1000.0f);
  boBildSeit = jetzt;
  if (boPhase == BO_ENDE) return;
  if (boPhase == BO_TAFEL) {
    static uint32_t naechst = 0;
    static int fx = 0, fy = 0;
    sbZurueck();
    if ((int32_t)(jetzt - naechst) > 450) { naechst = jetzt; const int z = 1 + esp_random() % 4, s = esp_random() % BO_S; fx = boRest[z][s] ? boSx(s) + 4 : 0; fy = boSy(z) + 3; }
    const float t = (jetzt - naechst) / 450.0f;
    if (fx && t < 1) { const float k = sinf(t * 3.14f); sbGlut(fx, fy, 9 * k, SB_WEISS, k); for (int i = -1; i <= 1; i += 2) { sbGlut(fx + i * 6 * k, fy, 3, SB_WEISS, 0.7f * k); sbGlut(fx, fy + i * 6 * k, 3, SB_WEISS, 0.7f * k); } }
    return;
  }
  const uint32_t t0 = micros();
  sbZurueck();
  boUhr += dt * 1000;
  boSteuern(dt);
  if (boPhase == BO_BAU && jetzt - boSeit > 1350) {
    boPhase = BO_BEREIT;
    boSteineMalen(0, 0, BO_Z - 1, BO_S - 1, true);
    boNeuesLeben();
  }
  if (boPhase == BO_BEREIT) { boKugel[0].x = boX; boKugel[0].y = BO_SY - 6.2f - BO_R; }
  if (boPhase == BO_SPIEL) {
    boTempo += constrain(boTempoSoll() - boTempo, -120 * dt, 40 * dt);
    for (auto &k : boKugel) if (k.da) boRichten(k);
    for (boRestZeit += dt; boRestZeit >= 0.001f; boRestZeit -= 0.001f) boSchritt(0.001f);
    boBomben();
    int n = 0;
    for (auto &k : boKugel) if (k.da) {
      n++;
      for (int i = 6; i > 0; i--) { k.sx[i] = k.sx[i - 1]; k.sy[i] = k.sy[i - 1]; }
      k.sx[0] = k.x; k.sy[0] = k.y;
    }
    for (auto &d : boDing) if (d.da) {
      d.y += d.vy * dt;
      if (d.y > BO_SY - 13 && d.y < BO_SY + 10 && fabsf(d.x - boX) < boB / 2 + 13) { d.da = false; boExtraNehmen(d.art); }
      else if (d.y > LCD_H + 12) d.da = false;
    }
    rennSchild = boUhr < boLaserBis;                          // white blinks: laser ready
    if (!boSteine && !boBombeN) {
      boPhaseSetzen(BO_FERTIG);
      boDazu(120, 150, 500 + 100 * boLeben, false);
      for (auto &k : boKugel) k.da = false;
      sbAnsage("CLEARED!", 130, 1700, { 1, 1, 0.8f }, { 0.4f, 1, 0.5f }, { 0.05f, 0.7f, 0.2f }, 24);
      klang(KL_LEVEL);
    } else if (!n) {
      boLeben--;
      boPunkteGemalt = ~boPunkte;
      boPhaseSetzen(BO_WEG);
      klang(KL_VERLOREN);
      sbRingBlitz({ 1, 0.1f, 0 });
      sbFunken(boX, BO_SY, 16, 170, { 1, 0.35f, 0.25f }, 0.8f, 3.5f);
    }
  }
  if (boPhase == BO_FERTIG) {                                 // fireworks
    if (esp_random() % 6 == 0) sbFunken(sbZuf(40, 200), sbZuf(60, 180), 9, 150, BO_FARBE[1 + esp_random() % 7], 0.8f, 3.2f);
    if (jetzt - boSeit > 1900) { boLevel++; boBildAnfangen(); return; }
  }
  if (boPhase == BO_WEG && jetzt - boSeit > 1100) {
    if (boLeben) boNeuesLeben();
    else {
      logbuch.printf("Breakout: %u points, level %u\n", (unsigned)boPunkte, boLevel);
      boNeuRekord = boPunkte > boRekord;
      if (boNeuRekord) { boRekord = boPunkte; nvs.putUInt("brkbest", boRekord); }
      boPhaseSetzen(BO_ENDE);
      aktivSeit = jetzt;
      sbAnsageSeit = 0;
      if (boPunkte != boPunkteGemalt) boHud();
      sbEndeTafel(boPunkte, boRekord, boNeuRekord, WELT_F[boWelt].akzent);
      klang(boNeuRekord ? KL_REKORD : KL_ENDE);
      return;
    }
  }
  boStoss = max(0.0f, boStoss - dt * 6);
  boWallHell = max(0.0f, boWallHell - dt * 3);
  sbFunkenWeiter(dt);
  if (boPunkte != boPunkteGemalt) boHud();
  boBewegtesMalen(jetzt);
  sbMessen("Breakout", micros() - t0);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
