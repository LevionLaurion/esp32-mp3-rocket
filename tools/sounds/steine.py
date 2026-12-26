"""Musik zum Steinespiel der speakerrocket (src/steine.h).

Melodie: Korobeiniki, russisches Volkslied aus dem 19. Jahrhundert (gemeinfrei).
Satz, Begleitung und Klang sind eigen und werden hier aus Noten errechnet; aus der
Bearbeitung im bekannten Videospiel ist nichts uebernommen, auch nicht deren Mittelteil.
Vier Durchgaenge: Zupfklang allein, mit Begleitung, eine Oktave tiefer mit Gegenstimme,
zweistimmig. Nahtlos wiederholbar.

Aufruf:  python tools/sounds/steine.py
Ausgabe: karte/system/steine_musik.wav (22050 Hz, 16 bit, mono), auf die Box mit
         curl -F datei=@karte/system/steine_musik.wav "http://<box>/api/datei?pfad=/system/steine_musik.wav"
Die Spielklaenge (effekt() in main.cpp) rechnen mit 22050 Hz.
"""
import os
import numpy as np
from scipy.io import wavfile

SR = 22050
BPM = 132
AUS = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'karte', 'system', 'steine_musik.wav')
HALB = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'H': 11}

# Note, Achtel; - ist Pause. Acht Takte zu acht Achteln
LIED = ('E5 2 H4 1 C5 1 D5 2 C5 1 H4 1  A4 2 A4 1 C5 1 E5 2 D5 1 C5 1  H4 3 C5 1 D5 2 E5 2  C5 2 A4 2 A4 2 - 2 '
        '- 1 D5 2 F5 1 A5 2 G5 1 F5 1  E5 3 C5 1 E5 2 D5 1 C5 1  H4 2 H4 1 C5 1 D5 2 E5 2  C5 2 A4 2 A4 2 - 2').split()
BASS = 'E A E A D C E A'.split()
AKKORD = {'E': ('G#3', 'H3', 'D4'), 'A': ('A3', 'C4', 'E4'), 'D': ('A3', 'D4', 'F4'), 'C': ('G3', 'C4', 'E4')}
LEITER = 'C D E F G A H'.split()


def nr(name):
    kreuz = '#' in name
    return HALB[name[0]] + kreuz + 12 * (int(name[-1]) + 1)


def terz(name):                                              # zweite Stimme, eine Terz tiefer in der Leiter
    i = LEITER.index(name[0]) - 2
    return LEITER[i % 7] + str(int(name[-1]) - (i < 0))


def zupfen(midi, dauer, hell):
    """gezupfte Saite: Obertoene, die hohen klingen schneller ab"""
    f = 440 * 2 ** ((midi - 69) / 12)
    t = np.arange(int(SR * (dauer + 0.25))) / SR
    ton = sum(np.sin(2 * np.pi * f * k * t) * hell ** (k - 1) * np.exp(-t * (2.2 + 1.6 * k)) for k in range(1, 9) if f * k < SR / 2.2)
    return ton * np.clip(t / 0.004, 0, 1) * np.clip((dauer + 0.25 - t) / 0.2, 0, 1)


achtel = 60 / BPM / 2
runde = 64 * achtel
spur = np.zeros(int(SR * runde * 4) + SR)


def setzen(wann, ton, laut):
    a = int(SR * wann)
    spur[a:a + len(ton)] += laut * ton


for d in range(4):
    t = d * runde
    for name, n in zip(LIED[::2], map(int, LIED[1::2])):
        if name != '-':
            tief = 12 if d == 2 else 0
            setzen(t, zupfen(nr(name) - tief, n * achtel, 0.62), 1.0)
            if d == 3:
                setzen(t, zupfen(nr(terz(name)), n * achtel, 0.5), 0.5)
        t += n * achtel
    for takt, b in enumerate(BASS):
        a = d * runde + takt * 8 * achtel
        for s in range(4):                                   # Bass auf 1 und 3, Akkord auf 2 und 4 (mm-ta)
            if d == 0 and s % 2:
                continue
            wann = a + s * 2 * achtel
            grund = nr(b + ('2' if b in 'AH' else '3'))
            setzen(wann, zupfen(grund - (5 if s == 2 and b == 'A' else 0), 1.6 * achtel, 0.7), 0.55)
            if d:
                for k in AKKORD[b]:
                    setzen(wann + achtel, zupfen(nr(k), 0.7 * achtel, 0.4), 0.2)
        if d == 2:                                           # Gegenstimme hoch, liegend
            for s, k in enumerate(AKKORD[b][::-1][:2]):
                setzen(a + s * 4 * achtel, zupfen(nr(k) + 12, 3.6 * achtel, 0.3), 0.4)

lang = int(SR * runde * 4)
spur[:len(spur) - lang] += spur[lang:]                       # Ausklang in den Anfang, damit die Schleife passt
ton = spur[:lang]
ton = np.tanh(1.1 * ton / np.abs(ton).max())
ton *= 0.62 / np.abs(ton).max()                              # leiser als die Klaenge darueber
os.makedirs(os.path.dirname(AUS), exist_ok=True)
wavfile.write(AUS, SR, (ton * 32767).astype(np.int16))
print('%s: %.1f s, %d KB' % (AUS, lang / SR, os.path.getsize(AUS) // 1024))
