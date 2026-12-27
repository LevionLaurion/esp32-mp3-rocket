"""Transcribe tracks locally with Whisper (faster-whisper).

    python tools/pictures/abschrift.py            all MP3s in karte/, skips finished ones
    python tools/pictures/abschrift.py A0004      one album
    python tools/pictures/abschrift.py --redo     again, even if finished

Writes <name>.abschrift.json (segments with times) and .abschrift.txt next to the MP3.
Names that Whisper gets wrong can go into hinweis.txt in the album folder.
The language is detected, or set WHISPER_LANG=en.
"""
import glob
import json
import os
import site
import sys
import time

MODELL = 'large-v3-turbo'
HIER = os.path.dirname(os.path.abspath(__file__))
KARTE = os.path.join(os.path.dirname(os.path.dirname(HIER)), 'karte')


def hinweis(mp3):
    """Names for Whisper from hinweis.txt, optional."""
    datei = os.path.join(os.path.dirname(mp3), 'hinweis.txt')
    return open(datei, encoding='utf-8').read().strip() if os.path.exists(datei) else None


def cuda_bibliotheken():
    """Find cuBLAS and cuDNN from the pip packages nvidia-*-cu12 (Windows)."""
    for sp in site.getsitepackages() + [site.getusersitepackages()]:
        for teil in ('cublas', 'cudnn', 'cuda_nvrtc', 'cuda_runtime'):
            d = os.path.join(sp, 'nvidia', teil, 'bin')
            if os.path.isdir(d):
                os.add_dll_directory(d)
                os.environ['PATH'] = d + os.pathsep + os.environ['PATH']


def zeit(s):
    return f'{int(s // 60):02d}:{int(s % 60):02d}'


def lade_ton(mp3):
    """MP3 to 16 kHz mono (float32) with ffmpeg."""
    import subprocess
    import numpy as np
    roh = subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-i', mp3, '-f', 's16le', '-ac', '1',
                          '-ar', '16000', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(roh, np.int16).astype(np.float32) / 32768


def abschreiben(modell, mp3):
    t0 = time.time()
    teile, info = modell.transcribe(
        lade_ton(mp3), language=os.environ.get('WHISPER_LANG') or None, beam_size=5, vad_filter=True,
        condition_on_previous_text=False,       # avoids endless repeats after music
        initial_prompt=hinweis(mp3))
    abschnitte = [{'von': round(s.start, 2), 'bis': round(s.end, 2), 'text': s.text.strip()} for s in teile]
    basis = mp3[:-4]
    daten = {'datei': os.path.basename(mp3), 'modell': MODELL, 'dauer': round(info.duration, 1),
             'abschnitte': abschnitte}
    with open(basis + '.abschrift.json.teil', 'w', encoding='utf-8') as f:
        json.dump(daten, f, ensure_ascii=False, indent=1)
    os.replace(basis + '.abschrift.json.teil', basis + '.abschrift.json')
    with open(basis + '.abschrift.txt', 'w', encoding='utf-8') as f:
        for a in abschnitte:
            f.write(f'[{zeit(a["von"])}] {a["text"]}\n')
    dt = time.time() - t0
    woerter = sum(len(a['text'].split()) for a in abschnitte)
    print(f'{os.path.basename(mp3)[:60]}: {info.duration / 60:.1f} min in {dt:.0f} s, '
          f'{len(abschnitte)} segments, {woerter} words', flush=True)


def abschreiben_alben(alben=('A*',), neu=False):
    """Transcribe all tracks, skip finished ones (unless neu)."""
    dateien = []
    for al in alben:
        dateien += sorted(glob.glob(os.path.join(KARTE, al, '*.mp3')))
    offen = [d for d in dateien if neu or not os.path.exists(d[:-4] + '.abschrift.json')]
    print(f'{len(dateien)} tracks, {len(offen)} to transcribe', flush=True)
    if not offen:
        return
    cuda_bibliotheken()
    from faster_whisper import WhisperModel
    try:
        modell = WhisperModel(MODELL, device='cuda', compute_type='float16')
    except Exception as e:                       # works without a GPU, just much slower
        print('No GPU:', e, '- using the CPU', flush=True)
        modell = WhisperModel(MODELL, device='cpu', compute_type='int8')
    for d in offen:
        abschreiben(modell, d)
    del modell                                   # free the GPU for Ollama


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    a = sys.argv[1:]
    abschreiben_alben([x for x in a if not x.startswith('--')] or ['A*'], '--redo' in a)
