# Draws the LiveArea assets (the Vita wants 8-bit indexed PNGs): an FM-1 in miniature.
# SPDX-License-Identifier: MIT
import sys
from PIL import Image, ImageDraw, ImageFont
out = sys.argv[1] if len(sys.argv) > 1 else "sce_sys"
GREY, DARK, WELL, PILL, LIT = (92, 95, 101), (10, 10, 12), (60, 61, 66), (110, 90, 91), (244, 160, 60)

def synth(w, h, bg=(30, 31, 34)):
    im = Image.new("RGB", (w, h), bg)
    d = ImageDraw.Draw(im)
    m = max(2, w // 40)
    d.rounded_rectangle([m, m, w - m, h - m], radius=w // 14, fill=GREY)
    sw = int(h * 0.42)
    sx, sy = (w - sw) // 2, int(h * 0.08)
    d.rounded_rectangle([sx, sy, sx + sw, sy + sw], radius=max(2, w // 60), fill=DARK)
    # a few lights on the screen: the drone's cluster
    for i in range(9):
        cx, cy = sx + sw * (0.25 + 0.06 * i), sy + sw * (0.55 - 0.04 * ((i * 7) % 5))
        r = max(1, sw // 40)
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(240, 230, 220) if i % 3 else LIT)
    # knobs either side
    kr = max(3, int(h * 0.07))
    for kx, ky in [(0.13, 0.18), (0.27, 0.18), (0.13, 0.38), (0.27, 0.38), (0.71, 0.18), (0.78, 0.18), (0.85, 0.18), (0.92, 0.18)]:
        cx, cy = w * kx, h * ky
        d.ellipse([cx - kr, cy - kr, cx + kr, cy + kr], fill=(38, 39, 42))
    # the keyboard
    ky0 = int(h * 0.66)
    d.rounded_rectangle([m * 3, ky0, w - m * 3, h - m * 3], radius=max(2, w // 50), fill=WELL)
    n = 16
    pw = (w - m * 8) / n
    for i in range(n):
        x = m * 4 + i * pw + pw * 0.15
        d.rounded_rectangle([x, ky0 + (h - ky0) * 0.5, x + pw * 0.7, h - m * 4], radius=pw * 0.35,
                            fill=LIT if i == 4 else PILL)
    for i in [0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]:
        x = m * 4 + (i + 1) * pw - pw * 0.35
        d.rounded_rectangle([x, ky0 + (h - ky0) * 0.1, x + pw * 0.7, ky0 + (h - ky0) * 0.45], radius=pw * 0.35, fill=PILL)
    return im

def save(im, path):
    # The Vita's installer takes only 8-bit indexed PNGs as pngquant writes them (otherwise: error 0x8010113D)
    import subprocess
    im.convert("RGB").save(path)
    subprocess.run(["pngquant", "--force", "--speed", "1", "--strip", "--output", path, "256", path], check=True)
    # ...and 8 bits a pixel: with few colours both pngquant and PIL write 4-bit PNGs, which the Vita refuses.
    # A full 256-entry palette makes the PNG 8-bit.
    q = Image.open(path)
    q.load()
    pal = q.getpalette()[:768]
    q.putpalette(pal + [0] * (768 - len(pal)))
    q.save(path, bits=8)

save(synth(128, 128).resize((128, 128)), f"{out}/icon0.png")
bg = synth(840, 500)
save(bg, f"{out}/livearea/contents/bg.png")
st = Image.new("RGB", (280, 158), (30, 31, 34))
d = ImageDraw.Draw(st)
try:
    f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 30)
except OSError:
    f = ImageFont.load_default()
d.text((140, 79), "FM-1 VITA", fill=(226, 227, 230), font=f, anchor="mm")
save(st, f"{out}/livearea/contents/startup.png")
