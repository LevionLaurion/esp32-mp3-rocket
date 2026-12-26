"""Toene zum Abrissspiel der speakerrocket (src/burg.h), aus Toenen und Rauschen erzeugt.

Kein fremdes Tonmaterial, deshalb ohne Lizenzfragen. Fuenf Dateien:

  burg_schuss.wav    das Katapult schnellt hoch: Holz knarzt, die Kugel zischt weg
  burg_treffer.wav   Stein trifft Stein
  burg_knall.wav     Bombe, weicher tiefer Rums
  burg_einsturz.wav  viele Steine fallen
  burg_fertig.wav    Bauwerk geschafft: kleine Fanfare

Aufruf:  python tools/sounds/burg.py
Ausgabe: karte/system/burg_*.wav (22050 Hz, 16 bit, mono), auf die Box je mit
         curl -F datei=@karte/system/burg_knall.wav "http://<box>/api/datei?pfad=/system/burg_knall.wav"
"""
import os
import numpy as np
from scipy.signal import butter, sosfilt
from scipy.io import wavfile

SR = 22050
AUS = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'karte', 'system')
rng = np.random.default_rng(5)


def filt(x, art, f):
    return sosfilt(butter(2, f, art, fs=SR, output='sos'), x)


def zeit(dauer):
    return np.arange(int(SR * dauer)) / SR


def rausch(t):
    return rng.standard_normal(len(t))


def schlag(t, a, f, ab):
    """dumpfer Schlag bei a, Tonhoehe faellt"""
    s = np.clip(t - a, 0, None)
    return (t >= a) * np.sin(2 * np.pi * f * (s + 0.03 * (1 - np.exp(-s / 0.03)))) * np.exp(-s / ab)


def speichern(name, ton, db=-1.0):
    ton = np.tanh(1.2 * ton / np.abs(ton).max())
    ton *= np.clip(np.arange(len(ton))[::-1] / (0.02 * SR), 0, 1)      # weich zu Ende
    ton *= 10 ** (db / 20) / np.abs(ton).max()
    os.makedirs(AUS, exist_ok=True)
    pfad = os.path.join(AUS, name)
    wavfile.write(pfad, SR, (ton * 32767).astype(np.int16))
    print('%s: %.2f s, %d KB' % (pfad, len(ton) / SR, os.path.getsize(pfad) // 1024))


# Schuss: Anschlag des Arms, dann Zischen, das leiser und tiefer wird
t = zeit(0.6)
wusch = filt(rausch(t), 'bandpass', [500, 2500]) * np.clip(t / 0.08, 0, 1) * np.exp(-t / 0.16)
speichern('burg_schuss.wav', 1.2 * schlag(t, 0.03, 130, 0.07) + 0.4 * schlag(t, 0.03, 410, 0.03) + 1.1 * wusch, -2)

# Treffer: Klack und ein paar Broesel
t = zeit(0.45)
ton = schlag(t, 0, 150, 0.06) + 0.7 * filt(rausch(t), 'bandpass', [700, 3000]) * np.exp(-t / 0.03)
for a in (0.12, 0.19, 0.24, 0.31):
    ton += 0.25 * schlag(t, a, rng.uniform(500, 1100), 0.012)
speichern('burg_treffer.wav', ton, -2)

# Knall: tiefer Rums, Rauschen wird dumpfer
t = zeit(1.0)
ton = 1.4 * schlag(t, 0, 62, 0.22) + filt(rausch(t), 'lowpass', 1200) * np.exp(-t / 0.12) + 1.5 * filt(rausch(t), 'lowpass', 260) * np.exp(-t / 0.3)
speichern('burg_knall.wav', ton)

# Einsturz: viele Schlaege durcheinander, dazu Grollen
t = zeit(1.3)
ton = 1.6 * filt(rausch(t), 'lowpass', 220) * np.clip(t / 0.05, 0, 1) * np.exp(-t / 0.5)
for a in np.sort(rng.uniform(0, 0.95, 26)):
    ton += rng.uniform(0.15, 0.5) * schlag(t, a, rng.uniform(90, 420), rng.uniform(0.02, 0.06))
speichern('burg_einsturz.wav', ton)

# Fertig: vier Toene hinauf, der letzte lang, mit Terz und Quinte
t = zeit(1.7)
ton = 0 * t
for a, d, fs in ((0, 0.16, [523]), (0.18, 0.16, [659]), (0.36, 0.16, [784]), (0.54, 1.1, [1047, 784, 659])):
    s = np.clip(t - a, 0, None)
    h = np.clip((t - a) / 0.01, 0, 1) * np.clip((a + d - t) / 0.06, 0, 1) * np.exp(-s / 0.7)
    for f in fs:
        ton += h / len(fs) ** 0.5 * sum(np.sin(2 * np.pi * f * k * s) / k ** 1.5 for k in (1, 2, 3, 4))
speichern('burg_fertig.wav', ton, -3)
