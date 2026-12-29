#!/usr/bin/env python3
"""Draws the phone app's art (assets/icons/phone_*.png): the glow background and the round, pink-ringed profile
pictures of Jason and Lucia (from the pictures in assets/phone/jason.png, lucia.png) and a stand-in for others.
Run from the project folder, then tools/embed-icons.py."""
import math
from PIL import Image, ImageDraw, ImageFilter

def lerp(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(len(a)))

# Background: 256 x 512 (drawn at 512 x 1024; smooth, so half size is plenty). Plum at the top, navy, darker at the
# bottom; a pink glow up and to the left of the picture.
W, H = 256, 512
top, mid, bottom = (0x2A, 0x18, 0x40), (0x16, 0x1D, 0x36), (0x11, 0x16, 0x28)
bg = Image.new("RGB", (W, H))
px = bg.load()
for y in range(H):
    t = y / (H - 1)
    c = lerp(top, mid, t / 0.38) if t < 0.38 else lerp(mid, bottom, (t - 0.38) / 0.62)
    for x in range(W):
        px[x, y] = c
# The glow: pink, strongest up behind the profile picture, fading out over about half the screen.
for y in range(H):
    for x in range(W):
        dx, dy = (x - 128) / 190, (y - 70) / 170
        g = max(0.0, 1 - math.sqrt(dx * dx + dy * dy)) ** 1.6 * 0.55
        px[x, y] = lerp(px[x, y], (0xFF, 0x4E, 0x9B), g)
bg.save("assets/icons/phone_background.png", optimize=True)

# Profile pictures: 224 x 224, a pink ring (lighter at the top), a navy gap, the photo in a circle; clear outside.
S = 224
def ringed(photo):
    big = S * 4  # drawn large, scaled down: smooth edges
    out = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ring = Image.new("RGBA", (big, big))
    rp = ring.load()
    for y in range(big):
        for x in range(big):
            a = (math.atan2(y - big / 2, x - big / 2) + math.pi) / (2 * math.pi)
            t = 0.5 - 0.5 * math.cos(a * 2 * math.pi)
            rp[x, y] = lerp((0xFF, 0x4E, 0x9B, 255), (0xFF, 0x9B, 0xC6, 255), t)
    mask = Image.new("L", (big, big), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, big - 1, big - 1), fill=255)
    out.paste(ring, (0, 0), mask)
    ImageDraw.Draw(out).ellipse((28, 28, big - 29, big - 29), fill=(0x16, 0x1D, 0x36, 255))
    inner = big - 2 * 52
    pic = photo.convert("RGB").resize((inner, inner), Image.LANCZOS)
    pm = Image.new("L", (inner, inner), 0)
    ImageDraw.Draw(pm).ellipse((0, 0, inner - 1, inner - 1), fill=255)
    out.paste(pic, (52, 52), pm)
    return out.resize((S, S), Image.LANCZOS)

for who in ("jason", "lucia"):
    ringed(Image.open(f"assets/phone/{who}.png")).save(f"assets/icons/phone_{who}.png", optimize=True)

# Anyone else: a simple head and shoulders on navy.
other = Image.new("RGB", (400, 400), (0x2B, 0x31, 0x42))
d = ImageDraw.Draw(other)
d.ellipse((140, 80, 260, 200), fill=(0x8A, 0x92, 0xAE))
d.ellipse((80, 220, 320, 470), fill=(0x8A, 0x92, 0xAE))
ringed(other).save("assets/icons/phone_other.png", optimize=True)

# The app's logo:
# the RydeMe logo (white "ryde", pink "me", from assets/phone/logo.png) and a cyan "ESCORT" pill whose top and bottom line up with the logo's x-height and
# baseline (rows 42 and 212 of its 257). Made at 2x the size it is drawn at (40 px tall on the phone).
from PIL import ImageFont
logo = Image.open("assets/phone/logo.png").convert("RGBA")
LH = 80  # the logo's height here
LW = round(LH * logo.width / logo.height)
logo = logo.resize((LW, LH), Image.LANCZOS)
top, base = 42 / 257 * LH, 212 / 257 * LH
ph = base - top
font = ImageFont.truetype("/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf", round(ph * 0.5))
word, track = "ESCORT", ph * 0.11
widths = [font.getlength(ch) for ch in word]
textW = sum(widths) + track * (len(word) - 1)
padX, gap = ph * 0.5, ph * 0.32
pw = textW + 2 * padX
W2 = round(LW + gap + pw) + 2
art = Image.new("RGBA", (W2 * 4, LH * 4), (0, 0, 0, 0))  # the pill drawn large, then scaled down: smooth edges
d = ImageDraw.Draw(art)
x0 = (LW + gap) * 4
d.rounded_rectangle((x0, top * 4, x0 + pw * 4, base * 4), radius=ph * 2, fill=(0x5F, 0xE0, 0xEE, 255))
art = art.resize((W2, LH), Image.LANCZOS)
art.alpha_composite(logo, (0, 0))
d = ImageDraw.Draw(art)
asc, desc = font.getmetrics()
capTop = font.getbbox("D")[1]
capH = font.getbbox("D")[3] - capTop
x = LW + gap + padX
y = top + (ph - capH) / 2 - capTop
for ch, w in zip(word, widths):
    d.text((x, y), ch, font=font, fill=(0x16, 0x1D, 0x36, 255))
    x += w + track
art.save("assets/icons/phone_logo.png", optimize=True)
print("phone_logo", art.size)
