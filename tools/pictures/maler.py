"""Let Claude design an album picture with motion (Claude API).

Claude describes the scene as shapes, motion and effects; this script draws it.
Claude then sees the result and improves it (--rounds).

    python tools/pictures/maler.py A0004                 title track, motif 1
    python tools/pictures/maler.py A0004 --track 19 --motif 2 --rounds 2
    python tools/pictures/maler.py A0004 --accept        use the draft as album picture
    python tools/pictures/maler.py A0004 --per-track     up to 3 pictures per track
    python tools/pictures/maler.py all --per-track [--redo]
    python tools/pictures/maler.py draw karte/entwurf/A0004/szene.json

Drafts are in karte/entwurf/A000x/. Pictures per track: b<track>_<picture>.bmp/.bin
and bilder.txt in the album folder.
"""
import base64
import concurrent.futures
import glob
import io
import json
import math
import os
import random
import shutil
import sys
import threading
import time

from PIL import Image, ImageDraw

HIER = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HIER)
import szenen                                       # noqa: E402
from szenen import W, H, Z, OL, drehe               # noqa: E402

PROJEKT = os.path.dirname(os.path.dirname(HIER))
KARTE = szenen.KARTE
try:                                                # API key from .env
    from dotenv import load_dotenv
    load_dotenv(os.path.join(PROJEKT, '.env'))
except ImportError:
    pass

MODELL = os.environ.get('MALER_MODELL', 'claude-opus-5-5')
AUFWAND = os.environ.get('MALER_AUFWAND', 'high')

# ---- Scene format

BEWEGUNGEN = ['keine', 'drehen', 'pendeln', 'schweben', 'schaukeln', 'wandern', 'steigen',
              'pulsieren', 'blinken', 'leuchten', 'flackern']
EFFEKTE = ['regen', 'schnee', 'funkeln', 'rauch', 'blasen', 'funken']

_zahl = {'type': 'number'}
_punkt = {'type': 'array', 'items': _zahl}
SCHEMA = {
    'type': 'object',
    'properties': {
        'idee': {'type': 'string', 'description': 'one sentence: what the picture shows and what moves'},
        'bilder': {'type': 'integer', 'description': 'frames in the film, 16 to 48'},
        'dauer_ms': {'type': 'integer', 'description': 'time per frame, 50 to 120'},
        'himmel': {'type': 'object', 'properties': {
            'oben': {'type': 'string'}, 'unten': {'type': 'string'}}, 'required': ['oben', 'unten']},
        'formen': {'type': 'array', 'items': {'type': 'object', 'properties': {
            'name': {'type': 'string'},
            'art': {'type': 'string', 'enum': ['rechteck', 'ellipse', 'polygon', 'linie']},
            'punkte': {'type': 'array', 'items': _punkt},
            'glatt': {'type': 'boolean'},
            'farbe': {'type': 'string'},
            'umriss': {'type': 'boolean'},
            'breite': _zahl,
            'rundung': _zahl,
            'deckkraft': _zahl,
            'weich': _zahl,
            'bewegung': {'type': 'object', 'properties': {
                'art': {'type': 'string', 'enum': BEWEGUNGEN},
                'mitte': _punkt, 'staerke': _zahl, 'takt': {'type': 'integer'}, 'phase': _zahl},
                'required': ['art', 'mitte', 'staerke', 'takt', 'phase']},
        }, 'required': ['name', 'art', 'punkte', 'glatt', 'farbe', 'umriss', 'breite', 'rundung',
                        'deckkraft', 'weich', 'bewegung']}},
        'effekte': {'type': 'array', 'items': {'type': 'object', 'properties': {
            'art': {'type': 'string', 'enum': EFFEKTE},
            'bereich': {'type': 'array', 'items': _zahl},
            'farbe': {'type': 'string'},
            'anzahl': {'type': 'integer'},
            'takt': {'type': 'integer'},
            'vor_form': {'type': 'integer'}},
            'required': ['art', 'bereich', 'farbe', 'anzahl', 'takt', 'vor_form']}},
    },
    'required': ['idee', 'bilder', 'dauer_ms', 'himmel', 'formen', 'effekte'],
}

AUFGABE = f"""You paint the album picture for a music box for small children. The picture is
{W} x {H} pixels, x to the right, y down, and runs as a short endless film. You return the scene
as data, a program draws it.

Style: a picture book for toddlers. Few large, clear shapes, strong friendly colors, dark outlines
(umriss: true, breite 2) on all objects, none on sky and background. Match the style of the attached
pictures. One main motif, large, centered and recognizable at once, with few extras.

Strictly forbidden: people, human faces, characters from the series, text, letters, numbers, logos.
Allowed: places, objects, vehicles, weather, and ordinary animals.

formen (shapes) are painted in list order, the first one at the back. art is one of:
- rechteck (rectangle): punkte = two corners [[x0,y0],[x1,y1]], rundung = corner radius
- ellipse: punkte = two corners of the bounding box
- polygon: punkte = at least 3 corners; glatt: true makes a smooth curve (hills, clouds, flames)
- linie (line): punkte = path, breite = width, glatt as above, farbe = line color
farbe = "#rrggbb", empty = no fill. deckkraft = opacity 0 to 1, weich = blur in pixels (0 = sharp,
3 to 8 for glows). Shapes may extend beyond the edge.

bewegung (motion) per shape, everything loops seamlessly: takt = whole number of repeats per film,
phase 0 to 1 shifts shapes against each other, mitte = pivot or reference point, staerke = strength.
- keine: none
- drehen: rotates takt times around mitte (negative staerke = other direction), e.g. wheels
- pendeln: swings around mitte, staerke = degrees
- schweben / schaukeln: up and down / left and right, staerke = pixels
- wandern: moves across and comes back seamlessly, staerke = distance per loop
  (e.g. 280 for the whole width, negative = left), good for clouds
- steigen: rises by staerke pixels, grows and fades out (smoke, steam)
- pulsieren: grows and shrinks around mitte, staerke = fraction (0.1 = 10 percent)
- blinken: on and off; leuchten: softly brighter and darker (lamps, glows)
- flackern: flickers upwards from mitte (bottom of the flame), staerke about 0.15
Shapes that move together get the same bewegung with the same mitte.

effekte (may be empty): regen (rain), schnee (snow), funkeln (stars, glitter), rauch (smoke),
blasen (bubbles), funken (sparks); bereich = [x0,y0,x1,y1], anzahl = amount, takt as above,
vor_form = index of the shape the effect is painted before (-1 = in front). Smoke rises from the
middle of the bottom edge.

The picture sits under glass: the top corners are rounded with radius 43, the bottom ones with 12.
The track number is at ({44},{40}), a circle of radius 22; seek arrows appear at (28,100) and
(212,100), radius 20. Put nothing important there.

Motion: 2 to 4 moving things, everything else stands still. Moving things are small to medium
(together at most a quarter of the area per frame), because only changes are sent to the display.
bilder 24 to 40 and dauer_ms 50 to 90 give calm motion. Typical are 30 to 90 shapes."""

# ---- Drawing


def farbe(s):
    s = (s or '').strip().lstrip('#')
    if s.lower() in ('', 'keine', 'none', 'transparent'):
        return None
    if len(s) == 3:
        s = ''.join(c * 2 for c in s)
    try:
        return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))
    except ValueError:
        return (128, 128, 128)


def welle(k, p, u):
    return math.sin(2 * math.pi * (k * u + p))


def verschiebe(pts, dx, dy):
    return [(x + dx, y + dy) for x, y in pts]


def skaliere(pts, sx, sy, cx, cy):
    return [(cx + (x - cx) * sx, cy + (y - cy) * sy) for x, y in pts]


def ellipse_punkte(x0, y0, x1, y1, n=72):
    cx, cy, rx, ry = (x0 + x1) / 2, (y0 + y1) / 2, abs(x1 - x0) / 2, abs(y1 - y0) / 2
    return [(cx + rx * math.cos(2 * math.pi * i / n), cy + ry * math.sin(2 * math.pi * i / n)) for i in range(n)]


def rechteck_punkte(x0, y0, x1, y1, r):
    x0, x1, y0, y1 = min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1)
    r = max(0.0, min(r, (x1 - x0) / 2, (y1 - y0) / 2))
    if r < 0.5:
        return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    pts = []
    for cx, cy, a0 in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
        for i in range(9):
            a = math.radians(a0 + 90 * i / 8)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def glaetten(pts, zu, n=10):
    """Catmull-Rom through the points, zu = closed curve."""
    if len(pts) < 3:
        return pts
    p = list(pts)
    m = len(p)
    aus = []
    for i in range(m if zu else m - 1):
        a, b, c, d = (p[(i - 1) % m] if zu or i else p[0], p[i], p[(i + 1) % m],
                      p[(i + 2) % m] if zu or i + 2 < m else p[-1])
        for s in range(n):
            t = s / n
            t2, t3 = t * t, t * t * t
            aus.append(tuple(0.5 * (2 * b[j] + (-a[j] + c[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t2
                                    + (-a[j] + 3 * b[j] - 3 * c[j] + d[j]) * t3) for j in (0, 1)))
    if not zu:
        aus.append(p[-1])
    return aus


def umriss_von(f):
    """Shape as a list of points."""
    pts = [(float(q[0]), float(q[1])) for q in f.get('punkte') or [] if len(q) >= 2]
    art = f.get('art')
    if art in ('rechteck', 'ellipse'):
        if len(pts) < 2:
            return None
        (x0, y0), (x1, y1) = pts[0], pts[1]
        return ellipse_punkte(x0, y0, x1, y1) if art == 'ellipse' else rechteck_punkte(x0, y0, x1, y1, f.get('rundung') or 0)
    if art == 'linie':
        return glaetten(pts, False) if f.get('glatt') else (pts if len(pts) >= 2 else None)
    if len(pts) < 3:
        return None
    return glaetten(pts, True) if f.get('glatt') else pts


def lagen(pts, b, u):
    """Moved position(s) of a shape at time u (0..1): list of (points, opacity)."""
    art = (b or {}).get('art', 'keine')
    if art == 'keine' or not b:
        return [(pts, 1.0)]
    k = max(1, int(round(b.get('takt') or 1)))
    p = float(b.get('phase') or 0)
    st = float(b.get('staerke') or 0)
    m = b.get('mitte') or []
    cx, cy = (m[0], m[1]) if len(m) >= 2 else (sum(x for x, _ in pts) / len(pts), sum(y for _, y in pts) / len(pts))
    w = welle(k, p, u)
    if art == 'drehen':
        return [(drehe(pts, 360 * (k * u + p) * (1 if st >= 0 else -1), cx, cy), 1.0)]
    if art == 'pendeln':
        return [(drehe(pts, st * w, cx, cy), 1.0)]
    if art == 'schweben':
        return [(verschiebe(pts, 0, st * w), 1.0)]
    if art == 'schaukeln':
        return [(verschiebe(pts, st * w, 0), 1.0)]
    if art == 'wandern':
        s = ((k * u + p) % 1) * st
        return [(verschiebe(pts, s, 0), 1.0), (verschiebe(pts, s - st, 0), 1.0)]
    if art == 'steigen':
        fr = (k * u + p) % 1
        g = 1 + 0.8 * fr
        return [(skaliere(verschiebe(pts, 0, -st * fr), g, g, cx, cy - st * fr), math.sin(math.pi * fr))]
    if art == 'pulsieren':
        g = 1 + st * w
        return [(skaliere(pts, g, g, cx, cy), 1.0)]
    if art == 'blinken':
        return [(pts, 1.0)] if w >= 0 else []
    if art == 'leuchten':
        return [(pts, 0.25 + 0.75 * (0.5 + 0.5 * w))]
    if art == 'flackern':
        sy = 1 + (st or 0.15) * (0.6 * w + 0.4 * welle(2 * k, p * 3 + 0.25, u))
        sx = 1 - 0.3 * (sy - 1)
        return [(skaliere(pts, sx, sy, cx, cy), 1.0)]
    return [(pts, 1.0)]


def male_form(z, f, u):
    pts = umriss_von(f)
    if not pts:
        return
    fill = farbe(f.get('farbe'))
    linie = f.get('art') == 'linie'
    breite = max(0.5, float(f.get('breite') or 2))
    deck = max(0.0, min(1.0, float(1 if f.get('deckkraft') is None else f['deckkraft'])))
    weich = max(0.0, min(12.0, float(f.get('weich') or 0)))
    for q, a in lagen(pts, f.get('bewegung'), u):
        a *= deck
        if a <= 0.02 or fill is None and not (f.get('umriss') and not linie):
            continue
        if a >= 0.98 and weich == 0:
            if linie:
                z.linie(q, fill, breite)
            else:
                z.poly(q, fill, ol=OL if f.get('umriss') else None, w=breite)
            continue
        if fill is None:                     # no fill: only the outline
            ol_a = OL + (int(round(255 * a)),)

            def umriss(d, s, q=q, ol_a=ol_a):
                pp = [(x * s, y * s) for x, y in q]
                d.line(pp + [pp[0], pp[1]], fill=ol_a, width=max(1, int(breite * s)), joint='curve')
            z.schicht(umriss, weich)
            continue
        farbe_a = fill + (int(round(255 * a)),)

        def zeichne(d, s, q=q, farbe_a=farbe_a):
            pp = [(x * s, y * s) for x, y in q]
            if linie:
                d.line(pp, fill=farbe_a, width=max(1, int(breite * s)), joint='curve')
            else:
                d.polygon(pp, fill=farbe_a)
        z.schicht(zeichne, weich)


def male_effekt(z, e, u, nr):
    b = (list(e.get('bereich') or []) + [0, 0, W, H])[:4]
    x0, y0, x1, y1 = min(b[0], b[2]), min(b[1], b[3]), max(b[0], b[2]), max(b[1], b[3])
    bw, bh = max(1, x1 - x0), max(1, y1 - y0)
    n = max(1, min(120, int(e.get('anzahl') or 10)))
    k = max(1, int(e.get('takt') or 1))
    c = farbe(e.get('farbe')) or (255, 255, 255)
    rnd = random.Random(1000 + nr)
    art = e.get('art')
    if art == 'regen':
        for _ in range(n):
            x, ph, kk = x0 + rnd.random() * bw, rnd.random(), k * rnd.choice((2, 3))
            y = y0 - 6 + ((ph + kk * u) % 1) * (bh + 6)
            z.linie([(x, y), (x - 1.5, y + 5)], c, 1.2)
    elif art == 'schnee':
        for _ in range(n):
            x, ph, r = x0 + rnd.random() * bw, rnd.random(), 0.9 + rnd.random() * 1.1
            y = y0 - 3 + ((ph + k * u) % 1) * (bh + 6)
            x += 3 * math.sin(2 * math.pi * (u * k * 2 + ph))
            z.kreis(x, y, r, c, ol=None)
    elif art == 'funkeln':
        for _ in range(n):
            x, y, ph = x0 + rnd.random() * bw, y0 + rnd.random() * bh, rnd.random()
            s = 3.2 * max(0.0, welle(k, ph, u))
            if s > 0.4:
                z.poly([(x + s * math.cos(math.pi * i / 4) * (1 if i % 2 == 0 else 0.3),
                         y + s * math.sin(math.pi * i / 4) * (1 if i % 2 == 0 else 0.3)) for i in range(8)], c, ol=None)
    elif art in ('rauch', 'funken', 'blasen'):
        cx = (x0 + x1) / 2
        teile = []
        for i in range(n):
            ph = i / n + rnd.random() * 0.3 / n
            fr = (k * u + ph) % 1
            dx = (rnd.random() - 0.5) * bw * (0.3 if art == 'rauch' else 0.9)
            x = cx + dx * (0.3 + fr) + 3 * math.sin(2 * math.pi * (fr + i * 0.37))
            y = y1 - fr * bh
            teile.append((x, y, fr))
        if art == 'rauch':
            def zeichne(d, s):
                for x, y, fr in teile:
                    r = (3 + 9 * fr) * min(1, bw / 30)
                    a = int(200 * (1 - fr) * min(1, fr * 6))
                    d.ellipse([(x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s], fill=c + (a,))
            z.schicht(zeichne, 1.2)
        elif art == 'funken':
            for x, y, fr in teile:
                if fr < 0.85:
                    z.kreis(x, y, 1.4 * (1 - fr) + 0.5, c, ol=None)
        else:
            for x, y, fr in teile:
                r = 1.5 + 2 * ((x * 7) % 1)
                z.bogen(x, y, r, 0, 360, c, 1.0)


def male_bild(sz, t, n):
    u = t / n
    z = Z()
    hm = sz.get('himmel') or {}
    z.verlauf(0, H, farbe(hm.get('oben')) or (120, 190, 240), farbe(hm.get('unten')) or (200, 230, 250))
    formen = sz.get('formen') or []
    effekte = sz.get('effekte') or []
    for i, f in enumerate(formen):
        for nr, e in enumerate(effekte):
            if e.get('vor_form') == i:
                male_effekt(z, e, u, nr)
        male_form(z, f, u)
    for nr, e in enumerate(effekte):
        v = e.get('vor_form')
        if v is None or v < 0 or v >= len(formen):
            male_effekt(z, e, u, nr)
    return z.fertig()


def zeichne_szene(sz, ordner):
    """Film from the scene description, without the API."""
    n = max(12, min(48, int(sz.get('bilder') or 32)))
    ms = max(40, min(150, int(sz.get('dauer_ms') or 70)))
    bilder = [male_bild(sz, t, n) for t in range(n)]
    groesse, mittel = szenen.schreibe_film(ordner, bilder, ms)
    return bilder, groesse, mittel


def blick(bilder, pfad):
    """Three frames side by side, double size, with glass edge and controls as lines."""
    n = len(bilder)
    teile = []
    for k in (0, n // 3, 2 * n // 3):
        im = bilder[k].resize((W * 2, H * 2), Image.LANCZOS)
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([0, 0, W * 2 - 1, H * 2 + 120], radius=86, outline=(255, 0, 255), width=2)
        for cx, cy, r in ((44, 40, 22), (28, 100, 20), (212, 100, 20)):
            d.ellipse([(cx - r) * 2, (cy - r) * 2, (cx + r) * 2, (cy + r) * 2], outline=(255, 0, 255), width=2)
        teile.append(im)
    ganz = Image.new('RGB', (W * 2 * 3 + 20, H * 2), (255, 255, 255))
    for i, im in enumerate(teile):
        ganz.paste(im, (i * (W * 2 + 10), 0))
    ganz.save(pfad)
    return pfad


# ---- Claude

_claude = None
_sperre = threading.Lock()
KOSTEN = [0.0]
STILL = False                       # one line per picture when painting many


def client():
    global _claude
    import anthropic
    if _claude is None:
        _claude = anthropic.Anthropic()
    return _claude


def bild_block(pfad_oder_bild, gross=2):
    im = Image.open(pfad_oder_bild) if isinstance(pfad_oder_bild, str) else pfad_oder_bild
    im = im.convert('RGB')
    if gross != 1:
        im = im.resize((im.width * gross, im.height * gross), Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, 'PNG')
    return {'type': 'image', 'source': {'type': 'base64', 'media_type': 'image/png',
                                        'data': base64.b64encode(buf.getvalue()).decode()}}


def frage_claude(inhalt, system=None, schema=None, aufwand=None):
    """One request, answer as dict (a scene by default)."""
    with client().beta.messages.stream(
            model=MODELL, max_tokens=64000, system=system or AUFGABE,
            messages=[{'role': 'user', 'content': inhalt}],
            output_config={'effort': aufwand or AUFWAND,
                           'format': {'type': 'json_schema', 'schema': streng(schema or SCHEMA)}},
            betas=['server-side-fallback-2026-07-01'],
            extra_body={'fallbacks': 'default'}) as s:
        antwort = s.get_final_message()
    if antwort.stop_reason == 'refusal':
        raise RuntimeError('refused')
    if antwort.stop_reason == 'max_tokens':
        raise RuntimeError('answer cut off')
    u = antwort.usage
    kosten = u.input_tokens * 4e-6 + u.output_tokens * 20e-6
    with _sperre:
        KOSTEN[0] += kosten
    if not STILL:
        print(f'  Claude: {u.input_tokens} tokens in, {u.output_tokens} out, about ${kosten:.2f}', flush=True)
    return json.loads(next(b.text for b in antwort.content if b.type == 'text'))


def streng(schema):
    import copy
    s = copy.deepcopy(schema)

    def geh(x):
        if isinstance(x, dict):
            if x.get('type') == 'object':
                x['additionalProperties'] = False
            for v in x.values():
                geh(v)
        elif isinstance(x, list):
            for v in x:
                geh(v)
    geh(s)
    return s


def stilbilder(ohne):
    bl = []
    for o in sorted(glob.glob(os.path.join(KARTE, 'A*'))):
        name = os.path.basename(o)
        pfad = os.path.join(o, 'cover.bmp')
        if name != ohne and os.path.exists(pfad) and not os.path.exists(os.path.join(o, 'szene.json')):
            bl.append(bild_block(pfad))
    if not bl:                      # no scenes yet: the examples show the style
        for f, n, _ in list(szenen.BEISPIELE.values())[:3]:
            z = Z()
            f(z, 0, n)
            bl.append(bild_block(z.fertig()))
    return bl[:3]


def folge_waehlen(album, folge=None):
    dateien = sorted(glob.glob(os.path.join(KARTE, album, '*.motive.json')))
    if not dateien:
        raise SystemExit(f'{album}: no motifs yet, run tools/pictures/album.py {album} first')
    if folge:
        dateien = [d for d in dateien if os.path.basename(d).startswith(folge)] or dateien
        return dateien[0]
    albumtitel = os.path.basename(dateien[0]).split(' - ')[-1].split('.')[0]
    for d in dateien:
        if json.load(open(d, encoding='utf-8'))['titel'].lower() == albumtitel.lower():
            return d
    return dateien[0]


def auftrag_text(titel, inhalt, mv):
    return (f'Audio story "{titel}": {inhalt}\n\n'
            f'Paint this motif: {mv["titel"]}. Picture: {mv["bild"]} Motion: {mv["bewegung"]}\n\n'
            'The pictures above are from the other albums, match their style.')


def entwerfen(album, folge=None, motiv=1, runden=1):
    m = json.load(open(folge_waehlen(album, folge), encoding='utf-8'))
    mv = m['motive'][max(0, min(len(m['motive']) - 1, motiv - 1))]
    print(f'{album}: track "{m["titel"]}", motif "{mv["titel"]}"', flush=True)
    return malen(auftrag_text(m['titel'], m['inhalt'], mv), os.path.join(KARTE, 'entwurf', album), runden, album)


def malen(auftrag, ordner, runden=1, ohne=None):
    """Design, draw and improve a scene; the result goes to ordner."""
    os.makedirs(ordner, exist_ok=True)
    t0 = time.time()
    sz = frage_claude(stilbilder(ohne) + [{'type': 'text', 'text': auftrag}])
    for r in range(runden + 1):
        json.dump(sz, open(os.path.join(ordner, f'szene_{r}.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
        bilder, groesse, mittel = zeichne_szene(sz, ordner)
        pfad = blick(bilder, os.path.join(ordner, f'blick_{r}.png'))
        if not STILL:
            print(f'  Round {r}: {len(sz.get("formen") or [])} shapes, {len(bilder)} frames, film.bin {groesse / 1024:.0f} KB, '
                  f'{mittel:.0f} pixels change per frame; {sz.get("idee", "")}', flush=True)
        if r == runden:
            break
        sz = frage_claude([
            bild_block(pfad, 1),
            {'type': 'text', 'text':
             f'This is your scene as drawn on the box (double size, at 0, 1/3 and 2/3 of the film). '
             f'Magenta: glass edge, track number top left, seek arrows left and right.\n'
             f'On average {mittel:.0f} of {W * H} pixels change per frame, film.bin {groesse / 1024:.0f} KB.\n\n'
             f'The task was: {auftrag}\n\nYour scene:\n{json.dumps(sz, ensure_ascii=False)}\n\n'
             'Check critically: is the motif recognizable at once, are the shapes clean, are sizes and overlaps '
             'right, is nothing important under the magenta areas, is the motion visible but not too large? '
             'Return the improved, complete scene.'}])
    shutil.copy(os.path.join(ordner, f'szene_{runden}.json'), os.path.join(ordner, 'szene.json'))
    if not STILL:
        print(f'  done in {time.time() - t0:.0f} s: {ordner}', flush=True)
    return ordner


# ---- Pictures per track

MOMENTE = """You get the plot, scenes (times in mm:ss) and motif ideas of an audio story for small
children. While it plays, the music box shows exactly {n} animated picture(s), one after another,
that follow the plot. Choose {n} moment(s):
- Picture 1 from second 0: the place or mood at the beginning. If it is the only picture,
  the motif that fits the whole story best.
- Each further picture from the start of a scene, when the story reaches a new place or the big
  event begins; the last one is the climax. Spread them out, a new one about every 4 minutes.
- Each picture must fit the whole time it is shown.
- The pictures must differ clearly (other place or other main motif).
Describe each one as a motif for a picture-book image of 240 x 200: no people, no characters from
the series, no text; places, objects, vehicles, weather, ordinary animals.
bewegung: 2 to 4 small things that move in a short endless loop."""
BILD_TAKT = 240          # a new picture about every 4 min


def bildzahl(dauer):
    """Pictures per track: none under 1 min, then one per 4 min, at most 3."""
    if dauer < 60:
        return 0
    return max(1, min(3, math.ceil(dauer / BILD_TAKT)))

MOMENTE_SCHEMA = {'type': 'object', 'properties': {'bilder': {'type': 'array', 'items': {
    'type': 'object', 'properties': {
        'ab_sekunde': {'type': 'integer'}, 'titel': {'type': 'string'},
        'bild': {'type': 'string'}, 'bewegung': {'type': 'string'}},
    'required': ['ab_sekunde', 'titel', 'bild', 'bewegung']}}}, 'required': ['bilder']}


def folgen(album):
    """Motif files in the track order of the box."""
    return sorted(glob.glob(os.path.join(KARTE, album, '*.motive.json')), key=lambda d: os.path.basename(d).lower())


def momente(album, neu=False):
    for d in folgen(album):
        m = json.load(open(d, encoding='utf-8'))
        if 'bilder' in m and not neu:
            continue
        ab = json.load(open(d.replace('.motive.json', '.abschrift.json'), encoding='utf-8'))
        n = bildzahl(ab['dauer'])
        if n == 0:
            m['bilder'] = []
            json.dump(m, open(d, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
            print(f'{album} {m["titel"]}: {ab["dauer"]:.0f} s, no picture of its own', flush=True)
            continue
        frage = json.dumps({k: m[k] for k in ('titel', 'inhalt', 'szenen', 'motive')}, ensure_ascii=False)
        r = frage_claude([{'type': 'text', 'text': f'Length of the track: {ab["dauer"]:.0f} s\n\n{frage}'}],
                         system=MOMENTE.format(n=n), schema=MOMENTE_SCHEMA, aufwand='medium')
        b = sorted(r['bilder'], key=lambda x: x['ab_sekunde'])[:n]
        b[0]['ab_sekunde'] = 0
        m['bilder'] = b
        json.dump(m, open(d, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
        print(f'{album} {m["titel"]}: ' + ', '.join(f'{x["ab_sekunde"] // 60}:{x["ab_sekunde"] % 60:02d} {x["titel"]}' for x in b),
              flush=True)


def bilder_txt(album):
    zeilen = ['# track picture fromSecond (tools/pictures/maler.py)']
    for e, d in enumerate(folgen(album), 1):
        for k, b in enumerate(json.load(open(d, encoding='utf-8')).get('bilder') or [], 1):
            if os.path.exists(os.path.join(KARTE, album, f'b{e}_{k}.bmp')):
                zeilen.append(f'{e} {k} {int(b["ab_sekunde"])}')
    open(os.path.join(KARTE, album, 'bilder.txt'), 'w', newline='\n').write('\n'.join(zeilen) + '\n')
    return len(zeilen) - 1


def ein_folgenbild(album, e, k, m, b, runden):
    name = f'b{e}_{k}'
    t0 = time.time()
    try:
        ordner = malen(auftrag_text(m['titel'], m['inhalt'], b), os.path.join(KARTE, 'entwurf', album, name), runden)
    except Exception as x:
        print(f'{album} {name} {m["titel"]}: ERROR {type(x).__name__}: {x}', flush=True)
        return False
    for von, nach in (('cover.bmp', '.bmp'), ('film.bin', '.bin'), ('szene.json', '.json')):
        shutil.copy(os.path.join(ordner, von), os.path.join(KARTE, album, name + nach))
    kb = os.path.getsize(os.path.join(ordner, 'film.bin')) / 1024
    print(f'{album} {name} {m["titel"]} from {b["ab_sekunde"] // 60}:{b["ab_sekunde"] % 60:02d} "{b["titel"]}": '
          f'{time.time() - t0:.0f} s, {kb:.0f} KB, ${KOSTEN[0]:.2f} so far', flush=True)
    return True


def je_folge(alben, runden=1, neu=False, zugleich=5):
    global STILL
    STILL = True
    client()
    with concurrent.futures.ThreadPoolExecutor(max(1, min(len(alben), zugleich))) as pool:
        list(pool.map(lambda al: momente(al, neu), alben))
    arbeit = []
    for al in alben:
        for e, d in enumerate(folgen(al), 1):
            m = json.load(open(d, encoding='utf-8'))
            for k, b in enumerate(m.get('bilder') or [], 1):
                if neu or not os.path.exists(os.path.join(KARTE, al, f'b{e}_{k}.bmp')):
                    arbeit.append((al, e, k, m, b))
    print(f'{len(arbeit)} pictures to paint, {zugleich} at a time', flush=True)
    with concurrent.futures.ThreadPoolExecutor(zugleich) as pool:
        ok = list(pool.map(lambda a: ein_folgenbild(*a, runden), arbeit))
    for al in alben:
        print(f'{al}: bilder.txt with {bilder_txt(al)} pictures', flush=True)
        kontakt(al)
    print(f'done: {sum(ok)} of {len(ok)} pictures, about ${KOSTEN[0]:.2f} in total', flush=True)


def kontakt(album):
    """Overview: one row per track with its pictures."""
    reihen = len(folgen(album))
    blatt = Image.new('RGB', (3 * (W + 8) + 8, reihen * (H + 8) + 8), (255, 255, 255))
    for e in range(1, reihen + 1):
        for k in range(1, 4):
            pfad = os.path.join(KARTE, album, f'b{e}_{k}.bmp')
            if os.path.exists(pfad):
                blatt.paste(Image.open(pfad).convert('RGB'), (8 + (k - 1) * (W + 8), 8 + (e - 1) * (H + 8)))
    os.makedirs(os.path.join(KARTE, 'entwurf', album), exist_ok=True)
    blatt.save(os.path.join(KARTE, 'entwurf', album, 'je_folge.png'))


def nehmen(album):
    von, nach = os.path.join(KARTE, 'entwurf', album), os.path.join(KARTE, album)
    for n in ('szene.json', 'cover.bmp', 'film.bin', 'vorschau.gif'):
        shutil.copy(os.path.join(von, n), os.path.join(nach, n))
    print(f'{album}: the draft is now the album picture (send it with karte.py push)')


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    a = sys.argv[1:]

    def wert(name, sonst=None):
        return a[a.index(name) + 1] if name in a and a.index(name) + 1 < len(a) else sonst
    if a and a[0] == 'draw':
        sz = json.load(open(a[1], encoding='utf-8'))
        bilder, groesse, mittel = zeichne_szene(sz, os.path.dirname(os.path.abspath(a[1])))
        print(f'{len(bilder)} frames, film.bin {groesse / 1024:.0f} KB, {mittel:.0f} pixels change per frame')
    elif a and '--per-track' in a:
        alben = sorted(os.path.basename(o) for o in glob.glob(os.path.join(KARTE, 'A*'))) if a[0] == 'all' else [a[0]]
        je_folge(alben, int(wert('--rounds', 1)), '--redo' in a)
    elif a and '--accept' in a:
        nehmen(a[0])
    elif a:
        entwerfen(a[0], wert('--track'), int(wert('--motif', 1)), int(wert('--rounds', 1)))
    else:
        print(__doc__)
