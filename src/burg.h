// Castle game: knock down buildings with a catapult
//   green   hold = draw, release = shoot
//   red     next ammunition: stone, bomb, triple stone, fire, giant ball
//   white   flat, medium or steep
//   touch   top = ammunition, elsewhere = draw, again = shoot
// You cannot lose. At BG_ZIEL percent the rest collapses and the next building comes.
// Ten fixed buildings, then random ones. A block holds if something is below it or it
// hangs close to a supported one (bgStatik). Hits are shown enlarged in slow motion,
// so everything runs on bgUhr, not millis(). bgHg = picture without the building.

#pragma once
#include "zweikern.h"
#include "spielbild.h"
#include "spielrahmen.h"

#define BG_BILD_MS     30
#define BG_Z           8             // block size
#define BG_SP          16            // columns and rows, row 0 is at the bottom
#define BG_ZL          20
#define BG_X0          104           // left edge of the building
#define BG_BODEN       236           // top edge of the ground
#define BG_G           300.0f        // pixels per s^2
#define BG_V0          110.0f        // speed without and with full power
#define BG_V1          280.0f
#define BG_SPANN_MS    1500
#define BG_ZIEL        75            // percent
#define BG_KAT_X       42            // pivot of the catapult
#define BG_KUGEL_X     44
#define BG_KUGEL_Y     184
#define BG_ARM         34
#define BG_BROCKEN_N   110
#define BG_STAUB_N     56
#define BG_KUGEL_N     3
#define BG_KNALL_N     6
#define BG_SPUR_N      44
#define BG_LUPE        2.0f          // zoom on impact
#define BG_LUPE_Y0     48            // this strip is enlarged
#define BG_LUPE_Y1     251
#define BG_LUPE_VOR    250           // starts this many ms before the hit
#define BG_LUPE_REIN   320           // ms in, hold, out
#define BG_LUPE_HALT   900
#define BG_LUPE_KURZ   450
#define BG_LUPE_RAUS   220
#define BG_ZEITLUPE    0.33f
#define BG_GROSS_MS    900
#define BG_FEST        10            // number of fixed buildings

#define BURG_TON_SCHUSS   "/system/burg_schuss.wav"      // tools/sounds/burg.py
#define BURG_TON_TREFFER  "/system/burg_treffer.wav"
#define BURG_TON_KNALL    "/system/burg_knall.wav"
#define BURG_TON_EINSTURZ "/system/burg_einsturz.wav"
#define BURG_TON_FERTIG   "/system/burg_fertig.wav"

enum BgPhase : uint8_t { BG_TAFEL, BG_ZIELEN, BG_FLUG, BG_FERTIG, BG_ERGEBNIS };
enum BgArt : uint8_t { BA_LEER, BA_STEIN, BA_HART, BA_HOLZ, BA_DACH, BA_GLAS, BA_TUER, BA_STOFF, BA_KISTE, BA_FAHNE, BA_SCHUTT, BA_N };
enum BgMun : uint8_t { BM_STEIN, BM_BOMBE, BM_DREI, BM_FEUER, BM_RIESE, BM_N };

struct BgStoff { uint8_t leben, haengt; bool brennt; float kost; };    // kost: momentum per life
static const BgStoff BG_STOFF[BA_N] = {
  { 0, 0, false, 0 },    { 2, 3, false, 1 },    { 4, 4, false, 1 },   { 1, 4, true, 1 },
  { 1, 4, true, 0.8f },  { 1, 3, false, 0.4f }, { 1, 3, true, 1 },    { 1, 5, true, 0.3f },
  { 1, 2, false, 0.6f }, { 1, 1, true, 0.1f },  { 1, 0, false, 0.6f } };

struct BgZelle   { uint8_t art, leben, brand; };             // brand: frames left to burn
struct BgBrocken { bool da; uint8_t art; float x, y, vx, vy; };      // x, y = top left corner
struct BgStaub   { bool da; float x, y, vx, vy; uint8_t gr; uint16_t farbe; uint32_t bis; };
struct BgKugel   { bool da, geteilt; uint8_t art, huepf; float x, y, vx, vy, schwung; };
struct BgKnall   { bool da; int16_t x, y; uint8_t r; uint32_t seit; };
struct BgRand    { int16_t x, y, b, h; };

static BgZelle   bgZ[BG_ZL][BG_SP];
static BgBrocken bgBrocken[BG_BROCKEN_N];
static BgStaub   bgStaub[BG_STAUB_N];
static BgKugel   bgKugel[BG_KUGEL_N];
static BgKnall   bgKnall[BG_KNALL_N];
static uint16_t *bgHg = nullptr;                 // picture without building and moving parts
static BgRand    bgAlt[BG_BROCKEN_N + BG_STAUB_N + 40];
static int       bgAltN = 0;
static struct { int16_t x, y; uint16_t c[4]; } bgSpur[BG_SPUR_N];
static int       bgSpurN = 0;

static uint8_t   bgPhase = BG_TAFEL, bgMun = BM_STEIN, bgWinkel = 1, bgVorrat[BM_N];
static uint16_t  bgRekord = 1;                              // highest level
static uint16_t  bgStufe = 1, bgSchuesse = 0, bgGanz = 1, bgSteht = 1, bgMarke = 0;
static uint32_t  bgSeit = 0, bgBild = 0, bgSpannSeit = 0, bgWurfSeit = 0, bgTonSeit = 0;
static bool      bgSpannt = false, bgSpannTipp = false, bgPruefen = false, bgNeu = false, bgHudNeu = false;
static uint8_t   bgTonRang = 0, bgSpurTakt = 0;
static float     bgKraft = 0;
static uint32_t  bgUhr = 0;                                  // ms in the game, slower in slow motion
static float     bgUhrRest = 0, bgTempo = 1;
enum BgLupe : uint8_t { BL_AUS, BL_REIN, BL_HALT, BL_RAUS };
static uint8_t   bgLupe = BL_AUS;
static bool      bgLupeErst = true, bgLupeKurz = false, bgLupeSchuss = false, bgLupeTraf = false;
static uint32_t  bgLupeSeit = 0, bgLupeBis = 0, bgWackelSeit = 0, bgGrossBis = 0;
static float     bgLupeX = 0, bgLupeY = 0;

static const float BG_WINKEL[3] = { 28 * PI / 180, 45 * PI / 180, 66 * PI / 180 };
static const uint8_t BG_VORRAT[BM_N] = { 0, 3, 3, 2, 1 };

// ---- Buildings. # stone, S hard stone, H wood, d roof, f window, T door,
// w cloth, g treasure chest, F flag; the last row stands on the ground
static const char *const BG_BAU[BG_FEST] = {
  // house
  "......dd........" ".....dddd......." "....dddddd......" "...dddddddd....." "...########....."
  "...#ff##ff#....." "...#ff##ff#....." "...########....." "...#ff#TT##....." "...#ff#TT##....." "...####TT##.....",
  // tower
  ".......F........" ".....#.##.#....." ".....######....." "......####......" "......#ff#......" "......#ff#......"
  "......####......" "......####......" "......#ff#......" "......#ff#......" "......####......" "......#TT#......"
  ".....##TT##....." ".....##TT##.....",
  // barn with silo
  "...........dd..." "....dd....dddd.." "...dddd...HHHH.." "..dddddd..HHHH.." ".dddddddd.HHHH.." ".HHHHHHHH.HffH.."
  ".HffHHffH.HffH.." ".HffHHffH.HHHH.." ".HHHTTHHH.HHHH.." ".HHHTTHHH.HggH.." ".HHHTTHHH.HHHH..",
  // castle
  "F..............F" "#.##........##.#" "####........####" "#ff#........#ff#" "#ff#........#ff#" "####........####"
  "####.#.##.#.####" "################" "######gg########" "######TTTT######" "######TTTT######" "######TTTT######",
  // high-rise
  "........F......." "....########...." "....#ff##ff#...." "....#ff##ff#...." "....########...." "....#ff##ff#...."
  "....#ff##ff#...." "....########...." "....#ff##ff#...." "....#ff##ff#...." "....########...." "....#ff##ff#...."
  "....#ff##ff#...." "....########...." "....###TT###...." "....###TT###....",
  // pirate ship
  ".......F........" "....wwwHwww....." "....wwwHwww....." "....wwwHwww....." ".......H........" "..F.wwwHwww....."
  "..H.wwwHwww..F.." "..H....H.....H.." "HHH....H....HHH." "HHHHHHHHHHHHHHH." ".HHfHHfHHfHHHH.." ".HHHHHHggHHHH..."
  "..HHHHHHHHHH...." "...HHHHHHHH.....",
  // bridge with towers
  "..dd........dd.." ".dddd......dddd." ".####......####." ".#ff#......#ff#." ".####......####." ".####.F..F.####."
  "################" "################" "##.###....###.##" "##..##....##..##" "##..##.gg.##..##" "##..##.HH.##..##",
  // pyramid
  ".......F........" "......SS........" ".....####......." "....##SS##......" "...###gg###....." "..####gg####...."
  ".#####SS#####..." "#######TT#####.." "#######TT######.",
  // palace
  ".......dd......." "..F...dddd...F.." "..d...dddd...d.." ".ddd..####..ddd." "ddddd.#ff#.ddddd" ".###..#ff#..###."
  ".#f#..####..#f#." ".#f#.######.#f#." ".###.#ffff#.###." ".##############." ".##ff######ff##." ".##ff##TT##ff##."
  ".######TT######." ".######TT######.",
  // big castle
  "F......F.......F" "S.S...dddd...S.S" "SSS..dddddd..SSS" "SfS..######..SfS" "SfS..#ffff#..SfS" "SSS..######..SSS"
  "SSS.#.####.#.SSS" "SSS##########SSS" "SSS##ff##ff##SSS" "SSS##ff##ff##SSS" "SSS####gg####SSS" "SSSSSS#TT#SSSSSS"
  "SSSSSS#TT#SSSSSS" "SSSSSS#TT#SSSSSS" };

static bool bgFest(int c, int r) { return c >= 0 && c < BG_SP && r >= 0 && r < BG_ZL && bgZ[r][c].art; }
static int  bgSpalte(float x) { return (int)floorf((x - BG_X0) / BG_Z); }
static int  bgZeile(float y)  { return (int)floorf((BG_BODEN - 1 - y) / BG_Z); }
static int  bgZx(int c) { return BG_X0 + c * BG_Z; }
static int  bgZy(int r) { return BG_BODEN - (r + 1) * BG_Z; }
static int  bgWurf(int n) { return (int)(esp_random() % (uint32_t)n); }
static float bgWurff(float a, float b) { return a + (b - a) * bgWurf(1000) / 1000.0f; }

static void bgTon(const char *pfad, uint8_t rang) {
  uint32_t jetzt = millis();
  if (jetzt - bgTonSeit < 700 && rang <= bgTonRang) return;
  bgTonSeit = jetzt;
  bgTonRang = rang;
  tonSpielen(pfad);
}

static void bgSetzen(int c, int r, uint8_t art) {
  if (c < 0 || c >= BG_SP || r < 0 || r >= BG_ZL) return;
  bgZ[r][c] = { art, BG_STOFF[art].leben, 0 };
}

// ---- Statics: what has no support falls
static void bgTraeger(uint8_t (*w)[BG_SP]) {                 // distance to the next supported block, 255 = none
  for (int r = 0; r < BG_ZL; r++) {
    for (int c = 0; c < BG_SP; c++) {
      w[r][c] = 255;
      if (!bgZ[r][c].art) continue;
      if (!r) w[r][c] = 0;
      else if (bgZ[r - 1][c].art && w[r - 1][c] <= BG_STOFF[bgZ[r - 1][c].art].haengt) w[r][c] = min(w[r - 1][c], BG_STOFF[bgZ[r][c].art].haengt);
    }
    for (int k = 0; k < 2; k++)
      for (int i = 1; i < BG_SP; i++) {
        int c = k ? BG_SP - 1 - i : i, n = k ? c + 1 : c - 1;
        if (bgZ[r][c].art && bgZ[r][n].art && w[r][n] <= BG_STOFF[bgZ[r][n].art].haengt && w[r][n] + 1 < w[r][c]) w[r][c] = w[r][n] + 1;
      }
  }
}

// Random: towers of different height with walls between them
static void bgWuerfeln() {
  int c = bgWurf(2);
  bool kiste = false;
  while (c < BG_SP - 2) {
    int b = min(3 + bgWurf(4), BG_SP - c), h = 6 + bgWurf(8);
    uint8_t wand = bgWurf(100) < 22 ? BA_HOLZ : bgWurf(100) < min(8 + (int)bgStufe, 40) ? BA_HART : BA_STEIN;
    for (int r = 0; r < h; r++)
      for (int i = 0; i < b; i++) bgSetzen(c + i, r, wand);
    for (int r = 4; r + 2 < h; r += 4)
      for (int i = 1; i < b - 1; i++) { bgSetzen(c + i, r, BA_GLAS); bgSetzen(c + i, r + 1, BA_GLAS); }
    if (b >= 4) for (int r = 0; r < 3; r++) { bgSetzen(c + b / 2 - 1, r, BA_TUER); bgSetzen(c + b / 2, r, BA_TUER); }
    if (!kiste && bgWurf(3) == 0) { bgSetzen(c + 1, 3, BA_KISTE); kiste = true; }
    if (bgWurf(2)) {
      for (int r = 0; r * 2 < b; r++)
        for (int i = r; i < b - r; i++) bgSetzen(c + i, h + r, BA_DACH);
    } else {
      for (int i = 0; i < b; i += 2) bgSetzen(c + i, h, wand);
      if (bgWurf(2)) bgSetzen(c + 2, h + 1, BA_FAHNE);
      if (b > 2) bgSetzen(c + 2, h, wand);
    }
    c += b;
    int l = bgWurf(4);
    if (c + l > BG_SP - 3) l = 0;
    int m = 3 + bgWurf(3);
    for (int i = 0; i < l; i++, c++)
      for (int r = 0; r < m; r++) bgSetzen(c, r, BA_STEIN);
  }
}

static void bgBauen() {
  memset(bgZ, 0, sizeof(bgZ));
  if (bgStufe <= BG_FEST) {
    const char *p = BG_BAU[bgStufe - 1];
    int n = strlen(p) / BG_SP;
    static const char Z[] = "#SHdfTwgF";
    static const uint8_t A[] = { BA_STEIN, BA_HART, BA_HOLZ, BA_DACH, BA_GLAS, BA_TUER, BA_STOFF, BA_KISTE, BA_FAHNE };
    for (int i = 0; i < n * BG_SP; i++)
      for (int k = 0; k < 9; k++) if (p[i] == Z[k]) bgSetzen(i % BG_SP, n - 1 - i / BG_SP, A[k]);
  } else {
    bgWuerfeln();
  }
  static uint8_t w[BG_ZL][BG_SP];
  bgTraeger(w);
  bgGanz = 0;
  for (int r = 0; r < BG_ZL; r++)
    for (int c = 0; c < BG_SP; c++) {
      if (bgZ[r][c].art && w[r][c] > BG_STOFF[bgZ[r][c].art].haengt) bgZ[r][c] = {};
      if (bgZ[r][c].art && bgZ[r][c].art != BA_FAHNE) bgGanz++;
    }
  bgSteht = bgGanz;
}

// ---- Drawing
static uint16_t bgMisch(uint16_t a, uint16_t b, int i, int n) {      // i of n steps from a to b
  int r = (a >> 11) + ((b >> 11) - (a >> 11)) * i / n, g = (a >> 5 & 63) + ((b >> 5 & 63) - (a >> 5 & 63)) * i / n;
  return (uint16_t)(r << 11 | g << 5 | ((a & 31) + ((b & 31) - (a & 31)) * i / n));
}

// Blocks are painted pixel by pixel; every block looks a little different (bgHash of its column and row)
static inline uint32_t bgHash(uint32_t a) { a ^= a >> 15; a *= 0x2C1B3C6Du; a ^= a >> 12; a *= 0x297A2D39u; return a ^ a >> 15; }
static int bgKachelFarbe(uint8_t art, int u, int v, int c, int r) {      // one pixel of a block as 565, -1 = see through
  const uint32_t h = bgHash(c * 131 + r * 977 + art * 7919), korn = bgHash(h + u * 17 + v * 59);
  const int d = (int)(korn & 7) - 3;                          // grain
  int R, G, B;
  switch (art) {
    case BA_STEIN: case BA_HART: {                            // two courses of stones, the joints offset; each stone has its own tone, a light upper and a dark lower edge
      const bool hart = art == BA_HART;
      const int zeile = v >> 2, w = v & 3, fuge = zeile ? 6 : 2;
      if (w == 3 || u == fuge) { R = hart ? 66 : 116; G = hart ? 70 : 110; B = hart ? 86 : 102; break; }
      const int k = (int)(h >> (((u > fuge) + zeile * 2) * 4) & 15) - 7 + d + (w == 0 ? 16 : w == 2 ? -14 : 0) + (u == fuge + 1 || u == 0 ? 8 : 0);
      R = (hart ? 112 : 176) + k; G = (hart ? 118 : 170) + k; B = (hart ? 136 : 160) + k;
      break;
    }
    case BA_HOLZ: {                                           // plank with a light upper and a dark lower edge and a joint
      const int fuge = r % 2 ? 2 : 5;
      int k = d + (v == 0 ? 28 : v == 7 ? -52 : v == 2 || v == 5 ? -10 : 0);
      if (v > 0 && v < 7) k += u == fuge ? -40 : u == fuge + 1 ? 10 : 0;
      R = 178 + k; G = 118 + k * 3 / 4; B = 58 + k / 2;
      break;
    }
    case BA_DACH: {                                           // two rows of tiles
      const int w = v & 3;
      int k = d + (w == 0 ? 26 : w == 3 ? -60 : w == 2 ? -14 : 0);
      if (u == (v < 4 ? 5 : 1) && w < 3) k -= 50;
      R = 206 + k; G = 62 + k / 3; B = 46 + k / 4;
      break;
    }
    case BA_GLAS: {                                           // frame, bar and a pane with light from the top left
      if (u == 0 || u == 7 || v == 0 || v == 7 || v == 4) { R = 80 + (v == 0 || u == 0 ? 24 : v == 7 || u == 7 ? -20 : 0); G = R * 3 / 4; B = R * 11 / 20; break; }
      const int k = (u + v < 6 ? 18 : 0) - (u + v > 9 ? 22 : 0);
      R = 255; G = 224 + k; B = 120 + k * 2;
      break;
    }
    case BA_TUER: {
      const int k = d + ((u & 3) == 3 ? -42 : (u & 3) == 0 ? 14 : 0) + (v == 0 ? 10 : 0);
      R = 116 + k; G = 66 + k * 2 / 3; B = 28 + k / 3;
      break;
    }
    case BA_STOFF: {                                          // cloth in folds
      const int falte = (u == 1 || u == 5 ? 10 : u == 3 || u == 7 ? -16 : 0) + (v == 7 ? -18 : 0);
      if (r % 2) { R = 245 + falte; G = 240 + falte; B = 225 + falte; } else { R = 215 + falte; G = 60 + falte / 2; B = 60 + falte / 2; }
      break;
    }
    case BA_KISTE: {
      if (v < 2) { R = 255; G = 205 - v * 20; B = 40; break; }
      if (u >= 2 && u < 6 && v >= 3 && v < 6) { R = 255; G = 225; B = 80; break; }
      const int k = d + (u == 0 ? 16 : u == 7 || v == 7 ? -36 : 0);
      R = 150 + k; G = 90 + k * 2 / 3; B = 30 + k / 3;
      break;
    }
    case BA_FAHNE:
      if (u == 1) { R = v ? 96 : 160; G = v ? 64 : 120; B = 34; break; }
      if (u < 2 || v > 4 || (u - 2) * 2 > 10 - 5 * abs(v - 2)) return -1;
      R = v < 2 ? 70 : 30; G = v < 2 ? 150 : 120; B = 235;
      break;
    case BA_SCHUTT: {                                         // a heap of rubble
      static const int8_t HOCH[8] = { 3, 4, 6, 5, 4, 6, 5, 3 };
      if (7 - v >= HOCH[u]) return -1;
      const int k = (int)(korn >> 3 & 31) - 14 + (7 - v == HOCH[u] - 1 ? 22 : 0);
      R = 138 + k; G = 124 + k; B = 106 + k;
      break;
    }
    default: return -1;
  }
  return rgb565(constrain(R, 0, 255), constrain(G, 0, 255), constrain(B, 0, 255));
}
static void bgKachel(uint8_t art, int x, int y, int c, int r, int schaden) {      // a block of 8 x 8 at x, y; schaden = one or two cracks
  const int xa = max(0, x), xe = min((int)LCD_B, x + BG_Z), ya = max(0, y), ye = min((int)LCD_H, y + BG_Z);
  if (xa >= xe || ya >= ye) return;
  uint16_t *p = tft.getBuffer();
  for (int j = ya; j < ye; j++)
    for (int i = xa; i < xe; i++) {
      const int u = i - x, v = j - y;
      int f = bgKachelFarbe(art, u, v, c, r);
      if (f < 0) continue;
      if (schaden && ((u >= 2 && u <= 5 && v == u - 1 + ((u - 2) & 1)) || (schaden > 1 && u >= 3 && u <= 6 && v == 8 - u))) f = rgb565(40, 34, 30);
      p[j * LCD_B + i] = f;
    }
  tft.neu(xa, ya, xe - xa, ye - ya);
}
static void bgBildMalen(const SbSprite &s, int x, int y) {         // picture with soft edges, x, y = left top
  const int xa = max(0, x), xe = min((int)LCD_B, x + s.b), ya = max(0, y), ye = min((int)LCD_H, y + s.h);
  if (!s.px || xa >= xe || ya >= ye) return;
  uint16_t *p = tft.getBuffer();
  for (int j = ya; j < ye; j++) {
    const uint16_t *q = s.px + (j - y) * s.b - x;
    const uint8_t  *a = s.a + (j - y) * s.b - x;
    uint16_t *z = p + j * LCD_B;
    for (int i = xa; i < xe; i++) { const int t = a[i]; if (t >= 32) z[i] = q[i]; else if (t) z[i] = sbMisch565(z[i], q[i], t); }
  }
  tft.neu(xa, ya, xe - xa, ye - ya);
}
static void bgScheibe(float cx, float cy, float r, uint16_t f, int deckt = 32, float weich = 1) {      // disc; weich = width of its soft edge, deckt 0..32
  const int xa = max(0, (int)(cx - r - 1)), xe = min(LCD_B - 1, (int)(cx + r + 1)), ya = max(0, (int)(cy - r - 1)), ye = min(LCD_H - 1, (int)(cy + r + 1));
  if (xa > xe || ya > ye) return;
  uint16_t *p = tft.getBuffer();
  for (int j = ya; j <= ye; j++)
    for (int i = xa; i <= xe; i++) {
      const int a = (int)(sbG((r + 0.5f - sqrtf((i - cx) * (i - cx) + (j - cy) * (j - cy))) / weich) * deckt);
      if (a > 0) p[j * LCD_B + i] = a >= 32 ? f : sbMisch565(p[j * LCD_B + i], f, a);
    }
  tft.neu(xa, ya, xe - xa + 1, ye - ya + 1);
}
static void bgHolz(float x0, float y0, float x1, float y1, float dick, SbF f) {      // beam with round ends, lighter on its upper side
  const float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy, r = dick / 2;
  if (l2 < 0.01f) return;
  float nx = dy / sqrtf(l2), ny = -dx / sqrtf(l2);
  if (ny > 0 || (ny == 0 && nx > 0)) { nx = -nx; ny = -ny; }
  const int xa = max(0, (int)(min(x0, x1) - r - 1)), xe = min(LCD_B - 1, (int)(max(x0, x1) + r + 1)), ya = max(0, (int)(min(y0, y1) - r - 1)), ye = min(LCD_H - 1, (int)(max(y0, y1) + r + 1));
  if (xa > xe || ya > ye) return;
  uint16_t *p = tft.getBuffer();
  for (int j = ya; j <= ye; j++)
    for (int i = xa; i <= xe; i++) {
      const float t = sbG(((i - x0) * dx + (j - y0) * dy) / l2), qx = i - x0 - t * dx, qy = j - y0 - t * dy, d = sqrtf(qx * qx + qy * qy), a = r + 0.5f - d;
      if (a <= 0) continue;
      const uint16_t z = sb565(f * ((1 + 0.22f * (qx * nx + qy * ny) / r) * (d > r - 0.9f ? 0.72f : 1.0f)));
      p[j * LCD_B + i] = a >= 1 ? z : sbMisch565(p[j * LCD_B + i], z, (int)(a * 32));
    }
  tft.neu(xa, ya, xe - xa + 1, ye - ya + 1);
}
static void bgGlut(int cx, int cy, int r, bool frueh) {       // ball of fire: white at first, then yellow inside and orange outside; its edge fades
  const int xa = max(0, cx - r), xe = min(LCD_B - 1, cx + r), ya = max(0, cy - r), ye = min(LCD_H - 1, cy + r);
  if (r < 1 || xa > xe || ya > ye) return;
  uint16_t *p = tft.getBuffer();
  for (int j = ya; j <= ye; j++)
    for (int i = xa; i <= xe; i++) {
      const float t = sqrtf((i - cx) * (i - cx) + (j - cy) * (j - cy)) / (r + 0.5f);
      if (t >= 1) continue;
      const uint16_t f = frueh ? 0xFFFF : t < 0.45f ? sbMisch565(rgb565(255, 250, 200), rgb565(255, 225, 70), (int)(t * 71)) : sbMisch565(rgb565(255, 225, 70), rgb565(250, 110, 20), (int)((t - 0.45f) * 58));
      p[j * LCD_B + i] = sbMisch565(p[j * LCD_B + i], f, min(32, (int)((1 - t) * 128)));
    }
  tft.neu(xa, ya, xe - xa + 1, ye - ya + 1);
}

static void bgZelleMalen(int c, int r) {
  const BgZelle &z = bgZ[r][c];
  const int x = bgZx(c), y = bgZy(r), ganz = BG_STOFF[z.art].leben;
  if (!z.art) return;
  bgKachel(z.art, x, y, c, r, z.leben >= ganz ? 0 : z.leben * 2 <= ganz ? 2 : 1);
  if (z.brand) {
    int h = 5 + bgWurf(3);
    tft.fillTriangle(x, y + 7, x + 7, y + 7, x + 2 + bgWurf(4), y + 7 - h, rgb565(255, 130, 20));
    tft.fillRect(x + 3, y + 5, 2, 3, rgb565(255, 235, 90));
  }
}

// Restore background and building in this rectangle
static void bgGrund(int x, int y, int b, int h) {
  int x1 = min(x + b, (int)LCD_B), y1 = min(y + h, (int)LCD_H);
  x = max(x, 0);
  y = max(y, 0);
  if (x >= x1 || y >= y1) return;
  for (int yy = y; yy < y1; yy++) tft.zeile(x, yy, bgHg + yy * LCD_B + x, x1 - x);
  int c0 = max(bgSpalte(x), 0), c1 = min(bgSpalte(x1 - 1), BG_SP - 1);
  int r0 = max(bgZeile(y1 - 1), 0), r1 = min(bgZeile(y), BG_ZL - 1);
  for (int r = r0; r <= r1; r++)
    for (int c = c0; c <= c1; c++) if (bgZ[r][c].art) bgZelleMalen(c, r);
}
static void bgZelleNeu(int c, int r) { bgGrund(bgZx(c), bgZy(r), BG_Z, BG_Z); bgNeu = true; }

static const SbF BG_RAND = { 0.55f, 0.62f, 0.9f };            // edge of the glass panels
static uint8_t bgLandArt = 0;
static float   bgHuegel[2][LCD_B];                            // top edge of the far and of the near hills per column
static void bgLandTeil(int y0, int y1) {                     // rows of the landscape, straight into the picture
  static const uint8_t F[5][5][3] = {        // sky top, sky bottom, hills, ground, soil
    { { 70, 150, 240 }, { 190, 225, 250 }, { 110, 180, 90 },  { 80, 170, 60 },   { 110, 75, 40 } },     // day
    { { 70, 60, 140 },  { 255, 160, 90 },  { 120, 80, 100 },  { 90, 120, 60 },   { 90, 60, 40 } },      // evening
    { { 120, 170, 220 }, { 225, 235, 245 }, { 200, 215, 230 }, { 245, 248, 255 }, { 150, 165, 185 } },  // snow
    { { 80, 170, 230 }, { 250, 225, 170 }, { 225, 180, 100 }, { 235, 195, 115 }, { 190, 145, 80 } },    // desert
    { { 8, 10, 40 },    { 40, 50, 110 },   { 25, 45, 60 },    { 30, 75, 45 },    { 45, 32, 24 } } };    // night
  static const int16_t WOLKE[3][3] = { { 100, 70, 10 }, { 182, 92, 10 }, { 12, 120, 7 } };               // clouds: x, y, size in tenths
  const int art = bgLandArt;
  SbF f[5];
  for (int i = 0; i < 5; i++) f[i] = { F[art][i][0] / 255.0f, F[art][i][1] / 255.0f, F[art][i][2] / 255.0f };
  const SbF sonne = art == 1 ? SbF{ 1, 0.8f, 0.36f } : SbF{ 1, 0.93f, 0.45f }, weiss = art == 1 ? SbF{ 1, 0.8f, 0.67f } : SbF{ 1, 1, 1 };
  const SbF fern = sbMix(f[2], f[1], 0.5f);
  uint16_t *p = tft.getBuffer();
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < LCD_B; x++) {
      SbF c;
      if (y >= BG_BODEN) {                                   // grass with blades of different length, below it soil with stones
        const int tief = y - BG_BODEN;
        const float n = sbWeich(x * 0.31f, y * 0.43f), halm = 6 + 3 * sbWeich(x * 1.7f, 9.5f);
        if (tief < halm) c = f[3] * ((1.12f - 0.3f * tief / halm) * (0.9f + 0.2f * n));
        else c = f[4] * ((0.8f + 0.34f * n) * (1 - 0.3f * sbG((tief - 8) / 34.0f)) * (sbWeich(x * 0.23f + 40, y * 0.29f) > 0.8f ? 1.25f : 1.0f));
      } else {
        const float t = y / (float)BG_BODEN;
        c = sbMix(f[0], f[1], t * t * (3 - 2 * t));
        if (art == 4) {                                      // moon
          const float d1 = sqrtf((x - 62) * (x - 62) + (y - 78) * (y - 78)), d2 = sqrtf((x - 68) * (x - 68) + (y - 74) * (y - 74));
          c = c + SbF{ 0.5f, 0.5f, 0.42f } * (0.22f / (1 + d1 * d1 / 500));
          c = sbMix(c, { 0.98f, 0.96f, 0.82f }, sbG(13.5f - d1) * (1 - sbG(11.5f - d2)));
        } else {                                             // sun with its glow, clouds: three round tops on a flat base
          const float d = sqrtf((x - 58) * (x - 58) + (y - 80) * (y - 80)), g = 1 / (1 + d * d / 700);
          c = c + sonne * (0.42f * g * g);
          c = sbMix(c, sbMix(sonne, SB_WEISS, 0.35f * sbG(1 - d / 13)), sbG(13.5f - d));
          for (auto &w : WOLKE) {
            const float s = w[2] / 10.0f, u = (x - w[0]) / s, v = (y - w[1]) / s;
            if (u < -10 || u > 33 || v < -16 || v > 11) continue;
            float dd = min(min(sqrtf(u * u + v * v) - 8, sqrtf((u - 11) * (u - 11) + (v + 4) * (v + 4)) - 10), sqrtf((u - 23) * (u - 23) + v * v) - 8);
            if (u >= 0 && u <= 24 && v >= 0) dd = min(dd, v - 9);
            if (v > 9) dd = max(dd, v - 9);
            const float a = sbG(0.5f - dd * s);
            if (a > 0) c = sbMix(c, sbMix(weiss, weiss * SbF{ 0.8f, 0.86f, 0.95f }, sbG((v + 10) / 19)), a * 0.96f);
          }
        }
        const float h1 = bgHuegel[0][x], h2 = bgHuegel[1][x];  // hills, the far ones hazy
        c = sbMix(c, fern * (1.05f - 0.2f * sbG((y - h1) / 30)), sbG(y - h1 + 0.5f));
        c = sbMix(c, f[2] * (1.1f - 0.28f * sbG((y - h2) / 22)), sbG(y - h2 + 0.5f));
      }
      p[y * LCD_B + x] = sbPacke((int)(sbG(c.r) * 250), (int)(sbG(c.g) * 250), (int)(sbG(c.b) * 250), x, y);
    }
}

// Sky, hills and ground, different per level, and the glass of the two panels; kept in bgHg
static void bgLandschaft() {
  sbDreh = 0; sbKlippY = LCD_H;
  bgLandArt = (bgStufe - 1) % 5;
  if (sbStart()) {
    for (int x = 0; x < LCD_B; x++) {
      bgHuegel[0][x] = BG_BODEN - (20 + 11 * sinf(x * 0.021f + 1 + bgLandArt) + 5 * sinf(x * 0.052f + 2));
      bgHuegel[1][x] = BG_BODEN - (9 + 8 * sinf(x * 0.034f + 4 + bgLandArt * 2) + 3 * sinf(x * 0.083f));
    }
    beideKerne([](bool oben) { bgLandTeil(oben ? 0 : LCD_H / 2, oben ? LCD_H / 2 : LCD_H); });
    if (bgLandArt == 4) {                                    // stars
      uint16_t *p = tft.getBuffer();
      for (int i = 0; i < 34; i++) {
        const int x = (i * 71 + 13) % (LCD_B - 2) + 1, y = 50 + (i * 37) % 130;
        if (y > bgHuegel[0][x] - 3) continue;
        p[y * LCD_B + x] = sbMisch565(p[y * LCD_B + x], 0xFFFF, 18 + (i * 5) % 14);
        if (i % 3 == 0) for (int k : { -1, 1, -LCD_B, LCD_B }) p[y * LCD_B + x + k] = sbMisch565(p[y * LCD_B + x + k], 0xFFFF, 8);
      }
    }
    tft.ganzNeu();
  } else tft.fillScreen(rgb565(60, 110, 170));
  // Catapult frame and wheels
  const SbF HOLZ = { 0.55f, 0.35f, 0.16f };
  const int X = BG_KAT_X;
  bgHolz(X - 21, 225.5f, X + 19, 225.5f, 7, HOLZ);
  bgHolz(X - 10, 224, X - 1, 206, 5, HOLZ);
  bgHolz(X + 10, 224, X + 1, 206, 5, HOLZ);
  for (int k = 0; k < 2; k++) {
    bgScheibe(X - 18 + k * 34, 230, 7, rgb565(78, 46, 18));
    bgScheibe(X - 18 + k * 34, 230, 4.5f, rgb565(150, 96, 44));
    bgScheibe(X - 18 + k * 34, 230, 1.6f, rgb565(60, 36, 14));
  }
  sbGlas(22, 5, 196, 41, 9, BG_RAND);                        // glass of the two panels
  sbGlas(28, 254, 184, 16, 7, BG_RAND);
  sbAltN = 0;
  memcpy(bgHg, tft.getBuffer(), LCD_B * LCD_H * 2);
  bgSpurN = 0;
}

static void bgSpurWeg() {
  for (int i = bgSpurN - 1; i >= 0; i--) {
    uint16_t *p = bgHg + bgSpur[i].y * LCD_B + bgSpur[i].x;
    p[0] = bgSpur[i].c[0]; p[1] = bgSpur[i].c[1]; p[LCD_B] = bgSpur[i].c[2]; p[LCD_B + 1] = bgSpur[i].c[3];
    bgGrund(bgSpur[i].x, bgSpur[i].y, 2, 2);
  }
  bgSpurN = 0;
}
static void bgSpurDazu(int x, int y) {
  if (bgSpurN >= BG_SPUR_N || x < 0 || y < 48 || x > LCD_B - 2 || y >= BG_BODEN - 2) return;
  uint16_t *p = bgHg + y * LCD_B + x;
  bgSpur[bgSpurN++] = { (int16_t)x, (int16_t)y, { p[0], p[1], p[LCD_B], p[LCD_B + 1] } };
  p[0] = p[1] = p[LCD_B] = p[LCD_B + 1] = ST77XX_WHITE;
  bgGrund(x, y, 2, 2);
}

// One sample of a ball, x and y from its middle in the small size. BM_N = one of the three stones after they part
static SbFA bgKugelFarbe(int art, float x, float y) {
  static const SbF NIX = { 0, 0, 0 }, GH = { 0.8f, 0.8f, 0.83f }, GD = { 0.36f, 0.36f, 0.4f };
  auto kugel = [&](float cx, float cy, float r, SbF hell, SbF dunkel, float glanz) -> SbFA {      // ball lit from the top left with a highlight
    const float dx = x - cx, dy = y - cy, d = sqrtf(dx * dx + dy * dy);
    if (d > r) return { NIX, 0 };
    SbF c = sbMix(hell, dunkel, sbG(0.28f + 0.5f * (dx + dy) / r));
    const float g = ((dx + r * 0.38f) * (dx + r * 0.38f) + (dy + r * 0.38f) * (dy + r * 0.38f)) / (r * r * 0.09f);
    if (g < 1) c = sbMix(c, SB_WEISS, glanz * (1 - g));
    return { d > r - 0.7f ? c * 0.72f : c, 1 };
  };
  switch (art) {
    case BM_BOMBE: {
      const float f = (x - 3.8f) * (x - 3.8f) + (y + 9.6f) * (y + 9.6f);       // spark at the end of the fuse, then ball, neck and fuse
      if (f < 2.2f) return { f < 0.7f ? SbF{ 1, 0.95f, 0.6f } : SbF{ 1, 0.55f, 0.1f }, 1 };
      const SbFA k = kugel(0, 0, 6.3f, { 0.3f, 0.3f, 0.38f }, { 0.04f, 0.04f, 0.07f }, 0.9f);
      if (k.a > 0) return k;
      if (fabsf(x) < 1.7f && y > -7.6f && y < -5.4f) return { { 0.3f, 0.3f, 0.36f }, 1 };
      if (y <= -7.4f && y > -9.8f && fabsf(x - (-7.4f - y) * 1.5f) < 0.75f) return { { 0.8f, 0.64f, 0.4f }, 1 };
      return { NIX, 0 };
    }
    case BM_DREI: {
      SbFA k = kugel(0, -3, 4.2f, GH * 1.1f, GD * 1.15f, 0.5f);
      if (k.a <= 0) k = kugel(-4, 3, 4.2f, GH * 0.9f, GD, 0.4f);
      if (k.a <= 0) k = kugel(4, 3, 4.2f, GH * 0.9f, GD, 0.4f);
      return k;
    }
    case BM_FEUER: {
      if (x * x + (y - 1) * (y - 1) > 40 && !sbImDreieck(x, y, -5.2f, -1, 5.2f, -1, 1, -9.8f) && !sbImDreieck(x, y, -5.8f, 1, -1, -2, -4.6f, -6.5f)) return { NIX, 0 };
      const float heiss = sbG(1 - sqrtf(x * x + (y - 2.2f) * (y - 2.2f)) / 6.5f);       // 1 in the middle of the glow
      return { heiss > 0.55f ? sbMix(SbF{ 1, 0.75f, 0.15f }, SbF{ 1, 0.97f, 0.7f }, (heiss - 0.55f) / 0.45f) : sbMix(SbF{ 0.9f, 0.16f, 0.05f }, SbF{ 1, 0.5f, 0.1f }, heiss / 0.55f), 1 };
    }
    case BM_RIESE: return kugel(0, 0, 10.4f, { 0.52f, 0.54f, 0.63f }, { 0.13f, 0.14f, 0.18f }, 0.8f);
    case BM_N: return kugel(0, 0, 4.3f, GH, GD, 0.5f);
    default: {
      SbFA k = kugel(0, 0, 5.6f, GH, GD, 0.45f);
      if (k.a > 0 && ((x - 1.8f) * (x - 1.8f) + (y - 1.4f) * (y - 1.4f) < 0.8f || (x + 1.4f) * (x + 1.4f) + (y - 2.7f) * (y - 2.7f) < 0.4f)) k.c = k.c * 0.72f;
      return k;
    }
  }
}
static const SbSprite &bgKugelBild(int art, bool gross) {      // painted at first use: small for flight and display, large for the panel
  static const float MASS[BM_N] = { 4.6f, 4.2f, 4.0f, 4.0f, 3.6f };
  static SbSprite klein[BM_N + 1], grosse[BM_N];
  SbSprite &s = gross ? grosse[art] : klein[art];
  if (!s.px) {
    if (gross) sbSpriteFein(s, 91, 91, 2, [&](float x, float y) { return bgKugelFarbe(art, (x - 45.5f) / MASS[art], (y - 45.5f) / MASS[art]); });
    else sbSpriteFein(s, 23, 23, 3, [&](float x, float y) { return bgKugelFarbe(art, x - 11.5f, y - 11.5f); });
  }
  return s;
}
static void bgKugelMalen(uint8_t art, int x, int y, bool klein = false) {
  const SbSprite &s = bgKugelBild(klein && art == BM_DREI ? BM_N : art, false);
  if (s.px) bgBildMalen(s, x - 11, y - 11);
  else tft.fillCircle(x, y, 5, rgb565(130, 130, 136));
}
// The chosen ammunition, large
static void bgKugelGross(uint8_t art, int x, int y, uint32_t ms) {
  const int f = ms / 90 % 3;
  bgBildMalen(bgKugelBild(art, true), x - 45 + (art == BM_FEUER ? f - 1 : 0), y - 45);
  if (art == BM_BOMBE) for (int i = 0; i < 4; i++) tft.fillRect(x + 15 + (i % 2 ? 9 + f : -9 - f), y - 41 + (i / 2 ? 7 : -5 - f), 2, 2, ST77XX_WHITE);
}
static int bgKugelR(uint8_t art) { return art == BM_RIESE ? 10 : art == BM_BOMBE || art == BM_FEUER ? 10 : 8; }

// ---- Ammunition and progress on top, power below
static void bgHud() {
  bgGrund(17, 0, 206, 51);
  tft.fillCircle(29, 20, 4, ST77XX_RED);
  for (int k = 0; k < BM_N; k++) {
    int x = 36 + k * 29;
    bool leer = k != BM_STEIN && !bgVorrat[k];
    tft.fillRoundRect(x, 7, 27, 29, 5, leer ? 0x18C3 : rgb565(150, 190, 220));
    if (k == bgMun) for (int i = 0; i < 2; i++) tft.drawRoundRect(x + i, 7 + i, 27 - 2 * i, 29 - 2 * i, 5 - i, rgb565(255, 220, 40));
    if (leer) continue;
    bgKugelMalen(k, x + 13, 20);
    for (int i = 0; i < bgVorrat[k] && i < 5; i++) tft.fillRect(x + 5 + i * 4, 31, 3, 3, ST77XX_RED);
  }
  char z[8];
  snprintf(z, sizeof(z), "%u", bgStufe);
  textMitte(z, 199, 27, &FreeSansBold9pt7b, ST77XX_WHITE);
  int weg = 100 - 100 * bgSteht / max((int)bgGanz, 1), b = min(weg, BG_ZIEL) * 180 / BG_ZIEL;
  tft.fillRect(30, 39, 180, 4, 0x39E7);
  tft.fillRect(30, 39, b, 4, b >= 180 ? ST77XX_GREEN : rgb565(255, 170, 30));
}
static void bgBalken() {
  bgGrund(23, 249, 194, 26);
  tft.fillCircle(38, 262, 4, ST77XX_GREEN);
  int n = bgSpannt ? (int)(bgKraft * 20 + 0.5f) : 0;
  for (int i = 0; i < 20; i++)
    tft.fillRect(48 + i * 8, 258, 6, 8, i >= n ? 0x2945 : i < 10 ? rgb565(60 + i * 19, 210, 40) : rgb565(250, 210 - (i - 10) * 20, 30));
  if (bgMarke) tft.fillRect(47 + (bgMarke - 1) * 158 / 1000, 255, 2, 14, ST77XX_WHITE);
}



static void bgMerke(int x, int y, int b, int h) {
  if (bgAltN < (int)(sizeof(bgAlt) / sizeof(bgAlt[0]))) bgAlt[bgAltN++] = { (int16_t)x, (int16_t)y, (int16_t)b, (int16_t)h };
}

static void bgArmMalen(uint32_t jetzt) {
  float a = 150;                                             // degrees from the right, 90 = upright
  if (bgSpannt) a = 150 + 40 * bgKraft;
  else if (jetzt - bgWurfSeit < 260) a = 75;
  else if (bgPhase == BG_FLUG) a = 100;
  float b = a * PI / 180;
  const int X = BG_KAT_X;
  int x = X + (int)(BG_ARM * cosf(b)), y = 212 - (int)(BG_ARM * sinf(b));
  bgHolz(X, 212, x, y, 5, { 0.7f, 0.46f, 0.23f });
  bgScheibe(X, 212, 3, rgb565(60, 40, 20));
  bgScheibe(x, y, 5, rgb565(110, 66, 28));
  bgScheibe(x - 1, y - 1, 2.5f, rgb565(150, 96, 46), 18, 2);
  bgMerke(min(x, X) - 7, min(y, 212) - 7, abs(x - X) + 15, abs(y - 212) + 15);
  if (bgPhase == BG_FLUG && jetzt - bgWurfSeit < 400) return;
  if (bgPhase <= BG_FLUG) {
    bgKugelMalen(bgMun, x, y - 5);
    int r = bgKugelR(bgMun) + 1;
    bgMerke(x - r, y - 5 - r, 2 * r + 1, 2 * r + 1);
  }
}

static void bgPunkteMalen() {
  if ((bgPhase != BG_ZIELEN && bgPhase != BG_FLUG) || bgLupe) return;
  float k = bgSpannt ? bgKraft : 0.45f, v = BG_V0 + (BG_V1 - BG_V0) * k;
  float vx = v * cosf(BG_WINKEL[bgWinkel]), vy = v * sinf(BG_WINKEL[bgWinkel]);
  for (int i = 1; i <= 5; i++) {
    float t = i * 0.065f;
    int x = BG_KUGEL_X + (int)(vx * t), y = BG_KUGEL_Y - (int)(vy * t - BG_G / 2 * t * t), r = i == 5 ? 4 : 2;
    bgScheibe(x, y, r + 1, rgb565(20, 24, 40), 22);
    bgScheibe(x, y, r, ST77XX_WHITE);
    bgMerke(x - r - 1, y - r - 1, 2 * r + 3, 2 * r + 3);
  }
}

static void bgBewegtesMalen(uint32_t jetzt) {
  bgPunkteMalen();
  bgArmMalen(jetzt);
  for (auto &b : bgBrocken) {
    if (!b.da) continue;
    int x = (int)b.x, y = (int)b.y;
    bgKachel(b.art, x, y, (int)(&b - bgBrocken), 0, 0);
    bgMerke(x, y, BG_Z, BG_Z);
  }
  for (auto &s : bgStaub) {
    if (!s.da) continue;
    bgScheibe(s.x + s.gr * 0.5f, s.y + s.gr * 0.5f, s.gr * 0.7f, s.farbe, 24, s.gr * 0.7f + 0.5f);
    bgMerke((int)s.x - 2, (int)s.y - 2, s.gr + 5, s.gr + 5);
  }
  for (auto &k : bgKnall) {
    if (!k.da) continue;
    int d = bgUhr - k.seit, r = k.r * min(d + 60, 200) / 200;
    bgGlut(k.x, k.y, r, d < 90);
    if (d >= 90 && bgLupe)
      for (int i = 0; i < 8; i++) {
        float w = i * PI / 4 + 0.3f;
        bgScheibe(k.x + r * 0.8f * cosf(w), k.y + r * 0.8f * sinf(w), r / 5.0f, rgb565(255, 110, 20), 26, 2);
      }
    bgMerke(k.x - r - r / 5 - 2, k.y - r - r / 5 - 2, 2 * r + 2 * (r / 5) + 5, 2 * r + 2 * (r / 5) + 5);
  }
  for (auto &k : bgKugel) {
    if (!k.da) continue;
    int r = bgKugelR(k.art) + 1;
    bgKugelMalen(k.art, (int)k.x, (int)k.y, k.geteilt);
    bgMerke((int)k.x - r, (int)k.y - r, 2 * r + 1, 2 * r + 1);
  }
  if (bgGrossBis) {
    tft.fillRoundRect(72, 66, 96, 96, 16, rgb565(24, 30, 48));
    for (int i = 0; i < 2; i++) tft.drawRoundRect(72 + i, 66 + i, 96 - 2 * i, 96 - 2 * i, 16 - i, rgb565(255, 220, 40));
    bgKugelGross(bgMun, MITTE_X, 114, jetzt);
    bgMerke(72, 66, 96, 96);
  }
}

static void bgAltesWeg() {
  for (int i = 0; i < bgAltN; i++) {
    bgGrund(bgAlt[i].x, bgAlt[i].y, bgAlt[i].b, bgAlt[i].h);
    if (bgAlt[i].y < 46) bgHudNeu = true;
  }
  bgAltN = 0;
}

static void bgTafelMalen(bool start) {
  if (start) sbStartTafel(bgRekord > 1 ? bgRekord : 0, BG_RAND);
  else {
    char z[8];
    snprintf(z, sizeof(z), "%u", bgSchuesse);
    sbGlas(30, 40, 180, 196, 20, BG_RAND, 0.76f);
    sbText(z, 120, 72, 24, { 1, 1, 0.9f }, { 1, 0.75f, 0.2f }, { 1, 0.4f, 0.05f });
    sbText(bgSchuesse == 1 ? "TRY" : "TRIES", 120, 107, 11, { 1, 0.95f, 0.7f }, { 1, 0.7f, 0.25f }, { 0.6f, 0.3f, 0.05f });
    startKnopf(MITTE_X, ENDE_Y);
  }
  sbAltN = 0;
}

static void bgAllesMalen() {
  bgLandschaft();
  bgGrund(0, 0, LCD_B, LCD_H);
  bgAltN = 0;
  bgBewegtesMalen(millis());
  bgHud();
  bgBalken();
}

// ---- Damage
static void bgStaubNeu(float x, float y, float vx, float vy, uint8_t gr, uint16_t farbe, uint32_t ms) {
  for (auto &s : bgStaub) if (!s.da) { s = { true, x, y, vx, vy, gr, farbe, bgUhr + ms }; return; }
}
static void bgStaubWolke(float x, float y, int n, uint16_t farbe) {
  for (int i = 0; i < n; i++) bgStaubNeu(x, y, bgWurff(-60, 60), bgWurff(-90, 10), 2 + bgWurf(3), farbe, 300 + bgWurf(300));
}
static void bgBrockenNeu(int c, int r, uint8_t art, float vx, float vy) {
  for (auto &b : bgBrocken)
    if (!b.da) { b = { true, art, (float)bgZx(c), (float)bgZy(r), vx, vy }; return; }
}
static void bgKnallNeu(int x, int y, int r) {
  for (auto &k : bgKnall) if (!k.da) { k = { true, (int16_t)x, (int16_t)y, (uint8_t)r, bgUhr }; return; }
}

static void bgRaus(int c, int r, float vx, float vy, bool fliegt) {  // Take a block out of the building
  uint8_t art = bgZ[r][c].art;
  if (!art) return;
  if (art != BA_SCHUTT && art != BA_FAHNE && bgSteht) { bgSteht--; bgHudNeu = true; }
  bgZ[r][c] = {};
  bgPruefen = true;
  bgZelleNeu(c, r);
  if (art == BA_KISTE && bgPhase != BG_FERTIG) {
    if (bgVorrat[BM_RIESE] < 5) bgVorrat[BM_RIESE]++;
    bgHudNeu = true;
    for (int i = 0; i < 8; i++) bgStaubNeu(bgZx(c), bgZy(r), bgWurff(-90, 90), bgWurff(-150, -40), 3, rgb565(255, 215, 40), 600);
    return;
  }
  if (fliegt) bgBrockenNeu(c, r, art, vx, vy);
  else bgStaubWolke(bgZx(c) + 4, bgZy(r) + 4, 2, rgb565(190, 180, 165));
}

// Damage a block, true if it is gone
static bool bgSchlag(int c, int r, int schaden, float vx, float vy) {
  if (!bgFest(c, r) || schaden <= 0) return false;
  BgZelle &z = bgZ[r][c];
  if (z.leben > schaden) { z.leben -= schaden; bgZelleNeu(c, r); return false; }
  bgRaus(c, r, vx, vy, bgWurf(100) < 60);
  return true;
}

static void bgExplosion(float x, float y, float weit, float stark) {
  int cx = bgSpalte(x), cy = bgZeile(y), n = (int)weit + 1;
  for (int r = cy - n; r <= cy + n; r++)
    for (int c = cx - n; c <= cx + n; c++) {
      float dx = bgZx(c) + 4 - x, dy = bgZy(r) + 4 - y, d = sqrtf(dx * dx + dy * dy) / BG_Z;
      if (d > weit) continue;
      float s = 190 / (d + 1) / BG_Z;
      bgSchlag(c, r, (int)(stark * (1 - d / (weit + 0.6f)) + 0.6f), dx * s, dy * s - 60);
    }
  bgKnallNeu((int)x, (int)y, (int)(weit * BG_Z));
  bgTon(BURG_TON_KNALL, 3);
  rennPhase = 11;
  rennSeit = millis();
}

static void bgZuenden(int c, int r) {
  if (bgFest(c, r) && BG_STOFF[bgZ[r][c].art].brennt && !bgZ[r][c].brand) bgZ[r][c].brand = 26 + bgWurf(22);
}

static void bgStatik() {
  static uint8_t w[BG_ZL][BG_SP];
  bgPruefen = false;
  bgTraeger(w);
  int n = 0;
  for (int r = 0; r < BG_ZL; r++)
    for (int c = 0; c < BG_SP; c++)
      if (bgZ[r][c].art && w[r][c] > BG_STOFF[bgZ[r][c].art].haengt) { bgRaus(c, r, 0, 0, true); n++; }
  bgPruefen = false;
  if (n >= 8) bgTon(BURG_TON_EINSTURZ, 2);
}

// ---- Zoom and slow motion
static void bgLupeWeg() {
  bgLupe = BL_AUS;
  bgTempo = 1;
  tft.lupeAus();
}

// Will the ball hit within BG_LUPE_VOR ms?
static bool bgTrifftBald(const BgKugel &k, float &x, float &y) {
  const int R = k.art == BM_RIESE ? 9 : k.geteilt ? 3 : 5;
  float vy = k.vy;
  x = k.x;
  y = k.y;
  for (int i = 0; i < BG_LUPE_VOR / 8; i++) {
    vy += BG_G * 0.008f;
    x += k.vx * 0.008f;
    y += vy * 0.008f;
    if (bgFest(bgSpalte(x), bgZeile(y)) || bgFest(bgSpalte(x + (k.vx > 0 ? R : -R)), bgZeile(y)) || bgFest(bgSpalte(x), bgZeile(y + R))) return true;
    if (y + R >= BG_BODEN) return k.art == BM_BOMBE && x > BG_X0 - 30;
  }
  return false;
}

static void bgLupeStart(uint8_t art, float x, float y) {
  if (bgLupe || bgLupeSchuss || bgPhase != BG_FLUG) return;
  bgLupe = BL_REIN;
  bgLupeKurz = !bgLupeErst && (art == BM_STEIN || art == BM_DREI);
  bgLupeSchuss = true;
  bgLupeErst = bgLupeTraf = false;
  bgLupeSeit = millis();
  bgLupeBis = bgLupeSeit + 1100;
  bgLupeX = x;
  bgLupeY = y;
}

static void bgLupeSuchen() {
  float x, y;
  if (bgLupe || bgLupeSchuss || bgPhase != BG_FLUG) return;
  for (auto &k : bgKugel) if (k.da && bgTrifftBald(k, x, y)) { bgLupeStart(k.art, x, y); return; }
}

static void bgLupeTreffer(uint8_t art, float x, float y) {
  uint32_t jetzt = millis();
  if (art == BM_RIESE) bgWackelSeit = jetzt;
  bgLupeStart(art, x, y);
  if (!bgLupe || bgLupe == BL_RAUS || bgLupeTraf) return;
  bgLupeTraf = true;
  bgLupeBis = jetzt + (bgLupeKurz ? BG_LUPE_KURZ : BG_LUPE_HALT) + (art == BM_FEUER ? 300 : 0);
}

static void bgLupeWeiter(uint32_t jetzt) {
  if (!bgLupe) return;
  float t = 1;                                               // 0 = whole picture, 1 = close
  if (bgLupe == BL_REIN) {
    t = (jetzt - bgLupeSeit) / (float)BG_LUPE_REIN;
    if (t >= 1) { t = 1; bgLupe = BL_HALT; }
    bgTempo = 1 - (1 - BG_ZEITLUPE) * t;
    t = t * t * (3 - 2 * t);
  } else if (bgLupe == BL_HALT && (int32_t)(jetzt - bgLupeBis) >= 0) {
    bgLupe = BL_RAUS;
    bgLupeSeit = jetzt;
  } else if (bgLupe == BL_RAUS) {
    t = 1 - (jetzt - bgLupeSeit) / (float)BG_LUPE_RAUS;
    if (t <= 0) { bgLupeWeg(); return; }
    bgTempo = 1 - (1 - BG_ZEITLUPE) * t;
  }
  if (bgKugel[0].da && bgKugel[0].art == BM_RIESE) {
    bgLupeX += (bgKugel[0].x - bgLupeX) * 0.2f;
    bgLupeY += (bgKugel[0].y - bgLupeY) * 0.2f;
  }
  int w = 0, wd = jetzt - bgWackelSeit;
  if (bgWackelSeit && wd < 400) w = 5 * (400 - wd) / 400 + 1;
  tft.lupe(1 + (BG_LUPE - 1) * t, (int)bgLupeX + (w ? bgWurf(2 * w + 1) - w : 0), (int)bgLupeY + (w ? bgWurf(2 * w + 1) - w : 0), BG_LUPE_Y0, BG_LUPE_Y1);
}

// Trails: fire and fuse
static void bgSchweif(const BgKugel &k) {
  if (bgWurf(100) >= 100 * bgTempo) return;
  if (k.art == BM_FEUER)
    for (int i = 0; i < 2; i++)
      bgStaubNeu(k.x + bgWurf(9) - 5, k.y + bgWurf(9) - 5, k.vx * 0.15f + bgWurff(-20, 20), k.vy * 0.15f - bgWurff(10, 50), 3 + bgWurf(3),
                 bgWurf(2) ? rgb565(255, 90, 20) : rgb565(255, 200, 50), 180 + bgWurf(200));
  if (k.art == BM_BOMBE)
    bgStaubNeu(k.x + 4, k.y - 9, k.vx * 0.2f + bgWurff(-60, 60), bgWurff(-80, 0), 2, bgWurf(2) ? ST77XX_WHITE : rgb565(255, 210, 60), 150 + bgWurf(200));
}

// ---- Movement
static void bgKugelEnde(BgKugel &k) { k.da = false; }

static void bgKugelTrifft(BgKugel &k, int c, int r) {
  bgLupeTreffer(k.art, k.x, k.y);
  if (k.art == BM_BOMBE) { bgExplosion(k.x, k.y, 3.2f, 5); bgKugelEnde(k); return; }
  if (k.art == BM_FEUER) {
    for (int dr = -2; dr <= 2; dr++)
      for (int dc = -2; dc <= 2; dc++) if (dr * dr + dc * dc <= 5) bgZuenden(c + dc, r + dr);
    bgSchlag(c, r, 1, k.vx * 0.3f, -40);
    bgStaubWolke(k.x, k.y, 10, rgb565(255, 140, 30));
    bgTon(BURG_TON_TREFFER, 1);
    bgKugelEnde(k);
    return;
  }
  BgZelle &z = bgZ[r][c];
  float braucht = z.leben * BG_STOFF[z.art].kost;
  bgTon(BURG_TON_TREFFER, 1);
  if (k.schwung >= braucht) {
    k.schwung -= braucht;
    float br = 1 - 0.13f * braucht / (k.art == BM_RIESE ? 3 : 1);
    bgRaus(c, r, k.vx * bgWurff(0.3f, 0.7f), k.vy * 0.3f - bgWurff(10, 70), bgWurf(100) < 65);
    k.vx *= br;
    k.vy *= br;
    return;
  }
  for (int dr = -1; dr <= 1; dr++)
    for (int dc = -1; dc <= 1; dc++) bgSchlag(c + dc, r + dr, dr || dc ? 1 : max(1, (int)k.schwung), k.vx * 0.2f, -30);
  bgStaubWolke(k.x, k.y, 6, rgb565(170, 165, 160));
  bgKugelEnde(k);
}

static void bgKugelWeiter(BgKugel &k, float dt) {
  float v = sqrtf(k.vx * k.vx + k.vy * k.vy);
  int n = 1 + (int)(v * dt / 4);
  const int R = k.art == BM_RIESE ? 9 : k.geteilt ? 3 : 5;
  for (int i = 0; i < n && k.da; i++) {
    float d = dt / n;
    k.vy += BG_G * d;
    k.x += k.vx * d;
    k.y += k.vy * d;
    if (k.x > LCD_B + 14 || k.x < -14) { bgKugelEnde(k); return; }
    if (k.art == BM_DREI && !k.geteilt && k.vy > -20) {
      k.geteilt = true;
      for (int s = -1; s <= 1; s += 2)
        for (auto &m : bgKugel) if (!m.da) { m = k; m.vx *= 1 + 0.16f * s; m.vy -= 14 * s; break; }
    }
    if (k.y + R >= BG_BODEN) {
      if (k.art == BM_BOMBE) { bgLupeTreffer(k.art, k.x, k.y); bgExplosion(k.x, BG_BODEN - 6, 3.2f, 5); bgKugelEnde(k); return; }
      bgStaubWolke(k.x, BG_BODEN - 3, 3, rgb565(150, 120, 80));
      if (k.art == BM_FEUER || ++k.huepf > 2 || fabsf(k.vx) < 30) { bgKugelEnde(k); return; }
      k.y = BG_BODEN - R;
      k.vy *= -0.35f;
      k.vx *= 0.7f;
    }
    static const int8_t P[8][2] = { { 1, 0 }, { 0, 1 }, { 0, -1 }, { -1, 0 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
    for (int p = 0; p < 8 && k.da; p++) {                    // does the edge of the ball touch anything?
      float w = p < 4 ? R : R * 0.7f;
      int c = bgSpalte(k.x + P[p][0] * w), r = bgZeile(k.y + P[p][1] * w);
      if (bgFest(c, r)) bgKugelTrifft(k, c, r);
    }
  }
}

static void bgBrockenLandet(BgBrocken &b, int c, int r) {    // r = first free row above the landing spot
  b.da = false;
  if (b.vy > 110 && bgFest(c, r - 1) && bgZ[r - 1][c].art != BA_SCHUTT && bgWurf(100) < 45) bgSchlag(c, r - 1, 1, 0, 0);
  bool schutt = c >= 0 && c < BG_SP && r >= 0 && r < BG_ZL && bgPhase != BG_FERTIG && bgWurf(100) < 34 &&
                b.art != BA_STOFF && b.art != BA_FAHNE && b.art != BA_GLAS;
  while (schutt && r > 0 && !bgFest(c, r - 1)) r--;
  for (int s = -1; schutt && s <= 1; s += 2)
    if (c + s >= 0 && c + s < BG_SP && r >= 2 && !bgFest(c + s, r) && !bgFest(c + s, r - 1) && !bgFest(c + s, r - 2)) {
      c += s;
      while (r > 0 && !bgFest(c, r - 1)) r--;
      break;
    }
  if (schutt && !bgFest(c, r)) { bgSetzen(c, r, BA_SCHUTT); bgZelleNeu(c, r); return; }
  bgStaubWolke(b.x + 4, b.y + 4, 2, rgb565(180, 168, 150));
}

static void bgBrockenWeiter(BgBrocken &b, float dt) {
  for (int i = 0; i < 2 && b.da; i++) {
    float d = dt / 2;
    b.vy = min(b.vy + BG_G * 1.3f * d, 380.0f);
    b.x += b.vx * d;
    b.y += b.vy * d;
    if (b.x < -BG_Z || b.x > LCD_B) { b.da = false; return; }
    int c = bgSpalte(b.x + 4), r = bgZeile(b.y + 7);
    if (b.vx && bgFest(c, bgZeile(b.y + 3))) {
      if (fabsf(b.vx) > 130 && bgWurf(100) < 40) bgSchlag(c, bgZeile(b.y + 3), 1, b.vx * 0.3f, -20);
      b.x -= b.vx * d;
      b.vx *= -0.25f;
      c = bgSpalte(b.x + 4);
    }
    if (b.vy > 0 && (b.y + BG_Z >= BG_BODEN || bgFest(c, r))) {
      int f = max(r, 0);
      while (f < BG_ZL && bgFest(c, f)) f++;
      bgBrockenLandet(b, c, f);
    }
  }
}

static void bgFeuerWeiter() {
  for (int r = 0; r < BG_ZL; r++)
    for (int c = 0; c < BG_SP; c++) {
      BgZelle &z = bgZ[r][c];
      if (!z.brand) continue;
      if (--z.brand == 0) { bgRaus(c, r, 0, 0, false); continue; }
      if (z.brand == 12) {
        if (bgWurf(100) < 72) bgZuenden(c, r + 1);
        if (bgWurf(100) < 48) bgZuenden(c - 1, r);
        if (bgWurf(100) < 48) bgZuenden(c + 1, r);
        if (bgWurf(100) < 28) bgZuenden(c, r - 1);
      }
      if (z.brand % 3 == 0) bgZelleNeu(c, r);
    }
}

// ---- Flow
static void bgPhaseSetzen(uint8_t p) {
  bgPhase = p;
  bgSeit = millis();
  bgNeu = true;
  if (p == BG_TAFEL || p == BG_FERTIG || p == BG_ERGEBNIS) { rennPhase = 12; rennSeit = bgSeit; }
}

static void bgStufeLaden() {
  if (!bgHg) bgHg = (uint16_t *)ps_malloc(LCD_B * LCD_H * 2);
  for (auto &b : bgBrocken) b.da = false;
  for (auto &s : bgStaub) s.da = false;
  for (auto &k : bgKugel) k.da = false;
  for (auto &k : bgKnall) k.da = false;
  memcpy(bgVorrat, BG_VORRAT, sizeof(bgVorrat));
  bgMun = BM_STEIN;
  bgWinkel = 1;
  bgSchuesse = bgMarke = 0;
  bgSpannt = bgPruefen = false;
  bgKraft = 0;
  bgLupeWeg();
  bgLupeErst = true;
  bgGrossBis = bgWackelSeit = 0;
  bgBauen();
}

static void zeigeBurg() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  bgRekord = nvs.isKey("burgstufe") ? max((int)nvs.getUShort("burgstufe", 1), 1) : 1;
  bgStufe = 1;
  bgStufeLaden();
  if (!bgHg) { blitz(BLITZ_FEHLER); zeigePlayer(); return; }
  anzeige = ANZ_BURG;
  aktivSeit = millis();
  bgPhaseSetzen(BG_TAFEL);
  bgAllesMalen();
  bgTafelMalen(true);
  bgBild = millis();
  rennPolizei = 0;
  if (wecken) blkBlende(BLK_HELL);
}

static void bgStarten() {
  if (bgPhase == BG_ERGEBNIS) bgStufeLaden();
  bgPhaseSetzen(BG_ZIELEN);
  bgAllesMalen();
  rennPhase = 10;
  rennTempo = 0;
}

static void bgSpannen(bool tipp) {
  if (bgPhase != BG_ZIELEN || bgSpannt) return;
  bgSpannt = true;
  bgSpannTipp = tipp;
  bgSpannSeit = millis();
  bgKraft = 0;
  bgGrossBis = 0;
  rennPhase = 10;
}

static void bgSchuss() {
  bgSpannt = false;
  bgSchuesse++;
  bgLupeWeg();
  bgLupeSchuss = false;
  bgMarke = 1 + (int)(bgKraft * 1000);
  bgWurfSeit = millis();
  bgSpurWeg();
  bgSpurTakt = 0;
  float v = BG_V0 + (BG_V1 - BG_V0) * bgKraft, w = BG_WINKEL[bgWinkel];
  bgKugel[0] = { true, false, bgMun, 0, BG_KUGEL_X, BG_KUGEL_Y, v * cosf(w), -v * sinf(w),
                 bgMun == BM_RIESE ? 20 + v / 30 : bgMun == BM_DREI ? 2 + v / 80 : 3 + v / 50 };
  if (bgMun != BM_STEIN && !--bgVorrat[bgMun]) bgMun = BM_STEIN;
  bgHudNeu = true;
  bgPhaseSetzen(BG_FLUG);
  bgTon(BURG_TON_SCHUSS, 1);
  rennTempo = 0;
}

static void bgMunGross() {
  bgHudNeu = bgNeu = true;
  if (bgPhase == BG_ZIELEN && !bgLupe) bgGrossBis = millis() + BG_GROSS_MS;
}
static void bgMunWeiter() {
  if (bgSpannt) return;
  do bgMun = (bgMun + 1) % BM_N; while (bgMun != BM_STEIN && !bgVorrat[bgMun]);
  bgMunGross();
}

static void burgTaste(uint8_t neu) {
  if (bgPhase == BG_TAFEL) {
    if (neu & (T_GRUEN | T_ROT | T_WEISS)) bgStarten();
    return;
  }
  if (bgPhase == BG_ERGEBNIS) { if (millis() - bgSeit > 500 && (neu & (T_GRUEN | T_ROT | T_WEISS))) bgStarten(); return; }
  if (bgPhase == BG_FERTIG) return;
  if (bgPhase == BG_ZIELEN) bgLupeWeg();
  if (neu & T_GRUEN) bgSpannen(false);
  if (neu & T_ROT)   bgMunWeiter();
  if (neu & T_WEISS) { bgWinkel = (bgWinkel + 1) % 3; bgNeu = true; }
}

static void burgTipp(int x, int y) {
  if (bgPhase == BG_TAFEL) { bgStarten(); return; }
  if (bgPhase == BG_ERGEBNIS) { burgTaste(T_GRUEN); return; }
  if (bgPhase == BG_FERTIG) return;
  if (bgPhase == BG_ZIELEN) bgLupeWeg();
  if (y < 48) {                                              // Choose ammunition directly
    int k = (x - 36) / 29;
    if (!bgSpannt && x >= 36 && k < BM_N && (k == BM_STEIN || bgVorrat[k])) { bgMun = k; bgMunGross(); }
    return;
  }
  if (bgSpannt && bgSpannTipp) bgSchuss(); else bgSpannen(true);
}

static void bgGeschafft() {
  bgSpannt = false;
  logbuch.printf("Castle %u: %u shots\n", bgStufe, bgSchuesse);
  bgStufe = bgStufe < 999 ? bgStufe + 1 : 1;
  if (bgStufe > bgRekord) { bgRekord = bgStufe; nvs.putUShort("burgstufe", bgRekord); }
  bgPhaseSetzen(BG_FERTIG);
  aktivSeit = bgSeit;
}

static void burgUpdate() {
  if (anzeige != ANZ_BURG) { if (bgLupe) bgLupeWeg(); return; }
  uint32_t jetzt = millis();
  if (jetzt - bgBild < BG_BILD_MS) return;
  float dt = min(0.05f, (jetzt - bgBild) / 1000.0f) * bgTempo;
  bgBild = jetzt;
  if (bgPhase == BG_TAFEL || bgPhase == BG_ERGEBNIS) return;
  bgUhrRest += dt * 1000;
  bgUhr += (uint32_t)bgUhrRest;
  bgUhrRest -= (uint32_t)bgUhrRest;
  if (bgGrossBis) {
    bgNeu = true;
    if ((int32_t)(jetzt - bgGrossBis) >= 0) bgGrossBis = 0;
  }

  if (bgSpannt) {
    uint32_t t = (jetzt - bgSpannSeit) % (2 * BG_SPANN_MS);
    bgKraft = (t < BG_SPANN_MS ? t : 2 * BG_SPANN_MS - t) / (float)BG_SPANN_MS;
    rennTempo = (uint8_t)(255 * bgKraft);
    bgNeu = true;
    if (!bgSpannTipp && !(tastenJetzt & T_GRUEN)) bgSchuss();
  }
  if (rennPhase == 11 && jetzt - rennSeit > 500 && bgPhase != BG_FERTIG) rennPhase = 10;

  bool lebt = false;                                         // anything moving?
  bgLupeSuchen();
  for (auto &k : bgKugel) if (k.da) { bgKugelWeiter(k, dt); if (k.da) bgSchweif(k); lebt = true; }
  if (bgKugel[0].da && ++bgSpurTakt % (bgLupe ? 6 : 2) == 0) bgSpurDazu((int)bgKugel[0].x, (int)bgKugel[0].y);
  bgFeuerWeiter();
  if (bgPruefen) bgStatik();
  for (auto &b : bgBrocken) if (b.da) { bgBrockenWeiter(b, dt); lebt = true; }
  for (auto &s : bgStaub) {
    if (!s.da) continue;
    lebt = true;
    s.vy += 260 * dt;
    s.x += s.vx * dt;
    s.y += s.vy * dt;
    if ((int32_t)(bgUhr - s.bis) >= 0 || s.y > BG_BODEN + 4) s.da = false;
  }
  for (auto &k : bgKnall) if (k.da) {
    lebt = true;
    if (bgUhr - k.seit > (bgLupe ? 130 : 260)) {
      k.da = false;
      if (bgLupe) for (int i = 0; i < 12; i++) bgStaubNeu(k.x + bgWurf(k.r) - k.r / 2, k.y + bgWurf(k.r) - k.r / 2, bgWurff(-50, 50), bgWurff(-110, -20), 2 + bgWurf(4), i % 3 ? rgb565(90, 88, 92) : rgb565(255, 150, 40), 200 + bgWurf(250));
    }
  }
  if (bgPhase == BG_FLUG) {
    lebt = true;
    bool fliegt = false;
    for (auto &k : bgKugel) fliegt |= k.da;
    if (!fliegt && jetzt - bgWurfSeit > 450) bgPhaseSetzen(BG_ZIELEN);
  }
  bgLupeWeiter(jetzt);
  if (bgPhase <= BG_FLUG && 100 * (bgGanz - bgSteht) >= BG_ZIEL * bgGanz) bgGeschafft();
  if (bgPhase == BG_FERTIG) {
    lebt = true;
    static uint32_t naechster = 0;
    if ((int32_t)(jetzt - naechster) >= 0 && jetzt - bgSeit < 1500) {
      naechster = jetzt + 110;
      int n = 0, cx = -1, cy = 0;
      for (int r = 0; r < BG_ZL; r++)
        for (int c = 0; c < BG_SP; c++) if (bgZ[r][c].art && bgWurf(++n) == 0) { cx = c; cy = r; }
      if (cx >= 0) bgExplosion(bgZx(cx) + 4, bgZy(cy) + 4, 2.6f, 9);
    }
    if (jetzt - bgSeit > 1500)
      for (int r = 0; r < BG_ZL; r++) for (int c = 0; c < BG_SP; c++) if (bgZ[r][c].art) bgRaus(c, r, bgWurff(-60, 60), -40, true);
    if (jetzt - bgSeit > 2600) {
      bgLupeWeg();
      bgAltesWeg();
      if (bgHudNeu) bgHud();
      bgPhaseSetzen(BG_ERGEBNIS);
      bgBalken();
      bgTafelMalen(false);
      bgTonRang = 0;
      bgTon(BURG_TON_FERTIG, 9);
      bgHudNeu = false;
      return;
    }
  }
  if (!lebt && !bgNeu && !bgHudNeu) return;
  bgNeu = false;
  bgAltesWeg();
  bgBewegtesMalen(jetzt);
  for (int i = 0; i < bgAltN; i++) if (bgAlt[i].y < 46) bgHudNeu = true;
  if (bgHudNeu) { bgHud(); bgHudNeu = false; }
  bgBalken();
}
