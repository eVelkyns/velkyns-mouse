#!/usr/bin/env python3
"""Gera assets/icon.ico: lua crescente osso sobre preto, ponto violeta."""
import os
from PIL import Image, ImageDraw

S = 256
img = Image.new("RGBA", (S, S), (10, 10, 12, 255))
d = ImageDraw.Draw(img)
d.ellipse([58, 38, 198, 218], fill=(237, 234, 227, 255))
d.ellipse([104, 24, 224, 204], fill=(10, 10, 12, 255))
d.ellipse([150, 176, 170, 196], fill=(167, 139, 250, 255))
os.makedirs("assets", exist_ok=True)
img.save("assets/icon.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
print("assets/icon.ico gerado")
