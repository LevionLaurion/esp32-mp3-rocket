"""Ein Album fuer die Box vorbereiten, fuer alte und neue Alben gleich.

    python tools/pictures/album.py                 Stand aller Alben in karte/
    python tools/pictures/album.py A0005           alles Fehlende fuer A0005 machen
    python tools/pictures/album.py alle            alles Fehlende fuer alle Alben
        --holen     vorher MP3 und Inhaltsliste von der Box holen (tools/karte.py holen)
        --bringen   danach Bild und Film auf die Karte bringen (tools/karte.py bringen)
        --neu       Abschrift, Motive und Bild auch dann neu, wenn es sie schon gibt
        --malen     fehlendes Bild von Claude entwerfen lassen (tools/pictures/maler.py, kostet
                    etwa 0,40 $ je Bild) und gleich als Albumbild nehmen
        --je-folge  dazu 3 Bilder je Folge, die der Handlung folgen (maler.py, bilder.txt)

Schritte, jeder nur wenn noetig:
    1. abschreiben   Whisper auf der Grafikkarte    tools/pictures/abschrift.py
    2. Motive        Claude oder Ollama, keine Figuren  tools/pictures/motive.py -> karte/motive.md
    3. Bild + Film   szene.json im Album (von Claude, tools/pictures/maler.py) oder Szene in
                     szenen.py -> cover.bmp, film.bin
    4. Original      Cover aus der MP3, eingepasst -> original.bmp (die Box zeigt es die
                     ersten Sekunden jeder Folge und nach dem Albumwechsel, damit das Kind
                     sein Hoerspiel erkennt; danach die eigenen Bilder)
    5. auf die Karte                                tools/karte.py bringen

Ein neues Album: Ordner A000x mit den MP3 auf die SD-Karte (wie die anderen), dann
"album.py A000x --holen --malen --bringen". Ohne --malen: Bild selbst entwerfen mit
"maler.py A000x" (Entwurf in karte/entwurf/, mit --nehmen uebernehmen) oder eine Szene in
szenen.py schreiben; die Motive stehen in karte/motive.md. Bis dahin zeigt die Box die
Farbflaeche mit der Nummer, oder mit --original das Bild aus der MP3 (zeigt meist Figuren).

Obergrenzen der Box: 16 Alben auf der Karte, 24 Folgen je Album (ALBUM_MAX, TRACK_MAX in
src/main.cpp). Mehr liest sie nicht ein, und mehr passt nicht als Kreise in die Auswahl am
Display. Der Stand (Aufruf ohne Angaben) sagt, wie viel Platz noch ist. Fuer grosse Kreise:
je Figur hoechstens 5 Alben.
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
    if not wahl or wahl == ['alle']:
        return alle
    fehlt = [w for w in wahl if w not in alle]
    if fehlt:
        sys.exit(f'nicht in karte/: {", ".join(fehlt)} (erst mit --holen von der Box holen)')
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
    print(f'{"Album":6} {"Titel":34} {"MP3":>3} {"Abschr.":>7} {"Motive":>6}  Szene  Bild  Film  Orig')
    for o in liste:
        s = stand(o)
        ja = lambda b: ' ja  ' if b else ' -   '
        print(f'{s["ordner"]:6} {s["titel"][:34]:34} {s["mp3"]:>3} {s["abschrift"]:>4}/{s["mp3"]:<2} '
              f'{s["motive"]:>3}/{s["mp3"]:<2}  {ja(s["szene"])}  {ja(s["bild"])} {ja(s["film"])} {ja(s["orig"])}')
    grenzen()


def grenzen():
    """Sagt, wie nah die Karte an den Obergrenzen der Box ist (siehe oben)."""
    alle = ordner_von([])
    print(f'\n{len(alle)} von hoechstens {ALBEN_MAX} Alben auf der Karte, je Album hoechstens '
          f'{FOLGEN_MAX} Folgen (Box und Auswahl am Display).')
    if len(alle) > ALBEN_MAX:
        print(f'ACHTUNG: {len(alle) - ALBEN_MAX} Alben zu viel, die Box liest nur {ALBEN_MAX}.')
    for o in alle:
        n = len(glob.glob(os.path.join(KARTE, o, '*.mp3')))
        if n > FOLGEN_MAX:
            print(f'ACHTUNG: {o} hat {n} Folgen, die Box liest nur {FOLGEN_MAX}.')


def mp3_bild(ordner, mp3=None):
    """Eingebettetes Bild (ID3 APIC) der ersten MP3 im Album, die eins hat, sonst None."""
    from mutagen.id3 import ID3
    from PIL import Image
    for m in [mp3] if mp3 else sorted(glob.glob(os.path.join(KARTE, ordner, '*.mp3'))):
        bilder = ID3(m).getall('APIC')
        if bilder:
            return Image.open(io.BytesIO(bilder[0].data)).convert('RGB')
    return None


def original_bmp(ordner, mp3=None, name='original.bmp'):
    """Cover aus der MP3 als original.bmp, ganz eingepasst (nichts abgeschnitten, das Logo
    sitzt meist oben oder unten). Freie Streifen in der Farbe der jeweiligen Bildkante."""
    from PIL import Image
    im = mp3_bild(ordner, mp3)
    if im is None:
        print(f'{ordner}: keine MP3 mit eingebettetem Bild, kein {name}')
        return False
    s = min(szenen.W / im.width, szenen.H / im.height)
    b, h = max(1, round(im.width * s)), max(1, round(im.height * s))
    im = im.resize((b, h), Image.LANCZOS)
    x0, y0 = (szenen.W - b) // 2, (szenen.H - h) // 2
    bild = Image.new('RGB', (szenen.W, szenen.H))
    kante = lambda box: im.crop(box).resize((1, 1), Image.BOX).getpixel((0, 0))
    if x0:                                   # hoch: links und rechts auffuellen
        bild.paste(kante((0, 0, 4, h)), (0, 0, x0, szenen.H))
        bild.paste(kante((b - 4, 0, b, h)), (x0 + b, 0, szenen.W, szenen.H))
    if y0:                                   # quer: oben und unten auffuellen
        bild.paste(kante((0, 0, b, 4)), (0, 0, szenen.W, y0))
        bild.paste(kante((0, h - 4, b, h)), (0, y0 + h, szenen.W, szenen.H))
    bild.paste(im, (x0, y0))
    _, rgb = szenen.zu565(bild)
    szenen.schreibe_bmp(os.path.join(KARTE, ordner, name), rgb)
    print(f'{ordner}: {name} aus der MP3 ({b} x {h} eingepasst)')
    return True


def original_bild(ordner):
    """Bild aus der ersten MP3 (ID3) als cover.bmp, fuellend auf 240 x 200, ohne Film."""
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
            print(f'{ordner}: Bild aus der MP3 als cover.bmp (ohne Film)')
            return True
    print(f'{ordner}: keine MP3 mit eingebettetem Bild')
    return False


def main():
    a = sys.argv[1:]
    schalter = {x for x in a if x.startswith('--')}
    wahl = [x for x in a if not x.startswith('--')]
    if '--holen' in schalter:
        import karte
        karte.holen(False)
    liste = ordner_von(wahl)
    if not wahl and not schalter:
        zeige_stand(liste)
        return
    neu = '--neu' in schalter
    abschrift.abschreiben_alben(liste, neu)
    motive.motive_alben(liste, neu)
    for o in liste:
        gemalt = os.path.join(KARTE, o, 'szene.json')
        ohne_film = not os.path.exists(os.path.join(KARTE, o, 'film.bin'))
        if os.path.exists(gemalt):               # von Claude entworfen, hier ohne API neu zeichnen
            if neu or ohne_film:
                import maler
                maler.zeichne_szene(json.load(open(gemalt, encoding='utf-8')), os.path.join(KARTE, o))
                print(f'{o}: Bild aus szene.json gezeichnet')
        elif o in szenen.SZENEN:
            if neu or ohne_film:
                szenen.szene(o)
        elif '--malen' in schalter:
            import maler
            maler.entwerfen(o)
            maler.nehmen(o)
        elif '--original' in schalter and (neu or not os.path.exists(os.path.join(KARTE, o, 'cover.bmp'))):
            original_bild(o)
        elif not os.path.exists(os.path.join(KARTE, o, 'cover.bmp')):
            print(f'{o}: noch kein Bild: --malen (Claude) oder Szene in szenen.py, Motive in karte/motive.md')
        if neu or not os.path.exists(os.path.join(KARTE, o, 'original.bmp')):
            original_bmp(o)
    if '--je-folge' in schalter:
        import maler
        maler.je_folge(liste, neu=neu)
    if '--bringen' in schalter:
        import karte
        for o in liste:
            karte.bringen(o)
    print()
    zeige_stand(liste)


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')   # Umlaute auch in der Windows-Konsole
    main()
