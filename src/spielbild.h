// Paint tools for pinball, breakout and bike
//   canvas   8 bit per color, painted once on both cores
//   lights   what each lamp adds; canvas + lights = sbSchicht (RGB565, dithered)
//   frame    moving parts on top (sbBild, sbGlut ...), sbZurueck() restores from sbSchicht
// Light comes from the top left. Text is made of glowing strokes (SB_ZEICHEN).

#pragma once
#ifdef ESP32
#include "zweikern.h"
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

struct SbF { float r, g, b; };
static inline SbF operator+(SbF a, SbF b) { return { a.r + b.r, a.g + b.g, a.b + b.b }; }
static inline SbF operator*(SbF a, float k) { return { a.r * k, a.g * k, a.b * k }; }
static inline SbF operator*(SbF a, SbF b) { return { a.r * b.r, a.g * b.g, a.b * b.b }; }
static inline float sbG(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline float sbStufe(float a, float b, float v) { v = sbG((v - a) / (b - a)); return v * v * (3 - 2 * v); }
static inline SbF sbMix(SbF a, SbF b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
static constexpr SbF sbHex(uint32_t h) { return { (h >> 16 & 255) / 255.0f, (h >> 8 & 255) / 255.0f, (h & 255) / 255.0f }; }
static uint16_t sb565(SbF c) { return rgb565((int)(sbG(c.r) * 255), (int)(sbG(c.g) * 255), (int)(sbG(c.b) * 255)); }
static inline float sbHoch32(float v) { if (v <= 0) return 0; v *= v; v *= v; v *= v; v *= v; return v * v; }
static const SbF SB_WEISS = { 1, 1, 1 };

static uint32_t sbSaat = 1;
static float sbRnd() { sbSaat = sbSaat * 1664525u + 1013904223u; return (sbSaat >> 8) / 16777216.0f; }
static float sbZuf(float a, float b) { return a + (b - a) * (esp_random() >> 8) / 16777216.0f; }

// ---- Noise for fog, rock and water
static uint8_t *sbRausch = nullptr;                          // 64 x 64, repeats
static float sbWeich(float x, float y) {
  x += 640; y += 640;
  const int xi = (int)x, yi = (int)y;
  float u = x - xi, v = y - yi;
  u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
  const uint8_t *o = sbRausch + ((yi & 63) << 6), *n = sbRausch + ((yi + 1 & 63) << 6);
  const int a = xi & 63, b = xi + 1 & 63;
  const float p = o[a] + (o[b] - o[a]) * u, q = n[a] + (n[b] - n[a]) * u;
  return (p + (q - p) * v) * (1 / 255.0f);
}
static float sbWolke(float x, float y) {
  return 0.53f * sbWeich(x, y) + 0.27f * sbWeich(x * 2.1f + 7, y * 2.1f + 3) + 0.13f * sbWeich(x * 4.3f + 1, y * 4.3f + 9) + 0.07f * sbWeich(x * 8.7f + 5, y * 8.7f);
}
static float sbRisse(float x, float y) {                     // distance to the next cell edge, 0 = in the crack
  const int xi = (int)floorf(x), yi = (int)floorf(y);
  float d1 = 9, d2 = 9;
  for (int j = -1; j <= 1; j++)
    for (int i = -1; i <= 1; i++) {
      const int k = ((yi + j & 63) << 6) + (xi + i & 63);
      const float dx = xi + i + sbRausch[k] / 255.0f - x, dy = yi + j + sbRausch[k * 7 + 13 & 4095] / 255.0f - y, d = dx * dx + dy * dy;
      if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d;
    }
  return sqrtf(d2) - sqrtf(d1);
}

// ---- Materials: n = surface normal, z towards the viewer
static const float SB_LX = -0.48f, SB_LY = -0.62f, SB_LZ = 0.62f;
static const float SB_HX = -0.267f, SB_HY = -0.345f, SB_HZ = 0.900f;
static SbF sbPlastik(float nx, float ny, float nz, SbF f, float glanz = 0.9f) {
  const float d = max(0.0f, nx * SB_LX + ny * SB_LY + nz * SB_LZ), h = sbHoch32(nx * SB_HX + ny * SB_HY + nz * SB_HZ);
  const float k = 1 - nz, rand = k * k * k * max(0.0f, nx * 0.5f + ny * 0.7f + 0.2f);
  return f * (0.24f + 0.86f * d + 0.55f * rand) + SB_WEISS * (glanz * h * h + 0.16f * glanz * h);
}
static SbF sbChrom(float nx, float ny, float nz, SbF ton) {    // reflects sky, horizon, ground
  const float e = 2 * nz * (ny * 0.85f + nx * 0.5f);
  SbF c = e < 0 ? sbMix({ 0.62f, 0.68f, 0.78f }, SB_WEISS, sbStufe(0.05f, 0.75f, -e)) : sbMix({ 0.16f, 0.17f, 0.22f }, { 0.70f, 0.70f, 0.74f }, sbStufe(0.1f, 0.95f, e));
  if (e > -0.18f && e < 0.16f) c = sbMix({ 0.20f, 0.21f, 0.27f }, c, sbStufe(0, 0.17f, fabsf(e)));
  c = c * ton * (0.72f + 0.28f * nz);
  const float h = sbHoch32(nx * SB_HX + ny * SB_HY + nz * SB_HZ);
  return c + SB_WEISS * (h * h * 0.9f);
}

// ---- Canvas
static uint8_t *sbL = nullptr;
struct Pinsel {
  int y0, y1, x0, x1;                                         // rows of this core
  void misch(int x, int y, SbF c, float a) const {
    if (a <= 0) return;
    uint8_t *p = sbL + (y * LCD_B + x) * 3;
    const int k = a >= 1 ? 256 : (int)(a * 256);
    p[0] += (((int)(sbG(c.r) * 255) - p[0]) * k) >> 8;
    p[1] += (((int)(sbG(c.g) * 255) - p[1]) * k) >> 8;
    p[2] += (((int)(sbG(c.b) * 255) - p[2]) * k) >> 8;
  }
  void dazu(int x, int y, SbF c, float k) const {
    if (k <= 0) return;
    uint8_t *p = sbL + (y * LCD_B + x) * 3;
    p[0] = min(255, p[0] + (int)(c.r * k * 255)); p[1] = min(255, p[1] + (int)(c.g * k * 255)); p[2] = min(255, p[2] + (int)(c.b * k * 255));
  }
  template <class F> void feld(float xa, float ya, float xb, float yb, F f) const {
    const int l = max(x0, (int)floorf(xa)), r = min(x1 - 1, (int)floorf(xb) + 1), u = min(y1, (int)floorf(yb) + 2);
    for (int y = max(y0, (int)floorf(ya)); y < u; y++) for (int x = l; x <= r; x++) f(x, y);
  }
  // capsule or ball; stoff(nx, ny, nz, x, y) gives the color
  template <class S> void kapsel(float ax, float ay, float bx, float by, float ra, float rb, S stoff, float deckt = 1) const {
    const float R = max(ra, rb) + 1, ux = bx - ax, uy = by - ay, q = ux * ux + uy * uy;
    feld(min(ax, bx) - R, min(ay, by) - R, max(ax, bx) + R, max(ay, by) + R, [&](int x, int y) {
      const float t = q > 0 ? sbG(((x - ax) * ux + (y - ay) * uy) / q) : 0, rr = ra + (rb - ra) * t;
      const float dx = x - ax - ux * t, dy = y - ay - uy * t, d = sqrtf(dx * dx + dy * dy);
      if (d >= rr + 0.5f) return;
      const float nx = dx / rr, ny = dy / rr, nz = sqrtf(max(0.0f, 1 - nx * nx - ny * ny));
      misch(x, y, stoff(nx, ny, nz, x, y), min(1.0f, rr + 0.5f - d) * deckt);
    });
  }
  template <class S> void kugel(float x, float y, float r, S stoff, float deckt = 1) const { kapsel(x, y, x, y, r, r, stoff, deckt); }
  void kugelF(float x, float y, float r, SbF f, float glanz = 0.9f, float deckt = 1) const {
    kugel(x, y, r, [&](float nx, float ny, float nz, int, int) { return sbPlastik(nx, ny, nz, f, glanz); }, deckt);
  }
  void kapselF(float ax, float ay, float bx, float by, float ra, float rb, SbF f, float glanz = 0.9f, float deckt = 1) const {
    kapsel(ax, ay, bx, by, ra, rb, [&](float nx, float ny, float nz, int, int) { return sbPlastik(nx, ny, nz, f, glanz); }, deckt);
  }
  void ring(float cx, float cy, float R, float r, SbF f, bool metall = false) const {
    feld(cx - R - r - 1, cy - R - r - 1, cx + R + r + 1, cy + R + r + 1, [&](int x, int y) {
      const float dx = x - cx, dy = y - cy, d = sqrtf(dx * dx + dy * dy) + 1e-3f, a = d - R;
      if (fabsf(a) >= r + 0.5f) return;
      const float t = a / r, nz = sqrtf(max(0.0f, 1 - t * t)), nx = dx / d * t, ny = dy / d * t;
      misch(x, y, metall ? sbChrom(nx, ny, nz, f) : sbPlastik(nx, ny, nz, f), min(1.0f, r + 0.5f - fabsf(a)));
    });
  }
  void schatten(float ax, float ay, float bx, float by, float r, float weich, float dunkel) const {
    const float R = r + weich, ux = bx - ax, uy = by - ay, q = ux * ux + uy * uy;
    feld(min(ax, bx) - R, min(ay, by) - R, max(ax, bx) + R, max(ay, by) + R, [&](int x, int y) {
      const float t = q > 0 ? sbG(((x - ax) * ux + (y - ay) * uy) / q) : 0, dx = x - ax - ux * t, dy = y - ay - uy * t;
      misch(x, y, { 0, 0, 0.02f }, dunkel * (1 - sbStufe(r - weich, r + weich, sqrtf(dx * dx + dy * dy))));
    });
  }
  void glut(float cx, float cy, float R, SbF f, float kraft) const {     // glow
    feld(cx - R, cy - R, cx + R, cy + R, [&](int x, int y) {
      const float q = 1 - ((x - cx) * (x - cx) + (y - cy) * (y - cy)) / (R * R);
      if (q > 0) dazu(x, y, f, kraft * q * q * q);
    });
  }
  // rounded box: distance to the edge, negative inside
  static float kasten(float x, float y, float cx, float cy, float b, float h, float r) {
    const float dx = fabsf(x - cx) - b / 2 + r, dy = fabsf(y - cy) - h / 2 + r, ax = max(dx, 0.0f), ay = max(dy, 0.0f);
    return sqrtf(ax * ax + ay * ay) + min(0.0f, max(dx, dy)) - r;
  }
};

typedef void (*SbMalt)(const Pinsel &);
static SbMalt sbMalt;
static void sbLeinwandMalen(SbMalt m) {                       // on both cores
  sbMalt = m;
  beideKerne([](bool oben) { const Pinsel p = { oben ? 0 : LCD_H / 2, oben ? LCD_H / 2 : LCD_H, 0, LCD_B }; sbMalt(p); });
}

// ---- Lights
struct SbLicht {
  int16_t  x, y, b, h;
  uint8_t *plus;                                              // b x h x 3: what the lamp adds
  float    ist, ziel;
  uint8_t  gemalt;                                            // brightness on screen, 0..32
};
#define SB_LICHTER 32
struct SbTisch { uint8_t *bild; SbLicht licht[SB_LICHTER]; int n; };
static uint16_t *sbSchicht = nullptr;

static bool sbStart() {                                       // once: memory and noise
  if (sbSchicht) return true;
  sbRausch = (uint8_t *)ps_malloc(4096);
  sbSchicht = (uint16_t *)ps_malloc(LCD_B * LCD_H * 2);
  if (!sbRausch || !sbSchicht) { free(sbRausch); free(sbSchicht); sbRausch = nullptr; sbSchicht = nullptr; return false; }
  sbSaat = 4711;
  for (int i = 0; i < 4096; i++) sbRausch[i] = (uint8_t)(sbRnd() * 255);
  memset(sbSchicht, 0, LCD_B * LCD_H * 2);
  return true;
}

// create a lamp: mal() paints it lit, only the difference is stored
template <class F> static int sbLichtNeu(SbTisch &t, int x, int y, int b, int h, F mal) {
  if (x < 0) { b += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  b = min(b, LCD_B - x); h = min(h, LCD_H - y);
  if (t.n >= SB_LICHTER || b <= 0 || h <= 0) return -1;
  uint8_t *alt = (uint8_t *)ps_malloc(b * h * 3), *plus = (uint8_t *)ps_malloc(b * h * 3);
  if (!alt || !plus) { free(alt); free(plus); return -1; }
  sbL = t.bild;
  for (int j = 0; j < h; j++) memcpy(alt + j * b * 3, sbL + ((y + j) * LCD_B + x) * 3, b * 3);
  const Pinsel p = { y, y + h, x, x + b };
  mal(p);
  for (int j = 0; j < h; j++) {
    uint8_t *n = sbL + ((y + j) * LCD_B + x) * 3, *a = alt + j * b * 3, *z = plus + j * b * 3;
    for (int i = 0; i < b * 3; i++) z[i] = n[i] > a[i] ? n[i] - a[i] : 0;
  }
  for (int j = 0; j < h; j++) memcpy(sbL + ((y + j) * LCD_B + x) * 3, alt + j * b * 3, b * 3);
  free(alt);
  t.licht[t.n] = { (int16_t)x, (int16_t)y, (int16_t)b, (int16_t)h, plus, 0, 0, 0 };
  return t.n++;
}

static const uint8_t SB_RASTER[4][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } };
static inline uint16_t sbPacke(int r, int g, int b, int x, int y) {
  const int d = SB_RASTER[y & 3][x & 3];
  r += d; g += d >> 1; b += d;
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (b > 255) b = 255;
  return (r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3;
}

// rebuild a part of sbSchicht: canvas + lamps. dann(row, y) may add to it
static uint16_t sbZeile[LCD_B * 3];
template <class F> static void sbSchichtNeu(const SbTisch &t, int x, int y, int b, int h, F dann) {
  if (x < 0) { b += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  b = min(b, LCD_B - x); h = min(h, LCD_H - y);
  if (b <= 0 || h <= 0) return;
  for (int j = y; j < y + h; j++) {
    const uint8_t *p = t.bild + (j * LCD_B + x) * 3;
    for (int i = 0; i < b * 3; i++) sbZeile[i] = p[i];
    for (int k = 0; k < t.n; k++) {
      const SbLicht &l = t.licht[k];
      if (!l.gemalt || j < l.y || j >= l.y + l.h) continue;
      const int a = max(x, (int)l.x), e = min(x + b, l.x + l.b);
      const uint8_t *q = l.plus + ((j - l.y) * l.b + a - l.x) * 3;
      for (int i = (a - x) * 3; i < (e - x) * 3; i++) sbZeile[i] += *q++ * l.gemalt >> 5;
    }
    dann(sbZeile, j, x, b);
    uint16_t *z = sbSchicht + j * LCD_B + x;
    for (int i = 0; i < b; i++) z[i] = sbPacke(sbZeile[i * 3], sbZeile[i * 3 + 1], sbZeile[i * 3 + 2], x + i, j);
  }
}
static void sbSchichtNeu(const SbTisch &t, int x, int y, int b, int h) { sbSchichtNeu(t, x, y, b, h, [](uint16_t *, int, int, int) {}); }

// ---- Moving parts: sbZurueck() removes them in the next frame
struct SbR { int16_t x, y, b, h; };
#define SB_ALT 240
static SbR sbAlt[SB_ALT];
static int sbAltN = 0;
static int sbKlippY = LCD_H;
// row y is shown at y + sbDreh and wraps around, sbSchicht stays unrotated
static int sbDreh = 0;
static inline int sbReihe(int y) { y += sbDreh; return y < LCD_H ? y : y - LCD_H; }
static void sbNeu(int x, int y, int b, int h) {
  const int o = min(h, max(0, LCD_H - sbDreh - y));
  if (o) tft.neu(x, y + sbDreh, b, o);
  if (h > o) tft.neu(x, y + o + sbDreh - LCD_H, b, h - o);
}

static bool sbKlipp(int &x, int &y, int &b, int &h) {
  if (x < 0) { b += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  b = min(b, LCD_B - x); h = min(h, sbKlippY - y);
  return b > 0 && h > 0;
}
static void sbMerke(int x, int y, int b, int h) {
  sbNeu(x, y, b, h);
  if (sbAltN < SB_ALT) { sbAlt[sbAltN++] = { (int16_t)x, (int16_t)y, (int16_t)b, (int16_t)h }; return; }
  SbR &r = sbAlt[SB_ALT - 1];                                 // list full: last area grows
  const int x1 = max(r.x + r.b, x + b), y1 = max(r.y + r.h, y + h);
  r.x = min((int)r.x, x); r.y = min((int)r.y, y); r.b = x1 - r.x; r.h = y1 - r.y;
}
static void sbHolen(int x, int y, int b, int h) {
  if (x < 0) { b += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  b = min(b, LCD_B - x); h = min(h, LCD_H - y);
  if (b <= 0 || h <= 0) return;
  uint16_t *p = tft.getBuffer();
  for (int j = y; j < y + h; j++) memcpy(p + sbReihe(j) * LCD_B + x, sbSchicht + j * LCD_B + x, b * 2);
  sbNeu(x, y, b, h);
}
static void sbZurueck() {
  for (int i = 0; i < sbAltN; i++) sbHolen(sbAlt[i].x, sbAlt[i].y, sbAlt[i].b, sbAlt[i].h);
  sbAltN = 0;
}

static inline uint16_t sbMisch565(uint16_t a, uint16_t b, int t) {
  uint32_t x = (a | (uint32_t)a << 16) & 0x07E0F81F, y = (b | (uint32_t)b << 16) & 0x07E0F81F;
  x = (x + ((y - x) * t >> 5)) & 0x07E0F81F;
  return x | x >> 16;
}
static inline uint16_t sbPlus565(uint16_t a, int r, int g, int b) {     // r, b in 1/31, g in 1/63
  r += a >> 11; g += a >> 5 & 63; b += a & 31;
  return (r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b);
}

// sprite with coverage
struct SbSprite { int16_t b = 0, h = 0; uint16_t *px = nullptr; uint8_t *a = nullptr; };
struct SbFA { SbF c; float a; };
static bool sbSpritePlatz(SbSprite &s, int b, int h) {
  if (s.px && s.b == b && s.h == h) return true;
  free(s.px); free(s.a);
  s.px = (uint16_t *)ps_malloc(b * h * 2);
  s.a = (uint8_t *)ps_malloc(b * h);
  if (!s.px || !s.a) { free(s.px); free(s.a); s = SbSprite(); return false; }
  s.b = b; s.h = h;
  return true;
}
template <class F> static void sbSpriteNeu(SbSprite &s, int b, int h, F f) {
  if (!sbSpritePlatz(s, b, h)) return;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < b; x++) {
      const SbFA q = f(x, y);
      s.px[y * b + x] = sbPacke((int)(sbG(q.c.r) * 250), (int)(sbG(q.c.g) * 250), (int)(sbG(q.c.b) * 250), x, y);
      s.a[y * b + x] = (uint8_t)(sbG(q.a) * 32 + 0.5f);
    }
}
// the same with n x n samples per pixel: soft edges. f gets the place as float
template <class F> static void sbSpriteFein(SbSprite &s, int b, int h, int n, F f) {
  if (!sbSpritePlatz(s, b, h)) return;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < b; x++) {
      SbF c = { 0, 0, 0 };
      float a = 0;
      for (int k = 0; k < n * n; k++) {
        const SbFA q = f(x + (k % n + 0.5f) / n, y + (k / n + 0.5f) / n);
        c = c + q.c * q.a; a += q.a;
      }
      s.px[y * b + x] = a > 0 ? sb565(c * (1 / a)) : 0;
      s.a[y * b + x] = (uint8_t)(a * 32 / (n * n) + 0.5f);
    }
}
static bool sbImDreieck(float x, float y, float ax, float ay, float bx, float by, float cx, float cy) {
  const float d1 = (x - bx) * (ay - by) - (ax - bx) * (y - by), d2 = (x - cx) * (by - cy) - (bx - cx) * (y - cy), d3 = (x - ax) * (cy - ay) - (cx - ax) * (y - ay);
  return !((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0));
}
static void sbBildAuf(uint16_t *p, bool fest, const SbSprite &s, int x, int y, int kraft, int kx, int ky, int b, int h) {
  for (int j = ky; j < ky + h; j++) {
    const uint16_t *q = s.px + (j - y) * s.b + kx - x;
    const uint8_t  *a = s.a + (j - y) * s.b + kx - x;
    uint16_t *z = p + (fest ? j : sbReihe(j)) * LCD_B + kx;
    for (int i = 0; i < b; i++) {
      const int t = kraft >= 32 ? a[i] : a[i] * kraft >> 5;
      if (t >= 32) z[i] = q[i]; else if (t) z[i] = sbMisch565(z[i], q[i], t);
    }
  }
}
static void sbBild(const SbSprite &s, int x, int y, int kraft = 32) {   // kraft 0..32: overall coverage
  int kx = x, ky = y, b = s.b, h = s.h;
  if (!s.px || kraft <= 0 || !sbKlipp(kx, ky, b, h)) return;
  sbBildAuf(tft.getBuffer(), false, s, x, y, kraft, kx, ky, b, h);
  sbMerke(kx, ky, b, h);
}
static void sbBildFest(const SbSprite &s, int x, int y) {      // into sbSchicht: stays
  int kx = max(x, 0), ky = max(y, 0), b = min(x + s.b, LCD_B) - kx, h = min(y + s.h, LCD_H) - ky;
  if (s.px && b > 0 && h > 0) sbBildAuf(sbSchicht, true, s, x, y, 32, kx, ky, b, h);
}
// soft light, added to the picture
static void sbGlut(float cx, float cy, float R, SbF f, float kraft) {
  int x = (int)floorf(cx - R), y = (int)floorf(cy - R), b = (int)(2 * R) + 2, h = b;
  if (kraft <= 0.02f || R <= 0.3f || !sbKlipp(x, y, b, h)) return;
  uint16_t *p = tft.getBuffer();
  const float w = 1 / (R * R);
  const int fr = (int)(f.r * kraft * 31 * 256), fg = (int)(f.g * kraft * 63 * 256), fb = (int)(f.b * kraft * 31 * 256);
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + b; i++) {
      const float q = 1 - ((i - cx) * (i - cx) + (j - cy) * (j - cy)) * w;
      if (q <= 0) continue;
      const int k = (int)(q * q * 256), d = SB_RASTER[j & 3][i & 3] << 13;
      uint16_t &z = p[sbReihe(j) * LCD_B + i];
      z = sbPlus565(z, (fr * k + d) >> 16, (fg * k + d) >> 16, (fb * k + d) >> 16);
    }
  sbMerke(x, y, b, h);
}
static void sbSchatten(float cx, float cy, float rx, float ry, float dunkel) {   // soft shadow
  int x = (int)(cx - rx), y = (int)(cy - ry), b = (int)(2 * rx) + 2, h = (int)(2 * ry) + 2;
  if (!sbKlipp(x, y, b, h)) return;
  uint16_t *p = tft.getBuffer();
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + b; i++) {
      const float u = (i - cx) / rx, v = (j - cy) / ry, q = 1 - u * u - v * v;
      uint16_t &z = p[sbReihe(j) * LCD_B + i];
      if (q > 0) z = sbMisch565(z, 0, (int)(32 * dunkel * sbG(q * 1.6f)));
    }
  sbMerke(x, y, b, h);
}
// capsule directly into the picture
template <class S> static void sbKapsel(float ax, float ay, float bx, float by, float ra, float rb, S stoff) {
  const float R = max(ra, rb) + 1, ux = bx - ax, uy = by - ay, q = ux * ux + uy * uy;
  int x = (int)floorf(min(ax, bx) - R), y = (int)floorf(min(ay, by) - R), b = (int)(max(ax, bx) + R) + 2 - x, h = (int)(max(ay, by) + R) + 2 - y;
  if (!sbKlipp(x, y, b, h)) return;
  uint16_t *p = tft.getBuffer();
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + b; i++) {
      const float t = q > 0 ? sbG(((i - ax) * ux + (j - ay) * uy) / q) : 0, rr = ra + (rb - ra) * t;
      const float dx = i - ax - ux * t, dy = j - ay - uy * t, d = sqrtf(dx * dx + dy * dy);
      if (d >= rr + 0.5f) continue;
      const float nx = dx / rr, ny = dy / rr, nz = sqrtf(max(0.0f, 1 - nx * nx - ny * ny));
      const SbF c = stoff(nx, ny, nz, t);
      const uint16_t f = sbPacke((int)(sbG(c.r) * 250), (int)(sbG(c.g) * 250), (int)(sbG(c.b) * 250), i, j);
      uint16_t &z = p[sbReihe(j) * LCD_B + i];
      z = d <= rr - 0.5f ? f : sbMisch565(z, f, (int)((rr + 0.5f - d) * 32));
    }
  sbMerke(x, y, b, h);
}

// ---- Text: strokes on a 4 x 6 grid, one point per digit pair, space separates strokes
static const char *sbZeichen(char c) {
  static const char *const AZ[26] = {
    "060110304146 0343", "06003041423303 3344453606", "4130100105163645", "06003041453606", "40000646 0333", "400006 0333", "41301001051636454323",
    "0006 4046 0343", "0006", "4045361605", "0006 400346", "000646", "0600234046", "06004640", "103041453616050110", "06003041423303",
    "103041453616050110 3446", "06003041423303 2346", "413010010213334445361605", "0040 2026", "000516364540", "002640", "0016233640", "0046 4006",
    "002340 2326", "00400646" };
  static const char *const ZI[10] = { "103041453616050110", "012026", "01103041420646", "0110304142334445361605 1333", "3036 300444", "400002324345361605",
                                      "4130100105163645443303", "00404116", "103041423313020110 3344453616050413", "0516364541301001021343" };
  if (c >= 'A' && c <= 'Z') return AZ[c - 'A'];
  if (c >= '0' && c <= '9') return ZI[c - '0'];
  return c == '!' ? "0004 0606" : c == '+' ? "0343 2125" : c == '-' ? "0333" : c == 'x' ? "0236 3206" : c == '.' ? "0606" : c == ':' ? "0202 0505" : "";
}
// text into a sprite; oben, unten = gradient, schein = halo
static void sbSchrift(SbSprite &s, const char *t, float hoch, SbF oben, SbF unten, SbF schein, float dick = 0) {
  if (dick <= 0) dick = hoch * 0.085f + 0.5f;
  const float e = hoch / 6, hof = 3.5f + hoch * 0.14f;
  float breit = 0;
  auto weite = [&](char c) { int w = 0; for (const char *z = sbZeichen(c); *z; z += *z == ' ' ? 1 : 2) if (*z != ' ' && *z - '0' > w) w = *z - '0'; return c == ' ' ? 2.2f : (float)w; };
  for (const char *c = t; *c; c++) breit += weite(*c) * e + dick * 2 + e * 0.9f;
  const int b = (int)(breit - e * 0.9f + 2 * hof) + 1, h = (int)(hoch + 2 * dick + 2 * hof) + 1;
  uint8_t *ab = (uint8_t *)ps_malloc(b * h);
  if (!ab || !sbSpritePlatz(s, b, h)) { free(ab); return; }
  memset(ab, 255, b * h);
  float x0 = hof + dick;
  const float y0 = hof + dick;
  for (const char *c = t; *c; c++) {
    float px = -1, py = 0;
    for (const char *z = sbZeichen(*c); *z;) {
      if (*z == ' ') { px = -1; z++; continue; }
      const float qx = x0 + (z[0] - '0') * e, qy = y0 + (z[1] - '0') * e;
      z += 2;
      const bool punkt = px < 0;
      const float ax = punkt ? qx : px, ay = punkt ? qy : py, ux = qx - ax, uy = qy - ay, q = ux * ux + uy * uy, R = dick + hof;
      for (int y = max(0, (int)(min(ay, qy) - R)); y <= min(h - 1, (int)(max(ay, qy) + R)); y++)
        for (int x = max(0, (int)(min(ax, qx) - R)); x <= min(b - 1, (int)(max(ax, qx) + R)); x++) {
          const float k = q > 0 ? sbG(((x - ax) * ux + (y - ay) * uy) / q) : 0, dx = x - ax - ux * k, dy = y - ay - uy * k;
          const int d = (int)(sqrtf(dx * dx + dy * dy) * 12);
          if (d < ab[y * b + x]) ab[y * b + x] = d;
        }
      px = qx; py = qy;
    }
    x0 += weite(*c) * e + dick * 2 + e * 0.9f;
  }
  sbSpriteNeu(s, b, h, [&](int x, int y) -> SbFA {
    const float d = ab[y * b + x] / 12.0f;
    if (d >= 21) return { schein, 0 };
    const float a = sbG(dick + 0.5f - d), rand = sbG(dick + 2.2f - d) * 0.85f, g = sbG(1 - (d - dick) / hof), hg = g * g * 0.55f;
    const SbF f = sbMix(oben, unten, sbG((y - y0) / hoch));
    const float m = sbG(1 - d / dick);
    const SbF kern = sbMix(f, SB_WEISS, 0.75f * m * m);
    // back to front: halo, dark edge, tube
    SbFA o = { schein, hg };
    o.c = sbMix(o.c, { 0.02f, 0.02f, 0.06f }, rand); o.a = o.a + (1 - o.a) * rand;
    o.c = sbMix(o.c, kern, a); o.a = o.a + (1 - o.a) * a;
    return o;
  });
  free(ab);
}

// ---- Sparks and small numbers
struct SbFunke { float x, y, vx, vy, rest, dauer, gr; SbF f; };
#define SB_FUNKEN 64
static SbFunke sbFunke[SB_FUNKEN];
static float sbFunkG = 160;
static void sbFunken(float x, float y, int n, float v, SbF f, float dauer = 0.5f, float gr = 2.6f) {
  for (auto &k : sbFunke) {
    if (n <= 0) return;
    if (k.rest > 0) continue;
    const float w = sbZuf(0, 6.283f), t = v * sbZuf(0.3f, 1);
    k = { x, y, cosf(w) * t, sinf(w) * t, 0, dauer * sbZuf(0.6f, 1.1f), gr * sbZuf(0.7f, 1.2f), f };
    k.rest = k.dauer;
    n--;
  }
}
static void sbFunkenWeiter(float dt) {
  for (auto &k : sbFunke) {
    if (k.rest <= 0) continue;
    k.rest -= dt;
    k.vy += sbFunkG * dt;
    k.vx *= 1 - 1.5f * dt; k.vy *= 1 - 1.5f * dt;
    k.x += k.vx * dt; k.y += k.vy * dt;
  }
}
static void sbFunkenMalen() {
  for (auto &k : sbFunke) if (k.rest > 0) {
    const float t = k.rest / k.dauer;
    sbGlut(k.x, k.y, k.gr * (0.6f + 0.6f * t) + 0.6f, sbMix(k.f, SB_WEISS, t * t * 0.7f), 0.3f + t);
  }
}

static SbSprite sbZiffer[11];                                 // small, for "+100"; 10 = plus
struct SbPunkte { float x, y; uint32_t wert, seit; };
static SbPunkte sbPunkte[6];
static int      sbPunkteN = 0;
static void sbZiffernBauen() {
  if (sbZiffer[0].px) return;
  char z[2] = { 0, 0 };
  for (int i = 0; i < 11; i++) { z[0] = i < 10 ? '0' + i : '+'; sbSchrift(sbZiffer[i], z, 8, { 1, 1, 0.85f }, { 1, 0.80f, 0.25f }, { 1, 0.5f, 0.1f }, 1.0f); }
}
static void sbPunkteZeigen(float x, float y, uint32_t wert) {
  sbPunkte[sbPunkteN++ % 6] = { x, y, wert, millis() | 1 };
}
static void sbPunkteMalen(uint32_t jetzt) {
  for (auto &p : sbPunkte) {
    if (!p.seit) continue;
    const uint32_t d = jetzt - p.seit;
    if (d > 750) { p.seit = 0; continue; }
    char z[10];
    snprintf(z, sizeof(z), "%u", (unsigned)p.wert);
    int b = 0;
    for (char *c = z; *c; c++) b += sbZiffer[*c - '0'].b - 7;
    int x = constrain((int)p.x - b / 2, 8, LCD_B - 12 - b) - 4;
    const int y = (int)(p.y - 14 - d * 0.03f), k = d > 450 ? (int)(32 * (750 - d) / 300) : 32;
    for (char *c = z; *c; c++) { const SbSprite &s = sbZiffer[*c - '0']; sbBild(s, x, y - s.h / 2, k); x += s.b - 7; }
  }
}

// announcement in the middle of the screen
static SbSprite sbAnsageBild;
static uint32_t sbAnsageSeit = 0, sbAnsageMs = 0;
static int      sbAnsageY = 0;
static void sbAnsage(const char *t, int y, uint32_t ms, SbF oben, SbF unten, SbF schein, float hoch = 20) {
  for (; hoch > 9; hoch -= 1) {                               // fits the screen
    sbSchrift(sbAnsageBild, t, hoch, oben, unten, schein);
    if (sbAnsageBild.b <= 212) break;
  }
  sbAnsageSeit = millis() | 1; sbAnsageMs = ms; sbAnsageY = y;
}
static void sbAnsageMalen(uint32_t jetzt) {
  if (!sbAnsageSeit) return;
  const uint32_t d = jetzt - sbAnsageSeit;
  if (d >= sbAnsageMs) { sbAnsageSeit = 0; return; }
  const float ein = sbG(d / 140.0f), huepf = (1 - ein) * -16;
  const int k = (int)(32 * ein * sbG((sbAnsageMs - d) / 220.0f));
  sbBild(sbAnsageBild, (LCD_B - sbAnsageBild.b) / 2, sbAnsageY - sbAnsageBild.h / 2 + (int)huepf, k);
}

// ---- Dark glass panel, stays until repainted
static void sbGlas(int x, int y, int b, int h, int r, SbF rand, float dunkel = 0.72f) {
  uint16_t *p = tft.getBuffer();
  for (int j = max(0, y - 5); j < min(LCD_H, y + h + 5); j++)
    for (int i = max(0, x - 5); i < min(LCD_B, x + b + 5); i++) {
      const float d = Pinsel::kasten(i, j, x + b / 2.0f, y + h / 2.0f, b, h, r), v = (j - y) / (float)h;
      uint16_t &z = p[sbReihe(j) * LCD_B + i];
      if (d > 0.5f) {
        const float g = sbG(1 - d / 5);
        z = sbPlus565(z, (int)(rand.r * g * g * 14), (int)(rand.g * g * g * 28), (int)(rand.b * g * g * 14));
        continue;
      }
      z = sbMisch565(z, rgb565(8, 10, 26), (int)(32 * (dunkel + 0.12f * v)));
      if (v < 0.42f && d < -3) { const int k = (int)(3 * (0.42f - v) / 0.42f + 0.5f); z = sbPlus565(z, k, k * 2, k); }
      if (d > -2.2f) z = sbMisch565(z, sb565(sbMix(rand, SB_WEISS, 0.55f * (1 - v))), (int)(32 * sbG(1.2f - fabsf(d + 0.9f))));
    }
  sbNeu(max(0, x - 5), max(0, y - 5), min(LCD_B, x + b + 5) - max(0, x - 5), min(LCD_H, y + h + 5) - max(0, y - 5));
}
static void sbText(const char *t, int cx, int cy, float hoch, SbF oben, SbF unten, SbF schein) {   // fixed onto a panel
  static SbSprite s;
  sbSchrift(s, t, hoch, oben, unten, schein);
  const int n = sbAltN;
  sbBild(s, cx - s.b / 2, cy - s.h / 2);
  sbAltN = n;
}
static void sbKnopf(float cx, float cy, float r, SbF f) {     // lit button
  const int n = sbAltN;
  sbGlut(cx, cy, r * 2.1f, f, 0.5f);
  sbKapsel(cx, cy, cx, cy, r + 1.6f, r + 1.6f, [](float nx, float ny, float nz, float) { return sbChrom(nx, ny, nz, { 0.8f, 0.82f, 0.9f }); });
  sbKapsel(cx, cy, cx, cy, r, r, [&](float nx, float ny, float nz, float) { return sbPlastik(nx, ny, nz, f, 1) + f * (0.35f * nz); });
  sbAltN = n;
}
#ifdef ESP32
#pragma GCC pop_options
#endif
