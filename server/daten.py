"""Namen und Bilder fuer die Oberflaeche: Alben, Folgen, Karten und Figuren.

Die Box kennt nur Ordner (A0001) und Karten-UIDs. Wie ein Album heisst, steht
in den Dateinamen der Folgen ("NN Titel - Album.mp3"); die liest dieser Dienst
einmal je Album als Ordnerliste von der Box (GET /api/datei?pfad=/A0001) und
merkt sie sich. MP3-Dateien selbst fasst er nicht an. Die Reihe (optional)
steht in karte/alben.json, eigene Namen und die Namen und Bilder der Karten in
namen.json im Zustandsordner. Bilder kommen aus dem Kartenspiegel karte/.
"""
import json
import os
import re
import threading
import time
from collections import Counter
from pathlib import Path

WURZEL = Path(__file__).resolve().parent.parent
KARTE = WURZEL / "karte"
FIGUREN = WURZEL / "print" / "figures"
ZUSTAND = Path(os.environ.get("SPACEROCKET_ZUSTAND")
               or Path.home() / ".local/state/spacerocket")
NAMEN = ZUSTAND / "namen.json"
LISTEN = ZUSTAND / "alben.json"

ORDNER = re.compile(r"A\d{4}")
UID = re.compile(r"[0-9A-F]{4,15}")
BILD = re.compile(r"[a-z0-9_-]{1,40}/[A-Za-z0-9_-]{1,40}\.png")
TEXT_MAX = 60

_schloss = threading.Lock()


def _lesen(datei, vorgabe):
    try:
        return json.loads(datei.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return vorgabe


def _schreiben(datei, inhalt):
    """Erst daneben, dann umbenennen: nie eine halbe Datei."""
    datei.parent.mkdir(parents=True, exist_ok=True)
    neu = datei.with_suffix(".neu")
    neu.write_text(json.dumps(inhalt, ensure_ascii=False, indent=1),
                   encoding="utf-8")
    os.replace(neu, datei)


def _text(wert):
    return " ".join(str(wert or "").split())[:TEXT_MAX]


def _namen():
    n = _lesen(NAMEN, {})
    if not isinstance(n, dict):
        n = {}
    for teil in ("alben", "karten"):
        if not isinstance(n.get(teil), dict):
            n[teil] = {}
    return n


# ------------------------------------------------------------------ Alben
def folge(datei):
    """'02 Kapitel 2 - Folgen 9-12 - Ballon.mp3' -> ('Kapitel 2', 'Folgen 9-12 - Ballon')"""
    name = re.sub(r"\.mp3$", "", datei, flags=re.I)
    name = re.sub(r"^\d+[\s._-]+", "", name)
    titel, _, album = name.partition(" - ")
    return titel.strip() or name, album.strip()


def _mp3(liste):
    """Folgen eines Ordners in der Reihenfolge der Box (nach Namen)."""
    if not isinstance(liste, list):
        return []
    namen = [str(e.get("name", "")).rsplit("/", 1)[-1] for e in liste
             if isinstance(e, dict) and not e.get("ordner")]
    return sorted((n for n in namen if n.lower().endswith(".mp3")
                   and not n.startswith(".")), key=str.lower)


def _dateien(ordner, holen, alt, neu):
    """Dateinamen der Folgen: gemerkt, sonst von der Box, sonst aus dem Spiegel."""
    if alt and not neu:
        return alt
    roh = holen("/api/datei?pfad=/" + ordner) if holen else None
    time.sleep(0.2)                 # die Box spielt nebenher: nicht draengeln
    if roh:
        try:
            gefunden = _mp3(json.loads(roh))
        except ValueError:
            gefunden = []
        if gefunden:
            return gefunden
    return alt or _mp3(_lesen(KARTE / ordner / "inhalt.json", []))


def alben(ordnerliste, holen=None, neu=False):
    """Alben mit Namen, Reihe und Folgentiteln. ordnerliste: von der Box
    (status.albums) oder None, wenn sie nicht da ist - dann die gemerkten."""
    with _schloss:
        listen = _lesen(LISTEN, {})
        if not isinstance(listen, dict):
            listen = {}
        if ordnerliste is None:
            ordnerliste = sorted(listen)
        fest = _lesen(KARTE / "alben.json", {})
        eigen = _namen()["alben"]
        aus, geaendert = [], False
        for o in ordnerliste:
            if not ORDNER.fullmatch(str(o)):
                continue
            alt = listen.get(o, {}).get("dateien")
            dateien = _dateien(o, holen, alt, neu)
            if dateien and dateien != alt:
                listen[o] = {"dateien": dateien, "stand": int(time.time())}
                geaendert = True
            paare = [folge(d) for d in dateien]
            haeufig = Counter(a for _, a in paare if a).most_common(1)
            f, e = fest.get(o) or {}, eigen.get(o) or {}
            aus.append({
                "ordner": o,
                "name": _text(e.get("name") or f.get("name")
                              or (haeufig[0][0] if haeufig else o)),
                "reihe": _text(e.get("reihe") if "reihe" in e else f.get("reihe")),
                "folgen": [t for t, _ in paare],
                "cover": (KARTE / o / "cover.bmp").is_file(),
            })
        if geaendert:
            _schreiben(LISTEN, listen)
        return aus


def album_setzen(ordner, name, reihe):
    if not ORDNER.fullmatch(ordner):
        raise ValueError("Album unbekannt")
    with _schloss:
        n = _namen()
        eintrag = {"reihe": _text(reihe)}
        if _text(name):
            eintrag["name"] = _text(name)      # leer = wieder aus den Dateinamen
        n["alben"][ordner] = eintrag
        _schreiben(NAMEN, n)


def cover(ordner):
    if not ORDNER.fullmatch(ordner):
        return None
    datei = KARTE / ordner / "cover.bmp"
    return datei.read_bytes() if datei.is_file() else None


# ------------------------------------------------------- Karten und Figuren
def figurbilder():
    """Bilder der gedruckten Figuren aus print/figures/<name>/*.png."""
    aus = []
    if FIGUREN.is_dir():
        for ordner in sorted(p for p in FIGUREN.iterdir() if p.is_dir()):
            for bild in sorted(ordner.glob("*.png")):
                pfad = f"{ordner.name}/{bild.name}"
                if BILD.fullmatch(pfad):
                    aus.append({"pfad": pfad, "figur": ordner.name,
                                "ansicht": bild.stem.replace("bild_", "")})
    return aus


def figurbild(pfad):
    if not BILD.fullmatch(pfad):
        return None
    datei = FIGUREN / pfad
    return datei.read_bytes() if datei.is_file() else None


def _vorgaben():
    """Aus figur.txt je Figur: 'Figur <Name>' und 'NFC-Aufkleber: <UID>'."""
    aus = {}
    if not FIGUREN.is_dir():
        return aus
    for txt in sorted(FIGUREN.glob("*/figur.txt")):
        try:
            inhalt = txt.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        uid = re.search(r"NFC-Aufkleber:\s*([0-9A-Fa-f]{4,15})\b", inhalt)
        name = re.search(r"^Figur\s+(.+)$", inhalt, re.M)
        if not uid:
            continue
        eintrag = {"name": _text(name.group(1)) if name else txt.parent.name}
        for bild in ("bild_schraeg.png", "bild_seite.png", "bild_vorn.png"):
            if (txt.parent / bild).is_file():
                eintrag["bild"] = f"{txt.parent.name}/{bild}"
                break
        aus[uid.group(1).upper()] = eintrag
    return aus


def karten():
    """uid -> {name, bild}: Vorgaben aus figur.txt, darueber das Gesetzte."""
    with _schloss:
        aus = _vorgaben()
        for uid, e in _namen()["karten"].items():
            if isinstance(e, dict):
                vor = aus.get(uid, {})
                aus[uid] = {**vor, **e}
                if not e.get("name") and vor.get("name"):
                    aus[uid]["name"] = vor["name"]   # leer gespeichert = Name aus figur.txt
        return aus


def karte_setzen(uid, name, bild):
    uid = uid.strip().upper()
    if not UID.fullmatch(uid):
        raise ValueError("Karte unbekannt")
    if bild and figurbild(bild) is None:
        raise ValueError("Bild unbekannt")
    with _schloss:
        n = _namen()
        n["karten"][uid] = {"name": _text(name), "bild": bild or ""}
        _schreiben(NAMEN, n)
