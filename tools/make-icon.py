#!/usr/bin/env python3
"""Trishula's icon: a black temple trident (Shiva's trishula) over a red 怒 (ikari, wrath).

  python3 tools/make-icon.py <font.ttc> <out.jpg> [<preview.png>]

Needs Pillow. The font is any bold Japanese face (Windows: C:/Windows/Fonts/YuGothB.ttc).
Drawn at 1024 px and reduced to the 256x256 JPEG that hbmenu shows. The trident is a
silhouette (one mask) with relief drawn inside it: a ridged blade, horn-like prongs, an
ornate boss, bulbs and rings down the shaft, curls at the foot, and a metal grain.
"""
import math
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

S = 1024
C = S / 2
IVORY = (238, 228, 206)
RED = (196, 18, 32)
BLACK = (14, 12, 12)
RELIEF = (70, 60, 50)     # raised edges and rings
GROOVE = (0, 0, 0)        # cut lines


def bezier(p0, p1, p2, n=48):
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0],
             (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1])
            for t in (i / n for i in range(n + 1))]


def mx(points):
    return [(S - x, y) for x, y in points]


def ell(cx, cy, rx, ry):
    return (cx - rx, cy - ry, cx + rx, cy + ry)


BLADE = [(C, 40), (C + 30, 110), (C + 52, 205), (C + 42, 300), (C + 20, 372),
         (C - 20, 372), (C - 42, 300), (C - 52, 205), (C - 30, 110)]
PRONG = (bezier((C - 58, 468), (C - 268, 452), (C - 196, 84)) +
         bezier((C - 196, 84), (C - 170, 360), (C - 58, 408)))


def silhouette(d, fill):
    """Every part of the trident, in one colour (the mask, or the rim)."""
    d.polygon(BLADE, fill=fill)
    d.polygon(PRONG, fill=fill)
    d.polygon(mx(PRONG), fill=fill)
    for side in (-1, 1):
        d.ellipse(ell(C + side * 168, 432, 20, 20), fill=fill)       # knob on each horn
    d.rectangle((C - 42, 356, C + 42, 384), fill=fill)                # crown band
    d.ellipse(ell(C, 426, 84, 58), fill=fill)                         # the boss
    d.rectangle((C - 24, 470, C + 24, 522), fill=fill)                # neck
    d.ellipse(ell(C, 556, 50, 44), fill=fill)                         # upper bulb
    d.rectangle((C - 18, 590, C + 18, 862), fill=fill)                # shaft
    for y in (612, 680, 820):
        d.ellipse(ell(C, y, 30, 10), fill=fill)                       # rings
    d.ellipse(ell(C, 750, 40, 32), fill=fill)                         # lower bulb
    d.ellipse(ell(C, 872, 54, 18), fill=fill)                         # foot collar
    d.polygon([(C - 15, 878), (C + 15, 878), (C, 1004)], fill=fill)   # spike
    d.arc(ell(C - 66, 924, 48, 46), 270, 180, fill=fill, width=26)    # curls
    d.arc(ell(C + 66, 924, 48, 46), 0, 270, fill=fill, width=26)
    d.ellipse(ell(C - 108, 920, 18, 18), fill=fill)
    d.ellipse(ell(C + 108, 920, 18, 18), fill=fill)


def relief(d):
    """Detail inside the silhouette."""
    # Blade: a raised centre ridge and two bevels.
    d.line([(C, 64), (C, 366)], fill=RELIEF, width=6)
    d.line([(C - 28, 130), (C - 32, 300), (C - 14, 366)], fill=GROOVE, width=4)
    d.line([(C + 28, 130), (C + 32, 300), (C + 14, 366)], fill=GROOVE, width=4)
    # Prongs: a ridge along each horn.
    ridge = bezier((C - 78, 438), (C - 224, 420), (C - 192, 120))
    d.line(ridge, fill=RELIEF, width=5)
    d.line(mx(ridge), fill=RELIEF, width=5)
    # Crown band and boss: rings, a ring of beads, a jewel.
    for y in (362, 378):
        d.line([(C - 40, y), (C + 40, y)], fill=RELIEF, width=3)
    d.ellipse(ell(C, 426, 70, 46), outline=RELIEF, width=4)
    d.ellipse(ell(C, 426, 40, 26), outline=GROOVE, width=4)
    for i in range(12):

        a = 2 * math.pi * i / 12
        x, y = C + 56 * math.cos(a), 426 + 36 * math.sin(a)
        d.ellipse(ell(x, y, 5, 5), fill=RELIEF)
    d.ellipse(ell(C, 426, 13, 13), fill=RELIEF)
    d.ellipse(ell(C, 426, 6, 6), fill=GROOVE)
    # Neck rings, fluted bulbs.
    for y in (482, 498, 512):
        d.line([(C - 22, y), (C + 22, y)], fill=RELIEF, width=3)
    for x in (-30, -15, 0, 15, 30):
        d.line([(C + x, 522), (C + x * 1.3, 556), (C + x, 590)], fill=GROOVE, width=3)
    d.ellipse(ell(C, 556, 50, 44), outline=RELIEF, width=3)
    for x in (-22, 0, 22):
        d.line([(C + x, 726), (C + x * 1.2, 750), (C + x, 774)], fill=GROOVE, width=3)
    d.ellipse(ell(C, 750, 40, 32), outline=RELIEF, width=3)
    # Shaft: wrapped bands and the rings' edges.
    for y in range(632, 662, 8):
        d.line([(C - 17, y), (C + 17, y + 4)], fill=RELIEF, width=2)
    for y in range(700, 718, 8):
        d.line([(C - 17, y), (C + 17, y + 4)], fill=RELIEF, width=2)
    for y in (612, 680, 820):
        d.ellipse(ell(C, y, 30, 10), outline=RELIEF, width=3)
    d.ellipse(ell(C, 872, 54, 18), outline=RELIEF, width=3)
    d.line([(C, 890), (C, 990)], fill=RELIEF, width=3)
    # A light from the upper left along the blade's left edge.
    d.line(BLADE[-1:] + BLADE[:1], fill=(96, 84, 70), width=3)
    d.line(BLADE[6:9], fill=(96, 84, 70), width=3)


def main(font_path, out_jpg, preview=None):
    img = Image.new('RGB', (S, S), IVORY)
    vignette = Image.new('L', (S, S), 0)
    ImageDraw.Draw(vignette).ellipse((-180, -180, S + 180, S + 180), fill=255)
    vignette = vignette.filter(ImageFilter.GaussianBlur(120))
    img = Image.composite(img, Image.new('RGB', (S, S), (196, 178, 146)), vignette)

    # 怒, large and slightly turned, behind.
    glyph = Image.new('L', (S, S), 0)
    font = ImageFont.truetype(font_path, 860)
    d = ImageDraw.Draw(glyph)
    box = d.textbbox((0, 0), '怒', font=font)
    d.text(((S - (box[2] - box[0])) / 2 - box[0], (S - (box[3] - box[1])) / 2 - box[1] + 10),
           '怒', font=font, fill=255)
    glyph = glyph.rotate(-7, resample=Image.BICUBIC)
    img.paste(Image.new('RGB', (S, S), RED), (0, 0), glyph)

    # The trident's mask, and an ivory rim around it (parts the black from the red).
    mask = Image.new('L', (S, S), 0)
    silhouette(ImageDraw.Draw(mask), 255)
    rim = mask.filter(ImageFilter.GaussianBlur(7)).point(lambda v: 255 if v > 8 else 0)
    rim = rim.filter(ImageFilter.GaussianBlur(1.5))
    img.paste(Image.new('RGB', (S, S), IVORY), (0, 0), rim)

    # Its body: black with a metal grain, then the relief.
    random.seed(7)
    grain = Image.effect_noise((S, S), 60).filter(ImageFilter.GaussianBlur(1.2))
    body = Image.merge('RGB', [grain.point(lambda v, k=k: int(BLACK[k] + (v - 128) * 0.12)
                                           if v > 128 else BLACK[k]) for k in range(3)])
    relief(ImageDraw.Draw(body))
    img.paste(body, (0, 0), mask)

    img.resize((256, 256), Image.LANCZOS).save(out_jpg, 'JPEG', quality=95)
    if preview:
        img.resize((512, 512), Image.LANCZOS).save(preview)


if __name__ == '__main__':
    main(*sys.argv[1:4])
