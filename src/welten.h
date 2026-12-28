// The four worlds of pinball and breakout: 0 space, 1 deep sea, 2 volcano, 3 candy land
#pragma once
#include "spielbild.h"
#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

#define WELTEN 4
struct WeltFarben { SbF oben, unten, schein, ring, akzent; };   // text from top to bottom, halo, ring light, lamps
static const WeltFarben WELT_F[WELTEN] = {
  { sbHex(0xB8F4FF), sbHex(0x3C8CFF), sbHex(0x2A50FF), sbHex(0x3030FF), sbHex(0x37E2FF) },
  { sbHex(0xFFF3B0), sbHex(0xFF9A3C), sbHex(0x0090C8), sbHex(0x0090FF), sbHex(0xFFC83C) },
  { sbHex(0xFFF09A), sbHex(0xFF5A14), sbHex(0xFF3000), sbHex(0xFF3800), sbHex(0xFF8A1E) },
  { sbHex(0xFFFFFF), sbHex(0xFF8CC8), sbHex(0xE0207A), sbHex(0xFF3090), sbHex(0x62E8B0) } };

struct SbWurf { uint32_t s; float operator()() { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.0f; } };   // same sequence on both cores

static SbF weltFarbe(int art, float x, float y) {
  const float v = y / LCD_H;
  if (art == 0) {
    const float w = sbWolke(x * 0.011f + 3, y * 0.011f), n = sbWolke(x * 0.017f + w * 2.6f, y * 0.017f + w * 1.7f), m = sbWolke(x * 0.013f + 20 + w, y * 0.015f + 11);
    SbF c = sbMix(sbHex(0x080A2A), sbHex(0x1B0A40), v);
    c = c + sbHex(0xD02A9C) * (0.62f * sbStufe(0.47f, 0.80f, n)) + sbHex(0x1C7CF0) * (0.58f * sbStufe(0.50f, 0.80f, m));
    return c + sbHex(0xFFC890) * (0.35f * sbStufe(0.66f, 0.86f, n) * sbStufe(0.4f, 0.7f, m));
  }
  if (art == 1) {
    SbF c = v < 0.45f ? sbMix(sbHex(0x36CCDA), sbHex(0x0E78BE), v / 0.45f) : sbMix(sbHex(0x0E78BE), sbHex(0x06285E), (v - 0.45f) / 0.55f);
    const float a = (x - 50) / (y + 90), str = sbStufe(0.42f, 0.85f, 0.6f * sbWeich(a * 11 + 3, 1.5f) + 0.4f * sbWeich(a * 27, 7.5f));
    const float w = sbWolke(x * 0.02f, y * 0.02f), k = 1 - fabsf(2 * sbWolke(x * 0.034f + w * 2, y * 0.045f + w) - 1);
    const float netz = sbStufe(0.86f, 1.0f, k);
    return c + sbHex(0xC8FFF4) * (0.30f * str * (1 - v) * (1 - v) + 0.24f * netz * (1 - 0.75f * v));
  }
  if (art == 2) {
    const float w = sbWolke(x * 0.03f, y * 0.03f), d = sbRisse(x * 0.023f + w * 0.9f, y * 0.023f + w * 0.7f + 5), f = sbWolke(x * 0.09f, y * 0.09f);
    const float wo = 0.12f + 0.88f * sbStufe(0.40f, 0.62f, sbWolke(x * 0.012f + 9, y * 0.012f + 2)), kante = sbG(1 - d * 4.0f);
    SbF c = sbMix(sbHex(0x2A1A22), sbHex(0x57383A), f) * (0.55f + 0.75f * sbStufe(0.04f, 0.4f, d));
    c = c * (0.75f + 0.5f * (sbWolke(x * 0.09f + 0.10f, y * 0.09f + 0.13f) - f) * 5 + 0.25f * v);
    c = c + sbHex(0xC02808) * (0.55f * wo * kante * kante);
    const float l = sbG(1 - d * 13) * wo;
    return sbMix(c, sbMix(sbHex(0xFF4A08), sbHex(0xFFE070), l * l), sbStufe(0.12f, 0.6f, l));
  }
  const float dx = x - 111, dy = y - 128, r = sqrtf(dx * dx + dy * dy), w = atan2f(dy, dx), s = sinf(w * 7 + r * 0.032f);
  SbF c = sbMix(sbMix(sbHex(0xFFB2D6), sbHex(0xE2A2F4), v), sbMix(sbHex(0xFFDCEC), sbHex(0xF6CCFF), v), sbStufe(-0.35f, 0.35f, s));
  return c * (1.02f - 0.00105f * r);
}

static void weltStern(const Pinsel &p, float x, float y, float r, SbF f) {
  p.glut(x, y, r, f, 0.8f);
  p.feld(x - r * 2, y - r * 2, x + r * 2, y + r * 2, [&](int i, int j) {
    const float a = fabsf(i - x), b = fabsf(j - y), k = sbG(1 - (a + b) / (r * 2)) * sbG(1.3f - min(a, b) * 1.1f);
    p.dazu(i, j, SB_WEISS, k * k);
  });
}
static void weltBlase(const Pinsel &p, float x, float y, float r, float k = 1) {
  p.feld(x - r - 1, y - r - 1, x + r + 1, y + r + 1, [&](int i, int j) {
    const float dx = (i - x) / r, dy = (j - y) / r, q = dx * dx + dy * dy;
    if (q > 1.1f) return;
    const float rand = q * q * sbG((1.05f - q) * r * 0.5f), g = sbG(1 - ((dx + 0.42f) * (dx + 0.42f) + (dy + 0.45f) * (dy + 0.45f)) * 12);
    p.dazu(i, j, { 0.7f, 0.95f, 1 }, k * (0.55f * rand + 0.05f));
    p.dazu(i, j, SB_WEISS, k * g);
  });
}
static void weltStreusel(const Pinsel &p, float x, float y, float w, float l, SbF f) {
  const float c = cosf(w) * l, s = sinf(w) * l;
  p.schatten(x - c + 1.5f, y - s + 2, x + c + 1.5f, y + s + 2, 1.8f, 1.6f, 0.22f);
  p.kapselF(x - c, y - s, x + c, y + s, 1.9f, 1.9f, f, 0.8f);
}

static const SbF ZUCKER_F[6] = { sbHex(0xFF4B6E), sbHex(0xFFC22E), sbHex(0x34CFA0), sbHex(0x4AA8FF), sbHex(0xA66BFF), sbHex(0xFF8A3C) };

// background with stars, bubbles, embers or sprinkles
static void weltGrund(const Pinsel &p, int art) {
  p.feld(0, 0, LCD_B - 1, LCD_H - 1, [&](int x, int y) { p.misch(x, y, weltFarbe(art, x, y), 1); });
  SbWurf w = { 77u + art };
  if (art == 0) {
    for (int i = 0; i < 90; i++) { const float x = w() * 240, y = w() * 280, k = w(); p.glut(x, y, 1.2f + 1.3f * k * k, sbMix({ 0.7f, 0.8f, 1 }, { 1, 0.9f, 0.7f }, w()), 0.35f + 0.6f * k); }
    weltStern(p, 40, 64, 4, sbHex(0x80C8FF)); weltStern(p, 190, 168, 5, sbHex(0xFFB0E0)); weltStern(p, 92, 72, 3, sbHex(0xFFE0A0)); weltStern(p, 30, 236, 3.5f, sbHex(0xA0FFFF));
  } else if (art == 1) {
    for (int i = 0; i < 34; i++) { const float x = w() * 240, y = w() * 280, r = 1.5f + 5.5f * w() * w(); weltBlase(p, x, y, r, 0.5f + 0.4f * w()); }
  } else if (art == 2) {
    for (int i = 0; i < 46; i++) { const float x = w() * 240, y = w() * 280, k = w(); p.glut(x, y, 1.5f + 2.5f * k, sbHex(0xFF9A30), 0.35f + 0.5f * k); }
  } else {
    for (int i = 0; i < 40; i++) { const float x = w() * 240, y = w() * 280, a = w() * 3.14f; weltStreusel(p, x, y, a, 2.6f, ZUCKER_F[i % 6]); }
  }
}

// ---- Tube (rail and walls)
static SbF weltRohr(int art, float nx, float ny, float nz, float x, float y) {
  if (art == 0) {                                             // neon tube
    const float h = sbHoch32(nx * SB_HX + ny * SB_HY + nz * SB_HZ), k = nz * nz;
    return sbMix(sbHex(0x0A3CB4), sbHex(0x6CF2FF), k) * (0.75f + 0.45f * k) + SB_WEISS * (0.55f * k * k * k + 0.7f * h);
  }
  if (art == 1) {                                             // coral
    const float t = sbStufe(0.55f, 0.75f, sbWeich(x * 0.55f, y * 0.55f));
    return sbPlastik(nx, ny, nz, sbMix(sbHex(0xFF6A4A), sbHex(0xFFC08A), t), 0.9f);
  }
  if (art == 2) return sbChrom(nx, ny, nz, { 1.12f, 0.74f, 0.34f });      // gold
  const float s = sinf((x + y) * 0.62f + nx * 1.2f);          // candy cane
  return sbPlastik(nx, ny, nz, sbMix(sbHex(0xFFFFFF), sbHex(0xF02848), sbStufe(-0.22f, 0.22f, s)), 1);
}

// ---- Bumper; an = lit
static SbF weltKnopf(int art, int nr, float nx, float ny, float nz, bool an) {
  static const SbF F[WELTEN][4] = { { sbHex(0xFF5AB4), sbHex(0x3CC8FF), sbHex(0xFFB03C), sbHex(0x8C6CFF) }, { sbHex(0xFF6FA8), sbHex(0xFFC83C), sbHex(0x5CE0B0), sbHex(0xB48CFF) },
                                    { sbHex(0xFF5014), sbHex(0xFF7A14), sbHex(0xFF3C28), sbHex(0xFF9A1E) }, { sbHex(0xFF4B7E), sbHex(0x36CFA6), sbHex(0xFFB42E), sbHex(0x6CA6FF) } };
  SbF f = F[art][nr & 3];
  if (art == 0) {                                             // planet
    const float b = sinf(ny * 7 + nx * 2 + 1.6f * sbWeich(nx * 2.5f + nr * 9, ny * 5));
    f = sbMix(f, sbMix(f, SB_WEISS, 0.65f), sbStufe(-0.1f, 0.6f, b));
  } else if (art == 1) {                                      // sea urchin
    const float w = atan2f(ny + 0.12f, nx + 0.10f), q = nx * nx + ny * ny;
    f = sbMix(f, sbMix(f, SB_WEISS, 0.55f), sbStufe(0.2f, 0.9f, sinf(w * 10)) * sbStufe(0.02f, 0.25f, q));
  } else if (art == 2) {                                      // lava rock
    const float d = sbRisse(nx * 0.85f + nr * 3.3f + 9, ny * 0.85f + nr * 2.1f + 9), l = sbG(1 - d * (an ? 1.6f : 3.2f));
    const SbF fels = sbPlastik(nx, ny, nz, an ? sbHex(0xD84818) : sbHex(0xA02C14), 0.9f);
    return sbMix(fels, sbMix(f, sbHex(0xFFF0A0), l * l) * (an ? 1.3f : 1.0f), sbStufe(0.1f, 0.7f, l));
  } else {                                                    // lollipop
    const float w = atan2f(ny, nx), r = sqrtf(nx * nx + ny * ny);
    f = sbMix(f, SB_WEISS, 0.92f * sbStufe(-0.25f, 0.25f, sinf(w * 3 + r * 7)));
  }
  const SbF c = sbPlastik(nx, ny, nz, f * (an ? 1.25f : 0.88f), 1);
  return an ? c + sbMix(f, SB_WEISS, 0.4f) * (0.30f + 0.35f * nz * nz) : c;
}
static SbF weltKnopfLicht(int art, int nr) {
  static const SbF L[WELTEN][4] = { { sbHex(0xFF50C0), sbHex(0x30B4FF), sbHex(0xFFA030), sbHex(0x8C6CFF) }, { sbHex(0xFF70B0), sbHex(0xFFD040), sbHex(0x50FFC0), sbHex(0xB48CFF) },
                                    { sbHex(0xFF6010), sbHex(0xFF7A14), sbHex(0xFF4010), sbHex(0xFF9A1E) }, { sbHex(0xFF3078), sbHex(0x20E0A0), sbHex(0xFFB020), sbHex(0x50A0FF) } };
  return L[art][nr & 3];
}

// ---- Picture between the slingshots, center at x, y
static void weltPlanet(const Pinsel &p, float x, float y, float r, SbF f, SbF ringF) {
  auto bahn = [&](bool vorn) {
    p.feld(x - r * 2, y - r * 1.1f, x + r * 2, y + r * 1.1f, [&](int i, int j) {
      const float u = i - x, v = j - y, a = u * 0.955f + v * 0.295f, b = (v * 0.955f - u * 0.295f) * 3.4f, d = sqrtf(a * a + b * b) / r;
      if ((b > 0) != vorn || d < 1.28f || d > 1.92f) return;
      const float m = 0.55f + 0.45f * sinf(d * 26), k = sbStufe(1.28f, 1.34f, d) * (1 - sbStufe(1.84f, 1.92f, d));
      p.misch(i, j, sbMix(ringF * 0.5f, ringF, m) * (0.75f + 0.25f * a / (r * 1.9f)), k * 0.88f);
    });
  };
  p.glut(x, y, r * 2.1f, f, 0.35f);
  bahn(false);
  p.kugel(x, y, r, [&](float nx, float ny, float nz, int, int) {
    const float b = sinf(ny * 11 - nx * 3.2f + 2.4f * sbWolke(nx * 1.6f + 4, ny * 3.5f + 8));
    const SbF g = sbMix(f, sbMix(f, { 1, 0.95f, 0.8f }, 0.7f), sbStufe(-0.5f, 0.8f, b));
    const float d = sbG(0.12f + 0.95f * (nx * SB_LX + ny * SB_LY + nz * 0.55f));
    return g * d + f * (0.45f * (1 - nz) * (1 - nz));
  });
  bahn(true);
}
static void weltRakete(const Pinsel &p, float x, float y, float g) {
  const float ux = 0.62f * g, uy = -0.78f * g, sx = 0.78f * g, sy = 0.62f * g;
  p.glut(x - ux * 15, y - uy * 15, 11 * g, sbHex(0xFF8020), 0.9f);
  p.kapselF(x - ux * 9, y - uy * 9, x - ux * 17, y - uy * 17, 3.4f * g, 0.6f, sbHex(0xFFC030), 0.4f);
  p.kapselF(x - ux * 5 + sx * 3, y - uy * 5 + sy * 3, x - ux * 10 + sx * 7, y - uy * 10 + sy * 7, 2.2f * g, 1.3f * g, sbHex(0xE83A3A));
  p.kapselF(x - ux * 5 - sx * 3, y - uy * 5 - sy * 3, x - ux * 10 - sx * 7, y - uy * 10 - sy * 7, 2.2f * g, 1.3f * g, sbHex(0xE83A3A));
  p.kapselF(x - ux * 7, y - uy * 7, x + ux * 6, y + uy * 6, 4.6f * g, 4.6f * g, sbHex(0xF2F4FA));
  p.kapselF(x + ux * 8, y + uy * 8, x + ux * 14, y + uy * 14, 4.0f * g, 0.8f * g, sbHex(0xE83A3A));
  p.kugelF(x + ux * 3, y + uy * 3, 2.3f * g, sbHex(0x3CA0F0), 1);
}
static void weltAugen(const Pinsel &p, float x, float y, float ab, float r) {
  for (int s = -1; s <= 1; s += 2) {
    p.kugelF(x + s * ab, y, r, { 1, 1, 1 }, 0.2f);
    p.kugelF(x + s * ab + r * 0.15f, y + r * 0.2f, r * 0.58f, sbHex(0x1A1430), 0.2f);
    p.kugelF(x + s * ab - r * 0.12f, y - r * 0.12f, r * 0.24f, { 1, 1, 1 }, 0);
  }
}
static void weltMund(const Pinsel &p, float x, float y, float b, SbF f) {
  for (int i = -4; i < 4; i++) {
    const float a = i / 4.0f, c = (i + 1) / 4.0f;
    p.kapsel(x + a * b, y - a * a * b * 0.55f, x + c * b, y - c * c * b * 0.55f, 1.2f, 1.2f, [&](float, float, float, int, int) { return f; });
  }
}
static void weltKrake(const Pinsel &p, float x, float y) {
  const SbF f = sbHex(0xB05CF0), h = sbHex(0xFFB4E0);
  for (int k = 0; k < 6; k++) {
    const float s = k < 3 ? -1 : 1, n = k % 3;
    float ax = x + s * (5 + n * 5), ay = y + 11 - n * 1.5f, w = 1.45f - n * 0.50f;
    for (int i = 0; i < 9; i++) {
      const float bx = ax + s * cosf(w) * 3.9f, by = ay + sinf(w) * 3.9f, r = 4.6f - i * 0.38f;
      p.kapselF(ax, ay, bx, by, r, r - 0.38f, f * (0.92f + 0.05f * n), 0.5f);
      if (i > 2 && i % 2) p.kugelF(bx, by + 0.6f, 1.0f, h, 0.2f);
      ax = bx; ay = by;
      w -= 0.10f + i * (0.05f + 0.02f * n);
    }
  }
  p.kapselF(x, y - 7, x, y + 7, 18.5f, 14.5f, f, 0.8f);
  p.kugelF(x - 10, y + 7, 2.8f, h, 0, 0.55f); p.kugelF(x + 10, y + 7, 2.8f, h, 0, 0.55f);
  weltAugen(p, x, y - 1, 6.2f, 4.8f);
  weltMund(p, x, y + 10, 4.2f, sbHex(0x501C70));
}
static void weltBerg(const Pinsel &p, float x, float y) {
  p.feld(x - 62, y - 58, x + 62, y + 40, [&](int i, int j) { const float u = (i - x) / 60, v = (j - y + 8) / 46, q = 1 - u * u - v * v; if (q > 0) p.misch(i, j, sbHex(0x1A0A12), 0.85f * sbStufe(0, 0.6f, q)); });
  p.glut(x, y - 22, 40, sbHex(0xFF5010), 1.0f);
  for (int i = 0; i < 5; i++) { const float s = 7 + i * 2.2f; p.kugelF(x + sinf(i * 1.9f) * (4 + i * 2), y - 27 - i * 6, s * 0.75f, sbMix(sbHex(0xB05030), sbHex(0x5A4A5A), i / 4.0f), 0.1f, 0.75f - i * 0.1f); }
  p.feld(x - 44, y - 22, x + 44, y + 26, [&](int i, int j) {
    const float v = (j - y + 20) / 45.0f, u = i - x, rau = (sbWolke(i * 0.11f, j * 0.11f) - 0.5f) * 9, halb = 9 + 34 * v * (0.55f + 0.45f * v), d = halb - fabsf(u) + rau * v;
    if (v < 0 || d < -0.5f || v > 1) return;
    const float seite = u / halb;
    SbF c = sbMix(sbHex(0xB87A64), sbHex(0x3A2028), sbG(0.42f + 0.6f * seite + rau * 0.05f)) * (0.75f + 0.5f * sbWolke(i * 0.2f, j * 0.2f));
    float l = 0;
    static const float S[3][3] = { { -0.25f, 0.9f, 3.4f }, { 0.22f, 0.65f, 2.8f }, { 0.62f, 0.95f, 2.0f } };
    for (auto &s : S) if (v < s[1]) l = max(l, sbG(1.25f - fabsf(u - s[0] * halb - 2.2f * sinf(j * 0.28f + s[2])) / (s[2] * (1.15f - v * 0.6f))));
    if (v < 0.09f) l = 1;
    c = sbMix(c + sbHex(0xFF5010) * (0.35f * sbG(1 - v * 1.6f)), sbMix(sbHex(0xFF4208), sbHex(0xFFE470), l * l), sbStufe(0.1f, 0.6f, l));
    p.misch(i, j, c, sbG(d + 0.5f) * (1 - sbStufe(0.86f, 1.0f, v)));
  });
}
static void weltTorte(const Pinsel &p, float x, float y) {
  p.schatten(x - 14, y + 22, x + 18, y + 22, 6, 6, 0.25f);
  p.feld(x - 24, y + 2, x + 24, y + 25, [&](int i, int j) {
    const float v = (j - y - 3) / 21.0f, halb = 21 - 6 * v, u = (i - x) / halb;
    if (v < 0 || v > 1 || fabsf(u) > 1.03f) return;
    const float f = sinf(u * 17), nx = u * 0.8f + f * 0.25f, nz = sqrtf(max(0.05f, 1 - nx * nx));
    p.misch(i, j, sbPlastik(nx, 0.1f, nz, f > 0 ? sbHex(0x3CC8B4) : sbHex(0x2CA8A0), 0.4f), sbG((1.03f - fabsf(u)) * halb) * sbG((1 - v) * 21 + 0.4f));
  });
  static const float R[3][3] = { { 16, 0, 8.5f }, { 10.5f, -10, 7.8f }, { 4.5f, -19, 6.4f } };
  for (auto &r : R) p.kapselF(x - r[0], y + r[1], x + r[0], y + r[1] - 1, r[2], r[2], sbHex(0xFFF0F6), 0.7f);
  SbWurf w = { 5 };
  for (int i = 0; i < 15; i++) { const float t = w(), a = w() * 3.1f, sx = (w() - 0.5f) * 2 * (22 - 14 * t); p.kapselF(x + sx - cosf(a) * 1.5f, y + 4 - t * 24 - sinf(a) * 1.5f, x + sx + cosf(a) * 1.5f, y + 4 - t * 24 + sinf(a) * 1.5f, 1.1f, 1.1f, ZUCKER_F[i % 6], 0.4f); }
  p.kapselF(x + 1, y - 33, x + 6, y - 41, 0.9f, 0.7f, sbHex(0x4A9A3A), 0.3f);
  p.kugelF(x, y - 29, 6.2f, sbHex(0xE0142E), 1);
}
static void weltMitte(const Pinsel &p, int art, float x, float y) {
  if (art == 0) { weltPlanet(p, x, y, 21, sbHex(0xF0803C), sbHex(0xFFD8A0)); weltRakete(p, x + 38, y - 30, 0.8f); }
  else if (art == 1) weltKrake(p, x, y - 4);
  else if (art == 2) weltBerg(p, x, y + 6);
  else weltTorte(p, x, y + 2);
}

#ifdef ESP32
#pragma GCC pop_options
#endif
