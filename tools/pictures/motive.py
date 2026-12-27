"""Motive je Folge aus der Abschrift: Claude API oder Ollama (lokal).

    python tools/pictures/motive.py               alle Folgen mit Abschrift
    python tools/pictures/motive.py A0004         nur ein Album
    python tools/pictures/motive.py --neu ...     auch fertige noch einmal
        --claude / --ollama                     Dienst waehlen

Dienst: Claude, wenn ANTHROPIC_API_KEY gesetzt ist (auch aus .env im Projekt),
sonst Ollama. Claude rechnet mehrere Folgen zugleich und ist viel schneller;
dabei geht die Abschrift an die Claude API. Mit Ollama bleibt alles auf dem
Rechner. MOTIV_DIENST=claude|ollama und MOTIV_MODELL ueberschreiben die Wahl.

Je Folge entsteht <name>.motive.json neben der MP3, dazu karte/motive.md als
Uebersicht zum Lesen. Grundsatz: keine Figuren aus der Serie, nur Motive
(Orte, Gegenstaende, Tiere, Fahrzeuge, Wetter, Stimmung). Die Dateien bleiben
lokal (.gitignore).
"""
import concurrent.futures
import copy
import glob
import json
import os
import sys
import time

import requests

PROJEKT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
try:                                       # Schluessel aus .env, ohne ihn irgendwo auszugeben
    from dotenv import load_dotenv
    load_dotenv(os.path.join(PROJEKT, '.env'))
except ImportError:
    pass

CLAUDE_MODELL = 'claude-opus-5-5'
CLAUDE_AUFWAND = os.environ.get('MOTIV_AUFWAND', 'medium')
CLAUDE_ZUGLEICH = 5                        # Folgen gleichzeitig

def ollama_adresse():
    """OLLAMA_HOST wie die Ollama-Kommandozeile lesen: auch ohne http:// und ohne Port."""
    h = os.environ.get('OLLAMA_HOST', '').strip() or '127.0.0.1:11434'
    if '://' not in h:
        h = 'http://' + h
    schema, rest = h.split('://', 1)
    rest = rest.rstrip('/')
    if rest.startswith('0.0.0.0'):
        rest = '127.0.0.1' + rest[len('0.0.0.0'):]
    if ':' not in rest.split(']')[-1]:
        rest += ':11434'
    return f'{schema}://{rest}'


OLLAMA = ollama_adresse()
OLLAMA_MODELL = 'mistral-small3.2:24b'
DIENST = os.environ.get('MOTIV_DIENST') or ('claude' if os.environ.get('ANTHROPIC_API_KEY') else 'ollama')
MODELL = os.environ.get('MOTIV_MODELL') or (CLAUDE_MODELL if DIENST == 'claude' else OLLAMA_MODELL)
KONTEXT = int(os.environ.get('MOTIV_KONTEXT', '8192'))   # Abschrift rund 3000 Token, passt so ganz auf die Grafikkarte
HIER = os.path.dirname(os.path.abspath(__file__))
KARTE = os.path.join(os.path.dirname(os.path.dirname(HIER)), 'karte')

AUFGABE = """Du bekommst die automatisch erkannte Abschrift einer Hoerspielfolge fuer kleine Kinder
(Zeitangaben in [mm:ss], Erkennungsfehler sind moeglich, besonders bei Namen).

Fuer jede Folge soll ein kleines bewegtes Bild entstehen (240 x 200 Punkte, Kinderbuchstil,
flache Farben), das auf einer Musikbox fuer Kinder laeuft, solange die Folge spielt.

WICHTIG: Keine Figuren oder Personen aus der Serie zeigen, auch nicht angedeutet. Nur Motive:
Orte, Gebaeude, Gegenstaende, Tiere, Fahrzeuge, Wetter, Natur, Stimmung. Kein Text im Bild.
Das Motiv soll zur Handlung dieser Folge passen, so dass ein Kind die Folge daran erkennt.

Antworte nur mit JSON nach diesem Schema."""

SCHEMA = {
    'type': 'object',
    'properties': {
        'inhalt': {'type': 'string', 'description': 'Handlung in 2 bis 3 Saetzen'},
        'orte': {'type': 'array', 'items': {'type': 'string'}},
        'gegenstaende': {'type': 'array', 'items': {'type': 'string'}},
        'tiere': {'type': 'array', 'items': {'type': 'string'}},
        'fahrzeuge': {'type': 'array', 'items': {'type': 'string'}},
        'wetter_tageszeit': {'type': 'string'},
        'stimmung': {'type': 'string'},
        'szenen': {'type': 'array', 'items': {'type': 'object', 'properties': {
            'von': {'type': 'string', 'description': 'mm:ss'},
            'bis': {'type': 'string', 'description': 'mm:ss'},
            'ort': {'type': 'string'},
            'was_passiert': {'type': 'string'},
            'motiv': {'type': 'string', 'description': 'Bildidee ohne Figuren'}},
            'required': ['von', 'bis', 'ort', 'was_passiert', 'motiv']}},
        'motive': {'type': 'array', 'items': {'type': 'object', 'properties': {
            'titel': {'type': 'string'},
            'bild': {'type': 'string', 'description': 'was zu sehen ist, ohne Figuren'},
            'bewegung': {'type': 'string', 'description': 'was sich in einer kurzen Schleife bewegt'}},
            'required': ['titel', 'bild', 'bewegung']}},
    },
    'required': ['inhalt', 'orte', 'gegenstaende', 'tiere', 'fahrzeuge', 'wetter_tageszeit',
                 'stimmung', 'szenen', 'motive'],
}


def frage_text(titel, abschrift):
    return (f'Folge: {titel}\n\nAbschrift:\n{abschrift}\n\n'
            'Im Feld inhalt die Handlung in 2 bis 3 ganzen Saetzen (nicht den Titel). '
            'Gib 4 bis 8 grobe Szenen und genau 3 Motivvorschlaege.')


def fragen_ollama(titel, abschrift):
    r = requests.post(OLLAMA + '/api/chat', timeout=900, json={
        'model': MODELL, 'stream': False, 'format': SCHEMA,
        'options': {'temperature': 0.2, 'num_ctx': KONTEXT},
        'messages': [
            {'role': 'system', 'content': AUFGABE},
            {'role': 'user', 'content': frage_text(titel, abschrift)},
        ]})
    r.raise_for_status()
    return json.loads(r.json()['message']['content'])


def streng(schema):
    """Fuer die strukturierte Ausgabe von Claude: jedes Objekt ohne weitere Felder."""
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


_claude = None


def fragen_claude(titel, abschrift):
    global _claude
    import anthropic
    if _claude is None:
        _claude = anthropic.Anthropic()          # nimmt ANTHROPIC_API_KEY
    antwort = _claude.beta.messages.create(
        model=MODELL, max_tokens=16000,
        system=AUFGABE,
        messages=[{'role': 'user', 'content': frage_text(titel, abschrift)}],
        output_config={'effort': CLAUDE_AUFWAND,
                       'format': {'type': 'json_schema', 'schema': streng(SCHEMA)}},
        # lehnt Claude ab, rechnet der Server mit einem Ersatzmodell weiter
        betas=['server-side-fallback-2026-07-01'],
        extra_body={'fallbacks': 'default'},     # das installierte SDK kennt den Parameter noch nicht
    )
    if antwort.stop_reason == 'refusal':
        raise RuntimeError(f'abgelehnt ({antwort.stop_details.category if antwort.stop_details else "?"})')
    if antwort.stop_reason == 'max_tokens':
        raise RuntimeError('Antwort abgeschnitten (max_tokens)')
    return json.loads(next(b.text for b in antwort.content if b.type == 'text'))


def fragen(titel, abschrift):
    return fragen_claude(titel, abschrift) if DIENST == 'claude' else fragen_ollama(titel, abschrift)


def titel_von(name):          # "03 Titel - Album.mp3"
    return name.split(' - ')[0].split(' ', 1)[-1]


def uebersicht():
    zeilen = [f'# Motive je Folge (aus der Abschrift, {DIENST})', '',
              'Automatisch erkannt und zusammengefasst, nur lokal. Keine Figuren, nur Motive.', '']
    for ordner in sorted(glob.glob(os.path.join(KARTE, 'A*'))):
        for m in sorted(glob.glob(os.path.join(ordner, '*.motive.json'))):
            d = json.load(open(m, encoding='utf-8'))
            zeilen += [f'## {os.path.basename(ordner)} · {d["titel"]}', '', d['inhalt'], '']
            dinge = [('Orte', d['orte']), ('Gegenstaende', d['gegenstaende']), ('Tiere', d['tiere']),
                     ('Fahrzeuge', d['fahrzeuge'])]
            for k, v in dinge:
                if v:
                    zeilen.append(f'- {k}: {", ".join(v)}')
            zeilen += [f'- Wetter, Tageszeit: {d["wetter_tageszeit"]}', f'- Stimmung: {d["stimmung"]}', '',
                       'Motive:', '']
            for i, mv in enumerate(d['motive'], 1):
                zeilen.append(f'{i}. **{mv["titel"]}**: {mv["bild"]} Bewegung: {mv["bewegung"]}')
            zeilen += ['', 'Szenen:', '']
            for s in d['szenen']:
                zeilen.append(f'- {s["von"]}–{s["bis"]} {s["ort"]}: {s["was_passiert"]} → {s["motiv"]}')
            zeilen.append('')
    with open(os.path.join(KARTE, 'motive.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(zeilen))


def ollama_da():
    try:
        namen = [m['name'] for m in requests.get(OLLAMA + '/api/tags', timeout=5).json()['models']]
    except requests.RequestException:
        return 'Ollama antwortet nicht unter ' + OLLAMA + ' (ollama serve starten)'
    return None if MODELL in namen else f'Modell {MODELL} fehlt in Ollama (ollama pull {MODELL})'


def eine_folge(txt):
    basis = txt[:-len('.abschrift.txt')]
    name = os.path.basename(basis)
    album = os.path.basename(os.path.dirname(txt))
    t0 = time.time()
    try:
        d = fragen(titel_von(name), open(txt, encoding='utf-8').read())
    except Exception as e:                      # eine Folge darf scheitern, die anderen laufen weiter
        print(f'{album} {titel_von(name)}: FEHLER {type(e).__name__}: {e}', flush=True)
        return False
    d = {'titel': titel_von(name), 'datei': name + '.mp3', 'modell': MODELL, **d}
    with open(basis + '.motive.json', 'w', encoding='utf-8') as f:
        json.dump(d, f, ensure_ascii=False, indent=1)
    print(f'{album} {titel_von(name)}: {time.time() - t0:.0f} s, {len(d["szenen"])} Szenen', flush=True)
    return True


def motive_alben(alben=('A*',), neu=False):
    """Motive fuer alle Folgen mit Abschrift, fertige bleiben (ausser neu)."""
    if DIENST == 'ollama':
        fehler = ollama_da()
        if fehler:
            print(fehler, flush=True)
            return False
    offen = [txt for al in alben for txt in sorted(glob.glob(os.path.join(KARTE, al, '*.abschrift.txt')))
             if neu or not os.path.exists(txt[:-len('.abschrift.txt')] + '.motive.json')]
    print(f'Motive mit {DIENST} ({MODELL}): {len(offen)} Folgen', flush=True)
    zugleich = CLAUDE_ZUGLEICH if DIENST == 'claude' else 1
    with concurrent.futures.ThreadPoolExecutor(zugleich) as pool:
        ok = all(pool.map(eine_folge, offen))
    uebersicht()
    return ok


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')   # Umlaute auch in der Windows-Konsole
    a = sys.argv[1:]
    if '--claude' in a or '--ollama' in a:
        DIENST = 'claude' if '--claude' in a else 'ollama'
        MODELL = os.environ.get('MOTIV_MODELL') or (CLAUDE_MODELL if DIENST == 'claude' else OLLAMA_MODELL)
    motive_alben([x for x in a if not x.startswith('--')] or ['A*'], '--neu' in a)
