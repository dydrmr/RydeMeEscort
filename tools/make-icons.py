#!/usr/bin/env python3
"""Draws the panel's icons (assets/icons/*.png): the direction arrow in 8 directions and the stop chevrons.
Drawn 4x larger and scaled down, for smooth edges."""
import math
from PIL import Image, ImageDraw

PINK = (0xFF, 0x4E, 0x9B, 255)
CYAN = (0x5F, 0xE0, 0xEE, 255)
SIZE, SS = 128, 4
N = SIZE * SS


def thick_line(d, a, b, w, colour):
    d.line([a, b], fill=colour, width=w)
    r = w / 2
    for (x, y) in (a, b):
        d.ellipse([x - r, y - r, x + r, y + r], fill=colour)


def arrow(angle_deg):
    im = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    w = int(N * 0.11)
    c = N / 2
    # pointing up, then rotated: a shaft and an open head
    pts = {"tail": (c, N * 0.88), "tip": (c, N * 0.12), "l": (c - N * 0.33, N * 0.45), "r": (c + N * 0.33, N * 0.45)}
    a = math.radians(angle_deg)
    rot = {k: (c + (x - c) * math.cos(a) - (y - c) * math.sin(a), c + (x - c) * math.sin(a) + (y - c) * math.cos(a))
           for k, (x, y) in pts.items()}
    thick_line(d, rot["tail"], rot["tip"], w, PINK)
    thick_line(d, rot["l"], rot["tip"], w, PINK)
    thick_line(d, rot["r"], rot["tip"], w, PINK)
    return im.resize((SIZE, SIZE), Image.LANCZOS)


def chevrons():
    im = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    w = int(N * 0.12)
    for top in (N * 0.14, N * 0.46):
        thick_line(d, (N * 0.12, top), (N * 0.5, top + N * 0.32), w, CYAN)
        thick_line(d, (N * 0.88, top), (N * 0.5, top + N * 0.32), w, CYAN)
    return im.resize((SIZE, SIZE), Image.LANCZOS)


def star():
    im = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c, outer, inner = N / 2, N * 0.48, N * 0.2
    pts = []
    for i in range(10):
        r = outer if i % 2 == 0 else inner
        a = math.radians(-90 + 36 * i)
        pts.append((c + r * math.cos(a), c + 0.04 * N + r * math.sin(a)))
    d.polygon(pts, fill=PINK)
    return im.resize((SIZE, SIZE), Image.LANCZOS)


names = ["ahead", "ahead_right", "right", "behind_right", "behind", "behind_left", "left", "ahead_left"]
for i, n in enumerate(names):
    arrow(45 * i).save(f"assets/icons/arrow_{n}.png")
chevrons().save("assets/icons/chevrons.png")
star().save("assets/icons/star.png")
# A half star for ratings (4.5): the left half lit, the right half at the 25% an unlit star is drawn at.
half = star()
px = half.load()
for y in range(SIZE):
    for x in range(SIZE // 2, SIZE):
        r, g, b, a = px[x, y]
        px[x, y] = (r, g, b, a // 4)
half.save("assets/icons/star_half.png")
dot = Image.new("RGBA", (N, N), (0, 0, 0, 0))
ImageDraw.Draw(dot).ellipse([N * 0.1, N * 0.1, N * 0.9, N * 0.9], fill=PINK)
dot.resize((SIZE, SIZE), Image.LANCZOS).save("assets/icons/dot.png")
