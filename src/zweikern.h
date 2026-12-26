// speakerrocket - ein Bild auf beiden Kernen malen (lava.h, feuer.h)
#pragma once
#include <Arduino.h>

// teil(true) malt auf Kern 0 die obere Haelfte, teil(false) hier die untere. Kehrt zurueck, wenn beide fertig sind
typedef void (*BildTeil)(bool oben);
static void beideKerne(BildTeil teil) {
  static TaskHandle_t helfer = nullptr;
  static SemaphoreHandle_t fertig = xSemaphoreCreateBinary();
  static volatile BildTeil was;
  if (!helfer) xTaskCreatePinnedToCore([](void *) {
    for (;;) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      was(true);
      xSemaphoreGive(fertig);
    }
  }, "bild", 4096, nullptr, 1, &helfer, 0);
  was = teil;
  if (helfer) xTaskNotifyGive(helfer); else teil(true);
  teil(false);
  if (helfer) xSemaphoreTake(fertig, portMAX_DELAY);
}
