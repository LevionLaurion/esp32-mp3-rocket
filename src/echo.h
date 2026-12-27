// Ring echo: records the button presses and plays them back with the same timing.
// Every change of the pressed buttons is one step. After 1 s without a press it plays;
// a new press stops it. No Arduino code in here.
#pragma once
#include <stdint.h>

class Echo {
 public:
  enum Zustand : uint8_t { RUHE, ZUHOEREN, VOR, SPIELEN, NACH };
  // bits = pressed buttons (0 = pause), ton = hue of the metal button
  struct Schritt { uint8_t bits; uint16_t ton; uint32_t dauer; };

  static const int MAX = 96;
  static const uint32_t PAUSE = 1000;    // no press for this long = sequence complete
  static const uint32_t LANG = 5000;     // longest step
  static const uint32_t DUNKEL = 250;    // ring off before and after playing

  Zustand zustand = RUHE;
  Schritt folge[MAX];
  int anzahl = 0;
  int stelle = 0;

  // Call in every loop, bits debounced. true = display changes now.
  bool takt(uint32_t ms, uint8_t bits, uint16_t ton) {
    if (bits != letzte) {
      letzte = bits;
      if (zustand != ZUHOEREN) { zustand = ZUHOEREN; anzahl = stelle = 0; voll = false; }
      else if (!voll) folge[anzahl - 1].dauer = kurz(ms - seit);
      if (anzahl < MAX) folge[anzahl++] = {bits, ton, 0};
      else voll = true;
      seit = ms;
      return true;
    }
    uint32_t d = ms - seit;
    switch (zustand) {
      case RUHE: return false;
      case ZUHOEREN:
        if (bits || d < PAUSE) return false;
        while (anzahl && !folge[anzahl - 1].bits) anzahl--;
        zustand = anzahl ? VOR : RUHE;
        seit = ms;
        return true;
      case VOR:
        if (d < DUNKEL) return false;
        zustand = SPIELEN; stelle = 0; seit = ms;
        return true;
      case SPIELEN:
        if (d < folge[stelle].dauer) return false;
        seit += folge[stelle].dauer;
        if (++stelle >= anzahl) { zustand = NACH; stelle = 0; }
        return true;
      case NACH:
        if (d < DUNKEL) return false;
        zustand = RUHE;
        return true;
    }
    return false;
  }

  uint32_t laeuft(uint32_t ms) const { return ms - seit; }

 private:
  uint8_t letzte = 0;
  bool voll = false;
  uint32_t seit = 0;
  static uint32_t kurz(uint32_t d) { return d < LANG ? d : LANG; }
};
