// speakerrocket - Wettersymbole fuer die Langweil-Anzeige
//
// Gezeichnet nur mit GFX-Grundformen (Kreis, Dreieck, Rechteck), keine
// Bitmaps: flache, kindgerechte Symbole nach dem Vorbild minimaler
// Wetter-Uhren auf kleinen TFTs. Alle Funktionen zeichnen um einen
// Mittelpunkt (cx, cy); ein Symbol belegt etwa 60 x 56 Punkte.
//
// Erwartet eine Klasse mit den Methoden fillCircle, fillTriangle,
// fillRect, fillRoundRect, drawLine - also Adafruit_GFX oder eine
// Attrappe davon (tools/icons_preview.cpp rendert damit am Rechner).

#pragma once
#include <math.h>
#include <stdint.h>

// Farben RGB565
#define WI_SONNE     0xFE60   // warmes Gelb
#define WI_MOND      0xEF5A   // helles Cremeweiss
#define WI_WOLKE     0xC618   // helles Grau
#define WI_WOLKE_DKL 0x6B4D   // dunkles Grau (Regen, Gewitter)
#define WI_REGEN     0x3D9F   // Blau
#define WI_SCHNEE    0xFFFF
#define WI_BLITZ     0xFE60
#define WI_NEBEL     0x9CF3
#define WI_HG        0x0000   // Hintergrund (schwarz)

template <class G>
static void wiSonne(G &g, int16_t cx, int16_t cy, int16_t r, uint16_t col) {
  g.fillCircle(cx, cy, r, col);
  // acht Strahlen als kleine Dreiecke, Spitze nach aussen
  for (int i = 0; i < 8; i++) {
    float a  = i * (M_PI / 4);
    float ca = cosf(a), sa = sinf(a);
    float px = -sa, py = ca;                     // senkrecht zum Strahl
    int16_t bx = cx + (int16_t)lroundf(ca * (r + 4));
    int16_t by = cy + (int16_t)lroundf(sa * (r + 4));
    int16_t tx = cx + (int16_t)lroundf(ca * (r + 11));
    int16_t ty = cy + (int16_t)lroundf(sa * (r + 11));
    int16_t hw = r >= 12 ? 3 : 2;
    g.fillTriangle(bx + (int16_t)lroundf(px * hw), by + (int16_t)lroundf(py * hw),
                   bx - (int16_t)lroundf(px * hw), by - (int16_t)lroundf(py * hw),
                   tx, ty, col);
  }
}

template <class G>
static void wiMond(G &g, int16_t cx, int16_t cy, int16_t r, uint16_t col) {
  g.fillCircle(cx, cy, r, col);
  // zweiter Kreis in Hintergrundfarbe schneidet die Sichel frei
  g.fillCircle(cx + r / 2, cy - r / 3, r - 2, WI_HG);
}

// Wolke: flacher Sockel mit abgerundeten Ecken und drei Kuppeln.
// w ist die Gesamtbreite, die Wolke liegt mit der Unterkante auf cy + w/6.
template <class G>
static void wiWolke(G &g, int16_t cx, int16_t cy, int16_t w, uint16_t col) {
  int16_t h  = w / 3;                          // Sockelhoehe
  int16_t y0 = cy + w / 6 - h;                 // Sockel-Oberkante
  g.fillRoundRect(cx - w / 2, y0, w, h, h / 2, col);
  g.fillCircle(cx - w / 8,  y0 - w / 8 + 2, w * 3 / 10, col);   // grosse Kuppel
  g.fillCircle(cx + w / 4,  y0 + 1,         w / 5,      col);   // rechts
  g.fillCircle(cx - w * 3 / 10, y0 + h / 4, w / 6,      col);   // links klein
}

// Regentropfen: drei schraege Striche unter der Wolke
template <class G>
static void wiTropfen(G &g, int16_t cx, int16_t y, uint16_t col) {
  for (int i = -1; i <= 1; i++) {
    int16_t x = cx + i * 13;
    g.drawLine(x + 2, y, x - 2, y + 9, col);
    g.drawLine(x + 3, y, x - 1, y + 9, col);
  }
}

// Schneeflocken: drei kleine Sterne unter der Wolke
template <class G>
static void wiFlocken(G &g, int16_t cx, int16_t y, uint16_t col) {
  for (int i = -1; i <= 1; i++) {
    int16_t x = cx + i * 14;
    int16_t yy = y + 4 + (i == 0 ? 3 : 0);
    g.drawLine(x - 4, yy, x + 4, yy, col);
    g.drawLine(x, yy - 4, x, yy + 4, col);
    g.drawLine(x - 3, yy - 3, x + 3, yy + 3, col);
    g.drawLine(x - 3, yy + 3, x + 3, yy - 3, col);
  }
}

// Blitz: zwei Dreiecke ergeben den Zickzack
template <class G>
static void wiBlitz(G &g, int16_t cx, int16_t y, uint16_t col) {
  g.fillTriangle(cx + 4, y,      cx - 7, y + 12, cx + 1, y + 12, col);
  g.fillTriangle(cx + 5, y + 8,  cx - 3, y + 8,  cx - 4, y + 22, col);
  g.fillTriangle(cx + 5, y + 8,  cx - 4, y + 22, cx + 1, y + 12, col);
}

// Nebel: Wolke oben, darunter drei Schwaden verschiedener Laenge
template <class G>
static void wiNebel(G &g, int16_t cx, int16_t cy) {
  wiWolke(g, cx, cy - 8, 44, WI_WOLKE);
  g.fillRect(cx - 24, cy + 10, 48, 2, WI_NEBEL);
  g.fillRect(cx - 16, cy + 16, 36, 2, WI_NEBEL);
  g.fillRect(cx - 22, cy + 22, 30, 2, WI_NEBEL);
}

// Wolke vor Sonne oder Mond (WMO 2: teils bewoelkt)
template <class G>
static void wiTeils(G &g, int16_t cx, int16_t cy, bool tag) {
  if (tag) wiSonne(g, cx + 12, cy - 12, 10, WI_SONNE);
  else     wiMond (g, cx + 12, cy - 12, 10, WI_MOND);
  wiWolke(g, cx - 4, cy + 8, 44, WI_WOLKE);
}

// Symbol nach WMO-Wettercode (Open-Meteo) waehlen. tag = is_day.
//   0,1      klar / ueberwiegend klar
//   2        teils bewoelkt
//   3        bedeckt
//   45,48    Nebel
//   51..67   Niesel, Regen (auch gefrierend)
//   71..77   Schnee, Schneegriesel
//   80..82   Regenschauer
//   85,86    Schneeschauer
//   95..99   Gewitter
template <class G>
static void wiSymbol(G &g, int16_t cx, int16_t cy, int code, bool tag) {
  if (code <= 1) {
    if (tag) wiSonne(g, cx, cy, 14, WI_SONNE);
    else     wiMond (g, cx, cy, 16, WI_MOND);
  } else if (code == 2) {
    wiTeils(g, cx, cy, tag);
  } else if (code == 3) {
    wiWolke(g, cx, cy, 52, WI_WOLKE);
  } else if (code == 45 || code == 48) {
    wiNebel(g, cx, cy);
  } else if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
    wiWolke(g, cx, cy - 8, 48, WI_WOLKE_DKL);
    wiTropfen(g, cx, cy + 10, WI_REGEN);
  } else if ((code >= 71 && code <= 77) || code == 85 || code == 86) {
    wiWolke(g, cx, cy - 8, 48, WI_WOLKE);
    wiFlocken(g, cx, cy + 8, WI_SCHNEE);
  } else if (code >= 95) {
    wiWolke(g, cx, cy - 10, 48, WI_WOLKE_DKL);
    wiBlitz(g, cx, cy + 4, WI_BLITZ);
  } else {
    wiWolke(g, cx, cy, 52, WI_WOLKE);        // unbekannter Code: bedeckt
  }
}
