// Monster truck: drive around and flatten everything, every arena a different one
//   card    its own; the start panel shows the best time
//   drive   red held = drive to the right, green held = to the left, none = brake
//           green and red together = hop, white = horn; finger: left half = left, right half = right, top = hop
// A game is five arenas, each thrown together anew: a stadium with a cheering crowd, a forest, the moon with little
// gravity, a land of sweets, a volcano ... with ramps, hills, trampolines, mud, water and lava, and with things of any
// size to flatten. Cars go flat under the wheels, houses, trees and the like are mown down, crates of TNT blow up and
// take their neighbours along, rockets take off, panes of glass and walls burst when the truck drives through. What counts is the time for all five (best time in NVS "truckzeit",
// tenths of a second). Nothing can go wrong: the truck always comes down on its wheels.
// The arena is one height profile (mtH, a sample every 2 px) with the kind of ground (mtT), built in mtArenaBauen().
// mtSchritt() is all the driving. The background stands still, only the ground and what moves goes to the display.
// Web: /api/cmd?do=demo&n=3 lets it drive alone, with &welt=0..7 always in that world.

#pragma once
#include "cockpit.h"                   // shapes for painting sprites, some of its sprites, time as text
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define MT_KOPF    38                  // time and the like above
#define MT_LINIE   244                 // the camera height lies on this row
#define MT_N       1152                // samples, 2304 px of arena at most
#define MT_GR      1.5f                // size of the truck
#define MT_WEIT    1.4f                // ... and of the arenas: lengths and heights
#define MT_R       (12 * MT_GR)        // radius of the wheels
#define MT_D       (17 * MT_GR)        // half wheelbase
#define MT_G       420.0f              // gravity: the truck floats a little, the jumps get long
#define MT_KRAFT   300.0f
#define MT_VMAX    215.0f
#define MT_HOP     185.0f
#define MT_AB      55.0f               // climbing faster than this, the truck flies on where the ground breaks away
#define MT_DINGE   16
#define MT_FASS    8
#define MT_ARENEN  5
#define MT_WELTEN  8
#define MT_RAEDER  12                  // pictures of a wheel for a quarter turn, then it looks the same again
#define MT_TRIB_O  126                 // stadium: rows of the stands
#define MT_TRIB_H  58
#define MT_BILD_MS 15

enum MtPhase : uint8_t { MT_TAFEL, MT_FAHRT, MT_JUBEL, MT_ENDE };
enum MtBoden : uint8_t { MB_ERDE, MB_SCHLAMM, MB_WASSER, MB_HOLZ, MB_FEDER, MB_LAVA };
enum MtSorteNr : uint8_t { MS_AUTO1, MS_AUTO2, MS_AUTO3, MS_BUS, MS_WAGEN, MS_IGLU, MS_UFO, MS_HAUS, MS_HUETTE, MS_BAUM, MS_TANNE, MS_PILZ, MS_KAKTUS,
                           MS_SCHNEEMANN, MS_LOLLI, MS_RAKETE, MS_TNT, MS_GLAS, MS_MAUER, MS_ZAHL };
struct MtDing  { float x, y, b, hoch, heil, zuend; uint8_t sorte; bool da; };         // middle, ground there, half length, height when whole, 1 = whole .. 0 = flat, fuse
struct MtFass  { float x, y, vx, vy, w, om; uint8_t art, zustand; };                  // barrel, bale or rocket: 1 stands, 2 and 3 flies, 0 gone
struct MtBumm  { float x, y, t; };                           // explosion and how long it has been burning
struct MtSplitter { float x, y, vx, vy, rest; uint16_t farbe; uint8_t gr; };         // shard of glass or piece of brick
struct MtTruck { float x, y, vx, vy, w, om, feder, federV, dreh, dreck, luftS; bool luft, salto; int8_t blick; };
struct MtWelt  { const char *name; SbF oben, unten, erde, tief, kante, fern, ring; float schwer, glatt; uint8_t dinge[4]; };     // gravity and grip, what stands there
static const MtWelt MT_WELT[MT_WELTEN] = {
  { "STADIUM",    sbHex(0x3A9CF0), sbHex(0xCFEFFF), sbHex(0xB07A44), sbHex(0x5A3A22), sbHex(0xE8BC78), sbHex(0x4A5674), sbHex(0xFF8020), 1, 1, { MS_AUTO1, MS_AUTO2, MS_BUS, MS_WAGEN } },
  { "FOREST",     sbHex(0x7CC8E8), sbHex(0xDFF5D0), sbHex(0x6A4A2C), sbHex(0x3A2816), sbHex(0x6CB04A), sbHex(0x2E6E48), sbHex(0x40C050), 1, 1, { MS_BAUM, MS_HUETTE, MS_PILZ, MS_WAGEN } },
  { "DESERT",     sbHex(0x2890E0), sbHex(0xFFE0A8), sbHex(0xD8A860), sbHex(0x8A5A30), sbHex(0xF4D8A0), sbHex(0xC87048), sbHex(0xFF8020), 1, 1, { MS_KAKTUS, MS_AUTO2, MS_BUS, MS_TNT } },
  { "CANDY LAND", sbHex(0xFF9CCB), sbHex(0xFFE8F4), sbHex(0xF4A8C8), sbHex(0xB05C90), sbHex(0xFFFFFF), sbHex(0x9CE0C8), sbHex(0xFF5AA8), 1, 1, { MS_LOLLI, MS_HAUS, MS_PILZ, MS_AUTO3 } },
  { "MOON",       sbHex(0x02030C), sbHex(0x10142C), sbHex(0x8A8C98), sbHex(0x3C3E4A), sbHex(0xD8DAE4), sbHex(0x5A5C6A), sbHex(0x8090FF), 0.4f, 1, { MS_UFO, MS_RAKETE, MS_IGLU, MS_AUTO1 } },
  { "CITY",       sbHex(0x0A1030), sbHex(0x3A3060), sbHex(0x5A5C66), sbHex(0x2A2C34), sbHex(0xA0A4B0), sbHex(0x1A2040), sbHex(0xFFC830), 1, 1, { MS_HAUS, MS_BUS, MS_AUTO1, MS_AUTO2 } },
  { "SNOW",       sbHex(0x6AA8E8), sbHex(0xEAF4FF), sbHex(0xC8D8EC), sbHex(0x6A84A8), sbHex(0xFFFFFF), sbHex(0x9AB8DC), sbHex(0x60C0FF), 1, 0.3f, { MS_SCHNEEMANN, MS_TANNE, MS_IGLU, MS_AUTO3 } },
  { "VOLCANO",    sbHex(0x1A0408), sbHex(0x8A2810), sbHex(0x4A3A38), sbHex(0x1E1414), sbHex(0xFF7A20), sbHex(0x2A1414), sbHex(0xFF3010), 1, 1, { MS_TNT, MS_HUETTE, MS_KAKTUS, MS_RAKETE } } };

static float   *mtH = nullptr, *mtU = nullptr;               // surface, and the ground below a wooden ramp
static uint8_t *mtT = nullptr;
static uint16_t *mtErde = nullptr, *mtHudGrund = nullptr, *mtTrib[2] = { nullptr, nullptr };      // soil 128 wide and 64 deep, sky under the time, the stands quiet and cheering
static MtDing   mtDing[MT_DINGE];
static MtFass   mtFass[MT_FASS];
static MtBumm   mtBumm[4];
static MtSplitter mtSplitter[32];
static MtTruck  mtTruck;
static SbSprite mtKarosse, mtRadB[MT_RAEDER], mtDingB[MS_ZAHL][2], mtFassB[2], mtDoppelB;         // things whole and wrecked
static int      mtI = 0, mtRestN = 0, mtSekAlt = -1, mtRestAlt = -1, mtOrtAlt = -1, mtTribAlt = 0;
static float    mtNiv = 0, mtBreite = 0, mtKamX = 0, mtKamY = 0, mtUhr = 0, mtZeit = 0, mtRest = 0, mtGl = 0, mtGr = 0, mtE0 = 0, mtSpritzAb = 0, mtWackel = 0, mtJubelBis = 0, mtFederAb = 0;
static uint8_t  mtPhase = MT_TAFEL, mtArena = 1, mtWelt = 255, mtFinger = 0, mtLetztes = 255;
static uint32_t mtRekord = 0, mtSeit = 0, mtBildSeit = 0, mtBilder = 0, mtLos = 0;
static bool     mtDa = false, mtHud = true, mtKarte = true, mtHopNeu = false, mtSelbstAn = false, mtNeuRekord = false, mtNacht = false;
static int8_t   mtSelbstHin = 1, mtWunsch = -1;                 // the world asked for over the web, -1 = any
static uint8_t  mtWarDa = 0;                                  // worlds this game has been to, one bit each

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
  if (ckRund(u, v, 0.02f, 0.06f, 0.88f, 0.84f, 0.09f)) return { ckLack * hell * (1.1f - 0.25f * v), 1 };
  return CK_NICHTS;
}
static SbFA mtMalHaus(float u, float v) {                     // little house, the walls in the paint of its kind
  static const float DACH[6] = { 0.5f, 0.02f, 1.0f, 0.44f, 0.0f, 0.44f };
  if (ckBox(u, v, 0.70f, 0.08f, 0.80f, 0.32f)) return { { 0.5f, 0.3f, 0.25f }, 1 };                              // chimney
  if (ckVieleck(u, v, DACH, 3)) return { sbHex(0xC8402C) * (((int)(v * 16) & 1) ? 1.0f : 0.84f), 1 };
  if (!ckBox(u, v, 0.08f, 0.44f, 0.92f, 1)) return CK_NICHTS;
  if (ckRund(u, v, 0.40f, 0.64f, 0.60f, 1.2f, 0.03f)) return { sbHex(0x6A4428), 1 };                             // door
  if (ckBox(u, v, 0.15f, 0.55f, 0.32f, 0.76f) || ckBox(u, v, 0.68f, 0.55f, 0.85f, 0.76f)) return { { 0.62f, 0.86f, 1 }, 1 };
  return { ckLack * (1.15f - 0.3f * v), 1 };
}
static SbFA mtMalPilz(float u, float v) {                     // giant toadstool
  if (v < 0.58f && ckEll(u, v, 0.5f, 0.58f, 0.5f, 0.56f)) {
    const float a = fmodf(u * 4.3f + 0.2f, 1) - 0.5f, b = fmodf(v * 3.1f + 0.4f, 1) - 0.5f;
    return { a * a + b * b < 0.06f ? SB_WEISS : ckLack * (1.25f - 0.7f * v), 1 };
  }
  if (ckRund(u, v, 0.36f, 0.5f, 0.64f, 1.2f, 0.1f)) return { sbHex(0xF4EAD8) * (u < 0.5f ? 1.0f : 0.85f), 1 };
  return CK_NICHTS;
}
static SbFA mtMalIglu(float u, float v) {                     // igloo, on the moon a dome
  if (!ckEll(u, v, 0.5f, 1.0f, 0.5f, 0.98f)) return CK_NICHTS;
  if (ckEll(u, v, 0.5f, 1.0f, 0.14f, 0.5f)) return { { 0.1f, 0.12f, 0.2f }, 1 };
  return { fmodf(u * 7 + ((int)(v * 6) & 1) * 0.5f, 1) < 0.08f || fmodf(v * 6, 1) < 0.1f ? sbHex(0xA8C4E4) : sbHex(0xF2F8FF) * (1.1f - 0.25f * u), 1 };
}
static SbFA mtMalLolli(float u, float v) {                    // lollipop as tall as a tree
  const float a = u - 0.5f, b = (v - 0.2f) / ckForm, d = sqrtf(a * a + b * b);
  if (d < 0.48f) return { ((int)(d * 12 + atan2f(b, a) * 1.6f + 8) & 1) ? ckLack : SB_WEISS, 1 };
  if (ckBox(u, v, 0.44f, 0.2f, 0.56f, 1)) return { sbHex(0xF4F0E4), 1 };
  return CK_NICHTS;
}
static SbFA mtMalUfo(float u, float v) {
  if (v < 0.42f && ckEll(u, v, 0.5f, 0.36f, 0.22f, 0.32f)) return { sbMix({ 0.6f, 0.9f, 1 }, { 0.2f, 0.5f, 0.8f }, v * 2.4f), 1 };   // dome
  if (ckEll(u, v, 0.5f, 0.52f, 0.5f, 0.2f)) return { fabsf(v - 0.52f) < 0.05f && fmodf(u * 8, 1) < 0.4f ? SbF{ 1, 0.9f, 0.3f } : ckLack * (1.3f - 0.9f * v), 1 };
  if (v > 0.6f && (fabsf(u - 0.28f + (v - 0.6f) * 0.3f) < 0.025f || fabsf(u - 0.72f - (v - 0.6f) * 0.3f) < 0.025f)) return { { 0.6f, 0.62f, 0.7f }, 1 };     // legs
  return CK_NICHTS;
}
static SbFA mtMalRakete(float u, float v) {
  static const float SPITZE[6] = { 0.5f, 0.0f, 0.76f, 0.26f, 0.24f, 0.26f }, FLUEGEL[6] = { 0.24f, 0.62f, 0.5f, 0.98f, 0.24f, 0.9f };
  if (ckVieleck(u, v, SPITZE, 3) || ckVieleck(fabsf(u - 0.5f), v, FLUEGEL, 3)) return { sbHex(0xE8302C), 1 };
  if (mtRadForm(u, v, 0.5f, 0.42f, 0.12f)) return { { 0.4f, 0.75f, 1 }, 1 };
  if (ckBox(u, v, 0.26f, 0.26f, 0.74f, 0.9f)) return { ckLack * (1.15f - 0.6f * fabsf(u - 0.4f)), 1 };
  if (ckBox(u, v, 0.36f, 0.9f, 0.64f, 1)) return { { 0.2f, 0.2f, 0.24f }, 1 };
  return CK_NICHTS;
}
static SbFA mtMalTnt(float u, float v) {                      // crate with a fuse
  if (ckBox(u, v, 0.46f, 0, 0.54f, 0.1f)) return { { 0.2f, 0.2f, 0.2f }, 1 };
  if (!ckRund(u, v, 0.03f, 0.08f, 0.97f, 1, 0.06f)) return CK_NICHTS;
  if (v > 0.36f && v < 0.76f) return { ckBox(u, v, 0.46f, 0.42f, 0.54f, 0.60f) || ckBox(u, v, 0.46f, 0.64f, 0.54f, 0.70f) ? SbF{ 0.1f, 0.1f, 0.1f } : sbHex(0xFFD228), 1 };
  return { ckLack * (((int)(u * 5) & 1) ? 1.0f : 0.85f), 1 };
}
static SbFA mtMalGlas(float u, float v) {                     // pane of glass in a frame
  if (u < 0.14f || u > 0.86f || v < 0.03f) return { { 0.55f, 0.58f, 0.66f }, 1 };
  if (v > 0.96f) return { { 0.35f, 0.37f, 0.44f }, 1 };
  const bool glanz = fmodf(u * 0.6f + v * 2.2f, 1) < 0.12f;
  return { glanz ? SB_WEISS : SbF{ 0.62f, 0.86f, 1 }, glanz ? 0.7f : 0.38f };
}
static SbFA mtMalMauer(float u, float v) {                    // brick wall with a window
  if (ckBox(u, v, 0.2f, 0.16f, 0.8f, 0.5f)) {
    if (fabsf(u - 0.5f) < 0.05f || fabsf(v - 0.33f) < 0.012f || u < 0.26f || u > 0.74f || v < 0.18f || v > 0.48f) return { { 0.92f, 0.92f, 0.88f }, 1 };
    return { { 0.62f, 0.86f, 1 }, 0.55f };
  }
  const int reihe = (int)(v * 18), stein = (int)(u * 2.5f + (reihe & 1) * 0.5f);
  if (fmodf(u * 2.5f + (reihe & 1) * 0.5f, 1) < 0.09f || v * 18 - reihe < 0.14f) return { { 0.78f, 0.76f, 0.7f }, 1 };      // mortar
  return { sbHex(0xB8503A) * (0.85f + 0.06f * ((reihe * 7 + stein * 13) % 5)), 1 };
}
static SbFA mtMalTonne(float u, float v) {
  if (!ckRund(u, v, 0.08f, 0.02f, 0.92f, 0.98f, 0.14f)) return CK_NICHTS;
  return { ((int)(v * 5) & 1 ? sbHex(0xF4F4F4) : sbHex(0xE8302C)) * (1.25f - 0.6f * u), 1 };
}
static SbFA mtMalBallen(float u, float v) {                   // bale of straw
  if (!ckRund(u, v, 0.03f, 0.06f, 0.97f, 0.98f, 0.08f)) return CK_NICHTS;
  return { sbHex(0xE8C24A) * (((int)(v * 7 + u * 2) & 1) ? 1.0f : 0.84f) * (ckBox(u, v, 0.3f, 0, 0.36f, 1) || ckBox(u, v, 0.64f, 0, 0.7f, 1) ? 0.6f : 1.0f), 1 };
}

// size of the sprite; hart: the wheels roll over it, else it is mown down; extra: 1 blows up, 2 takes off, 3 bursts; eigen: paints its own wreck
struct MtSorte { CkMaler mal; uint8_t b, h, hart, extra, eigen; uint32_t lack; };
static const MtSorte MT_SORTE[MS_ZAHL] = {
  { mtMalAuto, 69, 28, 1, 0, 1, 0x2C7CF0 }, { mtMalAuto, 69, 28, 1, 0, 1, 0xF0C020 }, { mtMalAuto, 69, 28, 1, 0, 1, 0x30B060 },
  { mtMalBus, 78, 40, 1, 0, 1, 0x8A5CD8 }, { mtMalWagen, 75, 39, 1, 0, 1, 0xF2F0E8 }, { mtMalIglu, 70, 40, 1, 0, 0, 0 }, { mtMalUfo, 78, 42, 1, 0, 0, 0x60E0C0 },
  { mtMalHaus, 66, 60, 0, 0, 0, 0xF0D8A0 }, { mtMalHaus, 58, 52, 0, 0, 0, 0x9A6A3A }, { ckMalBaum, 52, 78, 0, 0, 0, 0 }, { ckMalTanne, 50, 84, 0, 0, 0, 0 },
  { mtMalPilz, 56, 60, 0, 0, 0, 0xE83A3A }, { ckMalKaktus, 42, 68, 0, 0, 0, 0 }, { ckMalSchneemann, 42, 63, 0, 0, 0, 0 }, { mtMalLolli, 36, 86, 0, 0, 0, 0xFF5AA8 },
  { mtMalRakete, 36, 88, 0, 2, 0, 0xE8E8F0 }, { mtMalTnt, 38, 38, 0, 1, 0, 0xD82828 }, { mtMalGlas, 26, 112, 0, 3, 0, 0 }, { mtMalMauer, 36, 108, 0, 3, 0, 0 } };

static bool mtSpriteNeu(SbSprite &s, int b, int h, CkMaler f, bool dellen = false) {      // four samples per pixel; dellen: dents all over
  ckForm = (float)b / h;
  if (!sbSpritePlatz(s, b, h)) return false;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < b; x++) {
      float r = 0, g = 0, bl = 0, a = 0;
      for (int k = 0; k < 4; k++) {
        const float u = (x + 0.25f + 0.5f * (k & 1)) / b, v = (y + 0.25f + 0.5f * (k >> 1)) / h;
        SbFA p = f(u, v);
        if (dellen && p.a > 0) p.c = p.c * (((int)(u * 9 + v * 2.5f) & 1) ? 0.55f : 0.8f);
        r += p.c.r * p.a; g += p.c.g * p.a; bl += p.c.b * p.a; a += p.a;
      }
      if (a > 0.01f) { r /= a; g /= a; bl /= a; }
      s.px[y * b + x] = sb565({ r, g, bl });
      s.a[y * b + x] = (uint8_t)(a / 4 * 32 + 0.5f);
    }
  return true;
}
static bool mtSorteBauen(uint8_t k) {                         // sprites of a kind, when it first turns up
  if (mtDingB[k][0].px) return true;
  const MtSorte &q = MT_SORTE[k];
  ckLack = sbHex(q.lack);
  bool gut = true;
  for (int w = 0; w < 2; w++) { mtKaputt = w; gut &= mtSpriteNeu(mtDingB[k][w], q.b, q.h, q.mal, w && !q.eigen); }
  mtKaputt = false;
  return gut;
}
static bool mtBauen() {                                       // once: memory, truck and wheels
  if (mtDa) return true;
  if (!sbStart()) return false;
  if (!mtH) {
    mtH = (float *)ps_malloc(MT_N * sizeof(float)); mtU = (float *)ps_malloc(MT_N * sizeof(float)); mtT = (uint8_t *)ps_malloc(MT_N);
    mtErde = (uint16_t *)ps_malloc(128 * 64 * 2); mtHudGrund = (uint16_t *)ps_malloc(LCD_B * MT_KOPF * 2);
    for (auto &t : mtTrib) t = (uint16_t *)ps_malloc(LCD_B * MT_TRIB_H * 2);
  }
  if (!mtH || !mtU || !mtT || !mtErde || !mtHudGrund || !mtTrib[0] || !mtTrib[1]) return false;
  frFigurenBauen();
  sbSchrift(mtDoppelB, ":", 10, { 1, 1, 1 }, { 1, 0.92f, 0.6f }, { 0.1f, 0.1f, 0.3f }, 1.2f);
  bool gut = mtDoppelB.px != nullptr;
  gut &= mtSpriteNeu(mtKarosse, 174, 78, mtMalKarosse);       // twice the size: it gets turned
  for (int i = 0; i < MT_RAEDER; i++) { mtRadDreh = i * (1.5708f / MT_RAEDER); gut &= mtSpriteNeu(mtRadB[i], 39, 39, mtMalRad); }
  gut &= mtSpriteNeu(mtFassB[0], 42, 54, mtMalTonne);
  gut &= mtSpriteNeu(mtFassB[1], 54, 42, mtMalBallen);
  return mtDa = gut;
}

// ---- Arena: thrown together from pieces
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
static void mtGrube(float l, uint8_t t) { mtZug(12, -6, 1); mtZug(l, 0, 0, t); mtZug(12, 6, 1); }       // mud, water or lava in a shallow pit
static int mtStell(uint8_t sorte, float luecke = 10) {        // a thing on level ground
  const float b = MT_SORTE[sorte].b * 0.5f;
  for (auto &d : mtDing) if (!d.da) { d = { mtX() + b + luecke / 2, mtNiv, b, (float)MT_SORTE[sorte].h, 1, 0, sorte, true }; mtStrecke(2 * b + luecke, 0); return 1; }
  return 0;
}
static uint8_t mtWahl() {                                     // mostly what belongs to this world, sometimes anything at all
  const uint32_t z = esp_random() % 100;
  if (z < 70) return MT_WELT[mtWelt].dinge[esp_random() % 4];
  if (z < 80) return MS_TNT;
  if (z < 86) return MS_RAKETE;
  if (z < 92) return z & 1 ? MS_GLAS : MS_MAUER;
  return esp_random() % MS_TNT;
}
static int mtGruppe(int n, float luecke = 10) { int da = 0; for (int i = 0; i < n; i++) da += mtStell(mtWahl(), luecke); return da; }
static void mtTonne(uint8_t art) {
  for (auto &f : mtFass) if (!f.zustand) { f = { mtX() + 9 * MT_GR, mtNiv, 0, 0, 0, 0, art, 1 }; break; }
  mtStrecke(20 * MT_GR, 0);
}
static void mtArenaBauen(int nr) {
  mtI = 0; mtNiv = 0; mtLetztes = 255;
  for (auto &d : mtDing) d.da = false;
  for (auto &f : mtFass) f.zustand = 0;
  for (auto &b : mtBumm) b.t = 0;
  for (auto &k : mtSplitter) k.rest = 0;
  mtStrecke(150, 0);
  const int soll = min(5 + nr, 10);                           // so many things to flatten
  const uint8_t grube = mtWelt == 7 ? MB_LAVA : mtWelt == 5 || mtWelt == 6 ? MB_WASSER : esp_random() % 8 == 0 ? MB_LAVA : esp_random() & 1 ? MB_SCHLAMM : MB_WASSER;
  int n = 0;
  while (n < soll && mtX() < 1850) {
    uint8_t art;
    do art = esp_random() % 10; while (art == mtLetztes);
    mtLetztes = art;
    switch (art) {
      case 0: n += mtGruppe(1 + esp_random() % 2); mtZug(sbZuf(24, 60), 0); break;
      case 1: mtRampe(sbZuf(20, 38), sbZuf(46, 66)); mtZug(8, 0); n += mtGruppe(2 + esp_random() % 2, 2); mtZug(36, 0); break;      // a ramp and a row behind it
      case 2: mtHuegel(sbZuf(22, 34), sbZuf(110, 150)); break;
      case 3: if (mtWelt == 4) mtHuegel(-14, 110); else mtGrube(sbZuf(60, 100), grube); mtZug(24, 0); break;                        // on the moon a crater
      case 4: mtZug(50, 26, 1); n += mtGruppe(1); mtZug(16, 0); mtZug(50, -26, 1); break;                                           // something up on a ledge
      case 5: mtStrecke(46, 0, 0, MB_FEDER); mtZug(60, 0); n += mtGruppe(1); break;                                                 // trampoline
      case 6: mtTonne(esp_random() & 1); if (esp_random() & 1) mtTonne(esp_random() & 1); break;
      case 7: n += mtGruppe(1, 4); n += mtStell(MS_TNT, 4); n += mtGruppe(1, 4); mtZug(30, 0); break;                               // TNT between two neighbours
      case 8: n += mtStell(esp_random() & 1 ? MS_GLAS : MS_MAUER, 16); mtZug(sbZuf(30, 50), 0); break;                                 // a pane of glass or a wall across the way
      default: n += mtStell(MT_WELT[mtWelt].dinge[0]); mtZug(sbZuf(20, 40), 0);
    }
  }
  mtStrecke(150, 0);
  mtBreite = mtX();
  mtRestN = 0;
  for (auto &d : mtDing) if (d.da) { mtRestN++; mtSorteBauen(d.sorte); }
}
static float mtHoehe(float x) {
  x = constrain(x * 0.5f, 0.0f, mtI - 1.001f);
  const int i = (int)x;
  return mtH[i] + (mtH[i + 1] - mtH[i]) * (x - i);
}
static uint8_t mtTypBei(float x) { return mtT[constrain((int)(x * 0.5f + 0.5f), 0, mtI - 1)]; }
static float mtDecke(float x) {                               // the ground with what the wheels roll over
  const float h = mtHoehe(x);
  for (auto &d : mtDing) {
    if (!d.da || !MT_SORTE[d.sorte].hart) continue;
    const float u = fabsf(x - d.x) / d.b;
    if (u >= 1) continue;
    const float p = d.sorte <= MS_AUTO3 ? (u < 0.45f ? 1 : u < 0.6f ? 1 - (u - 0.45f) * 2.5f : 0.62f) : d.sorte >= MS_IGLU ? sqrtf(1 - u * u) : (u < 0.85f ? 1 : 0.8f);   // bonnet and boot are lower, domes are round
    return h + p * min(1.0f, (1 - u) * 12) * d.hoch * (0.3f + 0.7f * d.heil);
  }
  return h;
}
static float mtRadBoden(float xw) {                           // how high the lowest point of a wheel at xw stands
  float best = -1e9f;
  for (int k = -4; k <= 4; k++) { const float o = k * (MT_R * 0.21f); best = max(best, mtDecke(xw + o) + sqrtf(MT_R * MT_R - o * o)); }
  return best - MT_R;
}

// ---- World: what stands still behind everything (sbSchicht), and the soil
static inline uint32_t mtStreu(uint32_t n) { n *= 2654435761u; return n >> 16; }
static bool mtWeltBauen(uint8_t w) {
  if (!mtBauen()) return false;
  mtWelt = w;
  const MtWelt &f = MT_WELT[w];
  SbF oben = f.oben, unten = f.unten;
  mtNacht = w == 4 || w == 5 || w == 7;
  if (w == 0) {                                               // the stadium by day, at dusk or under floodlights
    const uint32_t licht = esp_random() % 3;
    if (licht == 1) { oben = sbHex(0x6A4AA8); unten = sbHex(0xFFC078); } else if (licht == 2) { oben = sbHex(0x050820); unten = sbHex(0x2A2458); mtNacht = true; }
  }
  for (int d = 0; d < 64; d++)                                // soil: crust, layers, pebbles
    for (int x = 0; x < 128; x++) {
      SbF c = sbMix(f.erde, f.tief, 0.9f * sbG(d / 56.0f)) * (0.93f + 0.14f * sbWeich(x * 0.5f, d * 0.12f));
      const float lage = fabsf(fmodf(d + 5 * sbWeich(x * 0.5f + 20, 3.3f), 17.0f) - 8.5f);
      if (d > 7) c = c * (1 - 0.14f * sbG(1.6f - lage));
      if (d > 8 && sbWeich(x * 1.0f + 3, d * 1.0f + 7) > 0.86f) c = sbMix(c, f.kante, 0.45f);
      if (d < 3) c = sbMix(f.kante, SB_WEISS, d ? 0.0f : 0.3f); else if (d < 5) c = sbMix(f.kante, f.tief, 0.55f); else if (d < 8) c = sbMix(f.kante * 0.8f, c, (d - 4) / 4.0f);
      mtErde[d * 128 + x] = frPack(c, x, d);
    }
  int16_t a[LCD_B], b[LCD_B];                                 // two rows of hills, houses or trees, each as the row where it begins
  for (int x = 0; x < LCD_B; x++) {
    float p, q;
    switch (w) {
      case 0:  p = MT_TRIB_O; q = MT_TRIB_O + MT_TRIB_H; break;
      case 1:  p = 64 + 9 * sinf(x * 0.09f) + 5 * sinf(x * 0.23f + 1); q = 104 + 10 * sinf(x * 0.13f + 2) + 7 * fabsf(sinf(x * 0.41f)); break;
      case 2:  p = 124 - (sinf(x * 0.035f + 1) > 0.2f ? 26 : 0) - (sinf(x * 0.08f) > 0.5f ? 12 : 0); q = 160 - (sinf(x * 0.055f + 2) > 0.3f ? 14 : 0); break;
      case 3:  p = 128 - 30 * fabsf(sinf(x * 0.03f + 0.5f)); q = 162 - 22 * fabsf(sinf(x * 0.05f + 1.2f)); break;
      case 4:  p = 150 - 12 * fabsf(sinf(x * 0.045f)) - 5 * sinf(x * 0.12f); q = 176 - 8 * fabsf(sinf(x * 0.08f + 1)); break;
      case 5:  p = 140 - (int)(mtStreu(x / 13 + 7) % 70); q = 176 - (int)(mtStreu(x / 19 + 50) % 56); break;
      case 6:  p = 104 - 80 * fabsf(fmodf(x * 0.018f + 0.3f, 1) - 0.5f); q = 164 - 12 * sinf(x * 0.05f) - 6 * sinf(x * 0.13f); break;
      default: p = min(170.0f, 40 + fabsf(x - 150) * 0.95f); q = 168 - 9 * sinf(x * 0.06f) - 5 * fabsf(sinf(x * 0.21f));
    }
    a[x] = (int16_t)constrain(p, 20.0f, 193.0f); b[x] = (int16_t)constrain(q, (float)a[x], 194.0f);
  }
  const SbF nah = sbMix(f.fern, f.tief, 0.55f);
  for (int y = 0; y < LCD_H; y++)
    for (int x = 0; x < LCD_B; x++) {
      SbF c;
      if (y < a[x]) c = sbMix(oben, unten, powf(y / 190.0f, 1.3f));
      else if (y < b[x]) c = f.fern * (1.12f - 0.35f * sbG((y - a[x]) / 70.0f));
      else if (y < 194) c = nah * (1.08f - 0.3f * sbG((y - b[x]) / 50.0f));
      else c = sbMix(f.erde, f.tief, 0.35f + 0.3f * sbG((y - 194) / 86.0f)) * (mtNacht ? 0.8f : 1.0f);
      sbSchicht[y * LCD_B + x] = frPack(c, x, y);
    }
  auto punkt = [&](int x, int y) -> uint16_t & { static uint16_t weg; return x >= 0 && x < LCD_B && y >= 0 && y < 194 ? sbSchicht[y * LCD_B + x] : weg; };
  auto kreis = [&](int cx, int cy, int r, bool nurHimmel, uint16_t farbe) {
    for (int y = cy - r; y <= cy + r; y++) for (int x = cx - r; x <= cx + r; x++) if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r && x >= 0 && x < LCD_B && (!nurHimmel || y < a[x])) punkt(x, y) = farbe;
  };
  sbSaat = 4242 + w;
  switch (w) {
    case 0: {                                                 // stands with people, boards, two masts
      static const uint32_t HEMD[6] = { 0xE84A4A, 0x4A8CE8, 0xF0D040, 0x50C070, 0xF0F0F0, 0xE070C0 };
      for (int y = MT_TRIB_O + 4; y < MT_TRIB_O + MT_TRIB_H; y++)
        for (int x = 0; x < LCD_B; x++) {
          if ((y & 15) == 13) punkt(x, y) = sbMisch565(punkt(x, y), 0, 10);
          else if ((y & 3) != 3 && (x % 5) < 3 && sbRnd() < 0.8f) punkt(x, y) = sbMisch565(punkt(x, y), sb565(sbHex(HEMD[(int)(sbRnd() * 6) % 6])), mtNacht ? 14 : 22);
        }
      for (int y = 184; y < 194; y++) for (int x = 0; x < LCD_B; x++) punkt(x, y) = (x / 40) & 1 ? rgb565(232, 232, 240) : sb565(f.ring);
      memcpy(mtTrib[0], sbSchicht + MT_TRIB_O * LCD_B, LCD_B * MT_TRIB_H * 2);
      for (int y = 0; y < MT_TRIB_H; y++)                     // cheering: everybody a little higher and brighter
        for (int x = 0; x < LCD_B; x++) mtTrib[1][y * LCD_B + x] = sbPlus565(mtTrib[0][min(y + 2, MT_TRIB_H - 1) * LCD_B + x], 3, 6, 3);
      for (int m = 0; m < 2; m++) {
        const int mx = m ? 206 : 34;
        for (int y = 64; y < MT_TRIB_O; y++) for (int x = mx - 1; x <= mx + 1; x++) punkt(x, y) = rgb565(90, 94, 110);
        for (int y = 52; y < 64; y++)
          for (int x = mx - 12; x <= mx + 12; x++) punkt(x, y) = ((x - mx + 12) % 6 > 1 && (y - 52) % 6 > 1) ? (mtNacht ? rgb565(255, 250, 210) : rgb565(210, 214, 225)) : rgb565(60, 64, 80);
        if (mtNacht)
          for (int y = 0; y < 112; y++)
            for (int x = mx - 50; x < mx + 50; x++) {
              const float g = 1 - ((x - mx) * (x - mx) + (y - 58) * (y - 58)) / 2500.0f;
              if (g > 0) punkt(x, y) = sbPlus565(punkt(x, y), (int)(g * g * 12), (int)(g * g * 24), (int)(g * g * 9));
            }
      }
      break; }
    case 1:                                                   // trunks, and light falling through the leaves
      for (int x = 0; x < LCD_B; x++) {
        if ((x * 7 + 3) % 31 < 6) for (int y = b[x] + 16; y < 194; y++) punkt(x, y) = (x * 7 + 3) % 31 < 2 ? rgb565(92, 62, 40) : rgb565(58, 38, 24);
        if ((x + 40) % 61 < 9) for (int y = a[x]; y < 194; y++) punkt(x, y) = sbPlus565(punkt(x, y), 2, 5, 1);
      }
      break;
    case 2: kreis(184, 46, 15, true, rgb565(255, 244, 190)); break;      // sun
    case 3:                                                   // clouds of candy floss and lollipops on the hills
      for (int k = 0; k < 3; k++) for (int i = -2; i <= 2; i++) kreis(40 + k * 78 + i * 9, 40 + k * 13 % 22 - abs(i) * -3, 10 - abs(i) * 2, true, rgb565(255, 236, 246));
      for (int k = 0; k < 3; k++) {
        const int x = 34 + k * 86, y = b[x] - 34;
        for (int j = y; j < b[x]; j++) punkt(x, j) = 0xFFFF;
        for (int j = -9; j <= 9; j++) for (int i = -9; i <= 9; i++) if (i * i + j * j <= 81) punkt(x + i, y + j) = ((int)(sqrtf(i * i + j * j) + atan2f(j, i) * 1.6f + 9) & 1) ? rgb565(255, 90, 168) : 0xFFFF;
      }
      break;
    case 4:                                                   // stars and the earth
      for (int i = 0; i < 80; i++) { const int x = (int)(sbRnd() * LCD_B), y = (int)(sbRnd() * 150); if (y < a[x]) punkt(x, y) = i % 3 ? 0xDEFF : 0x9CF7; }
      for (int y = -19; y <= 19; y++)
        for (int x = -19; x <= 19; x++) {
          if (x * x + y * y > 361) continue;
          const float n = sbWeich(x * 0.16f + 9, y * 0.16f + 4);
          punkt(58 + x, 52 + y) = sbMisch565(n > 0.58f ? rgb565(70, 170, 90) : n > 0.5f ? rgb565(240, 244, 250) : rgb565(40, 110, 220), 0, constrain((x + y) * 1 + 8, 0, 26));
        }
      break;
    case 5:                                                   // lit windows and the moon
      kreis(192, 40, 12, true, rgb565(236, 236, 214));
      for (int y = 40; y < 192; y++)
        for (int x = 0; x < LCD_B; x++) if (y > a[x] + 2 && (x % 5) > 0 && (x % 5) < 3 && (y % 6) > 0 && (y % 6) < 4 && mtStreu(x / 5 * 31 + y / 6) % 3 == 0) punkt(x, y) = y < b[x] ? rgb565(170, 150, 80) : rgb565(255, 214, 110);
      break;
    case 6:                                                   // snow on the peaks and in the air
      for (int x = 0; x < LCD_B; x++) for (int y = a[x]; y < min(a[x] + 12, (int)b[x]); y++) punkt(x, y) = 0xFFFF;
      for (int i = 0; i < 110; i++) punkt((int)(sbRnd() * LCD_B), (int)(sbRnd() * 190)) = 0xFFFF;
      break;
    default:                                                  // glow in the crater and a stream of lava down the cone
      for (int y = 46; y < 170; y++) { const int x = 150 + (int)(7 * sinf(y * 0.09f)); for (int i = -1; i <= 1; i++) if (y >= a[constrain(x + i, 0, LCD_B - 1)]) punkt(x + i, y) = i ? rgb565(255, 110, 20) : rgb565(255, 220, 90); }
      for (int y = 14; y < 76; y++)
        for (int x = 118; x < 182; x++) { const float g = 1 - ((x - 150) * (x - 150) + (y - 44) * (y - 44)) / 900.0f; if (g > 0) punkt(x, y) = sbPlus565(punkt(x, y), (int)(g * g * 20), (int)(g * g * 18), 0); }
  }
  memcpy(mtHudGrund, sbSchicht, LCD_B * MT_KOPF * 2);
  mtHud = mtKarte = true;
  mtTribAlt = 0;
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

static void mtBodenMalen() {                                  // the ground, and the background wherever it shows through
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
          case MB_LAVA:    c = d < 2 || ((tx + d * 2 + mtWelle) & 15) < 3 ? rgb565(255, 232, 110) : ((tx * 3 + d + (mtWelle >> 1)) & 15) < 7 ? rgb565(255, 120, 20) : rgb565(214, 50, 12); break;
          case MB_FEDER:   c = d < 5 ? ((tx & 15) < 8 ? rgb565(255, 214, 40) : rgb565(30, 30, 36)) : d < 15 ? (((tx + (d & 2 ? 2 : 0)) & 7) < 2 ? rgb565(200, 204, 216) : rgb565(40, 42, 54)) : mtErde[min(d - 15, 63) * 128 + tx]; break;      // striped pad on springs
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
  mtDrehBild(mtKarosse, mtSx(kx), mtSy(ky), t.w, t.blick < 0, dreck / 2);
  const float viertel = t.dreh / 1.5708f;
  const SbSprite &rad = mtRadB[(int)((ceilf(viertel) - viertel) * MT_RAEDER) % MT_RAEDER];     // rolls clockwise when it drives to the right
  for (int k = -1; k <= 1; k += 2) mtBildTon(rad, mtSx(mx + k * MT_D * c), mtSy(my + k * MT_D * s) + (mtTypBei(t.x + k * MT_D) == MB_SCHLAMM && !t.luft ? 4 : 0), dreck);
}
static void mtDingeMalen() {
  for (auto &d : mtDing) {
    if (!d.da || d.x < mtKamX - 60 || d.x > mtKamX + LCD_B + 60) continue;
    const bool hart = MT_SORTE[d.sorte].hart;
    mtFlachBild(mtDingB[d.sorte][d.heil < 0.66f], mtSx(d.x) + (d.zuend > 0 ? sinf(mtUhr * 90) * 2 : 0), mtSy(d.y) + 1, (hart ? 0.3f : 0.16f) + (hart ? 0.7f : 0.84f) * d.heil);
  }
  for (auto &f : mtFass) {
    if (!f.zustand) continue;
    if (f.art == 2) { mtBildTon(mtDingB[MS_RAKETE][0], mtSx(f.x), mtSy(f.y + 44), 0); continue; }        // a rocket on its way up
    const SbSprite &s = mtFassB[f.art & 1];
    mtDrehBild(s, mtSx(f.x), mtSy(f.y + s.h * 0.25f), f.w, false, 0);
  }
}
static void mtSplitterMalen() {                               // shards, one area for all of them
  uint16_t *p = tft.getBuffer();
  int x0 = LCD_B, y0 = LCD_H, x1 = 0, y1 = 0;
  for (auto &k : mtSplitter) {
    if (k.rest <= 0) continue;
    const int x = (int)mtSx(k.x), y = (int)mtSy(k.y), xa = max(0, x), xe = min((int)LCD_B, x + k.gr), ya = max(MT_KOPF, y), ye = min((int)LCD_H, y + k.gr);
    if (xa >= xe || ya >= ye) continue;
    for (int j = ya; j < ye; j++) for (int i = xa; i < xe; i++) p[j * LCD_B + i] = k.farbe;
    x0 = min(x0, xa); y0 = min(y0, ya); x1 = max(x1, xe); y1 = max(y1, ye);
  }
  if (x1 > x0) sbMerke(x0, y0, x1 - x0, y1 - y0);
}
static void mtBummMalen() {                                   // balls of fire
  for (auto &b : mtBumm) {
    if (b.t <= 0) continue;
    const float p = b.t / 0.45f, x = mtSx(b.x), y = mtSy(b.y);
    sbGlut(x, y, 16 + 64 * p, { 1, 0.7f - 0.4f * p, 0.2f - 0.2f * p }, 1.3f * (1 - p));
    sbGlut(x, y, 8 + 30 * p, { 1, 1, 0.8f }, 1.2f * (1 - p));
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
    for (int y = 9; y < 20; y++)                              // a little car, and how many things are left to flatten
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
  if (mtWelt == 0) {                                          // the crowd jumps up when something goes flat
    const int bild = mtUhr < mtJubelBis ? (int)(mtUhr * 8) & 1 : 0;
    if (bild != mtTribAlt) { mtTribAlt = bild; memcpy(sbSchicht + MT_TRIB_O * LCD_B, mtTrib[bild], LCD_B * MT_TRIB_H * 2); sbHolen(0, MT_TRIB_O, LCD_B, MT_TRIB_H); }
  }
  mtBodenMalen();
  for (int i = 0; i < sbAltN; i++) {                          // what moved above the ground in the picture before: the background comes back
    const SbR &a = sbAlt[i];
    if (a.y < mtFrei) sbHolen(a.x, a.y, a.b, min((int)a.h, mtFrei - a.y));
  }
  sbAltN = 0;
  mtDingeMalen();
  mtTruckMalen();
  mtSplitterMalen();
  mtBummMalen();
  sbFunkenMalen();
  sbAnsageMalen(jetzt);
}

// ---- Rules
static float mtSchwer() { return MT_G * MT_WELT[mtWelt].schwer; }
static void mtPhaseSetzen(uint8_t p) {
  mtPhase = p;
  mtSeit = millis();
  const uint8_t licht = p == MT_ENDE ? 12 : p == MT_JUBEL ? 17 : 15;
  if (rennPhase != licht) { rennPhase = licht; rennSeit = mtSeit; }
  mtHud = true;
}
static void mtWerfen(float richtung, float hoch) {            // up into the air, once around, and back on the wheels
  MtTruck &t = mtTruck;
  t.luft = true; t.luftS = 0; t.salto = true;
  t.vy = hoch; t.vx = constrain(t.vx + richtung, -MT_VMAX, MT_VMAX);
  t.om = (t.blick ? t.blick : 1) * 6.28318f / (2 * hoch / mtSchwer() * 0.95f);
}
static void mtKnallen(float x, float y) {                     // blows up: what stands near goes down, other TNT a moment later, the truck flies
  for (auto &b : mtBumm) if (b.t <= 0) { b = { x, y, 0.001f }; break; }
  klang(KL_BOMBE, 255, 200); klang(KL_SCHLAG, 230, 150);
  sbRingBlitz({ 1, 0.6f, 0.1f });
  sbFunken(mtSx(x), mtSy(y), 26, 280, sbHex(0xFF8A20), 0.9f, 3.4f);
  sbFunken(mtSx(x), mtSy(y), 12, 180, { 1, 1, 0.7f }, 0.6f, 2.6f);
  mtWackel = 0.4f;
  for (auto &d : mtDing) {
    if (!d.da || d.heil <= 0 || fabsf(d.x - x) > 125) continue;
    if (MT_SORTE[d.sorte].extra) { if (d.zuend <= 0) d.zuend = 0.14f; } else d.zuend = -1;      // marked: flattened by mtDingeWeiter()
  }
  MtTruck &t = mtTruck;
  if (fabsf(t.x - x) < 95 && t.y < y + 80) mtWerfen(t.x >= x ? 90 : -90, 300 * sqrtf(MT_WELT[mtWelt].schwer));
}
static void mtSplittern(const MtDing &d, float vx) {           // shards all the way up, they fly on with the truck
  int n = 0;
  for (auto &k : mtSplitter) {
    if (k.rest > 0) continue;
    if (++n > 26) break;
    const uint16_t f = d.sorte == MS_MAUER && (n & 3) ? (n & 1 ? rgb565(184, 80, 58) : rgb565(140, 60, 44)) : (n & 1 ? 0xFFFF : rgb565(160, 220, 255));
    k = { d.x + sbZuf(-8, 8), d.y + sbZuf(0.05f, 1) * d.hoch, vx * sbZuf(0.3f, 1.2f) + sbZuf(-40, 40), sbZuf(-20, 170), sbZuf(0.6f, 1.1f), f, (uint8_t)(2 + esp_random() % 4) };
  }
}
static void mtPlatt(MtDing &d) {                              // flat: one less to go
  const MtSorte &q = MT_SORTE[d.sorte];
  d.heil = 0; d.zuend = 0;
  mtRestN--;
  mtHud = mtKarte = true;
  mtJubelBis = mtUhr + 0.9f;
  if (q.extra == 3) {                                         // glass and walls burst, the truck drives right through
    d.da = false;
    mtSplittern(d, mtTruck.vx);
    klang(KL_HART, 230, 420); klang(KL_STEIN, 200, 500);
    mtWackel = max(mtWackel, 0.15f);
    sbAnsage("SMASH!", 84, 600, SB_WEISS, sbHex(0x60C0FF), sbHex(0x2060C0), 20);
    return;
  }
  klang(KL_BOMBE, 170, 300);
  if (q.extra == 1) { d.da = false; mtKnallen(d.x, d.y + 18); sbAnsage("BOOM!", 84, 700, { 1, 1, 0.7f }, sbHex(0xFF8A20), sbHex(0xC03000), 21); return; }
  if (q.extra == 2) {                                         // the rocket takes off
    d.da = false;
    for (auto &f : mtFass) if (!f.zustand) { f = { d.x, d.y, 0, 60, 0, 0, 2, 2 }; break; }
    klang(KL_ABSCHUSS);
    return;
  }
  if (mtRestN > 0) sbAnsage("FLAT!", 84, 650, SB_WEISS, MT_WELT[mtWelt].ring, MT_WELT[mtWelt].ring * 0.5f, 18);
}
static void mtSchaden(MtDing &d, float menge) {               // it cracks in three steps
  const float vor = d.heil, sx = mtSx(d.x), sy = mtSy(d.y + d.hoch * (0.3f + 0.7f * d.heil));
  d.heil = max(0.0f, d.heil - menge);
  if ((int)ceilf(vor * 3) != (int)ceilf(d.heil * 3)) {
    klang(KL_HART, 200, d.heil > 0 ? 170 : 120);
    sbFunken(sx, sy, d.heil > 0 ? 6 : 12, 130, MT_SORTE[d.sorte].hart ? SbF{ 0.8f, 0.9f, 1 } : SbF{ 0.85f, 0.7f, 0.5f }, 0.5f, 2.2f);
    sbRingBlitz(SB_WEISS);
    mtKarte = true;
  }
  if (d.heil <= 0) mtPlatt(d);
}
static void mtDruck(float xw, float menge) {                  // a wheel presses on whatever it rolls over at xw
  for (auto &d : mtDing) if (d.da && d.heil > 0 && MT_SORTE[d.sorte].hart && fabsf(xw - d.x) <= d.b) { mtSchaden(d, menge * (d.sorte <= MS_AUTO3 ? 1.0f : 0.7f)); return; }
}
static void mtMaehen(float dt, float wucht) {                 // houses, trees and the like go down where the truck drives into them or lands on them
  MtTruck &t = mtTruck;
  for (auto &d : mtDing) {
    if (!d.da || d.heil <= 0 || MT_SORTE[d.sorte].hart || fabsf(t.x - d.x) > d.b + MT_D + 6 || t.y > d.y + d.hoch * (0.16f + 0.84f * d.heil) - 4) continue;
    if (MT_SORTE[d.sorte].extra) { mtPlatt(d); continue; }   // TNT, rockets, glass and walls go at the first touch
    t.vx *= 1 - 1.4f * dt;
    mtSchaden(d, wucht > 0 ? 1 : dt * (1.3f + fabsf(t.vx) / 70));
  }
}
// one step of driving; gas: 1 to the right, -1 to the left
static void mtSchritt(float dt, int gas, bool hop) {
  MtTruck &t = mtTruck;
  const uint8_t typ = mtTypBei(t.x);
  const float schwer = mtSchwer(), glatt = MT_WELT[mtWelt].glatt;
  if (!t.luft) {
    float kraft = gas * MT_KRAFT * (0.4f + 0.6f * glatt) - t.vx * (gas ? 1.4f : 3.2f) * glatt - 340 * sinf(atan2f(mtGr - mtGl, 2 * MT_D));
    if (typ == MB_SCHLAMM) kraft -= t.vx * 5.5f; else if (typ == MB_WASSER) kraft -= t.vx * 1.5f;
    t.vx += kraft * dt;
    if (hop) { t.luft = true; t.salto = false; t.om = 0; t.luftS = 0; t.vy = max(t.vy, 0.0f) + MT_HOP * sqrtf(MT_WELT[mtWelt].schwer); klang(KL_SCHLEUDER, 150, 300); }
  } else t.vx += gas * 50 * dt;
  t.vx = constrain(t.vx, -MT_VMAX, MT_VMAX);
  if (gas) t.blick = gas;
  t.x += t.vx * dt;
  if (t.x < 54) { t.x = 54; t.vx = fabsf(t.vx) * 0.3f; }     // walls at both ends
  if (t.x > mtBreite - 54) { t.x = mtBreite - 54; t.vx = -fabsf(t.vx) * 0.3f; }
  t.dreh += t.vx * dt / MT_R;
  mtGl = mtRadBoden(t.x - MT_D); mtGr = mtRadBoden(t.x + MT_D);
  const float g = (mtGl + mtGr) / 2, hang = atan2f(mtGr - mtGl, 2 * MT_D), erde = (mtHoehe(t.x - MT_D) + mtHoehe(t.x + MT_D)) / 2;     // with and without what stands on the ground
  if (!t.luft) {
    const bool kante = t.vy > MT_AB && erde < mtE0 + t.vy * dt - 0.3f;      // the bare ground breaks away while the truck climbs: only a ramp does that
    if (kante || g < t.y - 6) {                               // ... or it drives off an edge
      t.luft = true; t.luftS = 0;
      if (!kante) t.vy = min(t.vy, 0.0f); else if (typ == MB_HOLZ) t.vy *= 1.5f;      // the springs throw it off a ramp
      const float dauer = 2 * t.vy / schwer;
      t.salto = kante && typ == MB_HOLZ && dauer > 0.75f && fabsf(t.vx) > 70;      // long enough in the air: once around, and back on the wheels
      t.om = t.salto ? t.blick * 6.28318f / (dauer * 0.95f) : 0;
      t.y += t.vy * dt;
    } else {                                                  // cars are rolled over, they do not throw the truck up
      t.y += (g - t.y) * min(1.0f, dt * 60);
      t.vy += ((erde - mtE0) / dt - t.vy) * 0.25f;
      t.w += (hang - t.w) * min(1.0f, dt * 16);
      if ((typ == MB_FEDER || typ == MB_LAVA) && mtUhr > mtFederAb) {     // trampoline and lava send it sky-high
        mtFederAb = mtUhr + 0.3f;
        mtWerfen(0, (typ == MB_LAVA ? 300 : 340) * sqrtf(MT_WELT[mtWelt].schwer));
        klang(KL_SCHLEUDER, 230, typ == MB_LAVA ? 180 : 420);
        sbFunken(mtSx(t.x), mtSy(t.y), 12, 170, typ == MB_LAVA ? sbHex(0xFF8A20) : sbHex(0xFFE060), 0.6f, 3);
      }
    }
  } else {
    t.vy -= schwer * dt; t.y += t.vy * dt; t.luftS += dt;
    if (t.salto) t.w += t.om * dt; else t.w += -t.w * min(1.0f, dt * 1.2f);
    if (t.y <= g) {                                           // down again: the harder, the flatter what lies below
      const float wucht = -t.vy, sx = mtSx(t.x), sy = mtSy(g);
      t.y = g; t.luft = false; t.vy = 0;
      t.federV -= wucht * 0.08f;
      t.w -= 6.28318f * roundf(t.w / 6.28318f);
      if (wucht > 100) {
        mtDruck(t.x - MT_D, wucht / 380); mtDruck(t.x + MT_D, wucht / 380);
        mtMaehen(dt, wucht);
        klang(KL_SCHLAEGER, (uint8_t)constrain(wucht, 90.0f, 240.0f), 150);
        sbFunken(sx, sy, 6, 90, MT_WELT[mtWelt].erde + SbF{ 0.25f, 0.25f, 0.25f }, 0.4f, 2.6f);
      }
      if (t.salto && t.luftS > 0.6f) { klang(KL_REIHE, 220, 300); sbAnsage("FLIP!", 84, 800, SB_WEISS, sbHex(0xFFD228), sbHex(0xFF8020), 20); }
      t.salto = false; t.om = 0;
    }
  }
  mtE0 = erde;
  t.federV += (-t.feder * 190 - t.federV * 13) * dt;
  t.feder += t.federV * dt;
  mtMaehen(dt, 0);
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
static void mtDingeWeiter(float dt) {                         // fuses, fire, and what flies through the air
  for (auto &d : mtDing) {
    if (!d.da || d.heil <= 0 || d.zuend == 0) continue;
    if (d.zuend < 0) { d.zuend = 0; mtSchaden(d, 1); continue; }         // caught by an explosion
    d.zuend -= dt;
    if (d.zuend <= 0) mtPlatt(d);
  }
  for (auto &b : mtBumm) if (b.t > 0) { b.t += dt; if (b.t > 0.45f) b.t = 0; }
  for (auto &k : mtSplitter) {                                // shards fall and lie for a moment
    if (k.rest <= 0) continue;
    k.rest -= dt;
    k.vy -= mtSchwer() * dt;
    k.x += k.vx * dt; k.y += k.vy * dt;
    const float g = mtHoehe(k.x);
    if (k.y < g) { k.y = g; k.vx = k.vy = 0; k.rest = min(k.rest, 0.2f); }
  }
  for (auto &f : mtFass) {
    if (f.zustand < 2) continue;
    if (f.art == 2) {                                         // rocket: faster and faster, then it bursts into stars
      f.vy += 520 * dt; f.y += f.vy * dt; f.om += dt;
      sbFunken(mtSx(f.x), mtSy(f.y) + 2, 2, 60, f.om < 0.5f ? SbF{ 1, 0.8f, 0.3f } : SbF{ 1, 0.5f, 0.1f }, 0.35f, 2.6f);
      if (f.om < 0.85f && mtSy(f.y + 88) > MT_KOPF + 6) continue;
      f.zustand = 0;
      for (int k = 0; k < 3; k++) sbFunken(mtSx(f.x), mtSy(f.y + 60), 12, 200, BO_FARBE[1 + esp_random() % 7], 0.9f, 3.2f);
      klang(KL_LASER, 220, 300); klang(KL_REIHE, 180, 380);
      continue;
    }
    f.vy -= mtSchwer() * 1.6f * dt;
    f.x += f.vx * dt; f.y += f.vy * dt; f.w += f.om * dt;
    const float g = f.x > 0 && f.x < mtBreite ? mtHoehe(f.x) : -200;
    if (f.y > g) continue;
    if (f.zustand == 2 && g > -100) { f.zustand = 3; f.y = g; f.vy = -f.vy * 0.45f; f.vx *= 0.6f; klang(KL_BANDE, 120, 300); }     // bounces once
    else { f.zustand = 0; sbFunken(mtSx(f.x), mtSy(g), 6, 80, { 0.8f, 0.8f, 0.8f }, 0.4f, 2.4f); }
  }
}
// drives alone: to the nearest thing that still stands, to and fro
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

static void mtArenaAnfangen(uint8_t nr) {                     // another world than before, and a new arena in it
  uint8_t w;
  if (mtWarDa == (1 << MT_WELTEN) - 1) mtWarDa = 0;
  do w = esp_random() % MT_WELTEN; while (w == mtWelt || (mtWarDa >> w & 1));      // no world twice in a game
  if (mtWunsch >= 0) w = mtWunsch % MT_WELTEN;
  mtWarDa |= 1 << w;
  mtArena = nr;
  mtWeltBauen(w);
  mtArenaBauen(nr);
  for (auto &k : sbFunke) k.rest = 0;
  mtTruck = MtTruck();
  mtTruck.x = 90; mtTruck.blick = 1;
  mtGl = mtGr = mtE0 = mtTruck.y = mtHoehe(90);
  mtKamX = 0; mtKamY = mtHoehe(90) - 8;
  mtSelbstHin = 1;
  mtWackel = mtJubelBis = mtFederAb = 0;
  memcpy(tft.getBuffer(), sbSchicht, LCD_B * LCD_H * 2);
  tft.ganzNeu();
  sbAltN = 0;
  mtFreiAlt = LCD_H;
  sbRingFarbe(MT_WELT[mtWelt].ring);
}

// ---- Flow
static void mtZeitLaden() {                                   // best time, once
  static bool da = false;
  if (da) return;
  da = true;
  mtRekord = nvs.isKey("truckzeit") ? nvs.getUInt("truckzeit", 0) : 0;
}
static uint32_t mtZehntel() { return (uint32_t)(mtZeit * 10); }
static void mtTafel() {                                       // start panel in front of an arena
  mtArenaAnfangen(1);
  mtPhaseSetzen(MT_TAFEL);
  mtBildMalen(0);
  sbAltN = 0;
  const SbF rand = MT_WELT[mtWelt].ring;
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
  if (!mtBauen()) { blitz(BLITZ_FEHLER); zeigePlayer(); return; }
  anzeige = ANZ_MONSTER;
  aktivSeit = millis();
  rennPolizei = 0; rennSchild = false; rennBummSeit = 0;
  sbSpielStart();
  sbAnsageSeit = 0;
  mtSelbstAn = false;
  mtTafel();
  if (wecken) blkBlende(BLK_HELL);
}
static void mtAnsagen() { sbAnsage(MT_WELT[mtWelt].name, 84, 1500, SB_WEISS, MT_WELT[mtWelt].ring, MT_WELT[mtWelt].ring * 0.5f, 22); }       // the name of the world
static void mtStarten() {
  mtUhr = mtZeit = mtRest = mtSpritzAb = 0;
  mtNeuRekord = false;
  mtHopNeu = false;
  mtFinger = 0;
  mtBilder = 0; mtLos = millis();
  sbMessNeu();
  klang(KL_START);
  mtWarDa = 0;
  mtArenaAnfangen(1);
  mtPhaseSetzen(MT_FAHRT);
  mtAnsagen();
  mtBildSeit = millis();
}
static void monsterTaste(uint8_t neu) {
  if (mtPhase == MT_TAFEL) { mtSelbstAn = false; mtWunsch = -1; mtStarten(); return; }
  if (mtPhase == MT_ENDE) { if (millis() - mtSeit > 700) { mtSelbstAn = false; mtWunsch = -1; mtStarten(); } return; }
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
static void monsterDemo(bool an, int welt = -1) {
  mtWunsch = an ? welt : -1;
  if (!an) { if (anzeige == ANZ_MONSTER && mtSelbstAn) { if (mtPhase != MT_ENDE) mtLogbuch(millis(), "stopped"); zeigeMonster(); } return; }
  zeigeMonster();
  if (anzeige != ANZ_MONSTER) return;
  mtStarten();
  mtSelbstAn = true;
}
static void mtVorbei(uint32_t jetzt) {                        // all arenas flat: the time on a panel
  const uint32_t zeit = mtZehntel();
  mtLogbuch(jetzt, "done");
  mtNeuRekord = !mtSelbstAn && (!mtRekord || zeit < mtRekord);
  if (mtNeuRekord) { mtRekord = zeit; nvs.putUInt("truckzeit", mtRekord); }
  mtPhaseSetzen(MT_ENDE);
  aktivSeit = jetzt;
  sbAnsageSeit = 0;
  mtBildMalen(jetzt);
  sbAltN = 0;
  char z[24];
  sbGlas(30, 40, 180, 196, 20, MT_WELT[mtWelt].ring, 0.76f);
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
  mtDingeWeiter(dt);

  if (mtPhase == MT_FAHRT) {
    mtZeit += dt;
    rennTempo = (uint8_t)constrain(fabsf(t.vx) * 255 / MT_VMAX, 0.0f, 255.0f);
    if ((int)mtZeit != mtSekAlt || mtRestN != mtRestAlt) mtHud = true;
    if (abs(24 + (int)(192 * sbG(t.x / max(1.0f, mtBreite))) - mtOrtAlt) >= 2) mtKarte = true;
    if (mtRestN <= 0) {
      mtPhaseSetzen(MT_JUBEL);
      mtJubelBis = mtUhr + 2.4f;
      klang(KL_LEVEL);
      sbAnsage("ALL FLAT!", 84, 2200, { 1, 1, 0.8f }, { 0.4f, 1, 0.5f }, { 0.05f, 0.5f, 0.2f }, 21);
    }
  } else if (mtPhase == MT_JUBEL) {
    if (esp_random() % 5 == 0) sbFunken(sbZuf(30, 210), sbZuf(50, 150), 8, 150, BO_FARBE[1 + esp_random() % 7], 0.8f, 3.2f);
    if (jetzt - mtSeit > 2400) {
      if (mtArena >= MT_ARENEN) { mtVorbei(jetzt); return; }
      mtArenaAnfangen(mtArena + 1);
      mtPhaseSetzen(MT_FAHRT);
      mtAnsagen();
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
  mtWackel = max(0.0f, mtWackel - dt);
  const float echtX = mtKamX, echtY = mtKamY;
  if (mtWackel > 0) { mtKamX += 5 * sinf(mtWackel * 70) * mtWackel / 0.4f; mtKamY += 4 * sinf(mtWackel * 90) * mtWackel / 0.4f; }      // an explosion shakes the picture
  mtKamX = constrain(mtKamX, 0.0f, max(0.0f, mtBreite - LCD_B));
  mtBildMalen(jetzt);
  mtKamX = echtX; mtKamY = echtY;
  sbMessen("Monster truck", micros() - t0);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
