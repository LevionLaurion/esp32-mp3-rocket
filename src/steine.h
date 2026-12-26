// speakerrocket - Steinespiel: fallende Steine zu vollen Reihen legen
//
//   Gruen, Rot       = links, rechts; halten schiebt weiter
//   Gruen und Rot    = drehen (zusammen, oder eine halten und die andere tippen)
//   Weiss            = ganz fallen lassen; auf der Tafel: zum Autorennen
//   Bild             = links, rechts antippen: schieben, Mitte: drehen, unten oder
//                      nach unten wischen: fallen lassen, Note rechts unten: Musik an, aus
// Der erste der beiden Taster wirkt erst nach TS_WARTE_MS, damit der Doppelgriff nicht
// zuckt. Kommt der zweite etwas spaeter (TS_PAAR_MS), wird das Schieben zurueckgenommen.
//
// Jedes Spiel faengt bei Stufe 1 an, alle TS_REIHEN Reihen geht es schneller. Der Rekord
// (Punkte) liegt im NVS unter "steinbest". Die sieben Formen kommen aus einem gemischten
// Beutel: jede einmal, dann wird neu gemischt.
//
// Gemalt wird je Kaestchen nur, was sich aendert: tsGemalt haelt fest, was dort steht.
//
// Musik: eigene Fassung des Volkslieds Korobeiniki (tools/sounds/steine.py). Die Klaenge
// mischt effekt() in main.cpp darueber. Fehlt die Datei, laufen Toene der anderen Spiele.

#pragma once

#define TS_B          10             // Spalten
#define TS_H          22             // Zeilen, die obersten TS_VOR sieht man nicht
#define TS_VOR        2
#define TS_Z          12             // Kantenlaenge eines Kaestchens
#define TS_X0         26
#define TS_Y0         20
#define TS_PX         156            // Spalte rechts: naechster Stein, Punkte, Stufe, Hilfe
#define TS_PB         66
#define TS_REIHEN     8              // so viele Reihen je Stufe
#define TS_WARTE_MS   45
#define TS_PAAR_MS    150
#define TS_HALT_MS    260            // gehalten: so lange bis zum zweiten Schritt, dann je
#define TS_NOCH_MS    75
#define TS_LIEGT_MS   500            // so lange laesst sich ein aufgesetzter Stein noch schieben
#define TS_WEG_MS     420            // volle Reihen blinken und verschwinden
#define TS_HELL_MS    90             // gelegter Stein leuchtet kurz
#define TS_VOLL_MS    45             // Ende: je Zeile grau

#define STEINE_MUSIK  "/system/steine_musik.wav"

enum TsPhase : uint8_t { TS_TAFEL, TS_SPIEL, TS_WEG, TS_VOLL, TS_ENDE };

// Formen I O T S Z J L: Kantenlaenge des Kastens, in dem gedreht wird, und vier Kaestchen x, y
static const uint8_t TS_KASTEN[8] = { 0, 4, 2, 3, 3, 3, 3, 3 };
static const uint8_t TS_FORM[8][4][2] = {
  { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } }, { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } }, { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } },
  { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }, { { 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 } }, { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 } },
  { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } }, { { 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 } } };
static const uint8_t TS_FARBE[9][3] = { { 0, 0, 0 }, { 40, 200, 235 }, { 250, 205, 40 }, { 175, 85, 230 }, { 70, 205, 80 },
                                        { 235, 60, 55 }, { 65, 110, 240 }, { 250, 145, 35 }, { 120, 124, 136 } };
static const uint8_t TS_GRUND[6][3] = { { 24, 34, 92 }, { 64, 26, 92 }, { 14, 66, 76 }, { 92, 34, 40 }, { 24, 72, 40 }, { 88, 62, 20 } };

static uint8_t  tsFeld[TS_H][TS_B];
static uint8_t  tsGemalt[TS_H][TS_B];            // was im Bild steht, 255 = unbekannt
static uint8_t  tsPhase = TS_TAFEL, tsArt = 1, tsDreh = 0, tsNaechst = 1, tsBeutel[7], tsBeutelN = 0;
static int8_t   tsX = 0, tsY = 0, tsTief = 0;
static uint32_t tsSeit = 0, tsFall = 0, tsBoden = 0;         // Boden: aufgesetzt seit, 0 = faellt
static uint8_t  tsNach = 0, tsVoll = 0;                      // Verschieben am Boden; Zahl voller Reihen
static bool     tsReihe[TS_H];
static int8_t   tsHell[4][2];
static uint32_t tsHellSeit = 0;
static uint16_t tsReihen = 0, tsStufe = 1, tsRekord = 0;
static uint32_t tsPunkte = 0;
static bool     tsNeuRekord = false, tsHudNeu = false;
// Taster
static uint8_t  tsUnten = 0;                                 // Gruen und Rot, wie sie gemeldet wurden
static int8_t   tsWarte = 0, tsLetzt = 0, tsZieht = 0;       // -1 links, 1 rechts: wartet, gerade geschoben, gehalten
static bool     tsPaar = false;                              // gedreht: erst loslassen, dann wieder schieben
static uint32_t tsDruck = 0, tsWieder = 0;
// Musik
static bool     tsMusikAn = true, tsMusikFehlt = false;

static uint16_t tsRgb(int f, int teil) { return rgb565(TS_FARBE[f][0] * teil / 100, TS_FARBE[f][1] * teil / 100, TS_FARBE[f][2] * teil / 100); }

static void tsZellen(int art, int dreh, int x, int y, int8_t (*z)[2]) {
  int n = TS_KASTEN[art];
  for (int i = 0; i < 4; i++) {
    int a = TS_FORM[art][i][0], b = TS_FORM[art][i][1];
    for (int d = 0; d < dreh; d++) { int t = a; a = n - 1 - b; b = t; }
    z[i][0] = x + a;
    z[i][1] = y + b;
  }
}
static bool tsPasst(int art, int dreh, int x, int y) {
  int8_t z[4][2];
  tsZellen(art, dreh, x, y, z);
  for (auto &k : z) if (k[0] < 0 || k[0] >= TS_B || k[1] < 0 || k[1] >= TS_H || tsFeld[k[1]][k[0]]) return false;
  return true;
}
static uint32_t tsZeit(uint32_t t) { return t ? t : 1; }    // 0 heisst: keine
static uint32_t tsFallMs() {                                 // je Zeile
  static const uint16_t MS[] = { 900, 780, 670, 570, 480, 400, 335, 280, 235, 200, 170, 145 };
  return MS[min((int)tsStufe, 12) - 1];
}

// ---- Malen
static void tsKasten(int x, int y, int f, int teil = 100) {  // ein Stein, 11 x 11
  tft.fillRect(x, y, TS_Z - 1, TS_Z - 1, tsRgb(f, teil));
  tft.fillRect(x, y, TS_Z - 1, 2, tsRgb(f, teil * 125 / 100 > 100 ? 100 : teil * 125 / 100));
  tft.fillRect(x, y + TS_Z - 3, TS_Z - 1, 2, tsRgb(f, teil * 60 / 100));
  tft.fillRect(x + TS_Z - 3, y, 2, TS_Z - 1, tsRgb(f, teil * 72 / 100));
  tft.fillRect(x + 2, y + 2, 3, 2, rgb565(255, 255, 255));
}
// Werte: 0 leer, 1 bis 7 Stein, 8 grau, 9 weiss, 10 + f Schatten
static void tsZelleMalen(int r, int c, uint8_t w) {
  int x = TS_X0 + c * TS_Z, y = TS_Y0 + (r - TS_VOR) * TS_Z;
  tft.fillRect(x, y, TS_Z, TS_Z, rgb565(8, 10, 20));
  if (!w) tft.fillRect(x + 5, y + 5, 1, 1, rgb565(60, 66, 90));
  else if (w < 9) tsKasten(x, y, w);
  else if (w == 9) tft.fillRect(x, y, TS_Z - 1, TS_Z - 1, ST77XX_WHITE);
  else tft.drawRect(x, y, TS_Z - 1, TS_Z - 1, tsRgb(w - 10, 62));
}

static void tsNote(int x, int y, bool an) {
  uint16_t c = an ? rgb565(255, 220, 40) : rgb565(110, 114, 130);
  tft.fillCircle(x - 5, y + 5, 3, c);
  tft.fillCircle(x + 5, y + 3, 3, c);
  tft.fillRect(x - 3, y - 7, 2, 12, c);
  tft.fillRect(x + 7, y - 9, 2, 12, c);
  tft.fillTriangle(x - 3, y - 7, x + 8, y - 9, x + 8, y - 6, c);
  tft.fillTriangle(x - 3, y - 7, x - 3, y - 4, x + 8, y - 6, c);
  if (!an) for (int i = 0; i < 2; i++) tft.drawLine(x - 9, y - 8 + i, x + 10, y + 7 + i, ST77XX_RED);
}

static void tsHud() {
  char z[12];
  const uint16_t S = rgb565(8, 10, 20), L = rgb565(150, 158, 190);
  const int m = TS_PX + TS_PB / 2;
  tft.fillRoundRect(TS_PX, 28, TS_PB, 48, 8, S);             // naechster Stein
  int n = TS_KASTEN[tsNaechst], b = (tsNaechst == 2 ? 2 : n) * TS_Z, h = tsNaechst == 1 ? TS_Z : 2 * TS_Z;
  int8_t k[4][2];
  tsZellen(tsNaechst, 0, 0, tsNaechst == 1 ? -1 : 0, k);
  for (auto &q : k) tsKasten(m - b / 2 + q[0] * TS_Z, 52 - h / 2 + q[1] * TS_Z, tsNaechst);
  tft.fillRoundRect(TS_PX, 82, TS_PB, 46, 8, S);
  textMitte("Punkte", m, 99, &FreeSansBold9pt7b, L);
  snprintf(z, sizeof(z), "%u", (unsigned)tsPunkte);
  textMitte(z, m, 121, &FreeSansBold9pt7b, ST77XX_WHITE);
  tft.fillRoundRect(TS_PX, 134, TS_PB, 46, 8, S);
  textMitte("Stufe", m, 151, &FreeSansBold9pt7b, L);
  snprintf(z, sizeof(z), "%u", tsStufe);
  textMitte(z, m, 173, &FreeSansBold9pt7b, ST77XX_WHITE);
  // Hilfe: Gruen und Rot = drehen, Weiss = fallen lassen
  tft.fillRoundRect(TS_PX, 186, TS_PB, 46, 8, S);
  tft.fillCircle(TS_PX + 12, 199, 5, ST77XX_GREEN);
  tft.fillCircle(TS_PX + 25, 199, 5, ST77XX_RED);
  tft.drawCircle(TS_PX + 50, 199, 7, ST77XX_WHITE);
  tft.drawCircle(TS_PX + 50, 199, 6, ST77XX_WHITE);
  tft.fillRect(TS_PX + 51, 190, 8, 9, S);
  tft.fillTriangle(TS_PX + 53, 199, TS_PX + 61, 199, TS_PX + 57, 204, ST77XX_WHITE);
  tft.fillCircle(TS_PX + 18, 219, 5, ST77XX_WHITE);
  tft.fillRect(TS_PX + 49, 211, 3, 8, ST77XX_WHITE);
  tft.fillTriangle(TS_PX + 44, 218, TS_PX + 56, 218, TS_PX + 50, 225, ST77XX_WHITE);
  tft.fillRoundRect(TS_PX + 16, 236, 34, 24, 8, S);
  tsNote(m, 248, tsMusikAn);
}

static void tsAllesMalen() {
  const uint8_t *g = TS_GRUND[(tsStufe - 1) % 6];
  for (int y = 0; y < LCD_H; y += 8) {
    int t = 100 - 70 * y / LCD_H;
    tft.fillRect(0, y, LCD_B, 8, rgb565(g[0] * t / 100, g[1] * t / 100, g[2] * t / 100));
  }
  uint32_t s = 77;                                           // Sterne, immer dieselben
  for (int i = 0; i < 60; i++) {
    s = s * 1103515245u + 12345u;
    int d = 1 + (s >> 28 & 1);
    tft.fillRect((s >> 8) % (LCD_B - 2), (s >> 16) % (LCD_H - 2), d, d, rgb565(170, 180, 220));
  }
  tft.fillRect(TS_X0 - 3, TS_Y0 - 3, TS_B * TS_Z + 5, (TS_H - TS_VOR) * TS_Z + 5, rgb565(190, 196, 220));
  tft.fillRect(TS_X0 - 1, TS_Y0 - 1, TS_B * TS_Z + 1, (TS_H - TS_VOR) * TS_Z + 1, rgb565(8, 10, 20));
  memset(tsGemalt, 255, sizeof(tsGemalt));
  tsHud();
  tsHudNeu = false;
}

static void tsFeldMalen(uint32_t jetzt) {
  static uint8_t w[TS_H][TS_B];
  memcpy(w, tsFeld, sizeof(w));
  if (tsPhase == TS_SPIEL) {
    int8_t z[4][2];
    if (tsHellSeit && jetzt - tsHellSeit < TS_HELL_MS) for (auto &k : tsHell) if (k[1] >= 0) w[k[1]][k[0]] = 9;
    int y = tsY;                                             // Schatten: hier landet er
    while (tsPasst(tsArt, tsDreh, tsX, y + 1)) y++;
    tsZellen(tsArt, tsDreh, tsX, y, z);
    for (auto &k : z) w[k[1]][k[0]] = 10 + tsArt;
    tsZellen(tsArt, tsDreh, tsX, tsY, z);
    for (auto &k : z) w[k[1]][k[0]] = tsArt;
  } else if (tsPhase == TS_WEG) {
    int d = jetzt - tsSeit;
    for (int r = 0; r < TS_H; r++)
      for (int c = 0; c < TS_B && tsReihe[r]; c++) {
        if (d < 200) { if (d / 50 % 2 == 0) w[r][c] = 9; }
        else if (abs(2 * c - (TS_B - 1)) < (d - 200) * 11 / (TS_WEG_MS - 200)) w[r][c] = 0;     // von der Mitte aus weg
        else w[r][c] = 9;
      }
  }
  for (int r = TS_VOR; r < TS_H; r++)
    for (int c = 0; c < TS_B; c++) if (w[r][c] != tsGemalt[r][c]) tsZelleMalen(r, c, tsGemalt[r][c] = w[r][c]);
}

static void tsTafelMalen(bool start) {
  char z[20];
  tft.fillRoundRect(44, 76, 152, 122, 18, ST77XX_BLACK);
  tft.drawRoundRect(44, 76, 152, 122, 18, ST77XX_WHITE);
  if (start) tft.fillTriangle(104, 86, 104, 130, 142, 108, ST77XX_GREEN);
  else {
    snprintf(z, sizeof(z), "%u", (unsigned)tsPunkte);
    textMitte(z, MITTE_X, 119, tsPunkte > 9999 ? &FreeSansBold12pt7b : &FreeSansBold24pt7b, ST77XX_WHITE);
  }
  if (!start && tsNeuRekord) textMitte("Rekord!", MITTE_X, 148, &FreeSansBold12pt7b, rgb565(255, 220, 40));
  else if (tsRekord) {
    snprintf(z, sizeof(z), "Rekord %u", tsRekord);
    textMitte(z, MITTE_X, start ? 155 : 148, &FreeSansBold9pt7b, C_VOL_FG);
  }
  if (start) bgWechselBild(MITTE_X, 178, SPIEL_RENNEN);
  else tft.fillTriangle(110, 162, 110, 188, 132, 175, ST77XX_GREEN);
}

// ---- Klang: ueber die Musik gemischt, ohne Musik als Datei der anderen Spiele
static void tsKlang(uint8_t art) {
  if (tonLaeuft(STEINE_MUSIK)) { effekt(art); return; }
  tonSpielen(art == EFF_LEGEN ? BURG_TON_TREFFER : art == EFF_VIER ? BURG_TON_FERTIG : RENN_TON_PLING);
}

static void tsMusik(uint32_t jetzt) {
  static uint32_t seit = 0;
  bool soll = anzeige == ANZ_STEINE && tsMusikAn && (tsPhase == TS_SPIEL || tsPhase == TS_WEG);
  if (tonLaeuft(STEINE_MUSIK)) { if (!soll) tonStop(); return; }
  if (!soll || tsMusikFehlt || jetzt - seit < 300) return;
  seit = jetzt;
  tonSpielen(STEINE_MUSIK);                                  // von vorn, auch wenn sie zu Ende war
  tsMusikFehlt = !tonLaeuft(STEINE_MUSIK);
}

// ---- Ablauf
static void tsPhaseSetzen(uint8_t p) {
  tsPhase = p;
  tsSeit = millis();
  rennPhase = p == TS_SPIEL ? 13 : p == TS_WEG ? 14 : p == TS_VOLL ? 3 : 12;
  rennSeit = tsSeit;
}

static uint8_t tsZiehen() {                                  // naechste Form aus dem Beutel
  if (!tsBeutelN) {
    for (int i = 0; i < 7; i++) tsBeutel[i] = i + 1;
    for (int i = 6; i > 0; i--) { int j = esp_random() % (i + 1); uint8_t t = tsBeutel[i]; tsBeutel[i] = tsBeutel[j]; tsBeutel[j] = t; }
    tsBeutelN = 7;
  }
  return tsBeutel[--tsBeutelN];
}

static void tsNeu(uint32_t jetzt) {                          // naechster Stein von oben
  tsArt = tsNaechst;
  tsNaechst = tsZiehen();
  tsDreh = 0;
  tsX = tsArt == 2 ? 4 : 3;
  tsY = tsTief = 1;
  tsFall = jetzt;
  tsBoden = 0;
  tsNach = 0;
  tsLetzt = 0;
  if (tsZieht) tsWieder = jetzt + TS_HALT_MS;                // gehalten: nicht gleich weiterrutschen
  tsHudNeu = true;
  for (int i = 0; i < 3; i++) rennRgb[i] = TS_FARBE[tsArt][i];
  tsPhaseSetzen(TS_SPIEL);
  if (tsPasst(tsArt, tsDreh, tsX, tsY)) return;
  tsPhaseSetzen(TS_VOLL);                                    // kein Platz mehr
  tsHellSeit = 0;
  if (tonLaeuft(STEINE_MUSIK)) tonStop();
  tonSpielen(RENN_TON_BUMM);
}

static void zeigeSteine() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  tsRekord = nvs.isKey("steinbest") ? nvs.getUShort("steinbest", 0) : 0;
  tsMusikAn = !nvs.isKey("steinstumm") || !nvs.getUShort("steinstumm", 0);
  static const char *BILD[5] = { "7.........", "7...3...66", "77.333.556", "4411115526", ".442222.26" };    // nur fuer die Tafel
  memset(tsFeld, 0, sizeof(tsFeld));
  for (int r = 0; r < 5; r++) for (int c = 0; c < TS_B; c++) if (BILD[r][c] != '.') tsFeld[TS_H - 5 + r][c] = BILD[r][c] - '0';
  tsStufe = 1;
  tsPunkte = tsReihen = 0;
  tsNaechst = 3;
  anzeige = ANZ_STEINE;
  aktivSeit = millis();
  rennPolizei = 0;
  tsPhaseSetzen(TS_TAFEL);
  tsAllesMalen();
  tsFeldMalen(millis());
  tsTafelMalen(true);
  if (wecken) blkBlende(BLK_HELL);
}

static void tsStarten() {
  memset(tsFeld, 0, sizeof(tsFeld));
  tsStufe = 1;
  tsPunkte = tsReihen = 0;
  tsNeuRekord = tsMusikFehlt = false;
  tsBeutelN = 0;
  tsHellSeit = 0;
  tsWarte = tsZieht = 0;
  tsPaar = true;                                             // der Taster von eben schiebt nicht
  tsNaechst = tsZiehen();
  tsNeu(millis());
  tsAllesMalen();
  tsFeldMalen(millis());
}

static void tsBewegt(uint32_t jetzt) {                       // am Boden geschoben oder gedreht: etwas mehr Zeit
  if (tsBoden && tsNach < 12) { tsNach++; tsBoden = tsZeit(jetzt); }
}
static bool tsSchieben(int d) {
  if (tsPhase != TS_SPIEL || !tsPasst(tsArt, tsDreh, tsX + d, tsY)) return false;
  tsX += d;
  tsBewegt(millis());
  return true;
}
static void tsDrehen() {
  if (tsPhase != TS_SPIEL || tsArt == 2) return;
  static const int8_t P[9][2] = { { 0, 0 }, { -1, 0 }, { 1, 0 }, { 0, 1 }, { -1, 1 }, { 1, 1 }, { 0, -1 }, { -2, 0 }, { 2, 0 } };
  int d = (tsDreh + 1) % 4;
  for (auto &p : P)                                          // an der Wand oder am Boden etwas ausweichen
    if (tsPasst(tsArt, d, tsX + p[0], tsY + p[1])) { tsX += p[0]; tsY += p[1]; tsDreh = d; tsBewegt(millis()); return; }
}

static void tsLegen(uint32_t jetzt) {
  int8_t z[4][2];
  tsZellen(tsArt, tsDreh, tsX, tsY, z);
  for (int i = 0; i < 4; i++) {
    tsFeld[z[i][1]][z[i][0]] = tsArt;
    tsHell[i][0] = z[i][0];
    tsHell[i][1] = z[i][1];
  }
  tsHellSeit = tsZeit(jetzt);
  tsVoll = 0;
  for (int r = 0; r < TS_H; r++) {
    tsReihe[r] = true;
    for (int c = 0; c < TS_B; c++) tsReihe[r] &= tsFeld[r][c] != 0;
    tsVoll += tsReihe[r];
  }
  if (!tsVoll) { tsKlang(EFF_LEGEN); tsNeu(jetzt); return; }
  rennZahl = tsVoll;
  tsPhaseSetzen(TS_WEG);
  tsKlang(tsVoll >= 4 ? EFF_VIER : EFF_REIHE);
}

static void tsReihenWeg(uint32_t jetzt) {
  static const uint16_t P[5] = { 0, 10, 30, 60, 100 };
  int z = TS_H - 1;
  for (int r = TS_H - 1; r >= 0; r--) if (!tsReihe[r]) { if (z != r) memcpy(tsFeld[z], tsFeld[r], TS_B); z--; }
  for (; z >= 0; z--) memset(tsFeld[z], 0, TS_B);
  tsPunkte += P[min((int)tsVoll, 4)] * tsStufe;
  tsReihen += tsVoll;
  tsHellSeit = 0;
  uint16_t s = 1 + tsReihen / TS_REIHEN;
  bool hoch = s != tsStufe;
  tsStufe = s;
  tsNeu(jetzt);
  if (hoch) { tsAllesMalen(); if (tsPhase == TS_SPIEL) tsKlang(EFF_STUFE); }
}

static void tsFallenLassen() {
  if (tsPhase != TS_SPIEL) return;
  while (tsPasst(tsArt, tsDreh, tsX, tsY + 1)) tsY++;
  tsLegen(millis());
}

static bool tsAnfang() {                                     // Tafel oder Ende: jeder Taster faengt an
  if (tsPhase == TS_TAFEL || (tsPhase == TS_ENDE && millis() - tsSeit > 700)) { tsStarten(); return true; }
  return tsPhase != TS_SPIEL;
}

static void steineTaste(uint8_t neu) {
  const uint8_t beide = T_GRUEN | T_ROT;
  uint32_t jetzt = millis();
  uint8_t vorher = tsUnten & tastenJetzt;
  tsUnten = (vorher | neu) & beide;
  if (tsPhase == TS_TAFEL && (neu & T_WEISS)) { zeigeRennen(); return; }
  if (tsAnfang()) return;
  if (neu & T_WEISS) { tsWarte = 0; tsFallenLassen(); return; }
  if (!(neu & beide)) return;
  if (tsUnten == beide) {                                    // zusammen: drehen
    if (!tsWarte && tsLetzt && jetzt - tsDruck < TS_PAAR_MS && tsPasst(tsArt, tsDreh, tsX - tsLetzt, tsY)) tsX -= tsLetzt;
    tsWarte = tsLetzt = tsZieht = 0;
    tsPaar = true;
    tsDrehen();
    return;
  }
  tsPaar = false;
  tsWarte = neu & T_GRUEN ? -1 : 1;
  tsLetzt = tsZieht = 0;
  tsDruck = jetzt;
}

static void tsHalten(uint32_t jetzt) {                       // je Durchlauf: wartender Schritt, gehaltener Taster
  uint8_t h = tastenJetzt & (T_GRUEN | T_ROT);
  if (!h) tsPaar = false;
  if (tsWarte) {
    bool noch = h & (tsWarte < 0 ? T_GRUEN : T_ROT);
    if (noch && jetzt - tsDruck < TS_WARTE_MS) return;
    tsLetzt = tsSchieben(tsWarte) ? tsWarte : 0;
    tsZieht = tsWarte;
    tsWieder = tsDruck + TS_HALT_MS;
    tsWarte = 0;
  }
  if (!tsZieht) return;
  if (tsPaar || h != (tsZieht < 0 ? T_GRUEN : T_ROT)) { tsZieht = 0; return; }
  if ((int32_t)(jetzt - tsWieder) < 0) return;
  tsLetzt = 0;
  tsSchieben(tsZieht);
  tsWieder = jetzt + TS_NOCH_MS;
}

static void steineGeste(uint8_t art, int x, int y) {
  if (art == G_TIPP && x >= TS_PX && y >= 232) {             // Note: Musik an, aus
    if (tsPhase == TS_TAFEL || tsPhase == TS_ENDE || tsPhase == TS_SPIEL) {
      tsMusikAn = !tsMusikAn;
      nvs.putUShort("steinstumm", !tsMusikAn);
      tsMusikFehlt = false;
      tft.fillRoundRect(TS_PX + 16, 236, 34, 24, 8, rgb565(8, 10, 20));
      tsNote(TS_PX + TS_PB / 2, 248, tsMusikAn);
    }
    return;
  }
  if (tsPhase == TS_TAFEL && art == G_TIPP && y > 162 && y < 200) { zeigeRennen(); return; }
  if (tsAnfang()) return;
  if (art == G_LINKS || art == G_RECHTS) { tsSchieben(art == G_LINKS ? -1 : 1); return; }
  if (art == G_RUNTER || (art == G_TIPP && y > 225)) { tsFallenLassen(); return; }
  if (art != G_TIPP || (x >= 62 && x <= 116)) { tsDrehen(); return; }
  tsSchieben(x < 62 ? -1 : 1);
}

static void steineUpdate() {
  uint32_t jetzt = millis();
  tsMusik(jetzt);
  if (anzeige != ANZ_STEINE || tsPhase == TS_TAFEL || tsPhase == TS_ENDE) return;
  if (tsPhase == TS_SPIEL) {
    tsHalten(jetzt);
    if (!tsPasst(tsArt, tsDreh, tsX, tsY + 1)) {             // sitzt auf
      if (!tsBoden) tsBoden = tsZeit(jetzt);
      else if (jetzt - tsBoden >= TS_LIEGT_MS) tsLegen(jetzt);
    } else if (tsBoden) {                                    // wieder frei, etwa ueber eine Kante geschoben
      tsBoden = 0;
      tsFall = jetzt;
    } else if (jetzt - tsFall >= tsFallMs()) {
      tsY++;
      tsFall = jetzt;
      if (tsY > tsTief) { tsTief = tsY; tsNach = 0; }
    }
  } else if (tsPhase == TS_WEG) {
    if (jetzt - tsSeit >= TS_WEG_MS) tsReihenWeg(jetzt);
  } else {                                                   // vorbei: von unten grau
    int n = (jetzt - tsSeit) / TS_VOLL_MS;
    for (int r = TS_H - 1; r >= TS_VOR && r >= TS_H - n; r--) for (int c = 0; c < TS_B; c++) if (tsFeld[r][c]) tsFeld[r][c] = 8;
    if (n > TS_H + 6) {
      logbuch.printf("Steine: %u Punkte, %u Reihen, Stufe %u\n", (unsigned)tsPunkte, tsReihen, tsStufe);
      uint16_t p = min((uint32_t)65535, tsPunkte);
      tsNeuRekord = p > tsRekord;
      if (tsNeuRekord) { tsRekord = p; nvs.putUShort("steinbest", p); }
      tsPhaseSetzen(TS_ENDE);
      aktivSeit = jetzt;
      tsFeldMalen(jetzt);
      tsTafelMalen(false);
      if (tsNeuRekord) tonSpielen(BURG_TON_FERTIG);
      return;
    }
  }
  tsFeldMalen(jetzt);
  if (tsHudNeu) { tsHud(); tsHudNeu = false; }
}
