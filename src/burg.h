// speakerrocket - Abrissspiel: mit dem Katapult Haeuser und Burgen einreissen
//
// Links steht das Katapult, rechts das Bauwerk aus Steinen von 8 x 8 Punkten.
//   Gruen halten = spannen (der Balken unten steigt und faellt), loslassen = Schuss
//   Rot          = andere Munition (oben im Bild)
//   Weiss        = flach, mittel oder steil werfen; auf der Tafel: zum Steinespiel
//   Bild         = oben antippen: Munition, sonst antippen: spannen, noch einmal: Schuss
// Munition: Stein (immer), Bombe, Dreierstein (teilt sich oben), Feuer (nur Holz,
// Daecher und Stoff brennen, das Feuer wandert) und die Riesenkugel. Ausser dem
// Stein gibt es von jeder nur ein paar je Bauwerk, die Schatzkiste bringt eine
// Riesenkugel dazu.
// Verlieren kann man nicht. Sind BG_ZIEL Prozent weg, faellt der Rest von selbst,
// und die Tafel zeigt, wie viele Versuche (Schuesse) es waren. Dann
// kommt das naechste Bauwerk: zehn feste, danach gewuerfelte. Jedes
// Spiel faengt wieder beim ersten an, wie beim Autorennen; die hoechste erreichte Stufe
// steht als Rekord auf der Tafel (NVS "burgstufe"). Menschen sind keine drin.
//
// Statik statt Physik: ein Stein haelt, wenn unter ihm etwas steht oder er hoechstens
// ein paar Steine weit seitlich an einem haengt, der getragen wird (bgStatik).
// Alles andere faellt, zerspringt oder bleibt als Schutt liegen.
//
// Beim Einschlag vergroessert die Lupe (schirm.h) die Stelle, und es laeuft in Zeitlupe:
// bei jedem Schuss, der trifft, bei Stein und Dreierstein nach dem ersten Mal kuerzer. Alles im
// Spiel, was sich bewegt, geht darum nach bgUhr und nicht nach millis().
//
// Gemalt wird nur, was sich bewegt: das Bild ohne Bauwerk liegt fertig in einem
// zweiten Puffer (bgHg), daraus holt bgGrund() jede Stelle zurueck.
// Gehoert zu main.cpp und wird dort eingebunden, tools/rennen_pc prueft es am PC.

#pragma once

#define BG_BILD_MS     30
#define BG_Z           8             // Kantenlaenge eines Steins
#define BG_SP          16            // Spalten und Zeilen, Zeile 0 ist unten
#define BG_ZL          20
#define BG_X0          104           // linke Kante des Bauwerks
#define BG_BODEN       236           // Oberkante des Bodens
#define BG_G           300.0f        // Punkte je s^2
#define BG_V0          110.0f        // Tempo ohne und mit voller Kraft
#define BG_V1          280.0f
#define BG_SPANN_MS    1500          // so lange von leer bis voll, dann wieder zurueck
#define BG_ZIEL        75            // Prozent
#define BG_KAT_X       42            // Drehpunkt des Katapults
#define BG_KUGEL_X     44            // hier verlaesst die Kugel das Katapult
#define BG_KUGEL_Y     184
#define BG_ARM         34
#define BG_BROCKEN_N   110
#define BG_STAUB_N     56
#define BG_KUGEL_N     3
#define BG_KNALL_N     6
#define BG_SPUR_N      44
#define BG_LUPE        2.0f          // Vergroesserung beim Einschlag
#define BG_LUPE_Y0     48            // dieser Streifen wird vergroessert, Munition und Kraft bleiben stehen
#define BG_LUPE_Y1     251
#define BG_LUPE_VOR    250           // so viele ms Flug vor dem Treffer geht es los
#define BG_LUPE_REIN   320           // ms hinein, nach dem Treffer halten, wieder heraus
#define BG_LUPE_HALT   900
#define BG_LUPE_KURZ   450           // Halten bei Stein und Dreierstein
#define BG_LUPE_RAUS   220
#define BG_ZEITLUPE    0.33f
#define BG_GROSS_MS    900           // so lange steht die gewechselte Munition gross im Bild
#define BG_FEST        10            // so viele feste Bauwerke

#define BURG_TON_SCHUSS   "/system/burg_schuss.wav"      // tools/sounds/burg.py
#define BURG_TON_TREFFER  "/system/burg_treffer.wav"
#define BURG_TON_KNALL    "/system/burg_knall.wav"
#define BURG_TON_EINSTURZ "/system/burg_einsturz.wav"
#define BURG_TON_FERTIG   "/system/burg_fertig.wav"

enum BgPhase : uint8_t { BG_TAFEL, BG_ZIELEN, BG_FLUG, BG_FERTIG, BG_ERGEBNIS };
enum BgArt : uint8_t { BA_LEER, BA_STEIN, BA_HART, BA_HOLZ, BA_DACH, BA_GLAS, BA_TUER, BA_STOFF, BA_KISTE, BA_FAHNE, BA_SCHUTT, BA_N };
enum BgMun : uint8_t { BM_STEIN, BM_BOMBE, BM_DREI, BM_FEUER, BM_RIESE, BM_N };

struct BgStoff { uint8_t leben, haengt; bool brennt; float kost; };    // kost: Schwung je Leben
static const BgStoff BG_STOFF[BA_N] = {
  { 0, 0, false, 0 },    { 2, 3, false, 1 },    { 4, 4, false, 1 },   { 1, 4, true, 1 },
  { 1, 4, true, 0.8f },  { 1, 3, false, 0.4f }, { 1, 3, true, 1 },    { 1, 5, true, 0.3f },
  { 1, 2, false, 0.6f }, { 1, 1, true, 0.1f },  { 1, 0, false, 0.6f } };

struct BgZelle   { uint8_t art, leben, brand; };             // brand: Bilder, die es noch brennt
struct BgBrocken { bool da; uint8_t art; float x, y, vx, vy; };      // x, y = linke obere Ecke
struct BgStaub   { bool da; float x, y, vx, vy; uint8_t gr; uint16_t farbe; uint32_t bis; };
struct BgKugel   { bool da, geteilt; uint8_t art, huepf; float x, y, vx, vy, schwung; };
struct BgKnall   { bool da; int16_t x, y; uint8_t r; uint32_t seit; };
struct BgRand    { int16_t x, y, b, h; };

static BgZelle   bgZ[BG_ZL][BG_SP];
static BgBrocken bgBrocken[BG_BROCKEN_N];
static BgStaub   bgStaub[BG_STAUB_N];
static BgKugel   bgKugel[BG_KUGEL_N];
static BgKnall   bgKnall[BG_KNALL_N];
static uint16_t *bgHg = nullptr;                 // Bild ohne Bauwerk und ohne alles, was sich bewegt
static BgRand    bgAlt[BG_BROCKEN_N + BG_STAUB_N + 40];      // hier ist gerade etwas gemalt
static int       bgAltN = 0;
static struct { int16_t x, y; uint16_t c[4]; } bgSpur[BG_SPUR_N];    // Weg des letzten Schusses, liegt in bgHg
static int       bgSpurN = 0;

static uint8_t   bgPhase = BG_TAFEL, bgMun = BM_STEIN, bgWinkel = 1, bgVorrat[BM_N];
static uint16_t  bgRekord = 1;                              // hoechste erreichte Stufe
static uint16_t  bgStufe = 1, bgSchuesse = 0, bgGanz = 1, bgSteht = 1, bgMarke = 0;   // Marke: letzte Kraft
static uint32_t  bgSeit = 0, bgBild = 0, bgSpannSeit = 0, bgWurfSeit = 0, bgTonSeit = 0;
static bool      bgSpannt = false, bgSpannTipp = false, bgPruefen = false, bgNeu = false, bgHudNeu = false;
static uint8_t   bgTonRang = 0, bgSpurTakt = 0;
static float     bgKraft = 0;
static uint32_t  bgUhr = 0;                                  // ms im Spiel, in Zeitlupe langsamer
static float     bgUhrRest = 0, bgTempo = 1;
enum BgLupe : uint8_t { BL_AUS, BL_REIN, BL_HALT, BL_RAUS };
static uint8_t   bgLupe = BL_AUS;
static bool      bgLupeErst = true, bgLupeKurz = false, bgLupeSchuss = false, bgLupeTraf = false;   // erster Treffer am Bauwerk; schon bei diesem Schuss
static uint32_t  bgLupeSeit = 0, bgLupeBis = 0, bgWackelSeit = 0, bgGrossBis = 0;
static float     bgLupeX = 0, bgLupeY = 0;

static const float BG_WINKEL[3] = { 28 * PI / 180, 45 * PI / 180, 66 * PI / 180 };
static const uint8_t BG_VORRAT[BM_N] = { 0, 3, 3, 2, 1 };

// ---- Bauwerke. # Stein, S harter Stein, H Holz, d Dach, f Fenster, T Tuer,
// w Stoff, g Schatzkiste, F Fahne; die letzte Zeile steht auf dem Boden
static const char *const BG_BAU[BG_FEST] = {
  // Haus
  "......dd........" ".....dddd......." "....dddddd......" "...dddddddd....." "...########....."
  "...#ff##ff#....." "...#ff##ff#....." "...########....." "...#ff#TT##....." "...#ff#TT##....." "...####TT##.....",
  // Turm
  ".......F........" ".....#.##.#....." ".....######....." "......####......" "......#ff#......" "......#ff#......"
  "......####......" "......####......" "......#ff#......" "......#ff#......" "......####......" "......#TT#......"
  ".....##TT##....." ".....##TT##.....",
  // Scheune mit Speicher
  "...........dd..." "....dd....dddd.." "...dddd...HHHH.." "..dddddd..HHHH.." ".dddddddd.HHHH.." ".HHHHHHHH.HffH.."
  ".HffHHffH.HffH.." ".HffHHffH.HHHH.." ".HHHTTHHH.HHHH.." ".HHHTTHHH.HggH.." ".HHHTTHHH.HHHH..",
  // Burg
  "F..............F" "#.##........##.#" "####........####" "#ff#........#ff#" "#ff#........#ff#" "####........####"
  "####.#.##.#.####" "################" "######gg########" "######TTTT######" "######TTTT######" "######TTTT######",
  // Hochhaus
  "........F......." "....########...." "....#ff##ff#...." "....#ff##ff#...." "....########...." "....#ff##ff#...."
  "....#ff##ff#...." "....########...." "....#ff##ff#...." "....#ff##ff#...." "....########...." "....#ff##ff#...."
  "....#ff##ff#...." "....########...." "....###TT###...." "....###TT###....",
  // Piratenschiff
  ".......F........" "....wwwHwww....." "....wwwHwww....." "....wwwHwww....." ".......H........" "..F.wwwHwww....."
  "..H.wwwHwww..F.." "..H....H.....H.." "HHH....H....HHH." "HHHHHHHHHHHHHHH." ".HHfHHfHHfHHHH.." ".HHHHHHggHHHH..."
  "..HHHHHHHHHH...." "...HHHHHHHH.....",
  // Bruecke mit Tuermen
  "..dd........dd.." ".dddd......dddd." ".####......####." ".#ff#......#ff#." ".####......####." ".####.F..F.####."
  "################" "################" "##.###....###.##" "##..##....##..##" "##..##.gg.##..##" "##..##.HH.##..##",
  // Pyramide
  ".......F........" "......SS........" ".....####......." "....##SS##......" "...###gg###....." "..####gg####...."
  ".#####SS#####..." "#######TT#####.." "#######TT######.",
  // Schloss
  ".......dd......." "..F...dddd...F.." "..d...dddd...d.." ".ddd..####..ddd." "ddddd.#ff#.ddddd" ".###..#ff#..###."
  ".#f#..####..#f#." ".#f#.######.#f#." ".###.#ffff#.###." ".##############." ".##ff######ff##." ".##ff##TT##ff##."
  ".######TT######." ".######TT######.",
  // Grosse Burg
  "F......F.......F" "S.S...dddd...S.S" "SSS..dddddd..SSS" "SfS..######..SfS" "SfS..#ffff#..SfS" "SSS..######..SSS"
  "SSS.#.####.#.SSS" "SSS##########SSS" "SSS##ff##ff##SSS" "SSS##ff##ff##SSS" "SSS####gg####SSS" "SSSSSS#TT#SSSSSS"
  "SSSSSS#TT#SSSSSS" "SSSSSS#TT#SSSSSS" };

static bool bgFest(int c, int r) { return c >= 0 && c < BG_SP && r >= 0 && r < BG_ZL && bgZ[r][c].art; }
static int  bgSpalte(float x) { return (int)floorf((x - BG_X0) / BG_Z); }
static int  bgZeile(float y)  { return (int)floorf((BG_BODEN - 1 - y) / BG_Z); }
static int  bgZx(int c) { return BG_X0 + c * BG_Z; }
static int  bgZy(int r) { return BG_BODEN - (r + 1) * BG_Z; }
static int  bgWurf(int n) { return (int)(esp_random() % (uint32_t)n); }
static float bgWurff(float a, float b) { return a + (b - a) * bgWurf(1000) / 1000.0f; }

static void bgTon(const char *pfad, uint8_t rang) {          // wichtige Toene schneiden unwichtige ab
  uint32_t jetzt = millis();
  if (jetzt - bgTonSeit < 700 && rang <= bgTonRang) return;
  bgTonSeit = jetzt;
  bgTonRang = rang;
  tonSpielen(pfad);
}

static void bgSetzen(int c, int r, uint8_t art) {
  if (c < 0 || c >= BG_SP || r < 0 || r >= BG_ZL) return;
  bgZ[r][c] = { art, BG_STOFF[art].leben, 0 };
}

// ---- Statik: wer nicht getragen wird, faellt
static void bgTraeger(uint8_t (*w)[BG_SP]) {                 // Weite bis zum naechsten getragenen Stein, 255 = keiner
  for (int r = 0; r < BG_ZL; r++) {
    for (int c = 0; c < BG_SP; c++) {
      w[r][c] = 255;
      if (!bgZ[r][c].art) continue;
      if (!r) w[r][c] = 0;
      else if (bgZ[r - 1][c].art && w[r - 1][c] <= BG_STOFF[bgZ[r - 1][c].art].haengt) w[r][c] = min(w[r - 1][c], BG_STOFF[bgZ[r][c].art].haengt);
    }
    for (int k = 0; k < 2; k++)                              // einmal nach rechts, einmal nach links
      for (int i = 1; i < BG_SP; i++) {
        int c = k ? BG_SP - 1 - i : i, n = k ? c + 1 : c - 1;
        if (bgZ[r][c].art && bgZ[r][n].art && w[r][n] <= BG_STOFF[bgZ[r][n].art].haengt && w[r][n] + 1 < w[r][c]) w[r][c] = w[r][n] + 1;
      }
  }
}

// Wuerfeln: Tuerme verschiedener Hoehe, dazwischen Mauern
static void bgWuerfeln() {
  int c = bgWurf(2);
  bool kiste = false;
  while (c < BG_SP - 2) {
    int b = min(3 + bgWurf(4), BG_SP - c), h = 6 + bgWurf(8);
    uint8_t wand = bgWurf(100) < 22 ? BA_HOLZ : bgWurf(100) < min(8 + (int)bgStufe, 40) ? BA_HART : BA_STEIN;
    for (int r = 0; r < h; r++)
      for (int i = 0; i < b; i++) bgSetzen(c + i, r, wand);
    for (int r = 4; r + 2 < h; r += 4)                       // Fenster
      for (int i = 1; i < b - 1; i++) { bgSetzen(c + i, r, BA_GLAS); bgSetzen(c + i, r + 1, BA_GLAS); }
    if (b >= 4) for (int r = 0; r < 3; r++) { bgSetzen(c + b / 2 - 1, r, BA_TUER); bgSetzen(c + b / 2, r, BA_TUER); }
    if (!kiste && bgWurf(3) == 0) { bgSetzen(c + 1, 3, BA_KISTE); kiste = true; }
    if (bgWurf(2)) {                                         // Dach oder Zinnen mit Fahne
      for (int r = 0; r * 2 < b; r++)
        for (int i = r; i < b - r; i++) bgSetzen(c + i, h + r, BA_DACH);
    } else {
      for (int i = 0; i < b; i += 2) bgSetzen(c + i, h, wand);
      if (bgWurf(2)) bgSetzen(c + 2, h + 1, BA_FAHNE);
      if (b > 2) bgSetzen(c + 2, h, wand);
    }
    c += b;
    int l = bgWurf(4);                                       // Mauer bis zum naechsten Turm
    if (c + l > BG_SP - 3) l = 0;
    int m = 3 + bgWurf(3);
    for (int i = 0; i < l; i++, c++)
      for (int r = 0; r < m; r++) bgSetzen(c, r, BA_STEIN);
  }
}

static void bgBauen() {
  memset(bgZ, 0, sizeof(bgZ));
  if (bgStufe <= BG_FEST) {
    const char *p = BG_BAU[bgStufe - 1];
    int n = strlen(p) / BG_SP;
    static const char Z[] = "#SHdfTwgF";
    static const uint8_t A[] = { BA_STEIN, BA_HART, BA_HOLZ, BA_DACH, BA_GLAS, BA_TUER, BA_STOFF, BA_KISTE, BA_FAHNE };
    for (int i = 0; i < n * BG_SP; i++)
      for (int k = 0; k < 9; k++) if (p[i] == Z[k]) bgSetzen(i % BG_SP, n - 1 - i / BG_SP, A[k]);
  } else {
    bgWuerfeln();
  }
  static uint8_t w[BG_ZL][BG_SP];                            // was von Anfang an nicht haelt, gar nicht erst bauen
  bgTraeger(w);
  bgGanz = 0;
  for (int r = 0; r < BG_ZL; r++)
    for (int c = 0; c < BG_SP; c++) {
      if (bgZ[r][c].art && w[r][c] > BG_STOFF[bgZ[r][c].art].haengt) bgZ[r][c] = {};
      if (bgZ[r][c].art && bgZ[r][c].art != BA_FAHNE) bgGanz++;
    }
  bgSteht = bgGanz;
}

// ---- Malen
static uint16_t bgMisch(uint16_t a, uint16_t b, int i, int n) {      // i von n Schritten von a nach b
  int r = (a >> 11) + ((b >> 11) - (a >> 11)) * i / n, g = (a >> 5 & 63) + ((b >> 5 & 63) - (a >> 5 & 63)) * i / n;
  return (uint16_t)(r << 11 | g << 5 | ((a & 31) + ((b & 31) - (a & 31)) * i / n));
}

static void bgZelleMalen(int c, int r) {
  const BgZelle &z = bgZ[r][c];
  const int x = bgZx(c), y = bgZy(r);
  auto stein = [&](uint16_t f, uint16_t fuge) {              // Mauer: jede zweite Reihe versetzt
    tft.fillRect(x, y, BG_Z, BG_Z, f);
    tft.fillRect(x, y + 3, BG_Z, 1, fuge);
    tft.fillRect(x, y + 7, BG_Z, 1, fuge);
    tft.fillRect(x + 2, y, 1, 3, fuge);
    tft.fillRect(x + 6, y + 4, 1, 3, fuge);
  };
  switch (z.art) {
    case BA_STEIN: stein(rgb565(176, 170, 160), rgb565(120, 114, 106)); break;
    case BA_HART:  stein(rgb565(112, 118, 136), rgb565(70, 74, 90)); break;
    case BA_HOLZ:
      tft.fillRect(x, y, BG_Z, BG_Z, rgb565(178, 118, 58));
      tft.fillRect(x, y, BG_Z, 1, rgb565(208, 148, 82));
      tft.fillRect(x, y + 7, BG_Z, 1, rgb565(112, 70, 30));
      tft.fillRect(x + (r % 2 ? 2 : 5), y + 1, 1, 6, rgb565(140, 90, 42));
      break;
    case BA_DACH:
      tft.fillRect(x, y, BG_Z, BG_Z, rgb565(206, 62, 46));
      for (int k = 0; k < 2; k++) {
        tft.fillRect(x, y + 3 + k * 4, BG_Z, 1, rgb565(140, 32, 26));
        tft.fillRect(x + (k ? 1 : 5), y + k * 4, 1, 3, rgb565(140, 32, 26));
      }
      break;
    case BA_GLAS:
      tft.fillRect(x, y, BG_Z, BG_Z, rgb565(80, 60, 44));
      tft.fillRect(x + 1, y + 1, 6, 6, rgb565(255, 224, 120));
      tft.fillRect(x + 1, y + 4, 6, 1, rgb565(80, 60, 44));
      break;
    case BA_TUER:
      tft.fillRect(x, y, BG_Z, BG_Z, rgb565(116, 66, 28));
      tft.fillRect(x + 3, y, 1, BG_Z, rgb565(78, 42, 16));
      tft.fillRect(x + 7, y, 1, BG_Z, rgb565(78, 42, 16));
      break;
    case BA_STOFF:
      tft.fillRect(x, y, BG_Z, BG_Z, r % 2 ? rgb565(245, 240, 225) : rgb565(215, 60, 60));
      break;
    case BA_KISTE:
      tft.fillRect(x, y, BG_Z, BG_Z, rgb565(150, 90, 30));
      tft.fillRect(x, y, BG_Z, 2, rgb565(255, 205, 40));
      tft.fillRect(x + 2, y + 3, 4, 3, rgb565(255, 225, 80));
      break;
    case BA_FAHNE:
      tft.fillRect(x + 1, y, 1, BG_Z, rgb565(90, 60, 30));
      tft.fillTriangle(x + 2, y, x + 2, y + 4, x + 7, y + 2, rgb565(30, 120, 230));
      break;
    case BA_SCHUTT:
      tft.fillRect(x, y + 3, BG_Z, 5, rgb565(140, 126, 108));
      tft.fillRect(x + 1, y + 1, 3, 3, rgb565(168, 152, 130));
      tft.fillRect(x + 5, y + 2, 2, 2, rgb565(112, 98, 82));
      tft.fillRect(x + 4, y + 5, 3, 2, rgb565(100, 88, 74));
      break;
    default: return;
  }
  if (z.leben < BG_STOFF[z.art].leben) {                     // Risse
    const uint16_t S = rgb565(40, 34, 30);
    for (int k = 0; k < 4; k++) tft.drawPixel(x + 2 + k, y + 1 + k + (k & 1), S);
    if (z.leben * 2 <= BG_STOFF[z.art].leben) for (int k = 0; k < 4; k++) tft.drawPixel(x + 6 - k, y + 2 + k, S);
  }
  if (z.brand) {
    int h = 5 + bgWurf(3);
    tft.fillTriangle(x, y + 7, x + 7, y + 7, x + 2 + bgWurf(4), y + 7 - h, rgb565(255, 130, 20));
    tft.fillRect(x + 3, y + 5, 2, 3, rgb565(255, 235, 90));
  }
}

// Hintergrund und Bauwerk in diesem Rechteck wiederherstellen
static void bgGrund(int x, int y, int b, int h) {
  int x1 = min(x + b, (int)LCD_B), y1 = min(y + h, (int)LCD_H);
  x = max(x, 0);
  y = max(y, 0);
  if (x >= x1 || y >= y1) return;
  for (int yy = y; yy < y1; yy++) tft.zeile(x, yy, bgHg + yy * LCD_B + x, x1 - x);
  int c0 = max(bgSpalte(x), 0), c1 = min(bgSpalte(x1 - 1), BG_SP - 1);
  int r0 = max(bgZeile(y1 - 1), 0), r1 = min(bgZeile(y), BG_ZL - 1);
  for (int r = r0; r <= r1; r++)
    for (int c = c0; c <= c1; c++) if (bgZ[r][c].art) bgZelleMalen(c, r);
}
static void bgZelleNeu(int c, int r) { bgGrund(bgZx(c), bgZy(r), BG_Z, BG_Z); bgNeu = true; }

// Himmel, Huegel und Boden, jede Stufe anders; danach in bgHg aufheben
static void bgLandschaft() {
  static const uint8_t F[5][5][3] = {        // Himmel oben, Himmel unten, Huegel, Boden, Erde
    { { 70, 150, 240 }, { 190, 225, 250 }, { 110, 180, 90 },  { 80, 170, 60 },   { 110, 75, 40 } },     // Tag
    { { 70, 60, 140 },  { 255, 160, 90 },  { 120, 80, 100 },  { 90, 120, 60 },   { 90, 60, 40 } },      // Abend
    { { 120, 170, 220 }, { 225, 235, 245 }, { 200, 215, 230 }, { 245, 248, 255 }, { 150, 165, 185 } },  // Schnee
    { { 80, 170, 230 }, { 250, 225, 170 }, { 225, 180, 100 }, { 235, 195, 115 }, { 190, 145, 80 } },    // Wueste
    { { 8, 10, 40 },    { 40, 50, 110 },   { 25, 45, 60 },    { 30, 75, 45 },    { 45, 32, 24 } } };    // Nacht
  const int art = (bgStufe - 1) % 5;
  uint16_t f[5];
  for (int i = 0; i < 5; i++) f[i] = rgb565(F[art][i][0], F[art][i][1], F[art][i][2]);
  for (int y = 0; y < BG_BODEN; y += 6) tft.fillRect(0, y, LCD_B, 6, bgMisch(f[0], f[1], y, BG_BODEN));
  if (art == 4) {                                            // Mond und Sterne
    for (int i = 0; i < 34; i++) tft.fillRect((i * 71 + 13) % LCD_B, 50 + (i * 37) % 130, 1 + i % 2, 1 + i % 2, ST77XX_WHITE);
    tft.fillCircle(62, 78, 13, rgb565(250, 245, 210));
    tft.fillCircle(68, 74, 11, bgMisch(f[0], f[1], 74, BG_BODEN));
  } else {
    tft.fillCircle(58, 80, 13, art == 1 ? rgb565(255, 210, 90) : rgb565(255, 235, 110));
    for (int i = 0; i < 2; i++) {                            // Wolken
      int x = 100 + i * 82, y = 70 + i * 22;
      const uint16_t W = art == 1 ? rgb565(255, 205, 170) : ST77XX_WHITE;
      tft.fillCircle(x, y, 8, W);
      tft.fillCircle(x + 11, y - 4, 10, W);
      tft.fillCircle(x + 23, y, 8, W);
      tft.fillRect(x, y, 24, 9, W);
    }
  }
  for (int i = 0; i < 4; i++) tft.fillCircle(20 + i * 70, BG_BODEN + 26 + (i % 2) * 10, 52, f[2]);
  tft.fillRect(0, BG_BODEN, LCD_B, LCD_H - BG_BODEN, f[4]);
  tft.fillRect(0, BG_BODEN, LCD_B, 7, f[3]);
  for (int x = 3; x < LCD_B; x += 9) tft.fillRect(x, BG_BODEN + 7, 5, 2, f[3]);
  // feste Teile des Katapults: Gestell und Raeder
  const uint16_t H = rgb565(140, 88, 40), D = rgb565(90, 54, 22);
  const int X = BG_KAT_X;
  tft.fillRect(X - 24, 222, 46, 7, H);
  tft.fillTriangle(X - 14, 224, X - 6, 224, X, 204, H);
  tft.fillTriangle(X + 6, 224, X + 14, 224, X, 204, H);
  for (int k = 0; k < 2; k++) {
    tft.fillCircle(X - 18 + k * 34, 230, 7, D);
    tft.fillCircle(X - 18 + k * 34, 230, 4, H);
    tft.fillCircle(X - 18 + k * 34, 230, 1, D);
  }
  memcpy(bgHg, tft.getBuffer(), LCD_B * LCD_H * 2);
  bgSpurN = 0;
}

static void bgSpurWeg() {
  for (int i = bgSpurN - 1; i >= 0; i--) {
    uint16_t *p = bgHg + bgSpur[i].y * LCD_B + bgSpur[i].x;
    p[0] = bgSpur[i].c[0]; p[1] = bgSpur[i].c[1]; p[LCD_B] = bgSpur[i].c[2]; p[LCD_B + 1] = bgSpur[i].c[3];
    bgGrund(bgSpur[i].x, bgSpur[i].y, 2, 2);
  }
  bgSpurN = 0;
}
static void bgSpurDazu(int x, int y) {
  if (bgSpurN >= BG_SPUR_N || x < 0 || y < 48 || x > LCD_B - 2 || y >= BG_BODEN - 2) return;
  uint16_t *p = bgHg + y * LCD_B + x;
  bgSpur[bgSpurN++] = { (int16_t)x, (int16_t)y, { p[0], p[1], p[LCD_B], p[LCD_B + 1] } };
  p[0] = p[1] = p[LCD_B] = p[LCD_B + 1] = ST77XX_WHITE;
  bgGrund(x, y, 2, 2);
}

static void bgKugelMalen(uint8_t art, int x, int y, bool klein = false) {
  const uint16_t GRAU = rgb565(130, 130, 136), HELL = rgb565(190, 190, 196);
  switch (art) {
    case BM_BOMBE:
      tft.fillRect(x + 2, y - 8, 2, 4, rgb565(200, 160, 100));
      tft.fillRect(x + 3, y - 9, 3, 2, rgb565(255, 160, 30));
      tft.fillCircle(x, y, 6, rgb565(24, 24, 32));
      tft.fillRect(x - 3, y - 3, 2, 2, ST77XX_WHITE);
      break;
    case BM_DREI:
      if (klein) { tft.fillCircle(x, y, 4, GRAU); tft.fillRect(x - 2, y - 2, 2, 2, HELL); break; }
      tft.fillCircle(x - 4, y + 3, 4, GRAU);
      tft.fillCircle(x + 4, y + 3, 4, GRAU);
      tft.fillCircle(x, y - 3, 4, HELL);
      break;
    case BM_FEUER:
      tft.fillCircle(x, y + 1, 6, rgb565(255, 90, 20));
      tft.fillTriangle(x - 5, y - 1, x + 5, y - 1, x + 1, y - 9, rgb565(255, 90, 20));
      tft.fillCircle(x, y + 2, 3, rgb565(255, 225, 70));
      break;
    case BM_RIESE:
      tft.fillCircle(x, y, 10, rgb565(70, 72, 84));
      tft.fillCircle(x - 3, y - 3, 3, HELL);
      break;
    default:
      tft.fillCircle(x, y, 5, GRAU);
      tft.fillRect(x - 3, y - 3, 3, 2, HELL);
  }
}
// Dieselbe Munition gross, mitten im Bild: so sieht man, was man gewaehlt hat
static void bgKugelGross(uint8_t art, int x, int y, uint32_t ms) {
  const uint16_t DUNKEL = rgb565(96, 96, 104), GRAU = rgb565(130, 130, 136), HELL = rgb565(190, 190, 196), GELB = rgb565(255, 225, 70);
  const int f = ms / 90 % 3;                                 // flackert
  auto stein = [&](int sx, int sy, int r) {
    tft.fillCircle(sx, sy, r, DUNKEL);
    tft.fillCircle(sx - r / 10, sy - r / 10, r * 9 / 10, GRAU);
    tft.fillCircle(sx - r / 3, sy - r / 3, r / 3, HELL);
    tft.fillCircle(sx + r / 3, sy + r / 4, r / 6, DUNKEL);
    tft.fillCircle(sx - r / 4, sy + r / 2, r / 8, DUNKEL);
  };
  switch (art) {
    case BM_BOMBE:
      tft.fillCircle(x, y + 6, 26, rgb565(24, 24, 32));
      tft.drawCircle(x, y + 6, 26, rgb565(90, 90, 110));
      tft.fillRect(x - 7, y - 25, 14, 8, rgb565(70, 70, 86));
      for (int i = 0; i < 4; i++) tft.fillRect(x + i * 4, y - 28 - i * 2, 5, 4, rgb565(200, 160, 100));
      tft.fillCircle(x + 18, y - 36, 5 + f, rgb565(255, 120, 20));
      tft.fillCircle(x + 18, y - 36, 3, GELB);
      for (int i = 0; i < 4; i++) tft.fillRect(x + 17 + (i % 2 ? 9 + f : -9 - f), y - 37 + (i / 2 ? 7 : -5 - f), 2, 2, ST77XX_WHITE);
      tft.fillCircle(x - 10, y - 5, 5, ST77XX_WHITE);
      break;
    case BM_DREI:
      stein(x - 17, y + 13, 16);
      stein(x + 17, y + 13, 16);
      stein(x, y - 15, 16);
      break;
    case BM_FEUER:
      tft.fillCircle(x, y + 10, 24, rgb565(235, 60, 20));
      tft.fillTriangle(x - 23, y + 4, x + 23, y + 4, x + 4 - f * 4, y - 40 + f * 2, rgb565(235, 60, 20));
      tft.fillTriangle(x - 24, y + 8, x - 4, y + 2, x - 20 + f * 2, y - 24, rgb565(235, 60, 20));
      tft.fillCircle(x, y + 14, 17, rgb565(255, 140, 30));
      tft.fillTriangle(x - 16, y + 9, x + 16, y + 9, x + f * 3, y - 20 - f * 2, rgb565(255, 140, 30));
      tft.fillCircle(x, y + 19, 10, GELB);
      tft.fillTriangle(x - 9, y + 16, x + 9, y + 16, x - f, y - 2, GELB);
      break;
    case BM_RIESE:
      tft.fillCircle(x, y, 36, rgb565(44, 46, 56));
      tft.fillCircle(x - 2, y - 2, 33, rgb565(70, 72, 84));
      tft.fillCircle(x - 6, y - 6, 24, rgb565(92, 95, 110));
      tft.fillCircle(x - 13, y - 13, 8, HELL);
      tft.fillCircle(x - 15, y - 15, 4, ST77XX_WHITE);
      break;
    default: stein(x, y, 25);
  }
}
static int bgKugelR(uint8_t art) { return art == BM_RIESE ? 10 : art == BM_BOMBE || art == BM_FEUER ? 10 : 8; }   // zum Loeschen

// ---- Oben Munition und Fortschritt, unten die Kraft. Farbige Punkte zeigen den Taster dazu.
static void bgHud() {
  tft.fillRoundRect(22, 5, 196, 41, 9, ST77XX_BLACK);
  tft.fillCircle(29, 20, 4, ST77XX_RED);
  for (int k = 0; k < BM_N; k++) {
    int x = 36 + k * 29;
    bool leer = k != BM_STEIN && !bgVorrat[k];
    tft.fillRoundRect(x, 7, 27, 29, 5, leer ? 0x18C3 : rgb565(150, 190, 220));
    if (k == bgMun) for (int i = 0; i < 2; i++) tft.drawRoundRect(x + i, 7 + i, 27 - 2 * i, 29 - 2 * i, 5 - i, rgb565(255, 220, 40));
    if (leer) continue;
    bgKugelMalen(k, x + 13, 20);
    for (int i = 0; i < bgVorrat[k] && i < 5; i++) tft.fillRect(x + 5 + i * 4, 31, 3, 3, ST77XX_RED);
  }
  char z[8];
  snprintf(z, sizeof(z), "%u", bgStufe);
  textMitte(z, 199, 27, &FreeSansBold9pt7b, ST77XX_WHITE);
  int weg = 100 - 100 * bgSteht / max((int)bgGanz, 1), b = min(weg, BG_ZIEL) * 180 / BG_ZIEL;
  tft.fillRect(30, 39, 180, 4, 0x39E7);
  tft.fillRect(30, 39, b, 4, b >= 180 ? ST77XX_GREEN : rgb565(255, 170, 30));
}
static void bgBalken() {
  tft.fillRoundRect(28, 254, 184, 16, 7, ST77XX_BLACK);
  tft.fillCircle(38, 262, 4, ST77XX_GREEN);
  int n = bgSpannt ? (int)(bgKraft * 20 + 0.5f) : 0;
  for (int i = 0; i < 20; i++)
    tft.fillRect(48 + i * 8, 258, 6, 8, i >= n ? 0x2945 : i < 10 ? rgb565(60 + i * 19, 210, 40) : rgb565(250, 210 - (i - 10) * 20, 30));
  if (bgMarke) tft.fillRect(47 + (bgMarke - 1) * 158 / 1000, 255, 2, 14, ST77XX_WHITE);      // so stark war es zuletzt
}

static void bgStrich(int x0, int y0, int x1, int y1, float dick, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
  if (l < 1) return;
  float nx = -dy / l * dick / 2, ny = dx / l * dick / 2;
  tft.fillTriangle(x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 + nx, y1 + ny, c);
  tft.fillTriangle(x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}

static void bgMerke(int x, int y, int b, int h) {            // im naechsten Bild wieder wegmachen
  if (bgAltN < (int)(sizeof(bgAlt) / sizeof(bgAlt[0]))) bgAlt[bgAltN++] = { (int16_t)x, (int16_t)y, (int16_t)b, (int16_t)h };
}

static void bgArmMalen(uint32_t jetzt) {
  float a = 150;                                             // Grad gegen rechts, 90 = steht senkrecht
  if (bgSpannt) a = 150 + 40 * bgKraft;
  else if (jetzt - bgWurfSeit < 260) a = 75;
  else if (bgPhase == BG_FLUG) a = 100;
  float b = a * PI / 180;
  const int X = BG_KAT_X;
  int x = X + (int)(BG_ARM * cosf(b)), y = 212 - (int)(BG_ARM * sinf(b));
  bgStrich(X, 212, x, y, 5, rgb565(180, 118, 58));
  tft.fillCircle(X, 212, 3, rgb565(60, 40, 20));
  tft.fillCircle(x, y, 5, rgb565(110, 66, 28));
  bgMerke(min(x, X) - 7, min(y, 212) - 7, abs(x - X) + 15, abs(y - 212) + 15);
  if (bgPhase == BG_FLUG && jetzt - bgWurfSeit < 400) return;
  if (bgPhase <= BG_FLUG) {
    bgKugelMalen(bgMun, x, y - 5);
    int r = bgKugelR(bgMun) + 1;
    bgMerke(x - r, y - 5 - r, 2 * r + 1, 2 * r + 1);
  }
}

static void bgPunkteMalen() {                                // der Anfang der Flugbahn
  if ((bgPhase != BG_ZIELEN && bgPhase != BG_FLUG) || bgLupe) return;     // in der Lupe stoeren sie
  float k = bgSpannt ? bgKraft : 0.45f, v = BG_V0 + (BG_V1 - BG_V0) * k;
  float vx = v * cosf(BG_WINKEL[bgWinkel]), vy = v * sinf(BG_WINKEL[bgWinkel]);
  for (int i = 1; i <= 5; i++) {
    float t = i * 0.065f;
    int x = BG_KUGEL_X + (int)(vx * t), y = BG_KUGEL_Y - (int)(vy * t - BG_G / 2 * t * t), r = i == 5 ? 4 : 2;
    tft.fillCircle(x, y, r + 1, ST77XX_BLACK);
    tft.fillCircle(x, y, r, ST77XX_WHITE);
    bgMerke(x - r - 1, y - r - 1, 2 * r + 3, 2 * r + 3);
  }
}

static void bgBewegtesMalen(uint32_t jetzt) {
  bgPunkteMalen();
  bgArmMalen(jetzt);
  for (auto &b : bgBrocken) {
    if (!b.da) continue;
    static const uint8_t F[BA_N][3] = { { 0, 0, 0 }, { 176, 170, 160 }, { 112, 118, 136 }, { 178, 118, 58 }, { 206, 62, 46 }, { 255, 224, 120 },
                                        { 116, 66, 28 }, { 245, 240, 225 }, { 255, 205, 40 }, { 30, 120, 230 }, { 140, 126, 108 } };
    int x = (int)b.x, y = (int)b.y;
    tft.fillRect(x, y, BG_Z, BG_Z, rgb565(F[b.art][0] * 2 / 3, F[b.art][1] * 2 / 3, F[b.art][2] * 2 / 3));
    tft.fillRect(x, y, BG_Z - 1, BG_Z - 1, rgb565(F[b.art][0], F[b.art][1], F[b.art][2]));
    bgMerke(x, y, BG_Z, BG_Z);
  }
  for (auto &s : bgStaub) {
    if (!s.da) continue;
    tft.fillRect((int)s.x, (int)s.y, s.gr, s.gr, s.farbe);
    bgMerke((int)s.x, (int)s.y, s.gr, s.gr);
  }
  for (auto &k : bgKnall) {
    if (!k.da) continue;
    int d = bgUhr - k.seit, r = k.r * min(d + 60, 200) / 200;
    tft.fillCircle(k.x, k.y, r, d < 90 ? ST77XX_WHITE : rgb565(255, 150, 30));
    if (d >= 90) tft.fillCircle(k.x, k.y, r * 2 / 3, rgb565(255, 230, 80));
    if (d >= 90 && bgLupe) {                                 // gross: Zacken statt nur einer Scheibe
      for (int i = 0; i < 8; i++) {
        float w = i * PI / 4 + 0.3f;
        tft.fillCircle(k.x + (int)(r * 0.8f * cosf(w)), k.y + (int)(r * 0.8f * sinf(w)), r / 5, rgb565(255, 110, 20));
      }
    }
    bgMerke(k.x - r, k.y - r, 2 * r + 1, 2 * r + 1);
  }
  for (auto &k : bgKugel) {
    if (!k.da) continue;
    int r = bgKugelR(k.art) + 1;
    bgKugelMalen(k.art, (int)k.x, (int)k.y, k.geteilt);
    bgMerke((int)k.x - r, (int)k.y - r, 2 * r + 1, 2 * r + 1);
  }
  if (bgGrossBis) {
    tft.fillRoundRect(72, 66, 96, 96, 16, rgb565(24, 30, 48));
    for (int i = 0; i < 2; i++) tft.drawRoundRect(72 + i, 66 + i, 96 - 2 * i, 96 - 2 * i, 16 - i, rgb565(255, 220, 40));
    bgKugelGross(bgMun, MITTE_X, 114, jetzt);
    bgMerke(72, 66, 96, 96);
  }
}

static void bgAltesWeg() {
  for (int i = 0; i < bgAltN; i++) {
    bgGrund(bgAlt[i].x, bgAlt[i].y, bgAlt[i].b, bgAlt[i].h);
    if (bgAlt[i].y < 46) bgHudNeu = true;
  }
  bgAltN = 0;
}

// Taster Weiss auf der Tafel: das naechste Spiel (auf den Tafeln aller drei Spiele)
static void bgWechselBild(int x, int y, uint8_t spiel) {
  tft.fillCircle(x - 20, y, 6, ST77XX_WHITE);
  if (spiel == SPIEL_BURG) {
    const uint16_t G = rgb565(176, 170, 160);
    tft.fillRect(x - 6, y - 4, 26, 12, G);
    for (int k = 0; k < 3; k++) tft.fillRect(x - 6 + k * 10, y - 8, 6, 5, G);
    tft.fillRect(x + 4, y + 1, 6, 7, rgb565(116, 66, 28));
  } else if (spiel == SPIEL_STEINE) {
    for (int k = 0; k < 4; k++) tft.fillRect(x - 6 + (k < 3 ? k : 2) * 9, k < 3 ? y : y - 9, 8, 8, rgb565(250, 145, 35));
  } else {
    tft.fillRoundRect(x - 6, y - 2, 28, 8, 3, ST77XX_RED);
    tft.fillRoundRect(x, y - 7, 15, 8, 3, ST77XX_RED);
    tft.fillRect(x + 3, y - 5, 9, 4, rgb565(150, 200, 240));
    tft.fillCircle(x, y + 6, 3, 0x4208);
    tft.fillCircle(x + 15, y + 6, 3, 0x4208);
  }
}

static void bgTafelMalen(bool start) {
  tft.fillRoundRect(44, 76, 152, 122, 18, ST77XX_BLACK);
  tft.drawRoundRect(44, 76, 152, 122, 18, ST77XX_WHITE);
  if (start) {
    char z[20];
    tft.fillTriangle(104, 86, 104, 130, 142, 108, ST77XX_GREEN);
    if (bgRekord > 1) {
      snprintf(z, sizeof(z), "Rekord %u", bgRekord);
      textMitte(z, MITTE_X, 155, &FreeSansBold9pt7b, C_VOL_FG);
    }
    bgWechselBild(MITTE_X, 178, SPIEL_STEINE);
  } else {
    char z[8];                                               // so viele Schuesse waren es
    snprintf(z, sizeof(z), "%u", bgSchuesse);
    textMitte(z, MITTE_X, 119, &FreeSansBold24pt7b, ST77XX_WHITE);
    textMitte(bgSchuesse == 1 ? "Versuch" : "Versuche", MITTE_X, 146, &FreeSansBold12pt7b, rgb565(255, 220, 40));
    tft.fillTriangle(110, 158, 110, 186, 134, 172, ST77XX_GREEN);
  }
}

static void bgAllesMalen() {
  bgLandschaft();
  bgGrund(0, 0, LCD_B, LCD_H);
  bgAltN = 0;
  bgBewegtesMalen(millis());
  bgHud();
  bgBalken();
}

// ---- Kaputtmachen
static void bgStaubNeu(float x, float y, float vx, float vy, uint8_t gr, uint16_t farbe, uint32_t ms) {
  for (auto &s : bgStaub) if (!s.da) { s = { true, x, y, vx, vy, gr, farbe, bgUhr + ms }; return; }
}
static void bgStaubWolke(float x, float y, int n, uint16_t farbe) {
  for (int i = 0; i < n; i++) bgStaubNeu(x, y, bgWurff(-60, 60), bgWurff(-90, 10), 2 + bgWurf(3), farbe, 300 + bgWurf(300));
}
static void bgBrockenNeu(int c, int r, uint8_t art, float vx, float vy) {
  for (auto &b : bgBrocken)
    if (!b.da) { b = { true, art, (float)bgZx(c), (float)bgZy(r), vx, vy }; return; }
}
static void bgKnallNeu(int x, int y, int r) {
  for (auto &k : bgKnall) if (!k.da) { k = { true, (int16_t)x, (int16_t)y, (uint8_t)r, bgUhr }; return; }
}

static void bgRaus(int c, int r, float vx, float vy, bool fliegt) {  // Stein aus dem Bauwerk nehmen
  uint8_t art = bgZ[r][c].art;
  if (!art) return;
  if (art != BA_SCHUTT && art != BA_FAHNE && bgSteht) { bgSteht--; bgHudNeu = true; }
  bgZ[r][c] = {};
  bgPruefen = true;
  bgZelleNeu(c, r);
  if (art == BA_KISTE && bgPhase != BG_FERTIG) {             // Schatz: eine Riesenkugel dazu
    if (bgVorrat[BM_RIESE] < 5) bgVorrat[BM_RIESE]++;
    bgHudNeu = true;
    for (int i = 0; i < 8; i++) bgStaubNeu(bgZx(c), bgZy(r), bgWurff(-90, 90), bgWurff(-150, -40), 3, rgb565(255, 215, 40), 600);
    return;
  }
  if (fliegt) bgBrockenNeu(c, r, art, vx, vy);
  else bgStaubWolke(bgZx(c) + 4, bgZy(r) + 4, 2, rgb565(190, 180, 165));
}

// Schaden an einem Stein, wahr, wenn er weg ist
static bool bgSchlag(int c, int r, int schaden, float vx, float vy) {
  if (!bgFest(c, r) || schaden <= 0) return false;
  BgZelle &z = bgZ[r][c];
  if (z.leben > schaden) { z.leben -= schaden; bgZelleNeu(c, r); return false; }
  bgRaus(c, r, vx, vy, bgWurf(100) < 60);
  return true;
}

static void bgExplosion(float x, float y, float weit, float stark) {
  int cx = bgSpalte(x), cy = bgZeile(y), n = (int)weit + 1;
  for (int r = cy - n; r <= cy + n; r++)
    for (int c = cx - n; c <= cx + n; c++) {
      float dx = bgZx(c) + 4 - x, dy = bgZy(r) + 4 - y, d = sqrtf(dx * dx + dy * dy) / BG_Z;
      if (d > weit) continue;
      float s = 190 / (d + 1) / BG_Z;
      bgSchlag(c, r, (int)(stark * (1 - d / (weit + 0.6f)) + 0.6f), dx * s, dy * s - 60);
    }
  bgKnallNeu((int)x, (int)y, (int)(weit * BG_Z));
  bgTon(BURG_TON_KNALL, 3);
  rennPhase = 11;
  rennSeit = millis();
}

static void bgZuenden(int c, int r) {
  if (bgFest(c, r) && BG_STOFF[bgZ[r][c].art].brennt && !bgZ[r][c].brand) bgZ[r][c].brand = 26 + bgWurf(22);
}

static void bgStatik() {
  static uint8_t w[BG_ZL][BG_SP];
  bgPruefen = false;
  bgTraeger(w);
  int n = 0;
  for (int r = 0; r < BG_ZL; r++)
    for (int c = 0; c < BG_SP; c++)
      if (bgZ[r][c].art && w[r][c] > BG_STOFF[bgZ[r][c].art].haengt) { bgRaus(c, r, 0, 0, true); n++; }
  bgPruefen = false;
  if (n >= 8) bgTon(BURG_TON_EINSTURZ, 2);
}

// ---- Lupe und Zeitlupe beim Einschlag
static void bgLupeWeg() {
  bgLupe = BL_AUS;
  bgTempo = 1;
  tft.lupeAus();
}

// Trifft die Kugel in den naechsten BG_LUPE_VOR ms? Dann faengt die Lupe schon an.
static bool bgTrifftBald(const BgKugel &k, float &x, float &y) {
  const int R = k.art == BM_RIESE ? 9 : k.geteilt ? 3 : 5;
  float vy = k.vy;
  x = k.x;
  y = k.y;
  for (int i = 0; i < BG_LUPE_VOR / 8; i++) {
    vy += BG_G * 0.008f;
    x += k.vx * 0.008f;
    y += vy * 0.008f;
    if (bgFest(bgSpalte(x), bgZeile(y)) || bgFest(bgSpalte(x + (k.vx > 0 ? R : -R)), bgZeile(y)) || bgFest(bgSpalte(x), bgZeile(y + R))) return true;
    if (y + R >= BG_BODEN) return k.art == BM_BOMBE && x > BG_X0 - 30;
  }
  return false;
}

static void bgLupeStart(uint8_t art, float x, float y) {     // einmal je Schuss
  if (bgLupe || bgLupeSchuss || bgPhase != BG_FLUG) return;
  bgLupe = BL_REIN;
  bgLupeKurz = !bgLupeErst && (art == BM_STEIN || art == BM_DREI);
  bgLupeSchuss = true;
  bgLupeErst = bgLupeTraf = false;
  bgLupeSeit = millis();
  bgLupeBis = bgLupeSeit + 1100;                             // falls sie doch vorbeifliegt
  bgLupeX = x;
  bgLupeY = y;
}

static void bgLupeSuchen() {                                 // Kugeln in der Luft: trifft gleich eine?
  float x, y;
  if (bgLupe || bgLupeSchuss || bgPhase != BG_FLUG) return;
  for (auto &k : bgKugel) if (k.da && bgTrifftBald(k, x, y)) { bgLupeStart(k.art, x, y); return; }
}

static void bgLupeTreffer(uint8_t art, float x, float y) {   // die Kugel hat getroffen
  uint32_t jetzt = millis();
  if (art == BM_RIESE) bgWackelSeit = jetzt;
  bgLupeStart(art, x, y);                                    // falls es vorher nicht zu sehen war
  if (!bgLupe || bgLupe == BL_RAUS || bgLupeTraf) return;
  bgLupeTraf = true;
  bgLupeBis = jetzt + (bgLupeKurz ? BG_LUPE_KURZ : BG_LUPE_HALT) + (art == BM_FEUER ? 300 : 0);
}

static void bgLupeWeiter(uint32_t jetzt) {
  if (!bgLupe) return;
  float t = 1;                                               // 0 = ganzes Bild, 1 = ganz nah
  if (bgLupe == BL_REIN) {
    t = (jetzt - bgLupeSeit) / (float)BG_LUPE_REIN;
    if (t >= 1) { t = 1; bgLupe = BL_HALT; }
    bgTempo = 1 - (1 - BG_ZEITLUPE) * t;                     // wird erst nach und nach langsam
    t = t * t * (3 - 2 * t);                                 // weich an, weich aus
  } else if (bgLupe == BL_HALT && (int32_t)(jetzt - bgLupeBis) >= 0) {
    bgLupe = BL_RAUS;
    bgLupeSeit = jetzt;
  } else if (bgLupe == BL_RAUS) {
    t = 1 - (jetzt - bgLupeSeit) / (float)BG_LUPE_RAUS;
    if (t <= 0) { bgLupeWeg(); return; }
    bgTempo = 1 - (1 - BG_ZEITLUPE) * t;
  }
  if (bgKugel[0].da && bgKugel[0].art == BM_RIESE) {         // der dicken Kugel hinterher
    bgLupeX += (bgKugel[0].x - bgLupeX) * 0.2f;
    bgLupeY += (bgKugel[0].y - bgLupeY) * 0.2f;
  }
  int w = 0, wd = jetzt - bgWackelSeit;
  if (bgWackelSeit && wd < 400) w = 5 * (400 - wd) / 400 + 1;
  tft.lupe(1 + (BG_LUPE - 1) * t, (int)bgLupeX + (w ? bgWurf(2 * w + 1) - w : 0), (int)bgLupeY + (w ? bgWurf(2 * w + 1) - w : 0), BG_LUPE_Y0, BG_LUPE_Y1);
}

// Im Flug: Feuer zieht einen Schweif, die Lunte der Bombe sprueht
static void bgSchweif(const BgKugel &k) {
  if (bgWurf(100) >= 100 * bgTempo) return;
  if (k.art == BM_FEUER)
    for (int i = 0; i < 2; i++)
      bgStaubNeu(k.x + bgWurf(9) - 5, k.y + bgWurf(9) - 5, k.vx * 0.15f + bgWurff(-20, 20), k.vy * 0.15f - bgWurff(10, 50), 3 + bgWurf(3),
                 bgWurf(2) ? rgb565(255, 90, 20) : rgb565(255, 200, 50), 180 + bgWurf(200));
  if (k.art == BM_BOMBE)
    bgStaubNeu(k.x + 4, k.y - 9, k.vx * 0.2f + bgWurff(-60, 60), bgWurff(-80, 0), 2, bgWurf(2) ? ST77XX_WHITE : rgb565(255, 210, 60), 150 + bgWurf(200));
}

// ---- Bewegen
static void bgKugelEnde(BgKugel &k) { k.da = false; }

static void bgKugelTrifft(BgKugel &k, int c, int r) {
  bgLupeTreffer(k.art, k.x, k.y);
  if (k.art == BM_BOMBE) { bgExplosion(k.x, k.y, 3.2f, 5); bgKugelEnde(k); return; }
  if (k.art == BM_FEUER) {
    for (int dr = -2; dr <= 2; dr++)
      for (int dc = -2; dc <= 2; dc++) if (dr * dr + dc * dc <= 5) bgZuenden(c + dc, r + dr);
    bgSchlag(c, r, 1, k.vx * 0.3f, -40);
    bgStaubWolke(k.x, k.y, 10, rgb565(255, 140, 30));
    bgTon(BURG_TON_TREFFER, 1);
    bgKugelEnde(k);
    return;
  }
  BgZelle &z = bgZ[r][c];
  float braucht = z.leben * BG_STOFF[z.art].kost;
  bgTon(BURG_TON_TREFFER, 1);
  if (k.schwung >= braucht) {                                // durch und weiter, langsamer
    k.schwung -= braucht;
    float br = 1 - 0.13f * braucht / (k.art == BM_RIESE ? 3 : 1);
    bgRaus(c, r, k.vx * bgWurff(0.3f, 0.7f), k.vy * 0.3f - bgWurff(10, 70), bgWurf(100) < 65);
    k.vx *= br;
    k.vy *= br;
    return;
  }
  for (int dr = -1; dr <= 1; dr++)                           // bleibt stecken: der Rest geht in die Nachbarn
    for (int dc = -1; dc <= 1; dc++) bgSchlag(c + dc, r + dr, dr || dc ? 1 : max(1, (int)k.schwung), k.vx * 0.2f, -30);
  bgStaubWolke(k.x, k.y, 6, rgb565(170, 165, 160));
  bgKugelEnde(k);
}

static void bgKugelWeiter(BgKugel &k, float dt) {
  float v = sqrtf(k.vx * k.vx + k.vy * k.vy);
  int n = 1 + (int)(v * dt / 4);
  const int R = k.art == BM_RIESE ? 9 : k.geteilt ? 3 : 5;
  for (int i = 0; i < n && k.da; i++) {
    float d = dt / n;
    k.vy += BG_G * d;
    k.x += k.vx * d;
    k.y += k.vy * d;
    if (k.x > LCD_B + 14 || k.x < -14) { bgKugelEnde(k); return; }
    if (k.art == BM_DREI && !k.geteilt && k.vy > -20) {      // oben teilt sie sich
      k.geteilt = true;
      for (int s = -1; s <= 1; s += 2)
        for (auto &m : bgKugel) if (!m.da) { m = k; m.vx *= 1 + 0.16f * s; m.vy -= 14 * s; break; }
    }
    if (k.y + R >= BG_BODEN) {
      if (k.art == BM_BOMBE) { bgLupeTreffer(k.art, k.x, k.y); bgExplosion(k.x, BG_BODEN - 6, 3.2f, 5); bgKugelEnde(k); return; }
      bgStaubWolke(k.x, BG_BODEN - 3, 3, rgb565(150, 120, 80));
      if (k.art == BM_FEUER || ++k.huepf > 2 || fabsf(k.vx) < 30) { bgKugelEnde(k); return; }
      k.y = BG_BODEN - R;
      k.vy *= -0.35f;
      k.vx *= 0.7f;
    }
    static const int8_t P[8][2] = { { 1, 0 }, { 0, 1 }, { 0, -1 }, { -1, 0 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
    for (int p = 0; p < 8 && k.da; p++) {                    // beruehrt der Rand der Kugel etwas?
      float w = p < 4 ? R : R * 0.7f;
      int c = bgSpalte(k.x + P[p][0] * w), r = bgZeile(k.y + P[p][1] * w);
      if (bgFest(c, r)) bgKugelTrifft(k, c, r);
    }
  }
}

static void bgBrockenLandet(BgBrocken &b, int c, int r) {    // r = erste freie Zeile ueber dem, worauf er faellt
  b.da = false;
  if (b.vy > 110 && bgFest(c, r - 1) && bgZ[r - 1][c].art != BA_SCHUTT && bgWurf(100) < 45) bgSchlag(c, r - 1, 1, 0, 0);
  bool schutt = c >= 0 && c < BG_SP && r >= 0 && r < BG_ZL && bgPhase != BG_FERTIG && bgWurf(100) < 34 &&
                b.art != BA_STOFF && b.art != BA_FAHNE && b.art != BA_GLAS;
  while (schutt && r > 0 && !bgFest(c, r - 1)) r--;
  for (int s = -1; schutt && s <= 1; s += 2)                 // rutscht vom Haufen
    if (c + s >= 0 && c + s < BG_SP && r >= 2 && !bgFest(c + s, r) && !bgFest(c + s, r - 1) && !bgFest(c + s, r - 2)) {
      c += s;
      while (r > 0 && !bgFest(c, r - 1)) r--;
      break;
    }
  if (schutt && !bgFest(c, r)) { bgSetzen(c, r, BA_SCHUTT); bgZelleNeu(c, r); return; }
  bgStaubWolke(b.x + 4, b.y + 4, 2, rgb565(180, 168, 150));
}

static void bgBrockenWeiter(BgBrocken &b, float dt) {
  for (int i = 0; i < 2 && b.da; i++) {
    float d = dt / 2;
    b.vy = min(b.vy + BG_G * 1.3f * d, 380.0f);
    b.x += b.vx * d;
    b.y += b.vy * d;
    if (b.x < -BG_Z || b.x > LCD_B) { b.da = false; return; }
    int c = bgSpalte(b.x + 4), r = bgZeile(b.y + 7);
    if (b.vx && bgFest(c, bgZeile(b.y + 3))) {   // seitlich dagegen
      if (fabsf(b.vx) > 130 && bgWurf(100) < 40) bgSchlag(c, bgZeile(b.y + 3), 1, b.vx * 0.3f, -20);
      b.x -= b.vx * d;
      b.vx *= -0.25f;
      c = bgSpalte(b.x + 4);
    }
    if (b.vy > 0 && (b.y + BG_Z >= BG_BODEN || bgFest(c, r))) {
      int f = max(r, 0);
      while (f < BG_ZL && bgFest(c, f)) f++;
      bgBrockenLandet(b, c, f);
    }
  }
}

static void bgFeuerWeiter() {
  for (int r = 0; r < BG_ZL; r++)
    for (int c = 0; c < BG_SP; c++) {
      BgZelle &z = bgZ[r][c];
      if (!z.brand) continue;
      if (--z.brand == 0) { bgRaus(c, r, 0, 0, false); continue; }
      if (z.brand == 12) {                                   // springt weiter, nach oben am liebsten
        if (bgWurf(100) < 72) bgZuenden(c, r + 1);
        if (bgWurf(100) < 48) bgZuenden(c - 1, r);
        if (bgWurf(100) < 48) bgZuenden(c + 1, r);
        if (bgWurf(100) < 28) bgZuenden(c, r - 1);
      }
      if (z.brand % 3 == 0) bgZelleNeu(c, r);                // flackert
    }
}

// ---- Ablauf
static void bgPhaseSetzen(uint8_t p) {
  bgPhase = p;
  bgSeit = millis();
  bgNeu = true;
  if (p == BG_TAFEL || p == BG_FERTIG || p == BG_ERGEBNIS) { rennPhase = 12; rennSeit = bgSeit; }
}

static void bgStufeLaden() {
  if (!bgHg) bgHg = (uint16_t *)ps_malloc(LCD_B * LCD_H * 2);
  for (auto &b : bgBrocken) b.da = false;
  for (auto &s : bgStaub) s.da = false;
  for (auto &k : bgKugel) k.da = false;
  for (auto &k : bgKnall) k.da = false;
  memcpy(bgVorrat, BG_VORRAT, sizeof(bgVorrat));
  bgMun = BM_STEIN;
  bgWinkel = 1;
  bgSchuesse = bgMarke = 0;
  bgSpannt = bgPruefen = false;
  bgKraft = 0;
  bgLupeWeg();
  bgLupeErst = true;
  bgGrossBis = bgWackelSeit = 0;
  bgBauen();
}

static void zeigeBurg() {
  if (spielGesperrt()) { blitz(BLITZ_FEHLER); return; }
  animStop();
  bool wecken = (anzeige == ANZ_AUS);
  if (wecken) panelWecken();
  if (zustand == LAEUFT) { zustand = PAUSE; statSpeichern(true); }
  bgRekord = nvs.isKey("burgstufe") ? max((int)nvs.getUShort("burgstufe", 1), 1) : 1;
  bgStufe = 1;                                               // jedes Spiel von vorn
  bgStufeLaden();
  if (!bgHg) { blitz(BLITZ_FEHLER); zeigePlayer(); return; }
  anzeige = ANZ_BURG;
  aktivSeit = millis();
  bgPhaseSetzen(BG_TAFEL);
  bgAllesMalen();
  bgTafelMalen(true);
  bgBild = millis();
  rennPolizei = 0;
  if (wecken) blkBlende(BLK_HELL);
}

static void bgStarten() {                                    // Tafel weg, los geht's
  if (bgPhase == BG_ERGEBNIS) bgStufeLaden();
  bgPhaseSetzen(BG_ZIELEN);
  bgAllesMalen();
  rennPhase = 10;
  rennTempo = 0;
}

static void bgSpannen(bool tipp) {
  if (bgPhase != BG_ZIELEN || bgSpannt) return;
  bgSpannt = true;
  bgSpannTipp = tipp;
  bgSpannSeit = millis();
  bgKraft = 0;
  bgGrossBis = 0;
  rennPhase = 10;
}

static void bgSchuss() {
  bgSpannt = false;
  bgSchuesse++;
  bgLupeWeg();
  bgLupeSchuss = false;
  bgMarke = 1 + (int)(bgKraft * 1000);
  bgWurfSeit = millis();
  bgSpurWeg();
  bgSpurTakt = 0;
  float v = BG_V0 + (BG_V1 - BG_V0) * bgKraft, w = BG_WINKEL[bgWinkel];
  bgKugel[0] = { true, false, bgMun, 0, BG_KUGEL_X, BG_KUGEL_Y, v * cosf(w), -v * sinf(w),
                 bgMun == BM_RIESE ? 20 + v / 30 : bgMun == BM_DREI ? 2 + v / 80 : 3 + v / 50 };
  if (bgMun != BM_STEIN && !--bgVorrat[bgMun]) bgMun = BM_STEIN;     // aufgebraucht: wieder Steine
  bgHudNeu = true;
  bgPhaseSetzen(BG_FLUG);
  bgTon(BURG_TON_SCHUSS, 1);
  rennTempo = 0;
}

static void bgMunGross() {                                   // neue Munition kurz gross zeigen
  bgHudNeu = bgNeu = true;
  if (bgPhase == BG_ZIELEN && !bgLupe) bgGrossBis = millis() + BG_GROSS_MS;
}
static void bgMunWeiter() {
  if (bgSpannt) return;
  do bgMun = (bgMun + 1) % BM_N; while (bgMun != BM_STEIN && !bgVorrat[bgMun]);
  bgMunGross();
}

static void burgTaste(uint8_t neu) {
  if (bgPhase == BG_TAFEL) {
    if (neu & T_WEISS) zeigeSteine();
    else if (neu & (T_GRUEN | T_ROT)) bgStarten();
    return;
  }
  if (bgPhase == BG_ERGEBNIS) { if (millis() - bgSeit > 500 && (neu & (T_GRUEN | T_ROT | T_WEISS))) bgStarten(); return; }
  if (bgPhase == BG_FERTIG) return;
  if (bgPhase == BG_ZIELEN) bgLupeWeg();                     // wer weiterspielt, wartet nicht auf die Zeitlupe
  if (neu & T_GRUEN) bgSpannen(false);
  if (neu & T_ROT)   bgMunWeiter();
  if (neu & T_WEISS) { bgWinkel = (bgWinkel + 1) % 3; bgNeu = true; }
}

static void burgTipp(int x, int y) {
  if (bgPhase == BG_TAFEL) { if (y > 154 && y < 198) zeigeSteine(); else bgStarten(); return; }
  if (bgPhase == BG_ERGEBNIS) { burgTaste(T_GRUEN); return; }
  if (bgPhase == BG_FERTIG) return;
  if (bgPhase == BG_ZIELEN) bgLupeWeg();
  if (y < 48) {                                              // Munition direkt waehlen
    int k = (x - 36) / 29;
    if (!bgSpannt && x >= 36 && k < BM_N && (k == BM_STEIN || bgVorrat[k])) { bgMun = k; bgMunGross(); }
    return;
  }
  if (bgSpannt && bgSpannTipp) bgSchuss(); else bgSpannen(true);
}

static void bgGeschafft() {                                  // genug kaputt: der Rest faellt von selbst
  bgSpannt = false;
  logbuch.printf("Burg %u: %u Schuesse\n", bgStufe, bgSchuesse);
  bgStufe = bgStufe < 999 ? bgStufe + 1 : 1;
  if (bgStufe > bgRekord) { bgRekord = bgStufe; nvs.putUShort("burgstufe", bgRekord); }
  bgPhaseSetzen(BG_FERTIG);
  aktivSeit = bgSeit;
}

static void burgUpdate() {
  if (anzeige != ANZ_BURG) { if (bgLupe) bgLupeWeg(); return; }
  uint32_t jetzt = millis();
  if (jetzt - bgBild < BG_BILD_MS) return;
  float dt = min(0.05f, (jetzt - bgBild) / 1000.0f) * bgTempo;
  bgBild = jetzt;
  if (bgPhase == BG_TAFEL || bgPhase == BG_ERGEBNIS) return;
  bgUhrRest += dt * 1000;
  bgUhr += (uint32_t)bgUhrRest;
  bgUhrRest -= (uint32_t)bgUhrRest;
  if (bgGrossBis) {
    bgNeu = true;
    if ((int32_t)(jetzt - bgGrossBis) >= 0) bgGrossBis = 0;
  }

  if (bgSpannt) {
    uint32_t t = (jetzt - bgSpannSeit) % (2 * BG_SPANN_MS);
    bgKraft = (t < BG_SPANN_MS ? t : 2 * BG_SPANN_MS - t) / (float)BG_SPANN_MS;
    rennTempo = (uint8_t)(255 * bgKraft);
    bgNeu = true;
    if (!bgSpannTipp && !(tastenJetzt & T_GRUEN)) bgSchuss();
  }
  if (rennPhase == 11 && jetzt - rennSeit > 500 && bgPhase != BG_FERTIG) rennPhase = 10;

  bool lebt = false;                                         // bewegt sich etwas?
  bgLupeSuchen();
  for (auto &k : bgKugel) if (k.da) { bgKugelWeiter(k, dt); if (k.da) bgSchweif(k); lebt = true; }
  if (bgKugel[0].da && ++bgSpurTakt % (bgLupe ? 6 : 2) == 0) bgSpurDazu((int)bgKugel[0].x, (int)bgKugel[0].y);
  bgFeuerWeiter();                                           // brennt auch in Zeitlupe normal weiter, sonst sieht man nichts davon
  if (bgPruefen) bgStatik();
  for (auto &b : bgBrocken) if (b.da) { bgBrockenWeiter(b, dt); lebt = true; }
  for (auto &s : bgStaub) {
    if (!s.da) continue;
    lebt = true;
    s.vy += 260 * dt;
    s.x += s.vx * dt;
    s.y += s.vy * dt;
    if ((int32_t)(bgUhr - s.bis) >= 0 || s.y > BG_BODEN + 4) s.da = false;
  }
  for (auto &k : bgKnall) if (k.da) {                        // verdeckt die Steine, darum in der Lupe kuerzer
    lebt = true;
    if (bgUhr - k.seit > (bgLupe ? 130 : 260)) {
      k.da = false;
      if (bgLupe) for (int i = 0; i < 12; i++) bgStaubNeu(k.x + bgWurf(k.r) - k.r / 2, k.y + bgWurf(k.r) - k.r / 2, bgWurff(-50, 50), bgWurff(-110, -20), 2 + bgWurf(4), i % 3 ? rgb565(90, 88, 92) : rgb565(255, 150, 40), 200 + bgWurf(250));
    }
  }
  if (bgPhase == BG_FLUG) {
    lebt = true;
    bool fliegt = false;
    for (auto &k : bgKugel) fliegt |= k.da;
    if (!fliegt && jetzt - bgWurfSeit > 450) bgPhaseSetzen(BG_ZIELEN);
  }
  bgLupeWeiter(jetzt);
  if (bgPhase <= BG_FLUG && 100 * (bgGanz - bgSteht) >= BG_ZIEL * bgGanz) bgGeschafft();
  if (bgPhase == BG_FERTIG) {
    lebt = true;
    static uint32_t naechster = 0;
    if ((int32_t)(jetzt - naechster) >= 0 && jetzt - bgSeit < 1500) {      // lauter kleine Explosionen im Rest
      naechster = jetzt + 110;
      int n = 0, cx = -1, cy = 0;
      for (int r = 0; r < BG_ZL; r++)
        for (int c = 0; c < BG_SP; c++) if (bgZ[r][c].art && bgWurf(++n) == 0) { cx = c; cy = r; }
      if (cx >= 0) bgExplosion(bgZx(cx) + 4, bgZy(cy) + 4, 2.6f, 9);
    }
    if (jetzt - bgSeit > 1500)
      for (int r = 0; r < BG_ZL; r++) for (int c = 0; c < BG_SP; c++) if (bgZ[r][c].art) bgRaus(c, r, bgWurff(-60, 60), -40, true);
    if (jetzt - bgSeit > 2600) {
      bgLupeWeg();
      bgAltesWeg();
      if (bgHudNeu) bgHud();
      bgPhaseSetzen(BG_ERGEBNIS);
      bgBalken();
      bgTafelMalen(false);
      bgTonRang = 0;
      bgTon(BURG_TON_FERTIG, 9);
      bgHudNeu = false;
      return;
    }
  }
  if (!lebt && !bgNeu && !bgHudNeu) return;                  // steht alles, bleibt das Bild
  bgNeu = false;
  bgAltesWeg();
  bgBewegtesMalen(jetzt);
  for (int i = 0; i < bgAltN; i++) if (bgAlt[i].y < 46) bgHudNeu = true;
  if (bgHudNeu) { bgHud(); bgHudNeu = false; }
  bgBalken();
}
