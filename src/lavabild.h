// speakerrocket - Lavalampe: Wachs rechnen und malen (Bedienung in lava.h)
//
// Bewegung: jede Blase hat eine Temperatur. Am Boden heizt die Lampe, oben kuehlt sie
// ab; warmes Wachs steigt, kaltes sinkt, zaehe Fluessigkeit bremst. Beim Steigen
// streckt sich die Blase, nahe Blasen verschmelzen, schieben sich aber wieder auseinander.
//
// Bild: Metaballs mit begrenzter Reichweite R, je Blase (1 - d2/R2)^3 (hoch 3 laeuft am
// Rand glatt aus, sonst zeigen sich Falten im Wachs; so auch in ESP32-LavaLamp von Luis
// Llamas, github.com/luisllamasbinaburo). Die Wurzel g der Summe faellt fast wie eine Kugel, daraus kommen Hoehe z und Neigung
// a, b der Oberflaeche. Gerechnet auf einem Raster von 4 Punkten, dazwischen linear, das
// Licht je Bildpunkt: Lampe von unten, dunkler Rand, zwei Glanzlichter. Farben aus zwei
// Rampen (Wachs, Fluessigkeit) mit Streuraster gegen Farbstufen.
// Pruefen am PC: tools/lava/pruefen.py

#pragma once
#include <Arduino.h>

#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

struct LavaFarbe { uint8_t tief[3], hell[3], dunkel[3], rand[3], kern[3]; };   // Fluessigkeit oben und unten, Wachs

class LavaBild {
 public:
  static const int B = 240, H = 280, S = 4, N = 7, GB = B / S + 1, GH = H / S + 1;

  // Merkwerte vorbereiten; ms = Startwert fuer die Zufallslage
  void start(uint32_t saat) {
    zufall = saat | 1;
    for (int i = 0; i < N; i++) {
      Blase &k = bl[i];
      k.r = 13 + (i * 3 % N) * 3.6f;                    // 13 bis 35
      k.x = 50 + rnd() * 140;
      k.y = i % 3 ? 40 + rnd() * 210 : 272;
      k.t = rnd();
      k.vx = k.vy = 0;
      k.ph = rnd() * 6.28f;
    }
    for (int j = 0; j < 64; j++)                        // Licht je Neigung, 32 = gerade zum Betrachter
      for (int i = 0; i < 64; i++) {
        float nx = (i - 31.5f) / 31.5f, ny = (j - 31.5f) / 31.5f, q = nx * nx + ny * ny;
        if (q > 1) { const float w = 1 / sqrtf(q); nx *= w; ny *= w; q = 1; }
        const float nz = sqrtf(1 - q);
        const float unten = 0.5f + 0.5f * ny;           // zur Lampe hin
        float h = 0.10f + 0.46f * nz * nz + 0.40f * unten * unten + 0.14f * nz * unten;
        h *= 0.55f + 0.45f * sqrtf(nz);                 // Rand dunkler und satter
        licht[j][i] = (uint8_t)(h * 215);
        glanz[j][i] = (uint8_t)(105 * spitz(nx, ny, nz, -0.42f, -0.50f, 26) + 34 * spitz(nx, ny, nz, 0.35f, 0.62f, 7));
      }
    for (int x = 0; x < B; x++) {                       // Glasrohr: Seiten dunkler, links ein Lichtstreif
      const float u = (x - B / 2) / (B / 2.0f), st = (x - 24) / 7.0f, s2 = (x - 219) / 4.0f;
      spalte[x] = (uint8_t)(255 * (1 - 0.62f * u * u * u * u));
      streif[x] = (uint8_t)(20 * expf(-st * st) + 9 * expf(-s2 * s2));
    }
  }

  void farben(const LavaFarbe &l) {
    for (int i = 0; i < 256; i++) {
      const float v = i / 255.0f;
      for (int k = 0; k < 3; k++) {
        float w = v < 0.40f ? l.dunkel[k] + (l.rand[k] - l.dunkel[k]) * v / 0.40f
                : v < 0.80f ? l.rand[k] + (l.kern[k] - l.rand[k]) * (v - 0.40f) / 0.40f
                            : l.kern[k] + (255 - l.kern[k]) * (v - 0.80f) / 0.20f;
        wachs[i][k] = (uint8_t)w;
        w = v < 0.5f ? l.tief[k] + (l.hell[k] - l.tief[k]) * v * 2 : l.hell[k] + (l.rand[k] - l.hell[k]) * (v - 0.5f) * 1.3f;
        fluess[i][k] = (uint8_t)w;
      }
    }
    for (int d = 0; d < 4; d++)                         // vier Streustufen fertig gerundet
      for (int i = 0; i < 256; i++) {
        wachs565[d][i] = packe(wachs[i], d);
        fluess565[d][i] = packe(fluess[i], d);
      }
  }

  // feste kleine Schritte, damit die Bewegung nicht von der Bildrate abhaengt
  void lauf(float s) { for (rest += s; rest >= 0.025f; rest -= 0.025f) schritt(0.025f); }

  void schritt(float dt) {
    zeit += dt;
    for (int i = 0; i < N; i++) {
      Blase &k = bl[i];
      const float unten = grenz((k.y - 215) / 50), oben = grenz((90 - k.y) / 80);
      k.t += dt * (unten * (1.1f - k.t) * (0.13f + 0.06f * sinf(i * 2.1f)) - (0.010f + 0.17f * oben) * (1.25f - 0.013f * k.r + 0.17f) * k.t);
      float ay = -(k.t - 0.46f) * (30 + 0.75f * k.r), ax = 3.5f * sinf(zeit * 0.13f + k.ph) - (k.x - B / 2) * 0.012f;
      for (int j = 0; j < N; j++) if (j != i) {
        const Blase &o = bl[j];
        const float dx = o.x - k.x, dy = o.y - k.y, d = sqrtf(dx * dx + dy * dy) + 0.1f, nah = d / (k.r + o.r);
        if (nah < 1.6f) {                               // weicht aus, sonst klebt alles zusammen
          const float f = -26 * (1.6f - nah) * (1.6f - nah);
          ax += f * dx / d; ay += f * dy / d;
        }
      }
      if (k.x < k.r + 8)     ax += (k.r + 8 - k.x) * 1.6f;
      if (k.x > B - 8 - k.r) ax -= (k.x - B + 8 + k.r) * 1.6f;
      if (k.y > 276)         ay -= (k.y - 276) * 3;
      if (k.y < k.r * 0.7f)  ay += (k.r * 0.7f - k.y) * 3;
      k.vx += (ax - 1.5f * k.vx) * dt;
      k.vy += (ay - 1.5f * k.vy) * dt;
      k.x += k.vx * dt; k.y += k.vy * dt;
      const float zug = 1 + min(0.30f, fabsf(k.vy) * 0.022f);   // schnell = lang und schmal
      k.zug += (zug - k.zug) * min(1.0f, dt * 1.5f);
    }
  }

  // Vor jedem Bild einmal, danach duerfen zwei Kerne je einen Teil malen
  void stelle() {
    for (int i = 0; i < N; i++) {
      const Blase &k = bl[i];
      const float R = k.r * RAND, w = 1 / sqrtf(k.zug);
      setze(f[i], k.x, k.y, R * w * (1 + 0.05f * sinf(zeit * 0.9f + k.ph)), R * k.zug * (1 + 0.05f * cosf(zeit * 0.8f + k.ph)));
    }
    setze(f[N], 120 + 9 * sinf(zeit * 0.21f), 306, 240, 72 + 6 * sinf(zeit * 0.33f));       // Wachs am Boden
    setze(f[N + 1], 120 - 14 * sinf(zeit * 0.17f), -26, 190, 46);                           // und etwas an der Decke
  }

  // Bildzeilen S * g0 bis S * g1 (hoechstens GH - 1), zeile(y, punkte) bekommt jede fertig
  template <class F> void teil(int g0, int g1, F zeile) {
    Knoten reihe[2][GB];
    int z = g0 * S;
    uint16_t px[B];
    for (int gy = g0; gy <= g1; gy++) {
      Knoten *neu = reihe[gy & 1], *alt = reihe[!(gy & 1)];
      const float y = gy * S;
      int dran[N + 2], nd = 0;
      for (int i = 0; i < N + 2; i++) if (y > f[i].y0 && y < f[i].y1) dran[nd++] = i;
      for (int gx = 0; gx < GB; gx++) {
        const float x = gx * S;
        float s = 0, sx = 0, sy = 0;
        for (int n = 0; n < nd; n++) {
          const Feld &q = f[dran[n]];
          const float dx = x - q.x, dy = y - q.y, u = 1 - dx * dx * q.wx - dy * dy * q.wy;
          if (u <= 0) continue;
          const float u2 = u * u;
          s += u2 * u; sx -= 6 * u2 * dx * q.wx; sy -= 6 * u2 * dy * q.wy;
        }
        Knoten &k = neu[gx];
        if (s < 1e-4f) { k.z = (int)(-SCHWELLE * K * 16); k.a = k.b = 0; continue; }
        const float g = sqrtf(s), m = -K * 16 / (4 * g);                 // -K/2 * dg/dx, dg = ds / 2g
        k.z = (int)((g - SCHWELLE) * K * 16);
        k.a = (int)(sx * m); k.b = (int)(sy * m);
      }
      if (gy == g0) continue;
      for (int v = 0; v < S; v++, z++) {
        maleZeile(z, alt, neu, v, px);
        zeile(z, px);
      }
    }
  }

  // Farben fuer Ring und Knopf
  const uint8_t *wachsFarbe(int hell) const { return wachs[hell]; }
  float hoehe(int i) const { return bl[i].y; }

 private:
  static constexpr float RAND = 1.9f, SCHWELLE = 0.6145f, K = 1750;   // (1 - 1/RAND^2)^1.5 = g am Blasenrand
  struct Blase { float x, y, vx, vy, r, t, ph, zug = 1; } bl[N];
  struct Feld { float x, y, wx, wy, y0, y1; } f[N + 2];
  struct Knoten { int z, a, b; };                      // Hoehe zum Quadrat und Neigung, mal 16
  float    zeit = 0, rest = 0;
  uint32_t zufall = 1;
  uint8_t  licht[64][64], glanz[64][64], spalte[B], streif[B], wachs[256][3], fluess[256][3];
  uint16_t wachs565[4][256], fluess565[4][256];

  static float grenz(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
  float rnd() { zufall = zufall * 1664525u + 1013904223u; return (zufall >> 8) / 16777216.0f; }
  static float spitz(float x, float y, float z, float lx, float ly, float n) {
    const float c = x * lx + y * ly + z * sqrtf(1 - lx * lx - ly * ly);
    return c > 0 ? powf(c, n) : 0;
  }
  template <class T> static void setze(T &f, float x, float y, float rx, float ry) {
    f.x = x; f.y = y; f.wx = 1 / (rx * rx); f.wy = 1 / (ry * ry); f.y0 = y - ry; f.y1 = y + ry;
  }
  static uint16_t packe(const uint8_t *c, int d) {      // d = 0..3 streut die verlorenen Bits
    const int r = min(255, c[0] + d * 2), g = min(255, c[1] + d), b = min(255, c[2] + d * 2);
    return (r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3;
  }
  static float invWurzel(float x) {
    union { float f; uint32_t i; } u = { x };
    u.i = 0x5F375A86 - (u.i >> 1);
    return u.f * (1.5f - 0.5f * x * u.f * u.f);
  }
  static uint16_t mische(uint16_t a, uint16_t b, int t) {   // t 0..32
    uint32_t x = (a | (uint32_t)a << 16) & 0x07E0F81F, y = (b | (uint32_t)b << 16) & 0x07E0F81F;
    x = (x + ((y - x) * t >> 5)) & 0x07E0F81F;
    return x | x >> 16;
  }

  void maleZeile(int y, const Knoten *o, const Knoten *u, int v, uint16_t *px) {
    static const uint8_t RASTER[4][4] = { { 0, 2, 0, 2 }, { 3, 1, 3, 1 }, { 1, 3, 1, 3 }, { 2, 0, 2, 0 } };
    const float ny = (float)y / H;
    const int grund = (int)(255 * (0.05f + 0.58f * ny * ny * ny * ny + 0.13f * ny));   // Fluessigkeit: von unten beleuchtet
    const int kraft = (int)(256 * (0.62f + 0.62f * ny * ny));                     // Wachs: unten heller
    int z0 = o[0].z * (S - v) + u[0].z * v, a0 = o[0].a * (S - v) + u[0].a * v, b0 = o[0].b * (S - v) + u[0].b * v;
    for (int gx = 1; gx < GB; gx++) {
      const int z1 = o[gx].z * (S - v) + u[gx].z * v, a1 = o[gx].a * (S - v) + u[gx].a * v, b1 = o[gx].b * (S - v) + u[gx].b * v;
      const int dz = (z1 - z0) / S, da = (a1 - a0) / S, db = (b1 - b0) / S;
      int z = z0, a = a0, b = b0;                         // alles mal 64
      for (int j = 0, x = (gx - 1) * S; j < S; j++, x++, z += dz, a += da, b += db) {
        const int d = RASTER[y & 3][x & 3];
        uint16_t f = 0;
        const int kante = 64 * 45;                        // so weit reicht der weiche Rand hoechstens
        if (z < kante) {
          const int nah = z < 0 ? 256 + z / (int)(SCHWELLE * K * 64 / 256) : 256;   // Schein um das Wachs
          int h = (grund * spalte[x] >> 8) + (nah > 0 ? nah * nah / 1000 : 0) + streif[x];
          f = fluess565[d][h > 255 ? 255 : h];
        }
        if (z > -kante) {
          const float af = a * (1 / 64.0f), bf = b * (1 / 64.0f), zp = z > 0 ? z * (1 / 64.0f) : 0, zf = zp * (1 + zp * (1 / 350.0f));   // innen flacher, sonst Falten
          const float q = af * af + bf * bf + zf, w = q > 1 ? invWurzel(q) * 31.5f : 0;
          const int i = (int)(31.5f + af * w) & 63, k = (int)(31.5f + bf * w) & 63;
          int h = (licht[k][i] * kraft >> 8) * (128 + (spalte[x] >> 1)) / 256 + glanz[k][i] + (streif[x] >> 1);
          const uint16_t c = wachs565[d][h > 255 ? 255 : h];
          if (z >= kante) f = c;
          else {                                          // Rand: z faellt je Punkt um 2 * Neigung
            const float st = 2 * sqrtf(af * af + bf * bf) + 1, t = 16 + 32 * (z * (1 / 64.0f)) / (st * 1.4f);
            f = t <= 0 ? f : t >= 32 ? c : mische(f, c, (int)t);
          }
        }
        px[x] = f;
      }
      z0 = z1; a0 = a1; b0 = b1;
    }
  }
};

#ifdef ESP32
#pragma GCC pop_options
#endif
