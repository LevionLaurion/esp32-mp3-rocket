// made by tools/sounds/games.py, do not edit
#pragma once
#include <stdint.h>
enum KlangArt : uint8_t { KL_FLIPPER, KL_SCHLAG, KL_KNOPF, KL_SCHLEUDER, KL_BANDE, KL_ZIEL, KL_REIHE, KL_SPUR, KL_LOCH, KL_AUSWURF, KL_ABSCHUSS, KL_WACKEL, KL_WARNUNG, KL_TILT, KL_VERLOREN, KL_RETTUNG, KL_EXTRA, KL_START, KL_FISCH, KL_BLAETTERN, KL_ENDE, KL_REKORD, KL_SCHLAEGER, KL_STEIN, KL_HART, KL_BOMBE, KL_FANG, KL_LASER, KL_LEVEL, KL_ZAHL };
struct KlangOrt { uint32_t ab, lang; };
static const KlangOrt KLANG_LISTE[KL_ZAHL] = {
  { 0, 2646 },
  { 2646, 3528 },
  { 6174, 8379 },
  { 14553, 5292 },
  { 19845, 2866 },
  { 22711, 7056 },
  { 29767, 20947 },
  { 50714, 9261 },
  { 59975, 15434 },
  { 75409, 7056 },
  { 82465, 15434 },
  { 97899, 6174 },
  { 104073, 13671 },
  { 117744, 33075 },
  { 150819, 22050 },
  { 172869, 15434 },
  { 188303, 26460 },
  { 214763, 25357 },
  { 240120, 11025 },
  { 251145, 4410 },
  { 255555, 33075 },
  { 288630, 44100 },
  { 332730, 2866 },
  { 335596, 5292 },
  { 340888, 6615 },
  { 347503, 20947 },
  { 368450, 12127 },
  { 380577, 5292 },
  { 385869, 35280 } };
