// Touch CST816T on I2C. touchUpdate() returns one gesture per touch, on release.

#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "pins.h"

#define TP_ADR 0x15

enum Geste : uint8_t { G_KEINE, G_TIPP, G_LINKS, G_RECHTS, G_HOCH, G_RUNTER };
struct TouchGeste { Geste art; int x, y; };       // x, y = where the finger landed

static bool             touchOk = false;
static volatile bool    tpIrq   = false;
static void IRAM_ATTR   tpIsr() { tpIrq = true; }

static bool tpLies(uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(TP_ADR);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)TP_ADR, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

static void touchBegin() {
  pinMode(PIN_TP_IRQ, INPUT_PULLUP);
  pinMode(PIN_TP_RST, OUTPUT);
  digitalWrite(PIN_TP_RST, LOW);
  delay(10);
  digitalWrite(PIN_TP_RST, HIGH);
  delay(60);
  Wire.begin(PIN_TP_SDA, PIN_TP_SCL, 100000);
  uint8_t id = 0;
  touchOk = tpLies(0xA7, &id, 1);
  if (!touchOk) { logbuch.println("Touch: no response"); return; }
  Wire.beginTransmission(TP_ADR);                 // no auto sleep
  Wire.write(0xFE);
  Wire.write(0x01);
  Wire.endTransmission();
  attachInterrupt(PIN_TP_IRQ, tpIsr, FALLING);
  logbuch.printf("Touch: chip %02X\n", id);
}

static bool tpUnten = false;                       // finger down, here (pinball, breakout, bike)
static int  tpX = 0, tpY = 0;

static TouchGeste touchUpdate() {
  static int      ax = 0, ay = 0;                  // first position
  static uint8_t  fehler = 0;
  static uint32_t t = 0;
  TouchGeste g = { G_KEINE, 0, 0 };
  if (!touchOk || !(tpIrq || tpUnten) || millis() - t < 12) return g;
  t = millis();
  tpIrq = false;

  uint8_t b[6];                                    // gesture, fingers, X, Y
  if (!tpLies(0x01, b, 6)) {
    if (++fehler > 10) { fehler = 0; tpUnten = false; }
    return g;
  }
  fehler = 0;
  if (b[1] & 0x0F) {
    tpX = ((b[2] & 0x0F) << 8) | b[3];
    tpY = ((b[4] & 0x0F) << 8) | b[5];
    if (!tpUnten) { tpUnten = true; ax = tpX; ay = tpY; }
    return g;
  }
  if (!tpUnten) return g;
  tpUnten = false;
  int dx = tpX - ax, dy = tpY - ay;
  g.x = ax;
  g.y = ay;
  if (abs(dx) < 36 && abs(dy) < 36) g.art = G_TIPP;
  else if (abs(dx) >= abs(dy))      g.art = dx < 0 ? G_LINKS : G_RECHTS;
  else                              g.art = dy < 0 ? G_HOCH : G_RUNTER;
  return g;
}
