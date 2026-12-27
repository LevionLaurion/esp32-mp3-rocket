// Log: what the box does and what happened before a crash.
// Goes to the serial port and to a ring in RTC memory that survives a restart. On the
// next start the reason, and after a crash the last lines, go to /log.txt (LittleFS).
// Read it with GET /api/log. wegmarke("...") marks where loop() is.
#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <esp_system.h>
#include <esp_core_dump.h>
#include <esp_timer.h>

extern TaskHandle_t loopTaskHandle;

#define LOG_MAGIC   0x4C4F4732
#define LOG_RING    2048               // characters in RTC memory
#define LOG_DATEI   "/log.txt"
#define LOG_ALT     "/log1.txt"
#define LOG_MAX     32768              // then /log.txt becomes /log1.txt

RTC_NOINIT_ATTR static uint32_t logMagic;
RTC_NOINIT_ATTR static uint32_t logPos;        // characters since start, ring = logPos % LOG_RING
RTC_NOINIT_ATTR static uint32_t logLaufSek;    // seconds since start
RTC_NOINIT_ATTR static uint32_t logHeapMin;    // lowest free heap
RTC_NOINIT_ATTR static char     logStand[64];  // last action
RTC_NOINIT_ATTR static char     logRing[LOG_RING];
RTC_NOINIT_ATTR static char     logOrt[24];    // position of loop()
RTC_NOINIT_ATTR static uint32_t logOrtMs;      // since when (millis)
RTC_NOINIT_ATTR static uint32_t logPuls;       // timer clock, runs even if loop() hangs
RTC_NOINIT_ATTR static uint32_t logUsbSeit;    // loop() is stuck in USB output since, 0 = no

// Serial port: only what fits into the buffer, never wait for a PC
static void usbRaus(const uint8_t *b, size_t n) {
  if (n && Serial.availableForWrite() >= (int)n) Serial.write(b, n);
}
static void usbZeile(const char *z) {
  usbRaus((const uint8_t *)z, strlen(z));
  usbRaus((const uint8_t *)"\r\n", 2);
}

static inline void wegmarke(const char *ort) {
  strncpy(logOrt, ort, sizeof(logOrt) - 1);
  logOrt[sizeof(logOrt) - 1] = 0;
  logOrtMs = millis();
}

static bool        logFsOk = false;
static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;
static bool        logZeilenAnfang = true;
static const char *logGrundTxt = "";

class Logbuch : public Print {
public:
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *b, size_t n) override {
    bool imLoop = xTaskGetCurrentTaskHandle() == loopTaskHandle;
    if (imLoop) logUsbSeit = millis() | 1;
    usbRaus(b, n);
    if (imLoop) logUsbSeit = 0;
    char stempel[12];
    snprintf(stempel, sizeof(stempel), "%6lu ", (unsigned long)(millis() / 1000));
    portENTER_CRITICAL(&logMux);
    for (size_t i = 0; i < n; i++) {
      if (logZeilenAnfang && b[i] != '\n')
        for (const char *s = stempel; *s; s++) logRing[logPos++ % LOG_RING] = *s;
      logRing[logPos++ % LOG_RING] = (char)b[i];
      logZeilenAnfang = b[i] == '\n';
    }
    portEXIT_CRITICAL(&logMux);
    return n;
  }
};
static Logbuch logbuch;

// Ring to a file or string, from the first complete line
template <typename F> static void logRingLesen(F &&aus) {
  uint32_t ende = logPos, anf = ende > LOG_RING ? ende - LOG_RING : 0;
  if (anf) while (anf < ende && logRing[anf % LOG_RING] != '\n') anf++;
  char puf[128];
  size_t n = 0;
  for (uint32_t i = anf; i < ende; i++) {
    puf[n++] = logRing[i % LOG_RING];
    if (n == sizeof(puf)) { aus(puf, n); n = 0; }
  }
  if (n) aus(puf, n);
}

// One line into the log (file and ring)
static void logbuchDatei(const char *fmt, ...) {
  char z[160];
  va_list a;
  va_start(a, fmt);
  vsnprintf(z, sizeof(z), fmt, a);
  va_end(a);
  logbuch.println(z);
  if (!logFsOk) return;
  File f = LittleFS.open(LOG_DATEI, FILE_APPEND);
  if (f) { f.println(z); f.close(); }
}

static const char *logGrund(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "power on";
    case ESP_RST_EXT:       return "reset pin";
    case ESP_RST_SW:        return "restart";
    case ESP_RST_PANIC:     return "CRASH";
    case ESP_RST_INT_WDT:   return "HANG (interrupt watchdog)";
    case ESP_RST_TASK_WDT:  return "HANG (task watchdog)";
    case ESP_RST_WDT:       return "HANG (watchdog)";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    default:                return "unknown";
  }
}

static void logPulsTakt(void *) { logPuls = millis(); }

static void logbuchBegin() {
  esp_reset_reason_t r = esp_reset_reason();
  logGrundTxt = logGrund(r);
  bool schlimm = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT ||
                 r == ESP_RST_WDT || r == ESP_RST_BROWNOUT;
  bool alt = logMagic == LOG_MAGIC && r != ESP_RST_POWERON;

  logFsOk = LittleFS.begin(true);
  if (logFsOk && LittleFS.exists(LOG_DATEI)) {
    File f = LittleFS.open(LOG_DATEI);
    size_t g = f ? f.size() : 0;
    if (f) f.close();
    if (g > LOG_MAX) { LittleFS.remove(LOG_ALT); LittleFS.rename(LOG_DATEI, LOG_ALT); }
  }

  File f;
  if (logFsOk) f = LittleFS.open(LOG_DATEI, FILE_APPEND);
  auto zeile = [&](const char *z) { usbZeile(z); if (f) f.println(z); };
  char z[200];
  if (alt) {
    logStand[sizeof(logStand) - 1] = 0;
    snprintf(z, sizeof(z), "=== Start: %s, ran %lu s before, heap min %lu, last: %s",
             logGrundTxt, (unsigned long)logLaufSek, (unsigned long)logHeapMin, logStand);
  } else {
    snprintf(z, sizeof(z), "=== Start: %s", logGrundTxt);
  }
  zeile(z);

  if (alt && schlimm) {
    uint32_t steht = logPuls - logOrtMs;
    logOrt[sizeof(logOrt) - 1] = 0;
    snprintf(z, sizeof(z), "Marker: loop() last at \"%s\", there for %lu ms%s", logOrt,
             (unsigned long)steht, steht < 3000 ? " (still running, core 0 was busy)" : " (stuck)");
    zeile(z);
    if (logUsbSeit) {
      snprintf(z, sizeof(z), "Marker: inside USB output for %lu ms",
               (unsigned long)(logPuls - logUsbSeit));
      zeile(z);
    }
    zeile("--- last lines before:");
    logRingLesen([&](const char *p, size_t n) { usbRaus((const uint8_t *)p, n); if (f) f.write((const uint8_t *)p, n); });
    zeile("--- end of the last lines");
  }

  size_t adr = 0, gr = 0;
  if (esp_core_dump_image_get(&adr, &gr) == ESP_OK && gr) {
    static esp_core_dump_summary_t s;
    if (esp_core_dump_get_summary(&s) == ESP_OK) {
      s.exc_task[sizeof(s.exc_task) - 1] = 0;
      snprintf(z, sizeof(z), "Core dump: task %s, PC 0x%08lx, cause %lu, address 0x%08lx",
               s.exc_task, (unsigned long)s.exc_pc, (unsigned long)s.ex_info.exc_cause,
               (unsigned long)s.ex_info.exc_vaddr);
      zeile(z);
      int n = snprintf(z, sizeof(z), "Backtrace%s:", s.exc_bt_info.corrupted ? " (corrupted)" : "");
      for (uint32_t i = 0; i < s.exc_bt_info.depth && i < 16 && n < (int)sizeof(z) - 12; i++)
        n += snprintf(z + n, sizeof(z) - n, " 0x%08lx", (unsigned long)s.exc_bt_info.bt[i]);
      zeile(z);
    } else {
      zeile("Core dump present but not readable");
    }
    esp_core_dump_image_erase();
  }
  if (f) f.close();

  portENTER_CRITICAL(&logMux);
  logMagic = LOG_MAGIC;
  logPos = 0;
  logZeilenAnfang = true;
  portEXIT_CRITICAL(&logMux);
  logLaufSek = 0;
  logHeapMin = ESP.getMinFreeHeap();
  logStand[0] = 0;
  logUsbSeit = 0;
  wegmarke("setup");
  logPuls = millis();
  static esp_timer_handle_t pulsT = nullptr;
  if (!pulsT) {
    esp_timer_create_args_t a = {};
    a.callback = logPulsTakt;
    a.name = "logpuls";
    if (esp_timer_create(&a, &pulsT) == ESP_OK) esp_timer_start_periodic(pulsT, 100000);
  }
}

// Every second from loop()
static void logbuchTakt(const char *stand) {
  logLaufSek = millis() / 1000;
  logHeapMin = ESP.getMinFreeHeap();
  strncpy(logStand, stand, sizeof(logStand) - 1);
  logStand[sizeof(logStand) - 1] = 0;
}

static void logbuchLoeschen() {
  if (!logFsOk) return;
  LittleFS.remove(LOG_DATEI);
  LittleFS.remove(LOG_ALT);
}
