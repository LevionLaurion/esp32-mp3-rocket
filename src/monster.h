// Monster truck: drive around a stadium and flatten everything
//   card    its own; the start panel shows the best time
//   drive   red held = drive to the right, green held = to the left, none = brake
//           green and red together = hop, white = horn; finger: left half = left, right half = right, top = hop
// Three arenas with cars, ramps, mud and water. A car goes flat when the big wheels roll over it or the truck
// lands on it. When everything is flat the next arena opens; what counts is the time for all three (best time in
// NVS "monsterzeit", tenths of a second). Nothing can go wrong: the truck always comes down on its wheels.
// The arena is one height profile (mtH, a sample every 2 px) with the kind of ground (mtT), built in mtArenaBauen().
// mtSchritt() is all the driving. The stadium behind stands still, only the ground and what moves goes to the display.
// Web: /api/cmd?do=demo&n=3 lets it drive alone.

#pragma once
#include "cockpit.h"                   // sprites painted from shapes, time as text
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define MT_KOPF    38                  // time and the like above
#define MT_LINIE   244                 // the camera height lies on this row
#define MT_N       1152                // samples, 2304 px of arena at most
#define MT_GR      1.5f                // size of truck and cars
#define MT_WEIT    1.4f                // ... and of the arenas: lengths and heights
#define MT_R       (12 * MT_GR)        // radius of the wheels
#define MT_D       (17 * MT_GR)        // half wheelbase
#define MT_G       420.0f              // gravity: the truck floats a little, the jumps get long
#define MT_KRAFT   300.0f
#define MT_VMAX    215.0f
#define MT_HOP     185.0f
#define MT_AB      55.0f               // climbing faster than this, the truck flies on where the ground breaks away
#define MT_AUTOS   14
#define MT_FASS    8
#define MT_ARENEN  3
#define MT_RAEDER  12                  // pictures of a wheel for a quarter turn, then it looks the same again
#define MT_BILD_MS 15

enum MtPhase : uint8_t { MT_TAFEL, MT_FAHRT, MT_JUBEL, MT_ENDE };
enum MtBoden : uint8_t { MB_ERDE, MB_SCHLAMM, MB_WASSER, MB_HOLZ };
enum MtArt : uint8_t { MA_AUTO, MA_BUS, MA_WAGEN };            // car, van, caravan
struct MtDing  { float x, b, hoch, heil; uint8_t art, farbe; bool da; };              // middle, half length, height when whole, 1 = whole .. 0 = flat
struct MtFass  { float x, y, vx, vy, w, om; uint8_t art, zustand; };                  // barrel or bale: 1 stands, 2 and 3 flies, 0 gone
struct MtTruck { float x, y, vx, vy, w, om, feder, federV, dreh, dreck, luftS; bool luft, salto; int8_t blick; };
struct MtHalle { SbF oben, unten, erde, tief, kante, tribuene, ring; bool nacht; };
static const MtHalle MT_HALLE[MT_ARENEN] = {
  { sbHex(0x3A9CF0), sbHex(0xCFEFFF), sbHex(0xB07A44), sbHex(0x5A3A22), sbHex(0xE8BC78), sbHex(0x4A5674), sbHex(0xFF8020), false },     // by day
  { sbHex(0x6A4AA8), sbHex(0xFFC078), sbHex(0xB86A40), sbHex(0x5A2E1C), sbHex(0xF0A868), sbHex(0x4A3E64), sbHex(0xFF4FC0), false },     // at dusk
  { sbHex(0x050820), sbHex(0x2A2458), sbHex(0x8A6A4C), sbHex(0x3A2A20), sbHex(0xC8A070), sbHex(0x20243E), sbHex(0x40B4FF), true } };    // under floodlights

static float   *mtH = nullptr, *mtU = nullptr;               // surface, and the ground below a wooden ramp
static uint8_t *mtT = nullptr;
static uint16_t *mtErde = nullptr, *mtHudGrund = nullptr;    // soil 128 wide and 64 deep, sky under the time
static MtDing   mtDing[MT_AUTOS];
static MtFass   mtFass[MT_FASS];
static MtTruck  mtTruck;
static CkBild   mtKarosse, mtRadB[MT_RAEDER], mtAutoB[3][2], mtBusB[2], mtWagenB[2], mtFassB[2];       // cars whole and wrecked
static SbSprite mtDoppelB;
static int      mtI = 0, mtRestN = 0, mtSekAlt = -1, mtRestAlt = -1, mtOrtAlt = -1;
static float    mtNiv = 0, mtBreite = 0, mtKamX = 0, mtKamY = 0, mtUhr = 0, mtZeit = 0, mtRest = 0, mtGl = 0, mtGr = 0, mtE0 = 0, mtSpritzAb = 0;
static uint8_t  mtPhase = MT_TAFEL, mtArena = 1, mtHalle = 255, mtFinger = 0;
static uint32_t mtRekord = 0, mtSeit = 0, mtBildSeit = 0, mtBilder = 0, mtLos = 0;
static bool     mtDa = false, mtHud = true, mtKarte = true, mtHopNeu = false, mtSelbstAn = false, mtNeuRekord = false;
static int8_t   mtSelbstHin = 1;

// ---- Arena
static void mtSetz(float h, uint8_t t, float unter) { if (mtI < MT_N) { mtH[mtI] = h; mtT[mtI] = t; mtU[mtI] = unter; mtI++; } }
static float mtX() { return mtI * 2.0f; }
static void mtStrecke(float l, float dh, int form = 0, uint8_t t = MB_ERDE) {  // l pixels; form 0 straight, 1 soft S
  const int n = max(1, (int)(l / 2 + 0.5f));
  const float y0 = mtNiv;
  for (int k = 1; k <= n; k++) { const float u = (float)k / n, h = y0 + dh * (form ? sbStufe(0, 1, u) : u); mtSetz(h, t, h); }
  mtNiv = y0 + dh;
}
static void mtZug(float l, float dh, int form = 0, uint8_t t = MB_ERDE) { mtStrecke(l * MT_WEIT, dh * MT_WEIT, form, t); }     // a piece of the arena
static void mtRampe(float h, float l) {                       // wooden wedge, steeper behind: at speed the truck flies off its top
  const float y0 = mtNiv;
  h *= MT_WEIT; l *= MT_WEIT;
  const int n = (int)(l / 2), m = (int)(l * 0.4f);
  for (int k = 1; k <= n; k++) mtSetz(y0 + h * k / n, MB_HOLZ, y0);
  for (int k = 1; k <= m; k++) mtSetz(y0 + h - h * k / m, MB_HOLZ, y0);
}
static void mtHuegel(float h, float l) { mtZug(l / 2, h, 1); mtZug(l / 2, -h, 1); }
static void mtGrube(float l, uint8_t t) { mtZug(12, -6, 1); mtZug(l, 0, 0, t); mtZug(12, 6, 1); }       // mud or water in a shallow pit
static void mtStell(uint8_t art, float luecke = 10) {         // a car on level ground
  static const float B[3] = { 23, 26, 22 }, HOCH[3] = { 19, 27, 26 };
  const float b = B[art] * MT_GR;
  for (auto &d : mtDing) if (!d.da) { d = { mtX() + b + luecke / 2, b, HOCH[art] * MT_GR, 1, art, (uint8_t)(esp_random() % 3), true }; break; }
  mtStrecke(2 * b + luecke, 0);
}
static void mtTonne(uint8_t art) {
  for (auto &f : mtFass) if (!f.zustand) { f = { mtX() + 9 * MT_GR, mtNiv, 0, 0, 0, 0, art, 1 }; break; }
  mtStrecke(20 * MT_GR, 0);
}
static void mtArenaBauen(int nr) {
  mtI = 0; mtNiv = 0;
  for (auto &d : mtDing) d.da = false;
  for (auto &f : mtFass) f.zustand = 0;
  mtZug(110, 0);
  switch (nr) {
    case 1:                                                   // to warm up
      mtStell(MA_AUTO); mtZug(50, 0); mtStell(MA_AUTO); mtZug(44, 0); mtRampe(20, 46); mtZug(14, 0); mtStell(MA_AUTO); mtZug(70, 0);
      mtHuegel(26, 130); mtZug(20, 0); mtTonne(0); mtStell(MA_AUTO);
      break;
    case 2:                                                   // mud, a row of cars behind the ramp, water to wash
      mtStell(MA_AUTO); mtZug(30, 0); mtGrube(84, MB_SCHLAMM); mtZug(44, 0); mtRampe(26, 50); mtZug(8, 0);
      mtStell(MA_AUTO, 2); mtStell(MA_AUTO, 2); mtStell(MA_AUTO, 2); mtZug(60, 0); mtTonne(1); mtStell(MA_BUS); mtZug(30, 0);
      mtHuegel(30, 140); mtGrube(70, MB_WASSER); mtZug(30, 0); mtStell(MA_AUTO); mtTonne(0);
      break;
    default:                                                  // the big ramp, and a car up on a ledge
      mtStell(MA_WAGEN); mtZug(56, 0); mtRampe(38, 66); mtZug(8, 0);
      mtStell(MA_AUTO, 2); mtStell(MA_AUTO, 2); mtStell(MA_BUS, 2); mtStell(MA_AUTO, 2); mtZug(50, 0);
      mtGrube(96, MB_SCHLAMM); mtZug(30, 0); mtTonne(0); mtTonne(1); mtStell(MA_BUS); mtZug(20, 0);
      mtZug(60, 28, 1); mtStell(MA_AUTO); mtZug(30, 0); mtZug(60, -28, 1);
      mtGrube(60, MB_WASSER); mtZug(20, 0); mtStell(MA_WAGEN); mtTonne(0); mtStell(MA_AUTO);
  }
  mtZug(110, 0);
  mtBreite = mtX();
  mtRestN = 0;
  for (auto &d : mtDing) if (d.da) mtRestN++;
}
static float mtHoehe(float x) {
  x = constrain(x * 0.5f, 0.0f, mtI - 1.001f);
  const int i = (int)x;
  return mtH[i] + (mtH[i + 1] - mtH[i]) * (x - i);
}
static uint8_t mtTypBei(float x) { return mtT[constrain((int)(x * 0.5f + 0.5f), 0, mtI - 1)]; }
static float mtDecke(float x) {                               // the ground with what stands on it
  const float h = mtHoehe(x);
  for (auto &d : mtDing) {
    if (!d.da) continue;
    const float u = fabsf(x - d.x) / d.b;
    if (u >= 1) continue;
    const float p = d.art == MA_AUTO ? (u < 0.45f ? 1 : u < 0.6f ? 1 - (u - 0.45f) * 2.5f : 0.62f) : (u < 0.85f ? 1 : 0.8f);      // bonnet and boot are lower
    return h + p * min(1.0f, (1 - u) * 12) * d.hoch * (0.3f + 0.7f * d.heil);
  }
  return h;
}
static float mtRadBoden(float xw) {                           // how high the lowest point of a wheel at xw stands
  float best = -1e9f;
  for (int k = -4; k <= 4; k++) { const float o = k * (MT_R * 0.21f); best = max(best, mtDecke(xw + o) + sqrtf(MT_R * MT_R - o * o)); }
  return best - MT_R;
}

// ---- Sprites
static bool mtKaputt = false;                                 // the car being painted is a wreck
static float mtRadDreh = 0;                                   // how far the wheel being painted is turned
static SbFA mtMalKarosse(float u, float v) {                  // pickup without wheels, looks to the right
  static const float DACH[8] = { 0.36f, 0.44f, 0.43f, 0.08f, 0.66f, 0.08f, 0.77f, 0.44f }, GLAS[8] = { 0.45f, 0.40f, 0.48f, 0.15f, 0.64f, 0.15f, 0.72f, 0.40f };
  const SbF f = sbHex(0xE8302C);
  if (ckBox(u, v, 0.95f, 0.60f, 1.0f, 0.78f)) return { { 0.8f, 0.82f, 0.88f }, 1 };                              // bumper
  if (ckEll(u, v, 0.945f, 0.50f, 0.028f, 0.07f)) return { { 1, 0.95f, 0.55f }, 1 };                              // headlight
  if (ckVieleck(u, v, GLAS, 4)) return { sbMix({ 0.55f, 0.8f, 1 }, { 0.2f, 0.4f, 0.7f }, v * 2), 1 };
  if (ckBox(u, v, 0.28f, 0.16f, 0.32f, 0.44f) || ckBox(u, v, 0.14f, 0.16f, 0.32f, 0.22f)) return { { 0.8f, 0.82f, 0.88f }, 1 };     // roll bar
  if (ckBox(u, v, 0.06f, 0.56f, 0.93f, 0.62f)) return { sbHex(0xFFD228), 1 };                                    // stripe
  if (ckVieleck(u, v, DACH, 4)) return { f * 0.85f, 1 };
  if (ckRund(u, v, 0.03f, 0.40f, 0.97f, 0.80f, 0.05f)) return { f * (1.25f - 0.6f * v), 1 };
  if (ckBox(u, v, 0.08f, 0.78f, 0.92f, 0.92f)) return { { 0.14f, 0.15f, 0.19f }, 1 };                            // frame
  return CK_NICHTS;
}
static SbFA mtMalRad(float u, float v) {                      // fat tyre with lugs
  const float a = u - 0.5f, b = v - 0.5f, d = sqrtf(a * a + b * b) * 2, w = atan2f(b, a) + mtRadDreh;
  if (d >= 1) return CK_NICHTS;
  if (d > 0.86f) return (int)floorf(w * 2.5465f + 8) & 1 ? CK_NICHTS : SbFA{ { 0.06f, 0.06f, 0.07f }, 1 };
  if (d > 0.56f) return { SbF{ 0.1f, 0.1f, 0.12f } * (1.5f - d), 1 };
  if (d > 0.5f) return { { 0.85f, 0.87f, 0.92f }, 1 };
  if (d > 0.2f) return { (int)floorf(w * 1.2732f + 6) & 1 ? SbF{ 0.62f, 0.64f, 0.7f } : SbF{ 0.3f, 0.31f, 0.36f }, 1 };
  return { sbHex(0xFFD228), 1 };
}
static bool mtRadForm(float u, float v, float cu, float cv, float r) { return ckEll(u, v, cu, cv, r, r * ckForm); }     // round on the screen
static SbFA mtRaeder(float u, float v, float a, float b, float r) {
  for (int k = 0; k < 2; k++) {
    const float cu = k ? b : a;
    if (mtRadForm(u, v, cu, 1 - r * ckForm, r * 0.45f)) return { { 0.7f, 0.72f, 0.78f }, 1 };
    if (mtRadForm(u, v, cu, 1 - r * ckForm, r)) return { { 0.07f, 0.07f, 0.09f }, 1 };
  }
  return CK_NICHTS;
}
static SbFA mtMalAuto(float u, float v) {                     // car from the side
  static const float DACH[8] = { 0.20f, 0.44f, 0.31f, 0.04f, 0.68f, 0.04f, 0.82f, 0.44f }, G1[8] = { 0.28f, 0.38f, 0.35f, 0.11f, 0.49f, 0.11f, 0.49f, 0.38f },
                     G2[8] = { 0.52f, 0.11f, 0.66f, 0.11f, 0.75f, 0.38f, 0.52f, 0.38f };
  const SbFA rad = mtRaeder(u, v, 0.2f, 0.8f, 0.095f);
  if (rad.a > 0) return rad;
  const SbF f = mtKaputt ? ckLack * (((int)(u * 9 + v * 2.5f) & 1) ? 0.62f : 0.8f) : ckLack;
  if (ckVieleck(u, v, G1, 4) || ckVieleck(u, v, G2, 4)) {
    if (!mtKaputt) return { sbMix({ 0.6f, 0.85f, 1 }, { 0.25f, 0.45f, 0.7f }, v * 2.4f), 1 };
    return { fabsf(fmodf(u * 7 + v * 3, 1) - 0.5f) < 0.08f ? SbF{ 0.8f, 0.85f, 0.9f } : SbF{ 0.12f, 0.13f, 0.17f }, 1 };        // splintered
  }
  if (ckBox(u, v, 0.955f, 0.46f, 0.985f, 0.58f)) return { { 1, 0.9f, 0.5f }, 1 };
  if (ckBox(u, v, 0.015f, 0.46f, 0.045f, 0.58f)) return { { 0.9f, 0.15f, 0.12f }, 1 };
  if (ckVieleck(u, v, DACH, 4)) return { f * 0.88f, 1 };
  if (ckRund(u, v, 0.01f, 0.40f, 0.99f, 0.84f, 0.05f)) return { f * (1.3f - 0.6f * v), 1 };
  return CK_NICHTS;
}
static SbFA mtMalBus(float u, float v) {                      // van
  static const float FRONT[8] = { 0.80f, 0.14f, 0.92f, 0.14f, 0.97f, 0.44f, 0.80f, 0.44f };
  const SbFA rad = mtRaeder(u, v, 0.2f, 0.8f, 0.085f);
  if (rad.a > 0) return rad;
  const SbF f = mtKaputt ? ckLack * (((int)(u * 10 + v * 3) & 1) ? 0.62f : 0.8f) : ckLack, glas = mtKaputt ? SbF{ 0.12f, 0.13f, 0.17f } : SbF{ 0.5f, 0.78f, 1 };
  if (ckVieleck(u, v, FRONT, 4) || ckRund(u, v, 0.50f, 0.14f, 0.74f, 0.42f, 0.02f)) return { glas, 1 };
  if (ckBox(u, v, 0.03f, 0.54f, 0.97f, 0.60f)) return { SB_WEISS * (mtKaputt ? 0.6f : 1.0f), 1 };
  if (ckRund(u, v, 0.02f, 0.05f, 0.98f, 0.86f, 0.05f)) return { f * (1.2f - 0.4f * v), 1 };
  return CK_NICHTS;
}
static SbFA mtMalWagen(float u, float v) {                    // caravan
  if (mtRadForm(u, v, 0.55f, 1 - 0.1f * ckForm, 0.045f)) return { { 0.7f, 0.72f, 0.78f }, 1 };
  if (mtRadForm(u, v, 0.55f, 1 - 0.1f * ckForm, 0.1f)) return { { 0.07f, 0.07f, 0.09f }, 1 };
  if (ckBox(u, v, 0.86f, 0.70f, 1.0f, 0.75f)) return { { 0.4f, 0.41f, 0.46f }, 1 };                              // drawbar
  const float hell = mtKaputt ? (((int)(u * 9 + v * 3) & 1) ? 0.6f : 0.8f) : 1;
  if (ckRund(u, v, 0.14f, 0.20f, 0.40f, 0.48f, 0.03f)) return { mtKaputt ? SbF{ 0.12f, 0.13f, 0.17f } : SbF{ 0.5f, 0.78f, 1 }, 1 };
  if (ckBox(u, v, 0.585f, 0.24f, 0.60f, 0.80f) || ckBox(u, v, 0.74f, 0.24f, 0.755f, 0.80f)) return { { 0.55f, 0.56f, 0.6f }, 1 };     // door
  if (ckBox(u, v, 0.04f, 0.54f, 0.86f, 0.64f)) return { sbHex(0xFF8A20) * hell, 1 };
  if (ckRund(u, v, 0.02f, 0.06f, 0.88f, 0.84f, 0.09f)) return { sbHex(0xF2F0E8) * hell * (1.1f - 0.25f * v), 1 };
  return CK_NICHTS;
}
static SbFA mtMalTonne(float u, float v) {
  if (!ckRund(u, v, 0.08f, 0.02f, 0.92f, 0.98f, 0.14f)) return CK_NICHTS;
  return { ((int)(v * 5) & 1 ? sbHex(0xF4F4F4) : sbHex(0xE8302C)) * (1.25f - 0.6f * u), 1 };
}
static SbFA mtMalBallen(float u, float v) {                   // bale of straw
  if (!ckRund(u, v, 0.03f, 0.06f, 0.97f, 0.98f, 0.08f)) return CK_NICHTS;
  return { sbHex(0xE8C24A) * (((int)(v * 7 + u * 2) & 1) ? 1.0f : 0.84f) * (ckBox(u, v, 0.3f, 0, 0.36f, 1) || ckBox(u, v, 0.64f, 0, 0.7f, 1) ? 0.6f : 1.0f), 1 };
}

static bool mtBauen() {                                       // once: memory and sprites
  if (mtDa) return true;
  if (!sbStart()) return false;
  if (!mtH) {
    mtH = (float *)ps_malloc(MT_N * sizeof(float)); mtU = (float *)ps_malloc(MT_N * sizeof(float)); mtT = (uint8_t *)ps_malloc(MT_N);
    mtErde = (uint16_t *)ps_malloc(128 * 64 * 2); mtHudGrund = (uint16_t *)ps_malloc(LCD_B * MT_KOPF * 2);
  }
  if (!mtH || !mtU || !mtT || !mtErde || !mtHudGrund) return false;
  frFigurenBauen();
  sbSchrift(mtDoppelB, ":", 10, { 1, 1, 1 }, { 1, 0.92f, 0.6f }, { 0.1f, 0.1f, 0.3f }, 1.2f);
  static const uint32_t LACK[3] = { 0x2C7CF0, 0xF0C020, 0x30B060 };
  bool gut = mtDoppelB.px != nullptr;
  gut &= ckBildNeu(mtKarosse, 174, 78, 87, mtMalKarosse);     // twice the size: it gets turned
  for (int i = 0; i < MT_RAEDER; i++) { mtRadDreh = i * (1.5708f / MT_RAEDER); gut &= ckBildNeu(mtRadB[i], 39, 39, 39, mtMalRad); }
  for (int k = 0; k < 2; k++) {
    mtKaputt = k;
    for (int i = 0; i < 3; i++) { ckLack = sbHex(LACK[i]); gut &= ckBildNeu(mtAutoB[i][k], 69, 28, 69, mtMalAuto); }
    ckLack = sbHex(0x8A5CD8); gut &= ckBildNeu(mtBusB[k], 78, 40, 78, mtMalBus);
    gut &= ckBildNeu(mtWagenB[k], 75, 39, 75, mtMalWagen);
  }
  mtKaputt = false;
  gut &= ckBildNeu(mtFassB[0], 42, 54, 21, mtMalTonne);
  gut &= ckBildNeu(mtFassB[1], 54, 42, 27, mtMalBallen);
  return mtDa = gut;
}

// ---- Stadium: stands, crowd and floodlights stand still behind everything (sbSchicht)
static bool mtHalleBauen(uint8_t nr) {
  if (!mtBauen()) return false;
  const MtHalle &f = MT_HALLE[nr];
  if (mtHalle != nr) {
    mtHalle = nr;
    for (int d = 0; d < 64; d++)                              // soil: crust, layers, pebbles
      for (int x = 0; x < 128; x++) {
        SbF c = sbMix(f.erde, f.tief, 0.9f * sbG(d / 56.0f)) * (0.93f + 0.14f * sbWeich(x * 0.5f, d * 0.12f));
        const float lage = fabsf(fmodf(d + 5 * sbWeich(x * 0.5f + 20, 3.3f), 17.0f) - 8.5f);
        if (d > 7) c = c * (1 - 0.14f * sbG(1.6f - lage));
        if (d > 8 && sbWeich(x * 1.0f + 3, d * 1.0f + 7) > 0.86f) c = sbMix(c, f.kante, 0.45f);
        if (d < 3) c = sbMix(f.kante, SB_WEISS, d ? 0.0f : 0.3f); else if (d < 5) c = sbMix(f.kante, f.tief, 0.55f); else if (d < 8) c = sbMix(f.kante * 0.8f, c, (d - 4) / 4.0f);
        mtErde[d * 128 + x] = frPack(c, x, d);
      }
  }
  static const uint32_t HEMD[6] = { 0xE84A4A, 0x4A8CE8, 0xF0D040, 0x50C070, 0xF0F0F0, 0xE070C0 };
  sbSaat = 4242 + nr;
  for (int y = 0; y < LCD_H; y++)
    for (int x = 0; x < LCD_B; x++) {
      SbF c;
      if (y < 126) c = sbMix(f.oben, f.unten, powf(y / 126.0f, 1.4f));
      else if (y < 184) {                                     // stands with people
        c = f.tribuene * (1.1f - 0.3f * (y - 126) / 58.0f);
        if (y > 130 && (y & 3) != 3 && (x % 5) < 3 && sbRnd() < 0.8f) c = sbMix(c, sbHex(HEMD[(int)(sbRnd() * 6) % 6]), f.nacht ? 0.45f : 0.7f);
        if ((y & 15) == 15) c = c * 0.7f;
      } else if (y < 194) c = (x / 40) & 1 ? sbHex(0xE8E8F0) : f.ring;                  // boards
      else c = sbMix(f.erde, f.tief, 0.35f + 0.3f * sbG((y - 194) / 86.0f)) * (f.nacht ? 0.8f : 1.0f);
      sbSchicht[y * LCD_B + x] = frPack(c, x, y);
    }
  for (int m = 0; m < 2; m++) {                               // two masts
    const int mx = m ? 206 : 34;
    for (int y = 64; y < 126; y++) for (int x = mx - 1; x <= mx + 1; x++) sbSchicht[y * LCD_B + x] = rgb565(90, 94, 110);
    for (int y = 52; y < 64; y++)
      for (int x = mx - 12; x <= mx + 12; x++) sbSchicht[y * LCD_B + x] = ((x - mx + 12) % 6 > 1 && (y - 52) % 6 > 1) ? (f.nacht ? rgb565(255, 250, 210) : rgb565(210, 214, 225)) : rgb565(60, 64, 80);
    if (f.nacht)
      for (int y = 0; y < 112; y++)
        for (int x = max(0, mx - 50); x < min((int)LCD_B, mx + 50); x++) {
          const float q = 1 - ((x - mx) * (x - mx) + (y - 58) * (y - 58)) / 2500.0f;
          if (q > 0) { uint16_t &z = sbSchicht[y * LCD_B + x]; z = sbPlus565(z, (int)(q * q * 12), (int)(q * q * 24), (int)(q * q * 9)); }
        }
  }
  memcpy(mtHudGrund, sbSchicht, LCD_B * MT_KOPF * 2);
  mtHud = mtKarte = true;
  return true;
}

// ---- Picture
static int16_t mtYs[LCD_B], mtYu[LCD_B];                      // row of the surface and of the ground below wood
static uint8_t mtKa[LCD_B], mtTy[LCD_B], mtTx[LCD_B];
static uint16_t mtWasserF[9];
static uint8_t  mtWelle = 0;
static int      mtFrei = LCD_H, mtFreiAlt = LCD_H;            // above this row there is no ground, now and in the picture before
static inline float mtSx(float x) { return x - mtKamX; }
static inline float mtSy(float y) { return MT_LINIE - (y - mtKamY); }

static void mtBodenMalen() {                                  // the ground, and the stadium wherever it shows through
  for (int i = 0; i < 8; i++) mtWasserF[i] = sb565(sbMix(sbHex(0x2C9CE8), sbHex(0x0C3C90), i / 7.0f));
  mtWasserF[8] = rgb565(190, 240, 255);
  mtWelle = (uint8_t)(mtUhr * 14);
  mtFrei = LCD_H;
  for (int x = 0; x < LCD_B; x++) {
    const float wx = mtKamX + x, ys = mtSy(mtHoehe(wx));
    const int i = (int)floorf(ys), k = constrain((int)floorf(wx * 0.5f + 0.5f), 0, mtI - 1);
    mtYs[x] = constrain(i, -1, LCD_H);
    mtKa[x] = (uint8_t)((1 - (ys - i)) * 32);
    mtTy[x] = mtT[k];
    mtYu[x] = (int16_t)constrain(mtSy(mtU[k]), -1.0f, (float)LCD_H);
    mtTx[x] = (int)floorf(wx) & 127;
    mtFrei = min(mtFrei, (int)mtYs[x]);
  }
  mtFrei = max(mtFrei, MT_KOPF);
  beideKerne([](bool oben) {
    uint16_t *p = tft.getBuffer();
    const int m = (mtFrei + LCD_H) / 2;                       // half of the ground for each core
    for (int y = oben ? mtFrei : m; y < (oben ? m : LCD_H); y++) {
      uint16_t *z = p + y * LCD_B;
      const uint16_t *hinten = sbSchicht + y * LCD_B;
      for (int x = 0; x < LCD_B; x++) {
        const int d = y - mtYs[x], tx = mtTx[x];
        if (d < 0) { z[x] = hinten[x]; continue; }
        uint16_t c;
        switch (mtTy[x]) {
          case MB_ERDE:    c = mtErde[min(d, 63) * 128 + tx]; break;
          case MB_SCHLAMM: c = d < 2 ? rgb565(128, 92, 52) : ((tx + d * 3) & 7) == 0 ? rgb565(84, 54, 28) : rgb565(62, 38, 18); break;
          case MB_WASSER:  c = d < 2 || (d < 4 && ((tx + mtWelle) & 8)) ? mtWasserF[8] : mtWasserF[min(d >> 2, 7)]; break;
          default:         c = y >= mtYu[x] ? mtErde[min(y - mtYu[x], 63) * 128 + tx]                                   // planks on a frame
                             : d < 3 ? (d ? rgb565(214, 160, 92) : rgb565(246, 214, 150)) : (tx & 7) == 0 || ((tx + d) & 15) == 0 ? rgb565(120, 78, 40) : rgb565(176, 124, 66);
        }
        z[x] = d ? c : sbMisch565(hinten[x], c, mtKa[x]);
      }
    }
  });
  const int ab = min(mtFrei, mtFreiAlt);
  tft.neu(0, ab, LCD_B, LCD_H - ab);
  mtFreiAlt = mtFrei;
}

// sprite painted twice as big, turned around its middle at (cx, cy); w > 0 lifts its right end. dreck 0..32: muddy
static void mtDrehBild(const SbSprite &s, float cx, float cy, float w, bool spiegel, int dreck) {
  const float c = cosf(w), si = sinf(w), hb = s.b * 0.25f, hh = s.h * 0.25f, ex = fabsf(c) * hb + fabsf(si) * hh + 1.5f, ey = fabsf(si) * hb + fabsf(c) * hh + 1.5f;
  int x = (int)floorf(cx - ex), y = (int)floorf(cy - ey), b = (int)(2 * ex) + 2, h = (int)(2 * ey) + 2;
  if (!s.px || !sbKlipp(x, y, b, h)) return;
  uint16_t *p = tft.getBuffer();
  const int32_t du = (int32_t)((spiegel ? -2 : 2) * c * 65536), dv = (int32_t)(2 * si * 65536), sb = s.b, sh = s.h;
  for (int j = y; j < y + h; j++) {
    const float dx = x + 0.5f - cx, dy = j + 0.5f - cy, u = c * dx - si * dy, v = si * dx + c * dy;
    int32_t mu = (int32_t)((((spiegel ? -u : u) + hb) * 2 - 0.5f) * 65536), mv = (int32_t)(((v + hh) * 2 - 0.5f) * 65536);      // place in the big sprite, 16.16
    uint16_t *z = p + j * LCD_B + x;
    for (int i = 0; i < b; i++, mu += du, mv += dv) {
      const int iu = mu >> 16, iv = mv >> 16;
      if (iu < -1 || iv < -1 || iu >= sb || iv >= sh) continue;
      int a = 0, rot = 0, gruen = 0, blau = 0;
      for (int k = 0; k < 4; k++) {                           // four points of the big sprite make one of the picture
        const int qu = iu + (k & 1), qv = iv + (k >> 1);
        if (qu < 0 || qv < 0 || qu >= sb || qv >= sh) continue;
        const int q = s.a[qv * sb + qu];
        if (!q) continue;
        const uint16_t f = s.px[qv * sb + qu];
        a += q; rot += (f >> 11) * q; gruen += (f >> 5 & 63) * q; blau += (f & 31) * q;
      }
      if (a < 4) continue;
      rot >>= 7; gruen >>= 7; blau >>= 7;                     // colour times coverage: no division needed
      if (dreck) { rot += (((12 * a) >> 7) - rot) * dreck >> 5; gruen += (((15 * a) >> 7) - gruen) * dreck >> 5; blau += (((4 * a) >> 7) - blau) * dreck >> 5; }
      if (a < 128) { const uint16_t d = z[i]; rot += (d >> 11) - (((d >> 11) * a) >> 7); gruen += (d >> 5 & 63) - (((d >> 5 & 63) * a) >> 7); blau += (d & 31) - (((d & 31) * a) >> 7); }
      z[i] = rot << 11 | gruen << 5 | blau;
    }
  }
  sbMerke(x, y, b, h);
}
// sprite as it is, its middle at (cx, cy), muddy by dreck 0..32
static void mtBildTon(const SbSprite &s, float cx, float cy, int dreck) {
  const int x0 = (int)floorf(cx - s.b * 0.5f + 0.5f), y0 = (int)floorf(cy - s.h * 0.5f + 0.5f);
  int x = x0, y = y0, b = s.b, h = s.h;
  if (!s.px || !sbKlipp(x, y, b, h)) return;
  uint16_t *p = tft.getBuffer();
  for (int j = y; j < y + h; j++) {
    const uint16_t *px = s.px + (j - y0) * s.b + (x - x0);
    const uint8_t  *al = s.a + (j - y0) * s.b + (x - x0);
    uint16_t *z = p + j * LCD_B + x;
    for (int i = 0; i < b; i++) {
      const int a = al[i];
      if (!a) continue;
      const uint16_t f = dreck ? sbMisch565(px[i], rgb565(96, 62, 30), dreck) : px[i];
      z[i] = a >= 32 ? f : sbMisch565(z[i], f, a);
    }
  }
  sbMerke(x, y, b, h);
}
// sprite standing on row boden around cx, pressed down to teil of its height
static void mtFlachBild(const SbSprite &s, float cx, float boden, float teil) {
  if (!s.px) return;
  const int hh = max(2, (int)(s.h * teil + 0.5f)), x0 = (int)floorf(cx - s.b * 0.5f + 0.5f), y0 = (int)floorf(boden + 0.5f) - hh;
  int x = x0, y = y0, b = s.b, h = hh;
  if (!sbKlipp(x, y, b, h)) return;
  uint16_t *p = tft.getBuffer();
  for (int j = y; j < y + h; j++) {
    const int q = min((j - y0) * s.h / hh, s.h - 1);
    const uint16_t *px = s.px + q * s.b + (x - x0);
    const uint8_t  *al = s.a + q * s.b + (x - x0);
    uint16_t *z = p + j * LCD_B + x;
    for (int i = 0; i < b; i++) { const int a = al[i]; if (a >= 32) z[i] = px[i]; else if (a) z[i] = sbMisch565(z[i], px[i], a); }
  }
  sbMerke(x, y, b, h);
}

static void mtTruckMalen() {
  const MtTruck &t = mtTruck;
  const float c = cosf(t.w), s = sinf(t.w), mx = t.x, my = t.y + MT_R, hub = 17 * MT_GR + constrain(t.feder, -9.0f, 5.0f);
  const float kx = mx - hub * s, ky = my + hub * c;           // middle of the body
  const int dreck = (int)(t.dreck * 15);
  if (t.luft) { const float g = mtHoehe(t.x); sbSchatten(mtSx(t.x), mtSy(g) + 2, max(14.0f, 38 - 0.12f * (t.y - g)), 4, max(0.08f, 0.4f - 0.004f * (t.y - g))); }
  for (int k = -1; k <= 1; k += 2) {                          // springs, then the body, the wheels in front of it
    const float rx = mx + k * MT_D * c, ry = my + k * MT_D * s;
    frStrich(mtSx(rx), mtSy(ry), mtSx(kx + k * 19 * c + 8 * s), mtSy(ky + k * 19 * s - 8 * c), 2.2f, sbHex(0xFFD228));
    frStrich(mtSx(rx), mtSy(ry), mtSx(kx + k * 6 * c + 9 * s), mtSy(ky + k * 6 * s - 9 * c), 1.8f, { 0.3f, 0.31f, 0.36f });
  }
  mtDrehBild(mtKarosse.st[0], mtSx(kx), mtSy(ky), t.w, t.blick < 0, dreck / 2);
  const float viertel = t.dreh / 1.5708f;
  const SbSprite &rad = mtRadB[(int)((ceilf(viertel) - viertel) * MT_RAEDER) % MT_RAEDER].st[0];     // rolls clockwise when it drives to the right
  for (int k = -1; k <= 1; k += 2) mtBildTon(rad, mtSx(mx + k * MT_D * c), mtSy(my + k * MT_D * s) + (mtTypBei(t.x + k * MT_D) == MB_SCHLAMM && !t.luft ? 4 : 0), dreck);
}
static void mtDingeMalen() {
  for (auto &d : mtDing) {
    if (!d.da || d.x < mtKamX - 60 || d.x > mtKamX + LCD_B + 60) continue;
    const int k = d.heil < 0.66f;
    const CkBild &q = d.art == MA_AUTO ? mtAutoB[d.farbe % 3][k] : d.art == MA_BUS ? mtBusB[k] : mtWagenB[k];
    mtFlachBild(q.st[0], mtSx(d.x), mtSy(mtHoehe(d.x)) + 1, 0.3f + 0.7f * d.heil);
  }
  for (auto &f : mtFass) {
    if (!f.zustand) continue;
    const SbSprite &s = mtFassB[f.art & 1].st[0];
    mtDrehBild(s, mtSx(f.x), mtSy(f.y + s.h * 0.25f), f.w, false, 0);
  }
}

static void mtHudMalen() {                                    // into sbSchicht: time, how many are left, where they are
  if (mtHud) {
    memcpy(sbSchicht, mtHudGrund, LCD_B * 28 * 2);
    char z[12];
    mtSekAlt = (int)mtZeit; mtRestAlt = mtRestN;
    snprintf(z, sizeof(z), "%d:%02d", mtSekAlt / 60, mtSekAlt % 60);
    auto bild = [](char c) -> const SbSprite & { return c == ':' ? mtDoppelB : frZahl[c == 'x' ? 10 : c - '0']; };
    int b = 9, x;
    for (char *c = z; *c; c++) b += bild(*c).b - 9;
    x = 120 - b / 2;
    for (char *c = z; *c; c++) { const SbSprite &s = bild(*c); sbBildFest(s, x, 15 - s.h / 2); x += s.b - 9; }
    for (int y = 9; y < 20; y++)                              // a little car, and how many are left to flatten
      for (int i = 8; i < 30; i++) if (Pinsel::kasten(i, y, 19, 16, 22, 7, 2.5f) < 0 || Pinsel::kasten(i, y, 18.5f, 12, 11, 6, 2) < 0) sbSchicht[y * LCD_B + i] = y > 12 ? rgb565(240, 70, 60) : rgb565(170, 215, 250);
    snprintf(z, sizeof(z), "x%d", mtRestN);
    x = 30;
    for (char *c = z; *c; c++) { const SbSprite &s = bild(*c); sbBildFest(s, x, 15 - s.h / 2); x += s.b - 9; }
    sbHolen(0, 0, LCD_B, 28);
    mtHud = false;
  }
  if (!mtKarte) return;
  memcpy(sbSchicht + 28 * LCD_B, mtHudGrund + 28 * LCD_B, LCD_B * (MT_KOPF - 28) * 2);
  auto ort = [](float x) { return 24 + (int)(192 * sbG(x / max(1.0f, mtBreite))); };
  for (int y = 31; y <= 33; y++) for (int i = 24; i <= 216; i++) sbSchicht[y * LCD_B + i] = sbMisch565(sbSchicht[y * LCD_B + i], rgb565(6, 8, 30), 18);
  for (auto &d : mtDing) if (d.da) { const int i = ort(d.x); const uint16_t f = d.heil > 0 ? rgb565(255, 70, 60) : rgb565(120, 124, 140); for (int y = 29; y <= 35; y++) { sbSchicht[y * LCD_B + i] = f; sbSchicht[y * LCD_B + i + 1] = f; } }
  mtOrtAlt = ort(mtTruck.x);
  for (int y = 28; y <= 36; y++) for (int i = mtOrtAlt - 4; i <= mtOrtAlt + 4; i++) if ((i - mtOrtAlt) * (i - mtOrtAlt) + (y - 32) * (y - 32) < 15) sbSchicht[y * LCD_B + i] = 0xFFFF;
  sbHolen(0, 28, LCD_B, MT_KOPF - 28);
  mtKarte = false;
}

static void mtBildMalen(uint32_t jetzt) {
  sbDreh = 0;
  sbKlippY = LCD_H;
  mtHudMalen();
  mtBodenMalen();
  for (int i = 0; i < sbAltN; i++) {                          // what moved above the ground in the picture before: the stadium comes back
    const SbR &a = sbAlt[i];
    if (a.y < mtFrei) sbHolen(a.x, a.y, a.b, min((int)a.h, mtFrei - a.y));
  }
  sbAltN = 0;
  mtDingeMalen();
  mtTruckMalen();
  sbFunkenMalen();
  sbAnsageMalen(jetzt);
}

// ---- Rules
static void mtPhaseSetzen(uint8_t p) {
  mtPhase = p;
  mtSeit = millis();
  const uint8_t licht = p == MT_ENDE ? 12 : p == MT_JUBEL ? 17 : 15;
  if (rennPhase != licht) { rennPhase = licht; rennSeit = mtSeit; }
  mtHud = true;
}
static void mtDruck(float xw, float menge) {                  // a wheel presses on whatever stands at xw
  for (auto &d : mtDing) {
    if (!d.da || d.heil <= 0 || fabsf(xw - d.x) > d.b) continue;
    const float vor = d.heil, sx = mtSx(d.x), sy = mtSy(mtHoehe(d.x) + d.hoch * (0.3f + 0.7f * d.heil));
    d.heil = max(0.0f, d.heil - menge * (d.art == MA_AUTO ? 1.0f : 0.7f));
    if ((int)ceilf(vor * 3) != (int)ceilf(d.heil * 3)) {      // it cracks in three steps
      klang(KL_HART, 200, d.heil > 0 ? 170 : 120);
      sbFunken(sx, sy, d.heil > 0 ? 6 : 12, 130, { 0.8f, 0.9f, 1 }, 0.5f, 2.2f);
      sbRingBlitz(SB_WEISS);
      mtKarte = true;
    }
    if (d.heil > 0) return;
    mtRestN--;
    mtHud = true;
    klang(KL_BOMBE, 170, 300);
    if (mtRestN > 0) sbAnsage("FLAT!", 84, 650, SB_WEISS, MT_HALLE[mtHalle].ring, MT_HALLE[mtHalle].ring * 0.5f, 18);
    return;
  }
}
// one step of driving; gas: 1 to the right, -1 to the left
static void mtSchritt(float dt, int gas, bool hop) {
  MtTruck &t = mtTruck;
  const uint8_t typ = mtTypBei(t.x);
  if (!t.luft) {
    float kraft = gas * MT_KRAFT - t.vx * (gas ? 1.4f : 3.2f) - 340 * sinf(atan2f(mtGr - mtGl, 2 * MT_D));
    if (typ == MB_SCHLAMM) kraft -= t.vx * 5.5f; else if (typ == MB_WASSER) kraft -= t.vx * 1.5f;
    t.vx += kraft * dt;
    if (hop) { t.luft = true; t.salto = false; t.om = 0; t.luftS = 0; t.vy = max(t.vy, 0.0f) + MT_HOP; klang(KL_SCHLEUDER, 150, 300); }
  } else t.vx += gas * 50 * dt;
  t.vx = constrain(t.vx, -MT_VMAX, MT_VMAX);
  if (gas) t.blick = gas;
  t.x += t.vx * dt;
  if (t.x < 54) { t.x = 54; t.vx = fabsf(t.vx) * 0.3f; }     // tyre walls at both ends
  if (t.x > mtBreite - 54) { t.x = mtBreite - 54; t.vx = -fabsf(t.vx) * 0.3f; }
  t.dreh += t.vx * dt / MT_R;
  mtGl = mtRadBoden(t.x - MT_D); mtGr = mtRadBoden(t.x + MT_D);
  const float g = (mtGl + mtGr) / 2, hang = atan2f(mtGr - mtGl, 2 * MT_D), erde = (mtHoehe(t.x - MT_D) + mtHoehe(t.x + MT_D)) / 2;     // with and without what stands on the ground
  if (!t.luft) {
    const bool kante = t.vy > MT_AB && erde < mtE0 + t.vy * dt - 0.3f;      // the bare ground breaks away while the truck climbs: only a ramp does that
    if (kante || g < t.y - 6) {                               // ... or it drives off an edge
      t.luft = true; t.luftS = 0;
      if (!kante) t.vy = min(t.vy, 0.0f); else if (typ == MB_HOLZ) t.vy *= 1.5f;      // the springs throw it off a ramp
      const float dauer = 2 * t.vy / MT_G;
      t.salto = kante && typ == MB_HOLZ && dauer > 0.75f && fabsf(t.vx) > 70;      // long enough in the air: once around, and back on the wheels
      t.om = t.salto ? t.blick * 6.28318f / (dauer * 0.95f) : 0;
      t.y += t.vy * dt;
    } else {                                                  // cars are rolled over, they do not throw the truck up
      t.y += (g - t.y) * min(1.0f, dt * 60);
      t.vy += ((erde - mtE0) / dt - t.vy) * 0.25f;
      t.w += (hang - t.w) * min(1.0f, dt * 16);
    }
  } else {
    t.vy -= MT_G * dt; t.y += t.vy * dt; t.luftS += dt;
    if (t.salto) t.w += t.om * dt; else t.w += -t.w * min(1.0f, dt * 1.2f);
    if (t.y <= g) {                                           // down again: the harder, the flatter what lies below
      const float wucht = -t.vy, sx = mtSx(t.x), sy = mtSy(g);
      t.y = g; t.luft = false; t.vy = 0;
      t.federV -= wucht * 0.08f;
      t.w -= 6.28318f * roundf(t.w / 6.28318f);
      if (wucht > 100) {
        mtDruck(t.x - MT_D, wucht / 380); mtDruck(t.x + MT_D, wucht / 380);
        klang(KL_SCHLAEGER, (uint8_t)constrain(wucht, 90.0f, 240.0f), 150);
        sbFunken(sx, sy, 6, 90, MT_HALLE[mtHalle].erde + SbF{ 0.25f, 0.25f, 0.25f }, 0.4f, 2.6f);
      }
      if (t.salto && t.luftS > 0.6f) { klang(KL_REIHE, 220, 300); sbAnsage("FLIP!", 84, 800, SB_WEISS, sbHex(0xFFD228), sbHex(0xFF8020), 20); }
      t.salto = false; t.om = 0;
    }
  }
  mtE0 = erde;
  t.federV += (-t.feder * 190 - t.federV * 13) * dt;
  t.feder += t.federV * dt;
  if (t.luft) return;
  const float druck = dt * 0.65f * (0.3f + min(1.0f, fabsf(t.vx) / 60));
  mtDruck(t.x - MT_D, druck); mtDruck(t.x + MT_D, druck);
  if (typ == MB_SCHLAMM) t.dreck = min(1.0f, t.dreck + dt * 0.9f * fabsf(t.vx) / 50);
  else if (typ == MB_WASSER) t.dreck = max(0.0f, t.dreck - dt * 2.5f);
  if ((typ == MB_SCHLAMM || typ == MB_WASSER) && fabsf(t.vx) > 12 && mtUhr > mtSpritzAb) {      // it splashes behind the wheels
    mtSpritzAb = mtUhr + 0.07f;
    if (typ == MB_SCHLAMM && esp_random() % 4 == 0) klang(KL_LOCH, 60, 380);
    sbFunken(mtSx(t.x - t.blick * MT_D), mtSy(t.y) - 2, 2, 100, typ == MB_SCHLAMM ? sbHex(0x8A5A2C) : sbHex(0x90D8FF), 0.45f, 2.6f);
  }
  for (auto &f : mtFass) {                                    // what stands in the way flies off
    if (f.zustand != 1 || fabsf(t.x + t.blick * 27 - f.x) > 19 || t.y > f.y + 32 || fabsf(t.vx) < 20) continue;
    f.zustand = 2; f.vx = t.vx * 1.25f + t.blick * 40; f.vy = 190 + fabsf(t.vx) * 0.5f; f.om = -t.blick * 9;
    klang(KL_BANDE, 200, 220);
  }
}
static void mtFassWeiter(float dt) {
  for (auto &f : mtFass) {
    if (f.zustand < 2) continue;
    f.vy -= MT_G * 1.6f * dt;
    f.x += f.vx * dt; f.y += f.vy * dt; f.w += f.om * dt;
    const float g = f.x > 0 && f.x < mtBreite ? mtHoehe(f.x) : -200;
    if (f.y > g) continue;
    if (f.zustand == 2 && g > -100) { f.zustand = 3; f.y = g; f.vy = -f.vy * 0.45f; f.vx *= 0.6f; klang(KL_BANDE, 120, 300); }     // bounces once
    else { f.zustand = 0; sbFunken(mtSx(f.x), mtSy(g), 6, 80, { 0.8f, 0.8f, 0.8f }, 0.4f, 2.4f); }
  }
}
// drives alone: over the nearest car that still stands, to and fro
static int mtSelbst(bool &hop) {
  const MtTruck &t = mtTruck;
  const MtDing *ziel = nullptr;
  for (auto &d : mtDing) if (d.da && d.heil > 0 && (!ziel || fabsf(d.x - t.x) < fabsf(ziel->x - t.x))) ziel = &d;
  hop = false;
  if (!ziel) return 0;
  if (t.x < ziel->x - 110) mtSelbstHin = 1; else if (t.x > ziel->x + 110) mtSelbstHin = -1;
  hop = !t.luft && fabsf(ziel->x - t.x) < 45 && esp_random() % 150 == 0;
  return mtSelbstHin;
}

static void mtArenaAnfangen(uint8_t nr) {
  mtArena = nr;
  mtHalleBauen(nr - 1);
  mtArenaBauen(nr);
  for (auto &k : sbFunke) k.rest = 0;
  mtTruck = MtTruck();
  mtTruck.x = 90; mtTruck.blick = 1;
  mtGl = mtGr = mtE0 = mtTruck.y = mtHoehe(90);
  mtKamX = 0; mtKamY = mtHoehe(90) - 8;
  mtSelbstHin = 1;
  memcpy(tft.getBuffer(), sbSchicht, LCD_B * LCD_H * 2);
  tft.ganzNeu();
  sbAltN = 0;
  mtFreiAlt = LCD_H;
  sbRingFarbe(MT_HALLE[mtHalle].ring);
}

// ---- Flow
static void mtZeitLaden() {                                   // best time, once
  static bool da = false;
  if (da) return;
  da = true;
  mtRekord = nvs.isKey("monsterzeit") ? nvs.getUInt("monsterzeit", 0) : 0;
}
static uint32_t mtZehntel() { return (uint32_t)(mtZeit * 10); }
static void mtTafel() {                                       // start panel in front of the first arena
  mtArenaAnfangen(1);
  mtPhaseSetzen(MT_TAFEL);
  mtBildMalen(0);
  sbAltN = 0;
  const SbF rand = MT_HALLE[mtHalle].ring;
  startKnopf(MITTE_X, START_Y);
  sbGlas(40, 196, 160, mtRekord ? 52 : 32, 15, rand, 0.68f);
  sbText("MONSTER TRUCK", 120, 212, 8.5f, { 1, 1, 1 }, { 1, 0.85f, 0.5f }, { 0.6f, 0.25f, 0.05f });
  if (mtRekord) { char z[20] = "BEST "; ckZeitText(z + 5, sizeof(z) - 5, mtRekord); sbText(z, 120, 233, 7.5f, { 1, 0.95f, 0.7f }, { 1, 0.7f, 0.25f }, { 0.6f, 0.3f, 0.05f }); }
  sbAltN = 0;
  mtBildSeit = millis();
}
static void zeigeMonster() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  const bool wecken = anzeige == ANZ_AUS;
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  mtZeitLaden();
  if (!mtHalleBauen(0)) { blitz(BLITZ_FEHLER); zeigePlayer(); return; }
  anzeige = ANZ_MONSTER;
  aktivSeit = millis();
  rennPolizei = 0; rennSchild = false; rennBummSeit = 0;
  sbSpielStart();
  sbAnsageSeit = 0;
  mtSelbstAn = false;
  mtTafel();
  if (wecken) blkBlende(BLK_HELL);
}
static void mtStarten() {
  mtUhr = mtZeit = mtRest = mtSpritzAb = 0;
  mtNeuRekord = false;
  mtHopNeu = false;
  mtFinger = 0;
  mtBilder = 0; mtLos = millis();
  sbMessNeu();
  klang(KL_START);
  mtArenaAnfangen(1);
  mtPhaseSetzen(MT_FAHRT);
  sbAnsage("ARENA 1", 84, 1400, SB_WEISS, MT_HALLE[mtHalle].ring, MT_HALLE[mtHalle].ring * 0.5f, 22);
  mtBildSeit = millis();
}
static void monsterTaste(uint8_t neu) {
  if (mtPhase == MT_TAFEL) { mtSelbstAn = false; mtStarten(); return; }
  if (mtPhase == MT_ENDE) { if (millis() - mtSeit > 700) { mtSelbstAn = false; mtStarten(); } return; }
  if ((neu & (T_GRUEN | T_ROT)) && sbBeide(neu | tastenJetzt)) mtHopNeu = true;      // the second of the two goes down
  if (neu & T_WEISS) { klang(KL_SPUR, 230, 190); klang(KL_SPUR, 200, 240); }         // horn
}
static void monsterGeste(uint8_t art, int, int) {
  if (art != G_TIPP) return;
  if (mtPhase == MT_TAFEL || (mtPhase == MT_ENDE && millis() - mtSeit > 700)) { mtSelbstAn = false; mtStarten(); }
}
static void mtLogbuch(uint32_t jetzt, const char *wie) {
  char z[12];
  ckZeitText(z, sizeof(z), mtZehntel());
  logbuch.printf("Monster truck: %s after %s in arena %u, %u ms per frame%s\n", wie, z, mtArena, (unsigned)((jetzt - mtLos) / max((uint32_t)1, mtBilder)), mtSelbstAn ? " (demo)" : "");
}
// web: the game drives alone
static void monsterDemo(bool an) {
  if (!an) { if (anzeige == ANZ_MONSTER && mtSelbstAn) { if (mtPhase != MT_ENDE) mtLogbuch(millis(), "stopped"); zeigeMonster(); } return; }
  zeigeMonster();
  if (anzeige != ANZ_MONSTER) return;
  mtStarten();
  mtSelbstAn = true;
}
static void mtVorbei(uint32_t jetzt) {                        // all three arenas flat: the time on a panel
  const uint32_t zeit = mtZehntel();
  mtLogbuch(jetzt, "done");
  mtNeuRekord = !mtSelbstAn && (!mtRekord || zeit < mtRekord);
  if (mtNeuRekord) { mtRekord = zeit; nvs.putUInt("monsterzeit", mtRekord); }
  mtPhaseSetzen(MT_ENDE);
  aktivSeit = jetzt;
  sbAnsageSeit = 0;
  mtBildMalen(jetzt);
  sbAltN = 0;
  char z[24];
  sbGlas(30, 40, 180, 196, 20, MT_HALLE[mtHalle].ring, 0.76f);
  ckZeitText(z, sizeof(z), zeit);
  sbText(z, 120, 72, 22, { 1, 1, 0.9f }, { 1, 0.75f, 0.2f }, { 1, 0.4f, 0.05f });
  if (mtNeuRekord) sbText("BEST TIME!", 120, 107, 12, { 1, 0.8f, 0.95f }, { 1, 0.25f, 0.6f }, { 1, 0.1f, 0.5f });
  else if (mtRekord) { strcpy(z, "BEST "); ckZeitText(z + 5, sizeof(z) - 5, mtRekord); sbText(z, 120, 107, 9, { 1, 0.95f, 0.7f }, { 1, 0.7f, 0.25f }, { 0.6f, 0.3f, 0.05f }); }
  startKnopf(MITTE_X, ENDE_Y);
  klang(mtNeuRekord ? KL_REKORD : KL_ENDE);
}

static void monsterUpdate() {
  const uint32_t jetzt = millis();
  if (anzeige != ANZ_MONSTER || jetzt - mtBildSeit < MT_BILD_MS) return;
  const float dt = min(0.08f, (jetzt - mtBildSeit) / 1000.0f);           // the display takes its time: the game keeps its speed
  mtBildSeit = jetzt;
  if (mtPhase == MT_TAFEL || mtPhase == MT_ENDE) return;
  const uint32_t t0 = micros();
  MtTruck &t = mtTruck;
  mtUhr += dt;
  mtBilder++;

  int gas = (tastenJetzt & T_ROT ? 1 : 0) - (tastenJetzt & T_GRUEN ? 1 : 0);
  const uint8_t finger = !tpUnten ? 0 : tpY < 110 ? 3 : tpX < MITTE_X ? 1 : 2;
  if (finger == 3 && mtFinger != 3) mtHopNeu = true;
  if (finger == 1 || finger == 2) gas = finger == 1 ? -1 : 1;
  mtFinger = finger;
  bool hop = mtHopNeu;
  mtHopNeu = false;
  if (mtSelbstAn) { gas = mtSelbst(hop); aktivSeit = jetzt; }

  for (mtRest += dt; mtRest >= 0.005f; mtRest -= 0.005f) { mtSchritt(0.005f, gas, hop); hop = false; }
  if (hop) mtHopNeu = true;                                   // frame too short for a step: keep the press
  mtFassWeiter(dt);

  if (mtPhase == MT_FAHRT) {
    mtZeit += dt;
    rennTempo = (uint8_t)constrain(fabsf(t.vx) * 255 / MT_VMAX, 0.0f, 255.0f);
    if ((int)mtZeit != mtSekAlt || mtRestN != mtRestAlt) mtHud = true;
    if (abs(24 + (int)(192 * sbG(t.x / max(1.0f, mtBreite))) - mtOrtAlt) >= 2) mtKarte = true;
    if (mtRestN <= 0) {
      mtPhaseSetzen(MT_JUBEL);
      klang(KL_LEVEL);
      sbAnsage("ALL FLAT!", 84, 2200, { 1, 1, 0.8f }, { 0.4f, 1, 0.5f }, { 0.05f, 0.5f, 0.2f }, 21);
    }
  } else if (mtPhase == MT_JUBEL) {
    if (esp_random() % 5 == 0) sbFunken(sbZuf(30, 210), sbZuf(50, 150), 8, 150, BO_FARBE[1 + esp_random() % 7], 0.8f, 3.2f);
    if (jetzt - mtSeit > 2400) {
      if (mtArena >= MT_ARENEN) { mtVorbei(jetzt); return; }
      mtArenaAnfangen(mtArena + 1);
      mtPhaseSetzen(MT_FAHRT);
      char z[12];
      snprintf(z, sizeof(z), "ARENA %u", mtArena);
      sbAnsage(z, 84, 1400, SB_WEISS, MT_HALLE[mtHalle].ring, MT_HALLE[mtHalle].ring * 0.5f, 22);
      mtBildSeit = millis();
      return;
    }
  }

  // camera: a little ahead of the truck, at the height of the ground below it, and up with it when it flies high
  const float vorX = mtKamX, vorY = mtKamY;
  const float zielX = constrain(t.x - LCD_B / 2 + t.blick * 40, 0.0f, max(0.0f, mtBreite - LCD_B)), zielY = max(mtHoehe(t.x) - 8, t.y - 95);
  mtKamX += (zielX - mtKamX) * min(1.0f, dt * 3.5f);
  mtKamY += (zielY - mtKamY) * min(1.0f, dt * 4);
  for (auto &k : sbFunke) { k.x -= mtKamX - vorX; k.y += mtKamY - vorY; }
  sbFunkenWeiter(dt);
  mtBildMalen(jetzt);
  sbMessen("Monster truck", micros() - t0);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
