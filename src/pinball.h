// Pinball
//   panel   green, red = choose world; white, both or tap = go
//   game    green, red or finger left, right = flippers
//           white or both = launch (hold to pull), then white = nudge the table
//   Nudging adds to pnKipp: warning from PN_WARN, ball lost from PN_TILT, never without a warning.
// Three balls, best score in NVS "pinbest". A ball lost right after launch comes back.
// Every row of targets makes the table steeper.
// Physics in fixed steps of 1 ms, so the ball never passes a wall. pnFest() frees a stuck ball.

#pragma once
#include "spielrahmen.h"
#include "welten.h"
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define PN_KUGEL_R    5.0f
#define PN_KUGELN     3              // at most at the same time
#define PN_VMAX       680.0f
#define PN_G          235.0f         // slope of the table, pixels per s^2
#define PN_FL_Y       231.0f         // pivots of the flippers
#define PN_FL_X0      66.0f
#define PN_FL_X1      156.0f
#define PN_FL_L       38.0f
#define PN_FL_A       5.6f           // radius at pivot and tip
#define PN_FL_B       3.6f
#define PN_FL_UNTEN   0.47f          // angle at rest and up
#define PN_FL_OBEN    -0.50f
#define PN_FL_W       17.0f          // rad per s
#define PN_BLENDE     256            // end of the table, then 24 rows with the score
#define PN_OBEN       24             // ... which are shown on top: the table moves down this far (sbDreh)
#define PN_BAHN_X     224.8f         // launch lane
#define PN_BAHN_Y     232.0f
#define PN_WARN       1.9f
#define PN_TILT       3.2f
#define PN_KIPP_WEG   0.70f          // per s
#define PN_BILD_MS    15
#define PN_WARTE_MS   110            // panel: time in which a second button counts as "both"

enum PnPhase : uint8_t { PN_TAFEL, PN_SPIEL, PN_KIPPT, PN_WEG, PN_ENDE };

struct PnWelt {
  const char *name;
  int8_t   nB, nS, nZ;
  int16_t  bumper[4][3];             // x, y, radius
  int16_t  stift[4][3];
  int16_t  ziel[4][3];               // x, y, side: 1 = left wall, -1 = right
  int16_t  loch[4];                  // x, y, exit vx, vy; vx 0 = random side
  int16_t  fisch[4];                 // y, x from, x to, radius; 0 = none
};
static const PnWelt PN_WELT[WELTEN] = {
  { "SPACE",    3, 0, 3, { { 72, 98, 14 }, { 150, 98, 14 }, { 111, 128, 14 } }, {}, { { 12, 116, 1 }, { 12, 134, 1 }, { 12, 152, 1 } }, { 190, 128, -170, -90 }, {} },
  { "DEEP SEA",    2, 2, 3, { { 56, 116, 14 }, { 166, 116, 14 } }, { { 90, 146, 4 }, { 132, 146, 4 } }, { { 210, 114, -1 }, { 210, 132, -1 }, { 210, 150, -1 } }, { 111, 122, 0, -190 }, { 84, 60, 162, 10 } },
  { "VOLCANO",     4, 0, 4, { { 60, 90, 11 }, { 162, 90, 11 }, { 76, 134, 11 }, { 146, 134, 11 } }, {}, { { 12, 122, 1 }, { 12, 140, 1 }, { 210, 122, -1 }, { 210, 140, -1 } }, { 111, 102, 0, -230 }, {} },
  { "CANDY LAND", 3, 2, 3, { { 111, 104, 20 }, { 52, 94, 11 }, { 170, 94, 11 } }, { { 78, 142, 5 }, { 144, 142, 5 } }, { { 12, 118, 1 }, { 12, 136, 1 }, { 12, 154, 1 } }, { 192, 142, -180, -110 }, {} } };

// fixed parts, same in all worlds
enum PnArt : uint8_t { PT_WAND, PT_BOGEN, PT_SCHLEUDER };
struct PnTeil { uint8_t art; float x, y, x2, y2, r; };         // arc: center, radius x2, quarter y2 (0 top left, 1 top right)
#define PN_SPIEGEL(x) (222 - (x))
static const PnTeil PN_TEIL[] = {
  { PT_WAND, 6, 66, 6, 300, 3 }, { PT_WAND, 234, 66, 234, 300, 3 }, { PT_WAND, 68, 4, 172, 4, 3 }, { PT_BOGEN, 68, 66, 62, 0, 3 }, { PT_BOGEN, 172, 66, 62, 1, 3 },
  { PT_WAND, 216, 84, 216, 300, 2.5f },
  { PT_WAND, 24, 194, 24, 206, 2 }, { PT_WAND, 24, 206, 62, 224, 2 }, { PT_WAND, PN_SPIEGEL(24), 194, PN_SPIEGEL(24), 206, 2 }, { PT_WAND, PN_SPIEGEL(24), 206, PN_SPIEGEL(62), 224, 2 },      // leads smoothly into the flipper
  { PT_WAND, 74, 37, 74, 53, 2.5f }, { PT_WAND, 98.6f, 37, 98.6f, 53, 2.5f }, { PT_WAND, 123.4f, 37, 123.4f, 53, 2.5f }, { PT_WAND, 148, 37, 148, 53, 2.5f },
  { PT_WAND, 42, 165, 42, 194, 2.5f }, { PT_WAND, 42, 194, 59, 205, 2.5f }, { PT_SCHLEUDER, 42, 165, 59, 205, 2.5f },
  { PT_WAND, PN_SPIEGEL(42), 165, PN_SPIEGEL(42), 194, 2.5f }, { PT_WAND, PN_SPIEGEL(42), 194, PN_SPIEGEL(59), 205, 2.5f }, { PT_SCHLEUDER, PN_SPIEGEL(42), 165, PN_SPIEGEL(59), 205, 2.5f } };
static const int PN_TEILE = sizeof(PN_TEIL) / sizeof(PN_TEIL[0]);
static const float PN_TOR[4] = { 216, 82, 232, 68 };          // flap above the launch lane, opens from below only
static const float PN_SPUR_X[3] = { 86.3f, 111, 135.7f };     // lanes on top
#define PN_SPUR_Y 46

// lamps of a table, created in this order
struct PnTisch { SbTisch t; int8_t bumper[4], spur[3], ziel[4], fang[2], mal[4], loch, schleuder[2], kipp[3], rettung; bool da; };
static PnTisch *pnTisch = nullptr;                            // one per world, painted on first view

struct PnKugel {
  bool     da, bahn, selbst;                                  // in the launch lane; launches by itself at
  float    x, y, vx, vy;
  float    rx, ry;
  uint32_t ruhSeit, lochBis, lochFrei, bahnSeit;
  uint8_t  stupser;
  float    sx[8], sy[8];                                      // trail
};
static PnKugel  pnKugel[PN_KUGELN];
static uint8_t  pnPhase = PN_TAFEL, pnWelt = 0;
static uint32_t pnSeit = 0, pnBild = 0, pnRekord = 0, pnPunkte = 0, pnPunkteGemalt = 0xFFFFFFFF;
static uint8_t  pnNr = 1, pnFaktor = 1, pnStufe = 0, pnExtra = 0, pnHudBaelle = 255;
static bool     pnNeuRekord = false;
static float    pnUhr = 0;                                    // ms in the game
static float    pnFlW[2] = { PN_FL_UNTEN, PN_FL_UNTEN }, pnFlV[2];      // angle and rotation of the flippers
static bool     pnFlHoch[2];
static float    pnKipp = 0;
static uint8_t  pnGewarnt = 0;
static uint32_t pnWackelSeit = 0, pnRettungBis = 0, pnNeueKugel = 0, pnWeissAb = 0;
static int8_t   pnRichtung = 1;
static float    pnSpann = 0;                                  // launcher 0..1
static bool     pnSpannt = false, pnFang[2], pnSpur[3], pnZielDa[4];
static int8_t   pnBonusSpur = 1;
static float    pnFischX = 0, pnFischV = 1, pnFischHell = 0, pnKlappe = 0, pnRest = 0;
static float    pnSchl[2];
static SbSprite pnKugelBild, pnKugelKlein, pnFischBild[2], pnZahl[10], pnMalBild;
static uint8_t  pnBauWelt = 0;
static int8_t   pnTasteWarte = 0;
static uint32_t pnTasteSeit = 0;

static const PnWelt &pnW() { return PN_WELT[pnWelt]; }

// ---- Paint the table
static float pnAbstand(const PnTeil &t, float x, float y, float &nx, float &ny) {    // towards the center line; n points to the ball
  float cx, cy;
  if (t.art == PT_BOGEN) {
    float dx = x - t.x, dy = y - t.y;
    if (dy > 0 || (t.y2 == 0 ? dx > 0 : dx < 0)) return 999;
    const float d = sqrtf(dx * dx + dy * dy);
    if (d < 20) return 999;
    cx = t.x + dx / d * t.x2; cy = t.y + dy / d * t.x2;
  } else {
    const float ux = t.x2 - t.x, uy = t.y2 - t.y, k = sbG(((x - t.x) * ux + (y - t.y) * uy) / (ux * ux + uy * uy));
    cx = t.x + ux * k; cy = t.y + uy * k;
  }
  nx = x - cx; ny = y - cy;
  const float d = sqrtf(nx * nx + ny * ny) + 1e-4f;
  nx /= d; ny /= d;
  return d;
}
static bool pnAussen(float x, float y) {                      // behind the rail
  if (x < 6 || x > 234 || y < 4) return true;
  if (y >= 66) return false;
  const float dx = x < 68 ? 68 - x : x > 172 ? x - 172 : 0, dy = 66 - y;
  return dx > 0 && dx * dx + dy * dy > 62 * 62;
}

static void pnMalKnopf(const Pinsel &p, int i, bool an) {
  const int16_t *b = PN_WELT[pnBauWelt].bumper[i];
  const float x = b[0], y = b[1], r = b[2];
  const int w = pnBauWelt;
  const SbF l = weltKnopfLicht(w, i);
  if (!an) { p.schatten(x + 4, y + 6, x + 4, y + 6, r + 1, 5, 0.5f); p.glut(x, y, r * 1.9f, l, 0.22f); }
  else p.glut(x, y, r * 2.4f, l, 1.0f);
  p.ring(x, y, r, 2.6f, an ? sbMix(l, SB_WEISS, 0.5f) * 1.2f : SbF{ 0.86f, 0.88f, 0.95f }, true);
  p.kugel(x, y - 1, r - 2, [&](float nx, float ny, float nz, int, int) { return weltKnopf(w, i, nx, ny, nz, an); });
}
static void pnMalStift(const Pinsel &p, const int16_t *s) {
  static const SbF F[WELTEN] = { sbHex(0xC8D8FF), sbHex(0xFFF0E0), sbHex(0xFFB040), sbHex(0xFFD23C) };
  p.schatten(s[0] + 2, s[1] + 3, s[0] + 2, s[1] + 3, s[2], 3, 0.45f);
  p.kugelF(s[0], s[1], s[2], F[pnBauWelt], 1);
}
static void pnMalZiel(const Pinsel &p, int i, bool an) {
  const int16_t *z = PN_WELT[pnBauWelt].ziel[i];
  const SbF f = WELT_F[pnBauWelt].akzent;
  if (an) p.glut(z[0], z[1], 19, f, 1.0f); else p.schatten(z[0] + 2 * z[2], z[1] - 4, z[0] + 2 * z[2], z[1] + 8, 3, 3, 0.4f);
  p.kapselF(z[0], z[1] - 5, z[0], z[1] + 5, 3.4f, 3.4f, an ? sbMix(f, SB_WEISS, 0.45f) * 1.25f : f * 0.62f, 1);
}
static void pnMalLinse(const Pinsel &p, float x, float y, float r, SbF f, bool an) {     // lamp in the floor
  if (an) p.glut(x, y, r * 2.4f, f, 0.9f);
  p.kapsel(x, y, x, y, r + 1.3f, r + 1.3f, [&](float, float ny, float, int, int) { return SbF{ 0.75f, 0.77f, 0.84f } * (0.55f - 0.4f * ny); });
  p.kapsel(x, y, x, y, r, r, [&](float nx, float ny, float nz, int, int) {
    const float g = sbG(1 - ((nx + 0.35f) * (nx + 0.35f) + (ny + 0.4f) * (ny + 0.4f)) * 5);
    return an ? sbMix(f, SB_WEISS, 0.25f + 0.5f * nz * nz) : f * (0.24f + 0.16f * (ny + nx)) + SB_WEISS * (0.35f * g);
  });
}
static void pnMalPfeil(const Pinsel &p, float x, float y, SbF f, bool an) {               // kickback arrow
  if (an) p.glut(x, y, 15, f, 0.8f);
  p.feld(x - 6, y - 9, x + 6, y + 9, [&](int i, int j) {
    const float u = fabsf(i - x), v = j - y, d = v < 0 ? (u * 1.5f - (v + 8)) * 0.55f : max(u - 2.2f, v - 7);
    if (d > 0.5f) return;
    p.misch(i, j, an ? sbMix(f, SB_WEISS, 0.5f * sbG(-d / 2)) : f * 0.30f, sbG(0.5f - d));
  });
}
static void pnMalLoch(const Pinsel &p, bool an) {
  const int16_t *l = PN_WELT[pnBauWelt].loch;
  const float x = l[0], y = l[1];
  const SbF f = WELT_F[pnBauWelt].akzent;
  p.glut(x, y, an ? 26 : 17, f, an ? 1.0f : 0.3f);
  p.ring(x, y, 9.5f, 2.2f, an ? sbMix(f, SB_WEISS, 0.5f) * 1.2f : sbMix(f, SbF{ 0.8f, 0.8f, 0.85f }, 0.5f), true);
  p.kapsel(x, y, x, y, 8, 8, [&](float nx, float ny, float nz, int, int) {
    const float r = sqrtf(nx * nx + ny * ny), w = atan2f(ny, nx), s = 0.5f + 0.5f * sinf(w * 3 - r * 9);
    return f * ((an ? 1.1f : 0.35f) * r * r * (0.35f + 0.65f * s)) + SB_WEISS * (0.3f * sbG(ny) * r * r * r);
  });
}
static void pnMalSchleuder(const Pinsel &p, int s, bool an) {
  auto X = [&](float x) { return s ? PN_SPIEGEL(x) : x; };
  const SbF f = WELT_F[pnBauWelt].akzent;
  const float ax = 42, ay = 165, bx = 42, by = 194, cx = 59, cy = 205;
  if (!an) p.schatten(X(48) + 3, 181, X(52) + 3, 205, 5, 6, 0.45f); else p.glut(X(49), 190, 27, f, 0.8f);
  p.feld(min(X(40), X(62)), 162, max(X(40), X(62)), 208, [&](int i, int j) {
    const float x = s ? PN_SPIEGEL(i) : i, y = j;             // triangle: distance to the three edges
    const float d1 = ax - x, d2 = ((y - by) * (cx - bx) - (x - bx) * (cy - by)) / 20.2f, d3 = ((x - ax) * (cy - ay) - (y - ay) * (cx - ax)) / 43.5f;
    const float d = max(d1, max(d2, d3));
    if (d > 0.5f) return;
    const float v = (y - ay) / 40, strahl = sbStufe(0.1f, 0.5f, sinf((x + y * 0.42f) * 0.75f));
    SbF c = sbMix(f * 0.75f, f * 0.38f, v) * (0.75f + 0.25f * strahl) + SB_WEISS * (0.25f * sbG(1 + d / 3));
    if (an) c = c * 1.5f + f * 0.5f;
    p.misch(i, j, c, sbG(0.5f - d) * 0.92f);
  });
  const float e[3][2] = { { ax, ay }, { bx, by }, { cx, cy } };
  for (auto &q : e) p.kugel(X(q[0]), q[1], 3.4f, [&](float nx, float ny, float nz, int, int) { return sbChrom(nx, ny, nz, { 0.95f, 0.95f, 1 }); });
}
static void pnMalFaktor(const Pinsel &p, int i, bool an) {    // x2 to x5 above the flippers
  static const float X[4] = { 84, 102, 120, 138 }, Y[4] = { 217, 211, 211, 217 };
  static const SbF F[4] = { sbHex(0x50E878), sbHex(0xFFD23C), sbHex(0xFF8A2C), sbHex(0xFF4468) };
  pnMalLinse(p, X[i], Y[i], 6.2f, F[i], an);
  const char *z = sbZeichen('2' + i);                         // digit made of strokes
  float ax = -1, ay = 0;
  for (; *z;) {
    if (*z == ' ') { ax = -1; z++; continue; }
    const float qx = X[i] - 2.2f + (z[0] - '0') * 1.1f, qy = Y[i] - 3.4f + (z[1] - '0') * 1.13f;
    z += 2;
    if (ax >= 0) p.kapsel(ax, ay, qx, qy, 0.95f, 0.95f, [&](float, float, float, int, int) { return an ? SbF{ 0.25f, 0.08f, 0.02f } : F[i] * 0.85f; });
    ax = qx; ay = qy;
  }
}
static void pnMalKipp(const Pinsel &p, int i, bool an) {
  static const SbF F[3] = { sbHex(0x40E060), sbHex(0xFFC020), sbHex(0xFF2828) };
  pnMalLinse(p, 183 + i * 14, 268, 4.2f, F[i], an);
}

static void pnMalBlende(const Pinsel &p) {                    // top of the screen: plate with score window
  static const SbF O[WELTEN] = { sbHex(0x4A52B0), sbHex(0x1C86A8), sbHex(0x7A3A28), sbHex(0xFF9CC8) }, U[WELTEN] = { sbHex(0x14163C), sbHex(0x083048), sbHex(0x200C10), sbHex(0xC04088) };
  p.schatten(0, 0, LCD_B, 0, 1, 7, 0.6f);
  p.feld(0, PN_BLENDE, LCD_B, LCD_H - 1, [&](int x, int y) {
    const float v = (y - PN_BLENDE) / 24.0f;
    SbF c = sbMix(O[pnBauWelt], U[pnBauWelt], sbStufe(0, 0.8f, v)) * (0.94f + 0.12f * sbWeich(x * 0.9f, y * 0.12f));
    if (y == LCD_H - 1) c = c * 0.35f; else if (y == LCD_H - 2) c = sbMix(c, SB_WEISS, 0.55f); else if (y == LCD_H - 3) c = sbMix(c, SB_WEISS, 0.2f);
    p.misch(x, y, c, 1);
    const float d = Pinsel::kasten(x, y, 120, 267.5f, 98, 18, 6);
    if (d < 1.8f) p.misch(x, y, d > 0 ? sbMix(c, y > 268 ? SB_WEISS : SbF{ 0, 0, 0 }, 0.45f) : sbMix(sbHex(0x0A0508), sbHex(0x241014), sbG(-d / 9)), sbG(1.8f - d));
  });
}

static void pnMalTisch(const Pinsel &p) {
  const int w = pnBauWelt;
  const PnWelt &t = PN_WELT[w];
  weltGrund(p, w);
  weltMitte(p, w, 111, 176);
  for (int i = 0; i < 3; i++) pnMalLinse(p, PN_SPUR_X[i], PN_SPUR_Y, 4.6f, WELT_F[w].akzent, false);
  for (int i = 0; i < 2; i++) pnMalPfeil(p, i ? 207 : 15.5f, 214, sbHex(0x60FF70), false);
  for (int i = 0; i < 4; i++) pnMalFaktor(p, i, false);
  pnMalLinse(p, 111, 238, 4.6f, sbHex(0x40D8FF), false);
  // darker outside the rail
  p.feld(0, 0, LCD_B - 1, LCD_H - 1, [&](int x, int y) {
    if (pnAussen(x, y)) { const SbF r = WELT_F[w].schein; p.misch(x, y, sbMix({ 0.02f, 0.02f, 0.05f }, r, 0.16f), 1); return; }
    if (x > 216 && y > 78) p.misch(x, y, { 0, 0, 0.03f }, 0.45f * sbStufe(78, 100, y));
    float sch = 9, rohr = 9, rr = 1, nx = 0, ny = 0;          // shadow and tube in one pass
    for (int k = 0; k < PN_TEILE; k++) {
      const PnTeil &q = PN_TEIL[k];
      if (q.art == PT_WAND && (x < min(q.x, q.x2) - 12 || x > max(q.x, q.x2) + 12 || y < min(q.y, q.y2) - 12 || y > max(q.y, q.y2) + 12)) continue;
      float a, b;
      const float ds = pnAbstand(q, x - 3, y - 4, a, b) - q.r;
      sch = min(sch, ds);
      if (q.art == PT_SCHLEUDER || (k >= 14)) continue;
      const float d = pnAbstand(q, x, y, a, b);
      if (d - q.r < rohr) { rohr = d - q.r; rr = q.r; nx = a * min(1.0f, d / q.r); ny = b * min(1.0f, d / q.r); }
    }
    p.misch(x, y, { 0, 0, 0.02f }, 0.5f * (1 - sbStufe(-1, 6, sch)));
    if (w == 0 && rohr > 0 && rohr < 9) { const float g = 1 - rohr / 9; p.dazu(x, y, sbHex(0x2C9CFF), 0.42f * g * g); }
    if (rohr < 0.5f) p.misch(x, y, weltRohr(w, nx, ny, sqrtf(max(0.0f, 1 - nx * nx - ny * ny)), x, y), 0.5f - rohr);
    (void)rr;
  });
  for (int i = 0; i < 2; i++) pnMalSchleuder(p, i, false);
  pnMalLoch(p, false);
  for (int i = 0; i < t.nZ; i++) pnMalZiel(p, i, false);
  for (int i = 0; i < t.nS; i++) pnMalStift(p, t.stift[i]);
  for (int i = 0; i < t.nB; i++) pnMalKnopf(p, i, false);
  pnMalBlende(p);
  for (int i = 0; i < 3; i++) pnMalKipp(p, i, false);
}

static bool pnBauen(int w) {                                  // paint the table of one world, once
  if (!sbStart()) return false;
  if (!pnTisch) { pnTisch = (PnTisch *)ps_malloc(sizeof(PnTisch) * WELTEN); if (!pnTisch) return false; memset(pnTisch, 0, sizeof(PnTisch) * WELTEN); }
  PnTisch &z = pnTisch[w];
  if (z.da) return true;
  if (!z.t.bild) z.t.bild = (uint8_t *)ps_malloc(LCD_B * LCD_H * 3);
  if (!z.t.bild) return false;
  sbL = z.t.bild;
  pnBauWelt = w;
  sbLeinwandMalen(pnMalTisch);
  const PnWelt &t = PN_WELT[w];
  z.t.n = 0;
  #define PN_LAMPE(ziel, x, y, r, mal) ziel = sbLichtNeu(z.t, (int)((x) - (r)), (int)((y) - (r)), 2 * (int)(r) + 1, 2 * (int)(r) + 1, [&](const Pinsel &p) { mal; })
  for (int i = 0; i < t.nB; i++) PN_LAMPE(z.bumper[i], t.bumper[i][0], t.bumper[i][1], t.bumper[i][2] * 2.4f, pnMalKnopf(p, i, true));
  for (int i = 0; i < 3; i++) PN_LAMPE(z.spur[i], PN_SPUR_X[i], PN_SPUR_Y, 12, pnMalLinse(p, PN_SPUR_X[i], PN_SPUR_Y, 4.6f, WELT_F[w].akzent, true));
  for (int i = 0; i < t.nZ; i++) PN_LAMPE(z.ziel[i], t.ziel[i][0], t.ziel[i][1], 19, pnMalZiel(p, i, true));
  for (int i = 0; i < 2; i++) PN_LAMPE(z.fang[i], i ? 207 : 15.5f, 214, 15, pnMalPfeil(p, i ? 207 : 15.5f, 214, sbHex(0x60FF70), true));
  for (int i = 0; i < 4; i++) PN_LAMPE(z.mal[i], (i * 18 + 84), (i == 0 || i == 3 ? 217 : 211), 15, pnMalFaktor(p, i, true));
  PN_LAMPE(z.loch, t.loch[0], t.loch[1], 26, pnMalLoch(p, true));
  for (int i = 0; i < 2; i++) PN_LAMPE(z.schleuder[i], (i ? PN_SPIEGEL(50) : 50), 190, 27, pnMalSchleuder(p, i, true));
  for (int i = 0; i < 3; i++) PN_LAMPE(z.kipp[i], (183 + i * 14), 268, 10, pnMalKipp(p, i, true));
  PN_LAMPE(z.rettung, 111, 238, 12, pnMalLinse(p, 111, 238, 4.6f, sbHex(0x40D8FF), true));
  #undef PN_LAMPE
  z.da = true;
  return true;
}

static void pnFigurenBauen() {
  if (pnKugelBild.px) return;
  sbZiffernBauen();
  auto kugel = [](SbSprite &s, float r) {
    const int n = (int)(2 * r) + 3;
    const float m = (n - 1) / 2.0f;
    sbSpriteNeu(s, n, n, [&](int x, int y) -> SbFA {
      const float nx = (x - m) / r, ny = (y - m) / r, q = nx * nx + ny * ny, nz = sqrtf(max(0.0f, 1 - q));
      const float d = 0.5f + 0.5f * (nx * SB_LX + ny * SB_LY + nz * SB_LZ), h = sbHoch32(nx * SB_HX + ny * SB_HY + nz * SB_HZ);
      SbF c = sbMix({ 0.16f, 0.18f, 0.26f }, { 0.97f, 0.98f, 1 }, sbStufe(0.12f, 0.80f, d));
      c = c + SbF{ 0.35f, 0.42f, 0.6f } * (sbStufe(0.55f, 0.95f, q) * sbG(nx * 0.55f + ny * 0.75f)) + SB_WEISS * h;
      return { c, sbG(r + 0.5f - sqrtf(q) * r) };
    });
  };
  kugel(pnKugelBild, PN_KUGEL_R + 0.4f);
  kugel(pnKugelKlein, 4.2f);
  char z[2] = { 0, 0 };
  for (int i = 0; i < 10; i++) { z[0] = '0' + i; sbSchrift(pnZahl[i], z, 11, { 1, 0.86f, 0.36f }, { 1, 0.42f, 0.10f }, { 1, 0.3f, 0.02f }, 1.25f); }
  for (int s = 0; s < 2; s++)
    sbSpriteNeu(pnFischBild[s], 36, 26, [&](int xx, int y) -> SbFA {
      const float x = (s ? 35 - xx : xx) - 19.0f, v = y - 13.0f;
      SbFA o = { { 0, 0, 0 }, 0 };
      auto drauf = [&](SbF c, float a) { o.c = sbMix(o.c, c, a); o.a = o.a + (1 - o.a) * a; if (o.a <= a) o.c = c; };
      const float sch = max(fabsf(v) - (-x - 8) * 0.95f - 1.0f, max(-x - 17.5f, x + 8.0f));
      if (sch < 0.5f) drauf(sbMix(sbHex(0xFF8A1E), sbHex(0xE04810), sbG(fabsf(v) / 9)), sbG(0.5f - sch));
      const float fl = max(fabsf(x + 1) - 5 - (v + 13) * 0.2f, max(-v - 11.5f, v + 7));
      if (fl < 0.5f) drauf(sbHex(0xF06414), sbG(0.5f - fl));
      const float nx = (x - 2) / 13.0f, ny = v / 9.2f, q = nx * nx + ny * ny;
      if (q < 1.1f) {
        const float str = sbStufe(1.7f, 0.9f, fabsf(x - 5 + v * v * 0.02f)) + sbStufe(1.7f, 0.9f, fabsf(x + 5 + v * v * 0.02f));
        drauf(sbPlastik(nx, ny, sqrtf(max(0.0f, 1 - q)), sbMix(sbHex(0xFF8420), { 1, 1, 1 }, sbG(str)), 0.9f), sbG((1.02f - sqrtf(q)) * 9));
      }
      const float ax = x - 9.5f, ay = v + 2, a = sqrtf(ax * ax + ay * ay), b = sqrtf((ax - 0.7f) * (ax - 0.7f) + ay * ay);
      if (a < 3.4f) drauf({ 1, 1, 1 }, sbG(3.1f - a));
      if (b < 2.3f) drauf(sbHex(0x101020), sbG(2.1f - b));
      return o;
    });
}

// ---- Lamps and score
static void pnLampe(int8_t nr, float ziel, bool sofort = false) {
  if (nr < 0 || !pnTisch) return;
  SbLicht &l = pnTisch[pnWelt].t.licht[nr];
  l.ziel = ziel;
  if (sofort) l.ist = max(l.ist, ziel);
}
static void pnBlink(int8_t nr) { if (nr >= 0) { pnTisch[pnWelt].t.licht[nr].ist = 1.0f; } }

static void pnFenster() {                                     // score and balls left, into sbSchicht
  const SbTisch &t = pnTisch[pnWelt].t;
  char z[12];
  sbSchichtNeu(t, 67, PN_BLENDE, 106, 24);
  snprintf(z, sizeof(z), "%u", (unsigned)pnPunkte);
  int b = 0;
  for (char *c = z; *c; c++) b += pnZahl[*c - '0'].b - 9;
  int x = 120 - (b + 9) / 2;
  for (char *c = z; *c; c++) { const SbSprite &s = pnZahl[*c - '0']; sbBildFest(s, x, 268 - s.h / 2); x += s.b - 9; }
  sbHolen(67, PN_BLENDE, 106, 24);
  pnPunkteGemalt = pnPunkte;
}
static void pnBaelle() {
  const int n = pnPhase == PN_TAFEL ? 3 : max(0, 3 + pnExtra - pnNr);
  sbSchichtNeu(pnTisch[pnWelt].t, 18, 260, 40, 14);
  for (int i = 0; i < min(n, 3); i++) sbBildFest(pnKugelKlein, 20 + i * 12, 261);
  sbHolen(18, 260, 40, 14);
  pnHudBaelle = n;
}

static bool pnUnterTafel(const SbLicht &l);
static void pnLampenMalen(float dt, bool tafel) {
  PnTisch &T = pnTisch[pnWelt];
  for (int i = 0; i < T.t.n; i++) {
    SbLicht &l = T.t.licht[i];
    if (tafel && pnUnterTafel(l)) continue;
    const float v = dt * (l.ist > l.ziel ? 4.5f : 14);
    l.ist = l.ist > l.ziel ? max(l.ziel, l.ist - v) : min(l.ziel, l.ist + v);
    const int g = (int)(l.ist * 16 + 0.5f) * 2;
    if (g == l.gemalt) continue;
    l.gemalt = g;
    sbSchichtNeu(T.t, l.x, l.y, l.b, l.h);
    sbHolen(l.x, l.y, l.b, l.h);
  }
}
static void pnLauflicht(uint32_t jetzt, float dt) {
  PnTisch &T = pnTisch[pnWelt];
  for (int i = 0; i < T.t.n; i++) T.t.licht[i].ziel = sbStufe(0.45f, 0.95f, sinf(jetzt * 0.0023f - T.t.licht[i].y * 0.035f + T.t.licht[i].x * 0.02f));
  for (int i = 0; i < 3; i++) pnLampe(T.kipp[i], 0);
  pnLampenMalen(dt, true);
}
static void pnLampenWeiter(float dt, uint32_t jetzt) {
  PnTisch &T = pnTisch[pnWelt];
  const PnWelt &w = pnW();
  const bool blink = jetzt / 220 % 2;
  if (pnPhase == PN_KIPPT) {
    for (int i = 0; i < T.t.n; i++) T.t.licht[i].ziel = 0;
    pnLampe(T.kipp[2], blink);
  } else {
    for (int i = 0; i < w.nB; i++) pnLampe(T.bumper[i], 0);
    for (int i = 0; i < 3; i++) pnLampe(T.spur[i], pnSpur[i] ? 1 : i == pnBonusSpur ? (float)blink : 0);
    for (int i = 0; i < w.nZ; i++) pnLampe(T.ziel[i], pnZielDa[i] ? 0 : 1);
    for (int i = 0; i < 2; i++) { pnLampe(T.fang[i], pnFang[i] ? 0.55f + 0.45f * sinf(jetzt / 260.0f + i * 3) : 0); pnLampe(T.schleuder[i], 0); }
    for (int i = 0; i < 4; i++) pnLampe(T.mal[i], pnFaktor == i + 2);
    bool drin = false;
    for (auto &k : pnKugel) drin |= k.da && k.lochBis;
    pnLampe(T.loch, drin ? (float)(jetzt / 90 % 2) : 0.35f + 0.3f * sinf(jetzt / 400.0f));
    pnLampe(T.rettung, pnUhr < pnRettungBis ? (pnRettungBis - pnUhr < 3000 ? (float)blink : 1) : 0);
    pnLampe(T.kipp[0], pnKipp > 0.05f ? 1 : 0.4f);
    pnLampe(T.kipp[1], pnKipp >= 0.8f ? 1 : 0);
    pnLampe(T.kipp[2], pnKipp >= PN_WARN ? (float)blink : 0);
  }
  pnLampenMalen(dt, false);
  if (pnPunkte != pnPunkteGemalt) pnFenster();
}

// ---- Moving parts
static void pnFlipperMalen() {
  static const SbF F[WELTEN] = { sbHex(0xE8ECFF), sbHex(0xFFF2D8), sbHex(0xFFD070), sbHex(0xFFFFFF) }, G[WELTEN] = { sbHex(0xFF3C8C), sbHex(0xFF6A3C), sbHex(0xE82C14), sbHex(0xFF3C88) };
  const bool tot = pnPhase == PN_KIPPT;
  const SbF f = F[pnWelt] * (tot ? 0.4f : 1), g = G[pnWelt] * (tot ? 0.4f : 1);
  for (int s = 0; s < 2; s++) {
    const float px = s ? PN_FL_X1 : PN_FL_X0, c = cosf(pnFlW[s]) * (s ? -1 : 1), n = sinf(pnFlW[s]), tx = px + c * PN_FL_L, ty = PN_FL_Y + n * PN_FL_L;
    for (int i = 0; i < 3; i++) sbSchatten(px + c * (4 + i * 15) + 3, PN_FL_Y + n * (4 + i * 15) + 5, 10, 6, 0.24f);
    sbKapsel(px, PN_FL_Y, tx, ty, PN_FL_A, PN_FL_B, [&](float nx, float ny, float nz, float) {
      return nz < 0.80f ? sbPlastik(nx, ny, nz, g, 0.7f) + g * 0.18f : sbPlastik(nx * 0.8f, ny * 0.8f, 0.85f, f, 0.6f) + SB_WEISS * 0.1f;
    });
    sbKapsel(px, PN_FL_Y, px, PN_FL_Y, 2.6f, 2.6f, [&](float nx, float ny, float nz, float) { return sbChrom(nx, ny, nz, { 1, 1, 1 }); });
  }
}
static void pnGummiMalen() {
  const SbF f = sbMix(WELT_F[pnWelt].akzent, SB_WEISS, 0.35f);
  for (int s = 0; s < 2; s++) {
    auto X = [&](float x) { return s ? PN_SPIEGEL(x) : x; };
    const float a = pnSchl[s] > 0 ? pnSchl[s] * 6 * cosf((1 - pnSchl[s]) * 22) : 0, mx = 50.5f + a * 0.92f, my = 185 - a * 0.39f;
    auto stoff = [&](float nx, float ny, float nz, float) { return sbPlastik(nx, ny, nz, f, 0.6f); };
    sbKapsel(X(43.5f), 167, X(mx + 1.4f), my, 1.8f, 1.8f, stoff);
    sbKapsel(X(mx + 1.4f), my, X(61), 204.5f, 1.8f, 1.8f, stoff);
  }
}
static void pnAbschussMalen(uint32_t jetzt) {
  const float y = 239 + pnSpann * 13;
  const SbF f = WELT_F[pnWelt].akzent;
  for (int i = 0; i < 5; i++) {                               // spring
    const float a = y + 5 + i * (268 - y) / 5.0f;
    sbKapsel(PN_BAHN_X - 4, a, PN_BAHN_X + 4, a + 2.4f, 1.1f, 1.1f, [](float nx, float ny, float nz, float) { return sbChrom(nx, ny, nz, { 0.9f, 0.9f, 1 }); });
  }
  sbKapsel(PN_BAHN_X - 3.2f, y, PN_BAHN_X + 3.2f, y, 2.6f, 2.6f, [&](float nx, float ny, float nz, float) { return sbPlastik(nx, ny, nz, f, 1); });
  bool wartet = false;
  for (auto &k : pnKugel) wartet |= k.da && k.bahn && !k.selbst && k.y > PN_BAHN_Y - 2;
  if (wartet && !pnSpannt && pnPhase == PN_SPIEL)
    for (int i = 0; i < 4; i++) {
      const float k = sbG(sinf(jetzt / 160.0f + i * 1.2f));
      const float ya = 210 - i * 17;
      if (k > 0.05f) for (int s = -1; s <= 1; s += 2) sbKapsel(PN_BAHN_X, ya - 4, PN_BAHN_X + s * 4, ya, 1.2f, 1.2f, [&](float, float, float, float) { return sbMix(f * 0.4f, SB_WEISS, k * 0.8f); });
    }
}
static void pnKlappeMalen() {
  const float o = pnKlappe;
  const float x2 = PN_TOR[2] - 1, y2 = PN_TOR[3] - 15 * o, x1 = PN_TOR[0], y1 = PN_TOR[1];
  sbKapsel(x1, y1, x2 - 6 * o, y2 + 2, 1.5f, 1.2f, [](float nx, float ny, float nz, float) { return sbChrom(nx, ny, nz, { 1, 0.95f, 0.85f }); });
}
static void pnFischMalen(uint32_t jetzt) {
  const int16_t *f = pnW().fisch;
  if (!f[3]) return;
  const float y = f[0] + 2.5f * sinf(jetzt / 420.0f);
  sbSchatten(pnFischX + 4, y + 8, 15, 8, 0.32f);
  if (pnFischHell > 0) sbGlut(pnFischX, y, 26, sbHex(0xFFC040), pnFischHell);
  sbBild(pnFischBild[pnFischV < 0], (int)(pnFischX - (pnFischV < 0 ? 16 : 19)), (int)(y - 13));
}
static void pnKugelnMalen() {
  for (auto &k : pnKugel) {
    if (!k.da) continue;
    if (k.lochBis) {                                          // inside the hole
      const float t = sbG((k.lochBis - pnUhr) / 1000.0f);
      sbGlut(k.x, k.y, 9 + 7 * (1 - t), sbMix(WELT_F[pnWelt].akzent, SB_WEISS, 0.5f), 0.9f);
      continue;
    }
    const float v = sqrtf(k.vx * k.vx + k.vy * k.vy);
    if (v > 170) for (int i = 1; i < 8; i++) sbGlut(k.sx[i], k.sy[i], 5.2f - i * 0.45f, WELT_F[pnWelt].akzent, sbG((v - 170) / 260) * (0.42f - i * 0.05f));
    sbGlut(k.x, k.y, 11, { 0.75f, 0.85f, 1 }, 0.30f);
    sbSchatten(k.x + 3, k.y + 5, 6.5f, 6, 0.75f);
  }
  for (auto &k : pnKugel) if (k.da && !k.lochBis) sbBild(pnKugelBild, (int)floorf(k.x - pnKugelBild.b / 2.0f + 0.5f), (int)floorf(k.y - pnKugelBild.h / 2.0f + 0.5f));
}

static void pnBewegtesMalen(uint32_t jetzt) {
  sbKlippY = PN_BLENDE;
  pnAbschussMalen(jetzt);
  pnGummiMalen();
  pnFischMalen(jetzt);
  pnKugelnMalen();
  pnFlipperMalen();
  pnKlappeMalen();
  sbFunkenMalen();
  sbPunkteMalen(jetzt);
  sbKlippY = LCD_H;
  sbAnsageMalen(jetzt);
}

static void pnAllesMalen() {                                  // repaint all
  sbDreh = PN_OBEN;
  sbSchichtNeu(pnTisch[pnWelt].t, 0, 0, LCD_B, LCD_H);
  pnFenster();
  pnBaelle();
  sbAltN = 0;
  sbHolen(0, 0, LCD_B, LCD_H);
}

// ---- Panels
static void pnTafelMalen() {
  const int n = sbAltN;
  const WeltFarben &f = WELT_F[pnWelt];
  sbDreh = 0;
  sbGlas(26, 32, 188, 42, 16, f.akzent, 0.62f);
  sbText(pnW().name, 120, 53, strlen(pnW().name) > 8 ? 11 : 15, f.oben, f.unten, f.schein);
  sbKnopf(44, 53, 8, { 0.1f, 0.9f, 0.25f});
  sbKnopf(196, 53, 8, { 0.95f, 0.12f, 0.12f });
  for (int s = -1; s <= 1; s += 2)
    for (int k = -1; k <= 1; k += 2) sbKapsel(120 + s * 79, 53, 120 + s * 74, 53 + k * 4, 1.1f, 1.1f, [](float, float, float, float) { return SB_WEISS; });
  sbStartTafel(pnRekord, f.akzent);
  sbDreh = PN_OBEN;
  sbAltN = n;
}
static bool pnUnterTafel(const SbLicht &l) {
  const int o = l.y + PN_OBEN, u = o + l.h;
  if (pnPhase == PN_ENDE) return u > 35 && o < 242;
  return o < 80 || u > 198 || (u > 88 && o < 192 && l.x < 172 && l.x + l.b > 68);
}

// ---- Rules
static void pnPhaseSetzen(uint8_t p) {
  pnPhase = p;
  pnSeit = millis();
  rennPhase = p == PN_SPIEL || p == PN_WEG ? 15 : p == PN_KIPPT ? 16 : 12;
  rennSeit = pnSeit;
  rennSchild = false;
  sbRingFarbe(WELT_F[pnWelt].ring);
}

static void pnDazu(float x, float y, uint32_t n, bool zeigen = true) {
  if (pnPhase != PN_SPIEL) return;
  const uint32_t vor = pnPunkte;
  pnPunkte = min((uint32_t)9999990, pnPunkte + n * pnFaktor);
  if (zeigen) sbPunkteZeigen(x, y, n * pnFaktor);
  const uint32_t GRENZE = 40000;                              // extra ball, at most two per game
  if (vor / GRENZE != pnPunkte / GRENZE && pnExtra < 2) {
    pnExtra++;
    pnBaelle();
    sbAnsage("EXTRA BALL!", 104, 1500, { 1, 1, 0.8f }, { 0.3f, 1, 0.5f }, { 0.05f, 0.7f, 0.2f }, 18);
    klang(KL_EXTRA);
  }
}

static void pnKugelInBahn(bool selbst) {
  for (auto &k : pnKugel) if (!k.da) {
    k = PnKugel();
    k.da = k.bahn = true;
    k.selbst = selbst;
    k.x = PN_BAHN_X; k.y = PN_BAHN_Y;
    k.bahnSeit = (uint32_t)pnUhr;
    for (int i = 0; i < 8; i++) { k.sx[i] = k.x; k.sy[i] = k.y; }
    return;
  }
}
static int pnImSpiel() { int n = 0; for (auto &k : pnKugel) n += k.da; return n; }

static void pnZieleNeu() { for (int i = 0; i < 4; i++) pnZielDa[i] = i < pnW().nZ; }
static void pnRettungAn() { pnRettungBis = (uint32_t)pnUhr + max(5000, 15000 - 2000 * pnStufe); }

static void pnZielTreffer(int i, float x, float y) {
  if (!pnZielDa[i]) { klang(KL_BANDE, 200, 230); return; }
  pnZielDa[i] = false;
  pnDazu(x, y, 500);
  klang(KL_ZIEL, 255, 256 + 32 * i);
  sbFunken(x, y, 8, 130, WELT_F[pnWelt].akzent);
  for (int k = 0; k < pnW().nZ; k++) if (pnZielDa[k]) return;
  pnStufe = min(pnStufe + 1, 20);                             // row complete: second ball, kickbacks on again
  pnZieleNeu();
  for (int k = 0; k < pnW().nZ; k++) pnBlink(pnTisch[pnWelt].ziel[k]);
  pnFang[0] = pnFang[1] = true;
  pnDazu(111, 150, 2500);
  rennPhase = 17; rennSeit = millis();
  klang(KL_REIHE);
  if (pnImSpiel() < PN_KUGELN) {
    pnNeueKugel = (uint32_t)pnUhr + 700;
    sbAnsage("MULTIBALL!", 104, 1500, { 1, 1, 1 }, WELT_F[pnWelt].akzent, WELT_F[pnWelt].schein);
  } else sbAnsage("SUPER!", 104, 1200, { 1, 1, 1 }, WELT_F[pnWelt].akzent, WELT_F[pnWelt].schein);
  pnRettungAn();
}

static void pnSpurTreffer(int i) {
  static const uint16_t KLANG_TON[3] = { 256, 287, 322 };
  const float x = PN_SPUR_X[i];
  if (pnBonusSpur == i) { pnDazu(x, PN_SPUR_Y + 16, 2000); klang(KL_REIHE); sbFunken(x, PN_SPUR_Y, 14, 150, { 1, 0.9f, 0.4f }); }
  else if (!pnSpur[i]) { pnDazu(x, PN_SPUR_Y + 16, 250); klang(KL_SPUR, 255, KLANG_TON[i]); }
  else { klang(KL_SPUR, 140, KLANG_TON[i]); pnBlink(pnTisch[pnWelt].spur[i]); }
  pnBonusSpur = -1;
  pnSpur[i] = true;
  if (!(pnSpur[0] && pnSpur[1] && pnSpur[2])) return;
  pnSpur[0] = pnSpur[1] = pnSpur[2] = false;
  if (pnFaktor < 5) pnFaktor++; else pnDazu(111, 70, 5000);
  char z[8];
  snprintf(z, sizeof(z), "TIMES %u", pnFaktor);
  sbAnsage(z, 104, 1300, { 1, 1, 0.85f }, { 1, 0.65f, 0.1f }, { 1, 0.3f, 0 }, 24);
  klang(KL_REIHE, 255, 288);
}

static void pnVerloren(PnKugel &k) {
  const float x = k.x;
  k.da = false;
  if (pnPhase == PN_SPIEL && pnUhr < pnRettungBis) {
    pnKugelInBahn(true);
    if (pnImSpiel() == 1) { sbAnsage("SAVED!", 104, 1200, { 1, 1, 1 }, { 0.25f, 0.85f, 1 }, { 0, 0.5f, 1 }); klang(KL_RETTUNG); }
    pnRettungBis = min(pnRettungBis, (uint32_t)pnUhr + 4000);
    return;
  }
  sbFunken(x, PN_BLENDE - 4, 10, 120, { 1, 0.35f, 0.2f });
  if (pnImSpiel()) return;
  if (pnPhase == PN_SPIEL) klang(KL_VERLOREN);
  if (pnPhase == PN_SPIEL || pnPhase == PN_KIPPT) { pnPhaseSetzen(PN_WEG); sbRingBlitz({ 1, 0.1f, 0 }); }
  pnNeueKugel = 0;
}

static void pnKugelNeu() {                                    // next ball
  pnKipp = 0;
  pnGewarnt = 0;
  pnSpann = 0;
  pnSpannt = false;
  pnBonusSpur = esp_random() % 3;
  pnFaktor = 1;
  pnFang[0] = pnFang[1] = true;
  pnRettungBis = 0;
  pnNeueKugel = 0;
  pnKugelInBahn(false);
  pnPhaseSetzen(PN_SPIEL);
  rennSchild = true;                                          // white blinks: launch
  pnBaelle();
}

static void pnStarten() {
  pnPunkte = 0;
  pnNr = 1;
  pnStufe = pnExtra = 0;
  pnUhr = 0;
  pnRest = 0;
  pnNeuRekord = false;
  pnTasteWarte = 0;
  for (auto &k : pnKugel) k.da = false;
  for (auto &k : sbFunke) k.rest = 0;
  for (auto &k : sbPunkte) k.seit = 0;
  for (auto &s : pnSpur) s = false;
  sbAnsageSeit = 0;
  pnZieleNeu();
  pnKugelNeu();
  pnAllesMalen();
  sbMessNeu();
  klang(KL_START);
  pnBild = millis();
}

static void pnWackeln(uint32_t jetzt) {
  if (jetzt - pnWackelSeit < 120) return;
  const bool schnell = jetzt - pnWackelSeit < 450;
  pnWackelSeit = jetzt;
  pnRichtung = -pnRichtung;
  pnKipp += schnell ? 1.35f : 1.0f;
  if (!pnGewarnt) pnKipp = min(pnKipp, PN_TILT - 0.1f);      // never without a warning
  for (auto &k : pnKugel) if (k.da && !k.bahn && !k.lochBis) {
    k.vy -= sbZuf(70, 110);
    k.vx += (k.x < 111 ? 1 : -1) * sbZuf(35, 75);
  }
  if (pnKipp >= PN_TILT) {
    pnPhaseSetzen(PN_KIPPT);
    pnFlHoch[0] = pnFlHoch[1] = false;
    pnRettungBis = 0;
    sbAnsage("TILT", 120, 3200, { 1, 0.85f, 0.75f }, { 1, 0.12f, 0.05f }, { 1, 0, 0 }, 44);
    klang(KL_TILT);
    return;
  }
  klang(KL_WACKEL);
  if (pnKipp >= PN_WARN) { pnGewarnt = 1; sbAnsage("CAREFUL!", 120, 1100, { 1, 1, 0.6f }, { 1, 0.7f, 0 }, { 1, 0.35f, 0 }, 24); klang(KL_WARNUNG); sbRingBlitz({ 1, 0.6f, 0 }); }
}

// ---- Physics
// bounce at normal n, e = elasticity; returns the impact
static float pnPrall(PnKugel &k, float nx, float ny, float tief, float e) {
  k.x += nx * tief; k.y += ny * tief;
  const float vn = k.vx * nx + k.vy * ny;
  if (vn >= 0) return 0;
  const float f = -vn < 25 ? 1 : 1 + e;
  k.vx -= f * vn * nx; k.vy -= f * vn * ny;
  return -vn;
}
static void pnStoss(PnKugel &k, float nx, float ny, float v) {   // kick away with at least speed v
  const float vn = k.vx * nx + k.vy * ny;
  if (vn < v) { k.vx += (v - vn) * nx; k.vy += (v - vn) * ny; }
}

// the harder the hit, the louder; rolling is silent
static void pnTon(uint8_t art, float wucht) {
  static uint32_t zuletzt = 0;
  const uint32_t jetzt = millis();
  if (wucht < 30 || jetzt - zuletzt < 45) return;
  zuletzt = jetzt;
  klang(art, (uint8_t)min(255, 80 + (int)(wucht * 0.75f)), 250 + esp_random() % 14);
}

static void pnFlipperSchritt(float dt) {
  for (int s = 0; s < 2; s++) {
    const float ziel = pnFlHoch[s] && pnPhase == PN_SPIEL ? PN_FL_OBEN : PN_FL_UNTEN, v = pnFlHoch[s] ? PN_FL_W : PN_FL_W * 0.6f, alt = pnFlW[s];
    pnFlW[s] = pnFlW[s] > ziel ? max(ziel, pnFlW[s] - v * dt) : min(ziel, pnFlW[s] + v * dt);
    pnFlV[s] = (pnFlW[s] - alt) / dt;
  }
}

static void pnKugelSchritt(PnKugel &k, float dt) {
  const PnWelt &w = pnW();
  PnTisch &T = pnTisch[pnWelt];
  if (k.lochBis) {
    if (pnUhr < k.lochBis) return;
    k.lochBis = 0;
    k.lochFrei = (uint32_t)pnUhr + 1500;
    k.vx = w.loch[2] ? w.loch[2] + sbZuf(-25, 25) : (esp_random() & 1 ? 1 : -1) * sbZuf(50, 120);
    k.vy = w.loch[3] + sbZuf(-30, 30);
    klang(KL_AUSWURF);
    sbFunken(k.x, k.y, 14, 190, WELT_F[pnWelt].akzent, 0.6f, 3.2f);
  }
  k.vy += PN_G * (1 + 0.05f * min((int)pnStufe, 8)) * dt;
  k.vx *= 1 - 0.10f * dt; k.vy *= 1 - 0.10f * dt;
  const float v2 = k.vx * k.vx + k.vy * k.vy;
  if (v2 > PN_VMAX * PN_VMAX) { const float f = PN_VMAX / sqrtf(v2); k.vx *= f; k.vy *= f; }
  k.x += k.vx * dt; k.y += k.vy * dt;

  if (k.bahn) {                                               // launch lane
    if (k.y > PN_BAHN_Y + pnSpann * 13) { k.y = PN_BAHN_Y + pnSpann * 13; if (k.vy > 0) k.vy = 0; }
    if (k.y < 74 || k.x < 212) { k.bahn = false; rennSchild = false; if (!k.selbst || pnUhr >= pnRettungBis) pnRettungAn(); }
  } else if (k.x > 218 && k.y > 90) { k.bahn = true; k.selbst = true; k.bahnSeit = (uint32_t)pnUhr; }   // fell back
  for (int i = 0; i < PN_TEILE; i++) {
    const PnTeil &t = PN_TEIL[i];
    const float R = PN_KUGEL_R + t.r;
    if (t.art != PT_BOGEN && (k.x < min(t.x, t.x2) - R || k.x > max(t.x, t.x2) + R || k.y < min(t.y, t.y2) - R || k.y > max(t.y, t.y2) + R)) continue;
    float nx, ny;
    const float d = pnAbstand(t, k.x, k.y, nx, ny);
    if (d >= R) continue;
    const float wucht = pnPrall(k, nx, ny, R - d, t.art == PT_BOGEN ? 0.15f : 0.42f);
    if (t.art == PT_SCHLEUDER && wucht > 40 && pnPhase == PN_SPIEL && (nx > 0) == (t.x < 111)) {
      const int s = t.x > 111;
      pnStoss(k, nx, ny, 250);
      pnSchl[s] = 1;
      pnBlink(T.schleuder[s]);
      pnDazu(k.x, k.y, 50, false);
      klang(KL_SCHLEUDER);
      sbFunken(k.x, k.y, 5, 110, WELT_F[pnWelt].akzent);
      sbRingBlitz(WELT_F[pnWelt].akzent);
    } else pnTon(KL_BANDE, wucht);
  }
  {                                                           // flap: open from below
    const float ux = PN_TOR[2] - PN_TOR[0], uy = PN_TOR[3] - PN_TOR[1], l = 21.26f, nx = uy / l, ny = -ux / l;
    const float s = (k.x - PN_TOR[0]) * nx + (k.y - PN_TOR[1]) * ny;
    if (k.x > 210 && s > -3 && s < PN_KUGEL_R + 1) {
      if (k.vx * nx + k.vy * ny < 0 && !k.bahn) pnPrall(k, nx, ny, PN_KUGEL_R + 1 - s, 0.3f);
      else if (k.bahn) pnKlappe = 1;
    }
  }
  for (int i = 0; i < w.nB; i++) {                            // bumpers
    const float dx = k.x - w.bumper[i][0], dy = k.y - w.bumper[i][1], R = w.bumper[i][2] + 2 + PN_KUGEL_R, q = dx * dx + dy * dy;
    if (q >= R * R) continue;
    const float d = sqrtf(q) + 1e-4f, nx = dx / d, ny = dy / d;
    pnPrall(k, nx, ny, R - d, 0.6f);
    if (pnPhase != PN_SPIEL) continue;
    pnStoss(k, nx, ny, 255);
    pnBlink(T.bumper[i]);
    pnDazu(k.x, k.y - 6, 100);
    klang(KL_KNOPF, 255, 240 + 24 * i + esp_random() % 12);
    const SbF l = weltKnopfLicht(pnWelt, i);
    sbFunken(k.x - nx * 4, k.y - ny * 4, 7, 150, l);
    sbRingBlitz(l);
  }
  for (int i = 0; i < w.nS; i++) {
    const float dx = k.x - w.stift[i][0], dy = k.y - w.stift[i][1], R = w.stift[i][2] + PN_KUGEL_R, q = dx * dx + dy * dy;
    if (q >= R * R) continue;
    const float d = sqrtf(q) + 1e-4f;
    if (pnPrall(k, dx / d, dy / d, R - d, 0.65f) > 60) { klang(KL_BANDE, 220, 300); pnDazu(k.x, k.y, 10, false); }
  }
  for (int i = 0; i < w.nZ; i++) {
    const PnTeil t = { PT_WAND, (float)w.ziel[i][0], w.ziel[i][1] - 5.0f, (float)w.ziel[i][0], w.ziel[i][1] + 5.0f, 3.4f };
    float nx, ny;
    const float d = pnAbstand(t, k.x, k.y, nx, ny);
    if (d < PN_KUGEL_R + t.r && pnPrall(k, nx, ny, PN_KUGEL_R + t.r - d, 0.5f) > 30) pnZielTreffer(i, k.x, k.y);
  }
  if (w.fisch[3]) {
    const float dx = k.x - pnFischX, dy = (k.y - w.fisch[0]) * 1.25f, R = w.fisch[3] + PN_KUGEL_R + 1, q = dx * dx + dy * dy;
    if (q < R * R) {
      const float d = sqrtf(q) + 1e-4f;
      pnPrall(k, dx / d, dy / d, R - d, 0.6f);
      pnStoss(k, dx / d, dy / d, 170);
      if (pnFischHell < 0.5f) { pnDazu(k.x, k.y - 8, 750); klang(KL_FISCH); sbFunken(pnFischX, w.fisch[0], 9, 120, { 0.6f, 0.95f, 1 }); sbRingBlitz({ 1, 0.6f, 0 }); }
      pnFischHell = 1;
    }
  }
  for (int s = 0; s < 2; s++) {                               // flippers
    const float px = s ? PN_FL_X1 : PN_FL_X0, c = cosf(pnFlW[s]) * (s ? -1 : 1), n = sinf(pnFlW[s]);
    if (k.y < PN_FL_Y - 30 || k.y > PN_FL_Y + 30) break;
    const float rx = k.x - px, ry = k.y - PN_FL_Y, t = constrain(rx * c + ry * n, 0.0f, PN_FL_L), r = PN_FL_A + (PN_FL_B - PN_FL_A) * t / PN_FL_L + PN_KUGEL_R;
    const float qx = rx - c * t, qy = ry - n * t, d = sqrtf(qx * qx + qy * qy) + 1e-4f;
    if (d >= r) continue;
    const float nx = qx / d, ny = qy / d, hx = c * t + nx * (r - PN_KUGEL_R), hy = n * t + ny * (r - PN_KUGEL_R);
    const float fx = pnFlV[s] * (s ? hy : -hy), fy = pnFlV[s] * (s ? -hx : hx);     // speed of the flipper at this point
    k.vx -= fx; k.vy -= fy;
    pnTon(KL_SCHLAG, pnPrall(k, nx, ny, r - d, pnFlV[s] < 0 ? 0.12f : 0.30f));
    k.vx += fx; k.vy += fy;
  }
  if (k.bahn) return;
  // fields: lanes, hole, kickbacks, drain
  if (k.y > 34 && k.y < 58 && k.x > 70 && k.x < 152)
    for (int i = 0; i < 3; i++) if (fabsf(k.x - PN_SPUR_X[i]) < 9 && (k.y - PN_SPUR_Y) * (k.y - k.vy * dt - PN_SPUR_Y) <= 0 && pnPhase == PN_SPIEL) pnSpurTreffer(i);
  const float lx = w.loch[0] - k.x, ly = w.loch[1] - k.y, lq = lx * lx + ly * ly;
  if (lq < 121 && pnUhr >= k.lochFrei && pnPhase == PN_SPIEL) {
    k.vx += lx * 60 * dt; k.vy += ly * 60 * dt;
    if (lq < 30) {
      k.x = w.loch[0]; k.y = w.loch[1]; k.vx = k.vy = 0;
      k.lochBis = (uint32_t)pnUhr + 1000;
      pnDazu(k.x, k.y - 8, 1000);
      klang(KL_LOCH);
      rennPhase = 17; rennSeit = millis();
      return;
    }
  }
  if (k.y > 222 && k.y < 240 && pnPhase == PN_SPIEL) {
    const int s = k.x < 24 ? 0 : k.x > 198 ? 1 : -1;
    if (s >= 0 && pnFang[s]) {
      pnFang[s] = false;
      k.vx = 0; k.vy = -390; k.x = s ? 206.5f : 15.5f;
      pnDazu(k.x, k.y - 20, 100);
      klang(KL_AUSWURF);
      sbFunken(k.x, k.y, 14, 160, { 0.4f, 1, 0.5f });
    }
  }
  if (k.y > PN_BLENDE + 8) { pnVerloren(k); return; }
  if (!(k.x > -20 && k.x < 260 && k.y > -20)) { k.x = 111; k.y = 70; k.vx = k.vy = 0; }      // must never happen
}

// stuck ball: nudge softly, then hard, then back to the lane
static void pnFest(PnKugel &k) {
  const float dx = k.x - k.rx, dy = k.y - k.ry;
  const bool aufFlipper = k.y > 190 && k.x > 50 && k.x < 172 && (pnFlHoch[0] || pnFlHoch[1]);
  if (dx * dx + dy * dy > 64 || k.bahn || k.lochBis || aufFlipper) {
    if (dx * dx + dy * dy > 64 && pnUhr - k.ruhSeit > 200) k.stupser = 0;
    k.rx = k.x; k.ry = k.y; k.ruhSeit = (uint32_t)pnUhr;
    return;
  }
  if (pnUhr - k.ruhSeit < 1600) return;
  k.ruhSeit = (uint32_t)pnUhr;
  if (++k.stupser > 4) { k.da = false; pnKugelInBahn(true); return; }
  k.vx += (k.x < 111 ? 1 : -1) * sbZuf(20, 60) * k.stupser;
  k.vy -= sbZuf(60, 110) * k.stupser;
}

static void pnSchritt(float dt) {
  pnUhr += dt * 1000;
  pnFlipperSchritt(dt);
  const int16_t *f = pnW().fisch;
  if (f[3]) {
    pnFischX += pnFischV * 26 * dt;
    if (pnFischX > f[2]) { pnFischX = f[2]; pnFischV = -1; }
    if (pnFischX < f[1]) { pnFischX = f[1]; pnFischV = 1; }
  }
  for (auto &k : pnKugel) if (k.da) pnKugelSchritt(k, dt);
  for (int i = 0; i < PN_KUGELN; i++)                         // balls hit each other
    for (int j = i + 1; j < PN_KUGELN; j++) {
      PnKugel &a = pnKugel[i], &b = pnKugel[j];
      if (!a.da || !b.da || a.lochBis || b.lochBis || a.bahn || b.bahn) continue;
      const float dx = b.x - a.x, dy = b.y - a.y, q = dx * dx + dy * dy;
      if (q >= 4 * PN_KUGEL_R * PN_KUGEL_R || q < 1e-4f) continue;
      const float d = sqrtf(q), nx = dx / d, ny = dy / d, t = (2 * PN_KUGEL_R - d) / 2, v = (b.vx - a.vx) * nx + (b.vy - a.vy) * ny;
      a.x -= nx * t; a.y -= ny * t; b.x += nx * t; b.y += ny * t;
      if (v < 0) { a.vx += v * nx * 0.95f; a.vy += v * ny * 0.95f; b.vx -= v * nx * 0.95f; b.vy -= v * ny * 0.95f; }
    }
}

static void pnAbschuss(PnKugel &k, float kraft) {
  k.vy = -(352 + 88 * kraft);
  k.vx = 0;
  k.y = PN_BAHN_Y - 1;
  klang(KL_ABSCHUSS);
  sbFunken(k.x, PN_BAHN_Y + 6, 8, 90, { 1, 0.9f, 0.6f });
}
static PnKugel *pnWartet() { for (auto &k : pnKugel) if (k.da && k.bahn && !k.selbst && k.y > PN_BAHN_Y - 3) return &k; return nullptr; }

// ---- Flow

static void pnTafel() {                                       // back to the world selection
  pnPhaseSetzen(PN_TAFEL);
  tft.lupeAus();
  for (auto &k : pnKugel) k.da = false;
  for (auto &k : sbFunke) k.rest = 0;
  for (auto &k : sbPunkte) k.seit = 0;
  sbAnsageSeit = 0;
  pnFlHoch[0] = pnFlHoch[1] = pnSpannt = false;
  pnFlW[0] = pnFlW[1] = PN_FL_UNTEN;
  pnPunkte = 0;
  pnTasteWarte = 0;
  pnFischX = pnW().fisch[1];
  pnAllesMalen();
  pnTafelMalen();
  pnBild = millis();
}

static void zeigePinball() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  const bool wecken = anzeige == ANZ_AUS;
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  pnRekord = nvs.isKey("pinbest") ? nvs.getUInt("pinbest", 0) : 0;
  if (!pnBauen(pnWelt)) { blitz(BLITZ_FEHLER); zeigePlayer(); return; }
  pnFigurenBauen();
  anzeige = ANZ_PINBALL;
  aktivSeit = millis();
  rennPolizei = 0;
  pnTafel();
  sbSpielStart();
  if (wecken) blkBlende(BLK_HELL);
}

static void pnBlaettern(int d) {                              // other world slides in
  const int neu = (pnWelt + d + WELTEN) % WELTEN;
  if (!pnBauen(neu)) return;
  pnWelt = neu;
  klang(KL_BLAETTERN);
  for (int i = 0; i < pnTisch[neu].t.n; i++) { pnTisch[neu].t.licht[i].gemalt = 0; pnTisch[neu].t.licht[i].ist = 0; }
  pnPhaseSetzen(PN_TAFEL);
  pnFischX = pnW().fisch[1];
  sbBildMerken();
  pnAllesMalen();
  pnTafelMalen();
  sbSchieben(d);
  pnBild = millis();
}

static void pinballTaste(uint8_t neu) {
  const uint32_t jetzt = millis();
  if (pnPhase == PN_TAFEL) {
    if (neu & T_WEISS) { pnStarten(); return; }
    const uint8_t beide = T_GRUEN | T_ROT;
    if (!(neu & beide)) return;
    if ((neu & beide) == beide || (tastenJetzt & beide) == beide || (pnTasteWarte && jetzt - pnTasteSeit < PN_WARTE_MS)) { pnStarten(); return; }   // both: go
    pnTasteWarte = neu & T_GRUEN ? -1 : 1;                     // wait for a second button before changing the world
    pnTasteSeit = jetzt;
    return;
  }
  if (pnPhase == PN_ENDE) { if (jetzt - pnSeit > 700) { pnTafel(); if (neu & T_WEISS) pnStarten(); } return; }      // white: play again
  if (pnPhase != PN_SPIEL) return;
  if (neu & T_WEISS) { if (pnWartet()) pnSpannt = true; else pnWackeln(jetzt); }
  else if (neu && sbBeide(neu | tastenJetzt) && pnWartet()) pnSpannt = true;
  if ((neu & T_GRUEN) || (neu & T_ROT)) klang(KL_FLIPPER, 200, neu & T_ROT ? 268 : 256);
}
static void pinballGeste(uint8_t art, int x, int y) {
  if (pnPhase == PN_TAFEL) {
    if (art == G_LINKS || art == G_RECHTS) { pnBlaettern(art == G_LINKS ? 1 : -1); return; }
    if (art != G_TIPP) return;
    if (y < 80) { pnBlaettern(x < 120 ? -1 : 1); return; }
    pnStarten();
    return;
  }
  if (pnPhase == PN_ENDE) { if (millis() - pnSeit > 700) { pnTafel(); pnStarten(); } return; }
  if (pnPhase == PN_SPIEL && art == G_TIPP) { PnKugel *k = pnWartet(); if (k && !pnSpannt) { pnAbschuss(*k, 0.8f); } }    // a tap also launches
}

static void pnSteuern(uint32_t jetzt, float dt) {
  const bool finger = tpUnten && pnPhase == PN_SPIEL;
  const uint8_t t = tastenJetzt;
  const bool l = (t & T_GRUEN) || (finger && tpX < MITTE_X), r = (t & T_ROT) || (finger && tpX >= MITTE_X);
  if (finger && ((l && !pnFlHoch[0]) || (r && !pnFlHoch[1])) && !(t & (T_GRUEN | T_ROT))) klang(KL_FLIPPER, 200);
  pnFlHoch[0] = l && pnPhase == PN_SPIEL;
  pnFlHoch[1] = r && pnPhase == PN_SPIEL;
  if (pnSpannt) {
    PnKugel *k = pnWartet();
    if (!k) pnSpannt = false;
    else if ((t & T_WEISS) || sbBeide(t)) { pnWeissAb += (uint32_t)(dt * 1000); const float p = (pnWeissAb % 1800) / 900.0f; pnSpann = p < 1 ? p : 2 - p; }
    else { pnSpannt = false; pnAbschuss(*k, pnWeissAb < 180 ? 0.75f : pnSpann); pnSpann = 0; }
  } else pnWeissAb = 0;
  for (auto &k : pnKugel) if (k.da && k.bahn && k.selbst && k.y > PN_BAHN_Y - 2 && pnUhr - k.bahnSeit > 500) { pnAbschuss(k, sbZuf(0.5f, 1)); k.bahnSeit = (uint32_t)pnUhr; }
  if (pnNeueKugel && pnUhr >= pnNeueKugel) { pnNeueKugel = 0; pnKugelInBahn(true); }
  pnKipp = max(0.0f, pnKipp - PN_KIPP_WEG * dt);
  if (pnKipp < 1) pnGewarnt = 0;
  (void)jetzt;
}

static void pnWeiter(uint32_t jetzt) {                        // ball lost: next or game over
  if (jetzt - pnSeit < 1300) return;
  if (pnNr < 3 + pnExtra) {
    pnNr++;
    pnKugelNeu();
    char z[10];
    snprintf(z, sizeof(z), pnNr < 3 + pnExtra ? "BALL %u" : "LAST BALL", pnNr);
    sbAnsage(z, 104, 1300, { 1, 1, 1 }, WELT_F[pnWelt].akzent, WELT_F[pnWelt].schein, 18);
    return;
  }
  logbuch.printf("Pinball %s: %u points, level %u\n", pnW().name, (unsigned)pnPunkte, pnStufe);
  pnNeuRekord = pnPunkte > pnRekord;
  if (pnNeuRekord) { pnRekord = pnPunkte; nvs.putUInt("pinbest", pnRekord); }
  pnPhaseSetzen(PN_ENDE);
  aktivSeit = jetzt;
  sbAnsageSeit = 0;
  tft.lupeAus();
  sbZurueck();
  sbDreh = 0;
  sbEndeTafel(pnPunkte, pnRekord, pnNeuRekord, WELT_F[pnWelt].akzent);
  sbDreh = PN_OBEN;
  klang(pnNeuRekord ? KL_REKORD : KL_ENDE);
}

static void pinballUpdate() {
  const uint32_t jetzt = millis();
  if (anzeige == ANZ_PINBALL || anzeige == ANZ_BREAKOUT || anzeige == ANZ_FAHRRAD || anzeige == ANZ_BMX || anzeige == ANZ_COCKPIT || anzeige == ANZ_MONSTER) klangLaden(); else klangAn = false;
  if (anzeige != ANZ_PINBALL || jetzt - pnBild < PN_BILD_MS) return;
  const float dt = min(0.05f, (jetzt - pnBild) / 1000.0f);
  if (pnPhase == PN_TAFEL && pnTasteWarte && jetzt - pnTasteSeit >= PN_WARTE_MS) { const int d = pnTasteWarte; pnTasteWarte = 0; pnBlaettern(d); return; }
  pnBild = jetzt;
  if (pnPhase == PN_TAFEL || pnPhase == PN_ENDE) {
    if (pnPhase == PN_TAFEL && jetzt - pnSeit > 700 && !pnTasteWarte)
      for (int d = 1; d < WELTEN; d++) { const int w = (pnWelt + (d == 2 ? WELTEN - 1 : d == 3 ? 2 : 1)) % WELTEN; if (!pnTisch[w].da) { pnBauen(w); pnBild = millis(); break; } }
    pnLauflicht(jetzt, dt);
    return;
  }
  uint32_t t0 = micros();
  pnSteuern(jetzt, dt);
  for (pnRest += dt; pnRest >= 0.001f; pnRest -= 0.001f) pnSchritt(0.001f);
  for (auto &k : pnKugel) if (k.da) {
    for (int i = 7; i > 0; i--) { k.sx[i] = k.sx[i - 1]; k.sy[i] = k.sy[i - 1]; }
    k.sx[0] = k.x; k.sy[0] = k.y;
    pnFest(k);
  }
  if (pnPhase == PN_KIPPT && jetzt - pnSeit > 4500) for (auto &k : pnKugel) if (k.da) pnVerloren(k);
  for (auto &s : pnSchl) s = max(0.0f, s - dt * 3.5f);
  pnKlappe = max(0.0f, pnKlappe - dt * 5);
  pnFischHell = max(0.0f, pnFischHell - dt * 2.5f);
  sbFunkenWeiter(dt);
  if (rennPhase == 17 && jetzt - rennSeit > 900) { rennPhase = 15; rennSeit = jetzt; }
  sbZurueck();
  pnLampenWeiter(dt, jetzt);
  pnBewegtesMalen(jetzt);
  const uint32_t w = jetzt - pnWackelSeit;                    // table shakes
  if (w < 260 || (pnPhase == PN_KIPPT && jetzt - pnSeit < 600)) {
    const float a = 7 * (1 - min(w, (uint32_t)260) / 300.0f), s = sinf(w * 0.055f) * pnRichtung;
    tft.lupe(1.07f, (int)(LCD_B / 2 + a * s), (int)(LCD_H / 2 + a * 0.5f * cosf(w * 0.07f)), 0, LCD_H - 1);
  } else tft.lupeAus();
  sbMessen("Pinball", micros() - t0);
  if (pnPhase == PN_WEG) pnWeiter(jetzt);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
