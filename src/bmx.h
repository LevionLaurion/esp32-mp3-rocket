// BMX: dirt track with hills, long jumps and tricks, from the side or through the rider's eyes
//   panel   the one of the bike course (fahrrad.h): the red start button, white changes the view
//   ground  green = pop (pressed on a ramp it fires at the lip)
//           red = pump: sticks to the ground, faster downhill, slower uphill
//           white = turbo when the bar is full, else bell
//   air     green = lean back, red = lean forward, white = hold a trick, let go before landing
//           finger: left = green, right = red, top = white
// Three hearts, best score in NVS "bmxbest", view in "bmxsicht". No landscape, all the paint goes into the track.
// The track is one height profile (bxH, a sample every 2 px), built piece by piece in bxStueck().
// bxFahren() is all the physics, bxSeite() and bxEgo() only paint it. Web: /api/cmd?do=demo&n=1 lets it ride alone.

#pragma once
#include "fahrrad.h"                   // strokes, tyres, coins, heart, digits
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define BX_OBEN   44                   // score area above
#define BX_LINIE  212                  // side view: the camera height lies on this row
#define BX_ICH    62                   // side view: screen position of the bike
#define BX_GROSS  1.1f                 // size of bike and rider
#define BX_D      (13 * BX_GROSS)      // half wheelbase
#define BX_SP     (13 * BX_GROSS)      // center of mass above the wheels, flips turn around it
#define BX_N      1024                 // samples kept, 2048 px of track
#define BX_G      600.0f               // gravity in the air
#define BX_GS     260.0f               // ... and along the slope on the ground
#define BX_HOP    185.0f
#define BX_HAFT   2.0f                 // the bike only leaves the ground where it falls away this many times faster than gravity
#define BX_OM     10.5f                // lean, rad/s: a flip in 0.6 s
#define BX_GLATT  0.22f                // bike to slope for a smooth landing, rad
#define BX_SCHIEF 1.0f                 // ... and for a crash
#define BX_DINGE  96
#define BX_BILD_MS 15
#define BX_TURBO_S 3.0f
#define BX_F      200.0f               // rider view: focal length
#define BX_EY     150                  // ... row of the horizon when looking level
#define BX_BREIT  46.0f                // ... half width of the track

enum BxPhase : uint8_t { BX_FAHRT = 1, BX_STURZ, BX_ZIEL, BX_ENDE };
enum BxTyp : uint8_t { BT_ERDE, BT_WASSER, BT_HOLZ };
enum BxArt : uint8_t { BD_LEER, BD_MUENZE, BD_HERZ, BD_FAHNE, BD_BOGEN };
struct BxDing { uint8_t art; float x, y; };
enum { BM_AB = 1, BM_POP = 2, BM_LAND = 4, BM_WASSER = 8, BM_STURZ = 16 };       // reported by bxFahren()

struct BxRad {
  float x, y, v, w;                    // point between the wheels, speed along the ground, tilt (nose up > 0)
  float om, vx, vy, cx, cy;            // air: turning, flight, center of mass
  float vyB, luft, dreh, puffer, duck, pose, trickS, schutz, turbo, abX, dw, landA, fall, ruhe;
  bool  boden, gehopst;
  int8_t salti;
};
static BxRad    bxRad;
static BxDing   bxDing[BX_DINGE];
static float   *bxH = nullptr, *bxU = nullptr;                // surface, ground below a wooden deck
static uint8_t *bxT = nullptr;
static uint16_t *bxErde = nullptr;                            // soil, 128 wide, 96 deep
static uint16_t *bxHudGrund = nullptr;                        // score area with empty bars
static int      bxI = 0;                                      // next sample
static float    bxNiv = 0;                                    // height there
static uint8_t  bxPhase = BX_ENDE, bxHerzen = 3, bxWelt = 255, bxFach = 1, bxLetzter = 255, bxSicht = 0, bxTrickNr = 0, bxNeu = 0, bxLeiter = 0;
static uint16_t bxEtappe = 1;
static uint32_t bxPunkte = 0, bxRekord = 0, bxSeit = 0, bxBildSeit = 0;
static float    bxUhr = 0, bxRest = 0, bxZielX = 0, bxEnergie = 0, bxFachBis = 0, bxTritt = 0, bxRollt = 0, bxKamX = 0, bxKamY = 0, bxMeter = 0, bxWackel = 0, bxBlick = 0, bxKick = 0, bxMuenzBis = 0, bxPumpBis = 0;
static bool     bxNeuRekord = false, bxHud = true, bxFingerL = false, bxAuto = false, bxBogenDa = false, bxFlach = false, bxNass = false;
static SbF      bxRampe[256];                                 // sky from zenith (0) to horizon (127), below it haze
static uint16_t bxLuft[4][LCD_H];                             // sky per row, four columns of dither

struct BxWelt { SbF oben, unten, erde, tief, kante, gras, akzent, ring; };
static const BxWelt BX_WELT[4] = {
  { sbHex(0x2F8FF0), sbHex(0xD6F1FF), sbHex(0xB07A44), sbHex(0x5A3A22), sbHex(0xE8BC78), sbHex(0x6DB84A), sbHex(0xFFD23C), sbHex(0x30A0FF) },     // dirt park
  { sbHex(0x1496D8), sbHex(0xFFE8C0), sbHex(0xC8643C), sbHex(0x6A2C1C), sbHex(0xF4A868), sbHex(0xDCB070), sbHex(0xFF7A5A), sbHex(0xFF8020) },     // red rock
  { sbHex(0x5A2E8C), sbHex(0xFFB060), sbHex(0x7A5234), sbHex(0x3A2418), sbHex(0xB89058), sbHex(0x4A6A30), sbHex(0xFFB03C), sbHex(0xFF6010) },     // forest at dusk
  { sbHex(0x080A2C), sbHex(0x4A2A78), sbHex(0x4A4466), sbHex(0x1E1C34), sbHex(0x37E2FF), sbHex(0x262A4E), sbHex(0xFF4FC0), sbHex(0x8020FF) } };   // night, neon edge

// ---- Track
static inline float bxHoehe(float x) {
  const float q = x * 0.5f;
  const int i = (int)floorf(q);
  if (i >= bxI - 1) return bxH[(bxI - 1) & (BX_N - 1)];
  const float a = bxH[i & (BX_N - 1)];
  return a + (bxH[(i + 1) & (BX_N - 1)] - a) * (q - i);
}
static inline uint8_t bxTyp(float x) { const int i = (int)floorf(x * 0.5f + 0.5f); return i >= bxI ? (uint8_t)BT_ERDE : bxT[i & (BX_N - 1)]; }
// ground under the bike: height of the point between the wheels and the slope. A wheel over an edge does not count.
static float bxGrund(float x, float &a) {
  const float m = bxHoehe(x);
  float v = bxHoehe(x + BX_D), n = bxHoehe(x - BX_D);
  if (v < m - 10) v = 2 * m - n; else if (n < m - 10) n = 2 * m - v;
  a = atan2f(v - n, 2 * BX_D);
  return (v + n) / 2;
}
static inline float bxRund(float a) { while (a > 3.14159f) a -= 6.28318f; while (a < -3.14159f) a += 6.28318f; return a; }

static float bxX() { return bxI * 2.0f; }
static void bxSetz(float h, uint8_t t = BT_ERDE, float u = 0) { const int k = bxI++ & (BX_N - 1); bxH[k] = h; bxT[k] = t; bxU[k] = u; }
static void bxDazu(uint8_t art, float x, float y) { for (auto &d : bxDing) if (d.art == BD_LEER) { d = { art, x, y }; return; } }
// form: 0 straight, 1 S curve, 2 kicker, steeper towards the lip. Wood stands on the ground u, which dips by uTief.
static void bxZug(float l, float dh, int form = 0, uint8_t t = BT_ERDE, float u = 0, float uTief = 0) {
  const int n = max(1, (int)(l / 2 + 0.5f));
  for (int k = 1; k <= n; k++) {
    const float q = (float)k / n, f = form == 1 ? q * q * (3 - 2 * q) : form == 2 ? powf(q, 1.6f) : q, s = sinf(3.14159f * q);
    bxSetz(bxNiv + dh * f, t, u - uTief * s * s);
  }
  bxNiv += dh;
}
static void bxHuegel(float l, float h) {
  const int n = (int)(l / 2 + 0.5f);
  for (int k = 1; k <= n; k++) { const float s = sinf(3.14159f * k / n); bxSetz(bxNiv + h * s * s); }
}
static void bxKicker(float dh, float lippe, uint8_t t = BT_ERDE) {          // lippe = slope at the lip, a flag marks it
  bxZug(1.6f * dh / lippe, dh, 2, t, bxNiv);
  bxDazu(BD_FAHNE, bxX(), bxNiv);
}
static void bxLoch(float l, float tief) { for (int k = (int)(l / 2 + 0.5f); k > 0; k--) bxSetz(bxNiv - tief, BT_WASSER); }
static void bxMuenzFlug(float x, float y, float vx, float vy, int n, float t0, float t1) {       // coins along a flight
  for (int i = 0; i < n; i++) { const float t = t0 + (t1 - t0) * i / max(1, n - 1); bxDazu(BD_MUENZE, x + vx * t, y + vy * t - BX_G / 2 * t * t + 18); }
}
static void bxMuenzReihe(float x, int n, float ab, float hoch) { for (int i = 0; i < n; i++) bxDazu(BD_MUENZE, x + i * ab, bxHoehe(x + i * ab) + hoch); }

static float bxTempo() { return min(230.0f, 165 + 9.0f * (bxEtappe - 1)); }

// next piece of track at the end
static void bxStueck() {
  static const uint8_t AB[] = { 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 1 };          // from which stage on
  const int N = sizeof(AB);
  uint8_t k;
  do k = esp_random() % N; while (AB[k] > bxEtappe || k == bxLetzter);
  if (bxNiv > 70) k = 6; else if (bxNiv < -60) k = 7;                       // keep the level
  bxLetzter = k;
  const float v = bxTempo(), vl = 0.95f * v, x0 = bxX();
  auto flug = [&](float lippe, float &vx, float &vy) { const float a = atanf(lippe); vx = vl * cosf(a); vy = vl * sinf(a) + BX_HOP; };
  float vx, vy;
  flug(0.62f, vx, vy);
  const float R = vx * 2 * vy / BX_G;                                       // how far a pop carries
  switch (k) {
    case 0: {                                                 // rollers: pump them
      const int n = 3 + esp_random() % 2;
      for (int i = 0; i < n; i++) bxHuegel(86, 17);
      for (int i = 0; i < n; i++) bxMuenzReihe(x0 + 86 * i + 62, 2, 14, 16);
      break; }
    case 1:                                                   // tabletop: short jumps land on the table
      bxKicker(34, 0.62f); bxMuenzFlug(bxX(), bxNiv, vx, vy, 7, 0.12f, 1.05f);
      bxZug(0.45f * R, 0); bxZug(1.15f * R, -34, 1);
      break;
    case 2: {                                                 // double: over the water
      bxKicker(28, 0.62f); bxMuenzFlug(bxX(), bxNiv, vx, vy, 7, 0.12f, 1.05f);
      bxNiv -= 6; bxLoch(0.42f * R, 34); bxZug(8, 0); bxZug(1.1f * R, -22, 1);
      break; }
    case 3: bxKicker(34, 0.75f); bxMuenzReihe(bxX() + 30, 3, 22, 30); bxZug(90, -34, 1); break;          // spine
    case 4: for (int i = 0; i < 2; i++) bxHuegel(140, 24); bxMuenzReihe(x0 + 50, 4, 60, 18); break;      // long waves
    case 5: bxZug(150, 46, 1); bxZug(24, 0); bxZug(140, -46, 1); bxMuenzReihe(x0 + 194, 5, 26, 18); break;       // hill
    case 6:                                                   // drop
      bxZug(30, 0); bxDazu(BD_FAHNE, bxX(), bxNiv); bxMuenzFlug(bxX(), bxNiv, v, 0, 5, 0.15f, 0.7f);
      bxNiv -= 44; bxZug(130, -30, 1);
      break;
    case 7:                                                   // step up
      bxKicker(26, 0.66f); flug(0.66f, vx, vy); bxMuenzFlug(bxX(), bxNiv, vx, vy, 5, 0.12f, 0.55f);
      bxNiv += 24; bxZug(90, 0);
      break;
    case 8: {                                                 // long jump: down the hill, wooden kicker, wide water
      bxZug(120, -36, 1); bxZug(40, 0); bxKicker(32, 0.66f, BT_HOLZ);
      flug(0.66f, vx, vy); vx *= 1.1f;
      bxMuenzFlug(bxX(), bxNiv, vx, vy, 9, 0.12f, 1.15f);
      bxNiv -= 10; bxLoch(0.7f * R, 30); bxZug(10, 0); bxZug(1.1f * R, -22, 1);
      break; }
    case 9:                                                   // rhythm: three small spines
      for (int i = 0; i < 3; i++) { bxKicker(22, 0.6f); bxMuenzReihe(bxX() + 26, 1, 0, 30); bxZug(74, -22, 1); bxZug(16, 0); }
      break;
    case 10: bxZug(140, 0, 0, BT_HOLZ, bxNiv, 34); bxMuenzReihe(x0 + 22, 5, 24, 16); break;              // bridge over a dip
  }
  bxZug(v * (0.35f + 0.3f * (esp_random() % 100) / 100.0f), 0);
  if (esp_random() % 9 == 0 && bxHerzen < 3) bxDazu(BD_HERZ, bxX() - 30, bxNiv + 24);
}
static void bxPlan() {
  for (auto &d : bxDing) if (d.art != BD_LEER && d.x < bxRad.x - 330) d.art = BD_LEER;
  while (bxX() < bxRad.x + 760) {
    if (bxX() < bxZielX - 260) { bxStueck(); continue; }
    if (!bxFlach) { bxFlach = true; bxZielX = max(bxZielX, bxX() + 160); }                // never in the middle of a piece
    bxZug(200, 0);                                            // flat to the finish and behind it
    if (!bxBogenDa && bxX() > bxZielX + 40) { bxBogenDa = true; bxDazu(BD_BOGEN, bxZielX, bxHoehe(bxZielX)); }
  }
}

// ---- Physics
// one step; taste: 1 green (new), 2 green held, 4 red held, 8 white held
static int bxFahren(BxRad &r, uint8_t taste, float tempo, float dt) {
  int m = 0;
  r.schutz = max(0.0f, r.schutz - dt);
  r.turbo = max(0.0f, r.turbo - dt);
  if (taste & 1) r.puffer = 0.45f;
  r.puffer = max(0.0f, r.puffer - dt);
  r.duck = constrain(r.duck + ((taste & 4) && r.boden ? 11 : -8) * dt, 0.0f, 1.0f);
  if (r.turbo > 0) tempo *= 1.3f;
  float a;
  if (r.boden) {
    bxGrund(r.x, a);
    float f = -BX_GS * sinf(a) * (r.duck > 0.5f ? 2 : 1);                  // pumping doubles the slope
    if (r.duck < 0.5f && r.v < tempo) f += r.turbo > 0 ? 400 : 110;        // pedalling
    if (r.v > tempo) f -= (r.v - tempo) * 2.5f;
    r.v = constrain(r.v + f * dt, 0.6f * tempo, 1.25f * tempo);
    const float altA = a;
    r.x += r.v * cosf(a) * dt;
    const float y1 = bxGrund(r.x, a), vyN = (y1 - r.y) / dt;
    if (a > 1.05f && r.schutz <= 0) return BM_STURZ;                        // into a wall
    r.ruhe = max(0.0f, r.ruhe - dt);
    r.fall += ((r.vyB - vyN) / dt - r.fall) * 0.12f;                        // how fast the ground falls away, smoothed over the samples
    const bool ab = r.fall > BX_G * (r.ruhe > 0 ? 8 : BX_HAFT + 2.5f * r.duck);      // faster than the bike can follow; right after a landing only at an edge
    const bool hop = r.puffer > 0 && (ab || a <= altA + 0.0005f || r.puffer < 0.03f);     // on a ramp the pop waits for the lip
    if (ab || hop) {
      r.boden = false; r.luft = r.dreh = r.om = r.trickS = 0; r.gehopst = hop; r.abX = r.x;
      r.vx = r.v * cosf(altA);
      r.vy = r.vyB * (1 - 0.5f * r.duck) + (hop ? BX_HOP : 0);
      if (hop) r.puffer = 0;
      m |= hop ? BM_AB | BM_POP : BM_AB;
    } else {
      r.y = y1; r.vyB = vyN;
      r.w += (a - r.w) * min(1.0f, dt * 22);
      r.pose = max(0.0f, r.pose - 9 * dt);
      if (bxTyp(r.x) == BT_WASSER && r.schutz <= 0) return BM_WASSER;
    }
    r.cx = r.x - sinf(r.w) * BX_SP; r.cy = r.y + cosf(r.w) * BX_SP;
    return m;
  }

  r.luft += dt;
  if (r.puffer > 0 && r.luft < 0.09f && !r.gehopst) { r.vy += BX_HOP; r.gehopst = true; r.puffer = 0; m |= BM_POP; }      // just past the edge
  float ziel = 0;
  if (r.luft > 0.10f) ziel = (taste & 2 ? BX_OM : 0) - (taste & 4 ? BX_OM : 0);
  if (ziel != 0) r.om += (ziel - r.om) * min(1.0f, dt * 14);
  else r.om += (constrain(bxRund(atan2f(r.vy, r.vx) * 0.35f - r.w), -1.5f, 1.5f) - r.om) * min(1.0f, dt * 9);             // like an arrow, slowly
  r.pose = constrain(r.pose + ((taste & 8) && r.luft > 0.12f ? 7 : -9) * dt, 0.0f, 1.0f);
  if (r.pose > 0.6f) r.trickS += dt;
  r.vy -= BX_G * dt;
  r.cx += r.vx * dt; r.cy += r.vy * dt; r.w += r.om * dt; r.dreh += r.om * dt;
  const float c = cosf(r.w), s = sinf(r.w);
  r.x = r.cx + s * BX_SP; r.y = r.cy - c * BX_SP;
  const float xv = r.x + BX_D * c, xh = r.x - BX_D * c, ev = r.y + BX_D * s - bxHoehe(xv), eh = r.y - BX_D * s - bxHoehe(xh);
  const float y0 = bxGrund(r.x, a), em = r.y - y0;
  // right after the lip nothing counts yet: the tilt lags a little, and the rear wheel first has to leave
  const bool kopf = r.luft > 0.06f && r.cy + c * 22 * BX_GROSS < bxHoehe(r.cx - s * 22 * BX_GROSS);
  const bool vorn = ev <= 0 && r.luft > 0.06f, mitte = em <= 0 && r.luft > 0.03f;
  const bool hinten = eh <= 0 && r.luft > 1.3f * BX_D / max(60.0f, r.vx) + 0.03f;
  if (!kopf && !vorn && !hinten && !mitte) return m;
  const bool nass = (vorn && bxTyp(xv) == BT_WASSER) || (hinten && bxTyp(xh) == BT_WASSER) || (mitte && bxTyp(r.x) == BT_WASSER);
  const bool wand = (vorn && ev < -12) || (hinten && eh < -12);
  r.dw = fabsf(bxRund(r.w - a));
  if (r.schutz > 0) {                                         // just got up: nothing hurts
    if (nass || wand) { r.vy = max(r.vy, nass ? 300.0f : 160.0f); r.cy += nass ? 8 : 14; return m; }
    r.pose = 0; r.dw = 0;
  } else {
    if (nass) return m | BM_WASSER;
    if (wand || kopf || r.dw > BX_SCHIEF || r.pose > 0.5f) return m | BM_STURZ;
  }
  r.v = constrain(r.vx * cosf(a) + r.vy * sinf(a), 0.75f * r.v, r.v + 25);                // what is left along the slope
  r.salti = (int8_t)lroundf(r.dreh / 6.28318f);
  r.landA = a;
  r.y = y0; r.w = a + bxRund(r.w - a); r.boden = true; r.vyB = r.v * sinf(a); r.fall = 0; r.ruhe = 0.15f;
  r.cx = r.x - sinf(r.w) * BX_SP; r.cy = r.y + cosf(r.w) * BX_SP;
  return m | BM_LAND;
}

// where the flight ends: time until then, a = slope there
static float bxLandung(const BxRad &r, float &a) {
  float x = r.cx, y = r.cy - BX_SP, vy = r.vy, t = 0;
  for (; t < 2.5f; t += 0.03f) { x += r.vx * 0.03f; vy -= BX_G * 0.03f; y += vy * 0.03f; if (y <= bxGrund(x, a)) break; }
  return t;
}
// rides alone: pop on ramps, pump downhill, level the bike to the landing, flip and trick when there is time
static uint8_t bxSelbst(const BxRad &r) {
  float a;
  if (r.boden) {
    bool kante = false;                                       // pop only where a flag marks the lip
    for (auto &d : bxDing) if (d.art == BD_FAHNE && d.x > r.x && d.x < r.x + 60) kante = true;
    bxGrund(r.x, a);
    return (a > 0.3f && kante ? 2 : 0) | (a < -0.12f ? 4 : 0);
  }
  const float t = bxLandung(r, a);
  static bool salto = false;
  if (r.luft < 0.1f) salto = r.gehopst && t > 0.8f && (bxEtappe + (int)(r.abX / 300)) % 2;
  if (salto && r.dreh < 6.28318f + a - 1.2f) return 2;
  const float d = bxRund(r.w - a);
  return (d > 0.12f ? 4 : d < -0.12f ? 2 : 0) | (!salto && r.gehopst && r.luft > 0.2f && t > 0.4f ? 8 : 0);
}

// ---- World: soil and sky
static bool bxWeltBauen(int w) {
  if (!sbStart()) return false;
  if (!bxH) {
    bxH = (float *)ps_malloc(BX_N * sizeof(float)); bxU = (float *)ps_malloc(BX_N * sizeof(float));
    bxT = (uint8_t *)ps_malloc(BX_N); bxErde = (uint16_t *)ps_malloc(128 * 96 * 2);
    bxHudGrund = (uint16_t *)ps_malloc(LCD_B * BX_OBEN * 2);
  }
  if (!bxH || !bxU || !bxT || !bxErde || !bxHudGrund) return false;
  if (bxWelt == w) return true;
  bxWelt = w;
  const BxWelt &f = BX_WELT[w];
  for (int t = 0; t < 256; t++) bxRampe[t] = t < 128 ? sbMix(f.oben, f.unten, powf(t / 127.0f, 1.6f)) : sbMix(f.unten, f.tief, sbStufe(0, 70, t - 127));
  for (int y = 0; y < LCD_H; y++) for (int x = 0; x < 4; x++) bxLuft[x][y] = frPack(bxRampe[14 + y * 2 / 5], x, y);
  for (int d = 0; d < 96; d++)                                // crust, layers that follow the surface, pebbles
    for (int x = 0; x < 128; x++) {
      SbF c = sbMix(f.erde, f.tief, 0.9f * sbG(d / 84.0f)) * (0.93f + 0.14f * sbWeich(x * 0.5f, d * 0.12f));
      const float lage = fabsf(fmodf(d + 5 * sbWeich(x * 0.5f + 20, 3.3f), 17.0f) - 8.5f);
      if (d > 7) c = c * (1 - 0.14f * sbG(1.6f - lage));
      if (d > 8 && sbWeich(x * 1.0f + 3, d * 1.0f + 7) > 0.86f) c = sbMix(c, f.kante, 0.45f);
      if (d < 3) c = sbMix(f.kante, SB_WEISS, d ? 0.0f : 0.3f); else if (d < 5) c = sbMix(f.kante, f.tief, 0.55f); else if (d < 8) c = sbMix(f.kante * 0.8f, c, (d - 4) / 4.0f);
      bxErde[d * 128 + x] = frPack(c, x, d);
    }
  for (int y = 0; y < BX_OBEN; y++)
    for (int x = 0; x < LCD_B; x++) {
      const SbF c = y >= BX_OBEN - 2 ? f.akzent * (y == BX_OBEN - 1 ? 0.35f : 0.8f) : sbMix(sbHex(0x0A0C20), f.oben * 0.5f, y / 60.0f);
      uint16_t &z = bxHudGrund[y * LCD_B + x];
      z = frPack(c, x, y);
      const float t = min(Pinsel::kasten(x, y, 119.5f, 29, 184, 8, 4), Pinsel::kasten(x, y, 119.5f, 37.5f, 184, 3, 1.5f));
      if (t < 0.5f) z = sbMisch565(z, rgb565(30, 34, 60), (int)(sbG(0.5f - t) * 32));
    }
  return true;
}

// ---- Side view
static int16_t bxYs[LCD_B], bxYu[LCD_B];                      // row of the surface and of the ground below wood
static uint8_t bxKa[LCD_B], bxTy[LCD_B], bxTx[LCD_B];
static uint16_t bxWasserF[9], bxHolzF[4];
static uint8_t  bxWelle = 0;
static int      bxFrei = 0, bxFreiAlt = BX_OBEN;              // rows above this one are all sky, now and in the picture before
static inline int bxSy(float y) { return (int)floorf(BX_LINIE - (y - bxKamY)); }

static void bxSeiteGrund() {
  const BxWelt &f = BX_WELT[bxWelt];
  for (int i = 0; i < 8; i++) bxWasserF[i] = sb565(sbMix(bxWelt == 2 ? sbHex(0xFF7A20) : sbHex(0x2C9CE8), bxWelt == 2 ? sbHex(0x8A1A08) : sbHex(0x0C3C90), i / 7.0f));
  bxWasserF[8] = bxWelt == 2 ? rgb565(255, 220, 110) : rgb565(190, 240, 255);
  bxHolzF[0] = rgb565(246, 214, 150); bxHolzF[1] = rgb565(214, 160, 92); bxHolzF[2] = rgb565(120, 78, 40); bxHolzF[3] = sb565(sbMix(sbHex(0x9A6A3A), f.tief, 0.3f));
  bxWelle = (uint8_t)(bxUhr * 14);
  for (int x = 0; x < LCD_B; x++) {
    const float wx = bxKamX + x, ys = BX_LINIE - (bxHoehe(wx) - bxKamY);
    const int i = (int)floorf(ys), k = min((int)floorf(wx * 0.5f + 0.5f), bxI - 1) & (BX_N - 1);
    bxYs[x] = constrain(i, -1, LCD_H);
    bxKa[x] = (uint8_t)((1 - (ys - i)) * 32);
    bxTy[x] = bxT[k];
    bxYu[x] = bxTy[x] == BT_HOLZ ? (int16_t)constrain(BX_LINIE - (bxU[k] - bxKamY), -1.0f, (float)LCD_H) : bxYs[x];
    bxTx[x] = (int)floorf(wx) & 127;
  }
  bxFrei = LCD_H;
  for (int x = 0; x < LCD_B; x++) bxFrei = min(bxFrei, (int)bxYs[x]);
  bxFrei = max(bxFrei, BX_OBEN);
  beideKerne([](bool oben) {
    uint16_t *p = tft.getBuffer();
    const int m = (bxFrei + LCD_H) / 2;                       // half of the ground for each core
    for (int y = oben ? BX_OBEN : m; y < (oben ? m : LCD_H); y++) {
      uint16_t *z = p + y * LCD_B;
      if (y < bxFrei) { const uint16_t q[4] = { bxLuft[0][y], bxLuft[1][y], bxLuft[2][y], bxLuft[3][y] }; for (int x = 0; x < LCD_B; x++) z[x] = q[x & 3]; continue; }
      for (int x = 0; x < LCD_B; x++) {
        const int d = y - bxYs[x], tx = bxTx[x];
        const uint16_t luft = bxLuft[x & 3][y];
        if (d < 0) { z[x] = luft; continue; }
        uint16_t c;
        if (bxTy[x] == BT_ERDE) c = bxErde[min(d, 95) * 128 + tx];
        else if (bxTy[x] == BT_WASSER) c = d < 2 || (d < 4 && ((tx + bxWelle) & 8)) ? bxWasserF[8] : bxWasserF[min(d >> 2, 7)];
        else if (d < 4) c = bxHolzF[(tx & 15) == 0 ? 2 : d == 0 ? 0 : 1];                 // planks
        else if (y >= bxYu[x]) c = bxErde[min(y - bxYu[x], 95) * 128 + tx];
        else c = (tx & 31) < 3 || ((tx + d) & 31) < 2 || ((tx - d) & 31) < 2 || d == 5 ? bxHolzF[d == 5 ? 2 : 3] : luft;       // trestle
        z[x] = d ? c : sbMisch565(luft, c, bxKa[x]);
      }
    }
  });
  const int ab = min(bxFrei, bxFreiAlt);                      // the sky stands still: only the ground goes to the display
  tft.neu(0, ab, LCD_B, LCD_H - ab);
  bxFreiAlt = bxFrei;
}

// bike and rider from the side; x, y = point between the wheels on the screen
static void bxRadMalen(float x, float y, const BxRad &r, bool gestuerzt) {
  const float c = cosf(r.w), s = sinf(r.w), G = BX_GROSS, duck = r.duck, po = r.pose;
  const int trick = bxTrickNr % 3;
  auto px = [&](float a, float b) { return x + (a * c - b * s) * G; };
  auto py = [&](float a, float b) { return y - (a * s + b * c) * G; };
  auto st = [&](float a, float b, float d, float e, float dick, SbF f) { frStrich(px(a, b), py(a, b), px(d, e), py(d, e), dick * G, f); };
  const SbF rahmen = sbHex(0x1C1C22), orange = sbHex(0xFF7A10), haut = sbHex(0xFFC898), hose = sbHex(0x2A3A70), trikot = sbHex(0x18C8B8), dunkel = { 0.08f, 0.08f, 0.14f }, chrom = sbHex(0xC8CCD8);
  const float su = trick == 0 ? po : 0, nh = trick == 1 ? po : 0, bs = trick == 2 ? po : 0;       // superman, no hander, barspin
  // standing on the pedals; pumping pushes hips and shoulders down
  float hx = -4 - 3 * duck, hy = 27 - 7 * duck, tx = hx + 9 + 3 * duck, ty = hy + 11 - 5 * duck;
  hx += (-14 - hx) * su; hy += (31 - hy) * su; tx += (-1 - tx) * su; ty += (31 - ty) * su;
  tx += (hx + 3 - tx) * nh; ty += (hy + 13 - ty) * nh;
  const float ox = tx + 3.5f - 1.5f * nh, oy = ty + 7 - 2 * duck - 2 * su, lx = 10.5f, ly = 24.5f;
  const bool tritt = r.boden && duck < 0.3f && !gestuerzt;
  auto bein = [&](float seite, SbF f) {                       // seite 1 = this side
    const float wk = tritt ? -bxTritt + (seite > 0 ? 0 : 3.1416f) : seite > 0 ? 0 : 3.1416f;
    float fx = cosf(wk) * 4.2f, fy = 9 + sinf(wk) * 4.2f;
    fx += (-29 - seite - fx) * su; fy += (31.5f + seite - fy) * su;
    const float dx = fx - hx, dy = fy - hy, d = sqrtf(dx * dx + dy * dy), l = 10.6f, k = sqrtf(max(0.0f, l * l - d * d / 4)) / (d + 0.01f);
    const float nx = (hx + fx) / 2 - dy * k * (1 - su), ny = (hy + fy) / 2 + dx * k * (1 - su);
    st(hx, hy, nx, ny, 2.1f, f); st(nx, ny, fx, fy, 1.8f, f); st(fx - 1, fy - 0.5f, fx + 3, fy - 0.5f, 1.3f, dunkel);
  };
  if (bxWelt == 3 && !gestuerzt) frKegel(px(14, 20), py(14, 20), c * 0.985f + s * 0.17f, -(s * 0.985f - c * 0.17f), 100);
  bein(-1, hose * 0.6f);
  for (int i = -1; i <= 1; i += 2) frReifen(px(13 * i, 8), py(13 * i, 8), 8 * G, bxRollt, orange);
  static const float ROHR[5][5] = { { -13, 8, 0, 9, 1.0f }, { -13, 8, -5, 18, 0.9f }, { 0, 9, -5.6f, 19.5f, 1.2f }, { -5, 18, 9, 19.5f, 1.3f }, { 0, 9, 9.3f, 17.5f, 1.5f } };
  for (auto &q : ROHR) st(q[0], q[1], q[2], q[3], q[4] + 0.35f, orange * 0.8f);
  for (auto &q : ROHR) st(q[0], q[1], q[2], q[3], q[4] + 0.1f, rahmen);
  st(13, 8, 8.6f, 21, 1.2f, orange);
  st(-8, 19.8f, -3, 20, 1.3f, dunkel);                        // low saddle
  const float dreh = cosf(bs * 6.28318f * (1 + 2 * r.trickS));             // bars seen from the side while they spin
  st(8.6f, 21, lx, ly, 1.0f, chrom); st(lx - 2.5f * dreh, ly + 0.3f, lx + 3 * dreh, ly + 0.8f, 1.2f, dunkel);
  if (bxWelt == 3) { st(9.5f, 19.8f, 12.5f, 19.8f, 1.6f, dunkel); sbGlut(px(13.6f, 19.8f), py(13.6f, 19.8f), 9, { 1, 0.95f, 0.7f }, 0.9f); sbGlut(px(-10.8f, 17.8f), py(-10.8f, 17.8f), 10, { 1, 0.08f, 0.05f }, 1); }
  st(0, 9, 0, 9, 2.2f, { 0.8f, 0.82f, 0.88f });
  bein(1, hose);
  st(hx, hy + 1, tx, ty, 3.5f, trikot);
  const float los = max(nh, bs * 0.7f);                       // hands off the bar
  float ax = lx + 0.5f, ay = ly + 0.8f;
  ax += (tx - 7 - ax) * nh + (tx + 7 - ax) * bs * 0.7f; ay += (ty + 12 - ay) * nh + (ty + 2 - ay) * bs * 0.7f;
  const float ex = (tx + ax) / 2 - 1 + duck - 2 * los, ey = (ty + ay) / 2 - 3 + duck + 2 * los;
  st(tx, ty - 1, ex, ey, 1.9f, trikot * 0.8f); st(ex, ey, ax, ay, 1.6f, trikot * 0.9f); st(ax + 0.5f, ay + 0.3f, ax + 0.5f, ay + 0.3f, 1.5f, haut);
  if (nh > 0.05f) { st(tx, ty - 1, tx + 5 * nh, ty + 6 * nh, 1.9f, trikot); st(tx + 5 * nh, ty + 6 * nh, tx + 9 * nh, ty + 12 * nh, 1.6f, trikot * 0.9f); }
  // full face helmet with visor
  const SbF hf = sbHex(0xDCFF00);
  st(ox, oy, ox, oy, 4.9f, hf); st(ox + 1.5f, oy - 2.6f, ox + 4.2f, oy - 2.8f, 1.9f, hf * 0.75f);
  st(ox + 1.4f, oy + 0.6f, ox + 4.2f, oy + 0.4f, 1.5f, dunkel); st(ox - 0.5f, oy + 4.4f, ox + 6.2f, oy + 3.6f, 0.9f, hf * 0.7f);
  st(ox - 3.6f, oy + 1.6f, ox - 1.2f, oy + 3.8f, 0.6f, SB_WEISS);
  if (gestuerzt) for (int i = 0; i < 3; i++) { const float w = bxUhr * 7 + i * 2.09f; sbGlut(px(ox, oy + 9) + cosf(w) * 9, py(ox, oy + 9) + sinf(w) * 3, 3.6f, { 1, 0.9f, 0.3f }, 1); }
}

static void bxSeite(uint32_t jetzt) {
  bxSeiteGrund();
  const BxWelt &f = BX_WELT[bxWelt];
  for (auto &d : bxDing) {
    if (d.art == BD_LEER) continue;
    const int sx = (int)floorf(d.x - bxKamX), sy = bxSy(d.y);
    if (sx < -80 || sx > LCD_B + 20) continue;
    switch (d.art) {
      case BD_MUENZE: sbBild(frMuenze[(jetzt / 110 + (int)d.x / 9) % 4], sx - 6, sy - 6); break;
      case BD_HERZ: sbGlut(sx, sy, 17, { 1, 0.2f, 0.35f }, 0.6f); sbBild(frHerz, sx - 6, sy - 6 + (int)(2 * sinf(jetzt / 160.0f))); break;
      case BD_BOGEN: sbBild(frBogen, sx, sy - 124); break;
      case BD_FAHNE: {                                        // pennant at the lip
        const float w = 2 * sinf(jetzt / 110.0f + d.x);
        frStrich(sx, sy, sx, sy - 30, 1.0f, sbHex(0xE8E8F0));
        for (int i = 0; i < 4; i++) frStrich(sx - 1.5f, sy - 28 + i * 0.5f, sx - 13 + i * 3, sy - 26 + w * (1 - i / 4.0f) + i, 1.3f, f.akzent);
        break; }
    }
  }
  const BxRad &r = bxRad;
  const float x = r.x - bxKamX, y = BX_LINIE - (r.y - bxKamY);
  const bool sturz = bxPhase == BX_STURZ;
  if (!(sturz && bxNass)) {
    float a;
    const float g = bxGrund(r.x, a), hoch = r.y - g;
    if (hoch > -5 && bxTyp(r.x) != BT_WASSER) sbSchatten(x, bxSy(g) + 2, max(8.0f, 22 - 0.06f * hoch), 3, max(0.1f, 0.42f - 0.003f * hoch));
  }
  if (r.turbo > 0) for (int i = 0; i < 5; i++) sbGlut(x - 22 - i * 8 - sbZuf(0, 4), y - 12 - sbZuf(0, 6), 10 - i * 1.4f, i < 2 ? SbF{ 1, 0.8f, 0.3f } : SbF{ 1, 0.35f, 0.08f }, 0.8f - i * 0.12f);
  if (sturz || r.schutz <= 0 || jetzt / 90 % 2) bxRadMalen(x, y, r, sturz);
}

// ---- Rider view: the track as strips between cross lines, far to near
static float bxEz, bxEh, bxEc, bxEs, bxEk0, bxEk1;            // eye: along the track, height, cos and sin of the pitch, bend
struct BxPunkt { float z, y, l; };                            // seen from the eye: depth, up, to the right
static float bxKurve(float x) { return 70 * sinf(x * 0.0031f + bxEtappe) + 34 * sinf(x * 0.0079f + 2.1f * bxEtappe); }     // bends, only for the eye
static inline BxPunkt bxSehen(float X, float Y, float L) {
  const float dz = X - bxEz, dy = Y - bxEh;
  return { dz * bxEc + dy * bxEs, -dz * bxEs + dy * bxEc, L + bxKurve(X) - bxEk0 - bxEk1 * dz };
}
static inline bool bxAuf(float X, float Y, float L, float &sx, float &sy, float &k) {     // onto the screen
  const BxPunkt q = bxSehen(X, Y, L);
  if (q.z < 12) return false;
  k = BX_F / q.z; sx = LCD_B / 2 + q.l * k; sy = BX_EY - q.y * k;
  return true;
}
static int bxUnten = LCD_H;                                   // nothing is painted from this row down: nearer ground is there already
static int bxBodenAlt = BX_OBEN;                              // where the ground began in the picture before
static uint32_t bxZeile[LCD_H];                               // sky colors of each row in the picture before
// strip between two cross lines; f = pairs of colors for outside, edge line, track. nurBahn: only as wide as the track,
// dicht: down to bxUnten without a gap. Returns its top row.
static int bxBand(BxPunkt a, BxPunkt b, const uint16_t *f, bool nurBahn = false, bool dicht = false) {
  const float NAH = 7;
  if (a.z < NAH && b.z < NAH) return LCD_H;
  if (a.z < NAH) { const float t = (NAH - a.z) / (b.z - a.z); a = { NAH, a.y + (b.y - a.y) * t, a.l + (b.l - a.l) * t }; }
  if (b.z < NAH) { const float t = (NAH - b.z) / (a.z - b.z); b = { NAH, b.y + (a.y - b.y) * t, b.l + (a.l - b.l) * t }; }
  const float ka = BX_F / a.z, kb = BX_F / b.z, ya = BX_EY - a.y * ka, yb = BX_EY - b.y * kb;
  const int oben = (int)floorf(min(ya, yb) + 0.5f), y0 = max(BX_OBEN, oben), y1 = dicht ? bxUnten : min(bxUnten, (int)floorf(max(ya, yb) + 0.5f));
  if (y0 >= y1) return oben;
  const float xa = LCD_B / 2 + a.l * ka, xb = LCD_B / 2 + b.l * kb, wa = BX_BREIT * ka, wb = BX_BREIT * kb, iq = fabsf(yb - ya) > 0.01f ? 1 / (yb - ya) : 0;
  uint16_t *p = tft.getBuffer();
  for (int y = y0; y < y1; y++) {
    const float t = sbG((y + 0.5f - ya) * iq), mx = xa + (xb - xa) * t, hw = wa + (wb - wa) * t, lw = max(1.0f, hw * 0.07f);
    const float g[6] = { nurBahn ? mx - hw : -1.0f, mx - hw, mx - hw + lw, mx + hw - lw, mx + hw, nurBahn ? mx + hw : LCD_B + 1.0f };
    uint16_t *z = p + y * LCD_B;
    for (int k = 0; k < 5; k++) {
      const int l = (int)constrain(g[k], 0.0f, (float)LCD_B), e = (int)constrain(g[k + 1], 0.0f, (float)LCD_B);
      const uint16_t *c = f + (k == 2 ? 4 : (k & 1) ? 2 : 0);
      for (int x = l; x < e; x++) z[x] = c[(x ^ y) & 1];
    }
  }
  return oben;
}
// thick line with round ends, row by row: fast for the big strokes of handlebar, arms and flags
static void bxBalken(float ax, float ay, float ex, float ey, float r, SbF f) {
  const uint16_t c = sb565(f);
  uint16_t *p = tft.getBuffer();
  const float ux = ex - ax, uy = ey - ay, l = sqrtf(ux * ux + uy * uy) + 0.001f, nx = -uy / l * r, ny = ux / l * r;
  for (int y = max(BX_OBEN, (int)floorf(min(ay, ey) - r)); y <= min(bxUnten - 1, (int)ceilf(max(ay, ey) + r)); y++) {
    float li = 1e9f, re = -1e9f;
    for (int k = 0; k < 2; k++) {                             // both ends, then both long edges
      const float d = y - (k ? ey : ay), w = r * r - d * d;
      if (w >= 0) { const float q = sqrtf(w), m = k ? ex : ax; li = min(li, m - q); re = max(re, m + q); }
      const float py = ay + (k ? ny : -ny), qy = ey + (k ? ny : -ny), px = ax + (k ? nx : -nx), qx = ex + (k ? nx : -nx);
      if ((y - py) * (y - qy) > 0) continue;
      const bool quer = fabsf(qy - py) < 0.01f;
      const float x = quer ? px : px + (qx - px) * (y - py) / (qy - py);
      li = min(li, quer ? min(px, qx) : x); re = max(re, quer ? max(px, qx) : x);
    }
    if (re < li) continue;
    const int a = max(0, (int)ceilf(li)), e = min(LCD_B - 1, (int)floorf(re));
    uint16_t *z = p + y * LCD_B;
    for (int x = a; x <= e; x++) z[x] = c;
    if (a > 0 && a <= e + 1) z[a - 1] = sbMisch565(z[a - 1], c, (int)((a - li) * 32));              // soft edges
    if (e < LCD_B - 1 && e >= a - 1) z[e + 1] = sbMisch565(z[e + 1], c, (int)((re - e) * 32));
  }
  int x = (int)floorf(min(ax, ex) - r - 1), y = (int)floorf(min(ay, ey) - r - 1), b = (int)(fabsf(ex - ax) + 2 * r + 4), h = (int)(fabsf(ey - ay) + 2 * r + 4);
  if (sbKlipp(x, y, b, h)) sbMerke(x, y, b, h);
}
static void bxScheibe(float cx, float cy, float r, uint16_t innen, uint16_t rand) {
  uint16_t *p = tft.getBuffer();
  for (int y = max(BX_OBEN, (int)(cy - r)); y <= min(bxUnten - 1, (int)(cy + r)); y++)
    for (int x = max(0, (int)(cx - r)); x <= min(LCD_B - 1, (int)(cx + r)); x++) {
      const float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
      if (d < r) p[y * LCD_B + x] = d > r * 0.68f ? rand : innen;
    }
  int x = (int)(cx - r), y = (int)(cy - r), b = (int)(2 * r + 3), h = b;
  if (sbKlipp(x, y, b, h)) sbMerke(x, y, b, h);
}
static void bxEgoDing(const BxDing &d, uint32_t jetzt) {
  const BxWelt &f = BX_WELT[bxWelt];
  float sx, sy, k, ox, oy, ok;
  if (!bxAuf(d.x, d.y, 0, sx, sy, k)) return;
  switch (d.art) {
    case BD_MUENZE: if (k < 6) bxScheibe(sx, sy, constrain(6.5f * k, 1.6f, 13.0f), rgb565(255, 224, 70), rgb565(232, 150, 16)); break;
    case BD_HERZ: {
      const float gr = constrain(9 * k, 3.0f, 16.0f);
      uint16_t *p = tft.getBuffer();
      for (int y = max(BX_OBEN, (int)(sy - gr)); y <= min(bxUnten - 1, (int)(sy + gr)); y++)
        for (int x = max(0, (int)(sx - gr)); x <= min(LCD_B - 1, (int)(sx + gr)); x++)
          if (boHerzD((x - sx) / (1.7f * gr), (sy + 0.8f * gr - y) / (1.7f * gr)) < 0) p[y * LCD_B + x] = rgb565(255, 46, 80);
      int x = (int)(sx - gr), y = (int)(sy - gr), b = (int)(2 * gr + 3), h = b;
      if (sbKlipp(x, y, b, h)) sbMerke(x, y, b, h);
      break; }
    case BD_FAHNE:
      for (int s = -1; s <= 1; s += 2) {
        if (!bxAuf(d.x, d.y, s * (BX_BREIT + 8), sx, sy, k) || !bxAuf(d.x, d.y + 44, s * (BX_BREIT + 8), ox, oy, ok)) continue;
        const float w = 3 * k * sinf(jetzt / 110.0f + s);
        bxBalken(sx, sy, ox, oy, max(0.5f, 1.3f * k), sbHex(0xE8E8F0));
        for (int i = 0; i < 4; i++) bxBalken(ox, oy + (i + 1) * 2.5f * k, ox - s * (16 - i * 4) * k, oy + (3 + i) * 2.5f * k + w, max(0.6f, 1.6f * k), f.akzent);
      }
      break;
    case BD_BOGEN: {
      float lx, ly, rx, ry;
      if (!bxAuf(d.x, d.y + 100, -BX_BREIT - 6, lx, ly, k) || !bxAuf(d.x, d.y + 100, BX_BREIT + 6, rx, ry, k)) break;
      for (int s = 0; s < 2; s++) if (bxAuf(d.x, d.y, s ? BX_BREIT + 6 : -BX_BREIT - 6, sx, sy, ok)) bxBalken(sx, sy, s ? rx : lx, s ? ry : ly, max(1.0f, 3 * k), s ? sbHex(0xFF3C50) : SB_WEISS);
      uint16_t *p = tft.getBuffer();
      const int h = max(3, (int)(24 * k));
      for (int y = max(BX_OBEN, (int)ly - h); y < min(bxUnten, (int)ly); y++)
        for (int x = max(0, (int)lx); x < min(LCD_B, (int)rx); x++) p[y * LCD_B + x] = (((int)((x - lx) * 8 / (rx - lx + 1)) + (int)((ly - y) * 2 / h)) & 1) ? 0xFFFF : rgb565(24, 24, 32);
      int x = (int)lx, y = (int)ly - h, b = (int)(rx - lx) + 2, hoch = h;
      if (sbKlipp(x, y, b, hoch)) sbMerke(x, y, b, hoch);
      break; }
  }
}

// handlebar, hands and front tyre at the bottom of the picture
static void bxLenker() {
  const BxRad &r = bxRad;
  const int trick = bxTrickNr % 3;
  const float po = r.pose, su = trick == 0 ? po : 0, nh = trick == 1 ? po : 0, bs = trick == 2 ? po : 0;
  const bool tritt = r.boden && r.duck < 0.3f && bxPhase == BX_FAHRT;
  const float mx = LCD_B / 2 + (tritt ? 3 * sinf(bxTritt) : 0), my = 250 - 12 * r.duck + 18 * su + constrain(r.om * 1.5f, -8.0f, 8.0f) + 70 * bxKick;
  const float gr = 1 - 0.22f * su, dreh = cosf(bs * 6.28318f * (1 + 2 * r.trickS)), tief = sinf(bs * 6.28318f * (1 + 2 * r.trickS));
  const SbF chrom = sbHex(0xC8CCD8), dunkel = { 0.08f, 0.08f, 0.14f }, trikot = sbHex(0x18C8B8), orange = sbHex(0xFF7A10);
  bxBalken(mx, my + 22, mx, LCD_H + 20, 15 * gr, { 0.09f, 0.09f, 0.11f });               // tyre with tread running towards the rider
  for (int i = 0; i < 4; i++) { const float y = my + 12 + fmodf(bxRollt * 8 + i * 10, 40); bxBalken(mx - 10 * gr, y, mx + 10 * gr, y, 0.7f, { 0.3f, 0.3f, 0.34f }); }
  bxBalken(mx, my + 8, mx, my + 26, 5 * gr, orange);                                     // steerer
  auto bx = [&](float u, float v) { return mx + u * dreh * gr; };
  auto by = [&](float u, float v) { return my - v * gr + u * tief * 0.16f * gr; };
  auto rohr = [&](float a, float b, float c, float d, float dick, SbF f) { bxBalken(bx(a, b), by(a, b), bx(c, d), by(c, d), dick * gr, f); };
  for (int s = -1; s <= 1; s += 2) {
    rohr(0, 0, s * 26, 0, 3.4f, chrom); rohr(s * 26, 0, s * 38, 26, 3.2f, chrom); rohr(s * 38, 26, s * 86, 29, 3.0f, chrom);
    rohr(s * 60, 28, s * 88, 29.5f, 4.6f, dunkel);                                       // grip
  }
  rohr(-33, 15, 33, 15, 2.4f, chrom);                                                    // crossbar
  bxBalken(mx, my, mx, my, 6 * gr, dunkel);
  const float los = max(nh, bs);
  for (int s = -1; s <= 1; s += 2) {                                                     // gloves and forearms
    const float gx = mx + s * 74 * gr, gy = my - 29 * gr - 1;                           // the bar spins without the hands
    const float hx = gx + (LCD_B / 2 + s * 78 - gx) * nh + s * 10 * bs, hy = gy + (150 - gy) * nh - 22 * bs;
    bxBalken(LCD_B / 2 + s * (112 - 20 * los), LCD_H + 14, hx + s * 3, hy + 6, 9.5f, trikot * 0.82f);
    bxBalken(hx, hy, hx - s * 4, hy - 1, 9, sbHex(0x20242E)); bxBalken(hx - s * 2, hy - 5, hx - s * 7, hy - 5, 2.6f, SB_WEISS * 0.9f);
  }
}

// ground between the samples ip and iq. teil: 1 = soil, water and the ground below a deck, 2 = the deck. Returns its top row.
static int bxEgoStueck(int ip, int iq, int teil, bool dicht) {
  const BxWelt &f = BX_WELT[bxWelt];
  const float yp = bxH[ip & (BX_N - 1)], yq = bxH[iq & (BX_N - 1)], zp = ip * 2.0f, zq = iq * 2.0f;
  const uint8_t typ = bxT[iq & (BX_N - 1)];
  const bool sichtbar = -(yq - yp) * (bxEz - zp) + (zq - zp) * (bxEh - yp) > 0;         // the eye is above this face
  const float fern = sbG((fabsf(zq - bxEz) - 220) / 440), wand = fabsf(yq - yp) > 2.5f * (zq - zp) ? 0.62f : 1;
  const bool hell = (iq >> 3) & 1;
  uint16_t c[6];
  auto farbe = [&](int k, SbF a, float korn) { a = sbMix(a * wand, bxRampe[127], fern); c[k] = sb565(a * (1 + korn)); c[k + 1] = sb565(a * (1 - korn)); };
  int oben = LCD_H;
  if (typ == BT_HOLZ) {
    const float up = bxU[ip & (BX_N - 1)], uq = bxU[iq & (BX_N - 1)];
    if ((teil & 1) && -(uq - up) * (bxEz - zp) + (zq - zp) * (bxEh - up) > 0) {
      farbe(0, f.gras * (hell ? 1.0f : 0.92f), 0.05f); c[2] = c[4] = c[0]; c[3] = c[5] = c[1];
      oben = bxBand(bxSehen(zq, uq, 0), bxSehen(zp, up, 0), c, false, dicht);
    }
    if ((teil & 2) && sichtbar) {
      farbe(4, sbHex(0xD6A05C) * (((iq >> 2) & 1) ? 1.0f : 0.8f), 0.03f); farbe(2, sbHex(0xD6A05C) * 0.55f, 0);
      bxBand(bxSehen(zq, yq, 0), bxSehen(zp, yp, 0), c, true);
    }
  } else if ((teil & 1) && sichtbar) {
    if (typ == BT_WASSER) { farbe(0, (bxWelt == 2 ? sbHex(0xFF7A20) : sbHex(0x2C9CE8)) * ((((iq + (int)(bxUhr * 6)) >> 2) & 1) ? 1.15f : 0.9f), 0.03f); c[2] = c[4] = c[0]; c[3] = c[5] = c[1]; }
    else { farbe(0, f.gras * (hell ? 1.0f : 0.92f), 0.05f); farbe(2, sbMix(f.kante, SB_WEISS, 0.45f), 0); farbe(4, f.erde * (hell ? 1.05f : 0.93f), 0.06f); }
    oben = bxBand(bxSehen(zq, yq, 0), bxSehen(zp, yp, 0), c, false, dicht);
  }
  return oben;
}

struct BxSpaeter { int32_t a, b; int16_t unten; bool ding; };  // decks and things wait until the ground is painted
static void bxEgo(uint32_t jetzt) {
  const BxRad &r = bxRad;
  const BxWelt &f = BX_WELT[bxWelt];
  const float p = bxBlick - 0.12f - bxKick;
  bxEc = cosf(p); bxEs = sinf(p);
  bxEz = r.cx - sinf(r.w) * 20 * BX_GROSS; bxEh = r.cy + cosf(r.w) * 20 * BX_GROSS;
  bxEk0 = bxKurve(bxEz); bxEk1 = (bxKurve(bxEz + 4) - bxKurve(bxEz - 4)) / 8;
  auto himmel = [p](int bis) {                                // sky by the direction of each row, also upside down
    uint16_t *bild = tft.getBuffer();
    int von = -1;                                             // rows that look as before stay away from the display
    for (int y = BX_OBEN; y <= bis; y++) {
      bool neu = false;
      if (y < bis) {
        const SbF c = bxRampe[constrain((int)(127 * (1 - sinf(p + atanf((BX_EY - y) / BX_F)))), 0, 255)];
        uint16_t q[4], *z = bild + y * LCD_B;
        for (int x = 0; x < 4; x++) q[x] = frPack(c, x, y);
        for (int x = 0; x < LCD_B; x++) z[x] = q[x & 3];
        const uint32_t k = q[0] | (uint32_t)q[2] << 16;
        neu = k != bxZeile[y] || y >= bxBodenAlt;
        bxZeile[y] = k;
      }
      if (neu && von < 0) von = y;
      if (!neu && von >= 0) { tft.neu(0, von, LCD_B, y - von); von = -1; }
    }
  };
  const int i0 = (int)floorf(bxEz / 2);
  int16_t ab[220];
  int n = 0;
  for (int k = 0; k <= 330 && n < 220; k += k < 50 ? 1 : k < 130 ? 2 : 4) ab[n++] = k;
  bxUnten = LCD_H;
  if (bxEc > 0.5f) {                                          // upright: near to far, every pixel only once
    static BxSpaeter sp[280];
    int ns = 0;
    for (int j = 1; j < n; j++) {
      const int ip = min(i0 + ab[j - 1], bxI - 1), iq = min(i0 + ab[j], bxI - 1);
      if (ip == iq) break;
      for (int k = 0; k < BX_DINGE; k++) if (bxDing[k].art != BD_LEER && bxDing[k].x >= ip * 2.0f && bxDing[k].x < iq * 2.0f && ns < 280) sp[ns++] = { k, 0, (int16_t)bxUnten, true };
      if (bxT[iq & (BX_N - 1)] == BT_HOLZ && ns < 280) sp[ns++] = { ip, iq, (int16_t)bxUnten, false };
      bxUnten = min(bxUnten, max(BX_OBEN, bxEgoStueck(ip, iq, 1, true)));
    }
    himmel(bxUnten);                                          // only above the ground
    tft.neu(0, bxUnten, LCD_B, LCD_H - bxUnten);
    bxBodenAlt = bxUnten;
    for (int k = ns - 1; k >= 0; k--) {                       // far to near, each hidden as far as the ground in front of it reaches
      bxUnten = sp[k].unten;
      if (sp[k].ding) bxEgoDing(bxDing[sp[k].a], jetzt); else bxEgoStueck(sp[k].a, sp[k].b, 2, false);
    }
  } else {                                                    // turning over: far to near, behind the rider too
    bxBodenAlt = BX_OBEN;
    himmel(LCD_H);
    for (int seite = 0; seite < 2; seite++) {
      if (seite ? bxEc < -0.5f : bxEc > 0.5f) continue;
      for (int j = min(n, seite ? n : 100) - 1; j > 0; j--) {
        const int fern = min(i0 + (seite ? ab[j] : -ab[j]), bxI - 1), nah = min(i0 + (seite ? ab[j - 1] : -ab[j - 1]), bxI - 1);
        const int ip = min(fern, nah), iq = max(fern, nah);
        if (ip == iq) continue;
        bxEgoStueck(ip, iq, 3, false);
        for (auto &d : bxDing) if (d.art != BD_LEER && d.x >= ip * 2.0f && d.x < iq * 2.0f) bxEgoDing(d, jetzt);
      }
    }
  }
  bxUnten = LCD_H;
  if (r.turbo > 0) for (int i = 0; i < 6; i++) { const float w = sbZuf(0, 6.28f), a = sbZuf(60, 110); bxBalken(120 + cosf(w) * a, BX_EY + sinf(w) * a, 120 + cosf(w) * (a + 30), BX_EY + sinf(w) * (a + 30), 0.7f, SB_WEISS); }
  if (bxPhase != BX_STURZ && (r.schutz <= 0 || jetzt / 90 % 2)) bxLenker();
  if (!r.boden && r.luft > 0.15f && bxPhase == BX_FAHRT) {    // level: the bar is the bike, the line the ground where it will land
    float a;
    bxLandung(r, a);
    const float d = fabsf(bxRund(r.w - a)), y = BX_OBEN + 26, ca = cosf(a), sa = sinf(a), cw = cosf(r.w), sw = sinf(r.w);
    bxBalken(120 - 30 * ca, y + 30 * sa, 120 + 30 * ca, y - 30 * sa, 3.0f, { 0.05f, 0.06f, 0.12f });
    bxBalken(120 - 30 * ca, y + 30 * sa, 120 + 30 * ca, y - 30 * sa, 1.6f, f.kante);
    bxBalken(120 - 15 * cw, y - 8 + 15 * sw, 120 + 15 * cw, y - 8 - 15 * sw, 4.4f, { 0.05f, 0.06f, 0.12f });
    bxBalken(120 - 15 * cw, y - 8 + 15 * sw, 120 + 15 * cw, y - 8 - 15 * sw, 3.0f, d < BX_GLATT ? sbHex(0x40F070) : d < 0.6f ? sbHex(0xFFD23C) : sbHex(0xFF4040));
  }
}

// ---- Picture
static void bxHudMalen() {                                    // into sbSchicht: hearts, score, turbo, progress
  const BxWelt &w = BX_WELT[bxWelt];
  memcpy(sbSchicht, bxHudGrund, LCD_B * BX_OBEN * 2);
  for (int i = 0; i < bxHerzen; i++) sbBildFest(frHerz, 38 + i * 14, 7);
  char z[12];
  snprintf(z, sizeof(z), "%u", (unsigned)bxPunkte);
  auto text = [](const char *t, int x) { for (; *t; t++) { const SbSprite &s = frZahl[*t == 'x' ? 10 : *t - '0']; sbBildFest(s, x, 13 - s.h / 2); x += s.b - 9; } };
  int b = 9;
  for (char *c = z; *c; c++) b += frZahl[*c - '0'].b - 9;
  text(z, 128 - b / 2);
  if (bxFach > 1) { snprintf(z, sizeof(z), "x%u", bxFach); text(z, 174); }
  const float voll = bxRad.turbo > 0 ? bxRad.turbo / BX_TURBO_S : bxEnergie;
  const int bis = 30 + (int)(180 * sbG(voll)), ort = 28 + (int)(184 * sbG(bxRad.x / max(1.0f, bxZielX)));
  const bool an = bxRad.turbo > 0 || bxEnergie >= 1;
  for (int y = 26; y <= 32; y++) {
    const uint16_t c = sb565(sbMix(an ? sbHex(0xFF5A14) : sbHex(0x20A0FF), an ? sbHex(0xFFE050) : sbHex(0x60F0FF), 1 - fabsf(y - 28.5f) / 4.5f));
    for (int x = 30; x < bis; x++) sbSchicht[y * LCD_B + x] = c;
  }
  const uint16_t c = sb565(w.akzent);
  for (int y = 36; y <= 38; y++) for (int x = 28; x < ort; x++) sbSchicht[y * LCD_B + x] = c;
  for (int y = 35; y <= 40; y++) for (int x = ort - 3; x <= ort + 3; x++) if ((x - ort) * (x - ort) + (y - 37.5f) * (y - 37.5f) < 9) sbSchicht[y * LCD_B + x] = 0xFFFF;
  sbHolen(0, 0, LCD_B, BX_OBEN);
  bxHud = false;
}

static void bxBildMalen(uint32_t jetzt) {
  for (int i = 0; i < sbAltN; i++) {                          // what moved in the picture before: gone from the score area, and the rest to the display again
    const SbR &a = sbAlt[i];
    if (a.y < BX_OBEN) sbHolen(a.x, a.y, a.b, min((int)a.h, BX_OBEN - a.y));
    if (a.y + a.h > BX_OBEN) tft.neu(a.x, max((int)a.y, BX_OBEN), a.b, a.y + a.h - max((int)a.y, BX_OBEN));
  }
  sbAltN = 0;
  sbDreh = 0;
  sbKlippY = LCD_H;
  if (bxHud) bxHudMalen();
  if (bxSicht) bxEgo(jetzt); else bxSeite(jetzt);
  sbFunkenMalen();
  sbPunkteMalen(jetzt);
  sbAnsageMalen(jetzt);
}

// ---- Rules
static void bxPhaseSetzen(uint8_t p) {
  bxPhase = p;
  bxSeit = millis();
  const uint8_t licht = p == BX_ENDE ? 12 : p == BX_ZIEL ? 17 : 2;
  if (rennPhase != licht) { rennPhase = licht; rennSeit = bxSeit; }
  bxHud = true;
}
static float bxOrtX() { return bxSicht ? LCD_B / 2 : bxRad.x - bxKamX + 10; }             // where points and sparks appear
static float bxOrtY() { return bxSicht ? 196 : BX_LINIE - (bxRad.y - bxKamY); }
static void bxZaehlen(float n, bool zeigen, float hoch = 40) {
  n *= bxFach;
  bxPunkte = min((uint32_t)9999990, bxPunkte + (uint32_t)n);
  if (zeigen) sbPunkteZeigen(bxOrtX(), bxOrtY() - hoch, (uint32_t)n);
  bxHud = true;
}
static void bxLaden(float e) {                                // fill the turbo
  if (bxRad.turbo > 0) return;
  const bool vor = bxEnergie >= 1;
  bxEnergie = min(1.0f, bxEnergie + e);
  if (!vor && bxEnergie >= 1) klang(KL_RETTUNG, 200);
  bxHud = true;
}
static void bxTrick(const char *name, float n, float energie) {
  if (bxUhr < bxFachBis) bxFach = min(bxFach + 1, 5); else bxFach = 1;
  bxFachBis = bxUhr + 7;
  bxZaehlen(n, true, 52);
  bxLaden(energie);
  if (name) sbAnsage(name, 88, 800, SB_WEISS, BX_WELT[bxWelt].akzent, BX_WELT[bxWelt].akzent * 0.5f, 17);
}
static void bxStuerzen(bool nass) {
  BxRad &r = bxRad;
  bxHerzen--;
  bxFach = 1; bxFachBis = 0; bxNass = nass;
  rennBummSeit = millis() | 1;
  klang(KL_SCHLAG); klang(KL_VERLOREN, 200);
  sbFunken(bxOrtX(), bxOrtY() - (nass ? 0 : 14), 18, 180, nass ? (bxWelt == 2 ? sbHex(0xFFB040) : sbHex(0x80D8FF)) : sbHex(0xFFC040), 0.8f, 3.2f);
  bxWackel = 0.35f;
  if (r.boden) { r.cx = r.x; r.cy = r.y + BX_SP; }
  r.vy = nass ? -50 : 140; r.vx = nass ? 20 : 50;
  r.boden = false; r.turbo = 0; r.pose = 0;
  bxPhaseSetzen(BX_STURZ);
}
static void bxAufstehen() {                                   // on at the next flat piece of dirt, invulnerable for a moment
  BxRad &r = bxRad;
  float x = r.x + 40, a;
  for (int n = 0; n < 150; n++, x += 4) {
    bxRad.x = x; bxPlan();
    if (bxTyp(x - 20) == BT_ERDE && bxTyp(x + 20) == BT_ERDE && bxTyp(x) == BT_ERDE && fabsf(bxHoehe(x + 16) - bxHoehe(x - 16)) < 3) break;
  }
  r.x = x; r.y = bxGrund(x, a);
  r.w = a; r.om = r.vyB = r.duck = r.pose = r.puffer = r.luft = r.dreh = r.fall = r.ruhe = 0;
  r.boden = true;
  r.v = bxTempo();
  r.cx = r.x; r.cy = r.y + BX_SP;
  r.schutz = 2.0f;
  bxPhaseSetzen(BX_FAHRT);
}
static void bxKameraSetzen() {
  float a;
  bxKamX = bxRad.cx - BX_ICH;
  bxKamY = bxGrund(bxRad.x, a) - 6;
  bxBlick = bxRad.w; bxKick = 0;
}
static void bxEtappeAnfangen() {
  bxWeltBauen((bxEtappe - 1) % 4);
  for (auto &d : bxDing) d.art = BD_LEER;
  for (auto &k : sbFunke) k.rest = 0;
  BxRad &r = bxRad;
  r = BxRad();
  bxI = -80; bxNiv = 58; bxLetzter = 255; bxBogenDa = bxFlach = false;
  bxFreiAlt = bxBodenAlt = BX_OBEN;
  bxZielX = 5200 + 300.0f * min((int)bxEtappe - 1, 8);        // about 32 s
  bxZug(220, 0, 0, BT_HOLZ, 0); bxZug(120, -58, 1, BT_HOLZ, 0); bxZug(130, 0);          // start tower and roll-in
  bxDazu(BD_FAHNE, 62, 58);
  r.x = 34; r.boden = true; r.v = 40;
  float a;
  r.y = bxGrund(r.x, a); r.cx = r.x; r.cy = r.y + BX_SP;
  bxPlan();
  bxKameraSetzen();
  bxFach = 1;
  sbRingFarbe(BX_WELT[bxWelt].ring);
  bxPhaseSetzen(BX_FAHRT);
  char z[14];
  snprintf(z, sizeof(z), "STAGE %u", bxEtappe);
  sbAnsage(z, 100, 1500, SB_WEISS, BX_WELT[bxWelt].akzent, BX_WELT[bxWelt].akzent * 0.5f, 22);
}

static void bxTurbo() {
  if (bxPhase != BX_FAHRT || !bxRad.boden) return;
  if (bxEnergie >= 1 && bxRad.turbo <= 0) {
    bxEnergie = 0; bxRad.turbo = BX_TURBO_S; bxHud = true;
    klang(KL_ABSCHUSS);
    sbAnsage("TURBO!", 88, 800, { 1, 1, 0.7f }, { 1, 0.45f, 0.1f }, { 0.8f, 0.2f, 0 }, 20);
  } else { klang(KL_SPUR, 220, 512); klang(KL_SPUR, 160, 480); }       // bell
}

static void bxMelden(int m) {                                 // sound, sparks and points for what bxFahren reports
  BxRad &r = bxRad;
  const BxWelt &w = BX_WELT[bxWelt];
  const float x = bxOrtX() - 10, y = bxOrtY();
  if (m & BM_POP) klang(KL_SCHLEUDER, 150, 300);
  if (!(m & BM_LAND)) return;
  const float weit = (r.x - r.abX) / 20;                      // meters
  if (r.luft < 0.3f) return;
  const bool rauh = r.dw > 0.6f, glatt = r.dw < BX_GLATT && r.landA < -0.12f && r.luft > 0.45f;
  klang(KL_SCHLAEGER, rauh ? 220 : 130, rauh ? 150 : 190);
  sbFunken(x, y, rauh ? 9 : 5, rauh ? 120 : 70, w.erde + SbF{ 0.25f, 0.25f, 0.25f }, 0.35f, 2.4f);
  bxKick = min(0.12f, r.luft * 0.1f);
  if (rauh) {                                                 // wobble: speed and combo are gone
    r.v *= 0.8f; bxWackel = 0.25f; bxFach = 1; bxFachBis = 0; bxHud = true;
    r.trickS = 0; r.salti = 0;
    return;
  }
  const bool trick = r.trickS > 0.2f;
  if (r.salti) {
    klang(KL_REIHE, 230, 256 + 40 * abs(r.salti));
    bxTrick(trick ? "SUPER FLIP!" : abs(r.salti) > 1 ? "DOUBLE FLIP!" : r.salti > 0 ? "BACKFLIP!" : "FRONTFLIP!", (trick ? 200.0f : 100.0f) * abs(r.salti) + (trick ? 100 * r.trickS : 0), 0.34f);
    sbFunken(x, y - 20, 10, 140, w.akzent);
  } else if (trick) {
    static const char *NAME[3] = { "SUPERMAN!", "NO HANDER!", "BARSPIN!" };
    klang(KL_REIHE, 200, 300);
    bxTrick(NAME[bxTrickNr % 3], 60 + 100 * r.trickS, 0.25f);
  }
  if (trick) bxTrickNr++;
  if (glatt) {                                                // wheels match the downhill: keeps the flow
    r.v = min(r.v + 20, 1.25f * bxTempo());
    klang(KL_FANG, 150, 384);
    if (!r.salti && !trick) bxTrick("SMOOTH!", 30, 0.12f); else { bxZaehlen(30, false); bxLaden(0.12f); }
  }
  if (weit >= 6) bxZaehlen(5 * (int)weit, !glatt && !r.salti && !trick);
  r.trickS = 0; r.salti = 0;
}
static void bxEinsammeln() {
  const BxRad &r = bxRad;
  for (auto &d : bxDing) {
    if (d.art != BD_MUENZE && d.art != BD_HERZ) continue;
    if (fabsf(r.cx - d.x) > 22 || fabsf(r.cy + 6 - d.y) > 30) continue;
    const uint8_t a = d.art;
    d.art = BD_LEER;
    const float x = bxSicht ? LCD_B / 2 : d.x - bxKamX, y = bxSicht ? 170 : BX_LINIE - (d.y - bxKamY);
    if (a == BD_MUENZE) {
      static const uint16_t L[8] = { 256, 287, 322, 341, 384, 431, 483, 512 };
      bxLeiter = bxUhr < bxMuenzBis ? min(bxLeiter + 1, 7) : 0;
      bxMuenzBis = bxUhr + 0.8f;
      klang(KL_STEIN, 150, L[bxLeiter]);
      bxZaehlen(10, false);
      bxLaden(0.02f);
      sbFunken(x, y, 3, 70, { 1, 0.85f, 0.3f }, 0.3f, 2);
      continue;
    }
    klang(KL_FANG);
    sbFunken(x, y, 12, 140, sbHex(0xFF4060));
    if (bxHerzen < 3) bxHerzen++; else bxZaehlen(100, true);
    bxHud = true;
    sbAnsage("HEART!", 88, 800, SB_WEISS, sbHex(0xFF4060), sbHex(0xFF4060) * 0.5f, 17);
  }
}

// ---- Flow: the start panel is the one of the bike course (fahrrad.h)
static void bxStarten() {
  bxEtappe = 1; bxPunkte = 0; bxHerzen = 3; bxMeter = 0; bxTrickNr = 0;
  bxUhr = bxRest = bxEnergie = bxFachBis = bxMuenzBis = bxPumpBis = bxWackel = 0;
  bxNeuRekord = false;
  bxNeu = 0;
  bxFingerL = false;
  sbMessNeu();
  klang(KL_START);
  bxEtappeAnfangen();
  bxBildSeit = millis();
}
static void bxLaden() {                                      // best score and view, once
  static bool da = false;
  if (da) return;
  da = true;
  bxRekord = nvs.isKey("bmxbest") ? nvs.getUInt("bmxbest", 0) : 0;
  bxSicht = nvs.isKey("bmxsicht") ? nvs.getUChar("bmxsicht", 0) & 1 : 0;
}
static uint32_t bmxRekord() { bxLaden(); return bxRekord; }
static bool bmxEgo() { bxLaden(); return bxSicht; }
static void bmxSichtWechseln() {
  bxLaden();
  bxSicht ^= 1;
  nvs.putUChar("bmxsicht", bxSicht);
  klang(KL_BLAETTERN);
}
static void bmxStarten() {                                    // red button on the bike panel
  bxLaden();
  if (!bxWeltBauen(0)) { blitz(BLITZ_FEHLER); return; }
  anzeige = ANZ_BMX;
  aktivSeit = millis();
  bxAuto = false;
  bxStarten();
}
static void bmxTaste(uint8_t neu) {
  if (bxPhase == BX_ENDE) { if (millis() - bxSeit > 700) { bxAuto = false; bxStarten(); } return; }
  if (neu & T_GRUEN) bxNeu = 1;
  if (neu & T_WEISS) bxTurbo();
}
static void bmxGeste(uint8_t, int, int) {
  if (bxPhase == BX_ENDE && millis() - bxSeit > 700) { bxAuto = false; bxStarten(); }
}
// web: the game rides alone, sicht 0 = from the side, 1 = rider view, else as it is
static void bmxDemo(bool an, int sicht) {
  if (!an) { if (anzeige == ANZ_BMX) zeigeFahrrad(); return; }
  if (anzeige != ANZ_FAHRRAD && anzeige != ANZ_BMX) zeigeFahrrad();
  if (anzeige != ANZ_FAHRRAD && anzeige != ANZ_BMX) return;
  bmxStarten();
  if (anzeige != ANZ_BMX) return;
  if (sicht == 0 || sicht == 1) bxSicht = sicht;
  bxAuto = true;
}

static void bxVorbei(uint32_t jetzt) {
  logbuch.printf("BMX: %u points, stage %u, %u meters%s\n", (unsigned)bxPunkte, bxEtappe, (unsigned)(bxMeter / 20), bxAuto ? " (demo)" : "");
  bxNeuRekord = !bxAuto && bxPunkte > bxRekord;
  if (bxNeuRekord) { bxRekord = bxPunkte; nvs.putUInt("bmxbest", bxRekord); }
  bxPhaseSetzen(BX_ENDE);
  rennSchild = false;
  aktivSeit = jetzt;
  sbAnsageSeit = 0;
  bxBildMalen(jetzt);
  sbAltN = 0;
  sbEndeTafel(bxPunkte, bxRekord, bxNeuRekord, BX_WELT[bxWelt].akzent);
  klang(bxNeuRekord ? KL_REKORD : KL_ENDE);
}

static void bmxUpdate() {
  const uint32_t jetzt = millis();
  if (anzeige != ANZ_BMX || jetzt - bxBildSeit < BX_BILD_MS) return;
  const float dt = min(0.08f, (jetzt - bxBildSeit) / 1000.0f);     // the display takes its time: the game keeps its speed
  bxBildSeit = jetzt;
  if (bxPhase == BX_ENDE) return;
  const uint32_t t0 = micros();
  BxRad &r = bxRad;
  bxUhr += dt;
  const float vorX = r.cx, vorKamX = bxKamX, vorKamY = bxKamY;

  uint8_t taste = (bxNeu ? 1 : 0) | (tastenJetzt & T_GRUEN ? 2 : 0) | (tastenJetzt & T_ROT ? 4 : 0) | (tastenJetzt & T_WEISS ? 8 : 0);
  if (tpUnten) {
    const bool links = tpY >= 110 && tpX < MITTE_X;
    if (links && !bxFingerL) taste |= 1;
    taste |= tpY < 110 ? 8 : links ? 2 : 4;
    bxFingerL = links;
  } else bxFingerL = false;
  bxNeu = 0;
  if (bxAuto) { static bool gruen = false; const uint8_t t = bxSelbst(r); taste = t | ((t & 2) && !gruen ? 1 : 0); gruen = t & 2; aktivSeit = jetzt; }
  if (bxPhase == BX_ZIEL) taste = 0;

  if (bxPhase == BX_STURZ) {                                  // tumble or sink
    r.vy -= BX_G * dt;
    r.cx += r.vx * dt; r.cy += r.vy * dt;
    const float g = bxHoehe(r.cx) + (bxNass ? -40 : BX_SP * 0.6f);
    if (r.cy < g) { r.cy = g; r.vy = 0; r.vx *= 1 - min(1.0f, 6 * dt); }
    r.w += ((bxNass ? -0.5f : 1.45f) - r.w) * min(1.0f, dt * 8);
    r.x = r.cx; r.y = r.cy - BX_SP * 0.6f;
    if (jetzt - bxSeit > 1100) { if (bxHerzen) bxAufstehen(); else { bxVorbei(jetzt); return; } }
  } else {
    for (bxRest += dt; bxRest >= 0.004f; bxRest -= 0.004f) {
      const int m = bxFahren(r, taste, bxPhase == BX_ZIEL ? 110 : bxTempo(), 0.004f);
      taste &= ~1;
      if (m & (BM_POP | BM_LAND)) bxMelden(m);
      if (m & (BM_STURZ | BM_WASSER)) { bxStuerzen(m & BM_WASSER); break; }
    }
    if (taste & 1) bxNeu = 1;                                 // frame too short for a step: keep the press
  }

  bxRollt += (r.cx - vorX) / (8 * BX_GROSS);
  if (r.boden && r.duck < 0.3f && bxPhase != BX_STURZ) bxTritt += (r.cx - vorX) * 0.05f;
  if (bxPhase == BX_FAHRT) {
    const float weg = max(0.0f, r.cx - vorX);
    if ((int)(bxMeter / 20) != (int)((bxMeter + weg) / 20)) { bxPunkte += bxFach; bxHud = true; }    // one point per meter
    bxMeter += weg;
    bxEinsammeln();
    float a;
    bxGrund(r.x, a);
    if (r.boden && r.duck > 0.5f && a < -0.15f && bxUhr > bxPumpBis) {                               // pumping pays
      bxPumpBis = bxUhr + 0.16f;
      klang(KL_HART, 50, 300);
      bxLaden(0.012f);
      sbFunken(bxOrtX() - 24, bxOrtY(), 2, 60, BX_WELT[bxWelt].erde + SbF{ 0.3f, 0.3f, 0.3f }, 0.3f, 2.2f);
    }
    if (bxFach > 1 && bxUhr > bxFachBis) { bxFach = 1; bxHud = true; }
    if (r.turbo > 0) bxHud = true;
    rennTempo = (uint8_t)constrain((r.v - 90) * 1.5f, 0.0f, 255.0f);
    rennSchild = bxEnergie >= 1;                              // white blinks: turbo ready
    bxPlan();
    if (r.x > bxZielX + 36) {
      bxZaehlen(200 + 100 * bxHerzen, false);
      r.turbo = 0; r.schutz = 0;
      bxPhaseSetzen(BX_ZIEL);
      rennSchild = false;
      sbAnsage("FINISH!", 100, 1800, { 1, 1, 0.8f }, { 0.4f, 1, 0.5f }, { 0.05f, 0.5f, 0.2f }, 22);
      klang(KL_LEVEL);
    }
  }
  if (bxPhase == BX_ZIEL) {
    if (esp_random() % 5 == 0) sbFunken(sbZuf(30, 210), sbZuf(70, 170), 8, 150, BO_FARBE[1 + esp_random() % 7], 0.8f, 3.2f);
    if (jetzt - bxSeit > 2100) { bxEtappe++; bxEtappeAnfangen(); bxBildSeit = millis(); return; }
  }

  // camera: ahead of the bike, at the height of the ground here and ahead, never losing the bike
  float a;
  const float hier = bxGrund(r.x, a);
  float ziel = min(0.5f * hier + 0.5f * bxHoehe(r.x + 120), hier + 36) - 6;
  ziel = max(ziel, r.y - 108);
  bxKamX = r.cx - BX_ICH;
  bxKamY += (ziel - bxKamY) * min(1.0f, dt * 5);
  if (r.boden) { bxBlick -= 6.28318f * lroundf((bxBlick - r.w) / 6.28318f); bxBlick += (r.w - bxBlick) * min(1.0f, dt * 10); } else bxBlick = r.w;
  bxKick = max(0.0f, bxKick - dt * 0.7f);
  if (!bxSicht) {
    for (auto &k : sbFunke) { k.x -= bxKamX - vorKamX; k.y += bxKamY - vorKamY; }
    for (auto &p : sbPunkte) p.x -= (bxKamX - vorKamX) * 0.3f;
  }
  sbFunkenWeiter(dt);
  bxWackel = max(0.0f, bxWackel - dt);
  const float echtX = bxKamX, echtB = bxBlick;
  if (bxWackel > 0) { bxKamX += 4 * sinf(bxWackel * 70) * bxWackel / 0.35f; bxBlick += 0.03f * sinf(bxWackel * 70) * bxWackel / 0.35f; }
  bxBildMalen(jetzt);
  bxKamX = echtX; bxBlick = echtB;
  sbMessen("BMX", micros() - t0);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
