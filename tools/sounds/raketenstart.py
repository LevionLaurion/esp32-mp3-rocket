"""Rocket launch, in sync with the picture (countdown 0 to 4 s, lift-off at 5 s): karte/system/rakete.wav

    python tools/sounds/raketenstart.py
    curl -F datei=@karte/system/rakete.wav "http://speakerrocket.local/api/datei?pfad=/system/rakete.wav"
"""
import os
import numpy as np
from scipy.signal import butter, sosfilt
from scipy.io import wavfile

SR = 22050
DAUER = 11.5
PROJ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
AUS = os.path.join(PROJ, 'karte', 'system', 'rakete.wav')
rng = np.random.default_rng(7)
t = np.arange(int(SR * DAUER)) / SR
ton = np.zeros_like(t)


def huelle(a, b, an=0.01, ab=0.05):
    """1 between a and b, soft edges"""
    e = np.clip((t - a) / an, 0, 1) * np.clip((b - t) / ab, 0, 1)
    return e


def filt(x, art, f):
    return sosfilt(butter(4, f, art, fs=SR, output='sos'), x)


# countdown beeps
for k in range(5):
    f0, lang = (880.0, 0.13) if k < 4 else (1320.0, 0.40)
    e = huelle(k, k + lang, 0.005, 0.06)
    ton += 0.35 * e * (np.sin(2 * np.pi * f0 * t) + 0.25 * np.sin(2 * np.pi * 2 * f0 * t))

# base noise
weiss = rng.standard_normal(len(t))
braun = np.cumsum(weiss)
braun = filt(braun - filt(braun, 'lowpass', 5), 'lowpass', 160)
braun /= np.abs(braun).max()

# ignition
knister = np.zeros_like(t)
for z in rng.uniform(4.3, 5.4, 160) ** 1.0:
    i = int(z * SR)
    n = int(0.012 * SR)
    if i + n < len(t):
        knister[i:i + n] += rng.uniform(0.3, 1.0) * rng.standard_normal(n) * np.exp(-np.arange(n) / (0.003 * SR))
knister = filt(knister, 'highpass', 900)
ton += 0.5 * knister * huelle(4.3, 6.0, 0.05, 0.5)

# rumble
g = np.clip((t - 4.5) / 0.7, 0, 1) ** 2
g *= np.where(t < 7.0, 1.0, np.exp(-(t - 7.0) / 1.8))
flatter = 1.0 + 0.25 * filt(rng.standard_normal(len(t)), 'lowpass', 14) * 6
ton += 1.6 * braun * g * flatter

# jet noise, duller with distance
hell = filt(weiss, 'bandpass', [500, 4000])
dumpf = filt(weiss, 'bandpass', [150, 900])
mischung = np.clip((t - 6.5) / 4.0, 0, 1)
r = np.clip((t - 4.9) / 0.4, 0, 1) * np.where(t < 7.0, 1.0, np.exp(-(t - 7.0) / 1.5))
ton += 0.45 * r * ((1 - mischung) * hell + mischung * dumpf) * flatter

# lift-off thud
s = np.clip(t - 5.0, 0, None)
ton += 1.2 * (t >= 5.0) * np.sin(2 * np.pi * 48 * s) * np.exp(-s / 0.35)
ton += 0.6 * (t >= 5.0) * filt(weiss, 'lowpass', 400) * np.exp(-s / 0.12)

# soft limit, fade out, -1 dBFS
ton = np.tanh(1.4 * ton)
ton *= np.clip((DAUER - t) / 0.4, 0, 1)
ton *= 10 ** (-1 / 20) / np.abs(ton).max()
os.makedirs(os.path.dirname(AUS), exist_ok=True)
wavfile.write(AUS, SR, (ton * 32767).astype(np.int16))
print('%s: %.1f s, %d KB' % (AUS, DAUER, os.path.getsize(AUS) // 1024))
