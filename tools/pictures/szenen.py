"""Albumbilder mit eingebauter Bewegung fuer die Box.

Je Album entstehen in karte/A000x/:
    cover.bmp      240 x 200, 24 Bit - das Albumbild (= Bild 0 des Films)
    film.bin       die Bewegung: je Bild nur die Rechtecke, die sich gegen
                   das Albumbild aendern (Format in src/film.h)
    vorschau.gif   zum Anschauen am PC oder Handy

    python tools/pictures/szenen.py               alle Szenen und Beispiele
    python tools/pictures/szenen.py A0003         nur eine
    python tools/pictures/szenen.py gif A0002 x.gif [ms]
                                                ein fertiges GIF als Film nehmen

Jede Szene ist eine Funktion (z, t) fuer Bild t von N. Gezeichnet wird
4fach gross und dann verkleinert, das gibt weiche Kanten. Verglichen wird in
RGB565 mit festem Raster (geordnetes Dithering), so wie die Box die Farben
hat: was still steht, ist in jedem Bild Punkt fuer Punkt gleich.

Das Bild liegt unter dem Glas: oben schneidet die Glasrundung (Radius 43)
die Ecken ab, oben links sitzt die Folgennummer (44/40), links und rechts in
der Mitte die Spulpfeile (28/100 und 212/100, Radius 20). Dort sollte nichts
Wichtiges passieren.
"""
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

W, H = 240, 200
F = 4                                   # Ueberabtastung
COVER_R = 12                            # untere Bildecken, wie COVER_R in main.cpp
RASTER = 8                              # Flicken auf einem 8er-Raster
OL = (43, 45, 66)                       # Umrisslinien
HIER = os.path.dirname(os.path.abspath(__file__))
KARTE = os.path.join(os.path.dirname(os.path.dirname(HIER)), 'karte')


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def drehe(pts, w, cx, cy):
    c, s = math.cos(math.radians(w)), math.sin(math.radians(w))
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in pts]


class Z:
    """Zeichenflaeche in Bildpunkten der Box, intern F-fach."""

    def __init__(self):
        self.im = Image.new('RGB', (W * F, H * F))
        self.d = ImageDraw.Draw(self.im)

    def _p(self, pts):
        return [(x * F, y * F) for x, y in pts]

    def verlauf(self, y0, y1, c0, c1):
        for yy in range(int(y0 * F), int(y1 * F)):
            self.d.line([(0, yy), (W * F, yy)], fill=mix(c0, c1, (yy - y0 * F) / max(1, (y1 - y0) * F)))

    def rect(self, x0, y0, x1, y1, fill, ol=OL, w=2.0, r=0):
        self.d.rounded_rectangle([x0 * F, y0 * F, x1 * F, y1 * F], radius=r * F, fill=fill,
                                 outline=ol, width=int(w * F) if ol else 0)

    def kreis(self, cx, cy, r, fill, ol=OL, w=2.0):
        self.ellipse(cx, cy, r, r, fill, ol, w)

    def ellipse(self, cx, cy, rx, ry, fill, ol=OL, w=2.0):
        self.d.ellipse([(cx - rx) * F, (cy - ry) * F, (cx + rx) * F, (cy + ry) * F], fill=fill,
                       outline=ol, width=int(w * F) if ol else 0)

    def torte(self, cx, cy, r, a0, a1, fill):
        self.d.pieslice([(cx - r) * F, (cy - r) * F, (cx + r) * F, (cy + r) * F], a0, a1, fill=fill)

    def poly(self, pts, fill, ol=OL, w=2.0):
        p = self._p(pts)
        if fill is not None:
            self.d.polygon(p, fill=fill)
        if ol:
            self.d.line(p + [p[0], p[1]], fill=ol, width=int(w * F), joint='curve')

    def linie(self, pts, farbe, w=2.0):
        self.d.line(self._p(pts), fill=farbe, width=max(1, int(w * F)), joint='curve')
        for x, y in (pts[0], pts[-1]):        # runde Enden
            self.d.ellipse([(x - w / 2) * F, (y - w / 2) * F, (x + w / 2) * F, (y + w / 2) * F], fill=farbe)

    def bogen(self, cx, cy, r, a0, a1, farbe, w=2.0):
        self.d.arc([(cx - r) * F, (cy - r) * F, (cx + r) * F, (cy + r) * F], a0, a1, fill=farbe,
                   width=max(1, int(w * F)))

    # halbdurchsichtige Schicht: zeichne(d, s) mit s = Massstab, weich = Unschaerfe in Punkten
    def schicht(self, zeichne, weich=0.0):
        lage = Image.new('RGBA', self.im.size, (0, 0, 0, 0))
        zeichne(ImageDraw.Draw(lage), F)
        # vormultipliziert weichzeichnen, sonst blutet das durchsichtige Schwarz als dunkler Rand hinein
        a = np.asarray(lage).astype(np.float32) / 255
        farbe = Image.fromarray(np.round(a[..., :3] * a[..., 3:4] * 255).astype(np.uint8))
        deck = lage.getchannel('A')
        if weich:
            farbe = farbe.filter(ImageFilter.GaussianBlur(weich * F))
            deck = deck.filter(ImageFilter.GaussianBlur(weich * F))
        k = np.asarray(deck, np.float32)[..., None] / 255
        unten = np.asarray(self.im, np.float32)
        self.im = Image.fromarray(np.clip(unten * (1 - k) + np.asarray(farbe, np.float32), 0, 255).astype(np.uint8))
        self.d = ImageDraw.Draw(self.im)

    def fertig(self):
        return self.im.resize((W, H), Image.LANCZOS)


# ------------------------------------------------------------------ Bausteine

def wolke(z, x, y, s=1.0, farbe=(255, 255, 255)):
    for dx, dy, r in [(-16, 4, 9), (-6, -3, 12), (8, -5, 11), (18, 3, 8), (2, 6, 10)]:
        z.kreis(x + dx * s, y + dy * s, r * s, farbe, None)


def blume(z, x, y, farbe, s=1.0):
    z.linie([(x, y), (x, y + 9 * s)], (70, 150, 70), 1.6)
    for k in range(5):
        a = math.radians(k * 72 - 90)
        z.kreis(x + math.cos(a) * 3.2 * s, y + math.sin(a) * 3.2 * s, 2.6 * s, farbe, None)
    z.kreis(x, y, 1.9 * s, (255, 210, 60), None)


def haus(z, x, y, b, h, wand, dach):
    z.rect(x, y, x + b, y + h, wand, OL, 1.6)
    z.poly([(x - 3, y), (x + b / 2, y - h * 0.55), (x + b + 3, y)], dach, OL, 1.6)
    z.rect(x + b * 0.2, y + h * 0.25, x + b * 0.45, y + h * 0.55, (255, 236, 150), OL, 1.2)
    z.rect(x + b * 0.58, y + h * 0.45, x + b * 0.82, y + h, (150, 100, 70), OL, 1.2)


# ============================================================== Feuerwehrauto
# Das Auto faehrt nach rechts durchs Staedtchen.
ROT = (230, 57, 70)


def rad(z, cx, cy, w):
    z.kreis(cx, cy, 19, (38, 38, 48))
    for k in range(10):                    # Profil, dreht mit
        a = math.radians(w + k * 36)
        z.linie([(cx + math.cos(a) * 15.5, cy + math.sin(a) * 15.5),
                 (cx + math.cos(a) * 18, cy + math.sin(a) * 18)], (75, 75, 90), 1.6)
    z.kreis(cx, cy, 11, (196, 204, 212), (95, 100, 110), 1.6)
    for k in range(5):
        a = math.radians(w + k * 72)
        z.kreis(cx + math.cos(a) * 7, cy + math.sin(a) * 7, 1.8, (90, 96, 106), None)
    z.kreis(cx, cy, 3.5, (130, 136, 146), None)


def feuerwehr(z, t, N):
    z.verlauf(0, 150, (120, 196, 255), (208, 238, 255))
    wolke(z, 100, 30, 1.0)
    wolke(z, 160, 20, 0.7)
    # Huegel und Staedtchen
    z.ellipse(40, 168, 110, 52, (150, 210, 120), None)
    z.ellipse(205, 170, 100, 50, (132, 198, 108), None)
    haus(z, 14, 112, 26, 26, (255, 225, 190), (205, 85, 70))
    haus(z, 200, 108, 30, 30, (210, 230, 255), (70, 110, 180))
    z.rect(229, 104, 233, 138, (120, 85, 60), None)
    # Strasse
    z.rect(-2, 150, W + 2, H + 2, (124, 134, 146), None)
    z.rect(-2, 150, W + 2, 155, (172, 180, 190), None)
    schub = (t * 4) % 32                   # Streifen ziehen nach links
    for x0 in range(-32, W + 33, 32):
        xs = x0 - schub
        z.rect(xs, 181, xs + 18, 185, (242, 242, 242), None, 0, 2)
    # Abgaswolken hinten
    def wolken(d, s):
        for i in range(2):
            u = ((t + i * N / 2) % N) / N
            x, y, r = 30 - u * 30, 143 - u * 16, 3 + u * 8
            a = int(170 * (1 - u))
            d.ellipse([(x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s], fill=(235, 238, 242, a))
    z.schicht(wolken, 0.6)
    z.rect(26, 142, 37, 147, (90, 96, 106), OL, 1.4)
    # Leiter
    z.rect(40, 72, 150, 80, (175, 183, 192), OL, 1.8, 2)
    for x in range(48, 148, 9):
        z.linie([(x, 74), (x, 78)], (110, 118, 128), 1.6)
    z.rect(134, 80, 142, 87, (110, 118, 128), OL, 1.4)
    # Aufbau
    z.rect(34, 86, 146, 152, ROT, OL, 2.2, 4)
    for x0 in (44, 90):
        z.rect(x0, 94, x0 + 40, 124, (212, 46, 58), (150, 28, 40), 1.4, 3)
        for y in range(99, 122, 5):
            z.linie([(x0 + 4, y), (x0 + 36, y)], (190, 38, 50), 1.2)
    z.rect(35, 130, 145, 136, (255, 255, 255), None)
    # Fuehrerhaus
    kab = [(142, 70), (184, 70), (202, 102), (206, 152), (142, 152)]
    z.poly(kab, ROT, OL, 2.2)
    z.rect(143, 130, 205, 136, (255, 255, 255), None)
    fenster = [(150, 78), (180, 78), (194, 103), (150, 103)]
    z.poly(fenster, (170, 222, 255), OL, 1.8)
    # Feuerwehrmann im Fenster
    z.kreis(166, 98, 7, (255, 206, 170), None)
    z.torte(166, 95, 9, 180, 360, (250, 200, 40))
    z.rect(156, 94, 176, 96, (225, 175, 30), None)
    z.kreis(168.5, 97, 1.2, OL, None)
    z.linie([(176, 81), (184, 95)], (240, 250, 255), 2)
    z.linie([(160, 112), (160, 128)], (160, 30, 45), 1.4)
    z.rect(164, 116, 172, 119, (60, 60, 70), None, 0, 1)
    z.rect(199, 122, 206, 131, (255, 232, 120), OL, 1.4, 2)
    z.rect(136, 146, 210, 154, (160, 168, 178), OL, 1.8, 2)
    # Radkaesten und Raeder
    z.torte(78, 152, 24, 180, 360, (40, 40, 52))
    z.torte(172, 152, 24, 180, 360, (40, 40, 52))
    w = t * (360 / N) * 4 / 5 * 1.0        # 12 Grad je Bild bei N=24, Kreis schliesst
    rad(z, 78, 152, w)
    rad(z, 172, 152, w)
    # Blaulicht: Sockel, Kuppel, Schein und kreisende Strahlen, blitzt
    z.rect(158, 63, 184, 70, (60, 62, 74), OL, 1.6, 2)
    vorn = 0.5 + 0.5 * math.cos(2 * math.pi * t / 6)       # 4 Blitze je Durchlauf
    cx, cy = 171, 56

    def schein(d, s):
        r = 10 + 7 * vorn
        d.ellipse([(cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s],
                  fill=(140, 210, 255, int(60 + 150 * vorn)))
    z.schicht(schein, 2.5)

    def strahlen(d, s):
        for k in range(8):                 # 8 Strahlen, 15 Grad je Bild: nach 24 Bildern wieder gleich
            a = math.radians(t * 15 + k * 45)
            r0, r1 = 12, 17 + 6 * vorn
            d.line([((cx + math.cos(a) * r0) * s, (cy + math.sin(a) * r0) * s),
                    ((cx + math.cos(a) * r1) * s, (cy + math.sin(a) * r1) * s)],
                   fill=(90, 180, 255, int(110 + 145 * vorn)), width=int(2.6 * s))
    z.schicht(strahlen, 0.4)
    z.torte(cx, cy + 7, 8, 180, 360, mix((40, 110, 220), (200, 238, 255), vorn))
    z.bogen(cx, cy + 7, 8, 180, 360, OL, 1.6)
    z.kreis(cx - 2.5, cy + 2, 1.8, (235, 248, 255), None)


# ====================================================================== Schaf
# Mutterschaf kaut und blinzelt, das Lamm huepft.
def wolle(z, kreise, farbe=(250, 250, 250), w=2.2):
    for x, y, r in kreise:
        z.kreis(x, y, r + w / 2, OL, None)
    for x, y, r in kreise:
        z.kreis(x, y, r - w / 2, farbe, None)


def schaf(z, t, N):
    z.verlauf(0, 150, (168, 218, 255), (222, 244, 255))
    # Sonne mit drehenden Strahlen
    sx, sy = 188, 50
    w0 = t * 45 / N
    for k in range(8):
        a = math.radians(w0 + k * 45)
        z.linie([(sx + math.cos(a) * 20, sy + math.sin(a) * 20),
                 (sx + math.cos(a) * 27, sy + math.sin(a) * 27)], (255, 196, 40), 3.2)
    z.kreis(sx, sy, 15, (255, 214, 70), (235, 165, 30), 1.8)
    z.kreis(sx - 5, sy - 2, 1.6, OL, None)
    z.kreis(sx + 5, sy - 2, 1.6, OL, None)
    z.bogen(sx, sy + 1, 6, 20, 160, OL, 1.4)
    wolke(z, 96, 26, 0.8)
    # Wiese
    z.ellipse(60, 178, 130, 50, (156, 218, 124), None)
    z.ellipse(205, 172, 110, 46, (140, 206, 110), None)
    z.rect(-2, 160, W + 2, H + 2, (116, 192, 92), None)
    for x, y, f in [(22, 176, (255, 120, 150)), (60, 188, (255, 255, 255)), (126, 186, (180, 140, 255)),
                    (232, 176, (255, 160, 60)), (100, 172, (255, 255, 255))]:
        blume(z, x, y, f, 0.9)
    # Mutterschaf
    for x, y0 in [(60, 134), (82, 137), (118, 137), (140, 134)]:
        z.rect(x, y0, x + 9, 168, (62, 64, 78), OL, 1.6, 3)
    wolle(z, [(66, 108, 22), (84, 90, 24), (110, 84, 26), (136, 92, 22), (148, 112, 20), (134, 130, 22),
              (104, 134, 24), (76, 128, 22), (104, 110, 32)])
    kopf = (75, 78, 92)
    z.ellipse(150, 88, 10, 5.5, kopf, OL, 1.6)                       # Ohr
    z.ellipse(165, 100, 20, 17, kopf, OL, 2.0)
    wolle(z, [(156, 82, 7), (166, 79, 7), (175, 83, 6)])
    kau = 1.6 * math.sin(2 * math.pi * t / 8)
    z.ellipse(177, 112 + kau * 0.5, 7, 3.5 + kau * 0.4, (95, 98, 114), None)   # Unterkiefer kaut
    z.kreis(183, 103, 2.4, (240, 150, 170), None)                     # Nase
    z.kreis(160, 108, 3.4, (205, 110, 130), None)                     # Backe
    blinzeln = t in (30, 31, 32)
    if blinzeln:
        z.linie([(166, 94), (175, 94)], (230, 230, 235), 1.8)
    else:
        z.kreis(170.5, 94, 5, (250, 250, 250), None)
        z.kreis(172, 94.5, 2.6, OL, None)
        z.kreis(173, 93.3, 0.9, (255, 255, 255), None)
    # Lamm (huepft einmal je Durchlauf)
    hop = 9 * math.sin(math.pi * (t - 10) / 12) if 10 <= t < 22 else 0.0
    sch = 1 - hop / 18
    z.ellipse(196, 175, 20 * sch, 3.5 * sch, (90, 160, 70), None)       # Schatten
    ly = 148 - hop
    beine = 4 if hop > 2 else 0            # in der Luft angezogen
    for x in (184, 192, 200, 208):
        z.rect(x, ly + 8, x + 5, ly + 24 - beine, (70, 72, 86), OL, 1.4, 2)
    wolle(z, [(188, ly + 2, 10), (198, ly - 2, 11), (208, ly + 2, 10), (198, ly + 8, 10)], (252, 250, 246), 1.8)
    z.ellipse(185, ly - 6, 4.5, 3, (240, 220, 215), OL, 1.4)            # Ohr
    z.kreis(178, ly - 2, 9, (244, 236, 230), OL, 1.8)
    z.kreis(175, ly - 3, 2.2, OL, None)
    z.kreis(174.3, ly - 3.8, 0.7, (255, 255, 255), None)
    z.kreis(171, ly + 2, 1.6, (240, 150, 170), None)
    # Schmetterling fliegt eine Acht
    bx = 112 + 42 * math.sin(2 * math.pi * t / N)
    by = 44 + 12 * math.sin(4 * math.pi * t / N)
    auf = 1.0 if (t // 2) % 2 == 0 else 0.35
    for sgn in (-1, 1):
        z.ellipse(bx + sgn * 5 * auf, by - 2, 5 * auf + 0.8, 4.5, (255, 130, 170), OL, 1.0)
        z.ellipse(bx + sgn * 4 * auf, by + 3.5, 3.5 * auf + 0.6, 3, (255, 190, 90), OL, 1.0)
    z.linie([(bx, by - 5), (bx, by + 5)], OL, 1.6)


# ==================================================================== Auf See
# Rettungsboot schaukelt, Leuchtturm, Moewe, Ring.
def welle(z, yb, amp, lam, schub, farbe, kamm=None):
    pts = []
    for i in range(0, W * F + F, F):
        x = i / F
        pts.append((x, yb + amp * math.sin(2 * math.pi * (x + schub) / lam)))
    z.poly(pts + [(W + 2, H + 2), (-2, H + 2)], farbe, None)
    if kamm:
        z.linie(pts, kamm, 2.0)


def see(z, t, N):
    z.verlauf(0, 112, (128, 198, 255), (214, 240, 255))
    z.kreis(182, 46, 22, (255, 240, 190), None)
    z.kreis(182, 46, 14, (255, 220, 90), (240, 180, 50), 1.6)
    wolke(z, 120, 30, 0.8)
    # Leuchtturm auf dem Felsen, Licht schwenkt
    z.ellipse(64, 114, 26, 8, (120, 110, 105), OL, 1.6)
    z.poly([(56, 112), (60, 76), (70, 76), (74, 112)], (255, 255, 255), OL, 1.8)
    for y0, y1 in ((84, 92), (100, 108)):
        z.poly([(59.0 - (y0 - 76) * 0.105, y0), (71.0 + (y0 - 76) * 0.105, y0),
                (71.0 + (y1 - 76) * 0.105, y1), (59.0 - (y1 - 76) * 0.105, y1)], (230, 60, 60), None)
    z.poly([(56, 112), (60, 76), (70, 76), (74, 112)], None, OL, 1.8)
    z.rect(58, 68, 72, 76, (255, 236, 150), OL, 1.6, 1)
    z.poly([(56, 68), (65, 60), (74, 68)], (230, 60, 60), OL, 1.6)
    th = 2 * math.pi * (t % (N / 2)) / (N / 2)
    lang = 54 * math.cos(th)
    vorn = max(0.0, math.sin(th))

    def strahl(d, s):
        cx, cy = 65, 72
        if abs(lang) > 4:
            d.polygon([(cx * s, (cy - 2) * s), ((cx + lang) * s, (cy - 10) * s),
                       ((cx + lang) * s, (cy + 10) * s), (cx * s, (cy + 2) * s)], fill=(255, 244, 170, 130))
        r = 7 + 8 * vorn
        d.ellipse([(cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s], fill=(255, 240, 160, int(70 + 150 * vorn)))
    z.schicht(strahl, 1.6)
    # Meer, hinten
    z.rect(-2, 112, W + 2, H + 2, (92, 170, 232), None)
    welle(z, 120, 2, 40, t * 40 / N, (104, 182, 240), (170, 220, 250))
    # Moewe kreist
    a = 2 * math.pi * t / N
    gx, gy = 120 + 44 * math.cos(a), 52 + 9 * math.sin(a)
    sgn = -1 if math.sin(a) > 0 else 1
    fl = 5 * math.sin(2 * math.pi * t / 8)
    z.linie([(gx - 9 * sgn, gy - fl), (gx - 3 * sgn, gy + 1), (gx, gy - 1),
             (gx + 3 * sgn, gy + 1), (gx + 9 * sgn, gy - fl)], OL, 2.0)
    # Rettungsboot, schaukelt
    ph = 2 * math.pi * t / N
    dy, kipp = 2.2 * math.sin(ph), 3.0 * math.sin(ph + math.pi / 2)
    cx, cy = 140, 132

    def b(pts):
        return drehe([(x, y + dy) for x, y in pts], kipp, cx, cy)
    z.linie(b([(150, 106), (150, 84)]), OL, 1.8)                          # Mast
    flagge = [(150, 84), (164 + 2 * math.sin(4 * ph), 87 + math.sin(4 * ph)), (150, 92)]
    z.poly(b(flagge), (255, 120, 40), OL, 1.2)
    z.poly(b([(118, 104), (160, 104), (164, 128), (114, 128)]), (255, 255, 255), OL, 1.8)
    for x0 in (123, 137):
        z.poly(b([(x0, 109), (x0 + 10, 109), (x0 + 10, 118), (x0, 118)]), (150, 210, 250), OL, 1.2)
    blau = (t % 8) < 4
    z.poly(b([(152, 99), (158, 99), (158, 104), (152, 104)]), (90, 170, 255) if blau else (40, 80, 160), OL, 1.0)
    z.poly(b([(90, 126), (192, 126), (180, 152), (102, 152)]), (240, 88, 50), OL, 2.2)
    z.poly(b([(93, 132), (189, 132), (187, 137), (95, 137)]), (255, 255, 255), None)
    # Meer, Mitte (verdeckt den Rumpf unten)
    welle(z, 147, 3.5, 60, t * 60 / N, (64, 146, 218), (150, 205, 245))
    # Rettungsring treibt
    ry = 168 + 2.2 * math.sin(ph + 1.3)
    rw = t * 90 / N
    z.kreis(56, ry, 14, (255, 255, 255), OL, 1.8)
    for k in range(4):
        z.torte(56, ry, 13, rw + k * 90, rw + k * 90 + 45, (250, 110, 40))
    z.kreis(56, ry, 7, (64, 146, 218), OL, 1.6)
    z.kreis(56, ry, 14, None, OL, 1.8)
    # Meer, vorn
    welle(z, 182, 5, 80, t * 80 / N, (40, 120, 200), (235, 248, 255))


# Beispiele, zugleich Stilvorlage fuer maler.py: Funktion, Bilder, ms je Bild
BEISPIELE = {
    'feuerwehr': (feuerwehr, 24, 50),
    'schaf': (schaf, 48, 70),
    'see': (see, 32, 80),
}
# Eigene Szenen je Album, z.B. 'A0001': (feuerwehr, 24, 50)
SZENEN = {}

# ------------------------------------------------------------------ Ausgabe
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0 - 0.5


def ecken_maske():
    m = np.zeros((H, W), bool)
    r, u, v = COVER_R, W - 1, H - 1
    for y in range(v - r, H):
        for x in range(W):
            ex = r - x if x < r else (x - (u - r) if x > u - r else 0)
            ey = y - (v - r)
            if ex and ey and ex * ex + ey * ey > r * r:
                m[y, x] = True
    return m


ECKEN = ecken_maske()


def zu565(im):
    """RGB -> RGB565 mit festem Dithering, dazu das Bild, wie die Box es zeigt."""
    a = np.asarray(im, dtype=np.float32)
    tr = np.tile(BAYER, (H // 4 + 1, W // 4 + 1))[:H, :W]
    r = np.clip(np.round(a[..., 0] / 255 * 31 + tr), 0, 31).astype(np.uint16)
    g = np.clip(np.round(a[..., 1] / 255 * 63 + tr), 0, 63).astype(np.uint16)
    b = np.clip(np.round(a[..., 2] / 255 * 31 + tr), 0, 31).astype(np.uint16)
    r[ECKEN] = g[ECKEN] = b[ECKEN] = 0
    w = (r << 11) | (g << 5) | b
    rgb = np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], -1).astype(np.uint8)
    return w, rgb


def flicken(grund, bild):
    """Rechtecke (x, y, b, h), in denen sich bild von grund unterscheidet."""
    diff = grund != bild
    if not diff.any():
        return []
    th, tw = (H + RASTER - 1) // RASTER, (W + RASTER - 1) // RASTER
    pad = np.zeros((th * RASTER, tw * RASTER), bool)
    pad[:H, :W] = diff
    kach = pad.reshape(th, RASTER, tw, RASTER).any(axis=(1, 3))
    laeufe = []                             # je Kachelzeile: Laeufe (a, b)
    for ty in range(th):
        zeile, x = [], 0
        while x < tw:
            if kach[ty, x]:
                a = x
                while x < tw and kach[ty, x]:
                    x += 1
                zeile.append((a, x - 1))
            x += 1
        laeufe.append(zeile)
    rechtecke, offen = [], {}
    for ty in range(th + 1):
        jetzt = set(laeufe[ty]) if ty < th else set()
        for lauf in list(offen):
            if lauf not in jetzt:
                rechtecke.append((lauf, offen.pop(lauf), ty - 1))
        for lauf in jetzt:
            offen.setdefault(lauf, ty)
    aus = []
    for (a, b), y0, y1 in rechtecke:
        x0, x1 = a * RASTER, min(W, (b + 1) * RASTER)
        ya, yb = y0 * RASTER, min(H, (y1 + 1) * RASTER)
        teil = diff[ya:yb, x0:x1]                # auf die echten Punkte schrumpfen
        ys, xs = np.nonzero(teil)
        aus.append((x0 + xs.min(), ya + ys.min(), xs.max() - xs.min() + 1, ys.max() - ys.min() + 1))
    return aus


def schreibe_bmp(pfad, rgb):
    h, w, _ = rgb.shape
    zl = (w * 3 + 3) & ~3
    daten = bytearray()
    for y in range(h - 1, -1, -1):
        z = rgb[y][:, ::-1].tobytes()           # BGR
        daten += z + b'\0' * (zl - w * 3)
    kopf = b'BM' + struct.pack('<IHHI', 54 + len(daten), 0, 0, 54)
    kopf += struct.pack('<IiiHHIIiiII', 40, w, h, 1, 24, 0, len(daten), 2835, 2835, 0, 0)
    with open(pfad, 'wb') as f:
        f.write(kopf + daten)


def schreibe_film(ordner, bilder, dauer):
    """bilder: Liste von PIL-Bildern 240x200, Bild 0 ist das Albumbild."""
    os.makedirs(ordner, exist_ok=True)
    grund, grund_rgb = zu565(bilder[0])
    schreibe_bmp(os.path.join(ordner, 'cover.bmp'), grund_rgb)
    aus = bytearray(b'SRF1' + struct.pack('<HHHH', W, H, len(bilder), 0))
    vorschau, punkte = [], 0
    for k, im in enumerate(bilder):
        w, rgb = zu565(im)
        fl = flicken(grund, w)
        d = dauer[k] if isinstance(dauer, list) else dauer
        aus += struct.pack('<HH', d, len(fl))
        for x, y, b, h in fl:
            aus += struct.pack('<HHHH', x, y, b, h)
            aus += w[y:y + h, x:x + b].astype('<u2').tobytes()
            punkte += b * h
        vorschau.append(Image.fromarray(rgb))
    with open(os.path.join(ordner, 'film.bin'), 'wb') as f:
        f.write(aus)
    # Vorschau mit Glasrundung oben, doppelt gross
    maske = Image.new('L', (W, H), 0)
    ImageDraw.Draw(maske).rounded_rectangle([0, 0, W - 1, H + 60], radius=43, fill=255)
    gross = []
    for im in vorschau:
        g = Image.new('RGB', (W, H), (20, 20, 24))
        g.paste(im, (0, 0), maske)
        gross.append(g.resize((W * 2, H * 2), Image.NEAREST))
    ds = dauer if isinstance(dauer, list) else [dauer] * len(bilder)
    gross[0].save(os.path.join(ordner, 'vorschau.gif'), save_all=True, append_images=gross[1:],
                  duration=ds, loop=0, disposal=1)
    return len(aus), punkte / max(1, len(bilder) - 1)


def szene(name):
    f, n, ms = SZENEN.get(name) or BEISPIELE[name]
    bilder = []
    for t in range(n):
        z = Z()
        f(z, t, n)
        bilder.append(z.fertig())
    groesse, mittel = schreibe_film(os.path.join(KARTE, name), bilder, ms)
    print(f'{name}: {n} Bilder je {ms} ms ({1000 / ms:.0f} Bilder/s), film.bin {groesse / 1024:.0f} KB, '
          f'im Mittel {mittel:.0f} Punkte je Bild bewegt ({mittel * 16 / 20e6 * 1000:.1f} ms bei 20 MHz)')


def gif_film(name, pfad, ms=None):
    """Fertiges GIF als Film: fuellend auf 240 x 200 skaliert, Bild 0 = Albumbild."""
    g = Image.open(pfad)
    bilder, dauer = [], []
    for i in range(getattr(g, 'n_frames', 1)):
        g.seek(i)
        im = g.convert('RGB')
        s = max(W / im.width, H / im.height)
        im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
        x0, y0 = (im.width - W) // 2, (im.height - H) // 2
        bilder.append(im.crop((x0, y0, x0 + W, y0 + H)))
        dauer.append(int(ms or g.info.get('duration', 80)))
    groesse, mittel = schreibe_film(os.path.join(KARTE, name), bilder, dauer)
    print(f'{name}: GIF mit {len(bilder)} Bildern, film.bin {groesse / 1024:.0f} KB, im Mittel {mittel:.0f} Punkte je Bild')


if __name__ == '__main__':
    a = sys.argv[1:]
    if a and a[0] == 'gif':
        gif_film(a[1], a[2], int(a[3]) if len(a) > 3 else None)
    else:
        for name in (a or {**BEISPIELE, **SZENEN}):
            szene(name)
