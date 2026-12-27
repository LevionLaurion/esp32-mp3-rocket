// Weather icons from basic shapes, about 60 x 56 pixels around (cx, cy)

#pragma once
#include <math.h>
#include <stdint.h>

// colors RGB565
#define WI_SONNE     0xFE60
#define WI_MOND      0xEF5A
#define WI_WOLKE     0xC618
#define WI_WOLKE_DKL 0x6B4D
#define WI_REGEN     0x3D9F
#define WI_SCHNEE    0xFFFF
#define WI_BLITZ     0xFE60
#define WI_NEBEL     0x9CF3
#define WI_HG        0x0000

template <class G>
static void wiSonne(G &g, int16_t cx, int16_t cy, int16_t r, uint16_t col) {
  g.fillCircle(cx, cy, r, col);
  for (int i = 0; i < 8; i++) {
    float a  = i * (M_PI / 4);
    float ca = cosf(a), sa = sinf(a);
    float px = -sa, py = ca;                     // perpendicular to the ray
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
  // a second circle in the background color cuts out the crescent
  g.fillCircle(cx + r / 2, cy - r / 3, r - 2, WI_HG);
}

// Cloud, w = total width
template <class G>
static void wiWolke(G &g, int16_t cx, int16_t cy, int16_t w, uint16_t col) {
  int16_t h  = w / 3;
  int16_t y0 = cy + w / 6 - h;
  g.fillRoundRect(cx - w / 2, y0, w, h, h / 2, col);
  g.fillCircle(cx - w / 8,  y0 - w / 8 + 2, w * 3 / 10, col);
  g.fillCircle(cx + w / 4,  y0 + 1,         w / 5,      col);
  g.fillCircle(cx - w * 3 / 10, y0 + h / 4, w / 6,      col);
}

// Raindrops
template <class G>
static void wiTropfen(G &g, int16_t cx, int16_t y, uint16_t col) {
  for (int i = -1; i <= 1; i++) {
    int16_t x = cx + i * 13;
    g.drawLine(x + 2, y, x - 2, y + 9, col);
    g.drawLine(x + 3, y, x - 1, y + 9, col);
  }
}

// Snowflakes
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

// Lightning
template <class G>
static void wiBlitz(G &g, int16_t cx, int16_t y, uint16_t col) {
  g.fillTriangle(cx + 4, y,      cx - 7, y + 12, cx + 1, y + 12, col);
  g.fillTriangle(cx + 5, y + 8,  cx - 3, y + 8,  cx - 4, y + 22, col);
  g.fillTriangle(cx + 5, y + 8,  cx - 4, y + 22, cx + 1, y + 12, col);
}

// Fog
template <class G>
static void wiNebel(G &g, int16_t cx, int16_t cy) {
  wiWolke(g, cx, cy - 8, 44, WI_WOLKE);
  g.fillRect(cx - 24, cy + 10, 48, 2, WI_NEBEL);
  g.fillRect(cx - 16, cy + 16, 36, 2, WI_NEBEL);
  g.fillRect(cx - 22, cy + 22, 30, 2, WI_NEBEL);
}

// Cloud in front of sun or moon
template <class G>
static void wiTeils(G &g, int16_t cx, int16_t cy, bool tag) {
  if (tag) wiSonne(g, cx + 12, cy - 12, 10, WI_SONNE);
  else     wiMond (g, cx + 12, cy - 12, 10, WI_MOND);
  wiWolke(g, cx - 4, cy + 8, 44, WI_WOLKE);
}

// Icon for a WMO weather code (Open-Meteo), tag = is_day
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
    wiWolke(g, cx, cy, 52, WI_WOLKE);        // unknown code: cloudy
  }
}
