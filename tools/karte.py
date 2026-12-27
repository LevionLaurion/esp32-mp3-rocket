"""Spiegel der SD-Karte im Projektordner (karte/) und Abgleich per WLAN.

    python tools/karte.py holen            alles von der Karte holen, was lokal fehlt
    python tools/karte.py holen --ohne-mp3 nur Bilder, Filme, anim.txt und Listen
    python tools/karte.py bringen A0001    cover.bmp, original.bmp, film.bin, anim.txt, bilder.txt und die
                                           Bilder je Folge (bN_M.bmp/.bin) aus karte/A0001
                                           auf die Karte (nur was es lokal gibt)
    python tools/karte.py bringen A0016 --mp3   dazu neue MP3s; das Album darf auf der Karte noch fehlen
    python tools/karte.py liste            was auf der Karte liegt

Die Box nimmt per /api/datei diese Dateien in einem Albumordner an und neue MP3s ("NN Titel.mp3").
Vorhandene MP3s ueberschreibt sie nicht. Die MP3s im Spiegel sind nicht im git (.gitignore).
"""
import json
import os
import re
import sys
import time

import requests

BOX = os.environ.get('BOX', 'http://speakerrocket.local')
HIER = os.path.dirname(os.path.abspath(__file__))
KARTE = os.path.join(os.path.dirname(HIER), 'karte')
ABLEGBAR = ('cover.bmp', 'original.bmp', 'film.bin', 'anim.txt', 'bilder.txt', 'player.txt')
JE_FOLGE = re.compile(r'^b\d+_\d+\.(bmp|bin)$')   # Bilder je Folge, siehe bilder.txt


def ablegbar(name):
    return name in ABLEGBAR or bool(JE_FOLGE.match(name))


def box():
    global BOX
    for b in (BOX,):
        try:
            requests.get(b + '/api/status', timeout=4)
            BOX = b
            return b
        except requests.RequestException:
            pass
    sys.exit(f'{BOX} nicht erreichbar (Adresse mit der Umgebungsvariable BOX setzen)')


def liste(pfad):
    r = requests.get(BOX + '/api/datei', params={'pfad': pfad}, timeout=15)
    r.raise_for_status()
    return r.json()


def holen(ohne_mp3):
    box()
    for o in liste('/'):
        if not o['ordner'] or not o['name'].startswith('A'):
            continue
        ordner = o['name']
        ziel = os.path.join(KARTE, ordner)
        os.makedirs(ziel, exist_ok=True)
        eintraege = liste('/' + ordner)
        with open(os.path.join(ziel, 'inhalt.json'), 'w', encoding='utf-8') as f:
            json.dump(eintraege, f, ensure_ascii=False, indent=1)
        for e in sorted(eintraege, key=lambda e: e['name']):
            if e['ordner'] or e['name'].endswith('.neu'):
                continue
            if ohne_mp3 and e['name'].lower().endswith('.mp3'):
                continue
            datei = os.path.join(ziel, e['name'])
            if os.path.exists(datei) and os.path.getsize(datei) == e['groesse']:
                continue
            if ablegbar(e['name']) and os.path.exists(datei):
                continue                # hier gemacht (tools/pictures), geht mit "bringen" auf die Karte
            t = time.time()
            with requests.get(BOX + '/api/datei', params={'pfad': f'/{ordner}/{e["name"]}'},
                              stream=True, timeout=60) as r:
                r.raise_for_status()
                with open(datei + '.teil', 'wb') as f:
                    for stueck in r.iter_content(65536):
                        f.write(stueck)
            os.replace(datei + '.teil', datei)
            dt = max(time.time() - t, 0.001)
            print(f'{ordner}/{e["name"]}: {e["groesse"] / 1024:.0f} KB, {e["groesse"] / 1024 / dt:.0f} KB/s', flush=True)


def bringen(ordner, mp3=False):
    box()
    if mp3:                             # zuerst: die erste MP3 legt das Album auf der Box an
        da = {}
        if any(o['ordner'] and o['name'] == ordner for o in liste('/')):
            da = {e['name']: e['groesse'] for e in liste('/' + ordner)}
        for name in sorted(os.listdir(os.path.join(KARTE, ordner))):
            datei = os.path.join(KARTE, ordner, name)
            if not name.lower().endswith('.mp3'):
                continue
            gr = os.path.getsize(datei)
            if name in da:
                print(f'{ordner}/{name}: ' + ('liegt schon da' if da[name] == gr else 'ANDERE GROESSE auf der Karte, bleibt'), flush=True)
                continue
            t = time.time()
            code, text = senden(datei, f'/{ordner}/{name}')
            print(f'{ordner}/{name}: {gr / 1024:.0f} KB, {gr / 1024 / (time.time() - t):.0f} KB/s ->', code, text, flush=True)
            if code != 200:
                sys.exit('abgebrochen')
    for name in sorted(os.listdir(os.path.join(KARTE, ordner))):
        datei = os.path.join(KARTE, ordner, name)
        if not ablegbar(name):
            continue
        print(f'{ordner}/{name}: {os.path.getsize(datei) / 1024:.0f} KB ->', *senden(datei, f'/{ordner}/{name}'))
    if mp3:                             # offenes Album neu einlesen, sonst fehlt das neue Lied in der Liste
        s = requests.get(BOX + '/api/status', timeout=15).json()
        if s['albumName'] == ordner:
            if s['zustand'] == 'laeuft':
                print('Album laeuft gerade: neue Lieder erscheinen, wenn es das naechste Mal gewaehlt wird')
            else:
                requests.post(BOX + '/api/cmd', data={'do': 'album', 'n': s['album']}, timeout=15).raise_for_status()


def senden(datei, pfad, versuche=3):
    """Eine Datei auf die Karte. Die Box meldet selten "Schreibfehler" (SD), dann noch einmal."""
    for v in range(versuche):
        with open(datei, 'rb') as f:
            r = requests.post(BOX + '/api/datei', params={'pfad': pfad},
                              files={'datei': (os.path.basename(pfad), f, 'application/octet-stream')}, timeout=120)
        if r.status_code == 200:
            return (r.status_code, 'ok' if not v else f'ok beim {v + 1}. Versuch')
        time.sleep(1)
    return (r.status_code, r.text[:80])


if __name__ == '__main__':
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == 'holen':
        holen('--ohne-mp3' in a)
    elif a[0] == 'bringen' and len(a) > 1:
        for o in a[1:]:
            if o != '--mp3':
                bringen(o, '--mp3' in a)
    elif a[0] == 'liste':
        box()
        for o in liste('/'):
            if o['ordner'] and o['name'].startswith('A'):
                print(o['name'])
                for e in liste('/' + o['name']):
                    print(f'   {e["groesse"]:>10}  {e["name"]}')
    else:
        sys.exit(__doc__)
