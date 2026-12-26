// Bildleben: das Albumbild bewegt sich ein wenig, solange die Folge laeuft.
//
// Je Album kann /A0001/anim.txt sagen, was sich wo bewegt. Koordinaten
// gelten im Bild auf dem Display (0..175, links oben 0 0), Zeiten in ms,
// Farben als RRGGBB oder Name (rot, blau, gelb, orange, gruen, weiss, lila).
// Eine Zeile je Effekt, # leitet einen Kommentar ein:
//
//   licht  x y r farbe periode [versatz]  Rundumlicht: blitzt im Takt auf
//   blink  x y r farbe an aus [versatz]   Lampe, hart an und aus
//   rad    x y r periode                  Scheibe dreht sich (negativ = links)
//   glanz  periode                        heller Streifen huscht uebers Bild
//   aus                                   gar nichts bewegen
//
// versatz ist ein Bruchteil der Periode (0..1), damit zwei Lichter
// abwechselnd blitzen. Ohne anim.txt bekommt jedes Bild "glanz 9000".
#pragma once
#include <Arduino.h>
#include <math.h>

#define BL_MAX   12
#define BL_GLANZ_MS 1100               // so lange braucht der Streifen uebers Bild

struct BlEffekt {
  enum Art : uint8_t { LICHT, BLINK, RAD, GLANZ } art;
  int16_t  x, y, r;
  uint8_t  rot, gruen, blau;
  int32_t  a, b;                       // Periode / an, aus
  float    versatz;
};

class Bildleben {
public:
  static const int W = 240, H = 200;   // Groesse des Albumbilds

  // Text aus anim.txt; nullptr = Datei fehlt
  void laden(const char *txt) {
    n = 0;
    if (!txt) { BlEffekt e = {}; e.art = BlEffekt::GLANZ; e.a = 9000; fx[n++] = e; return; }
    const char *p = txt;
    while (*p && n < BL_MAX) {
      char zeile[96];
      size_t l = strcspn(p, "\r\n");
      size_t k = l < sizeof(zeile) - 1 ? l : sizeof(zeile) - 1;
      memcpy(zeile, p, k);
      zeile[k] = 0;
      p += l;
      while (*p == '\r' || *p == '\n') p++;
      char *h = strchr(zeile, '#');
      if (h) *h = 0;
      zeileLesen(zeile);
    }
  }

  int  anzahl() const { return n; }

  // Rechteck, das sich in diesem Bild aendern kann (fuer Kopie und Push)
  bool feld(uint32_t t, int &x0, int &y0, int &x1, int &y1) {
    x0 = W; y0 = H; x1 = y1 = -1;
    bool glanz = false;
    for (int i = 0; i < n; i++) {
      const BlEffekt &e = fx[i];
      if (e.art == BlEffekt::GLANZ) { if (t % e.a < BL_GLANZ_MS + 100) glanz = true; continue; }
      int rr = e.art == BlEffekt::RAD ? e.r : (e.r * 5) / 2;
      x0 = min(x0, e.x - rr); y0 = min(y0, e.y - rr);
      x1 = max(x1, e.x + rr); y1 = max(y1, e.y + rr);
    }
    if (glanz) { x0 = y0 = 0; x1 = W - 1; y1 = H - 1; }
    x0 = max(x0, 0); y0 = max(y0, 0); x1 = min(x1, W - 1); y1 = min(y1, H - 1);
    return x1 >= x0 && y1 >= y0;
  }

  // Effekte auf bild anwenden; bild enthaelt im Feld schon das Albumbild,
  // quelle ist das unveraenderte Albumbild (fuer drehende Scheiben).
  void zeichne(uint32_t t, const uint16_t *quelle, uint16_t *bild) {
    for (int i = 0; i < n; i++) if (fx[i].art == BlEffekt::RAD) rad(fx[i], t, quelle, bild);
    for (int i = 0; i < n; i++) {
      const BlEffekt &e = fx[i];
      if (e.art == BlEffekt::LICHT) {
        float ph = 2.0f * PI * ((float)(t % e.a) / e.a + e.versatz);
        float c = cosf(ph);
        float st = c > 0 ? c * c * c * c : 0;
        leuchte(e, 0.12f + 0.88f * st, bild);
      } else if (e.art == BlEffekt::BLINK) {
        int32_t per = e.a + e.b;
        int32_t tt = (int32_t)((t + (uint32_t)(e.versatz * per)) % per);
        leuchte(e, tt < e.a ? 1.0f : 0.08f, bild);
      } else if (e.art == BlEffekt::GLANZ) {
        uint32_t tt = t % e.a;
        if (tt < BL_GLANZ_MS) glanz((float)tt / BL_GLANZ_MS, bild);
      }
    }
  }

private:
  BlEffekt fx[BL_MAX];
  int n = 0;

  static bool farbe(const char *s, BlEffekt &e) {
    static const struct { const char *name; uint32_t rgb; } NAMEN[] = {
      { "rot", 0xFF2010 }, { "blau", 0x2050FF }, { "gelb", 0xFFD020 }, { "orange", 0xFF8010 },
      { "gruen", 0x30FF40 }, { "weiss", 0xFFFFFF }, { "lila", 0xC040FF } };
    uint32_t v = 0;
    bool ok = false;
    for (auto &f : NAMEN) if (!strcasecmp(s, f.name)) { v = f.rgb; ok = true; }
    if (!ok) { char *ende; v = strtoul(s, &ende, 16); ok = *ende == 0 && strlen(s) == 6; }
    e.rot = v >> 16; e.gruen = (v >> 8) & 255; e.blau = v & 255;
    return ok;
  }

  void zeileLesen(char *z) {
    char *w[8];
    int k = 0;
    for (char *t = strtok(z, " \t"); t && k < 8; t = strtok(nullptr, " \t")) w[k++] = t;
    if (!k) return;
    BlEffekt e = {};
    if (!strcasecmp(w[0], "licht") && k >= 6) {
      e.art = BlEffekt::LICHT;
      e.x = atoi(w[1]); e.y = atoi(w[2]); e.r = max(2, atoi(w[3]));
      if (!farbe(w[4], e)) return;
      e.a = max(100, atoi(w[5]));
      e.versatz = k > 6 ? atof(w[6]) : 0;
    } else if (!strcasecmp(w[0], "blink") && k >= 7) {
      e.art = BlEffekt::BLINK;
      e.x = atoi(w[1]); e.y = atoi(w[2]); e.r = max(2, atoi(w[3]));
      if (!farbe(w[4], e)) return;
      e.a = max(20, atoi(w[5])); e.b = max(20, atoi(w[6]));
      e.versatz = k > 7 ? atof(w[7]) : 0;
    } else if (!strcasecmp(w[0], "rad") && k >= 5) {
      e.art = BlEffekt::RAD;
      e.x = atoi(w[1]); e.y = atoi(w[2]); e.r = max(3, atoi(w[3]));
      e.a = atoi(w[4]);
      if (abs(e.a) < 200) return;
    } else if (!strcasecmp(w[0], "glanz") && k >= 2) {
      e.art = BlEffekt::GLANZ;
      e.a = max(BL_GLANZ_MS + 500, atoi(w[1]));
    } else {
      return;                            // "aus" und Unbekanntes: kein Effekt
    }
    fx[n++] = e;
  }

  static inline void zerlege(uint16_t c, int &r, int &g, int &b) {
    r = (c >> 8) & 0xF8; g = (c >> 3) & 0xFC; b = (c << 3) & 0xF8;
  }
  static inline uint16_t baue(int r, int g, int b) {
    r = min(r, 255); g = min(g, 255); b = min(b, 255);
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
  }

  // Leuchtfleck: im Kern r voll, nach aussen bis 2,5 r weich auslaufend
  void leuchte(const BlEffekt &e, float staerke, uint16_t *bild) {
    const int rr = (e.r * 5) / 2;
    for (int dy = -rr; dy <= rr; dy++) {
      int y = e.y + dy;
      if (y < 0 || y >= H) continue;
      for (int dx = -rr; dx <= rr; dx++) {
        int x = e.x + dx;
        if (x < 0 || x >= W) continue;
        float d = sqrtf((float)(dx * dx + dy * dy));
        if (d > rr) continue;
        float w = d <= e.r ? 1.0f : 1.0f - (d - e.r) / (rr - e.r);
        w = w * w * staerke;
        int r, g, b;
        uint16_t &p = bild[y * W + x];
        zerlege(p, r, g, b);
        p = baue(r + (int)(e.rot * w), g + (int)(e.gruen * w), b + (int)(e.blau * w));
      }
    }
  }

  // Scheibe um ihre Mitte drehen (aus der Quelle, also ohne Verschmieren)
  void rad(const BlEffekt &e, uint32_t t, const uint16_t *quelle, uint16_t *bild) {
    int32_t per = abs(e.a);
    float w = 2.0f * PI * (float)(t % per) / per * (e.a < 0 ? -1.0f : 1.0f);
    float c = cosf(w), s = sinf(w);
    for (int dy = -e.r; dy <= e.r; dy++) {
      int y = e.y + dy;
      if (y < 0 || y >= H) continue;
      for (int dx = -e.r; dx <= e.r; dx++) {
        int x = e.x + dx;
        if (x < 0 || x >= W || dx * dx + dy * dy > e.r * e.r) continue;
        int qx = e.x + (int)lroundf(c * dx + s * dy);
        int qy = e.y + (int)lroundf(-s * dx + c * dy);
        if (qx < 0 || qx >= W || qy < 0 || qy >= H) continue;
        bild[y * W + x] = quelle[qy * W + qx];
      }
    }
  }

  // Diagonaler heller Streifen von links oben nach rechts unten
  void glanz(float p, uint16_t *bild) {
    const float breite = 16.0f;
    float l = -2 * breite + p * (W + H + 4 * breite);
    for (int y = 0; y < H; y++) {
      int xa = max(0, (int)(l - breite) - y), xb = min(W - 1, (int)(l + breite) - y);
      for (int x = xa; x <= xb; x++) {
        float d = fabsf((float)(x + y) - l);
        if (d >= breite) continue;
        float w = 0.30f * (1.0f - d / breite);
        int r, g, b;
        uint16_t &q = bild[y * W + x];
        zerlege(q, r, g, b);
        q = baue(r + (int)(255 * w), g + (int)(255 * w), b + (int)(255 * w));
      }
    }
  }
};
