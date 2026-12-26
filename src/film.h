// speakerrocket - Film im Albumbild
//
// /A000x/film.bin kommt vom PC (tools/bilder/szenen.py). Das Albumbild
// (cover.bmp) ist der Grund, jedes Bild des Films besteht nur aus Flicken
// darauf: den Stellen, die sich bewegen. Der ganze Film liegt nach dem Laden
// im PSRAM, beim Abspielen wird die Karte nicht gelesen (die braucht die MP3).
//
// Aufbau, alle Zahlen little endian:
//   "SRF1", u16 breite, u16 hoehe, u16 bilder, u16 frei
//   je Bild: u16 dauer_ms, u16 flicken,
//            je Flicken: u16 x, y, b, h, dann b*h Punkte RGB565
#pragma once
#include <Arduino.h>
#include <SD.h>

#define FILM_MAX_BILDER 256
#define FILM_MAX_BYTES  (3u * 1024 * 1024)

class Film {
public:
  // Ganze Datei lesen und pruefen. Liefert false, wenn sie nicht passt.
  bool laden(File &f, int w, int h) {
    leeren();
    size_t g = f.size();
    if (g < 12 || g > FILM_MAX_BYTES) return false;
    daten = (uint8_t *)ps_malloc(g);
    if (!daten) return false;
    size_t da = 0;
    while (da < g) {
      size_t n = f.read(daten + da, min((size_t)32768, g - da));
      if (!n) break;
      da += n;
      yield();
    }
    if (da != g || memcmp(daten, "SRF1", 4) || u16(4) != w || u16(6) != h) { leeren(); return false; }
    W = w; H = h;
    int bilder = u16(8);
    if (bilder < 1 || bilder > FILM_MAX_BILDER) { leeren(); return false; }
    size_t p = 12;
    for (int k = 0; k < bilder; k++) {
      if (p + 4 > g) { leeren(); return false; }
      ab[k] = p;
      dauer[k] = max((uint16_t)20, u16(p));
      int fl = u16(p + 2);
      p += 4;
      int x0 = W, y0 = H, x1 = -1, y1 = -1;
      for (int i = 0; i < fl; i++) {
        if (p + 8 > g) { leeren(); return false; }
        int x = u16(p), y = u16(p + 2), b = u16(p + 4), hh = u16(p + 6);
        p += 8;
        if (!b || !hh || x + b > W || y + hh > H || p + (size_t)b * hh * 2 > g) { leeren(); return false; }
        p += (size_t)b * hh * 2;
        x0 = min(x0, x); y0 = min(y0, y); x1 = max(x1, x + b - 1); y1 = max(y1, y + hh - 1);
      }
      fx0[k] = x0; fy0[k] = y0; fx1[k] = x1; fy1[k] = y1;
      gesamt += dauer[k];
    }
    n = bilder;
    bytes = g;
    return true;
  }

  void leeren() {
    free(daten);
    daten = nullptr;
    n = 0;
    gesamt = 0;
    bytes = 0;
  }

  int    anzahl() const { return n; }
  size_t groesse() const { return bytes; }

  // Welches Bild zur Zeit t dran ist (der Film laeuft im Kreis)
  int bildBei(uint32_t t) const {
    if (!n) return -1;
    uint32_t r = t % gesamt;
    for (int k = 0; k < n; k++) {
      if (r < dauer[k]) return k;
      r -= dauer[k];
    }
    return n - 1;
  }

  // Rechteck aller Flicken von Bild k, false = Bild k aendert nichts
  bool feld(int k, int &x0, int &y0, int &x1, int &y1) const {
    if (k < 0 || k >= n || fx1[k] < 0) return false;
    x0 = fx0[k]; y0 = fy0[k]; x1 = fx1[k]; y1 = fy1[k];
    return true;
  }

  // fn(x, y, b, h) fuer jeden Flicken von Bild k
  template <typename Fn> void jedesFeld(int k, Fn fn) const {
    if (k < 0 || k >= n) return;
    size_t p = ab[k];
    int fl = u16(p + 2);
    p += 4;
    for (int i = 0; i < fl; i++) {
      int x = u16(p), y = u16(p + 2), b = u16(p + 4), hh = u16(p + 6);
      p += 8 + (size_t)b * hh * 2;
      fn(x, y, b, hh);
    }
  }

  // Flicken von Bild k ins Bild (W x H) kopieren
  void zeichne(int k, uint16_t *bild) const {
    if (k < 0 || k >= n) return;
    size_t p = ab[k];
    int fl = u16(p + 2);
    p += 4;
    for (int i = 0; i < fl; i++) {
      int x = u16(p), y = u16(p + 2), b = u16(p + 4), hh = u16(p + 6);
      p += 8;
      for (int j = 0; j < hh; j++) {
        memcpy(bild + (y + j) * W + x, daten + p, b * 2);
        p += b * 2;
      }
    }
  }

private:
  uint16_t u16(size_t p) const { return daten[p] | (daten[p + 1] << 8); }

  uint8_t *daten = nullptr;
  size_t   bytes = 0;
  int      W = 0, H = 0;
  int      n = 0;
  uint32_t gesamt = 0;
  uint32_t ab[FILM_MAX_BILDER];
  uint16_t dauer[FILM_MAX_BILDER];
  int16_t  fx0[FILM_MAX_BILDER], fy0[FILM_MAX_BILDER], fx1[FILM_MAX_BILDER], fy1[FILM_MAX_BILDER];
};
