"""Zwischenschicht auf einem kleinen Rechner: Seite und API der Rakete im Heimnetz.

Bindet nur auf Loopback. Fuer den Zugriff vom Handy kommt ein Reverse Proxy davor.

Die Oberflaeche liegt hier (server/seite.html, Reiter Player, Alben, NFC,
Sperren, Auswertung, Geraet) und spricht die JSON-API der Rakete an, die
unveraendert durchgereicht wird, GET und POST so, wie sie kommen. Namen und
Bilder fuer Alben, Karten und Figuren liefert server/daten.py unter /app/.
Die Seite aus der Firmware (src/web_page.h) bleibt unter /box erreichbar.
Dazu kommt, was eine installierbare Web-App braucht (Manifest, Icons,
Service Worker ohne Caching). Nur
Standardbibliothek.
"""
import functools
import http.client
import json
import os
import struct
import sys
import threading
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, unquote, urlsplit

from . import daten

PORT = int(os.environ.get("SPACEROCKET_WEB_PORT", "8778"))
ZIEL = urlsplit(os.environ.get("SPACEROCKET_ZIEL", "http://speakerrocket.local"))
VERBINDEN_S = 3     # so lange auf die Rakete warten, dann kommt die Ersatzseite
ANTWORT_S = 30      # so lange darf eine Antwort dauern (Hochladen auf die Karte)
BLOCK = 64 * 1024
SEITE = Path(__file__).with_name("seite.html")
FORMULAR_MAX = 4096     # Rumpf der eigenen POSTs unter /app/

# Farben der Seite in src/web_page.h (--bg, --txt, --mut, --acc, --acc2, --warn)
HINTERGRUND = "#111318"
FARBEN = {"hg": (0x11, 0x13, 0x18), "rumpf": (0xE8, 0xEA, 0xF0),
          "flosse": (0xFF, 0xC2, 0x33), "fenster": (0x4F, 0xB0, 0xFF),
          "flamme": (0xFF, 0x8A, 0x4C)}

# id: eigene PWA-Identitaet, sonst haelt Chrome (Android) die App fuer eine
# andere auf demselben Host. PNG-Icons sind Pflicht fuer die Installation.
MANIFEST = {"id": "spacerocket", "name": "spacerocket",
            "short_name": "spacerocket", "lang": "de",
            "start_url": "/", "scope": "/", "display": "standalone",
            "background_color": HINTERGRUND, "theme_color": HINTERGRUND,
            "icons": [{"src": "/icon-192.png", "sizes": "192x192",
                       "type": "image/png", "purpose": "any"},
                      {"src": "/icon-512.png", "sizes": "512x512",
                       "type": "image/png", "purpose": "any"},
                      {"src": "/icon-512.png", "sizes": "512x512",
                       "type": "image/png", "purpose": "maskable"},
                      {"src": "/icon.svg", "sizes": "any",
                       "type": "image/svg+xml", "purpose": "any"}]}

# Kein Caching: die Seite kommt immer live von der Rakete. Der Worker
# existiert nur fuer die Installierbarkeit.
SW_JS = """self.addEventListener('install', function(){ self.skipWaiting(); });
self.addEventListener('activate', function(e){ e.waitUntil(clients.claim()); });
"""

# Kommt in den Kopf der eigenen Seite, der Firmware-Seite und der Ersatzseite.
KOPF = ('<link rel="manifest" href="/manifest.webmanifest">'
        f'<meta name="theme-color" content="{HINTERGRUND}">'
        '<link rel="icon" href="/icon-192.png">'
        '<link rel="apple-touch-icon" href="/icon-192.png">'
        "<script>if('serviceWorker' in navigator&&window.isSecureContext)"
        "navigator.serviceWorker.register('/sw.js');</script>")

# Nur fuer die Firmware-Seite unter /box: Zusatz-CSS fuers Handy. Es steht hinter
# dem <style> der Firmware und gewinnt darum bei gleicher Spezifitaet. Die
# Seite selbst bleibt in src/web_page.h; hier wird nichts am HTML oder am
# Skript geaendert, nur umgebrochen, vergroessert und der Rand der
# installierten App (Notch, Gestenleiste) freigehalten. Aendert die Firmware
# Klassen oder ids, faellt das CSS still weg - die Seite bleibt benutzbar.
SICHT_ALT = b'content="width=device-width,initial-scale=1"'
SICHT_NEU = b'content="width=device-width,initial-scale=1,viewport-fit=cover"'
MOBIL = """<style>
:root{color-scheme:dark;accent-color:#ffc233}
html{-webkit-text-size-adjust:100%;text-size-adjust:100%}
body{-webkit-tap-highlight-color:transparent;overscroll-behavior-y:none}
button,select,label,a{touch-action:manipulation}
button{-webkit-user-select:none;user-select:none}
header{position:sticky;top:0;z-index:5;background:var(--bg);gap:10px;
padding:calc(10px + env(safe-area-inset-top)) calc(16px + env(safe-area-inset-right)) 10px calc(16px + env(safe-area-inset-left))}
#netz{text-align:right;font-size:12px}
main{padding-left:calc(12px + env(safe-area-inset-left));padding-right:calc(12px + env(safe-area-inset-right));
padding-bottom:calc(40px + env(safe-area-inset-bottom))}
#titel{word-break:normal!important;overflow-wrap:anywhere}
@media (max-width:600px){
h1 small{display:none}
main{padding-top:4px}
section{padding:14px;margin:10px 0}
button{min-height:48px}
select,input{min-height:46px}
input[type=time]{min-width:0}
.tasten{flex-wrap:wrap}
.tasten button{flex:1 1 0}
.tasten button.haupt{flex:1 1 calc(50% - 4px)}
.tasten button[data-do]{min-height:56px;font-size:20px}
span:has(>#album){display:flex;align-items:center;gap:8px;flex:1;min-width:0}
#album{flex:1;min-width:0}
#folgeNr{white-space:nowrap}
.folgen{display:grid;grid-template-columns:repeat(auto-fill,minmax(48px,1fr));gap:8px}
.folgen button{min-width:0;padding:0}
.zwei{grid-template-columns:1fr;gap:0}
.drei{grid-template-columns:1fr 1fr;gap:0 10px}
.drei>div:first-child{grid-column:1/-1}
.zeile:has(#fAlben){flex-direction:column;align-items:stretch}
#fAlben{display:grid;grid-template-columns:repeat(auto-fill,minmax(96px,1fr));gap:2px 8px;justify-content:stretch}
#fAlben label{min-height:44px;font-size:16px;color:var(--txt)}
#fAlben input{width:22px;height:22px;min-height:0;padding:0;flex:none}
#frm button[type=submit],#reset{width:100%}
.msg{display:block;margin:8px 0 0;min-height:1.2em}
table{font-size:15px}
td{padding:9px 0}
td:first-child{overflow-wrap:anywhere;padding-right:10px}
main>div:last-child a{display:inline-block;padding:14px 24px}
}
</style>"""


def _seite(daten):
    """Startseite der Rakete: Web-App-Kopf und Handy-CSS vor </head>."""
    return daten.replace(SICHT_ALT, SICHT_NEU, 1).replace(
        b"</head>", (KOPF + MOBIL).encode() + b"</head>", 1)

ERSATZ = f"""<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="refresh" content="5">
<title>spacerocket</title>{KOPF}
<style>
body{{margin:0;min-height:100vh;display:flex;flex-direction:column;align-items:center;
justify-content:center;gap:14px;padding:24px;box-sizing:border-box;text-align:center;
background:{HINTERGRUND};color:#e8eaf0;font:16px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}}
img{{width:96px;height:96px}}
h1{{margin:0;font-size:20px}}
p{{margin:0;color:#8b93a5;max-width:22em}}
</style></head>
<body><img src="/icon.svg" alt="">
<h1>Die Rakete ist nicht erreichbar</h1>
<p>Sie ist aus oder nicht im WLAN. Einschalten geht nur an der Rakete selbst.</p>
<p>Die Seite versucht es alle 5 Sekunden wieder.</p>
</body></html>
"""


def _teil(x, y):
    """Welches Teil der Rakete liegt am Punkt (x, y), beide 0..1? Das Motiv
    bleibt in der inneren 80-%-Zone, damit maskable nichts abschneidet."""
    dx = abs(x - 0.5)
    if dx * dx + (y - 0.43) ** 2 <= 0.055 ** 2:
        return "fenster"
    if 0.16 <= y < 0.36 and dx <= 0.12 * (1 - ((0.36 - y) / 0.20) ** 2) ** 0.5:
        return "rumpf"                                  # runde Spitze
    if 0.36 <= y <= 0.70 and dx <= 0.12:
        return "rumpf"
    if 0.52 <= y <= 0.76 and 0.12 < dx <= 0.12 + 0.13 * (y - 0.52) / 0.24:
        return "flosse"
    if 0.70 < y <= 0.86 and dx <= 0.075 * (0.86 - y) / 0.16:
        return "flamme"
    return "hg"


def _icon_svg():
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100">'
            f'<rect width="100" height="100" rx="18" fill="{HINTERGRUND}"/>'
            '<path fill="#ff8a4c" d="M42.5 70h15L50 86z"/>'
            '<path fill="#ffc233" d="M38 52L25 76h13zM62 52l13 24H62z"/>'
            '<path fill="#e8eaf0" d="M38 70V36a12 20 0 0 1 24 0v34z"/>'
            '<circle cx="50" cy="43" r="5.5" fill="#4fb0ff"/></svg>')


@functools.lru_cache(maxsize=None)
def _icon_png(gr, proben=2):
    """Dasselbe Motiv als PNG, ohne Bildbibliothek. Je Pixel
    proben x proben Abtastpunkte, damit die Kanten nicht treppig werden."""
    n = proben * proben
    zeilen = bytearray()
    for zeile in range(gr):
        zeilen.append(0)
        for spalte in range(gr):
            r = g = b = 0
            for i in range(proben):
                for j in range(proben):
                    f = FARBEN[_teil((spalte + (i + 0.5) / proben) / gr,
                                     (zeile + (j + 0.5) / proben) / gr)]
                    r, g, b = r + f[0], g + f[1], b + f[2]
            zeilen += bytes((r // n, g // n, b // n))

    def chunk(art, daten):
        return (struct.pack(">I", len(daten)) + art + daten
                + struct.pack(">I", zlib.crc32(art + daten)))

    kopf = struct.pack(">IIBBBBB", gr, gr, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", kopf)
            + chunk(b"IDAT", zlib.compress(bytes(zeilen), 9))
            + chunk(b"IEND", b""))


FEST = {
    "/manifest.webmanifest": ("application/manifest+json",
                              json.dumps(MANIFEST).encode()),
    "/sw.js": ("text/javascript; charset=utf-8", SW_JS.encode()),
    "/icon.svg": ("image/svg+xml", _icon_svg().encode()),
}
ICONS = {"/icon-192.png": 192, "/icon-512.png": 512}

_erreichbar = None
_schloss = threading.Lock()


def _melden(da):
    """Ins Journal nur, wenn sich etwas aendert - sonst bleibt es leer."""
    global _erreichbar
    with _schloss:
        if da != _erreichbar:
            _erreichbar = da
            print("Rakete erreichbar" if da else "Rakete nicht erreichbar",
                  flush=True)


def _box_get(pfad):
    """Kleine JSON-Antwort der Rakete (Status, Ordnerliste) oder None.
    Nie fuer Dateien von der Karte: ein abgebrochener Abruf einer MP3 hat
    die Box am 21.12.2026 in den Task-Waechter laufen lassen (README)."""
    klasse = (http.client.HTTPSConnection if ZIEL.scheme == "https"
              else http.client.HTTPConnection)
    rakete = klasse(ZIEL.hostname, ZIEL.port, timeout=VERBINDEN_S)
    try:
        rakete.connect()
        rakete.sock.settimeout(ANTWORT_S)
        rakete.request("GET", pfad, headers={"Connection": "close"})
        antwort = rakete.getresponse()
        inhalt = antwort.read()
        return inhalt if antwort.status == 200 else None
    except (OSError, http.client.HTTPException):
        return None
    finally:
        rakete.close()


class Anfrage(BaseHTTPRequestHandler):
    server_version = "spacerocket"

    def log_message(self, *args):       # das Journal bleibt leer
        pass

    def antworten(self, code, typ, inhalt, cache="no-store"):
        self.send_response(code)
        self.send_header("Content-Type", typ)
        self.send_header("Content-Length", str(len(inhalt)))
        self.send_header("Cache-Control", cache)
        self.end_headers()
        self.wfile.write(inhalt)

    def json(self, inhalt, code=200):
        self.antworten(code, "application/json",
                       json.dumps(inhalt, ensure_ascii=False).encode())

    def app_daten(self, neu):
        """Namen und Bilder fuer die Seite. Ist die Rakete aus, das Gemerkte."""
        roh = _box_get("/api/status")
        try:
            ordner = json.loads(roh)["albums"] if roh else None
        except (ValueError, KeyError, TypeError):
            ordner = None
        _melden(ordner is not None)
        self.json({"alben": daten.alben(ordner, _box_get if ordner else None, neu),
                   "karten": daten.karten(),
                   "bilder": daten.figurbilder(),
                   "da": ordner is not None})

    def app_get(self, pfad, frage):
        if pfad == "/app/daten":
            return self.app_daten("neu" in parse_qs(frage))
        bild = None
        if pfad.startswith("/app/cover/"):
            bild, typ = daten.cover(pfad[11:]), "image/bmp"
        elif pfad.startswith("/app/figur/"):
            bild, typ = daten.figurbild(unquote(pfad[11:])), "image/png"
        if bild is None:
            return self.antworten(404, "text/plain; charset=utf-8", b"nicht da")
        self.antworten(200, typ, bild, "max-age=3600")

    def app_post(self, pfad):
        try:
            laenge = int(self.headers.get("Content-Length") or 0)
        except ValueError:
            laenge = -1
        if not 0 <= laenge <= FORMULAR_MAX:
            return self.json({"fehler": "Formular zu gross"}, 400)
        feld = {k: v[0] for k, v in parse_qs(
            self.rfile.read(laenge).decode("utf-8", "replace"),
            keep_blank_values=True).items()}
        try:
            if pfad == "/app/karte":
                daten.karte_setzen(feld.get("uid", ""), feld.get("name", ""),
                                   feld.get("bild", ""))
            elif pfad == "/app/album":
                daten.album_setzen(feld.get("ordner", ""), feld.get("name", ""),
                                   feld.get("reihe", ""))
            else:
                return self.json({"fehler": "nicht gefunden"}, 404)
        except ValueError as fehler:
            return self.json({"fehler": str(fehler)}, 400)
        except OSError:
            return self.json({"fehler": "Speichern ging nicht"}, 500)
        self.app_daten(False)

    def do_GET(self):
        pfad, _, frage = self.path.partition("?")
        if pfad in FEST:
            return self.antworten(200, *FEST[pfad])
        if pfad in ICONS:
            return self.antworten(200, "image/png", _icon_png(ICONS[pfad]))
        if pfad == "/":                     # die eigene Seite, auch ohne Rakete
            try:
                return self.antworten(200, "text/html; charset=utf-8",
                                      SEITE.read_bytes())
            except OSError:
                return self.antworten(500, "text/plain; charset=utf-8",
                                      b"server/seite.html fehlt")
        if pfad.startswith("/app/"):
            return self.app_get(pfad, frage)
        if pfad == "/box":                  # die Seite aus der Firmware
            return self.durchreichen(pfad, "/")
        self.durchreichen(pfad)

    def do_POST(self):
        pfad = self.path.split("?", 1)[0]
        if pfad.startswith("/app/"):
            return self.app_post(pfad)
        self.durchreichen(pfad)

    def nicht_da(self, pfad):
        _melden(False)
        if self.command == "GET" and not pfad.startswith("/api/"):
            return self.antworten(200, "text/html; charset=utf-8",
                                  ERSATZ.encode())
        self.antworten(503, "application/json",
                       json.dumps({"fehler": "Rakete nicht erreichbar"}).encode())

    def durchreichen(self, pfad, ziel=None):
        """Anfrage an die Rakete, ziel = anderer Pfad dort (fuer /box)."""
        if not self.path.startswith("/"):
            return self.antworten(400, "text/plain; charset=utf-8", b"Pfad fehlt")
        try:
            laenge = int(self.headers.get("Content-Length") or 0)
        except ValueError:
            return self.antworten(400, "text/plain; charset=utf-8",
                                  b"Content-Length ist keine Zahl")
        klasse = (http.client.HTTPSConnection if ZIEL.scheme == "https"
                  else http.client.HTTPConnection)
        rakete = klasse(ZIEL.hostname, ZIEL.port, timeout=VERBINDEN_S)
        try:
            try:
                rakete.connect()
                rakete.sock.settimeout(ANTWORT_S)
                rakete.putrequest(self.command, ziel or self.path,
                                  skip_accept_encoding=True)
                for name in ("Content-Type", "Accept"):
                    if self.headers.get(name):
                        rakete.putheader(name, self.headers[name])
                if self.command == "POST":
                    rakete.putheader("Content-Length", str(laenge))
                rakete.putheader("Connection", "close")
                rakete.endheaders()
            except (OSError, http.client.HTTPException):
                return self.nicht_da(pfad)
            rest = laenge
            while rest > 0:                 # Rumpf blockweise, auch grosse Dateien
                try:
                    block = self.rfile.read(min(BLOCK, rest))
                except OSError:
                    return                  # der Browser ist weg
                if not block:
                    return
                try:
                    rakete.send(block)
                except OSError:
                    return self.nicht_da(pfad)
                rest -= len(block)
            try:
                antwort = rakete.getresponse()
                typ = antwort.getheader("Content-Type", "application/octet-stream")
                seite = (self.command == "GET" and ziel == "/"
                         and typ.startswith("text/html"))
                daten = antwort.read() if seite else None
            except (OSError, http.client.HTTPException):
                return self.nicht_da(pfad)
            _melden(True)
            if seite:                       # die Seite bekommt den Web-App-Kopf
                return self.antworten(antwort.status, typ, _seite(daten))
            self.weitergeben(antwort, typ)
        finally:
            rakete.close()

    def weitergeben(self, antwort, typ):
        try:
            self.send_response(antwort.status)
            self.send_header("Content-Type", typ)
            for name in ("Content-Length", "Content-Disposition"):
                if antwort.getheader(name):
                    self.send_header(name, antwort.getheader(name))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            while True:
                block = antwort.read(BLOCK)
                if not block:
                    break
                self.wfile.write(block)
        except (OSError, http.client.HTTPException):
            pass        # Rakete oder Browser mitten in der Antwort weg


def main():
    if ZIEL.scheme not in ("http", "https") or not ZIEL.hostname:
        print(f"SPACEROCKET_ZIEL ist keine Adresse: {ZIEL.geturl()}",
              file=sys.stderr)
        return 1
    server = ThreadingHTTPServer(("127.0.0.1", PORT), Anfrage)
    print(f"Web: http://127.0.0.1:{PORT}/ -> {ZIEL.geturl()}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
