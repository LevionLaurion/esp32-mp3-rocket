// speakerrocket - Lagerfeuer: Szene, Flammen und Funken malen (Bedienung in feuer.h)
//
// Die Szene steht fest und wird einmal gemalt, je Bildpunkt drei Bytes: Farbe bei Nacht,
// wie viel Feuerschein ankommt, wie viel Glut. Je Bild kommen dazu: der Feuerschein, der
// mit den Flammen flackert, die pulsierende Glut, die Flammen und die Funken.
// Flammen: Rauschen, das nach oben zieht und seitlich verzerrt wird (domain warping), von
// einer Flammenform beschnitten und ueber eine Farbrampe gemalt. Gerechnet auf einem Raster
// von 4 Punkten, dazwischen linear. Zwei Kerne koennen sich ein Bild teilen (teil()).
// Pruefen am PC: tools/feuer/pruefen.py

#pragma once
#include <Arduino.h>

#ifdef ESP32
#pragma GCC push_options
#pragma GCC optimize("O3")
#endif

struct FeuerFarbe { uint8_t glut[3], mitte[3], hell[3], kern[3]; };   // Flamme von aussen nach innen

class FeuerBild {
 public:
  static const int B = 240, H = 280, S = 4, GB = B / S + 1, GH = H / S + 1, FUNKEN = 26, BODEN = 238;

  // szene: B * H * 3 Bytes, darf im PSRAM liegen
  void start(uint32_t saat, uint8_t *szene) {
    zufall = saat | 1;
    bild = szene;
    for (int i = 0; i < 4096; i++) rausch[i] = rnd() * 255;
    zeit = 20 + rnd() * 50;
    malSzene();
    for (int i = 0; i < FUNKEN; i++) fu[i].leben = -rnd() * 4;
  }

  void farben(const FeuerFarbe &f) {
    static const uint8_t NACHT[8][3] = { { 0, 0, 0 }, { 5, 8, 24 }, { 13, 18, 44 }, { 190, 200, 230 }, { 1, 4, 7 }, { 9, 8, 8 }, { 14, 9, 6 }, { 12, 12, 15 } };
    for (int i = 0; i < 256; i++) {
      const uint8_t *a = NACHT[i >> 5], *b = i >> 5 == 1 ? NACHT[2] : NACHT[0];   // Himmel laeuft zum Horizont hin auf
      const float t = (i & 31) / 31.0f;
      uint8_t c[3];
      for (int k = 0; k < 3; k++) c[k] = i >> 5 == 1 ? a[k] + (b[k] - a[k]) * t : a[k] * (0.35f + 0.65f * t);
      nacht[i] = packe(c[0], c[1], c[2]);
      const float v = i / 255.0f;
      for (int k = 0; k < 3; k++) {
        const float w = v < 0.30f ? f.glut[k] * (v / 0.30f) * (v / 0.30f)
                      : v < 0.55f ? f.glut[k] + (f.mitte[k] - f.glut[k]) * (v - 0.30f) / 0.25f
                      : v < 0.80f ? f.mitte[k] + (f.hell[k] - f.mitte[k]) * (v - 0.55f) / 0.25f
                                  : f.hell[k] + (f.kern[k] - f.hell[k]) * (v - 0.80f) / 0.20f;
        c[k] = (uint8_t)w;
      }
      flamme[i] = packe(c[0], c[1], c[2]);
    }
    for (int k = 0; k < 3; k++) schein[k] = 0.45f * f.mitte[k] + 0.55f * f.hell[k];
  }

  // gross 0..1: Glut mit kleinen Flammen bis hoch loderndes Feuer
  void lauf(float dt, float gross) {
    groesse += (gross - groesse) * min(1.0f, dt * 1.2f);
    zeit += dt;
    blitz *= max(0.0f, 1 - 5 * dt);
    for (int i = 0; i < FUNKEN; i++) {
      Funke &p = fu[i];
      p.leben += dt;
      if (p.leben < 0) continue;
      if (p.leben >= p.dauer) {
        p.leben = p.dauer > 0 ? -rnd() * (3.6f - 2.8f * groesse) : 0;
        p.dauer = 1.0f + rnd() * 1.8f;
        p.x = 120 + (rnd() - 0.5f) * 130;
        p.y = BODEN - 26 - rnd() * 20;
        p.vx = (rnd() - 0.5f) * 26;
        p.vy = -(48 + rnd() * 70) * (0.65f + 0.45f * groesse);
        p.ph = rnd() * 6.28f;
        continue;
      }
      p.vx += sinf(p.leben * 5 + p.ph) * 50 * dt;
      p.vy *= 1 - 0.32f * dt;
      p.x += p.vx * dt; p.y += p.vy * dt;
    }
  }

  // Ein Knackser, kraft 0..1: die Scheite spucken Funken, ein kraeftiger laesst das Feuer kurz aufleuchten
  void knack(float kraft) {
    if (kraft <= 0) return;
    int neu = 2 + (int)(kraft * 7);
    const float ort = 120 + (rnd() - 0.5f) * 110;
    for (int i = 0; i < FUNKEN && neu; i++) {
      Funke &p = fu[i];
      if (p.leben >= 0 && p.leben < p.dauer) continue;
      p.leben = 0;
      p.dauer = 0.5f + rnd() * 0.9f;
      p.x = ort + (rnd() - 0.5f) * 10;
      p.y = BODEN - 24 - rnd() * 14;
      p.vx = (rnd() - 0.5f) * (50 + 90 * kraft);
      p.vy = -(60 + rnd() * 110) * (0.6f + 0.6f * kraft);
      p.ph = rnd() * 6.28f;
      neu--;
    }
    if (kraft > 0.5f && zeit - blitzZeit > 0.5f) { blitz = 0.13f * kraft; blitzZeit = zeit; }   // weich, kein Blitzen
  }

  float helligkeit() const { return hell; }            // flackert um 0,8

  // Vor jedem Bild einmal, danach duerfen zwei Kerne je einen Teil malen
  void stelle() {
    hell = 0.62f + 0.42f * (0.6f * weich(zeit * 3.1f, 7.3f) + 0.4f * weich(zeit * 8.3f, 31.7f)) + blitz;
    const float s = hell * (0.42f + 0.58f * groesse);
    for (int i = 0; i < 256; i++)
      warm[i] = packe(min(255, (int)(i * s * schein[0] / 255)), min(255, (int)(i * s * schein[1] / 255)), min(255, (int)(i * s * schein[2] / 255)));
  }

  // Bildzeilen S * g0 bis S * g1 (hoechstens GH - 1), zeile(y, punkte) bekommt jede fertig
  template <class F> void teil(int g0, int g1, F zeile) {
    Knoten reihe[2][GB];
    uint16_t px[B];
    int y = g0 * S;
    for (int gy = g0; gy <= g1; gy++) {
      Knoten *neu = reihe[gy & 1], *alt = reihe[!(gy & 1)];
      for (int gx = 0; gx < GB; gx++) neu[gx] = knoten(gx * S, gy * S);
      if (gy == g0) continue;
      for (int v = 0; v < S; v++, y++) {
        maleZeile(y, alt, neu, v, px);
        zeile(y, px);
      }
    }
  }

 private:
  struct Knoten { int h, g; };                          // Hitze der Flamme und Puls der Glut, 0..255 * 16
  struct Funke { float x, y, vx, vy, leben, dauer = 0, ph; } fu[FUNKEN];
  uint8_t *bild = nullptr;
  float    zeit = 0, groesse = 0.5f, hell = 0.8f, blitz = 0, blitzZeit = 0, schein[3];
  uint32_t zufall = 1;
  uint8_t  rausch[4096];                                // 64 x 64, wiederholt sich
  uint32_t nacht[256], warm[256], flamme[256];          // je Farbe 10 Bit, so lassen sich drei addieren

  static uint32_t packe(int r, int g, int b) { return (uint32_t)r << 20 | g << 10 | b; }
  static float grenz(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
  static float stufe(float a, float b, float v) { v = grenz((v - a) / (b - a)); return v * v * (3 - 2 * v); }
  float rnd() { zufall = zufall * 1664525u + 1013904223u; return (zufall >> 8) / 16777216.0f; }

  float weich(float x, float y) const {                 // Rauschen 0..1, weich zwischen den Gitterpunkten
    x += 6400; y += 6400;
    const int xi = (int)x, yi = (int)y;
    float u = x - xi, v = y - yi;
    u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
    const uint8_t *o = rausch + ((yi & 63) << 6), *n = rausch + ((yi + 1 & 63) << 6);
    const int a = xi & 63, b = xi + 1 & 63;
    const float p = o[a] + (o[b] - o[a]) * u, q = n[a] + (n[b] - n[a]) * u;
    return (p + (q - p) * v) * (1 / 255.0f);
  }

  Knoten knoten(int x, int y) const {
    Knoten k = { 0, 0 };
    if (y > BODEN - 60) k.g = (int)(4080 * (0.35f + 0.65f * weich(x * 0.045f + zeit * 0.22f, y * 0.06f - zeit * 0.31f)));
    const float hoch = 92 + 138 * groesse, v = (BODEN - y) / hoch;
    if (v > 1.25f || v < -0.05f) return k;
    const float xf = x - 120.0f, breit = 84 + 40 * groesse;        // gross: bis an den Bildrand
    if (fabsf(xf) > breit + 44) return k;
    const float vv = v < 0 ? 0 : v;
    // seitlich verzerren, oben mehr als unten
    const float w1 = weich(x * 0.017f + 3.1f, y * 0.020f + zeit * 1.35f) - 0.5f;
    const float w2 = weich(x * 0.045f + 9.7f, y * 0.038f + zeit * 2.5f) - 0.5f;
    const float sx = xf + (w1 * 104 + w2 * 34) * (0.12f + vv);
    // Rauschen steigt auf und ist in die Hoehe gezogen
    const float n = 0.58f * weich(sx * 0.040f + 17, y * 0.018f + zeit * 2.3f) + 0.29f * weich(sx * 0.082f + 5, y * 0.040f + zeit * 3.9f) +
                    0.13f * weich(sx * 0.18f + 41, y * 0.085f + zeit * 6.1f);
    // Form: unten bauchig, oben spitz
    const float weite = breit * (1 - 0.80f * stufe(0.10f, 1.10f, vv)) * (0.80f + 0.20f * stufe(0, 0.2f, vv));
    const float q = sx / weite, form = 1 - q * q;
    if (form < -0.6f) return k;
    float h = 0.98f * form + 0.62f - 1.02f * vv - 1.35f * (1 - n) * (0.42f + 0.75f * vv);
    h *= stufe(-0.05f, 0.10f, v);
    k.h = (int)(4080 * grenz(h));
    return k;
  }

  void maleZeile(int y, const Knoten *o, const Knoten *u, int v, uint16_t *px) {
    static const uint8_t RASTER[4][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } };
    const uint8_t *s = bild + y * B * 3;
    int h0 = o[0].h * (S - v) + u[0].h * v, g0 = o[0].g * (S - v) + u[0].g * v;
    for (int gx = 1, x = 0; gx < GB; gx++) {
      const int h1 = o[gx].h * (S - v) + u[gx].h * v, g1 = o[gx].g * (S - v) + u[gx].g * v;
      for (int j = 0; j < S; j++, x++, s += 3) {
        uint32_t f = nacht[s[0]] + warm[s[1]];
        int h = (h0 * (S - j) + h1 * j) >> 8;            // 0..255
        if (s[2] & 128) h = h * 5 >> 3;                  // Holz und Steine vorn: Flammen sind dahinter
        const int gl = s[2] & 127;
        if (gl) {
          const int g = gl * ((g0 * (S - j) + g1 * j) >> 8) >> 7;
          if (g > h) h = g;
        }
        if (h) f += flamme[h > 255 ? 255 : h];
        const int d = RASTER[y & 3][x & 3];
        int r = (f >> 20) + d, g = (f >> 10 & 1023) + (d >> 1), b = (f & 1023) + d;
        if (r > 255) r = 255;
        if (g > 255) g = 255;
        if (b > 255) b = 255;
        px[x] = (r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3;
      }
      h0 = h1; g0 = g1;
    }
    for (int i = 0; i < FUNKEN; i++) {                   // Funken: heller Kern, kleiner Hof
      const Funke &p = fu[i];
      if (p.leben < 0 || p.leben >= p.dauer) continue;
      const float dy = y - p.y;
      if (dy < -2.2f || dy > 2.2f) continue;
      const float rest = 1 - p.leben / p.dauer, kraft = min(1.0f, rest * 1.8f);
      for (int x = max(0, (int)p.x - 2); x <= min(B - 1, (int)p.x + 3); x++) {
        const float dx = x - p.x, l = 1 - (dx * dx + dy * dy) * (0.24f + 0.25f * (1 - rest));
        if (l <= 0) continue;
        const uint32_t f = flamme[(int)(l * kraft * 235)];
        const int r = min(31, (px[x] >> 11) + (int)(f >> 23)), g = min(63, (px[x] >> 5 & 63) + (int)((f >> 10 & 1023) >> 2)), b = min(31, (px[x] & 31) + (int)((f & 1023) >> 3));
        px[x] = r << 11 | g << 5 | b;
      }
    }
  }

  // ---- Szene, einmal beim Start
  void setze(int x, int y, int n, float l, float g, bool vorn) {
    if (x < 0 || x >= B || y < 0 || y >= H) return;
    uint8_t *p = bild + (y * B + x) * 3;
    p[0] = n; p[1] = (uint8_t)(255 * grenz(l)); p[2] = (uint8_t)(127 * grenz(g)) | (vorn ? 128 : 0);
  }

  void malSzene() {
    const int erde = 214;                                // Horizont
    for (int y = 0; y < H; y++)
      for (int x = 0; x < B; x++) {
        if (y < erde) {
          const float d = hypot2(x - 120, (y - 190) * 0.85f);
          setze(x, y, 32 + y * 31 / erde, 0.13f * expf(-d * d / 9000), 0, false);
        } else {                                         // Boden: hell am Feuer, Grashalme und Steinchen
          const float dx = (x - 120) / 170.0f, dy = (y - BODEN - 4) / 52.0f, d = dx * dx + dy * dy;
          const float k = 0.55f + 0.6f * weich(x * 0.35f, y * 0.8f) * weich(x * 0.09f + 9, y * 0.2f);
          setze(x, y, 160 + 31 * (y - erde) / (H - erde), 0.62f * k * expf(-d * 1.7f), 0, false);
        }
      }
    for (int i = 0; i < 42; i++) {                       // Sterne
      const int x = rnd() * B, y = rnd() * 130;
      setze(x, y, 96 + 6 + (int)(rnd() * 25), 0, 0, false);
    }
    for (int i = 0; i < 13; i++) {                       // Tannen, links und rechts hoeher als in der Mitte
      const float x = i * 20 + (rnd() - 0.5f) * 12, rand = fabsf(x - 120) / 120, hoch = 34 + 62 * rand * rand + rnd() * 22;
      tanne(x, erde + 3, hoch, 0.10f + 0.12f * (1 - rand));
    }
    // Glutbett
    for (int y = BODEN - 19; y < BODEN + 19; y++)
      for (int x = 18; x < 222; x++) {
        const float dx = (x - 120) / 98.0f, dy = (y - BODEN) / 17.0f, d = dx * dx + dy * dy;
        if (d > 1) continue;
        const float n = weich(x * 0.26f, y * 0.42f), m = weich(x * 0.6f + 5, y * 0.8f + 3);
        setze(x, y, 180, 0.30f * m, (1 - d * d) * (0.35f + 0.9f * n * m + 0.25f * m), false);
      }
    stein(14, BODEN - 8, 19, 13, false); stein(226, BODEN - 8, 19, 13, false);
    scheit(46, BODEN - 1, 148, BODEN - 58, 12.0f, false);        // hinten, aneinander gelehnt
    scheit(196, BODEN - 2, 98, BODEN - 62, 12.0f, false);
    scheit(32, BODEN + 10, 182, BODEN - 13, 14.0f, true);          // vorn, ueber Kreuz
    scheit(210, BODEN + 13, 62, BODEN - 8, 13.5f, true);
    static const int8_t ST[7][4] = { { -116, 14, 19, 14 }, { -84, 26, 20, 14 }, { -44, 33, 21, 13 }, { 0, 36, 20, 13 }, { 42, 34, 22, 14 }, { 84, 26, 20, 14 }, { 117, 14, 20, 15 } };
    for (int i = 0; i < 7; i++) stein(120 + ST[i][0], BODEN + ST[i][1], ST[i][2], ST[i][3], true);
  }

  static float hypot2(float a, float b) { return sqrtf(a * a + b * b); }

  void tanne(float mx, float fuss, float hoch, float l) {
    for (int y = fuss - hoch; y < fuss; y++) {
      const float t = (y - (fuss - hoch)) / hoch, stock = t * 6 - (int)(t * 6);   // sechs Astreihen
      const float w = hoch * 0.24f * (0.12f + 0.88f * t) * (0.55f + 0.45f * stock);
      for (int x = mx - w; x <= mx + w; x++) {
        const float zum = (x - mx) / w * (mx < 120 ? 1 : -1);                     // dem Feuer zugewandt heller
        setze(x, y, 128 + 20, l * (0.25f + 0.75f * grenz(zum)) * (0.4f + 0.6f * t) * (0.5f + weich(x * 0.7f, y * 0.7f)), 0, false);
      }
    }
  }

  void stein(float mx, float my, float rx, float ry, bool vorn) {
    const float s = rnd() * 50;
    for (int y = my - ry - 1; y <= my + ry + 1; y++)
      for (int x = mx - rx - 1; x <= mx + rx + 1; x++) {
        const float dx = (x - mx) / rx, dy = (y - my) / ry;
        const float d = dx * dx + dy * dy + 0.22f * (weich(x * 0.16f + s, y * 0.2f) - 0.5f);
        if (d > 1) continue;
        // Licht kommt vom Feuer: Richtung Bildmitte und oben
        const float zu = (120 - mx) / 120, nz = sqrtf(1 - (d < 0 ? 0 : d));
        const float l = grenz(0.10f + 0.75f * (dx * zu * 0.8f - dy * 0.75f) + 0.12f * nz);
        setze(x, y, 224 + 12 + (int)(18 * nz), 1.15f * l * (0.72f + 0.5f * weich(x * 0.5f + s, y * 0.5f)), 0, vorn);
      }
  }

  void scheit(float x0, float y0, float x1, float y1, float r, bool vorn) {
    const float lx = x1 - x0, ly = y1 - y0, lang = hypot2(lx, ly), ex = lx / lang, ey = ly / lang, s = rnd() * 50;
    for (int y = min(y0, y1) - r - 2; y <= max(y0, y1) + r + 2; y++)
      for (int x = min(x0, x1) - r - 2; x <= max(x0, x1) + r + 2; x++) {
        const float px = x - x0, py = y - y0, t = px * ex + py * ey, q = (-px * ey + py * ex) / r * (ex > 0 ? 1 : -1);   // q = -1 oben
        const float dick = 1 + 0.10f * (weich(t * 0.12f + s, 3) - 0.5f);
        if (q < -dick || q > dick) continue;
        const float bogen = r * 0.42f * sqrtf(max(0.0f, 1 - q * q));
        if (t < -bogen || t > lang + bogen) continue;
        const float mitte = 1 - fabsf(x - 120) / 96;     // nah am Feuer
        if (t < bogen) {                                 // Schnittflaeche mit Jahresringen
          const float a = t / (r * 0.42f), d = sqrtf(a * a + q * q);
          const float ring = 0.72f + 0.28f * sinf(d * 15 + weich(x * 0.3f, y * 0.3f) * 3);
          setze(x, y, 192 + 26, (d > 0.86f ? 0.16f : 0.80f * ring) * (0.85f - 0.25f * q), 0, vorn);
          continue;
        }
        const float rinde = weich(t * 0.10f + s, q * 3.2f + s), fein = weich(t * 0.34f + s, q * 6.0f);
        float l = (0.66f - 0.46f * q) * (0.45f + 0.75f * rinde) * (0.75f + 0.4f * fein);
        l *= 0.55f + 0.45f * grenz(mitte + 0.4f);
        // verkohlt und rissig, wo es brennt: Glut sitzt in den Ritzen
        const float heiss = grenz(mitte * 1.5f - 0.15f) * (vorn ? 1 : 0.35f);
        const float riss = 1 - fabsf(weich(t * 0.21f + s + 7, q * 2.4f) - 0.5f) * 7;
        const float g = heiss * (grenz(riss) * 1.0f + 0.28f * grenz(q) * fein);
        setze(x, y, 192 + 16, l * (1 - 0.55f * heiss), g, vorn);
      }
  }
};

#ifdef ESP32
#pragma GCC pop_options
#endif
