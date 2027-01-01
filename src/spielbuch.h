#pragma once
// For the web page: what is running and since when, record, when it was set, time played today
// (/api/status "jetzt", /api/stats "spiele"). Order as in spielstand.h.
static const char *BUCH_NAME[BUCH_N] = { "rennen", "spiel", "burg", "steine", "pinball", "breakout", "fahrrad", "bmx", "cockpit", "monster", "lava", "feuer" };

static const char *jetztArt = "uhr";
static uint32_t    jetztSeit = 0;

static int spielNr() {                     // -1 = no game on screen
  return anzeige == ANZ_RENNEN ? 0 : anzeige == ANZ_SPIEL ? 1 : anzeige == ANZ_BURG ? 2 : anzeige == ANZ_STEINE ? 3
       : anzeige == ANZ_PINBALL ? 4 : anzeige == ANZ_BREAKOUT ? 5 : anzeige == ANZ_FAHRRAD ? 6 : anzeige == ANZ_BMX ? 7 : anzeige == ANZ_COCKPIT ? 8 : anzeige == ANZ_MONSTER ? 9 : -1;
}

static uint32_t spielRekord(int i) { return i == 0 ? rnRekord : i == 1 ? spielBest : i == 2 ? bgRekord : i == 3 ? tsRekord : i == 4 ? pnRekord : i == 5 ? boRekord : i == 6 ? frRekord : i == 7 ? bxRekord : i == 8 ? ckRekord : mtRekord; }

static uint32_t spielStand(int i) {        // score now; stays after the end
  return i == 0 ? rnPunkte : i == 1 ? spielRunde : i == 2 ? bgStufe : i == 3 ? min((uint32_t)65535, tsPunkte)
       : i == 4 ? pnPunkte : i == 5 ? boPunkte : i == 6 ? frPunkte : i == 7 ? bxPunkte : i == 8 ? ckZehntel() : mtZehntel();
}

// once after start: take over old records, without a time
static void spielBuchStart() {
  Preferences l;
  uint32_t alt[SPIELE] = { nvs.isKey("rennbest") ? nvs.getUShort("rennbest", 0) : (uint16_t)0, 0,
                           nvs.isKey("burgstufe") ? nvs.getUShort("burgstufe", 1) : (uint16_t)1,
                           nvs.isKey("steinbest") ? nvs.getUShort("steinbest", 0) : (uint16_t)0,
                           nvs.isKey("pinbest") ? nvs.getUInt("pinbest", 0) : 0, nvs.isKey("brkbest") ? nvs.getUInt("brkbest", 0) : 0,
                           nvs.isKey("radbest") ? nvs.getUInt("radbest", 0) : 0, nvs.isKey("bmxbest") ? nvs.getUInt("bmxbest", 0) : 0,
                           nvs.isKey("cockzeit") ? nvs.getUInt("cockzeit", 0) : 0, nvs.isKey("monsterzeit") ? nvs.getUInt("monsterzeit", 0) : 0 };
  if (l.begin("licht", true)) { alt[1] = l.getUChar("merkbest", 0); l.end(); }
  for (int i = 0; i < SPIELE; i++)
    if (alt[i] != spielBuch.rekord[i]) { spielBuch.rekord[i] = alt[i]; spielBuch.wann[i] = 0; }
}

static void spielBuchUpdate() {            // every loop()
  static bool erst = true;
  if (erst) { erst = false; spielBuchStart(); }
  const char *art = anzeige == ANZ_RENNEN ? "rennen" : anzeige == ANZ_SPIEL ? "spiel" : anzeige == ANZ_BURG ? "burg"
                  : anzeige == ANZ_STEINE ? "steine" : anzeige == ANZ_PINBALL ? "pinball" : anzeige == ANZ_BREAKOUT ? "breakout" : anzeige == ANZ_FAHRRAD ? "fahrrad" : anzeige == ANZ_BMX ? "bmx" : anzeige == ANZ_COCKPIT ? "cockpit" : anzeige == ANZ_MONSTER ? "monster" : zustand == LAEUFT ? "musik" : lampeAn ? "lampe"
                  : anzeige == ANZ_LAVA ? "lava" : anzeige == ANZ_FEUER ? "feuer" : anzeige == ANZ_AUS ? "aus"
                  : zustand == PAUSE && anzeige == ANZ_PLAYER ? "pause" : "uhr";
  if (art != jetztArt) { jetztArt = art; jetztSeit = millis(); }
  int i = spielNr();
  if (i < 0) return;
  uint32_t r = spielRekord(i);
  if (i >= 8 ? !r || (spielBuch.rekord[i] && r >= spielBuch.rekord[i]) : r <= spielBuch.rekord[i]) return;     // cockpit race and monster truck count tenths of a second: less is better
  spielBuch.rekord[i] = r;
  time_t t = time(nullptr);
  spielBuch.wann[i] = t < 1700000000 ? 0 : (uint32_t)t;
  nvs.putBytes("spielb", &spielBuch, sizeof(spielBuch));
}

static void spielBuchTick() {              // every second
  int i = spielNr();
  if (i < 0) i = lampeAn ? -1 : anzeige == ANZ_LAVA ? SPIELE : anzeige == ANZ_FEUER ? SPIELE + 1 : -1;
  if (i < 0) return;
  spielBuch.gesamt[i]++;
  spielDirty = statDirty = true;
  uint32_t d = datumHeute();
  if (!d) return;
  if (spielBuch.datum != d) { spielBuch.datum = d; memset(spielBuch.sek, 0, sizeof(spielBuch.sek)); }
  spielBuch.sek[i]++;
}

static uint32_t buchHeute(int i) {
  uint32_t d = datumHeute();
  return d && spielBuch.datum == d ? spielBuch.sek[i] : 0;
}

static void spielBuchStat(JsonDocument &doc) {
  JsonObject s = doc["spiele"].to<JsonObject>();
  for (int i = 0; i < BUCH_N; i++) {
    JsonObject o = s[BUCH_NAME[i]].to<JsonObject>();
    o["heute"]  = buchHeute(i);            // seconds
    o["gesamt"] = spielBuch.gesamt[i];
    if (i >= SPIELE) continue;
    o["rekord"] = spielBuch.rekord[i];
    o["wann"]   = spielBuch.wann[i];
  }
}

static void spielBuchJson(JsonDocument &doc) {
  JsonObject j = doc["jetzt"].to<JsonObject>();
  j["art"]  = jetztArt;
  j["seit"] = (millis() - jetztSeit) / 1000;
  int i = spielNr();
  if (i < 0) return;
  j["heute"]  = buchHeute(i);
  j["stand"]  = spielStand(i);
  j["rekord"] = spielBuch.rekord[i];
  j["wann"]   = spielBuch.wann[i];         // seconds since 1970, 0 = unknown
}
