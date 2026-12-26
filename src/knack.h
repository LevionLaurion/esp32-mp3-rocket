// speakerrocket - Knackser im laufenden Ton finden, damit Flammen, Funken und Ring dazu zucken
//
// hoere() bekommt den Ton im Audio-Task, bevor er in den Puffer des Verstaerkers geht. Ein
// Knackser ist ein kurzer Ausschlag in den Hoehen, deutlich ueber dem Mittel der letzten
// Sekunden. Das klappt mit jeder Aufnahme und jeder Lautstaerke. Gemerkt wird, wann er
// wirklich zu hoeren ist. Licht und Bild holen ihn sich getrennt ab, jeder mit eigenem Leser.
// Pruefen am PC: tools/feuer/pruefen.py

#pragma once
#include <stdint.h>

class Knack {
 public:
  static const int PUFFER = 16 * 512 - 256;             // Abtastwerte im DMA der Tonbibliothek, fast voll
  struct Leser { uint32_t bis = 0; };

  void hoere(const int16_t *s, int n, int kanaele, uint32_t hz, uint32_t ms) {
    if (!hz) return;
    const int teil = hz / 200;                          // 5 ms
    for (int i = 0; i < n; i++) {
      const int v = s[i * kanaele];
      int d = v - vor;
      vor = v;
      if (d < 0) d = -d;
      if (d > spitze) spitze = d;
      if (++zahl < teil) continue;
      werte(ms + (uint32_t)((uint64_t)(PUFFER + i) * 1000 / hz));
      zahl = spitze = 0;
    }
  }

  void neu() { mittel = 0; ruhe = 200; }                // neue Datei: erst einhoeren

  // Staerke 0..1 des kraeftigsten Knacksers, der seit dem letzten Mal zu hoeren war
  float hole(Leser &l, uint32_t ms) const {
    const uint32_t ende = __atomic_load_n(&geschrieben, __ATOMIC_ACQUIRE);
    if (ende - l.bis > N / 2) l.bis = ende - N / 2;
    float k = 0;
    while (l.bis != ende) {
      const Eintrag &e = liste[l.bis % N];
      const int32_t alt = (int32_t)(ms - e.wann);
      if (alt < 0 && alt > -1000) break;                // noch im Puffer
      l.bis++;
      if (alt >= 0 && alt < 200 && e.kraft > k) k = e.kraft;
    }
    return k;
  }

 private:
  static const uint32_t N = 64;
  struct Eintrag { uint32_t wann; float kraft; } liste[N] = {};
  uint32_t geschrieben = 0;
  int   vor = 0, spitze = 0, zahl = 0, ruhe = 200;
  float mittel = 0;

  void werte(uint32_t wann) {
    const float p = (float)spitze, r = p / (mittel + 1.5f);
    if (ruhe > 0) { ruhe--; mittel += (p - mittel) * 0.03f; return; }
    mittel += ((p < 3 * mittel + 3 ? p : 3 * mittel + 3) - mittel) * 0.004f;   // Knackser zaehlen kaum mit
    if (r < 3.5f) { sperre = sperre > 0 ? sperre - 1 : 0; return; }
    if (sperre > 0) { sperre--; return; }
    sperre = 8;                                         // 40 ms, der Nachklang ist kein neuer
    float k = (r - 3.5f) / 14.0f;
    liste[geschrieben % N] = { wann, 0.25f + 0.75f * (k > 1 ? 1 : k) };
    __atomic_store_n(&geschrieben, geschrieben + 1, __ATOMIC_RELEASE);
  }
  int sperre = 0;
};
