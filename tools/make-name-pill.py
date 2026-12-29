#!/usr/bin/env python3
"""Draws assets/icons/name_pill.png, the app's name as the game shows its own apps' names on the phone's home screen.

    tools/make-name-pill.py SchibstedGrotesk-Regular.ttf [name] [out.png]     then tools/embed-icons.py

Measured in a screenshot of the game's own "RydeMe" pill, in pixels of the phone's 512 x 1024 screen.
The phone shows that picture about 13% flatter than it is, so the game's letters (and ours) are taller here than they look.
The font is the closest open one found to the game's (SIL Open Font License, github.com/schibsted/schibsted-grotesk).
"""
import sys

from PIL import Image, ImageDraw, ImageFont

font, name, out = (sys.argv[1:] + ["RydeMe Escort", "assets/icons/name_pill.png"][len(sys.argv) - 2:])[:3]
S = 8                                  # drawn this much larger, then made smaller
H, SIDE, CAP_TOP, BASELINE = 64, 23.5, 21.0, 42.6
REF, REF_W = "RydeMe", 94.8            # the game's word and its width
FILL, EDGE, EDGE_W = (0x21, 0x21, 0x26, 209), (0x18, 0x18, 0x1B, 236), 2.5
TEXT = (255, 255, 255)

f = ImageFont.truetype(font, 400)
def ink(t):
    """The box its letters really fill, from the start of the baseline (getbbox counts the space before them too)."""
    m = Image.new("L", (400 * len(t) + 800, 1200))
    ImageDraw.Draw(m).text((400, 800), t, 255, f, anchor="ls")
    x0, y0, x1, y1 = m.getbbox()
    return x0 - 400, y0 - 800, x1 - 400, y1 - 800
r = ink(REF)
sx, sy = REF_W * S / (r[2] - r[0]), (BASELINE - CAP_TOP) * S / -ink("R")[1]
b = ink(name)
W = round(((b[2] - b[0]) * sx / S + 2 * SIDE) / 2) * 2  # even: centred on whole pixels
letters = Image.new("L", (b[2] - b[0], b[3] - b[1]))
ImageDraw.Draw(letters).text((-b[0], -b[1]), name, 255, f, anchor="ls")
letters = letters.resize((round(letters.width * sx), round(letters.height * sy)), Image.LANCZOS)
mask = Image.new("L", (W * S, H * S))
mask.paste(letters, ((W * S - letters.width) // 2, round(BASELINE * S + b[1] * sy)))

def cover(inset):
    m = Image.new("L", (W * S, H * S))
    i = inset * S
    ImageDraw.Draw(m).rounded_rectangle((i, i, W * S - 1 - i, H * S - 1 - i), (H / 2 - inset) * S, fill=255)
    return m
# Premultiplied while it is made smaller, so the rim keeps its colour.
big = Image.new("RGBa", (W * S, H * S))
big.paste(Image.new("RGBA", big.size, EDGE).convert("RGBa"), mask=cover(0))
big.paste(Image.new("RGBA", big.size, FILL).convert("RGBa"), mask=cover(EDGE_W))
big.paste(Image.new("RGBA", big.size, TEXT + (255,)).convert("RGBa"), mask=mask)
art = big.resize((W, H), Image.BOX).convert("RGBA")
art.save(out)
print(out, art.size)
