#!/usr/bin/env python3
"""wshot_N.raw (640x480, 32 bits) -> png. Uso: raw2png.py in.raw out.png"""
import sys
from PIL import Image
d = open(sys.argv[1], "rb").read()
# el orden de bytes del fb es R,G,B,A (rd_soft); si los colores salen cambiados, usar BGRA
Image.frombuffer("RGBA", (640, 480), d, "raw", "BGRA", 0, 1).convert("RGB").save(sys.argv[2])
