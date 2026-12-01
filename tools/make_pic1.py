#!/usr/bin/env python3
"""Makes ps3/launcher/assets/PIC1.PNG (1920x1080): the XMB background of the app. Original art (no game images). Needs Pillow."""
from PIL import Image, ImageDraw, ImageFont
import glob, sys
W, H = 1920, 1080
im = Image.new('RGB', (W, H)); px = im.load()
for y in range(H):
    for x in range(W):
        left = x < W // 2; d = x if left else W - 1 - x
        u = (d * 2 + (y if left else H - y)) // 4; band = (u // 42) & 1
        k = (100 - 55 * y // H) / 100 * .55
        c = ((210, 36, 44) if band else (150, 20, 32)) if left else ((30, 90, 205) if band else (18, 60, 150))
        px[x, y] = (int(c[0] * k), int(c[1] * k), int(c[2] * k))
ov = Image.new('RGBA', (W, H), (0, 0, 0, 0)); ImageDraw.Draw(ov).rectangle([440, 0, W - 440, H], fill=(0, 0, 0, 150))
im = Image.alpha_composite(im.convert('RGBA'), ov).convert('RGB'); d = ImageDraw.Draw(im)
d.rectangle([436, 0, 441, H], fill=(255, 214, 90)); d.rectangle([W - 442, 0, W - 437, H], fill=(255, 214, 90))
fp = [f for f in glob.glob('/usr/share/fonts/**/*.ttf', recursive=True) if 'Bold' in f and 'Mono' not in f and 'Italic' not in f]
font = lambda n: ImageFont.truetype(fp[0], n) if fp else ImageFont.load_default(n)
def ct(t, y, n, col):
    fo = font(n); d.text(((W - d.textlength(t, font=fo)) / 2, y), t, font=fo, fill=col)
ct('CAPCOM vs. SNK 2', 380, 92, (255, 214, 90))
ct('Millionaire Fighting 2001', 500, 54, (240, 240, 240))
ct('Naomi arcade  ·  native PS3 port', 620, 40, (190, 190, 200))
im.save(sys.argv[1] if len(sys.argv) > 1 else 'ps3/launcher/assets/PIC1.PNG')
