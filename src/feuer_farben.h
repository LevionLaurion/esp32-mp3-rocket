// speakerrocket - Farben des Lagerfeuers (feuer.h, tools/feuer): Rand, Mitte, hell, Kern
#pragma once
#include "feuerbild.h"
static const FeuerFarbe FEUER_FARBEN[] = {
  { { 120, 14, 0 },  { 238, 78, 4 },   { 255, 176, 40 },  { 255, 244, 176 } },    // wie echt
  { { 4, 20, 120 },  { 14, 90, 240 },  { 70, 190, 255 },  { 226, 250, 255 } },    // blau
  { { 2, 70, 14 },   { 20, 180, 40 },  { 150, 240, 70 },  { 240, 255, 200 } },    // gruen
  { { 70, 4, 100 },  { 180, 28, 200 }, { 255, 110, 210 }, { 255, 232, 250 } },    // violett
};
static const int FEUER_FARBEN_N = sizeof(FEUER_FARBEN) / sizeof(FEUER_FARBEN[0]);
