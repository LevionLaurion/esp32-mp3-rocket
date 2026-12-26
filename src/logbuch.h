// Logbuch: was die Box tut, und was vor einem Absturz geschah.
//
// Jede Ausgabe ueber logbuch.print... geht wie bisher an den COM-Port und
// zusaetzlich in einen Ring im RTC-Speicher. Der uebersteht Absturz,
// Waechter und esp_restart(), nur nicht das Ziehen des Steckers. Beim
// naechsten Start schreibt logbuchBegin() eine Zeile mit dem Grund des
// Neustarts in /log.txt im Flash (LittleFS, nicht die SD-Karte). War es
// ein Absturz oder Haenger, folgen die letzten Zeilen davor und, falls der
// Chip einen Speicherabzug geschrieben hat, Task, Adresse und Ruecksprung-
// kette. Die Adressen loest man am PC mit addr2line gegen firmware.elf auf.
//
// Abholen: GET /api/log (alte Datei, aktuelle Datei, Ring seit diesem Start).
//
// Wegmarken: loop() traegt ein, wo es gerade steht (wegmarke("...")), ein
// Zeitgeber haelt alle 100 ms die Uhr fest. Nach einem Haenger steht damit
// im Logbuch, ob loop() selbst stand und wo, oder ob Kern 0 dicht war (dann
// nennt der Speicherabzug den Task, der ihn belegt hat).
#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <esp_system.h>
#include <esp_core_dump.h>
#include <esp_timer.h>

extern TaskHandle_t loopTaskHandle;            // Arduino-Kern

#define LOG_MAGIC   0x4C4F4732
#define LOG_RING    2048               // Zeichen im RTC-Speicher
#define LOG_DATEI   "/log.txt"
#define LOG_ALT     "/log1.txt"
#define LOG_MAX     32768              // dann wird /log.txt zu /log1.txt

RTC_NOINIT_ATTR static uint32_t logMagic;
RTC_NOINIT_ATTR static uint32_t logPos;        // Zeichen seit Start, Ring = logPos % LOG_RING
RTC_NOINIT_ATTR static uint32_t logLaufSek;    // Sekunden seit Start, im Sekundentakt
RTC_NOINIT_ATTR static uint32_t logHeapMin;    // kleinster freier Heap
RTC_NOINIT_ATTR static char     logStand[64];  // was die Box zuletzt tat
RTC_NOINIT_ATTR static char     logRing[LOG_RING];
RTC_NOINIT_ATTR static char     logOrt[24];    // Wegmarke von loop()
RTC_NOINIT_ATTR static uint32_t logOrtMs;      // seit wann dort (millis)
RTC_NOINIT_ATTR static uint32_t logPuls;       // Uhr aus dem Zeitgeber, laeuft weiter, wenn loop() steht
RTC_NOINIT_ATTR static uint32_t logUsbSeit;    // loop() steckt in der USB-Ausgabe seit, 0 = nicht

// An den COM-Port nur, was sofort in den Sendepuffer passt. Steckt die Box
// am PC und liest dort niemand mit, laeuft der Puffer voll; dann geht die
// Zeile nur ins Logbuch, statt die Box anzuhalten (Haenger 20.12.2026).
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

// Ring in eine Datei oder einen String, ab der ersten vollstaendigen Zeile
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

// Eine Zeile fest ins Logbuch (Datei und Ring)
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
    case ESP_RST_POWERON:   return "Strom an";
    case ESP_RST_EXT:       return "Reset-Pin";
    case ESP_RST_SW:        return "Neustart";
    case ESP_RST_PANIC:     return "ABSTURZ";
    case ESP_RST_INT_WDT:   return "HAENGER (Interrupt-Waechter)";
    case ESP_RST_TASK_WDT:  return "HAENGER (Task-Waechter)";
    case ESP_RST_WDT:       return "HAENGER (Waechter)";
    case ESP_RST_DEEPSLEEP: return "Tiefschlaf";
    case ESP_RST_BROWNOUT:  return "SPANNUNG EINGEBROCHEN";
    default:                return "unbekannt";
  }
}

static void logPulsTakt(void *) { logPuls = millis(); }

static void logbuchBegin() {
  esp_reset_reason_t r = esp_reset_reason();
  logGrundTxt = logGrund(r);
  bool schlimm = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT ||
                 r == ESP_RST_WDT || r == ESP_RST_BROWNOUT;
  bool alt = logMagic == LOG_MAGIC && r != ESP_RST_POWERON;

  logFsOk = LittleFS.begin(true);          // beim ersten Mal wird formatiert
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
    snprintf(z, sizeof(z), "=== Start: %s, vorher %lu s gelaufen, Heap min %lu, zuletzt: %s",
             logGrundTxt, (unsigned long)logLaufSek, (unsigned long)logHeapMin, logStand);
  } else {
    snprintf(z, sizeof(z), "=== Start: %s", logGrundTxt);
  }
  zeile(z);

  if (alt && schlimm) {
    uint32_t steht = logPuls - logOrtMs;
    logOrt[sizeof(logOrt) - 1] = 0;
    snprintf(z, sizeof(z), "Wegmarke: loop() zuletzt bei \"%s\", dort seit %lu ms%s", logOrt,
             (unsigned long)steht, steht < 3000 ? " (lief also, Kern 0 war dicht)" : " (stand still)");
    zeile(z);
    if (logUsbSeit) {
      snprintf(z, sizeof(z), "Wegmarke: dabei in der USB-Ausgabe seit %lu ms",
               (unsigned long)(logPuls - logUsbSeit));
      zeile(z);
    }
    zeile("--- letzte Zeilen davor:");
    logRingLesen([&](const char *p, size_t n) { usbRaus((const uint8_t *)p, n); if (f) f.write((const uint8_t *)p, n); });
    zeile("--- Ende der letzten Zeilen");
  }

  size_t adr = 0, gr = 0;
  if (esp_core_dump_image_get(&adr, &gr) == ESP_OK && gr) {
    static esp_core_dump_summary_t s;
    if (esp_core_dump_get_summary(&s) == ESP_OK) {
      s.exc_task[sizeof(s.exc_task) - 1] = 0;
      snprintf(z, sizeof(z), "Speicherabzug: Task %s, PC 0x%08lx, Ursache %lu, Adresse 0x%08lx",
               s.exc_task, (unsigned long)s.exc_pc, (unsigned long)s.ex_info.exc_cause,
               (unsigned long)s.ex_info.exc_vaddr);
      zeile(z);
      int n = snprintf(z, sizeof(z), "Ruecksprung%s:", s.exc_bt_info.corrupted ? " (beschaedigt)" : "");
      for (uint32_t i = 0; i < s.exc_bt_info.depth && i < 16 && n < (int)sizeof(z) - 12; i++)
        n += snprintf(z + n, sizeof(z) - n, " 0x%08lx", (unsigned long)s.exc_bt_info.bt[i]);
      zeile(z);
    } else {
      zeile("Speicherabzug vorhanden, aber nicht lesbar");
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

// Sekundentakt aus loop(): Laufzeit, Speicher, was gerade los ist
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
