// speakerrocket - Merkspiel: der Ring zeigt eine Farbfolge, das Kind drueckt
// sie nach. Stimmt sie, kommt eine Farbe dazu.
//
// Ohne Arduino und ohne Pins, wie echo.h. Farben sind die Bits der Taster:
// 1 = gruen (Flosse 90), 2 = weiss (210), 4 = rot (330).

#pragma once
#include <stdint.h>

class Merkspiel {
 public:
  enum Phase : uint8_t { AUS, VOR, ZEIGEN, EINGABE, RICHTIG, FALSCH };
  static const int      MAX    = 60;
  static const uint32_t WARTEN = 8000;   // so lange darf man ueberlegen

  Phase   phase     = AUS;
  int     runde     = 0;                 // so lang ist die Folge gerade
  int     geschafft = 0;                 // laengste richtige Folge in diesem Spiel
  uint8_t licht     = 0;                 // diese Farbe ist jetzt zu zeigen, 0 = dunkel

  void start(uint32_t ms, uint32_t zufall) {
    runde = geschafft = 0;
    letzte = 0;
    weiter(ms, zufall);
  }
  void stopp() { phase = AUS; licht = 0; }

  // Bei jedem Durchlauf aufrufen, bits entprellt, zufall irgendeine Zahl.
  void takt(uint32_t ms, uint8_t bits, uint32_t zufall) {
    // Gezaehlt wird nur ein einzelner Taster, aus dem Loslassen heraus.
    uint8_t neu = (!letzte && (bits == 1 || bits == 2 || bits == 4)) ? bits : 0;
    letzte = bits;
    uint32_t d = ms - seit;
    switch (phase) {
      case AUS: return;
      case VOR:
        if (d < 800) return;
        phase = ZEIGEN; stelle = 0; licht = folge[0]; seit = ms;
        return;
      case ZEIGEN:
        if (licht) {
          if (d >= dauer()) { licht = 0; seit = ms; }
          return;
        }
        if (d < dauer() / 2) return;
        seit = ms;
        if (++stelle >= runde) { phase = EINGABE; stelle = 0; }
        else licht = folge[stelle];
        return;
      case EINGABE:
        licht = bits;
        if (stelle >= runde) {           // alles richtig, erst loslassen
          if (bits) return;
          geschafft = runde;
          phase = RICHTIG; seit = ms;
        } else if (neu) {
          seit = ms;
          if (neu == folge[stelle]) stelle++;
          else phase = FALSCH;
        } else if (!bits && d >= WARTEN) {
          phase = FALSCH; seit = ms;
        }
        return;
      case RICHTIG:
        licht = 0;
        if (d < 800) return;
        if (runde < MAX) weiter(ms, zufall);
        else stopp();
        return;
      case FALSCH:                       // die richtige Farbe blinkt dreimal
        if (d >= 1800) { stopp(); return; }
        licht = (d / 300) % 2 ? 0 : folge[stelle];
        return;
    }
  }

 private:
  uint8_t  folge[MAX];
  int      stelle = 0;
  uint8_t  letzte = 0;
  uint32_t seit   = 0;

  // je laenger die Folge, desto flotter
  uint32_t dauer() const { return runde < 15 ? 600 - 24 * runde : 240; }
  void weiter(uint32_t ms, uint32_t zufall) {
    folge[runde++] = 1 << (zufall % 3);
    phase = VOR; licht = 0; seit = ms;
  }
};
