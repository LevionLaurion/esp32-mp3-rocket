// Bike: side view through an obstacle course
//   panel   two start buttons: green = this course, red = BMX (bmx.h), white = BMX from the side or through the rider's eyes
//           finger: tap a button or the view
//   game    green = jump, hold = higher; again in the air = backflip
//           red = duck, in the air: fall faster
//           white = turbo when the bar is full, else bell
//           finger: left half jumps, right half ducks
// Four landscapes, every stage faster. Three hearts, best score in NVS "radbest".
// Flips, grinds and loops score and fill the turbo, combos count up to x5.
// Turbo or helmet smash crates.
// frPlan() chains course pieces, spaced by speed. frFahren() is all the physics.
// Far, near and ground are closed 480 px pictures scrolling at different speeds.

#pragma once
#include "spielrahmen.h"
#include "breakout.h"                  // heart (boHerzD)
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define FR_OBEN    56                  // score area above
#define FR_BODEN   228                 // the wheels roll here
#define FR_RAND_BIS 4                  // crates have a bright edge up to this stage
#define FR_GROSS   1.32f               // size of bike and rider, drawing and collision
#define FR_ICH     60                  // screen position of the bike
#define FR_W       480                 // width of the landscapes
#define FR_NAH_Y   118                 // top of the near landscape
#define FR_BILD_MS 15
#define FR_DINGE   96
#define FR_G       900.0f
#define FR_SPRUNG  300.0f
#define FR_KLAR    0xF81F              // transparent
#define FR_LOOP_R  50.0f
#define FR_LOOP_S  0.95f               // duration of a loop
#define FR_TURBO_S 3.0f

enum FrPhase : uint8_t { FR_TAFEL, FR_BAU, FR_FAHRT, FR_STURZ, FR_ZIEL, FR_ENDE };
enum FrArt : uint8_t { FD_LEER, FD_KISTE, FD_RAMPE, FD_WAGEN, FD_STANGE, FD_LOCH, FD_SCHILD, FD_VOGEL, FD_FEDER, FD_HUEGEL, FD_LOOP, FD_MUENZE, FD_HERZ, FD_MAGNET, FD_HELM, FD_BOGEN };
struct FrDing { uint8_t art; bool weg; float x, l, h; };      // left, length, height (sign: lower edge, coin: center)

// reported by frFahren()
enum { FM_SPRUNG = 1, FM_LAND = 2, FM_SALTO = 4, FM_FEDER = 8, FM_RAMPE = 16, FM_LOOP = 32, FM_LOOP_AUS = 64, FM_STANGE = 128, FM_STURZ = 256, FM_GRUBE = 512, FM_KRACH = 1024, FM_HELM = 2048 };

struct FrRad {
  float x, y, vy, v;                                          // center, height of the wheels, speed
  float w, drehung;                                           // tilt; flip 0..1, 0 = none
  float duck, luft, puffer, schutz, turbo, loop, loopX;       // loopX: last loop, each only once
  bool  boden, halt, stange, helm;
  uint8_t salti;                                              // in this jump
};
static FrRad    frRad;
static FrDing   frDing[FR_DINGE];
static uint8_t  frPhase = FR_TAFEL, frHerzen = 3, frWelt = 255, frFach = 1, frLetzter = 255;
static uint16_t frEtappe = 1, frMuenzen = 0;
static uint32_t frPunkte = 0, frRekord = 0, frSeit = 0, frBildSeit = 0;
static float    frUhr = 0, frRest = 0, frAb = 0, frZielX = 0, frStartX = 0, frEnergie = 0, frFachBis = 0, frMagnetBis = 0, frTritt = 0, frRollt = 0, frKamera = 0, frMeter = 0, frReibt = 0, frMuenzBis = 0, frWackel = 0;
static uint8_t  frLeiter = 0;
static bool     frNeuRekord = false, frHud = true, frFingerL = false, frFingerR = false;
static uint16_t *frFern = nullptr, *frNah = nullptr, *frGrund = nullptr;
static SbSprite frKiste, frRampe, frWagen, frSchild, frVogel[2], frFederB, frLoop, frMuenze[4], frMagnet, frHelmB, frHerz, frBogen, frZahl[11];

struct FrWelt { SbF oben, unten, erde, kante, akzent, ring; };   // sky, ground, display
static const FrWelt FR_WELT[4] = {
  { sbHex(0x2F8FF0), sbHex(0xD6F1FF), sbHex(0x5A6070), sbHex(0x8FD44A), sbHex(0xFFD23C), sbHex(0x30A0FF) },     // suburb
  { sbHex(0x14B4DC), sbHex(0xFFF0C8), sbHex(0xE0B878), sbHex(0xFFE6A8), sbHex(0xFF7A5A), sbHex(0x00D0C0) },     // beach
  { sbHex(0x5A2E8C), sbHex(0xFFB060), sbHex(0x6A4430), sbHex(0x9A7A34), sbHex(0xFFB03C), sbHex(0xFF6010) },     // forest at dusk
  { sbHex(0x080A2C), sbHex(0x4A2A78), sbHex(0x2C2E48), sbHex(0x37E2FF), sbHex(0xFF4FC0), sbHex(0x8020FF) } };   // city at night

// ---- Physics
static float frHoehe(const FrDing &d, float x) {              // surface of this thing at x, below -50 = none
  const float u = x - d.x;
  switch (d.art) {
    case FD_RAMPE:  return u >= 0 && u <= d.l ? d.h * u / d.l : -99;
    case FD_HUEGEL: { if (u < 0 || u > d.l) return -99; const float s = sinf(3.14159f * u / d.l); return d.h * s * s; }
    case FD_KISTE: case FD_WAGEN: case FD_STANGE: return !d.weg && u >= -9 && u <= d.l + 9 ? d.h : -99;
  }
  return -99;
}
static float frBodenBei(const FrRad &r, float x, int *auf = nullptr) {
  float h = 0;
  int a = -1;
  for (int i = 0; i < FR_DINGE; i++) {
    const FrDing &d = frDing[i];
    if (d.art == FD_LEER || x < d.x - 10 || x > d.x + d.l + 10) continue;
    if (d.art == FD_LOCH) { if (h <= 0 && x > d.x && x < d.x + d.l) h = -99; continue; }
    const float k = frHoehe(d, x);
    if (k > -50 && r.y >= k - 7 && (k > h || a < 0)) { h = k; a = i; }        // only from above
  }
  if (auf) *auf = a;
  return h;
}

// one step; taste: 1 jump (new), 2 jump held, 4 duck
static int frFahren(FrRad &r, uint8_t taste, float tempo, float dt) {
  int m = 0;
  if (r.loop > 0) {
    r.loop -= dt / FR_LOOP_S;
    const float a = 6.2832f * (1 - max(r.loop, 0.0f));
    r.x = r.loopX + sinf(a) * (FR_LOOP_R - 3);
    r.y = (1 - cosf(a)) * (FR_LOOP_R - 3);
    r.w = a;
    if (r.loop <= 0) { r.loop = 0; r.x = r.loopX; r.y = 0; r.w = 0; r.boden = true; m |= FM_LOOP_AUS; }
    return m;
  }
  r.schutz = max(0.0f, r.schutz - dt);
  r.turbo = max(0.0f, r.turbo - dt);
  const float soll = tempo * (r.turbo > 0 ? 1.4f : 1);
  r.v += constrain(soll - r.v, -260 * dt, (r.turbo > 0 ? 400 : 70) * dt);
  const float vorX = r.x;
  r.x += r.v * dt;
  if (taste & 1) r.puffer = 0.13f;
  r.puffer = max(0.0f, r.puffer - dt);
  const bool duckt = taste & 4;
  r.duck = constrain(r.duck + (duckt ? 11 : -8) * dt, 0.0f, 1.0f);

  int auf;
  const float h = frBodenBei(r, r.x, &auf);
  const uint8_t art = auf < 0 ? (uint8_t)FD_LEER : frDing[auf].art;
  if (r.boden) {
    if (h < r.y - 4) {                                        // edge: a ramp throws you up
      r.boden = false; r.luft = 0; r.salti = 0; r.halt = false;
      r.vy = 0;
      for (auto &d : frDing) if (d.art == FD_RAMPE && vorX <= d.x + d.l && r.x >= d.x + d.l) { r.vy = 335 + r.v * 0.1f; r.luft = -0.02f; m |= FM_RAMPE; }
    } else {
      const float steig = (h - r.y) / dt;
      r.y = h;
      r.vy = constrain(steig, -160.0f, 160.0f);
      const float v = frBodenBei(r, r.x + 9), n = frBodenBei(r, r.x - 9);
      const float ziel = v > -50 && n > -50 && fabsf(v - n) < 14 ? atan2f(v - n, 18) : 0;
      r.w += (ziel - r.w) * min(1.0f, dt * 22);
    }
  } else r.luft += dt;
  r.stange = r.boden && art == FD_STANGE;

  // jump: also shortly after the edge, or a little too early
  if (r.puffer > 0 && (r.boden || (r.luft < 0.10f && !r.halt && !r.drehung && r.salti == 0))) {
    const bool rampe = !r.boden && r.vy > 200;
    r.vy = rampe ? r.vy + 70 : FR_SPRUNG + (r.boden ? 0.5f * max(0.0f, r.vy) : 0);
    if (r.boden) { r.luft = 0; r.salti = 0; }
    r.boden = false; r.stange = false; r.puffer = 0; r.halt = true;
    if (!rampe) r.luft = 0.001f;
    m |= FM_SPRUNG;
  } else if ((taste & 1) && !r.boden && r.drehung == 0 && r.y > 6 && (r.vy > -60 || r.y > 45)) { r.drehung = 0.001f; r.puffer = 0; }     // flip
  if (r.boden) return m;

  if (r.halt && !(taste & 2)) { r.halt = false; if (r.vy > 170) r.vy = 170; }                      // short press: small jump
  r.vy -= (duckt && r.drehung == 0 ? 2.4f : 1) * FR_G * dt;
  r.y += r.vy * dt;
  if (r.drehung > 0) {
    r.drehung += dt / 0.50f;
    r.w = 6.2832f * r.drehung;
    if (r.drehung >= 1) { r.drehung = 0; r.w = 0; r.salti++; m |= FM_SALTO; }
  } else r.w += (constrain(r.vy * 0.0011f, -0.35f, 0.4f) - r.w) * min(1.0f, dt * 9);
  if (r.vy <= 0) {                                            // landing
    const float b = frBodenBei(r, r.x, &auf);
    if (b > -50 && r.y <= b) {
      r.y = b;
      if (r.drehung > 0 && r.drehung < 0.78f && r.schutz <= 0) { m |= FM_STURZ; return m; }      // still upside down
      if (r.drehung > 0) { r.salti++; m |= FM_SALTO; }
      r.drehung = 0; r.w = 0;
      r.boden = true;
      r.luft = 0;
      m |= FM_LAND;
      if (auf >= 0 && frDing[auf].art == FD_STANGE) { r.stange = true; m |= FM_STANGE; }
    }
    if (r.y < -26) { m |= FM_GRUBE; return m; }
  }
  return m;
}

// collisions; traf = index of the thing
static int frStossen(FrRad &r, int &traf) {
  if (r.loop > 0) return 0;
  for (int i = 0; i < FR_DINGE; i++) {
    const FrDing &d = frDing[i];
    if (d.art == FD_LEER || d.weg || r.x + 30 < d.x || r.x - 30 > d.x + d.l) continue;
    traf = i;
    if (d.art == FD_FEDER) { if (r.boden && r.y < 2 && r.x > d.x + 4 && r.x < d.x + d.l) { r.vy = 440; r.boden = false; r.luft = 1; r.salti = 0; r.halt = false; r.puffer = 0; return FM_FEDER; } continue; }
    if (d.art == FD_LOOP) { if (r.loopX != d.x + d.l / 2 && r.x >= d.x + d.l / 2 && r.x < d.x + d.l / 2 + 12 && r.y < 12) { r.loopX = d.x + d.l / 2; r.x = r.loopX; r.y = 0; r.loop = 1; r.boden = true; r.vy = r.drehung = 0; return FM_LOOP; } continue; }
    bool bumm = false;
    if (d.art == FD_KISTE || d.art == FD_WAGEN) bumm = r.x + (d.art == FD_WAGEN ? 9 : 16) > d.x && r.x < d.x + d.l - 6 && r.y < d.h - 7;       // a ramp leads onto the truck
    if (d.art == FD_SCHILD || d.art == FD_VOGEL) {
      const float kopf = r.y + (45 - 19 * r.duck) * FR_GROSS, dick = d.art == FD_VOGEL ? 13 : 58;
      bumm = r.x + 9 > d.x && r.x - 9 < d.x + d.l && kopf > d.h && r.y < d.h + dick;
    }
    if (!bumm || r.schutz > 0) continue;
    if (r.turbo > 0) return FM_KRACH;
    if (r.helm) { r.helm = false; r.schutz = 0.9f; return FM_KRACH | FM_HELM; }
    return FM_STURZ;
  }
  return 0;
}

// ---- Course
static float frTempo() {                                      // every stage faster, and within the stage too
  const float weit = frZielX > frStartX ? sbG((frRad.x - frStartX) / (frZielX - frStartX)) : 0;
  return min(208.0f, 112 + 12.0f * (frEtappe - 1) + 16 * weit);
}
static FrDing *frSetz(uint8_t art, float x, float l, float h) {
  for (auto &d : frDing) if (d.art == FD_LEER) { d = { art, false, x, l, h }; return &d; }
  return nullptr;
}
static void frMuenzReihe(float x, int n, float ab, float h) { for (int i = 0; i < n; i++) frSetz(FD_MUENZE, x + i * ab, 0, h); }
static void frMuenzBogen(float x, float weit, float h, float hoch, int n) {
  for (int i = 0; i < n; i++) { const float t = (i + 0.5f) / n; frSetz(FD_MUENZE, x + t * weit, 0, h + hoch * 4 * t * (1 - t)); }
}

// next piece from frAb
static void frBaustein() {
  static const uint8_t AB[] = { 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4 };    // from which stage on
  const int N = sizeof(AB);
  uint8_t k;
  do k = esp_random() % N; while (AB[k] > frEtappe || k == frLetzter);
  frLetzter = k;
  const float v = frTempo() * 1.04f, luft = max(0.80f, 1.35f - 0.07f * frEtappe);
  float x = frAb;
  switch (k) {
    case 0: {                                                 // single crate, later two or three
      const int n = frEtappe > 2 ? 1 + esp_random() % 3 : 1;
      for (int i = 0; i < n; i++) { frSetz(FD_KISTE, x, 20, 20); frMuenzBogen(x - 26, 72, 40, 24, 3); x += 20 + (i < n - 1 ? v * 0.95f : 0); }
      break; }
    case 1: frSetz(FD_SCHILD, x, 28, 35); frMuenzReihe(x - 14, 4, 18, 14); x += 28; break;
    case 2: {                                                 // ramp, coins along the flight
      frSetz(FD_RAMPE, x, 54, 26); x += 54;
      frMuenzBogen(x + v * 0.08f, v * 0.75f, 50, 58, 6);
      if (esp_random() % 2) frSetz(FD_KISTE, x + v * 0.32f, 40, 20);
      x += v * 1.15f;
      break; }
    case 3: for (int i = 0; i < 3; i++) { frSetz(FD_HUEGEL, x, 84, 15); frMuenzReihe(x + 42, 1, 0, 32); x += 84; } break;       // waves
    case 4: {                                                 // row of crates to ride on
      const int n = 3 + esp_random() % 3;
      for (int i = 0; i < n; i++) { frSetz(FD_KISTE, x + i * 20, 20, 20); if (i) frMuenzReihe(x + i * 20, 1, 0, 40); }
      x += n * 20;
      break; }
    case 5: {                                                 // ramp onto the truck
      const float l = 150;
      frSetz(FD_RAMPE, x, 58, 30); frSetz(FD_WAGEN, x + 58, l, 30); frMuenzReihe(x + 80, 5, 24, 48);
      x += 58 + l + v * 0.25f;
      break; }
    case 6: { const float l = v * 0.34f; frSetz(FD_LOCH, x, l, 0); frMuenzBogen(x - 12, l + 24, 34, 26, 4); x += l; break; }     // ditch
    case 7: frSetz(FD_VOGEL, x, 20, 35); x += 20; if (frEtappe > 3) { x += v * 0.75f; frSetz(FD_VOGEL, x, 20, 35); x += 20; } break;
    case 8: frSetz(FD_STANGE, x, 130, 26); frMuenzReihe(x + 14, 5, 24, 40); x += 130; break;             // rail: jump on and grind
    case 9: {                                                 // loop
      frSetz(FD_LOOP, x, 2 * FR_LOOP_R + 8, 0);
      for (int i = 1; i < 8; i++) { const float a = 6.2832f * i / 8; frSetz(FD_MUENZE, x + FR_LOOP_R + 4 + sinf(a) * 24, 0, FR_LOOP_R - cosf(a) * 24); }
      x += 2 * FR_LOOP_R + 8;
      break; }
    case 10: {                                                // trampoline up to the high rail
      frSetz(FD_FEDER, x, 34, 8);
      frSetz(FD_STANGE, x + 17 + v * 0.44f, 140, 70); frMuenzReihe(x + 30 + v * 0.5f, 5, 24, 88);
      x += 17 + v * 0.44f + 140 + v * 0.30f;
      break; }
    case 11: {                                                // crate stairs
      for (int i = 0; i < 2; i++) { const float s = v * 0.62f; frSetz(FD_KISTE, x, s, 20 + 20 * i); frMuenzReihe(x + s / 2, 2, 16, 40 + 20 * i); x += s; }
      x += v * 0.2f;
      break; }
    case 12: {                                                // ramp over the wide ditch
      const float l = v * 0.62f;
      frSetz(FD_RAMPE, x, 54, 26); frSetz(FD_LOCH, x + 56, l, 0); frMuenzBogen(x + 60, l, 52, 56, 6);
      x += 56 + l + v * 0.40f;
      break; }
    case 13: frSetz(FD_KISTE, x, 20, 20); x += 20 + v * 0.95f; frSetz(FD_SCHILD, x, 28, 35); frMuenzReihe(x - 10, 3, 18, 14); x += 28; break;      // jump, then duck
    case 14: {                                                // rail over the ditch
      frSetz(FD_STANGE, x - v * 0.05f, 150, 24); frSetz(FD_LOCH, x + 20, 106, 0); frMuenzReihe(x + 14, 6, 24, 40);
      x += 150;
      break; }
  }
  x += v * luft;
  if (esp_random() % 9 == 0) {                                // extras now and then
    const uint8_t a = frHerzen < 3 && esp_random() % 2 ? FD_HERZ : esp_random() % 2 ? FD_MAGNET : FD_HELM;
    frSetz(a, x - v * 0.42f, 0, 22);
  }
  frAb = x;
}
static void frPlan() {
  for (auto &d : frDing) if (d.art != FD_LEER && d.x + d.l < frRad.x - 170) d.art = FD_LEER;
  int frei = 0;
  for (auto &d : frDing) frei += d.art == FD_LEER;
  while (frAb < frRad.x + 420 && frAb < frZielX - 330 && frei > 24) { frBaustein(); frei = 0; for (auto &d : frDing) frei += d.art == FD_LEER; }
}

// ---- Landscapes
static SbF frHimmel(int w, float y) { const float t = sbG(y / 215); return sbMix(FR_WELT[w].oben, FR_WELT[w].unten, t * (0.45f + 0.55f * t)); }
static uint16_t frPack(SbF c, int x, int y) { return sbPacke((int)(sbG(c.r) * 250), (int)(sbG(c.g) * 250), (int)(sbG(c.b) * 250), x, y); }
static float frWelle(float x, int n, float p) { return sinf(6.28318f * n * x / FR_W + p); }          // seamless
static float frRau(float x, float y, int k) { return 0.6f * sbWeich(x * k * 64 / FR_W, y * k * 0.1333f) + 0.4f * sbWeich(x * k * 192 / FR_W + 9, y * k * 0.4f + 5); }

static void frFernMalen() {
  const int w = frWelt;
  static float berg[2][FR_W];
  for (int x = 0; x < FR_W; x++) {
    static const float H[4][2] = { { 168, 190 }, { 999, 999 }, { 150, 184 }, { 178, 999 } };
    const float z = w == 2 ? 1.5f : 1;
    berg[0][x] = H[w][0] - z * (13 * frWelle(x, 2, 0.6f) + 8 * frWelle(x, 5, 2) + 3 * frWelle(x, 11, 1));
    berg[1][x] = H[w][1] - (9 * frWelle(x, 3, 2.6f) + 5 * frWelle(x, 7, 0.4f));
  }
  static const SbF B[4][2] = { { sbHex(0x7FB6D8), sbHex(0x7CC070) }, { sbHex(0), sbHex(0) }, { sbHex(0x8A3E78), sbHex(0x4A2450) }, { sbHex(0x1C1848), sbHex(0) } };
  const float sx = w == 1 ? 330 : w == 2 ? 180 : w == 3 ? 150 : 110, sy = w == 2 ? 132 : 92, sr = w == 2 ? 27 : 16;     // sun or moon
  for (int y = FR_OBEN; y < FR_BODEN; y++) {
    uint16_t *z = frFern + (y - FR_OBEN) * FR_W;
    for (int x = 0; x < FR_W; x++) {
      SbF c = frHimmel(w, y);
      const float d = sqrtf((x - sx) * (x - sx) + (y - sy) * (y - sy));
      const SbF sonne = w == 3 ? sbHex(0xF4F0FF) : w == 2 ? sbHex(0xFFE08A) : sbHex(0xFFF6C0);
      const float schein = sbG(1 - (d - sr) / (w == 2 ? 95 : 46));
      c = sbMix(c, sonne, 0.45f * schein * schein);
      if (w == 3) { const float m = sqrtf((x - sx - 8) * (x - sx - 8) + (y - sy + 4) * (y - sy + 4)); c = sbMix(c, sonne, sbG(sr - d + 0.5f) * sbG(m - sr + 1.5f)); }
      else c = sbMix(c, sonne, sbG(sr - d + 0.5f));
      if (w == 3) { const uint32_t q = (uint32_t)(x * 7349 + y * 9151) * 2654435761u; if (y < 165 && q >> 22 == 5) c = c + SB_WEISS * (0.4f + (q >> 8 & 255) / 420.0f); }
      else if (y < 128) {                                     // cumulus clouds
        static const int16_t W[5][3] = { { 30, 92, 20 }, { 160, 112, 13 }, { 236, 84, 17 }, { 352, 104, 21 }, { 432, 80, 12 } };   // center, base, size
        static const float BALL[5][3] = { { -1.5f, 0.35f, 0.55f }, { -0.7f, 0.65f, 0.8f }, { 0.15f, 0.85f, 1 }, { 1.0f, 0.55f, 0.75f }, { 1.7f, 0.3f, 0.5f } };
        for (auto &q : W) {
          float u = x - q[0];
          if (u > FR_W / 2) u -= FR_W; else if (u < -FR_W / 2) u += FR_W;
          u /= q[2];
          const float v = (q[1] - y) / (float)q[2];
          if (fabsf(u) > 2.6f || v < -0.1f || v > 2) continue;
          float k = -9;
          for (auto &b : BALL) k = max(k, b[2] - sqrtf((u - b[0]) * (u - b[0]) + (v - b[1]) * (v - b[1])));
          c = sbMix(c, sbMix(sbMix(frHimmel(w, 190), w == 2 ? sbHex(0xE0708C) : sbHex(0xB8D4F0), 0.6f), w == 2 ? sbHex(0xFFC8A0) : SB_WEISS, sbStufe(0, 0.9f, v)), 0.92f * sbG(k * q[2] * 0.7f + 0.3f) * sbG(v * q[2] * 0.5f + 0.5f));
        }
      }
      if (w == 1 && y > 172) {                                // sea
        const float t = (y - 172) / 56.0f, g = sbStufe(0.62f, 0.80f, sbWeich(x * 6 * 64.0f / FR_W, y * 0.9f));
        c = sbMix(sbMix(sbHex(0x1690C8), sbHex(0x46D8D0), t), SB_WEISS, g * (0.25f + 0.4f * sbG(1 - fabsf(x - sx) / 60)));
        if (y > 214) c = sbMix(c, sbHex(0xFFE9B8), sbStufe(216, 220, y + 2 * frWelle(x, 6, 0)));
      }
      for (int i = 0; i < 2; i++) {
        const float k = sbG(y - berg[i][x] + 0.5f);
        if (k <= 0) continue;
        SbF f = B[w][i] * (0.92f + 0.2f * frRau(x, y, 2 + i));
        if (w == 0 && !i) f = sbMix(SB_WEISS, f, sbStufe(2, 9, y - berg[0][x] + 5 * frRau(x, y, 4)));
        c = sbMix(c, sbMix(f, frHimmel(w, 200), 0.35f * sbG((y - berg[i][x]) / 55)), k);
      }
      if (w == 3) {                                           // distant towers
        const int b = x / 20;
        const uint32_t q = (uint32_t)(b * 7 + 3) * 2654435761u;
        const int o = 150 + (q >> 27) + (q >> 20 & 15), u = x % 20;
        if (y > o && u < 18) {
          c = sbMix(sbHex(0x20205A), sbHex(0x342C6C), (y - o) / 80.0f);
          if (u % 4 > 1 && y % 6 > 3 && y > o + 4 && ((uint32_t)(b * 31 + u / 4 * 17 + y / 6 * 13) * 2654435761u) >> 30 == 1) c = sbHex(0xFFD890) * 0.8f;
        }
      }
      z[x] = frPack(c, x, y);
    }
  }
}

// paints into the near landscape across the seam; f(x, y) gives color and coverage
template <class F> static void frFeld(float xa, float ya, float xb, float yb, F f) {
  for (int y = max(FR_NAH_Y, (int)floorf(ya)); y <= min(FR_BODEN - 1, (int)yb + 1); y++)
    for (int x = (int)floorf(xa); x <= (int)xb + 1; x++) {
      const SbFA q = f(x, y);
      const int m = (x + 2 * FR_W) % FR_W;
      uint16_t &z = frNah[(y - FR_NAH_Y) * FR_W + m];
      if (q.a < (z == FR_KLAR ? 0.5f : 0.03f)) continue;
      const uint16_t c = frPack(q.c, m, y);
      z = z == FR_KLAR || q.a > 0.97f ? c : sbMisch565(z, c, (int)(q.a * 32));
      if (z == FR_KLAR) z ^= 1;
    }
}
static void frBlatt(float x, float y, float r, SbF f) {
  frFeld(x - r - 2, y - r - 2, x + r + 2, y + r + 2, [&](int i, int j) -> SbFA {
    const float u = (i - x) / r, v = (j - y) / r, d = sqrtf(u * u + v * v), n = sbWeich(i * 0.45f, j * 0.45f);
    return { f * (0.72f - 0.34f * (u * 0.6f + v) + 0.4f * (n - 0.5f)), sbG((1 - d) * r + 2.5f * n) };
  });
}
static void frStab(float ax, float ay, float bx, float by, float ra, float rb, SbF f) {
  const float R = max(ra, rb) + 1, ux = bx - ax, uy = by - ay, q = ux * ux + uy * uy + 0.001f;
  frFeld(min(ax, bx) - R, min(ay, by) - R, max(ax, bx) + R, max(ay, by) + R, [&](int i, int j) -> SbFA {
    const float t = sbG(((i - ax) * ux + (j - ay) * uy) / q), dx = i - ax - ux * t, dy = j - ay - uy * t, r = ra + (rb - ra) * t;
    return { f * (0.95f - 0.3f * dx / r), sbG(r + 0.5f - sqrtf(dx * dx + dy * dy)) };
  });
}
static void frKasten(float x, float y, float b, float h, SbF f) {
  frFeld(x, y, x + b - 2, y + h - 2, [&](int i, int j) -> SbFA { return { f * (1.06f - 0.22f * (i - x) / b), i < x + b && j < y + h ? 1.0f : 0.0f }; });
}
static void frNahMalen() {
  const int w = frWelt, B = FR_BODEN;
  for (int i = 0; i < FR_W * (FR_BODEN - FR_NAH_Y); i++) frNah[i] = FR_KLAR;
  SbWurf z = { 31u + w };
  if (w == 0) {                                               // houses, trees, hedge
    static const SbF WAND[5] = { sbHex(0xFFE2B0), sbHex(0xF6A890), sbHex(0xBFE0F0), sbHex(0xFFF6E6), sbHex(0xD8C8F0) }, DACH[3] = { sbHex(0xC8462E), sbHex(0x8A4A3A), sbHex(0x4A5E84) };
    for (int k = 0; k < 5; k++) {
      const float x = 8 + k * 96 + z() * 14, b = 50 + z() * 12, h = 34 + z() * 16, y = B - h;
      const SbF dach = DACH[(int)(z() * 3)];
      frKasten(x, y, b, h, WAND[k]);
      frFeld(x - 5, y - 24, x + b + 5, y, [&](int i, int j) -> SbFA { const float v = (y - j) / 24, halb = (b / 2 + 5) * (1 - v * 0.8f); return { dach * (0.85f + 0.25f * ((j & 3) != 0)), j < y ? sbG(halb - fabsf(i - x - b / 2) + 0.5f) : 0.0f }; });
      frKasten(x + b * 0.7f, y - 28, 7, 14, sbHex(0x9A5A4A));
      frKasten(x + b / 2 - 6, B - 20, 12, 20, sbHex(0x7A4A30));
      for (int s = 0; s < 2; s++) { const float fx = x + (s ? b - 16 : 6); frKasten(fx - 1, y + 7, 12, 12, SB_WEISS); frKasten(fx, y + 8, 10, 10, sbHex(0x5AA8D8)); frKasten(fx + 4, y + 8, 2, 10, SB_WEISS); }
      const float bx = x + b + 20;
      frStab(bx, B, bx, B - 30, 3, 2, sbHex(0x7A5034));
      frBlatt(bx - 7, B - 34, 11, sbHex(0x4CA83C)); frBlatt(bx + 8, B - 35, 11, sbHex(0x409A38)); frBlatt(bx, B - 46, 12, sbHex(0x66C04A));
    }
    for (int x = 0; x < FR_W; x += 12) frBlatt(x, B - 2 - 2 * z(), 9, sbHex(0x3C9434));
  } else if (w == 1) {                                        // palms, umbrellas
    for (int k = 0; k < 6; k++) {
      const float x = 20 + k * 80 + z() * 20, h = 58 + z() * 26, n = 14 * (z() - 0.3f);
      float ax = x, ay = B;
      for (int i = 1; i <= 8; i++) { const float t = i / 8.0f, bx = x + n * t * t, by = B - h * t; frStab(ax, ay, bx, by, 3.6f - t, 3.4f - t, i & 1 ? sbHex(0xB07A44) : sbHex(0x946034)); ax = bx; ay = by; }
      for (int i = 0; i < 7; i++) {
        const float a = -0.35f + i * 0.64f;
        float px = ax, py = ay, vx = cosf(a) * 6.5f, vy = -fabsf(sinf(a)) * 4 - 1.5f;
        for (int s = 0; s < 6; s++) { frStab(px, py, px + vx, py + vy, 3.2f - s * 0.45f, 2.8f - s * 0.45f, i & 1 ? sbHex(0x2FA050) : sbHex(0x48C060)); px += vx; py += vy; vy += 1.9f; }
      }
      frBlatt(ax - 2, ay + 3, 3, sbHex(0x7A4A20)); frBlatt(ax + 3, ay + 3, 3, sbHex(0x7A4A20));
      const float sx = x + 40;
      const SbF f = k % 3 == 0 ? sbHex(0xFF4A5A) : k % 3 == 1 ? sbHex(0xFFB020) : sbHex(0x3A80F0);
      frStab(sx, B, sx, B - 30, 1.2f, 1.2f, SB_WEISS);
      frFeld(sx - 20, B - 42, sx + 20, B - 27, [&](int i, int j) -> SbFA { const float u = (i - sx) / 19, v = (B - 27 - j) / 15.0f; return { (int)((u + 1) * 3.5f) & 1 ? f : SB_WEISS, v < 0 ? 0.0f : sbG((1 - u * u - v * v) * 9) }; });
    }
  } else if (w == 2) {                                        // firs, fern in front
    for (int e = 0; e < 2; e++)
      for (int k = 0; k < 11 - 2 * e; k++) {
        const float x = k * (e ? 53 : 43.6f) + z() * 16, h = (e ? 62 : 84) + z() * 20;
        const SbF f = e ? sbHex(0x2C5038) : sbHex(0x46304E);
        frStab(x, B, x, B - h * 0.5f, 3, 2, sbHex(0x3A2420));
        frFeld(x - 22, B - h, x + 22, B - 8, [&](int i, int j) -> SbFA {
          const float t = (j - B + h) / (h - 8), s = t * 4.5f, zack = s - (int)s, halb = (3 + 17 * t) * (0.55f + 0.45f * zack);
          return { f * (1.25f - 0.5f * zack - 0.02f * (i - x)), t < 0 || t > 1 ? 0.0f : sbG(halb - fabsf(i - x) + 0.5f) };
        });
      }
    for (int x = 0; x < FR_W; x += 11) frBlatt(x, B - 1 - 3 * z(), 8, x / 11 % 3 ? sbHex(0x5A6A2C) : sbHex(0xB05A24));
  } else {                                                    // houses with neon signs, lanterns
    static const SbF N[4] = { sbHex(0xFF4FC0), sbHex(0x37E2FF), sbHex(0xFFC83C), sbHex(0x7CFF6A) };
    for (int k = 0; k < 8; k++) {
      const float x = k * 60 + 2, b = 44 + z() * 12, h = 48 + z() * 50, y = B - h;
      const SbF neon = N[k & 3];
      const int saat = (int)(z() * 999);
      frFeld(x, y, x + b - 2, B - 1, [&](int i, int j) -> SbFA {
        const int u = (i - (int)x), v = j - (int)y;
        SbF c = sbMix(sbHex(0x181636), sbHex(0x2A2250), u / b);
        if (v > 6 && j < B - 24 && u % 9 > 3 && u > 4 && u < b - 4 && v % 11 > 4) c = ((uint32_t)(u / 9 * 71 + v / 11 * 37 + saat) * 2654435761u) >> 30 ? sbHex(0x2A2C5C) : sbHex(0xFFD070);
        if (v < 2) c = neon;
        if (j > B - 18 && u > 6 && u < b - 8) c = sbMix(neon * 0.8f, sbHex(0x201830), (j - B + 18) / 26.0f);
        if (j >= B - 22 && j < B - 18 && u > 3 && u < b - 5) c = neon;
        return { c, i < x + b ? 1.0f : 0.0f };
      });
      const float lx = x + b + 6;
      frStab(lx, B, lx, B - 44, 1.4f, 1.2f, sbHex(0x50548A)); frStab(lx, B - 44, lx + 9, B - 47, 1.2f, 1.2f, sbHex(0x50548A)); frStab(lx + 7, B - 46, lx + 13, B - 46, 2.4f, 2.4f, sbHex(0xFFF0B0));
    }
  }
}
static void frGrundMalen() {
  const int w = frWelt;
  const FrWelt &f = FR_WELT[w];
  for (int y = 0; y < LCD_H - FR_BODEN; y++)
    for (int x = 0; x < FR_W; x++) {
      const float n = frRau(x, y, 4);
      SbF c = f.erde * (0.98f + 0.3f * (n - 0.5f) - 0.006f * y);
      if (w == 0) { if (y > 21 && y < 26 && x % 60 < 34) c = sbHex(0xF4F0E0); if (y > 42) c = sbMix(sbHex(0x58A83A), sbHex(0x7CCB48), n); if (y == 42 || y == 41) c = sbHex(0xB8BCC4); }
      if (w == 1) { if (x % 30 < 2 && y < 40) c = c * 0.62f; if (y > 40) c = sbMix(sbHex(0xF0D498), sbHex(0xFFEDC0), n); if (y == 40) c = sbHex(0x8A6238); }
      if (w == 2) { c = c + sbHex(0x402010) * sbStufe(0.55f, 0.75f, n); if (sbWeich(x * 24 * 64.0f / FR_W, y * 1.7f) > 0.86f) c = sbHex(0xB89878); if (y > 40) c = sbMix(sbHex(0x4A5426), sbHex(0xA0602A), n); }
      if (w == 3) { if (y > 21 && y < 25) c = x % 60 < 36 ? sbHex(0xFF4FC0) : c; if (y > 40) c = sbMix(sbHex(0x181630), sbHex(0x28244C), n); if (y == 40) c = sbHex(0x37E2FF) * 0.8f; }
      if (y < 4) c = sbMix(f.kante, c, y < 2 ? 0.0f : 0.5f);
      frGrund[y * FR_W + x] = frPack(c, x, y);
    }
}

static bool frWeltBauen(int w) {
  if (!sbStart()) return false;
  if (!frFern) frFern = (uint16_t *)ps_malloc(FR_W * (FR_BODEN - FR_OBEN) * 2);
  if (!frNah) frNah = (uint16_t *)ps_malloc(FR_W * (FR_BODEN - FR_NAH_Y) * 2);
  if (!frGrund) frGrund = (uint16_t *)ps_malloc(FR_W * (LCD_H - FR_BODEN) * 2);
  if (!frFern || !frNah || !frGrund) return false;
  if (frWelt == w) return true;
  frWelt = w;
  beideKerne([](bool oben) { if (oben) frFernMalen(); else { frNahMalen(); frGrundMalen(); } });
  return true;
}

// ---- Sprites
static void frFigurenBauen() {
  if (frKiste.px) return;
  sbZiffernBauen();
  sbSpriteNeu(frKiste, 20, 20, [](int x, int y) -> SbFA {     // wooden crate
    const bool rand = x < 3 || x > 16 || y < 3 || y > 16, kreuz = abs(x - y) < 3 || abs(19 - x - y) < 3;
    SbF c = sbHex(0xC88A44) * (0.86f + 0.3f * sbWeich(x * 0.9f + (y / 5) * 7, y * 0.25f));
    if (!rand && !kreuz) c = c * (y % 5 == 4 ? 0.45f : 0.68f);
    if (x == 0 || y == 0) c = c + SB_WEISS * 0.2f;
    if (x == 19 || y == 19) c = c * 0.5f;
    if ((x == 1 || x == 18) && (y == 1 || y == 18)) c = sbHex(0x5A3A1C);
    return { c, 1 };
  });
  sbSpriteNeu(frRampe, 60, 32, [](int x, int y) -> SbFA {     // ramp, stretched when painted
    const float o = 31 - 31 * x / 59.0f, d = y - o;
    SbF c = sbHex(0xE0A050) * (d < 5 ? 1.05f : 0.55f);
    if (d >= 5 && (x % 15 < 3 || y > 28)) c = sbHex(0xA86E30);
    if (d < 2) c = sbHex(0xFFE0A0);
    if (d < 5 && x % 10 > 7) c = sbHex(0xFF4A3C);
    return { c, sbG(d + 0.8f) };
  });
  sbSpriteNeu(frWagen, 150, 30, [](int x, int y) -> SbFA {    // truck
    SbF c = y < 3 ? sbHex(0xF0F4FA) : sbMix(sbHex(0x3A8CF0), sbHex(0x1E58B8), y / 24.0f) * (x % 12 == 0 ? 0.75f : 1);
    if (y > 9 && y < 13) c = SB_WEISS;
    float a = y < 22 ? 1 : 0;
    if (y >= 22 && y < 24) { c = sbHex(0x303440); a = 1; }
    static const uint8_t RAD[3] = { 20, 40, 118 };
    for (int m : RAD) {
      const float d = sqrtf((x - m) * (x - m) + (y - 22.5f) * (y - 22.5f));
      if (d < 8.2f) { c = d < 3.4f ? sbHex(0xD0D4DC) : sbHex(0x18181E); a = max(a, sbG(8 - d)); }
    }
    return { c, a };
  });
  sbSpriteNeu(frSchild, 36, 96, [](int x, int y) -> SbFA {    // hangs down to 35: duck
    if (y > 58) return { sbHex(0x9AA0B0) * (x < 3 || x > 33 ? 0.8f : 1.1f), x < 4 || x > 31 ? 1.0f : 0.0f };
    const float k = Pinsel::kasten(x, y, 17.5f, 29, 36, 58, 4);
    SbF c = ((x + y) / 9 & 1) ? sbHex(0xFFC814) : sbHex(0x20202A);
    if (k > -3) c = sbHex(0xE8ECF4);
    const float u = fabsf(x - 17.5f);
    if (y > 14 && y < 48) {
      if (u < 12) c = sbHex(0x16161E);
      if ((u < 3.5f && y > 18 && y < 34) || (y >= 32 && y < 44 && u < (44 - y) * 0.8f)) c = sbHex(0xFF4A3C);
    }
    return { c, sbG(0.6f - k) };
  });
  static int b;
  for (b = 0; b < 2; b++)
    sbSpriteNeu(frVogel[b], 28, 24, [](int x, int y) -> SbFA {
      const float k = sqrtf((x - 8) * (x - 8) + (y - 12) * (y - 12)) - 5, r = sqrtf((x - 16) * (x - 16) * 0.35f + (y - 13) * (y - 13)) - 4.6f;
      const float s = b ? 1 : -1, fl = (y - 12) * s, fluegel = fabsf(x - 17 - fl * 0.4f) - (fl > 0 ? 5 - fl * 0.42f : 0);
      SbF c = sbHex(0xE8484E);
      float a = sbG(0.6f - min(k, r));
      if (y > 14 && r < 0) c = sbHex(0xFFD8B8);
      if (fl > 0 && fl < 11 && fluegel < 0.6f) { c = sbHex(0xB02A3C); a = max(a, sbG(0.6f - fluegel)); }
      if (x < 5 && fabsf(y - 13) < (x + 1) * 0.55f) { c = sbHex(0xFFB020); a = 1; }
      if (x > 20 && fabsf(y - 12.5f) < (x - 18) * 0.35f && x < 27) { c = sbHex(0xB02A3C); a = 1; }
      if ((x - 7) * (x - 7) + (y - 10) * (y - 10) < 5) c = SB_WEISS;
      if ((x - 6) * (x - 6) + (y - 10) * (y - 10) < 2) c = { 0.05f, 0.05f, 0.1f };
      return { c, a };
    });
  sbSpriteNeu(frFederB, 34, 10, [](int x, int y) -> SbFA {    // trampoline
    if (y < 4) return { x < 4 || x > 29 ? sbHex(0xFF5AA8) : sbHex(0x4AE0FF) * (y == 0 ? 1.2f : 0.8f), 1 };
    return { sbHex(0xB8C0D0), (x + y) % 8 < 2 || (x - y + 40) % 8 < 2 ? 1.0f : 0.0f };
  });
  sbSpriteNeu(frLoop, (int)(2 * FR_LOOP_R) + 10, (int)(2 * FR_LOOP_R) + 10, [](int x, int y) -> SbFA {
    const float m = FR_LOOP_R + 4.5f, dx = x - m, dy = y - m, d = sqrtf(dx * dx + dy * dy), t = (d - FR_LOOP_R - 0.5f) / 3.6f, w = atan2f(dy, dx);
    const float nx = dx / (d + 0.01f) * t, ny = dy / (d + 0.01f) * t;
    return { sbPlastik(nx, ny, sqrtf(max(0.0f, 1 - t * t)), sinf(w * 14) > 0 ? sbHex(0xFF3C50) : sbHex(0xF8F8FF), 1), sbG((1.1f - fabsf(t)) * 3.6f) };
  });
  for (b = 0; b < 4; b++)
    sbSpriteNeu(frMuenze[b], 13, 13, [](int x, int y) -> SbFA {
      static const float B[4] = { 1, 0.75f, 0.35f, 0.75f };
      const float u = (x - 6) / (5.6f * B[b]), v = (y - 6) / 5.6f, d = sqrtf(u * u + v * v);
      SbF c = sbPlastik(u * 0.6f, v * 0.6f, 0.75f, d > 0.72f ? sbHex(0xE89A10) : sbHex(0xFFD840), 1);
      if (fabsf(u) < 0.22f && fabsf(v) < 0.45f) c = sbHex(0xFFF6C0);
      return { c, sbG((1.06f - d) * 5.6f * B[b]) };
    });
  auto blase = [](int x, int y, SbF f, SbF &c, float &a) {    // bubble around the extra
    const float d = sqrtf((x - 12) * (x - 12) + (y - 12) * (y - 12));
    c = sbMix(f * 0.45f, f, sbG(d / 12)); a = d > 9.6f ? sbG(12.2f - d) : 0.55f;
  };
  sbSpriteNeu(frMagnet, 25, 25, [&](int x, int y) -> SbFA {
    SbF c; float a; blase(x, y, sbHex(0xB070FF), c, a);
    const float d = y < 12 ? sqrtf((x - 12) * (x - 12) + (y - 12) * (y - 12)) : fabsf(x - 12);
    if (fabsf(d - 5) < 2.3f && y < 19 && y > 3) return { y > 15 ? SB_WEISS : sbHex(0xFF3040), 1 };
    return { c, a };
  });
  sbSpriteNeu(frHelmB, 25, 25, [&](int x, int y) -> SbFA {
    SbF c; float a; blase(x, y, sbHex(0x40E0A0), c, a);
    const float u = (x - 12) / 7.5f, v = (y - 15) / 8.5f;
    if (v < 0 && u * u + v * v < 1) return { (x + 1) % 5 < 2 ? sbHex(0x1880A0) : sbHex(0x30E8FF), 1 };
    if (y >= 15 && y < 17 && x > 3 && x < 22) return { SB_WEISS, 1 };
    return { c, a };
  });
  sbSpriteNeu(frHerz, 13, 12, [](int x, int y) -> SbFA {
    const float u = (x - 6) / 10.5f, v = (10.8f - y) / 10.5f, d = boHerzD(u, v) * 10.5f, nx = u * 1.3f, ny = -(v - 0.55f) * 1.3f;
    return { sbPlastik(nx, ny, sqrtf(max(0.1f, 1 - nx * nx - ny * ny)), sbHex(0xFF2E50), 1), sbG(0.6f - d) };
  });
  sbSpriteNeu(frBogen, 72, 124, [](int x, int y) -> SbFA {    // finish arch
    if (y < 26) return { ((x / 9 + y / 9) & 1) ? SB_WEISS : sbHex(0x181820), y < 1 || y > 24 ? 0.6f : 1.0f };
    return { (y / 10 & 1) ? sbHex(0xFF3C50) : SB_WEISS, x < 6 || x > 65 ? 1.0f : 0.0f };
  });
  char z[2] = { 0, 0 };
  for (int i = 0; i < 11; i++) { z[0] = i < 10 ? '0' + i : 'x'; sbSchrift(frZahl[i], z, 10, { 1, 1, 1 }, { 1, 0.92f, 0.6f }, { 0.1f, 0.1f, 0.3f }, 1.2f); }
}

// line with round ends
static void frStrich(float ax, float ay, float bx, float by, float r, SbF f) {
  const float R = r + 1, ux = bx - ax, uy = by - ay, q = ux * ux + uy * uy, iq = q > 0.01f ? 1 / q : 0, aussen = (r + 0.5f) * (r + 0.5f), innen = r > 0.5f ? (r - 0.5f) * (r - 0.5f) : 0;
  int x = (int)floorf(min(ax, bx) - R), y = (int)floorf(min(ay, by) - R), b = (int)(max(ax, bx) + R) + 2 - x, h = (int)(max(ay, by) + R) + 2 - y;
  if (!sbKlipp(x, y, b, h)) return;
  uint16_t *p = tft.getBuffer();
  const uint16_t c = sb565(f);
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + b; i++) {
      const float t = sbG(((i - ax) * ux + (j - ay) * uy) * iq), dx = i - ax - ux * t, dy = j - ay - uy * t, d = dx * dx + dy * dy;
      if (d >= aussen) continue;
      uint16_t &z = p[j * LCD_B + i];
      z = d <= innen ? c : sbMisch565(z, c, (int)((r + 0.5f - sqrtf(d)) * 32));
    }
  sbMerke(x, y, b, h);
}
static void frReifen(float cx, float cy, float R, float dreh, SbF farbe) {
  int x = (int)floorf(cx - R - 2), y = (int)floorf(cy - R - 2), b = (int)(2 * R) + 5, h = b;
  if (!sbKlipp(x, y, b, h)) return;
  uint16_t *p = tft.getBuffer();
  const uint16_t rot = sb565(farbe);
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + b; i++) {
      const float dx = i - cx, dy = j - cy, d = sqrtf(dx * dx + dy * dy) - R;
      if (d > 1.6f || d < -5) continue;
      const float reif = sbG(2.4f - fabsf(d + 0.6f)), felge = sbG(1.3f - fabsf(d + 3.1f));
      uint16_t &z = p[j * LCD_B + i];
      if (felge > 0) z = sbMisch565(z, rot, (int)(felge * 32));
      if (reif > 0) z = sbMisch565(z, rgb565(24, 24, 30), (int)(reif * 32));
    }
  sbMerke(x, y, b, h);
  for (int i = 0; i < 3; i++) { const float a = dreh + i * 1.0472f, c = cosf(a) * (R - 2.5f), s = sinf(a) * (R - 2.5f); frStrich(cx - c, cy - s, cx + c, cy + s, 0.35f, { 0.5f, 0.52f, 0.58f }); }
}

// light cone from (x, y) towards (rx, ry), length l
static void frKegel(float x, float y, float rx, float ry, float l) {
  const float ax = x + rx * l, ay = y + ry * l, w = l * 0.3f + 2;
  int kx = (int)min(x, ax - w), ky = (int)min(y, ay - w), kb = (int)max(x, ax + w) - kx + 2, kh = (int)max(y, ay + w) - ky + 2;
  if (!sbKlipp(kx, ky, kb, kh)) return;
  uint16_t *p = tft.getBuffer();
  for (int j = ky; j < ky + kh; j++)
    for (int i = kx; i < kx + kb; i++) {
      const float u = (i - x) * rx + (j - y) * ry;
      if (u <= 0 || u >= l) continue;
      const float q = fabsf((j - y) * rx - (i - x) * ry) / (u * 0.3f + 2);
      if (q >= 1) continue;
      const float k = (1 - u / l) * (1 - q * q) * 0.6f, d = SB_RASTER[j & 3][i & 3] / 8.0f;
      uint16_t &z = p[sbReihe(j) * LCD_B + i];
      z = sbPlus565(z, (int)(k * 31 + d), (int)(k * 0.92f * 63 + d), (int)(k * 0.6f * 31 + d));
    }
  sbMerke(kx, ky, kb, kh);
}

// bike with rider; x, y = ground point between the wheels, w = tilt
static void frRadMalen(float x, float y, float w, float duck, float tritt, float rollt, bool helm, bool gestuerzt = false) {
  // pivot: wheels on the ground, center during a flip
  const float c = cosf(w), s = sinf(w), gross = sbG((fabsf(w) - 0.5f) / 0.5f) * sbG((5.78f - fabsf(w)) / 0.5f), my = frRad.loop > 0 ? 0 : 20 * gross;
  auto px = [&](float a, float b) { return x + (a * c - (b - my) * s) * FR_GROSS; };
  auto py = [&](float a, float b) { return y - (my + a * s + (b - my) * c) * FR_GROSS; };
  auto st = [&](float a, float b, float d, float e, float r, SbF f) { frStrich(px(a, b), py(a, b), px(d, e), py(d, e), r * FR_GROSS, f); };
  auto punkt = [&](float a, float b, float r, SbF f) { st(a, b, a, b, r, f); };
  const SbF rahmen = sbHex(0x1C1C22), orange = sbHex(0xFF7A10), haut = sbHex(0xFFC898), hose = sbHex(0x2A4AA0), jacke = sbHex(0x8A2BE8), dunkel = { 0.08f, 0.08f, 0.14f };
  const float kx = 0, ky = 9, sx = -5 - 3 * duck, sy = 21 - 2 * duck;                                 // pedals, saddle
  const float hx = sx - 1 * duck, hy = sy + 2, tx = hx + 7 + 7 * duck, ty = hy + 13 - 8 * duck;       // hip, shoulder
  const float ox = tx + 3 + 2 * duck, oy = ty + 7 - 4 * duck, lx = 11, ly = 23;                       // head, handlebar
  auto bein = [&](float a, SbF f) {                           // knee from two bones of equal length
    const float fx = kx + cosf(a) * 4, fy = ky + sinf(a) * 4, dx = fx - hx, dy = fy - hy, d = sqrtf(dx * dx + dy * dy), l = 9.2f, k = sqrtf(max(0.0f, l * l - d * d / 4)) / (d + 0.01f);
    const float nx = (hx + fx) / 2 - dy * k, ny = (hy + fy) / 2 + dx * k;
    st(hx, hy, nx, ny, 2.1f, f); st(nx, ny, fx, fy, 1.8f, f); st(fx - 1, fy - 0.5f, fx + 3, fy - 0.5f, 1.3f, dunkel);
  };
  const bool licht = frWelt == 3;                             // city at night: headlight and tail light
  if (licht && !gestuerzt) {
    const float rx = c * 0.985f - s * -0.17f, ry = -(s * 0.985f + c * -0.17f);
    frKegel(px(14, 20), py(14, 20), rx, ry, 105);
  }
  if (helm) sbGlut(px(ox, oy + 2), py(ox, oy + 2), 17, sbHex(0x30E8FF), 0.6f);
  bein(-tritt + 3.1416f, hose * 0.6f);
  for (int s = -1; s <= 1; s += 2) frReifen(px(13 * s, 8), py(13 * s, 8), 8 * FR_GROSS, rollt, orange);
  // black frame with orange edge, visible at night
  static const float ROHR[5][5] = { { -13, 8, 0, 9, 1.0f }, { -13, 8, -4, 18, 1.0f }, { 0, 9, -4.6f, 20, 1.3f }, { -4, 18, 9, 19, 1.4f }, { 0, 9, 9.5f, 17, 1.6f } };
  for (auto &q : ROHR) st(q[0], q[1], q[2], q[3], q[4] + 0.35f, orange * 0.8f);
  for (auto &q : ROHR) st(q[0], q[1], q[2], q[3], q[4] + 0.1f, rahmen);
  st(1.5f, 10.3f, 8, 15.8f, 0.5f, orange);
  st(13, 8, 8.8f, 21, 1.3f, orange); st(8.8f, 21, lx, ly, 1.1f, dunkel); st(lx - 1, ly, lx + 3, ly + 0.5f, 1.2f, dunkel);
  st(-8.5f, 20.6f, -2, 20.8f, 1.4f, dunkel);
  if (licht) {
    st(9.5f, 19.8f, 12.5f, 19.8f, 1.7f, dunkel); punkt(13.4f, 19.8f, 1.6f, { 1, 1, 0.85f });
    sbGlut(px(13.6f, 19.8f), py(13.6f, 19.8f), 9, { 1, 0.95f, 0.7f }, 0.9f);
    punkt(-10.5f, 17.8f, 1.6f, { 1, 0.1f, 0.08f });
    sbGlut(px(-10.8f, 17.8f), py(-10.8f, 17.8f), 11, { 1, 0.08f, 0.05f }, 1);
  }
  punkt(kx, ky, 2.3f, { 0.8f, 0.82f, 0.88f });
  bein(-tritt, hose);
  st(hx, hy + 1, tx, ty, 3.6f, jacke);
  const float ex = (tx + lx) / 2 - 1 + 1 * duck, ey = (ty + ly) / 2 - 3 + 1 * duck;
  st(tx, ty - 1, ex, ey, 1.9f, jacke * 0.8f); st(ex, ey, lx + 0.5f, ly + 0.5f, 1.6f, jacke * 0.9f); punkt(lx + 1, ly + 1, 1.5f, haut);
  static const SbF GLITZER[4] = { { 1, 1, 1 }, { 1, 0.75f, 1 }, { 0.6f, 0.95f, 1 }, { 1, 0.95f, 0.6f } };       // glitter
  for (int i = 0; i < 14; i++) {
    const bool arm = i > 9;
    const float l = arm ? (i - 9.5f) / 4 : (i % 5 + 0.5f) / 5, q = arm ? 0 : i < 5 ? -1.7f : 1.5f, hell = sinf(frUhr * (5 + i % 4) + i * 2.4f);
    const float ax = arm ? tx : hx, ay = arm ? ty - 1 : hy + 1, bx = arm ? ex : tx, by = arm ? ey : ty, a = ax + (bx - ax) * l + q, b = ay + (by - ay) * l - q * 0.4f;
    if (hell < -0.1f) continue;
    punkt(a, b, 0.35f + 0.3f * hell, GLITZER[i & 3]);
    if (hell > 0.93f) { st(a - 2.4f, b, a + 2.4f, b, 0.2f, SB_WEISS); st(a, b - 2.4f, a, b + 2.4f, 0.2f, SB_WEISS); }
  }
  punkt(ox, oy, 4.6f, haut);
  const SbF hf = helm ? sbHex(0x30E8FF) : sbHex(0xDCFF00);                                             // neon yellow helmet, turquoise with the extra
  st(ox - 3.2f, oy + 2.4f, ox + 2.6f, oy + 2.8f, 3.2f, hf); st(ox + 3, oy + 1.6f, ox + 6.4f, oy + 1.4f, 0.8f, hf * 0.7f);
  st(ox - 2.6f, oy + 2.2f, ox + 2.4f, oy + 2.6f, 0.6f, dunkel); st(ox - 2, oy + 4.6f, ox + 0.6f, oy + 4.9f, 0.5f, SB_WEISS);
  punkt(ox + 2.6f, oy - 0.6f, 0.9f, dunkel);
  if (gestuerzt) for (int i = 0; i < 3; i++) { const float a = frUhr * 7 + i * 2.09f; sbGlut(px(ox, oy + 9) + cosf(a) * 9, py(ox, oy + 9) + sinf(a) * 3, 3.6f, { 1, 0.9f, 0.3f }, 1); }
}

// ---- Picture
static int frFernAb, frNahAb, frGrundAb;
static void frGrundbild() {                                   // far, near and ground, row by row into the buffer
  auto ab = [](float v) { const int k = (int)v % FR_W; return k < 0 ? k + FR_W : k; };
  frFernAb = ab(frKamera * 0.08f); frNahAb = ab(frKamera * 0.42f); frGrundAb = ab(frKamera);
  beideKerne([](bool oben) {
    uint16_t z[LCD_B], *p = tft.getBuffer();
    auto hole = [&](const uint16_t *q, int a) { const int n = min(LCD_B, FR_W - a); memcpy(z, q + a, n * 2); if (n < LCD_B) memcpy(z + n, q, (LCD_B - n) * 2); };
    const int m = 166;
    for (int y = oben ? FR_OBEN : m; y < (oben ? m : LCD_H); y++) {
      if (y >= FR_BODEN) hole(frGrund + (y - FR_BODEN) * FR_W, frGrundAb);
      else {
        hole(frFern + (y - FR_OBEN) * FR_W, frFernAb);
        if (y >= FR_NAH_Y) {
          const uint16_t *q = frNah + (y - FR_NAH_Y) * FR_W;
          int k = frNahAb;
          for (int x = 0; x < LCD_B; x++) { if (q[k] != FR_KLAR) z[x] = q[k]; if (++k == FR_W) k = 0; }
        }
      }
      memcpy(p + y * LCD_B, z, sizeof(z));
    }
  });
  tft.neu(0, FR_OBEN, LCD_B, LCD_H - FR_OBEN);
}
static void frSaeulen(const FrDing &d, int sx) {              // waves and ditch, column by column
  uint16_t *p = tft.getBuffer();
  const FrWelt &w = FR_WELT[frWelt];
  const uint16_t kante = sb565(w.kante), erde[3] = { sb565(w.erde * 0.95f), sb565(w.erde * 0.82f), sb565(w.erde * 0.7f) };
  const uint16_t tief = frWelt == 2 ? rgb565(255, 90, 10) : rgb565(20, 110, 200), hell = frWelt == 2 ? rgb565(255, 210, 80) : rgb565(150, 230, 255), wand = sb565(w.erde * 0.35f), wand2 = sb565(w.erde * 0.5f);
  for (int x = max(0, sx); x < min(LCD_B, sx + (int)d.l); x++) {
    if (d.art == FD_HUEGEL) {
      const int o = FR_BODEN - (int)(frHoehe(d, x - sx + d.x) + 0.5f);
      for (int y = o; y < FR_BODEN + 3; y++) p[y * LCD_B + x] = y < o + 3 ? kante : erde[min(2, (y - o) / 6)];
    } else {
      const int o = FR_BODEN + 16 + (int)(2 * sinf((x - sx) * 0.22f + frUhr * 5));
      const bool rand = x - sx < 3 || x > sx + d.l - 4;
      for (int y = FR_BODEN; y < LCD_H; y++) p[y * LCD_B + x] = rand ? wand2 : y < o ? wand : y < o + 2 ? hell : tief;
    }
  }
}
static void frRampeMalen(const FrDing &d, int sx) {
  uint16_t *p = tft.getBuffer();
  const int l = (int)d.l, h = (int)d.h;
  for (int j = 0; j < h; j++)
    for (int i = max(0, -sx); i < min(l, LCD_B - sx); i++) {
      const int k = j * frRampe.h / h * frRampe.b + i * frRampe.b / l, a = frRampe.a[k];
      uint16_t &z = p[(FR_BODEN - h + j) * LCD_B + sx + i];
      if (a) z = sbMisch565(z, frRampe.px[k], a);
    }
}
static void frDingeMalen(uint32_t jetzt) {
  if (!frRampe.px) return;
  for (int g = 0; g < 3; g++)                                 // ground, obstacles, small things
    for (auto &d : frDing) {
      if (d.art == FD_LEER || d.weg) continue;
      const int sx = (int)floorf(d.x - frKamera), B = FR_BODEN;
      if (sx > LCD_B + 20 || sx + d.l < -90) continue;
      const int stufe = d.art == FD_HUEGEL || d.art == FD_LOCH ? 0 : d.art >= FD_MUENZE && d.art != FD_BOGEN ? 2 : 1;
      if (stufe != g) continue;
      switch (d.art) {
        case FD_HUEGEL: case FD_LOCH: frSaeulen(d, sx); break;
        case FD_RAMPE: frRampeMalen(d, sx); break;
        case FD_KISTE: for (int y = 0; y < (int)d.h; y += 20) for (int x = 0; x < (int)d.l; x += 20) sbBild(frKiste, sx + (x + 20 > (int)d.l ? max(0, (int)d.l - 20) : x), B - 20 - y);
          if (frEtappe <= FR_RAND_BIS) {                      // first round: bright edge, later camouflaged
            const float l = sx, r = sx + d.l - 1, o = B - d.h, u = B - 1;
            for (int k = 0; k < 2; k++) {
              const float dick = k ? 0.9f : 2.0f;
              const SbF f = k ? sbHex(0xFFF4B0) : SbF{ 0.1f, 0.06f, 0.04f };
              frStrich(l, u, l, o, dick, f); frStrich(l, o, r, o, dick, f); frStrich(r, o, r, u, dick, f);
            }
          }
          break;
        case FD_WAGEN: sbBild(frWagen, sx, B - 30); break;
        case FD_STANGE: {
          for (int x = 6; x < (int)d.l; x += (int)((d.l - 12) / 3)) frStrich(sx + x, B - d.h + 2, sx + x, B, 1.4f, sbHex(0x8890A4));
          frStrich(sx, B - d.h + 1.5f, sx + d.l, B - d.h + 1.5f, 2.2f, sbHex(0x5A6078)); frStrich(sx, B - d.h + 1, sx + d.l, B - d.h + 1, 1.0f, sbHex(0xF0F6FF));
          break; }
        case FD_SCHILD: sbBild(frSchild, sx - 4, B - 93); break;
        case FD_VOGEL: sbBild(frVogel[jetzt / 130 % 2], sx - 4, B - 53 + (int)(1.5f * sinf(jetzt / 200.0f))); break;
        case FD_FEDER: sbBild(frFederB, sx, B - 10); break;
        case FD_LOOP: sbBild(frLoop, sx - 1, B - (int)(2 * FR_LOOP_R) - 5); break;
        case FD_BOGEN: sbBild(frBogen, sx, B - 124); break;
        case FD_MUENZE: sbBild(frMuenze[(jetzt / 110 + (int)d.x / 9) % 4], sx - 6, B - (int)d.h - 6); break;
        case FD_HERZ: sbGlut(sx, B - d.h, 17, { 1, 0.2f, 0.35f }, 0.6f); sbBild(frHerz, sx - 6, B - (int)d.h - 6 + (int)(2 * sinf(jetzt / 160.0f))); break;
        case FD_MAGNET: sbBild(frMagnet, sx - 12, B - (int)d.h - 12 + (int)(2 * sinf(jetzt / 160.0f))); break;
        case FD_HELM: sbBild(frHelmB, sx - 12, B - (int)d.h - 12 + (int)(2 * sinf(jetzt / 160.0f))); break;
      }
    }
}

static void frHudMalen() {                                    // into sbSchicht: hearts, score, turbo, progress
  for (int y = 0; y < FR_OBEN; y++) { const SbF c = frHimmel(frWelt, y); for (int x = 0; x < LCD_B; x++) sbSchicht[y * LCD_B + x] = frPack(c, x, y); }
  if (frPhase != FR_TAFEL) {
    for (int i = 0; i < frHerzen; i++) sbBildFest(frHerz, 38 + i * 14, 9);
    char z[12];
    snprintf(z, sizeof(z), "%u", (unsigned)frPunkte);
    auto text = [](const char *t, int x) { for (; *t; t++) { const SbSprite &s = frZahl[*t == 'x' ? 10 : *t - '0']; sbBildFest(s, x, 15 - s.h / 2); x += s.b - 9; } };
    int b = 9;
    for (char *c = z; *c; c++) b += frZahl[*c - '0'].b - 9;
    text(z, 128 - b / 2);
    if (frFach > 1) { snprintf(z, sizeof(z), "x%u", frFach); text(z, 174); }
    const FrWelt &w = FR_WELT[frWelt];
    const float voll = frRad.turbo > 0 ? frRad.turbo / FR_TURBO_S : frEnergie, weg = sbG((frRad.x - frStartX) / max(1.0f, frZielX - frStartX));
    const bool an = frRad.turbo > 0 || frEnergie >= 1;
    for (int y = 28; y < 52; y++)
      for (int x = 24; x < 216; x++) {
        uint16_t &p = sbSchicht[y * LCD_B + x];
        const float t = Pinsel::kasten(x, y, 119.5f, 34, 184, 9, 4.5f), g = Pinsel::kasten(x, y, 119.5f, 46, 184, 3, 1.5f);
        if (t < 0.5f) p = sbMisch565(p, x < 29 + 181 * voll && t < -1 ? sb565(sbMix(an ? sbHex(0xFF5A14) : sbHex(0x20A0FF), an ? sbHex(0xFFE050) : sbHex(0x60F0FF), 1 - fabsf(y - 33) / 5.0f)) : rgb565(12, 14, 34), (int)(sbG(0.5f - t) * (t < -1 && x < 29 + 181 * voll ? 32 : 22)));
        if (g < 0.5f) p = sbMisch565(p, x < 28 + 184 * weg ? sb565(w.akzent) : rgb565(12, 14, 34), (int)(sbG(0.5f - g) * (x < 28 + 184 * weg ? 32 : 18)));
        const float dx = x - 28 - 184 * weg, dy = y - 46;
        if (dx * dx + dy * dy < 14) p = 0xFFFF;
      }
  }
  sbHolen(0, 0, LCD_B, FR_OBEN);
  frHud = false;
}

static void frBildMalen(uint32_t jetzt) {
  for (int i = 0; i < sbAltN; i++) if (sbAlt[i].y < FR_OBEN) sbHolen(sbAlt[i].x, sbAlt[i].y, sbAlt[i].b, min((int)sbAlt[i].h, FR_OBEN - sbAlt[i].y));
  sbAltN = 0;
  sbDreh = 0;
  sbKlippY = LCD_H;
  if (frHud) frHudMalen();
  frGrundbild();
  frDingeMalen(jetzt);
  const FrRad &r = frRad;
  const float x = r.x - frKamera, y = FR_BODEN - r.y;
  const bool sturz = frPhase == FR_STURZ;
  if (r.y > -5 && r.loop <= 0) { const float b = max(0.0f, frBodenBei(r, r.x)); sbSchatten(x, FR_BODEN - b + 2, 25 - 0.06f * r.y, 3, 0.45f - 0.003f * min(r.y, 90.0f)); }
  if (r.turbo > 0) {
    for (int i = 0; i < 5; i++) sbGlut(x - 22 - i * 8 - sbZuf(0, 4), y - 12 - sbZuf(0, 6), 10 - i * 1.4f, i < 2 ? SbF{ 1, 0.8f, 0.3f } : SbF{ 1, 0.35f, 0.08f }, 0.8f - i * 0.12f);
    for (int i = 0; i < 4; i++) { const float s = sbZuf(0, 200), h = sbZuf(70, 215); frStrich(s, h, s + 34, h, 0.6f, SB_WEISS); }
  }
  if (frUhr < frMagnetBis) sbGlut(x + 2, y - 30, 42 + 3 * sinf(jetzt / 90.0f), sbHex(0xB070FF), 0.35f);
  if (sturz || r.schutz <= 0 || jetzt / 90 % 2) frRadMalen(x, y, r.w, r.duck, frTritt, frRollt, r.helm, sturz);
  sbFunkenMalen();
  sbPunkteMalen(jetzt);
  sbAnsageMalen(jetzt);
}

// ---- Rules
static void frPhaseSetzen(uint8_t p) {
  frPhase = p;
  frSeit = millis();
  const uint8_t licht = p == FR_TAFEL || p == FR_ENDE ? 12 : p == FR_ZIEL ? 17 : 2;
  if (rennPhase != licht) { rennPhase = licht; rennSeit = frSeit; }
  frHud = true;
}
static void frDazu(float n, bool zeigen, float hoch = 40) {
  n *= frFach;
  frPunkte = min((uint32_t)9999990, frPunkte + (uint32_t)n);
  if (zeigen) sbPunkteZeigen(frRad.x - frKamera + 10, FR_BODEN - frRad.y - hoch, (uint32_t)n);
  frHud = true;
}
static void frTrick(const char *name, float n, float energie) {
  if (frUhr < frFachBis) frFach = min(frFach + 1, 5); else frFach = 1;
  frFachBis = frUhr + 7;
  frDazu(n, true, 52);
  if (frRad.turbo <= 0) { const bool vor = frEnergie >= 1; frEnergie = min(1.0f, frEnergie + energie); if (!vor && frEnergie >= 1) klang(KL_RETTUNG, 200); }
  if (name) sbAnsage(name, 92, 800, SB_WEISS, FR_WELT[frWelt].akzent, FR_WELT[frWelt].akzent * 0.5f, 17);
}
static void frStuerzen(bool grube) {
  frHerzen--;
  frFach = 1; frFachBis = 0;
  rennBummSeit = millis() | 1;
  klang(KL_SCHLAG); klang(KL_VERLOREN, 200);
  sbFunken(frRad.x - frKamera + 8, FR_BODEN - max(0.0f, frRad.y) - 14, 16, 170, grube ? sbHex(0x80D8FF) : sbHex(0xFFC040), 0.8f, 3.2f);
  frWackel = 0.35f;
  frRad.vy = grube ? -60 : 150;
  frRad.drehung = 0; frRad.loop = 0; frRad.boden = false; frRad.turbo = 0;
  frPhaseSetzen(FR_STURZ);
}
static void frAufstehen() {                                   // continue at a free spot, invulnerable for a moment
  FrRad &r = frRad;
  for (int n = 0; n < 40; n++) {
    bool frei = true;
    for (auto &d : frDing) if (!d.weg && (d.art == FD_LOCH || d.art == FD_LOOP || d.art == FD_RAMPE || d.art == FD_WAGEN || d.art == FD_KISTE) && r.x + 16 > d.x && r.x - 16 < d.x + d.l) { r.x = d.x + d.l + 17; frei = false; }
    if (frei) break;
  }
  r.y = r.vy = r.w = r.drehung = r.duck = r.puffer = r.loop = r.luft = 0;
  r.boden = true; r.halt = r.stange = false; r.salti = 0;
  r.v = frTempo() * 0.6f;
  r.schutz = 2.0f;
  frPhaseSetzen(FR_FAHRT);
}
static void frEtappeAnfangen() {
  frWeltBauen((frEtappe - 1) % 4);
  for (auto &d : frDing) d.art = FD_LEER;
  for (auto &k : sbFunke) k.rest = 0;
  FrRad &r = frRad;
  const bool helm = r.helm;
  r = FrRad();
  r.helm = helm;
  r.boden = true;
  frStartX = 0; r.x = 0;
  frZielX = 4200 + 450.0f * min((int)frEtappe - 1, 8);        // about 35 s
  r.v = frTempo() * 0.5f;
  frAb = 330;
  frLetzter = 255;
  frSetz(FD_BOGEN, frZielX, 72, 0);
  frPlan();
  frKamera = r.x - FR_ICH;
  frFach = 1;
  sbRingFarbe(FR_WELT[frWelt].ring);
  frPhaseSetzen(FR_FAHRT);
  char z[14];
  snprintf(z, sizeof(z), "STAGE %u", frEtappe);
  sbAnsage(z, 104, 1500, SB_WEISS, FR_WELT[frWelt].akzent, FR_WELT[frWelt].akzent * 0.5f, 22);
}

static void frTurbo() {
  if (frPhase != FR_FAHRT) return;
  if (frEnergie >= 1 && frRad.turbo <= 0 && frRad.loop <= 0) {
    frEnergie = 0; frRad.turbo = FR_TURBO_S; frHud = true;
    klang(KL_ABSCHUSS);
    sbAnsage("TURBO!", 92, 800, { 1, 1, 0.7f }, { 1, 0.45f, 0.1f }, { 0.8f, 0.2f, 0 }, 20);
  } else { klang(KL_SPUR, 220, 512); klang(KL_SPUR, 160, 480); }     // bell
}

static void frMelden(int m, int traf) {                       // sound, sparks and points for what frFahren and frStossen report
  const float x = frRad.x - frKamera, y = FR_BODEN - frRad.y;
  if (m & FM_SPRUNG) klang(KL_SCHLEUDER, 110, 330);
  if (m & FM_RAMPE) klang(KL_SCHLEUDER, 190, 256);
  if (m & FM_FEDER) { klang(KL_AUSWURF, 255, 330); sbFunken(x, y, 8, 130, sbHex(0x4AE0FF)); }
  if (m & FM_LOOP) klang(KL_FISCH, 220, 256);
  if (m & FM_LOOP_AUS) { klang(KL_REIHE); frTrick("LOOP!", 150, 0.35f); }
  if (m & FM_SALTO) { klang(KL_REIHE, 230, 256 + 40 * frRad.salti); frTrick(frRad.salti > 1 ? "DOUBLE FLIP!" : "BACKFLIP!", 100.0f * frRad.salti, 0.34f); sbFunken(x, y - 20, 10, 140, FR_WELT[frWelt].akzent); }
  if (m & FM_STANGE) { klang(KL_HART, 200); frTrick("GRIND!", 50, 0.22f); }
  else if (m & FM_LAND) { klang(KL_SCHLAEGER, 120, 190); sbFunken(x, y, 4, 70, FR_WELT[frWelt].erde + SbF{ 0.25f, 0.25f, 0.25f }, 0.3f, 2.4f); }
  if (m & FM_KRACH) {
    FrDing &d = frDing[traf];
    d.weg = true;
    klang(KL_BOMBE, 210, 340);
    sbFunken(d.x - frKamera + min(d.l / 2, 30.0f), FR_BODEN - (d.art == FD_VOGEL ? 42 : 16), 18, 230, d.art == FD_VOGEL ? sbHex(0xFF6060) : sbHex(0xE0A050), 0.7f, 3.6f);
    frDazu(20, true);
    if (m & FM_HELM) { klang(KL_RETTUNG); frHud = true; }
  }
}
static void frEinsammeln(float dt) {
  const float mx = frRad.x, my = frRad.y + (22 - 5 * frRad.duck) * FR_GROSS;
  const bool magnet = frUhr < frMagnetBis;
  for (auto &d : frDing) {
    if (d.art < FD_MUENZE || d.art > FD_HELM) continue;
    const float dx = mx - d.x, dy = my - d.h, q = dx * dx + dy * dy;
    if (magnet && d.art == FD_MUENZE && q < 95 * 95) { const float k = 330 * dt / (sqrtf(q) + 1); d.x += dx * k + frRad.v * dt * (dx > 0); d.h += dy * k; }
    if (fabsf(dx) > 24 || fabsf(dy) > 33) continue;
    const uint8_t a = d.art;
    d.art = FD_LEER;
    const float x = d.x - frKamera, y = FR_BODEN - d.h;
    if (a == FD_MUENZE) {
      static const uint16_t L[8] = { 256, 287, 322, 341, 384, 431, 483, 512 };
      frLeiter = frUhr < frMuenzBis ? min(frLeiter + 1, 7) : 0;
      frMuenzBis = frUhr + 0.8f;
      klang(KL_STEIN, 150, L[frLeiter]);
      frMuenzen++;
      frDazu(10, false);
      if (frRad.turbo <= 0) { const bool vor = frEnergie >= 1; frEnergie = min(1.0f, frEnergie + 0.02f); if (!vor && frEnergie >= 1) klang(KL_RETTUNG, 200); }
      sbFunken(x, y, 3, 70, { 1, 0.85f, 0.3f }, 0.3f, 2);
      continue;
    }
    klang(KL_FANG);
    frHud = true;
    const SbF f = a == FD_HERZ ? sbHex(0xFF4060) : a == FD_MAGNET ? sbHex(0xB070FF) : sbHex(0x40F0A0);
    sbFunken(x, y, 12, 140, f);
    if (a == FD_HERZ) { if (frHerzen < 3) frHerzen++; else frDazu(100, true); }
    if (a == FD_MAGNET) frMagnetBis = frUhr + 10;
    if (a == FD_HELM) frRad.helm = true;
    sbAnsage(a == FD_HERZ ? "HEART!" : a == FD_MAGNET ? "MAGNET!" : "HELMET!", 92, 800, SB_WEISS, f, f * 0.5f, 17);
  }
}

// ---- Panel and flow
// BMX shares the panel (bmx.h)
static void     bmxStarten();
static void     bmxSichtWechseln();
static uint32_t bmxRekord();
static bool     bmxEgo();

static void frTafel() {
  tft.lupeAus();
  frWeltBauen(0);
  frEtappe = 1; frPunkte = 0; frHerzen = 3; frUhr = 0; frEnergie = 0; frMagnetBis = 0; frWackel = 0;
  for (auto &d : frDing) d.art = FD_LEER;
  for (auto &k : sbFunke) k.rest = 0;
  for (auto &k : sbPunkte) k.seit = 0;
  sbAnsageSeit = 0;
  frRad = FrRad();
  frRad.boden = true;
  frKamera = -34;
  frZielX = frStartX = 0;
  frTritt = 0.5f;
  frSetz(FD_RAMPE, 88, 54, 26); frSetz(FD_KISTE, 166, 20, 20);
  frPhaseSetzen(FR_TAFEL);
  sbAltN = 0;
  frBildMalen(0);
  sbAltN = 0;
  const SbF f = FR_WELT[0].akzent;
  for (int i = 0; i < 2; i++) {                               // left the course, right BMX, each with its best score
    const int x = i ? 176 : 64;
    const uint32_t r = i ? bmxRekord() : frRekord;
    startKnopf(x, 128, i);
    sbGlas(x - 52, 186, 104, r ? 46 : 28, 13, f, 0.68f);
    sbText(i ? "BMX" : "BIKE", x, 200, 9, { 1, 1, 1 }, { 0.7f, 0.9f, 1 }, { 0.1f, 0.3f, 0.6f });
    if (r) sbRekordText(r, x, 219, 6.5f);
  }
  sbGlas(124, 240, 104, 26, 12, f, 0.68f);                    // white changes it
  sbKnopf(140, 253, 6, { 0.9f, 0.9f, 0.95f });
  sbText(bmxEgo() ? "RIDER" : "SIDE", 186, 253, 8, { 1, 1, 1 }, { 0.7f, 0.9f, 1 }, { 0.1f, 0.3f, 0.6f });
  sbAltN = 0;
  frBildSeit = millis();
}

static void zeigeFahrrad() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  const bool wecken = anzeige == ANZ_AUS;
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  frRekord = nvs.isKey("radbest") ? nvs.getUInt("radbest", 0) : 0;
  if (!frWeltBauen(0)) { blitz(BLITZ_FEHLER); zeigePlayer(); return; }
  frFigurenBauen();
  anzeige = ANZ_FAHRRAD;
  aktivSeit = millis();
  rennPolizei = 0; rennSchild = false; rennBummSeit = 0;
  sbSpielStart();
  frTafel();
  if (wecken) blkBlende(BLK_HELL);
}

static uint8_t frNeu = 0;                                     // 1 = just pressed, until the next frame
static void frStarten() {
  frEtappe = 1; frPunkte = 0; frHerzen = 3; frMuenzen = 0; frMeter = 0;
  frUhr = frRest = frEnergie = frFachBis = frMagnetBis = frMuenzBis = frReibt = 0;
  frRad = FrRad();
  frNeuRekord = false;
  frNeu = 0;
  frFingerL = frFingerR = false;
  sbMessNeu();
  klang(KL_START);
  frEtappeAnfangen();
  frBildSeit = millis();
}
static void fahrradTaste(uint8_t neu) {
  if (frPhase == FR_TAFEL) {
    if (neu & T_GRUEN) frStarten(); else if (neu & T_ROT) bmxStarten(); else if (neu & T_WEISS) { bmxSichtWechseln(); frTafel(); }
    return;
  }
  if (frPhase == FR_ENDE) { if (millis() - frSeit > 700) frStarten(); return; }
  if (neu & T_GRUEN) frNeu = 1;
  if (neu & T_WEISS) frTurbo();
}
static void fahrradGeste(uint8_t art, int x, int y) {
  if (frPhase == FR_TAFEL) {
    if (art != G_TIPP || y >= 236) { if (art != G_KEINE) { bmxSichtWechseln(); frTafel(); } }
    else if (x < MITTE_X) frStarten(); else bmxStarten();
    return;
  }
  if (frPhase == FR_ENDE && millis() - frSeit > 700) frStarten();
}

static void frVorbei(uint32_t jetzt) {
  logbuch.printf("Bike: %u points, stage %u, %u meters\n", (unsigned)frPunkte, frEtappe, (unsigned)(frMeter / 20));
  frNeuRekord = frPunkte > frRekord;
  if (frNeuRekord) { frRekord = frPunkte; nvs.putUInt("radbest", frRekord); }
  frPhaseSetzen(FR_ENDE);
  rennSchild = false;
  aktivSeit = jetzt;
  sbAnsageSeit = 0;
  frBildMalen(jetzt);
  sbAltN = 0;
  sbEndeTafel(frPunkte, frRekord, frNeuRekord, FR_WELT[frWelt].akzent);
  klang(frNeuRekord ? KL_REKORD : KL_ENDE);
}

static void fahrradUpdate() {
  const uint32_t jetzt = millis();
  if (anzeige != ANZ_FAHRRAD || jetzt - frBildSeit < FR_BILD_MS) return;
  const float dt = min(0.05f, (jetzt - frBildSeit) / 1000.0f);
  frBildSeit = jetzt;
  if (frPhase == FR_TAFEL || frPhase == FR_ENDE) return;
  const uint32_t t0 = micros();
  FrRad &r = frRad;
  frUhr += dt;
  const float vorX = r.x, vorKamera = frKamera;

  uint8_t taste = (frNeu ? 1 : 0) | (tastenJetzt & T_GRUEN ? 2 : 0) | (tastenJetzt & T_ROT ? 4 : 0);
  if (tpUnten) {
    const bool links = tpX < MITTE_X;
    if (links && !frFingerL) taste |= 1;
    taste |= links ? 2 : 4;
    frFingerL = links; frFingerR = !links;
  } else frFingerL = frFingerR = false;
  frNeu = 0;
  if (frPhase == FR_ZIEL) taste = 0;

  if (frPhase == FR_STURZ) {
    r.vy -= FR_G * dt;
    r.y = max(-90.0f, r.y + r.vy * dt);
    if (r.y < 0 && r.vy < 0 && frBodenBei(r, r.x) >= 0) { r.y = 0; r.vy = 0; }
    r.x += 40 * dt * (r.y > 0);
    r.w += (1.45f - r.w) * min(1.0f, dt * 8);
    if (jetzt - frSeit > 1100) { if (frHerzen) frAufstehen(); else { frVorbei(jetzt); return; } }
  } else {
    for (frRest += dt; frRest >= 0.004f; frRest -= 0.004f) {
      int traf = 0, m = frFahren(r, taste, frPhase == FR_ZIEL ? 90 : frTempo(), 0.004f);
      taste &= ~1;
      if (!(m & (FM_STURZ | FM_GRUBE))) m |= frStossen(r, traf);
      if (m) frMelden(m, traf);
      if (m & (FM_STURZ | FM_GRUBE)) { frStuerzen(m & FM_GRUBE); break; }
    }
    if (taste & 1) frNeu = 1;                                 // frame too short for a step: keep the press
  }

  frRollt += (r.x - vorX) / (8 * FR_GROSS);
  if (r.boden && !r.stange && frPhase != FR_STURZ) frTritt += (r.x - vorX) * 0.055f;
  if (frPhase == FR_FAHRT) {
    const float weg = max(0.0f, r.x - vorX);
    if ((int)(frMeter / 20) != (int)((frMeter + weg) / 20)) { frPunkte += frFach; frHud = true; }      // one point per meter
    frMeter += weg;
    frEinsammeln(dt);
    if (r.stange && frUhr > frReibt) { frReibt = frUhr + 0.13f; klang(KL_HART, 70, 420); frDazu(5, false); sbFunken(r.x - frKamera - 10, FR_BODEN - r.y, 4, 110, { 1, 0.8f, 0.35f }, 0.35f, 2.2f); }
    if (frFach > 1 && frUhr > frFachBis) { frFach = 1; frHud = true; }
    if (r.turbo > 0) frHud = true;
    rennTempo = (uint8_t)constrain((r.v - 90) * 1.6f, 0.0f, 255.0f);
    rennSchild = frEnergie >= 1;                              // white blinks: turbo ready
    frPlan();
    if (r.x > frZielX + 36) {
      frDazu(200 + 100 * frHerzen, false);
      r.turbo = 0; r.schutz = 0;
      frPhaseSetzen(FR_ZIEL);
      rennSchild = false;
      sbAnsage("FINISH!", 104, 1800, { 1, 1, 0.8f }, { 0.4f, 1, 0.5f }, { 0.05f, 0.5f, 0.2f }, 22);
      klang(KL_LEVEL);
    }
  }
  if (frPhase == FR_ZIEL) {
    if (esp_random() % 5 == 0) sbFunken(sbZuf(30, 210), sbZuf(70, 170), 8, 150, BO_FARBE[1 + esp_random() % 7], 0.8f, 3.2f);
    if (r.boden) r.w = min(0.55f, (jetzt - frSeit) / 600.0f);                                        // wheelie
    if (jetzt - frSeit > 2100) { frEtappe++; frEtappeAnfangen(); frBildSeit = millis(); return; }
  }

  const float ziel = (r.loop > 0 ? r.loopX : r.x) - FR_ICH;
  frKamera += (ziel - frKamera) * min(1.0f, dt * 14) + (r.loop > 0 ? 0 : (r.x - vorX) * (1 - min(1.0f, dt * 14)));
  for (auto &k : sbFunke) k.x -= frKamera - vorKamera;
  for (auto &p : sbPunkte) p.x -= (frKamera - vorKamera) * 0.3f;
  sbFunkenWeiter(dt);
  frWackel = max(0.0f, frWackel - dt);
  const float echt = frKamera;
  if (frWackel > 0) frKamera += 4 * sinf(frWackel * 70) * frWackel / 0.35f;
  frBildMalen(jetzt);
  frKamera = echt;
  sbMessen("Bike", micros() - t0);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
