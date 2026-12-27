// Draw one picture on both cores: teil(true) = upper half on core 0, teil(false) = lower half here
#pragma once
#include <Arduino.h>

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
