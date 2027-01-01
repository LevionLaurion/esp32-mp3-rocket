// Draw one picture on both cores
//   beideKerne(teil): teil(true) = upper half on core 0, teil(false) = lower half here; returns when both are done
//   beideKerneVoraus(n, stueck, senden): core 0 already paints the next picture while this core still sends
//     the last one to the display; then both finish it together
#pragma once
#include <Arduino.h>

typedef void (*BildTeil)(bool oben);
typedef void (*BildStueck)(int k);

static TaskHandle_t      zkHelfer = nullptr;
static SemaphoreHandle_t zkFertig = nullptr;
static volatile BildTeil zkWas = nullptr;

static bool zkLos(BildTeil teil) {                     // teil(true) starts on core 0; false: there is no helper, nothing was started
  if (!zkFertig) zkFertig = xSemaphoreCreateBinary();
  if (zkFertig && !zkHelfer) xTaskCreatePinnedToCore([](void *) {
    for (;;) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      zkWas(true);
      xSemaphoreGive(zkFertig);
    }
  }, "bild", 4096, nullptr, 1, &zkHelfer, 0);
  if (!zkHelfer) return false;
  zkWas = teil;
  xTaskNotifyGive(zkHelfer);
  return true;
}
static void beideKerne(BildTeil teil) {
  const bool hilft = zkLos(teil);
  if (!hilft) teil(true);
  teil(false);
  if (hilft) xSemaphoreTake(zkFertig, portMAX_DELAY);
}

// The picture in pieces 0 .. n - 1 from the top to the bottom. Core 0 takes pieces from the top at once; this core
// first calls senden() and then takes pieces from the bottom until the two meet. The pieces are painted into the
// second buffer (Schirm::hinten), so the picture that is being sent stays whole
static portMUX_TYPE zkMux = portMUX_INITIALIZER_UNLOCKED;
static int          zkOben = 0, zkUnten = 0;
static BildStueck   zkStueck = nullptr;
static int zkNimm(bool oben) {                         // the next piece from the top or from the bottom, -1 = none is left
  int k = -1;
  portENTER_CRITICAL(&zkMux);
  if (zkOben < zkUnten) k = oben ? zkOben++ : --zkUnten;
  portEXIT_CRITICAL(&zkMux);
  return k;
}
static void beideKerneVoraus(int n, BildStueck stueck, void (*senden)()) {
  zkStueck = stueck; zkOben = 0; zkUnten = n;
  const bool hilft = zkLos([](bool) { for (int k; (k = zkNimm(true)) >= 0;) zkStueck(k); });
  senden();
  for (int k; (k = zkNimm(false)) >= 0;) zkStueck(k);
  if (hilft) xSemaphoreTake(zkFertig, portMAX_DELAY);
}
