#!/usr/bin/env python3
"""ICON0.PNG of the pkg (320x176): says what this is. Original artwork: no Capcom or SNK logos, only the game's name as text.
Usage: tools/make_icon.py [out.png]"""
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 320, 176
FONT = "/usr/share/fonts/wqy-zenhei/wqy-zenhei.ttc"

def font(n): return ImageFont.truetype(FONT, n)

def text(d, xy, s, f, fill, outline=(0, 0, 0), o=2, anchor="la"):
    x, y = xy
    for dx in range(-o, o + 1):
        for dy in range(-o, o + 1):
            if dx or dy: d.text((x + dx, y + dy), s, font=f, fill=outline, anchor=anchor)
    d.text(xy, s, font=f, fill=fill, anchor=anchor)

img = Image.new("RGB", (W, H), (10, 10, 18))
px = img.load()
# the two sides of the game: red and blue, split on a slant, each darker toward the bottom
for y in range(H):
    for x in range(W):
        side = (x - 14) * H + (y - H / 2) * 52 < W * H / 2 - 0   # slanted split
        k = 1.0 - 0.55 * (y / H)
        base = (200, 30, 40) if side else (24, 82, 190)
        px[x, y] = tuple(int(c * k) for c in base)
d = ImageDraw.Draw(img)
# a pale slanted seam
d.line([(176, 0), (140, H)], fill=(255, 235, 150), width=3)

# a label like the one on a board: NAOMI, the arcade system this is the game of
d.rectangle([92, 6, 228, 30], fill=(255, 235, 120), outline=(0, 0, 0), width=2)
text(d, (160, 8), "SEGA NAOMI", font(18), (20, 20, 30), outline=(255, 235, 120), o=0, anchor="ma")
text(d, (160, 32), "CvS2", font(66), (255, 255, 255), o=3, anchor="ma")
text(d, (160, 102), "MILLIONAIRE FIGHTING 2001", font(15), (255, 255, 255), o=2, anchor="ma")
# the bottom strip: what it runs as
d.rectangle([0, 124, W, H], fill=(8, 8, 14))
d.line([(0, 124), (W, 124)], fill=(255, 235, 120), width=2)
text(d, (160, 128), "アーケード日本版 · JAPAN ARCADE", font(16), (255, 235, 120), o=1, anchor="ma")
text(d, (160, 150), "NATIVE ON PS3 · NOT EMULATED", font(14), (190, 210, 255), o=1, anchor="ma")
img.save(sys.argv[1] if len(sys.argv) > 1 else "ps3/launcher/assets/ICON0.PNG")
