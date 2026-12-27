"""Find picture motifs in the transcripts, with Claude or Ollama.

    python tools/pictures/motive.py               all transcribed tracks
    python tools/pictures/motive.py A0004         one album
    python tools/pictures/motive.py --redo        again, even if finished
        --claude / --ollama                       choose the service

Uses Claude if ANTHROPIC_API_KEY is set (also from .env), else Ollama, which stays on your PC.
Writes <name>.motive.json next to the MP3 and karte/motive.md as an overview.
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
try:                                       # API key from .env
    from dotenv import load_dotenv
    load_dotenv(os.path.join(PROJEKT, '.env'))
except ImportError:
    pass

CLAUDE_MODELL = 'claude-opus-5-5'
CLAUDE_AUFWAND = os.environ.get('MOTIV_AUFWAND', 'medium')
CLAUDE_ZUGLEICH = 5                        # tracks at the same time

def ollama_adresse():
    """Read OLLAMA_HOST like the ollama command, also without http:// and port."""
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
KONTEXT = int(os.environ.get('MOTIV_KONTEXT', '8192'))
HIER = os.path.dirname(os.path.abspath(__file__))
KARTE = os.path.join(os.path.dirname(os.path.dirname(HIER)), 'karte')

AUFGABE = """You get the automatic transcript of an audio story for small children
(times in [mm:ss], with recognition errors, especially in names).

Each story gets a small moving picture (240 x 200 pixels, picture-book style, flat colors)
that is shown on a children's music box while the story plays.

IMPORTANT: Do not show or hint at characters or people from the series. Only motifs:
places, buildings, objects, animals, vehicles, weather, nature, mood. No text in the picture.
The motif must fit the plot, so that a child recognizes the story by it.

Answer only with JSON in this schema."""

SCHEMA = {
    'type': 'object',
    'properties': {
        'inhalt': {'type': 'string', 'description': 'plot in 2 to 3 sentences'},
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
            'motiv': {'type': 'string', 'description': 'picture idea without characters'}},
            'required': ['von', 'bis', 'ort', 'was_passiert', 'motiv']}},
        'motive': {'type': 'array', 'items': {'type': 'object', 'properties': {
            'titel': {'type': 'string'},
            'bild': {'type': 'string', 'description': 'what the picture shows, without characters'},
            'bewegung': {'type': 'string', 'description': 'what moves in a short loop'}},
            'required': ['titel', 'bild', 'bewegung']}},
    },
    'required': ['inhalt', 'orte', 'gegenstaende', 'tiere', 'fahrzeuge', 'wetter_tageszeit',
                 'stimmung', 'szenen', 'motive'],
}


def frage_text(titel, abschrift):
    return (f'Story: {titel}\n\nTranscript:\n{abschrift}\n\n'
            'In inhalt, give the plot in 2 to 3 full sentences (not the title). '
            'Give 4 to 8 rough scenes and exactly 3 motifs.')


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
    """Structured output needs additionalProperties: false on every object."""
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
        _claude = anthropic.Anthropic()
    antwort = _claude.beta.messages.create(
        model=MODELL, max_tokens=16000,
        system=AUFGABE,
        messages=[{'role': 'user', 'content': frage_text(titel, abschrift)}],
        output_config={'effort': CLAUDE_AUFWAND,
                       'format': {'type': 'json_schema', 'schema': streng(SCHEMA)}},
        # if Claude refuses, the server continues with a fallback model
        betas=['server-side-fallback-2026-07-01'],
        extra_body={'fallbacks': 'default'},
    )
    if antwort.stop_reason == 'refusal':
        raise RuntimeError(f'refused ({antwort.stop_details.category if antwort.stop_details else "?"})')
    if antwort.stop_reason == 'max_tokens':
        raise RuntimeError('answer cut off (max_tokens)')
    return json.loads(next(b.text for b in antwort.content if b.type == 'text'))


def fragen(titel, abschrift):
    return fragen_claude(titel, abschrift) if DIENST == 'claude' else fragen_ollama(titel, abschrift)


def titel_von(name):          # "03 Title - Album.mp3"
    return name.split(' - ')[0].split(' ', 1)[-1]


def uebersicht():
    zeilen = [f'# Motifs per track (from the transcript, {DIENST})', '',
              'Generated automatically, only for local use.', '']
    for ordner in sorted(glob.glob(os.path.join(KARTE, 'A*'))):
        for m in sorted(glob.glob(os.path.join(ordner, '*.motive.json'))):
            d = json.load(open(m, encoding='utf-8'))
            zeilen += [f'## {os.path.basename(ordner)} · {d["titel"]}', '', d['inhalt'], '']
            dinge = [('Places', d['orte']), ('Objects', d['gegenstaende']), ('Animals', d['tiere']),
                     ('Vehicles', d['fahrzeuge'])]
            for k, v in dinge:
                if v:
                    zeilen.append(f'- {k}: {", ".join(v)}')
            zeilen += [f'- Weather, time of day: {d["wetter_tageszeit"]}', f'- Mood: {d["stimmung"]}', '',
                       'Motifs:', '']
            for i, mv in enumerate(d['motive'], 1):
                zeilen.append(f'{i}. **{mv["titel"]}**: {mv["bild"]} Motion: {mv["bewegung"]}')
            zeilen += ['', 'Scenes:', '']
            for s in d['szenen']:
                zeilen.append(f'- {s["von"]}–{s["bis"]} {s["ort"]}: {s["was_passiert"]} → {s["motiv"]}')
            zeilen.append('')
    with open(os.path.join(KARTE, 'motive.md'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(zeilen))


def ollama_da():
    try:
        namen = [m['name'] for m in requests.get(OLLAMA + '/api/tags', timeout=5).json()['models']]
    except requests.RequestException:
        return 'Ollama does not answer at ' + OLLAMA + ' (start ollama serve)'
    return None if MODELL in namen else f'Model {MODELL} is missing (ollama pull {MODELL})'


def eine_folge(txt):
    basis = txt[:-len('.abschrift.txt')]
    name = os.path.basename(basis)
    album = os.path.basename(os.path.dirname(txt))
    t0 = time.time()
    try:
        d = fragen(titel_von(name), open(txt, encoding='utf-8').read())
    except Exception as e:                      # one track may fail, the others go on
        print(f'{album} {titel_von(name)}: ERROR {type(e).__name__}: {e}', flush=True)
        return False
    d = {'titel': titel_von(name), 'datei': name + '.mp3', 'modell': MODELL, **d}
    with open(basis + '.motive.json', 'w', encoding='utf-8') as f:
        json.dump(d, f, ensure_ascii=False, indent=1)
    print(f'{album} {titel_von(name)}: {time.time() - t0:.0f} s, {len(d["szenen"])} scenes', flush=True)
    return True


def motive_alben(alben=('A*',), neu=False):
    """Motifs for all transcribed tracks, skip finished ones (unless neu)."""
    if DIENST == 'ollama':
        fehler = ollama_da()
        if fehler:
            print(fehler, flush=True)
            return False
    offen = [txt for al in alben for txt in sorted(glob.glob(os.path.join(KARTE, al, '*.abschrift.txt')))
             if neu or not os.path.exists(txt[:-len('.abschrift.txt')] + '.motive.json')]
    print(f'Motifs with {DIENST} ({MODELL}): {len(offen)} tracks', flush=True)
    zugleich = CLAUDE_ZUGLEICH if DIENST == 'claude' else 1
    with concurrent.futures.ThreadPoolExecutor(zugleich) as pool:
        ok = all(pool.map(eine_folge, offen))
    uebersicht()
    return ok


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    a = sys.argv[1:]
    if '--claude' in a or '--ollama' in a:
        DIENST = 'claude' if '--claude' in a else 'ollama'
        MODELL = os.environ.get('MOTIV_MODELL') or (CLAUDE_MODELL if DIENST == 'claude' else OLLAMA_MODELL)
    motive_alben([x for x in a if not x.startswith('--')] or ['A*'], '--redo' in a)
