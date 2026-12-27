// Music player with frequency bars, for albums with a player.txt:
//   club    cassette deck with equalizer
//   kinder  seven giraffes that stretch and sing with the music
// Left = bass, right = treble. hoere() gets the sound in the audio task,
// zeichne() turns it into a spectrum. Pictures: src/player/*.bin

#pragma once
#include <Arduino.h>
#include "player/masse.h"

enum PlayerArt : uint8_t { PLAYER_KEIN, PLAYER_CLUB, PLAYER_KINDER };

class Player {
 public:
  static const int B = 240, H = 200, BAND_MAX = 12, TAKT_MS = 40;
  uint8_t art = PLAYER_KEIN;
  volatile uint8_t laut = 12;              // volume 0..12
  float   pegel[BAND_MAX] = { 0 };         // 0..1 per band, bass first

  int baender() const { return art == PLAYER_KINDER ? KI_N : BAND_MAX; }

  void setze(uint8_t a, const uint8_t *club, const uint8_t *kinder) {
    if (a && !ring) {
      ring = (int16_t *)ps_malloc(RING * 2);
      re = (float *)malloc(N * 4); im = (float *)malloc(N * 4);
      fenster = (float *)malloc(N * 4); kos = (float *)malloc(N * 2); sinus = (float *)malloc(N * 2);
      if (!ring || !re || !im || !fenster || !kos || !sinus) { a = PLAYER_KEIN; }
      else {
        memset(ring, 0, RING * 2);
        for (int i = 0; i < N; i++) fenster[i] = 0.5f - 0.5f * cosf(2 * (float)PI * i / N);
        for (int i = 0; i < N / 2; i++) { kos[i] = cosf(2 * (float)PI * i / N); sinus[i] = -sinf(2 * (float)PI * i / N); }
      }
    }
    if (a) memset(ring, 0, RING * 2);
    art = a;
    daten = (const uint16_t *)(a == PLAYER_CLUB ? club : kinder);
    for (int b = 0; b < BAND_MAX; b++) { pegel[b] = kappe[b] = 0; ref[b] = -200; }
  }

  // In the audio task: n samples per channel, interleaved
  void hoere(const int16_t *s, int n, uint32_t hz) {
    if (!ring) return;
    const int teil = hz > 32000 ? 2 : 1;
    uint32_t w = geschrieben;
    for (int i = 0; i + teil <= n; i += teil) {
      int32_t v = teil == 2 ? ((int32_t)s[2 * i] + s[2 * i + 2]) / 2 : s[2 * i];
      ring[w++ & (RING - 1)] = v;
    }
    geschrieben = w;
  }

  const uint16_t *grund() const { return daten; }   // background 240 x 200

  // Draw everything to buf (grund = picture without bars)
  void alles(uint16_t *buf, const uint16_t *grund) {
    memcpy(buf, grund, B * H * 2);
    for (int b = 0; b < baender(); b++) { alt[b] = -1; band(b, buf, grund, nichts); }
    spulen(buf, grund, nichts);
    welle(buf, grund, nichts);
  }

  // Next frame, passes each changed rectangle on. False if it is too early.
  template <class F> bool zeichne(uint32_t ms, uint16_t *buf, const uint16_t *grund, F zeigen) {
    if (ms - takt < TAKT_MS) return false;
    float dt = min(0.2f, (ms - takt) / 1000.0f);
    takt = ms;
    messen(ms, dt);
    lauf += dt;
    for (int b = 0; b < baender(); b++) band(b, buf, grund, zeigen);
    spulen(buf, grund, zeigen);
    welle(buf, grund, zeigen);
    return true;
  }

  // Color of a band: u = 0 bass (red) to 1 treble (violet)
  static void farbe(float u, int *f) {
    float h = u * 4.7f;
    int k = (int)h, x = (int)((h - k) * 255);
    int r = k == 0 ? 255 : k == 1 ? 255 - x : k == 4 ? x : 0;
    int g = k == 0 ? x : k == 1 || k == 2 ? 255 : k == 3 ? 255 - x : 0;
    int b = k == 2 ? x : k >= 3 ? 255 : 0;
    f[0] = 40 + r * 215 / 255; f[1] = 40 + g * 215 / 255; f[2] = 40 + b * 215 / 255;
  }

 private:
  static const int N = 1024, RING = 8192;
  // the sound is still about 0.15 s in the amplifier buffer
  static const int VORLAUF = 3300;
  int16_t *ring = nullptr;
  float   *re = nullptr, *im = nullptr, *fenster = nullptr, *kos = nullptr, *sinus = nullptr;
  volatile uint32_t geschrieben = 0;
  uint32_t gelesen = 0, frisch = 0, takt = 0;
  const uint16_t *daten = nullptr;
  float ref[BAND_MAX] = { 0 }, kappe[BAND_MAX] = { 0 }, lauf = 0;
  int   alt[BAND_MAX] = { 0 };

  static void nichts(int, int, int, int) {}
  static uint16_t rgb(int r, int g, int b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

  void fft() {
    for (int i = 1, j = 0; i < N; i++) {
      int bit = N >> 1;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; }
    }
    for (int l = 2; l <= N; l <<= 1) {
      const int h = l / 2, s = N / l;
      for (int i = 0; i < N; i += l)
        for (int k = 0; k < h; k++) {
          const float c = kos[k * s], d = sinus[k * s];
          float &ar = re[i + k], &ai = im[i + k], &br = re[i + k + h], &bi = im[i + k + h];
          const float tr = br * c - bi * d, ti = br * d + bi * c;
          br = ar - tr; bi = ai - ti; ar += tr; ai += ti;
        }
    }
  }

  void messen(uint32_t ms, float dt) {
    float ziel[BAND_MAX] = { 0 };
    const uint32_t w = geschrieben;
    if (w != gelesen) { gelesen = w; frisch = ms; }
    if (ms - frisch < 200) {
      const uint32_t ab = w - VORLAUF - N;
      for (int i = 0; i < N; i++) { re[i] = ring[(ab + i) & (RING - 1)] * fenster[i]; im[i] = 0; }
      fft();
      const int n = baender();
      float db[BAND_MAX], hoch = -200;
      const float dazu = 40 * log10f(12.0f / max(1, (int)laut));   // curve of the library
      const float q = powf(10000.0f / 60, 1.0f / n);
      float f0 = 60;
      for (int b = 0; b < n; b++, f0 *= q) {
        int k0 = (int)(f0 * N / 22050 + 0.5f), k1 = max(k0 + 1, (int)(f0 * q * N / 22050 + 0.5f));
        float s = 0;
        for (int k = k0; k < k1; k++) s += re[k] * re[k] + im[k] * im[k];
        db[b] = 10 * log10f(s + 1) + dazu + 3.5f * b * log10f(q) / 0.30103f;
        hoch = max(hoch, db[b]);
      }
      for (int b = 0; b < n; b++) {        // measure each band against its own slowly falling maximum
        ref[b] = max(max(db[b], ref[b] - 2.5f * dt), max(hoch - 14, 65.0f));
        ziel[b] = constrain((db[b] - ref[b]) / 16 + 1, 0.0f, 1.0f);
      }
    }
    for (int b = 0; b < baender(); b++) {
      if (ziel[b] > pegel[b]) pegel[b] += (ziel[b] - pegel[b]) * 0.65f;
      else                    pegel[b] = max(ziel[b], pegel[b] - dt * (art == PLAYER_KINDER ? 1.8f : 2.4f));
      kappe[b] = max(pegel[b], kappe[b] - dt * 0.45f);
    }
  }

  template <class F> void band(int b, uint16_t *buf, const uint16_t *grund, F zeigen) {
    if (art == PLAYER_CLUB) balken(b, buf, grund, zeigen);
    else                    giraffe(b, buf, grund, zeigen);
  }

  // LED bars with a falling peak
  template <class F> void balken(int b, uint16_t *buf, const uint16_t *grund, F zeigen) {
    const int an = (int)(pegel[b] * CL_KAESTCHEN + 0.5f), oben = max(an, (int)(kappe[b] * CL_KAESTCHEN + 0.5f));
    const int neu = an * 32 + oben;
    if (neu == alt[b]) return;
    const int x = b * 20 + 2, vAn = alt[b] < 0 ? 0 : alt[b] >> 5, vOben = alt[b] < 0 ? CL_KAESTCHEN : alt[b] & 31;
    alt[b] = neu;
    int f[3];
    farbe(b / 11.0f, f);
    const int k0 = max(0, min(an, vAn) - 1), k1 = min(CL_KAESTCHEN, max(oben, vOben));
    for (int k = k0; k < k1; k++) {
      const bool hell = k < an, spitze = k == oben - 1 && oben > an;
      const int y = CL_UNTEN - (k + 1) * 8;
      for (int j = 0; j < 6; j++) {
        uint16_t *p = buf + (y + j) * B + x;
        if (!hell && !spitze) { memcpy(p, grund + (y + j) * B + x, 32); continue; }
        const int m = spitze ? 0 : j == 0 ? 90 : j == 5 ? -50 : 0;
        uint16_t c = spitze ? 0xFFFF : rgb(constrain(f[0] + m, 0, 255), constrain(f[1] + m, 0, 255), constrain(f[2] + m, 0, 255));
        for (int i = 0; i < 16; i++) p[i] = c;
      }
    }
    if (k1 > k0) zeigen(x, CL_UNTEN - k1 * 8, 16, (k1 - k0) * 8);
  }

  // Giraffe, opens its mouth above SINGT
  template <class F> void giraffe(int b, uint16_t *buf, const uint16_t *grund, F zeigen) {
    const KiGiraffe &g = KI_GIRAFFE[b];
    const float e = pegel[b] * pegel[b] * (3 - 2 * pegel[b]);
    const int hoch = g.ruhe + (int)((g.h - g.ruhe) * e + 0.5f);
    const bool singt = pegel[b] > 0.62f;
    const int neu = hoch * 2 + singt;
    if (neu == alt[b]) return;
    const int y0 = KI_GRAS - max(hoch, alt[b] < 0 ? 0 : alt[b] >> 1);
    alt[b] = neu;
    const uint16_t *s = daten + g.ab + (singt ? g.b * g.h : 0);
    for (int y = y0; y < KI_GRAS; y++) {
      const int q = y - (KI_GRAS - hoch);
      uint16_t *p = buf + y * B + g.x;
      memcpy(p, grund + y * B + g.x, g.b * 2);
      if (q < 0) continue;
      const uint16_t *z = s + q * g.b;
      for (int x = 0; x < g.b; x++) if (z[x] != KI_LEER) p[x] = z[x];
    }
    zeigen(g.x, y0, g.b, KI_GRAS - y0);
  }

  // Cassette reels
  template <class F> void spulen(uint16_t *buf, const uint16_t *grund, F zeigen) {
    if (art != PLAYER_CLUB) return;
    const int k = (int)(lauf * 14) % CL_SPULE_N;
    const uint16_t *s = daten + B * H + k * CL_SPULE * CL_SPULE;
    for (int i = 0; i < 2; i++) {
      const int x = CL_SPULE_X[i];
      for (int y = 0; y < CL_SPULE; y++) memcpy(buf + (CL_SPULE_Y + y) * B + x, s + y * CL_SPULE, CL_SPULE * 2);
      zeigen(x, CL_SPULE_Y, CL_SPULE, CL_SPULE);
    }
  }

  // Wave, as high as the band is loud
  template <class F> void welle(uint16_t *buf, const uint16_t *grund, F zeigen) {
    const int h = WELLE_H, n = baender();
    for (int y = WELLE_Y; y < WELLE_Y + h; y++) memcpy(buf + y * B + WELLE_X, grund + y * B + WELLE_X, WELLE_B * 2);
    int vy = 0;
    for (int i = 0; i < WELLE_B; i++) {
      const float u = (float)i / (WELLE_B - 1), v = u * (n - 1);
      const int b = min((int)v, n - 2);
      const float a = 1.5f + (h / 2 - 3.0f) * (pegel[b] + (pegel[b + 1] - pegel[b]) * (v - b));
      const int y = WELLE_Y + h / 2 + (int)floorf(a * sinf(2 * (float)PI * (2.2f * u + 9.5f * u * u * u - lauf * 0.9f)) + 0.5f);
      int f[3];
      farbe(u, f);
      const uint16_t c = rgb(f[0], f[1], f[2]);
      const int y0 = i ? min(vy, y) : y, y1 = (i ? max(vy, y) : y) + 1;
      for (int j = y0; j <= y1 && j < WELLE_Y + h; j++) buf[j * B + WELLE_X + i] = c;
      vy = y;
    }
    zeigen(WELLE_X, WELLE_Y, WELLE_B, h);
  }
};
