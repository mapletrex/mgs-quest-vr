#!/usr/bin/env python3
"""Turn DejaVu Sans Mono Bold (free licence) into a small 1-bit atlas for the app's messages and options menu."""
import sys
from PIL import Image, ImageDraw, ImageFont
W, H = 24, 48; f = ImageFont.truetype(sys.argv[1], 39); out = []
for c in range(32, 127):
    im = Image.new("L", (W, H)); ImageDraw.Draw(im).text((0, 0), chr(c), 255, font=f); px = im.load()
    for y in range(H): out += [sum((px[x + b, y] > 127) << b for b in range(8)) for x in range(0, W, 8)]
open(sys.argv[2], "w").write("/* DejaVu Sans Mono Bold, 24x48, 1 bit per pixel, characters 32-126. Made by tools/make_font.py. */\nstatic const unsigned char FONT[] = {" + ",".join(map(str, out)) + "};\n")
