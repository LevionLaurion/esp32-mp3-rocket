// Game sounds from PSRAM, up to 8 at once, and a gap counter for all audio
// All sounds are in /system/spiele_klang.wav (tools/sounds/games.py). Call klang() from loop() only,
// the audio task mixes and writes (tonWeiter). The driver reports every buffer played (TX_DONE)
// and every one missing (TX_Q_OVF).

#pragma once
#include "klang_liste.h"

#define KLANG_DATEI     "/system/spiele_klang.wav"
#define KLANG_HZ        22050
#define KLANG_VORRAT    4              // buffers ahead = delay of a sound (12 ms each)
#define TON_PUFFER      32             // buffers in the driver
#define TON_PUFFER_LANG 256            // pairs per buffer
#define KLANG_STIMMEN   8

struct KlangAuftrag { uint8_t art, laut; uint16_t hoehe; };
struct KlangStimme  { uint32_t pos, ende; uint16_t schritt; uint8_t laut; };      // pos in 1/256 sample from start
static int16_t        *klangDaten = nullptr;
static uint32_t        klangGeladen = 0;                      // samples
static KlangAuftrag    klangPost[16];
static volatile uint8_t klangRein = 0, klangRaus = 0;
static KlangStimme     klangStimme[KLANG_STIMMEN];
static const int16_t  *klangStart[KLANG_STIMMEN];
static volatile bool   klangAn = false;                      // one of the games is open
static volatile uint32_t tonLuecken = 0;                      // buffers without sound since power-on

static void klang(uint8_t art, uint8_t laut = 255, uint16_t hoehe = 256) {
  const uint8_t n = (klangRein + 1) & 15;
  if (n == klangRaus) return;
  klangPost[klangRein] = { art, laut, hoehe };
  klangRein = n;
}

// b: n pairs left, right; vol 0..12
static void klangMischen(int16_t *b, int n, int vol) {
  while (klangRaus != klangRein) {
    const KlangAuftrag a = klangPost[klangRaus];
    klangRaus = (klangRaus + 1) & 15;
    if (a.art >= KL_ZAHL || klangGeladen < KLANG_LISTE[a.art].ab + KLANG_LISTE[a.art].lang) continue;
    int s = 0;                                                // free voice, else the one played furthest
    for (int i = 0; i < KLANG_STIMMEN; i++) {
      if (!klangStart[i]) { s = i; break; }
      if (klangStimme[i].ende - klangStimme[i].pos < klangStimme[s].ende - klangStimme[s].pos) s = i;
    }
    klangStart[s] = klangDaten + KLANG_LISTE[a.art].ab;
    klangStimme[s] = { 0, KLANG_LISTE[a.art].lang * 256 - 256, a.hoehe, a.laut };
  }
  const int32_t laut = 256 * vol * vol / 144;                 // same curve as the library
  for (int i = 0; i < n; i++) {
    int32_t w = 0;
    for (int s = 0; s < KLANG_STIMMEN; s++) {
      if (!klangStart[s]) continue;
      KlangStimme &k = klangStimme[s];
      const int16_t *q = klangStart[s] + (k.pos >> 8);
      const int32_t v = q[0] + ((q[1] - q[0]) * (int32_t)(k.pos & 255) >> 8);
      w += (v * k.laut >> 8) * laut >> 8;
      k.pos += k.schritt;
      if (k.pos >= k.ende) klangStart[s] = nullptr;
    }
    if (w > 32767) w = 32767; else if (w < -32768) w = -32768;
    b[2 * i] = b[2 * i + 1] = w;
  }
}

#include <driver/i2s.h>
static QueueHandle_t   tonMeldung = nullptr;
static bool            klangLaeuft = false, klangErst = false;      // the audio task writes the sounds
static int             klangOffen = 0, klangRuhe = 0;
static volatile uint32_t tonAb = 0;                           // gaps count from here on, before that the file is still loading

// replace the library's driver with one that reports, once before setPinout()
static bool tonTreiber() {
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  c.sample_rate = 44100;
  c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  c.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  c.dma_buf_count = TON_PUFFER;
  c.dma_buf_len = TON_PUFFER_LANG;
  c.use_apll = false;
  c.tx_desc_auto_clear = true;
  c.fixed_mclk = 1;
  c.mclk_multiple = I2S_MCLK_MULTIPLE_128;
  i2s_driver_uninstall(I2S_NUM_0);
  if (i2s_driver_install(I2S_NUM_0, &c, 64, &tonMeldung) == ESP_OK) return i2s_zero_dma_buffer(I2S_NUM_0) == ESP_OK;
  tonMeldung = nullptr;
  return i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) == ESP_OK;
}
static void tonNeu() { tonAb = millis() + 1500; }             // track starts, pauses, seeks

// audio task. datei: a track is playing, sounds pause; hz: its sample rate
static void tonWeiter(bool datei, bool spielt, uint32_t hz, int vol) {
  const bool soll = klangAn && !datei && tonMeldung;
  static uint32_t fehlt = 0, gemeldet = 0;
  i2s_event_t e;
  while (tonMeldung && xQueueReceive(tonMeldung, &e, 0)) {
    if (e.type == I2S_EVENT_TX_DONE) { if (klangOffen) klangOffen--; if (klangRuhe) klangRuhe--; }
    else if (e.type == I2S_EVENT_TX_Q_OVF) {
      klangOffen = 0;
      if (klangLaeuft ? klangErst : spielt && (int32_t)(millis() - tonAb) > 0) { fehlt++; tonLuecken++; }
    }
  }
  if (fehlt && millis() - gemeldet > 10000) {
    gemeldet = millis();
    logbuch.printf("Audio: %u ms missing (%s)\n", (unsigned)(fehlt * TON_PUFFER_LANG * 1000 / (klangLaeuft ? KLANG_HZ : hz ? hz : 44100)), klangLaeuft ? "game sounds" : "file");
    fehlt = 0;
  }
  if (soll != klangLaeuft) {
    klangLaeuft = soll;
    klangRaus = klangRein;
    for (auto &s : klangStart) s = nullptr;
    i2s_set_sample_rates(I2S_NUM_0, soll ? KLANG_HZ : hz ? hz : 44100);
    klangOffen = 0;
    klangErst = false;
    klangRuhe = TON_PUFFER + 2;
    if (!soll) tonNeu();
  }
  static int16_t b[TON_PUFFER_LANG * 2];
  while (klangLaeuft && !klangRuhe && klangOffen < KLANG_VORRAT) {
    size_t n = 0;
    klangMischen(b, TON_PUFFER_LANG, vol);
    if (i2s_write(I2S_NUM_0, b, sizeof(b), &n, pdMS_TO_TICKS(20)) != ESP_OK || !n) break;
    klangOffen++;
    klangErst = true;
  }
}
#ifdef ESP32
// load one piece per loop until complete
static void klangLaden() {
  static bool fehlt = false;
  static File f;
  const uint32_t alle = KLANG_LISTE[KL_ZAHL - 1].ab + KLANG_LISTE[KL_ZAHL - 1].lang;
  if (fehlt || klangGeladen >= alle || !sdOk) return;
  if (!klangDaten) {
    f = SD.open(KLANG_DATEI);
    if (f && f.size() == 44 + alle * 2) klangDaten = (int16_t *)ps_malloc(alle * 2);
    if (!klangDaten) { fehlt = true; logbuch.println("Sounds: file missing or wrong"); if (f) f.close(); return; }
    f.seek(44);
  }
  const int32_t n = f.read((uint8_t *)(klangDaten + klangGeladen), min((uint32_t)16384, (alle - klangGeladen) * 2));
  if (n <= 0) { fehlt = true; logbuch.println("Sounds: read error"); f.close(); return; }
  klangGeladen += n / 2;
  if (klangGeladen >= alle) { f.close(); logbuch.printf("Sounds: %u KB loaded\n", (unsigned)(alle / 512)); }
}
#else
static void klangLaden() {}
#endif
