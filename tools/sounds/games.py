"""Sounds of pinball, breakout and the bike game: karte/system/spiele_klang.wav and src/klang_liste.h

    python tools/sounds/games.py
    curl -F datei=@karte/system/spiele_klang.wav "http://speakerrocket.local/api/datei?pfad=/system/spiele_klang.wav"

The two files belong together: after a change upload AND flash.
"""
import os
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

SR = 22050
PROJ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
AUS = os.path.join(PROJ, 'karte', 'system')
TAU = 2 * np.pi
HALB = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'H': 11}


def nr(n):                                                   # 'F#4' or 'Hb3' to MIDI (H = B)
    return HALB[n[0]] + n.count('#') - n[1:].count('b') + 12 * (int(n[-1]) + 1)


def hz(m):
    return 440 * 2 ** ((m - 69) / 12)


def zeit(s):
    return np.arange(int(SR * s)) / SR


def huelle(t, an, ab):                                       # soft attack, exponential decay, 0 at the end
    return np.clip(t / an, 0, 1) * np.exp(-t / ab) * np.clip((t[-1] - t) / 0.012, 0, 1)


def rausch(t, tief, hoch, saat=1):
    r = np.random.default_rng(saat).standard_normal(len(t))
    return sosfilt(butter(2, [tief, min(hoch, SR / 2.1)], 'band', fs=SR, output='sos'), r) * 0.6


def gleit(t, f0, f1, tau):                                   # slides from f0 to f1
    return np.sin(TAU * np.cumsum(f1 + (f0 - f1) * np.exp(-t / tau)) / SR)


def fm(t, f, verh, tiefe, tau):                              # bell
    return np.sin(TAU * f * t + tiefe * np.exp(-t / tau) * np.sin(TAU * f * verh * t))


def glocke(dauer, f, ab=0.25, verh=3.5, tiefe=1.6):
    t = zeit(dauer)
    return huelle(t, 0.002, ab) * fm(t, f, verh, tiefe, ab * 0.4)


def folge(dauer, toene, abstand, bau):                       # several notes in a row
    a = np.zeros(int(SR * dauer))
    for i, n in enumerate(toene):
        x, p = bau(hz(nr(n))), int(SR * abstand * i)
        x = x[:len(a) - p]
        a[p:p + len(x)] += x
    return a * np.clip((dauer - zeit(dauer)) / 0.03, 0, 1)


def hall(x, laut=0.3, zeiten=(0.031, 0.047, 0.071, 0.109, 0.153)):
    y = x.copy()
    for i, z in enumerate(zeiten):
        n = int(z * SR)
        if n < len(x):
            y[n:] += x[:-n] * laut * 0.75 ** i
    return y * np.clip((len(y) - np.arange(len(y))) / (0.03 * SR), 0, 1)


def klaenge():
    k = {}
    # the small speaker plays little below 300 Hz
    t = zeit(0.12); k['FLIPPER'] = (huelle(t, 0.001, 0.02) * (gleit(t, 520, 240, 0.012) + 0.4 * np.sin(TAU * 1350 * t)) + 0.8 * huelle(t, 0.0005, 0.007) * rausch(t, 900, 5000), 0.6)
    t = zeit(0.16); k['SCHLAG'] = (huelle(t, 0.0007, 0.035) * (gleit(t, 980, 560, 0.018) + 0.5 * np.sin(TAU * 1730 * t) * np.exp(-t * 40)) + 0.7 * huelle(t, 0.0005, 0.008) * rausch(t, 1200, 6000), 0.95)
    t = zeit(0.38); k['KNOPF'] = (hall(huelle(t, 0.001, 0.10) * (gleit(t, 1150, 640, 0.05) + 0.5 * fm(t, 1280, 2.76, 2, 0.05)) + 0.7 * huelle(t, 0.0005, 0.02) * gleit(t, 520, 180, 0.015), 0.22), 0.95)
    t = zeit(0.24); k['SCHLEUDER'] = (huelle(t, 0.001, 0.06) * (gleit(t, 330, 880, 0.05) + 0.4 * np.sign(gleit(t, 165, 440, 0.05))) + 0.5 * huelle(t, 0.0005, 0.012) * rausch(t, 700, 4000), 0.9)
    t = zeit(0.13); k['BANDE'] = (huelle(t, 0.0007, 0.024) * (gleit(t, 1250, 820, 0.012) + 0.35 * np.sin(TAU * 2350 * t) + 0.4 * np.exp(-t * 90) * rausch(t, 1000, 5000)), 0.8)
    k['ZIEL'] = (glocke(0.32, 880, 0.09, 1.41, 2.2) + 0.4 * glocke(0.32, 1760, 0.06), 0.7)
    k['REIHE'] = (hall(folge(0.95, 'C5 E5 G5 C6 E6 G6'.split(), 0.065, lambda f: glocke(0.5, f, 0.16, 2, 1.2))), 0.85)
    k['SPUR'] = (glocke(0.42, 1046.5, 0.13, 4, 0.9), 0.6)
    t = zeit(0.7); k['LOCH'] = (huelle(t, 0.01, 0.3) * np.sin(TAU * np.cumsum(620 * np.exp(-t * 2.4) + 60 * np.sin(TAU * 13 * t)) / SR), 0.75)
    t = zeit(0.32); k['AUSWURF'] = (huelle(t, 0.002, 0.08) * gleit(t, 180, 760, 0.07) + 0.6 * huelle(t, 0.0005, 0.02) * rausch(t, 300, 2500), 0.8)
    t = zeit(0.7); k['ABSCHUSS'] = (huelle(t, 0.002, 0.22) * (gleit(t, 160, 1250, 0.22) * 0.7 + 0.5 * rausch(t, 500, 5000)) + huelle(t, 0.001, 0.03) * gleit(t, 200, 60, 0.02), 0.75)
    t = zeit(0.28); k['WACKEL'] = (huelle(t, 0.002, 0.07) * (gleit(t, 330, 130, 0.05) * 1.2 + 0.8 * rausch(t, 300, 1800) * (1 + np.sin(TAU * 26 * t))), 0.85)
    t = zeit(0.62); k['WARNUNG'] = (np.tanh(3 * np.sin(TAU * np.where(t % 0.3 < 0.15, 740, 555) * t)) * np.where(t % 0.15 < 0.12, 1, 0.1) * np.clip((0.62 - t) / 0.05, 0, 1), 0.55)
    t = zeit(1.5); k['TILT'] = (np.tanh(2.5 * np.sin(TAU * np.cumsum(70 + 330 * np.exp(-t * 2.6)) / SR)) * np.clip((1.5 - t) / 0.5, 0, 1) * (0.7 + 0.3 * np.sign(np.sin(TAU * 11 * t))) + 0.4 * huelle(t, 0.002, 0.2) * rausch(t, 100, 1500), 0.8)
    t = zeit(1.0); k['VERLOREN'] = (np.clip(t / 0.01, 0, 1) * np.clip((1 - t) / 0.4, 0, 1) * np.sin(TAU * np.cumsum(520 * np.exp(-t * 1.7) + 16 * np.sin(TAU * 7 * t)) / SR), 0.65)
    k['RETTUNG'] = (hall(folge(0.7, 'G5 C6 G6'.split(), 0.075, lambda f: glocke(0.45, f, 0.14, 2, 1.5))), 0.75)
    k['EXTRA'] = (hall(folge(1.2, 'C5 G5 E5 C6 G5 E6 C6 G6'.split(), 0.08, lambda f: glocke(0.5, f, 0.18, 3, 1.1))), 0.85)
    k['START'] = (hall(folge(1.15, 'C5 C5 G5 C6'.split(), 0.13, lambda f: glocke(0.6, f, 0.2, 1, 1.8) + 0.5 * glocke(0.6, f / 2, 0.2, 1, 1.2))), 0.8)
    t = zeit(0.5); k['FISCH'] = (huelle(t, 0.004, 0.16) * np.sin(TAU * np.cumsum(500 + 480 * (t * 7 % 1) ** 0.7) / SR), 0.7)
    t = zeit(0.2); k['BLAETTERN'] = (np.sin(np.pi * t / 0.2) ** 2 * rausch(t, 900, 4500) + 0.4 * huelle(t, 0.002, 0.04) * np.sin(TAU * 880 * t), 0.5)
    k['ENDE'] = (hall(folge(1.5, 'G5 E5 C5 G4'.split(), 0.2, lambda f: glocke(0.85, f, 0.3, 2, 1))), 0.75)
    k['REKORD'] = (hall(folge(2.0, 'C5 E5 G5 C6 G5 C6 E6 G6 C7'.split(), 0.11, lambda f: glocke(0.9, f, 0.3, 2, 1.3) + 0.4 * glocke(0.9, f / 2, 0.3, 1, 1))), 0.85)
    t = zeit(0.13); k['SCHLAEGER'] = (huelle(t, 0.001, 0.03) * (gleit(t, 760, 620, 0.02) + 0.45 * np.sin(TAU * 1860 * t)), 0.9)
    k['STEIN'] = (glocke(0.24, 523.25, 0.065, 2, 1.3) + 0.25 * huelle(zeit(0.24), 0.0005, 0.01) * rausch(zeit(0.24), 1500, 6000), 0.9)
    k['HART'] = (glocke(0.3, 1320, 0.07, 1.47, 2.6) + 0.5 * glocke(0.3, 2217, 0.04, 1.3, 1), 0.8)
    t = zeit(0.95); k['BOMBE'] = (huelle(t, 0.002, 0.24) * (rausch(t, 60, 900, 3) * 1.6 + gleit(t, 150, 38, 0.09) * 1.3) + 0.6 * huelle(t, 0.001, 0.05) * rausch(t, 900, 6000), 0.95)
    k['FANG'] = (hall(folge(0.55, 'E5 A5 C#6 E6'.split(), 0.05, lambda f: glocke(0.35, f, 0.11, 2, 1))), 0.75)
    t = zeit(0.24); k['LASER'] = (huelle(t, 0.001, 0.07) * np.tanh(1.8 * gleit(t, 2100, 260, 0.05)), 0.45)
    k['LEVEL'] = (hall(folge(1.6, 'G5 G5 G5 C6 E6 G6 C7'.split(), 0.12, lambda f: glocke(0.7, f, 0.24, 2, 1.2) + 0.5 * glocke(0.7, f / 2, 0.22, 1, 1.2))), 0.85)
    return k


def klang_schreiben():
    alle, ort = [], []
    for name, (x, laut) in klaenge().items():
        x = x - x.mean()
        x = np.tanh(1.3 * x / np.abs(x).max())
        n = int(0.004 * SR)
        x[-n:] *= np.linspace(1, 0, n)                       # ends at 0, no click
        ort.append((name, sum(map(len, alle)), len(x)))
        alle.append(x / np.abs(x).max() * laut * 0.95)
        h = sosfilt(butter(2, 300, 'high', fs=SR, output='sos'), alle[-1]) ** 2      # what the small speaker makes of it
        laut30 = np.sqrt(np.convolve(h, np.ones(661) / 661).max())
        print('   %-10s %4.0f ms, loudest 30 ms: %.2f' % (name, 1000 * len(x) / SR, laut30))
    wavfile.write(os.path.join(AUS, 'spiele_klang.wav'), SR, (np.concatenate(alle) * 32767).astype(np.int16))
    with open(os.path.join(PROJ, 'src', 'klang_liste.h'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('// made by tools/sounds/games.py, do not edit\n#pragma once\n#include <stdint.h>\n')
        f.write('enum KlangArt : uint8_t { %s, KL_ZAHL };\n' % ', '.join('KL_' + n for n, _, _ in ort))
        f.write('struct KlangOrt { uint32_t ab, lang; };\nstatic const KlangOrt KLANG_LISTE[KL_ZAHL] = {\n%s };\n' % ',\n'.join('  { %d, %d }' % o[1:] for o in ort))
    return 'spiele_klang.wav: %d sounds, %.1f s' % (len(ort), sum(map(len, alle)) / SR)


if __name__ == '__main__':
    os.makedirs(AUS, exist_ok=True)
    print(klang_schreiben())
