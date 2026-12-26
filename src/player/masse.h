// Von tools/player/bilder.py geschrieben, nicht von Hand aendern
#pragma once
#define WELLE_X 52
#define WELLE_B 136
#define WELLE_Y 179
#define WELLE_H 18
#define CL_KAESTCHEN 13
#define CL_UNTEN 174
#define CL_SPULE 20
#define CL_SPULE_N 6
#define CL_SPULE_Y 27
static const int CL_SPULE_X[2] = { 103, 163 };
#define KI_GRAS 172
#define KI_LEER 0x0821
#define KI_N 7
// Lage, Breite, volle Hoehe, Hoehe in Ruhe, Stelle der Bilder (Mund zu, dann offen)
struct KiGiraffe { int x, b, h, ruhe, ab; };
static const KiGiraffe KI_GIRAFFE[KI_N] = {
  { 0, 50, 104, 58, 48000 },
  { 50, 42, 116, 49, 58400 },
  { 92, 36, 110, 42, 68144 },
  { 128, 32, 102, 37, 76064 },
  { 160, 28, 94, 33, 82592 },
  { 188, 26, 86, 31, 87856 },
  { 214, 26, 78, 31, 92328 },
};
