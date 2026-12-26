"""Toene zum Autorennen der speakerrocket, aus Toenen und Rauschen erzeugt.

Kein fremdes Tonmaterial, deshalb ohne Lizenzfragen. Sechs Dateien:

  rennen_start.wav  Startampel zum Zaehlen im Bild (main.cpp, rennenUpdate):
                    Piep bei 0, 1 und 2 s, bei 3 s hoch, dazu heult der Motor auf
  rennen_bumm.wav   Unfall: weicher Rums und ein Pfeifen, das nach unten faellt
                    (eher Trickfilm als Blechschaden)
  rennen_pling.wav  alle zehn ueberholten Autos ein heller Doppelton
  rennen_polizei.wav  ein Auto liegt im Gras, die Polizei kommt: Tatue-Tata,
                    so lang wie die Verfolgung (RN_POL_MS in main.cpp). Fehlt
                    die Datei auf der Karte, bleibt es einfach still.
  rennen_hupe.wav   Weiss beim Fahren: zweimal kurz hupen
  rennen_sprung.wav  Gruen und Rot zusammen oder Rampe: Hui nach oben und wieder herunter

Aufruf:  python tools/sounds/rennen.py
Ausgabe: karte/system/rennen_*.wav (22050 Hz, 16 bit, mono), auf die Box je mit
         curl -F datei=@karte/system/rennen_start.wav "http://<box>/api/datei?pfad=/system/rennen_start.wav"
"""
import os
import numpy as np
from scipy.signal import butter, sosfilt
from scipy.io import wavfile

SR = 22050
PROJ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
AUS = os.path.join(PROJ, 'karte', 'system')
rng = np.random.default_rng(11)


def filt(x, art, f):
    return sosfilt(butter(4, f, art, fs=SR, output='sos'), x)


def zeit(dauer):
    return np.arange(int(SR * dauer)) / SR


def huelle(t, a, b, an=0.005, ab=0.04):
    """1 zwischen a und b, weich ein und aus"""
    return np.clip((t - a) / an, 0, 1) * np.clip((b - t) / ab, 0, 1)


def piep(t, a, dauer, f):
    """weicher Rechteckton: Grundton mit ein paar ungeraden Obertoenen"""
    s = t - a
    w = sum(np.sin(2 * np.pi * f * k * s) / k for k in (1, 3, 5))
    return w * huelle(t, a, a + dauer)


def speichern(name, ton, db=-1.0):
    ton = np.tanh(1.2 * ton)
    ton *= 10 ** (db / 20) / np.abs(ton).max()
    pfad = os.path.join(AUS, name)
    os.makedirs(AUS, exist_ok=True)
    wavfile.write(pfad, SR, (ton * 32767).astype(np.int16))
    print('%s: %.2f s, %d KB' % (pfad, len(ton) / SR, os.path.getsize(pfad) // 1024))


# Start: drei tiefe Piepser, ein hoher, dann der Motor
t = zeit(4.3)
start = sum(0.6 * piep(t, a, 0.2, 587) for a in (0.0, 1.0, 2.0))
start += 0.7 * piep(t, 3.0, 0.45, 1175)
s = np.clip(t - 3.0, 0, None)
f = 55 + 95 * (1 - np.exp(-s / 0.35)) - 20 * np.clip(s - 0.7, 0, None)   # hoch, dann etwas zurueck
phase = 2 * np.pi * np.cumsum(f) / SR
motor = 2 * ((phase / (2 * np.pi)) % 1.0) - 1                             # Saegezahn
motor = filt(motor, 'lowpass', 900) + 0.3 * filt(rng.standard_normal(len(t)), 'bandpass', [200, 1200])
start += 0.9 * motor * huelle(t, 3.0, 4.3, 0.08, 0.6)
speichern('rennen_start.wav', start)

# Unfall: Rums, Rauschen, fallendes Pfeifen
t = zeit(1.1)
bumm = 1.2 * np.sin(2 * np.pi * 70 * t) * np.exp(-t / 0.12)
bumm += 0.8 * filt(rng.standard_normal(len(t)), 'lowpass', 1800) * np.exp(-t / 0.09)
s = np.clip(t - 0.12, 0, None)
f = 950 * np.exp(-s / 0.45) + 180
pfeif = np.sin(2 * np.pi * np.cumsum(f) / SR) * huelle(t, 0.12, 1.05, 0.02, 0.3)
bumm += 0.45 * pfeif
speichern('rennen_bumm.wav', bumm)

# zehn geschafft: zwei helle Glockentoene
t = zeit(0.55)
pling = np.zeros_like(t)
for a, fr in ((0.0, 1319), (0.11, 1760)):
    s = np.clip(t - a, 0, None)
    pling += (t >= a) * (np.sin(2 * np.pi * fr * s) + 0.3 * np.sin(2 * np.pi * 2.76 * fr * s)) * np.exp(-s / 0.12)
pling *= huelle(t, 0.0, 0.55, 0.002, 0.1)
speichern('rennen_pling.wav', pling, db=-3.0)

# Polizei: Tatue-Tata, zwei Toene im Wechsel (eine Quarte), am Ende leiser
t = zeit(5.0)
polizei = sum(piep(t, k * 0.42, 0.40, 587 if k % 2 else 440) for k in range(12))
polizei = filt(polizei, 'lowpass', 2600) * np.clip((5.0 - t) / 1.2, 0, 1)
speichern('rennen_polizei.wav', polizei, db=-4.0)

# Hupe: zweimal kurz, zwei Toene zusammen (grosse Terz) wie am Kinderauto
t = zeit(0.55)
hupe = sum(piep(t, a, 0.17, f) for a in (0.0, 0.25) for f in (415, 523))
hupe = filt(hupe, 'lowpass', 2800)
speichern('rennen_hupe.wav', hupe, db=-3.0)

# Sprung: der Ton steigt und faellt wieder, am Ende ein kleiner Aufsetzer
t = zeit(0.95)
f = 320 + 780 * np.sin(np.pi * np.clip(t / 0.8, 0, 1)) ** 1.3
sprung = np.sin(2 * np.pi * np.cumsum(f) / SR) * huelle(t, 0.0, 0.8, 0.02, 0.15)
s = np.clip(t - 0.78, 0, None)
sprung += (t >= 0.78) * 0.9 * np.sin(2 * np.pi * 110 * s) * np.exp(-s / 0.05)
speichern('rennen_sprung.wav', sprung, db=-3.0)
