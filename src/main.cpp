// ESP32 MP3 Rocket - music box for kids
//
// Buttons while music plays:
//   green / red        louder / quieter, hold = keep going
//   white              pause
//   green + red 3 s    sleep mode: dimmed, stops after this track
//   all three          lamp on or off; hold 5 s = align the ring
//   metal button       hold 1.5 s = off, press again = rocket launch
// Touch: left / right = seek 15 s, swipe = other album, number circle = selection
// NFC:   put a figure on = play, take it off = pause
//        game cards start their game, taking them off ends it
// Idle:  clock and weather; the three fin buttons play memory with the ring
// Web:   http://speakerrocket.local, JSON API, log at /api/log

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_PN532.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <lwip/sockets.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Audio.h>
#include <driver/i2s.h>
#include <Preferences.h>
#include <time.h>
#include "secrets.h"
#include "pins.h"
#include "logbuch.h"
#include "bildleben.h"
#include "film.h"
#include "player.h"
#include "schirm.h"
#include "touch.h"
#include "licht.h"
#include "wetter_icons.h"
#include "spielstand.h"
#include "web_page.h"

#define HOSTNAME  "speakerrocket"
#define TZ_INFO   "CET-1CEST,M3.5.0,M10.5.0/3"   // Central Europe with DST

// Weather: every 30 min, retry after 5 min, expires after 3 h
#define WETTER_INTERVALL_MS  (30UL * 60 * 1000)
#define WETTER_RETRY_MS      (5UL * 60 * 1000)
#define WETTER_VERFALL_MS    (3UL * 60 * 60 * 1000)

#define BLK_KANAL   0
#define BLK_HELL    255
#define LCD_DREHUNG 2         // display orientation in the rocket
#define LCD_HZ      80000000      // a whole frame in 27 ms instead of 42; if the picture glitches: 40000000

// Layout in pixels. The glass has round corners (radius about 43).
#define MITTE_X     (LCD_B / 2)
#define COVER_W     240
#define COVER_H     200
#define COVER_X     0
#define COVER_Y     0
#define COVER_R     12
#define BADGE_X     35
#define BADGE_Y     35
#define BADGE_R     27
#define BAR_X       0
#define BAR_Y       204
#define BAR_W       LCD_B
#define BAR_H       20
#define BAR_R       8
#define KACHEL_Y    228
#define KACHEL_H    52
#define KACHEL_MY   (KACHEL_Y + 25)
#define GLAS_R      43

struct Kachel { int16_t x, w; };
enum { K_ZURUECK, K_PLAY, K_WEITER, KACHEL_N };
static const Kachel KACHEL[KACHEL_N] = { { 0, 70 }, { 76, 88 }, { 170, 70 } };

// Colors as RGB565
#define C_BADGE     0xFE2E
#define C_BADGE_TXT 0x4120
#define C_TITEL     0x4D9F
#define C_TITEL_TXT 0x00A7
#define C_BAR_BG    0x2965
#define C_BAR_FG    0x962B
#define C_VOL_FG    0xECE4
#define C_MUTED     0x8C30
#define C_KACHEL    0x2124
#define C_ICON_PLAY 0xFE2E
#define C_ICON_NEXT 0x85BD

static const uint16_t COVER_COL[] = { 0x345B, 0xD28F, 0x64C4, 0x7B5F, 0xFB2C };
#define COVER_COL_N (sizeof(COVER_COL) / sizeof(COVER_COL[0]))

// Own SPI bus without MISO: the default bus would take GPIO 13, the display reset.
static SPIClass spiLcd(HSPI);
static Schirm   tft(&spiLcd, PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RST);
Adafruit_PN532  nfc(-1, &Serial1);

static void laufwerkModus();

// ---- USB drive diagnostics
// Survives esp_restart(), but not a power cut.
#include <esp_attr.h>
#define DIAG_MAGIC 0x4C4B5231
RTC_NOINIT_ATTR static uint32_t diagMagic;
RTC_NOINIT_ATTR static uint32_t diagSekt, diagFehler, diagMax, diagOff;
RTC_NOINIT_ATTR static uint32_t diagSchreib, diagErste, diagLetzte;
RTC_NOINIT_ATTR static uint32_t diagStackMin;
RTC_NOINIT_ATTR static uint32_t diagBoot3;
#define LAUFWERK_MAGIC 0x4C575331
RTC_NOINIT_ATTR static uint32_t laufwerkWunsch;

// ---- State
// Limits. The selection screen is full at 16 albums and 24 tracks (see wahlRaster).
// If you change them, also raise STAT_VER and STELLEN_VER.
#define TRACK_MAX 24
#define ALBUM_MAX 16
static char     trackName[TRACK_MAX][80];
static uint16_t trackLen[TRACK_MAX];
static uint8_t  trackCount = 0;
static char     albumDir[ALBUM_MAX][8];
static uint8_t  albumCount = 0;
static uint8_t  albumCur = 0;

static uint8_t  cur      = 0;
static uint16_t rest     = 0;
// "bereit" (ready) is not "pause": no pause sign after power-on or a track change.
enum Zustand { BEREIT, LAEUFT, PAUSE };
static Zustand zustand = BEREIT;
static uint8_t  vol      = 2;
static uint32_t volShown = 0;
static bool     sdOk = false;

// NFC state for /api/status, written by the reader task
static volatile bool     nfcOk      = false;
static volatile uint32_t nfcVersion = 0;
static char     nfcUidTxt[24] = "";
static volatile uint32_t nfcUidZeit = 0;
static volatile uint32_t nfcLesungen = 0;
static uint32_t nfcFlanken   = 0;
static bool     nfcLiegtAuf  = false;
static bool     nfcWeb       = false;
static volatile bool     nfcSamOk   = false;
static volatile uint32_t nfcAbfragen = 0;
static volatile uint32_t nfcMsMax   = 0;
static volatile uint32_t nfcMsLetzt = 0;
static volatile uint32_t nfcNeustarts = 0;

// Debug view: card reads on the display, also at /api/nfclog
#define NFCLOG_MAX 13
struct NfcLogEintrag { char zeit[10]; char txt[20]; };
static NfcLogEintrag nfcLog[NFCLOG_MAX];
static uint8_t  nfcLogAnz = 0, nfcLogNext = 0;
static uint32_t nfcLogVersion = 0;
static bool     debugAn = false;

// ---- Settings (NVS)
// KONFIG_VER protects against old structures after an update.
#define KONFIG_VER 1
struct Konfig {
  uint8_t  ver;
  float    lat, lon;          // weather location
  char     ort[24];
  uint16_t idleSek;           // show the clock after n s, 0 = never
  uint16_t maxMin;            // minutes per day, 0 = unlimited
  uint8_t  volMax;            // volume limit 1..12
  uint16_t ruheVon, ruheBis;  // minutes since midnight, equal = no quiet hours
};
static Konfig cfg = { KONFIG_VER, 52.52f, 13.41f, "Berlin", 30, 0, 12, 0, 0 };

// ---- Statistics (NVS)
// Seconds per day ([0] = today), album and track. Albums are stored by folder name.
// Without a valid clock, the daily limit counts since power-on.
#define STAT_VER  2
#define STAT_TAGE 14
struct StatTag { uint32_t datum; uint32_t sek; };   // YYYYMMDD, 0 = empty
struct Statistik {
  uint8_t  ver;
  StatTag  tag[STAT_TAGE];
  char     albumName[ALBUM_MAX][8];
  uint32_t albumSek[ALBUM_MAX];
  uint32_t titelSek[ALBUM_MAX][TRACK_MAX];
};
static Statistik statistik;
static bool      statDirty = false;
static uint32_t  statGespeichert = 0;
static uint32_t  sekOhneZeit = 0;

// Play time of the games, in its own NVS blocks. maxGesamtMin = listening + playing.
#define SPIELZ_VER 1
struct SpielZeit { uint8_t ver; uint32_t gesamtSek; StatTag tag[STAT_TAGE]; };
static SpielZeit spielZeit;
static bool      spielDirty = false;
static SpielBuch spielBuch = { SPIELB_VER };   // per game: played today, record and when (spielbuch.h)
static uint32_t  spielSekOhneZeit = 0;
#define LIMIT_VER 1
struct Limits { uint8_t ver; uint16_t maxSpielMin; uint16_t maxGesamtMin; };   // minutes per day, 0 = unlimited
static Limits limits = { LIMIT_VER, 0, 0 };
static Preferences nvs;

// Why the box may not play right now
enum Sperre : uint8_t { FREI = 0, SPERRE_TAG, SPERRE_RUHE };
static uint8_t sperreAktiv = FREI;

// ---- Weather
// Fetched by its own task, handed over under a mutex.
struct Wetter {
  bool     gueltig;
  float    temp, tmin, tmax;
  int      code;              // WMO weather code
  bool     tag;
  uint32_t stand;
  char     fehler[40];
};
static Wetter            wetter = {};
static uint32_t          wetterVersion = 0;
static SemaphoreHandle_t wetterMux = nullptr;
static TaskHandle_t      wetterTaskH = nullptr;

// ---- Display mode
enum Anzeige : uint8_t { ANZ_PLAYER, ANZ_IDLE, ANZ_AUS, ANZ_DEBUG, ANZ_ANIM, ANZ_SPIEL, ANZ_RENNEN, ANZ_ALBEN, ANZ_BURG, ANZ_STEINE, ANZ_LAVA, ANZ_FEUER, ANZ_NEU, ANZ_PINBALL, ANZ_BREAKOUT, ANZ_FAHRRAD, ANZ_BMX, ANZ_COCKPIT, ANZ_MONSTER };
static Anzeige  anzeige   = ANZ_PLAYER;
static uint32_t aktivSeit = 0;
static bool     nfcEin    = false;

// Last activity, resumed after power-on and standby
enum SpielMerker : uint8_t { SPIEL_KEINS = 0, SPIEL_RENNEN = 1, SPIEL_MERK = 2, SPIEL_BURG = 3, SPIEL_STEINE = 4, SPIEL_PINBALL = 5, SPIEL_BREAKOUT = 6, SPIEL_FAHRRAD = 7, SPIEL_BMX = 8, SPIEL_COCKPIT = 9, SPIEL_MONSTER = 10 };
static uint8_t  spielZuletzt = 0;         // NVS "zuletzt": values as in SpielMerker
static bool     spielVonSelbst = false;

// Quiet mode: display and lights stay dark, sound goes on. Only the box itself wakes it.
#define RUHE_WACH_MS 30000
static bool     ruheModus   = false;
static bool     ruheDunkel  = false;
static uint32_t bedientSeit = 0;
static uint8_t  stillTiefe  = 0;
struct Still {
  bool an;
  explicit Still(bool a = true) : an(a) { if (an) stillTiefe++; }
  ~Still() { if (an) stillTiefe--; }
};

#define ANIM_COUNT_MS   10000
// Rocket launch at power-on
#define ANIM_EIN_COUNT_MS 5000   // 5 .. 1
#define ANIM_ZUEND_MS      900
#define ANIM_STEIG_MS     4300
#define ANIM_RAUS_MS       700
#define ANIM_BLITZ_MS      600
#define ANIM_RAKETE_MS   (ANIM_ZUEND_MS + ANIM_STEIG_MS + ANIM_RAUS_MS + ANIM_BLITZ_MS)
#define START_TON "/system/rakete.wav"   // tools/sounds/raketenstart.py
#define RENN_TON_START "/system/rennen_start.wav"   // tools/sounds/rennen.py
#define RENN_TON_BUMM  "/system/rennen_bumm.wav"
#define RENN_TON_PLING "/system/rennen_pling.wav"
#define RENN_TON_POLIZEI "/system/rennen_polizei.wav"
#define RENN_TON_HUPE  "/system/rennen_hupe.wav"
#define RENN_TON_SPRUNG "/system/rennen_sprung.wav"
#define ANIM_SCHLOSS_MS  1800
#define ANIM_ROEHRE_MS    900

enum AnimModus : uint8_t { ANIM_KEINE, ANIM_EIN, ANIM_AUS_ };
static AnimModus animModus = ANIM_KEINE;
static uint32_t  animSeit  = 0;
static int       animZahl  = -1;
static int       animY     = -1000;
static int       animHub   = -1;
static uint8_t   animPhase = 0;

// Send without blocking loop(): WiFiClient::write can wait 10 s, longer than the watchdog allows.
#define WEB_STOCKT_MS 3000
static size_t sendeSicher(WiFiClient &c, const uint8_t *p, size_t n) {
  size_t raus = 0;
  uint32_t t0 = millis();
  while (raus < n) {
    int fd = c.fd();
    if (fd < 0) break;
    fd_set bereit;
    FD_ZERO(&bereit);
    FD_SET(fd, &bereit);
    struct timeval warten = { 0, 100000 };
    int r = select(fd + 1, NULL, &bereit, NULL, &warten);
    feedLoopWDT();
    if (r > 0) {
      int s = send(fd, p + raus, n - raus, MSG_DONTWAIT);
      if (s > 0) { raus += s; t0 = millis(); continue; }
      if (s < 0 && errno != EAGAIN) { c.stop(); break; }
    } else if (r < 0) { c.stop(); break; }
    if (millis() - t0 > WEB_STOCKT_MS) {
      logbuch.printf("Web: %s stopped reading, response dropped\n", c.remoteIP().toString().c_str());
      c.stop();
      break;
    }
  }
  // connected() reads errno, so clear old errors first.
  errno = 0;
  return raus;
}

// Web server that sends everything through sendeSicher
class RaketenServer : public WebServer {
 public:
  using WebServer::WebServer;
 protected:
  size_t _currentClientWrite(const char *b, size_t l) override { return sendeSicher(_currentClient, (const uint8_t *)b, l); }
  size_t _currentClientWrite_P(PGM_P b, size_t l) override { return sendeSicher(_currentClient, (const uint8_t *)b, l); }
};
static RaketenServer server(80);

static void     zeigePlayer();
static void     nextTrack();
static void     animStarten(bool ein);
static void     animSofortEnde();
static bool     animLaeuft();
static void     animStop();
static uint8_t  sperrGrund();
static void     statSpeichern(bool sofort);
static bool     zeitLokal(struct tm *t);
static void     gesteVerarbeiten(const TouchGeste &g);
static void     stelleHolen();
static void     stelleMerken();
static void     zeigeSpiel();
static void     zeigeRennen();
static void     zeigeBurg();
static void     zeigeSteine();
static void     zeigePinball();
static void     zeigeBreakout();
static void     zeigeFahrrad();
static void     zeigeMonster();
static bool     tafelSpiel() { return anzeige == ANZ_RENNEN || anzeige == ANZ_BURG || anzeige == ANZ_STEINE || anzeige == ANZ_PINBALL || anzeige == ANZ_BREAKOUT || anzeige == ANZ_FAHRRAD || anzeige == ANZ_BMX || anzeige == ANZ_COCKPIT || anzeige == ANZ_MONSTER; }
static bool     imSpiel() { return anzeige == ANZ_SPIEL || tafelSpiel(); }
static bool     spielWieder(bool start);
static void     spielPause();
static void     spielKarteWeg();
static void     inStandby();
static void     musikMerken();
static void     spielBuchStat(JsonDocument &doc);
static void     spielBuchJson(JsonDocument &doc);
static void     zeigeWetter();
static void     zeigeLava();
static void     lavaEnde();
static void     lavaWeb(int an, int stufe, int farbe);
static void     zeigeFeuer();
static void     feuerEnde();
static void     feuerWeb(int an, int stufe, int farbe, int ton);
static bool     stimmung() { return anzeige == ANZ_LAVA || anzeige == ANZ_FEUER; }
static void     stimmungKarte();
static bool     feuerTon = true;
static void     lampeSetzen(bool an);
static void     lampeMerken();
static uint32_t lampeBis = 0;        // lamp switches off at (millis), 0 = stays on
static bool     schlafModus = false;      // sleep mode

static void blitz(uint32_t rgb) { lichtBlitzRgb = rgb; lichtBlitzSeit = millis(); }
#define BLITZ_OK     0x00FF40
#define BLITZ_FEHLER 0xFF0000

// Control cards: NFC cards with a job (NVS "karten"). Unknown cards only show a message.
enum KartenArt : uint8_t { KARTE_MUSIK = 0, KARTE_SPIEL = 1, KARTE_WETTER = 2, KARTE_RENNEN = 3, KARTE_BURG = 4, KARTE_STEINE = 5, KARTE_LAVA = 6, KARTE_FEUER = 7, KARTE_PINBALL = 8, KARTE_BREAKOUT = 9, KARTE_FAHRRAD = 10, KARTE_MONSTER = 11, KARTE_ARTEN };
static const char *KARTEN_NAME[KARTE_ARTEN] = { "musik", "spiel", "wetter", "rennen", "burg", "steine", "lava", "feuer", "pinball", "breakout", "fahrrad", "monster" };
#define KARTEN_MAX 12
struct Steuerkarte { char uid[16]; uint8_t art; };
static Steuerkarte karten[KARTEN_MAX];

static uint8_t kartenArt(const char *uid) {
  for (auto &k : karten) if (k.uid[0] && !strcmp(k.uid, uid)) return k.art;
  return KARTE_MUSIK;
}

static void kartenSetzen(const char *uid, int art) {
  Steuerkarte *frei = nullptr;
  for (auto &k : karten) {
    if (k.uid[0] && !strcmp(k.uid, uid)) { k.uid[0] = 0; }
    if (!k.uid[0] && !frei) frei = &k;
  }
  if (art < KARTE_ARTEN && frei) {
    memset(frei, 0, sizeof(*frei));
    strncpy(frei->uid, uid, sizeof(frei->uid) - 1);
    frei->art = art;
  }
  nvs.putBytes("karten", karten, sizeof(karten));
}
static void     stelleMerken();

// Figures: music cards tied to a set of albums (NVS "figuren").
#define FIGUR_MAX 12
struct Figur { char uid[16]; uint32_t alben; };   // bit n-1 = folder A000n (n up to 32)
static Figur figuren[FIGUR_MAX];

static int albumNummer(int idx) { return albumDir[idx][0] == 'A' ? atoi(albumDir[idx] + 1) : 0; }
static bool albumInReihe(int idx, uint32_t m) {
  int n = albumNummer(idx);
  return n >= 1 && n <= 32 && (m >> (n - 1) & 1);
}
static uint32_t figurAlben(const char *uid) {
  for (auto &f : figuren) if (f.uid[0] && !strcmp(f.uid, uid)) return f.alben;
  return 0;
}
static bool karteBekannt(const char *uid) {
  for (auto &k : karten) if (k.uid[0] && !strcmp(k.uid, uid)) return true;
  return figurAlben(uid) != 0;
}
static void figurSetzen(const char *uid, uint32_t alben) {
  Figur *frei = nullptr;
  for (auto &f : figuren) {
    if (f.uid[0] && !strcmp(f.uid, uid)) f.uid[0] = 0;
    if (!f.uid[0] && !frei) frei = &f;
  }
  if (alben && frei) {
    memset(frei, 0, sizeof(*frei));
    strncpy(frei->uid, uid, sizeof(frei->uid) - 1);
    frei->alben = alben;
  }
  nvs.putBytes("figuren", figuren, sizeof(figuren));
}

// Resume: track and byte position per album, most recent first
#define STELLEN_VER 2
struct Stelle  { char album[8]; uint8_t titel; uint8_t frei; uint16_t sek; uint32_t pos; };
struct Stellen { uint8_t ver; Stelle s[ALBUM_MAX]; };
static Stellen  stellen;
static bool     stellenDirty       = false;
static uint32_t stellenGespeichert = 0;
static int8_t   weiterTitel = -1;
static uint32_t weiterPos   = 0;
static uint16_t weiterSek   = 0;
static void     audioStop();

// ---- Drawing
// Centered text, y is the baseline
static void textMitte(const char *s, int cx, int y, const GFXfont *schrift, uint16_t farbe,
                      uint8_t groesse = 1) {
  int16_t x1, y1;
  uint16_t w, h;
  tft.setFont(schrift);
  tft.setTextSize(groesse);
  tft.setTextColor(farbe);
  tft.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  tft.setCursor(cx - w / 2 - x1, y);
  tft.print(s);
  tft.setFont(nullptr);
  tft.setTextSize(1);
}

static int kachelMitte(int k) { return KACHEL[k].x + KACHEL[k].w / 2; }

// Is (x, y) at least rand pixels inside the visible glass?
static bool imGlas(int x, int y, int rand) {
  const int r = GLAS_R - rand;
  int dx = x - constrain(x, GLAS_R, LCD_B - 1 - GLAS_R);
  int dy = y - constrain(y, GLAS_R, LCD_H - 1 - GLAS_R);
  return dx * dx + dy * dy <= r * r;
}

static bool imRundOben(int px, int py, int x, int y, int w, int r) {
  int ex = px < x + r ? x + r - px : px > x + w - 1 - r ? px - (x + w - 1 - r) : 0;
  int ey = py < y + r ? y + r - py : 0;
  return ex * ex + ey * ey <= r * r;
}

static void kachelLeer(int x, int w) {
  for (int y = KACHEL_Y; y < KACHEL_Y + KACHEL_H; y++) {
    int a = -1, b = -1;
    for (int i = x; i < x + w; i++)
      if (imRundOben(i, y, x, KACHEL_Y, w, 12) && imGlas(i, y, 0)) {
        if (a < 0) a = i;
        b = i;
      }
    tft.fillRect(x, y, w, 1, ST77XX_BLACK);
    if (a >= 0) tft.fillRect(a, y, b - a + 1, 1, C_KACHEL);
  }
}

static void drawIcons() {
  const int cy = KACHEL_MY;
  kachelLeer(KACHEL[K_ZURUECK].x, KACHEL[K_ZURUECK].w);
  int cx = kachelMitte(K_ZURUECK);
  tft.fillTriangle(cx + 9, cy - 11, cx + 9, cy + 11, cx - 5, cy, C_ICON_NEXT);
  tft.fillRect(cx - 10, cy - 11, 4, 23, C_ICON_NEXT);

  kachelLeer(KACHEL[K_WEITER].x, KACHEL[K_WEITER].w);
  cx = kachelMitte(K_WEITER);
  tft.fillTriangle(cx - 9, cy - 11, cx - 9, cy + 11, cx + 5, cy, C_ICON_NEXT);
  tft.fillRect(cx + 6, cy - 11, 4, 23, C_ICON_NEXT);
}

static void drawPlayIcon() {
  const int cx = kachelMitte(K_PLAY), cy = KACHEL_MY;
  // Grey triangle while playback is locked
  uint16_t f = sperreAktiv ? C_MUTED : C_ICON_PLAY;
  kachelLeer(KACHEL[K_PLAY].x, KACHEL[K_PLAY].w);
  if (zustand == LAEUFT) {
    tft.fillRoundRect(cx - 12, cy - 15, 9, 31, 2, f);
    tft.fillRoundRect(cx + 4, cy - 15, 9, 31, 2, f);
  } else {
    tft.fillTriangle(cx - 10, cy - 16, cx - 10, cy + 16, cx + 16, cy, f);
  }
}

// Album picture: /A0001/cover.bmp, 24 bit, ideally 240 x 200. Read once, kept in PSRAM.
static uint16_t *coverBuf = nullptr;

// Music albums (player.txt): frequency bars instead of a film, see player.h
extern const uint8_t PLAYER_CLUB_BIN[]   asm("_binary_src_player_club_bin_start");
extern const uint8_t PLAYER_KINDER_BIN[] asm("_binary_src_player_kinder_bin_start");
static Player    player;

static void playerLesen(const char *ordner) {
  char pfad[24], z[12] = "";
  snprintf(pfad, sizeof(pfad), "/%s/player.txt", ordner);
  uint8_t a = PLAYER_KEIN;
  if (SD.exists(pfad)) {
    File f = SD.open(pfad);
    if (f) { z[f.readBytes(z, sizeof(z) - 1)] = 0; f.close(); }
    a = !strncmp(z, "club", 4) ? PLAYER_CLUB : !strncmp(z, "kinder", 6) ? PLAYER_KINDER : PLAYER_KEIN;
  }
  player.setze(a, PLAYER_CLUB_BIN, PLAYER_KINDER_BIN);
  if (a) logbuch.printf("Player skin: %s\n", a == PLAYER_CLUB ? "club" : "kinder");
}
static int       coverVon = -1;           // album in the buffer, -1 = none
static bool      coverDa  = false;

static bool coverEcke(int x, int y) {
  const int r = COVER_R, u = COVER_W - 1, v = COVER_H - 1;
  int ex = x < r ? r - x : x > u - r ? x - (u - r) : 0;
  int ey = y > v - r ? y - (v - r) : 0;
  return ex && ey && ex * ex + ey * ey > r * r;
}

// Pictures per track: /A0004/bilder.txt with lines "track picture fromSecond",
// plus b<track>_<picture>.bmp and .bin.
// original.bmp (cover from the MP3) is shown for the first ORIGINAL_SEK seconds.
#define BILDER_MAX   64
#define BILD_ORIGINAL -2
#define ORIGINAL_SEK 8
struct BildZeit { uint8_t folge, bild; uint16_t ab; };
static BildZeit bilderZeit[BILDER_MAX];
static int      bilderN = 0, bilderVon = -1;
static int      coverBild = -1;                // picture in the buffer: -1 cover, else track*16+picture
static uint16_t posSek = 0;
static int8_t   posTitel = -1;
static uint8_t  posAlbum = 0;
static bool     originalDa = false;
static uint32_t eigenCover = 0;
static uint32_t albumSeit  = 0;

static void bilderLesen() {
  if (bilderVon == albumCur) return;
  bilderVon = albumCur;
  bilderN = 0;
  char pfad[28];
  snprintf(pfad, sizeof(pfad), "/%s/original.bmp", albumDir[albumCur]);
  originalDa = SD.exists(pfad);
  eigenCover = 0;
  for (int i = 0; player.art && i < trackCount; i++) {
    snprintf(pfad, sizeof(pfad), "/%s/b%d_0.bmp", albumDir[albumCur], i + 1);
    if (SD.exists(pfad)) eigenCover |= 1u << i;
  }
  snprintf(pfad, sizeof(pfad), "/%s/bilder.txt", albumDir[albumCur]);
  File f = SD.open(pfad);
  if (!f) return;
  char z[48];
  while (f.available() && bilderN < BILDER_MAX) {
    size_t n = f.readBytesUntil('\n', z, sizeof(z) - 1);
    z[n] = 0;
    int fo, bi, ab;
    if (z[0] != '#' && sscanf(z, "%d %d %d", &fo, &bi, &ab) == 3 && fo >= 1 && fo <= 255 &&
        bi >= 1 && bi <= 15 && ab >= 0 && ab < 65535)
      bilderZeit[bilderN++] = { (uint8_t)fo, (uint8_t)bi, (uint16_t)ab };
  }
  f.close();
  logbuch.printf("bilder.txt: %d pictures\n", bilderN);
}

static int bildGewuenscht() {
  if (!trackCount) return -1;
  bilderLesen();
  const bool eigen = eigenCover >> cur & 1;
  const int  original = eigen ? (cur + 1) * 16 : BILD_ORIGINAL;
  if (zustand == BEREIT)
    return (originalDa || eigen) && millis() - albumSeit < ORIGINAL_SEK * 1000UL ? original : -1;
  uint16_t sek = (posTitel == (int8_t)cur && posAlbum == albumCur) ? posSek
               : weiterTitel == (int8_t)cur ? weiterSek : 0;
  if ((originalDa || eigen) && sek < ORIGINAL_SEK) return original;
  int w = -1, wab = -1;
  for (int i = 0; i < bilderN; i++) {
    const BildZeit &b = bilderZeit[i];
    if (b.folge == cur + 1 && b.ab <= sek && (int)b.ab > wab) { wab = b.ab; w = b.folge * 16 + b.bild; }
  }
  return w;
}

static void bildPfad(char *p, size_t n, int w, bool film) {
  if (w == BILD_ORIGINAL) snprintf(p, n, "/%s/original.%s", albumDir[albumCur], film ? "bin" : "bmp");
  else if (w < 0) snprintf(p, n, "/%s/%s", albumDir[albumCur], film ? "film.bin" : "cover.bmp");
  else       snprintf(p, n, "/%s/b%d_%d.%s", albumDir[albumCur], w >> 4, w & 15, film ? "bin" : "bmp");
}

static bool leseCover(int w) {
  char pfad[28];
  bildPfad(pfad, sizeof(pfad), w, false);
  File f = SD.open(pfad);
  if (!f) return false;

  uint8_t h[54];
  if (f.read(h, sizeof(h)) != sizeof(h) || h[0] != 'B' || h[1] != 'M') {
    f.close(); return false;
  }
  uint32_t off  = h[10] | (h[11] << 8) | (h[12] << 16) | ((uint32_t)h[13] << 24);
  int32_t  bw   = h[18] | (h[19] << 8) | (h[20] << 16) | ((int32_t)h[21] << 24);
  int32_t  bh   = h[22] | (h[23] << 8) | (h[24] << 16) | ((int32_t)h[25] << 24);
  uint16_t bpp  = h[28] | (h[29] << 8);
  uint32_t comp = h[30] | (h[31] << 8) | (h[32] << 16) | ((uint32_t)h[33] << 24);
  if (bw < 32 || bw > 480 || bh < 32 || bh > 480 || bpp != 24 || comp != 0) {
    logbuch.printf("cover.bmp: wrong format (%ldx%ld, %u bit)\n",
                  (long)bw, (long)bh, bpp);
    f.close(); return false;
  }

  uint32_t zl = (bw * 3 + 3) & ~3;        // BMP rows are padded to 4 bytes
  if (!coverBuf) coverBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
  uint8_t *roh = (uint8_t *)ps_malloc(zl * bh);
  f.seek(off);
  bool ok = coverBuf && roh && f.read(roh, zl * bh) == zl * bh;
  f.close();

  // scale to fill, crop centered
  const float s  = max((float)COVER_W / bw, (float)COVER_H / bh);
  const float ox = (bw - COVER_W / s) / 2, oy = (bh - COVER_H / s) / 2;
  for (int y = 0; ok && y < COVER_H; y++) {
    // BMP stores rows bottom-up
    int32_t qy = constrain((int32_t)((oy + (y + 0.5f) / s - 0.5f) * 256), 0, (bh - 1) * 256);
    int     y0 = qy >> 8, fy = qy & 255, y1 = min(y0 + 1, (int)bh - 1);
    const uint8_t *za = roh + (bh - 1 - y0) * zl, *zb = roh + (bh - 1 - y1) * zl;
    for (int x = 0; x < COVER_W; x++) {
      int32_t qx = constrain((int32_t)((ox + (x + 0.5f) / s - 0.5f) * 256), 0, (bw - 1) * 256);
      int     x0 = (qx >> 8) * 3, fx = qx & 255, x1 = min((int)(qx >> 8) + 1, (int)bw - 1) * 3;
      int c[3];                            // blue, green, red
      for (int k = 0; k < 3; k++)
        c[k] = ((za[x0 + k] * (256 - fx) + za[x1 + k] * fx) * (256 - fy) +
                (zb[x0 + k] * (256 - fx) + zb[x1 + k] * fx) * fy) >> 16;
      coverBuf[y * COVER_W + x] = ((c[2] & 0xF8) << 8) | ((c[1] & 0xFC) << 3) | (c[0] >> 3);
    }
  }
  free(roh);

  for (int y = COVER_H - COVER_R; ok && y < COVER_H; y++)
    for (int x = 0; x < COVER_W; x++)
      if (coverEcke(x, y)) coverBuf[y * COVER_W + x] = 0;
  return ok;
}

// Moving picture. grundBuf = picture with overlays; overlays stay still.
static Bildleben bildleben;
static Film      film;                     // film.bin of the album, else bildleben
static uint16_t *grundBuf = nullptr, *lebenBuf = nullptr;
static bool      grundOk  = false;
#define LEBEN_TAKT_MS 66

static void lebenLaden(int w) {
  char pfad[28];
  bildPfad(pfad, sizeof(pfad), w, true);
  File ff = SD.open(pfad);
  if (ff) {
    bool ok = film.laden(ff, COVER_W, COVER_H);
    ff.close();
    if (ok) logbuch.printf("film.bin: %d frames, %u KB\n", film.anzahl(), (unsigned)(film.groesse() / 1024));
    else    logbuch.println("film.bin: wrong format");
  } else {
    film.leeren();
  }
  if (w != -1) { bildleben.laden(nullptr); return; }
  snprintf(pfad, sizeof(pfad), "/%s/anim.txt", albumDir[albumCur]);
  File f = SD.open(pfad);
  if (!f) { bildleben.laden(nullptr); return; }
  size_t g = min((size_t)f.size(), (size_t)2048);
  char *txt = (char *)malloc(g + 1);
  size_t n = txt ? f.read((uint8_t *)txt, g) : 0;
  f.close();
  if (!txt) { bildleben.laden(nullptr); return; }
  txt[n] = 0;
  bildleben.laden(txt);
  free(txt);
  logbuch.printf("anim.txt: %d effects\n", bildleben.anzahl());
}

// Ambilight: the ring shows the colors of the picture edge and of moving parts.
// If left and right are swapped, set AMBI_LINKS to -1.
#define AMBI_LINKS 1
#define AMBI_SP    12
static uint32_t *ambiMaske = nullptr;
static int32_t   ambiS0[AMBI_SP][3], ambiN[AMBI_SP];
static uint8_t   ambiBasis[RING_N][3];

static inline void ambiRgb(uint16_t v, int *f) { f[0] = (v >> 11) << 3; f[1] = ((v >> 5) & 63) << 2; f[2] = (v & 31) << 3; }

static void ambiMischen(const int32_t s[AMBI_SP][3]) {
  int   farbe[AMBI_SP][3];
  float pos[AMBI_SP];
  int   best = -1, bestWert = -1;
  for (int c = 0; c < AMBI_SP; c++) {
    pos[c] = -AMBI_LINKS * ((c + 0.5f) / AMBI_SP * 2 - 1) * (RING_N / 4.0f);
    if (!ambiN[c]) continue;
    int hi = 0, lo = 255;
    for (int k = 0; k < 3; k++) {
      farbe[c][k] = constrain(s[c][k] / ambiN[c], 0, 255);
      hi = max(hi, farbe[c][k]); lo = min(lo, farbe[c][k]);
    }
    int wert = (hi - lo) * 2 + hi;
    if (wert > bestWert) { bestWert = wert; best = c; }
  }
  for (int j = 0; j < RING_N; j++) {
    float jj = j > RING_N / 2 ? j - RING_N : j, gw = 0, f[3] = { 0, 0, 0 };
    for (int c = 0; c < AMBI_SP; c++) {
      if (!ambiN[c]) continue;
      float d = jj - pos[c], w = expf(-d * d / (2 * 1.6f * 1.6f));
      gw += w;
      for (int k = 0; k < 3; k++) f[k] += w * farbe[c][k];
    }
    float a = min(1.0f, gw);
    for (int k = 0; k < 3; k++)
      ambiZiel[j][k] = (uint8_t)constrain((int)(ambiBasis[j][k] * (1 - a) + (gw ? f[k] / gw : 0) * a), 0, 255);
  }
  if (best >= 0) for (int k = 0; k < 3; k++) ambiKnopf[k] = farbe[best][k];
  else           memcpy(ambiKnopf, ambiBasis[0], 3);
}

// After loading a picture: base colors and moving spots
static void ambiBild() {
  for (int j = 0; j < RING_N; j++) {
    float th = j * 2 * PI / RING_N;
    int cx = COVER_W / 2 - AMBI_LINKS * sinf(th) * 100, cy = COVER_H / 2 + cosf(th) * 80;
    int32_t s[3] = { 0, 0, 0 }, n = 0;
    for (int y = max(0, cy - 20); y < min(COVER_H, cy + 20); y += 4)
      for (int x = max(0, cx - 24); x < min(COVER_W, cx + 24); x += 4) {
        int f[3];
        ambiRgb(coverBuf[y * COVER_W + x], f);
        for (int k = 0; k < 3; k++) s[k] += f[k];
        n++;
      }
    int m = n ? (s[0] + s[1] + s[2]) / (3 * n) : 0;
    for (int k = 0; k < 3; k++) {
      int v = n ? s[k] / n : 0;
      ambiBasis[j][k] = constrain((m + (v - m) * 14 / 10) * 45 / 100, 0, 255);
    }
  }
  memset(ambiS0, 0, sizeof(ambiS0));
  memset(ambiN, 0, sizeof(ambiN));
  if (film.anzahl()) {
    if (!ambiMaske) ambiMaske = (uint32_t *)ps_malloc(COVER_W * COVER_H / 8);
    if (!lebenBuf) lebenBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
    if (ambiMaske && lebenBuf) {
      memset(ambiMaske, 0, COVER_W * COVER_H / 8);
      for (int k = 0; k < film.anzahl(); k++) {
        film.zeichne(k, lebenBuf);
        film.jedesFeld(k, [](int x0, int y0, int b, int h) {
          for (int y = y0 & ~1; y < y0 + h; y += 2)
            for (int x = x0 & ~1; x < x0 + b; x += 2) {
              int i = y * COVER_W + x;
              if (lebenBuf[i] != coverBuf[i]) ambiMaske[i >> 5] |= 1u << (i & 31);
            }
        });
      }
      for (int y = 0; y < COVER_H; y += 2)
        for (int x = 0; x < COVER_W; x += 2) {
          int i = y * COVER_W + x;
          if (!(ambiMaske[i >> 5] >> (i & 31) & 1)) continue;
          int f[3], c = x * AMBI_SP / COVER_W;
          ambiRgb(coverBuf[i], f);
          for (int k = 0; k < 3; k++) ambiS0[c][k] += f[k];
          ambiN[c]++;
        }
    }
  }
  ambiMischen(ambiS0);
}

// Per film frame: moving spots in their current color
static void ambiFilm(int k) {
  if (!ambiMaske) return;
  static int32_t s[AMBI_SP][3];
  memcpy(s, ambiS0, sizeof(s));
  film.jedesFeld(k, [](int x0, int y0, int b, int h) {
    for (int y = y0 & ~1; y < y0 + h; y += 2)
      for (int x = x0 & ~1; x < x0 + b; x += 2) {
        int i = y * COVER_W + x;
        if (!(ambiMaske[i >> 5] >> (i & 31) & 1)) continue;
        int f[3], g[3], c = x * AMBI_SP / COVER_W;
        ambiRgb(lebenBuf[i], f);
        ambiRgb(coverBuf[i], g);
        for (int q = 0; q < 3; q++) s[c][q] += f[q] - g[q];
      }
  });
  ambiMischen(s);
}

static bool playerGrund() {
  if (!coverBuf) coverBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
  if (!lebenBuf) lebenBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
  if (!coverBuf || !lebenBuf) return false;
  memcpy(coverBuf, player.grund(), COVER_W * COVER_H * 2);
  for (int y = COVER_H - COVER_R; y < COVER_H; y++)
    for (int x = 0; x < COVER_W; x++)
      if (coverEcke(x, y)) coverBuf[y * COVER_W + x] = 0;
  film.leeren();
  bildleben.laden(nullptr);
  player.alles(lebenBuf, coverBuf);
  return true;
}
static bool playerDran() { return player.art && coverDa && coverVon == albumCur && coverBild == -1; }

static bool ladeCover() {
  if (!sdOk || !albumCount) return false;
  int w = bildGewuenscht();
  if (coverVon != albumCur || coverBild != w) {
    coverVon = albumCur;
    coverBild = w;
    uint32_t t0 = millis();
    const bool balken = player.art && w == -1;
    coverDa = balken ? playerGrund() : leseCover(w);
    if (balken) ;
    else if (coverDa) lebenLaden(w);
    else if (w != -1) {
      if (player.art) { coverBild = -1; coverDa = playerGrund(); }
      else { coverDa = leseCover(-1); lebenLaden(-1); }
    }
    if (coverDa) ambiBild();
    if (w >= 0) logbuch.printf("Picture %d_%d loaded in %lu ms\n", w >> 4, w & 15, (unsigned long)(millis() - t0));
  }
  return coverDa;
}

// film.bin first, else the effects from anim.txt
static void lebenZeigen(int x0, int y0, int x1, int y1) {
  uint16_t zeile[COVER_W];
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      int i = y * COVER_W + x;
      zeile[x - x0] = (grundBuf[i] != coverBuf[i] || coverEcke(x, y)) ? grundBuf[i] : lebenBuf[i];
    }
    tft.zeile(COVER_X + x0, COVER_Y + y, zeile, x1 - x0 + 1);
  }
}

static void lebenGrund(int x0, int y0, int x1, int y1) {
  for (int y = y0; y <= y1; y++)
    memcpy(lebenBuf + y * COVER_W + x0, coverBuf + y * COVER_W + x0, (x1 - x0 + 1) * 2);
}

// Music player: draw the bars, the ring shows the same colors
static void playerUpdate() {
  auto zeigen = [](int x, int y, int b, int h) { lebenZeigen(x, y, x + b - 1, y + h - 1); };
  if (!player.zeichne(millis(), lebenBuf, coverBuf, zeigen)) return;
  int32_t s[AMBI_SP][3];
  const int n = player.baender();
  for (int c = 0; c < AMBI_SP; c++) {
    const int b = c * n / AMBI_SP;
    int f[3];
    Player::farbe((float)b / (n - 1), f);
    for (int k = 0; k < 3; k++) s[c][k] = (int32_t)(f[k] * player.pegel[b] * player.pegel[b]);
    ambiN[c] = 1;
  }
  memset(ambiBasis, 0, sizeof(ambiBasis));
  ambiMischen(s);
}

static int filmAuf = -1;   // film frame on screen, -1 = cover

static void lebenUpdate() {
  static uint32_t takt = 0;
  static int vx0 = 0, vy0 = 0, vx1 = -1, vy1 = -1;
  if (playerDran()) {
    if (grundOk && anzeige == ANZ_PLAYER && zustand == LAEUFT) playerUpdate();
    vx1 = -1;
    return;
  }
  if (!grundOk || anzeige != ANZ_PLAYER || zustand != LAEUFT || coverVon != albumCur ||
      (!film.anzahl() && !bildleben.anzahl())) { vx1 = -1; return; }
  uint32_t t = millis();
  if (film.anzahl()) {
    int k = film.bildBei(t);
    if (k == filmAuf) return;
    auto grund  = [](int x, int y, int b, int h) { lebenGrund(x, y, x + b - 1, y + h - 1); };
    auto zeigen = [](int x, int y, int b, int h) { lebenZeigen(x, y, x + b - 1, y + h - 1); };
    film.jedesFeld(filmAuf, grund);
    film.jedesFeld(k, grund);
    film.zeichne(k, lebenBuf);
    ambiFilm(k);
    film.jedesFeld(filmAuf, zeigen);
    film.jedesFeld(k, zeigen);
    filmAuf = k;
    return;
  }
  if (t - takt < LEBEN_TAKT_MS) return;
  takt = t;
  int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
  bool da = bildleben.feld(t, x0, y0, x1, y1);
  int nx0 = x0, ny0 = y0, nx1 = x1, ny1 = y1;
  if (vx1 >= 0) {
    if (!da) { x0 = vx0; y0 = vy0; x1 = vx1; y1 = vy1; }
    else { x0 = min(x0, vx0); y0 = min(y0, vy0); x1 = max(x1, vx1); y1 = max(y1, vy1); }
  } else if (!da) {
    return;
  }
  vx0 = nx0; vy0 = ny0; vx1 = da ? nx1 : -1; vy1 = ny1;
  lebenGrund(x0, y0, x1, y1);
  bildleben.zeichne(t, coverBuf, lebenBuf);
  lebenZeigen(x0, y0, x1, y1);
}

// Seek arrows left and right in the picture
#define SPUL_PFEIL_DX  28
#define SPUL_HELL_MS   300
static int8_t   spulHell = 0;          // -1 left, 1 right, 0 none
static uint32_t spulSeit = 0;

static void spulPfeil(int r) {
  const int cx = r < 0 ? COVER_X + SPUL_PFEIL_DX : COVER_X + COVER_W - SPUL_PFEIL_DX;
  const int cy = COVER_Y + COVER_H / 2, R = 20;
  if (spulHell == r) {
    tft.fillCircle(cx, cy, R, C_VOL_FG);
  } else {
    for (int y = -R; y <= R; y++)
      for (int x = -R; x <= R; x++)
        if (x * x + y * y <= R * R)
          tft.drawPixel(cx + x, cy + y, (tft.getPixel(cx + x, cy + y) >> 1) & 0x7BEF);
  }
  for (int k = 0; k < 2; k++) {
    int fuss = cx + r * (11 * k - 11), spitze = fuss + r * 11;
    tft.fillTriangle(fuss, cy - 9, fuss, cy + 9, spitze, cy, ST77XX_WHITE);
  }
}

static void drawCover() {
  const bool dunkel = zustand == PAUSE;
  bool balken = false;
  if (ladeCover()) {
    uint16_t zeile[COVER_W];
    balken = playerDran();
    for (int y = 0; y < COVER_H; y++) {
      const uint16_t *q = (balken ? lebenBuf : coverBuf) + y * COVER_W;
      for (int x = 0; x < COVER_W; x++) zeile[x] = dunkel ? (q[x] >> 1) & 0x7BEF : q[x];
      tft.zeile(COVER_X, COVER_Y + y, zeile, COVER_W);
    }
  } else {
    uint16_t f = COVER_COL[cur % COVER_COL_N];
    if (dunkel) f = (f >> 1) & 0x7BEF;
    tft.fillRect(COVER_X, COVER_Y, COVER_W, COVER_H, ST77XX_BLACK);
    tft.fillRoundRect(COVER_X, COVER_Y, COVER_W, COVER_H, COVER_R, f);
    if (trackCount) {
      char g[4];
      snprintf(g, sizeof(g), "%d", cur + 1);
      textMitte(g, MITTE_X, COVER_Y + COVER_H / 2 + 34, &FreeSansBold24pt7b, ST77XX_WHITE, 2);
    }
  }

  // Number circle: album on top, track below
  if (trackCount) {
    char a[4], n[4];
    int an = albumNummer(albumCur);
    snprintf(a, sizeof(a), "%d", an ? an : albumCur + 1);
    snprintf(n, sizeof(n), "%d", cur + 1);
    tft.fillCircle(BADGE_X, BADGE_Y, BADGE_R, C_BADGE);
    if (schlafModus) {                     // sleep mode: moon
      const int mx = LCD_B - BADGE_X, my = BADGE_Y;
      tft.fillCircle(mx, my, 20, 0x18E3);
      tft.fillCircle(mx, my, 12, ST77XX_YELLOW);
      tft.fillCircle(mx + 6, my - 5, 11, 0x18E3);
    }
    textMitte(a, BADGE_X, BADGE_Y - 3, &FreeSansBold12pt7b, C_BADGE_TXT);
    tft.fillRect(BADGE_X - 12, BADGE_Y - 1, 24, 2, C_BADGE_TXT);
    textMitte(n, BADGE_X, BADGE_Y + 20, &FreeSansBold12pt7b, C_BADGE_TXT);
  }

  if (trackCount && zustand != BEREIT && (!balken || dunkel || spulHell)) { spulPfeil(-1); spulPfeil(1); }

  if (dunkel) {
    tft.fillRoundRect(MITTE_X - 30, COVER_Y + COVER_H / 2 - 29, 20, 58, 4, ST77XX_WHITE);
    tft.fillRoundRect(MITTE_X + 10, COVER_Y + COVER_H / 2 - 29, 20, 58, 4, ST77XX_WHITE);
  }

  // reason why playback is locked
  const char *band = !trackCount                ? "No SD card"
                     : sperreAktiv == SPERRE_TAG  ? "See you tomorrow"
                     : sperreAktiv == SPERRE_RUHE ? "Quiet hours"
                                                  : nullptr;
  if (band) {
    tft.fillRoundRect(COVER_X + 30, COVER_Y + COVER_H - 42, COVER_W - 60, 32, 10, ST77XX_BLACK);
    textMitte(band, MITTE_X, COVER_Y + COVER_H - 20, &FreeSansBold9pt7b,
              trackCount ? C_VOL_FG : ST77XX_RED);
  }

  grundOk = false;
  filmAuf = -1;
  if (coverDa && coverVon == albumCur) {
    if (!grundBuf) grundBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
    if (!lebenBuf) lebenBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
    if (grundBuf && lebenBuf) {
      const uint16_t *lw = tft.getBuffer();
      for (int y = 0; y < COVER_H; y++)
        memcpy(grundBuf + y * COVER_W, lw + (COVER_Y + y) * LCD_B + COVER_X, COVER_W * 2);
      if (balken)
        for (int i = 0; i < COVER_W * COVER_H; i++)
          if (grundBuf[i] == lebenBuf[i]) grundBuf[i] = coverBuf[i];
      grundOk = true;
    }
  }
}

static bool volMode() { return volShown && millis() - volShown < 1400; }

static void zeitText(char *s, size_t n) {
  if (volMode()) snprintf(s, n, "%d", vol);
  else           snprintf(s, n, "%d:%02d", rest / 60, rest % 60);
}

// White text with a dark edge, m is the vertical center
static void textRand(const char *s, int cx, int m) {
  int16_t x1, y1;
  uint16_t w, h;
  tft.setFont(&FreeSansBold9pt7b);
  tft.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  tft.setFont(nullptr);
  const int y = m - y1 - h / 2;
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if (dx || dy) textMitte(s, cx + dx, y + dy, &FreeSansBold9pt7b, ST77XX_BLACK);
  textMitte(s, cx, y, &FreeSansBold9pt7b, ST77XX_WHITE);
}

// Progress bar with remaining time, or briefly the volume
static void drawBar() {
  int fill;
  if (volMode()) fill = BAR_W * vol / 12;
  else {
    uint16_t len = trackCount && trackLen[cur] ? trackLen[cur] : 1;
    fill = trackCount ? BAR_W - (int)((uint32_t)BAR_W * rest / len) : 0;
  }
  tft.fillRect(BAR_X, BAR_Y, BAR_W, BAR_H, ST77XX_BLACK);
  tft.fillRoundRect(BAR_X, BAR_Y, BAR_W, BAR_H, BAR_R, C_BAR_BG);
  if (fill > 2)
    tft.fillRoundRect(BAR_X, BAR_Y, fill, BAR_H, BAR_R, volMode() ? C_VOL_FG : C_BAR_FG);
  char s[8];
  zeitText(s, sizeof(s));
  const int m = BAR_Y + BAR_H / 2;
  if (volMode()) {
    const int x = MITTE_X - 26;
    tft.fillRect(x - 1, m - 5, 8, 11, ST77XX_BLACK);
    tft.fillTriangle(x + 1, m, x + 14, m - 10, x + 14, m + 10, ST77XX_BLACK);
    tft.fillRect(x, m - 4, 6, 9, ST77XX_WHITE);
    tft.fillTriangle(x + 3, m, x + 13, m - 8, x + 13, m + 8, ST77XX_WHITE);
    textRand(s, MITTE_X + 10, m);
  } else {
    textRand(s, MITTE_X, m);
  }
}

// force: redraw even without a change
static void drawTime(bool force = false) {
  static char letzte[8] = "";
  char s[8];
  zeitText(s, sizeof(s));
  if (!force && strcmp(s, letzte) == 0) return;
  strncpy(letzte, s, sizeof(letzte) - 1);
  drawBar();
}

static void drawFoot() {}

static void drawAll() {
  drawCover();
  drawBar();
  drawTime(true);
  drawFoot();
  drawPlayIcon();
}

// ---- Backlight
// Dim first, then put the panel to sleep. Wake: draw first, then fade in.
static uint8_t blkWert = 0;

static void blkSetzen(uint8_t wert) {
  blkWert = wert;
  ledcWrite(BLK_KANAL, wert);
}

static void blkBlende(uint8_t ziel) {
  tft.zeigen();
  int schritt = (ziel > blkWert) ? 15 : -15;
  int w = blkWert;
  while ((schritt > 0 && w < ziel) || (schritt < 0 && w > ziel)) {
    w += schritt;
    if (w > ziel && schritt > 0) w = ziel;
    if (w < ziel && schritt < 0) w = ziel;
    blkSetzen((uint8_t)w);
    delay(8);
  }
  blkSetzen(ziel);
}

// the panel needs 120 ms after waking
static void panelWecken() {
  tft.enableSleep(false);
  delay(120);
}

// ruhe: darkened by quiet mode, sleep mode stays active
static void displayAus(bool ruhe = false) {
  animStop();
  if (!ruhe) schlafModus = false;
  if (anzeige == ANZ_AUS) return;
  blkBlende(0);
  tft.fillScreen(ST77XX_BLACK);
  tft.zeigen();
  tft.enableSleep(true);
  anzeige = ANZ_AUS;
  nfcEin  = false;
  ruheDunkel = ruhe;
}

// Sleep mode: dimmed; the box stops at the end of the track
#define BLK_SCHLAF 40
static void schlafSetzen(bool an) {
  if (an == schlafModus) return;
  schlafModus = an;
  blitz(0xFF6A00);
  logbuch.printf("Sleep mode %s\n", an ? "on" : "off");
  if (anzeige == ANZ_PLAYER) { drawCover(); blkBlende(an ? BLK_SCHLAF : BLK_HELL); }
}

// Show the player. Every input goes through here and resets the idle timer.
static void zeigePlayer() {
  if (ruheModus && stillTiefe && anzeige == ANZ_AUS) return;
  if ((lampeAn || stimmung() || anzeige == ANZ_NEU) && stillTiefe) return;
  animStop();
  aktivSeit = millis();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) ruheDunkel = false;
  if (anzeige != ANZ_PLAYER) {
    if (wecken) panelWecken();
    anzeige = ANZ_PLAYER;
    tft.fillScreen(ST77XX_BLACK);
    drawIcons();
  }
  drawAll();
  if (wecken) blkBlende(schlafModus ? BLK_SCHLAF : BLK_HELL);
}

// Volume lock from the web page, until restart
static bool volGesperrt = false;

// Set the volume within the limit. True if it changed.
static bool volSetzen(int neu) {
  if (neu < 0) neu = 0;
  if (neu > cfg.volMax) neu = cfg.volMax;
  bool anders = neu != vol;
  vol = neu;
  volShown = millis();
  lichtVol = vol;
  lichtVolBis = volShown + 1400;
  if (anzeige == ANZ_PLAYER) { drawBar(); drawTime(true); }
  return anders;
}

// Start or pause. False if playback is locked.
static bool playToggle() {
  if (!trackCount) { blitz(BLITZ_FEHLER); return false; }
  if (zustand == LAEUFT) {
    zustand = PAUSE;
    statSpeichern(true);
  } else {
    if (sperreAktiv) { blitz(BLITZ_FEHLER); return false; }
    zustand = LAEUFT;
  }
  zeigePlayer();
  return true;
}

// ---- SD and NFC

// Read the tracks of a folder, sorted by name
static void ladeTitel(const char *pfad) {
  wegmarke("album: read tracks");
  trackCount = 0;
  File dir = SD.open(pfad);
  while (dir && trackCount < TRACK_MAX) {
    File e = dir.openNextFile();
    if (!e) break;
    const char *n = e.name();
    const char *p = strrchr(n, '.');
    if (!e.isDirectory() && p && strcasecmp(p, ".mp3") == 0) {
      uint8_t i = trackCount;
      while (i > 0 && strcasecmp(n, trackName[i - 1]) < 0) {
        strcpy(trackName[i], trackName[i - 1]);
        trackLen[i] = trackLen[i - 1];
        i--;
      }
      strncpy(trackName[i], n, sizeof(trackName[0]) - 1);
      trackName[i][sizeof(trackName[0]) - 1] = 0;
      // estimate from the file size, the decoder gives the real length later
      uint16_t len = e.size() / 16000;
      trackLen[i] = len < 10 ? 10 : len;
      trackCount++;
    }
    e.close();
  }
  int mehr = 0;
  while (dir && trackCount == TRACK_MAX) {
    File e = dir.openNextFile();
    if (!e) break;
    const char *p = strrchr(e.name(), '.');
    if (!e.isDirectory() && p && strcasecmp(p, ".mp3") == 0) mehr++;
    e.close();
  }
  if (mehr) logbuch.printf("WARNING: %s has %d tracks too many, the box reads only %d (TRACK_MAX)\n", pfad, mehr, TRACK_MAX);
  if (dir) dir.close();
  wegmarke("album: list");
  for (uint8_t i = 0; i < trackCount; i++)
    logbuch.printf("  %d: %s  approx. %d s\n", i + 1, trackName[i], trackLen[i]);
}

// Change album
static void ladeAlbum(uint8_t idx) {
  if (idx >= albumCount) return;
  albumCur = idx;
  albumSeit = millis();
  char pfad[10];
  snprintf(pfad, sizeof(pfad), "/%s", albumDir[idx]);
  logbuch.printf("Album %s:\n", albumDir[idx]);
  playerLesen(albumDir[idx]);
  ladeTitel(pfad);
  cur = 0;
  rest = trackCount ? trackLen[0] : 0;
  zustand = BEREIT;
  stelleHolen();
}

// Find album folders A0001..A9999, sorted
static void albenSuchen() {
  albumCount = 0;
  File root = SD.open("/");
  int mehr = 0;
  while (root) {
    File e = root.openNextFile();
    if (!e) break;
    const char *n = e.name();
    if (e.isDirectory() && strlen(n) == 5 && n[0] == 'A' &&
        isdigit(n[1]) && isdigit(n[2]) && isdigit(n[3]) && isdigit(n[4])) {
      if (albumCount >= ALBUM_MAX) { mehr++; e.close(); continue; }
      uint8_t i = albumCount;
      while (i > 0 && strcmp(n, albumDir[i - 1]) < 0) {
        strcpy(albumDir[i], albumDir[i - 1]);
        i--;
      }
      strcpy(albumDir[i], n);
      albumCount++;
    }
    e.close();
  }
  if (root) root.close();
  logbuch.printf("SD: %d albums found\n", albumCount);
  if (mehr) logbuch.printf("WARNING: %d albums too many on the card, the box reads only %d (ALBUM_MAX)\n", mehr, ALBUM_MAX);
}

static void sdBegin() {
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  // try fast first, then slower
  if (!SD.begin(PIN_SD_CS, SPI, 20000000)) {
    logbuch.println("SD: 20 MHz failed, trying 4 MHz");
    if (!SD.begin(PIN_SD_CS, SPI, 4000000)) {
      logbuch.println("SD: no card");
      return;
    }
  }
  sdOk = true;
  logbuch.printf("SD: %u MB, %u MB free\n", (unsigned)(SD.totalBytes() >> 20),
                 (unsigned)((SD.totalBytes() - SD.usedBytes()) >> 20));

  albenSuchen();
  if (albumCount) {
    ladeAlbum(0);
  } else {
    logbuch.println("SD: no album folders, reading the root folder");
    ladeTitel("/");                        // cards without folders still work
  }
  logbuch.printf("SD: %d tracks loaded\n", trackCount);
}

// One line for the card log
static void nfcLogAdd(const char *txt) {
  NfcLogEintrag &e = nfcLog[nfcLogNext];
  struct tm t;
  if (zeitLokal(&t)) snprintf(e.zeit, sizeof(e.zeit), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
  else               snprintf(e.zeit, sizeof(e.zeit), "%lus", (unsigned long)(millis() / 1000UL));
  strncpy(e.txt, txt, sizeof(e.txt) - 1);
  e.txt[sizeof(e.txt) - 1] = 0;
  nfcLogNext = (nfcLogNext + 1) % NFCLOG_MAX;
  if (nfcLogAnz < NFCLOG_MAX) nfcLogAnz++;
  nfcLogVersion++;
  logbuch.printf("NFC log %s %s\n", e.zeit, e.txt);
}

// The reader has its own task on core 0: one poll takes up to 90 ms.
// It only reports events, nfcUpdate() decides.
#define NFC_TAKT_MS   100      // pause between two polls
#define NFC_WEG_ZAHL  3        // this many empty polls = card gone
#define NFC_NEU_ZAHL  120      // this many empty polls = restart the reader

enum NfcArt : uint8_t { NFC_LESER, NFC_STUMM, NFC_KARTE, NFC_WEG };
struct NfcPost { NfcArt art; char uid[16]; bool web; };
static QueueHandle_t nfcQ = nullptr;
static volatile bool nfcHalt = false;

static void nfcMelde(NfcArt art, const char *uid = "", bool web = false) {
  NfcPost p = { art, "", web };
  strncpy(p.uid, uid, sizeof(p.uid) - 1);
  xQueueSend(nfcQ, &p, 0);
}

// Connect or wake, false = no answer
static bool nfcAufsetzen() {
  while (Serial1.available()) Serial1.read();
  nfc.wakeup();
  nfcVersion = nfc.getFirmwareVersion();
  if (!nfcVersion) { delay(100); nfcVersion = nfc.getFirmwareVersion(); }
  if (!nfcVersion) return false;
  nfcSamOk = nfc.SAMConfig();
  // Limit the retries: otherwise the PN532 answers late and gets out of step.
  nfc.setPassiveActivationRetries(0x02);
  return true;
}

// A detected card stays silent until it loses power, so switch the RF field off before each search.
static void nfcFeldAus() {
  uint8_t cmd[] = { 0x32, 0x01, 0x00 };  // RFConfiguration, RF field off
  while (Serial1.available()) Serial1.read();
  nfc.sendCommandCheckAck(cmd, sizeof(cmd));
  delay(12);
  while (Serial1.available()) Serial1.read();
}

static void nfcTask(void *) {
  Serial1.begin(115200, SERIAL_8N1, PIN_NFC_RX, PIN_NFC_TX);
  delay(50);
  nfc.begin();
  // Missing bytes would block for a full second. 60 ms is plenty at 115200 baud.
  Serial1.setTimeout(60);

  bool     liegt = false, gemeldet = false;
  char     letzte[16] = "";
  uint16_t leer = 0;
  for (;;) {
    if (nfcHalt) { nfcFeldAus(); nfcHalt = false; vTaskDelete(nullptr); }
    if (!nfcOk) {
      nfcOk = nfcAufsetzen();
      if (nfcOk || !gemeldet) nfcMelde(nfcOk ? NFC_LESER : NFC_STUMM);
      gemeldet = true;
      leer = 0;
      if (!nfcOk) { delay(3000); continue; }
    }

    nfcFeldAus();
    uint8_t  uid[7] = {0}, len = 0;
    uint32_t t0 = millis();
    bool     da = nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &len, 120);
    nfcMsLetzt = millis() - t0;
    if (nfcMsLetzt > nfcMsMax) nfcMsMax = nfcMsLetzt;
    nfcAbfragen++;

    if (da) {
      leer = 0;
      nfcLesungen++;
      nfcUidZeit = millis();
      char txt[16] = "";
      for (uint8_t i = 0; i < len && i < 7; i++) sprintf(txt + 2 * i, "%02X", uid[i]);
      if (!liegt || strcmp(txt, letzte) != 0) nfcMelde(NFC_KARTE, txt);
      strcpy(letzte, txt);
      liegt = true;
    } else {
      // The PN532 sometimes misses a card, so only several empty polls count.
      leer++;
      if (liegt && leer >= NFC_WEG_ZAHL) { liegt = false; nfcMelde(NFC_WEG); }
      if (leer >= NFC_NEU_ZAHL) {
        leer = 0;
        nfcNeustarts++;
        nfcOk = nfcAufsetzen();
        if (!nfcOk) nfcMelde(NFC_STUMM);
      }
    }
    delay(NFC_TAKT_MS);
  }
}

static void nfcBegin() {
  nfcQ = xQueueCreate(8, sizeof(NfcPost));
  xTaskCreatePinnedToCore(nfcTask, "nfc", 6144, nullptr, 1, nullptr, 0);
}

// New card: control cards open their game or mode, all others play music
// Unknown card: show its number
static void zeigeNeu() {
  animStop();
  const bool wecken = anzeige == ANZ_AUS;
  if (wecken) panelWecken();
  tft.lupeAus();
  anzeige = ANZ_NEU;
  aktivSeit = millis();
  const uint16_t gelb = 0xFE06, grau = 0x9515;
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRoundRect(84, 34, 72, 72, 16, 0x1927);
  tft.drawRoundRect(84, 34, 72, 72, 16, gelb);
  for (int r = 10; r <= 26; r += 8)
    for (int a = -48; a <= 48; a += 1) {
      const float w = a * PI / 180;
      tft.fillRect(106 + (int)(r * cosf(w)), 69 + (int)(r * sinf(w)), 3, 3, gelb);
    }
  tft.fillCircle(105, 70, 5, gelb);
  textMitte("New card", MITTE_X, 146, &FreeSansBold18pt7b, ST77XX_WHITE);
  textMitte(nfcUidTxt, MITTE_X, 176, &FreeSansBold9pt7b, gelb);
  textMitte("Set it up on", MITTE_X, 212, &FreeSansBold9pt7b, grau);
  textMitte("the web page", MITTE_X, 234, &FreeSansBold9pt7b, grau);
  if (wecken) blkBlende(BLK_HELL);
}

static void nfcKarte() {
  char zeile[20];
  uint8_t art = kartenArt(nfcUidTxt);
  if (debugAn) {
    nfcEin = !nfcEin;
    snprintf(zeile, sizeof(zeile), "%s %s", nfcUidTxt, nfcEin ? "on" : "off");
    nfcLogAdd(zeile);
    return;
  }
  if (anzeige == ANZ_LAVA && art != KARTE_LAVA) anzeige = ANZ_IDLE;
  if (anzeige == ANZ_FEUER && art != KARTE_FEUER) anzeige = ANZ_IDLE;
  if (anzeige == ANZ_NEU) anzeige = ANZ_IDLE;
  if (!karteBekannt(nfcUidTxt)) {
    snprintf(zeile, sizeof(zeile), "%.14s new", nfcUidTxt);
    nfcLogAdd(zeile);
    if (imSpiel()) blitz(BLITZ_FEHLER); else zeigeNeu();
    return;
  }
  if (art != KARTE_MUSIK) {
    snprintf(zeile, sizeof(zeile), "%.12s %s", nfcUidTxt, KARTEN_NAME[art]);
    nfcLogAdd(zeile);
    if (art == KARTE_SPIEL) { if (anzeige != ANZ_SPIEL) zeigeSpiel(); }
    if (art == KARTE_WETTER) { if (anzeige == ANZ_IDLE) zeigePlayer(); else zeigeWetter(); }
    if (art == KARTE_RENNEN) { if (anzeige != ANZ_RENNEN && anzeige != ANZ_COCKPIT) zeigeRennen(); }     // the cockpit race is started on its panel
    if (art == KARTE_BURG) { if (anzeige != ANZ_BURG) zeigeBurg(); }
    if (art == KARTE_STEINE) { if (anzeige != ANZ_STEINE) zeigeSteine(); }
    if (art == KARTE_LAVA) { if (anzeige != ANZ_LAVA) zeigeLava(); }
    if (art == KARTE_FEUER) { if (anzeige != ANZ_FEUER) zeigeFeuer(); }
    if (art == KARTE_PINBALL) { if (anzeige != ANZ_PINBALL) zeigePinball(); }
    if (art == KARTE_BREAKOUT) { if (anzeige != ANZ_BREAKOUT) zeigeBreakout(); }
    if (art == KARTE_MONSTER) { if (anzeige != ANZ_MONSTER) zeigeMonster(); }
    if (art == KARTE_FAHRRAD) { if (anzeige != ANZ_FAHRRAD && anzeige != ANZ_BMX) zeigeFahrrad(); }      // BMX is started on its panel
    return;
  }
  musikMerken();
  nfcEin = true;
  snprintf(zeile, sizeof(zeile), "%s on", nfcUidTxt);
  nfcLogAdd(zeile);
  uint32_t reihe = figurAlben(nfcUidTxt);
  if (reihe && albumCount && !albumInReihe(albumCur, reihe)) {
    int ziel = -1;                         // last album of this figure ...
    for (int s = 0; s < ALBUM_MAX && ziel < 0; s++)
      for (int i = 0; i < albumCount; i++)
        if (stellen.s[s].album[0] && !strncmp(stellen.s[s].album, albumDir[i], 7) && albumInReihe(i, reihe)) { ziel = i; break; }
    for (int i = 0; i < albumCount && ziel < 0; i++) if (albumInReihe(i, reihe)) ziel = i;   // ... else the first
    if (ziel >= 0) {
      if (zustand == LAEUFT) statSpeichern(true);
      stelleMerken();
      ladeAlbum(ziel);
      logbuch.printf("Figure %s: Album %s\n", nfcUidTxt, albumDir[ziel]);
    }
  }
  bool darf = trackCount && !sperreAktiv;
  if (!darf) blitz(BLITZ_FEHLER);
  if (darf) zustand = LAEUFT;
  zeigePlayer();
}

static void nfcUpdate() {
  NfcPost p;
  while (xQueueReceive(nfcQ, &p, 0) == pdTRUE) {
    char z[20];
    Still still(p.web);
    switch (p.art) {
      case NFC_LESER:
        snprintf(z, sizeof(z), "Reader V%d.%d", (int)((nfcVersion >> 16) & 0xFF), (int)((nfcVersion >> 8) & 0xFF));
        nfcLogAdd(z);
        break;
      case NFC_STUMM:
        nfcLogAdd("Reader silent");
        break;
      case NFC_WEG:
        if (nfcWeb && !p.web) break;
        nfcLiegtAuf = nfcWeb = false;
        nfcLogAdd("Card removed");
        // Music card removed: pause. Everything else: standby
        if (!debugAn && kartenArt(nfcUidTxt) == KARTE_MUSIK && karteBekannt(nfcUidTxt)) {
          if (animModus == ANIM_EIN) animSofortEnde();
          if (zustand == LAEUFT) {
            zustand = PAUSE;
            statSpeichern(true);
            if (anzeige == ANZ_PLAYER) zeigePlayer();
          }
        }
        if (anzeige == ANZ_NEU || (anzeige == ANZ_LAVA && kartenArt(nfcUidTxt) == KARTE_LAVA) ||
            (anzeige == ANZ_FEUER && kartenArt(nfcUidTxt) == KARTE_FEUER)) inStandby();
        if (!debugAn && ((tafelSpiel() && ((kartenArt(nfcUidTxt) >= KARTE_RENNEN && kartenArt(nfcUidTxt) <= KARTE_STEINE) || kartenArt(nfcUidTxt) >= KARTE_PINBALL)) ||
                         (anzeige == ANZ_SPIEL  && kartenArt(nfcUidTxt) == KARTE_SPIEL))) spielKarteWeg();
        break;
      case NFC_KARTE:
        nfcWeb = p.web && !(nfcLiegtAuf && !nfcWeb && !strcmp(nfcUidTxt, p.uid));
        nfcLiegtAuf = true;
        strncpy(nfcUidTxt, p.uid, sizeof(nfcUidTxt) - 1);
        if (animLaeuft()) break;
        nfcFlanken++;
        if (!p.web) bedientSeit = millis();
        blitz(BLITZ_OK);
        nfcKarte();
        break;
    }
  }
}

// ---- Sound
// The decoder runs in its own task on core 0, always access it under audioMux.
// Buttons, cards and web only set the state; audioSync() makes the decoder follow.
static Audio            *audio    = nullptr;
static SemaphoreHandle_t audioMux = nullptr;
static int8_t   audioTrack    = -1;       // track loaded in the decoder, -1 = none
#define TON_START -2
static uint8_t  audioAlbum    = 0;
static bool     audioPausiert = false;
static uint8_t  audioVol      = 255;
static uint8_t  audioFehler   = 0;
static volatile bool audioFertig = false;
static char     audioInfo[64] = "";

// Library callbacks, run in the audio task
void audio_eof_mp3(const char *) { audioFertig = true; }
void audio_info(const char *s) {
  strncpy(audioInfo, s, sizeof(audioInfo) - 1);
  audioInfo[sizeof(audioInfo) - 1] = 0;
  static uint32_t zuletzt = 0;
  if ((strstr(s, "rror") || strstr(s, "not found") || strstr(s, "ail")) && millis() - zuletzt > 5000) {
    zuletzt = millis();
    logbuch.printf("Audio message: %.80s\n", s);
  }
}

#include "klang.h"
static void audioTask(void *) {
  for (;;) {
    xSemaphoreTake(audioMux, portMAX_DELAY);
    bool aktiv = audioTrack != -1 && !audioPausiert;
    tonWeiter(aktiv, aktiv && audio->isRunning(), audio->getSampleRate(), vol);
    if (aktiv) audio->loop();
    xSemaphoreGive(audioMux);
    vTaskDelay(pdMS_TO_TICKS(aktiv ? 1 : klangAn ? 3 : 20));
  }
}

static void audioBegin() {
  audioMux = xSemaphoreCreateMutex();
  audio = new Audio();
  if (!tonTreiber()) logbuch.println("Audio: driver missing");
  if (!audio->setPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT)) {
    logbuch.println("Audio: cannot set the I2S pins");
    delete audio; audio = nullptr;
    return;
  }
  audio->forceMono(true);
  audio->setVolumeSteps(12);
  audio->setVolume(vol);
  audioVol = vol;
  xTaskCreatePinnedToCore(audioTask, "audio", 8192, nullptr, 3, nullptr, 0);
  logbuch.println("Audio: ready");
}

static void audioStop() {
  if (!audio || audioTrack == -1) return;
  xSemaphoreTake(audioMux, portMAX_DELAY);
  audio->stopSong();
  audioTrack = -1;
  audioPausiert = false;
  audioFertig = false;
  xSemaphoreGive(audioMux);
}

// Play a sound from /system once; the music resumes afterwards
static const char *tonJetzt = "";
static void tonSpielen(const char *pfad) {
  if (!audio || !sdOk || !SD.exists(pfad)) return;
  bool folge = audioTrack >= 0;
  if (folge) stelleMerken();
  xSemaphoreTake(audioMux, portMAX_DELAY);
  audio->stopSong();
  audioFertig = false;
  bool ok = audio->connecttoFS(SD, pfad);
  tonNeu();
  audioTrack    = ok ? TON_START : -1;
  tonJetzt      = pfad;
  audioPausiert = false;
  xSemaphoreGive(audioMux);
  if (folge) stelleHolen();
  if (!ok) logbuch.printf("Sound %s: ERROR\n", pfad);
}
static bool tonLaeuft(const char *pfad) { return audioTrack == TON_START && !strcmp(tonJetzt, pfad); }
static void tonStop() { if (audioTrack == TON_START) audioStop(); }

// Short effects mixed into the running file (22050 Hz only)
enum EffektArt : uint8_t { EFF_KEINER, EFF_LEGEN, EFF_REIHE, EFF_VIER, EFF_STUFE };
static volatile uint8_t effektNeu = EFF_KEINER;
static void effekt(uint8_t art) { effektNeu = art; }
void audio_process_i2s(int16_t *b, uint16_t n, uint8_t bits, uint8_t kanaele, bool *weiter) {
  static const uint16_t HZ[5][6] = { { 0 }, { 150, 95 }, { 523, 659, 784 }, { 523, 659, 784, 1047, 1319, 1568 }, { 784, 988, 1175 } };
  static const uint16_t MS[5] = { 0, 35, 75, 90, 80 };
  static uint8_t  art = EFF_KEINER;
  static uint32_t pos = 0, phase = 0;
  *weiter = true;
  if (player.art && audioTrack >= 0 && bits == 16) {
    player.laut = audioVol;
    player.hoere(b, n, audio->getSampleRate());
  }
  if (audioTrack == TON_START && anzeige == ANZ_FEUER && bits == 16) knack.hoere(b, n, kanaele, audio->getSampleRate(), millis());
  if (effektNeu) { art = effektNeu; effektNeu = EFF_KEINER; pos = phase = 0; }
  if (!art) return;
  if (bits != 16 || audioTrack != TON_START) { art = EFF_KEINER; return; }
  const uint32_t lang = MS[art] * 22050UL / 1000;
  const int32_t  laut = 11000L * vol * vol / 144;
  for (int i = 0; i < n * kanaele; i += 2) {
    uint32_t t = pos / lang, s = pos % lang;
    if (t >= 6 || !HZ[art][t]) { art = EFF_KEINER; return; }
    phase += HZ[art][t] * 194783UL;                          // 2^32 / 22050
    int32_t dreieck = (int32_t)(phase >> 16) - 32768;
    dreieck = (dreieck < 0 ? -dreieck : dreieck) * 2 - 32768;
    int32_t h = s < 60 ? s * 1000 / 60 : 1000 - 600 * s / lang;
    int32_t w = b[i] * 6 / 10 + dreieck * laut / 32768 * h / 1000;
    b[i] = b[i + 1] = constrain(w, -32768, 32767);
    pos++;
  }
}
static void startTon() { tonSpielen(START_TON); }

// Start track n of the current album
static bool audioSpiele(uint8_t n) {
  if (!audio || n >= trackCount) return false;
  char pfad[96];
  if (albumCount) snprintf(pfad, sizeof(pfad), "/%s/%s", albumDir[albumCur], trackName[n]);
  else            snprintf(pfad, sizeof(pfad), "/%s", trackName[n]);
  wegmarke("audio: start");
  xSemaphoreTake(audioMux, portMAX_DELAY);
  audio->stopSong();
  audioFertig = false;
  int32_t ab = (weiterTitel == (int8_t)n && weiterPos) ? (int32_t)weiterPos : -1;
  weiterTitel = -1;
  bool ok = audio->connecttoFS(SD, pfad, ab);
  tonNeu();
  audioTrack    = ok ? (int8_t)n : -1;
  audioAlbum    = albumCur;
  audioPausiert = false;
  xSemaphoreGive(audioMux);
  posSek   = ab > 0 ? weiterSek : 0;
  posTitel = audioTrack;
  posAlbum = albumCur;
  if (ab > 0) logbuch.printf("Audio: %s from byte %ld %s\n", pfad, (long)ab, ok ? "playing" : "ERROR");
  else        logbuch.printf("Audio: %s %s\n", pfad, ok ? "playing" : "ERROR");
  return ok;
}

static void audioPause(bool p) {
  if (!audio || audioTrack < 0 || p == audioPausiert) return;
  xSemaphoreTake(audioMux, portMAX_DELAY);
  audio->pauseResume();
  tonNeu();
  audioPausiert = p;
  xSemaphoreGive(audioMux);
}

// Make the decoder follow the state
static void audioSync() {
  if (!audio) return;
  Still still;
  if (audioFertig) {
    audioFertig = false;
    audioTrack  = -1;
    if (zustand == LAEUFT && schlafModus) {   // sleep mode: stop after this track
      cur = (cur + 1) % trackCount;
      weiterTitel = -1;
      rest = trackLen[cur];
      zustand = BEREIT;
      logbuch.println("Sleep mode: track finished, the box goes dark");
      displayAus();
      return;
    }
    if (zustand == LAEUFT) nextTrack();
    return;
  }
  if (vol != audioVol) {
    xSemaphoreTake(audioMux, portMAX_DELAY);
    audio->setVolume(vol);
    xSemaphoreGive(audioMux);
    audioVol = vol;
  }
  if (audioTrack == TON_START && zustand != LAEUFT) return;
  if (zustand == LAEUFT) {
    if (audioTrack != cur || audioAlbum != albumCur) {
      if (audioSpiele(cur)) {
        audioFehler = 0;
      } else if (++audioFehler >= trackCount) {
        audioFehler = 0;
        audioStop();
        zustand = BEREIT;
        zeigePlayer();
      } else {
        nextTrack();                       // skip this track
      }
    } else {
      audioPause(false);
    }
  } else if (zustand == PAUSE) {
    audioPause(true);
  } else if (audioTrack >= 0) {
    audioStop();
  }
}

// Every second: remaining time from the decoder
static void audioZeit() {
  if (!audio || audioTrack < 0) return;
  xSemaphoreTake(audioMux, portMAX_DELAY);
  uint32_t pos   = audio->getAudioCurrentTime();
  uint32_t dauer = audio->getAudioFileDuration();
  xSemaphoreGive(audioMux);
  if (dauer && dauer < 65535 && dauer != trackLen[cur]) trackLen[cur] = dauer;
  rest = pos < trackLen[cur] ? trackLen[cur] - pos : 0;
  posSek = pos < 65535 ? pos : 65535;
  posTitel = audioTrack;
  posAlbum = audioAlbum;
}

// ---- Resume
static const char *stelleName() { return albumCount ? albumDir[albumCur] : ""; }

// Move an album to the front; neu = shift all back by one
static Stelle &stelleSlot(const char *name) {
  int i = 0;
  while (i < ALBUM_MAX - 1 && strncmp(stellen.s[i].album, name, 7) != 0) i++;
  if (strncmp(stellen.s[i].album, name, 7) != 0) {
    i = ALBUM_MAX - 1;
    memset(&stellen.s[i], 0, sizeof(Stelle));
    strncpy(stellen.s[i].album, name, 7);
  }
  if (i) {
    Stelle t = stellen.s[i];
    memmove(&stellen.s[1], &stellen.s[0], i * sizeof(Stelle));
    stellen.s[0] = t;
  }
  return stellen.s[0];
}

// Store current track and position (RAM only)
static void stelleMerken() {
  if (!trackCount) return;
  uint8_t  titel = cur;
  uint32_t pos = 0;
  uint16_t sek = 0;
  if (weiterTitel == (int8_t)cur) {
    pos = weiterPos;
    sek = weiterSek;
  } else if (audio && audioTrack == (int8_t)cur && audioAlbum == albumCur) {
    xSemaphoreTake(audioMux, portMAX_DELAY);
    uint32_t fp = audio->getFilePos(), puf = audio->inBufferFilled();
    sek = audio->getAudioCurrentTime();
    xSemaphoreGive(audioMux);
    pos = fp > puf ? fp - puf : 0;
  }
  bool vorn = strncmp(stellen.s[0].album, stelleName(), 7) == 0;
  Stelle &st = stelleSlot(stelleName());
  if (!vorn || st.titel != titel || st.pos != pos) {
    st.titel = titel;
    st.pos   = pos;
    st.sek   = sek;
    stellenDirty = true;
  }
}

static void stellenSchreiben() {
  stellen.ver = STELLEN_VER;
  nvs.putBytes("stelle", &stellen, sizeof(stellen));
  stellenDirty = false;
  stellenGespeichert = millis();
}

// Save every minute while playing, 3 s after a pause or change
static void stellenPflegen() {
  stelleMerken();
  if (!stellenDirty) return;
  uint32_t seit = millis() - stellenGespeichert;
  if (seit >= 60000 || (zustand != LAEUFT && seit >= 3000)) stellenSchreiben();
}

// After loading an album: continue where it was
static void stelleHolen() {
  weiterTitel = -1;
  for (int i = 0; i < ALBUM_MAX; i++) {
    const Stelle &st = stellen.s[i];
    if (strncmp(st.album, stelleName(), 7) != 0) continue;
    if (st.titel >= trackCount) return;
    cur = st.titel;
    rest = trackLen[cur] > st.sek ? trackLen[cur] - st.sek : 0;
    if (st.pos) { weiterTitel = cur; weiterPos = st.pos; weiterSek = st.sek; }
    return;
  }
}

// Seek in the loaded track, also while paused
#define SPUL_SEK 15
static void audioSpulen(int sek) {
  if (!audio || audioTrack < 0 || audioTrack != cur) return;
  xSemaphoreTake(audioMux, portMAX_DELAY);
  bool ok = audio->setTimeOffset(sek);
  tonNeu();
  xSemaphoreGive(audioMux);
  if (!ok) return;
  int32_t r = (int32_t)rest - sek;
  rest = r < 0 ? 0 : r > (int32_t)trackLen[cur] ? trackLen[cur] : r;
  spulHell = sek < 0 ? -1 : 1;
  spulSeit = millis();
  lichtSpul = spulHell;
  lichtSpulSeit = spulSeit;
  drawCover();
  drawTime();
  drawBar();
}

// ---- Navigation
static void nextTrack() {
  if (!trackCount) return;
  cur = (cur + 1) % trackCount;
  weiterTitel = -1;
  rest = trackLen[cur];
  if (zustand == PAUSE) zustand = BEREIT;
  zeigePlayer();
}

// Back: restart the track, or the previous one within the first 5 s
static void prevTrack() {
  if (!trackCount) return;
  weiterTitel = -1;
  if (zustand != BEREIT && trackLen[cur] > rest + 5) audioStop();
  else cur = (cur + trackCount - 1) % trackCount;
  rest = trackLen[cur];
  if (zustand == PAUSE) zustand = BEREIT;
  zeigePlayer();
}

// Previous or next album
// With a figure on, only its albums count (0 = all)
static uint32_t figurReihe() {
  return nfcLiegtAuf && !debugAn && kartenArt(nfcUidTxt) == KARTE_MUSIK ? figurAlben(nfcUidTxt) : 0;
}

// Load another album; keeps playing if it was
static void albumNehmen(int ziel) {
  if (ziel != albumCur) {
    bool lief = zustand == LAEUFT;
    if (lief) statSpeichern(true);
    stelleMerken();
    ladeAlbum(ziel);
    if (lief && trackCount && !sperreAktiv) zustand = LAEUFT;
  }
  zeigePlayer();
}

static void albumWechsel(int richtung) {
  if (albumCount < 2) return;
  uint32_t reihe = figurReihe();
  int ziel = albumCur;
  for (int k = 1; k < albumCount; k++) {
    int i = (albumCur + albumCount + richtung * k) % albumCount;
    if (!reihe || albumInReihe(i, reihe)) { ziel = i; break; }
  }
  if (ziel == albumCur) return;
  albumNehmen(ziel);
}

// Selection screen: albums in yellow, tracks in blue. More circles = smaller circles.
#define ALBEN_ZEIT_MS 20000
#define WAHL_RAND     8
#define WAHL_LUECKE   10
#define WAHL_JE_MAX   6
#define WAHL_REIHEN   7
static_assert((ALBUM_MAX + WAHL_JE_MAX - 1) / WAHL_JE_MAX + (TRACK_MAX + WAHL_JE_MAX - 1) / WAHL_JE_MAX <= WAHL_REIHEN,
              "ALBUM_MAX/TRACK_MAX: that many circles do not fit the picker, see wahlRaster");
static uint8_t albenIdx[ALBUM_MAX];
static int     albenN = 0;
static struct { int je, r, dx, dy, y0; } wahl;

// pick a grid that fits all circles
static void wahlRaster() {
  const int hoehe = LCD_H - 2 * WAHL_RAND - WAHL_LUECKE;
  for (int je = 4; je <= WAHL_JE_MAX; je++) {
    int dx = (LCD_B - 8) / je;                       // 58, 46, 38
    int r = (dx - 8) / 2;                            // 25, 19, 15
    int reihen = (albenN + je - 1) / je + (trackCount + je - 1) / je;
    int dy = min(dx, hoehe / reihen);
    if (dy >= 2 * r + 4 || je == WAHL_JE_MAX) {
      wahl = { je, r, dx, dy, (LCD_H - reihen * dy - WAHL_LUECKE) / 2 + dy / 2 };
      return;
    }
  }
}

// Center of circle k: gruppe 0 = albums, 1 = tracks
static void wahlPos(int gruppe, int k, int &x, int &y) {
  int n = gruppe ? trackCount : albenN;
  int r = k / wahl.je, j = k % wahl.je;
  int inReihe = min(wahl.je, n - r * wahl.je);
  int davor = gruppe ? (albenN + wahl.je - 1) / wahl.je : 0;
  x = MITTE_X + (2 * j - (inReihe - 1)) * wahl.dx / 2;
  y = wahl.y0 + (davor + r) * wahl.dy + (gruppe ? WAHL_LUECKE : 0);
}

static void wahlKreis(int gruppe, int k, bool jetzt) {
  int x, y;
  wahlPos(gruppe, k, x, y);
  char s[4];
  int nr = k + 1;
  if (!gruppe) { int an = albumNummer(albenIdx[k]); nr = an ? an : albenIdx[k] + 1; }
  snprintf(s, sizeof(s), "%d", nr);
  if (jetzt) tft.fillCircle(x, y, wahl.r + (wahl.r >= 20 ? 4 : 3), ST77XX_WHITE);
  tft.fillCircle(x, y, wahl.r, gruppe ? C_TITEL : C_BADGE);
  bool gross = wahl.r >= 19;
  textMitte(s, x, y + (gross ? 8 : 6), gross ? &FreeSansBold12pt7b : &FreeSansBold9pt7b,
            gruppe ? C_TITEL_TXT : C_BADGE_TXT);
}

static void zeigeAlben() {
  uint32_t reihe = figurReihe();
  albenN = 0;
  for (int i = 0; i < albumCount && albenN < ALBUM_MAX; i++)
    if (!reihe || albumInReihe(i, reihe)) albenIdx[albenN++] = i;
  if (albenN < 2 && trackCount < 2) return;
  animStop();
  anzeige = ANZ_ALBEN;
  aktivSeit = millis();
  wahlRaster();
  tft.fillScreen(ST77XX_BLACK);
  for (int k = 0; k < albenN; k++)     wahlKreis(0, k, albenIdx[k] == albumCur);
  for (int k = 0; k < trackCount; k++) wahlKreis(1, k, k == cur);
}

static void waehleTrack(uint8_t n);

static void albenTipp(int x, int y) {
  int gruppe = 0, treffer = -1, weit = (wahl.r + 6) * (wahl.r + 6) + 1;
  for (int g = 0; g < 2; g++) {
    int n = g ? trackCount : albenN;
    for (int k = 0; k < n; k++) {
      int cx, cy;
      wahlPos(g, k, cx, cy);
      int d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
      if (d < weit) { weit = d; treffer = k; gruppe = g; }
    }
  }
  if (treffer < 0)            zeigePlayer();
  else if (!gruppe)           albumNehmen(albenIdx[treffer]);
  else if (treffer == cur)    zeigePlayer();
  else                        waehleTrack(treffer);
}

// Select a track directly (web)
static void waehleTrack(uint8_t n) {
  if (n >= trackCount) return;
  cur = n;
  rest = trackLen[cur];
  weiterTitel = -1;
  if (zustand == PAUSE) zustand = BEREIT;
  if (zustand == LAEUFT && sperreAktiv) zustand = BEREIT;
  zeigePlayer();
}

// ---- Time
// NTP only. Before the first sync, time() is in 1970.
static bool zeitLokal(struct tm *t) {
  time_t jetzt = time(nullptr);
  if (jetzt < 1700000000) return false;
  localtime_r(&jetzt, t);
  return true;
}

static uint32_t datumHeute() {           // YYYYMMDD, 0 = no clock
  struct tm t;
  if (!zeitLokal(&t)) return 0;
  return (t.tm_year + 1900) * 10000UL + (t.tm_mon + 1) * 100UL + t.tm_mday;
}

// ---- Settings (NVS)
// Error text, or nullptr if all values are valid
static const char *cfgPruefen(Konfig &k) {
  k.ort[sizeof(k.ort) - 1] = 0;
  if (k.ver != KONFIG_VER)                          return "Version";
  if (!(k.lat >= -90.0f && k.lat <= 90.0f))        return "Latitude -90..90";
  if (!(k.lon >= -180.0f && k.lon <= 180.0f))      return "Longitude -180..180";
  if (k.idleSek > 3600)                             return "Weather display 0..3600 s";
  if (k.maxMin > 1440)                              return "Listening time 0..1440 min";
  if (k.volMax < 1 || k.volMax > 12)                return "Volume 1..12";
  if (k.ruheVon >= 1440 || k.ruheBis >= 1440)       return "Quiet hours 0..1439 min";
  return nullptr;
}

static void cfgSpeichern() {
  nvs.putBytes("cfg", &cfg, sizeof(cfg));
}

static void statSchreiben() {
  nvs.putBytes("stat", &statistik, sizeof(statistik));
  if (spielDirty) { nvs.putBytes("spielz", &spielZeit, sizeof(spielZeit)); nvs.putBytes("spielb", &spielBuch, sizeof(spielBuch)); spielDirty = false; }
  statDirty = false;
  statGespeichert = millis();
}

// Statistics to NVS: every 5 min, on pause at once, at most every 20 s
static void statSpeichern(bool sofort) {
  if (!statDirty) return;
  uint32_t seit = millis() - statGespeichert;
  if (!sofort && seit < 5UL * 60 * 1000) return;
  if (sofort && seit < 20000UL) return;
  statSchreiben();
}

static void nvsLaden() {
  nvs.begin("sr", false);
  Konfig k;
  if (nvs.getBytes("cfg", &k, sizeof(k)) == sizeof(k) && !cfgPruefen(k)) cfg = k;
  else logbuch.println("NVS: no settings, using defaults");

  Statistik s;
  if (nvs.getBytes("stat", &s, sizeof(s)) == sizeof(s) && s.ver == STAT_VER) statistik = s;
  else { memset(&statistik, 0, sizeof(statistik)); statistik.ver = STAT_VER; }
  if (vol > cfg.volMax) vol = cfg.volMax;

  SpielZeit z;
  if (nvs.isKey("spielz") && nvs.getBytes("spielz", &z, sizeof(z)) == sizeof(z) && z.ver == SPIELZ_VER) spielZeit = z;
  else { memset(&spielZeit, 0, sizeof(spielZeit)); spielZeit.ver = SPIELZ_VER; }
  uint8_t sb[sizeof(SpielBuch)];
  if (nvs.isKey("spielb")) spielBuchLesen(spielBuch, sb, nvs.getBytes("spielb", sb, sizeof(sb)));
  Limits l;
  if (nvs.isKey("cfg2") && nvs.getBytes("cfg2", &l, sizeof(l)) == sizeof(l) && l.ver == LIMIT_VER &&
      l.maxSpielMin <= 1440 && l.maxGesamtMin <= 1440) limits = l;
  ruheModus = nvs.getUChar("ruhe", 0) == 1;
  feuerTon = nvs.getUChar("feuerTon", 1) == 1;
  uint8_t la[6];                     // Lamp: color, effect, ring, dome
  if (nvs.isKey("lampe") && nvs.getBytes("lampe", la, sizeof(la)) == sizeof(la) && la[3] < LAMPE_EFFEKTE && (la[4] || la[5])) {
    for (int c = 0; c < 3; c++) lampeRgb[c] = la[c];
    lampeEffekt = la[3]; lampeRing = la[4]; lampeKuppel = la[5];
  }
  spielZuletzt = nvs.isKey("zuletzt") ? nvs.getUChar("zuletzt", 0) : 0;

  if (!nvs.isKey("karten") || nvs.getBytes("karten", karten, sizeof(karten)) != sizeof(karten))
    memset(karten, 0, sizeof(karten));
  if (!nvs.isKey("figuren") || nvs.getBytes("figuren", figuren, sizeof(figuren)) != sizeof(figuren))
    memset(figuren, 0, sizeof(figuren));
  if (nvs.getBytes("stelle", &stellen, sizeof(stellen)) != sizeof(stellen) || stellen.ver != STELLEN_VER)
    memset(&stellen, 0, sizeof(stellen));
}

// ---- Statistics
// Find or create the slot of an album; if full, the least played one goes
static int statAlbumSlot(const char *name) {
  int frei = -1, klein = 0;
  for (int i = 0; i < ALBUM_MAX; i++) {
    if (strcmp(statistik.albumName[i], name) == 0) return i;
    if (!statistik.albumName[i][0] && frei < 0) frei = i;
    if (statistik.albumSek[i] < statistik.albumSek[klein]) klein = i;
  }
  int s = frei >= 0 ? frei : klein;
  strncpy(statistik.albumName[s], name, sizeof(statistik.albumName[0]) - 1);
  statistik.albumName[s][sizeof(statistik.albumName[0]) - 1] = 0;
  statistik.albumSek[s] = 0;
  memset(statistik.titelSek[s], 0, sizeof(statistik.titelSek[s]));
  return s;
}

// Once per second while playing
static void statTick() {
  uint32_t d = datumHeute();
  if (!d) { sekOhneZeit++; return; }
  if (statistik.tag[0].datum != d) {            // new day
    memmove(&statistik.tag[1], &statistik.tag[0], sizeof(StatTag) * (STAT_TAGE - 1));
    statistik.tag[0].datum = d;
    statistik.tag[0].sek = 0;
  }
  statistik.tag[0].sek++;
  if (albumCount) {
    int s = statAlbumSlot(albumDir[albumCur]);
    statistik.albumSek[s]++;
    if (cur < TRACK_MAX) statistik.titelSek[s][cur]++;
  }
  statDirty = true;
}

static uint32_t heuteSek() {
  uint32_t d = datumHeute();
  if (!d) return sekOhneZeit;
  return statistik.tag[0].datum == d ? statistik.tag[0].sek : 0;
}

// Once per second while a game is open
static void spielTick() {
  spielZeit.gesamtSek++;
  uint32_t d = datumHeute();
  if (!d) { spielSekOhneZeit++; return; }
  if (spielZeit.tag[0].datum != d) {            // new day
    memmove(&spielZeit.tag[1], &spielZeit.tag[0], sizeof(StatTag) * (STAT_TAGE - 1));
    spielZeit.tag[0].datum = d;
    spielZeit.tag[0].sek = 0;
  }
  spielZeit.tag[0].sek++;
  spielDirty = true;
  statDirty = true;
}

static uint32_t spielHeuteSek() {
  uint32_t d = datumHeute();
  if (!d) return spielSekOhneZeit;
  return spielZeit.tag[0].datum == d ? spielZeit.tag[0].sek : 0;
}

// ---- Limits
static bool gesamtLimitErreicht() {
  return limits.maxGesamtMin && heuteSek() + spielHeuteSek() >= (uint32_t)limits.maxGesamtMin * 60;
}

// Games have their own daily limit. Quiet hours only stop playback.
static bool spielGesperrt() {
  return (limits.maxSpielMin && spielHeuteSek() >= (uint32_t)limits.maxSpielMin * 60) || gesamtLimitErreicht();
}

static uint8_t sperrGrund() {
  if (cfg.maxMin && heuteSek() >= (uint32_t)cfg.maxMin * 60) return SPERRE_TAG;
  if (gesamtLimitErreicht()) return SPERRE_TAG;
  if (cfg.ruheVon != cfg.ruheBis) {
    struct tm t;
    if (zeitLokal(&t)) {                   // no clock, no quiet hours
      int m = t.tm_hour * 60 + t.tm_min;
      bool drin = cfg.ruheVon < cfg.ruheBis
                    ? (m >= cfg.ruheVon && m < cfg.ruheBis)
                    : (m >= cfg.ruheVon || m < cfg.ruheBis);   // past midnight
      if (drin) return SPERRE_RUHE;
    }
  }
  return FREI;
}

// Every second: check the limits
static void sperrePruefen() {
  if (imSpiel() && spielGesperrt()) {
    logbuch.println("Game time: limit reached, back to the player");
    blitz(BLITZ_FEHLER);
    zeigePlayer();
  }
  uint8_t s = sperrGrund();
  if (s == sperreAktiv) return;
  sperreAktiv = s;
  if (s && zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  if (anzeige == ANZ_PLAYER) { drawCover(); drawPlayIcon(); drawFoot(); }
}

// ---- Weather
static Wetter wetterKopie(uint32_t *ver = nullptr) {
  Wetter w = {};
  if (ver) *ver = 0;
  if (!wetterMux) return w;
  xSemaphoreTake(wetterMux, portMAX_DELAY);
  w = wetter;
  if (ver) *ver = wetterVersion;
  xSemaphoreGive(wetterMux);
  return w;
}

static void wetterFehler(const char *txt) {
  logbuch.printf("Weather: %s\n", txt);
  xSemaphoreTake(wetterMux, portMAX_DELAY);
  strncpy(wetter.fehler, txt, sizeof(wetter.fehler) - 1);
  wetter.fehler[sizeof(wetter.fehler) - 1] = 0;
  wetterVersion++;
  xSemaphoreGive(wetterMux);
}

// Open-Meteo: no key, plain HTTP
static bool wetterHolen() {
  float lat, lon;
  xSemaphoreTake(wetterMux, portMAX_DELAY);
  lat = cfg.lat; lon = cfg.lon;
  xSemaphoreGive(wetterMux);

  char url[220];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,is_day"
           "&daily=temperature_2m_max,temperature_2m_min&forecast_days=1&timezone=auto",
           lat, lon);

  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  if (!http.begin(client, url)) { wetterFehler("HTTP begin"); return false; }
  int rc = http.GET();
  if (rc != 200) {
    char s[40]; snprintf(s, sizeof(s), "HTTP %d", rc);
    http.end(); wetterFehler(s); return false;
  }
  String body = http.getString();
  http.end();

  JsonDocument doc;
  if (deserializeJson(doc, body)) { wetterFehler("JSON not readable"); return false; }
  JsonObject c  = doc["current"];
  JsonArray  mx = doc["daily"]["temperature_2m_max"];
  JsonArray  mn = doc["daily"]["temperature_2m_min"];
  if (c.isNull() || mx.size() < 1 || mn.size() < 1 || c["temperature_2m"].isNull()) {
    wetterFehler("fields missing"); return false;
  }

  Wetter w = {};
  w.gueltig = true;
  w.temp = c["temperature_2m"].as<float>();
  w.code = c["weather_code"].as<int>();
  w.tag  = c["is_day"].as<int>() == 1;
  w.tmax = mx[0].as<float>();
  w.tmin = mn[0].as<float>();
  w.stand = millis();
  logbuch.printf("Weather: %.1f C, code %d, %s, %.1f..%.1f\n",
                w.temp, w.code, w.tag ? "day" : "night", w.tmin, w.tmax);

  xSemaphoreTake(wetterMux, portMAX_DELAY);
  wetter = w;
  wetterVersion++;
  xSemaphoreGive(wetterMux);
  return true;
}

// Own task: fetch, wait, fetch. A notify ends the wait.
static void wetterTask(void *) {
  for (;;) {
    uint32_t warte = 10000;
    if (WiFi.status() == WL_CONNECTED)
      warte = wetterHolen() ? WETTER_INTERVALL_MS : WETTER_RETRY_MS;
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(warte));
  }
}

// ---- Clock and weather screen
// Symbols and numbers only, no text
#define IDLE_ZEIT_Y    68
#define IDLE_ICON_CY   132
#define IDLE_TEMP_Y    228
#define IDLE_MINMAX_Y  264

struct WiDoppelt {
  Schirm &g;
  int cx, cy;
  void fillCircle(int x, int y, int r, uint16_t c) { g.fillCircle(cx + 2 * x, cy + 2 * y, 2 * r, c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) { g.fillRect(cx + 2 * x, cy + 2 * y, 2 * w, 2 * h, c); }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
    g.fillRoundRect(cx + 2 * x, cy + 2 * y, 2 * w, 2 * h, 2 * r, c);
  }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    g.fillTriangle(cx + 2 * x0, cy + 2 * y0, cx + 2 * x1, cy + 2 * y1, cx + 2 * x2, cy + 2 * y2, c);
  }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
    for (int i = 0; i < 4; i++)
      g.drawLine(cx + 2 * x0 + (i & 1), cy + 2 * y0 + (i >> 1), cx + 2 * x1 + (i & 1), cy + 2 * y1 + (i >> 1), c);
  }
};

static char     idleZeitTxt[8]  = "";
static uint32_t idleVersion     = 0xFFFFFFFF;
static bool     idleVerfallen   = false;

static void idleZeichne(bool alles) {
  struct tm t;
  char s[8] = "--:--";
  if (zeitLokal(&t)) snprintf(s, sizeof(s), "%02d:%02d", t.tm_hour, t.tm_min);
  if (alles || strcmp(s, idleZeitTxt) != 0) {
    strncpy(idleZeitTxt, s, sizeof(idleZeitTxt) - 1);
    tft.fillRect(0, 0, LCD_B, IDLE_ZEIT_Y + 4, ST77XX_BLACK);
    textMitte(s, MITTE_X, IDLE_ZEIT_Y, &FreeSansBold18pt7b, ST77XX_WHITE, 2);
  }

  uint32_t ver;
  Wetter w = wetterKopie(&ver);
  bool verfallen = !w.gueltig || millis() - w.stand > WETTER_VERFALL_MS;
  if (!alles && ver == idleVersion && verfallen == idleVerfallen) return;
  idleVersion = ver;
  idleVerfallen = verfallen;

  tft.fillRect(0, IDLE_ZEIT_Y + 4, LCD_B, LCD_H - IDLE_ZEIT_Y - 4, ST77XX_BLACK);
  if (verfallen) {
    textMitte("--", MITTE_X, IDLE_TEMP_Y, &FreeSansBold24pt7b, C_MUTED);
    return;
  }

  WiDoppelt gross = { tft, MITTE_X, IDLE_ICON_CY };
  wiSymbol(gross, 0, 0, w.code, w.tag);

  char g[6];
  int16_t x1, y1;
  uint16_t wg, hg;
  snprintf(g, sizeof(g), "%d", (int)lroundf(w.temp));
  textMitte(g, MITTE_X - 6, IDLE_TEMP_Y, &FreeSansBold24pt7b, ST77XX_WHITE);
  tft.setFont(&FreeSansBold24pt7b);
  tft.getTextBounds(g, 0, 0, &x1, &y1, &wg, &hg);
  tft.setFont(nullptr);
  for (int r = 4; r <= 6; r++) tft.drawCircle(MITTE_X + wg / 2 + 5, IDLE_TEMP_Y - 28, r, ST77XX_WHITE);

  // min (blue, down) and max (orange, up)
  char mn[6], mx[6];
  snprintf(mn, sizeof(mn), "%d", (int)lroundf(w.tmin));
  snprintf(mx, sizeof(mx), "%d", (int)lroundf(w.tmax));
  const int y = IDLE_MINMAX_Y, xa = MITTE_X - 42, xb = MITTE_X + 46;
  tft.fillTriangle(xa - 34, y - 12, xa - 20, y - 12, xa - 27, y, WI_REGEN);
  textMitte(mn, xa, y, &FreeSansBold12pt7b, WI_REGEN);
  tft.fillTriangle(xb - 34, y, xb - 20, y, xb - 27, y - 12, C_VOL_FG);
  textMitte(mx, xb, y, &FreeSansBold12pt7b, C_VOL_FG);
}

static void zeigeIdle() {
  anzeige = ANZ_IDLE;
  nfcEin  = false;
  tft.fillScreen(ST77XX_BLACK);
  idleZeichne(true);
}

// Weather card: the same picture
static void zeigeWetter() {
  animStop();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  zeigeIdle();
  aktivSeit = millis();
  if (wecken) blkBlende(BLK_HELL);
}

// Switch to the idle screen or update it. Needs a valid clock.
#define SPIEL_PAUSE_MS  120000     // no input for this long: game over
static void idleUpdate() {
  static uint32_t tick = 0;
  if (anzeige == ANZ_AUS || animLaeuft()) return;
  if (imSpiel()) {
    if (millis() - aktivSeit >= SPIEL_PAUSE_MS) spielPause();
    return;
  }
  if (stimmung()) return;
  if (anzeige == ANZ_NEU) {
    if (millis() - aktivSeit >= 60000) zeigePlayer();
    return;
  }
  if (anzeige == ANZ_ALBEN) {
    if (millis() - aktivSeit >= ALBEN_ZEIT_MS) zeigePlayer();
    return;
  }
  if (anzeige == ANZ_PLAYER) {
    if (cfg.idleSek && !ruheModus && zustand != LAEUFT &&
        millis() - aktivSeit >= (uint32_t)cfg.idleSek * 1000UL) {
      struct tm t;
      if (zeitLokal(&t)) zeigeIdle();
      else aktivSeit = millis();
    }
    return;
  }
  if (millis() - tick >= 1000) {
    tick = millis();
    idleZeichne(false);
  }
}

// Quiet mode: dark again RUHE_WACH_MS after the last input
static void ruheUpdate() {
  if (!ruheModus || anzeige == ANZ_AUS || animLaeuft() || debugAn || justierung || lampeAn || stimmung()) return;
  if (imSpiel()) return;
  if (millis() - bedientSeit < RUHE_WACH_MS) return;
  displayAus(true);
}

// Quiet mode switch from the web page
static void ruheSetzen(bool an) {
  if (an == ruheModus) return;
  ruheModus = an;
  nvs.putUChar("ruhe", an ? 1 : 0);
  logbuch.printf("Quiet mode %s\n", an ? "on" : "off");
  if (an) bedientSeit = millis() - RUHE_WACH_MS;
  else if (ruheDunkel && anzeige == ANZ_AUS) zeigePlayer();
}

// ---- NFC debug view
static uint32_t debugVersion = 0xFFFFFFFF;
static uint32_t debugKopfZeit = 0;

static void debugKopf() {
  char z[40];
  tft.fillRect(0, 0, LCD_B, 56, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_YELLOW);
  tft.setCursor(40, 16);
  tft.print("NFC-DEBUG");
  tft.setTextColor(ST77XX_WHITE);
  snprintf(z, sizeof(z), "A%lu L%lu N%lu",
           (unsigned long)nfcAbfragen, (unsigned long)nfcLesungen, (unsigned long)nfcNeustarts);
  tft.setCursor(40, 28);
  tft.print(z);
  snprintf(z, sizeof(z), "ok%d sam%d auf%d sp%d",
           nfcOk ? 1 : 0, nfcSamOk ? 1 : 0, nfcLiegtAuf ? 1 : 0, zustand == LAEUFT ? 1 : 0);
  tft.setCursor(40, 40);
  tft.print(z);
}

static void debugListe() {
  tft.fillRect(0, 56, LCD_B, LCD_H - 56, ST77XX_BLACK);
  tft.setTextSize(1);
  int y = 60;
  for (uint8_t i = 0; i < nfcLogAnz; i++) {
    uint8_t idx = (uint8_t)((nfcLogNext + NFCLOG_MAX - 1 - i) % NFCLOG_MAX);
    tft.setTextColor(i == 0 ? ST77XX_GREEN : ST77XX_WHITE);
    tft.setCursor(40, y);
    tft.print(nfcLog[idx].zeit);
    tft.setCursor(98, y);
    tft.print(nfcLog[idx].txt);
    y += 14;
  }
}

static void zeigeDebug() {
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  anzeige = ANZ_DEBUG;
  tft.fillScreen(ST77XX_BLACK);
  debugVersion = nfcLogVersion;
  debugKopfZeit = millis();
  debugKopf();
  debugListe();
  if (wecken) blkBlende(BLK_HELL);
}

static void debugUpdate() {
  if (animLaeuft()) return;
  if (anzeige != ANZ_DEBUG) { zeigeDebug(); return; }
  if (millis() - debugKopfZeit >= 1000) { debugKopfZeit = millis(); debugKopf(); }
  if (debugVersion != nfcLogVersion) { debugVersion = nfcLogVersion; debugListe(); }
}

// ---- Rocket launch and shutdown
// A state machine in loop(), so web, clock and card reader keep running.
static bool animLaeuft() { return animModus != ANIM_KEINE; }

// Drop the animation without running its end
static void animStop() { animModus = ANIM_KEINE; animPhase = 0; }

static inline uint16_t rgb565(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xFF) >> 3));
}

// Rocket launch at power-on: painted in raketenstart.h
static void rsBild(uint32_t t);
static void rsNeu();
// Shutdown: countdown with a padlock, painted in raketenstart.h
static void rsAusBild(uint32_t t);

// Picture collapses like an old tube: a bright band with a glow, then a line, then a dot that fades
static void animRoehre(uint32_t f) {
  const int my = LCD_H / 2;
  const float p = (float)f / (float)ANIM_ROEHRE_MS;
  uint16_t *b = tft.getBuffer();
  if (p < 0.55f) {                                           // the band gets lower
    const float h = LCD_H * (1 - p / 0.55f) / 2 + 2;
    for (int y = 0; y < LCD_H; y++) {
      const float d = fabsf(y - my) - h;
      const int hell = d <= 0 ? 255 : d < 10 ? (int)(150 * (1 - d / 10) * (1 - d / 10)) : 0;
      const uint16_t c = rgb565(hell, hell, min(255, hell + hell / 8));
      for (int x = 0; x < LCD_B; x++) b[y * LCD_B + x] = c;
    }
  } else {                                                   // the line gets shorter, at the end a dot fades
    const float w = p < 0.85f ? LCD_B * (1 - (p - 0.55f) / 0.30f) / 2 + 4 : 0, kraft = p < 0.85f ? 1 : max(0.0f, 1 - (p - 0.85f) / 0.15f);
    memset(b, 0, LCD_B * LCD_H * 2);
    for (int y = my - 9; y <= my + 9; y++)
      for (int x = 0; x < LCD_B; x++) {
        const float dx = max(0.0f, fabsf(x - MITTE_X) - w), d = sqrtf(dx * dx + (y - my) * (y - my));
        const int hell = (int)((d < 2 ? 255 : d < 9 ? 170 * (1 - d / 9) * (1 - d / 9) : 0) * kraft);
        if (hell) b[y * LCD_B + x] = rgb565(hell, hell, min(255, hell + hell / 8));
      }
  }
  tft.ganzNeu();
}

// End of the animation, also when skipped
static void animSofortEnde() {
  if (animModus == ANIM_KEINE) return;
  bool ein = (animModus == ANIM_EIN);
  animModus = ANIM_KEINE;
  animPhase = 0;
  if (ein) {
    if (audioTrack == TON_START) audioStop();
    anzeige = ANZ_IDLE;
    zeigePlayer();
    // a card that is already there counts now
    if (nfcLiegtAuf && !debugAn) nfcKarte();
    else spielWieder(true);
  } else {
    if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
    anzeige = ANZ_PLAYER;
    displayAus();
  }
}

static void animStarten(bool ein) {
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  animModus = ein ? ANIM_EIN : ANIM_AUS_;
  animSeit  = millis();
  animZahl  = -1;
  animY     = -1000;
  animHub   = -1;
  animPhase = 0;
  rsNeu();
  anzeige   = ANZ_ANIM;
  tft.fillScreen(ST77XX_BLACK);
  if (wecken) blkBlende(BLK_HELL);
}

static void animUpdate() {
  if (animModus == ANIM_KEINE) return;
  uint32_t t   = millis() - animSeit;
  bool     ein = (animModus == ANIM_EIN);

  if (ein) {
    if (t >= ANIM_EIN_COUNT_MS + ANIM_RAKETE_MS) { animSofortEnde(); return; }
    rsBild(t);
    return;
  }

  if (t < ANIM_COUNT_MS) { rsAusBild(t); return; }

  uint32_t f = t - ANIM_COUNT_MS;

  if (animPhase < 2 && f < ANIM_SCHLOSS_MS) { animPhase = 1; rsAusBild(t); return; }

  if (animPhase < 2) { animPhase = 2; animSeit = millis() - ANIM_COUNT_MS; f = 0; }
  if (f >= ANIM_ROEHRE_MS) { animSofortEnde(); return; }
  animRoehre(f);
}

#include "startknopf.h"

// ---- Games
// Screen for the button games in licht.h
#define SPIEL_KREIS_Y  142
#define SPIEL_START_X  164
#define SPIEL_START_Y  226
static const int16_t SPIEL_X[3] = { 56, MITTE_X, 184 };

static void spielKreise(uint8_t bits) {
  static const uint16_t hell[3]   = { ST77XX_GREEN, ST77XX_WHITE, ST77XX_RED };
  static const uint16_t dunkel[3] = { 0x01E0, 0x39E7, 0x3800 };
  for (int c = 0; c < 3; c++)
    tft.fillCircle(SPIEL_X[c], SPIEL_KREIS_Y, 28, (bits >> c) & 1 ? hell[c] : dunkel[c]);
}

static void spielKopf() {
  tft.fillRect(0, 0, LCD_B, SPIEL_KREIS_Y - 30, ST77XX_BLACK);
  if (spielRunde) {
    char z[4];
    snprintf(z, sizeof(z), "%d", spielRunde);
    textMitte(z, MITTE_X, 80, &FreeSansBold24pt7b, ST77XX_WHITE, 2 - (spielRunde > 9 ? 1 : 0));
  }
  if (spielBest) {
    char z[16];
    snprintf(z, sizeof(z), "Best %d", spielBest);
    textMitte(z, MITTE_X, 104, &FreeSansBold9pt7b, C_VOL_FG);
  }
}

static void spielFuss() {
  const char *t = spielPhase == Merkspiel::VOR || spielPhase == Merkspiel::ZEIGEN ? "Watch!"
                  : spielPhase == Merkspiel::EINGABE                              ? "Your turn!"
                  : spielPhase == Merkspiel::RICHTIG                              ? "Great!"
                  : spielPhase == Merkspiel::FALSCH                               ? "Oops!"
                                                                                  : "";
  tft.fillRect(0, SPIEL_KREIS_Y + 30, LCD_B, KACHEL_Y - SPIEL_KREIS_Y - 30, ST77XX_BLACK);
  textMitte(t, MITTE_X, 204, &FreeSansBold12pt7b, C_MUTED);

  // right: start or stop
  if (spielPhase == Merkspiel::AUS) {
    tft.fillRect(110, KACHEL_Y, LCD_B - 110, LCD_H - KACHEL_Y, ST77XX_BLACK);
    startKnopf(SPIEL_START_X, SPIEL_START_Y);
    return;
  }
  const int cx = 170, cy = KACHEL_MY;
  tft.fillRect(110, KACHEL_Y, LCD_B - 110, LCD_H - KACHEL_Y, ST77XX_BLACK);
  kachelLeer(113, 115);
  tft.fillRoundRect(cx - 13, cy - 13, 27, 27, 3, ST77XX_RED);
}

static void zeigeSpiel() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  anzeige = ANZ_SPIEL;
  aktivSeit = millis();
  spielRunde = 0;
  tft.fillScreen(ST77XX_BLACK);
  spielKopf();
  spielKreise(0);
  spielFuss();
  // left: back to the music
  const int cx = 60, cy = KACHEL_MY;
  kachelLeer(12, 96);
  tft.fillTriangle(cx - 20, cy, cx - 4, cy - 14, cx - 4, cy + 14, C_ICON_NEXT);
  tft.fillRect(cx - 4, cy - 5, 24, 11, C_ICON_NEXT);
  if (wecken) blkBlende(BLK_HELL);
}

static void spielUpdate() {
  static uint8_t phase = 0, runde = 0, best = 0, zeig = 0;
  if (anzeige != ANZ_SPIEL) return;
  if (spielPhase != phase) aktivSeit = millis();
  if (spielRunde != runde || spielBest != best) { runde = spielRunde; best = spielBest; spielKopf(); }
  if (spielPhase != phase) { phase = spielPhase; spielFuss(); }
  if (spielZeig != zeig)   { zeig = spielZeig; spielKreise(zeig); }
}

static void spielTipp(int x, int y) {
  if (y < (spielPhase == Merkspiel::AUS && x >= 111 ? SPIEL_START_Y - START_R : KACHEL_Y - 12)) return;
  if (x < 111)                           { musikMerken(); zeigePlayer(); }
  else if (spielPhase == Merkspiel::AUS) merkStart = true;
  else                                   merkStopp = true;
}

// ---- Racing
// Green = left, red = right, both = jump, white = shield or horn.
// Overtaking gives points. Push cars from the side into the grass, but do not hit them from behind.
// Three cars, then it is over. Only moving parts are redrawn, to reach 30 frames per second.
// The road has four slots (rnSpurX), two to four of them in use; the wedge at rnKeilY joins
// the old and the new width.
#define RN_SPUREN      4             // slots side by side
#define RN_SPUR_A      28            // left edge of the first slot
#define RN_SPUR_B      46            // lane width
#define RN_STEIN_B     6             // curb
#define RN_AUTO_B      30
#define RN_AUTO_H      48
#define RN_ICH_Y       212           // top edge of your own car
#define RN_STRICH_L    26            // center line: dash and gap
#define RN_STEIN_L     14
#define RN_MUSTER      364           // least common multiple of both periods
#define RN_GEGNER_N    8
#define RN_DING_N      8             // trees, houses, signs ...
#define RN_TEMPO0      90.0f         // pixels per second at the start ...
#define RN_TEMPO_PLUS  3.0f          // ... faster every second ...
#define RN_TEMPO_MAX   360.0f        // ... up to this
#define RN_GEGNER_V    0.7f
#define RN_LENK_V      520.0f
#define RN_BILD_MS     25
#define RN_ZAEHL_MS    3000
#define RN_BUMM_MS     1100
#define RN_LEBEN       3             // number of cars
#define RN_SCHUB_V     420.0f
#define RN_RAUSCH_V    640.0f
#define RN_GRAS_X      20
#define RN_BLINK_MS    1200
#define RN_BLITZ_MS    500
#define RN_POL_WARTE   900
#define RN_POL_MS      5000          // how long the police chases you
#define RN_POL_VOR     76
#define RN_POL_Y       220
#define RN_POL_LENK_V  110.0f
#define RN_POL_NAH_V   22.0f
#define RN_KEIL        60            // length of the wedge
#define RN_ANSAGE      480
#define RN_FREI        70
#define RN_SCHON_MS    500
#define RN_STUECK_MS   7000
#define RN_UMG_PUNKTE  15            // points per scenery
#define RN_PFEIL_B     26
#define RN_PFEIL_H     30
#define RN_BLINKER_MS  840
#define RN_BLINKER_T   140
#define RN_WECHSLER_AB 20.0f         // from this second on, others change lanes too
#define RN_WARN_MS     800
#define RN_WECHSEL_V   200.0f
#define RN_KEGEL_L     56
#define RN_LASTER_H    76
#define RN_LASTER_AB   10.0f         // trucks and buses from this second on
#define RN_PAAR_MS     150           // green and red this close together = both
#define RN_SPRUNG_MS   700           // time in the air
#define RN_RAMPE_MS    1000
#define RN_SPRUNG_MAX  2600
#define RN_SPRUNG_PAUSE 4000         // then recharge
#define RN_SPRUNG_H    12
#define RN_KNAPP       30
#define RN_TEIL_N      24            // smoke, splashes, rain, snow
#define RN_REGEN_N     8
#define RN_FLOCKEN_N   9
#define RN_NEBEL_H     36
#define RN_NEBEL_K     9

enum RennPhase : uint8_t { RN_BEREIT, RN_ZAEHLEN, RN_FAHREN, RN_UNFALL };
enum RnUmgebung : uint8_t { RN_WIESE, RN_STADT, RN_WUESTE, RN_SCHNEE, RN_STRAND, RN_NACHT, RN_BRUECKE, RN_TUNNEL, RN_UMG_N };
enum RnDingArt : uint8_t { RD_BAUM, RD_KUH, RD_HAUS, RD_HOCHHAUS, RD_VILLA, RD_KAKTUS, RD_FELS, RD_TANNE, RD_SCHNEEMANN,
                           RD_PALME, RD_SCHIRM, RD_BOOT, RD_WELLE, RD_LAMPE, RD_SCHILD, RD_N };
struct RnFarben { uint16_t links, rechts, asphalt, strich, stein1, stein2; bool dunkel; };
// a stretch of road: slots from ... to, scenery, day or night
struct RnStrecke { uint8_t von, bis, umg; bool nacht; };
// schub: slides to zielX; raus: leaves the road; will: wants to change lanes (-1, 1);
// blink: indicator; zieht: changing lanes; extra: bonus point already given; lang: length
struct RnAuto  { bool da, gezaehlt, schub, raus, zieht, extra; int8_t will, blink; uint8_t farbe, lang; float x, y, zielX, vs;
                 uint32_t blinkSeit; int16_t gx, gy; bool gemalt; };
struct RnDing  { bool da, gemalt, nacht; uint8_t art, bunt, umg; int16_t x, y, gy; };   // x, y = center
static RnAuto    rnGegner[RN_GEGNER_N];
static RnDing    rnDing[RN_DING_N];
static RnStrecke rnAlt = { 0, 2, RN_WIESE, false }, rnNeu = { 0, 2, RN_WIESE, false };
static bool      rnWechsel = false;
static int16_t   rnKeilY = 0, rnBisDing = 0;
static uint32_t  rnStueckAb = 0, rnSchonBis = 0;
static uint16_t  rnUmgPunkte = 0;
static uint8_t   rnUmgVor = RN_WIESE;
static uint8_t   rnPhase = RN_BEREIT, rnSpur = 1, rnZahl = 0, rnLeben = RN_LEBEN;
static float     rnIchX = 97, rnIchY = RN_ICH_Y, rnWeg = 0, rnTempo = RN_TEMPO0, rnBisNeu = 0;
static float     rnPolX = 120, rnPolY = LCD_H;
static int16_t   rnIchGx = -1, rnIchGy = RN_ICH_Y, rnPolGx = 0, rnPolGy = 0, rnKegelGx = 0, rnKegelGy = 0;
static uint16_t  rnPunkte = 0, rnRekord = 0;
static uint32_t  rnSeit = 0, rnBild = 0, rnFahrSeit = 0, rnBlinkBis = 0, rnPolBis = 0;
static uint32_t  rnBlitzBis = 0, rnPolAb = 0;
static int16_t   rnBlitzX = 0, rnBlitzY = 0;
static bool      rnTafelDa = false, rnNeuRekord = false, rnIchGemalt = false, rnPolDa = false, rnPolGemalt = false;
static int16_t   rnBlitzGx = 0, rnBlitzGy = 0;
static bool      rnBlitzGemalt = false, rnKegelGemalt = false, rnZwang = false;
static int8_t    rnBlinker = 0;
static uint32_t  rnBlinkerSeit = 0;
// jump: in the air until rnSprungBis (0 = on the ground), next one from rnSprungAb
static uint32_t  rnSprungSeit = 0, rnSprungBis = 0, rnSprungAb = 0, rnLenkSeit = 0, rnGelbBis = 0;
static int8_t    rnLenkWohin = 0;
static bool      rnKnapp = false;
static struct { int16_t x, y, b, h; } rnKasten;
enum RnWetter : uint8_t { RW_KLAR, RW_REGEN, RW_SCHNEE, RW_NEBEL };
static uint8_t   rnWetter = RW_KLAR;
static bool      rnWetterOffen = false, rnNebelDa = false;

static uint16_t rnFarbe(uint8_t i) {
  static const uint8_t F[][3] = { {40, 110, 235}, {250, 205, 30}, {40, 185, 80}, {250, 135, 20},
                                  {150, 70, 205}, {235, 235, 240}, {80, 200, 240}, {240, 110, 170} };
  if (i >= sizeof(F) / 3) return rgb565(230, 30, 35);
  return rgb565(F[i][0], F[i][1], F[i][2]);
}

// night colors
static uint16_t rnNachtFarbe(int r, int g, int b) { return rgb565(r * 34 / 100, g * 38 / 100, b * 48 / 100 + 14); }
static uint16_t rnNachtFarbe(uint16_t c) { return rnNachtFarbe((c >> 11) << 3, (c >> 5 & 63) << 2, (c & 31) << 3); }

static const RnFarben &rnFarben(uint8_t umg, bool nacht) {
  static const RnFarben F[RN_UMG_N] = {
    // left, right, asphalt, line, two curb colors, dark
    { rgb565(52, 150, 58),   rgb565(52, 150, 58),   rgb565(70, 72, 80),    0xFFFF, rgb565(220, 30, 30),  0xFFFF, false },
    { rgb565(172, 168, 160), rgb565(172, 168, 160), rgb565(58, 60, 68),    0xFFFF, rgb565(225, 225, 225), rgb565(120, 120, 125), false },
    { rgb565(235, 190, 105), rgb565(235, 190, 105), rgb565(122, 98, 82),   rgb565(255, 235, 170), rgb565(205, 95, 40), rgb565(250, 225, 170), false },
    { rgb565(228, 238, 250), rgb565(228, 238, 250), rgb565(112, 128, 150), 0xFFFF, rgb565(40, 90, 200), 0xFFFF, false },
    { rgb565(245, 220, 145), rgb565(30, 145, 215),  rgb565(92, 92, 100),   0xFFFF, rgb565(20, 165, 170), 0xFFFF, false },
    { rgb565(12, 34, 44),    rgb565(12, 34, 44),    rgb565(34, 36, 50),    rgb565(200, 200, 160), rgb565(130, 25, 40), rgb565(120, 120, 140), true },
    { rgb565(25, 120, 200),  rgb565(25, 120, 200),  rgb565(105, 100, 98),  0xFFFF, rgb565(200, 60, 40), rgb565(130, 40, 30), false },
    { rgb565(62, 56, 54),    rgb565(62, 56, 54),    rgb565(38, 38, 42),    rgb565(255, 205, 40), rgb565(255, 205, 40), rgb565(20, 20, 20), true } };
  static RnFarben N[RN_UMG_N];
  static bool da = false;
  if (!da) {
    for (int i = 0; i < RN_UMG_N; i++) {
      const RnFarben &f = F[i];
      N[i] = { rnNachtFarbe(f.links), rnNachtFarbe(f.rechts), rnNachtFarbe(f.asphalt), rgb565(190, 190, 165),
               rnNachtFarbe(f.stein1), rnNachtFarbe(f.stein2), true };
    }
    da = true;
  }
  if (umg >= RN_UMG_N) umg = 0;
  return nacht && !F[umg].dunkel ? N[umg] : F[umg];
}

// ---- Road
static int  rnSpurX(int k) { return RN_SPUR_A + RN_SPUR_B / 2 + k * RN_SPUR_B; }
static int  rnSpurVon(float x) { return constrain(((int)x - RN_SPUR_A) / RN_SPUR_B, 0, RN_SPUREN - 1); }
static bool rnDrin(const RnStrecke &s, int k) { return k >= s.von && k <= s.bis; }
static int  rnRand(const RnStrecke &s, bool rechts) { return RN_SPUR_A + RN_SPUR_B * (rechts ? s.bis + 1 : s.von); }

// Asphalt edge in row y, slanted in the wedge
static int rnKante(bool rechts, int y) {
  int a = rnRand(rnAlt, rechts), oben = rnKeilY - RN_KEIL;
  if (!rnWechsel || y >= rnKeilY) return a;
  int n = rnRand(rnNeu, rechts);
  if (y < oben) return n;
  return n + (a - n) * ((y - oben) / 2 * 2) / RN_KEIL;
}

// Is there a lane k for a car with its top edge at y?
static bool rnGibt(int k, float y, int vor = 0, int lang = RN_AUTO_H) {
  if (!rnWechsel) return rnDrin(rnAlt, k);
  bool a = rnDrin(rnAlt, k), n = rnDrin(rnNeu, k);
  if (a && n) return true;
  if (a) return y - vor > rnKeilY;
  return n && y + lang <= rnKeilY - RN_KEIL;
}

// May another car be on lane k at y?
static bool rnGegnerDarf(int k, float y, int lang) {
  if (!rnGibt(k, y, 0, lang)) return false;
  if (!rnWechsel) return true;
  if (!rnDrin(rnNeu, k)) return rnKeilY + (LCD_H - y) / RN_GEGNER_V < LCD_H - 60;
  bool daneben = (k == rnNeu.von && rnAlt.von < rnNeu.von) || (k == rnNeu.bis && rnAlt.bis > rnNeu.bis);
  if (!daneben) return true;
  for (int ich = RN_ICH_Y; ich >= RN_ICH_Y - RN_POL_VOR; ich -= RN_POL_VOR) {
    float dann = y + RN_GEGNER_V * (ich - RN_FREI - rnKeilY);
    if (dann > ich - lang - 10 - 0.7f * RN_GEGNER_V * rnTempo && dann < ich + RN_AUTO_H + 12) return false;
  }
  return true;
}

#include "spielbild.h"
#include "spielrahmen.h"
// Cars are painted once per colour as pictures with soft edges (3 x 3 samples per pixel), the light comes from the top left
struct RnBild { uint16_t farbe; uint8_t art; SbSprite s; };  // art: 0 car, 1 your car, 2 truck, 3 bus, 4 and 5 police with the left or the right lamp on
static RnBild rnBilder[30];
static int    rnBilderN = 0;

template <class F> static void rnBildNeu(SbSprite &s, int b, int h, F f) {
  if (!sbSpritePlatz(s, b, h)) return;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < b; x++) {
      SbF c = { 0, 0, 0 };
      float a = 0;
      for (int k = 0; k < 9; k++) {
        const SbFA q = f(x + (k % 3 + 0.5f) / 3, y + (k / 3 + 0.5f) / 3);
        c = c + q.c * q.a; a += q.a;
      }
      s.px[y * b + x] = a > 0 ? sb565(c * (1 / a)) : 0;
      s.a[y * b + x] = (uint8_t)(a * 32 / 9 + 0.5f);
    }
}
static SbFA rnGlas(float x, float y, float hell) {           // window: dark blue with a light band across
  const float band = sbG(1 - fabsf(x + y * 0.7f - 3) / 3.5f);
  return { sbMix(SbF{ 0.09f, 0.14f, 0.25f }, SbF{ 0.5f, 0.68f, 0.88f }, (0.18f + 0.5f * band) * hell), 1 };
}
static SbFA rnAutoMalen(float px, float py, SbF lack, int art) {      // 30 x 48, the front at the top; art as in RnBild
  const float x = px - 15, y = py, ax = fabsf(x);
  const float d = Pinsel::kasten(x, y, 0, 24, 24, 46, 8);   // body 24 x 46 with round corners
  if (d > 0) {
    if (ax < 14.6f && ((y > 7 && y < 17.5f) || (y > 31 && y < 41.5f))) return { { 0.08f, 0.08f, 0.1f }, 1 };      // tyres
    if (ax > 11 && ax < 14.2f && y > 17.5f && y < 20.5f) return { lack * 0.8f, 1 };                               // mirrors
    return { { 0, 0, 0 }, 0 };
  }
  SbF c = lack * (1.1f - 0.42f * (ax / 12) * (ax / 12) - (x > 0 ? 0.08f : 0));      // rounded sides, the right one in the shade
  if (d > -1.1f) c = c * 0.68f;
  if (art == 1 && ax < 2.2f) c = { 0.97f, 0.97f, 1 };                            // stripe of your car
  if (art >= 4 && ((y > 5.5f && y < 9.5f) || (y > 42.5f && y < 45.5f))) c = { 0.12f, 0.35f, 0.9f };      // police: blue bands
  if (y > 11.5f && y < 20.5f && ax < 9.2f - (20.5f - y) * 0.13f) return rnGlas(x, y - 11, 1);            // windscreen
  if (y > 33.5f && y < 39.5f && ax < 8.8f - (y - 33.5f) * 0.18f) return rnGlas(x, y - 33, 0.55f);        // rear window
  if (y >= 20.5f && y <= 33.5f) {                                                 // roof with the side windows
    if (ax > 9.3f && ax < 10.6f && y > 21.5f && y < 32.5f) return { { 0.1f, 0.15f, 0.26f }, 1 };
    if (ax < 9.3f) {
      if (art >= 4 && y > 24 && y < 31) return { (art == 4) == (x < 0) ? SbF{ 0.55f, 0.82f, 1 } : SbF{ 0.06f, 0.14f, 0.45f }, 1 };      // light bar
      c = c * 1.1f + SbF{ 0.07f, 0.07f, 0.07f } * sbG(1 - fabsf(x + 4.5f) / 2.5f);     // gloss along the roof
    }
  }
  if (y > 1.3f && y < 4.6f && ax > 4.5f && ax < 10.5f) return { { 1, 0.95f, 0.62f }, 1 };        // headlights
  if (y > 43.6f && y < 46.6f && ax > 5 && ax < 10.5f) return { { 0.85f, 0.06f, 0.06f }, 1 };     // tail lights
  if ((fabsf(y - 10.8f) < 0.45f || fabsf(y - 40.8f) < 0.45f) && ax < 9.5f) c = c * 0.78f;        // edges of bonnet and boot
  return { c, 1 };
}
static SbFA rnLasterMalen(float px, float py, SbF lack, bool bus) {   // 30 x 76: truck with a box, or a bus
  const float x = px - 15, y = py, ax = fabsf(x);
  const float schatten = 1.08f - 0.3f * (ax / 14) * (ax / 14) - (x > 0 ? 0.07f : 0);
  const bool rad = ax < 14.8f && ((y > 9 && y < 20) || (y > 43 && y < 54) || (y > 58 && y < 69));
  if (bus) {
    const float d = Pinsel::kasten(x, y, 0, 38, 27, 75, 6);
    if (d > 0) return { { 0.08f, 0.08f, 0.1f }, rad ? 1.0f : 0.0f };
    if (y > 4.5f && y < 12.5f && ax < 10.5f) return rnGlas(x, y - 4, 1);
    for (int k = 0; k < 3; k++)                               // roof lights
      if (Pinsel::kasten(x, y, 0, 25.5f + k * 16, 15, 10, 3) < 0) return { sbMix(SbF{ 1, 0.93f, 0.62f }, SB_WEISS, 0.35f * sbG(1 - fabsf(x + 3) / 3)), 1 };
    if (y > 1.2f && y < 4.2f && ax > 5 && ax < 11) return { { 1, 0.95f, 0.62f }, 1 };
    if (y > 71.8f && y < 74.6f && ax > 5.5f && ax < 11.5f) return { { 0.85f, 0.06f, 0.06f }, 1 };
    return { SbF{ 0.98f, 0.76f, 0.08f } * (d > -1.1f ? 0.7f : schatten), 1 };
  }
  const float dk = Pinsel::kasten(x, y, 0, 11, 25, 22, 6), dl = Pinsel::kasten(x, y, 0, 50, 28, 52, 2.5f);      // cab and box
  if (dk > 0 && dl > 0) {
    if (rad) return { { 0.08f, 0.08f, 0.1f }, 1 };
    return { { 0.2f, 0.2f, 0.24f }, ax < 4 && y >= 21 && y <= 25 ? 1.0f : 0.0f };        // coupling
  }
  if (dl <= 0) {                                              // the box: light grey, a panel in the colour of the cab
    if (y > 72.6f && y < 75.2f && ax > 6 && ax < 12) return { { 0.85f, 0.06f, 0.06f }, 1 };
    if (dl > -1.1f) return { SbF{ 0.62f, 0.63f, 0.66f }, 1 };
    if (Pinsel::kasten(x, y, 0, 49, 20, 38, 2) < 0) return { lack * schatten * (0.95f + 0.12f * sbG(1 - fabsf(x + 4) / 3)), 1 };
    return { SbF{ 0.9f, 0.91f, 0.94f } * schatten, 1 };
  }
  if (y > 5.5f && y < 13.5f && ax < 9.5f) return rnGlas(x, y - 5, 1);
  if (y > 1.2f && y < 4.2f && ax > 4.5f && ax < 10.5f) return { { 1, 0.95f, 0.62f }, 1 };
  return { lack * (dk > -1.1f ? 0.7f : schatten), 1 };
}
static const SbSprite &rnBildVon(uint8_t art, uint16_t farbe) {      // the picture for this kind and colour, painted at first use
  for (int i = 0; i < rnBilderN; i++) if (rnBilder[i].art == art && rnBilder[i].farbe == farbe) return rnBilder[i].s;
  RnBild &n = rnBilder[min(rnBilderN, 29)];
  const SbF lack = { ((farbe >> 11) << 3) / 248.0f, ((farbe >> 5 & 63) << 2) / 252.0f, ((farbe & 31) << 3) / 248.0f };
  const bool lang = art == 2 || art == 3;
  n.art = art; n.farbe = farbe;
  rnBildNeu(n.s, RN_AUTO_B, lang ? RN_LASTER_H : RN_AUTO_H, [&](float x, float y) { return lang ? rnLasterMalen(x, y, lack, art == 3) : rnAutoMalen(x, y, lack, art); });
  if (n.s.px && rnBilderN < 29) rnBilderN++;
  return n.s;
}
static void rnBildMalen(const SbSprite &s, int x, int y, uint16_t sonst) {      // x, y = left top; not over the fog (tft.kappe). sonst = colour if there is no picture
  if (!s.px) { if (sonst) tft.fillRoundRect(x + 2, y, RN_AUTO_B - 4, RN_AUTO_H, 8, sonst); return; }
  const int xa = max(0, x), xe = min((int)LCD_B, x + s.b), ya = max((int)tft.kappe, y), ye = min((int)LCD_H, y + s.h);
  if (xa >= xe || ya >= ye) return;
  uint16_t *p = tft.getBuffer();
  for (int j = ya; j < ye; j++) {
    const uint16_t *q = s.px + (j - y) * s.b - x;
    const uint8_t  *a = s.a + (j - y) * s.b - x;
    uint16_t *z = p + j * LCD_B;
    for (int i = xa; i < xe; i++) { const int t = a[i]; if (t >= 32) z[i] = q[i]; else if (t) z[i] = sbMisch565(z[i], q[i], t); }
  }
  tft.neu(xa, ya, xe - xa, ye - ya);
}

// ---- Draw the road
// Rows y to y1 with the same edge, between x and x1
static void rnZeilen(int x, int x1, int y, int y1) {
  bool neu = rnWechsel && y < rnKeilY - RN_KEIL, keil = rnWechsel && !neu && y < rnKeilY;
  uint8_t umg = neu ? rnNeu.umg : rnAlt.umg;
  const RnFarben &f = rnFarben(umg, neu ? rnNeu.nacht : rnAlt.nacht);
  const int l = rnKante(false, y), r = rnKante(true, y), weg = (int)rnWeg;
  y = max(y, (int)tft.kappe);
  if (x >= x1 || y >= y1) return;
  // what stands still: verge and asphalt get darker towards the curbs, each lane has two faint tracks. The same in every row
  static uint16_t zeile[LCD_B];
  for (int i = x; i < x1; i++) {
    uint16_t c = f.asphalt;
    int k = 0;
    if (i < l - RN_STEIN_B) { c = f.links; k = i - (l - RN_STEIN_B - 10); }
    else if (i >= r + RN_STEIN_B) {
      if (umg != RN_STRAND) { c = f.rechts; k = r + RN_STEIN_B + 9 - i; }
      else c = i < r + RN_STEIN_B + 6 ? f.links : i < r + RN_STEIN_B + 9 ? f.strich : f.rechts;
    } else if (i >= l && i < r) {
      const int d = min(i - l, r - 1 - i), u = (i - RN_SPUR_A) % RN_SPUR_B;
      k = d < 7 ? 7 - d : abs(u - 13) <= 2 || abs(u - 32) <= 2 ? 2 : 0;
    }
    zeile[i] = k > 0 ? sbMisch565(c, 0, min(k, 9)) : c;
  }
  uint16_t *p = tft.getBuffer();
  for (int j = y; j < y1; j++) memcpy(p + j * LCD_B + x, zeile + x, (x1 - x) * 2);
  tft.neu(x, y, x1 - x, y1 - y);
  // what moves: curbs (form -1 lit from the left, 1 from the right) and the dashes between the lanes (form 0)
  auto muster = [&](int a0, int e0, int L, uint16_t c1, uint16_t c2, int form) {
    const int a = max(a0, x), e = min(e0, x1);
    if (a >= e) return;
    const int P = 2 * L, o = weg % P;
    for (int yy = y; yy < y1;) {
      const int s = ((yy - o) % P + P) % P;
      const bool an = s < L;
      const int bis = min(y1, yy + (an ? L - s : P - s));
      const uint16_t c = an ? c1 : c2;
      if (form) {
        for (int i = a; i < e; i++) {
          const int pos = form < 0 ? i - a0 : e0 - 1 - i, innen = e0 - a0 - 1 - pos;      // 0 = at the outer or at the inner edge
          tft.fillRect(i, yy, 1, bis - yy, pos == 0 ? sbMisch565(c, 0xFFFF, 7) : pos == 1 ? sbMisch565(c, 0xFFFF, 3) : innen == 0 ? sbMisch565(c, 0, 9) : innen == 1 ? sbMisch565(c, 0, 4) : c);
        }
      } else {
        tft.fillRect(a, yy, e - a, bis - yy, c);
        if (an) for (int ende = 0; ende < 2; ende++) {          // first and last row of a dash lose their corners
          const int zy = ende ? yy + (L - 1 - s) : yy - s;
          if (zy < yy || zy >= bis) continue;
          if (a0 >= x && a0 < x1) tft.fillRect(a0, zy, 1, 1, c2);
          if (e0 - 1 >= x && e0 - 1 < x1) tft.fillRect(e0 - 1, zy, 1, 1, c2);
        }
      }
      yy = bis;
    }
  };
  muster(l - RN_STEIN_B, l, RN_STEIN_L, f.stein1, f.stein2, -1);
  for (int k = 1; k < RN_SPUREN; k++) {
    bool alt = rnDrin(rnAlt, k - 1) && rnDrin(rnAlt, k), nn = rnDrin(rnNeu, k - 1) && rnDrin(rnNeu, k);
    if (!(neu ? nn : keil ? alt && nn : alt)) continue;
    int s = RN_SPUR_A + k * RN_SPUR_B;
    muster(s - 2, s + 2, RN_STRICH_L, f.strich, f.asphalt, 0);
  }
  muster(r, r + RN_STEIN_B, RN_STEIN_L, f.stein1, f.stein2, 1);
}

// Redraw the background in this rectangle
static void rnGrund(int x, int y, int w, int h) {
  int x1 = min(x + w, (int)LCD_B), y1 = min(y + h, (int)LCD_H);
  x = max(x, 0);
  y = max(y, 0);
  if (x >= x1) return;
  const int oben = rnKeilY - RN_KEIL;
  while (y < y1) {
    int bis = y1;
    if (rnWechsel && y < oben)         bis = min(y1, oben);
    else if (rnWechsel && y < rnKeilY) bis = min(y1, oben + ((y - oben) / 2 + 1) * 2);
    rnZeilen(x, x1, y, bis);
    y = bis;
  }
}

// Moving parts of the road ...
static void rnStreifen(const RnStrecke &s, int y, int y1) {
  y = max(y, 0);
  if (y >= y1) return;
  rnGrund(rnRand(s, false) - RN_STEIN_B, y, RN_STEIN_B, y1 - y);
  rnGrund(rnRand(s, true), y, RN_STEIN_B, y1 - y);
  for (int k = s.von + 1; k <= s.bis; k++) rnGrund(RN_SPUR_A + k * RN_SPUR_B - 2, y, 4, y1 - y);
}

// ... and the wedge, d rows further down
static void rnStrasse(int d) {
  if (!rnWechsel) { rnStreifen(rnAlt, 0, LCD_H); return; }
  const int oben = rnKeilY - RN_KEIL, y = max(0, oben - d), h = min((int)LCD_H, (int)rnKeilY) - y;
  rnStreifen(rnNeu, 0, min(oben, (int)LCD_H));
  rnStreifen(rnAlt, rnKeilY, LCD_H);
  if (h <= 0) return;
  if ((rnNeu.umg != rnAlt.umg || rnNeu.nacht != rnAlt.nacht) && oben > 0) rnGrund(0, y, LCD_B, oben - y);
  int la = rnRand(rnAlt, false), ln = rnRand(rnNeu, false), ra = rnRand(rnAlt, true), rn = rnRand(rnNeu, true);
  rnGrund(min(la, ln) - RN_STEIN_B, y, abs(la - ln) + RN_STEIN_B + 2, h);
  const int gischt = rnAlt.umg == RN_STRAND || rnNeu.umg == RN_STRAND ? 9 : 0;
  rnGrund(min(ra, rn) - 2, y, abs(ra - rn) + RN_STEIN_B + 2 + gischt, h);
  for (int k = 1; k < RN_SPUREN; k++)
    if (rnDrin(rnAlt, k - 1) && rnDrin(rnAlt, k) && rnDrin(rnNeu, k - 1) && rnDrin(rnNeu, k))
      rnGrund(RN_SPUR_A + k * RN_SPUR_B - 2, y, 4, h);
}

// Yellow arrows on a lane that ends (r = -1 left, 1 right)
static void rnPfeil(int x, int y, int r) {
  static SbSprite s[2];
  SbSprite &b = s[r > 0];
  if (!b.px) sbSpriteFein(b, RN_PFEIL_B, RN_PFEIL_H, 3, [r](float px, float py) -> SbFA {
    const float u = (px - 13) * r, v = py;                   // as if it pointed to the right
    const bool drin = (u >= -10 && u < -4 && v >= 9 && v < 30) || (u >= -10 && u < 2 && v >= 9 && v < 15) || sbImDreieck(u, v, 2, 1, 2, 23, 12, 12);
    return { SbF{ 1, 0.83f, 0.02f } * (v < 11 ? 1.0f : 0.93f), drin ? 1.0f : 0.0f };
  });
  rnBildMalen(b, x - RN_PFEIL_B / 2, y, 0);
}
static void rnPfeile(int d, bool weg) {
  if (!rnWechsel) return;
  for (int s = 0; s < 2; s++) {
    if (s ? rnNeu.bis >= rnAlt.bis : rnNeu.von <= rnAlt.von) continue;
    int x = rnSpurX(s ? rnAlt.bis : rnAlt.von);
    for (int o = RN_FREI; o < RN_ANSAGE - RN_PFEIL_H; o += 120) {
      int y = rnKeilY + o;
      if (weg && y - d < LCD_H && y - d > -RN_PFEIL_H) rnGrund(x - RN_PFEIL_B / 2, y - d, RN_PFEIL_B, RN_PFEIL_H);
      if (!weg && y < LCD_H && y > -RN_PFEIL_H) rnPfeil(x, y, s ? -1 : 1);
    }
  }
}

// ---- Cars
static void rnBlinkerMalen(int l, int y, int lang, int blink) {
  const uint16_t OR = rgb565(255, 150, 0), HELL = rgb565(255, 235, 130);
  int b = blink < 0 ? l : l + RN_AUTO_B - 9;
  for (int k = 0; k < 2; k++) {
    int by = k ? y + lang - 9 : y;
    tft.fillRoundRect(b, by, 9, 9, 3, OR);
    tft.fillRect(b + 3, by + 3, 3, 3, HELL);
  }
}
// Car from above, x = center, y = top edge; blink: -1 left, 1 right
static void rnAuto(int x, int y, uint16_t farbe, bool ich, int blink = 0) {
  rnBildMalen(rnBildVon(ich ? 1 : 0, farbe), x - RN_AUTO_B / 2, y, farbe);
  if (blink) rnBlinkerMalen(x - RN_AUTO_B / 2, y, RN_AUTO_H, blink);
}
static void rnGegnerAuto(int x, int y, uint8_t farbe, int blink) { rnAuto(x, y, rnFarbe(farbe), false, blink); }

// Truck or bus, depending on the color
static void rnLaster(int x, int y, uint8_t farbe, int blink) {
  rnBildMalen(rnBildVon(farbe % 2 ? 3 : 2, farbe % 2 ? 0 : rnFarbe(farbe)), x - RN_AUTO_B / 2, y, rnFarbe(farbe));
  if (blink) rnBlinkerMalen(x - RN_AUTO_B / 2, y, RN_LASTER_H, blink);
}

// Police
static void rnPolizeiMalen(int x, int y, bool links) {
  rnBildMalen(rnBildVon(links ? 4 : 5, rgb565(235, 235, 240)), x - RN_AUTO_B / 2, y, rgb565(235, 235, 240));
}

static void rnBumm(int cx, int cy) {                          // star of a crash: white hot in the middle, eight points
  static SbSprite s;
  if (!s.px) rnBildNeu(s, 67, 67, [](float px, float py) -> SbFA {
    const float x = px - 33.5f, y = py - 33.5f, d = sqrtf(x * x + y * y), zacke = fabsf(cosf(atan2f(y, x) * 4));
    if (d > 14 + 18 * zacke * zacke * zacke) return { { 0, 0, 0 }, 0 };
    if (d < 6) return { sbMix(SB_WEISS, SbF{ 1, 0.95f, 0.55f }, d / 6), 1 };
    if (d < 11) return { sbMix(SbF{ 1, 0.7f, 0.12f }, SbF{ 1, 0.48f, 0.06f }, (d - 6) / 5), 1 };
    return { sbMix(SbF{ 1, 0.9f, 0.22f }, SbF{ 1, 0.66f, 0.08f }, (d - 11) / 21), 1 };
  });
  if (s.px) rnBildMalen(s, cx - 33, cy - 33, 0);
  else tft.fillCircle(cx, cy, 16, rgb565(255, 220, 40));
}

// Headlights
static bool rnDunkel() {
  const RnStrecke &s = rnWechsel && rnIchY < rnKeilY - RN_KEIL ? rnNeu : rnAlt;
  return rnFarben(s.umg, s.nacht).dunkel;
}
static void rnKegel(int x, int y) {                           // soft light in front of your car, added to what is there: erase before painting it again
  uint16_t *p = tft.getBuffer();
  const int ya = max((int)tft.kappe, y - RN_KEGEL_L), ye = min((int)LCD_H, y);
  for (int j = ya; j < ye; j++) {
    const float t = (y - 1 - j) / (float)(RN_KEGEL_L - 1), w = 8 + 9 * t;
    for (int i = max(0, (int)(x - w)); i <= min(LCD_B - 1, (int)(x + w)); i++) {
      const int a = (int)(14 * (1 - 0.8f * t) * min(1.0f, (1 - fabsf(i - x) / (w + 0.5f)) * 2.5f));
      if (a > 0) p[j * LCD_B + i] = sbPlus565(p[j * LCD_B + i], a, a * 2 - a / 3, a / 2);
    }
  }
  if (ye > ya) tft.neu(max(0, x - 17), ya, min((int)LCD_B, x + 18) - max(0, x - 17), ye - ya);
}

// ---- Roadside, center x, y
static const uint8_t RN_DING_MASS[RD_N][2] = {
  { 11, 11 }, { 11, 9 }, { 10, 13 }, { 10, 19 }, { 18, 16 }, { 9, 14 }, { 10, 8 }, { 11, 15 }, { 9, 15 },
  { 11, 14 }, { 10, 10 }, { 10, 12 }, { 9, 3 }, { 7, 7 }, { 11, 11 } };

static bool rnDrei(float x, float y, float ax, float ay, float bx, float by, float cx, float cy) {      // inside the triangle
  const float d1 = (x - bx) * (ay - by) - (ax - bx) * (y - by), d2 = (x - cx) * (by - cy) - (bx - cx) * (y - cy), d3 = (x - ax) * (cy - ay) - (cx - ax) * (y - ay);
  return !((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0));
}
static inline bool rnKr(float x, float y, float cx, float cy, float r) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) < r * r; }
static inline bool rnRe(float x, float y, float x0, float y0, float x1, float y1) { return x >= x0 && x < x1 && y >= y0 && y < y1; }
static SbF rnBall(float x, float y, float cx, float cy, float r, SbF hell, SbF dunkel) {                // shading of a ball lit from the top left
  return sbMix(hell, dunkel, sbG(0.35f + 0.45f * ((x - cx) + (y - cy)) / r));
}
static bool rnLeuchtet = false;                               // set by rnDingFarbe: this sample is a light and stays bright at night
static SbFA rnFensterFarbe(float u, float v, float b, float h, bool licht) {      // window b x h with frame and cross
  static const SbF HELL = { 1, 0.88f, 0.35f }, GLAS = { 0.24f, 0.43f, 0.63f };
  if (u < 0.8f || u > b - 0.8f || v < 0.8f || v > h - 0.8f || fabsf(u - b / 2) < 0.4f || fabsf(v - h / 2) < 0.4f) return { { 0.92f, 0.92f, 0.92f }, 1 };
  rnLeuchtet = licht;
  return { licht ? HELL : sbMix(GLAS, SbF{ 0.6f, 0.78f, 0.92f }, u + v < b * 0.7f ? 0.5f : 0.0f), 1 };
}
// One sample of a thing beside the road, x and y from its middle. umg: 1 = scenery of the night, 2 = snow; licht = the windows are lit
static SbFA rnDingFarbe(uint8_t art, float x, float y, int bunt, int umg, bool licht) {
  static const SbF NIX = { 0, 0, 0 }, W = { 1, 1, 1 }, S = { 0.05f, 0.05f, 0.07f }, BRAUN = { 0.47f, 0.29f, 0.14f }, KNAUF = { 0.95f, 0.8f, 0.3f };
  switch (art) {
    case RD_BAUM: {                                           // round crown from above, lumpy edge, clusters of leaves
      const float d = sqrtf(x * x + y * y), rand = 10.2f + 0.9f * sinf(atan2f(y, x) * 7);
      if (d > rand) break;
      SbF c = sbMix(SbF{ 0.3f, 0.68f, 0.28f }, SbF{ 0.06f, 0.33f, 0.13f }, sbG(0.5f + (x + y) / 19));
      if (rnKr(x, y, -4, -4, 3.2f) || rnKr(x, y, 3, -5, 2.4f) || rnKr(x, y, -5, 3, 2.4f) || rnKr(x, y, 2, 2, 2.8f)) c = c * 1.18f;
      return { d > rand - 1.2f ? c * 0.7f : c, 1 };
    }
    case RD_KUH:                                              // from the front to the back: eye, muzzle, head, body with spots, legs and tail
      if (rnRe(x, y, 7, -6.2f, 8.8f, -4.4f)) return { S, 1 };
      if (rnRe(x, y, 5, -2.2f, 10.2f, 1)) return { { 0.96f, 0.6f, 0.64f }, 1 };
      if (Pinsel::kasten(x, y, 7.5f, -3.5f, 7, 9, 3) < 0) return { W * (y > -1 ? 0.88f : 1.0f), 1 };
      if (Pinsel::kasten(x, y, -2, 0.5f, 16, 11, 4) < 0) {
        if (rnKr(x, y, -6, -1, 3) || rnKr(x, y, 1, 2, 2.2f) || rnKr(x, y, -1, -4.5f, 1.6f)) return { S, 1 };
        return { W * (1 - 0.16f * sbG((y + 1) / 6)), 1 };
      }
      if (rnRe(x, y, -8, 3, -5, 9) || rnRe(x, y, 2, 3, 5, 9) || rnRe(x, y, -11, -3, -9.8f, 3)) return { S, 1 };
      break;
    case RD_HAUS: {
      static const SbF WAND[3] = { { 0.98f, 0.88f, 0.59f }, { 0.67f, 0.84f, 0.94f }, { 0.96f, 0.75f, 0.71f } };
      if (rnDrei(x, y, -10.5f, -3, 10.5f, -3, 0, -13.5f))      // roof: rows of tiles, the right half in the shade
        return { (umg == 1 ? SbF{ 0.41f, 0.16f, 0.24f } : SbF{ 0.78f, 0.2f, 0.16f }) * ((x > 0 ? 0.8f : 1.05f) * (fmodf(y + 14, 3.4f) < 0.7f ? 0.78f : 1.0f)), 1 };
      if (!rnRe(x, y, -8, -3, 9, 13)) break;
      if (rnRe(x, y, -6, 1, 0, 7)) return rnFensterFarbe(x + 6, y - 1, 6, 6, licht);
      if (rnRe(x, y, 2, 3, 7, 13)) return { rnKr(x, y, 5.8f, 8.5f, 0.8f) ? KNAUF : BRAUN * (x > 6.2f || x < 2.8f || y < 3.8f ? 0.7f : 1.0f), 1 };
      return { (umg == 1 ? SbF{ 0.24f, 0.22f, 0.33f } : WAND[bunt % 3]) * ((y < -1.6f ? 0.8f : 1.06f - 0.12f * (y + 3) / 16) * (x > 8 ? 0.8f : 1.0f)), 1 };
    }
    case RD_HOCHHAUS: {
      static const SbF WAND[3] = { { 0.35f, 0.47f, 0.65f }, { 0.73f, 0.37f, 0.29f }, { 0.37f, 0.53f, 0.49f } };
      if (!rnRe(x, y, -10, -19, 11, 20)) break;
      const int spalte = (int)floorf((x + 8) / 6), zeile = (int)floorf((y + 16) / 7);
      const float u = x + 8 - spalte * 6, v = y + 16 - zeile * 7;
      if (spalte >= 0 && spalte < 3 && zeile >= 0 && zeile < 5 && u < 4 && v < 4) {      // three by five windows; at night some are dark
        if (!licht) return { sbMix(SbF{ 1, 0.94f, 0.67f }, W, u + v < 3 ? 0.5f : 0.0f), 1 };
        rnLeuchtet = (spalte * 7 + zeile * 3 + bunt) % 4 != 0;
        return { rnLeuchtet ? SbF{ 1, 0.88f, 0.35f } : SbF{ 0.28f, 0.32f, 0.5f }, 1 };
      }
      return { WAND[bunt % 3] * ((x > 8.5f ? 0.72f : x < -9 ? 1.15f : 1.0f) * (y < -17.8f ? 1.25f : 1.0f)), 1 };
    }
    case RD_VILLA: {
      static const SbF WAND[3] = { { 0.98f, 0.94f, 0.84f }, { 0.96f, 0.8f, 0.47f }, { 0.75f, 0.88f, 0.75f } };
      if (rnDrei(x, y, -18.5f, -3, 18.5f, -3, 0, -16.5f)) return { SbF{ 0.75f, 0.22f, 0.18f } * ((x > 0 ? 0.8f : 1.05f) * (fmodf(y + 17, 3.4f) < 0.7f ? 0.78f : 1.0f)), 1 };
      if (!rnRe(x, y, -15, -3, 16, 16)) break;
      if (rnRe(x, y, -12, 2, -5, 9)) return rnFensterFarbe(x + 12, y - 2, 7, 7, licht);
      if (rnRe(x, y, 6, 2, 13, 9)) return rnFensterFarbe(x - 6, y - 2, 7, 7, licht);
      if (rnRe(x, y, -3, 4, 4, 16)) return { rnKr(x, y, 2.6f, 10.5f, 0.8f) ? KNAUF : BRAUN * (x > 3.2f || x < -2.2f || y < 4.8f ? 0.7f : 1.0f), 1 };
      return { WAND[bunt % 3] * (y < -1.4f ? 0.8f : 1.06f - 0.12f * (y + 3) / 19), 1 };
    }
    case RD_KAKTUS: {
      float m;                                                // how far from the axis of the limb, for the round shading
      if (rnKr(x, y, 0.5f, -13, 1.8f)) return { { 0.95f, 0.45f, 0.6f }, 1 };
      if (Pinsel::kasten(x, y, 0.5f, 0.5f, 7, 29, 3.2f) < 0) m = fabsf(x - 0.5f) / 3.5f;
      else if (Pinsel::kasten(x, y, -7, -1, 4, 12, 2) < 0) m = fabsf(x + 7) / 2;
      else if (Pinsel::kasten(x, y, 8, -4, 4, 12, 2) < 0) m = fabsf(x - 8) / 2;
      else if (rnRe(x, y, -8, 1, -2, 5)) m = fabsf(y - 3) / 2;
      else if (rnRe(x, y, 3, -2, 9, 2)) m = fabsf(y) / 2;
      else break;
      return { SbF{ 0.14f, 0.53f, 0.25f } * (1.25f - 0.55f * m * m), 1 };
    }
    case RD_FELS:                                             // two rocks, each with a light left face
      if (rnDrei(x, y, -10.5f, 7.5f, 2, 7.5f, -4, -7.5f)) return { SbF{ 0.65f, 0.37f, 0.24f } * (x < -4.2f - (y + 7.5f) * 0.1f ? 1.22f : 0.95f), 1 };
      if (rnDrei(x, y, -4, 7.5f, 10.5f, 7.5f, 4, -3.5f)) return { SbF{ 0.53f, 0.29f, 0.2f } * (x < 4 ? 1.1f : 0.85f), 1 };
      break;
    case RD_TANNE: {
      const SbF gruen = umg == 1 ? SbF{ 0.08f, 0.31f, 0.26f } : SbF{ 0.1f, 0.43f, 0.27f };
      for (int k = 0; k < 3; k++) {                           // three tiers, the upper one in front and casting a shadow
        const float o = -15 + k * 7, b = 6.5f + k * 2;
        if (!rnDrei(x, y, -b, o + 11, b, o + 11, 0, o - 0.5f)) continue;
        if (umg == 2 && rnDrei(x, y, -3.2f, o + 4.5f, 3.2f, o + 4.5f, 0, o - 0.5f)) return { W * (x > 0.5f ? 0.86f : 1.0f), 1 };
        return { gruen * ((x > 0 ? 0.78f : 1.12f) * (k && y < o + 6.5f ? 0.78f : 1.0f)), 1 };
      }
      if (rnRe(x, y, -2.5f, 9, 2.5f, 15.5f)) return { (umg == 1 ? SbF{ 0.2f, 0.14f, 0.12f } : BRAUN) * (x > 0.5f ? 0.75f : 1.0f), 1 };
      break;
    }
    case RD_SCHNEEMANN: {
      static const SbF BLAU = { 0.62f, 0.72f, 0.88f };
      if (rnRe(x, y, -4.5f, -15.5f, 4.5f, -9.5f) || rnRe(x, y, -6.5f, -10.5f, 6.5f, -8.5f)) return { S, 1 };      // hat, carrot, eyes, scarf, then the two balls
      if (rnDrei(x, y, 0, -5.2f, 0, -3, 4.6f, -4)) return { { 0.98f, 0.5f, 0.08f }, 1 };
      if (rnKr(x, y, -2.2f, -6.2f, 0.9f) || rnKr(x, y, 2.2f, -6.2f, 0.9f)) return { S, 1 };
      if (rnRe(x, y, -5.5f, -0.5f, 5.5f, 2.2f) || rnRe(x, y, 2.5f, 2, 5, 6.5f)) return { SbF{ 0.86f, 0.16f, 0.16f } * (x > 3 ? 0.8f : 1.0f), 1 };
      if (rnKr(x, y, 0, -5, 5.8f)) return { rnKr(x, y, 0, -5, 4.9f) ? rnBall(x, y, 0, -5, 5.8f, W, BLAU) : BLAU * 0.8f, 1 };
      if (rnKr(x, y, 0, 5, 0.9f) || rnKr(x, y, 0, 8.6f, 0.9f)) return { S, 1 };
      if (rnKr(x, y, 0, 7, 7.9f)) return { rnKr(x, y, 0, 7, 7) ? rnBall(x, y, 0, 7, 7.9f, W, BLAU) : BLAU * 0.8f, 1 };
      break;
    }
    case RD_PALME: {
      static const SbF G = { 0.12f, 0.59f, 0.24f }, H = { 0.31f, 0.75f, 0.27f };
      if (rnKr(x, y, 0, -5, 2.1f)) return { BRAUN * 0.8f, 1 };
      if (rnDrei(x, y, -2, -7, 3, -7, 1, -14.5f)) return { G * 1.1f, 1 };                 // fronds, the left ones in the light
      if (rnDrei(x, y, 0, -9, -2, -5, -10.5f, -12)) return { H, 1 };
      if (rnDrei(x, y, 0, -9, 2, -5, 10.5f, -12)) return { H * 0.85f, 1 };
      if (rnDrei(x, y, 0, -9.5f, 0, -5, -11.5f, -1)) return { G, 1 };
      if (rnDrei(x, y, 0, -9.5f, 0, -5, 11.5f, -1)) return { G * 0.82f, 1 };
      const float mitte = -0.5f + (y + 6) * 0.21f;             // leaning trunk with rings
      if (y > -6 && y < 14.5f && fabsf(x - mitte) < 1.5f + (y + 6) * 0.03f) return { BRAUN * ((fmodf(y + 20, 3) < 0.8f ? 0.72f : 1.0f) * (x > mitte + 0.4f ? 0.8f : 1.1f)), 1 };
      break;
    }
    case RD_SCHIRM: {                                         // parasol from above: sectors in white and colour
      static const SbF C[3] = { { 0.88f, 0.18f, 0.18f }, { 0.14f, 0.43f, 0.86f }, { 0.94f, 0.51f, 0.08f } };
      const float d = sqrtf(x * x + y * y);
      if (d > 10.3f) break;
      if (d < 1.9f) return { S, 1 };
      const bool weiss = fabsf(x) < 0.44f * fabsf(y) || fabsf(y) < 0.44f * fabsf(x);
      return { (weiss ? W : C[bunt % 3]) * ((1.08f - 0.2f * d / 10 - 0.1f * (x + y) / 14) * (d > 9.3f ? 0.75f : 1.0f)), 1 };
    }
    case RD_BOOT:
      if (rnRe(x, y, -0.5f, -12.5f, 0.8f, 5)) return { BRAUN * 0.7f, 1 };                 // mast, two sails, hull
      if (rnDrei(x, y, 1, -12, 1, 3, 9.5f, 3)) return { W * (1 - 0.14f * sbG((x - 1) / 8)), 1 };
      if (rnDrei(x, y, -1, -9, -1, 3, -8.5f, 3)) return { (bunt % 2 ? SbF{ 0.98f, 0.8f, 0.12f } : SbF{ 0.94f, 0.31f, 0.24f }) * (1 - 0.14f * sbG((-x - 1) / 7)), 1 };
      if (y >= 5 && y < 12 && fabsf(x - 0.5f) < 9.5f - (y - 5) * 0.36f) return { BRAUN * (y < 6.3f ? 1.3f : 1 - 0.05f * (y - 6)), 1 };
      break;
    case RD_WELLE:
      if (rnDrei(x, y, -9, 2.5f, 0, 2.5f, -4, -3.2f)) return { y < -1.3f ? W : SbF{ 0.67f, 0.86f, 0.98f }, 1 };
      if (rnDrei(x, y, 0, 2.5f, 9, 2.5f, 5, -2.2f)) return { y < -0.5f ? W : SbF{ 0.67f, 0.86f, 0.98f }, 1 };
      break;
    case RD_LAMPE: {                                          // street lamp from above
      const float d = sqrtf(x * x + y * y);
      if (d > 7.3f) break;
      if (d > 4.2f) return { SbF{ 0.51f, 0.41f, 0.2f } * (1.1f - 0.35f * (x + y) / 10), 1 };
      rnLeuchtet = true;
      return { sbMix(W, SbF{ 1, 0.86f, 0.42f }, d / 4.2f), 1 };
    }
    case RD_SCHILD:
      if (rnRe(x, y, -1.2f, -2.5f, 1.8f, 3) || rnRe(x, y, -1.2f, 4, 1.8f, 6)) return { S, 1 };
      if (rnDrei(x, y, -7, 7.5f, 7.5f, 7.5f, 0.2f, -5.5f)) return { W, 1 };
      if (rnDrei(x, y, -11.3f, 10.5f, 11.5f, 10.5f, 0.2f, -11.5f)) return { { 0.86f, 0.12f, 0.12f }, 1 };
      break;
  }
  return { NIX, 0 };
}

struct RnDingBild { uint16_t art; SbSprite s; };
static RnDingBild rnDingBilder[64];
static int rnDingBilderN = 0;
static void rnDingMalen(const RnDing &g) {                    // the picture for this thing is painted when it is first needed
  const bool haus = g.art == RD_HAUS || g.art == RD_HOCHHAUS || g.art == RD_VILLA;
  const int bunt = g.art == RD_BOOT ? g.bunt % 2 : haus || g.art == RD_SCHIRM ? g.bunt % 3 : 0;
  const int umg = g.umg == RN_NACHT && (g.art == RD_HAUS || g.art == RD_TANNE) ? 1 : g.umg == RN_SCHNEE && g.art == RD_TANNE ? 2 : 0;
  const bool licht = haus && (g.nacht || g.umg == RN_NACHT), dunkler = g.nacht && g.art != RD_SCHILD;
  const uint16_t art = g.art | bunt << 4 | umg << 7 | dunkler << 9 | licht << 10;
  const int hb = RN_DING_MASS[g.art][0], hh = RN_DING_MASS[g.art][1];
  int i = 0;
  while (i < rnDingBilderN && rnDingBilder[i].art != art) i++;
  if (i == rnDingBilderN) {
    i = min(i, 63);
    rnDingBilder[i].art = art;
    rnBildNeu(rnDingBilder[i].s, 2 * hb + 1, 2 * hh + 1, [&](float x, float y) {
      rnLeuchtet = false;
      SbFA q = rnDingFarbe(g.art, x - hb - 0.5f, y - hh - 0.5f, bunt, umg, licht);
      if (dunkler && !rnLeuchtet) q.c = { q.c.r * 0.34f, q.c.g * 0.38f, q.c.b * 0.48f + 0.055f };      // darker by night
      return q;
    });
    if (rnDingBilder[i].s.px && rnDingBilderN < 63) rnDingBilderN++;
  }
  rnBildMalen(rnDingBilder[i].s, g.x - hb, g.y - hh, 0);
}

// What stands beside the road; RD_N = nothing
static uint8_t rnDingWahl(uint8_t umg, bool rechts, bool breit) {
  uint8_t z = esp_random() % 100;
  switch (umg) {
    case RN_WIESE:   return z < 75 ? RD_BAUM : RD_KUH;
    case RN_STADT:   return breit && z < 45 ? RD_VILLA : z < 80 ? RD_HOCHHAUS : RD_HAUS;
    case RN_WUESTE:  return z < 70 ? RD_KAKTUS : RD_FELS;
    case RN_SCHNEE:  return z < 70 ? RD_TANNE : RD_SCHNEEMANN;
    case RN_STRAND:  return rechts ? (z < 55 ? RD_BOOT : RD_WELLE) : z < 60 ? RD_PALME : RD_SCHIRM;
    case RN_NACHT:   return z < 60 ? RD_TANNE : RD_HAUS;
    case RN_BRUECKE: return z < 40 ? RD_BOOT : RD_WELLE;
    default:         return RD_LAMPE;
  }
}

// Place something at y, false if there is no room
static bool rnDingSetzen(int y, bool rechts, uint8_t art = RD_N) {
  const int oben = rnKeilY - RN_KEIL;
  if (rnWechsel && y + 20 >= oben && y - 20 < rnKeilY) return false;
  const RnStrecke &hier = rnWechsel && y < oben ? rnNeu : rnAlt;
  const uint8_t umg = hier.umg;
  int a = rechts ? rnKante(true, y) + RN_STEIN_B : 0, e = rechts ? LCD_B : rnKante(false, y) - RN_STEIN_B;
  if (rechts && umg == RN_STRAND && art == RD_N) a += 9;
  if (art == RD_N) art = rnDingWahl(umg, rechts, e - a >= 42);
  const int hb = RN_DING_MASS[art][0], hh = RN_DING_MASS[art][1];
  int x = (a + e) / 2 - (rechts ? 0 : 1);
  if (e - a > 2 * hb + 5 && art != RD_SCHILD) x = a + hb + 1 + esp_random() % (e - a - 2 * hb - 2);
  if (art == RD_SCHILD) x = rechts ? a + hb : e - hb - 1;
  RnDing *frei = nullptr;
  for (auto &o : rnDing) {
    if (!o.da) { if (!o.gemalt) frei = &o; continue; }
    if (abs(o.x - x) <= hb + RN_DING_MASS[o.art][0] && abs(o.y - y) <= hh + RN_DING_MASS[o.art][1]) return false;
  }
  if (!frei) return false;
  *frei = {};
  frei->da = true;
  frei->art = art;
  frei->bunt = esp_random() % 6;
  frei->umg = umg;
  frei->nacht = hier.nacht;
  frei->x = x;
  frei->y = y;
  return true;
}

static bool rnDingSeite(int y) {
  int l = rnKante(false, y), r = LCD_B - rnKante(true, y);
  return (int)(esp_random() % (l + r)) >= l;
}

static void rnDingWeg(RnDing &g, int y) {
  const int hb = RN_DING_MASS[g.art][0], hh = RN_DING_MASS[g.art][1];
  rnGrund(g.x - hb, y - hh, 2 * hb + 1, 2 * hh + 1);
  g.gemalt = false;
}

// ---- Smoke, splashes, rain, snow
enum RnTeilArt : uint8_t { RT_RAUCH, RT_SPRITZER, RT_REGEN, RT_FLOCKE };
struct RnTeil { bool da, gemalt; uint8_t art; float x, y, vx, vy, r; uint16_t farbe; uint32_t bis; int16_t gx, gy; uint8_t gr; };
static RnTeil   rnTeil[RN_TEIL_N];
static uint32_t rnRauchAb = 0;

static RnTeil *rnTeilNeu(uint8_t art, float x, float y, float vx, float vy, float r, uint16_t farbe, uint32_t bis) {
  for (auto &p : rnTeil)
    if (!p.da && !p.gemalt) { p = { true, false, art, x, y, vx, vy, r, farbe, bis, 0, 0, 0 }; return &p; }
  return nullptr;
}

static void rnTeileWeiter(uint32_t jetzt, float dt) {
  // Smoke: the fewer cars left, the more
  if (rnLeben < RN_LEBEN && (int32_t)(jetzt - rnRauchAb) >= 0) {
    bool stark = rnLeben == 1;
    rnRauchAb = jetzt + (stark ? 110 : 320);
    int g = stark ? 70 + esp_random() % 40 : 165 + esp_random() % 40;
    rnTeilNeu(RT_RAUCH, rnIchX - 7 + esp_random() % 15, rnIchY + 6, (int)(esp_random() % 41) - 20, 120, stark ? 4 : 3,
              rgb565(g, g, g + 8), jetzt + (stark ? 620 : 520));
  }
  int nass = 0, flocken = 0;
  for (auto &p : rnTeil) {
    if (!p.da) continue;
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    if (p.art == RT_RAUCH) p.r += 9 * dt;
    if (p.art == RT_SPRITZER) p.vy += 500 * dt;
    if (p.art <= RT_SPRITZER) { if ((int32_t)(jetzt - p.bis) >= 0 || p.y > LCD_H) p.da = false; continue; }
    if (p.art != (rnWetter == RW_REGEN ? RT_REGEN : RT_FLOCKE) || rnWetter == RW_KLAR || rnWetter == RW_NEBEL) { p.da = false; continue; }
    if (p.y > LCD_H) { p.x = esp_random() % LCD_B; p.y = -10; }
    if (p.art == RT_REGEN) nass++; else flocken++;
  }
  if (rnWetter == RW_REGEN && nass < RN_REGEN_N)
    rnTeilNeu(RT_REGEN, esp_random() % LCD_B, -(int)(esp_random() % 200), -40, 560, 1, rgb565(150, 200, 255), 0);
  if (rnWetter == RW_SCHNEE && flocken < RN_FLOCKEN_N)
    rnTeilNeu(RT_FLOCKE, esp_random() % LCD_B, -(int)(esp_random() % 200), (int)(esp_random() % 41) - 20, 120 + esp_random() % 80, 2,
              ST77XX_WHITE, 0);
}

static void rnTeileWeg() {
  for (auto &p : rnTeil) {
    if (!p.gemalt) continue;
    if (p.art == RT_REGEN) rnGrund(p.gx, p.gy, 2, 10);
    else rnGrund(p.gx - p.gr, p.gy - p.gr, 2 * p.gr + 1, 2 * p.gr + 1);
    p.gemalt = false;
  }
}
static void rnFleck(int cx, int cy, int r, uint16_t f, int deckt) {      // soft round blot, deckt 0..32, not over the fog
  const int xa = max(0, cx - r), xe = min(LCD_B - 1, cx + r), ya = max((int)tft.kappe, cy - r), ye = min(LCD_H - 1, cy + r);
  if (xa > xe || ya > ye) return;
  uint16_t *p = tft.getBuffer();
  const float w = 1.0f / ((r + 0.7f) * (r + 0.7f));
  for (int j = ya; j <= ye; j++)
    for (int i = xa; i <= xe; i++) {
      const float q = 1 - ((i - cx) * (i - cx) + (j - cy) * (j - cy)) * w;
      if (q > 0) p[j * LCD_B + i] = sbMisch565(p[j * LCD_B + i], f, min(deckt, (int)(q * 2.2f * deckt)));
    }
  tft.neu(xa, ya, xe - xa + 1, ye - ya + 1);
}
static void rnTeileMalen(bool neu) {
  for (auto &p : rnTeil) {
    if (!p.da) continue;
    if (neu) { p.gx = (int)p.x; p.gy = (int)p.y; p.gr = (int)p.r; p.gemalt = true; }
    if (p.art != RT_REGEN) { rnFleck(p.gx, p.gy, p.gr, p.farbe, p.art == RT_RAUCH ? 22 : 30); continue; }
    const int ya = max((int)tft.kappe, (int)p.gy), ye = min((int)LCD_H, p.gy + 10);      // rain: a short streak, stronger at its lower end
    if (p.gx < 0 || p.gx > LCD_B - 2 || ya >= ye) continue;
    uint16_t *z = tft.getBuffer();
    for (int j = ya; j < ye; j++) for (int i = p.gx; i < p.gx + 2; i++) z[j * LCD_B + i] = sbMisch565(z[j * LCD_B + i], p.farbe, 10 + 2 * (j - p.gy));
    tft.neu(p.gx, ya, 2, ye - ya);
  }
}

// ---- Weather
static void rnWetterWahl() {
  static const uint8_t W[RN_UMG_N][3] = {  // percent: rain, snow, fog; the rest is clear
    { 30, 0, 20 }, { 35, 0, 20 }, { 0, 0, 0 }, { 0, 60, 15 }, { 35, 0, 0 }, { 25, 0, 25 }, { 35, 0, 25 }, { 0, 0, 0 } };
  const uint8_t *w = W[rnAlt.umg];
  int z = esp_random() % 100;
  rnWetter = z < w[0] ? RW_REGEN : z < w[0] + w[1] ? RW_SCHNEE : z < w[0] + w[1] + w[2] ? RW_NEBEL : RW_KLAR;
  if (rnWetter == RW_NEBEL && rnTempo > 230) rnWetter = RW_KLAR;
}
static uint16_t rnNebelFarbe() { return rnDunkel() ? rgb565(72, 78, 92) : rgb565(205, 210, 216); }
static void rnNebelKante() {
  for (int x = 6; x < LCD_B; x += 19) tft.fillCircle(x, RN_NEBEL_H - 3, 8 + (x / 19) % 3, rnNebelFarbe());
}

// ---- Items: star = points, shield, small car = one more, ramp = jump, puddle = splash
#define RN_FUND_STERN  3             // points per star
#define RN_SCHUTZ_MS   6000          // shield time
#define RN_HUPE_MS     2500
#define RN_HUPE_WARN   300
enum RnFundArt : uint8_t { RF_STERN, RF_SCHUTZ, RF_AUTO, RF_RAMPE, RF_PFUETZE, RF_N };
static const uint8_t RN_FUND_MASS[RF_N][2] = { { 11, 11 }, { 11, 11 }, { 11, 11 }, { 15, 13 }, { 16, 9 } };
static bool     rnFundDa = false, rnFundGemalt = false, rnFundFertig = false;
static uint8_t  rnFundArt = RF_STERN;
static int16_t  rnFundX = 0, rnFundY = 0, rnFundGy = 0;
static uint32_t rnFundAb = 0, rnSchutzBis = 0, rnHupeSeit = 0;
static bool     rnSchildHat = false, rnSchildGemalt = false;

static SbFA rnFundFarbe(uint8_t art, float x, float y) {     // one sample of an item, x and y from its middle
  static const SbF NIX = { 0, 0, 0 }, W = { 1, 1, 1 };
  switch (art) {
    case RF_STERN: {                                          // star with five points: edge by the angle from the nearest point
      const float rho = sqrtf(x * x + y * y);
      float t = fmodf(atan2f(y, x) + PI / 2 + 4 * PI, 2 * PI / 5);
      if (t > PI / 5) t = 2 * PI / 5 - t;
      const float rand = 11 * 5 * 0.5878f / (11 * sinf(t) + 5 * sinf(PI / 5 - t));
      if (rho > rand) break;
      SbF c = sbMix(SbF{ 1, 0.95f, 0.45f }, SbF{ 0.98f, 0.6f, 0.04f }, sbG(0.5f + (x + y) / 20));
      if (rho < 3.5f) c = sbMix(c, W, 0.5f * (1 - rho / 3.5f));
      return { rho > rand - 1 ? c * 0.72f : c, 1 };
    }
    case RF_SCHUTZ:
      if (Pinsel::kasten(x, y, 0.5f, -3.5f, 17, 11, 2) < 0 || rnDrei(x, y, -8, 0, 9, 0, 0.5f, 8.5f))
        return { sbMix(SbF{ 0.35f, 0.68f, 1 }, SbF{ 0.08f, 0.42f, 0.9f }, sbG(0.5f + (x + y * 0.6f) / 14)) + SbF{ 0.25f, 0.25f, 0.25f } * sbG(1 - ((x + 3.5f) * (x + 3.5f) + (y + 5) * (y + 5)) / 9), 1 };
      if (Pinsel::kasten(x, y, 0.5f, -4.5f, 21, 13, 3) < 0 || rnDrei(x, y, -10, 0, 11, 0, 0.5f, 11.5f)) return { W * (y > 2 ? 0.88f : 1.0f), 1 };
      break;
    case RF_AUTO: {                                           // a small car of your own on a white disc
      const SbFA a = rnAutoMalen(15 + x / 0.36f, 24 + y / 0.36f, { 0.9f, 0.12f, 0.14f }, 1);
      const float rho = sqrtf(x * x + y * y);
      if (a.a > 0) return a;
      if (rho > 11.2f) break;
      return { rho > 9.8f ? SbF{ 0.6f, 0.78f, 1 } : W * (1 - 0.1f * sbG((x + y) / 14 + 0.5f)), 1 };
    }
    case RF_RAMPE:                                            // ramp with two chevrons
      if (!rnRe(x, y, -15.5f, -13.5f, 15.5f, 13.5f)) break;
      if (y < -9.5f) return { W, 1 };
      for (int k = 0; k < 2; k++)
        if (rnDrei(x, y, -10, 1 + k * 11, 10, 1 + k * 11, 0, -7 + k * 11) && !rnDrei(x, y, -5.5f, 1 + k * 11, 5.5f, 1 + k * 11, 0, -3.2f + k * 11)) return { W, 1 };
      return { SbF{ 0.98f, 0.5f, 0.08f } * ((1.12f - 0.3f * (y + 13) / 27) * (fabsf(x) > 14 ? 0.75f : 1.0f)), 1 };
    case RF_PFUETZE: {                                        // puddle: you see the road through it
      const float d = min(Pinsel::kasten(x, y, 0.5f, 1, 33, 14, 7), Pinsel::kasten(x, y, 1.5f, 0.5f, 21, 19, 8));
      if (d > 0) break;
      if (rnRe(x, y, -7, -5, 3, -2.5f)) return { { 0.8f, 0.92f, 1 }, 0.9f };
      return { d > -1.3f ? SbF{ 0.2f, 0.42f, 0.66f } : sbMix(SbF{ 0.42f, 0.7f, 0.92f }, SbF{ 0.28f, 0.56f, 0.84f }, sbG(0.5f + y / 12)), 0.86f };
    }
  }
  return { NIX, 0 };
}
static void rnFundMalen(uint8_t art, int x, int y) {
  static SbSprite s[RF_N];
  const int hb = RN_FUND_MASS[art][0], hh = RN_FUND_MASS[art][1];
  if (!s[art].px) sbSpriteFein(s[art], 2 * hb + 1, 2 * hh + 1, 3, [&](float px, float py) { return rnFundFarbe(art, px - hb - 0.5f, py - hh - 0.5f); });
  rnBildMalen(s[art], x - hb, y - hh, 0);
}

// Panel: button and record before the start, score after a crash
// The cockpit race shares the start panel (cockpit.h)
static void cockpitTafel(uint32_t rekord);
static void cockpitStarten();

static void rnTafel(bool start) {
  if (start) { cockpitTafel(rnRekord); rnTafelDa = true; return; }
  sbDreh = 0;
  sbKlippY = LCD_H;
  sbEndeTafel(rnPunkte, rnRekord, rnNeuRekord, { 0.55f, 0.62f, 0.9f });
  sbAltN = 0;
  rnTafelDa = true;
}

static SbFA rnHudFeld(float x, float y, float b, float h) {  // dark panel with a light rim
  const float d = Pinsel::kasten(x, y, b / 2, h / 2, b, h, 9);
  if (d > 0) return { { 0, 0, 0 }, 0 };
  if (d > -1.3f) return { sbMix(SbF{ 0.62f, 0.72f, 1 }, SbF{ 0.3f, 0.38f, 0.62f }, y / h), 1 };
  return { sbMix(SbF{ 0.09f, 0.11f, 0.2f }, SbF{ 0.03f, 0.04f, 0.09f }, y / h) + SbF{ 0.05f, 0.06f, 0.08f } * sbG(1 - (y - 1.5f) / 5), 1 };
}
static void rnHud() {
  static SbSprite feld[2], pfeil[2], klein[2], zahl;         // panels, jump arrow and small cars are painted once, the number when it changes
  static uint32_t zahlWert = 0xFFFFFFFF;
  if (!feld[0].px) {
    sbSpriteFein(feld[0], 50, 44, 3, [](float x, float y) { return rnHudFeld(x, y, 50, 44); });
    sbSpriteFein(feld[1], 29, 29, 3, [](float x, float y) { return rnHudFeld(x, y, 29, 29); });
    for (int k = 0; k < 2; k++) {
      sbSpriteFein(pfeil[k], 21, 22, 3, [k](float x, float y) -> SbFA {            // arrow up: the jump is ready (green) or not
        const bool drin = sbImDreieck(x, y, 1, 11.5f, 20, 11.5f, 10.5f, 0.5f) || (x >= 7 && x < 14 && y >= 11 && y < 21.5f);
        return { (k ? SbF{ 0.15f, 0.95f, 0.3f } : SbF{ 0.26f, 0.27f, 0.3f }) * (x < 10.5f ? 1.1f : 0.85f), drin ? 1.0f : 0.0f };
      });
      sbSpriteFein(klein[k], 9, 13, 3, [k](float x, float y) { return rnAutoMalen(x * 30 / 9, y * 48 / 13, k ? SbF{ 0.9f, 0.12f, 0.14f } : SbF{ 0.24f, 0.25f, 0.28f }, k); });
    }
  }
  const int16_t kappe = tft.kappe;
  tft.kappe = 0;
  const bool gelb = (int32_t)(rnGelbBis - millis()) > 0;
  if (zahlWert != (rnPunkte | (uint32_t)gelb << 31)) {       // the score glows yellow for a moment after a point
    char z[8];
    zahlWert = rnPunkte | (uint32_t)gelb << 31;
    snprintf(z, sizeof(z), "%u", rnPunkte);
    if (gelb) sbSchrift(zahl, z, 13, { 1, 1, 0.75f }, { 1, 0.82f, 0.15f }, { 0.8f, 0.4f, 0 });
    else      sbSchrift(zahl, z, 13, { 1, 1, 1 }, { 0.8f, 0.87f, 1 }, { 0.1f, 0.2f, 0.6f });
  }
  rnBildMalen(feld[0], 95, 6, 0);
  rnBildMalen(zahl, MITTE_X - zahl.b / 2, 21 - zahl.h / 2, 0);
  rnBildMalen(feld[1], 62, 6, 0);
  rnBildMalen(pfeil[!rnSprungBis && (int32_t)(millis() - rnSprungAb) >= 0], 66, 9, 0);
  for (int i = 0; i < RN_LEBEN; i++) rnBildMalen(klein[i < rnLeben], MITTE_X - 18 + i * 14, 34, 0);
  if (rnSchildHat) {
    rnBildMalen(feld[1], 149, 6, 0);
    rnFundMalen(RF_SCHUTZ, 163, 20);
  }
  rnSchildGemalt = rennSchild = rnSchildHat;
  tft.kappe = kappe;
}

// Redraw everything
static void rnAllesMalen() {
  rnGrund(0, 0, LCD_B, LCD_H);
  for (auto &g : rnDing) if (g.da) { rnDingMalen(g); g.gy = g.y; g.gemalt = true; }
  for (auto &g : rnGegner) g.gemalt = false;
  rnPolGemalt = rnBlitzGemalt = rnKegelGemalt = rnFundGemalt = false;
  rnIchGx = (int)rnIchX;
  rnIchGy = (int)rnIchY;
  rnAuto(rnIchGx, rnIchGy, rnFarbe(255), true);
  rnKasten = { (int16_t)(rnIchGx - RN_AUTO_B / 2), rnIchGy, RN_AUTO_B, RN_AUTO_H };
  rnIchGemalt = true;
  rnTafelDa = rnNebelDa = false;
}

static void rnZuruecksetzen(uint8_t umg, bool nacht) {
  for (auto &g : rnGegner) g.da = false;
  rnAlt.von = esp_random() % 2;
  rnAlt.bis = rnAlt.von + 2;
  rnAlt.umg = rnUmgVor = umg;
  rnAlt.nacht = nacht;
  rnNeu = rnAlt;
  rnWechsel = false;
  for (auto &g : rnDing) g = {};
  for (int y = LCD_H - 10; y > 0; y -= 48) rnDingSetzen(y, rnDingSeite(y));
  rnBisDing = 30;
  rnSpur = rnAlt.von + 1;
  rnIchX = rnSpurX(rnSpur);
  rnIchY = RN_ICH_Y;
  rnWeg = 0;
  rnTempo = RN_TEMPO0;
  rnBisNeu = 40;
  rnPunkte = rnUmgPunkte = 0;
  rnLeben = RN_LEBEN;
  rnBlinkBis = rnSchonBis = rnSchutzBis = 0;
  rnBlinker = 0;
  rnZwang = false;
  rnFundDa = rnFundFertig = rnSchildHat = rnKnapp = false;
  rnHupeSeit = rnSprungBis = rnGelbBis = 0;
  rnLenkSeit = millis() - 1000;
  rnSprungAb = rnRauchAb = millis();
  for (auto &p : rnTeil) p = {};
  rnTempo = RN_TEMPO0;
  rnWetterWahl();
  rnWetterOffen = false;
  rnPolDa = false;
  rnPolBis = 0;
  rnPolAb = 0;
  rnBlitzBis = 0;
  rnNeuRekord = false;
  rennTempo = 0;
  rennPolizei = 0;
  rennBummSeit = 0;
  rennSchild = false;
}

static void rnPhaseSetzen(uint8_t p) {
  rnPhase = p;
  rnSeit = millis();
  rennSeit = rnSeit;
  rennPhase = p;
}

static uint8_t rnUmgWahl(bool unterwegs) {
  uint8_t u;
  do u = esp_random() % (unterwegs ? RN_UMG_N : RN_TUNNEL);
  while (u == rnAlt.umg || u == rnUmgVor);
  return u;
}

static bool rnNachtWahl() { return esp_random() % 100 < 25; }

static void rnLos() {                      // New race: count down, then drive
  if (rnPhase == RN_BEREIT) rnZuruecksetzen(rnAlt.umg, rnAlt.nacht);
  else rnZuruecksetzen(rnUmgWahl(false), rnNachtWahl());
  rnAllesMalen();
  rnHud();
  rnZahl = 0;
  rnPhaseSetzen(RN_ZAEHLEN);
  rennZahl = 3;
  tonSpielen(RENN_TON_START);
}

static void zeigeRennen() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  anzeige = ANZ_RENNEN;
  aktivSeit = millis();
  rnRekord = nvs.isKey("rennbest") ? nvs.getUShort("rennbest", 0) : 0;
  rnZuruecksetzen(rnUmgWahl(false), rnNachtWahl());
  rnAllesMalen();
  rnTafel(true);
  rnPhaseSetzen(RN_BEREIT);
  rnBild = millis();
  if (wecken) blkBlende(BLK_HELL);
}

static void rnBlinkerAn(int seite) {
  rnBlinker = seite;
  rnBlinkerSeit = millis();
}

// left (-1) or right (1)
static void rennenLenken(int richtung) {
  if (rnPhase == RN_BEREIT || (rnPhase == RN_UNFALL && millis() - rnSeit >= RN_BUMM_MS)) { rnLos(); return; }
  if (rnPhase != RN_FAHREN || !richtung || rnZwang) return;
  int ziel = rnSpur + richtung;
  if (ziel < 0 || ziel >= RN_SPUREN || !rnGibt(ziel, rnIchY, RN_FREI)) return;
  for (auto &g : rnGegner) {
    float ab = rnIchY - g.y - g.lang;
    if (g.da && !g.raus && !g.schub && !g.extra && !rnSprungBis && rnSpurVon(g.x) == rnSpur && ab >= 0 && ab < RN_KNAPP + 0.1f * rnTempo)
      g.extra = rnKnapp = true;
  }
  rnSpur = ziel;
  rnBlinkerAn(richtung);
}

static void rnSprungLos(uint32_t jetzt, uint32_t dauer) {
  rnSprungSeit = jetzt;
  rnSprungBis = (jetzt + dauer) | 1;
  if (!rnPolDa) tonSpielen(RENN_TON_SPRUNG);
}

static RnAuto *rnNeuerGegner(int spur, int lang = RN_AUTO_H) {
  for (auto &g : rnGegner)
    if (!g.da && !g.gemalt) {
      g = {};
      g.da = true;
      g.farbe = esp_random() % 8;
      g.x = g.zielX = rnSpurX(spur);
      g.lang = lang;
      g.y = -lang - 4;
      return &g;
    }
  return nullptr;
}

// New row of cars, one lane always stays free
static void rnReihe(float t) {
  const int lang = t > RN_LASTER_AB && esp_random() % 100 < 18 ? RN_LASTER_H : RN_AUTO_H;
  const float y = -lang - 4;
  int darf[RN_SPUREN], n = 0, spuren = 0;
  for (int k = 0; k < RN_SPUREN; k++) {
    if (rnDrin(rnAlt, k) && rnDrin(rnNeu, k)) spuren++;
    if (rnGegnerDarf(k, y, lang)) darf[n++] = k;
  }
  if (!n) { rnBisNeu = 30; return; }
  int i = esp_random() % n;
  if (esp_random() % 2) for (int j = 0; j < n; j++) if (darf[j] == rnSpur) i = j;
  RnAuto *g = rnNeuerGegner(darf[i], lang);
  bool paar = n > 1 && lang == RN_AUTO_H && spuren > 2 && (spuren > 3 ? t > 12 && esp_random() % 100 < 45 : t > 30 && esp_random() % 100 < 20);
  if (paar) rnNeuerGegner(darf[(i + 1 + esp_random() % (n - 1)) % n]);
  else if (g && t > RN_WECHSLER_AB && esp_random() % 100 < 35) g->will = esp_random() % 2 ? 1 : -1;
  rnBisNeu = 140 + esp_random() % 80 + (paar ? 40 : 0) + (spuren < 3 ? 60 : 0) + lang - RN_AUTO_H;
}

static void rnPunkt(uint8_t n) {           // a chime every ten points
  uint16_t vor = rnPunkte;
  rnPunkte += n;
  if (rnPunkte / 10 != vor / 10) tonSpielen(RENN_TON_PLING);
}

// Pushed from the side: one lane further, true if it lands in the grass
static bool rnSchieben(RnAuto &g, int r, float v) {
  int spur = rnSpurVon(g.x) + r;
  g.schub = true;
  g.zieht = false;
  g.will = g.blink = 0;
  g.vs = v;
  if (spur >= 0 && spur < RN_SPUREN && rnGibt(spur, g.y, 0, g.lang)) { g.zielX = rnSpurX(spur); return false; }
  g.zielX = rnKante(r > 0, (int)g.y + g.lang / 2) + r * RN_GRAS_X;
  g.raus = g.gezaehlt = true;
  return true;
}

// Hit: the car flies off sideways
static void rnRauschen(RnAuto &g, int r) {
  int spur = rnSpurVon(g.x);
  if (!rnGibt(spur - 1, g.y))      r = -1;
  else if (!rnGibt(spur + 1, g.y)) r = 1;
  else if (!r)                     r = esp_random() % 2 ? 1 : -1;
  g.schub = g.raus = g.gezaehlt = true;
  g.zieht = false;
  g.will = g.blink = 0;
  g.vs = RN_RAUSCH_V;
  g.zielX = r < 0 ? -RN_AUTO_B : LCD_B + RN_AUTO_B;
}

// Another car changes lanes: indicate first, only if there is room
static bool rnWechselGeht(const RnAuto &g, float warten) {
  int ziel = rnSpurVon(g.x) + g.will;
  const float v = RN_GEGNER_V * rnTempo, y = g.y + v * warten;
  if (ziel < 0 || ziel >= RN_SPUREN || !rnGegnerDarf(ziel, g.y, g.lang)) return false;
  if (ziel == rnSpur && (rnWechsel || rnPolDa || rnPolAb)) return false;
  if (y + g.lang > rnIchY - 6) return false;
  if (ziel == rnSpur && rnIchY - y - g.lang < v * (RN_SPUR_B / RN_WECHSEL_V + 0.5f)) return false;
  for (auto &o : rnGegner)
    if (&o != &g && o.da && !o.raus && o.y < g.y + g.lang + 30 && g.y < o.y + o.lang + 30 &&
        (rnSpurVon(o.x) == ziel || rnSpurVon(o.zielX) == ziel)) return false;
  return true;
}
static void rnWechsler(RnAuto &g, uint32_t jetzt, float dt) {
  if (g.zieht) {
    float s = RN_WECHSEL_V * dt;
    if (fabsf(g.zielX - g.x) > s) { g.x += g.zielX > g.x ? s : -s; return; }
    g.x = g.zielX;
    g.zieht = false;
    g.will = g.blink = 0;
  } else if (g.will && !g.blink) {
    if (!rnWechselGeht(g, RN_WARN_MS / 1000.0f)) g.will = -g.will;
    if (!rnWechselGeht(g, RN_WARN_MS / 1000.0f)) { g.will = 0; return; }
    g.blink = g.will;
    g.blinkSeit = jetzt;
  } else if (g.blink && jetzt - g.blinkSeit >= RN_WARN_MS) {
    if (!rnWechselGeht(g, 0)) { g.will = g.blink = 0; return; }
    g.zieht = true;
    g.zielX = rnSpurX(rnSpurVon(g.x) + g.blink);
  }
}

// White: shield or horn
static void rnSpezial() {
  uint32_t jetzt = millis();
  if (rnSchildHat) {
    rnSchildHat = false;
    rnSchutzBis = jetzt + RN_SCHUTZ_MS;
    if (!rnPolDa) tonSpielen(RENN_TON_PLING);
    return;
  }
  if (rnHupeSeit && jetzt - rnHupeSeit < RN_HUPE_MS) return;
  rnHupeSeit = jetzt | 1;
  if (!rnPolDa) tonSpielen(RENN_TON_HUPE);
  RnAuto *vorn = nullptr;
  for (auto &g : rnGegner)
    if (g.da && !g.schub && !g.raus && !g.zieht && g.y > -g.lang / 2 && g.y + g.lang < rnIchY &&
        rnSpurVon(g.x) == rnSpur && (!vorn || g.y > vorn->y)) vorn = &g;
  if (!vorn) return;
  int seite = esp_random() % 2 ? 1 : -1;
  for (int k = 0; k < 2; k++, seite = -seite) {
    vorn->will = seite;
    vorn->blink = 0;
    if (!rnWechselGeht(*vorn, RN_HUPE_WARN / 1000.0f)) { vorn->will = 0; continue; }
    vorn->blink = seite;
    vorn->blinkSeit = jetzt - (RN_WARN_MS - RN_HUPE_WARN);
    return;
  }
}

static void rennenTaste(uint8_t neu) {
  if (rnPhase == RN_BEREIT) {              // start panel: green = this race, red = cockpit
    if (neu & T_GRUEN) rnLos(); else if (neu & T_ROT) cockpitStarten();
    return;
  }
  const uint8_t beide = T_GRUEN | T_ROT;
  uint32_t jetzt = millis();
  if ((neu & beide) && rnPhase == RN_FAHREN && ((neu | tastenJetzt) & beide) == beide &&
      ((neu & beide) == beide || jetzt - rnLenkSeit < RN_PAAR_MS)) {
    if ((neu & beide) != beide && rnLenkWohin && !rnZwang) {
      int zurueck = rnSpur - rnLenkWohin;
      if (rnGibt(zurueck, rnIchY, RN_FREI)) rnSpur = zurueck;
      rnBlinker = 0;
      if (rnKnapp) for (auto &g : rnGegner) if (rnSpurVon(g.x) == zurueck) g.extra = false;
      rnKnapp = false;
    }
    rnLenkSeit = jetzt - 1000;
    if (!rnSprungBis && (int32_t)(jetzt - rnSprungAb) >= 0) rnSprungLos(jetzt, RN_SPRUNG_MS);
    return;
  }
  if (neu & beide) {
    int vor = rnSpur;
    rennenLenken(neu & T_GRUEN ? -1 : 1);
    rnLenkWohin = rnSpur - vor;
    rnLenkSeit = jetzt;
  }
  else if (neu & T_WEISS) { if (rnPhase == RN_FAHREN) rnSpezial(); else rennenLenken(0); }
}

// Pick the next stretch of road
static void rnStueckWaehlen() {
  uint8_t v[16], b[16];
  int n = 0;
  for (int von = 0; von < RN_SPUREN; von++)
    for (int bis = von + 1; bis < RN_SPUREN; bis++)
      if (abs(von - rnAlt.von) <= 1 && abs(bis - rnAlt.bis) <= 1 && bis - von != rnAlt.bis - rnAlt.von) { v[n] = von; b[n++] = bis; }
  int i = esp_random() % n;
  rnNeu = { v[i], b[i], rnAlt.umg, rnAlt.nacht };
  uint16_t dauer = rnAlt.umg == RN_TUNNEL ? RN_UMG_PUNKTE / 2 : rnAlt.umg == RN_BRUECKE ? RN_UMG_PUNKTE * 2 / 3 : RN_UMG_PUNKTE;
  if (rnPunkte - rnUmgPunkte >= dauer) {
    rnNeu.umg = rnUmgWahl(true);
    rnNeu.nacht = rnNachtWahl();
    rnUmgVor = rnAlt.umg;
    rnUmgPunkte = rnPunkte;
  }
  rnKeilY = -RN_ANSAGE;
  rnWechsel = true;
}

// one car less, false = that was the last
static bool rnAutoWeg(uint32_t jetzt) {
  if (rnLeben) rnLeben--;
  rnKnapp = false;
  if (!rnLeben) return false;
  rnBlinkBis = jetzt + RN_BLINK_MS;
  tonSpielen(RENN_TON_BUMM);
  return true;
}

// crash, but not the last one
static void rnBlitzLos(uint32_t jetzt, int x, int y) {
  rnBlitzBis = jetzt + RN_BLITZ_MS;
  rnBlitzX = x;
  rnBlitzY = y;
  rennBummSeit = jetzt ? jetzt : 1;
}

static void rnPolizeiLos(uint32_t jetzt) {
  rnPolBis = jetzt + RN_POL_MS;
  rennPolizei = 1;
  tonSpielen(RENN_TON_POLIZEI);
  if (rnPolDa) return;
  rnPolDa = true;
  rnPolX = rnIchX;
  rnPolY = LCD_H + 4;
}

// Move road, roadside and items down by d rows
static void rnStreckeWeiter(uint32_t jetzt, int d) {
  if (rnWechsel) {
    int vor = rnKeilY;
    rnKeilY += d;
    for (int s = 0; s < 2; s++) {
      if (s ? rnNeu.bis >= rnAlt.bis : rnNeu.von <= rnAlt.von) continue;
      for (int o = 220; o <= 400; o += 180)
        if (vor + o < -12 && rnKeilY + o >= -12) rnDingSetzen(rnKeilY + o, s, RD_SCHILD);
    }
    if (vor < RN_ICH_Y && rnKeilY >= RN_ICH_Y)
      rnWetterOffen = rnNeu.umg != rnAlt.umg || esp_random() % 100 < 35;
    if (vor - RN_KEIL >= LCD_H) {
      rnAlt = rnNeu;
      rnWechsel = false;
      if (rnWetterOffen) rnWetterWahl();
      rnWetterOffen = false;
      rnStueckAb = jetzt + RN_STUECK_MS + esp_random() % 5000;
    }
  } else if ((int32_t)(jetzt - rnStueckAb) >= 0 && !rnPolDa && !rnPolAb) rnStueckWaehlen();

  for (auto &g : rnDing) if (g.da) g.y += d;
  rnBisDing -= d;
  if (rnBisDing <= 0) rnBisDing = rnDingSetzen(-20, rnDingSeite(-20)) ? 40 + esp_random() % 30 : 8;

  if (rnFundDa) { rnFundY += d; return; }
  if ((int32_t)(jetzt - rnFundAb) < 0 || rnFundGemalt) return;
  int k = esp_random() % RN_SPUREN;
  if (!rnDrin(rnAlt, k) || !rnDrin(rnNeu, k)) return;
  uint8_t z = esp_random() % 100;
  bool trocken = rnAlt.umg == RN_WUESTE || rnAlt.umg == RN_TUNNEL;
  rnFundArt = z < 18 ? RF_SCHUTZ : z < 34 && rnLeben < RN_LEBEN ? RF_AUTO : z < 55 ? RF_RAMPE
              : !trocken && z < (rnWetter == RW_REGEN ? 85 : 68) ? RF_PFUETZE : RF_STERN;
  rnFundX = rnSpurX(k);
  rnFundY = -RN_FUND_MASS[rnFundArt][1] - 1;
  rnFundDa = true;
  rnFundFertig = false;
}

static void rennenUpdate() {
  if (anzeige != ANZ_RENNEN) return;
  uint32_t jetzt = millis();
  if (jetzt - rnBild < RN_BILD_MS) return;
  float dt = min(0.05f, (jetzt - rnBild) / 1000.0f);
  rnBild = jetzt;
  uint32_t d = jetzt - rnSeit;

  if (rnPhase == RN_ZAEHLEN) {
    uint8_t z = d >= RN_ZAEHL_MS ? 0 : 3 - d / 1000;
    if (z == rnZahl) return;
    rnZahl = z;
    rennZahl = z;
    rnGrund(70, 84, 100, 92);
    if (z) {
      char t[2] = { (char)('0' + z), 0 };
      static SbSprite zs;
      sbSchrift(zs, t, 44, { 1, 1, 1 }, { 0.82f, 0.9f, 1 }, { 0.15f, 0.35f, 1 });
      rnBildMalen(zs, MITTE_X - zs.b / 2, 130 - zs.h / 2, 0);
    } else {
      rnPhaseSetzen(RN_FAHREN);
      rnFahrSeit = jetzt;
      rnStueckAb = jetzt + RN_STUECK_MS;
      rnFundAb = jetzt + 4000;
    }
    return;
  }
  if (rnPhase == RN_UNFALL) {
    if (!rnTafelDa && d >= RN_BUMM_MS) rnTafel(false);
    return;
  }
  if (rnPhase != RN_FAHREN) return;
  struct Kappe {
    ~Kappe() { tft.kappe = 0; }
  } kappe;

  // move
  float t = (jetzt - rnFahrSeit) / 1000.0f;
  rnTempo = min(RN_TEMPO_MAX, RN_TEMPO0 + RN_TEMPO_PLUS * t);
  rennTempo = (uint8_t)(255 * (rnTempo - RN_TEMPO0) / (RN_TEMPO_MAX - RN_TEMPO0));
  float dy = rnTempo * dt, dg = dy * RN_GEGNER_V;
  int weg = (int)rnWeg;
  rnWeg += dy;
  weg = (int)rnWeg - weg;
  if (rnWeg >= RN_MUSTER) rnWeg -= RN_MUSTER;
  rnStreckeWeiter(jetzt, weg);

  for (auto &g : rnGegner) {
    if (!g.da) continue;
    g.y += g.raus && !g.schub ? dy : dg;
    if (g.schub) {
      float s = g.vs * dt;
      if (fabsf(g.zielX - g.x) > s) { g.x += g.zielX > g.x ? s : -s; continue; }
      g.x = g.zielX;
      g.schub = false;
      if (g.x < 0 || g.x > LCD_B) g.da = false;
    } else if (!g.raus) {
      rnWechsler(g, jetzt, dt);
      int k = rnSpurVon(g.x);
      if (!rnGibt(k, g.y, 0, g.lang)) rnSchieben(g, k < rnNeu.von ? -1 : 1, RN_SCHUB_V);
    }
  }

  if (!rnGibt(rnSpur, rnIchY, RN_FREI)) {
    int vor = rnSpur;
    rnSpur = constrain(rnSpur, max(rnAlt.von, rnNeu.von), min(rnAlt.bis, rnNeu.bis));
    rnBlinkerAn(rnSpur > vor ? 1 : -1);
    rnZwang = true;
  }
  float ziel = rnSpurX(rnSpur), schritt = RN_LENK_V * dt, ichVor = rnIchX;
  int lenkt = ziel > rnIchX ? 1 : ziel < rnIchX ? -1 : 0;    // lane change
  if (fabsf(ziel - rnIchX) <= schritt) rnIchX = ziel;
  else rnIchX += ziel > rnIchX ? schritt : -schritt;
  if (rnKnapp && rnIchX == ziel) {
    rnKnapp = false;
    rnPunkt(1);
    rnGelbBis = jetzt + 600;
  }
  if (rnZwang) {
    rnSchonBis = jetzt + RN_SCHON_MS;
    if (rnIchX == ziel) rnZwang = false;
  }
  bool jagd = rnPolDa && (int32_t)(rnPolBis - jetzt) > 0;
  float zy = jagd ? RN_ICH_Y - RN_POL_VOR : RN_ICH_Y, sy = 140 * dt;
  if (fabsf(zy - rnIchY) <= sy) rnIchY = zy;
  else rnIchY += zy > rnIchY ? sy : -sy;

  rnBisNeu -= dg;                          // new cars
  if (rnBisNeu <= 0) rnReihe(t);

  // stay in the air while a car is below
  if (rnSprungBis) {
    bool unten = false;
    for (auto &g : rnGegner) {
      if (!g.da || g.raus || g.schub || fabsf(g.x - rnIchX) >= RN_AUTO_B - 4 || g.y > rnIchY + RN_AUTO_H || g.y + g.lang < rnIchY - 6) continue;
      unten = true;
      if (!g.extra) { g.extra = true; rnPunkt(1); rnGelbBis = jetzt + 600; }
    }
    if (unten && (int32_t)(rnSprungBis - jetzt) < 160 && jetzt - rnSprungSeit < RN_SPRUNG_MAX) rnSprungBis = (jetzt + 160) | 1;
    if ((int32_t)(rnSprungBis - jetzt) <= 0) {
      rnSprungBis = 0;
      rnSprungAb = jetzt + RN_SPRUNG_PAUSE;
      if ((int32_t)(rnSchonBis - jetzt) < 250) rnSchonBis = jetzt + 250;
    }
  }
  const bool luft = rnSprungBis != 0;

  // overtaken, pushed, hit
  bool bumm = false, blinkt = (int32_t)(rnBlinkBis - jetzt) > 0;
  bool schutz = (int32_t)(rnSchutzBis - jetzt) > 0, schon = (int32_t)(rnSchonBis - jetzt) > 0;
  int bx = 0, by = 0, raus = 0;
  for (auto &g : rnGegner) {
    if (!g.da || g.schub || g.raus) continue;
    if (!g.gezaehlt && g.y > rnIchY + RN_AUTO_H) { g.gezaehlt = true; rnPunkt(1); }
    if (luft) continue;
    float ax = fabsf(g.x - rnIchX), px = RN_AUTO_B - 6 - ax;
    float py = min(g.y + g.lang, rnIchY + RN_AUTO_H) - 4 - (max(g.y, rnIchY) + 3);       // overlap: across, along
    if (px <= 0 || py <= 0) continue;
    int r = ax > 2 ? (g.x > rnIchX ? 1 : -1) : 0;
    if (schon) {
      rnSchieben(g, r ? r : lenkt ? lenkt : 1, RN_SCHUB_V);
      continue;
    }
    // from the side: you are changing lanes towards it
    if (lenkt && (g.x - ichVor) * lenkt > 0 && py > min(px, 12.0f)) {
      if (rnSchieben(g, lenkt, RN_SCHUB_V)) raus++;
      continue;
    }
    if (g.zieht && !lenkt) { rnSchieben(g, r ? r : 1, RN_SCHUB_V); continue; }
    if (schutz) { rnPunkt(1); rnRauschen(g, r); continue; }
    bx = ((int)g.x + (int)rnIchX) / 2;
    by = (max((int)g.y, (int)rnIchY) + min((int)g.y + g.lang, (int)rnIchY + RN_AUTO_H)) / 2;
    if (blinkt || rnAutoWeg(jetzt)) {
      rnRauschen(g, r);
      rnBlitzLos(jetzt, bx, by);
      if (!rnPolAb) rnPolAb = (jetzt + RN_POL_WARTE) | 1;
      blinkt = true;
      continue;
    }
    bumm = true;
  }
  for (auto &s : rnGegner) {                                 // a pushed car takes the next one along
    if (!s.da || !s.schub || s.raus) continue;
    for (auto &o : rnGegner)
      if (o.da && !o.schub && !o.raus && fabsf(s.x - o.x) < RN_AUTO_B - 2 && s.y < o.y + o.lang - 6 && o.y < s.y + s.lang - 6 &&
          rnSchieben(o, s.zielX > s.x ? 1 : -1, s.vs)) raus++;
  }
  if (raus) {                                                // in the grass: counts double and the police comes
    rnPunkte += 2 * raus;
    rnPolAb = jetzt | 1;
  }
  if (rnPolAb && (int32_t)(jetzt - rnPolAb) >= 0) {
    rnPolAb = 0;
    rnPolizeiLos(jetzt);
  }

  // items
  const int fh = RN_FUND_MASS[rnFundArt][1];
  if (rnFundDa && !rnFundFertig && !luft && fabsf(rnFundX - rnIchX) < 22 && rnFundY + fh > rnIchY && rnFundY - fh < rnIchY + RN_AUTO_H - 10) {
    if (rnFundArt == RF_RAMPE) {
      rnFundFertig = true;
      rnPunkt(2);
      rnSprungLos(jetzt, RN_RAMPE_MS);
    } else if (rnFundArt == RF_PFUETZE) {
      rnFundFertig = true;
      rnPunkt(1);
      for (int k = 0; k < 8; k++)
        rnTeilNeu(RT_SPRITZER, rnFundX + (k % 2 ? 12 : -12), rnIchY + 14, (k % 2 ? 1 : -1) * (40.0f + esp_random() % 110),
                  -60.0f - esp_random() % 120, 2 + k % 3 / 2, rgb565(130, 200, 250), jetzt + 420);
    } else {
      rnFundDa = false;
      if (rnFundArt == RF_STERN) rnPunkte += RN_FUND_STERN;
      if (rnFundArt == RF_AUTO && rnLeben < RN_LEBEN) rnLeben++;
      if (rnFundArt == RF_SCHUTZ) rnSchildHat = true;
      if (!rnPolDa) tonSpielen(RENN_TON_PLING);
    }
  }
  if (rnFundDa && rnFundY - fh > LCD_H) rnFundDa = false;
  if (rnFundDa) rnFundAb = jetzt + 3500;
  rnTeileWeiter(jetzt, dt);

  // police: follows and catches up in the same lane
  if (rnPolDa && (int32_t)(rnPolBis - jetzt) <= 0) {
    rennPolizei = 0;
    rnPolY += 200 * dt;
    if (rnPolY > LCD_H) rnPolDa = false;
  } else if (rnPolDa) {
    float s = RN_POL_LENK_V * dt, fang = rnIchY + RN_AUTO_H - 4;
    if (fabsf(rnIchX - rnPolX) <= s) rnPolX = rnIchX;
    else rnPolX += rnIchX > rnPolX ? s : -s;
    bool hinter = fabsf(rnIchX - rnPolX) < 14;
    if (rnPolY > RN_POL_Y) rnPolY = max((float)RN_POL_Y, rnPolY - 160 * dt);
    else if (hinter)       rnPolY -= RN_POL_NAH_V * dt;
    else                   rnPolY = min((float)RN_POL_Y, rnPolY + 2 * RN_POL_NAH_V * dt);
    if (rnPolY <= fang) {
      rnPolY = fang;
      if (hinter && !blinkt && !schutz && !luft) {                    // caught: one car less
        rnPolBis = jetzt;
        rnPolAb = 0;
        bx = (int)rnIchX;
        by = (int)rnIchY + RN_AUTO_H;
        if (rnAutoWeg(jetzt)) { blinkt = true; rnBlitzLos(jetzt, bx, by); }
        else bumm = true;
      }
    }
  }
  if (rnPolDa)
    for (auto &g : rnGegner)
      if (g.da && !g.schub && !g.raus && fabsf(g.x - rnPolX) < RN_AUTO_B - 4 && g.y < rnPolY + RN_AUTO_H - 6 && rnPolY < g.y + g.lang - 6)
        rnRauschen(g, g.x > rnPolX ? 1 : -1);

  // draw: erase first, then road, items, cars, weather, score
  const bool nebel = rnWetter == RW_NEBEL;
  static uint16_t nebelVor = 0;
  if (nebel != rnNebelDa || (nebel && nebelVor != rnNebelFarbe())) {
    nebelVor = rnNebelFarbe();
    if (nebel) tft.fillRect(0, 0, LCD_B, RN_NEBEL_H, rnNebelFarbe());
    else rnGrund(0, 0, LCD_B, RN_NEBEL_H + RN_NEBEL_K);
    rnNebelDa = nebel;
  }
  if (nebel) {
    if (rnSchildGemalt && !rnSchildHat) tft.fillRect(149, 6, 29, 29, rnNebelFarbe());
    tft.kappe = RN_NEBEL_H;
    rnGrund(0, RN_NEBEL_H, LCD_B, RN_NEBEL_K);
  }
  rnTeileWeg();
  // the pictures have soft edges and the headlights add light: erase each one before it is painted again
  for (auto &g : rnGegner)
    if (g.gemalt) { rnGrund(g.gx - RN_AUTO_B / 2, g.gy, RN_AUTO_B, g.lang); g.gemalt = false; }
  if (rnPolGemalt) {
    rnGrund(rnPolGx - RN_AUTO_B / 2, rnPolGy, RN_AUTO_B, RN_AUTO_H);
    rnPolGemalt = false;
  }
  bool stern = !bumm && (int32_t)(rnBlitzBis - jetzt) > 0;
  if (rnBlitzGemalt) {
    rnGrund(rnBlitzGx - 33, rnBlitzGy - 33, 67, 67);
    rnBlitzGemalt = false;
  }
  bool ichDa = bumm || !blinkt || (jetzt / 100) % 2;
  if (rnIchGemalt) {
    rnGrund(rnKasten.x, rnKasten.y, rnKasten.b, rnKasten.h);
    rnIchGemalt = false;
  }
  bool dunkel = rnDunkel();
  if (rnKegelGemalt) {
    rnGrund(rnKegelGx - 17, rnKegelGy - RN_KEGEL_L, 35, RN_KEGEL_L);
    rnKegelGemalt = false;
  }
  if (rnFundGemalt) {
    const uint8_t *m = RN_FUND_MASS[rnFundArt];
    rnGrund(rnFundX - m[0], rnFundGy - m[1], 2 * m[0] + 1, 2 * m[1] + 1);
    rnFundGemalt = false;
  }
  if (rnSchildGemalt && !rnSchildHat) rnGrund(149, 6, 29, 29);
  for (auto &g : rnDing)
    if (g.gemalt) rnDingWeg(g, g.gy);                      // always erase: the pictures have soft edges
  rnPfeile(weg, true);
  if (weg) rnStrasse(weg);
  rnPfeile(0, false);
  for (auto &g : rnDing) {
    if (!g.da) continue;
    if (g.y - RN_DING_MASS[g.art][1] > LCD_H) { g.da = false; continue; }
    rnDingMalen(g);
    g.gy = g.y;
    g.gemalt = true;
  }
  if (rnFundDa) {
    rnFundMalen(rnFundArt, rnFundX, rnFundY);
    rnFundGy = rnFundY;
    rnFundGemalt = true;
  }
  if (dunkel) {
    rnKegelGx = (int)rnIchX;
    rnKegelGy = (int)rnIchY;
    rnKegel(rnKegelGx, rnKegelGy);
    rnKegelGemalt = true;
  }
  for (auto &g : rnGegner) {
    if (!g.da) continue;
    if (g.y > LCD_H) { g.da = false; continue; }
    g.gx = (int)g.x;
    g.gy = (int)g.y;
    (g.lang > RN_AUTO_H ? rnLaster : rnGegnerAuto)(g.gx, g.gy, g.farbe, g.blink && ((jetzt - g.blinkSeit) / RN_BLINKER_T) % 2 == 0 ? g.blink : 0);
    g.gemalt = true;
  }
  if (rnPolDa) {
    rnPolGx = (int)rnPolX;
    rnPolGy = (int)rnPolY;
    rnPolizeiMalen(rnPolGx, rnPolGy, (jetzt / 150) % 2);
    rnPolGemalt = true;
  }
  if (rnBlinker && jetzt - rnBlinkerSeit >= RN_BLINKER_MS) rnBlinker = 0;
  if (ichDa) {
    rnIchGx = (int)rnIchX;
    rnIchGy = (int)rnIchY;
    int h = 0;
    if (luft) {
      float auf = min(1.0f, (jetzt - rnSprungSeit) / 150.0f), ab = min(1.0f, (rnSprungBis - jetzt) / 150.0f);
      h = (int)(RN_SPRUNG_H * min(auf, ab));
      static SbSprite schatten;                               // soft shadow below the flying car
      if (!schatten.px) sbSpriteFein(schatten, RN_AUTO_B, RN_AUTO_H, 2, [](float x, float y) -> SbFA { return { { 0.03f, 0.03f, 0.05f }, 0.5f * sbG(-Pinsel::kasten(x, y, 15, 24, 28, 46, 9) / 3.5f) }; });
      rnBildMalen(schatten, rnIchGx - RN_AUTO_B / 2 + h / 2, rnIchGy + h / 2, 0);
    }
    const int l = rnIchGx - RN_AUTO_B / 2, o = rnIchGy - h;
    rnKasten = { (int16_t)l, (int16_t)o, (int16_t)(RN_AUTO_B + h / 2), (int16_t)(RN_AUTO_H + h + h / 2) };
    rnAuto(rnIchGx, o, rnFarbe(255), true, ((jetzt - rnBlinkerSeit) / RN_BLINKER_T) % 2 == 0 ? rnBlinker : 0);
    if (rnHupeSeit && jetzt - rnHupeSeit < 400 && (jetzt / 80) % 2) {
      tft.fillRoundRect(l + 3, o, 9, 8, 3, ST77XX_WHITE);
      tft.fillRoundRect(l + 18, o, 9, 8, 3, ST77XX_WHITE);
    }
    uint32_t noch = schutz ? rnSchutzBis - jetzt : 0;
    if (noch > 1500 || (noch / 150) % 2)
    {                                                         // shield: a ring of light around the car
      static SbSprite ring;
      if (!ring.px) sbSpriteFein(ring, RN_AUTO_B, RN_AUTO_H, 2, [](float x, float y) -> SbFA { return { { 0.4f, 0.88f, 1 }, sbG(1 - fabsf(Pinsel::kasten(x, y, 15, 24, 30, 48, 9) + 2.3f) / 2.4f) }; });
      rnBildMalen(ring, l, o, 0);
    }
    rnIchGemalt = true;
  }
  rnTeileMalen(true);
  if (stern) {
    rnBlitzGx = rnBlitzX;
    rnBlitzGy = rnBlitzY;
    rnBumm(rnBlitzGx, rnBlitzGy);
    rnBlitzGemalt = true;
  }
  if (nebel) rnNebelKante();
  rnHud();

  if (bumm) {
    rnBumm(bx, by);
    rennTempo = 0;
    rennPolizei = 0;
    if (rnPunkte > rnRekord) {
      rnRekord = rnPunkte;
      rnNeuRekord = true;
      nvs.putUShort("rennbest", rnRekord);
    }
    rnPhaseSetzen(RN_UNFALL);
    tonSpielen(RENN_TON_BUMM);
  }
}

// ---- Castle game
#include "burg.h"

// ---- Falling blocks
#include "steine.h"
#include "lava.h"
#include "feuer.h"

// ---- Pinball, breakout, bike, BMX
#include "pinball.h"
#include "breakout.h"
#include "fahrrad.h"
#include "bmx.h"
#include "cockpit.h"
#include "monster.h"
#include "raketenstart.h"

#include "spielbuch.h"

// ---- Last activity
// After power-on and standby, continue with the last game or album (NVS "zuletzt")
static bool spielTafel() {
  return anzeige == ANZ_RENNEN ? rnPhase == RN_BEREIT : anzeige == ANZ_BURG ? bgPhase == BG_TAFEL
       : anzeige == ANZ_STEINE ? tsPhase == TS_TAFEL : anzeige == ANZ_PINBALL ? pnPhase == PN_TAFEL
       : anzeige == ANZ_BREAKOUT ? boPhase == BO_TAFEL : anzeige == ANZ_FAHRRAD ? frPhase == FR_TAFEL
       : anzeige == ANZ_BMX || anzeige == ANZ_COCKPIT ? false : anzeige == ANZ_MONSTER ? mtPhase == MT_TAFEL : spielPhase == Merkspiel::AUS;
}

static void zuletztSetzen(uint8_t s) {
  if (s == spielZuletzt) return;
  spielZuletzt = s;
  nvs.putUChar("zuletzt", s);
}

static void musikMerken() { zuletztSetzen(SPIEL_KEINS); }

// Show the last game again, false = none or not allowed
static bool spielWieder(bool start) {
  if (!spielZuletzt || debugAn || (start && ruheModus) || spielGesperrt() || sperrGrund() != FREI) return false;
  logbuch.printf("%s: back in the game (%u)\n", start ? "Start" : "Standby", spielZuletzt);
  if (spielZuletzt == SPIEL_RENNEN) zeigeRennen();
  else if (spielZuletzt == SPIEL_BURG) zeigeBurg();
  else if (spielZuletzt == SPIEL_STEINE) zeigeSteine();
  else if (spielZuletzt == SPIEL_PINBALL) zeigePinball();
  else if (spielZuletzt == SPIEL_BREAKOUT) zeigeBreakout();
  else if (spielZuletzt == SPIEL_FAHRRAD) zeigeFahrrad();
  else if (spielZuletzt == SPIEL_BMX) zeigeFahrrad();
  else if (spielZuletzt == SPIEL_COCKPIT) zeigeRennen();
  else if (spielZuletzt == SPIEL_MONSTER) zeigeMonster();
  else zeigeSpiel();
  spielVonSelbst = true;
  return imSpiel();
}

// Button or touch on the clock or a dark screen
static void ausStandby() {
  if ((anzeige == ANZ_IDLE || anzeige == ANZ_AUS) && spielWieder(false)) return;
  zeigePlayer();
}

// Game card removed: standby
static void spielKarteWeg() {
  if (!spielTafel()) {
    if (anzeige == ANZ_RENNEN)      zeigeRennen();
    else if (anzeige == ANZ_BURG)   zeigeBurg();
    else if (anzeige == ANZ_STEINE) zeigeSteine();
    else if (anzeige == ANZ_PINBALL) zeigePinball();
    else if (anzeige == ANZ_BREAKOUT) zeigeBreakout();
    else if (anzeige == ANZ_FAHRRAD) zeigeFahrrad();
    else if (anzeige == ANZ_BMX) zeigeFahrrad();
    else if (anzeige == ANZ_COCKPIT) zeigeRennen();
    else if (anzeige == ANZ_MONSTER) zeigeMonster();
  }
  spielPause();
}

// Lava lamp, campfire or new card removed: standby
static void inStandby() {
  logbuch.println("Card removed: standby");
  anzeige = ANZ_IDLE;
  if (zustand == LAEUFT) zeigePlayer(); else spielPause();
}

// No input in a game for a long time: standby
static void spielPause() {
  struct tm t;
  if (ruheModus) displayAus(true);
  else if (cfg.idleSek && zeitLokal(&t)) zeigeIdle();
  else zeigePlayer();
}

static void spielMerken() {
  if (animLaeuft()) return;
  if (!imSpiel()) {
    spielVonSelbst = false;
    if (zustand == LAEUFT) musikMerken();
    return;
  }
  if (spielVonSelbst && sperreAktiv && spielTafel()) { zeigePlayer(); return; }
  zuletztSetzen(anzeige == ANZ_RENNEN ? SPIEL_RENNEN : anzeige == ANZ_BURG ? SPIEL_BURG : anzeige == ANZ_STEINE ? SPIEL_STEINE
              : anzeige == ANZ_PINBALL ? SPIEL_PINBALL : anzeige == ANZ_BREAKOUT ? SPIEL_BREAKOUT : anzeige == ANZ_FAHRRAD ? SPIEL_FAHRRAD : anzeige == ANZ_BMX ? SPIEL_BMX : anzeige == ANZ_COCKPIT ? SPIEL_COCKPIT : anzeige == ANZ_MONSTER ? SPIEL_MONSTER : SPIEL_MERK);
}

// ---- Off
// Everything off, only the metal button is polled. The next press restarts the box.
#define STAND_MAGIC 0x53524B31
RTC_NOINIT_ATTR static uint32_t standMagic;
RTC_NOINIT_ATTR static uint8_t  standAlbum, standTitel, standVol;

static void ganzAus() {
  logbuch.println("Metal button: fully off");
  tft.lupeAus();
  animStop();
  if (zustand == LAEUFT) zustand = PAUSE;
  stelleMerken();
  stellenSchreiben();
  audioStop();
  i2s_stop(I2S_NUM_0);
  if (statDirty) statSchreiben();
  standAlbum = albumCur;
  standTitel = cur;
  standVol   = vol;
  standMagic = STAND_MAGIC;

  lichtModus = LICHT_AUS;
  if (anzeige != ANZ_AUS) {
    uint32_t t0 = millis(), f;
    while ((f = millis() - t0) < ANIM_ROEHRE_MS) { animRoehre(f); tft.zeigen(); feedLoopWDT(); delay(5); }
    displayAus();
  }
  nfcHalt = true;
  for (int i = 0; i < 50 && nfcHalt; i++) delay(10);
  if (wetterTaskH) {
    server.stop();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
  setCpuFrequencyMhz(80);

  while (tastenJetzt) { feedLoopWDT(); delay(20); }
  while (!(tastenJetzt & T_METALL)) { feedLoopWDT(); delay(20); }
  logbuch.println("Metal button: on");
  lichtModus = LICHT_BOGEN;
  delay(350);
  esp_restart();
}

// ---- Web
static const char *zustandTxt() {
  return zustand == LAEUFT ? "laeuft" : zustand == PAUSE ? "pause" : "bereit";
}

static void sendeJson(JsonDocument &doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  server.send(code, "application/json", out);
}

static void sendeFehler(int code, const char *txt) {
  JsonDocument doc;
  doc["fehler"] = txt;
  sendeJson(doc, code);
}

static void statusJson(JsonDocument &doc) {
  bool verb = WiFi.status() == WL_CONNECTED;
  JsonObject wl = doc["wlan"].to<JsonObject>();
  wl["verbunden"] = verb;
  wl["ip"]   = verb ? WiFi.localIP().toString() : String("");
  wl["rssi"] = verb ? WiFi.RSSI() : 0;

  struct tm t;
  char z[8] = "";
  if (zeitLokal(&t)) snprintf(z, sizeof(z), "%02d:%02d", t.tm_hour, t.tm_min);
  doc["zeit"] = String(z);

  doc["album"]      = albumCur;
  doc["albumName"]  = albumCount ? albumDir[albumCur] : "";
  JsonArray al = doc["albums"].to<JsonArray>();
  for (uint8_t i = 0; i < albumCount; i++) al.add(albumDir[i]);
  doc["track"]      = cur;
  doc["trackCount"] = trackCount;
  doc["trackName"]  = trackCount ? trackName[cur] : "";
  doc["zustand"]    = zustandTxt();
  doc["vol"]        = vol;
  doc["volMax"]     = cfg.volMax;
  doc["volSperre"]  = volGesperrt;
  doc["rest"]       = rest;
  doc["len"]        = trackCount ? trackLen[cur] : 0;
  doc["bild"]       = coverBild < 0 ? String("album") : String(coverBild >> 4) + "_" + String(coverBild & 15);
  JsonObject au = doc["audio"].to<JsonObject>();
  au["aktiv"]   = audio != nullptr;
  au["geladen"] = audioTrack >= 0;
  au["pause"]   = audioPausiert;
  au["info"]    = audioInfo;
  doc["sperre"]     = sperreAktiv;
  doc["heuteMin"]   = heuteSek() / 60;
  doc["spielMin"]   = spielHeuteSek() / 60;
  doc["spielSperre"] = spielGesperrt();
  doc["idle"]       = anzeige == ANZ_IDLE;
  doc["lampe"]      = lampeAn ? lampeStufe : 0;
  JsonObject ls = doc["lampeSet"].to<JsonObject>();
  char lHex[8];
  snprintf(lHex, sizeof(lHex), "%02x%02x%02x", lampeRgb[0], lampeRgb[1], lampeRgb[2]);
  ls["rgb"]    = lHex;
  ls["effekt"] = lampeEffekt;
  ls["ring"]   = (bool)lampeRing;
  ls["kuppel"] = (bool)lampeKuppel;
  ls["rest"]   = lampeAn && lampeBis ? (uint32_t)(max((int32_t)(lampeBis - millis()), (int32_t)0) + 59999) / 60000 : 0;
  doc["lava"]       = anzeige == ANZ_LAVA ? lavaStufe : 0;
  doc["lavaFarbe"]  = lavaFarbe;
  doc["feuer"]      = anzeige == ANZ_FEUER ? feuerStufe : 0;
  doc["feuerFarbe"] = feuerFarbe;
  doc["feuerTon"]   = feuerTon;
  doc["aus"]        = anzeige == ANZ_AUS;
  doc["start"]      = logGrundTxt;
  JsonArray ka = doc["karten"].to<JsonArray>();
  for (auto &k : karten)
    if (k.uid[0]) { JsonObject o = ka.add<JsonObject>(); o["uid"] = k.uid; o["art"] = KARTEN_NAME[k.art]; }
  JsonArray fi = doc["figuren"].to<JsonArray>();
  for (auto &f : figuren)
    if (f.uid[0]) {
      JsonObject o = fi.add<JsonObject>();
      o["uid"] = f.uid;
      JsonArray al = o["alben"].to<JsonArray>();
      for (int n = 1; n <= 32; n++) if (f.alben >> (n - 1) & 1) { char t[8]; snprintf(t, sizeof(t), "A%04d", n); al.add(t); }
    }
  doc["schlaf"]     = schlafModus;
  doc["ruhe"]       = ruheModus;
  doc["laufSek"]    = millis() / 1000;
  if (sdOk) {                              // space on the card in KB
    doc["sdGesamtKB"] = (uint32_t)(SD.totalBytes() / 1024);
    doc["sdFreiKB"]   = (uint32_t)((SD.totalBytes() - SD.usedBytes()) / 1024);
  }
  doc["heapMin"]    = ESP.getMinFreeHeap();
  doc["spiel"]      = anzeige == ANZ_SPIEL ? spielPhase : -1;
  doc["rennen"]     = anzeige == ANZ_RENNEN ? rnPhase : -1;
  doc["burg"]       = anzeige == ANZ_BURG ? bgPhase : -1;
  if (anzeige == ANZ_BURG) doc["burgStufe"] = bgStufe;
  doc["steine"]     = anzeige == ANZ_STEINE ? tsPhase : -1;
  doc["pinball"]    = anzeige == ANZ_PINBALL ? pnPhase : -1;
  doc["breakout"]   = anzeige == ANZ_BREAKOUT ? boPhase : -1;
  doc["fahrrad"]    = anzeige == ANZ_FAHRRAD ? frPhase : -1;
  doc["bmx"]        = anzeige == ANZ_BMX ? bxPhase : -1;
  doc["cockpit"]    = anzeige == ANZ_COCKPIT ? ckPhase : -1;
  doc["monster"]    = anzeige == ANZ_MONSTER ? mtPhase : -1;
  doc["albenWahl"]  = anzeige == ANZ_ALBEN;
  doc["rennRekord"] = rnRekord;
  spielBuchJson(doc);
  doc["tasterMv"]   = tastenMv;
  doc["touch"]      = touchOk;

  JsonObject nj = doc["nfc"].to<JsonObject>();
  nj["ok"]       = nfcOk;
  nj["sam"]      = nfcSamOk;
  nj["abfragen"] = nfcAbfragen;
  nj["msMax"]    = nfcMsMax;
  nj["msLetzt"]  = nfcMsLetzt;
  nj["neustarts"] = nfcNeustarts;
  nj["version"]  = nfcVersion;
  nj["uid"]      = nfcUidTxt;
  nj["liegtAuf"] = nfcLiegtAuf;
  nj["neu"]      = nfcLiegtAuf && !karteBekannt(nfcUidTxt);
  nj["web"]      = nfcWeb;
  nj["lesungen"] = nfcLesungen;
  nj["flanken"]  = nfcFlanken;
  nj["vorSek"]   = nfcUidZeit ? (int32_t)((millis() - nfcUidZeit) / 1000UL) : -1;
  doc["ort"]        = cfg.ort;

  Wetter w = wetterKopie();
  bool frisch = w.gueltig && millis() - w.stand <= WETTER_VERFALL_MS;
  JsonObject wj = doc["wetter"].to<JsonObject>();
  wj["gueltig"]  = frisch;
  wj["temp"]     = w.temp;
  wj["tmin"]     = w.tmin;
  wj["tmax"]     = w.tmax;
  wj["code"]     = w.code;
  wj["tag"]      = w.tag;
  wj["alterMin"] = w.gueltig ? (millis() - w.stand) / 60000UL : 0;
  wj["fehler"]   = String(w.fehler);
}

static void handleNfcLog() {
  JsonDocument doc;
  doc["debug"]     = debugAn;
  doc["abfragen"]  = nfcAbfragen;
  doc["lesungen"]  = nfcLesungen;
  doc["flanken"]   = nfcFlanken;
  doc["neustarts"] = nfcNeustarts;
  doc["msLetzt"]   = nfcMsLetzt;
  doc["msMax"]     = nfcMsMax;
  doc["liegtAuf"]  = nfcLiegtAuf;
  JsonArray a = doc["log"].to<JsonArray>();
  for (uint8_t i = 0; i < nfcLogAnz; i++) {
    uint8_t idx = (uint8_t)((nfcLogNext + NFCLOG_MAX - 1 - i) % NFCLOG_MAX);
    JsonObject o = a.add<JsonObject>();
    o["zeit"] = nfcLog[idx].zeit;
    o["txt"]  = nfcLog[idx].txt;
  }
  sendeJson(doc);
}

static void cfgJson(JsonDocument &doc) {
  doc["lat"]     = cfg.lat;
  doc["lon"]     = cfg.lon;
  doc["ort"]     = cfg.ort;
  doc["idleSek"] = cfg.idleSek;
  doc["maxMin"]  = cfg.maxMin;
  doc["volMax"]  = cfg.volMax;
  doc["ruheVon"] = cfg.ruheVon;
  doc["ruheBis"] = cfg.ruheBis;
  doc["maxSpielMin"]  = limits.maxSpielMin;
  doc["maxGesamtMin"] = limits.maxGesamtMin;
  doc["ruhe"]         = ruheModus ? 1 : 0;
}

// Form field as a number, false if missing or invalid
static bool argZahl(const char *name, float *out) {
  if (!server.hasArg(name)) return false;
  String s = server.arg(name);
  s.trim();
  char *ende;
  float v = strtof(s.c_str(), &ende);
  if (ende == s.c_str() || *ende) return false;
  *out = v;
  return true;
}

static void handleCmd() {
  String was = server.arg("do");
  int n = server.hasArg("n") ? server.arg("n").toInt() : -1;
  const char *sperrTxt = sperreAktiv == SPERRE_TAG ? "Daily limit reached" : "Quiet hours";
  // In quiet mode the web page does not wake the display, except for taste and tipp
  Still still(was != "taste" && was != "tipp");

  if (was == "toggle") {
    if (!playToggle()) { sendeFehler(trackCount ? 409 : 400, trackCount ? sperrTxt : "no tracks"); return; }
  } else if (was == "play") {
    if (zustand != LAEUFT && !playToggle()) { sendeFehler(trackCount ? 409 : 400, trackCount ? sperrTxt : "no tracks"); return; }
  } else if (was == "pause") {
    if (zustand == LAEUFT) playToggle();
  } else if (was == "debug") {
    debugAn = !debugAn;
    if (debugAn) zeigeDebug(); else zeigePlayer();
  } else if (was == "next") {
    if (!trackCount) { sendeFehler(400, "no tracks"); return; }
    nextTrack();
  } else if (was == "volup") {
    volSetzen(vol + 1);
  } else if (was == "voldown") {
    volSetzen(vol - 1);
  } else if (was == "vol") {
    if (n < 0 || n > 12) { sendeFehler(400, "vol 0..12"); return; }
    volSetzen(n);
  } else if (was == "volsperre") {         // an=1/0, without: toggle
    volGesperrt = server.hasArg("an") ? server.arg("an") == "1" : !volGesperrt;
    logbuch.printf("Volume on the box %s\n", volGesperrt ? "locked" : "unlocked");
  } else if (was == "album") {
    if (n < 0 || n >= albumCount) { sendeFehler(400, "unknown album"); return; }
    if (zustand == LAEUFT) statSpeichern(true);
    ladeAlbum(n);
    musikMerken();
    zeigePlayer();
  } else if (was == "track") {
    if (n < 0 || n >= trackCount) { sendeFehler(400, "unknown track"); return; }
    musikMerken();
    waehleTrack(n);
  } else if (was == "karte") {             // give a card (last read or uid=) a job
    String u = server.hasArg("uid") ? server.arg("uid") : String(nfcUidTxt);
    int art = -1;
    for (int i = 0; i < KARTE_ARTEN; i++) if (server.arg("art") == KARTEN_NAME[i]) art = i;
    if (server.arg("art") == "vergessen") art = KARTE_ARTEN;
    if (!u.length() || u.length() > 15 || art < 0) { sendeFehler(400, "card or type missing"); return; }
    kartenSetzen(u.c_str(), art);
    if (art < KARTE_ARTEN && (kartenArt(u.c_str()) != art || !karteBekannt(u.c_str()))) { sendeFehler(409, "no room for another control card"); return; }
    logbuch.printf("Card %s: %s\n", u.c_str(), art == KARTE_ARTEN ? "forgotten" : KARTEN_NAME[art]);
    if (anzeige == ANZ_NEU && nfcLiegtAuf && u == nfcUidTxt && karteBekannt(nfcUidTxt)) nfcKarte();
  } else if (was == "figur") {             // turn a card into a figure for alben=A0001,A0003 (empty = none)
    String u = server.hasArg("uid") ? server.arg("uid") : String(nfcUidTxt);
    if (!u.length() || u.length() > 15) { sendeFehler(400, "card missing"); return; }
    String a = server.arg("alben");
    uint32_t m = 0;
    for (int i = 0; i < (int)a.length(); i++)
      if (a[i] == 'A') { int n = atoi(a.c_str() + i + 1); if (n >= 1 && n <= 32) m |= 1u << (n - 1); }
    if (m) kartenSetzen(u.c_str(), KARTE_ARTEN);
    figurSetzen(u.c_str(), m);
    if (figurAlben(u.c_str()) != m) { sendeFehler(409, "no room for another figure"); return; }
    logbuch.printf("Figure %s: %s\n", u.c_str(), a.c_str());
    if (m && anzeige == ANZ_NEU && nfcLiegtAuf && u == nfcUidTxt) nfcKarte();
  } else if (was == "auflegen") {          // simulate card uid=
    String u = server.arg("uid");
    bool gut = u.length() >= 4 && u.length() <= 15;
    for (int i = 0; i < (int)u.length(); i++) gut = gut && ((u[i] >= '0' && u[i] <= '9') || (u[i] >= 'A' && u[i] <= 'F'));
    if (!gut) { sendeFehler(400, "card missing"); return; }
    if (animLaeuft()) { sendeFehler(409, "The rocket is taking off right now"); return; }
    nfcMelde(NFC_KARTE, u.c_str(), true);
    nfcUpdate();
    uint8_t art = kartenArt(u.c_str());
    if (!karteBekannt(u.c_str())) art = KARTE_WETTER;
    if (!debugAn && art == KARTE_MUSIK && zustand != LAEUFT) { sendeFehler(409, trackCount ? sperrTxt : "no tracks"); return; }
    if (!debugAn && art != KARTE_MUSIK && art != KARTE_WETTER && art != KARTE_LAVA && art != KARTE_FEUER && !imSpiel()) { sendeFehler(409, "No play time left today"); return; }
  } else if (was == "abnehmen") {
    if (nfcLiegtAuf && !nfcWeb) { sendeFehler(409, "The real card is on the rocket"); return; }
    if (nfcLiegtAuf) { nfcMelde(NFC_WEG, "", true); nfcUpdate(); }
  } else if (was == "lampe" || was == "lava" || was == "feuer") {   // an=1/0, n = 1..10, farbe=0..3 for lava and feuer, ton=0/1 for feuer
    int an = server.hasArg("an") ? server.arg("an").toInt() : -1;
    int farbe = server.hasArg("farbe") ? server.arg("farbe").toInt() : -1;
    if (server.hasArg("n") && (n < 1 || n > LAMPE_STUFEN)) { sendeFehler(400, "Brightness 1..10"); return; }
    if (farbe >= (was == "feuer" ? FEUER_FARBEN_N : LAVA_FARBEN_N)) { sendeFehler(400, "unknown color"); return; }
    if (an == 1 && (imSpiel() || animLaeuft() || debugAn)) { sendeFehler(409, "Not now: finish the game first"); return; }
    if (was == "lava") lavaWeb(an, n, farbe);
    else if (was == "feuer") feuerWeb(an, n, farbe, server.hasArg("ton") ? server.arg("ton").toInt() == 1 : -1);
    else {
      // also: rgb=RRGGBB, effekt=0..3 (steady, breathe, color change, candle), ring=0/1,
      // kuppel=0/1, min=0..240 (timer, 0 = stays on)
      uint8_t rgb[3] = { lampeRgb[0], lampeRgb[1], lampeRgb[2] };
      if (server.hasArg("rgb")) {
        String h = server.arg("rgb");
        char *ende = nullptr;
        uint32_t v = strtoul(h.c_str(), &ende, 16);
        if (h.length() != 6 || *ende) { sendeFehler(400, "rgb as RRGGBB"); return; }
        if (!v) { sendeFehler(400, "Black does not glow"); return; }
        rgb[0] = v >> 16; rgb[1] = v >> 8; rgb[2] = v;
      }
      int effekt = server.hasArg("effekt") ? server.arg("effekt").toInt() : lampeEffekt;
      bool ring = server.hasArg("ring") ? server.arg("ring").toInt() == 1 : lampeRing;
      bool kuppel = server.hasArg("kuppel") ? server.arg("kuppel").toInt() == 1 : lampeKuppel;
      int minuten = server.hasArg("min") ? server.arg("min").toInt() : -1;
      if (effekt < 0 || effekt >= LAMPE_EFFEKTE) { sendeFehler(400, "unknown effect"); return; }
      if (!ring && !kuppel) { sendeFehler(400, "Ring or dome must be lit"); return; }
      if (server.hasArg("min") && (minuten < 0 || minuten > 240)) { sendeFehler(400, "min 0..240"); return; }
      bool neu = effekt != lampeEffekt || ring != lampeRing || kuppel != lampeKuppel;
      for (int c = 0; c < 3; c++) { neu = neu || rgb[c] != lampeRgb[c]; lampeRgb[c] = rgb[c]; }
      lampeEffekt = effekt; lampeRing = ring; lampeKuppel = kuppel;
      if (neu) lampeMerken();
      if (an == 1 && !lampeAn) lampeSetzen(true);
      if (an == 0 && lampeAn)  lampeSetzen(false);
      if (n > 0) lampeStufe = n;
      if (minuten >= 0 && lampeAn) lampeBis = minuten ? (millis() + (uint32_t)minuten * 60000UL) | 1 : 0;
    }
  } else if (was == "logloeschen") {
    logbuchLoeschen();
  } else if (was == "laufwerk") {          // restart as USB drive
    logbuch.println("Web: restarting as a USB drive");
    laufwerkWunsch = LAUFWERK_MAGIC;
    server.send(200, "application/json", "{}");
    delay(200);
    if (statDirty) statSchreiben();
    esp_restart();
  } else if (was == "taste") {             // press foot buttons, n = bits from licht.h
    tasteSimulieren(n & 15, server.hasArg("ms") ? server.arg("ms").toInt() : 150);
  } else if (was == "demo") {              // plays alone: n=1 BMX, n=2 cockpit, n=3 monster truck, n=0 stops; n=4 blocks, n=5 racing, n=6 castle: only shows the game
    if (n >= 1 && (animLaeuft() || debugAn || spielGesperrt())) { sendeFehler(409, "Not now"); return; }
    if (n == 4) zeigeSteine(); else if (n == 5) zeigeRennen(); else if (n == 6) zeigeBurg();
    else if (n == 3) monsterDemo(true, server.hasArg("welt") ? server.arg("welt").toInt() : -1); else if (n == 2) cockpitDemo(true); else { cockpitDemo(false); monsterDemo(false); bmxDemo(n == 1); }
  } else if (was == "start") {            // show the rocket launch as after power-on; aus=1: the shutdown countdown instead (the display is off afterwards)
    if (animLaeuft() || debugAn) { sendeFehler(409, "Not now"); return; }
    if (server.hasArg("aus")) animStarten(false);
    else { animStarten(true); startTon(); }
  } else if (was == "tipp") {              // touch, x and y in pixels
    gesteVerarbeiten({ G_TIPP, (int)server.arg("x").toInt(), (int)server.arg("y").toInt() });
  } else {
    sendeFehler(400, "unknown command"); return;
  }

  JsonDocument doc;
  statusJson(doc);
  sendeJson(doc);
}

static void handleSettings() {
  if (server.method() == HTTP_POST) {
    Konfig k = cfg;
    float v;
    bool ok = true;
    if (server.hasArg("lat"))     { ok &= argZahl("lat", &v);     k.lat = v; }
    if (server.hasArg("lon"))     { ok &= argZahl("lon", &v);     k.lon = v; }
    if (server.hasArg("idleSek")) { ok &= argZahl("idleSek", &v); k.idleSek = (uint16_t)v; }
    if (server.hasArg("maxMin"))  { ok &= argZahl("maxMin", &v);  k.maxMin  = (uint16_t)v; }
    if (server.hasArg("volMax"))  { ok &= argZahl("volMax", &v);  k.volMax  = (uint8_t)v; }
    if (server.hasArg("ruheVon")) { ok &= argZahl("ruheVon", &v); k.ruheVon = (uint16_t)v; }
    if (server.hasArg("ruheBis")) { ok &= argZahl("ruheBis", &v); k.ruheBis = (uint16_t)v; }
    if (server.hasArg("ort")) {
      String o = server.arg("ort");
      o.trim();
      strncpy(k.ort, o.c_str(), sizeof(k.ort) - 1);
      k.ort[sizeof(k.ort) - 1] = 0;
    }
    Limits l = limits;
    if (server.hasArg("maxSpielMin"))  { ok &= argZahl("maxSpielMin", &v);  ok &= v >= 0 && v <= 1440; l.maxSpielMin  = (uint16_t)v; }
    if (server.hasArg("maxGesamtMin")) { ok &= argZahl("maxGesamtMin", &v); ok &= v >= 0 && v <= 1440; l.maxGesamtMin = (uint16_t)v; }
    int ruheNeu = -1;                      // -1 = not sent
    if (server.hasArg("ruhe")) { ok &= argZahl("ruhe", &v); ok &= v == 0 || v == 1; ruheNeu = (int)v; }
    if (!ok) { sendeFehler(400, "number not readable or outside 0..1440"); return; }
    const char *f = cfgPruefen(k);
    if (f) { sendeFehler(400, f); return; }
    if (l.maxSpielMin != limits.maxSpielMin || l.maxGesamtMin != limits.maxGesamtMin) {
      limits = l;
      nvs.putBytes("cfg2", &limits, sizeof(limits));
    }

    bool ortNeu = k.lat != cfg.lat || k.lon != cfg.lon;
    xSemaphoreTake(wetterMux, portMAX_DELAY);
    cfg = k;
    xSemaphoreGive(wetterMux);
    cfgSpeichern();
    volSetzen(vol);
    if (ortNeu && wetterTaskH) xTaskNotifyGive(wetterTaskH);
    if (ruheNeu >= 0) ruheSetzen(ruheNeu == 1);
    logbuch.println("Settings saved");
  }
  JsonDocument doc;
  cfgJson(doc);
  sendeJson(doc);
}

static void handleStats() {
  JsonDocument doc;
  JsonArray tage = doc["tage"].to<JsonArray>();
  for (int i = 0; i < STAT_TAGE; i++) {
    if (!statistik.tag[i].datum) continue;
    char d[12];
    snprintf(d, sizeof(d), "%04lu-%02lu-%02lu",
             (unsigned long)(statistik.tag[i].datum / 10000),
             (unsigned long)(statistik.tag[i].datum / 100 % 100),
             (unsigned long)(statistik.tag[i].datum % 100));
    JsonObject o = tage.add<JsonObject>();
    o["datum"] = String(d);
    o["min"]   = statistik.tag[i].sek / 60;
    uint32_t sp = 0;
    for (int j = 0; j < STAT_TAGE; j++) if (spielZeit.tag[j].datum == statistik.tag[i].datum) sp = spielZeit.tag[j].sek;
    o["spiel"] = sp / 60;
  }
  for (int j = 0; j < STAT_TAGE; j++) {
    if (!spielZeit.tag[j].datum) continue;
    bool da = false;
    for (int i = 0; i < STAT_TAGE; i++) if (statistik.tag[i].datum == spielZeit.tag[j].datum) da = true;
    if (da) continue;
    char d[12];
    snprintf(d, sizeof(d), "%04lu-%02lu-%02lu",
             (unsigned long)(spielZeit.tag[j].datum / 10000),
             (unsigned long)(spielZeit.tag[j].datum / 100 % 100),
             (unsigned long)(spielZeit.tag[j].datum % 100));
    JsonObject o = tage.add<JsonObject>();
    o["datum"] = String(d);
    o["min"]   = 0;
    o["spiel"] = spielZeit.tag[j].sek / 60;
  }
  uint32_t hoerSek = 0;
  for (int a = 0; a < ALBUM_MAX; a++) if (statistik.albumName[a][0]) hoerSek += statistik.albumSek[a];
  doc["hoerGesamtMin"]  = hoerSek / 60;
  doc["spielGesamtMin"] = spielZeit.gesamtSek / 60;

  spielBuchStat(doc);

  JsonArray alben = doc["alben"].to<JsonArray>();
  uint32_t best = 0; int bestA = -1, bestT = 0;
  for (int a = 0; a < ALBUM_MAX; a++) {
    if (!statistik.albumName[a][0]) continue;
    JsonObject o = alben.add<JsonObject>();
    o["name"] = statistik.albumName[a];
    o["min"]  = statistik.albumSek[a] / 60;
    for (int t = 0; t < TRACK_MAX; t++)
      if (statistik.titelSek[a][t] > best) { best = statistik.titelSek[a][t]; bestA = a; bestT = t; }
  }
  if (bestA >= 0) {
    JsonObject o = doc["top"].to<JsonObject>();
    o["album"] = statistik.albumName[bestA];
    o["folge"] = bestT + 1;
    o["min"]   = best / 60;
  } else {
    doc["top"] = nullptr;
  }
  sendeJson(doc);
}

static void handleStatsReset() {
  memset(&statistik, 0, sizeof(statistik));
  statistik.ver = STAT_VER;
  sekOhneZeit = 0;
  memset(&spielZeit, 0, sizeof(spielZeit));
  spielZeit.ver = SPIELZ_VER;
  memset(spielBuch.sek, 0, sizeof(spielBuch.sek));   // records stay
  memset(spielBuch.gesamt, 0, sizeof(spielBuch.gesamt));
  spielSekOhneZeit = 0;
  spielDirty = true;
  statDirty = true;
  statSchreiben();
  logbuch.println("Statistics deleted");
  handleStats();
}

// Screenshot as BMP
static void handleBild() {
  const uint32_t daten = LCD_B * LCD_H * 2, kopf = 66;
  uint8_t h[kopf] = { 'B', 'M' };
  auto u32 = [&](int i, uint32_t v) { memcpy(h + i, &v, 4); };
  u32(2, kopf + daten);
  u32(10, kopf);
  u32(14, 40);
  u32(18, LCD_B);
  u32(22, (uint32_t)-LCD_H);
  h[26] = 1;
  h[28] = 16;
  u32(30, 3);
  u32(34, daten);
  u32(54, 0xF800);
  u32(58, 0x07E0);
  u32(62, 0x001F);
  server.setContentLength(kopf + daten);
  server.send(200, "image/bmp", "");
  server.sendContent((const char *)h, kopf);
  const char *p = (const char *)tft.getBuffer();
  for (uint32_t i = 0; i < daten; i += 4800) { server.sendContent(p + i, 4800); feedLoopWDT(); }
}

// Log as text
static void handleLog() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain; charset=utf-8", "");
  char puf[512];
  for (const char *name : { LOG_ALT, LOG_DATEI }) {
    if (!logFsOk || !LittleFS.exists(name)) continue;
    File f = LittleFS.open(name);
    while (f && f.available()) {
      size_t n = f.read((uint8_t *)puf, sizeof(puf));
      if (!n) break;
      server.sendContent(puf, n);
    }
    if (f) f.close();
  }
  server.sendContent("\n--- since this start ---\n");
  String r;
  logRingLesen([&](const char *p, size_t n) { r.concat(p, n); });
  server.sendContent(r);
  server.sendContent("");
}

// anim.txt of an album: GET reads, POST writes (empty = delete)
// Files on the card: GET /api/datei?pfad=/A0001 lists a folder or returns a file.
// POST (multipart, field "datei") stores pictures and films in an album folder.
static bool pfadLesbar(const String &p) {
  return p.startsWith("/") && p.indexOf("..") < 0 && p.length() < 96;
}

static int pfadAlbum(const String &p) {    // Album if p may be written, else -1
  if (!pfadLesbar(p)) return -1;
  int s = p.indexOf('/', 1);
  if (s < 0) return -1;
  String ordner = p.substring(1, s), name = p.substring(s + 1);
  bool jeFolge = name == "bilder.txt" ||
                 (name.startsWith("b") && name.indexOf('_') > 1 &&
                  (name.endsWith(".bmp") || name.endsWith(".bin")) && name.length() <= 12);
  if (name != "cover.bmp" && name != "original.bmp" && name != "film.bin" && name != "anim.txt" && name != "player.txt" && !jeFolge) return -1;
  for (int i = 0; i < albumCount; i++) if (ordner == albumDir[i]) return i;
  return -1;
}

// New track: /A0015/01 Title.mp3. Existing MP3s are never overwritten.
static bool pfadMp3(const String &p) {
  bool gut = pfadLesbar(p) && p.length() < 90 && p.indexOf('/', 7) < 0 && p[1] == 'A' && p[6] == '/' && isdigit(p[7]) && p.endsWith(".mp3");
  for (int i = 2; gut && i < 6; i++) gut = isdigit(p[i]);
  return gut;
}

static void handleDatei() {
  String p = server.arg("pfad");
  if (!pfadLesbar(p)) { sendeFehler(400, "invalid path"); return; }
  File f = SD.open(p);
  if (!f) { sendeFehler(404, "not found"); return; }
  if (f.isDirectory()) {
    JsonDocument doc;
    JsonArray a = doc.to<JsonArray>();
    for (File e = f.openNextFile(); e; e = f.openNextFile()) {
      JsonObject o = a.add<JsonObject>();
      o["name"] = e.name();
      o["groesse"] = (uint32_t)e.size();
      o["ordner"] = e.isDirectory();
      e.close();
    }
    f.close();
    String s;
    serializeJson(doc, s);
    server.send(200, "application/json", s);
    return;
  }
  // Send in chunks, an MP3 takes longer than the watchdog allows
  server.setContentLength(f.size());
  server.send(200, "application/octet-stream", "");
  WiFiClient c = server.client();
  static uint8_t puf[4096];
  size_t n, raus = 0;
  while ((n = f.read(puf, sizeof(puf))) > 0) {
    size_t g = sendeSicher(c, puf, n);
    raus += g;
    if (g != n) break;
  }
  if (raus < f.size()) logbuch.printf("Web: download %s aborted after %u of %u bytes\n", p.c_str(), (unsigned)raus, (unsigned)f.size());
  f.close();
}

static File   hochDatei;
static String hochFehler;
static size_t hochBytes = 0;

// Write in blocks from PSRAM: faster, and only one block is repeated on an SD error
static const size_t HOCH_BLOCK = 32768;
static uint8_t *hochBuf = nullptr;
static size_t   hochVoll = 0;
static uint8_t  hochMal = 0;

static bool hochSchreiben(const String &tmp) {
  const size_t ab = hochBytes - hochVoll;
  for (int v = 0; v < 6 && hochVoll; v++) {
    feedLoopWDT();
    if (v) {
      hochMal++;
      hochDatei.close();
      delay(50 * v);
      hochDatei = SD.open(tmp, "r+");
      if (!hochDatei || !hochDatei.seek(ab)) continue;
    }
    if (hochDatei && hochDatei.write(hochBuf, hochVoll) == hochVoll) {
      hochDatei.flush();
      hochVoll = 0;
    }
  }
  return !hochVoll;
}

static void handleDateiHoch() {            // called per upload chunk
  HTTPUpload &u = server.upload();
  String p = server.arg("pfad");
  if (u.status == UPLOAD_FILE_START) {
    hochFehler = "";
    hochBytes = hochVoll = hochMal = 0;
    if (!hochBuf) hochBuf = (uint8_t *)ps_malloc(HOCH_BLOCK);
    if (!hochBuf) { hochFehler = "out of memory"; return; }
    bool ton = p.startsWith("/system/") && p.endsWith(".wav") && p.indexOf('/', 8) < 0 && p.length() < 40;
    const bool mp3 = pfadMp3(p);
    if (!ton && !mp3 && pfadAlbum(p) < 0) { hochFehler = "only /system/*.wav or cover.bmp, original.bmp, film.bin, anim.txt, bilder.txt, player.txt, bN_M.bmp/.bin, new NN*.mp3 in an album folder"; return; }
    if (mp3 && SD.exists(p)) { hochFehler = "MP3 already exists"; return; }
    if (mp3 && !SD.exists(p.substring(0, 6))) {
      if (albumCount >= ALBUM_MAX) { hochFehler = "no room for another album"; return; }
      SD.mkdir(p.substring(0, 6));
    }
    if (ton) SD.mkdir("/system");
    String tmp = p + ".neu";
    SD.remove(tmp);
    hochDatei = SD.open(tmp, FILE_WRITE);
    if (!hochDatei) hochFehler = "SD card not writable";
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (hochFehler.length()) return;
    for (size_t i = 0; i < u.currentSize; ) {
      const size_t n = min(u.currentSize - i, HOCH_BLOCK - hochVoll);
      memcpy(hochBuf + hochVoll, u.buf + i, n);
      hochVoll += n; hochBytes += n; i += n;
      if (hochVoll == HOCH_BLOCK && !hochSchreiben(p + ".neu")) { hochFehler = "write error"; return; }
    }
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    String tmp = p + ".neu";
    if (!hochFehler.length() && !hochSchreiben(tmp)) hochFehler = "write error";
    if (hochDatei) hochDatei.close();
    if (!hochFehler.length()) {
      File f = SD.open(tmp);
      if (!f || f.size() != hochBytes) hochFehler = "file incomplete";
      if (f) f.close();
    }
    if (u.status == UPLOAD_FILE_ABORTED && !hochFehler.length()) hochFehler = "aborted";
    if (hochFehler.length()) { SD.remove(tmp); return; }
    SD.remove(p);
    if (!SD.rename(tmp, p)) hochFehler = "rename failed";
  }
}

static void handleDateiFertig() {
  String p = server.arg("pfad");
  if (hochFehler.length()) { sendeFehler(400, hochFehler.c_str()); return; }
  if (pfadMp3(p)) {
    const String ordner = p.substring(1, 6), jetzt = albumCount ? albumDir[albumCur] : "";
    bool da = false;
    for (int i = 0; i < albumCount; i++) da = da || ordner == albumDir[i];
    if (!da) {
      albenSuchen();
      for (int i = 0; i < albumCount; i++)
        if (jetzt == albumDir[i] && i != albumCur) { if (audioAlbum == albumCur) audioAlbum = i; albumCur = i; posAlbum = i; coverVon = bilderVon = -1; }
    }
  }
  int a = pfadAlbum(p);
  logbuch.printf("File %s stored, %u bytes, %u blocks repeated\n", p.c_str(), (unsigned)hochBytes, hochMal);
  if (a == albumCur) {
    coverVon = -1;
    bilderVon = -1;
    if (p.endsWith("player.txt")) playerLesen(albumDir[a]);
    if (anzeige == ANZ_PLAYER) drawCover();
  }
  server.send(200, "application/json", "{}");
}

static void handleAnim() {
  int idx = -1;
  for (int i = 0; i < albumCount; i++) if (server.arg("album") == albumDir[i]) idx = i;
  if (idx < 0) { sendeFehler(400, "unknown album"); return; }
  char pfad[24];
  snprintf(pfad, sizeof(pfad), "/%s/anim.txt", albumDir[idx]);
  if (server.method() == HTTP_POST) {
    String txt = server.arg("plain");
    if (txt.length() > 2048) { sendeFehler(413, "anim.txt too long"); return; }
    if (!txt.length()) {
      SD.remove(pfad);
    } else {
      File f = SD.open(pfad, FILE_WRITE);
      if (!f) { sendeFehler(500, "SD card not writable"); return; }
      f.print(txt);
      f.close();
    }
    if (idx == albumCur) lebenLaden(coverVon == albumCur ? coverBild : -1);
    logbuch.printf("anim.txt for %s %s\n", albumDir[idx], txt.length() ? "written" : "deleted");
    server.send(200, "application/json", "{}");
    return;
  }
  File f = SD.open(pfad);
  if (!f) { server.send(404, "text/plain", "no anim.txt\n"); return; }
  server.streamFile(f, "text/plain");
  f.close();
}

static void webBegin() {
  server.on("/", HTTP_GET, [] {
    server.send_P(200, "text/html; charset=utf-8", WEB_PAGE);
  });
  server.on("/api/status", HTTP_GET, [] {
    JsonDocument doc;
    statusJson(doc);
    sendeJson(doc);
  });
  server.on("/api/cmd",         HTTP_POST, handleCmd);
  server.on("/api/settings",               handleSettings);   // GET reads, POST sets
  server.on("/api/nfclog",      HTTP_GET,  handleNfcLog);
  server.on("/api/bild",        HTTP_GET,  handleBild);
  server.on("/api/log",         HTTP_GET,  handleLog);
  server.on("/api/anim",        HTTP_GET,  handleAnim);
  server.on("/api/anim",        HTTP_POST, handleAnim);
  server.on("/api/datei",       HTTP_GET,  handleDatei);
  server.on("/api/datei",       HTTP_POST, handleDateiFertig, handleDateiHoch);
  server.on("/api/stats",       HTTP_GET,  handleStats);
  server.on("/api/stats/reset", HTTP_POST, handleStatsReset);
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  server.begin();
}

// ---- Network
static void netzBegin() {
  wetterMux = xSemaphoreCreateMutex();
  if (!WLAN_SSID[0]) {
    logbuch.println("WiFi: no credentials in secrets.h, staying offline");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WLAN_SSID, WLAN_PASS);
  webBegin();
  xTaskCreatePinnedToCore(wetterTask, "wetter", 8192, nullptr, 1, &wetterTaskH, 0);
  logbuch.printf("WiFi: connecting to %s\n", WLAN_SSID);
}

// On connect: set the clock, mDNS, weather
static void netzUpdate() {
  static bool war = false;
  if (!wetterTaskH) return;
  bool ist = WiFi.status() == WL_CONNECTED;
  if (ist && !war) {
    logbuch.printf("WiFi: connected, %s\n", WiFi.localIP().toString().c_str());
    configTzTime(TZ_INFO, "de.pool.ntp.org", "pool.ntp.org");
    if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
    xTaskNotifyGive(wetterTaskH);
  } else if (!ist && war) {
    logbuch.println("WiFi: disconnected");
    MDNS.end();
  }
  war = ist;
  server.handleClient();
}

// Button held at power-on: measure several times
static bool startTaste(uint8_t bits) {
  bool da = false;
  tasterRoh();
  for (int i = 0; i < 12; i++) {
    if (tasterRoh() == bits) da = true;
    delay(10);
  }
  return da;
}

static void diagZeigen() {
  diagMagic = 0;
  textMitte("Drive check", MITTE_X, 40, &FreeSansBold9pt7b, ST77XX_WHITE);
  tft.setTextColor(C_MUTED);
  int y = 60;
  auto zeile = [&](const char *name, uint32_t wert) {
    tft.setCursor(50, y);
    tft.printf("%-12s%lu", name, (unsigned long)wert);
    y += 16;
  };
  zeile("read", diagSekt);
  zeile("written", diagSchreib);
  zeile("errors", diagFehler);
  zeile("max n", diagMax);
  zeile("max off", diagOff);
  zeile("first LBA", diagErste);
  zeile("last LBA", diagLetzte);
  zeile("stack free", diagStackMin);
  tft.setCursor(50, y);
  tft.printf("LBA 2048    %06lX", (unsigned long)diagBoot3);
  tft.zeigen();
  for (int i = 0; i < 400 && !tastenJetzt && !tpIrq; i++) delay(10);
  tft.fillScreen(ST77XX_BLACK);
}

void setup() {
  // Bigger USB buffer. Do NOT set the timeout to 0: core 2.0.17 then waits forever if no PC reads.
  Serial.setTxBufferSize(4096);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(20);
  delay(200);
  logbuchBegin();
  logbuch.println("\n=== speakerrocket ===");

  nvsLaden();
  bool laufwerk = startTaste(T_GRUEN) || laufwerkWunsch == LAUFWERK_MAGIC;
  laufwerkWunsch = 0;
  lichtBegin();

  // Backlight stays off until the first picture is drawn
  ledcSetup(BLK_KANAL, 5000, 8);
  ledcAttachPin(PIN_LCD_BL, BLK_KANAL);
  blkSetzen(0);
  spiLcd.begin(PIN_LCD_CLK, -1, PIN_LCD_DIN, -1);
  if (!tft.begin(LCD_HZ, LCD_DREHUNG)) {
    logbuch.println("Display: no PSRAM for the frame buffer");
    while (true) delay(1000);
  }
  textMitte("speakerrocket", MITTE_X, 150, &FreeSansBold12pt7b, C_MUTED);
  blkBlende(BLK_HELL);
  touchBegin();

  // Report of the last USB drive session
  if (diagMagic == DIAG_MAGIC) diagZeigen();

  sdBegin();
  if (sdOk && laufwerk) laufwerkModus();

  for (uint8_t i = 0; i < albumCount; i++)
    if (stellen.s[0].album[0] && strncmp(albumDir[i], stellen.s[0].album, 7) == 0) {
      if (i != albumCur) ladeAlbum(i);
      break;
    }
  bool vonAus = standMagic == STAND_MAGIC;
  if (vonAus && standVol <= cfg.volMax) vol = standVol;
  standMagic = 0;

  nfcBegin();
  netzBegin();
  audioBegin();

  if (weiterTitel < 0) rest = trackCount ? trackLen[cur] : 0;
  sperreAktiv = sperrGrund();

  tft.fillScreen(ST77XX_BLACK);
  drawIcons();
  drawAll();
  aktivSeit = bedientSeit = millis();
  if (debugAn) zeigeDebug();
  // rocket launch after the metal button and after a power cut, not after a crash or flashing
  else if (vonAus || (esp_reset_reason() == ESP_RST_POWERON && !ruheModus)) { animStarten(true); startTon(); }
  else spielWieder(true);
  // Watchdog: restart if loop() hangs for more than 5 s
  enableLoopWDT();
}

// Without music, the fin buttons play memory; hold white 1 s to start the music
static bool memoryAn() {
  return zustand != LAEUFT && anzeige == ANZ_PLAYER;
}
#define WEISS_HALTEN_MS 1000

// Lamp: all warm white, clock and weather on the display
#define LAMPE_HALTEN_MS 250
static void stimmungKarte() {
  if (kartenArt(nfcUidTxt) == KARTE_LAVA)  zeigeLava();
  if (kartenArt(nfcUidTxt) == KARTE_FEUER) zeigeFeuer();
}
static void lampeSetzen(bool an) {
  logbuch.printf("Lamp %s\n", an ? "on" : "off");
  lampeBis = 0;
  if (an) { zeigeWetter(); lampeStufe = LAMPE_STUFEN; lampeAn = true; }
  else {
    lampeAn = false;
    if (nfcLiegtAuf && kartenArt(nfcUidTxt) >= KARTE_LAVA) stimmungKarte();
    else ausStandby();
  }
}
static void lampeMerken() {
  const uint8_t la[6] = { lampeRgb[0], lampeRgb[1], lampeRgb[2], lampeEffekt, lampeRing, lampeKuppel };
  nvs.putBytes("lampe", la, sizeof(la));
}
static void lampeZeitUm() {
  logbuch.println("Lamp off (timer)");
  lampeAn = false;
  lampeBis = 0;
  if (nfcLiegtAuf) stimmungKarte();
}
static void lampeHeller(int d) { lampeStufe = constrain((int)lampeStufe + d, 1, LAMPE_STUFEN); }

// Foot buttons
#define METALL_AUS_MS   1500     // hold this long = off
#define SCHLAF_HALTEN_MS 3000    // green + red this long = sleep mode
static void tastenUpdate() {
  static uint32_t wieder = 0;
  static uint32_t metallSeit = 0;
  static uint32_t paarSeit = 0;
  static bool     paarFertig = false;
  static uint32_t weissSeit = 0;
  const uint8_t   DREI = T_GRUEN | T_WEISS | T_ROT;
  static uint32_t dreiSeit = 0;
  static bool     dreiLos = true;
  static bool     vorSpiel = false, vorLief = false;
  static uint8_t  vorVol = 0;
  TastenWechsel w;
  while (xQueueReceive(tastenQ, &w, 0) == pdTRUE) {
    uint8_t neu = w.bits & ~w.vorher;
    if (w.bits != T_WEISS) weissSeit = 0;
    if (!neu) continue;
    aktivSeit = bedientSeit = millis();
    wieder = aktivSeit + 500;
    if (!w.vorher) { vorSpiel = imSpiel(); vorLief = zustand == LAEUFT; vorVol = vol; }
    if (neu & T_METALL) {
      if (anzeige == ANZ_AUS) ausStandby();
      else metallSeit = millis();
      continue;
    }
    if (lampeAn) {
      if (w.bits == T_GRUEN) lampeHeller(1);
      if (w.bits == T_ROT)   lampeHeller(-1);
      continue;
    }
    if (anzeige == ANZ_LAVA) {
      if (w.bits == T_GRUEN) lavaHeller(1);
      if (w.bits == T_ROT)   lavaHeller(-1);
      if (w.bits == T_WEISS) lavaFarbeSetzen(lavaFarbe + 1);
      continue;
    }
    if (anzeige == ANZ_FEUER) {
      if (w.bits == T_GRUEN) feuerHeller(1);
      if (w.bits == T_ROT)   feuerHeller(-1);
      if (w.bits == T_WEISS) feuerFarbeSetzen(feuerFarbe + 1);
      continue;
    }
    if (animLaeuft()) { animSofortEnde(); continue; }
    if (anzeige == ANZ_SPIEL) continue;    // belongs to the game (licht.h)
    if (anzeige == ANZ_RENNEN) { rennenTaste(neu); continue; }
    if (anzeige == ANZ_BURG) { burgTaste(neu); continue; }
    if (anzeige == ANZ_STEINE) { steineTaste(neu); continue; }
    if (anzeige == ANZ_PINBALL) { pinballTaste(neu); continue; }
    if (anzeige == ANZ_BREAKOUT) { breakoutTaste(neu); continue; }
    if (anzeige == ANZ_FAHRRAD) { fahrradTaste(neu); continue; }
    if (anzeige == ANZ_BMX) { bmxTaste(neu); continue; }
    if (anzeige == ANZ_COCKPIT) { cockpitTaste(neu); continue; }
    if (anzeige == ANZ_MONSTER) { monsterTaste(neu); continue; }
    if (memoryAn()) {                      // belongs to the ring
      if (w.bits == T_WEISS) weissSeit = millis();
      continue;
    }
    if (anzeige != ANZ_PLAYER && !debugAn) {
      ausStandby();
      wieder += 1000;
      continue;
    }
    if (neu & T_GRUEN) volSetzen(volGesperrt ? vol : vol + 1);
    if (neu & T_ROT)   volSetzen(volGesperrt ? vol : vol - 1);
    if (neu & T_WEISS) playToggle();
  }
  uint8_t halt = tastenJetzt;
  if (metallSeit) {
    uint32_t d = millis() - metallSeit;
    if (!(halt & T_METALL)) {
      metallSeit = 0; lichtAusFort = 0;
      if (tafelSpiel()) { musikMerken(); zeigePlayer(); }
      else if (anzeige == ANZ_LAVA) lavaEnde();
      else if (anzeige == ANZ_FEUER) feuerEnde();
      else if (anzeige == ANZ_IDLE || anzeige == ANZ_ALBEN) ausStandby();
    }
    else if (d >= METALL_AUS_MS) { metallSeit = 0; lichtAusFort = 0; ganzAus(); }
    else lichtAusFort = 1 + d * 254 / METALL_AUS_MS;
  }
  if (!halt) dreiLos = true;
  if (halt != DREI) dreiSeit = 0;
  else if (!dreiSeit) dreiSeit = millis();
  else if (dreiLos && !justierung && !debugAn && !vorSpiel && millis() - dreiSeit >= LAMPE_HALTEN_MS) {
    dreiLos = false;
    weissSeit = 0;
    if (!lampeAn) {
      if (vol != vorVol) volSetzen(vorVol);
      if ((zustand == LAEUFT) != vorLief) playToggle();
    }
    lampeSetzen(!lampeAn);
  }
  if ((lampeAn || stimmung()) && dreiLos && !justierung && (halt == T_GRUEN || halt == T_ROT) &&
      (int32_t)(millis() - wieder) >= 0) {
    wieder = millis() + 200;
    aktivSeit = bedientSeit = millis();
    if (lampeAn) lampeHeller(halt == T_GRUEN ? 1 : -1);
    else if (anzeige == ANZ_LAVA) lavaHeller(halt == T_GRUEN ? 1 : -1);
    else         feuerHeller(halt == T_GRUEN ? 1 : -1);
  }
  if (halt == (T_GRUEN | T_ROT) && zustand == LAEUFT && anzeige == ANZ_PLAYER) {
    if (!paarSeit) paarSeit = millis();
    else if (!paarFertig && millis() - paarSeit >= SCHLAF_HALTEN_MS) {
      paarFertig = true;
      schlafSetzen(!schlafModus);
    }
  } else if (halt != (T_GRUEN | T_ROT)) {
    paarSeit = 0;
    paarFertig = false;
  }
  if (weissSeit && halt == T_WEISS && memoryAn() && millis() - weissSeit >= WEISS_HALTEN_MS) {
    weissSeit = 0;
    if (anzeige != ANZ_PLAYER) zeigePlayer();
    playToggle();
  }
  if (dreiLos && (halt == T_GRUEN || halt == T_ROT) && anzeige == ANZ_PLAYER && !memoryAn() && !justierung &&
      !volGesperrt && (int32_t)(millis() - wieder) >= 0) {
    wieder = millis() + 200;
    aktivSeit = bedientSeit = millis();
    volSetzen(halt == T_GRUEN ? vol + 1 : vol - 1);
  }
}

static void gesteVerarbeiten(const TouchGeste &g) {
  aktivSeit = bedientSeit = millis();
  if (animLaeuft()) { animSofortEnde(); return; }
  if (debugAn) return;
  if (anzeige == ANZ_SPIEL) {
    if (g.art == G_TIPP) spielTipp(g.x, g.y);
    return;
  }
  if (anzeige == ANZ_BURG) { if (g.art == G_TIPP) burgTipp(g.x, g.y); return; }
  if (anzeige == ANZ_LAVA) { lavaFarbeSetzen(lavaFarbe + 1); return; }
  if (anzeige == ANZ_NEU) { zeigePlayer(); return; }
  if (anzeige == ANZ_FEUER) { if (g.art == G_TIPP) feuerTonSetzen(!feuerTon); return; }
  if (anzeige == ANZ_STEINE) { steineGeste(g.art, g.x, g.y); return; }
  if (anzeige == ANZ_PINBALL) { pinballGeste(g.art, g.x, g.y); return; }
  if (anzeige == ANZ_BREAKOUT) { breakoutGeste(g.art, g.x, g.y); return; }
  if (anzeige == ANZ_FAHRRAD) { fahrradGeste(g.art, g.x, g.y); return; }
  if (anzeige == ANZ_BMX) { bmxGeste(g.art, g.x, g.y); return; }
  if (anzeige == ANZ_COCKPIT) { cockpitGeste(g.art, g.x, g.y); return; }
  if (anzeige == ANZ_MONSTER) { monsterGeste(g.art, g.x, g.y); return; }
  if (anzeige == ANZ_RENNEN) {             // tap or swipe
    if (rnPhase == RN_BEREIT) { if (g.art == G_TIPP) { if (g.x < MITTE_X) rnLos(); else cockpitStarten(); } return; }
    if (g.art == G_TIPP)        rennenLenken(g.x < MITTE_X ? -1 : 1);
    else if (g.art == G_LINKS)  rennenLenken(-1);
    else if (g.art == G_RECHTS) rennenLenken(1);
    return;
  }
  if (anzeige == ANZ_ALBEN) {
    if (g.art == G_TIPP) albenTipp(g.x, g.y);
    else zeigePlayer();
    return;
  }
  if (anzeige != ANZ_PLAYER) { ausStandby(); return; }
  musikMerken();

  if (g.art == G_TIPP && trackCount) {
    int dx = g.x - BADGE_X, dy = g.y - BADGE_Y, r = BADGE_R + 12;
    if (dx * dx + dy * dy <= r * r) { zeigeAlben(); return; }
  }

  bool aufBild = g.y < KACHEL_Y - 12;
  if (aufBild && g.art == G_LINKS)  { albumWechsel(1);  return; }
  if (aufBild && g.art == G_RECHTS) { albumWechsel(-1); return; }
  if (g.art != G_TIPP) return;
  if (aufBild) {
    if (g.y < BAR_Y - 6) audioSpulen(g.x < MITTE_X ? -SPUL_SEK : SPUL_SEK);
    return;
  }
  int k = 0;
  while (k < KACHEL_N - 1 && g.x >= KACHEL[k + 1].x - 2) k++;
  switch (k) {
    case K_ZURUECK: prevTrack();  break;
    case K_PLAY:    playToggle(); break;
    case K_WEITER:  nextTrack();  break;
  }
}

// What the ring shows follows from what the box is doing
#define PAUSE_ATMEN_MS 60000
static void lichtUpdate() {
  static uint8_t  zAlt = 255;
  static uint32_t zSeit = 0;
  if (zustand != zAlt) { zAlt = zustand; zSeit = millis(); }
  if (lampeAn && anzeige != ANZ_IDLE) lampeAn = false;
  if (lampeAn && lampeBis && (int32_t)(millis() - lampeBis) >= 0) lampeZeitUm();
  uint8_t m = LICHT_BOGEN;
  if (animModus == ANIM_EIN)           m = animPhase ? LICHT_RAKETE : LICHT_ZAHL;
  else if (animModus == ANIM_AUS_)     m = animPhase ? LICHT_AUS : LICHT_ZAHL;
  else if (anzeige == ANZ_AUS)         m = LICHT_AUS;
  else if (anzeige == ANZ_SPIEL)       m = LICHT_SPIEL;
  else if (tafelSpiel())           m = LICHT_RENNEN;
  else if (lampeAn)                    m = LICHT_LAMPE;
  else if (anzeige == ANZ_LAVA)        m = LICHT_LAVA;
  else if (anzeige == ANZ_FEUER)       m = LICHT_FEUER;
  else if (sperreAktiv == SPERRE_RUHE) m = LICHT_AUS;
  else if (anzeige == ANZ_IDLE)        m = LICHT_STANDBY;
  else if (memoryAn())                 m = LICHT_ECHO;
  lichtModus = m;
  uint16_t len = trackCount ? trackLen[cur] : 0;
  lichtFort   = zustand == LAEUFT && len ? (uint8_t)max(1L, 255L * (len - min(rest, len)) / len) : 0;
  lichtPause  = zustand == PAUSE && millis() - zSeit < PAUSE_ATMEN_MS;
  lichtSchlaf = schlafModus;
  lichtMusik  = playerDran();
  ambiAn      = zustand == LAEUFT && anzeige == ANZ_PLAYER && coverDa && coverVon == albumCur;
}

#ifdef USB_TEST
// Test build only (-DUSB_TEST): lines on USB. "bild" sends the picture, "demo 1" lets BMX ride alone,
// "bmx" opens the bike panel, "taste 1 150" presses buttons.
static void usbTest() {
  static char z[40];
  static uint8_t n = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c != '\n') { if (n < sizeof(z) - 1 && c != '\r') z[n++] = c; continue; }
    z[n] = 0; n = 0;
    int a = 0, b = -1;
    if (!strcmp(z, "bild")) {
      const uint32_t len = LCD_B * LCD_H * 2;
      const uint8_t *p = (const uint8_t *)tft.getBuffer();
      Serial.printf("\nBILD %u %u %u\n", LCD_B, LCD_H, (unsigned)len);
      for (uint32_t i = 0, leer = 0; i < len && leer < 2000;) {
        const size_t w = Serial.write(p + i, min((uint32_t)512, len - i));
        i += w;
        if (w) leer = 0; else { leer++; delay(1); }
        feedLoopWDT();
      }
    } else if (sscanf(z, "demo %d", &a) == 1) bmxDemo(a == 1);
    else if (!strcmp(z, "bmx")) zeigeFahrrad();
    else if (sscanf(z, "taste %d %d", &a, &b) >= 1) tasteSimulieren(a & 15, b > 0 ? b : 150);
    else if (!strcmp(z, "stand")) Serial.printf("\nSTAND anz %d phase %d etappe %u punkte %u herzen %u x %d ms %u bilder %u us %u max %u\n", anzeige, bxPhase, bxEtappe, (unsigned)bxPunkte, bxHerzen, (int)bxRad.x, (unsigned)millis(), (unsigned)sbMessN, (unsigned)(sbMessN ? sbMessSumme / sbMessN : 0), (unsigned)sbMessHoch);
  }
}
#endif

void loop() {
  static uint32_t tick = 0;
#ifdef USB_TEST
  usbTest();
#endif

  wegmarke("network");
  netzUpdate();
  wegmarke("nfc");
  nfcUpdate();
  wegmarke("buttons");
  tastenUpdate();
  wegmarke("touch");
  TouchGeste g = touchUpdate();
  if (g.art != G_KEINE) gesteVerarbeiten(g);

  wegmarke("audioSync");
  audioSync();

  if (millis() - tick >= 1000) {
    tick = millis();
    wegmarke("every second");
    if (zustand == LAEUFT) {
      aktivSeit = millis();
      statTick();
      audioZeit();
    }
    if (imSpiel()) spielTick();
    spielBuchTick();
    sperrePruefen();
    statSpeichern(false);
    wegmarke("set clock");
    stellenPflegen();
    wegmarke("every second");
    static const char *ANZ_TXT[] = { "player", "clock", "off", "debug", "launch", "memory", "racing", "albums", "castle", "blocks", "lava", "campfire", "new card", "pinball", "breakout", "bike", "bmx", "cockpit", "monster" };
    char st[64];
    snprintf(st, sizeof(st), "%s, %s, album %u track %u, vol %u", zustandTxt(),
             ANZ_TXT[anzeige], albumCur, cur + 1, vol);
    logbuchTakt(st);
    static bool uhrNotiert = false;
    struct tm jetzt;
    if (!uhrNotiert && zeitLokal(&jetzt)) {
      uhrNotiert = true;
      logbuchDatei("Clock: %02d.%02d.%04d %02d:%02d:%02d", jetzt.tm_mday, jetzt.tm_mon + 1,
                   jetzt.tm_year + 1900, jetzt.tm_hour, jetzt.tm_min, jetzt.tm_sec);
    }
    if (anzeige == ANZ_PLAYER) {
      if (sdOk && albumCount && coverVon == albumCur && bildGewuenscht() != coverBild) {
        wegmarke("picture change");
        drawCover();
      }
      drawTime(); drawBar();
    }
  }

  static bool warVol = false;
  bool istVol = volMode();
  if (warVol && !istVol && anzeige == ANZ_PLAYER) { drawBar(); drawTime(true); }
  warVol = istVol;

  wegmarke("anim");
  animUpdate();                            // countdown, rocket, padlock
  if (spulHell && millis() - spulSeit >= SPUL_HELL_MS) {
    spulHell = 0;
    if (anzeige == ANZ_PLAYER) drawCover();
  }
  wegmarke("animation");
  lebenUpdate();
  wegmarke("game");
  spielUpdate();
  rennenUpdate();
  burgUpdate();
  steineUpdate();
  lavaUpdate();
  feuerUpdate();
  pinballUpdate();
  breakoutUpdate();
  fahrradUpdate();
  bmxUpdate();
  cockpitUpdate();
  monsterUpdate();
  spielBuchUpdate();
  spielMerken();
  wegmarke("idle");
  ruheUpdate();
  if (debugAn) debugUpdate();
  else         idleUpdate();
  lichtUpdate();
  wegmarke("draw");
  tft.zeigen();
  wegmarke("pause");
  delay(5);
}

// ---- SD card as USB drive
// Hold green at power-on. The box itself must NOT touch the card in this mode.
// Leave with the white button or by ejecting the drive.
// TinyUSB switches the port to USB OTG only here
#include <USB.h>
#include <USBMSC.h>
#include <soc/rtc_cntl_reg.h>

static USBMSC msc;
static volatile bool mscAuswurf = false;

// The PC asks for several sectors at once, readRAW reads only one: loop.
static uint8_t mscBuf[512];

static int32_t mscRead(uint32_t lba, uint32_t off, void *buf, uint32_t len) {
  uint8_t *p = (uint8_t *)buf;
  uint32_t n = len / 512;
  uint32_t frei = uxTaskGetStackHighWaterMark(NULL);
  if (frei < diagStackMin) diagStackMin = frei;
  if (diagErste == 0xFFFFFFFF) diagErste = lba;
  if (off > diagOff) diagOff = off;
  if (n > diagMax) diagMax = n;
  for (uint32_t i = 0; i < n; i++) {
    if (!SD.readRAW(mscBuf, lba + i)) { diagFehler++; return -1; }
    if (lba + i == 2048)
      diagBoot3 = mscBuf[0] | (mscBuf[1] << 8) | ((uint32_t)mscBuf[2] << 16);
    memcpy(p + i * 512, mscBuf, 512);
  }
  diagSekt += n;
  diagLetzte = lba;
  return n * 512;
}

static int32_t mscWrite(uint32_t lba, uint32_t off, uint8_t *buf, uint32_t len) {
  uint32_t n = len / 512;
  diagSchreib += n;
  for (uint32_t i = 0; i < n; i++) {
    memcpy(mscBuf, buf + i * 512, 512);
    if (!SD.writeRAW(mscBuf, lba + i)) { diagFehler++; return -1; }
  }
  return n * 512;
}

static bool mscStartStop(uint8_t power, bool start, bool eject) {
  if (!start && eject) mscAuswurf = true;
  return true;
}

static void laufwerkModus() {
  logbuch.println("USB drive mode");
  tft.fillScreen(ST77XX_BLACK);
  textMitte("USB drive", MITTE_X, 60, &FreeSansBold12pt7b, ST77XX_WHITE);
  textMitte("Eject it to finish", MITTE_X, 100, &FreeSansBold9pt7b, C_MUTED);
  textMitte("or press white", MITTE_X, 122, &FreeSansBold9pt7b, C_MUTED);

  // Check the key sectors first, both must end with 55 AA
  uint8_t s[512];
  bool ok0 = SD.readRAW(s, 0);
  uint16_t sig0 = ok0 ? (s[510] | (s[511] << 8)) : 0;
  uint32_t start = ok0 ? (s[454] | (s[455] << 8) | (s[456] << 16) | ((uint32_t)s[457] << 24)) : 0;
  tft.setTextColor(sig0 == 0xAA55 ? ST77XX_GREEN : ST77XX_RED);
  tft.setCursor(50, 160);
  tft.printf("S0 %04X  Partition %lu", sig0, (unsigned long)start);

  bool okP = SD.readRAW(s, start ? start : 2048);
  uint16_t sigP = okP ? (s[510] | (s[511] << 8)) : 0;
  tft.setTextColor(sigP == 0xAA55 ? ST77XX_GREEN : ST77XX_RED);
  tft.setCursor(50, 176);
  tft.printf("PB %04X  %c%c%c%c%c", sigP, s[82], s[83], s[84], s[85], s[86]);

  // Capacity reported to the PC
  uint32_t sekt = SD.numSectors();
  tft.setTextColor(C_MUTED);
  tft.setCursor(50, 192);
  tft.printf("%lu sectors", (unsigned long)sekt);
  tft.zeigen();

  diagMagic = DIAG_MAGIC;
  diagSekt = diagFehler = diagMax = diagOff = 0;
  diagSchreib = diagLetzte = diagBoot3 = 0;
  diagErste = 0xFFFFFFFF;
  diagStackMin = 0xFFFFFFFF;

  msc.vendorID("ESP32");
  msc.productID("Speakerrocket");
  msc.productRevision("1.0");
  msc.onRead(mscRead);
  msc.onWrite(mscWrite);
  msc.onStartStop(mscStartStop);
  msc.mediaPresent(true);
  msc.begin(sekt, 512);
  Serial.end();
  delay(300);
  USB.begin();

  // From here on only the USB task may use the card
  while (!mscAuswurf && tastenJetzt != T_WEISS) delay(20);
  delay(500);
  CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL | RTC_CNTL_SW_USB_PHY_SEL);
  esp_restart();
}
