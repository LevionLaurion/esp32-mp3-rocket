// Rocket launch at power-on: countdown on the pad, ignition, up through the clouds and out into space
// rsBild(t) paints one frame, t = milliseconds since the start; rsAusBild(t) does the same for the shutdown. The times are those of the sound and of the lights
// (ANIM_..._MS, lichtWert, lichtStartSeit in main.cpp). Every frame is painted anew from the back to the front,
// in bands of rows into the second buffer: core 0 already paints the next frame while this core still sends the last one.
// The sky is a ramp of colours by the height above the ground: as the camera climbs, it turns black by itself.

#pragma once
#include "monster.h"                   // sprites painted from shapes
#include "zweikern.h"
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define RS_H      104                  // rocket from its tip to below the nozzle
#define RS_BODEN  250                  // top edge of the launch pad
#define RS_RAMPE  1300                 // colours of the sky: one per pixel of height

struct RsRauch { float x, y, r, vx, vy; bool an, vorn; };    // cloud of smoke: grows and fades; vorn = in front of the rocket
static RsRauch   rsRauch[48];
static SbSprite  rsRakete, rsTurm, rsMondB, rsZahl, rsStartB;
static uint16_t *rsLuft = nullptr;                            // sky per height, four columns of dither
static uint8_t   rsHuegel[LCD_B];                             // hills on the horizon
static uint32_t  rsVor = 0, rsSaat = 1, rsBilder = 0, rsBilderZahl = 0;
static float     rsSchuld = 0;                                // smoke still to come
static int       rsZahlDa = -1, rsAusZahlDa = -1;
static int       rsBis = LCD_H;                               // so many rows of the frame in the buffer differ from what the display shows
static bool      rsDa = false, rsGemeldet = false;

static int rsZ(int n) { rsSaat = rsSaat * 1103515245u + 12345u; return (int)((rsSaat >> 16) % (uint32_t)n); }

static SbFA rsMalRakete(float u, float v) {                   // 84 x 108 pixels, the tip at the top in the middle, lit from the left
  static const float FLUEGEL[6] = { 20, 62, 20, 94, 38, 102 };
  const float x = u * 84 - 42, y = v * 108 - 2, ax = fabsf(x), schatten = sbG((x + 7) / 27), dw = sqrtf(x * x + (y - 52) * (y - 52));
  if (dw < 8) return { (x + 3) * (x + 3) + (y - 49) * (y - 49) < 5 ? SB_WEISS : sbMix({ 0.3f, 0.78f, 1 }, { 0.05f, 0.3f, 0.72f }, sbG((y - 44) / 16)), 1 };   // window
  if (dw < 11) return { sbMix({ 0.75f, 0.77f, 0.84f }, { 0.4f, 0.42f, 0.5f }, schatten), 1 };
  if (ax < 3.5f && y > 86 && y < 103) return { { 0.55f, 0.06f, 0.1f }, 1 };                                         // fin in front
  if (y >= 28 && y < 96 && ax < 20.5f && (y > 34 || ax < 20.5f - (34 - y) * 0.4f)) {                                // body
    const float hell = 1 - 0.42f * schatten * schatten + (x > -14 && x < -11 ? 0.1f : 0);
    if (y >= 78 && y < 85) return { sbHex(0xE6262C) * hell, 1 };
    if (y >= 34 && y < 39) return { ((int)floorf((x + 21) / 5.25f) & 1 ? SbF{ 0.12f, 0.12f, 0.15f } : SbF{ 0.96f, 0.96f, 1 }) * hell, 1 };
    return { SbF{ 0.96f, 0.97f, 1 } * hell, 1 };
  }
  if (y >= 0 && y < 32 && ax < 20.5f * powf(y / 32, 0.62f)) return { sbMix(sbHex(0xF44040), sbHex(0x8A1420), schatten), 1 };        // tip
  if (ckVieleck(-x, y, FLUEGEL, 3)) return { sbHex(0xE6262C), 1 };
  if (ckVieleck(x, y, FLUEGEL, 3)) return { sbHex(0x96121C), 1 };
  if (y >= 94 && y < 104 && ax < 11 + (y - 94) * 0.4f) return { y > 101 && ax < 10 ? SbF{ 0.1f, 0.1f, 0.12f } : sbMix({ 0.62f, 0.64f, 0.72f }, { 0.3f, 0.31f, 0.38f }, schatten), 1 };   // nozzle
  return CK_NICHTS;
}
static SbFA rsMalTurm(float u, float v) {                     // 44 x 160: two rails, bars and crosses between them
  const float x = u * 44, y = v * 160, zelle = fmodf(y, 15) / 15;
  if ((x - 20.5f) * (x - 20.5f) + (y - 4) * (y - 4) < 9) return { { 1, 0.2f, 0.15f }, 1 };        // red lamp on top
  if (y < 8) return CK_NICHTS;
  if ((x >= 12 && x < 15) || (x >= 26 && x < 29)) return { { 0.62f, 0.63f, 0.7f }, 1 };
  if (x < 12 || x >= 29) return CK_NICHTS;
  if (zelle < 0.14f) return { { 0.58f, 0.59f, 0.66f }, 1 };
  if (fabsf(x - 12 - 17 * zelle) < 0.9f || fabsf(x - 29 + 17 * zelle) < 0.9f) return { { 0.34f, 0.34f, 0.42f }, 1 };
  return CK_NICHTS;
}
static SbFA rsMalMond(float u, float v) {
  const float a = u - 0.5f, b = v - 0.5f, d = sqrtf(a * a + b * b) * 2;
  if (d >= 1) return CK_NICHTS;
  const bool krater = ckEll(u, v, 0.34f, 0.36f, 0.12f, 0.11f) || ckEll(u, v, 0.62f, 0.58f, 0.16f, 0.14f) || ckEll(u, v, 0.42f, 0.72f, 0.08f, 0.07f) || ckEll(u, v, 0.68f, 0.3f, 0.07f, 0.06f);
  return { SbF{ 0.93f, 0.92f, 0.84f } * (krater ? 0.8f : 1.0f) * (1.05f - 0.55f * sbG((a + b) * 1.3f + 0.25f)), 1 };
}

static bool rsBauen() {                                       // once: sprites, the colours of the sky, hills
  if (rsDa) return true;
  if (!sbStart()) return false;
  if (!rsLuft) rsLuft = (uint16_t *)ps_malloc(RS_RAMPE * 4 * 2);
  if (!rsLuft) return false;
  static const float HOEHE[6] = { 0, 40, 110, 320, 700, 1000 };
  static const uint32_t FARBE[6] = { 0xF0A060, 0xB86A7C, 0x3C58A4, 0x0E1A48, 0x03050F, 0x010207 };      // glow on the horizon, blue above it, then the black of space
  for (int h = 0; h < RS_RAMPE; h++) {
    int k = 0;
    while (k < 4 && h >= HOEHE[k + 1]) k++;
    const SbF c = sbMix(sbHex(FARBE[k]), sbHex(FARBE[k + 1]), sbG((h - HOEHE[k]) / (HOEHE[k + 1] - HOEHE[k])));
    for (int x = 0; x < 4; x++) rsLuft[h * 4 + x] = frPack(c, x, h);
  }
  for (int x = 0; x < LCD_B; x++) rsHuegel[x] = (uint8_t)max(1.0f, 11 + 6 * sinf(x * 0.05f) + 4 * sinf(x * 0.13f + 1) + 2 * sinf(x * 0.31f));
  bool gut = mtSpriteNeu(rsRakete, 84, 108, rsMalRakete) && mtSpriteNeu(rsTurm, 44, 160, rsMalTurm) && mtSpriteNeu(rsMondB, 58, 58, rsMalMond);
  sbSchrift(rsStartB, "START!", 24, { 1, 1, 0.8f }, { 1, 0.75f, 0.1f }, { 1, 0.35f, 0 });
  return rsDa = gut && rsStartB.px;
}
static void rsNeu() {                                         // a new launch begins
  rsVor = 0; rsZahlDa = rsAusZahlDa = -1; rsBilder = rsBilderZahl = 0; rsGemeldet = false; rsSchuld = 0; rsBis = LCD_H;
  rsSaat = esp_random() | 1;
  for (auto &q : rsRauch) q.an = false;
}

// ---- What is painted, from the back to the front, band by band. Each core paints one band at a time
#define RS_BAND 28                                            // rows per band: ten bands
struct RsBand  { int a, e; };                                 // rows a .. e - 1
struct RsSzene { uint32_t t; int yg, arm, cam, strich, x, tip, flamme, mond, ring, schrift; float v, ringR; };     // one frame: mond = its row or -1000, schrift 1 = the number, 2 = START!
static RsBand  rsBand[2] = { { 0, LCD_H }, { 0, LCD_H } };    // the band each core is painting
static RsSzene rsS;
static uint16_t *rsZiel = nullptr;                            // painted into this
static inline RsBand rsMein() { return rsBand[xPortGetCoreID() & 1]; }

static void rsFleck(float cx, float cy, float rx, float ry, uint16_t f, int deckt) {      // soft blot, deckt 0..32; counted in 1/1024
  const RsBand b = rsMein();
  const int xa = max(0, (int)(cx - rx)), xe = min((int)LCD_B, (int)(cx + rx) + 1), ya = max(b.a, (int)(cy - ry)), ye = min(b.e, (int)(cy + ry) + 1);
  if (xa >= xe || ya >= ye || deckt <= 0) return;
  int16_t spalte[LCD_B];                                      // how far each column is from the middle
  const float wx = 1024 / (rx * rx), wy = 1024 / (ry * ry);
  for (int i = xa; i < xe; i++) spalte[i] = (int16_t)min(1024.0f, (i - cx) * (i - cx) * wx);
  uint16_t *p = rsZiel;
  for (int j = ya; j < ye; j++) {
    const int rest = 1024 - (int)min(1024.0f, (j - cy) * (j - cy) * wy);
    if (rest <= 30) continue;
    uint16_t *z = p + j * LCD_B;
    for (int i = xa; i < xe; i++) {
      const int q = rest - spalte[i];
      if (q > 30) z[i] = sbMisch565(z[i], f, (q * (2048 - q) >> 10) * deckt >> 10);
    }
  }
}
static void rsSprite(const SbSprite &s, int cx, int cy) {      // sprite with its middle at (cx, cy)
  const RsBand b = rsMein();
  const int x0 = cx - s.b / 2, y0 = cy - s.h / 2, xa = max(0, x0), xe = min((int)LCD_B, x0 + s.b), ya = max(b.a, y0), ye = min(b.e, y0 + s.h);
  if (!s.px || xa >= xe || ya >= ye) return;
  uint16_t *p = rsZiel;
  for (int j = ya; j < ye; j++) {
    const uint16_t *px = s.px + (j - y0) * s.b - x0;
    const uint8_t  *al = s.a + (j - y0) * s.b - x0;
    uint16_t *z = p + j * LCD_B;
    for (int i = xa; i < xe; i++) { const int a = al[i]; if (a >= 32) z[i] = px[i]; else if (a) z[i] = sbMisch565(z[i], px[i], a); }
  }
}
static void rsHimmel(int yg) {                                // yg = row where the ground begins
  const RsBand b = rsMein();
  uint16_t *p = rsZiel;
  for (int y = b.a; y < min(b.e, yg); y++) {
    const uint16_t *q = rsLuft + constrain(yg - y, 0, RS_RAMPE - 1) * 4;
    uint16_t *z = p + y * LCD_B;
    for (int x = 0; x < LCD_B; x += 4) { z[x] = q[0]; z[x + 1] = q[1]; z[x + 2] = q[2]; z[x + 3] = q[3]; }
  }
}
static void rsSterne(int cam, int yg, int strich, uint32_t t) {      // three depths; the faster, the longer their tails
  const RsBand b = rsMein();
  uint16_t *p = rsZiel;
  for (int i = 0; i < 64; i++) {
    const uint32_t h = (uint32_t)(i + 1) * 2654435761u;
    const int x = h % LCD_B, tiefe = 1 + (h >> 12) % 3, l = 1 + strich * tiefe / 3;
    const int y = (int)(((h >> 4) % 640) + (uint32_t)cam * tiefe / 3) % 640 - 180;
    if (y < b.a || y - l >= b.e || y >= LCD_H || y >= yg - 24) continue;
    int hell = (int)(32 * sbG((yg - y - 110) / 220.0f));      // near the ground the sky is too bright for stars
    if ((t / 120 + i) % 9 == 0) hell /= 2;
    if (hell <= 0) continue;
    for (int k = 0; k < l && y - k >= b.a; k++) {
      if (y - k >= b.e) continue;                             // the head is in the band below
      const int a = hell * (l - k) / l * (tiefe + 1) / 4;
      uint16_t &z = p[(y - k) * LCD_B + x];
      z = sbMisch565(z, 0xFFFF, a);
      if (tiefe == 3 && x + 1 < LCD_B) (&z)[1] = sbMisch565((&z)[1], 0xFFFF, a);
    }
  }
}
static void rsWolken(int yg, float v) {                       // flat clouds on the way up, red from the evening sun low down, drawn out by the speed
  for (int k = 0; k < 7; k++) {
    const uint32_t h = (uint32_t)(k + 3) * 2246822519u;
    const float hoch = 252 + k * 50, y = yg - hoch, x = 20 + h % 200, lang = 1 + v / 300, rot = sbG(1 - (hoch - 180) / 240);
    if (y < -80 || y > LCD_H + 80) continue;
    const uint16_t f = rgb565(240 + (int)(15 * rot), 240 - (int)(60 * rot), 255 - (int)(95 * rot));
    rsFleck(x, y + 3, 46, 7 * lang, f, 15);
    for (int i = 0; i < 5; i++) rsFleck(x + (i - 2) * 15 + (int)((h >> (i * 2)) & 7) - 3, y - (i & 1) * 4, 15 + (int)((h >> (i * 3 + 8)) & 7), (8 + (i & 1) * 3) * lang, f, 12);
  }
}
static void rsBoden(int yg, int arm) {                        // hills, tower with its arm, meadow and pad
  const RsBand b = rsMein();
  if (yg - 180 >= b.e) return;
  uint16_t *p = rsZiel;
  const int y0 = yg - 8;
  if (yg > b.a && yg - 24 < b.e)
    for (int x = 0; x < LCD_B; x++)
      for (int y = max(b.a, yg - rsHuegel[x]); y < min(b.e, yg); y++) p[y * LCD_B + x] = y == yg - rsHuegel[x] ? rgb565(96, 70, 96) : rgb565(30, 34, 64);
  rsSprite(rsTurm, 52, y0 - 80);
  if (arm > 0) {
    for (int y = max(b.a, y0 - 66); y < min(b.e, y0 - 62); y++) for (int x = 59; x < 59 + arm; x++) p[y * LCD_B + x] = y == y0 - 66 ? rgb565(190, 192, 205) : rgb565(140, 142, 158);
    for (int y = max(b.a, y0 - 69); y < min(b.e, y0 - 59); y++) for (int x = 59 + arm - 3; x < 59 + arm; x++) p[y * LCD_B + x] = rgb565(230, 180, 40);
  }
  for (int y = max(b.a, yg); y < b.e; y++) {
    const int tief = y - yg;
    const uint16_t a = rgb565(30 - tief / 3, 66 - tief / 2, 38 - tief / 3), c = rgb565(24 - tief / 4, 56 - tief / 2, 32 - tief / 4);
    uint16_t *z = p + y * LCD_B;
    for (int x = 0; x < LCD_B; x++) z[x] = ((x * 7 + y * 13) % 11 < 4) ? c : a;
  }
  for (int y = max(b.a, y0); y < min(b.e, y0 + 10); y++)
    for (int x = MITTE_X - 46; x < MITTE_X + 47; x++) p[y * LCD_B + x] = y - y0 < 2 ? rgb565(150, 152, 168) : y - y0 < 6 ? rgb565(88, 90, 106) : ((x + y) / 5) & 1 ? rgb565(240, 196, 40) : rgb565(30, 30, 36);
  for (int y = max(b.a, y0 - 4); y < min(b.e, y0 + 1); y++) for (int x = MITTE_X - 30; x < MITTE_X + 31; x++) p[y * LCD_B + x] = y == y0 - 4 ? rgb565(196, 198, 212) : rgb565(150, 152, 168);
}
static void rsRauchNeu(float x, float y, float vx, float vy, float r) {
  for (auto &q : rsRauch) if (!q.an) { q = { x, y, r, vx, vy, true, rsZ(3) == 0 }; return; }
}
static void rsRauchWeiter(float dt, int cam) {                // smoke below the picture is gone
  for (auto &q : rsRauch) {
    if (!q.an) continue;
    q.x += q.vx * dt; q.y += q.vy * dt; q.r += 16 * dt; q.vx *= 0.96f;
    if (q.r > 36 || q.y + cam - q.r * 1.2f > LCD_H) q.an = false;
  }
}
static void rsRauchMalen(int cam, bool vorn) {                // young smoke glows from the fire, old smoke is grey and thin
  for (const auto &q : rsRauch) {
    if (!q.an || q.vorn != vorn) continue;
    const float jung = sbG(1 - (q.r - 5) / 7) * 0.8f;
    const int g = 238 - (int)(q.r * 3.2f);
    rsFleck(q.x, q.y + cam, q.r * 1.2f, q.r * 1.2f, rgb565(g + (int)((255 - g) * jung), g - (int)((g - 180) * jung), g + 6 - (int)((g - 90) * jung)), (int)(23 * (1 - q.r / 46)));
  }
}
static void rsGlut(float cx, float cy, float R) {             // the fire lights what is around it
  const RsBand b = rsMein();
  const int xa = max(0, (int)(cx - R)), xe = min((int)LCD_B, (int)(cx + R) + 1), ya = max(b.a, (int)(cy - R)), ye = min(b.e, (int)(cy + R) + 1);
  uint16_t *p = rsZiel;
  const float w = 1 / (R * R);
  for (int j = ya; j < ye; j++) {
    const float dy = (j - cy) * (j - cy);
    uint16_t *z = p + j * LCD_B;
    for (int i = xa; i < xe; i++) {
      const float q = 1 - ((i - cx) * (i - cx) + dy) * w;
      if (q <= 0) continue;
      const int k = (int)(q * q * 256), d = SB_RASTER[j & 3][i & 3] << 13;
      z[i] = sbPlus565(z[i], (4364 * k + d) >> 16, (4435 * k + d) >> 16, (524 * k + d) >> 16);
    }
  }
}
static void rsFlamme(int x, int y, int lang, uint32_t t) {    // from the nozzle at (x, y) downwards, flickering
  if (lang <= 0) return;
  const RsBand b = rsMein();
  rsGlut(x, y + lang * 0.35f, 18 + lang * 0.4f);
  uint16_t *p = rsZiel;
  for (int j = max(b.a, y); j < min(b.e, y + lang); j++) {
    const float s = (j - y) / (float)lang, w = (15 - 12 * s) * (0.8f + 0.45f * sbWeich(j * 0.13f - t * 0.02f, 3.1f));
    for (int i = max(0, (int)(x - w)); i <= min((int)LCD_B - 1, (int)(x + w)); i++) {
      const float k = (1 - fabsf(i - x) / w) * (1.15f - s) * (0.75f + 0.5f * sbWeich(i * 0.21f + 7, j * 0.17f - t * 0.03f));
      if (k <= 0.04f) continue;
      const uint16_t f = k > 0.7f ? rgb565(255, 250, 220) : k > 0.42f ? rgb565(255, 208, 50) : k > 0.2f ? rgb565(255, 120, 14) : rgb565(226, 44, 10);
      p[j * LCD_B + i] = sbMisch565(p[j * LCD_B + i], f, min(32, (int)(k * 140)));
    }
  }
}
static void rsRing(float cx, float cy, float r, float dick, int hell) {      // ring of light, hell 0..31; per row only its two arcs
  if (hell <= 0) return;
  const RsBand b = rsMein();
  uint16_t *p = rsZiel;
  const float ra = r + dick, ri = max(0.0f, r - dick);
  for (int j = max(b.a, (int)(cy - ra)); j <= min(b.e - 1, (int)(cy + ra)); j++) {
    const float dy = j - cy, q = ra * ra - dy * dy;
    if (q <= 0) continue;
    const float aussen = sqrtf(q), innen = ri * ri > dy * dy ? sqrtf(ri * ri - dy * dy) : 0;
    for (int seite = -1; seite <= 1; seite += 2) {
      const bool ganz = innen <= 0;                           // above and below the hole: one arc from left to right
      const int von = (int)(cx + (seite < 0 || ganz ? -aussen : innen)), bis = (int)(cx + (seite < 0 && !ganz ? -innen : aussen));
      for (int i = max(0, von); i <= min((int)LCD_B - 1, bis); i++) {
        const float d = fabsf(sqrtf((i - cx) * (i - cx) + dy * dy) - r);
        if (d < dick) { const int a = (int)((1 - d / dick) * hell); p[j * LCD_B + i] = sbPlus565(p[j * LCD_B + i], a, 2 * a, a); }
      }
      if (ganz) break;
    }
  }
}
static void rsStueck(int k) {                                 // band k of the frame rsS
  rsBand[xPortGetCoreID() & 1] = { k * RS_BAND, min((k + 1) * RS_BAND, (int)LCD_H) };
  const RsSzene &s = rsS;
  rsHimmel(s.yg);
  rsSterne(s.cam, s.yg, s.strich, s.t);
  if (s.mond > -1000) rsSprite(rsMondB, 180, s.mond);
  rsWolken(s.yg, s.v);
  rsBoden(s.yg, s.arm);
  rsRauchMalen(s.cam, false);
  rsFlamme(s.x, s.tip + RS_H - 2, s.flamme, s.t);
  rsSprite(rsRakete, s.x, s.tip + 52);
  rsRauchMalen(s.cam, true);
  rsRing(MITTE_X, 66, s.ringR, 4, s.ring);
  if (s.schrift == 1) rsSprite(rsZahl, MITTE_X, 66);
  if (s.schrift == 2) rsSprite(rsStartB, MITTE_X, 50);
}
static void rsStueck(int k);
static void rsZeigen(int bis, BildStueck stueck = rsStueck) {                               // the last frame goes to the display while core 0 already paints rsS; bis = rsBis of rsS
  rsZiel = tft.hinten();
  beideKerneVoraus((LCD_H + RS_BAND - 1) / RS_BAND, stueck, []() { tft.zeigenGanz(rsBis); });
  tft.tauschen();
  rsBis = bis;
}

static void rsBild(uint32_t t) {                              // one frame of the launch
  if (!rsBauen()) { tft.fillScreen(0); return; }
  const float dt = rsVor && t > rsVor ? min(0.1f, (t - rsVor) / 1000.0f) : 0.03f;
  rsVor = t;
  rsBilder++;
  const int TIP0 = RS_BODEN - 4 - RS_H;
  if (t < ANIM_EIN_COUNT_MS) {                                // 5 .. 1 on the pad, the arm swings away, at 1 the engine lights
    const int n = 5 - (int)(t / 1000), arm = t < 3500 ? 37 : max(0, 37 - (int)(t - 3500) / 30), yg = RS_BODEN + 8;
    const uint32_t s = t % 1000;
    int flamme = 0;
    if (n == 1) {
      flamme = 6 + (int)s / 35 + rsZ(10);
      for (rsSchuld += dt * 9; rsSchuld >= 1; rsSchuld--) rsRauchNeu(MITTE_X + rsZ(30) - 15, RS_BODEN - 2, (rsZ(2) ? 1 : -1) * (25 + rsZ(40)), -6, 5);
    }
    rsRauchWeiter(dt, 0);
    if (n != rsZahlDa) {                                      // the number glows: green, yellow, then red
      const char z[2] = { (char)('0' + n), 0 };
      const SbF f = n <= 2 ? SbF{ 1, 0.25f, 0.2f } : n == 3 ? SbF{ 1, 0.85f, 0.15f } : SbF{ 0.25f, 1, 0.4f };
      sbSchrift(rsZahl, z, 46, sbMix(f, SB_WEISS, 0.6f), f, f * 0.6f);
      rsZahlDa = n;
    }
    rsS = { t, yg, arm, 0, 0, MITTE_X, TIP0 + (n == 1 ? rsZ(3) - 1 : 0), flamme, -1000, 22 - (int)s / 45, 1, 0.0f, 40 + s / 24.0f };
    rsZeigen(rsBilder == 1 || n == 1 ? LCD_H : 196);         // until the engine lights, only the number with its ring and the arm change
    if (n != animZahl) { animZahl = n; lichtWert = n * 2; }
    rsBilderZahl = rsBilder;
    return;
  }
  const uint32_t f = t - ANIM_EIN_COUNT_MS, RAUS = ANIM_ZUEND_MS + ANIM_STEIG_MS, BLITZ = RAUS + ANIM_RAUS_MS;
  if (animPhase == 0) { animPhase = 1; lichtStartSeit = millis(); }
  if (f >= BLITZ) {                                           // a white flash that fades
    if (!rsGemeldet) {
      rsGemeldet = true;
      const uint32_t n0 = max((uint32_t)1, rsBilderZahl), n1 = max((uint32_t)1, rsBilder - rsBilderZahl);
      logbuch.printf("Launch: %u ms per frame in the countdown, %u after it\n", (unsigned)(ANIM_EIN_COUNT_MS / n0), (unsigned)((t - ANIM_EIN_COUNT_MS) / n1));
    }
    const uint8_t g = 255 - (uint8_t)min(255UL, (unsigned long)(f - BLITZ) * 255UL / ANIM_BLITZ_MS);
    tft.fillScreen(rgb565(g, g, g));
    return;
  }
  const float st = f > ANIM_ZUEND_MS ? (min(f, RAUS) - ANIM_ZUEND_MS) / 1000.0f : 0.0f, alt = 50.0f * st * st, v = 100.0f * st;
  const int FOLGE = TIP0 - 50, wackel = f < 2400 ? (int)(4 * (1.0f - f / 2400.0f)) : 0;
  const int cam = (alt > FOLGE ? (int)(alt - FOLGE) : 0), yg = RS_BODEN + 8 + cam + (wackel ? rsZ(3) - 1 : 0);
  int tip = TIP0 - (int)alt + cam;
  if (f > RAUS) { const float r = (f - RAUS) / 1000.0f; tip -= (int)(700.0f * r * r + 150.0f * r); }      // out at the top
  const int dx = wackel ? rsZ(2 * wackel + 1) - wackel : 0;
  const float duese = TIP0 - alt + RS_H;
  if (f < RAUS)
    for (rsSchuld += dt * (alt < 30 ? 26 : 18); rsSchuld >= 1; rsSchuld--) {
      if (alt < 30) rsRauchNeu(MITTE_X + rsZ(24) - 12, duese, (rsZ(2) ? 1 : -1) * (50 + rsZ(90)), -10 - rsZ(15), 6);      // billows over the pad, later a trail
      else          rsRauchNeu(MITTE_X + rsZ(10) - 5, duese + 6, rsZ(30) - 15, 30, 5);
    }
  rsRauchWeiter(dt, cam);
  rsS = { t, yg, 0, cam, min(40, (int)(v / 25)), MITTE_X + dx, tip, (f < RAUS ? 40 : 55) + rsZ(f < ANIM_ZUEND_MS ? 20 : 35),
          cam > 430 ? -50 + (int)((cam - 430) * 0.38f) : -1000, 0, f < 1500 && (f / 150) % 2 == 0 ? 2 : 0, v, 0.0f };      // the moon drifts past late in the climb
  rsZeigen(LCD_H);
}

// ---- Shutdown: night, the countdown from ten with an open padlock, then the padlock snaps shut
struct RsAus { uint32_t t; int zahl, ring; float ringR, hub, blitz; };      // hub 1 = shackle open, 0 = shut; blitz = glint after the click
static RsAus     rsA;
static SbSprite  rsSchloss, rsBuegel, rsAusText, rsAusZahl;
static uint16_t *rsNacht = nullptr;                           // night sky per row, four columns of dither
static bool      rsAusDa = false;

static SbFA rsMalBuegel(float u, float v) {                   // 72 x 90: shackle of chrome, its left leg is the long one
  const float x = u * 72 - 36, y = v * 90 - 36, d = sqrtf(x * x + y * y);
  float m;                                                    // across the tube, -1 .. 1
  if (y <= 0 && d > 26 && d < 34) m = (d - 30) / 4;
  else if (y > 0 && x > -34 && x < -26) m = (-30 - x) / 4;
  else if (y > 0 && y < 21 && x > 26 && x < 34) m = (x - 30) / 4;
  else return CK_NICHTS;
  const SbF c = sbMix(SbF{ 0.28f, 0.31f, 0.4f }, SbF{ 0.95f, 0.97f, 1 }, (1 - m * m) * (0.7f + 0.3f * sbG(0.3f - m)));
  return { y > 18 && x > 0 ? c * 0.7f : c, 1 };
}
static SbFA rsMalSchloss(float u, float v) {                  // 98 x 72: body of brass with a keyhole
  const float x = u * 98 - 49, y = v * 72, d = Pinsel::kasten(x, y, 0, 36, 97, 72, 12), loch = x * x + (y - 28) * (y - 28);
  if (d > 0) return CK_NICHTS;
  if (loch < 64 || (fabsf(x) < 4.5f && y > 28 && y < 48)) return { SbF{ 0.1f, 0.07f, 0.03f } * (y < 25 ? 0.6f : 1.0f), 1 };
  if (loch < 100 || (fabsf(x) < 6.5f && y > 28 && y < 50)) return { { 0.55f, 0.36f, 0.06f }, 1 };
  SbF c = sbMix(SbF{ 1, 0.84f, 0.3f }, SbF{ 0.78f, 0.48f, 0.06f }, y / 72) * (1 - 0.12f * sbG((x - 20) / 30));
  if (d > -2.5f) c = y < 40 && x < 32 ? sbMix(c, SB_WEISS, 0.4f) : c * 0.68f;
  else if (fabsf(y - 60) < 1) c = c * 0.8f;
  return { c + SbF{ 0.2f, 0.2f, 0.15f } * (sbG(1 - fabsf(x + y * 0.5f + 28) / 7) * sbG(1 - y / 44)), 1 };
}
static bool rsAusBauen() {                                    // once: night sky, padlock, writing
  if (rsAusDa) return true;
  if (!rsNacht) rsNacht = (uint16_t *)ps_malloc(LCD_H * 4 * 2);
  if (!rsNacht) return false;
  for (int y = 0; y < LCD_H; y++) {
    const SbF c = sbMix(SbF{ 0.01f, 0.02f, 0.07f }, SbF{ 0.06f, 0.1f, 0.28f }, y / (float)LCD_H);
    for (int x = 0; x < 4; x++) rsNacht[y * 4 + x] = frPack(c, x, y);
  }
  const bool gut = mtSpriteNeu(rsBuegel, 72, 90, rsMalBuegel) && mtSpriteNeu(rsSchloss, 98, 72, rsMalSchloss);
  sbSchrift(rsAusText, "OFF IN", 11, { 0.8f, 0.86f, 1 }, { 0.5f, 0.58f, 0.8f }, { 0.1f, 0.15f, 0.4f });
  return rsAusDa = gut && rsAusText.px;
}
static void rsAusStueck(int k) {                              // band k of the shutdown picture rsA
  const RsBand b = { k * RS_BAND, min((k + 1) * RS_BAND, (int)LCD_H) };
  rsBand[xPortGetCoreID() & 1] = b;
  const RsAus &a = rsA;
  for (int y = b.a; y < b.e; y++) {
    const uint16_t *q = rsNacht + y * 4;
    uint16_t *z = rsZiel + y * LCD_B;
    for (int x = 0; x < LCD_B; x += 4) { z[x] = q[0]; z[x + 1] = q[1]; z[x + 2] = q[2]; z[x + 3] = q[3]; }
  }
  rsSterne(0, 1200, 0, a.t);
  for (int y = max(b.a, 244); y < b.e; y++)                   // hills as a dark edge at the bottom
    for (int x = 0; x < LCD_B; x++) { const int o = 268 - rsHuegel[x]; if (y >= o) rsZiel[y * LCD_B + x] = y == o ? rgb565(26, 36, 78) : rgb565(6, 9, 24); }
  rsSprite(rsMondB, 198, 50);
  rsRing(MITTE_X, 74, a.ringR, 4, a.ring);
  if (a.zahl > 0) { rsSprite(rsAusZahl, MITTE_X, 74); rsSprite(rsAusText, MITTE_X, 20); }
  const int by = 198;                                         // top edge of the body
  rsSprite(rsBuegel, MITTE_X, by - 7 - (int)(28 * a.hub));
  rsSprite(rsSchloss, MITTE_X, by + 36);
  if (a.blitz > 0) {                                          // the glint of the click
    rsRing(MITTE_X + 30, by + 2, 4 + 26 * (1 - a.blitz), 3, (int)(26 * a.blitz));
    rsFleck(MITTE_X + 30, by + 2, 7, 7, 0xFFFF, (int)(30 * a.blitz));
  }
}
static void rsAusBild(uint32_t t) {                           // one frame of the shutdown, t = milliseconds since its start
  if (!rsBauen() || !rsAusBauen()) { tft.fillScreen(0); return; }
  RsAus &a = rsA;
  a.t = t;
  if (t < ANIM_COUNT_MS) {
    const int n = 10 - (int)(t / 1000);
    const uint32_t s = t % 1000;
    if (n != rsAusZahlDa) {                                   // the number glows green, the last three red
      char z[4];
      const SbF f = n <= 3 ? SbF{ 1, 0.25f, 0.2f } : SbF{ 0.25f, 1, 0.4f };
      snprintf(z, sizeof(z), "%d", n);
      sbSchrift(rsAusZahl, z, 46, sbMix(f, SB_WEISS, 0.6f), f, f * 0.6f);
      rsAusZahlDa = n;
    }
    if (n != animZahl) { animZahl = n; lichtWert = n; }
    a.zahl = n; a.ring = 22 - (int)s / 45; a.ringR = 36 + s / 24.0f; a.hub = 1; a.blitz = 0;
  } else {
    const uint32_t f = t - ANIM_COUNT_MS, ZU = ANIM_SCHLOSS_MS - 600;
    const float q = min(1.0f, f / (float)ZU);
    a.zahl = a.ring = 0; a.ringR = 0;
    a.hub = 1 - q * q;                                        // it falls shut, faster and faster
    a.blitz = f > ZU ? max(0.0f, 1 - (f - ZU) / 600.0f) : 0.0f;
  }
  rsZeigen(LCD_H, rsAusStueck);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
