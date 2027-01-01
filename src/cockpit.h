// Cockpit: racing against the clock, seen from the driver's seat
//   panel   the one of the racing game (main.cpp): the red start button
//   drive   green = one lane to the left, red = one lane to the right; one click too many
//           leads onto the shoulder, which slows the car down
//           white = wipers when the windscreen is dirty, else horn: the car ahead makes way
//           finger: left half = left, right half = right, top = white
// The car accelerates by itself. One race is five stages, what counts is the time: best time in NVS "cockzeit"
// (tenths of a second). Running into a car costs speed, not a life. On the road: puddles splash mud onto
// the windscreen, a bolt gives turbo, a shield takes the next crash.
// The track is a chain of pieces with a bend and a height each, built piece by piece in ckStueck().
// ckSchritt() is all the driving. The picture: road from near to far, every row once, then things and cars
// from far to near. Sky and dashboard stand still, so only the rows between them go to the display.
// Web: /api/cmd?do=demo&n=2 lets it drive alone.

#pragma once
#include "fahrrad.h"                   // strokes, digits
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define CK_KOPF    38                  // time and the like above, on the sky
#define CK_HOR     126                 // row of the horizon on level road
#define CK_BAND    238                 // from here the edge of the dashboard and the wheel cover the road
#define CK_BODEN   254                 // from here on only dashboard
#define CK_F       160.0f              // focal length
#define CK_AUGE    26.0f               // eye above the road
#define CK_BREIT   40.0f               // half width of the road
#define CK_SPUR    27.0f               // from lane to lane
#define CK_LANG    10.0f               // length of a piece
#define CK_N       512                 // pieces kept
#define CK_WEIT    140                 // pieces seen ahead
#define CK_AUTOS   12
#define CK_ETAPPEN 5                   // stages of a race
#define CK_STREIF  16.0f               // width of the shoulder beside the curb
#define CK_RAND    51.0f               // there the car drives on the shoulder
#define CK_QUER    95.0f               // speed sideways when changing lanes
#define CK_TURBO_S 3.0f
#define CK_WISCH_S 0.7f                // the wiper: over and back
#define CK_DRECK   10
#define CK_BILD_MS 15
#define CK_FERN_H  24                  // height of the far band
#define CK_ALT     64

enum CkPhase : uint8_t { CK_FAHRT = 1, CK_ZIEL = 3, CK_ENDE };
enum CkFund : uint8_t { CF_LEER, CF_BLITZ, CF_SCHILD, CF_PFUETZE, CF_BOGEN };
enum CkDing : uint8_t { CD_LEER, CD_A, CD_B, CD_PFEIL_R, CD_PFEIL_L };
struct CkTeil  { float kurve, y; uint8_t links, rechts, fund; int8_t fundX; };       // bend (sideways per piece, more each piece), height, things
struct CkWagen { bool da, gezaehlt, laster; uint8_t farbe; int8_t blink; float ort, x, zielX, flucht, raus; };
struct CkIch   { float ort, x, v, lenk, schutz, turbo; int8_t spur; };     // piece, sideways from the middle, speed, wheel -1..1, lane -1..1 or shoulder -2, 2
struct CkBild  { SbSprite st[4]; float breit = 0; };          // full size, half, quarter, eighth; width on the road
struct CkFleck { float x, y, r; bool da; };                  // mud on the windscreen

struct CkWelt { SbF oben, unten, gras, bahn, rand, rand2, strich, fern, dunst, ring; bool nacht; };
static const CkWelt CK_WELT[5] = {
  { sbHex(0x2F8FF0), sbHex(0xD6F1FF), sbHex(0x58B046), sbHex(0x686A74), sbHex(0xE03434), sbHex(0xF4F4F4), sbHex(0xFFFFFF), sbHex(0x6FB6A0), sbHex(0xCFEAF2), sbHex(0x30C040), false },   // meadow
  { sbHex(0x1496D8), sbHex(0xFFE8C0), sbHex(0xE1B566), sbHex(0x796254), sbHex(0xCD5F28), sbHex(0xFAE1AA), sbHex(0xFFEBAA), sbHex(0xC8744C), sbHex(0xFFE2BC), sbHex(0xFF8020), false },   // desert
  { sbHex(0x4A90E0), sbHex(0xE8F4FF), sbHex(0xE6EEF8), sbHex(0x707C90), sbHex(0x2C5CC8), sbHex(0xFFFFFF), sbHex(0xFFFFFF), sbHex(0xA8C0E0), sbHex(0xE4F0FC), sbHex(0x60C0FF), false },   // snow
  { sbHex(0x18A0E8), sbHex(0xFFF0C8), sbHex(0xF0D890), sbHex(0x5C5E68), sbHex(0x14A5AA), sbHex(0xFFFFFF), sbHex(0xFFFFFF), sbHex(0x2890D0), sbHex(0xFFF0D0), sbHex(0x20D0C0), false },   // beach
  { sbHex(0x060824), sbHex(0x3A2268), sbHex(0x101E2C), sbHex(0x2A2C3E), sbHex(0x80202C), sbHex(0x8A8AA0), sbHex(0xC8C8A0), sbHex(0x14143A), sbHex(0x2A1C50), sbHex(0x8020FF), true } };  // city at night

static CkTeil  *ckTeil = nullptr;
static CkWagen  ckWagen[CK_AUTOS];
static CkIch    ckIch;
static CkFleck  ckDreck[CK_DRECK];
static CkBild   ckAutoB[10], ckDingB[2], ckPfeilB, ckBlitzB, ckSchildB, ckPfuetzB;
static SbSprite ckVorn, ckBrett, ckDoppelB;                   // edge of the dashboard with the wheel, the dashboard below, colon of the time
static uint16_t *ckHudGrund = nullptr;                        // sky under the time
static uint16_t ckLuft[4][LCD_H];                             // sky and far ground per row, four columns of dither
static uint8_t  ckFern[256];                                  // heights of the far band, repeats
static uint8_t  ckPhase = CK_ENDE, ckWelt = 255, ckLetzter = 255;
static int8_t   ckFrei = 9;
static uint8_t  ckFinger = 0;                                 // where the finger lies: 1 left, 2 right, 3 top
static uint16_t ckEtappe = 1;
static uint32_t ckRekord = 0, ckSeit = 0, ckBildSeit = 0, ckBilder = 0, ckLos = 0;
static int      ckI = 0, ckZiel = 0, ckAnfang = 0, ckFundAb = 0, ckBarAlt = -1, ckSekAlt = -1, ckSchubAlt = 1 << 30;
static float    ckNiv = 0, ckUhr = 0, ckZeit = 0, ckKlickAb = 0, ckRest = 0, ckWackel = 0, ckSchub = 0, ckGewinn = 0, ckAbstand = 20, ckGrasBis = 0, ckWisch = 0, ckDreckSeit = 0;
static float    ckLenkAlt = 9, ckTachoAlt = 9, ckTurboAlt = 9;
static bool     ckNeuRekord = false, ckHud = true, ckSelbstAn = false, ckBrettNeu = true, ckDa = false, ckSchildDa = false;

static inline CkTeil &ckT(int i) { return ckTeil[i & (CK_N - 1)]; }
static float ckTempo() { return min(330.0f, 190 + 18.0f * (ckEtappe - 1)); }
static float ckKurveMax() { return 15.8f / ckTempo(); }       // the faster, the wider the bends
static uint32_t ckZehntel() { return (uint32_t)(ckZeit * 10); }
static void ckZeitText(char *z, size_t n, uint32_t zehntel) { snprintf(z, n, "%u:%02u.%u", (unsigned)(zehntel / 600), (unsigned)(zehntel / 10 % 60), (unsigned)(zehntel % 10)); }

// ---- Track
static void ckSetz(float kurve, float y) {                    // next piece at the end
  CkTeil &t = ckT(ckI);
  t = { kurve, y, CD_LEER, CD_LEER, CF_LEER, 0 };
  if (fabsf(kurve) > 0.45f * ckKurveMax() && ckI % 6 == 0) {  // arrows on the outside of a bend
    if (kurve > 0) t.links = CD_PFEIL_R; else t.rechts = CD_PFEIL_L;
  } else if (ckI % 5 == 0) {
    const uint8_t art = esp_random() % 3 ? CD_A : CD_B;
    if ((ckI / 5) & 1) t.links = art; else t.rechts = art;
  }
  if (ckI == ckZiel) t.fund = CF_BOGEN;
  else if (ckI < ckZiel - 10 && ckI >= ckFundAb) {            // now and then something lies in a lane, mostly a puddle
    const uint32_t z = esp_random() % 10;
    t.fund = z < 5 ? CF_PFUETZE : z < 8 ? CF_BLITZ : CF_SCHILD;
    t.fundX = (int8_t)(((int)(esp_random() % 3) - 1) * CK_SPUR);
    ckFundAb = ckI + 34 + esp_random() % 36;
  }
  ckI++;
}
// n pieces: the bend comes and goes softly, the height changes by dh in an S
static void ckZug(int n, float kurve, float dh) {
  const float y0 = ckNiv;
  for (int k = 0; k < n; k++) {
    const float t = (k + 0.5f) / n;
    ckSetz(kurve * sbStufe(0, 0.3f, t) * (1 - sbStufe(0.7f, 1, t)), y0 + dh * sbStufe(0, 1, t));
  }
  ckNiv = y0 + dh;
}
static void ckStueck() {
  const float km = ckKurveMax() * sbZuf(0.55f, 1.0f) * ((esp_random() & 1) ? 1.0f : -1.0f);
  uint8_t art;
  do art = esp_random() % 6; while (art == ckLetzter);
  ckLetzter = art;
  switch (art) {
    case 0: ckZug((int)sbZuf(24, 40), 0, ckNiv > 60 ? -min(ckNiv, 70.0f) : 0); break;      // straight, down again after a climb
    case 1: ckZug((int)sbZuf(50, 80), km, 0); break;                                       // bend
    case 2: ckZug(44, km, 0); ckZug(8, 0, 0); ckZug(44, -km, 0); break;                    // S
    case 3: ckZug(70, km, sbZuf(50, 80)); ckZug(24, 0, 0); break;                          // bend that climbs
    case 4: ckZug(36, 0, 34); ckZug(36, 0, -34); break;                                    // crest
    default: ckZug(34, 0, -30); ckZug(34, 0, 30);                                          // dip
  }
}
static void ckPlan() {
  while (ckI < (int)ckIch.ort + CK_WEIT + 8) { if (ckI > ckZiel) ckZug(20, 0, 0); else ckStueck(); }
}

// ---- Sprites: painted without soft edges in 0..1 both ways, nine samples per pixel smooth them
static float ckForm = 1;                                      // width / height of the sprite being painted
static SbF   ckLack;                                          // paint of the car being painted
static bool  ckLasterJetzt = false;
static inline bool ckEll(float u, float v, float cu, float cv, float ru, float rv) { const float a = (u - cu) / ru, b = (v - cv) / rv; return a * a + b * b < 1; }
static inline bool ckBox(float u, float v, float u0, float v0, float u1, float v1) { return u >= u0 && u < u1 && v >= v0 && v < v1; }
static bool ckRund(float u, float v, float u0, float v0, float u1, float v1, float r) {      // box with round corners, r in widths
  if (!ckBox(u, v, u0, v0, u1, v1)) return false;
  const float rv = r * ckForm, du = max(max(u0 + r - u, u - (u1 - r)), 0.0f), dv = max(max(v0 + rv - v, v - (v1 - rv)), 0.0f) / ckForm;
  return du * du + dv * dv <= r * r;
}
static bool ckVieleck(float u, float v, const float *p, int n) {      // inside a shape of n corners
  bool drin = false;
  for (int i = 0, j = n - 1; i < n; j = i++) {
    const float ui = p[2 * i], vi = p[2 * i + 1], uj = p[2 * j], vj = p[2 * j + 1];
    if ((vi > v) != (vj > v) && u < (uj - ui) * (v - vi) / (vj - vi) + ui) drin = !drin;
  }
  return drin;
}
static const SbFA CK_NICHTS = { { 0, 0, 0 }, 0 };

static SbFA ckMalAuto(float u, float v) {                     // car or truck from behind
  const SbF f = ckLack, dunkel = f * 0.62f, hell = sbMix(f, SB_WEISS, 0.32f);
  if (ckRund(u, v, 0.05f, 0.74f, 0.95f, 0.84f, 0.03f)) return { { 0.16f, 0.17f, 0.20f }, 1 };                  // bumper
  if (ckRund(u, v, 0.38f, 0.56f, 0.62f, 0.66f, 0.02f)) return { { 0.96f, 0.96f, 0.92f }, 1 };                  // plate
  if (ckRund(u, v, 0.09f, 0.52f, 0.28f, 0.64f, 0.03f) || ckRund(u, v, 0.72f, 0.52f, 0.91f, 0.64f, 0.03f)) return { { 1.0f, 0.2f, 0.16f }, 1 };   // tail lights
  if (ckLasterJetzt) {
    if (ckBox(u, v, 0.492f, 0.10f, 0.508f, 0.60f)) return { dunkel, 1 };
    if (ckBox(u, v, 0.14f, 0.10f, 0.86f, 0.60f)) return { f * (1.05f - 0.25f * v), 1 };
    if (ckRund(u, v, 0.08f, 0.04f, 0.92f, 0.86f, 0.05f)) return { hell * (1.0f - 0.2f * v), 1 };
  } else {
    if (ckRund(u, v, 0.06f, 0.36f, 0.94f, 0.47f, 0.05f)) return { hell, 1 };                                   // shoulder
    if (ckRund(u, v, 0.21f, 0.15f, 0.79f, 0.42f, 0.08f))                                                       // rear window with a glint
      return { sbMix({ 0.10f, 0.15f, 0.26f }, { 0.45f, 0.6f, 0.8f }, 0.6f * sbG((u + 0.8f * v - 0.72f) * 6) * sbG((0.86f - u - 0.8f * v) * 6)), 1 };
    if (ckRund(u, v, 0.16f, 0.10f, 0.84f, 0.50f, 0.12f)) return { dunkel, 1 };                                 // roof
    if (ckRund(u, v, 0.06f, 0.36f, 0.94f, 0.88f, 0.10f)) return { f * (1.1f - 0.45f * (v - 0.36f)), 1 };       // body
  }
  if (ckRund(u, v, 0.10f, 0.70f, 0.26f, 0.96f, 0.03f) || ckRund(u, v, 0.74f, 0.70f, 0.90f, 0.96f, 0.03f)) return { { 0.07f, 0.07f, 0.09f }, 1 };   // tyres
  if (ckEll(u, v, 0.5f, 0.91f, 0.48f, 0.09f)) return { { 0, 0, 0 }, 0.35f };                                    // shadow
  return CK_NICHTS;
}
static SbFA ckMalBaum(float u, float v) {
  if (ckEll(u, v, 0.44f, 0.27f, 0.28f, 0.21f)) return { sbHex(0x52B24A) * (1.1f - 0.5f * v), 1 };
  if (ckEll(u, v, 0.5f, 0.35f, 0.42f, 0.33f)) return { sbHex(0x2C8A40) * (1.15f - 0.6f * v), 1 };
  if (ckBox(u, v, 0.44f, 0.55f, 0.56f, 1)) return { sbHex(0x7A4E28) * (u < 0.49f ? 1.15f : 0.85f), 1 };
  return CK_NICHTS;
}
static SbFA ckMalBusch(float u, float v) {
  if (ckEll(u, v, 0.34f, 0.46f, 0.24f, 0.30f)) return { sbHex(0x62BE50), 1 };
  if (ckEll(u, v, 0.5f, 0.64f, 0.48f, 0.36f)) return { sbHex(0x36963E) * (1.2f - 0.5f * v), 1 };
  return CK_NICHTS;
}
static SbFA ckMalKaktus(float u, float v) {
  const bool da = ckRund(u, v, 0.40f, 0.05f, 0.60f, 1.2f, 0.10f) || ckRund(u, v, 0.08f, 0.30f, 0.26f, 0.62f, 0.09f) || ckBox(u, v, 0.17f, 0.50f, 0.50f, 0.62f)
               || ckRund(u, v, 0.74f, 0.18f, 0.92f, 0.50f, 0.09f) || ckBox(u, v, 0.50f, 0.38f, 0.83f, 0.50f);
  if (!da) return CK_NICHTS;
  return { ckBox(u, v, 0.45f, 0.10f, 0.49f, 0.95f) ? sbHex(0x6CC07C) : sbHex(0x3C9458) * (u > 0.55f ? 0.8f : 1.0f), 1 };
}
static SbFA ckMalFels(float u, float v) {
  if (ckEll(u, v, 0.36f, 0.50f, 0.26f, 0.34f)) return { sbHex(0xD89060) * (1.25f - 0.6f * v), 1 };
  if (ckEll(u, v, 0.5f, 0.74f, 0.5f, 0.28f) || ckEll(u, v, 0.62f, 0.55f, 0.3f, 0.4f)) return { sbHex(0xB06840) * (1.2f - 0.55f * v), 1 };
  return CK_NICHTS;
}
static SbFA ckMalTanne(float u, float v) {
  const float a = fabsf(u - 0.5f);
  for (int k = 0; k < 3; k++) {                               // three tiers, snow on each
    const float v0 = 0.02f + 0.24f * k, v1 = v0 + 0.40f;
    if (v >= v0 && v < v1 && a < (v - v0) / (v1 - v0) * (0.22f + 0.13f * k)) return { v < v0 + 0.11f ? sbHex(0xF4FAFF) : sbHex(0x1E6E50) * (1.15f - 0.5f * (v - v0)), 1 };
  }
  if (ckBox(u, v, 0.45f, 0.86f, 0.55f, 1)) return { sbHex(0x6A4428), 1 };
  return CK_NICHTS;
}
static SbFA ckMalSchneemann(float u, float v) {
  if (ckBox(u, v, 0.36f, 0.02f, 0.64f, 0.14f) || ckBox(u, v, 0.26f, 0.12f, 0.74f, 0.16f)) return { { 0.1f, 0.1f, 0.14f }, 1 };         // hat
  if (ckEll(u, v, 0.58f, 0.27f, 0.13f, 0.025f)) return { sbHex(0xFF8A20), 1 };                                                         // carrot
  if (ckEll(u, v, 0.42f, 0.22f, 0.04f, 0.024f) || ckEll(u, v, 0.58f, 0.22f, 0.04f, 0.024f)) return { { 0.08f, 0.08f, 0.1f }, 1 };
  if (ckEll(u, v, 0.5f, 0.26f, 0.24f, 0.14f) || ckEll(u, v, 0.5f, 0.50f, 0.34f, 0.19f) || ckEll(u, v, 0.5f, 0.79f, 0.46f, 0.22f))
    return { sbMix(sbHex(0xFFFFFF), sbHex(0xB4C8E6), sbG((u - 0.45f) * 1.6f + (v - 0.5f) * 0.3f)), 1 };
  return CK_NICHTS;
}
static SbFA ckMalPalme(float u, float v) {
  const float m = fabsf(u - 0.5f);
  if (ckEll(m, v, 0.23f, 0.21f, 0.25f, 0.065f) || ckEll(m, v, 0.36f, 0.30f, 0.13f, 0.075f) || ckEll(m, v, 0.17f, 0.10f, 0.19f, 0.055f) || ckEll(m, v, 0, 0.13f, 0.09f, 0.09f))
    return { sbHex(0x2E9A46) * (1.3f - 1.6f * v), 1 };
  const float mitte = 0.453f + 0.07f * sinf((1 - v) * 2.4f);
  if (v > 0.14f && fabsf(u - mitte) < 0.03f + 0.015f * v) return { sbHex(0x9A6A3A) * (((int)(v * 26) & 1) ? 1.0f : 0.82f), 1 };
  return CK_NICHTS;
}
static SbFA ckMalSchirm(float u, float v) {                   // parasol
  if (v < 0.46f && ckEll(u, v, 0.5f, 0.46f, 0.49f, 0.42f)) return { ((int)(fabsf(u - 0.5f) * 9 + 0.5f) & 1) ? sbHex(0xFF4A50) : sbHex(0xFFF6E8), 1 };
  if (ckBox(u, v, 0.48f, 0.04f, 0.52f, 1)) return { sbHex(0xD8D8E0), 1 };
  return CK_NICHTS;
}
static SbFA ckMalLampe(float u, float v) {                    // the arm points to the left
  const float d = sqrtf((u - 0.16f) * (u - 0.16f) + (v - 0.06f) * (v - 0.06f) * 4);     // round on the screen: twice as high as wide
  if (d < 0.06f) return { { 1, 0.95f, 0.75f }, 1 };
  if (ckBox(u, v, 0.47f, 0.05f, 0.53f, 1) || ckBox(u, v, 0.12f, 0.04f, 0.53f, 0.065f)) return { { 0.36f, 0.37f, 0.45f }, 1 };
  if (d < 0.30f) return { { 1, 0.86f, 0.5f }, 0.55f * (1 - d / 0.30f) * (1 - d / 0.30f) };
  return CK_NICHTS;
}
static SbFA ckMalHaus(float u, float v) {                     // lit windows
  if (!ckBox(u, v, 0.04f, 0.06f, 0.96f, 1)) return CK_NICHTS;
  const int sp = (int)(u * 5), ze = (int)(v * 9);
  const float fu = u * 5 - sp, fv = v * 9 - ze;
  if (fu > 0.25f && fu < 0.75f && fv > 0.2f && fv < 0.7f && ze > 0 && ze < 8) return { (sp * 7 + ze * 13) % 5 < 2 ? SbF{ 1, 0.85f, 0.45f } : SbF{ 0.10f, 0.11f, 0.2f }, 1 };
  return { sbHex(0x262A48) * (u > 0.8f ? 0.8f : 1.0f), 1 };
}
static SbFA ckMalPfeil(float u, float v) {                    // sign, points to the right
  const float b = fabsf(v - 0.30f);
  for (int k = 0; k < 2; k++) { const float a = u - (k ? 0.50f : 0.22f); if (a > 0 && a < 0.30f && b < (0.30f - a) * 0.55f) return { { 0.08f, 0.08f, 0.1f }, 1 }; }
  if (ckRund(u, v, 0.04f, 0.04f, 0.96f, 0.56f, 0.08f)) return { sbHex(0xFAD228), 1 };
  if (ckBox(u, v, 0.44f, 0.5f, 0.56f, 1)) return { { 0.47f, 0.47f, 0.51f }, 1 };
  return CK_NICHTS;
}
static SbFA ckBlase(float u, float v, SbF f) {                // bubble around what can be picked up
  const float a = u - 0.5f, b = v - 0.5f, d = sqrtf(a * a + b * b) * 2;
  if (d >= 1) return CK_NICHTS;
  if (d > 0.84f) return { sbMix(f, SB_WEISS, 0.4f), 1 };
  if (ckEll(u, v, 0.34f, 0.28f, 0.12f, 0.07f)) return { SB_WEISS, 0.8f };
  return { sbMix(f * 0.5f, f, d), 0.6f };
}
static SbFA ckMalBlitz(float u, float v) {                    // bolt: turbo
  static const float P[12] = { 0.60f, 0.14f, 0.30f, 0.56f, 0.46f, 0.56f, 0.38f, 0.88f, 0.70f, 0.42f, 0.54f, 0.42f };
  if (ckVieleck(u, v, P, 6)) return { sbHex(0xFFE838), 1 };
  return ckBlase(u, v, sbHex(0xFF7A18));
}
static bool ckSchildForm(float u, float v, float gr) {
  const float a = fabsf(u - 0.5f) / gr, b = (v - 0.5f) / gr;
  return b > -0.27f && b < 0.33f && a < (b < 0 ? 0.24f : 0.24f * sqrtf(max(0.0f, 1 - b * b / 0.1089f)));
}
static SbFA ckMalSchild(float u, float v) {
  if (ckSchildForm(u, v, 0.72f)) return { sbHex(0x2C7CF0) * (u < 0.5f ? 1.15f : 0.9f), 1 };
  if (ckSchildForm(u, v, 1)) return { SB_WEISS, 1 };
  return ckBlase(u, v, sbHex(0x40B4FF));
}
static SbFA ckMalPfuetze(float u, float v) {                  // lies flat on the road
  if (!ckEll(u, v, 0.5f, 0.5f, 0.5f, 0.5f)) return CK_NICHTS;
  if (ckEll(u, v, 0.38f, 0.36f, 0.16f, 0.12f)) return { sbHex(0xA8805A), 1 };
  return { ckEll(u, v, 0.5f, 0.5f, 0.42f, 0.38f) ? sbHex(0x6A4524) : sbHex(0x4A2E16), 0.92f };
}

typedef SbFA (*CkMaler)(float, float);
struct CkDingArt { CkMaler mal; uint8_t b, h; float breit, seite; };      // size of the sprite, width on the road, how far from its middle
static const CkDingArt CK_DING[5][2] = {
  { { ckMalBaum, 96, 144, 34, 76 }, { ckMalBusch, 64, 48, 24, 72 } },
  { { ckMalKaktus, 60, 96, 20, 72 }, { ckMalFels, 64, 44, 30, 76 } },
  { { ckMalTanne, 72, 120, 30, 74 }, { ckMalSchneemann, 56, 84, 17, 70 } },
  { { ckMalPalme, 96, 144, 36, 76 }, { ckMalSchirm, 64, 56, 26, 74 } },
  { { ckMalLampe, 64, 128, 40, 64 }, { ckMalHaus, 64, 112, 56, 98 } } };

static bool ckBildNeu(CkBild &q, int b, int h, float breit, CkMaler f) {
  q.breit = breit;
  ckForm = (float)b / h;
  if (!sbSpritePlatz(q.st[0], b, h)) return false;
  const SbSprite &s = q.st[0];
  for (int y = 0; y < h; y++)
    for (int x = 0; x < b; x++) {
      float r = 0, g = 0, bl = 0, a = 0;
      for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
          const SbFA p = f((x + (i + 0.5f) / 3) / b, (y + (j + 0.5f) / 3) / h);
          r += p.c.r * p.a; g += p.c.g * p.a; bl += p.c.b * p.a; a += p.a;
        }
      if (a > 0.01f) { r /= a; g /= a; bl /= a; }
      s.px[y * b + x] = sb565({ r, g, bl });
      s.a[y * b + x] = (uint8_t)(a / 9 * 32 + 0.5f);
    }
  for (int n = 1; n < 4; n++) {                               // half, quarter, eighth: far away nothing flickers
    const SbSprite &v = q.st[n - 1];
    const int nb = v.b / 2, nh = v.h / 2;
    if (!v.px || nb < 4 || nh < 4) { free(q.st[n].px); free(q.st[n].a); q.st[n] = SbSprite(); continue; }
    if (!sbSpritePlatz(q.st[n], nb, nh)) return false;
    for (int y = 0; y < nh; y++)
      for (int x = 0; x < nb; x++) {
        int r = 0, g = 0, bl = 0, a = 0;
        for (int k = 0; k < 4; k++) {
          const int i = (2 * y + (k >> 1)) * v.b + 2 * x + (k & 1), t = v.a[i];
          const uint16_t c = v.px[i];
          r += (c >> 11) * t; g += (c >> 5 & 63) * t; bl += (c & 31) * t; a += t;
        }
        q.st[n].px[y * nb + x] = a ? (r / a) << 11 | (g / a) << 5 | (bl / a) : 0;
        q.st[n].a[y * nb + x] = (a + 2) / 4;
      }
  }
  return true;
}

// ---- Dashboard: a narrow strip, the upper arc of the wheel reaches into the road
static float ckKante(float x) { return 258 - 12 * cosf((x - 120) / 100.0f); }     // its upper edge
static SbFA ckBrettPunkt(float x, float y) {
  const float e = y - ckKante(x);
  float a = sbG(e + 0.5f);
  SbF c = sbMix({ 0.115f, 0.125f, 0.17f }, { 0.07f, 0.075f, 0.105f }, sbG(e / 26));
  if (e < 2.4f) c = sbMix({ 0.30f, 0.32f, 0.42f }, c, sbG(e / 2.4f));
  for (int s = 0; s < 2; s++) {                               // dials: speed on the left, turbo on the right
    const float dx = x - (s ? 196 : 44), dy = y - 286, d = sqrtf(dx * dx + dy * dy);
    if (d > 31) continue;
    SbF g = { 0.035f, 0.04f, 0.065f };
    if (d > 28.4f) g = { 0.47f, 0.5f, 0.6f };
    else if (d > 23.5f) { const float w = atan2f(-dy, dx) / (3.14159f / 6); if (fabsf(w - roundf(w)) < 0.09f) g = { 0.9f, 0.9f, 0.95f }; }
    c = sbMix(c, g, sbG(31 - d));
  }
  const float dx = x - 120, dy = y - 304, d = sqrtf(dx * dx + dy * dy), rad = sbG(64.5f - d) * sbG(d - 51.5f);
  if (rad > 0) {                                              // rim of the wheel
    c = sbMix(c, sbMix({ 0.05f, 0.05f, 0.065f }, { 0.24f, 0.25f, 0.31f }, sbG(1 - fabsf(d - 60.5f) / 1.8f)), rad);
    a = a + (1 - a) * rad;
  }
  return { c, a };
}

static bool ckBauen() {                                       // once: memory, dashboard, cars
  if (ckDa) return true;
  if (!sbStart()) return false;
  if (!ckTeil) ckTeil = (CkTeil *)ps_malloc(CK_N * sizeof(CkTeil));
  if (!ckHudGrund) ckHudGrund = (uint16_t *)ps_malloc(LCD_B * CK_KOPF * 2);
  if (!ckTeil || !ckHudGrund) return false;
  frFigurenBauen();
  sbSchrift(ckDoppelB, ":", 10, { 1, 1, 1 }, { 1, 0.92f, 0.6f }, { 0.1f, 0.1f, 0.3f }, 1.2f);
  sbSpriteNeu(ckVorn, LCD_B, CK_BODEN - CK_BAND, [](int x, int y) { return ckBrettPunkt(x + 0.5f, CK_BAND + y + 0.5f); });
  sbSpriteNeu(ckBrett, LCD_B, LCD_H - CK_BODEN, [](int x, int y) { return ckBrettPunkt(x + 0.5f, CK_BODEN + y + 0.5f); });
  if (!ckVorn.px || !ckBrett.px || !ckDoppelB.px) return false;
  static const uint32_t LACK[10] = { 0x286EEB, 0xFACD1E, 0x28B950, 0xFA8714, 0x9646CD, 0xEBEBF0, 0x50C8F0, 0xF06EAA, 0xE8E8F0, 0xF0A030 };
  bool gut = true;
  for (int i = 0; i < 10; i++) { ckLack = sbHex(LACK[i]); ckLasterJetzt = i >= 8; gut &= ckBildNeu(ckAutoB[i], 96, 72, i >= 8 ? 26 : 22, ckMalAuto); }
  gut &= ckBildNeu(ckPfeilB, 64, 75, 26, ckMalPfeil);
  gut &= ckBildNeu(ckBlitzB, 32, 32, 12, ckMalBlitz);
  gut &= ckBildNeu(ckSchildB, 32, 32, 12, ckMalSchild);
  gut &= ckBildNeu(ckPfuetzB, 96, 24, 25, ckMalPfuetze);
  return ckDa = gut;
}

// ---- World: sky, far band, what stands beside the road
static void ckGrundMalen() {                                  // sbSchicht: everything that stands still
  for (int y = 0; y < CK_BODEN; y++) { uint16_t *z = sbSchicht + y * LCD_B; for (int x = 0; x < LCD_B; x++) z[x] = ckLuft[x & 3][y]; }
  if (CK_WELT[ckWelt].nacht) {                                // stars
    sbSaat = 77;
    for (int i = 0; i < 46; i++) { const int x = (int)(sbRnd() * LCD_B), y = (int)(sbRnd() * (CK_HOR - 30)); sbSchicht[y * LCD_B + x] = i % 3 ? 0xDEFF : 0x9CF7; }
  }
  memcpy(ckHudGrund, sbSchicht, LCD_B * CK_KOPF * 2);
  memcpy(sbSchicht + CK_BODEN * LCD_B, ckBrett.px, LCD_B * (LCD_H - CK_BODEN) * 2);
  ckSchubAlt = 1 << 30;
  ckHud = ckBrettNeu = true;
}
static bool ckWeltBauen(uint8_t w) {
  if (!ckBauen()) return false;
  if (ckWelt == w) { ckGrundMalen(); return true; }
  ckWelt = w;
  const CkWelt &f = CK_WELT[w];
  for (int i = 0; i < 2; i++) { const CkDingArt &d = CK_DING[w][i]; if (!ckBildNeu(ckDingB[i], d.b, d.h, d.breit, d.mal)) { ckWelt = 255; return false; } }
  const SbF boden = sbMix(f.gras, f.dunst, 0.85f) * (f.nacht ? 0.28f : 1.0f);
  for (int y = 0; y < LCD_H; y++) {
    const SbF c = y <= CK_HOR ? sbMix(f.oben, f.unten, powf(y / (float)CK_HOR, 1.5f)) : boden;
    for (int x = 0; x < 4; x++) ckLuft[x][y] = frPack(c, x, y);
  }
  for (int u = 0; u < 256; u++) {                             // hills, mesas, peaks, islands or a skyline
    const float t = u * (6.28318f / 256);
    float h;
    switch (w) {
      case 0:  h = 9 + 6 * sinf(2 * t) + 4 * sinf(5 * t + 1) + 2 * sinf(11 * t); break;
      case 1:  h = 4 + 5 * roundf((7 + 5 * sinf(3 * t) + 3 * sinf(7 * t + 2)) / 5); break;
      case 2:  h = 5 + 15 * fabsf(sinf(3 * t)) * fabsf(sinf(5 * t + 1)) + 2 * sinf(13 * t); break;
      case 3:  h = 3 + max(0.0f, 9 * sinf(2 * t + 1) - 4) + max(0.0f, 6 * sinf(7 * t) - 4); break;
      default: { const int haus = u / 8; h = 7 + (haus * 37 + (haus * haus) % 11) % 12 + (haus % 5 == 0 ? 5 : 0); }
    }
    ckFern[u] = (uint8_t)constrain(h, 0.0f, (float)CK_FERN_H);
  }
  ckGrundMalen();
  return true;
}
static void ckFernMalen() {                                   // the far band wanders sideways in bends
  const CkWelt &w = CK_WELT[ckWelt];
  const int s = (int)floorf(ckSchub);
  const uint16_t f0 = sb565(sbMix(w.fern, w.dunst, 0.2f)), f1 = sb565(sbMix(w.fern, w.dunst, 0.5f)), licht = rgb565(250, 214, 120);
  for (int y = CK_HOR - CK_FERN_H; y <= CK_HOR; y++) {
    uint16_t *z = sbSchicht + y * LCD_B;
    for (int x = 0; x < LCD_B; x++) {
      const int u = (x - s) & 255, h = ckFern[u];
      if (y < CK_HOR - h) { z[x] = ckLuft[x & 3][y]; continue; }
      z[x] = y > CK_HOR - h / 3 ? f1 : f0;
      if (w.nacht && y < CK_HOR - 1 && y > CK_HOR - h + 1 && (u & 7) != 0 && (u & 7) != 7 && (u * 7 + y * 13) % 11 == 0) z[x] = licht;
    }
  }
  ckSchubAlt = s;
  sbHolen(0, CK_HOR - CK_FERN_H, LCD_B, CK_FERN_H + 1);
}

// ---- Picture
static int     ckB0 = 0, ckOben = CK_BODEN, ckObenAlt = CK_BODEN;     // piece of the eye; top row of the road now and in the picture before
static float   ckFr = 0, ckSeite = 0, ckAugeH = CK_AUGE;
static float   ckXs[CK_WEIT + 2], ckYs[CK_WEIT + 2], ckKk[CK_WEIT + 2];       // per point ahead: sideways, height, pixels per unit
static int16_t ckKlipp[CK_WEIT + 2];                           // what stands on this piece is hidden from this row on
static SbR     ckAlt[CK_ALT];                                  // what stood above the road in the picture before
static int     ckAltN = 0;

static void ckSehen() {                                       // the road as the eye sees it: along its own direction
  const CkIch &r = ckIch;
  ckB0 = (int)floorf(r.ort); ckFr = r.ort - ckB0;
  float h = -ckFr * ckT(ckB0 + 1).kurve;
  const float y0 = ckT(ckB0).y + (ckT(ckB0 + 1).y - ckT(ckB0).y) * ckFr;
  ckXs[0] = -ckFr * h; ckXs[1] = (1 - ckFr) * h;
  for (int i = 1; i <= CK_WEIT; i++) { h += ckT(ckB0 + i).kurve; ckXs[i + 1] = ckXs[i] + h; }
  for (int i = 0; i <= CK_WEIT + 1; i++) { ckYs[i] = ckT(ckB0 + i).y - y0; ckKk[i] = CK_F / max(2.0f, (i - ckFr) * CK_LANG); }
}

static void ckStrasse() {                                     // from near to far, every row only once
  const CkWelt &w = CK_WELT[ckWelt];
  uint16_t *bild = tft.getBuffer();
  int unten = CK_BODEN;
  for (int i = 1; i < CK_WEIT; i++) {
    ckKlipp[i] = unten;
    const float k1 = ckKk[i], k2 = ckKk[i + 1], y1 = CK_HOR + (ckAugeH - ckYs[i]) * k1, y2 = CK_HOR + (ckAugeH - ckYs[i + 1]) * k2;
    const int oben = max(CK_KOPF, (int)floorf(y2 + 0.5f));
    if (oben >= unten) continue;                              // behind a crest or under the dashboard
    const float x1 = LCD_B / 2 + (ckXs[i] - ckSeite) * k1, x2 = LCD_B / 2 + (ckXs[i + 1] - ckSeite) * k2, iy = fabsf(y2 - y1) > 0.001f ? 1 / (y2 - y1) : 0;
    const float z = (i - ckFr) * CK_LANG, fern = w.nacht ? 0 : 0.85f * sbG((z - 350) / 900), licht = w.nacht ? constrain(1.25f - z / 420, 0.28f, 1.0f) : 1;
    const bool hell = ((ckB0 + i) / 3) & 1, strich = ((ckB0 + i) / 6) & 1;
    uint16_t c[10];
    auto farbe = [&](int n, SbF a, float korn) { a = sbMix(a, w.dunst, fern) * licht; c[n] = sb565(a * (1 + korn)); c[n + 1] = sb565(a * (1 - korn)); };
    farbe(0, w.gras * (hell ? 1.0f : 0.93f), 0.04f); farbe(2, hell ? w.rand : w.rand2, 0); farbe(4, w.bahn * (hell ? 1.0f : 0.96f), 0.035f);
    farbe(6, sbMix(w.bahn, w.strich, 0.3f), 0);                // the lane marks stay faint, so they do not flicker
    farbe(8, sbMix(w.gras, w.bahn, 0.6f) * (hell ? 1.0f : 0.95f), 0.05f);
    for (int y = min(unten, (int)floorf(y1 + 0.5f)) - 1; y >= oben; y--) {
      const float t = sbG((y + 0.5f - y1) * iy), k = k1 + (k2 - k1) * t, mx = x1 + (x2 - x1) * t, hw = CK_BREIT * k, rb = max(1.0f, hw * 0.10f);
      const float st = CK_STREIF * k, g[8] = { 0, mx - hw - rb - st, mx - hw - rb, mx - hw, mx + hw, mx + hw + rb, mx + hw + rb + st, (float)LCD_B };
      static const uint8_t WAS[7] = { 0, 8, 2, 4, 2, 8, 0 };   // grass, shoulder, curb, road, curb, shoulder, grass
      uint16_t *zl = bild + y * LCD_B;
      for (int n = 0; n < 7; n++) {
        const int a = (int)constrain(g[n], 0.0f, (float)LCD_B), e = (int)constrain(g[n + 1], 0.0f, (float)LCD_B);
        const uint16_t *f = c + WAS[n];
        for (int x = a; x < e; x++) zl[x] = f[(x ^ y) & 1];
      }
      if (strich) {                                           // long, thin lane marks
        const float sb = max(0.5f, hw * 0.014f);
        for (int s = -1; s <= 1; s += 2) {
          const int a = max(0, (int)(mx + s * hw * (CK_SPUR / 2 / CK_BREIT) - sb + 0.5f)), e = min((int)LCD_B, max(a + 1, (int)(mx + s * hw * (CK_SPUR / 2 / CK_BREIT) + sb + 0.5f)));
          for (int x = a; x < e; x++) zl[x] = c[6];
        }
      }
    }
    unten = oben;
  }
  ckOben = unten;
}

static void ckMerk(int x, int y, int b, int h) {              // painted above the road: the sky has to come back there
  if (y >= ckOben || b <= 0) return;
  h = min(h, ckOben - y);
  tft.neu(x, y, b, h);
  if (ckAltN < CK_ALT) { ckAlt[ckAltN++] = { (int16_t)x, (int16_t)y, (int16_t)b, (int16_t)h }; return; }
  SbR &r = ckAlt[CK_ALT - 1];                                 // list full: the last area grows
  const int x1 = max(r.x + r.b, x + b), y1 = max(r.y + r.h, y + h);
  r.x = min((int)r.x, x); r.y = min((int)r.y, y); r.b = x1 - r.x; r.h = y1 - r.y;
}
// sprite standing at (mx, fy) with k pixels per unit; nothing from row unten on. ton and tonK 0..32: haze or darkness
static void ckBild(const CkBild &q, float mx, float fy, float k, int unten, bool spiegel, uint16_t ton, int tonK) {
  const SbSprite &m = q.st[0];
  if (!m.px) return;
  const float b = q.breit * k, h = b * m.h / m.b;
  if (b < 1.5f) return;
  const int bb = max(2, (int)(b + 0.5f)), hh = max(2, (int)(h + 0.5f)), x0 = (int)floorf(mx - b / 2 + 0.5f), y0 = (int)floorf(fy + 0.5f) - hh;
  const int xa = max(0, x0), xe = min((int)LCD_B, x0 + bb), ya = max(CK_KOPF, y0), ye = min(unten, y0 + hh);
  if (xa >= xe || ya >= ye) return;
  int n = 0;
  while (n < 3 && q.st[n + 1].px && q.st[n + 1].b >= bb) n++;
  const SbSprite &s = q.st[n];
  const uint32_t sx = ((uint32_t)s.b << 16) / bb, sy = ((uint32_t)s.h << 16) / hh;
  uint16_t *p = tft.getBuffer();
  for (int y = ya; y < ye; y++) {
    const int qy = min((int)(((uint32_t)(y - y0) * sy + (sy >> 1)) >> 16), s.h - 1);
    const uint16_t *px = s.px + qy * s.b;
    const uint8_t  *al = s.a + qy * s.b;
    uint16_t *z = p + y * LCD_B;
    uint32_t u = (uint32_t)(xa - x0) * sx + (sx >> 1);
    for (int x = xa; x < xe; x++, u += sx) {
      int i = u >> 16;
      if (i >= s.b) i = s.b - 1;
      if (spiegel) i = s.b - 1 - i;
      const int a = al[i];
      if (!a) continue;
      uint16_t f = px[i];
      if (tonK) f = sbMisch565(f, ton, tonK);
      z[x] = a >= 32 ? f : sbMisch565(z[x], f, a);
    }
  }
  ckMerk(xa, ya, xe - xa, ye - ya);
}
static void ckKasten(int x, int y, int b, int h, int unten, uint16_t f1, uint16_t f2, int karo) {    // box, checkered if karo > 0
  const int xa = max(0, x), xe = min((int)LCD_B, x + b), ya = max(CK_KOPF, y), ye = min(unten, y + h);
  if (xa >= xe || ya >= ye) return;
  uint16_t *p = tft.getBuffer();
  for (int j = ya; j < ye; j++)
    for (int i = xa; i < xe; i++) p[j * LCD_B + i] = karo && (((i - x) / karo + (j - y) / karo) & 1) ? f2 : f1;
  ckMerk(xa, ya, xe - xa, ye - ya);
}
static void ckScheibe(float cx, float cy, float r, uint16_t f, int deckt) {      // soft blot on the windscreen
  const int xa = max(0, (int)(cx - r)), xe = min((int)LCD_B, (int)(cx + r) + 1), ya = max(CK_KOPF, (int)(cy - r)), ye = min(CK_BAND, (int)(cy + r) + 1);
  if (xa >= xe || ya >= ye) return;
  uint16_t *p = tft.getBuffer();
  const float w = 1 / (r * r);
  for (int j = ya; j < ye; j++)
    for (int i = xa; i < xe; i++) {
      const float q = 1 - ((i - cx) * (i - cx) + (j - cy) * (j - cy)) * w;
      if (q > 0) p[j * LCD_B + i] = sbMisch565(p[j * LCD_B + i], f, min(deckt, (int)(q * 4 * deckt)));
    }
  ckMerk(xa, ya, xe - xa, ye - ya);
}

static void ckWagenMalen(const CkWagen &g, uint32_t jetzt) {
  const CkWelt &w = CK_WELT[ckWelt];
  const float u = g.ort - ckB0;
  const int i = (int)u;
  const float z = (u - ckFr) * CK_LANG;
  if (i < 0 || i >= CK_WEIT || z < 7) return;
  const float t = u - i, k = CK_F / z, xs = ckXs[i] + (ckXs[i + 1] - ckXs[i]) * t, ys = ckYs[i] + (ckYs[i + 1] - ckYs[i]) * t;
  const float sx = LCD_B / 2 + (xs + g.x - ckSeite) * k, sy = CK_HOR + (ckAugeH - ys) * k;
  const CkBild &q = ckAutoB[g.laster ? 8 + (g.farbe & 1) : g.farbe & 7];
  const int tonK = w.nacht ? (int)(32 * (1 - constrain(1.3f - z / 500, 0.5f, 1.0f))) : (int)(27 * sbG((z - 350) / 900));
  ckBild(q, sx, sy, k, ckKlipp[i], false, w.nacht ? 0 : sb565(w.dunst), tonK);
  const float hoch = q.breit * 0.75f * k;
  if (w.nacht && k > 0.25f) for (int s = -1; s <= 1; s += 2) sbGlut(sx + s * 0.31f * q.breit * k, sy - 0.42f * hoch, max(1.6f, 0.13f * q.breit * k), { 1, 0.15f, 0.1f }, 0.7f);
  if (g.blink && (jetzt / 140) % 2) sbGlut(sx + g.blink * 0.4f * q.breit * k, sy - 0.42f * hoch, max(2.0f, 0.16f * q.breit * k), { 1, 0.6f, 0.05f }, 1);
}

static void ckDinge(uint32_t jetzt) {                         // from far to near
  const CkWelt &w = CK_WELT[ckWelt];
  int8_t reihe[CK_AUTOS];
  int n = 0, a = 0;
  for (int i = 0; i < CK_AUTOS; i++) {
    if (!ckWagen[i].da) continue;
    int j = n++;
    for (; j > 0 && ckWagen[reihe[j - 1]].ort < ckWagen[i].ort; j--) reihe[j] = reihe[j - 1];
    reihe[j] = i;
  }
  sbKlippY = CK_BODEN;
  for (int i = CK_WEIT - 1; i >= 1; i--) {
    for (; a < n && ckWagen[reihe[a]].ort - ckB0 >= i; a++) ckWagenMalen(ckWagen[reihe[a]], jetzt);     // cars on this piece are behind what stands at its start
    const CkTeil &t = ckT(ckB0 + i);
    if (!t.links && !t.rechts && !t.fund) continue;
    const float k = ckKk[i], z = (i - ckFr) * CK_LANG;
    if (z < 7) continue;
    const float sx = LCD_B / 2 + (ckXs[i] - ckSeite) * k, sy = CK_HOR + (ckAugeH - ckYs[i]) * k;
    const uint16_t ton = w.nacht ? 0 : sb565(w.dunst);
    const int tonK = w.nacht ? 0 : (int)(27 * sbG((z - 350) / 900)), unten = ckKlipp[i];
    for (int s = -1; s <= 1; s += 2) {
      const uint8_t art = s < 0 ? t.links : t.rechts;
      if (art == CD_A || art == CD_B) {
        const CkDingArt &d = CK_DING[ckWelt][art - CD_A];
        ckBild(ckDingB[art - CD_A], sx + s * (d.seite + (ckB0 + i) * 7 % 3 * 5) * k, sy, k, unten, s < 0, ton, tonK);
      } else if (art) ckBild(ckPfeilB, sx + s * 72 * k, sy, k, unten, art == CD_PFEIL_L, ton, tonK);
    }
    if (t.fund == CF_PFUETZE) ckBild(ckPfuetzB, sx + t.fundX * k, sy, k, unten, false, ton, w.nacht ? 12 : tonK);
    else if (t.fund == CF_BLITZ || t.fund == CF_SCHILD) ckBild(t.fund == CF_BLITZ ? ckBlitzB : ckSchildB, sx + t.fundX * k, sy - (2.5f + 0.8f * sinf(jetzt / 160.0f + i)) * k, k, unten, false, ton, tonK);
    else if (t.fund == CF_BOGEN) {                            // where a stage ends: two posts and a checkered banner
      const int l = (int)(sx - (CK_BREIT + 7) * k), r = (int)(sx + (CK_BREIT + 7) * k), o = (int)(sy - 64 * k), d = max(2, (int)(3.5f * k)), hoch = max(3, (int)(15 * k));
      ckKasten(l - d / 2, o, d, (int)sy - o, unten, 0xFFFF, rgb565(255, 60, 80), max(1, d));
      ckKasten(r - d / 2, o, d, (int)sy - o, unten, 0xFFFF, rgb565(255, 60, 80), max(1, d));
      ckKasten(l, o, r - l, hoch, unten, 0xFFFF, rgb565(24, 24, 32), max(1, hoch / 2));
    }
  }
  for (; a < n; a++) ckWagenMalen(ckWagen[reihe[a]], jetzt);
  sbKlippY = LCD_H;
}

static bool ckSchmutzig() { for (auto &d : ckDreck) if (d.da) return true; return false; }
static float ckWischWinkel() { const float p = ckWisch / CK_WISCH_S; return 0.1f + 2.94f * (p < 0.5f ? 2 * p : 2 - 2 * p); }     // from the right over to the left and back
static void ckScheibeMalen() {                                // mud and wiper, in front of everything outside
  static const uint16_t BRAUN = rgb565(96, 62, 30), DUNKEL = rgb565(64, 40, 20);
  for (auto &d : ckDreck) {
    if (!d.da) continue;
    ckScheibe(d.x, d.y, d.r, BRAUN, 28);
    ckScheibe(d.x + 0.6f * d.r, d.y + 0.5f * d.r, 0.55f * d.r, BRAUN, 26);
    ckScheibe(d.x - 0.5f * d.r, d.y + 0.75f * d.r, 0.45f * d.r, DUNKEL, 26);
  }
  if (ckWisch <= 0) return;
  const float a = ckWischWinkel(), c = cosf(a), s = sinf(a);
  sbKlippY = CK_BAND;
  frStrich(120 + 60 * c, 268 - 60 * s, 120 + 225 * c, 268 - 225 * s, 2.6f, { 0.06f, 0.06f, 0.08f });
  frStrich(120, 268, 120 + 225 * c, 268 - 225 * s, 1.2f, { 0.2f, 0.21f, 0.25f });
  sbKlippY = LCD_H;
}

static void ckLenkrad(bool ganz) {                            // spokes and the mark on the rim; ganz: also where the dashboard stands still
  const float w = ckIch.lenk * 0.62f;
  const int n = sbAltN;
  sbKlippY = ganz ? LCD_H : CK_BODEN;
  for (int s = -1; s <= 1; s += 2) { const float q = w + s * 1.15f; frStrich(120, 304, 120 + 54 * sinf(q), 304 - 54 * cosf(q), 4.5f, { 0.16f, 0.17f, 0.22f }); }
  const SbF marke = ckIch.schutz > 0 && (millis() / 90) % 2 ? sbHex(0xFF4050) : ckSchildDa ? sbHex(0x40B4FF) : sbHex(0xFFD228);
  frStrich(120 + 58 * sinf(w - 0.1f), 304 - 58 * cosf(w - 0.1f), 120 + 58 * sinf(w + 0.1f), 304 - 58 * cosf(w + 0.1f), 5.0f, marke);
  sbKlippY = LCD_H;
  sbAltN = n;
}
static float ckTacho() { return sbG(ckIch.v / (1.45f * 330)); }
static float ckTurboWert() { return ckIch.turbo / CK_TURBO_S; }
static void ckZeiger() {
  const int n = sbAltN;
  for (int s = 0; s < 2; s++) {
    const float w = 3.14159f * (0.88f - 0.76f * (s ? sbG(ckTurboWert()) : ckTacho())), cx = s ? 196 : 44;
    frStrich(cx, 286, cx + 25 * cosf(w), 286 - 25 * sinf(w), 1.4f, s ? sbHex(0xFF9620) : sbHex(0x5ADCFF));
  }
  sbAltN = n;
}

static void ckHudMalen() {                                    // into sbSchicht: time, shield, turbo, how far
  memcpy(sbSchicht, ckHudGrund, LCD_B * CK_KOPF * 2);
  if (ckSchildDa) sbBildFest(ckSchildB.st[1], 9, 6);
  char z[12];
  ckSekAlt = (int)ckZeit;
  snprintf(z, sizeof(z), "%d:%02d", ckSekAlt / 60, ckSekAlt % 60);
  auto bild = [](char c) -> const SbSprite & { return c == ':' ? ckDoppelB : frZahl[c - '0']; };
  int b = 9, x;
  for (char *c = z; *c; c++) b += bild(*c).b - 9;
  x = 120 - b / 2;
  for (char *c = z; *c; c++) { const SbSprite &s = bild(*c); sbBildFest(s, x, 15 - s.h / 2); x += s.b - 9; }
  const int bis = 186 + (int)(44 * sbG(ckTurboWert())), ort = 24 + (int)(192 * sbG((ckEtappe - 1 + sbG((ckIch.ort - ckAnfang) / max(1, ckZiel - ckAnfang))) / CK_ETAPPEN));
  if (ckIch.turbo > 0)
    for (int y = 9; y <= 19; y++)
      for (int i = 183; i <= 233; i++) {
        uint16_t &p = sbSchicht[y * LCD_B + i];
        p = y < 11 || y > 17 || i < 186 || i >= 230 ? sbMisch565(p, rgb565(6, 8, 30), 22)
          : i < bis ? sb565(sbMix(sbHex(0xFF5A14), sbHex(0xFFE050), 1 - fabsf(y - 14) / 4.5f)) : rgb565(6, 8, 30);
      }
  ckBarAlt = bis;
  const uint16_t c = sb565(CK_WELT[ckWelt].ring);
  for (int y = 31; y <= 33; y++) for (int i = 24; i <= 216; i++) sbSchicht[y * LCD_B + i] = i < ort ? c : sbMisch565(sbSchicht[y * LCD_B + i], rgb565(6, 8, 30), 14);
  for (int e = 1; e < CK_ETAPPEN; e++) for (int y = 29; y <= 35; y++) sbSchicht[y * LCD_B + 24 + 192 * e / CK_ETAPPEN] = 0xFFFF;      // where the stages change
  for (int y = 29; y <= 35; y++) for (int i = ort - 3; i <= ort + 3; i++) if ((i - ort) * (i - ort) + (y - 32) * (y - 32) < 10) sbSchicht[y * LCD_B + i] = 0xFFFF;
  sbHolen(0, 0, LCD_B, CK_KOPF);
  ckHud = false;
}

static void ckBildMalen(uint32_t jetzt) {
  sbDreh = 0;
  sbKlippY = LCD_H;
  if (ckHud) ckHudMalen();
  if ((int)floorf(ckSchub) != ckSchubAlt) ckFernMalen();
  ckSehen();
  ckStrasse();
  auto weg = [&](const SbR &a) {                              // what the picture before painted outside the road: sky and dashboard come back
    if (a.y < ckOben) sbHolen(a.x, a.y, a.b, min((int)a.h, ckOben - a.y));
    if (a.y + a.h > CK_BODEN) { const int o = max((int)a.y, CK_BODEN); sbHolen(a.x, o, a.b, a.y + a.h - o); ckBrettNeu = true; }
  };
  for (int i = 0; i < sbAltN; i++) weg(sbAlt[i]);
  for (int i = 0; i < ckAltN; i++) weg(ckAlt[i]);
  sbAltN = ckAltN = 0;
  if (ckObenAlt < ckOben) sbHolen(0, ckObenAlt, LCD_B, ckOben - ckObenAlt);     // the road ends lower than before
  const int ab = min(ckOben, ckObenAlt);
  tft.neu(0, ab, LCD_B, CK_BODEN - ab);
  ckObenAlt = ckOben;
  ckDinge(jetzt);
  ckScheibeMalen();
  sbBildAuf(tft.getBuffer(), true, ckVorn, 0, CK_BAND, 32, 0, CK_BAND, LCD_B, CK_BODEN - CK_BAND);
  if (fabsf(ckIch.lenk - ckLenkAlt) > 0.02f || fabsf(ckTacho() - ckTachoAlt) > 0.012f || fabsf(ckTurboWert() - ckTurboAlt) > 0.012f || ckIch.schutz > 0) ckBrettNeu = true;
  if (ckBrettNeu) {
    sbHolen(0, CK_BODEN, LCD_B, LCD_H - CK_BODEN);
    ckLenkrad(true);
    ckZeiger();
    ckLenkAlt = ckIch.lenk; ckTachoAlt = ckTacho(); ckTurboAlt = ckTurboWert();
    ckBrettNeu = false;
  } else ckLenkrad(false);
  if (ckIch.turbo > 0) for (int i = 0; i < 5; i++) {          // streaks
    const float q = sbZuf(0, 6.28f), a = sbZuf(50, 100);
    frStrich(120 + cosf(q) * a, CK_HOR + 30 + sinf(q) * a * 0.7f, 120 + cosf(q) * (a + 26), CK_HOR + 30 + sinf(q) * (a + 26) * 0.7f, 0.7f, SB_WEISS);
  }
  sbFunkenMalen();
  sbAnsageMalen(jetzt);
}

// ---- Rules
static void ckPhaseSetzen(uint8_t p) {
  ckPhase = p;
  ckSeit = millis();
  const uint8_t licht = p == CK_ENDE ? 12 : p == CK_ZIEL ? 17 : 2;
  if (rennPhase != licht) { rennPhase = licht; rennSeit = ckSeit; }
  ckHud = true;
}
static void ckReihe(float ort) {                              // one or two cars side by side, one lane always stays free
  if (ort > ckZiel - 14) return;
  const bool paar = sbZuf(0, 1) < min(0.45f, 0.1f * (ckEtappe - 1));
  int frei = (int)(esp_random() % 3) - 1;
  if (paar && ckFrei != 9 && ckAbstand < 13) frei = constrain(frei, ckFrei - 1, ckFrei + 1);     // the gap of the row before is in reach
  int spur = frei;
  if (!paar) while (spur == frei) spur = (int)(esp_random() % 3) - 1;
  for (int s = -1; s <= 1; s++) {
    if (paar ? s == frei : s != spur) continue;
    for (auto &g : ckWagen) {
      if (g.da) continue;
      g = CkWagen();
      g.da = true; g.ort = ort + sbZuf(0, 1.5f); g.x = g.zielX = s * CK_SPUR;
      g.laster = ckEtappe > 1 && esp_random() % 6 == 0; g.farbe = esp_random() & 7;
      break;
    }
  }
  ckFrei = paar ? frei : 9;
}
static void ckWeiss() {                                       // white: wipers if the windscreen is dirty, else horn
  if (ckPhase != CK_FAHRT) return;
  CkIch &r = ckIch;
  if (ckSchmutzig() || ckWisch > 0) {
    if (ckWisch > 0) return;
    ckWisch = 0.001f;
    klang(KL_BLAETTERN, 230, 200);
    sbFunken(120, 232, 12, 170, { 0.6f, 0.85f, 1 }, 0.45f, 2.2f);     // washer
    return;
  }
  klang(KL_SPUR, 230, 190); klang(KL_SPUR, 200, 240);
  CkWagen *vorn = nullptr;                                    // the next car in my lane makes way
  for (auto &g : ckWagen) if (g.da && !g.raus && !g.blink && g.ort > r.ort + 1 && g.ort < r.ort + 45 && fabsf(g.x - r.x) < 15 && (!vorn || g.ort < vorn->ort)) vorn = &g;
  if (!vorn) return;
  for (int k = 0, s = (esp_random() & 1) ? 1 : -1; k < 2; k++, s = -s) {
    const float ziel = vorn->x + s * CK_SPUR;
    if (fabsf(ziel) > CK_SPUR + 1) continue;
    bool frei = true;
    for (auto &g : ckWagen) if (g.da && &g != vorn && fabsf(g.ort - vorn->ort) < 6 && fabsf(g.zielX - ziel) < 10) frei = false;
    if (frei) { vorn->zielX = ziel; vorn->blink = s; return; }
  }
}
static void ckEinsammeln(int von, int bis) {                  // what lay on the pieces just passed
  CkIch &r = ckIch;
  for (int i = von + 1; i <= bis; i++) {
    CkTeil &t = ckT(i);
    if ((t.fund != CF_BLITZ && t.fund != CF_SCHILD && t.fund != CF_PFUETZE) || fabsf(t.fundX - r.x) > 16) continue;
    if (t.fund == CF_PFUETZE) {                               // mud all over the windscreen
      for (auto &d : ckDreck) d = { sbZuf(14, 226), sbZuf(62, 224), sbZuf(11, 25), true };
      ckDreckSeit = ckUhr;
      r.v *= 0.88f;
      klang(KL_LOCH, 200, 330);
      sbFunken(120, 236, 10, 150, sbHex(0x8A5A2C), 0.4f, 2.6f);
      continue;
    }
    if (t.fund == CF_BLITZ) {
      r.turbo = CK_TURBO_S;
      klang(KL_ABSCHUSS);
      sbAnsage("TURBO!", 92, 800, { 1, 1, 0.7f }, { 1, 0.45f, 0.1f }, { 0.8f, 0.2f, 0 }, 20);
    } else {
      ckSchildDa = true;
      klang(KL_RETTUNG, 200);
      sbAnsage("SHIELD!", 92, 800, SB_WEISS, sbHex(0x40B4FF), sbHex(0x2060C0), 18);
    }
    sbFunken(LCD_B / 2 + (t.fundX - r.x) * 4, 228, 10, 140, t.fund == CF_BLITZ ? sbHex(0xFFC030) : sbHex(0x60C0FF));
    t.fund = CF_LEER;
    ckHud = ckBrettNeu = true;
  }
}
static void ckSpur(int richtung) {                            // one click: one lane, beyond the outer ones onto the shoulder
  if (ckPhase == CK_FAHRT) ckIch.spur = constrain(ckIch.spur + richtung, -2, 2);
}
// one step of driving
static void ckSchritt(float dt) {
  CkIch &r = ckIch;
  const float tempo = ckTempo();
  const bool gras = fabsf(r.x) > CK_BREIT + 3;
  float ziel = ckPhase == CK_ZIEL ? tempo * 0.45f : r.turbo > 0 ? tempo * 1.45f : tempo;
  if (gras) ziel = min(ziel, tempo * 0.45f);
  r.v += constrain(ziel - r.v, -(gras ? 230.0f : 110.0f) * dt, (r.turbo > 0 ? 260.0f : 95.0f) * dt);
  const int vor = (int)r.ort;
  const float fr = r.ort - vor, kurve = ckT(vor).kurve + (ckT(vor + 1).kurve - ckT(vor).kurve) * fr;
  const float quer = (abs(r.spur) > 1 ? (r.spur > 0 ? CK_RAND : -CK_RAND) : r.spur * CK_SPUR) - r.x;
  r.x += constrain(quer, -CK_QUER * dt, CK_QUER * dt);
  r.lenk += (constrain(quer / 12, -1.0f, 1.0f) - r.lenk) * min(1.0f, dt * 12);     // the wheel turns while the car changes lanes
  r.ort += r.v * dt / CK_LANG;
  ckSchub -= CK_F * kurve * r.v / (CK_LANG * CK_LANG) * dt;
  r.schutz = max(0.0f, r.schutz - dt);
  if (r.turbo > 0) { r.turbo = max(0.0f, r.turbo - dt); if (r.turbo <= 0) ckHud = true; }
  if (ckPhase == CK_FAHRT) { ckZeit += dt; if ((int)r.ort != vor) ckEinsammeln(vor, (int)r.ort); }
  for (auto &g : ckWagen) {
    if (!g.da) continue;
    g.flucht = max(0.0f, g.flucht - dt);
    g.ort += tempo * (g.flucht > 0 ? 1.4f : 0.5f) * dt / CK_LANG;
    if (g.raus) { g.x += g.raus * 260 * dt; if (fabsf(g.x) > 170) g.da = false; continue; }           // knocked off the road
    g.x += constrain(g.zielX - g.x, -45 * dt, 45 * dt);
    if (g.blink && fabsf(g.zielX - g.x) < 0.5f) g.blink = 0;
    const float vorn = g.ort - r.ort, dx = g.x - r.x;
    if (vorn < -1.5f || vorn > CK_WEIT + 40) { g.da = false; continue; }
    if (g.gezaehlt) continue;
    if (vorn <= 0.1f) { g.gezaehlt = true; if (fabsf(dx) < 25 && ckPhase == CK_FAHRT) klang(KL_SPUR, 70, 330); continue; }     // overtaken, closely whistles
    if (vorn >= 1.5f || fabsf(dx) >= (g.laster ? 19 : 17)) continue;
    g.gezaehlt = true;                                        // into its tail
    const float bx = LCD_B / 2 + dx * 3;
    if (r.turbo > 0 || r.schutz > 0 || ckSchildDa) {          // turbo and shield knock it off the road
      g.raus = dx >= 0 ? 1 : -1;
      if (r.turbo > 0) { klang(KL_HART, 220, 200); sbFunken(bx, 200, 8, 150, { 1, 0.8f, 0.3f }); }
      else if (r.schutz <= 0) {
        ckSchildDa = false; r.schutz = 1.0f;
        klang(KL_SCHLEUDER, 230, 220);
        sbFunken(bx, 205, 14, 170, sbHex(0x60C0FF), 0.6f, 3);
        ckHud = ckBrettNeu = true;
      }
      continue;
    }
    r.v *= 0.3f; r.schutz = 1.5f;                             // that costs time
    g.flucht = 1.2f;
    ckWackel = 0.35f;
    rennBummSeit = millis() | 1;
    klang(KL_SCHLAG); klang(KL_BANDE, 200, 180);
    sbFunken(bx, 210, 18, 180, sbHex(0xFFC040), 0.8f, 3.2f);
  }
  if (ckPhase != CK_FAHRT) return;
  ckGewinn += max(0.0f, r.v - 0.5f * tempo) * dt / CK_LANG;   // how far I caught up with the traffic
  if (ckGewinn >= ckAbstand) {
    ckGewinn = 0;
    ckReihe(r.ort + CK_WEIT + 2);
    ckAbstand = sbZuf(max(8.0f, 15.0f - ckEtappe), max(13.0f, 26 - 1.5f * ckEtappe));
  }
}
// drives alone: the lane with the longest free way, bolt and shield tempt, puddles do not
static int ckSelbst() {
  const CkIch &r = ckIch;
  float best = -1e9f;
  int ziel = 0;
  for (int s = -1; s <= 1; s++) {
    float frei = 45;
    for (auto &g : ckWagen) if (g.da && !g.raus && fabsf(g.x - s * CK_SPUR) < 21 && g.ort > r.ort - 0.5f) frei = min(frei, g.ort - r.ort);
    float wert = frei * 2 - abs(s - r.spur) * 3;
    for (int i = 1; i < 18; i++) { const CkTeil &t = ckT((int)r.ort + i); if (t.fund && t.fund != CF_BOGEN && fabsf(t.fundX - s * CK_SPUR) < 5) wert += t.fund == CF_PFUETZE ? -12 : 8; }
    if (wert > best) { best = wert; ziel = s; }
  }
  return ziel;
}

static void ckEtappeAnfangen(bool erste) {                    // new scenery and a new track; within the race the car keeps its speed
  ckWeltBauen((ckEtappe - 1) % 5);
  for (auto &g : ckWagen) g.da = false;
  for (auto &k : sbFunke) k.rest = 0;
  const CkIch vor = ckIch;
  ckIch = CkIch();
  ckI = 0; ckNiv = 0; ckLetzter = 255; ckFundAb = 36; ckAnfang = 2;
  ckZiel = ckAnfang + (int)(ckTempo() * 20 / CK_LANG);        // 20 s at full speed
  ckZug(30, 0, 0);
  ckIch.ort = ckAnfang; ckIch.v = 60;
  if (!erste) { ckIch.v = vor.v; ckIch.x = vor.x; ckIch.spur = vor.spur; ckIch.lenk = vor.lenk; ckIch.turbo = vor.turbo; }
  ckPlan();
  ckFrei = 9; ckGewinn = 0; ckAbstand = 18; ckSchub = 0;
  for (float o = 55; o < CK_WEIT; o += sbZuf(16, 26)) ckReihe(ckIch.ort + o);
  memcpy(tft.getBuffer(), sbSchicht, LCD_B * LCD_H * 2);
  tft.ganzNeu();
  sbAltN = ckAltN = 0;
  ckObenAlt = CK_BODEN;
  sbRingFarbe(CK_WELT[ckWelt].ring);
  ckPhaseSetzen(CK_FAHRT);
  char z[14];
  snprintf(z, sizeof(z), "STAGE %u", ckEtappe);
  sbAnsage(z, 88, 1500, SB_WEISS, CK_WELT[ckWelt].ring, CK_WELT[ckWelt].ring * 0.5f, 22);
}

// ---- Flow: the start panel is the one of the racing game (main.cpp)
static void ckStarten() {
  ckEtappe = 1;
  ckUhr = ckZeit = ckRest = ckWackel = ckGrasBis = ckWisch = ckKlickAb = 0;
  ckNeuRekord = ckSchildDa = false;
  ckFinger = 0;
  for (auto &d : ckDreck) d.da = false;
  ckBilder = 0; ckLos = millis();
  sbMessNeu();
  klang(KL_START);
  ckEtappeAnfangen(true);
  ckBildSeit = millis();
}
static void ckRekordLaden() {                                 // best time, once
  static bool da = false;
  if (da) return;
  da = true;
  ckRekord = nvs.isKey("cockzeit") ? nvs.getUInt("cockzeit", 0) : 0;
}
static uint32_t cockpitRekord() { ckRekordLaden(); return ckRekord; }
// start panel of both races: on the left the one seen from above with its best score, on the right this one with its best time
static void cockpitTafel(uint32_t rennRekord) {
  const SbF f = sbHex(0x30A0FF);
  sbDreh = 0;
  sbKlippY = LCD_H;
  for (int i = 0; i < 2; i++) {
    const int x = i ? 176 : 64;
    const uint32_t r = i ? cockpitRekord() : rennRekord;
    startKnopf(x, 128, i);
    sbGlas(x - 52, 186, 104, r ? 46 : 28, 13, f, 0.68f);
    sbText(i ? "COCKPIT" : "RACE", x, 200, 9, { 1, 1, 1 }, { 0.7f, 0.9f, 1 }, { 0.1f, 0.3f, 0.6f });
    if (!r) continue;
    char z[20] = "BEST ";
    if (i) ckZeitText(z + 5, sizeof(z) - 5, r);
    if (i) sbText(z, x, 219, 6.5f, { 1, 0.95f, 0.7f }, { 1, 0.7f, 0.25f }, { 0.6f, 0.3f, 0.05f }); else sbRekordText(r, x, 219, 6.5f);
  }
  sbAltN = 0;
}
static void cockpitStarten() {                                // red button on the racing panel
  ckRekordLaden();
  if (!ckWeltBauen(0)) { blitz(BLITZ_FEHLER); return; }
  anzeige = ANZ_COCKPIT;
  aktivSeit = millis();
  rennPolizei = 0; rennSchild = false; rennBummSeit = 0;
  sbSpielStart();
  sbAnsageSeit = 0;
  ckSelbstAn = false;
  ckStarten();
}
static void cockpitTaste(uint8_t neu) {
  if (ckPhase == CK_ENDE) { if (millis() - ckSeit > 700) { ckSelbstAn = false; ckStarten(); } return; }
  if (neu & T_GRUEN) ckSpur(-1);
  if (neu & T_ROT) ckSpur(1);
  if (neu & T_WEISS) ckWeiss();
}
static void cockpitGeste(uint8_t, int, int) {
  if (ckPhase == CK_ENDE && millis() - ckSeit > 700) { ckSelbstAn = false; ckStarten(); }
}
static void ckLogbuch(uint32_t jetzt, const char *wie) {
  char z[12];
  ckZeitText(z, sizeof(z), ckZehntel());
  logbuch.printf("Cockpit: %s after %s in stage %u, %u ms per frame%s\n", wie, z, ckEtappe, (unsigned)((jetzt - ckLos) / max((uint32_t)1, ckBilder)), ckSelbstAn ? " (demo)" : "");
}
// web: the game drives alone
static void cockpitDemo(bool an) {
  if (!an) { if (anzeige == ANZ_COCKPIT) { if (ckPhase != CK_ENDE) ckLogbuch(millis(), "stopped"); zeigeRennen(); } return; }
  if (anzeige != ANZ_RENNEN && anzeige != ANZ_COCKPIT) zeigeRennen();
  if (anzeige != ANZ_RENNEN && anzeige != ANZ_COCKPIT) return;
  cockpitStarten();
  if (anzeige != ANZ_COCKPIT) return;
  ckSelbstAn = true;
}

static void ckVorbei(uint32_t jetzt) {                        // through the finish: the time on a panel
  const uint32_t zeit = ckZehntel();
  ckLogbuch(jetzt, "finish");
  ckNeuRekord = !ckSelbstAn && (!ckRekord || zeit < ckRekord);
  if (ckNeuRekord) { ckRekord = zeit; nvs.putUInt("cockzeit", ckRekord); }
  ckPhaseSetzen(CK_ENDE);
  rennSchild = false;
  aktivSeit = jetzt;
  sbAnsageSeit = 0;
  for (auto &d : ckDreck) d.da = false;
  ckWisch = 0;
  ckBildMalen(jetzt);
  sbAltN = 0;
  char z[24];
  sbGlas(30, 40, 180, 196, 20, CK_WELT[ckWelt].ring, 0.76f);
  ckZeitText(z, sizeof(z), zeit);
  sbText(z, 120, 72, 22, { 1, 1, 0.9f }, { 1, 0.75f, 0.2f }, { 1, 0.4f, 0.05f });
  if (ckNeuRekord) sbText("BEST TIME!", 120, 107, 12, { 1, 0.8f, 0.95f }, { 1, 0.25f, 0.6f }, { 1, 0.1f, 0.5f });
  else if (ckRekord) { strcpy(z, "BEST "); ckZeitText(z + 5, sizeof(z) - 5, ckRekord); sbText(z, 120, 107, 9, { 1, 0.95f, 0.7f }, { 1, 0.7f, 0.25f }, { 0.6f, 0.3f, 0.05f }); }
  startKnopf(MITTE_X, ENDE_Y);
  klang(ckNeuRekord ? KL_REKORD : KL_ENDE);
}

static void cockpitUpdate() {
  const uint32_t jetzt = millis();
  if (anzeige == ANZ_RENNEN && rnPhase == RN_BEREIT) klangLaden();       // the sounds load while the panel waits
  if (anzeige != ANZ_COCKPIT || jetzt - ckBildSeit < CK_BILD_MS) return;
  const float dt = min(0.08f, (jetzt - ckBildSeit) / 1000.0f);           // the display takes its time: the game keeps its speed
  ckBildSeit = jetzt;
  if (ckPhase == CK_ENDE) return;
  const uint32_t t0 = micros();
  CkIch &r = ckIch;
  ckUhr += dt;
  ckBilder++;

  const uint8_t finger = !tpUnten ? 0 : tpY < 110 ? 3 : tpX < MITTE_X ? 1 : 2;     // every new touch is one click
  if (finger && finger != ckFinger) { if (finger == 3) ckWeiss(); else ckSpur(finger == 1 ? -1 : 1); }
  ckFinger = finger;
  if (ckSelbstAn) {
    const int ziel = ckSelbst();
    if (ziel != r.spur && ckUhr > ckKlickAb) { ckSpur(ziel > r.spur ? 1 : -1); ckKlickAb = ckUhr + 0.22f; }
    if (ckSchmutzig() && ckUhr - ckDreckSeit > 0.8f) ckWeiss();
    aktivSeit = jetzt;
  }
  if (ckPhase == CK_ZIEL) r.spur = 0;                         // rolls out in the middle

  for (ckRest += dt; ckRest >= 0.01f; ckRest -= 0.01f) ckSchritt(0.01f);
  ckPlan();

  if (ckWisch > 0) {                                          // on its way over, the wiper takes the mud along
    ckWisch += dt;
    const float a = ckWischWinkel();
    if (ckWisch < CK_WISCH_S / 2) { for (auto &d : ckDreck) if (d.da && atan2f(268 - d.y, d.x - 120) < a) d.da = false; }
    else { for (auto &d : ckDreck) d.da = false; if (ckWisch >= CK_WISCH_S) ckWisch = 0; }
  }
  const bool gras = fabsf(r.x) > CK_BREIT + 3 && r.v > 30;
  if (ckPhase == CK_FAHRT) {
    if (gras && ckUhr > ckGrasBis) { ckGrasBis = ckUhr + 0.12f; klang(KL_HART, 60, 170); }
    if ((int)ckZeit != ckSekAlt || 186 + (int)(44 * sbG(ckTurboWert())) != ckBarAlt) ckHud = true;
    rennTempo = (uint8_t)constrain(r.v * 255 / (1.45f * 330), 0.0f, 255.0f);
    rennSchild = ckSchmutzig();                               // white blinks: wipe
    if (r.ort >= ckZiel) {
      klang(KL_LEVEL);
      if (ckEtappe < CK_ETAPPEN) { ckEtappe++; ckEtappeAnfangen(false); ckBildSeit = millis(); return; }      // on without a stop
      r.turbo = 0; r.schutz = 0;
      ckPhaseSetzen(CK_ZIEL);
      rennSchild = false;
      sbAnsage("FINISH!", 92, 2200, { 1, 1, 0.8f }, { 0.4f, 1, 0.5f }, { 0.05f, 0.5f, 0.2f }, 22);
    }
  } else if (ckPhase == CK_ZIEL) {
    if (esp_random() % 5 == 0) sbFunken(sbZuf(30, 210), sbZuf(60, 170), 8, 150, BO_FARBE[1 + esp_random() % 7], 0.8f, 3.2f);
    if (jetzt - ckSeit > 2400) { ckVorbei(jetzt); return; }
  }

  sbFunkenWeiter(dt);
  ckWackel = max(0.0f, ckWackel - dt);
  ckSeite = r.x + (ckWackel > 0 ? 3 * sinf(ckWackel * 70) * ckWackel / 0.35f : 0) + (gras ? 0.5f * sinf(ckUhr * 55) : 0);
  ckAugeH = CK_AUGE + (gras ? 0.5f * sinf(ckUhr * 47) : 0) + (ckWackel > 0 ? sinf(ckWackel * 90) * ckWackel * 3 : 0);
  ckBildMalen(jetzt);
  sbMessen("Cockpit", micros() - t0);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
