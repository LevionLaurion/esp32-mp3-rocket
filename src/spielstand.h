// Records and playing times in NVS ("spielb"), takes over older versions
// Order: 0 racing, 1 memory, 2 castle, 3 blocks, 4 pinball, 5 breakout, 6 bike, 7 BMX, 8 cockpit, 9 monster truck (with record, for the last two the best time in tenths of a second), then lava lamp and campfire (times only)
#pragma once
#include <stdint.h>

#define SPIELE     10                      // with record
#define BUCH_N     12                      // plus lava lamp and campfire
#define SPIELB_VER 6
struct SpielBuch  { uint8_t ver; uint32_t datum; uint32_t sek[BUCH_N]; uint32_t gesamt[BUCH_N]; uint32_t wann[SPIELE]; uint32_t rekord[SPIELE]; };
struct SpielBuch1 { uint8_t ver; uint32_t datum; uint32_t sek[6]; uint32_t gesamt[6]; uint32_t wann[4]; uint16_t rekord[4]; };   // until 2026-12-27
struct SpielBuch3 { uint8_t ver; uint32_t datum; uint32_t sek[9]; uint32_t gesamt[9]; uint32_t wann[7]; uint32_t rekord[7]; };   // until 2026-12-30
struct SpielBuch4 { uint8_t ver; uint32_t datum; uint32_t sek[10]; uint32_t gesamt[10]; uint32_t wann[8]; uint32_t rekord[8]; };   // until 2027-01-01
struct SpielBuch5 { uint8_t ver; uint32_t datum; uint32_t sek[11]; uint32_t gesamt[11]; uint32_t wann[9]; uint32_t rekord[9]; };   // nine games, until 2027-01-01
struct SpielBuch2 { uint8_t ver; uint32_t datum; uint32_t sek[8]; uint32_t gesamt[8]; uint32_t wann[6]; uint32_t rekord[6]; };   // until 2026-12-28

template <class A> static void spielBuchHeben(SpielBuch &b, const void *p, int spiele) {   // games first, lava and campfire last
  A a;
  memcpy(&a, p, sizeof(a));
  memset(&b, 0, sizeof(b));
  b.ver = SPIELB_VER;
  b.datum = a.datum;
  for (int i = 0; i < spiele + 2; i++) { const int z = i < spiele ? i : i - spiele + SPIELE; b.sek[z] = a.sek[i]; b.gesamt[z] = a.gesamt[i]; }
  for (int i = 0; i < spiele; i++) { b.wann[i] = a.wann[i]; b.rekord[i] = a.rekord[i]; }
}

// p = n bytes from NVS. false: unusable, b unchanged
static bool spielBuchLesen(SpielBuch &b, const void *p, size_t n) {
  if (n == sizeof(SpielBuch) && *(const uint8_t *)p == SPIELB_VER) { memcpy(&b, p, n); return true; }
  if (n == sizeof(SpielBuch5) && *(const uint8_t *)p == 5) { spielBuchHeben<SpielBuch5>(b, p, 9); return true; }
  if (n == sizeof(SpielBuch4) && *(const uint8_t *)p == 4) { spielBuchHeben<SpielBuch4>(b, p, 8); return true; }
  if (n == sizeof(SpielBuch3) && *(const uint8_t *)p == 3) { spielBuchHeben<SpielBuch3>(b, p, 7); return true; }
  if (n == sizeof(SpielBuch2) && *(const uint8_t *)p == 2) { spielBuchHeben<SpielBuch2>(b, p, 6); return true; }
  if (n == sizeof(SpielBuch1) && *(const uint8_t *)p == 1) { spielBuchHeben<SpielBuch1>(b, p, 4); return true; }
  return false;
}
