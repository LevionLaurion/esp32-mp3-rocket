"""Knistern zum Lagerfeuer der speakerrocket (src/feuer.h), alles hier errechnet.

Drei Schichten wie bei echtem Feuer: ein leises Rauschen, das auf und ab geht, viele
kurze Knackser in Gruppen und ab und zu ein dumpfer Knall vom Holz. Anfang und Ende
sind leise, die Box spielt die Datei immer wieder von vorn.

Aufruf:  python tools/sounds/feuer.py
Ausgabe: karte/system/feuer.wav (22050 Hz, 16 bit, mono), auf die Box mit
         curl -F datei=@karte/system/feuer.wav "http://<box>/api/datei?pfad=/system/feuer.wav"
"""
import os
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

SR, SEK = 22050, 90
AUS = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'karte', 'system', 'feuer.wav')
z = np.random.default_rng(23)
n = SR * SEK
t = np.arange(n) / SR


def band(x, a, b):
    return sosfilt(butter(2, [a, b], 'bandpass', fs=SR, output='sos'), x)


def welle(takt):                                             # weiches Auf und Ab, 0..1
    p = z.random(int(SEK / takt) + 3)
    return np.interp(t / takt, np.arange(len(p)), p)


lodern = band(z.standard_normal(n), 140, 900)
lodern *= (0.35 + 0.65 * welle(0.35) * welle(2.1)) * 0.05 / lodern.std()
zischen = band(z.standard_normal(n), 2500, 7000)
zischen *= welle(1.3) ** 4 * 0.02 / zischen.std()
aus = lodern + zischen


def knack(wo, laut, ms, tief, hoch):
    m = int(SR * ms * 6 / 1000)
    if wo + m >= n:
        return
    k = z.standard_normal(m) * np.exp(-np.arange(m) / (SR * ms / 1000))
    k = band(np.concatenate([k, np.zeros(60)]), tief, hoch)[:m]
    aus[wo:wo + m] += laut * k / (np.abs(k).max() + 1e-9)


s = 0.4
while s < SEK - 1:                                           # Gruppen von Knacksern
    for _ in range(z.integers(1, 9)):
        s += z.exponential(0.045)
        f = z.uniform(1200, 4200)
        knack(int(s * SR), min(0.75, 0.10 * z.pareto(2.2) + 0.06), z.uniform(0.6, 4), f * 0.6, min(f * 2.2, 10000))
    s += z.exponential(0.32)
s = 3.0
while s < SEK - 2:                                           # dumpfer Knall, dahinter ein paar Knackser
    knack(int(s * SR), z.uniform(0.4, 0.75), z.uniform(7, 14), 260, 1500)
    for _ in range(z.integers(2, 6)):
        knack(int((s + z.uniform(0.02, 0.35)) * SR), z.uniform(0.1, 0.4), z.uniform(1, 3), 1500, 6000)
    s += z.uniform(4, 12)
rand = np.clip(np.minimum(t, SEK - t) / 1.2, 0, 1)
aus = np.tanh(aus * rand * 1.1) * 0.6
os.makedirs(os.path.dirname(AUS), exist_ok=True)
wavfile.write(AUS, SR, (aus * 32767).astype(np.int16))
print(AUS, 'Spitze %.2f, Mittel %.3f' % (np.abs(aus).max(), np.sqrt((aus ** 2).mean())))
