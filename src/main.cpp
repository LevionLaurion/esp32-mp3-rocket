// speakerrocket - Kinder-Musikbox in Raketenform
//
// Board:   ESP32-S3 N16R8, Belegung in pins.h
// Display: 1,69" ST7789V2 240x280 mit Touch CST816T
// Ton:     Audio BFF, MAX98357A und SD-Karte
// Fuss:    drei Flossentaster, Metalltaster, Ring mit 20 LEDs (licht.h)
// NFC:     PN532 seriell, Schalter 0 0, VCC 5V
//
// Bedienung, waehrend Musik laeuft:
//   Gruen            lauter, halten = weiter
//   Rot              leiser, halten = weiter
//                    (Sperrknopf der Webseite: dann nur noch von dort, bis zum Neustart)
//   Weiss            Pause
//   Gruen + Rot 3 s  Einschlafmodus: dunkler, Mond, nach dieser Folge aus
// Ruhemodus (Schalter der Webseite, Reiter Sperren): Bild und Lichter aus,
// auch waehrend eine Folge laeuft. Die erste Taste weckt nur, danach tun die
// Tasten 30 s lang, was sie sonst tun; dann wird die Box wieder dunkel.
// Laeuft nichts, gehoeren die drei Flossentaster dem Ring: er spielt jede
// Tastenfolge nach (Memory). Weiss 1 s halten startet dann die Musik.
//   Metalltaster     1,5 s halten = ganz aus (roter Kreis am Ring),
//                    noch einmal = wieder an mit Raketenstart (Bild, Ring,
//                    Ton /system/rakete.wav), bei dunklem Bild kurz = wecken
//   Gruen + Weiss + Rot zusammen  Lampe an oder aus: alles warmweiss, Bild zeigt
//                    Uhr und Wetter, Gruen = heller, Rot = dunkler, Metalltaster
//                    kurz = auch aus. Nicht mitten im Spiel. 5 s gehalten: Ring
//                    ausrichten (licht.h)
//   Touch            Bild links antippen = 15 s zurueck, rechts = 15 s vor,
//                    Bild wischen = anderes Album,
//                    Nummernkreis oben links = Albumauswahl (Kreise mit
//                    den Albumnummern, einen antippen),
//                    Kacheln = zurueck, abspielen, weiter
//   NFC-Karte        auflegen = abspielen (weckt auch das dunkle Bild),
//                    abnehmen = Pause, wieder auflegen = weiter
//   Figur            Musikkarte mit eigenen Alben (Kuenstler): spielt deren
//                    zuletzt gehoertes weiter, Wischen nur durch ihre Alben
//   Steuerkarten     Spielkarte = Spiel, Wetterkarte = Wetter,
//                    Rennkarte = Autorennen, Burgkarte = Abrissspiel (burg.h),
//                    Steinekarte = Steinespiel (steine.h), Weiss auf der Tafel
//                    wechselt reihum, Spielkarte jeder Art abnehmen beendet
//                    die Runde und geht in den Standby, Metalltaster kurz = zur Musik
//                    (Weboberflaeche, Abschnitt Karten, legt sie fest)
//                    Lavakarte = Lavalampe (lava.h), abnehmen = Standby
//                    Feuerkarte = Lagerfeuer mit Knistern (feuer.h), abnehmen = Standby
// Ring: Fortschritt der Folge, Pause atmet orange, Lautstaerke gruen bis rot,
// Karte erkannt blitzt gruen, Fehler rot (licht.h).
// Logbuch mit Neustartgrund und Absturzbericht: GET /api/log (logbuch.h).
// Bewegung im Albumbild je Album per anim.txt (bildleben.h, /api/anim).
// Im Spiel gehoeren Gruen, Weiss und Rot dem Spiel.
// Autorennen: Gruen = links, Rot = rechts (oder Bild links/rechts antippen),
//                    Metalltaster kurz = zurueck zur Musik. Man hat drei
//                    Autos, kann andere von der Seite ins Gras schieben,
//                    dann kommt kurz die Polizei. Zwei bis vier Spuren und
//                    die Umgebung wechseln unterwegs. Weiss zuendet den
//                    eingesammelten Schild, sonst hupt es. Gruen und Rot
//                    zusammen = Sprung.
// Lief beim Ausschalten ein Spiel, steht nach dem Start wieder dessen Tafel da.
//
// Ton: ESP32-audioI2S dekodiert die MP3s in einem eigenen Task und gibt sie
// per I2S an den MAX98357A. Der Player-Zustand in loop() bleibt die einzige
// Wahrheit, audioSync() gleicht den Dekoder daran an.
// Titelbilder kommen als cover.bmp aus dem Albumordner der SD-Karte.
//
// Netz (Stufe 3 und 4 aus KONZEPT.md): WLAN-Zugang aus include/secrets.h,
// Uhrzeit per NTP, Weboberflaeche unter http://speakerrocket.local mit
// JSON-API, Regeln (Hoerdauer, Lautstaerke-Deckel, Ruhezeit) und Statistik
// im NVS, Wetter von Open-Meteo. Spielt laenger nichts, wird das Display
// zur Uhr mit Wettersymbol (Langweil-Anzeige).
//
// Der Stand fuer das alte Board (XIAO ESP32S3 Plus, Display 128x160) liegt
// in Git unter 2d93e44.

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
#include <lwip/sockets.h>              // select, send: sendeSicher
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Audio.h>                       // ESP32-audioI2S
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
#include "web_page.h"

#define HOSTNAME  "speakerrocket"
#define TZ_INFO   "CET-1CEST,M3.5.0,M10.5.0/3"   // Mitteleuropa mit Sommerzeit

// Wetterabruf: alle 30 Minuten, nach einem Fehler nach 5 Minuten erneut.
// Daten aelter als 3 Stunden gelten als verfallen (Anzeige "--").
#define WETTER_INTERVALL_MS  (30UL * 60 * 1000)
#define WETTER_RETRY_MS      (5UL * 60 * 1000)
#define WETTER_VERFALL_MS    (3UL * 60 * 60 * 1000)

#define BLK_KANAL   0         // LEDC-Kanal fuer die Beleuchtung
#define BLK_HELL    255       // volle Helligkeit
#define LCD_DREHUNG 2         // so sitzt das Display in der Rakete
#define LCD_HZ      40000000      // bis 22.12.2026 20 MHz; Bildfehler = zurueck auf 20000000

// Layout in Displaypunkten. Die Ecken des Glases sind rund (Radius rund 43).
// Das Albumbild geht ueber die ganze Breite, oben schneidet das Glas die
// Ecken ab (die Bilder lassen dort Himmel). Darunter der Fortschritt randlos
// ueber die ganze Breite mit der Zeit mittig darauf, dann die Kacheln.
#define MITTE_X     (LCD_B / 2)
#define COVER_W     240
#define COVER_H     200
#define COVER_X     0
#define COVER_Y     0
#define COVER_R     12        // Rundung der unteren Bildecken
#define BADGE_X     35        // Nummernkreis oben links, gleicher Abstand nach oben und links,
#define BADGE_Y     35        // rund 5 Punkte Luft zur Glasrundung
#define BADGE_R     27        // oben die Nummer des Albums, darunter die der Folge
#define BAR_X       0         // Fortschritt randlos wie Bild und Kacheln
#define BAR_Y       204
#define BAR_W       LCD_B
#define BAR_H       20        // Restzeit oder Lautstaerke steht mittig darauf
#define BAR_R       8
#define KACHEL_Y    228       // Reihe der Touch-Kacheln, randlos bis an das Glas
#define KACHEL_H    52
#define KACHEL_MY   (KACHEL_Y + 25)   // Hoehe der Symbole, etwas ueber der Mitte (unten rundet das Glas)
#define GLAS_R      43        // Rundung des sichtbaren Glases

struct Kachel { int16_t x, w; };
enum { K_ZURUECK, K_PLAY, K_WEITER, KACHEL_N };
static const Kachel KACHEL[KACHEL_N] = { { 0, 70 }, { 76, 88 }, { 170, 70 } };

// Farben als RGB565
#define C_BADGE     0xFE2E
#define C_BADGE_TXT 0x4120
#define C_TITEL     0x4D9F    // Folgenkreise der Auswahl (Blau der Webseite)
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

// Eigener SPI-Bus fuers Display. MISO bleibt unbelegt: der Standardbus wuerde
// dafuer GPIO 13 nehmen, und das ist der Reset des Displays.
static SPIClass spiLcd(HSPI);
static Schirm   tft(&spiLcd, PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RST);
Adafruit_PN532  nfc(-1, &Serial1);

static void laufwerkModus();      // steht am Dateiende

// --------------------------------------------------- Laufwerk-Diagnose
// Zaehler, die eine Laufwerksitzung ueberleben. RTC_NOINIT uebersteht
// esp_restart(), aber kein Trennen der Versorgung - deshalb endet der
// Laufwerkmodus mit einem Neustart. Beim naechsten Normalstart zeigt
// setup() den Bericht an.
#include <esp_attr.h>
#define DIAG_MAGIC 0x4C4B5231
RTC_NOINIT_ATTR static uint32_t diagMagic;
RTC_NOINIT_ATTR static uint32_t diagSekt, diagFehler, diagMax, diagOff;
RTC_NOINIT_ATTR static uint32_t diagSchreib, diagErste, diagLetzte;
RTC_NOINIT_ATTR static uint32_t diagStackMin;  // kleinste freie Stackreserve (Byte)
RTC_NOINIT_ATTR static uint32_t diagBoot3;     // erste 3 Bytes von LBA 2048, erwartet 9058EB
#define LAUFWERK_MAGIC 0x4C575331
RTC_NOINIT_ATTR static uint32_t laufwerkWunsch;   // Neustart soll im Laufwerkmodus landen

// ------------------------------------------------------------ Zustand
// Obergrenzen. Mehr liest die Box nicht ein (das Logbuch meldet es mit ACHTUNG),
// und mehr passt nicht in die Auswahl hinter dem Nummernkreis: dort stehen die
// Alben und die Folgen des laufenden Albums als Kreise, hoechstens 7 Reihen zu
// 6 Kreisen (wahlRaster). 16 Alben sind 3 Reihen, 24 Folgen 4 Reihen: genau
// voll. Wer eine der beiden Zahlen erhoeht, muss die Auswahl umbauen (blaettern
// oder nach Reihe teilen) - der static_assert bei wahlRaster haelt den Bau
// sonst an. Dazu STAT_VER und STELLEN_VER hochzaehlen.
#define TRACK_MAX 24
#define ALBUM_MAX 16
static char     trackName[TRACK_MAX][80];  // lange Dateinamen (NN Titel - Album.mp3)
static uint16_t trackLen[TRACK_MAX];      // Sekunden, vorerst geschaetzt
static uint8_t  trackCount = 0;
static char     albumDir[ALBUM_MAX][8];   // Ordnernamen A0001..A9999
static uint8_t  albumCount = 0;
static uint8_t  albumCur = 0;

static uint8_t  cur      = 0;
static uint16_t rest     = 0;
// Drei Zustaende, nicht zwei: "bereit" ist etwas anderes als "pausiert".
// Beim Einschalten und nach einem Titelwechsel steht die Box bereit - dann
// gehoert kein Pausenzeichen aufs Bild. Das kommt nur, wenn jemand mitten
// im Hoeren wirklich unterbrochen hat.
enum Zustand { BEREIT, LAEUFT, PAUSE };
static Zustand zustand = BEREIT;
static uint8_t  vol      = 2;             // 0..12, nach dem Start Stufe 2
static uint32_t volShown = 0;             // Zeitpunkt der letzten Aenderung
static bool     sdOk = false;

// NFC-Stand fuer /api/status. Die Zaehler schreibt der Leser-Task.
static volatile bool     nfcOk      = false;   // Leser antwortet
static volatile uint32_t nfcVersion = 0;       // Firmwarewort des PN532
static char     nfcUidTxt[24] = "";       // zuletzt gelesene UID
static volatile uint32_t nfcUidZeit = 0;       // millis() der letzten Erkennung, 0 = nie
static volatile uint32_t nfcLesungen = 0;      // erkannte Karten seit dem Start
static uint32_t nfcFlanken   = 0;         // davon als neues Auflegen gewertet
static bool     nfcLiegtAuf  = false;
static bool     nfcWeb       = false;    // die aufliegende Karte kam von der Webseite, nicht vom Leser
static volatile bool     nfcSamOk   = false;   // SAMConfig bestaetigt?
static volatile uint32_t nfcAbfragen = 0;      // Leseversuche seit dem Start
static volatile uint32_t nfcMsMax   = 0;       // laengster Leseversuch in ms
static volatile uint32_t nfcMsLetzt = 0;       // Dauer des letzten Leseversuchs
static volatile uint32_t nfcNeustarts = 0;     // wie oft der Leser neu aufgesetzt wurde

// Debugbetrieb: das Display zeigt statt des Players ein Protokoll der
// Kartenlesungen mit Zeitstempel. Umschalten per Web (/api/cmd do=debug),
// abrufbar als JSON unter /api/nfclog.
#define NFCLOG_MAX 13
struct NfcLogEintrag { char zeit[10]; char txt[20]; };
static NfcLogEintrag nfcLog[NFCLOG_MAX];
static uint8_t  nfcLogAnz = 0, nfcLogNext = 0;
static uint32_t nfcLogVersion = 0;
static bool     debugAn = false;          // per /api/cmd do=debug einschaltbar

// ------------------------------------------------- Einstellungen (NVS)
// Alles, was die Weboberflaeche aendern kann. Liegt als ein Block im NVS;
// KONFIG_VER schuetzt vor alten Strukturen nach einem Firmware-Wechsel.
#define KONFIG_VER 1
struct Konfig {
  uint8_t  ver;
  float    lat, lon;          // Wetter-Ort
  char     ort[24];           // Anzeigename im Web
  uint16_t idleSek;           // Langweil-Anzeige nach n s ohne Wiedergabe, 0 = nie
  uint16_t maxMin;            // Hoerdauer je Tag in Minuten, 0 = unbegrenzt
  uint8_t  volMax;            // Lautstaerke-Deckel 1..12
  uint16_t ruheVon, ruheBis;  // Minuten seit Mitternacht, gleich = keine Ruhezeit
};
static Konfig cfg = { KONFIG_VER, 51.96f, 7.63f, "Muenster", 30, 0, 12, 0, 0 };

// ------------------------------------------------------ Statistik (NVS)
// Hoersekunden je Tag (Ring, [0] = heute), je Album und je Folge. Alben
// werden ueber ihren Ordnernamen gefuehrt, damit ein spaeter eingefuegter
// Ordner die Zaehler der anderen nicht verschiebt. Ohne gueltige Uhrzeit
// wird nichts verbucht - es gibt keinen Tag, dem man es zuordnen koennte;
// das Tageslimit faellt dann auf "Sekunden seit Einschalten" zurueck.
#define STAT_VER  2                        // 2: ALBUM_MAX 16, TRACK_MAX 24
#define STAT_TAGE 14
struct StatTag { uint32_t datum; uint32_t sek; };   // datum = JJJJMMTT, 0 = leer
struct Statistik {
  uint8_t  ver;
  StatTag  tag[STAT_TAGE];
  char     albumName[ALBUM_MAX][8];
  uint32_t albumSek[ALBUM_MAX];
  uint32_t titelSek[ALBUM_MAX][TRACK_MAX];
};
static Statistik statistik;
static bool      statDirty = false;
static uint32_t  statGespeichert = 0;     // millis() der letzten NVS-Schreibung
static uint32_t  sekOhneZeit = 0;         // Hoersekunden ohne gueltige Uhrzeit

// Spielzeit (Merkspiel, Autorennen) je Tag und die Limits dafuer. Beides
// liegt in eigenen NVS-Bloecken ("spielz", "cfg2") und nicht in Statistik
// und Konfig: so bleiben Hoerstatistik und Einstellungen beim Wechsel auf
// diese Firmware erhalten. maxGesamtMin zaehlt Hoeren und Spielen zusammen.
#define SPIELZ_VER 1
struct SpielZeit { uint8_t ver; uint32_t gesamtSek; StatTag tag[STAT_TAGE]; };
static SpielZeit spielZeit;
static bool      spielDirty = false;
static uint32_t  spielSekOhneZeit = 0;    // Spielsekunden ohne gueltige Uhrzeit
#define LIMIT_VER 1
struct Limits { uint8_t ver; uint16_t maxSpielMin; uint16_t maxGesamtMin; };   // Minuten je Tag, 0 = unbegrenzt
static Limits limits = { LIMIT_VER, 0, 0 };
static Preferences nvs;

// Sperre: warum die Box gerade nicht spielen darf
enum Sperre : uint8_t { FREI = 0, SPERRE_TAG, SPERRE_RUHE };
static uint8_t sperreAktiv = FREI;

// --------------------------------------------------------------- Wetter
// Wird von einem eigenen Task geholt (blockiert die Bedienung nicht) und
// unter einem Mutex uebergeben. version zaehlt jede Aenderung, damit die
// Anzeige nur bei neuen Daten neu zeichnet.
struct Wetter {
  bool     gueltig;
  float    temp, tmin, tmax;
  int      code;              // WMO-Wettercode
  bool     tag;               // is_day
  uint32_t stand;             // millis() des Abrufs
  char     fehler[40];        // letzter Fehler, leer = keiner
};
static Wetter            wetter = {};
static uint32_t          wetterVersion = 0;
static SemaphoreHandle_t wetterMux = nullptr;
static TaskHandle_t      wetterTaskH = nullptr;

// ------------------------------------------------------ Anzeige-Modus
enum Anzeige : uint8_t { ANZ_PLAYER, ANZ_IDLE, ANZ_AUS, ANZ_DEBUG, ANZ_ANIM, ANZ_SPIEL, ANZ_RENNEN, ANZ_ALBEN, ANZ_BURG, ANZ_STEINE, ANZ_LAVA, ANZ_FEUER, ANZ_NEU };
static Anzeige  anzeige   = ANZ_PLAYER;
static uint32_t aktivSeit = 0;            // letzte Bedienung oder Wiedergabe
static bool     nfcEin    = false;        // hat die Karte zuletzt eingeschaltet?

// Letzte Taetigkeit nach Start und Standby (spielWieder, spielMerken)
enum SpielMerker : uint8_t { SPIEL_KEINS = 0, SPIEL_RENNEN = 1, SPIEL_MERK = 2, SPIEL_BURG = 3, SPIEL_STEINE = 4 };
static uint8_t  spielZuletzt = 0;         // NVS "zuletzt": 0 keins, 1 Rennen, 2 Merkspiel, 3 Burg, 4 Steine
static bool     spielVonSelbst = false;   // die Tafel kam von Start oder Standby, nicht von Karte oder Web

// Ruhemodus: die Box bleibt dunkel (Bild, Ring, Taster), der Ton laeuft
// weiter. Nur Bedienung an der Box selbst weckt sie - Taste, Touch, Karte -,
// und zwar fuer RUHE_WACH_MS nach der letzten Bedienung. Folgenwechsel und
// Kommandos von der Webseite lassen sie dunkel (Still). Der Schalter liegt
// im NVS unter "ruhe" und ueberlebt Neustart und Flashen.
#define RUHE_WACH_MS 30000
static bool     ruheModus   = false;
static bool     ruheDunkel  = false;      // dunkel, weil der Ruhemodus es so wollte
static uint32_t bedientSeit = 0;          // letzte Bedienung an der Box selbst
static uint8_t  stillTiefe  = 0;          // > 0: was gerade geschieht, kommt nicht von der Box
struct Still {
  bool an;
  explicit Still(bool a = true) : an(a) { if (an) stillTiefe++; }
  ~Still() { if (an) stillTiefe--; }
};

// Spielerei beim Ein- und Ausschalten (gezeichnet wird weiter unten)
#define ANIM_COUNT_MS   10000    // Countdown beim Ausschalten
// Raketenstart beim Einschalten (Metalltaster nach "ganz aus")
#define ANIM_EIN_COUNT_MS 5000   // 5 .. 1
#define ANIM_ZUEND_MS      900   // Zuendung: Rauch, Wackeln
#define ANIM_STEIG_MS     4300   // Steigflug, die Kamera fliegt mit
#define ANIM_RAUS_MS       700   // oben hinaus
#define ANIM_BLITZ_MS      600   // weisser Blitz, dann der Player
#define ANIM_RAKETE_MS   (ANIM_ZUEND_MS + ANIM_STEIG_MS + ANIM_RAUS_MS + ANIM_BLITZ_MS)
#define START_TON "/system/rakete.wav"   // tools/sounds/raketenstart.py, laeuft zum Bild
#define RENN_TON_START "/system/rennen_start.wav"   // tools/sounds/rennen.py
#define RENN_TON_BUMM  "/system/rennen_bumm.wav"
#define RENN_TON_PLING "/system/rennen_pling.wav"
#define RENN_TON_POLIZEI "/system/rennen_polizei.wav"
#define RENN_TON_HUPE  "/system/rennen_hupe.wav"
#define RENN_TON_SPRUNG "/system/rennen_sprung.wav"
#define ANIM_SCHLOSS_MS  1800    // Buegel faellt zu und rastet
#define ANIM_ROEHRE_MS    900    // Bild klappt zusammen

enum AnimModus : uint8_t { ANIM_KEINE, ANIM_EIN, ANIM_AUS_ };
static AnimModus animModus = ANIM_KEINE;
static uint32_t  animSeit  = 0;
static int       animZahl  = -1;         // zuletzt gezeichnete Ziffer
static int       animY     = -1000;      // zuletzt gezeichnete Raketenspitze
static int       animHub   = -1;         // zuletzt gezeichnete Buegelstellung
static uint8_t   animPhase = 0;          // 0 Countdown, 1 Rakete/Schloss, 2 Roehre

// Senden, ohne dass ein stockender Empfaenger loop() aufhaelt. WiFiClient::write
// wartet bis zu 10 s auf einen Empfaenger, der nichts mehr abnimmt (Abruf
// abgebrochen, Handy aus dem WLAN) - laenger, als der Task-Waechter (5 s)
// zulaesst. Die Box startete dann neu (21.12.2026, Logbuch: HAENGER bei "netz").
// Hier: in kleinen Schritten warten, den Waechter fuettern und die Verbindung
// aufgeben, wenn WEB_STOCKT_MS lang kein Byte abgenommen wird.
#define WEB_STOCKT_MS 3000
static size_t sendeSicher(WiFiClient &c, const uint8_t *p, size_t n) {
  size_t raus = 0;
  uint32_t t0 = millis();
  while (raus < n) {
    int fd = c.fd();
    if (fd < 0) break;                               // schon aufgegeben oder geschlossen
    fd_set bereit;
    FD_ZERO(&bereit);
    FD_SET(fd, &bereit);
    struct timeval warten = { 0, 100000 };           // 100 ms
    int r = select(fd + 1, NULL, &bereit, NULL, &warten);
    feedLoopWDT();
    if (r > 0) {
      int s = send(fd, p + raus, n - raus, MSG_DONTWAIT);
      if (s > 0) { raus += s; t0 = millis(); continue; }
      if (s < 0 && errno != EAGAIN) { c.stop(); break; }          // Gegenseite hat geschlossen
    } else if (r < 0) { c.stop(); break; }
    if (millis() - t0 > WEB_STOCKT_MS) {
      logbuch.printf("Web: %s nimmt nichts mehr ab, Antwort aufgegeben\n", c.remoteIP().toString().c_str());
      c.stop();
      break;
    }
  }
  // Kein alter Fehlercode darf liegen bleiben: WiFiClient::connected() liest errno
  // auch dann, wenn sein recv() keinen gesetzt hat, und wiese nach einem harten
  // Abbruch (ECONNRESET) die naechste Anfrage ab.
  errno = 0;
  return raus;
}

// Webserver, dessen Antworten alle ueber sendeSicher gehen (Seite, Status,
// Logbuch, Bildschirmfoto); handleDatei ruft es fuer Dateien selbst auf.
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
static void     bgWechselBild(int x, int y, uint8_t spiel);
static bool     tafelSpiel() { return anzeige == ANZ_RENNEN || anzeige == ANZ_BURG || anzeige == ANZ_STEINE; }   // Weiss auf der Tafel wechselt reihum
static bool     imSpiel() { return anzeige == ANZ_SPIEL || tafelSpiel(); }
static bool     spielWieder(bool start);
static void     spielPause();
static void     spielKarteWeg();
static void     inStandby();
static void     musikMerken();
static void     zeigeWetter();
static void     zeigeLava();
static void     lavaEnde();
static void     lavaWeb(int an, int stufe, int farbe);
static void     zeigeFeuer();
static void     feuerEnde();
static void     feuerWeb(int an, int stufe, int farbe, int ton);
static bool     stimmung() { return anzeige == ANZ_LAVA || anzeige == ANZ_FEUER; }   // bleibt, bis sie jemand beendet
static void     stimmungKarte();
static bool     feuerTon = true;          // Knistern zum Lagerfeuer (feuer.h), gemerkt im NVS
static void     lampeSetzen(bool an);
static void     lampeMerken();
static uint32_t lampeBis = 0;        // Lampe geht von selbst aus (millis), 0 = bleibt an
static bool     schlafModus = false;      // Einschlafmodus (Gruen + Rot 3 s)

// Kurzer Blitz am Ring: gruen = erkannt, rot = geht gerade nicht
static void blitz(uint32_t rgb) { lichtBlitzRgb = rgb; lichtBlitzSeit = millis(); }
#define BLITZ_OK     0x00FF40
#define BLITZ_FEHLER 0xFF0000

// Steuerkarten: Karten mit eigener Aufgabe statt Musik (NVS "karten").
// Steht eine Karte weder hier noch bei den Figuren, ist sie neu: dann kommt nur eine
// Meldung ins Bild (zeigeNeu), es spielt nichts. "musik" wird deshalb auch vermerkt.
enum KartenArt : uint8_t { KARTE_MUSIK = 0, KARTE_SPIEL = 1, KARTE_WETTER = 2, KARTE_RENNEN = 3, KARTE_BURG = 4, KARTE_STEINE = 5, KARTE_LAVA = 6, KARTE_FEUER = 7, KARTE_ARTEN };
static const char *KARTEN_NAME[KARTE_ARTEN] = { "musik", "spiel", "wetter", "rennen", "burg", "steine", "lava", "feuer" };
#define KARTEN_MAX 12
struct Steuerkarte { char uid[16]; uint8_t art; };
static Steuerkarte karten[KARTEN_MAX];

static uint8_t kartenArt(const char *uid) {
  for (auto &k : karten) if (k.uid[0] && !strcmp(k.uid, uid)) return k.art;
  return KARTE_MUSIK;
}

static void kartenSetzen(const char *uid, int art) {   // KARTE_ARTEN = vergessen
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

// Figuren: eine Musikkarte (gedruckte Figur mit Aufkleber) gehoert zu einer
// Reihe von Alben, etwa allen eines Kuenstlers (NVS "figuren", Weboberflaeche
// Abschnitt Karten). Aufgelegt spielt sie das zuletzt gehoerte Album der Reihe
// weiter; solange sie liegt, blaettert das Wischen nur durch ihre Alben.
// Eine Musikkarte ohne Eintrag spielt wie bisher das gewaehlte Album.
#define FIGUR_MAX 12
struct Figur { char uid[16]; uint32_t alben; };   // Bit n-1 = Ordner A000n (n bis 32)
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

// Weiterspielen: je Album Folge und Stelle (Byte in der Datei). Die
// juengsten Alben stehen vorn, das erste ist das zuletzt gehoerte.
#define STELLEN_VER 2                      // 2: ALBUM_MAX 16
struct Stelle  { char album[8]; uint8_t titel; uint8_t frei; uint16_t sek; uint32_t pos; };
struct Stellen { uint8_t ver; Stelle s[ALBUM_MAX]; };
static Stellen  stellen;
static bool     stellenDirty       = false;
static uint32_t stellenGespeichert = 0;
static int8_t   weiterTitel = -1;         // dieser Titel startet nicht von vorn ...
static uint32_t weiterPos   = 0;          // ... sondern ab diesem Byte
static uint16_t weiterSek   = 0;
static void     audioStop();

// ------------------------------------------------------------- Anzeige
// Text mittig um cx, y ist die Grundlinie.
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

// Liegt (x, y) mindestens rand Punkte innerhalb des sichtbaren Glases? Das
// Glas ist ein Rechteck mit Ecken vom Radius GLAS_R; ein Punkt in der Ecke
// zaehlt, wenn er nah genug am Eckmittelpunkt liegt (gleiche Mitte, Radius
// GLAS_R - rand), sonst nur sein Abstand zum Rand.
static bool imGlas(int x, int y, int rand) {
  const int r = GLAS_R - rand;
  int dx = x - constrain(x, GLAS_R, LCD_B - 1 - GLAS_R);
  int dy = y - constrain(y, GLAS_R, LCD_H - 1 - GLAS_R);
  return dx * dx + dy * dy <= r * r;
}

// nur die oberen Ecken gerundet, unten geht die Kachel bis ans Glas
static bool imRundOben(int px, int py, int x, int y, int w, int r) {
  int ex = px < x + r ? x + r - px : px > x + w - 1 - r ? px - (x + w - 1 - r) : 0;
  int ey = py < y + r ? y + r - py : 0;
  return ex * ex + ey * ey <= r * r;
}

// Kachel randlos: oben gerundet, unten und aussen bis an das Glas, in der
// Glasecke genau dessen Rundung.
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
  // Waehrend einer Sperre (Tageslimit, Ruhezeit) ist das Dreieck grau:
  // die Taste tut gerade nichts, das soll man sehen.
  uint16_t f = sperreAktiv ? C_MUTED : C_ICON_PLAY;
  kachelLeer(KACHEL[K_PLAY].x, KACHEL[K_PLAY].w);
  if (zustand == LAEUFT) {                // laeuft: Pausenzeichen anbieten
    tft.fillRoundRect(cx - 12, cy - 15, 9, 31, 2, f);
    tft.fillRoundRect(cx + 4, cy - 15, 9, 31, 2, f);
  } else {                                // bereit oder pausiert: Dreieck
    tft.fillTriangle(cx - 10, cy - 16, cx - 10, cy + 16, cx + 16, cy, f);
  }
}

// Albumbild: /A0001/cover.bmp, 24 Bit unkomprimiert, 32 bis 480 Punkte je
// Seite. Passend ist 240 x 200 (tools/bilder/szenen.py). Andere Formate
// werden fuellend skaliert und mittig beschnitten. Gelesen wird einmal je
// Album, das Bild bleibt im PSRAM - Pause und Titelwechsel lesen die Karte
// nicht mehr.
static uint16_t *coverBuf = nullptr;

// Musikalben (player.txt im Ordner, player.h): Frequenzbalken statt Film. coverBuf haelt
// dann das leere Grundbild aus dem Flash, lebenBuf das Bild mit Balken.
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
  if (a) logbuch.printf("Musikplayer: %s\n", a == PLAYER_CLUB ? "club" : "kinder");
}
static int       coverVon = -1;           // Album im Puffer, -1 = keins
static bool      coverDa  = false;        // ... und ob es ein Bild hat

// Ausserhalb der abgerundeten unteren Ecken des Albumbilds (oben rundet das Glas)
static bool coverEcke(int x, int y) {
  const int r = COVER_R, u = COVER_W - 1, v = COVER_H - 1;
  int ex = x < r ? r - x : x > u - r ? x - (u - r) : 0;
  int ey = y > v - r ? y - (v - r) : 0;
  return ex && ey && ex * ex + ey * ey > r * r;
}

// Bilder je Folge, die der Handlung folgen: /A0004/bilder.txt mit Zeilen
// "Folge Bild abSekunde" (Folge 1 = erster Titel im Ordner, # = Kommentar),
// dazu b<Folge>_<Bild>.bmp und .bin (wie cover.bmp und film.bin). Waehrend
// eine Folge laeuft oder pausiert, gilt das letzte Bild, dessen Zeit erreicht
// ist; sonst (bereit, keine Eintraege, Datei fehlt) das Albumbild.
//
// Davor das Original: /A0004/original.bmp ist das Cover aus der MP3
// (tools/bilder/album.py). Es steht die ersten ORIGINAL_SEK Sekunden jeder
// Folge und nach dem Albumwechsel, damit das Kind sein Hoerspiel erkennt;
// danach kommen die eigenen Bilder. Ohne Film und ohne anim.txt.
// In Musikalben (player.txt) kann ein Lied sein eigenes Cover haben: b<Lied>_0.bmp statt original.bmp.
#define BILDER_MAX   64
#define BILD_ORIGINAL -2                       // Wert fuer bildGewuenscht()
#define ORIGINAL_SEK 8
struct BildZeit { uint8_t folge, bild; uint16_t ab; };
static BildZeit bilderZeit[BILDER_MAX];
static int      bilderN = 0, bilderVon = -1;   // Album, dessen bilder.txt gelesen ist
static int      coverBild = -1;                // Bild im Puffer: -1 Albumbild, sonst Folge*16+Bild
static uint16_t posSek = 0;                    // Abspielstelle aus audioZeit() ...
static int8_t   posTitel = -1;                 // ... und zu welchem Titel sie gehoert
static uint8_t  posAlbum = 0;
static bool     originalDa = false;            // original.bmp im Album (mit bilder.txt gelesen)
static uint32_t eigenCover = 0;                // Bit je Lied: b<Lied>_0.bmp liegt im Album
static uint32_t albumSeit  = 0;                // millis() des letzten Albumwechsels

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
  logbuch.printf("bilder.txt: %d Bilder\n", bilderN);
}

static int bildGewuenscht() {
  if (!trackCount) return -1;
  bilderLesen();
  const bool eigen = eigenCover >> cur & 1;
  const int  original = eigen ? (cur + 1) * 16 : BILD_ORIGINAL;
  if (zustand == BEREIT)
    return (originalDa || eigen) && millis() - albumSeit < ORIGINAL_SEK * 1000UL ? original : -1;
  // Abspielstelle; bis audioZeit() sie fuer diesen Titel meldet, die Stelle zum Weiterspielen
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
  if (w == BILD_ORIGINAL) snprintf(p, n, "/%s/original.%s", albumDir[albumCur], film ? "bin" : "bmp");   // .bin gibt es nicht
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
    logbuch.printf("cover.bmp: Format passt nicht (%ldx%ld, %u Bit)\n",
                  (long)bw, (long)bh, bpp);
    f.close(); return false;
  }

  uint32_t zl = (bw * 3 + 3) & ~3;        // BMP-Zeilen sind auf 4 Byte aufgefuellt
  if (!coverBuf) coverBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
  uint8_t *roh = (uint8_t *)ps_malloc(zl * bh);
  f.seek(off);
  bool ok = coverBuf && roh && f.read(roh, zl * bh) == zl * bh;
  f.close();

  // fuellend skalieren: der kleinere Massstab bestimmt, Ueberstand mittig weg
  const float s  = max((float)COVER_W / bw, (float)COVER_H / bh);
  const float ox = (bw - COVER_W / s) / 2, oy = (bh - COVER_H / s) / 2;
  for (int y = 0; ok && y < COVER_H; y++) {
    // BMP speichert die Zeilen von unten nach oben
    int32_t qy = constrain((int32_t)((oy + (y + 0.5f) / s - 0.5f) * 256), 0, (bh - 1) * 256);
    int     y0 = qy >> 8, fy = qy & 255, y1 = min(y0 + 1, (int)bh - 1);
    const uint8_t *za = roh + (bh - 1 - y0) * zl, *zb = roh + (bh - 1 - y1) * zl;
    for (int x = 0; x < COVER_W; x++) {
      int32_t qx = constrain((int32_t)((ox + (x + 0.5f) / s - 0.5f) * 256), 0, (bw - 1) * 256);
      int     x0 = (qx >> 8) * 3, fx = qx & 255, x1 = min((int)(qx >> 8) + 1, (int)bw - 1) * 3;
      int c[3];                            // Blau, Gruen, Rot
      for (int k = 0; k < 3; k++)
        c[k] = ((za[x0 + k] * (256 - fx) + za[x1 + k] * fx) * (256 - fy) +
                (zb[x0 + k] * (256 - fx) + zb[x1 + k] * fx) * fy) >> 16;
      coverBuf[y * COVER_W + x] = ((c[2] & 0xF8) << 8) | ((c[1] & 0xFC) << 3) | (c[0] >> 3);
    }
  }
  free(roh);

  for (int y = COVER_H - COVER_R; ok && y < COVER_H; y++)   // untere Ecken abrunden
    for (int x = 0; x < COVER_W; x++)
      if (coverEcke(x, y)) coverBuf[y * COVER_W + x] = 0;
  return ok;
}

// Bewegung im Albumbild (bildleben.h). grundBuf haelt das Bild, wie
// drawCover() es hinterlassen hat: wo es vom Albumbild abweicht, liegt etwas
// darueber (Nummer, Pfeile, Band) - dort bleibt es unbewegt.
static Bildleben bildleben;
static Film      film;                     // film.bin des Albums, sonst bildleben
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
    if (ok) logbuch.printf("film.bin: %d Bilder, %u KB\n", film.anzahl(), (unsigned)(film.groesse() / 1024));
    else    logbuch.println("film.bin: passt nicht");
  } else {
    film.leeren();
  }
  if (w != -1) { bildleben.laden(nullptr); return; }  // anim.txt gehoert zum Albumbild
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
  logbuch.printf("anim.txt: %d Effekte\n", bildleben.anzahl());
}

// Ambilight (licht.h zeigt es): Grundfarbe je Ring-LED vom passenden Bildrand
// (vorne = Unterkante, Seiten = Seiten, hinten = oben), darueber die Stellen,
// die sich im Film bewegen, in ihrer Farbe im gerade gezeigten Filmbild, an
// der Seite des Rings, wo sie im Bild liegen. So blinkt der Ring mit, wenn im
// Bild eine Lampe blinkt. AMBI_LINKS: Ring-LEDs hinter vorne zaehlen nach links
// (vom Betrachter aus); stimmt die Seite nicht, -1.
#define AMBI_LINKS 1
#define AMBI_SP    12                          // Spalten im Bild
static uint32_t *ambiMaske = nullptr;          // 1 Bit je Punkt: aendert sich im Film
static int32_t   ambiS0[AMBI_SP][3], ambiN[AMBI_SP];   // bewegte Punkte im Albumbild
static uint8_t   ambiBasis[RING_N][3];

static inline void ambiRgb(uint16_t v, int *f) { f[0] = (v >> 11) << 3; f[1] = ((v >> 5) & 63) << 2; f[2] = (v & 31) << 3; }

static void ambiMischen(const int32_t s[AMBI_SP][3]) {
  int   farbe[AMBI_SP][3];
  float pos[AMBI_SP];
  int   best = -1, bestWert = -1;
  for (int c = 0; c < AMBI_SP; c++) {
    pos[c] = -AMBI_LINKS * ((c + 0.5f) / AMBI_SP * 2 - 1) * (RING_N / 4.0f);   // Bildrand = Seite
    if (!ambiN[c]) continue;
    int hi = 0, lo = 255;
    for (int k = 0; k < 3; k++) {
      farbe[c][k] = constrain(s[c][k] / ambiN[c], 0, 255);
      hi = max(hi, farbe[c][k]); lo = min(lo, farbe[c][k]);
    }
    int wert = (hi - lo) * 2 + hi;               // kraeftig und hell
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

// Nach dem Laden eines Bildes: Grundfarben und die Stellen, die sich bewegen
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
    for (int k = 0; k < 3; k++) {                // etwas satter, gedaempft als Grund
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
      for (int k = 0; k < film.anzahl(); k++) {  // jedes Filmbild gegen das Albumbild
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

// Je Filmbild: bewegte Stellen in ihrer jetzigen Farbe (lebenBuf ist eben gezeichnet)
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

// Grundbild des Musikplayers statt cover.bmp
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
    else if (w != -1) {                    // Bild fehlt: Albumbild
      if (player.art) { coverBild = -1; coverDa = playerGrund(); }
      else { coverDa = leseCover(-1); lebenLaden(-1); }
    }
    if (coverDa) ambiBild();
    if (w >= 0) logbuch.printf("Bild %d_%d geladen in %lu ms\n", w >> 4, w & 15, (unsigned long)(millis() - t0));
  }
  return coverDa;
}

// Ein Film (film.bin) geht vor, sonst die Effekte aus anim.txt. Jedes Mal
// wird das Feld des neuen Bildes und das des vorigen neu gesetzt: was eben
// noch bewegt war, kommt so zurueck aufs Albumbild.
// Bildbereich aus lebenBuf zeigen; wo grundBuf vom Albumbild abweicht
// (Nummer, Pfeile, Mond), bleibt grundBuf stehen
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

// Musikplayer: Balken weiterzeichnen, der Ring zeigt dieselben Farben (tief an einer
// Seite, hoch an der anderen, so hell wie das Band laut ist)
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

static int filmAuf = -1;   // welches Filmbild auf dem Schirm steht, -1 = das Albumbild (drawCover)

static void lebenUpdate() {
  static uint32_t takt = 0;
  static int vx0 = 0, vy0 = 0, vx1 = -1, vy1 = -1;   // Feld des letzten Bildes
  if (playerDran()) {
    if (grundOk && anzeige == ANZ_PLAYER && zustand == LAEUFT) playerUpdate();
    vx1 = -1;
    return;
  }
  if (!grundOk || anzeige != ANZ_PLAYER || zustand != LAEUFT || coverVon != albumCur ||
      (!film.anzahl() && !bildleben.anzahl())) { vx1 = -1; return; }
  uint32_t t = millis();
  if (film.anzahl()) {
    // Jeder Flicken fuer sich: was im alten Bild bewegt war, zurueck auf das
    // Albumbild, das neue darueber. Der Schirm schiebt getrennte Rechtecke.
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
  if (vx1 >= 0) {                          // was eben noch bewegt war, mit zurueckholen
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

// Doppelpfeile links und rechts im Bild: dort tippen spult. Der Grund
// darunter wird abgedunkelt, damit sie auf jedem Albumbild zu sehen sind.
// Nach dem Tippen leuchtet der Pfeil kurz orange.
#define SPUL_PFEIL_DX  28      // Pfeilmitte vom Bildrand
#define SPUL_HELL_MS   300
static int8_t   spulHell = 0;          // -1 links, 1 rechts, 0 keiner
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
  const bool dunkel = zustand == PAUSE;    // nur echte Pause dunkelt das Bild
  bool balken = false;
  if (ladeCover()) {
    uint16_t zeile[COVER_W];
    balken = playerDran();                 // Musikplayer: die Balken bleiben stehen, auch in der Pause
    for (int y = 0; y < COVER_H; y++) {
      const uint16_t *q = (balken ? lebenBuf : coverBuf) + y * COVER_W;
      for (int x = 0; x < COVER_W; x++) zeile[x] = dunkel ? (q[x] >> 1) & 0x7BEF : q[x];
      tft.zeile(COVER_X, COVER_Y + y, zeile, COVER_W);
    }
  } else {
    // Kein Bild vorhanden oder unlesbar: Farbflaeche mit grosser Ziffer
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

  // Nummernkreis oben links - auch ueber dem Albumbild, damit die Nummern
  // immer sichtbar bleiben: oben das Album (A0004 = 4), darunter die Folge
  if (trackCount) {
    char a[4], n[4];
    int an = albumNummer(albumCur);
    snprintf(a, sizeof(a), "%d", an ? an : albumCur + 1);
    snprintf(n, sizeof(n), "%d", cur + 1);
    tft.fillCircle(BADGE_X, BADGE_Y, BADGE_R, C_BADGE);
    if (schlafModus) {                     // Einschlafmodus: Mond oben rechts
      const int mx = LCD_B - BADGE_X, my = BADGE_Y;
      tft.fillCircle(mx, my, 20, 0x18E3);
      tft.fillCircle(mx, my, 12, ST77XX_YELLOW);
      tft.fillCircle(mx + 6, my - 5, 11, 0x18E3);
    }
    textMitte(a, BADGE_X, BADGE_Y - 3, &FreeSansBold12pt7b, C_BADGE_TXT);
    tft.fillRect(BADGE_X - 12, BADGE_Y - 1, 24, 2, C_BADGE_TXT);
    textMitte(n, BADGE_X, BADGE_Y + 20, &FreeSansBold12pt7b, C_BADGE_TXT);
  }

  // Spulen geht, sobald ein Titel geladen ist (laeuft oder Pause)
  // Vor laufenden Balken stoeren die Pfeile: dort nur kurz nach dem Tippen
  if (trackCount && zustand != BEREIT && (!balken || dunkel || spulHell)) { spulPfeil(-1); spulPfeil(1); }

  if (dunkel) {
    tft.fillRoundRect(MITTE_X - 30, COVER_Y + COVER_H / 2 - 29, 20, 58, 4, ST77XX_WHITE);
    tft.fillRoundRect(MITTE_X + 10, COVER_Y + COVER_H / 2 - 29, 20, 58, 4, ST77XX_WHITE);
  }

  // Warum nichts geht, steht als Band unten im Bild
  const char *band = !trackCount                ? "SD-Karte fehlt"
                     : sperreAktiv == SPERRE_TAG  ? "Morgen wieder"
                     : sperreAktiv == SPERRE_RUHE ? "Ruhezeit"
                                                  : nullptr;
  if (band) {
    tft.fillRoundRect(COVER_X + 30, COVER_Y + COVER_H - 42, COVER_W - 60, 32, 10, ST77XX_BLACK);
    textMitte(band, MITTE_X, COVER_Y + COVER_H - 20, &FreeSansBold9pt7b,
              trackCount ? C_VOL_FG : ST77XX_RED);
  }

  // Stand ohne Bewegung fuer lebenUpdate() merken
  grundOk = false;
  filmAuf = -1;
  if (coverDa && coverVon == albumCur) {
    if (!grundBuf) grundBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
    if (!lebenBuf) lebenBuf = (uint16_t *)ps_malloc(COVER_W * COVER_H * 2);
    if (grundBuf && lebenBuf) {
      const uint16_t *lw = tft.getBuffer();
      for (int y = 0; y < COVER_H; y++)
        memcpy(grundBuf + y * COVER_W, lw + (COVER_Y + y) * LCD_B + COVER_X, COVER_W * 2);
      if (balken)                          // Balken sind nichts, was darueber liegt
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

// weiss mit dunklem Rand, damit es auf hellem und dunklem Balken lesbar ist;
// m ist die Mitte in der Hoehe: die Grundlinie folgt aus den echten Massen der Ziffern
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

// Balken ueber die ganze Breite, darauf mittig die Restzeit, oder kurz
// Lautsprecher und Stufe (dann ist der Balken orange und zeigt die Stufe).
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
  const int m = BAR_Y + BAR_H / 2;         // Mitte des Balkens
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

// Zeit geaendert: Balken samt Zeit neu. force: auch ohne Aenderung - noetig
// nach einem Bildschirmwechsel, weil der Vergleichspuffer sonst luegt.
static void drawTime(bool force = false) {
  static char letzte[8] = "";
  char s[8];
  zeitText(s, sizeof(s));
  if (!force && strcmp(s, letzte) == 0) return;
  strncpy(letzte, s, sizeof(letzte) - 1);
  drawBar();
}

// Die Zeile "Folge x von y" gibt es mit dem breiten Bild nicht mehr: die
// Nummer steht im Kreis oben links, darunter ist kein Platz.
static void drawFoot() {}

static void drawAll() {
  drawCover();
  drawBar();
  drawTime(true);
  drawFoot();
  drawPlayIcon();
}

// ------------------------------------------------- Hintergrundbeleuchtung
// PWM, damit das Ein- und Ausblenden weich kommt. Wichtig ist die
// Reihenfolge: erst dunkel machen, dann das Panel schlafen legen - und beim
// Wecken erst zeichnen, dann aufblenden. Sonst blitzt kurz der alte
// Bildinhalt auf.
static uint8_t blkWert = 0;

static void blkSetzen(uint8_t wert) {
  blkWert = wert;
  ledcWrite(BLK_KANAL, wert);
}

static void blkBlende(uint8_t ziel) {
  tft.zeigen();                            // das Bild muss stehen, bevor es hell wird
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

// Das Panel braucht nach dem Wecken 120 ms Ruhe.
static void panelWecken() {
  tft.enableSleep(false);
  delay(120);
}

// ruhe: der Ruhemodus dunkelt ab. Der Einschlafmodus bleibt dann bestehen -
// die Folge laeuft im Dunkeln zu Ende und die Box haelt danach an.
static void displayAus(bool ruhe = false) {
  animStop();
  if (!ruhe) schlafModus = false;          // auch wenn das Bild schon dunkel ist
  if (anzeige == ANZ_AUS) return;
  blkBlende(0);                            // erst dunkel ...
  tft.fillScreen(ST77XX_BLACK);
  tft.zeigen();
  tft.enableSleep(true);                   // ... dann das Panel schlafen legen
  anzeige = ANZ_AUS;
  nfcEin  = false;
  ruheDunkel = ruhe;
}

// Einschlafmodus: Bild und Ring gedimmt, Mond im Bild. Am Ende der Folge
// haelt die Box an und wird dunkel (audioSync), beim naechsten Mal geht es
// mit der folgenden Folge weiter.
#define BLK_SCHLAF 40
static void schlafSetzen(bool an) {
  if (an == schlafModus) return;
  schlafModus = an;
  blitz(0xFF6A00);
  logbuch.printf("Einschlafmodus %s\n", an ? "an" : "aus");
  if (anzeige == ANZ_PLAYER) { drawCover(); blkBlende(an ? BLK_SCHLAF : BLK_HELL); }
}

// Player-Bildschirm zeigen - auch aus der Langweil-Anzeige heraus. Jede
// Bedienung (Taste, Touch, Karte, Web) laeuft hierueber und setzt die Uhr
// fuer die Langweil-Anzeige zurueck.
static void zeigePlayer() {
  // Ruhemodus: Folgenwechsel und Webseite wecken das dunkle Bild nicht
  if (ruheModus && stillTiefe && anzeige == ANZ_AUS) return;
  if ((lampeAn || stimmung() || anzeige == ANZ_NEU) && stillTiefe) return;   // Liedwechsel und Webseite lassen die Lampe an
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
  if (wecken) blkBlende(schlafModus ? BLK_SCHLAF : BLK_HELL);   // erst das Bild, dann das Licht
}

// Sperrknopf der Webseite: Gruen und Rot aendern die Lautstaerke nicht mehr,
// sie zeigen nur, wo sie steht. Von der Webseite aus geht es weiter. Nicht
// gespeichert: Neustart oder aus/an an der Rakete hebt die Sperre auf.
static bool volGesperrt = false;

// Lautstaerke setzen, begrenzt durch den Deckel aus den Regeln. Der Ring
// zeigt die Stufe mit. Liefert true, wenn sich etwas geaendert hat.
static bool volSetzen(int neu) {
  if (neu < 0) neu = 0;
  if (neu > cfg.volMax) neu = cfg.volMax;
  bool anders = neu != vol;
  vol = neu;
  volShown = millis();                     // auch am Anschlag zeigen, wo man steht
  lichtVol = vol;
  lichtVolBis = volShown + 1400;
  if (anzeige == ANZ_PLAYER) { drawBar(); drawTime(true); }
  return anders;
}

// Wiedergabe starten/anhalten. Liefert false, wenn eine Sperre den Start
// verhindert - der Aufrufer (Taste oder Web) entscheidet, wie er das sagt.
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

// ---------------------------------------------------------- SD und NFC

// Titel eines Verzeichnisses einlesen, alphabetisch sortiert. Die Namen
// beginnen mit der Folgennummer (01, 02, ...), also ergibt die Sortierung
// die Abspielreihenfolge - unabhaengig davon, in welcher Reihenfolge die
// Eintraege physisch im FAT-Verzeichnis liegen.
static void ladeTitel(const char *pfad) {
  wegmarke("album: titel lesen");
  trackCount = 0;
  File dir = SD.open(pfad);
  while (dir && trackCount < TRACK_MAX) {
    File e = dir.openNextFile();
    if (!e) break;
    const char *n = e.name();
    const char *p = strrchr(n, '.');
    if (!e.isDirectory() && p && strcasecmp(p, ".mp3") == 0) {
      // Einsortieren statt anhaengen
      uint8_t i = trackCount;
      while (i > 0 && strcasecmp(n, trackName[i - 1]) < 0) {
        strcpy(trackName[i], trackName[i - 1]);
        trackLen[i] = trackLen[i - 1];
        i--;
      }
      strncpy(trackName[i], n, sizeof(trackName[0]) - 1);
      trackName[i][sizeof(trackName[0]) - 1] = 0;
      // Vorab-Schaetzung aus der Dateigroesse (128 kbit/s = 16 KB je s);
      // die echte Laenge liefert der Dekoder, sobald der Titel laeuft.
      uint16_t len = e.size() / 16000;
      trackLen[i] = len < 10 ? 10 : len;
      trackCount++;
    }
    e.close();
  }
  int mehr = 0;                            // Folgen ueber TRACK_MAX: fehlen auf der Box
  while (dir && trackCount == TRACK_MAX) {
    File e = dir.openNextFile();
    if (!e) break;
    const char *p = strrchr(e.name(), '.');
    if (!e.isDirectory() && p && strcasecmp(p, ".mp3") == 0) mehr++;
    e.close();
  }
  if (mehr) logbuch.printf("ACHTUNG: %s hat %d Folgen zu viel, die Box liest nur %d (TRACK_MAX)\n", pfad, mehr, TRACK_MAX);
  if (dir) dir.close();
  wegmarke("album: liste");
  for (uint8_t i = 0; i < trackCount; i++)
    logbuch.printf("  %d: %s  ca. %d s\n", i + 1, trackName[i], trackLen[i]);
}

// Album wechseln: Ordnerinhalt laden und Anzeige auf Anfang stellen
static void ladeAlbum(uint8_t idx) {
  if (idx >= albumCount) return;
  albumCur = idx;
  albumSeit = millis();                    // Original zeigen (bildGewuenscht)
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

// Albumordner suchen: A gefolgt von vier Ziffern (A0001, A0002, ...),
// sortiert eingefuegt, damit A0001 immer das erste Album ist.
static void albenSuchen() {
  albumCount = 0;
  File root = SD.open("/");
  int mehr = 0;                            // Alben ueber ALBUM_MAX: fehlen auf der Box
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
  logbuch.printf("SD: %d Alben gefunden\n", albumCount);
  if (mehr) logbuch.printf("ACHTUNG: %d Alben zu viel auf der Karte, die Box liest nur %d (ALBUM_MAX)\n", mehr, ALBUM_MAX);
}

static void sdBegin() {
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  // Erst schnell versuchen - der Takt entscheidet ueber die Wartezeit im
  // Laufwerkmodus. Klappt es nicht, langsam nachfassen.
  if (!SD.begin(PIN_SD_CS, SPI, 20000000)) {
    logbuch.println("SD: 20 MHz fehlgeschlagen, versuche 4 MHz");
    if (!SD.begin(PIN_SD_CS, SPI, 4000000)) {
      logbuch.println("SD: keine Karte");
      return;
    }
  }
  sdOk = true;
  logbuch.printf("SD: %u MB, frei %u MB\n", (unsigned)(SD.totalBytes() >> 20),
                 (unsigned)((SD.totalBytes() - SD.usedBytes()) >> 20));

  albenSuchen();
  if (albumCount) {
    ladeAlbum(0);                          // erstes Album ist der Start
  } else {
    logbuch.println("SD: keine Albumordner, lese Wurzelverzeichnis");
    ladeTitel("/");                        // alte flache Karten weiter lesbar
  }
  logbuch.printf("SD: %d Titel geladen\n", trackCount);
}

// Eine Zeile ins Kartenprotokoll. Ohne gestellte Uhr steht dort die
// Betriebszeit in Sekunden - besser als ein leerer Zeitstempel.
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
  logbuch.printf("NFC-Log %s %s\n", e.zeit, e.txt);
}

// Der Leser hat einen eigenen Task auf Kern 0: eine Abfrage dauert bis zu
// 90 ms, so lange soll weder Bild noch Touch stehen. Der Task meldet nur
// Ereignisse, entschieden wird in nfcUpdate() in loop().
//
// Die Karte ist der Ein- und Ausschalter: auflegen weckt die Box und startet,
// wegnehmen und spaeter erneut auflegen schaltet wieder aus. Gezaehlt wird
// nur die Flanke - eine liegen gebliebene Karte tut nichts, sonst wuerde die
// Box im Abfragetakt umschalten.
#define NFC_TAKT_MS   100      // Pause zwischen zwei Abfragen
#define NFC_WEG_ZAHL  3        // so viele Leerlaeufe hintereinander = Karte weg
#define NFC_NEU_ZAHL  120      // so viele Leerlaeufe = Leser neu aufsetzen

enum NfcArt : uint8_t { NFC_LESER, NFC_STUMM, NFC_KARTE, NFC_WEG };
struct NfcPost { NfcArt art; char uid[16]; bool web; };
static QueueHandle_t nfcQ = nullptr;
static volatile bool nfcHalt = false;     // Leser in Ruhe lassen (ganz aus)

static void nfcMelde(NfcArt art, const char *uid = "", bool web = false) {
  NfcPost p = { art, "", web };
  strncpy(p.uid, uid, sizeof(p.uid) - 1);
  xQueueSend(nfcQ, &p, 0);
}

// Verbinden oder neu wecken, false = keine Antwort.
static bool nfcAufsetzen() {
  while (Serial1.available()) Serial1.read();
  nfc.wakeup();                            // Weckbytes und SAMConfig
  nfcVersion = nfc.getFirmwareVersion();
  if (!nfcVersion) { delay(100); nfcVersion = nfc.getFirmwareVersion(); }
  if (!nfcVersion) return false;
  nfcSamOk = nfc.SAMConfig();
  // Ohne Begrenzung sucht der PN532 endlos weiter und antwortet erst, wenn
  // eine Karte kommt. Laeuft unsere Wartezeit vorher ab, holt die verspaetete
  // Antwort den naechsten Befehl aus dem Tritt und es wird nie wieder etwas
  // gelesen. Zwei Versuche je Abfrage: der Leser antwortet immer, auch leer.
  nfc.setPassiveActivationRetries(0x02);
  return true;
}

// Eine Karte, die einmal erkannt wurde, bleibt stumm, solange sie im Feld
// liegt: sie ist "halt" und antwortet nur noch auf WUPA, nicht auf das REQA
// der Suche. Erst wenn ihr das Feld die Versorgung nimmt, faengt sie von
// vorn an. Also vor jeder Suche das Feld kurz abschalten - die Suche selbst
// schaltet es wieder ein. Davor und danach alte Bytes wegraeumen: was von
// einer verspaeteten Antwort liegen bleibt, passt sonst zu nichts mehr.
static void nfcFeldAus() {
  uint8_t cmd[] = { 0x32, 0x01, 0x00 };  // RFConfiguration, RF-Feld aus
  while (Serial1.available()) Serial1.read();
  nfc.sendCommandCheckAck(cmd, sizeof(cmd));
  delay(12);
  while (Serial1.available()) Serial1.read();
}

static void nfcTask(void *) {
  Serial1.begin(115200, SERIAL_8N1, PIN_NFC_RX, PIN_NFC_TX);
  delay(50);
  nfc.begin();
  // Die Bibliothek liest jede Antwort mit readBytes: fehlen Bytes, wartet
  // sie die volle Stream-Wartezeit von einer Sekunde ab. Genau das kostete
  // jede Leerabfrage 1030 ms. 60 ms reichen bei 115200 Baud dreifach.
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
      // Ein einzelner Fehlversuch heisst noch nichts - der PN532 verliert eine
      // liegende Karte gelegentlich fuer einen Durchgang. Erst mehrere leere
      // Abfragen hintereinander gelten als "weggenommen".
      leer++;
      if (liegt && leer >= NFC_WEG_ZAHL) { liegt = false; nfcMelde(NFC_WEG); }
      if (leer >= NFC_NEU_ZAHL) {          // lebt die Leitung ueberhaupt noch?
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

// Neue Karte auf dem Leser. Steuerkarten oeffnen ihr Spiel oder das Wetter
// (Spiel offen: es bleibt, Abnehmen beendet es). Jede andere Karte ist eine
// Musikkarte: spielt sofort weiter, auch aus dem Dunkeln oder von der Uhr
// (der Raketenstart gehoert seit 21.12.2026 zum Einschalten). Abnehmen pausiert (nfcUpdate). Bei Sperre bleibt
// es beim Bild, das Band darin nennt den Grund.
// Karte ohne Aufgabe: Nummer zeigen und sagen, wo man sie einrichtet. Bekommt sie dort
// ihre Aufgabe, solange sie liegt, legt sie sofort los (handleCmd)
static void zeigeNeu() {
  animStop();
  const bool wecken = anzeige == ANZ_AUS;
  if (wecken) panelWecken();
  tft.lupeAus();
  anzeige = ANZ_NEU;
  aktivSeit = millis();
  const uint16_t gelb = 0xFE06, grau = 0x9515;
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRoundRect(84, 34, 72, 72, 16, 0x1927);   // Aufkleber mit Funkwellen
  tft.drawRoundRect(84, 34, 72, 72, 16, gelb);
  for (int r = 10; r <= 26; r += 8)
    for (int a = -48; a <= 48; a += 1) {
      const float w = a * PI / 180;
      tft.fillRect(106 + (int)(r * cosf(w)), 69 + (int)(r * sinf(w)), 3, 3, gelb);
    }
  tft.fillCircle(105, 70, 5, gelb);
  textMitte("Neuer NFC", MITTE_X, 146, &FreeSansBold18pt7b, ST77XX_WHITE);
  textMitte(nfcUidTxt, MITTE_X, 176, &FreeSansBold9pt7b, gelb);
  textMitte("Aufgabe auf der", MITTE_X, 212, &FreeSansBold9pt7b, grau);
  textMitte("Webseite einrichten", MITTE_X, 234, &FreeSansBold9pt7b, grau);
  if (wecken) blkBlende(BLK_HELL);
}

static void nfcKarte() {
  char zeile[20];
  uint8_t art = kartenArt(nfcUidTxt);
  if (debugAn) {                           // im Debugbild nur mitschreiben
    nfcEin = !nfcEin;
    snprintf(zeile, sizeof(zeile), "%s %s", nfcUidTxt, nfcEin ? "an" : "aus");
    nfcLogAdd(zeile);
    return;
  }
  if (anzeige == ANZ_LAVA && art != KARTE_LAVA) anzeige = ANZ_IDLE;   // andere Karte: Lava ist vorbei
  if (anzeige == ANZ_FEUER && art != KARTE_FEUER) anzeige = ANZ_IDLE;
  if (anzeige == ANZ_NEU) anzeige = ANZ_IDLE;
  if (!karteBekannt(nfcUidTxt)) {          // noch keine Aufgabe: nur melden, nichts abspielen
    snprintf(zeile, sizeof(zeile), "%.14s neu", nfcUidTxt);
    nfcLogAdd(zeile);
    if (imSpiel()) blitz(BLITZ_FEHLER); else zeigeNeu();
    return;
  }
  if (art != KARTE_MUSIK) {
    snprintf(zeile, sizeof(zeile), "%.12s %s", nfcUidTxt, KARTEN_NAME[art]);
    nfcLogAdd(zeile);
    if (art == KARTE_SPIEL) { if (anzeige != ANZ_SPIEL) zeigeSpiel(); }
    if (art == KARTE_WETTER) { if (anzeige == ANZ_IDLE) zeigePlayer(); else zeigeWetter(); }
    if (art == KARTE_RENNEN) { if (anzeige != ANZ_RENNEN) zeigeRennen(); }
    if (art == KARTE_BURG) { if (anzeige != ANZ_BURG) zeigeBurg(); }
    if (art == KARTE_STEINE) { if (anzeige != ANZ_STEINE) zeigeSteine(); }
    if (art == KARTE_LAVA) { if (anzeige != ANZ_LAVA) zeigeLava(); }
    if (art == KARTE_FEUER) { if (anzeige != ANZ_FEUER) zeigeFeuer(); }
    return;
  }
  musikMerken();
  nfcEin = true;
  snprintf(zeile, sizeof(zeile), "%s an", nfcUidTxt);
  nfcLogAdd(zeile);
  uint32_t reihe = figurAlben(nfcUidTxt);
  if (reihe && albumCount && !albumInReihe(albumCur, reihe)) {
    int ziel = -1;                         // zuletzt gehoertes Album der Reihe ...
    for (int s = 0; s < ALBUM_MAX && ziel < 0; s++)
      for (int i = 0; i < albumCount; i++)
        if (stellen.s[s].album[0] && !strncmp(stellen.s[s].album, albumDir[i], 7) && albumInReihe(i, reihe)) { ziel = i; break; }
    for (int i = 0; i < albumCount && ziel < 0; i++) if (albumInReihe(i, reihe)) ziel = i;   // ... sonst das erste
    if (ziel >= 0) {
      if (zustand == LAEUFT) statSpeichern(true);
      stelleMerken();
      ladeAlbum(ziel);
      logbuch.printf("Figur %s: Album %s\n", nfcUidTxt, albumDir[ziel]);
    }
  }
  bool darf = trackCount && !sperreAktiv;
  if (!darf) blitz(BLITZ_FEHLER);
  if (darf) zustand = LAEUFT;
  zeigePlayer();                           // weckt auch das dunkle Bild
}

static void nfcUpdate() {
  NfcPost p;
  while (xQueueReceive(nfcQ, &p, 0) == pdTRUE) {
    char z[20];
    Still still(p.web);                    // von der Webseite: weckt im Ruhemodus nicht
    switch (p.art) {
      case NFC_LESER:
        snprintf(z, sizeof(z), "Leser V%d.%d", (int)((nfcVersion >> 16) & 0xFF), (int)((nfcVersion >> 8) & 0xFF));
        nfcLogAdd(z);
        break;
      case NFC_STUMM:
        nfcLogAdd("Leser stumm");
        break;
      case NFC_WEG:
        if (nfcWeb && !p.web) break;       // die echte ist weg, es gilt aber die vom Web
        nfcLiegtAuf = nfcWeb = false;
        nfcLogAdd("Karte weg");
        // Musikkarte abgenommen: Pause, wieder auflegen spielt weiter. Alles andere: Standby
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
        if (!debugAn && ((tafelSpiel() && kartenArt(nfcUidTxt) >= KARTE_RENNEN && kartenArt(nfcUidTxt) <= KARTE_STEINE) ||
                         (anzeige == ANZ_SPIEL  && kartenArt(nfcUidTxt) == KARTE_SPIEL))) spielKarteWeg();
        break;
      case NFC_KARTE:
        // dieselbe liegt schon wirklich auf: dann bleibt sie die echte
        nfcWeb = p.web && !(nfcLiegtAuf && !nfcWeb && !strcmp(nfcUidTxt, p.uid));
        nfcLiegtAuf = true;
        strncpy(nfcUidTxt, p.uid, sizeof(nfcUidTxt) - 1);
        // Waehrend Countdown, Rakete und Schloss zaehlt keine Karte. Bleibt
        // sie liegen, loest sie auch danach nichts aus.
        if (animLaeuft()) break;
        nfcFlanken++;
        if (!p.web) bedientSeit = millis();
        blitz(BLITZ_OK);
        nfcKarte();
        break;
    }
  }
}

// ------------------------------------------------------------------ Ton
// ESP32-audioI2S laeuft in einem eigenen Task auf Kern 0 (neben dem WLAN),
// damit Warteschleifen der Anzeige (Aufblenden, Panel wecken) den Ton nicht
// unterbrechen. Jeder Zugriff auf das Audio-Objekt steht unter audioMux.
// Der Dekoder wird nie direkt aus Taste, Karte oder Web gesteuert: die
// setzen nur zustand/cur/albumCur, und audioSync() zieht den Dekoder je
// Durchlauf von loop() nach. So kann kein Pfad vergessen, den Ton zu
// stoppen.
//
// Die SD-Karte hat am grossen Board einen eigenen SPI-Bus. Das FAT-Datei-
// system sperrt je Volume, deshalb darf cover.bmp gelesen werden, waehrend
// ein Titel laeuft.
static Audio            *audio    = nullptr;
static SemaphoreHandle_t audioMux = nullptr;
static int8_t   audioTrack    = -1;       // im Dekoder geladener Titel, -1 = keiner
#define TON_START -2                       // audioTrack: der Startton laeuft
static uint8_t  audioAlbum    = 0;        // ... und dessen Album
static bool     audioPausiert = false;
static uint8_t  audioVol      = 255;      // zuletzt an den Dekoder gegebene Stufe
static uint8_t  audioFehler   = 0;        // Startfehler in Folge
static volatile bool audioFertig = false; // Dateiende, vom Audio-Task gesetzt
static char     audioInfo[64] = "";       // letzte Meldung der Bibliothek (/api/status)

// Rueckrufe der Bibliothek, kommen aus dem Audio-Task
void audio_eof_mp3(const char *) { audioFertig = true; }
void audio_info(const char *s) {
  strncpy(audioInfo, s, sizeof(audioInfo) - 1);
  audioInfo[sizeof(audioInfo) - 1] = 0;
  static uint32_t zuletzt = 0;
  if ((strstr(s, "rror") || strstr(s, "not found") || strstr(s, "ail")) && millis() - zuletzt > 5000) {
    zuletzt = millis();
    logbuch.printf("Audio-Meldung: %.80s\n", s);
  }
}

static void audioTask(void *) {
  for (;;) {
    xSemaphoreTake(audioMux, portMAX_DELAY);
    bool aktiv = audioTrack != -1 && !audioPausiert;
    if (aktiv) audio->loop();
    xSemaphoreGive(audioMux);
    vTaskDelay(pdMS_TO_TICKS(aktiv ? 1 : 20));
  }
}

static void audioBegin() {
  audioMux = xSemaphoreCreateMutex();
  audio = new Audio();
  if (!audio->setPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT)) {
    logbuch.println("Audio: I2S-Pins nicht setzbar");
    delete audio; audio = nullptr;
    return;
  }
  audio->forceMono(true);                  // ein Lautsprecher
  audio->setVolumeSteps(12);               // gleiche Skala wie vol
  audio->setVolume(vol);
  audioVol = vol;
  xTaskCreatePinnedToCore(audioTask, "audio", 8192, nullptr, 3, nullptr, 0);
  logbuch.println("Audio: bereit");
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

// Ton aus /system (Raketenstart, Autorennen), einmal, in der eingestellten
// Lautstaerke. Steht noch eine Folge im Dekoder, merkt sie sich vorher die
// Stelle: die Musik geht danach dort weiter.
static const char *tonJetzt = "";
static void tonSpielen(const char *pfad) {
  if (!audio || !sdOk || !SD.exists(pfad)) return;
  bool folge = audioTrack >= 0;
  if (folge) stelleMerken();
  xSemaphoreTake(audioMux, portMAX_DELAY);
  audio->stopSong();
  audioFertig = false;
  bool ok = audio->connecttoFS(SD, pfad);
  audioTrack    = ok ? TON_START : -1;
  tonJetzt      = pfad;
  audioPausiert = false;
  xSemaphoreGive(audioMux);
  if (folge) stelleHolen();
  if (!ok) logbuch.printf("Ton %s: FEHLER\n", pfad);
}
static bool tonLaeuft(const char *pfad) { return audioTrack == TON_START && !strcmp(tonJetzt, pfad); }
static void tonStop() { if (audioTrack == TON_START) audioStop(); }

// Kurze Klaenge, in die laufende Tondatei gemischt, damit die Musik im Steinespiel nicht
// abreisst (nur zu Dateien mit 22050 Hz). Die Bibliothek reicht jeden Block hier durch,
// kurz bevor er zum Verstaerker geht, auch bei Musik: ohne Klang bleibt er unberuehrt.
enum EffektArt : uint8_t { EFF_KEINER, EFF_LEGEN, EFF_REIHE, EFF_VIER, EFF_STUFE };
static volatile uint8_t effektNeu = EFF_KEINER;
static void effekt(uint8_t art) { effektNeu = art; }
void audio_process_i2s(int16_t *b, uint16_t n, uint8_t bits, uint8_t kanaele, bool *weiter) {
  static const uint16_t HZ[5][6] = { { 0 }, { 150, 95 }, { 523, 659, 784 }, { 523, 659, 784, 1047, 1319, 1568 }, { 784, 988, 1175 } };
  static const uint16_t MS[5] = { 0, 35, 75, 90, 80 };
  static uint8_t  art = EFF_KEINER;
  static uint32_t pos = 0, phase = 0;
  *weiter = true;
  if (player.art && audioTrack >= 0 && bits == 16) {         // Musikalbum: zuhoeren (player.h)
    player.laut = audioVol;
    player.hoere(b, n, audio->getSampleRate());
  }
  if (audioTrack == TON_START && anzeige == ANZ_FEUER && bits == 16) knack.hoere(b, n, kanaele, audio->getSampleRate(), millis());
  if (effektNeu) { art = effektNeu; effektNeu = EFF_KEINER; pos = phase = 0; }
  if (!art) return;
  if (bits != 16 || audioTrack != TON_START) { art = EFF_KEINER; return; }
  const uint32_t lang = MS[art] * 22050UL / 1000;            // Abtastwerte je Ton
  const int32_t  laut = 11000L * vol * vol / 144;            // gleiche Kurve wie die Bibliothek
  for (int i = 0; i < n * kanaele; i += 2) {                 // links und rechts gleich
    uint32_t t = pos / lang, s = pos % lang;
    if (t >= 6 || !HZ[art][t]) { art = EFF_KEINER; return; }
    phase += HZ[art][t] * 194783UL;                          // 2^32 / 22050
    int32_t dreieck = (int32_t)(phase >> 16) - 32768;
    dreieck = (dreieck < 0 ? -dreieck : dreieck) * 2 - 32768;
    int32_t h = s < 60 ? s * 1000 / 60 : 1000 - 600 * s / lang;      // weich an, dann leiser
    int32_t w = b[i] * 6 / 10 + dreieck * laut / 32768 * h / 1000;
    b[i] = b[i + 1] = constrain(w, -32768, 32767);
    pos++;
  }
}
static void startTon() { tonSpielen(START_TON); }

// Titel n des aktuellen Albums von vorn starten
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
  audioTrack    = ok ? (int8_t)n : -1;
  audioAlbum    = albumCur;
  audioPausiert = false;
  xSemaphoreGive(audioMux);
  posSek   = ab > 0 ? weiterSek : 0;       // Bild je Folge gleich zur Startstelle waehlen
  posTitel = audioTrack;
  posAlbum = albumCur;
  if (ab > 0) logbuch.printf("Audio: %s ab Byte %ld %s\n", pfad, (long)ab, ok ? "laeuft" : "FEHLER");
  else        logbuch.printf("Audio: %s %s\n", pfad, ok ? "laeuft" : "FEHLER");
  return ok;
}

static void audioPause(bool p) {
  if (!audio || audioTrack < 0 || p == audioPausiert) return;
  xSemaphoreTake(audioMux, portMAX_DELAY);
  audio->pauseResume();                    // die Bibliothek kennt nur Umschalten
  audioPausiert = p;
  xSemaphoreGive(audioMux);
}

// Je Durchlauf: Dekoder an zustand/cur/albumCur/vol angleichen
static void audioSync() {
  if (!audio) return;
  Still still;                             // Folgenwechsel weckt im Ruhemodus nicht
  if (audioFertig) {                       // Titel zu Ende
    audioFertig = false;
    audioTrack  = -1;
    if (zustand == LAEUFT && schlafModus) {   // Einschlafmodus: nach dieser Folge Schluss
      cur = (cur + 1) % trackCount;
      weiterTitel = -1;
      rest = trackLen[cur];
      zustand = BEREIT;
      logbuch.println("Einschlafmodus: Folge zu Ende, Box wird dunkel");
      displayAus();                        // beendet auch den Einschlafmodus
      return;
    }
    if (zustand == LAEUFT) nextTrack();    // bleibt LAEUFT, Start im naechsten Durchlauf
    return;
  }
  if (vol != audioVol) {
    xSemaphoreTake(audioMux, portMAX_DELAY);
    audio->setVolume(vol);
    xSemaphoreGive(audioMux);
    audioVol = vol;
  }
  if (audioTrack == TON_START && zustand != LAEUFT) return;   // Startton laeuft aus
  if (zustand == LAEUFT) {
    if (audioTrack != cur || audioAlbum != albumCur) {
      if (audioSpiele(cur)) {
        audioFehler = 0;
      } else if (++audioFehler >= trackCount) {   // keine Datei lesbar
        audioFehler = 0;
        audioStop();
        zustand = BEREIT;
        zeigePlayer();
      } else {
        nextTrack();                       // diesen Titel ueberspringen
      }
    } else {
      audioPause(false);
    }
  } else if (zustand == PAUSE) {
    audioPause(true);
  } else if (audioTrack >= 0) {            // BEREIT: nichts geladen lassen
    audioStop();
  }
}

// Sekundentakt: Restzeit aus dem Dekoder, echte Laenge sobald bekannt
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

// --------------------------------------------------------- Weiterspielen
static const char *stelleName() { return albumCount ? albumDir[albumCur] : ""; }

// Platz fuer ein Album nach vorn holen; neu = alles rutscht eins nach hinten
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

// Gerade gewaehlter Titel und Stelle -> stellen (nur RAM)
static void stelleMerken() {
  if (!trackCount) return;
  uint8_t  titel = cur;
  uint32_t pos = 0;
  uint16_t sek = 0;
  if (weiterTitel == (int8_t)cur) {        // noch nicht wieder gestartet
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

// Sekundentakt: im Lauf jede Minute sichern, nach Pause oder Wechsel
// nach 3 s - so landet auch die Stelle vor dem Ausschalten im Flash.
static void stellenPflegen() {
  stelleMerken();
  if (!stellenDirty) return;
  uint32_t seit = millis() - stellenGespeichert;
  if (seit >= 60000 || (zustand != LAEUFT && seit >= 3000)) stellenSchreiben();
}

// Nach dem Laden eines Albums: dort weiter, wo es stand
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

// Im geladenen Titel spulen, auch in der Pause. Die Restzeit springt
// sofort mit, die Bibliothek rechnet ihre Zeit erst beim Weiterspielen neu.
#define SPUL_SEK 15
static void audioSpulen(int sek) {
  if (!audio || audioTrack < 0 || audioTrack != cur) return;
  xSemaphoreTake(audioMux, portMAX_DELAY);
  bool ok = audio->setTimeOffset(sek);
  xSemaphoreGive(audioMux);
  if (!ok) return;
  int32_t r = (int32_t)rest - sek;
  rest = r < 0 ? 0 : r > (int32_t)trackLen[cur] ? trackLen[cur] : r;
  spulHell = sek < 0 ? -1 : 1;
  spulSeit = millis();
  lichtSpul = spulHell;                    // Komet am Ring in Spulrichtung
  lichtSpulSeit = spulSeit;
  drawCover();
  drawTime();
  drawBar();
}

// ------------------------------------------------------------- Ablauf
static void nextTrack() {
  if (!trackCount) return;
  cur = (cur + 1) % trackCount;            // hinter dem letzten wieder von vorn
  weiterTitel = -1;
  rest = trackLen[cur];
  // Wer im Pausenzustand weiterblaettert, will einen neuen Titel ansehen -
  // nicht weiter pausiert sein. Also zurueck auf bereit.
  if (zustand == PAUSE) zustand = BEREIT;
  zeigePlayer();
}

// Zurueck: nach den ersten fuenf Sekunden faengt der Titel von vorn an,
// davor kommt der vorige.
static void prevTrack() {
  if (!trackCount) return;
  weiterTitel = -1;
  if (zustand != BEREIT && trackLen[cur] > rest + 5) audioStop();
  else cur = (cur + trackCount - 1) % trackCount;
  rest = trackLen[cur];
  if (zustand == PAUSE) zustand = BEREIT;
  zeigePlayer();
}

// Voriges oder naechstes Album (Wischen ueber das Bild). Lief gerade etwas,
// spielt die Box im neuen Album gleich weiter.
// Liegt eine Figur auf, gelten nur ihre Alben (0 = alle)
static uint32_t figurReihe() {
  return nfcLiegtAuf && !debugAn && kartenArt(nfcUidTxt) == KARTE_MUSIK ? figurAlben(nfcUidTxt) : 0;
}

// Anderes Album laden; lief gerade etwas, spielt es dort gleich weiter
static void albumNehmen(int ziel) {
  if (ziel != albumCur) {
    bool lief = zustand == LAEUFT;
    if (lief) statSpeichern(true);
    stelleMerken();                        // Stelle im alten Album
    ladeAlbum(ziel);
    if (lief && trackCount && !sperreAktiv) zustand = LAEUFT;
  }
  zeigePlayer();
}

static void albumWechsel(int richtung) {
  if (albumCount < 2) return;
  uint32_t reihe = figurReihe();           // liegt eine Figur auf, nur durch ihre Alben
  int ziel = albumCur;
  for (int k = 1; k < albumCount; k++) {
    int i = (albumCur + albumCount + richtung * k) % albumCount;
    if (!reihe || albumInReihe(i, reihe)) { ziel = i; break; }
  }
  if (ziel == albumCur) return;
  albumNehmen(ziel);
}

// Auswahl: den Nummernkreis oben links antippen zeigt oben die Alben als
// gelbe Kreise mit ihrer Nummer (liegt eine Figur auf, nur deren Alben) und
// darunter in Blau die Folgen des laufenden Albums. Einen Kreis antippen
// waehlt das Album oder die Folge; daneben tippen, wischen oder eine Weile
// nichts tun fuehrt zurueck. Je mehr Kreise, desto kleiner:
//   4 je Reihe, R 25 (5,8 mm, wie der Nummernkreis): bis 4 Reihen
//   5 je Reihe, R 19 (4,4 mm):                       bis 6 Reihen
//   6 je Reihe, R 15 (3,5 mm):                       bis 7 Reihen
// Reihen = Reihen der Alben + Reihen der Folgen, jede Gruppe aufgerundet.
// Kleiner als R 15 ist mit dem Finger nicht mehr zu treffen, darum ist bei
// 7 Reihen zu 6 Schluss: 16 Alben und 24 Folgen (ALBUM_MAX, TRACK_MAX).
#define ALBEN_ZEIT_MS 20000
#define WAHL_RAND     8         // frei bis zur Glaskante oben und unten
#define WAHL_LUECKE   10        // zwischen Alben und Folgen
#define WAHL_JE_MAX   6         // Kreise je Reihe im engsten Raster
#define WAHL_REIHEN   7         // so viele Reihen passen im engsten Raster
static_assert((ALBUM_MAX + WAHL_JE_MAX - 1) / WAHL_JE_MAX + (TRACK_MAX + WAHL_JE_MAX - 1) / WAHL_JE_MAX <= WAHL_REIHEN,
              "ALBUM_MAX/TRACK_MAX: so viele Kreise passen nicht in die Auswahl, siehe wahlRaster");
static uint8_t albenIdx[ALBUM_MAX];
static int     albenN = 0;
static struct { int je, r, dx, dy, y0; } wahl;      // Raster der Kreise

// Raster so waehlen, dass Alben und Folgen zusammen aufs Bild passen
static void wahlRaster() {
  const int hoehe = LCD_H - 2 * WAHL_RAND - WAHL_LUECKE;
  for (int je = 4; je <= WAHL_JE_MAX; je++) {
    int dx = (LCD_B - 8) / je;                       // 58, 46, 38
    int r = (dx - 8) / 2;                            // 25, 19, 15
    int reihen = (albenN + je - 1) / je + (trackCount + je - 1) / je;
    int dy = min(dx, hoehe / reihen);
    if (dy >= 2 * r + 4 || je == WAHL_JE_MAX) {      // im engsten Raster passt es immer (static_assert)
      wahl = { je, r, dx, dy, (LCD_H - reihen * dy - WAHL_LUECKE) / 2 + dy / 2 };
      return;
    }
  }
}

// Mitte des Kreises k: gruppe 0 = Alben (oben), 1 = Folgen (darunter)
static void wahlPos(int gruppe, int k, int &x, int &y) {
  int n = gruppe ? trackCount : albenN;
  int r = k / wahl.je, j = k % wahl.je;
  int inReihe = min(wahl.je, n - r * wahl.je);
  int davor = gruppe ? (albenN + wahl.je - 1) / wahl.je : 0;      // Reihen der Alben
  x = MITTE_X + (2 * j - (inReihe - 1)) * wahl.dx / 2;            // jede Reihe mittig
  y = wahl.y0 + (davor + r) * wahl.dy + (gruppe ? WAHL_LUECKE : 0);
}

static void wahlKreis(int gruppe, int k, bool jetzt) {
  int x, y;
  wahlPos(gruppe, k, x, y);
  char s[4];
  int nr = k + 1;                                    // Folge
  if (!gruppe) { int an = albumNummer(albenIdx[k]); nr = an ? an : albenIdx[k] + 1; }
  snprintf(s, sizeof(s), "%d", nr);
  if (jetzt) tft.fillCircle(x, y, wahl.r + (wahl.r >= 20 ? 4 : 3), ST77XX_WHITE);   // das jetzige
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
  if (albenN < 2 && trackCount < 2) return;          // nichts zu waehlen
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
  for (int g = 0; g < 2; g++) {                      // der naechste Kreis gilt
    int n = g ? trackCount : albenN;
    for (int k = 0; k < n; k++) {
      int cx, cy;
      wahlPos(g, k, cx, cy);
      int d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
      if (d < weit) { weit = d; treffer = k; gruppe = g; }
    }
  }
  if (treffer < 0)            zeigePlayer();         // daneben: zurueck
  else if (!gruppe)           albumNehmen(albenIdx[treffer]);
  else if (treffer == cur)    zeigePlayer();         // laeuft schon: nicht neu anfangen
  else                        waehleTrack(treffer);
}

// Titel direkt anwaehlen (Web); Wiedergabezustand bleibt, Sperre greift.
static void waehleTrack(uint8_t n) {
  if (n >= trackCount) return;
  cur = n;
  rest = trackLen[cur];
  weiterTitel = -1;
  if (zustand == PAUSE) zustand = BEREIT;
  if (zustand == LAEUFT && sperreAktiv) zustand = BEREIT;
  zeigePlayer();
}

// ---------------------------------------------------------------- Zeit
// Die Uhr kommt nur per NTP (keine RTC verbaut). Vor dem ersten Abgleich
// steht time() auf 1970 - alles vor Ende 2023 gilt deshalb als ungestellt.
static bool zeitLokal(struct tm *t) {
  time_t jetzt = time(nullptr);
  if (jetzt < 1700000000) return false;
  localtime_r(&jetzt, t);
  return true;
}

static uint32_t datumHeute() {           // JJJJMMTT, 0 = keine Uhrzeit
  struct tm t;
  if (!zeitLokal(&t)) return 0;
  return (t.tm_year + 1900) * 10000UL + (t.tm_mon + 1) * 100UL + t.tm_mday;
}

// ---------------------------------------------------- Einstellungen/NVS
// Liefert einen Fehlertext oder nullptr, wenn alle Werte im Rahmen sind.
static const char *cfgPruefen(Konfig &k) {
  k.ort[sizeof(k.ort) - 1] = 0;
  if (k.ver != KONFIG_VER)                          return "Version";
  if (!(k.lat >= -90.0f && k.lat <= 90.0f))        return "Breite -90..90";
  if (!(k.lon >= -180.0f && k.lon <= 180.0f))      return "Laenge -180..180";
  if (k.idleSek > 3600)                             return "Wetteranzeige 0..3600 s";
  if (k.maxMin > 1440)                              return "Hoerdauer 0..1440 min";
  if (k.volMax < 1 || k.volMax > 12)                return "Lautstaerke 1..12";
  if (k.ruheVon >= 1440 || k.ruheBis >= 1440)       return "Ruhezeit 0..1439 min";
  return nullptr;
}

static void cfgSpeichern() {
  nvs.putBytes("cfg", &cfg, sizeof(cfg));
}

static void statSchreiben() {
  nvs.putBytes("stat", &statistik, sizeof(statistik));
  if (spielDirty) { nvs.putBytes("spielz", &spielZeit, sizeof(spielZeit)); spielDirty = false; }
  statDirty = false;
  statGespeichert = millis();
}

// Statistik ins NVS: im Lauf alle 5 Minuten, bei Pause/Stopp sofort - aber
// nie oefter als alle 20 Sekunden, damit Tastenhaemmern den Flash schont.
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
  else logbuch.println("NVS: keine Einstellungen, nehme Vorgaben");

  Statistik s;
  if (nvs.getBytes("stat", &s, sizeof(s)) == sizeof(s) && s.ver == STAT_VER) statistik = s;
  else { memset(&statistik, 0, sizeof(statistik)); statistik.ver = STAT_VER; }
  if (vol > cfg.volMax) vol = cfg.volMax;

  SpielZeit z;
  if (nvs.isKey("spielz") && nvs.getBytes("spielz", &z, sizeof(z)) == sizeof(z) && z.ver == SPIELZ_VER) spielZeit = z;
  else { memset(&spielZeit, 0, sizeof(spielZeit)); spielZeit.ver = SPIELZ_VER; }
  Limits l;
  if (nvs.isKey("cfg2") && nvs.getBytes("cfg2", &l, sizeof(l)) == sizeof(l) && l.ver == LIMIT_VER &&
      l.maxSpielMin <= 1440 && l.maxGesamtMin <= 1440) limits = l;
  ruheModus = nvs.getUChar("ruhe", 0) == 1;
  feuerTon = nvs.getUChar("feuerTon", 1) == 1;
  uint8_t la[6];                     // Lampe: Farbe, Effekt, Ring, Kuppel (do=lampe)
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

// ------------------------------------------------------------ Statistik
// Platz fuer ein Album finden oder anlegen; ist alles belegt, weicht das
// am wenigsten gehoerte.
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

// Einmal je Sekunde waehrend der Wiedergabe
static void statTick() {
  uint32_t d = datumHeute();
  if (!d) { sekOhneZeit++; return; }
  if (statistik.tag[0].datum != d) {            // neuer Tag: Ring weiterschieben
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

// Einmal je Sekunde, solange ein Spiel auf dem Bild ist
static void spielTick() {
  spielZeit.gesamtSek++;
  uint32_t d = datumHeute();
  if (!d) { spielSekOhneZeit++; return; }
  if (spielZeit.tag[0].datum != d) {            // neuer Tag: Ring weiterschieben
    memmove(&spielZeit.tag[1], &spielZeit.tag[0], sizeof(StatTag) * (STAT_TAGE - 1));
    spielZeit.tag[0].datum = d;
    spielZeit.tag[0].sek = 0;
  }
  spielZeit.tag[0].sek++;
  spielDirty = true;
  statDirty = true;                        // geht mit der Statistik ins NVS
}

static uint32_t spielHeuteSek() {
  uint32_t d = datumHeute();
  if (!d) return spielSekOhneZeit;
  return spielZeit.tag[0].datum == d ? spielZeit.tag[0].sek : 0;
}

// --------------------------------------------------------------- Sperre
static bool gesamtLimitErreicht() {
  return limits.maxGesamtMin && heuteSek() + spielHeuteSek() >= (uint32_t)limits.maxGesamtMin * 60;
}

// Spiele haben ihr eigenes Tageslimit; das gemeinsame gilt fuer beides.
// Die Ruhezeit haelt wie bisher nur die Wiedergabe an.
static bool spielGesperrt() {
  return (limits.maxSpielMin && spielHeuteSek() >= (uint32_t)limits.maxSpielMin * 60) || gesamtLimitErreicht();
}

static uint8_t sperrGrund() {
  if (cfg.maxMin && heuteSek() >= (uint32_t)cfg.maxMin * 60) return SPERRE_TAG;
  if (gesamtLimitErreicht()) return SPERRE_TAG;
  if (cfg.ruheVon != cfg.ruheBis) {
    struct tm t;
    if (zeitLokal(&t)) {                   // ohne Uhr keine Ruhezeit
      int m = t.tm_hour * 60 + t.tm_min;
      bool drin = cfg.ruheVon < cfg.ruheBis
                    ? (m >= cfg.ruheVon && m < cfg.ruheBis)
                    : (m >= cfg.ruheVon || m < cfg.ruheBis);   // ueber Mitternacht
      if (drin) return SPERRE_RUHE;
    }
  }
  return FREI;
}

// Je Sekunde: Sperre neu bewerten, laufende Wiedergabe freundlich anhalten
static void sperrePruefen() {
  if (imSpiel() && spielGesperrt()) {
    logbuch.println("Spielzeit: Limit erreicht, zurueck zum Player");
    blitz(BLITZ_FEHLER);
    zeigePlayer();
  }
  uint8_t s = sperrGrund();
  if (s == sperreAktiv) return;
  sperreAktiv = s;
  if (s && zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  if (anzeige == ANZ_PLAYER) { drawCover(); drawPlayIcon(); drawFoot(); }
}

// --------------------------------------------------------------- Wetter
static Wetter wetterKopie(uint32_t *ver = nullptr) {
  Wetter w = {};
  if (ver) *ver = 0;
  if (!wetterMux) return w;                // Netz nie gestartet
  xSemaphoreTake(wetterMux, portMAX_DELAY);
  w = wetter;
  if (ver) *ver = wetterVersion;
  xSemaphoreGive(wetterMux);
  return w;
}

static void wetterFehler(const char *txt) {
  logbuch.printf("Wetter: %s\n", txt);
  xSemaphoreTake(wetterMux, portMAX_DELAY);
  strncpy(wetter.fehler, txt, sizeof(wetter.fehler) - 1);
  wetter.fehler[sizeof(wetter.fehler) - 1] = 0;
  wetterVersion++;
  xSemaphoreGive(wetterMux);
}

// Open-Meteo: kein Schluessel, schlichtes HTTP, eine Antwort von ~400 Byte
// mit aktueller Temperatur, WMO-Code, Tag/Nacht und Tages-Min/Max.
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
  if (deserializeJson(doc, body)) { wetterFehler("JSON unlesbar"); return false; }
  JsonObject c  = doc["current"];
  JsonArray  mx = doc["daily"]["temperature_2m_max"];
  JsonArray  mn = doc["daily"]["temperature_2m_min"];
  if (c.isNull() || mx.size() < 1 || mn.size() < 1 || c["temperature_2m"].isNull()) {
    wetterFehler("Felder fehlen"); return false;
  }

  Wetter w = {};
  w.gueltig = true;
  w.temp = c["temperature_2m"].as<float>();
  w.code = c["weather_code"].as<int>();
  w.tag  = c["is_day"].as<int>() == 1;
  w.tmax = mx[0].as<float>();
  w.tmin = mn[0].as<float>();
  w.stand = millis();
  logbuch.printf("Wetter: %.1f C, Code %d, %s, %.1f..%.1f\n",
                w.temp, w.code, w.tag ? "Tag" : "Nacht", w.tmin, w.tmax);

  xSemaphoreTake(wetterMux, portMAX_DELAY);
  wetter = w;
  wetterVersion++;
  xSemaphoreGive(wetterMux);
  return true;
}

// Eigener Task auf dem WLAN-Kern: holt, wartet, holt. Ein Notify (WLAN
// verbunden, Ort geaendert) bricht das Warten ab und holt sofort.
static void wetterTask(void *) {
  for (;;) {
    uint32_t warte = 10000;
    if (WiFi.status() == WL_CONNECTED)
      warte = wetterHolen() ? WETTER_INTERVALL_MS : WETTER_RETRY_MS;
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(warte));
  }
}

// ------------------------------------------------------ Langweil-Anzeige
// Uhr gross oben, Wettersymbol in der Mitte, Temperatur darunter, Tages-
// Min/Max klein am Fuss. Kindgerecht: Symbole und Zahlen, kein Text.
#define IDLE_ZEIT_Y    68      // Grundlinien der Schrift
#define IDLE_ICON_CY   132
#define IDLE_TEMP_Y    228
#define IDLE_MINMAX_Y  264

// wetter_icons.h zeichnet rund 60 x 56 Punkte, hier in doppelter Groesse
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
  if (verfallen) {                         // ohne Wetter bleibt es eine Uhr
    textMitte("--", MITTE_X, IDLE_TEMP_Y, &FreeSansBold24pt7b, C_MUTED);
    return;
  }

  WiDoppelt gross = { tft, MITTE_X, IDLE_ICON_CY };
  wiSymbol(gross, 0, 0, w.code, w.tag);

  // Temperatur gross, Gradzeichen als kleiner Kreis
  char g[6];
  int16_t x1, y1;
  uint16_t wg, hg;
  snprintf(g, sizeof(g), "%d", (int)lroundf(w.temp));
  textMitte(g, MITTE_X - 6, IDLE_TEMP_Y, &FreeSansBold24pt7b, ST77XX_WHITE);
  tft.setFont(&FreeSansBold24pt7b);
  tft.getTextBounds(g, 0, 0, &x1, &y1, &wg, &hg);
  tft.setFont(nullptr);
  for (int r = 4; r <= 6; r++) tft.drawCircle(MITTE_X + wg / 2 + 5, IDLE_TEMP_Y - 28, r, ST77XX_WHITE);

  // Min (blau, Pfeil runter) und Max (orange, Pfeil rauf)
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
  nfcEin  = false;                        // aus der Uhr weckt die Karte wieder
  tft.fillScreen(ST77XX_BLACK);
  idleZeichne(true);
}

// Wetterkarte: dasselbe Bild, auch aus dem Dunkeln heraus
static void zeigeWetter() {
  animStop();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  zeigeIdle();
  aktivSeit = millis();
  if (wecken) blkBlende(BLK_HELL);
}

// Je Schleifendurchlauf: in die Langweil-Anzeige wechseln oder sie
// nachfuehren. Ohne gestellte Uhr bleibt der Player stehen - eine leere
// Uhr waere kein Gewinn.
#define SPIEL_PAUSE_MS  120000     // so lange nichts gedrueckt: Spiel zu Ende
static void idleUpdate() {
  static uint32_t tick = 0;
  if (anzeige == ANZ_AUS || animLaeuft()) return;   // dunkel bleibt dunkel
  if (imSpiel()) {
    if (millis() - aktivSeit >= SPIEL_PAUSE_MS) spielPause();
    return;
  }
  if (stimmung()) return;                  // bleibt, solange die Karte liegt
  if (anzeige == ANZ_NEU) {                // Meldung bleibt eine Minute, dann wieder Player und Uhr
    if (millis() - aktivSeit >= 60000) zeigePlayer();
    return;
  }
  if (anzeige == ANZ_ALBEN) {              // Albumauswahl ohne Wahl: zurueck
    if (millis() - aktivSeit >= ALBEN_ZEIT_MS) zeigePlayer();
    return;
  }
  if (anzeige == ANZ_PLAYER) {
    if (cfg.idleSek && !ruheModus && zustand != LAEUFT &&   // im Ruhemodus keine Uhr
        millis() - aktivSeit >= (uint32_t)cfg.idleSek * 1000UL) {
      struct tm t;
      if (zeitLokal(&t)) zeigeIdle();
      else aktivSeit = millis();          // spaeter noch einmal pruefen
    }
    return;
  }
  if (millis() - tick >= 1000) {
    tick = millis();
    idleZeichne(false);
  }
}

// Ruhemodus: RUHE_WACH_MS nach der letzten Bedienung an der Box wird sie
// wieder dunkel, auch wenn eine Folge laeuft. Spiel und Rennen bleiben hell;
// sie enden ohne Taste von selbst (SPIEL_PAUSE_MS), danach wird es dunkel.
static void ruheUpdate() {
  if (!ruheModus || anzeige == ANZ_AUS || animLaeuft() || debugAn || justierung || lampeAn || stimmung()) return;
  if (imSpiel()) return;
  if (millis() - bedientSeit < RUHE_WACH_MS) return;
  displayAus(true);
}

// Schalter der Webseite. An: sofort dunkel. Aus: war die Box des Ruhemodus
// wegen dunkel, kommt das Bild zurueck.
static void ruheSetzen(bool an) {
  if (an == ruheModus) return;
  ruheModus = an;
  nvs.putUChar("ruhe", an ? 1 : 0);
  logbuch.printf("Ruhemodus %s\n", an ? "an" : "aus");
  if (an) bedientSeit = millis() - RUHE_WACH_MS;
  else if (ruheDunkel && anzeige == ANZ_AUS) zeigePlayer();
}

// ---------------------------------------------------------- Debugbild NFC
// Zeigt statt des Players die letzten Kartenlesungen mit Zeitstempel, dazu
// eine Kopfzeile mit den Zaehlern. Gedacht zum Mitsehen am Geraet, waehrend
// per /api/nfclog dasselbe Protokoll aus dem Netz abgeholt wird.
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

// -------------------------------------------------------------- Spielerei
// Einschalten (Metalltaster nach "ganz aus"): fuenf Sekunden Countdown an
// der Startrampe, Zuendung mit Rauch und Wackeln, die Rakete steigt, die
// Kamera fliegt mit, Sterne ziehen als Striche vorbei, oben hinaus, Blitz.
// Dazu Feuer am Ring (licht.h) und der Startton von der Karte.
// Ausschalten: zehn Sekunden Countdown, dann faellt ein Schloss zu und das
// Bild klappt zusammen wie bei einer alten Bildroehre.
//
// Alles laeuft als Zustandsmaschine in der Hauptschleife. Ein blockierender
// Ablauf wuerde Web, Uhr und Kartenleser fuer eine Viertelminute totlegen.
static bool animLaeuft() { return animModus != ANIM_KEINE; }

// Spielerei fallen lassen, ohne ihr Ende auszufuehren - fuer Bedienwege, die
// selbst wissen, welches Bild danach kommt (Web, Tastenweiterschaltung).
static void animStop() { animModus = ANIM_KEINE; animPhase = 0; }

static inline uint16_t rgb565(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xFF) >> 3));
}

// Rakete mit der Spitze bei y, x ist die Mittelachse, 76 breit, RAK_H bis
// unter die Duese, darunter die Flamme (Laenge flamme, 0 = aus).
#define RAK_H    104
#define BODEN_Y  250                       // Oberkante der Startrampe
static void animRakete(int x, int y, int flamme) {
  const uint16_t ROT = rgb565(230, 30, 35), DROT = rgb565(150, 15, 25);
  const uint16_t GRAU = rgb565(120, 122, 135), HELL = rgb565(200, 205, 218);
  if (flamme > 0) {
    int u = y + RAK_H;
    tft.fillTriangle(x - 16, u, x + 16, u, x, u + flamme, rgb565(255, 80, 0));
    tft.fillTriangle(x - 11, u, x + 11, u, x, u + flamme * 7 / 10, rgb565(255, 190, 0));
    tft.fillTriangle(x - 5, u, x + 5, u, x, u + flamme * 4 / 10, ST77XX_WHITE);
  }
  tft.fillTriangle(x - 11, y + 94, x + 11, y + 94, x + 15, y + RAK_H, GRAU);       // Duese
  tft.fillTriangle(x - 11, y + 94, x - 15, y + RAK_H, x + 15, y + RAK_H, GRAU);
  tft.fillTriangle(x - 20, y + 62, x - 20, y + 94, x - 38, y + 102, ROT);          // Flossen
  tft.fillTriangle(x + 20, y + 62, x + 20, y + 94, x + 38, y + 102, DROT);
  tft.fillRoundRect(x - 20, y + 28, 41, 68, 8, ST77XX_WHITE);                      // Rumpf
  tft.fillRect(x + 11, y + 34, 7, 58, HELL);                                       // Schatten
  tft.fillRect(x - 20, y + 78, 41, 7, ROT);
  tft.fillRect(x - 3, y + 86, 7, 16, DROT);                                        // Flosse vorn
  tft.fillTriangle(x, y, x - 20, y + 32, x + 20, y + 32, ROT);                     // Spitze
  tft.fillTriangle(x, y, x + 8, y + 32, x + 20, y + 32, DROT);
  tft.fillCircle(x, y + 52, 11, GRAU);                                             // Fenster
  tft.fillCircle(x, y + 52, 8, rgb565(40, 170, 255));
  tft.fillCircle(x - 3, y + 49, 2, ST77XX_WHITE);
}

// Himmel als Verlauf, wird mit der Hoehe (cam) schwarz
static void animHimmel(int cam) {
  float d = cam > 700 ? 0.0f : 1.0f - cam / 700.0f;
  for (int b = 0; b < LCD_H; b += 10) {
    float h = (float)b / LCD_H, k = h * h * d;
    tft.fillRect(0, b, LCD_B, 10, rgb565(8 + 30 * k, 10 + 70 * k, 30 + 130 * k));
  }
}

// Sterne in drei Tiefen; je schneller, desto laenger die Striche
static void animSterne(int cam, int strich, uint32_t t) {
  for (int i = 0; i < 48; i++) {
    uint32_t h = (uint32_t)(i + 1) * 2654435761u;
    int x = h % LCD_B, tiefe = 1 + (h >> 12) % 3;
    int y = (int)(((h >> 4) % 640) + (uint32_t)cam * tiefe / 3) % 640 - 180;
    if (y < 0 || y >= LCD_H) continue;
    uint8_t g = 110 + 45 * tiefe;
    if ((t / 120 + i) % 9 == 0) g /= 2;    // funkeln
    int l = 1 + strich * tiefe / 3;
    tft.fillRect(x, y - l + 1, tiefe == 3 ? 2 : 1, l, rgb565(g, g, g));
  }
}

// Startrampe mit Turm und Arm (arm = Laenge, 0 = weggeschwenkt), cam schiebt nach unten
static void animRampe(int cam, int arm) {
  int y0 = BODEN_Y + cam;
  if (y0 - 150 >= LCD_H) return;
  const uint16_t T = rgb565(150, 150, 165), D = rgb565(85, 85, 100);
  int tx = 42, top = y0 - 150;
  tft.fillRect(tx, top, 3, 150, T);
  tft.fillRect(tx + 14, top, 3, 150, T);
  for (int y = top; y < y0 - 8; y += 15) {
    tft.drawLine(tx, y, tx + 16, y + 15, D);
    tft.drawLine(tx + 16, y, tx, y + 15, D);
    tft.fillRect(tx, y, 17, 2, T);
  }
  if (arm > 0) tft.fillRect(tx + 17, y0 - 66, arm, 4, T);
  tft.fillRect(0, y0 + 8, LCD_B, LCD_H, rgb565(30, 60, 35));                   // Boden
  tft.fillRect(MITTE_X - 46, y0, 93, 10, D);                                       // Rampe
  tft.fillRect(MITTE_X - 30, y0 - 4, 61, 5, T);
}

// Rauch: Wolken in Weltkoordinaten (cam = 0), wachsen und werden blasser
struct Rauch { float x, y, r, vx, vy; bool an; };
static Rauch    rauch[40];
static uint32_t animFrame = 0, animZufall = 1;
static int animZ(int n) { animZufall = animZufall * 1103515245u + 12345u; return (int)((animZufall >> 16) % (uint32_t)n); }
static void rauchNeu(float x, float y, float vx, float vy, float r) {
  for (auto &p : rauch) if (!p.an) { p = { x, y, r, vx, vy, true }; return; }
}
static void rauchZeichnen(int cam, float dt) {
  for (auto &p : rauch) {
    if (!p.an) continue;
    p.x += p.vx * dt; p.y += p.vy * dt; p.r += 16 * dt; p.vx *= 0.96f;
    int y = (int)p.y + cam;
    if (p.r > 36 || y - p.r > LCD_H) { p.an = false; continue; }
    uint8_t g = 235 - (uint8_t)(p.r * 3.5f);
    tft.fillCircle((int)p.x, y, (int)p.r, rgb565(g, g, g + 6));
  }
}

// Ein Bild des Raketenstarts, t = Zeit seit dem Start der Spielerei
static void animStartBild(uint32_t t) {
  float dt = animFrame && t > animFrame ? min(0.1f, (t - animFrame) / 1000.0f) : 0.03f;
  animFrame = t;
  const int TIP0 = BODEN_Y - 4 - RAK_H;    // Spitze, solange sie auf der Rampe steht
  if (t < ANIM_EIN_COUNT_MS) {             // Countdown 5 .. 1
    int n = 5 - (int)(t / 1000);
    uint32_t s = t % 1000;
    int arm = t < 3500 ? 37 : max(0, 37 - (int)(t - 3500) / 30);
    int flamme = 0;
    if (n == 1) {                          // Triebwerk kommt
      flamme = 6 + (int)s / 35 + animZ(10);
      if (animZ(2)) rauchNeu(MITTE_X + animZ(30) - 15, BODEN_Y - 2, (animZ(2) ? 1 : -1) * (25 + animZ(40)), -6, 5);
    }
    animHimmel(0);
    animSterne(0, 0, t);
    rauchZeichnen(0, dt);
    animRampe(0, arm);
    animRakete(MITTE_X, TIP0 + (n == 1 ? animZ(3) - 1 : 0), flamme);
    uint16_t farbe = n <= 2 ? ST77XX_RED : n == 3 ? ST77XX_YELLOW : ST77XX_GREEN;
    uint8_t g = 200 - s / 5;               // Ring um die Ziffer laeuft auseinander
    for (int k = 0; k < 3; k++) tft.drawCircle(MITTE_X, 64, 40 + s / 10 + k, rgb565(g, g, g));
    char z[4];
    snprintf(z, sizeof(z), "%d", n);
    textMitte(z, MITTE_X, 94, &FreeSansBold24pt7b, farbe, 2);
    if (n != animZahl) { animZahl = n; lichtWert = n * 2; }
    return;
  }
  uint32_t f = t - ANIM_EIN_COUNT_MS;
  if (animPhase == 0) { animPhase = 1; lichtStartSeit = millis(); }
  const uint32_t RAUS = ANIM_ZUEND_MS + ANIM_STEIG_MS, BLITZ = RAUS + ANIM_RAUS_MS;
  if (f >= BLITZ) {                        // weisser Blitz, blendet aus
    uint8_t g = 255 - (uint8_t)min(255UL, (unsigned long)(f - BLITZ) * 255UL / ANIM_BLITZ_MS);
    tft.fillScreen(rgb565(g, g, g));
    return;
  }
  float st = f > ANIM_ZUEND_MS ? (min(f, RAUS) - ANIM_ZUEND_MS) / 1000.0f : 0.0f;
  float alt = 50.0f * st * st;             // Hoehe ueber der Rampe in Punkten
  float v = 100.0f * st;                   // Punkte je Sekunde
  const int FOLGE = TIP0 - 50;             // ab da fliegt die Kamera mit
  int cam = alt > FOLGE ? (int)(alt - FOLGE) : 0;
  int tip = TIP0 - (int)alt + cam;
  if (f > RAUS) { float r = (f - RAUS) / 1000.0f; tip -= (int)(700.0f * r * r + 150.0f * r); }
  int wackel = f < 2400 ? (int)(4 * (1.0f - f / 2400.0f)) : 0;
  int dx = wackel ? animZ(2 * wackel + 1) - wackel : 0;
  // Rauch an der Duese: am Boden breit, spaeter eine Spur
  float duese = TIP0 - alt + RAK_H;
  if (f < RAUS)
    for (int k = 0; k < 2; k++) {
      if (alt < 30) rauchNeu(MITTE_X + animZ(24) - 12, duese, (animZ(2) ? 1 : -1) * (50 + animZ(90)), -10 - animZ(15), 6);
      else          rauchNeu(MITTE_X + animZ(10) - 5, duese + 6, animZ(30) - 15, 30, 5);
    }
  animHimmel(cam);
  animSterne(cam, min(40, (int)(v / 25)), t);
  rauchZeichnen(cam, dt);
  animRampe(cam, 0);
  animRakete(MITTE_X + dx, tip, (f < RAUS ? 40 : 55) + animZ(f < ANIM_ZUEND_MS ? 20 : 35));
  if (f < 1500 && (f / 150) % 2 == 0)      // START! blinkt
    textMitte("START!", MITTE_X, 50, &FreeSansBold24pt7b, ST77XX_YELLOW);
}

// Schloss; hub sagt, wie weit der Buegel noch offen steht (0 = zu). Der
// Buegel entsteht aus zwei Kreisen (Ring), von dem die untere Haelfte
// weggeschnitten wird - gezeichnete Boegen reissen bei diesem Radius auf.
#define SCHLOSS_BY   198                   // Oberkante des Koerpers
#define SCHLOSS_AUF  28                    // Hub des offenen Buegels
static void animSchloss(int hub) {
  const int cx = MITTE_X, by = SCHLOSS_BY;
  tft.fillRect(cx - 38, by - 80, 76, 80, ST77XX_BLACK);   // alten Buegel weg
  int oy = by - 16 - hub;                                 // Mitte des Bogens
  tft.fillCircle(cx, oy, 34, C_MUTED);
  tft.fillCircle(cx, oy, 26, ST77XX_BLACK);
  tft.fillRect(cx - 36, oy, 73, 40, ST77XX_BLACK);        // untere Haelfte weg
  int lang = by - oy + 4;
  tft.fillRect(cx - 34, oy, 8, lang, C_MUTED);            // links sitzt der Buegel fest
  // Rechts endet er frueher, solange offen: genau dort sieht man, dass das
  // Schloss offen steht. Erst beim Zufahren waechst das Bein in den Koerper.
  if (lang - hub > 0) tft.fillRect(cx + 27, oy, 8, lang - hub, C_MUTED);
  tft.fillRoundRect(cx - 48, by, 97, 72, 12, C_VOL_FG);
  tft.fillCircle(cx, by + 28, 8, ST77XX_BLACK);
  tft.fillRect(cx - 4, by + 28, 9, 20, ST77XX_BLACK);
}

// Countdown beim Ausschalten: Ueberschrift, grosse Ziffer, darunter das Schloss.
#define ZIFFER_Y      112                  // Grundlinie der Ziffer
static void animCountdown(int n, bool ein) {
  tft.fillRect(0, 0, LCD_B, ZIFFER_Y + 4, ST77XX_BLACK);   // nur Kopf und Ziffer
  textMitte(ein ? "START IN" : "ENDE IN", MITTE_X, 32, &FreeSansBold12pt7b, C_MUTED);
  char z[4];
  snprintf(z, sizeof(z), "%d", n);
  textMitte(z, MITTE_X, ZIFFER_Y, &FreeSansBold24pt7b, n <= 3 ? ST77XX_RED : ST77XX_GREEN, 2);
  lichtWert = n;

  if (!ein) animSchloss(SCHLOSS_AUF);      // steht offen, bis der Countdown endet
}

// Bild klappt zusammen: erst auf einen hellen Strich, dann auf einen Punkt.
static void animRoehre(uint32_t f) {
  const int my = LCD_H / 2;
  float p = (float)f / (float)ANIM_ROEHRE_MS;
  if (p < 0.55f) {
    int h = (int)(LCD_H * (1.0f - p / 0.55f)) + 4;
    tft.fillRect(0, 0, LCD_B, my - h / 2, ST77XX_BLACK);
    tft.fillRect(0, my + h / 2, LCD_B, LCD_H - (my + h / 2), ST77XX_BLACK);
    tft.fillRect(0, my - h / 2, LCD_B, h, ST77XX_WHITE);
    return;
  }
  tft.fillRect(0, 0, LCD_B, LCD_H, ST77XX_BLACK);
  if (p < 0.85f) {
    int w = (int)(LCD_B * (1.0f - (p - 0.55f) / 0.30f)) + 8;
    tft.fillRect(MITTE_X - w / 2, my - 2, w, 5, ST77XX_WHITE);
  } else {
    tft.fillCircle(MITTE_X, my, 3, p < 0.95f ? ST77XX_WHITE : C_MUTED);
  }
}

// Ende der Spielerei: einschalten laesst den Player kommen, ausschalten
// macht dunkel. Wird auch beim Abkuerzen (Taste, Touch) benutzt.
static void animSofortEnde() {
  if (animModus == ANIM_KEINE) return;
  bool ein = (animModus == ANIM_EIN);
  animModus = ANIM_KEINE;
  animPhase = 0;
  if (ein) {
    if (audioTrack == TON_START) audioStop();   // abgekuerzt: Ton mit weg
    anzeige = ANZ_IDLE;                    // erzwingt vollen Neuaufbau
    zeigePlayer();
    // Liegt schon eine Karte auf, gilt sie jetzt (waehrend des Starts zaehlt keine)
    if (nfcLiegtAuf && !debugAn) nfcKarte();
    else spielWieder(true);                // sonst die letzte Taetigkeit
  } else {
    if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
    anzeige = ANZ_PLAYER;                  // damit displayAus wirklich abschaltet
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
  animFrame = 0;
  animZufall = esp_random() | 1;
  for (auto &p : rauch) p.an = false;
  anzeige   = ANZ_ANIM;
  tft.fillScreen(ST77XX_BLACK);
  if (wecken) blkBlende(BLK_HELL);
}

static void animUpdate() {
  if (animModus == ANIM_KEINE) return;
  uint32_t t   = millis() - animSeit;
  bool     ein = (animModus == ANIM_EIN);

  if (ein) {                               // Raketenstart, jedes Bild neu
    if (t >= ANIM_EIN_COUNT_MS + ANIM_RAKETE_MS) { animSofortEnde(); return; }
    animStartBild(t);
    return;
  }

  if (t < ANIM_COUNT_MS) {                 // Countdown, eine Ziffer je Sekunde
    int n = 10 - (int)(t / 1000);
    if (n != animZahl) { animZahl = n; animCountdown(n, ein); }
    return;
  }

  uint32_t f = t - ANIM_COUNT_MS;

  if (animPhase < 2 && f < ANIM_SCHLOSS_MS) {   // Buegel faellt zu und rastet ein
    if (animPhase == 0) { animPhase = 1; tft.fillRect(0, 0, LCD_B, ZIFFER_Y + 4, ST77XX_BLACK); }
    int hub = SCHLOSS_AUF - (int)((float)SCHLOSS_AUF * f / (float)(ANIM_SCHLOSS_MS - 600));
    if (hub < 0) hub = 0;
    if (hub != animHub) { animHub = hub; animSchloss(hub); }
    return;
  }

  if (animPhase < 2) { animPhase = 2; animSeit = millis() - ANIM_COUNT_MS; f = 0; }
  if (f >= ANIM_ROEHRE_MS) { animSofortEnde(); return; }
  animRoehre(f);
}

// ---------------------------------------------------------------- Spiele
// Das Bild zu den Tastenspielen aus licht.h: drei Kreise zeigen dieselben
// Farben wie der Ring, darueber steht die Laenge der Folge. Ohne Start macht
// der Ring alles nach, was man drueckt; das Dreieck startet das Merkspiel.
// Die Musik macht solange Pause, weil Gruen und Rot gerade nicht laut und
// leise sind.
#define SPIEL_KREIS_Y  142
static const int16_t SPIEL_X[3] = { 56, MITTE_X, 184 };          // Gruen, Weiss, Rot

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
    snprintf(z, sizeof(z), "Rekord %d", spielBest);
    textMitte(z, MITTE_X, 104, &FreeSansBold9pt7b, C_VOL_FG);
  }
}

static void spielFuss() {
  const char *t = spielPhase == Merkspiel::VOR || spielPhase == Merkspiel::ZEIGEN ? "Schau!"
                  : spielPhase == Merkspiel::EINGABE                              ? "Du!"
                  : spielPhase == Merkspiel::RICHTIG                              ? "Super!"
                  : spielPhase == Merkspiel::FALSCH                               ? "Oh!"
                                                                                  : "";
  tft.fillRect(0, SPIEL_KREIS_Y + 30, LCD_B, KACHEL_Y - SPIEL_KREIS_Y - 30, ST77XX_BLACK);
  textMitte(t, MITTE_X, 204, &FreeSansBold12pt7b, C_MUTED);

  // rechts: starten oder abbrechen
  const int cx = 170, cy = KACHEL_MY;
  kachelLeer(113, 115);
  if (spielPhase == Merkspiel::AUS) tft.fillTriangle(cx - 10, cy - 16, cx - 10, cy + 16, cx + 16, cy, ST77XX_GREEN);
  else                              tft.fillRoundRect(cx - 13, cy - 13, 27, 27, 3, ST77XX_RED);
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
  // links: zurueck zur Musik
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
  if (y < KACHEL_Y - 12) return;
  if (x < 111)                           { musikMerken(); zeigePlayer(); }
  else if (spielPhase == Merkspiel::AUS) merkStart = true;
  else                                   merkStopp = true;
}

// ------------------------------------------------------------ Autorennen
// Zwei bis vier Spuren, das rote Auto unten faehrt nur hin und her: Gruen =
// links, Rot = rechts, Bild links oder rechts antippen geht auch. Von oben
// kommen langsamere Autos, mit der Zeit wird alles schneller. Jedes ueberholte
// Auto zaehlt, der Rekord bleibt im NVS. Die Rennkarte startet und beendet
// das Rennen, abnehmen oder der Metalltaster kurz fuehren auch zur Musik zurueck.
// Draengeln: wer beim Spurwechsel ein Auto von der Seite erwischt, schiebt es
// eine Spur weiter, aus der aeusseren Spur ins Gras (zaehlt doppelt). Steht
// dort schon eins, wird es mitgeschoben. Wer von hinten auffaehrt, verliert
// eins seiner drei Autos, das andere rauscht zur Seite weg; danach blinkt das
// eigene Auto kurz und raeumt in der Zeit nur ab. Nach dem dritten ist Schluss.
// Bei jedem Unfall steht kurz der Stern, beim letzten bleibt er stehen.
// Liegt ein Auto im Gras oder ist man aufgefahren, kommt fuer 5 s die Polizei
// (nach dem Auffahren erst, wenn der Rums verklungen ist): man faehrt weiter vorn,
// sie lenkt hinterher und rueckt auf, solange sie in derselben Spur ist.
// Holt sie einen ein, kostet das auch ein Auto. Also Spur wechseln.
//
// Strecke: die Strasse liegt auf vier festen Plaetzen (rnSpurX), benutzt sind
// davon zwei bis vier nebeneinander. Alle paar Sekunden kommt von oben ein
// neues Stueck Strasse (rnNeu), je Seite faellt hoechstens eine Spur weg oder
// kommt eine dazu. Dazwischen liegt der Keil: unten an rnKeilY hat die Strasse
// noch die alte Breite, RN_KEIL weiter oben die neue. Faellt eine Spur weg,
// kommen vorher Schilder und gelbe Pfeile, und auf ihr kommt kein Auto mehr.
// Wer trotzdem dort bleibt, wird kurz vor dem Ende von selbst hinueber gelenkt;
// daneben ist dann Platz (rnGegnerDarf), und kosten kann ihn das nichts.
// Alle RN_UMG_PUNKTE Punkte wechselt mit dem Stueck auch die Umgebung.
// Blinker: das eigene Auto blinkt bei jedem Spurwechsel. Nach RN_WECHSLER_AB
// blinken auch andere und wechseln dann selbst. Vor die eigene Nase zieht nur
// eins, wenn danach noch Zeit zum Ausweichen bleibt.
//
// Einsammeln: Stern = Punkte, kleines Auto = eins mehr, Schild wandert neben
// die Zahl. Weiss zuendet den Schild (RN_SCHUTZ_MS lang kostet nichts); ohne
// Schild hupt Weiss, dann macht das Auto davor Platz, wenn neben ihm frei ist.
// Gruen und Rot zusammen: Sprung ueber alles, was da faehrt, danach laedt er
// RN_SPRUNG_PAUSE lang (Pfeil neben der Zahl). Rampen werfen einen auch so hoch,
// Pfuetzen spritzen. Knapp vor einem Auto ausgeschert bringt einen Punkt extra.
// Laster und Bus sind laenger. Fehlt ein Auto, raucht das eigene, fehlen zwei,
// raucht es stark.
// Wetter: klar, Regen, Schnee oder Nebel, je nach Umgebung. Im Nebel ist oben
// ein fester Streifen zu, darunter wird gar nicht erst gemalt (tft.kappe). Jede
// Umgebung gibt es auch bei Nacht, dann mit Scheinwerfern.
//
// Gezeichnet wird nur, was sich bewegt (Mittelstreifen, Randsteine, Keil,
// Dinge am Rand, Autos, die Zahl oben), sonst schafft das Display keine 30
// Bilder je Sekunde.
#define RN_SPUREN      4             // Plaetze nebeneinander
#define RN_SPUR_A      28            // linker Rand des ersten Platzes
#define RN_SPUR_B      46            // Breite einer Spur
#define RN_STEIN_B     6             // Randstein, liegt aussen neben dem Asphalt
#define RN_AUTO_B      30
#define RN_AUTO_H      48
#define RN_ICH_Y       212           // Oberkante des eigenen Autos
#define RN_STRICH_L    26            // Mittelstreifen: Strich und Luecke
#define RN_STEIN_L     14            // Randstein: Laenge einer Farbe
#define RN_MUSTER      364           // kleinstes gemeinsames Vielfaches beider Perioden
#define RN_GEGNER_N    8
#define RN_DING_N      8             // Baeume, Haeuser, Schilder ... am Rand
#define RN_TEMPO0      90.0f         // Punkte je Sekunde am Anfang ...
#define RN_TEMPO_PLUS  3.0f          // ... je Sekunde schneller ...
#define RN_TEMPO_MAX   360.0f        // ... bis hierhin
#define RN_GEGNER_V    0.7f          // die anderen kommen so schnell entgegen
#define RN_LENK_V      520.0f        // seitlich, Punkte je Sekunde
#define RN_BILD_MS     25
#define RN_ZAEHL_MS    3000
#define RN_BUMM_MS     1100          // so lange nach dem Unfall nichts annehmen
#define RN_LEBEN       3             // so viele Autos hat man
#define RN_SCHUB_V     420.0f        // weggeschobenes Auto, seitlich, Punkte je Sekunde
#define RN_RAUSCH_V    640.0f        // aufgefahren: es rauscht zur Seite weg
#define RN_GRAS_X      20            // so weit neben der Strasse bleibt ein Auto im Gras liegen
#define RN_BLINK_MS    1200          // nach dem Auffahren blinken, so lange kostet nichts
#define RN_BLITZ_MS    500           // so lange steht der Stern nach einem Unfall, der nicht der letzte war
#define RN_POL_WARTE   900           // nach einem Unfall kommt die Polizei erst nach dem Rums
#define RN_POL_MS      5000          // so lange verfolgt einen die Polizei
#define RN_POL_VOR     76            // dabei faehrt man so viel weiter vorn
#define RN_POL_Y       220           // dort faehrt die Polizei hinterher
#define RN_POL_LENK_V  110.0f        // sie lenkt langsamer als man selbst ...
#define RN_POL_NAH_V   22.0f         // ... und rueckt in derselben Spur so schnell auf
#define RN_KEIL        60            // so lang ist der Uebergang zur neuen Breite
#define RN_ANSAGE      480           // so weit vorher steht ein neues Stueck fest
#define RN_FREI        70            // so weit vor dem Keil muss man die Spur verlassen haben
#define RN_SCHON_MS    500           // nach dem Hinueberlenken kostet nichts
#define RN_STUECK_MS   7000          // ein Stueck Strasse dauert so lange, dazu bis zu 5 s
#define RN_UMG_PUNKTE  15            // so viele Punkte je Umgebung (Tunnel und Bruecke kuerzer)
#define RN_PFEIL_B     26
#define RN_PFEIL_H     30
#define RN_BLINKER_MS  840           // eigener Blinker: dreimal an
#define RN_BLINKER_T   140
#define RN_WECHSLER_AB 20.0f         // ab dieser Sekunde wechseln auch andere die Spur
#define RN_WARN_MS     800           // so lange blinken sie vorher
#define RN_WECHSEL_V   200.0f        // so schnell ziehen sie hinueber
#define RN_KEGEL_L     56            // Scheinwerfer bei Nacht und im Tunnel
#define RN_LASTER_H    76            // Laster und Bus
#define RN_LASTER_AB   10.0f         // ab dieser Sekunde kommen welche
#define RN_PAAR_MS     150           // Gruen und Rot so kurz nacheinander = zusammen
#define RN_SPRUNG_MS   700           // so lange in der Luft (laenger, solange unten ein Auto ist)
#define RN_RAMPE_MS    1000
#define RN_SPRUNG_MAX  2600
#define RN_SPRUNG_PAUSE 4000         // danach laden
#define RN_SPRUNG_H    12            // so hoch, in Punkten
#define RN_KNAPP       30            // so nah am Vordermann ausgeschert gibt einen Punkt
#define RN_TEIL_N      24            // Rauch, Spritzer, Regen, Schneeflocken
#define RN_REGEN_N     8
#define RN_FLOCKEN_N   9
#define RN_NEBEL_H     36            // so weit herunter reicht der Nebel, dazu die Wolkenkante
#define RN_NEBEL_K     9

enum RennPhase : uint8_t { RN_BEREIT, RN_ZAEHLEN, RN_FAHREN, RN_UNFALL };
enum RnUmgebung : uint8_t { RN_WIESE, RN_STADT, RN_WUESTE, RN_SCHNEE, RN_STRAND, RN_NACHT, RN_BRUECKE, RN_TUNNEL, RN_UMG_N };
enum RnDingArt : uint8_t { RD_BAUM, RD_KUH, RD_HAUS, RD_HOCHHAUS, RD_VILLA, RD_KAKTUS, RD_FELS, RD_TANNE, RD_SCHNEEMANN,
                           RD_PALME, RD_SCHIRM, RD_BOOT, RD_WELLE, RD_LAMPE, RD_SCHILD, RD_N };
struct RnFarben { uint16_t links, rechts, asphalt, strich, stein1, stein2; bool dunkel; };
// eine Strecke: benutzte Plaetze von ... bis (beide mit), Umgebung, Tag oder Nacht
struct RnStrecke { uint8_t von, bis, umg; bool nacht; };
// schub: rutscht gerade seitlich nach zielX; raus: verlaesst die Strasse oder liegt im Gras;
// will: moechte die Spur wechseln (-1, 1); blink: blinkt dorthin; zieht: faehrt gerade hinueber;
// extra: Punkt fuer knapp oder Sprung schon bekommen; lang: Laenge
struct RnAuto  { bool da, gezaehlt, schub, raus, zieht, extra; int8_t will, blink; uint8_t farbe, lang; float x, y, zielX, vs;
                 uint32_t blinkSeit; int16_t gx, gy; bool gemalt; };
struct RnDing  { bool da, gemalt, nacht; uint8_t art, bunt, umg; int16_t x, y, gy; };   // x, y = Mitte
static RnAuto    rnGegner[RN_GEGNER_N];
static RnDing    rnDing[RN_DING_N];
static RnStrecke rnAlt = { 0, 2, RN_WIESE, false }, rnNeu = { 0, 2, RN_WIESE, false };
static bool      rnWechsel = false;              // das neue Stueck steht fest oder ist im Bild
static int16_t   rnKeilY = 0, rnBisDing = 0;     // Unterkante des Keils; Weg bis zum naechsten Ding
static uint32_t  rnStueckAb = 0, rnSchonBis = 0;
static uint16_t  rnUmgPunkte = 0;                // Punkte beim letzten Umgebungswechsel
static uint8_t   rnUmgVor = RN_WIESE;            // die Umgebung davor, kommt nicht gleich wieder
static uint8_t   rnPhase = RN_BEREIT, rnSpur = 1, rnZahl = 0, rnLeben = RN_LEBEN;
static float     rnIchX = 97, rnIchY = RN_ICH_Y, rnWeg = 0, rnTempo = RN_TEMPO0, rnBisNeu = 0;
static float     rnPolX = 120, rnPolY = LCD_H;
static int16_t   rnIchGx = -1, rnIchGy = RN_ICH_Y, rnPolGx = 0, rnPolGy = 0, rnKegelGx = 0, rnKegelGy = 0;
static uint16_t  rnPunkte = 0, rnRekord = 0;
static uint32_t  rnSeit = 0, rnBild = 0, rnFahrSeit = 0, rnBlinkBis = 0, rnPolBis = 0;
static uint32_t  rnBlitzBis = 0, rnPolAb = 0;    // Stern am Unfallort bis ..., Polizei kommt ab ... (0 = nicht)
static int16_t   rnBlitzX = 0, rnBlitzY = 0;
static bool      rnTafelDa = false, rnNeuRekord = false, rnIchGemalt = false, rnPolDa = false, rnPolGemalt = false;
static int16_t   rnBlitzGx = 0, rnBlitzGy = 0;   // dort ist der Stern gerade gemalt
static bool      rnBlitzGemalt = false, rnKegelGemalt = false, rnZwang = false;   // Zwang: wird hinueber gelenkt
static int8_t    rnBlinker = 0;                  // eigener Blinker: Seite, 0 = aus
static uint32_t  rnBlinkerSeit = 0;
// Sprung: in der Luft bis rnSprungBis (0 = am Boden), der naechste geht ab rnSprungAb
static uint32_t  rnSprungSeit = 0, rnSprungBis = 0, rnSprungAb = 0, rnLenkSeit = 0, rnGelbBis = 0;
static int8_t    rnLenkWohin = 0;                // letzter Tastendruck: Seite
static bool      rnKnapp = false;                // knapp ausgeschert, der Punkt kommt nach dem Spurwechsel
static struct { int16_t x, y, b, h; } rnKasten;  // so gross ist das eigene Auto gerade gemalt
enum RnWetter : uint8_t { RW_KLAR, RW_REGEN, RW_SCHNEE, RW_NEBEL };
static uint8_t   rnWetter = RW_KLAR;
static bool      rnWetterOffen = false, rnNebelDa = false;   // Wetterwechsel faellig; Nebelstreifen ist gemalt

static uint16_t rnFarbe(uint8_t i) {
  static const uint8_t F[][3] = { {40, 110, 235}, {250, 205, 30}, {40, 185, 80}, {250, 135, 20},
                                  {150, 70, 205}, {235, 235, 240}, {80, 200, 240}, {240, 110, 170} };
  if (i >= sizeof(F) / 3) return rgb565(230, 30, 35);      // das eigene Auto
  return rgb565(F[i][0], F[i][1], F[i][2]);
}

// Farbe bei Nacht: dunkler und blaeulich
static uint16_t rnNachtFarbe(int r, int g, int b) { return rgb565(r * 34 / 100, g * 38 / 100, b * 48 / 100 + 14); }
static uint16_t rnNachtFarbe(uint16_t c) { return rnNachtFarbe((c >> 11) << 3, (c >> 5 & 63) << 2, (c & 31) << 3); }

static const RnFarben &rnFarben(uint8_t umg, bool nacht) {
  static const RnFarben F[RN_UMG_N] = {
    // links, rechts, Asphalt, Strich, Randstein zweifarbig, dunkel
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

// ---- Strecke: welche Spur gibt es wo
static int  rnSpurX(int k) { return RN_SPUR_A + RN_SPUR_B / 2 + k * RN_SPUR_B; }
static int  rnSpurVon(float x) { return constrain(((int)x - RN_SPUR_A) / RN_SPUR_B, 0, RN_SPUREN - 1); }
static bool rnDrin(const RnStrecke &s, int k) { return k >= s.von && k <= s.bis; }
static int  rnRand(const RnStrecke &s, bool rechts) { return RN_SPUR_A + RN_SPUR_B * (rechts ? s.bis + 1 : s.von); }

// Asphaltkante in Bildzeile y, im Keil schraeg (in Stufen von 2 Zeilen)
static int rnKante(bool rechts, int y) {
  int a = rnRand(rnAlt, rechts), oben = rnKeilY - RN_KEIL;
  if (!rnWechsel || y >= rnKeilY) return a;
  int n = rnRand(rnNeu, rechts);
  if (y < oben) return n;
  return n + (a - n) * ((y - oben) / 2 * 2) / RN_KEIL;
}

// Gibt es Spur k fuer ein Auto mit der Oberkante y? vor: so viel Platz braucht es bis zum Keil
static bool rnGibt(int k, float y, int vor = 0, int lang = RN_AUTO_H) {
  if (!rnWechsel) return rnDrin(rnAlt, k);
  bool a = rnDrin(rnAlt, k), n = rnDrin(rnNeu, k);
  if (a && n) return true;
  if (a) return y - vor > rnKeilY;
  return n && y + lang <= rnKeilY - RN_KEIL;
}

// Darf ein anderes Auto bei y auf Spur k (weiter)fahren? Auf einer wegfallenden Spur
// nur, wenn es aus dem Bild ist, bevor der Keil es einholt. Auf der Spur daneben
// bleibt frei, wo man hinueber gelenkt wird: neben einem und ein Stueck davor.
static bool rnGegnerDarf(int k, float y, int lang) {
  if (!rnGibt(k, y, 0, lang)) return false;
  if (!rnWechsel) return true;
  if (!rnDrin(rnNeu, k)) return rnKeilY + (LCD_H - y) / RN_GEGNER_V < LCD_H - 60;
  bool daneben = (k == rnNeu.von && rnAlt.von < rnNeu.von) || (k == rnNeu.bis && rnAlt.bis > rnNeu.bis);
  if (!daneben) return true;
  for (int ich = RN_ICH_Y; ich >= RN_ICH_Y - RN_POL_VOR; ich -= RN_POL_VOR) {   // auch weiter vorn, vor der Polizei
    float dann = y + RN_GEGNER_V * (ich - RN_FREI - rnKeilY);                   // dort ist es beim Hinueberlenken
    if (dann > ich - lang - 10 - 0.7f * RN_GEGNER_V * rnTempo && dann < ich + RN_AUTO_H + 12) return false;
  }
  return true;
}

// ---- Strasse malen
// Zeilen y bis y1 (ohne), alle mit derselben Kante, zwischen x und x1
static void rnZeilen(int x, int x1, int y, int y1) {
  bool neu = rnWechsel && y < rnKeilY - RN_KEIL, keil = rnWechsel && !neu && y < rnKeilY;
  uint8_t umg = neu ? rnNeu.umg : rnAlt.umg;
  const RnFarben &f = rnFarben(umg, neu ? rnNeu.nacht : rnAlt.nacht);
  const int l = rnKante(false, y), r = rnKante(true, y), weg = (int)rnWeg;
  auto flaeche = [&](int a, int e, uint16_t c) {
    a = max(a, x);
    e = min(e, x1);
    if (a < e) tft.fillRect(a, y, e - a, y1 - y, c);
  };
  auto muster = [&](int a, int e, int L, uint16_t c1, uint16_t c2) {   // laeuft mit nach unten
    a = max(a, x);
    e = min(e, x1);
    if (a >= e) return;
    const int P = 2 * L, o = weg % P;
    for (int yy = y; yy < y1;) {
      int s = ((yy - o) % P + P) % P;
      bool an = s < L;
      int bis = min(y1, yy + (an ? L - s : P - s));
      tft.fillRect(a, yy, e - a, bis - yy, an ? c1 : c2);
      yy = bis;
    }
  };
  flaeche(0, l - RN_STEIN_B, f.links);
  muster(l - RN_STEIN_B, l, RN_STEIN_L, f.stein1, f.stein2);
  int a = l;                                               // Asphalt und Mittelstreifen
  for (int k = 1; k < RN_SPUREN; k++) {
    bool alt = rnDrin(rnAlt, k - 1) && rnDrin(rnAlt, k), nn = rnDrin(rnNeu, k - 1) && rnDrin(rnNeu, k);
    if (!(neu ? nn : keil ? alt && nn : alt)) continue;
    int s = RN_SPUR_A + k * RN_SPUR_B;
    flaeche(a, s - 2, f.asphalt);
    muster(s - 2, s + 2, RN_STRICH_L, f.strich, f.asphalt);
    a = s + 2;
  }
  flaeche(a, r, f.asphalt);
  muster(r, r + RN_STEIN_B, RN_STEIN_L, f.stein1, f.stein2);
  if (umg == RN_STRAND) {                                  // rechts Sand, Gischt, Meer
    flaeche(r + RN_STEIN_B, r + RN_STEIN_B + 6, f.links);
    flaeche(r + RN_STEIN_B + 6, r + RN_STEIN_B + 9, f.strich);
    flaeche(r + RN_STEIN_B + 9, LCD_B, f.rechts);
  } else flaeche(r + RN_STEIN_B, LCD_B, f.rechts);
}

// Hintergrund (Landschaft, Randsteine, Asphalt, Mittelstreifen) im Rechteck neu malen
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

// Alles, was auf der Strasse laeuft: Randsteine und Mittelstreifen eines Stuecks ...
static void rnStreifen(const RnStrecke &s, int y, int y1) {
  y = max(y, 0);
  if (y >= y1) return;
  rnGrund(rnRand(s, false) - RN_STEIN_B, y, RN_STEIN_B, y1 - y);
  rnGrund(rnRand(s, true), y, RN_STEIN_B, y1 - y);
  for (int k = s.von + 1; k <= s.bis; k++) rnGrund(RN_SPUR_A + k * RN_SPUR_B - 2, y, 4, y1 - y);
}

// ... und der Keil dazwischen, der gerade d Zeilen tiefer gerutscht ist
static void rnStrasse(int d) {
  if (!rnWechsel) { rnStreifen(rnAlt, 0, LCD_H); return; }
  const int oben = rnKeilY - RN_KEIL, y = max(0, oben - d), h = min((int)LCD_H, (int)rnKeilY) - y;
  rnStreifen(rnNeu, 0, min(oben, (int)LCD_H));
  rnStreifen(rnAlt, rnKeilY, LCD_H);
  if (h <= 0) return;
  if ((rnNeu.umg != rnAlt.umg || rnNeu.nacht != rnAlt.nacht) && oben > 0) rnGrund(0, y, LCD_B, oben - y);
  int la = rnRand(rnAlt, false), ln = rnRand(rnNeu, false), ra = rnRand(rnAlt, true), rn = rnRand(rnNeu, true);
  rnGrund(min(la, ln) - RN_STEIN_B, y, abs(la - ln) + RN_STEIN_B + 2, h);
  const int gischt = rnAlt.umg == RN_STRAND || rnNeu.umg == RN_STRAND ? 9 : 0;   // laeuft am Strand schraeg mit
  rnGrund(min(ra, rn) - 2, y, abs(ra - rn) + RN_STEIN_B + 2 + gischt, h);
  for (int k = 1; k < RN_SPUREN; k++)
    if (rnDrin(rnAlt, k - 1) && rnDrin(rnAlt, k) && rnDrin(rnNeu, k - 1) && rnDrin(rnNeu, k))
      rnGrund(RN_SPUR_A + k * RN_SPUR_B - 2, y, 4, h);
}

// Gelbe Pfeile auf der Spur, die wegfaellt: hier entlang (r = -1 nach links, 1 nach rechts)
static void rnPfeil(int x, int y, int r) {
  const uint16_t C = rgb565(255, 210, 0);
  int s = x - r * 7;                                       // Schaft, dann quer, dann die Spitze
  tft.fillRect(s - 3, y + 9, 6, 21, C);
  tft.fillRect(min(s - 3, s + r * 9), y + 9, 12, 6, C);
  tft.fillTriangle(x + r * 2, y + 1, x + r * 2, y + 23, x + r * 12, y + 12, C);
}
static void rnPfeile(int d, bool weg) {    // weg: die alten Stellen loeschen, sonst malen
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

// ---- Autos
static void rnBlinkerMalen(int l, int y, int lang, int blink) {
  const uint16_t OR = rgb565(255, 150, 0), HELL = rgb565(255, 235, 130);
  int b = blink < 0 ? l : l + RN_AUTO_B - 9;
  for (int k = 0; k < 2; k++) {
    int by = k ? y + lang - 9 : y;
    tft.fillRoundRect(b, by, 9, 9, 3, OR);
    tft.fillRect(b + 3, by + 3, 3, 3, HELL);
  }
}
// Auto von oben, x = Mitte, y = Oberkante, vorn ist oben; blink: -1 links, 1 rechts, 0 aus
static void rnAuto(int x, int y, uint16_t farbe, bool ich, int blink = 0) {
  const uint16_t RAD = 0x18E3, SCHEIBE = rgb565(40, 60, 90), LICHT = rgb565(255, 235, 120), RUECK = rgb565(170, 0, 0);
  const int l = x - RN_AUTO_B / 2, r = l + RN_AUTO_B - 5;
  tft.fillRoundRect(l, y + 7, 5, 11, 2, RAD);
  tft.fillRoundRect(r, y + 7, 5, 11, 2, RAD);
  tft.fillRoundRect(l, y + RN_AUTO_H - 17, 5, 11, 2, RAD);
  tft.fillRoundRect(r, y + RN_AUTO_H - 17, 5, 11, 2, RAD);
  tft.fillRoundRect(l + 2, y, RN_AUTO_B - 4, RN_AUTO_H, 8, farbe);
  tft.fillRoundRect(l + 6, y + 12, RN_AUTO_B - 12, 9, 3, SCHEIBE);              // vorn
  tft.fillRoundRect(l + 7, y + RN_AUTO_H - 13, RN_AUTO_B - 14, 6, 2, SCHEIBE);  // hinten
  tft.fillRect(l + 5, y + 1, 5, 3, LICHT);
  tft.fillRect(r - 5, y + 1, 5, 3, LICHT);
  tft.fillRect(l + 6, y + RN_AUTO_H - 4, 5, 3, RUECK);
  tft.fillRect(r - 6, y + RN_AUTO_H - 4, 5, 3, RUECK);
  if (ich) {                                               // Rennstreifen
    tft.fillRect(x - 2, y + 3, 4, 8, ST77XX_WHITE);
    tft.fillRect(x - 2, y + 22, 4, 12, ST77XX_WHITE);
  }
  if (blink) rnBlinkerMalen(l, y, RN_AUTO_H, blink);
}
static void rnGegnerAuto(int x, int y, uint8_t farbe, int blink) { rnAuto(x, y, rnFarbe(farbe), false, blink); }

// Laster (Fahrerhaus und Kasten) oder Bus, je nach Farbe
static void rnLaster(int x, int y, uint8_t farbe, int blink) {
  const uint16_t RAD = 0x18E3, SCHEIBE = rgb565(40, 60, 90), LICHT = rgb565(255, 235, 120), RUECK = rgb565(170, 0, 0);
  const int l = x - RN_AUTO_B / 2, H = RN_LASTER_H;
  for (int k = 0; k < 3; k++) tft.fillRoundRect(l, y + (k ? 28 + k * 15 : 9), RN_AUTO_B, 11, 2, RAD);
  if (farbe % 2) {                                         // Bus
    tft.fillRoundRect(l + 1, y, RN_AUTO_B - 2, H, 6, rgb565(250, 195, 20));
    tft.fillRoundRect(l + 4, y + 5, RN_AUTO_B - 8, 8, 3, SCHEIBE);
    for (int k = 0; k < 3; k++) tft.fillRoundRect(l + 7, y + 20 + k * 16, RN_AUTO_B - 14, 11, 3, rgb565(255, 235, 150));
  } else {
    tft.fillRoundRect(l + 2, y, RN_AUTO_B - 4, 22, 6, rnFarbe(farbe));
    tft.fillRoundRect(l + 5, y + 6, RN_AUTO_B - 10, 8, 3, SCHEIBE);
    tft.fillRect(l + 1, y + 24, RN_AUTO_B - 2, H - 24, rgb565(225, 228, 235));
    tft.fillRect(l + 5, y + 30, RN_AUTO_B - 10, H - 38, rnFarbe(farbe));
  }
  tft.fillRect(l + 4, y + 1, 5, 3, LICHT);
  tft.fillRect(l + RN_AUTO_B - 9, y + 1, 5, 3, LICHT);
  tft.fillRect(l + 3, y + H - 4, 6, 3, RUECK);
  tft.fillRect(l + RN_AUTO_B - 9, y + H - 4, 6, 3, RUECK);
  if (blink) rnBlinkerMalen(l, y, H, blink);
}

// Polizei: weiss mit blauen Streifen, auf dem Dach blinkt es links und rechts im Wechsel
static void rnPolizeiMalen(int x, int y, bool links) {
  const uint16_t BLAU = rgb565(30, 90, 230), AN = rgb565(130, 200, 255), AUS = rgb565(15, 35, 110);
  rnAuto(x, y, rgb565(235, 235, 240), false);
  tft.fillRect(x - 11, y + 6, 22, 4, BLAU);
  tft.fillRect(x - 11, y + RN_AUTO_H - 5, 22, 3, BLAU);
  tft.fillRect(x - 10, y + 24, 9, 7, links ? AN : AUS);
  tft.fillRect(x + 1, y + 24, 9, 7, links ? AUS : AN);
}

static void rnBumm(int cx, int cy) {
  const uint16_t GELB = rgb565(255, 220, 40), ORANGE = rgb565(250, 120, 20);
  for (int k = 0; k < 8; k++) {
    float a = k * PI / 4, b = a + PI / 8, c = a - PI / 8;
    tft.fillTriangle(cx + 32 * cosf(a), cy + 32 * sinf(a), cx + 14 * cosf(b), cy + 14 * sinf(b),
                     cx + 14 * cosf(c), cy + 14 * sinf(c), GELB);
  }
  tft.fillCircle(cx, cy, 16, GELB);
  tft.fillCircle(cx, cy, 9, ORANGE);
}

// Scheinwerfer des eigenen Autos, wo es dunkel ist
static bool rnDunkel() {
  const RnStrecke &s = rnWechsel && rnIchY < rnKeilY - RN_KEIL ? rnNeu : rnAlt;
  return rnFarben(s.umg, s.nacht).dunkel;
}
static void rnKegel(int x, int y) {        // y = Oberkante des Autos
  const uint16_t C = rgb565(120, 116, 84);
  tft.fillTriangle(x - 8, y - 1, x + 8, y - 1, x - 17, y - RN_KEGEL_L, C);
  tft.fillTriangle(x + 8, y - 1, x - 17, y - RN_KEGEL_L, x + 17, y - RN_KEGEL_L, C);
}

// ---- Dinge am Strassenrand, Mitte x, y; so gross sind sie (halbe Breite, halbe Hoehe)
static const uint8_t RN_DING_MASS[RD_N][2] = {
  { 11, 11 }, { 11, 9 }, { 10, 13 }, { 10, 19 }, { 18, 16 }, { 9, 14 }, { 10, 8 }, { 11, 15 }, { 9, 15 },
  { 11, 14 }, { 10, 10 }, { 10, 12 }, { 9, 3 }, { 7, 7 }, { 11, 11 } };

static void rnDingMalen(const RnDing &g) {
  const int x = g.x, y = g.y;
  const bool nacht = g.nacht || g.umg == RN_NACHT, dunkler = g.nacht && g.art != RD_SCHILD;
  // bei Nacht alles dunkler, ausser Schildern, Lampen und Fenstern (hell)
  auto rgb565 = [dunkler](int rot, int gruen, int blau) { return dunkler ? rnNachtFarbe(rot, gruen, blau) : ::rgb565(rot, gruen, blau); };
  const uint16_t FENSTER = ::rgb565(255, 225, 90);
  const uint16_t W = rgb565(255, 255, 255), S = ST77XX_BLACK, BRAUN = rgb565(120, 75, 35);
  switch (g.art) {
    case RD_BAUM:
      tft.fillCircle(x, y, 11, rgb565(20, 95, 35));
      tft.fillCircle(x - 3, y - 3, 6, rgb565(70, 165, 70));
      break;
    case RD_KUH:
      tft.fillRect(x - 8, y + 3, 3, 6, S);
      tft.fillRect(x + 2, y + 3, 3, 6, S);
      tft.fillRoundRect(x - 10, y - 5, 16, 11, 4, W);
      tft.fillCircle(x - 6, y - 1, 3, S);
      tft.fillCircle(x + 1, y + 2, 2, S);
      tft.fillRoundRect(x + 4, y - 8, 7, 9, 3, W);
      tft.fillRect(x + 5, y - 2, 5, 3, rgb565(245, 150, 160));
      tft.fillRect(x + 7, y - 6, 2, 2, S);
      break;
    case RD_HAUS: {
      const uint16_t WAND[3] = { rgb565(250, 225, 150), rgb565(170, 215, 240), rgb565(245, 190, 180) };
      tft.fillRect(x - 8, y - 3, 17, 16, g.umg == RN_NACHT ? rgb565(60, 55, 85) : WAND[g.bunt % 3]);
      tft.fillTriangle(x - 10, y - 3, x + 10, y - 3, x, y - 13, g.umg == RN_NACHT ? rgb565(105, 40, 60) : rgb565(200, 50, 40));
      tft.fillRect(x - 6, y + 1, 6, 6, nacht ? FENSTER : rgb565(60, 110, 160));
      tft.fillRect(x + 2, y + 3, 5, 10, BRAUN);
      break;
    }
    case RD_HOCHHAUS: {
      const uint16_t WAND[3] = { rgb565(90, 120, 165), rgb565(185, 95, 75), rgb565(95, 135, 125) };
      tft.fillRect(x - 10, y - 19, 21, 39, WAND[g.bunt % 3]);
      for (int j = 0; j < 5; j++)
        for (int i = 0; i < 3; i++) tft.fillRect(x - 8 + i * 6, y - 16 + j * 7, 4, 4, nacht ? FENSTER : rgb565(255, 240, 170));
      break;
    }
    case RD_VILLA: {
      const uint16_t WAND[3] = { rgb565(250, 240, 215), rgb565(245, 205, 120), rgb565(190, 225, 190) };
      tft.fillRect(x - 15, y - 3, 31, 19, WAND[g.bunt % 3]);
      tft.fillTriangle(x - 18, y - 3, x + 18, y - 3, x, y - 16, rgb565(190, 55, 45));
      tft.fillRect(x - 12, y + 2, 7, 7, nacht ? FENSTER : rgb565(60, 110, 160));
      tft.fillRect(x + 6, y + 2, 7, 7, nacht ? FENSTER : rgb565(60, 110, 160));
      tft.fillRect(x - 3, y + 4, 7, 12, BRAUN);
      break;
    }
    case RD_KAKTUS: {
      const uint16_t G = rgb565(35, 135, 65);
      tft.fillRoundRect(x - 3, y - 14, 7, 29, 3, G);
      tft.fillRect(x - 8, y + 1, 6, 4, G);
      tft.fillRoundRect(x - 9, y - 7, 4, 12, 2, G);
      tft.fillRect(x + 3, y - 2, 6, 4, G);
      tft.fillRoundRect(x + 6, y - 10, 4, 12, 2, G);
      break;
    }
    case RD_FELS:
      tft.fillTriangle(x - 10, y + 7, x + 2, y + 7, x - 4, y - 7, rgb565(165, 95, 60));
      tft.fillTriangle(x - 4, y + 7, x + 10, y + 7, x + 4, y - 3, rgb565(135, 75, 50));
      break;
    case RD_TANNE: {
      const uint16_t G = g.umg == RN_NACHT ? rgb565(20, 78, 66) : rgb565(25, 110, 70);
      tft.fillRect(x - 2, y + 9, 5, 6, g.umg == RN_NACHT ? rgb565(50, 35, 30) : BRAUN);
      for (int k = 2; k >= 0; k--) {
        int o = y - 15 + k * 7, b = 6 + k * 2;
        tft.fillTriangle(x - b, o + 11, x + b, o + 11, x, o, G);
        if (g.umg == RN_SCHNEE) tft.fillTriangle(x - 3, o + 4, x + 3, o + 4, x, o, W);
      }
      break;
    }
    case RD_SCHNEEMANN: {
      const uint16_t RING = rgb565(120, 145, 185);
      tft.fillCircle(x, y + 7, 8, RING);
      tft.fillCircle(x, y + 7, 7, W);
      tft.fillCircle(x, y - 5, 6, RING);
      tft.fillCircle(x, y - 5, 5, W);
      tft.fillRect(x - 4, y - 15, 9, 6, S);
      tft.fillRect(x - 6, y - 10, 13, 2, S);
      tft.fillRect(x - 5, y, 11, 3, rgb565(220, 40, 40));
      tft.fillRect(x - 3, y - 6, 2, 2, S);
      tft.fillRect(x + 2, y - 6, 2, 2, S);
      tft.fillRect(x, y - 4, 4, 2, rgb565(250, 130, 20));
      break;
    }
    case RD_PALME: {
      const uint16_t G = rgb565(30, 150, 60), H = rgb565(80, 190, 70);
      tft.fillTriangle(x - 2, y - 6, x + 1, y - 6, x + 4, y + 14, BRAUN);
      tft.fillTriangle(x + 1, y - 6, x + 1, y + 14, x + 5, y + 14, BRAUN);
      tft.fillTriangle(x, y - 9, x, y - 5, x - 11, y - 1, G);
      tft.fillTriangle(x, y - 9, x, y - 5, x + 11, y - 1, G);
      tft.fillTriangle(x, y - 9, x - 2, y - 5, x - 10, y - 12, H);
      tft.fillTriangle(x, y - 9, x + 2, y - 5, x + 10, y - 12, H);
      tft.fillTriangle(x - 2, y - 7, x + 3, y - 7, x + 1, y - 14, G);
      tft.fillCircle(x, y - 5, 2, BRAUN);
      break;
    }
    case RD_SCHIRM: {
      const uint16_t C[3] = { rgb565(225, 45, 45), rgb565(35, 110, 220), rgb565(240, 130, 20) };
      tft.fillCircle(x, y, 10, C[g.bunt % 3]);
      tft.fillTriangle(x, y, x - 4, y - 9, x + 4, y - 9, W);
      tft.fillTriangle(x, y, x - 4, y + 9, x + 4, y + 9, W);
      tft.fillTriangle(x, y, x - 9, y - 4, x - 9, y + 4, W);
      tft.fillTriangle(x, y, x + 9, y - 4, x + 9, y + 4, W);
      tft.fillCircle(x, y, 2, S);
      break;
    }
    case RD_BOOT:
      tft.fillTriangle(x + 1, y - 12, x + 1, y + 3, x + 9, y + 3, W);
      tft.fillTriangle(x - 1, y - 9, x - 1, y + 3, x - 8, y + 3, g.bunt % 2 ? rgb565(250, 205, 30) : rgb565(240, 80, 60));
      tft.fillRect(x - 9, y + 5, 19, 3, BRAUN);
      tft.fillRect(x - 7, y + 8, 15, 4, BRAUN);
      break;
    case RD_WELLE:
      tft.fillTriangle(x - 9, y + 2, x, y + 2, x - 4, y - 3, rgb565(170, 220, 250));
      tft.fillTriangle(x, y + 2, x + 9, y + 2, x + 5, y - 2, rgb565(170, 220, 250));
      break;
    case RD_LAMPE:
      tft.fillCircle(x, y, 7, rgb565(130, 105, 50));
      tft.fillCircle(x, y, 4, rgb565(255, 225, 120));
      break;
    case RD_SCHILD:                                        // Achtung: hier wird es eng
      tft.fillTriangle(x - 11, y + 10, x + 11, y + 10, x, y - 11, rgb565(220, 30, 30));
      tft.fillTriangle(x - 7, y + 7, x + 7, y + 7, x, y - 5, W);
      tft.fillRect(x - 1, y - 2, 3, 5, S);
      tft.fillRect(x - 1, y + 4, 3, 2, S);
      break;
  }
}

// Was in der Umgebung am Rand steht; RD_N = Platz zu schmal, nichts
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

// Ein Ding bei y neben die Strasse stellen, art RD_N = was zur Umgebung passt.
// Geht nicht im Keil und nicht auf ein anderes, dann false.
static bool rnDingSetzen(int y, bool rechts, uint8_t art = RD_N) {
  const int oben = rnKeilY - RN_KEIL;
  if (rnWechsel && y + 20 >= oben && y - 20 < rnKeilY) return false;
  const RnStrecke &hier = rnWechsel && y < oben ? rnNeu : rnAlt;
  const uint8_t umg = hier.umg;
  int a = rechts ? rnKante(true, y) + RN_STEIN_B : 0, e = rechts ? LCD_B : rnKante(false, y) - RN_STEIN_B;
  if (rechts && umg == RN_STRAND && art == RD_N) a += 9;   // erst hinter der Gischt
  if (art == RD_N) art = rnDingWahl(umg, rechts, e - a >= 42);
  const int hb = RN_DING_MASS[art][0], hh = RN_DING_MASS[art][1];
  int x = (a + e) / 2 - (rechts ? 0 : 1);
  if (e - a > 2 * hb + 5 && art != RD_SCHILD) x = a + hb + 1 + esp_random() % (e - a - 2 * hb - 2);
  if (art == RD_SCHILD) x = rechts ? a + hb : e - hb - 1;  // Schilder stehen direkt an der Strasse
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

// Die breitere Seite bekommt mehr Dinge
static bool rnDingSeite(int y) {
  int l = rnKante(false, y), r = LCD_B - rnKante(true, y);
  return (int)(esp_random() % (l + r)) >= l;
}

static void rnDingWeg(RnDing &g, int y) {  // Hintergrund dort, wo es stand
  const int hb = RN_DING_MASS[g.art][0], hh = RN_DING_MASS[g.art][1];
  rnGrund(g.x - hb, y - hh, 2 * hb + 1, 2 * hh + 1);
  g.gemalt = false;
}

// ---- Rauch, Spritzer, Regen, Flocken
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
  // Rauch aus der Haube, je weniger Autos uebrig sind, desto mehr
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
    if (p.y > LCD_H) { p.x = esp_random() % LCD_B; p.y = -10; }   // oben wieder herein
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
static void rnTeileMalen(bool neu) {       // neu = false: noch einmal an derselben Stelle
  for (auto &p : rnTeil) {
    if (!p.da) continue;
    if (neu) { p.gx = (int)p.x; p.gy = (int)p.y; p.gr = (int)p.r; p.gemalt = true; }
    if (p.art == RT_REGEN) tft.fillRect(p.gx, p.gy, 2, 10, p.farbe);
    else tft.fillCircle(p.gx, p.gy, p.gr, p.farbe);
  }
}

// ---- Wetter
static void rnWetterWahl() {
  static const uint8_t W[RN_UMG_N][3] = {  // von hundert: Regen, Schnee, Nebel; der Rest ist klar
    { 30, 0, 20 }, { 35, 0, 20 }, { 0, 0, 0 }, { 0, 60, 15 }, { 35, 0, 0 }, { 25, 0, 25 }, { 35, 0, 25 }, { 0, 0, 0 } };
  const uint8_t *w = W[rnAlt.umg];
  int z = esp_random() % 100;
  rnWetter = z < w[0] ? RW_REGEN : z < w[0] + w[1] ? RW_SCHNEE : z < w[0] + w[1] + w[2] ? RW_NEBEL : RW_KLAR;
  if (rnWetter == RW_NEBEL && rnTempo > 230) rnWetter = RW_KLAR;   // sonst sieht man die anderen zu spaet
}
static uint16_t rnNebelFarbe() { return rnDunkel() ? rgb565(72, 78, 92) : rgb565(205, 210, 216); }
static void rnNebelKante() {               // Wolken unten am Streifen
  for (int x = 6; x < LCD_B; x += 19) tft.fillCircle(x, RN_NEBEL_H - 3, 8 + (x / 19) % 3, rnNebelFarbe());
}

// ---- Sachen auf der Strasse, mitten auf einer Spur: Stern = Punkte,
// Schild = zum Zuenden mit Weiss, kleines Auto = eins mehr (nur, wenn eins fehlt),
// Rampe = Sprung, Pfuetze = spritzt; die beiden bleiben liegen
#define RN_FUND_STERN  3             // so viele Punkte bringt ein Stern
#define RN_SCHUTZ_MS   6000          // so lange haelt der Schild
#define RN_HUPE_MS     2500          // so lange Pause zwischen zwei Mal hupen
#define RN_HUPE_WARN   300           // angehupt blinkt es nur kurz, dann macht es Platz
enum RnFundArt : uint8_t { RF_STERN, RF_SCHUTZ, RF_AUTO, RF_RAMPE, RF_PFUETZE, RF_N };
static const uint8_t RN_FUND_MASS[RF_N][2] = { { 11, 11 }, { 11, 11 }, { 11, 11 }, { 15, 13 }, { 16, 9 } };   // halbe Breite, halbe Hoehe
static bool     rnFundDa = false, rnFundGemalt = false, rnFundFertig = false;   // fertig: schon drueber gefahren
static uint8_t  rnFundArt = RF_STERN;
static int16_t  rnFundX = 0, rnFundY = 0, rnFundGy = 0;
static uint32_t rnFundAb = 0, rnSchutzBis = 0, rnHupeSeit = 0;
static bool     rnSchildHat = false, rnSchildGemalt = false;   // einer liegt bereit

static void rnFundMalen(uint8_t art, int x, int y) {
  if (art == RF_STERN) {
    const uint16_t GELB = rgb565(255, 215, 30);
    for (int k = 0; k < 5; k++) {
      float a = k * 2 * PI / 5 - PI / 2;
      tft.fillTriangle(x + 11 * cosf(a), y + 11 * sinf(a), x + 6 * cosf(a + 1.4f), y + 6 * sinf(a + 1.4f),
                       x + 6 * cosf(a - 1.4f), y + 6 * sinf(a - 1.4f), GELB);
    }
    tft.fillCircle(x, y, 5, GELB);
  } else if (art == RF_SCHUTZ) {
    const uint16_t BLAU = rgb565(30, 140, 245);
    tft.fillRoundRect(x - 10, y - 11, 21, 13, 3, ST77XX_WHITE);
    tft.fillTriangle(x - 10, y, x + 10, y, x, y + 11, ST77XX_WHITE);
    tft.fillRoundRect(x - 8, y - 9, 17, 11, 2, BLAU);
    tft.fillTriangle(x - 8, y, x + 8, y, x, y + 8, BLAU);
  } else if (art == RF_RAMPE) {
    tft.fillRect(x - 15, y - 13, 31, 27, rgb565(250, 130, 20));
    tft.fillRect(x - 15, y - 13, 31, 4, ST77XX_WHITE);
    for (int k = 0; k < 2; k++)                            // zwei Pfeile nach vorn
      tft.fillTriangle(x - 10, y + 1 + k * 11, x + 10, y + 1 + k * 11, x, y - 7 + k * 11, ST77XX_WHITE);
  } else if (art == RF_PFUETZE) {
    tft.fillRoundRect(x - 16, y - 6, 33, 14, 7, rgb565(90, 165, 225));
    tft.fillRoundRect(x - 9, y - 9, 21, 19, 8, rgb565(90, 165, 225));
    tft.fillRoundRect(x - 7, y - 5, 10, 3, 1, rgb565(200, 230, 255));
  } else {
    tft.fillCircle(x, y, 11, ST77XX_WHITE);
    tft.fillRoundRect(x - 5, y - 8, 11, 17, 3, rnFarbe(255));
    tft.fillRect(x - 3, y - 4, 7, 3, rgb565(40, 60, 90));
  }
}

// Tafel in der Mitte: vor dem Start Dreieck und Rekord, nach dem Unfall die Zahl
static void rnTafel(bool start) {
  char z[20];
  tft.fillRoundRect(44, 70, 152, 120, 18, ST77XX_BLACK);
  tft.drawRoundRect(44, 70, 152, 120, 18, ST77XX_WHITE);
  if (start) {
    tft.fillTriangle(104, 96, 104, 140, 142, 118, ST77XX_GREEN);
  } else {
    snprintf(z, sizeof(z), "%u", rnPunkte);
    textMitte(z, MITTE_X, 130, &FreeSansBold24pt7b, ST77XX_WHITE);
  }
  if (!start && rnNeuRekord) textMitte("Rekord!", MITTE_X, 170, &FreeSansBold12pt7b, rgb565(255, 220, 40));
  else if (rnRekord) {
    snprintf(z, sizeof(z), "Rekord %u", rnRekord);
    textMitte(z, MITTE_X, 172, &FreeSansBold9pt7b, C_VOL_FG);
  }
  if (start) {                             // Weiss: hinueber zum Abrissspiel (burg.h)
    tft.fillRoundRect(74, 196, 92, 32, 12, ST77XX_BLACK);
    bgWechselBild(MITTE_X, 212, SPIEL_BURG);
  }
  rnTafelDa = true;
}

static void rnHud() {
  char z[8];
  const int16_t kappe = tft.kappe;
  tft.kappe = 0;                                           // die Zahl steht vor dem Nebel
  snprintf(z, sizeof(z), "%u", rnPunkte);
  tft.fillRoundRect(95, 6, 50, 44, 9, ST77XX_BLACK);
  textMitte(z, MITTE_X, 29, &FreeSansBold12pt7b, (int32_t)(rnGelbBis - millis()) > 0 ? rgb565(255, 220, 40) : ST77XX_WHITE);
  // Sprung: gruener Pfeil = bereit, grauer = laedt noch
  tft.fillRoundRect(62, 6, 29, 29, 9, ST77XX_BLACK);
  uint16_t pf = !rnSprungBis && (int32_t)(millis() - rnSprungAb) >= 0 ? ST77XX_GREEN : 0x4208;
  tft.fillTriangle(67, 20, 85, 20, 76, 10, pf);
  tft.fillRect(73, 20, 7, 10, pf);
  for (int i = 0; i < RN_LEBEN; i++)                       // die Autos, die man noch hat
    tft.fillRoundRect(MITTE_X - 18 + i * 14, 34, 8, 12, 2, i < rnLeben ? rnFarbe(255) : 0x4208);
  if (rnSchildHat) {                                       // liegt bereit: Weiss zuendet ihn
    tft.fillRoundRect(149, 6, 29, 29, 9, ST77XX_BLACK);
    rnFundMalen(RF_SCHUTZ, 163, 20);
  }
  rnSchildGemalt = rennSchild = rnSchildHat;
  tft.kappe = kappe;
}

// ganzes Bild neu: Strasse, Dinge am Rand, eigenes Auto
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

// umg, nacht: Umgebung, in der es losgeht
static void rnZuruecksetzen(uint8_t umg, bool nacht) {
  for (auto &g : rnGegner) g.da = false;
  rnAlt.von = esp_random() % 2;            // drei Spuren, links oder rechts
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

// eine andere Umgebung als jetzt und davor; der Tunnel kommt nur unterwegs
static uint8_t rnUmgWahl(bool unterwegs) {
  uint8_t u;
  do u = esp_random() % (unterwegs ? RN_UMG_N : RN_TUNNEL);
  while (u == rnAlt.umg || u == rnUmgVor);
  return u;
}

static bool rnNachtWahl() { return esp_random() % 100 < 25; }

static void rnLos() {                      // neues Rennen: zaehlen, dann fahren
  if (rnPhase == RN_BEREIT) rnZuruecksetzen(rnAlt.umg, rnAlt.nacht);
  else rnZuruecksetzen(rnUmgWahl(false), rnNachtWahl());
  rnAllesMalen();
  rnHud();
  rnZahl = 0;                              // die 3 kommt im naechsten Bild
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

// links (-1) oder rechts (1); vor dem Start und nach dem Unfall startet alles
static void rennenLenken(int richtung) {
  if (rnPhase == RN_BEREIT || (rnPhase == RN_UNFALL && millis() - rnSeit >= RN_BUMM_MS)) { rnLos(); return; }
  if (rnPhase != RN_FAHREN || !richtung || rnZwang) return;
  int ziel = rnSpur + richtung;
  if (ziel < 0 || ziel >= RN_SPUREN || !rnGibt(ziel, rnIchY, RN_FREI)) return;
  for (auto &g : rnGegner) {               // knapp vor einem ausgeschert?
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

// Neue Reihe: oft in der eigenen Spur, spaeter manchmal zwei nebeneinander. Bei
// zwei Spuren kommt immer nur eins, und mit mehr Abstand: eine Spur bleibt frei.
static void rnReihe(float t) {
  const int lang = t > RN_LASTER_AB && esp_random() % 100 < 18 ? RN_LASTER_H : RN_AUTO_H;
  const float y = -lang - 4;
  int darf[RN_SPUREN], n = 0, spuren = 0;
  for (int k = 0; k < RN_SPUREN; k++) {
    if (rnDrin(rnAlt, k) && rnDrin(rnNeu, k)) spuren++;    // die es vorher und nachher gibt
    if (rnGegnerDarf(k, y, lang)) darf[n++] = k;
  }
  if (!n) { rnBisNeu = 30; return; }                       // vor einer Engstelle: gleich noch einmal
  int i = esp_random() % n;
  if (esp_random() % 2) for (int j = 0; j < n; j++) if (darf[j] == rnSpur) i = j;
  RnAuto *g = rnNeuerGegner(darf[i], lang);
  bool paar = n > 1 && lang == RN_AUTO_H && spuren > 2 && (spuren > 3 ? t > 12 && esp_random() % 100 < 45 : t > 30 && esp_random() % 100 < 20);
  if (paar) rnNeuerGegner(darf[(i + 1 + esp_random() % (n - 1)) % n]);
  else if (g && t > RN_WECHSLER_AB && esp_random() % 100 < 35) g->will = esp_random() % 2 ? 1 : -1;
  rnBisNeu = 140 + esp_random() % 80 + (paar ? 40 : 0) + (spuren < 3 ? 60 : 0) + lang - RN_AUTO_H;
}

static void rnPunkt(uint8_t n) {           // alle zehn Punkte ein Pling
  uint16_t vor = rnPunkte;
  rnPunkte += n;
  if (rnPunkte / 10 != vor / 10) tonSpielen(RENN_TON_PLING);
}

// von der Seite geschoben: eine Spur weiter in Richtung r (-1 links, 1 rechts),
// aus der aeusseren Spur ins Gras, dann true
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

// angefahren: rauscht zur Seite aus dem Bild. Aussen nach aussen, sonst weg vom
// Stoss (r), bei r = 0 nach Zufall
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

// Ein anderes Auto will die Spur wechseln: erst RN_WARN_MS blinken, dann hinueber.
// Nur wo dort frei ist, und vor die eigene Nase nur mit Zeit zum Ausweichen.
static bool rnWechselGeht(const RnAuto &g, float warten) {
  int ziel = rnSpurVon(g.x) + g.will;
  const float v = RN_GEGNER_V * rnTempo, y = g.y + v * warten;   // dort faengt es an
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
    if (!rnWechselGeht(g, RN_WARN_MS / 1000.0f)) g.will = -g.will;               // dann vielleicht zur anderen Seite
    if (!rnWechselGeht(g, RN_WARN_MS / 1000.0f)) { g.will = 0; return; }
    g.blink = g.will;
    g.blinkSeit = jetzt;
  } else if (g.blink && jetzt - g.blinkSeit >= RN_WARN_MS) {
    if (!rnWechselGeht(g, 0)) { g.will = g.blink = 0; return; }
    g.zieht = true;
    g.zielX = rnSpurX(rnSpurVon(g.x) + g.blink);
  }
}

// Weiss beim Fahren: den Schild zuenden oder hupen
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
  RnAuto *vorn = nullptr;                  // das naechste vor einem in derselben Spur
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
  if (rnPhase == RN_BEREIT && (neu & T_WEISS)) { zeigeBurg(); return; }
  const uint8_t beide = T_GRUEN | T_ROT;
  uint32_t jetzt = millis();
  if ((neu & beide) && rnPhase == RN_FAHREN && ((neu | tastenJetzt) & beide) == beide &&
      ((neu & beide) == beide || jetzt - rnLenkSeit < RN_PAAR_MS)) {
    // die erste der beiden hat schon gelenkt: zurueck, dann springen
    if ((neu & beide) != beide && rnLenkWohin && !rnZwang) {
      int zurueck = rnSpur - rnLenkWohin;
      if (rnGibt(zurueck, rnIchY, RN_FREI)) rnSpur = zurueck;
      rnBlinker = 0;
      if (rnKnapp) for (auto &g : rnGegner) if (rnSpurVon(g.x) == zurueck) g.extra = false;   // war kein Ausscheren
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

// Naechstes Stueck Strasse aussuchen: andere Spurzahl, je Seite hoechstens eine
// Spur anders. Nach genug Punkten auch eine andere Umgebung.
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

// ein eigenes Auto weniger, danach blinkt das naechste; false = es war das letzte
static bool rnAutoWeg(uint32_t jetzt) {
  if (rnLeben) rnLeben--;
  rnKnapp = false;
  if (!rnLeben) return false;
  rnBlinkBis = jetzt + RN_BLINK_MS;
  tonSpielen(RENN_TON_BUMM);
  return true;
}

// Unfall, der nicht der letzte war: Stern an der Stelle, der Ring blinkt kurz rot
static void rnBlitzLos(uint32_t jetzt, int x, int y) {
  rnBlitzBis = jetzt + RN_BLITZ_MS;
  rnBlitzX = x;
  rnBlitzY = y;
  rennBummSeit = jetzt ? jetzt : 1;
}

static void rnPolizeiLos(uint32_t jetzt) {
  rnPolBis = jetzt + RN_POL_MS;            // ist sie schon da, dauert es nur laenger
  rennPolizei = 1;
  tonSpielen(RENN_TON_POLIZEI);
  if (rnPolDa) return;
  rnPolDa = true;
  rnPolX = rnIchX;
  rnPolY = LCD_H + 4;
}

// Strecke, Dinge am Rand und Fund rutschen d Zeilen weiter
static void rnStreckeWeiter(uint32_t jetzt, int d) {
  if (rnWechsel) {
    int vor = rnKeilY;
    rnKeilY += d;
    for (int s = 0; s < 2; s++) {                          // Schilder, wo eine Spur wegfaellt
      if (s ? rnNeu.bis >= rnAlt.bis : rnNeu.von <= rnAlt.von) continue;
      for (int o = 220; o <= 400; o += 180)
        if (vor + o < -12 && rnKeilY + o >= -12) rnDingSetzen(rnKeilY + o, s, RD_SCHILD);
    }
    if (vor < RN_ICH_Y && rnKeilY >= RN_ICH_Y)             // das Wetter wechselt mit der Umgebung, manchmal auch so
      rnWetterOffen = rnNeu.umg != rnAlt.umg || esp_random() % 100 < 35;
    if (vor - RN_KEIL >= LCD_H) {                          // unten hinaus und fertig gemalt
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
  if (!rnDrin(rnAlt, k) || !rnDrin(rnNeu, k)) return;      // im naechsten Bild noch einmal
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
    rnGrund(70, 84, 100, 92);              // alte Zahl weg
    if (z) {
      char t[2] = { (char)('0' + z), 0 };
      textMitte(t, MITTE_X, 165, &FreeSansBold24pt7b, ST77XX_WHITE, 2);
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
  struct Kappe {                                             // im Nebel oben nichts malen, danach wieder ueberall
    ~Kappe() { tft.kappe = 0; }
  } kappe;

  // bewegen
  float t = (jetzt - rnFahrSeit) / 1000.0f;
  rnTempo = min(RN_TEMPO_MAX, RN_TEMPO0 + RN_TEMPO_PLUS * t);
  rennTempo = (uint8_t)(255 * (rnTempo - RN_TEMPO0) / (RN_TEMPO_MAX - RN_TEMPO0));
  float dy = rnTempo * dt, dg = dy * RN_GEGNER_V;
  int weg = (int)rnWeg;
  rnWeg += dy;
  weg = (int)rnWeg - weg;                                    // ganze Zeilen, um die alles nach unten rutscht
  if (rnWeg >= RN_MUSTER) rnWeg -= RN_MUSTER;
  rnStreckeWeiter(jetzt, weg);

  for (auto &g : rnGegner) {
    if (!g.da) continue;
    g.y += g.raus && !g.schub ? dy : dg;                     // im Gras steht es, die Strasse zieht es mit
    if (g.schub) {
      float s = g.vs * dt;
      if (fabsf(g.zielX - g.x) > s) { g.x += g.zielX > g.x ? s : -s; continue; }
      g.x = g.zielX;
      g.schub = false;
      if (g.x < 0 || g.x > LCD_B) g.da = false;              // weggerauscht
    } else if (!g.raus) {
      rnWechsler(g, jetzt, dt);
      int k = rnSpurVon(g.x);                                // die Spur ist zu Ende: ab ins Gras, zaehlt nichts
      if (!rnGibt(k, g.y, 0, g.lang)) rnSchieben(g, k < rnNeu.von ? -1 : 1, RN_SCHUB_V);
    }
  }

  if (!rnGibt(rnSpur, rnIchY, RN_FREI)) {                    // die eigene Spur hoert auf: hinueber lenken
    int vor = rnSpur;
    rnSpur = constrain(rnSpur, max(rnAlt.von, rnNeu.von), min(rnAlt.bis, rnNeu.bis));
    rnBlinkerAn(rnSpur > vor ? 1 : -1);
    rnZwang = true;
  }
  float ziel = rnSpurX(rnSpur), schritt = RN_LENK_V * dt, ichVor = rnIchX;
  int lenkt = ziel > rnIchX ? 1 : ziel < rnIchX ? -1 : 0;    // Spurwechsel: wohin
  if (fabsf(ziel - rnIchX) <= schritt) rnIchX = ziel;
  else rnIchX += ziel > rnIchX ? schritt : -schritt;
  if (rnKnapp && rnIchX == ziel) {                           // knapp vorbei und nichts passiert
    rnKnapp = false;
    rnPunkt(1);
    rnGelbBis = jetzt + 600;
  }
  if (rnZwang) {
    rnSchonBis = jetzt + RN_SCHON_MS;
    if (rnIchX == ziel) rnZwang = false;
  }
  bool jagd = rnPolDa && (int32_t)(rnPolBis - jetzt) > 0;
  float zy = jagd ? RN_ICH_Y - RN_POL_VOR : RN_ICH_Y, sy = 140 * dt;   // vor der Polizei weiter vorn
  if (fabsf(zy - rnIchY) <= sy) rnIchY = zy;
  else rnIchY += zy > rnIchY ? sy : -sy;

  rnBisNeu -= dg;                          // neue Autos
  if (rnBisNeu <= 0) rnReihe(t);

  // in der Luft? Solange unten ein Auto ist, geht es nicht hinunter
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

  // ueberholt, geschoben, aufgefahren
  bool bumm = false, blinkt = (int32_t)(rnBlinkBis - jetzt) > 0;
  bool schutz = (int32_t)(rnSchutzBis - jetzt) > 0, schon = (int32_t)(rnSchonBis - jetzt) > 0;
  int bx = 0, by = 0, raus = 0;
  for (auto &g : rnGegner) {
    if (!g.da || g.schub || g.raus) continue;
    if (!g.gezaehlt && g.y > rnIchY + RN_AUTO_H) { g.gezaehlt = true; rnPunkt(1); }
    if (luft) continue;
    float ax = fabsf(g.x - rnIchX), px = RN_AUTO_B - 6 - ax;                    // so tief stecken beide
    float py = min(g.y + g.lang, rnIchY + RN_AUTO_H) - 4 - (max(g.y, rnIchY) + 3);       // ineinander: quer, laengs
    if (px <= 0 || py <= 0) continue;
    int r = ax > 2 ? (g.x > rnIchX ? 1 : -1) : 0;
    if (schon) {                                             // gerade hinueber gelenkt: es weicht aus
      rnSchieben(g, r ? r : lenkt ? lenkt : 1, RN_SCHUB_V);
      continue;
    }
    // von der Seite: man wechselt gerade die Spur zu ihm hin und ist laengs schon gut neben ihm
    if (lenkt && (g.x - ichVor) * lenkt > 0 && py > min(px, 12.0f)) {
      if (rnSchieben(g, lenkt, RN_SCHUB_V)) raus++;
      continue;
    }
    if (g.zieht && !lenkt) { rnSchieben(g, r ? r : 1, RN_SCHUB_V); continue; }   // es ist einem hineingefahren
    if (schutz) { rnPunkt(1); rnRauschen(g, r); continue; }  // mit Schild einfach durch
    bx = ((int)g.x + (int)rnIchX) / 2;
    by = (max((int)g.y, (int)rnIchY) + min((int)g.y + g.lang, (int)rnIchY + RN_AUTO_H)) / 2;
    if (blinkt || rnAutoWeg(jetzt)) {                        // es rauscht weg, danach kommt die Polizei
      rnRauschen(g, r);
      rnBlitzLos(jetzt, bx, by);
      if (!rnPolAb) rnPolAb = (jetzt + RN_POL_WARTE) | 1;
      blinkt = true;
      continue;
    }
    bumm = true;
  }
  for (auto &s : rnGegner) {                                 // ein geschobenes Auto nimmt das naechste mit
    if (!s.da || !s.schub || s.raus) continue;               // (ein weggerauschtes fliegt drueber)
    for (auto &o : rnGegner)
      if (o.da && !o.schub && !o.raus && fabsf(s.x - o.x) < RN_AUTO_B - 2 && s.y < o.y + o.lang - 6 && o.y < s.y + s.lang - 6 &&
          rnSchieben(o, s.zielX > s.x ? 1 : -1, s.vs)) raus++;
  }
  if (raus) {                                                // im Gras: zaehlt doppelt, und die Polizei kommt
    rnPunkte += 2 * raus;                                    // ohne Pling, gleich kommt die Sirene
    rnPolAb = jetzt | 1;
  }
  if (rnPolAb && (int32_t)(jetzt - rnPolAb) >= 0) {
    rnPolAb = 0;
    rnPolizeiLos(jetzt);
  }

  // etwas eingesammelt oder drueber gefahren?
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
      if (!rnPolDa) tonSpielen(RENN_TON_PLING);              // die Sirene nicht abschneiden
    }
  }
  if (rnFundDa && rnFundY - fh > LCD_H) rnFundDa = false;
  if (rnFundDa) rnFundAb = jetzt + 3500;                     // der naechste so lange, nachdem dieser weg ist
  rnTeileWeiter(jetzt, dt);

  // Polizei: lenkt hinterher, rueckt in derselben Spur auf, raeumt ab, was ihr im Weg ist
  if (rnPolDa && (int32_t)(rnPolBis - jetzt) <= 0) {         // vorbei: sie faellt zurueck
    rennPolizei = 0;
    rnPolY += 200 * dt;
    if (rnPolY > LCD_H) rnPolDa = false;
  } else if (rnPolDa) {
    float s = RN_POL_LENK_V * dt, fang = rnIchY + RN_AUTO_H - 4;
    if (fabsf(rnIchX - rnPolX) <= s) rnPolX = rnIchX;
    else rnPolX += rnIchX > rnPolX ? s : -s;
    bool hinter = fabsf(rnIchX - rnPolX) < 14;
    if (rnPolY > RN_POL_Y) rnPolY = max((float)RN_POL_Y, rnPolY - 160 * dt);   // kommt von hinten ins Bild
    else if (hinter)       rnPolY -= RN_POL_NAH_V * dt;
    else                   rnPolY = min((float)RN_POL_Y, rnPolY + 2 * RN_POL_NAH_V * dt);
    if (rnPolY <= fang) {
      rnPolY = fang;
      if (hinter && !blinkt && !schutz && !luft) {                    // eingeholt: ein Auto weg, sie laesst ab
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

  // malen: erst alles Alte weg, dann Strasse, Pfeile, Dinge, Autos, Rauch und Regen, Zahl
  const bool nebel = rnWetter == RW_NEBEL;
  static uint16_t nebelVor = 0;                              // Farbe des Streifens, bei Nacht dunkler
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
  for (auto &g : rnGegner)
    if (g.gemalt && (!g.da || (int)g.y != g.gy || (int)g.x != g.gx)) { rnGrund(g.gx - RN_AUTO_B / 2, g.gy, RN_AUTO_B, g.lang); g.gemalt = false; }
  if (rnPolGemalt && (!rnPolDa || (int)rnPolX != rnPolGx || (int)rnPolY != rnPolGy)) {
    rnGrund(rnPolGx - RN_AUTO_B / 2, rnPolGy, RN_AUTO_B, RN_AUTO_H);
    rnPolGemalt = false;
  }
  bool stern = !bumm && (int32_t)(rnBlitzBis - jetzt) > 0;
  if (rnBlitzGemalt && (!stern || rnBlitzX != rnBlitzGx || rnBlitzY != rnBlitzGy)) {   // Autos und Baeume kommen gleich neu
    rnGrund(rnBlitzGx - 33, rnBlitzGy - 33, 67, 67);
    rnBlitzGemalt = false;
  }
  bool ichDa = bumm || !blinkt || (jetzt / 100) % 2;         // blinkt nach dem Auffahren
  if (rnIchGemalt && (!ichDa || luft || rnKasten.h != RN_AUTO_H || (int)rnIchX != rnIchGx || (int)rnIchY != rnIchGy)) {
    rnGrund(rnKasten.x, rnKasten.y, rnKasten.b, rnKasten.h);
    rnIchGemalt = false;
  }
  bool dunkel = rnDunkel();
  if (rnKegelGemalt && (!dunkel || (int)rnIchX != rnKegelGx || (int)rnIchY != rnKegelGy)) {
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
    if (g.gemalt && (!g.da || g.y != g.gy)) rnDingWeg(g, g.gy);
  if (weg) {
    rnPfeile(weg, true);
    rnStrasse(weg);
  }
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
    int h = 0;                                               // im Sprung: hoeher, der Schatten daneben
    if (luft) {
      float auf = min(1.0f, (jetzt - rnSprungSeit) / 150.0f), ab = min(1.0f, (rnSprungBis - jetzt) / 150.0f);
      h = (int)(RN_SPRUNG_H * min(auf, ab));
      tft.fillRoundRect(rnIchGx - RN_AUTO_B / 2 + h / 2, rnIchGy + h / 2, RN_AUTO_B, RN_AUTO_H, 9, 0x18E3);
    }
    const int l = rnIchGx - RN_AUTO_B / 2, o = rnIchGy - h;
    rnKasten = { (int16_t)l, (int16_t)o, (int16_t)(RN_AUTO_B + h / 2), (int16_t)(RN_AUTO_H + h + h / 2) };
    rnAuto(rnIchGx, o, rnFarbe(255), true, ((jetzt - rnBlinkerSeit) / RN_BLINKER_T) % 2 == 0 ? rnBlinker : 0);
    if (rnHupeSeit && jetzt - rnHupeSeit < 400 && (jetzt / 80) % 2) {        // Lichthupe
      tft.fillRoundRect(l + 3, o, 9, 8, 3, ST77XX_WHITE);
      tft.fillRoundRect(l + 18, o, 9, 8, 3, ST77XX_WHITE);
    }
    uint32_t noch = schutz ? rnSchutzBis - jetzt : 0;        // Schild: heller Rahmen, blinkt zum Schluss
    if (noch > 1500 || (noch / 150) % 2)
      for (int k = 0; k < 3; k++)
        tft.drawRoundRect(l + k, o + k, RN_AUTO_B - 2 * k, RN_AUTO_H - 2 * k, 8 - k, rgb565(90, 220, 255));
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

// ------------------------------------------------------------ Abrissspiel
#include "burg.h"

// ------------------------------------------------------------ Steinespiel
#include "steine.h"
#include "lava.h"
#include "feuer.h"

// ------------------------------------ Letzte Taetigkeit: Start und Standby
// Nach dem Einschalten und nach dem Standby geht es dort weiter, wo zuletzt etwas
// geschah: beim Spiel (seine Tafel, es faengt von vorn an) oder beim Album. Liegt
// beim Einschalten eine Karte auf, gilt die Karte.
// Der Merker "zuletzt" im NVS wechselt zum Spiel, wenn eins aufgeht, und zur Musik,
// wenn welche laeuft, am Bild etwas ausgesucht oder ein Spiel von Hand beendet wird
// (musikMerken). Musikkarte abnehmen, Pause und Standby lassen ihn stehen.
// Limits und Ruhezeit gehen vor: dann kommt der Player.
static bool spielTafel() {                 // steht das Spiel noch auf seiner Tafel?
  return anzeige == ANZ_RENNEN ? rnPhase == RN_BEREIT : anzeige == ANZ_BURG ? bgPhase == BG_TAFEL
       : anzeige == ANZ_STEINE ? tsPhase == TS_TAFEL : spielPhase == Merkspiel::AUS;
}

static void zuletztSetzen(uint8_t s) {
  if (s == spielZuletzt) return;
  spielZuletzt = s;
  nvs.putUChar("zuletzt", s);
}

static void musikMerken() { zuletztSetzen(SPIEL_KEINS); }

// Das letzte Spiel wieder zeigen; false = es war keins, oder es darf gerade nicht.
// Im Ruhemodus bleibt die Box beim Einschalten dunkel, wecken darf man sie.
static bool spielWieder(bool start) {
  if (!spielZuletzt || debugAn || (start && ruheModus) || spielGesperrt() || sperrGrund() != FREI) return false;
  logbuch.printf("%s: wieder im Spiel (%u)\n", start ? "Start" : "Standby", spielZuletzt);
  if (spielZuletzt == SPIEL_RENNEN) zeigeRennen();
  else if (spielZuletzt == SPIEL_BURG) zeigeBurg();
  else if (spielZuletzt == SPIEL_STEINE) zeigeSteine();
  else zeigeSpiel();
  spielVonSelbst = true;
  return imSpiel();
}

// Taste oder Finger auf Uhr oder dunklem Bild
static void ausStandby() {
  if ((anzeige == ANZ_IDLE || anzeige == ANZ_AUS) && spielWieder(false)) return;
  zeigePlayer();
}

// Spielkarte abgenommen: Runde vorbei, Standby. Eine Taste bringt die
// Starttafel zurueck (ausStandby). Das Merkspiel beendet licht.h, sobald sein Bild weg ist.
static void spielKarteWeg() {
  if (!spielTafel()) {
    if (anzeige == ANZ_RENNEN)      zeigeRennen();
    else if (anzeige == ANZ_BURG)   zeigeBurg();
    else if (anzeige == ANZ_STEINE) zeigeSteine();
  }
  spielPause();
}

// Lavalampe, Lagerfeuer oder neue Karte abgenommen: Standby. Laeuft Musik, zeigt das Bild sie
static void inStandby() {
  logbuch.println("Karte weg: Standby");
  anzeige = ANZ_IDLE;                      // sonst laesst zeigePlayer() bei der Webseite das Bild stehen
  if (zustand == LAEUFT) zeigePlayer(); else spielPause();
}

// Im Spiel lange nichts gedrueckt: gleich in den Standby, nicht erst zum Album
static void spielPause() {
  struct tm t;
  if (ruheModus) displayAus(true);
  else if (cfg.idleSek && zeitLokal(&t)) zeigeIdle();
  else zeigePlayer();
}

static void spielMerken() {                // je Durchlauf von loop()
  if (animLaeuft()) return;                // der Raketenstart laesst den Merker stehen
  if (!imSpiel()) {
    spielVonSelbst = false;
    if (zustand == LAEUFT) musikMerken();
    return;
  }
  // die Uhr kommt erst nach dem Start: ist doch Ruhezeit, geht die Tafel wieder zu
  if (spielVonSelbst && sperreAktiv && spielTafel()) { zeigePlayer(); return; }
  zuletztSetzen(anzeige == ANZ_RENNEN ? SPIEL_RENNEN : anzeige == ANZ_BURG ? SPIEL_BURG : anzeige == ANZ_STEINE ? SPIEL_STEINE : SPIEL_MERK);
}

// --------------------------------------------------------------- Ganz aus
// Der Metalltaster schaltet alles ab: Ton, Bild, Licht, WLAN und das Feld
// des Kartenlesers. Nur der Taster wird noch abgefragt. Der naechste Druck
// startet die Box neu, sie steht dann wieder bei Album, Titel und
// Lautstaerke von vorher. Der Merker ueberlebt den Neustart, aber keinen
// gezogenen Stecker.
#define STAND_MAGIC 0x53524B31
RTC_NOINIT_ATTR static uint32_t standMagic;
RTC_NOINIT_ATTR static uint8_t  standAlbum, standTitel, standVol;

static void ganzAus() {
  logbuch.println("Metalltaster: ganz aus");
  tft.lupeAus();
  animStop();
  if (zustand == LAEUFT) zustand = PAUSE;
  stelleMerken();
  stellenSchreiben();
  audioStop();
  i2s_stop(I2S_NUM_0);                     // ohne Takt schaltet der Verstaerker ab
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

  while (tastenJetzt) { feedLoopWDT(); delay(20); }   // erst loslassen
  while (!(tastenJetzt & T_METALL)) { feedLoopWDT(); delay(20); }
  logbuch.println("Metalltaster: an");
  lichtModus = LICHT_BOGEN;                // leuchtet schon waehrend des Neustarts
  delay(350);
  esp_restart();
}

// ------------------------------------------------------------------ Web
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
  doc["spielMin"]   = spielHeuteSek() / 60;     // heute gespielt (Merkspiel, Rennen)
  doc["spielSperre"] = spielGesperrt();
  doc["idle"]       = anzeige == ANZ_IDLE;
  doc["lampe"]      = lampeAn ? lampeStufe : 0;
  JsonObject ls = doc["lampeSet"].to<JsonObject>();   // gilt auch, wenn sie aus ist
  char lHex[8];
  snprintf(lHex, sizeof(lHex), "%02x%02x%02x", lampeRgb[0], lampeRgb[1], lampeRgb[2]);
  ls["rgb"]    = lHex;
  ls["effekt"] = lampeEffekt;
  ls["ring"]   = (bool)lampeRing;
  ls["kuppel"] = (bool)lampeKuppel;
  ls["rest"]   = lampeAn && lampeBis ? (uint32_t)(max((int32_t)(lampeBis - millis()), (int32_t)0) + 59999) / 60000 : 0;   // Minuten bis aus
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
  if (sdOk) {                              // Platz auf der Karte in KB
    doc["sdGesamtKB"] = (uint32_t)(SD.totalBytes() / 1024);
    doc["sdFreiKB"]   = (uint32_t)((SD.totalBytes() - SD.usedBytes()) / 1024);
  }
  doc["heapMin"]    = ESP.getMinFreeHeap();
  doc["spiel"]      = anzeige == ANZ_SPIEL ? spielPhase : -1;
  doc["rennen"]     = anzeige == ANZ_RENNEN ? rnPhase : -1;
  doc["burg"]       = anzeige == ANZ_BURG ? bgPhase : -1;
  if (anzeige == ANZ_BURG) doc["burgStufe"] = bgStufe;
  doc["steine"]     = anzeige == ANZ_STEINE ? tsPhase : -1;
  doc["albenWahl"]  = anzeige == ANZ_ALBEN;
  doc["rennRekord"] = rnRekord;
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

// Formularfeld als Zahl; false bei Fehlen oder Unsinn ("abc", "12x")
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
  const char *sperrTxt = sperreAktiv == SPERRE_TAG ? "Tageslimit erreicht" : "Ruhezeit";
  // Im Ruhemodus weckt die Webseite das dunkle Bild nicht - ausser sie
  // drueckt selbst eine Taste oder tippt aufs Bild (taste, tipp).
  Still still(was != "taste" && was != "tipp");

  if (was == "toggle") {
    if (!playToggle()) { sendeFehler(trackCount ? 409 : 400, trackCount ? sperrTxt : "keine Titel"); return; }
  } else if (was == "play") {
    if (zustand != LAEUFT && !playToggle()) { sendeFehler(trackCount ? 409 : 400, trackCount ? sperrTxt : "keine Titel"); return; }
  } else if (was == "pause") {
    if (zustand == LAEUFT) playToggle();
  } else if (was == "debug") {
    debugAn = !debugAn;
    if (debugAn) zeigeDebug(); else zeigePlayer();
  } else if (was == "next") {
    if (!trackCount) { sendeFehler(400, "keine Titel"); return; }
    nextTrack();
  } else if (was == "volup") {
    volSetzen(vol + 1);
  } else if (was == "voldown") {
    volSetzen(vol - 1);
  } else if (was == "vol") {
    if (n < 0 || n > 12) { sendeFehler(400, "vol 0..12"); return; }
    volSetzen(n);
  } else if (was == "volsperre") {         // an=1/0, ohne an: umschalten
    volGesperrt = server.hasArg("an") ? server.arg("an") == "1" : !volGesperrt;
    logbuch.printf("Lautstaerke an der Box %s\n", volGesperrt ? "gesperrt" : "frei");
  } else if (was == "album") {
    if (n < 0 || n >= albumCount) { sendeFehler(400, "Album unbekannt"); return; }
    if (zustand == LAEUFT) statSpeichern(true);
    ladeAlbum(n);
    musikMerken();
    zeigePlayer();
  } else if (was == "track") {
    if (n < 0 || n >= trackCount) { sendeFehler(400, "Folge unbekannt"); return; }
    musikMerken();
    waehleTrack(n);
  } else if (was == "karte") {             // Karte (zuletzt gelesene oder uid=) bekommt eine Aufgabe
    String u = server.hasArg("uid") ? server.arg("uid") : String(nfcUidTxt);
    int art = -1;
    for (int i = 0; i < KARTE_ARTEN; i++) if (server.arg("art") == KARTEN_NAME[i]) art = i;
    if (server.arg("art") == "vergessen") art = KARTE_ARTEN;
    if (!u.length() || u.length() > 15 || art < 0) { sendeFehler(400, "Karte oder Art fehlt"); return; }
    kartenSetzen(u.c_str(), art);
    if (art < KARTE_ARTEN && (kartenArt(u.c_str()) != art || !karteBekannt(u.c_str()))) { sendeFehler(409, "kein Platz fuer noch eine Steuerkarte"); return; }
    logbuch.printf("Karte %s: %s\n", u.c_str(), art == KARTE_ARTEN ? "vergessen" : KARTEN_NAME[art]);
    if (anzeige == ANZ_NEU && nfcLiegtAuf && u == nfcUidTxt && karteBekannt(nfcUidTxt)) nfcKarte();   // legt sofort los
  } else if (was == "figur") {             // Karte (zuletzt gelesene oder uid=) wird Figur fuer alben=A0001,A0003 (leer = keine)
    String u = server.hasArg("uid") ? server.arg("uid") : String(nfcUidTxt);
    if (!u.length() || u.length() > 15) { sendeFehler(400, "Karte fehlt"); return; }
    String a = server.arg("alben");
    uint32_t m = 0;
    for (int i = 0; i < (int)a.length(); i++)
      if (a[i] == 'A') { int n = atoi(a.c_str() + i + 1); if (n >= 1 && n <= 32) m |= 1u << (n - 1); }
    if (m) kartenSetzen(u.c_str(), KARTE_ARTEN);   // eine Figur ist immer Musik, kein eigener Eintrag
    figurSetzen(u.c_str(), m);
    if (figurAlben(u.c_str()) != m) { sendeFehler(409, "kein Platz fuer noch eine Figur"); return; }
    logbuch.printf("Figur %s: %s\n", u.c_str(), a.c_str());
    if (m && anzeige == ANZ_NEU && nfcLiegtAuf && u == nfcUidTxt) nfcKarte();
  } else if (was == "auflegen") {          // Karte uid= auflegen, ohne dass es sie geben muss
    String u = server.arg("uid");
    bool gut = u.length() >= 4 && u.length() <= 15;
    for (int i = 0; i < (int)u.length(); i++) gut = gut && ((u[i] >= '0' && u[i] <= '9') || (u[i] >= 'A' && u[i] <= 'F'));
    if (!gut) { sendeFehler(400, "Karte fehlt"); return; }
    if (animLaeuft()) { sendeFehler(409, "Die Rakete startet gerade"); return; }
    nfcMelde(NFC_KARTE, u.c_str(), true);
    nfcUpdate();                           // wirkt sofort, die Antwort zeigt es schon
    uint8_t art = kartenArt(u.c_str());
    if (!karteBekannt(u.c_str())) art = KARTE_WETTER;                  // neu: zeigt nur die Meldung
    if (!debugAn && art == KARTE_MUSIK && zustand != LAEUFT) { sendeFehler(409, trackCount ? sperrTxt : "keine Titel"); return; }
    if (!debugAn && art != KARTE_MUSIK && art != KARTE_WETTER && art != KARTE_LAVA && art != KARTE_FEUER && !imSpiel()) { sendeFehler(409, "Spielzeit aufgebraucht"); return; }
  } else if (was == "abnehmen") {          // nur die von der Webseite, eine echte liegt ja da
    if (nfcLiegtAuf && !nfcWeb) { sendeFehler(409, "Die Karte liegt wirklich auf der Rakete"); return; }
    if (nfcLiegtAuf) { nfcMelde(NFC_WEG, "", true); nfcUpdate(); }
  } else if (was == "lampe" || was == "lava" || was == "feuer") {   // an=1/0, n = 1..10, bei lava und feuer farbe=0..3, bei feuer ton=0/1
    int an = server.hasArg("an") ? server.arg("an").toInt() : -1;
    int farbe = server.hasArg("farbe") ? server.arg("farbe").toInt() : -1;
    if (server.hasArg("n") && (n < 1 || n > LAMPE_STUFEN)) { sendeFehler(400, "Helligkeit 1..10"); return; }
    if (farbe >= (was == "feuer" ? FEUER_FARBEN_N : LAVA_FARBEN_N)) { sendeFehler(400, "Farbe unbekannt"); return; }
    if (an == 1 && (imSpiel() || animLaeuft() || debugAn)) { sendeFehler(409, "Gerade nicht: erst das Spiel beenden"); return; }
    if (was == "lava") lavaWeb(an, n, farbe);
    else if (was == "feuer") feuerWeb(an, n, farbe, server.hasArg("ton") ? server.arg("ton").toInt() == 1 : -1);
    else {
      // dazu: rgb=RRGGBB, effekt=0..3 (fest, atmen, Farbwechsel, Kerze), ring=0/1,
      // kuppel=0/1, min=0..240 (geht von selbst aus, 0 = bleibt an)
      uint8_t rgb[3] = { lampeRgb[0], lampeRgb[1], lampeRgb[2] };
      if (server.hasArg("rgb")) {
        String h = server.arg("rgb");
        char *ende = nullptr;
        uint32_t v = strtoul(h.c_str(), &ende, 16);
        if (h.length() != 6 || *ende) { sendeFehler(400, "rgb als RRGGBB"); return; }
        if (!v) { sendeFehler(400, "Schwarz leuchtet nicht"); return; }
        rgb[0] = v >> 16; rgb[1] = v >> 8; rgb[2] = v;
      }
      int effekt = server.hasArg("effekt") ? server.arg("effekt").toInt() : lampeEffekt;
      bool ring = server.hasArg("ring") ? server.arg("ring").toInt() == 1 : lampeRing;
      bool kuppel = server.hasArg("kuppel") ? server.arg("kuppel").toInt() == 1 : lampeKuppel;
      int minuten = server.hasArg("min") ? server.arg("min").toInt() : -1;
      if (effekt < 0 || effekt >= LAMPE_EFFEKTE) { sendeFehler(400, "Effekt unbekannt"); return; }
      if (!ring && !kuppel) { sendeFehler(400, "Ring oder Kuppel muss leuchten"); return; }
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
  } else if (was == "logloeschen") {       // Logbuch im Flash leeren
    logbuchLoeschen();
  } else if (was == "laufwerk") {          // Neustart als USB-Laufwerk
    logbuch.println("Web: Neustart als Laufwerk");
    laufwerkWunsch = LAUFWERK_MAGIC;
    server.send(200, "application/json", "{}");
    delay(200);
    if (statDirty) statSchreiben();
    esp_restart();
  } else if (was == "taste") {             // Taster am Fuss druecken, n = Bits aus licht.h
    tasteSimulieren(n & 15, server.hasArg("ms") ? server.arg("ms").toInt() : 150);
  } else if (was == "tipp") {              // Touch, x und y in Displaypunkten
    gesteVerarbeiten({ G_TIPP, (int)server.arg("x").toInt(), (int)server.arg("y").toInt() });
  } else {
    sendeFehler(400, "unbekanntes Kommando"); return;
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
    int ruheNeu = -1;                      // -1 = nicht mitgeschickt
    if (server.hasArg("ruhe")) { ok &= argZahl("ruhe", &v); ok &= v == 0 || v == 1; ruheNeu = (int)v; }
    if (!ok) { sendeFehler(400, "Zahl unlesbar oder ausserhalb 0..1440"); return; }
    const char *f = cfgPruefen(k);
    if (f) { sendeFehler(400, f); return; }
    if (l.maxSpielMin != limits.maxSpielMin || l.maxGesamtMin != limits.maxGesamtMin) {
      limits = l;
      nvs.putBytes("cfg2", &limits, sizeof(limits));
    }

    bool ortNeu = k.lat != cfg.lat || k.lon != cfg.lon;
    xSemaphoreTake(wetterMux, portMAX_DELAY);   // der Wetter-Task liest lat/lon
    cfg = k;
    xSemaphoreGive(wetterMux);
    cfgSpeichern();
    volSetzen(vol);                        // neuen Deckel sofort anwenden
    if (ortNeu && wetterTaskH) xTaskNotifyGive(wetterTaskH);
    if (ruheNeu >= 0) ruheSetzen(ruheNeu == 1);
    logbuch.println("Einstellungen gespeichert");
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
  for (int j = 0; j < STAT_TAGE; j++) {    // Tage, an denen nur gespielt wurde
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
  doc["hoerGesamtMin"]  = hoerSek / 60;             // alle Alben seit dem letzten Loeschen
  doc["spielGesamtMin"] = spielZeit.gesamtSek / 60; // alle Spiele seit dem letzten Loeschen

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
  spielSekOhneZeit = 0;
  spielDirty = true;
  statDirty = true;
  statSchreiben();
  logbuch.println("Statistik geloescht");
  handleStats();
}

// Was gerade auf dem Display steht, als BMP (16 Bit, RGB565)
static void handleBild() {
  const uint32_t daten = LCD_B * LCD_H * 2, kopf = 66;
  uint8_t h[kopf] = { 'B', 'M' };
  auto u32 = [&](int i, uint32_t v) { memcpy(h + i, &v, 4); };
  u32(2, kopf + daten);
  u32(10, kopf);
  u32(14, 40);
  u32(18, LCD_B);
  u32(22, (uint32_t)-LCD_H);               // Zeilen von oben nach unten
  h[26] = 1;
  h[28] = 16;
  u32(30, 3);                              // BI_BITFIELDS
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

// Logbuch als Text: alte Datei, aktuelle Datei, Ring seit diesem Start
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
  server.sendContent("\n--- seit diesem Start ---\n");
  String r;
  logRingLesen([&](const char *p, size_t n) { r.concat(p, n); });
  server.sendContent(r);
  server.sendContent("");
}

// anim.txt eines Albums: GET liest, POST schreibt (Text im Rumpf, leer = loeschen)
// Dateien auf der Karte. GET /api/datei?pfad=/A0001 listet einen Ordner,
// ?pfad=/A0001/cover.bmp liefert die Datei. POST (multipart, Feld "datei")
// mit ?pfad=/A0001/film.bin legt cover.bmp, original.bmp, film.bin, anim.txt,
// bilder.txt oder bN_M.bmp/.bin in einem Albumordner ab - MP3s und alles andere bleiben unangetastet.
static bool pfadLesbar(const String &p) {
  return p.startsWith("/") && p.indexOf("..") < 0 && p.length() < 96;
}

static int pfadAlbum(const String &p) {    // Album, wenn p eine ablegbare Datei ist, sonst -1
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

// Neue Folge: /A0015/01 Titel.mp3, auch in einem Ordner, den es noch nicht gibt.
// Vorhandene MP3s ueberschreibt die Box nicht.
static bool pfadMp3(const String &p) {
  bool gut = pfadLesbar(p) && p.length() < 90 && p.indexOf('/', 7) < 0 && p[1] == 'A' && p[6] == '/' && isdigit(p[7]) && p.endsWith(".mp3");
  for (int i = 2; gut && i < 6; i++) gut = isdigit(p[i]);
  return gut;
}

static void handleDatei() {
  String p = server.arg("pfad");
  if (!pfadLesbar(p)) { sendeFehler(400, "Pfad ungueltig"); return; }
  File f = SD.open(p);
  if (!f) { sendeFehler(404, "nicht da"); return; }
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
  // selbst in Stuecken senden: eine MP3 dauert laenger als der Waechter.
  // Solange laeuft loop() nicht weiter (Anzeige und Tasten stehen, der Ton
  // spielt in seinem eigenen Task). Bricht der Empfaenger ab oder nimmt er
  // nichts mehr ab, gibt sendeSicher auf und der Abruf endet hier.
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
  if (raus < f.size()) logbuch.printf("Web: Abruf %s abgebrochen nach %u von %u Bytes\n", p.c_str(), (unsigned)raus, (unsigned)f.size());
  f.close();
}

static File   hochDatei;
static String hochFehler;
static size_t hochBytes = 0;

// In Bloecken aus dem PSRAM schreiben: schneller als je Netzpaket, und wenn die SD einmal
// nicht mag, wird nur der Block wiederholt statt der ganzen Datei.
static const size_t HOCH_BLOCK = 32768;
static uint8_t *hochBuf = nullptr;
static size_t   hochVoll = 0;              // Bytes im Puffer
static uint8_t  hochMal = 0;               // Wiederholungen in dieser Datei

static bool hochSchreiben(const String &tmp) {
  const size_t ab = hochBytes - hochVoll;
  for (int v = 0; v < 6 && hochVoll; v++) {
    feedLoopWDT();                         // grosse Dateien dauern laenger als der Waechter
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

static void handleDateiHoch() {            // kommt je Stueck des Uploads
  HTTPUpload &u = server.upload();
  String p = server.arg("pfad");
  if (u.status == UPLOAD_FILE_START) {
    hochFehler = "";
    hochBytes = hochVoll = hochMal = 0;
    if (!hochBuf) hochBuf = (uint8_t *)ps_malloc(HOCH_BLOCK);
    if (!hochBuf) { hochFehler = "kein Speicher"; return; }
    bool ton = p.startsWith("/system/") && p.endsWith(".wav") && p.indexOf('/', 8) < 0 && p.length() < 40;
    const bool mp3 = pfadMp3(p);
    if (!ton && !mp3 && pfadAlbum(p) < 0) { hochFehler = "nur /system/*.wav oder cover.bmp, original.bmp, film.bin, anim.txt, bilder.txt, player.txt, bN_M.bmp/.bin, neue NN*.mp3 in einem Albumordner"; return; }
    if (mp3 && SD.exists(p)) { hochFehler = "MP3 gibt es schon"; return; }
    if (mp3 && !SD.exists(p.substring(0, 6))) {
      if (albumCount >= ALBUM_MAX) { hochFehler = "kein Platz fuer noch ein Album"; return; }
      SD.mkdir(p.substring(0, 6));
    }
    if (ton) SD.mkdir("/system");
    String tmp = p + ".neu";
    SD.remove(tmp);
    hochDatei = SD.open(tmp, FILE_WRITE);
    if (!hochDatei) hochFehler = "SD nicht beschreibbar";
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (hochFehler.length()) return;
    for (size_t i = 0; i < u.currentSize; ) {
      const size_t n = min(u.currentSize - i, HOCH_BLOCK - hochVoll);
      memcpy(hochBuf + hochVoll, u.buf + i, n);
      hochVoll += n; hochBytes += n; i += n;
      if (hochVoll == HOCH_BLOCK && !hochSchreiben(p + ".neu")) { hochFehler = "Schreibfehler"; return; }
    }
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    String tmp = p + ".neu";
    if (!hochFehler.length() && !hochSchreiben(tmp)) hochFehler = "Schreibfehler";
    if (hochDatei) hochDatei.close();
    if (!hochFehler.length()) {
      File f = SD.open(tmp);
      if (!f || f.size() != hochBytes) hochFehler = "Datei unvollstaendig";
      if (f) f.close();
    }
    if (u.status == UPLOAD_FILE_ABORTED && !hochFehler.length()) hochFehler = "abgebrochen";
    if (hochFehler.length()) { SD.remove(tmp); return; }
    SD.remove(p);
    if (!SD.rename(tmp, p)) hochFehler = "Umbenennen ging nicht";
  }
}

static void handleDateiFertig() {
  String p = server.arg("pfad");
  if (hochFehler.length()) { sendeFehler(400, hochFehler.c_str()); return; }
  if (pfadMp3(p)) {                        // neues Album in die Liste, das laufende bleibt dran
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
  logbuch.printf("Datei %s abgelegt, %u Bytes, %u Bloecke wiederholt\n", p.c_str(), (unsigned)hochBytes, hochMal);
  if (a == albumCur) {                     // neues Bild oder neuer Film: frisch laden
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
  if (idx < 0) { sendeFehler(400, "Album unbekannt"); return; }
  char pfad[24];
  snprintf(pfad, sizeof(pfad), "/%s/anim.txt", albumDir[idx]);
  if (server.method() == HTTP_POST) {
    String txt = server.arg("plain");
    if (txt.length() > 2048) { sendeFehler(413, "anim.txt zu lang"); return; }
    if (!txt.length()) {
      SD.remove(pfad);
    } else {
      File f = SD.open(pfad, FILE_WRITE);
      if (!f) { sendeFehler(500, "SD nicht beschreibbar"); return; }
      f.print(txt);
      f.close();
    }
    if (idx == albumCur) lebenLaden(coverVon == albumCur ? coverBild : -1);
    logbuch.printf("anim.txt fuer %s %s\n", albumDir[idx], txt.length() ? "geschrieben" : "geloescht");
    server.send(200, "application/json", "{}");
    return;
  }
  File f = SD.open(pfad);
  if (!f) { server.send(404, "text/plain", "keine anim.txt\n"); return; }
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
  server.on("/api/settings",               handleSettings);   // GET liest, POST setzt
  server.on("/api/nfclog",      HTTP_GET,  handleNfcLog);
  server.on("/api/bild",        HTTP_GET,  handleBild);
  server.on("/api/log",         HTTP_GET,  handleLog);
  server.on("/api/anim",        HTTP_GET,  handleAnim);
  server.on("/api/anim",        HTTP_POST, handleAnim);
  server.on("/api/datei",       HTTP_GET,  handleDatei);
  server.on("/api/datei",       HTTP_POST, handleDateiFertig, handleDateiHoch);
  server.on("/api/stats",       HTTP_GET,  handleStats);
  server.on("/api/stats/reset", HTTP_POST, handleStatsReset);
  server.onNotFound([] { server.send(404, "text/plain", "nicht gefunden"); });
  server.begin();
}

// ----------------------------------------------------------------- Netz
static void netzBegin() {
  wetterMux = xSemaphoreCreateMutex();
  if (!WLAN_SSID[0]) {
    logbuch.println("WLAN: keine Zugangsdaten in secrets.h, bleibe offline");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WLAN_SSID, WLAN_PASS);
  webBegin();
  xTaskCreatePinnedToCore(wetterTask, "wetter", 8192, nullptr, 1, &wetterTaskH, 0);
  logbuch.printf("WLAN: verbinde mit %s\n", WLAN_SSID);
}

// Verbindungswechsel erkennen: beim Verbinden Uhr stellen, mDNS anmelden
// und den Wetter-Task anstossen. Der Webserver wird hier bedient.
static void netzUpdate() {
  static bool war = false;
  if (!wetterTaskH) return;                // offline gestartet
  bool ist = WiFi.status() == WL_CONNECTED;
  if (ist && !war) {
    logbuch.printf("WLAN: verbunden, %s\n", WiFi.localIP().toString().c_str());
    configTzTime(TZ_INFO, "de.pool.ntp.org", "pool.ntp.org");
    if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
    xTaskNotifyGive(wetterTaskH);
  } else if (!ist && war) {
    logbuch.println("WLAN: getrennt");
    MDNS.end();
  }
  war = ist;
  server.handleClient();
}

// Beim Einschalten gehaltener Taster: ueber ein kurzes Fenster mehrfach
// messen, damit ein einzelner Fehlgriff nichts kostet.
static bool startTaste(uint8_t bits) {
  bool da = false;
  tasterRoh();                             // die allererste Messung liegt daneben
  for (int i = 0; i < 12; i++) {
    if (tasterRoh() == bits) da = true;
    delay(10);
  }
  return da;
}

static void diagZeigen() {
  diagMagic = 0;
  textMitte("Laufwerk-Diagnose", MITTE_X, 40, &FreeSansBold9pt7b, ST77XX_WHITE);
  tft.setTextColor(C_MUTED);
  int y = 60;
  auto zeile = [&](const char *name, uint32_t wert) {
    tft.setCursor(50, y);
    tft.printf("%-12s%lu", name, (unsigned long)wert);
    y += 16;
  };
  zeile("gelesen", diagSekt);
  zeile("geschrieben", diagSchreib);
  zeile("Fehler", diagFehler);
  zeile("max n", diagMax);
  zeile("max off", diagOff);
  zeile("erste LBA", diagErste);           // 4294967295 = nie gelesen
  zeile("letzte LBA", diagLetzte);
  zeile("Stack frei", diagStackMin);
  tft.setCursor(50, y);
  tft.printf("LBA 2048    %06lX", (unsigned long)diagBoot3);
  tft.zeigen();
  for (int i = 0; i < 400 && !tastenJetzt && !tpIrq; i++) delay(10);
  tft.fillScreen(ST77XX_BLACK);
}

void setup() {
  // USB-Seriell: groesserer Sendepuffer, damit beim Mitlesen der Start ganz
  // ankommt. Wartezeit NICHT auf 0 setzen: im Kern 2.0.17 laeuft dann in
  // HWCDC::write der Zaehler "tries" unter 0 und die Ausgabe wartet ewig auf
  // einen PC, der nicht liest (Haenger 20.12.2026). Das Logbuch schreibt
  // ohnehin nur, was sofort passt (usbRaus in logbuch.h).
  Serial.setTxBufferSize(4096);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(20);
  delay(200);
  logbuchBegin();                          // Grund des Neustarts, ggf. Absturzbericht
  logbuch.println("\n=== speakerrocket ===");

  nvsLaden();                              // Regeln und Statistik
  bool laufwerk = startTaste(T_GRUEN) || laufwerkWunsch == LAUFWERK_MAGIC;
  laufwerkWunsch = 0;
  lichtBegin();                            // Taster und Ring laufen ab jetzt selbst

  // Beleuchtung aus starten, erst nach dem ersten Bild aufblenden - sonst
  // sieht man beim Einschalten das Rauschen im Displayspeicher.
  ledcSetup(BLK_KANAL, 5000, 8);
  ledcAttachPin(PIN_LCD_BL, BLK_KANAL);
  blkSetzen(0);
  spiLcd.begin(PIN_LCD_CLK, -1, PIN_LCD_DIN, -1);
  if (!tft.begin(LCD_HZ, LCD_DREHUNG)) {
    logbuch.println("Display: kein PSRAM fuer den Zeichenpuffer");
    while (true) delay(1000);
  }
  textMitte("speakerrocket", MITTE_X, 150, &FreeSansBold12pt7b, C_MUTED);
  blkBlende(BLK_HELL);
  touchBegin();

  // Bericht der letzten Laufwerksitzung. LBA 2048 muss 9058EB zeigen
  // (EB 58 90 in Speicherreihenfolge).
  if (diagMagic == DIAG_MAGIC) diagZeigen();

  sdBegin();
  if (sdOk && laufwerk) laufwerkModus();   // kommt nicht zurueck

  // Zuletzt gehoertes Album, darin Folge und Stelle (stellen, NVS)
  for (uint8_t i = 0; i < albumCount; i++)
    if (stellen.s[0].album[0] && strncmp(albumDir[i], stellen.s[0].album, 7) == 0) {
      if (i != albumCur) ladeAlbum(i);
      break;
    }
  // Nach "ganz aus" auch die Lautstaerke von vorher, und es gibt den Raketenstart
  bool vonAus = standMagic == STAND_MAGIC;
  if (vonAus && standVol <= cfg.volMax) vol = standVol;
  standMagic = 0;

  nfcBegin();
  netzBegin();                             // WLAN, Web, Wetter-Task
  audioBegin();                            // I2S und Dekoder-Task

  // Ohne lesbare Karte gibt es keine Ersatztitel - das Bild sagt dann
  // "SD-Karte fehlt", Abspielen bleibt aus.
  if (weiterTitel < 0) rest = trackCount ? trackLen[cur] : 0;
  sperreAktiv = sperrGrund();

  tft.fillScreen(ST77XX_BLACK);
  drawIcons();
  drawAll();
  aktivSeit = bedientSeit = millis();
  if (debugAn) zeigeDebug();
  else if (vonAus) { animStarten(true); startTon(); }      // danach spielWieder (animSofortEnde)
  else spielWieder(true);                  // liegt eine Karte auf, meldet der Leser sie gleich
  // Haengt loop() laenger als 5 s, startet der Waechter neu - das Logbuch
  // haelt dann fest, was davor los war.
  enableLoopWDT();
}

// Laeuft keine Musik, spielen die Flossentaster Memory am Ring (licht.h),
// statt die Lautstaerke zu verstellen. Dann startet nur Weiss, 1 s gehalten.
// Im Standby (Wetter/Uhr) weckt die erste Taste erst den Player.
static bool memoryAn() {
  return zustand != LAEUFT && anzeige == ANZ_PLAYER;
}
#define WEISS_HALTEN_MS 1000

// Lampe: alles warmweiss, das Bild zeigt Uhr und Wetter. Endet auch, sobald das
// Bild etwas anderes zeigt (lichtUpdate), etwa wenn eine Karte aufgelegt wird.
#define LAMPE_HALTEN_MS 250      // so lange alle drei zusammen
static void stimmungKarte() {              // liegt eine Lava- oder Feuerkarte, kommt sie zurueck
  if (kartenArt(nfcUidTxt) == KARTE_LAVA)  zeigeLava();
  if (kartenArt(nfcUidTxt) == KARTE_FEUER) zeigeFeuer();
}
static void lampeSetzen(bool an) {
  logbuch.printf("Lampe %s\n", an ? "an" : "aus");
  lampeBis = 0;
  if (an) { zeigeWetter(); lampeStufe = LAMPE_STUFEN; lampeAn = true; }
  else {
    lampeAn = false;
    if (nfcLiegtAuf && kartenArt(nfcUidTxt) >= KARTE_LAVA) stimmungKarte();   // liegt noch auf
    else ausStandby();
  }
}
static void lampeMerken() {
  const uint8_t la[6] = { lampeRgb[0], lampeRgb[1], lampeRgb[2], lampeEffekt, lampeRing, lampeKuppel };
  nvs.putBytes("lampe", la, sizeof(la));
}
// Die Zeit ist um: dunkel, das Bild bleibt bei Uhr und Wetter (Standby)
static void lampeZeitUm() {
  logbuch.println("Lampe aus (Zeit um)");
  lampeAn = false;
  lampeBis = 0;
  if (nfcLiegtAuf) stimmungKarte();
}
static void lampeHeller(int d) { lampeStufe = constrain((int)lampeStufe + d, 1, LAMPE_STUFEN); }

// Taster am Fuss
#define METALL_AUS_MS   1500     // so lange halten = ganz aus
#define SCHLAF_HALTEN_MS 3000    // Gruen + Rot so lange = Einschlafmodus
static void tastenUpdate() {
  static uint32_t wieder = 0;              // naechster Schritt beim Halten
  static uint32_t metallSeit = 0;          // Metalltaster gedrueckt seit, 0 = nicht
  static uint32_t paarSeit = 0;            // Gruen + Rot gehalten seit
  static bool     paarFertig = false;
  static uint32_t weissSeit = 0;           // Weiss gedrueckt seit, 0 = nicht
  const uint8_t   DREI = T_GRUEN | T_WEISS | T_ROT;
  static uint32_t dreiSeit = 0;            // alle drei gehalten seit, 0 = nicht
  static bool     dreiLos = true;          // seit dem letzten Umschalten einmal alle los
  static bool     vorSpiel = false, vorLief = false;   // Stand vor dem ersten der drei Drucke
  static uint8_t  vorVol = 0;
  TastenWechsel w;
  while (xQueueReceive(tastenQ, &w, 0) == pdTRUE) {
    uint8_t neu = w.bits & ~w.vorher;
    if (w.bits != T_WEISS) weissSeit = 0;
    if (!neu) continue;
    aktivSeit = bedientSeit = millis();
    wieder = aktivSeit + 500;
    if (!w.vorher) { vorSpiel = imSpiel(); vorLief = zustand == LAEUFT; vorVol = vol; }
    if (neu & T_METALL) {                  // dunkel: wecken, sonst halten = ganz aus,
                                           // im Standby weckt auch kurzes Druecken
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
    if (animLaeuft()) { animSofortEnde(); continue; }   // wer nicht warten will, drueckt
    if (anzeige == ANZ_SPIEL) continue;    // gehoert dem Spiel (licht.h)
    if (anzeige == ANZ_RENNEN) { rennenTaste(neu); continue; }
    if (anzeige == ANZ_BURG) { burgTaste(neu); continue; }
    if (anzeige == ANZ_STEINE) { steineTaste(neu); continue; }
    if (memoryAn()) {                      // gehoert dem Ring
      if (w.bits == T_WEISS) weissSeit = millis();
      continue;
    }
    if (anzeige != ANZ_PLAYER && !debugAn) {   // dunkler Schirm
      ausStandby();                            // weckt die erste Taste nur
      wieder += 1000;
      continue;
    }
    if (neu & T_GRUEN) volSetzen(volGesperrt ? vol : vol + 1);   // gesperrt: nur zeigen
    if (neu & T_ROT)   volSetzen(volGesperrt ? vol : vol - 1);
    if (neu & T_WEISS) playToggle();       // bei Sperre tut sich nichts -
                                           // das Band im Bild nennt den Grund
  }
  uint8_t halt = tastenJetzt;
  if (metallSeit) {                        // roter Kreis am Ring waechst mit
    uint32_t d = millis() - metallSeit;
    if (!(halt & T_METALL)) {              // vor der Zeit losgelassen
      metallSeit = 0; lichtAusFort = 0;
      if (tafelSpiel()) { musikMerken(); zeigePlayer(); }             // Spiel beenden, zur Musik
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
    if (!lampeAn) {                        // was die einzelnen Drucke getan haben, zurueck
      if (vol != vorVol) volSetzen(vorVol);
      if ((zustand == LAEUFT) != vorLief) playToggle();
    }
    lampeSetzen(!lampeAn);
  }
  if ((lampeAn || stimmung()) && dreiLos && !justierung && (halt == T_GRUEN || halt == T_ROT) &&
      (int32_t)(millis() - wieder) >= 0) { // gehalten: weiter heller oder dunkler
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
  if (anzeige == ANZ_RENNEN) {             // antippen oder wischen: links, rechts
    if (g.art == G_TIPP && rnPhase == RN_BEREIT && g.y > 192 && g.y < 232) { zeigeBurg(); return; }
    if (g.art == G_TIPP)        rennenLenken(g.x < MITTE_X ? -1 : 1);
    else if (g.art == G_LINKS)  rennenLenken(-1);
    else if (g.art == G_RECHTS) rennenLenken(1);
    return;
  }
  if (anzeige == ANZ_ALBEN) {              // Kreis antippen = Album oder Folge, sonst zurueck
    if (g.art == G_TIPP) albenTipp(g.x, g.y);
    else zeigePlayer();
    return;
  }
  if (anzeige != ANZ_PLAYER) { ausStandby(); return; }    // wecken
  musikMerken();                           // wer hier tippt oder wischt, will Musik

  if (g.art == G_TIPP && trackCount) {     // Nummernkreis oben links: Auswahl (Alben, Folgen)
    int dx = g.x - BADGE_X, dy = g.y - BADGE_Y, r = BADGE_R + 12;
    if (dx * dx + dy * dy <= r * r) { zeigeAlben(); return; }
  }

  bool aufBild = g.y < KACHEL_Y - 12;
  if (aufBild && g.art == G_LINKS)  { albumWechsel(1);  return; }
  if (aufBild && g.art == G_RECHTS) { albumWechsel(-1); return; }
  if (g.art != G_TIPP) return;
  if (aufBild) {                           // links zurueck, rechts vor
    if (g.y < BAR_Y - 6) audioSpulen(g.x < MITTE_X ? -SPUL_SEK : SPUL_SEK);
    return;
  }
  int k = 0;                               // die Kacheln gehen bis zum Rand
  while (k < KACHEL_N - 1 && g.x >= KACHEL[k + 1].x - 2) k++;
  switch (k) {
    case K_ZURUECK: prevTrack();  break;
    case K_PLAY:    playToggle(); break;
    case K_WEITER:  nextTrack();  break;
  }
}

// Was der Ring zeigen soll, folgt aus dem, was die Box gerade tut.
// Pause atmet nur die erste Minute orange, danach wieder der normale Ring.
// Wetter/Uhr ist Standby: Bild bleibt, Lichter dunkel, nur der Metalltaster atmet gruen.
// Metalltaster kurz = zurueck zum Player, halten = ganz aus.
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
  else if (sperreAktiv == SPERRE_RUHE) m = LICHT_AUS;   // nachts kein Regenbogen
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

void loop() {
  static uint32_t tick = 0;

  wegmarke("netz");
  netzUpdate();
  wegmarke("nfc");
  nfcUpdate();
  wegmarke("tasten");
  tastenUpdate();
  wegmarke("touch");
  TouchGeste g = touchUpdate();
  if (g.art != G_KEINE) gesteVerarbeiten(g);

  wegmarke("audioSync");
  audioSync();                             // Dekoder dem Zustand nachziehen

  // Sekundentakt: Restzeit aus dem Dekoder, Statistik, Sperre
  if (millis() - tick >= 1000) {
    tick = millis();
    wegmarke("sekundentakt");
    if (zustand == LAEUFT) {
      aktivSeit = millis();                // Wiedergabe zaehlt als Aktivitaet
      statTick();
      audioZeit();
    }
    if (imSpiel()) spielTick();
    sperrePruefen();
    statSpeichern(false);
    wegmarke("stellen");
    stellenPflegen();
    wegmarke("sekundentakt");
    static const char *ANZ_TXT[] = { "player", "uhr", "aus", "debug", "anim", "spiel", "rennen", "alben", "burg", "steine", "lava", "feuer", "neu" };
    char st[64];
    snprintf(st, sizeof(st), "%s, %s, Album %u Folge %u, Vol %u", zustandTxt(),
             ANZ_TXT[anzeige], albumCur, cur + 1, vol);
    logbuchTakt(st);
    static bool uhrNotiert = false;
    struct tm jetzt;
    if (!uhrNotiert && zeitLokal(&jetzt)) {
      uhrNotiert = true;
      logbuchDatei("Uhr: %02d.%02d.%04d %02d:%02d:%02d", jetzt.tm_mday, jetzt.tm_mon + 1,
                   jetzt.tm_year + 1900, jetzt.tm_hour, jetzt.tm_min, jetzt.tm_sec);
    }
    if (anzeige == ANZ_PLAYER) {
      if (sdOk && albumCount && coverVon == albumCur && bildGewuenscht() != coverBild) {
        wegmarke("bildwechsel");
        drawCover();                       // naechstes Bild der Folge
      }
      drawTime(); drawBar();
    }
  }

  // Lautstaerke nach der Anzeigedauer wieder auf Fortschritt umstellen
  static bool warVol = false;
  bool istVol = volMode();
  if (warVol && !istVol && anzeige == ANZ_PLAYER) { drawBar(); drawTime(true); }
  warVol = istVol;

  wegmarke("anim");
  animUpdate();                            // Countdown, Rakete, Schloss, Roehre
  if (spulHell && millis() - spulSeit >= SPUL_HELL_MS) {   // Pfeil wieder normal
    spulHell = 0;
    if (anzeige == ANZ_PLAYER) drawCover();
  }
  wegmarke("leben");
  lebenUpdate();                           // Bewegung im Albumbild
  wegmarke("spiel");
  spielUpdate();
  rennenUpdate();
  burgUpdate();
  steineUpdate();
  lavaUpdate();
  feuerUpdate();
  spielMerken();
  wegmarke("idle");
  ruheUpdate();                            // vor der Langweil-Anzeige: dunkel bleibt dunkel
  if (debugAn) debugUpdate();              // Debugbild statt Langweil-Anzeige
  else         idleUpdate();
  lichtUpdate();
  wegmarke("zeigen");
  tft.zeigen();
  wegmarke("pause");
  delay(5);
}

// ------------------------------------------------- SD-Karte als Laufwerk
// Beim Einschalten Gruen halten: Das Geraet meldet sich dann am Rechner als
// Wechseldatentraeger statt als Musikbox. So lassen sich Folgen und Bilder
// aufspielen, ohne die Karte herauszunehmen. Aus dem Netz geht dasselbe mit
// POST /api/cmd do=laufwerk.
//
// Beide Seiten duerfen NIE gleichzeitig schreiben - deshalb ein eigener
// Modus, in dem die Box selbst die Karte nicht anfasst. Zurueck geht es mit
// dem weissen Taster oder mit "Auswerfen" am Rechner.
//
// Sonst haengt der Anschluss am fest verdrahteten USB Serial/JTAG des Chips
// (COM-Port zum Flashen und Mitlesen). Erst hier schaltet TinyUSB ihn auf
// USB OTG um, vor dem Neustart wird er zurueckgegeben.
#include <USB.h>
#include <USBMSC.h>
#include <soc/rtc_cntl_reg.h>

static USBMSC msc;
static volatile bool mscAuswurf = false;

// Der Rechner fordert oft mehrere Sektoren am Stueck an. readRAW liest aber
// immer nur einen - also muss hier ueber die angeforderte Laenge geschleift
// werden. Ein einzelner Sektor mit voller Laengenmeldung fuehrt dazu, dass
// Windows die Partitionstabelle als beschaedigt ansieht.
// Gelesen wird ueber einen internen Zwischenpuffer, nicht direkt ins PSRAM.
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
  logbuch.println("Laufwerkmodus");
  tft.fillScreen(ST77XX_BLACK);
  textMitte("USB-Laufwerk", MITTE_X, 60, &FreeSansBold12pt7b, ST77XX_WHITE);
  textMitte("Zum Beenden auswerfen", MITTE_X, 100, &FreeSansBold9pt7b, C_MUTED);
  textMitte("oder Weiss druecken", MITTE_X, 122, &FreeSansBold9pt7b, C_MUTED);

  // Vor dem Start von USB die entscheidenden Sektoren selbst pruefen.
  // Sektor 0 traegt die Partitionstabelle, der Partitionsanfang den
  // Bootsektor des Dateisystems. Beide muessen mit 55 AA enden.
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

  // Gemeldete Kapazitaet - genau dieser Wert geht per READ CAPACITY an
  // Windows.
  uint32_t sekt = SD.numSectors();
  tft.setTextColor(C_MUTED);
  tft.setCursor(50, 192);
  tft.printf("%lu Sektoren", (unsigned long)sekt);
  tft.zeigen();

  diagMagic = DIAG_MAGIC;
  diagSekt = diagFehler = diagMax = diagOff = 0;
  diagSchreib = diagLetzte = diagBoot3 = 0;
  diagErste = 0xFFFFFFFF;
  diagStackMin = 0xFFFFFFFF;

  msc.vendorID("Levion");
  msc.productID("Speakerrocket");
  msc.productRevision("1.0");
  msc.onRead(mscRead);
  msc.onWrite(mscWrite);
  msc.onStartStop(mscStartStop);
  msc.mediaPresent(true);
  msc.begin(sekt, 512);
  Serial.end();                            // der Rechner soll den COM-Port abmelden
  delay(300);
  USB.begin();

  // Ab hier die Karte nicht mehr anfassen - die USB-Aufgabe braucht sie
  // allein. Gleichzeitige Zugriffe zerstoeren die Daten.
  while (!mscAuswurf && tastenJetzt != T_WEISS) delay(20);
  delay(500);                              // Antwort auf "Auswerfen" noch zustellen
  CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL | RTC_CNTL_SW_USB_PHY_SEL);
  esp_restart();
}
