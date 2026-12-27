"""Prepare an album: transcript, motifs, picture, film.

    python tools/pictures/album.py                 status of all albums in karte/
    python tools/pictures/album.py A0005           do what is missing for A0005
    python tools/pictures/album.py all             ... for all albums
        --fetch      copy the album from the rocket first
        --paint      let Claude paint a missing album picture (about $0.40 each)
        --per-track  plus up to 3 pictures per track that follow the plot
        --push       send the result to the rocket
        --original   use the picture from the MP3 instead of a painted one
        --redo       redo everything, even if finished

Limits of the box: 16 albums, 24 tracks each.
"""
import glob
import io
import json
import os
import sys

HIER = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HIER, os.path.dirname(HIER)]
import abschrift  # noqa: E402
import motive     # noqa: E402
import szenen     # noqa: E402

KARTE = szenen.KARTE
ALBEN_MAX = 16      # ALBUM_MAX in src/main.cpp
FOLGEN_MAX = 24     # TRACK_MAX in src/main.cpp


def ordner_von(wahl):
    alle = sorted(os.path.basename(p) for p in glob.glob(os.path.join(KARTE, 'A*')) if os.path.isdir(p))
    if not wahl or wahl == ['all']:
        return alle
    fehlt = [w for w in wahl if w not in alle]
    if fehlt:
        sys.exit(f'not in karte/: {", ".join(fehlt)} (copy it first with --fetch)')
    return wahl


def stand(ordner):
    o = os.path.join(KARTE, ordner)
    mp3 = sorted(glob.glob(os.path.join(o, '*.mp3')))
    zahl = lambda endung: sum(os.path.exists(m[:-4] + endung) for m in mp3)
    titel = ''
    if mp3:
        teile = os.path.basename(mp3[0])[:-4].split(' - ')
        titel = teile[-1] if len(teile) > 1 else ''
    return {
        'ordner': ordner, 'titel': titel, 'mp3': len(mp3),
        'abschrift': zahl('.abschrift.json'), 'motive': zahl('.motive.json'),
        'szene': ordner in szenen.SZENEN or os.path.exists(os.path.join(o, 'szene.json')),
        'bild': os.path.exists(os.path.join(o, 'cover.bmp')),
        'film': os.path.exists(os.path.join(o, 'film.bin')),
        'orig': os.path.exists(os.path.join(o, 'original.bmp')),
    }


def zeige_stand(liste):
    print(f'{"Album":6} {"Title":34} {"MP3":>3} {"Transcr":>7} {"Motifs":>6}  Scene  Pic   Film  Orig')
    for o in liste:
        s = stand(o)
        ja = lambda b: ' yes ' if b else ' -   '
        print(f'{s["ordner"]:6} {s["titel"][:34]:34} {s["mp3"]:>3} {s["abschrift"]:>4}/{s["mp3"]:<2} '
              f'{s["motive"]:>3}/{s["mp3"]:<2}  {ja(s["szene"])}  {ja(s["bild"])} {ja(s["film"])} {ja(s["orig"])}')
    grenzen()


def grenzen():
    """Compare the card with the limits of the box."""
    alle = ordner_von([])
    print(f'\n{len(alle)} of {ALBEN_MAX} albums, at most '
          f'{FOLGEN_MAX} tracks each.')
    if len(alle) > ALBEN_MAX:
        print(f'WARNING: {len(alle) - ALBEN_MAX} albums too many, the box reads only {ALBEN_MAX}.')
    for o in alle:
        n = len(glob.glob(os.path.join(KARTE, o, '*.mp3')))
        if n > FOLGEN_MAX:
            print(f'WARNING: {o} has {n} tracks, the box reads only {FOLGEN_MAX}.')


def mp3_bild(ordner, mp3=None):
    """First embedded picture (ID3 APIC) in the album, or None."""
    from mutagen.id3 import ID3
    from PIL import Image
    for m in [mp3] if mp3 else sorted(glob.glob(os.path.join(KARTE, ordner, '*.mp3'))):
        bilder = ID3(m).getall('APIC')
        if bilder:
            return Image.open(io.BytesIO(bilder[0].data)).convert('RGB')
    return None


def original_bmp(ordner, mp3=None, name='original.bmp'):
    """Cover from the MP3 as original.bmp, fitted without cropping, bars in the edge color."""
    from PIL import Image
    im = mp3_bild(ordner, mp3)
    if im is None:
        print(f'{ordner}: no MP3 with an embedded picture, no {name}')
        return False
    s = min(szenen.W / im.width, szenen.H / im.height)
    b, h = max(1, round(im.width * s)), max(1, round(im.height * s))
    im = im.resize((b, h), Image.LANCZOS)
    x0, y0 = (szenen.W - b) // 2, (szenen.H - h) // 2
    bild = Image.new('RGB', (szenen.W, szenen.H))
    kante = lambda box: im.crop(box).resize((1, 1), Image.BOX).getpixel((0, 0))
    if x0:
        bild.paste(kante((0, 0, 4, h)), (0, 0, x0, szenen.H))
        bild.paste(kante((b - 4, 0, b, h)), (x0 + b, 0, szenen.W, szenen.H))
    if y0:
        bild.paste(kante((0, 0, b, 4)), (0, 0, szenen.W, y0))
        bild.paste(kante((0, h - 4, b, h)), (0, y0 + h, szenen.W, szenen.H))
    bild.paste(im, (x0, y0))
    _, rgb = szenen.zu565(bild)
    szenen.schreibe_bmp(os.path.join(KARTE, ordner, name), rgb)
    print(f'{ordner}: {name} from the MP3 ({b} x {h})')
    return True


def original_bild(ordner):
    """Picture from the first MP3 as cover.bmp, cropped to 240 x 200, no film."""
    from mutagen.id3 import ID3
    from PIL import Image
    mp3 = sorted(glob.glob(os.path.join(KARTE, ordner, '*.mp3')))
    for m in mp3:
        bilder = ID3(m).getall('APIC')
        if bilder:
            im = Image.open(io.BytesIO(bilder[0].data)).convert('RGB')
            s = max(szenen.W / im.width, szenen.H / im.height)
            im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
            x0, y0 = (im.width - szenen.W) // 2, (im.height - szenen.H) // 2
            _, rgb = szenen.zu565(im.crop((x0, y0, x0 + szenen.W, y0 + szenen.H)))
            szenen.schreibe_bmp(os.path.join(KARTE, ordner, 'cover.bmp'), rgb)
            print(f'{ordner}: picture from the MP3 as cover.bmp (no film)')
            return True
    print(f'{ordner}: no MP3 with an embedded picture')
    return False


def main():
    a = sys.argv[1:]
    schalter = {x for x in a if x.startswith('--')}
    wahl = [x for x in a if not x.startswith('--')]
    if '--fetch' in schalter:
        import karte
        karte.holen(False)
    liste = ordner_von(wahl)
    if not wahl and not schalter:
        zeige_stand(liste)
        return
    neu = '--redo' in schalter
    abschrift.abschreiben_alben(liste, neu)
    motive.motive_alben(liste, neu)
    for o in liste:
        gemalt = os.path.join(KARTE, o, 'szene.json')
        ohne_film = not os.path.exists(os.path.join(KARTE, o, 'film.bin'))
        if os.path.exists(gemalt):               # designed by Claude, drawn here without the API
            if neu or ohne_film:
                import maler
                maler.zeichne_szene(json.load(open(gemalt, encoding='utf-8')), os.path.join(KARTE, o))
                print(f'{o}: picture drawn from szene.json')
        elif o in szenen.SZENEN:
            if neu or ohne_film:
                szenen.szene(o)
        elif '--paint' in schalter:
            import maler
            maler.entwerfen(o)
            maler.nehmen(o)
        elif '--original' in schalter and (neu or not os.path.exists(os.path.join(KARTE, o, 'cover.bmp'))):
            original_bild(o)
        elif not os.path.exists(os.path.join(KARTE, o, 'cover.bmp')):
            print(f'{o}: no picture yet: use --paint or add a scene to szenen.py, motifs are in karte/motive.md')
        if neu or not os.path.exists(os.path.join(KARTE, o, 'original.bmp')):
            original_bmp(o)
    if '--per-track' in schalter:
        import maler
        maler.je_folge(liste, neu=neu)
    if '--push' in schalter:
        import karte
        for o in liste:
            karte.bringen(o)
    print()
    zeige_stand(liste)


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    main()
