// Ring-Echo: nimmt auf, was an den Tastern passiert, und spielt es als Spiegel zurueck,
// mit denselben Druckdauern und Pausen.
// Ohne Arduino und ohne Pins, damit die Firmware der Box es uebernehmen kann.
//
// Jede Aenderung der gedrueckten Taster ist ein Schritt mit seiner Dauer. Haelt man Rot
// und tippt Gruen dazu, sind das 3 Schritte: Rot, Rot + Gruen, Rot. Ist 1 s lang nichts
// gedrueckt, ist die Folge zu Ende und wird abgespielt, danach wieder RUHE. Ein neuer
// Druck waehrend des Abspielens bricht ab und beginnt eine neue Folge.
#pragma once
#include <stdint.h>

class Echo {
 public:
  enum Zustand : uint8_t { RUHE, ZUHOEREN, VOR, SPIELEN, NACH };
  // bits = gedrueckte Taster (0 = Pause), ton = Farbton des Metalltasters am Anfang
  struct Schritt { uint8_t bits; uint16_t ton; uint32_t dauer; };

  static const int MAX = 96;             // Drucke und Pausen zusammen
  static const uint32_t PAUSE = 1000;    // so lange nichts gedrueckt = Folge zu Ende
  static const uint32_t LANG = 5000;     // laenger wird ein Schritt nicht gespiegelt
  static const uint32_t DUNKEL = 250;    // Ring aus vor und nach dem Abspielen

  Zustand zustand = RUHE;
  Schritt folge[MAX];
  int anzahl = 0;  // Schritte der Folge
  int stelle = 0;  // wird gerade gespielt

  // Bei jedem Durchlauf aufrufen. bits entprellt. true = Anzeige aendert sich jetzt.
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
        while (anzahl && !folge[anzahl - 1].bits) anzahl--;  // Pause am Ende weg
        zustand = anzahl ? VOR : RUHE;
        seit = ms;
        return true;
      case VOR:
        if (d < DUNKEL) return false;
        zustand = SPIELEN; stelle = 0; seit = ms;
        return true;
      case SPIELEN:
        if (d < folge[stelle].dauer) return false;
        seit += folge[stelle].dauer;  // nicht ms, sonst laeuft der Takt weg
        if (++stelle >= anzahl) { zustand = NACH; stelle = 0; }
        return true;
      case NACH:
        if (d < DUNKEL) return false;
        zustand = RUHE;
        return true;
    }
    return false;
  }

  // so lange laeuft der aktuelle Schritt schon
  uint32_t laeuft(uint32_t ms) const { return ms - seit; }

 private:
  uint8_t letzte = 0;
  bool voll = false;
  uint32_t seit = 0;
  static uint32_t kurz(uint32_t d) { return d < LANG ? d : LANG; }
};
