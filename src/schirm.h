// speakerrocket - Bildschirm mit Zeichenpuffer
//
// Gezeichnet wird in einen Puffer im PSRAM, zeigen() schickt nur die
// Rechtecke zum Display, in denen sich seit dem letzten Mal etwas geaendert
// hat. So flackert nichts, und /api/bild kann den Bildschirm abliefern.
// Ein volles Bild dauert bei 20 MHz rund 60 ms. Es sind bis zu
// SCHIRM_FELDER getrennte Rechtecke: Blaulicht oben und Strasse unten
// gehen einzeln raus statt als ein grosses Rechteck ueber das ganze Bild,
// beim Autorennen Streifen, Baeume und Autos.

#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

#define LCD_B 240
#define LCD_H 280
#define SCHIRM_FELDER 32

class Schirm : public GFXcanvas16 {
 public:
  Schirm(SPIClass *spi, int8_t cs, int8_t dc, int8_t rst)
      : GFXcanvas16(LCD_B, LCD_H, false), lcd(spi, cs, dc, rst) {}

  // Erst in setup() aufrufen: vorher ist das PSRAM noch nicht angemeldet.
  bool begin(uint32_t hz, uint8_t drehung) {
    buffer = (uint16_t *)ps_malloc(LCD_B * LCD_H * 2);
    if (!buffer) return false;
    lcd.init(LCD_B, LCD_H);
    lcd.setSPISpeed(hz);
    lcd.setRotation(drehung);
    setTextWrap(false);
    fillScreen(0);
    return true;
  }

  int16_t kappe = 0;                   // Zeilen darueber bleiben, wie sie sind (Nebel im Autorennen)

  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (y < kappe) return;
    GFXcanvas16::drawPixel(x, y, c);
    merke(x, y, 1, 1);
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override {
    fillRect(x, y, w, 1, c);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override {
    fillRect(x, y, 1, h, c);
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    if (!beschneide(x, y, w, h)) return;
    for (int j = y; j < y + h; j++) {
      uint16_t *p = buffer + j * LCD_B + x;
      for (int i = 0; i < w; i++) p[i] = c;
    }
    merke(x, y, w, h);
  }
  void fillScreen(uint16_t c) override { fillRect(0, 0, LCD_B, LCD_H, c); }

  // eine fertige Bildzeile hineinkopieren, muss ganz auf dem Schirm liegen
  void zeile(int16_t x, int16_t y, const uint16_t *px, int16_t w) {
    memcpy(buffer + y * LCD_B + x, px, w * 2);
    merke(x, y, w, 1);
  }

  // dasselbe ohne Merken, auch vom anderen Kern aus: danach einmal ganzNeu()
  void zeileRoh(int16_t y, const uint16_t *px) { memcpy(buffer + y * LCD_B, px, LCD_B * 2); }
  void ganzNeu() { merke(0, 0, LCD_B, LCD_H); }

  // Lupe: die Zeilen y0 bis y1 zeigen den Puffer f-mal vergroessert um die Stelle
  // (mx, my). Der Puffer selbst bleibt, wie er ist, gezeichnet wird wie immer.
  // Jeder Aufruf schickt den ganzen Streifen einmal (204 Zeilen: 20 ms bei 40 MHz).
  void lupe(float f, int mx, int my, int y0, int y1) {
    int b = min((int)(LCD_B / f) + 1, LCD_B), h = min((int)((y1 - y0 + 1) / f) + 1, y1 - y0 + 1);
    lupeInv = (uint32_t)(65536 / f);
    lupeY0 = y0;
    lupeY1 = y1;
    lupeX = constrain(mx - b / 2, 0, LCD_B - b);
    lupeY = constrain(my - h / 2, y0, y1 + 1 - h);
    lupeDa = lupeNeu = true;
  }
  void lupeAus() {
    if (!lupeDa) return;
    lupeDa = false;
    merke(0, lupeY0, LCD_B, lupeY1 - lupeY0 + 1);
  }
  bool lupeAn() const { return lupeDa; }

  void zeigen() {
    if (!nFeld && !(lupeDa && lupeNeu)) return;
    lcd.startWrite();
    for (int i = 0; i < nFeld; i++) {
      const Feld &f = feld[i];
      if (!lupeDa) { schicke(f.x0, f.x1, f.y0, f.y1); continue; }
      schicke(f.x0, f.x1, f.y0, min((int)f.y1, lupeY0 - 1));       // neben der Lupe wie immer
      schicke(f.x0, f.x1, max((int)f.y0, lupeY1 + 1), f.y1);
    }
    if (lupeDa) {
      int alt = -1;
      lcd.setAddrWindow(0, lupeY0, LCD_B, lupeY1 - lupeY0 + 1);
      for (int y = lupeY0; y <= lupeY1; y++) {
        int q = lupeY + (int)((y - lupeY0) * lupeInv >> 16);
        if (q != alt) {
          const uint16_t *p = buffer + q * LCD_B + lupeX;
          for (uint32_t x = 0, s = 0; x < LCD_B; x++, s += lupeInv) lupeZeile[x] = p[s >> 16];
          alt = q;
        }
        lcd.writePixels(lupeZeile, LCD_B);
      }
      lupeNeu = false;
    }
    lcd.endWrite();
    nFeld = 0;
  }

  void enableSleep(bool an) { lcd.enableSleep(an); }

 private:
  Adafruit_ST7789 lcd;
  struct Feld { int16_t x0, y0, x1, y1; };
  Feld feld[SCHIRM_FELDER];            // noch nicht gezeigte Bereiche
  int  nFeld = 0, zuletzt = 0;
  bool lupeDa = false, lupeNeu = false;
  int  lupeX = 0, lupeY = 0, lupeY0 = 0, lupeY1 = 0;
  uint32_t lupeInv = 65536;
  uint16_t lupeZeile[LCD_B];

  void schicke(int x0, int x1, int y0, int y1) {
    if (y1 < y0) return;
    lcd.setAddrWindow(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    for (int y = y0; y <= y1; y++) lcd.writePixels(buffer + y * LCD_B + x0, x1 - x0 + 1);
  }

  bool beschneide(int16_t &x, int16_t &y, int16_t &w, int16_t &h) {
    if (x < 0) { w += x; x = 0; }
    if (y < kappe) { h -= kappe - y; y = kappe; }
    if (x + w > LCD_B) w = LCD_B - x;
    if (y + h > LCD_H) h = LCD_H - y;
    return w > 0 && h > 0;
  }
  static int32_t flaeche(const Feld &a) { return (int32_t)(a.x1 - a.x0 + 1) * (a.y1 - a.y0 + 1); }
  static Feld vereint(const Feld &a, const Feld &b) {
    return { min(a.x0, b.x0), min(a.y0, b.y0), max(a.x1, b.x1), max(a.y1, b.y1) };
  }
  // zusammenlegen, wenn das gemeinsame Rechteck kaum mehr schiebt als beide einzeln
  static bool lohnt(const Feld &a, const Feld &b) {
    return flaeche(vereint(a, b)) <= flaeche(a) + flaeche(b) + 256;
  }
  void verschmelze(int i) {
    for (bool wieder = true; wieder;) {
      wieder = false;
      for (int j = 0; j < nFeld; j++) {
        if (j == i || !lohnt(feld[i], feld[j])) continue;
        feld[i] = vereint(feld[i], feld[j]);
        feld[j] = feld[--nFeld];
        if (i == nFeld) i = j;             // das letzte Feld ist nach j gerutscht
        wieder = true;
        break;
      }
    }
    zuletzt = i;
  }
  void merke(int16_t x, int16_t y, int16_t w, int16_t h) {
    if (!beschneide(x, y, w, h)) return;
    const Feld f = { x, y, (int16_t)(x + w - 1), (int16_t)(y + h - 1) };
    if (zuletzt < nFeld) {                 // meist trifft es dasselbe Feld wie eben
      const Feld &z = feld[zuletzt];
      if (f.x0 >= z.x0 && f.x1 <= z.x1 && f.y0 >= z.y0 && f.y1 <= z.y1) return;
    }
    for (int i = 0; i < nFeld; i++)
      if (lohnt(feld[i], f)) { feld[i] = vereint(feld[i], f); verschmelze(i); return; }
    if (nFeld < SCHIRM_FELDER) { feld[nFeld] = f; zuletzt = nFeld++; return; }
    int best = 0;                          // voll: dorthin, wo es am wenigsten zusaetzlich kostet
    int32_t bz = INT32_MAX;
    for (int i = 0; i < nFeld; i++) {
      int32_t z = flaeche(vereint(feld[i], f)) - flaeche(feld[i]);
      if (z < bz) { bz = z; best = i; }
    }
    feld[best] = vereint(feld[best], f);
    verschmelze(best);
  }
};
