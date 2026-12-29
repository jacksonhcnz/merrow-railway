#!/usr/bin/env python3
"""Draws every picture and the tune from scratch. Run from the project root: python3 tools/gen_assets.py"""
import math, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
rng = np.random.default_rng(11)
os.makedirs("gfx", exist_ok=True); os.makedirs("romfs", exist_ok=True)

def noise(w, h, cell, seed):
    r = np.random.default_rng(seed); gw, gh = w // cell + 3, h // cell + 3
    im = Image.fromarray((r.random((gh, gw)) * 255).astype("uint8")).resize((gw * cell, gh * cell), Image.BICUBIC)
    return np.asarray(im, float)[:h, :w] / 255

# ---- island map
W, H, K = 400, 240, 3
coast = [(30,120),(36,98),(62,78),(84,62),(106,48),(124,28),(158,20),(196,34),(226,26),(262,22),(292,16),(318,30),(312,58),(296,80),
         (318,98),(342,118),(366,150),(372,182),(350,200),(330,222),(300,228),(280,214),(286,192),(300,170),(286,152),(264,146),
         (252,168),(244,196),(222,208),(198,196),(194,170),(178,148),(158,156),(146,178),(138,206),(112,214),(92,202),(96,172),(98,150),(76,150),(48,150)]
mask = Image.new("L", (W * K, H * K), 0)
pts = []
for i, (x, y) in enumerate(coast):  # roughen the shoreline
    x2, y2 = coast[(i + 1) % len(coast)]
    for t in np.linspace(0, 1, 6, endpoint=False):
        j = 0 if t == 0 else 2.6
        pts.append(((x + (x2 - x) * t + rng.normal(0, 1) * j) * K, (y + (y2 - y) * t + rng.normal(0, 1) * j) * K))
ImageDraw.Draw(mask).polygon(pts, fill=255)
mask = mask.filter(ImageFilter.GaussianBlur(6)).point(lambda v: 255 if v > 127 else 0)
m = np.asarray(mask, float) / 255
soft = np.asarray(mask.filter(ImageFilter.GaussianBlur(26)), float) / 255
yy, xx = np.mgrid[0:H * K, 0:W * K] / K
def bump(cx, cy, r, a): return a * np.exp(-((xx - cx) ** 2 + (yy - cy) ** 2) / (2 * r * r))
n = noise(W * K, H * K, 60, 1) * .6 + noise(W * K, H * K, 24, 2) * .3 + noise(W * K, H * K, 9, 3) * .1
hgt = bump(150,46,20,.75) + bump(246,44,28,.8) + bump(196,48,22,.45) + bump(286,50,16,.3) + bump(330,150,16,.25) + bump(118,166,12,.2)
hgt = hgt * (.65 + .7 * n) + (n - .5) * .22 + soft * .25 - .1
img = np.zeros((H * K, W * K, 3))
bands = [(-9, (155,190,88)), (.18, (135,178,82)), (.30, (118,160,84)), (.44, (150,146,98)), (.58, (150,120,118)), (.74, (128,104,122)), (.9, (232,228,224))]
for lim, c in bands: img[hgt > lim] = c
fields = noise(W * K, H * K, 14, 7)
low = hgt < .28
img[low & (fields > .66)] = (196, 196, 96); img[low & (fields < .3)] = (112, 164, 74)
gx = np.gradient(np.asarray(Image.fromarray((np.clip(hgt, -.3, 1.2) * 150 + 45).astype("uint8")).filter(ImageFilter.GaussianBlur(3)), float))
img *= (1 + np.clip((gx[0] + gx[1]) * .16, -.22, .2))[..., None]
beach = (m > 0) & (soft < .62); img[beach] = (238, 218, 160)
sea = np.zeros_like(img); d = np.clip(soft * 2.2, 0, 1)[..., None]
sea[:] = np.array((38, 116, 140)) * (1 - d) + np.array((98, 184, 188)) * d
sea[(np.sin(yy * 1.25 + np.sin(xx * .09) * 1.6) > .93) & (soft < .02)] *= 1.09
img = np.where(m[..., None] > 0, img, sea)
im = Image.fromarray(np.clip(img, 0, 255).astype("uint8")); dr = ImageDraw.Draw(im)
for _ in range(420):  # woods
    x, y = rng.integers(20, 380), rng.integers(20, 230); X, Y = x * K, y * K
    if m[Y, X] and soft[Y, X] > .75 and .02 < hgt[Y, X] < .5 and n[Y, X] > .5:
        c = [(62,122,70), (78,138,70), (52,104,66)][rng.integers(3)]
        dr.ellipse((X-6, Y-3, X+7, Y+6), fill=(70, 104, 60)); dr.ellipse((X-6, Y-7, X+5, Y+4), fill=c)
cx, cy = 372 * K, 62 * K  # compass
for a in range(4):
    t = a * math.pi / 2; L = 20 * K if a == 3 else 14 * K
    p = (cx + math.cos(t) * L, cy + math.sin(t) * L); q = lambda s: (cx + math.cos(t + s) * 10, cy + math.sin(t + s) * 10)
    dr.polygon([p, q(.78), (cx, cy)], fill=(250, 240, 214)); dr.polygon([p, q(-.78), (cx, cy)], fill=(216, 65, 47))
im.resize((W, H), Image.LANCZOS).save("gfx/map.png")

# ---- cab interior: a window in a painted steel sheet, with a space for the dials
def cab_front():
    k = 3; im = Image.new("RGBA", (400 * k, 240 * k), (34, 62, 66, 255)); d = ImageDraw.Draw(im); R = lambda *a: [v * k for v in a]
    for x in range(400): d.line(R(x, 0, x, 240), fill=(34 - abs(x - 200) // 22, 64 - abs(x - 200) // 14, 68 - abs(x - 200) // 14, 255), width=k + 1)
    d.rectangle(R(0, 176, 400, 240), fill=(50, 38, 32, 255)); d.rectangle(R(0, 176, 400, 179), fill=(196, 148, 66, 255)); d.rectangle(R(0, 179, 400, 181), fill=(110, 78, 34, 255))
    for x in range(8, 400, 16): d.ellipse(R(x - 1.6, 168, x + 1.6, 171.2), fill=(88, 116, 116, 255)); d.ellipse(R(x - 1.6, 5, x + 1.6, 8.2), fill=(88, 116, 116, 255))
    for a, b in ((16, 196), (204, 384)):
        d.rounded_rectangle(R(a - 5, 11, b + 5, 165), 24 * k, fill=(128, 92, 40, 255)); d.rounded_rectangle(R(a - 4, 11, b + 4, 163), 23 * k, fill=(214, 168, 82, 255))
        d.rounded_rectangle(R(a, 15, b, 160), 19 * k, fill=(0, 0, 0, 0))
    d.rectangle(R(196.5, 40, 203.5, 135), fill=(190, 142, 62, 255)); d.rectangle(R(198, 40, 200, 135), fill=(240, 206, 128, 255))
    im = im.resize((400, 240), Image.LANCZOS); im.save("gfx/cab_front.png")
def cab_side():
    k = 3; im = Image.new("RGBA", (96 * k, 240 * k), (0, 0, 0, 0)); d = ImageDraw.Draw(im); R = lambda *a: [v * k for v in a]
    d.polygon(R(0, 0, 58, 0, 50, 60, 50, 240, 0, 240), fill=(34, 60, 64, 255)); d.line(R(58, 0, 50, 60, 50, 240), fill=(214, 168, 82, 255), width=4 * k)
    for y in range(10, 240, 18): d.ellipse(R(36, y, 40, y + 4), fill=(88, 116, 116, 255))
    d.rounded_rectangle(R(66, 70, 72, 226), 3 * k, fill=(214, 168, 82, 255)); d.rectangle(R(68, 72, 69.5, 224), fill=(250, 222, 150, 255))
    for y in (84, 212): d.rectangle(R(50, y, 68, y + 4), fill=(170, 126, 54, 255))
    im = im.resize((96, 240), Image.LANCZOS); im.save("gfx/cab_side.png")
cab_front(); cab_side()

# ---- title poster and icon: a small tank engine crossing a headland at sunrise
def poster(w, h, k=3):
    im = Image.new("RGB", (w * k, h * k)); d = ImageDraw.Draw(im); R = lambda *a: [v * k for v in a]
    for y in range(h * k):
        t = y / (h * k * .7); t = min(t, 1); d.line((0, y, w * k, y), fill=tuple(int(a + (b - a) * t) for a, b in zip((38, 120, 142), (252, 206, 140))))
    d.ellipse(R(232, 78, 332, 178), fill=(255, 236, 178)); d.ellipse(R(242, 88, 322, 168), fill=(255, 246, 214))
    for i, (c, b, a, f, p) in enumerate([((150, 128, 150), 128, 22, .018, 0), ((104, 120, 138), 146, 16, .026, 2), ((54, 128, 130), 164, 5, .02, 1)]):
        d.polygon(R(0, h, *sum(([x, b + a * math.sin(x * f + p) + 5 * math.sin(x * .07 + i)] for x in range(0, w + 4, 4)), []), w, h), fill=c)
    d.rectangle(R(0, 172, w, h), fill=(42, 116, 128))
    for x, y, l in [(20, 180, 40), (90, 188, 60), (210, 182, 80), (300, 190, 60)]: d.rectangle(R(x, y, x + l, y + 1.5), fill=(250, 214, 150))
    # viaduct
    d.rectangle(R(0, 186, w, 196), fill=(170, 96, 70)); d.rectangle(R(0, 184, w, 187), fill=(214, 146, 104))
    for x in range(-10, w, 44):
        d.rectangle(R(x, 196, x + 44, h), fill=(142, 78, 62)); d.pieslice(R(x + 5, 200, x + 39, 234), 180, 360, fill=(42, 116, 128)); d.rectangle(R(x + 5, 216, x + 39, h), fill=(42, 116, 128))
    engine(d, R, 214, 184)
    for i in range(7): r = 6 + i * 3.4; x = 262 - i * 21; y = 116 - i * 7 - (i % 2) * 5; d.ellipse(R(x - r, y - r, x + r, y + r), fill=(255, 250, 238))
    return im.resize((w, h), Image.LANCZOS)
def engine(d, R, x, y):
    plum, gold, dark = (122, 59, 120), (240, 200, 96), (44, 38, 44)
    for i in range(2):  # coaches
        a = x - 92 - i * 78; d.rounded_rectangle(R(a, y - 34, a + 74, y - 8), 5, fill=(246, 230, 196)); d.rectangle(R(a, y - 20, a + 74, y - 8), fill=(176, 60, 52)); d.rounded_rectangle(R(a - 1, y - 38, a + 75, y - 32), 6, fill=dark)
        for j in range(5): d.rounded_rectangle(R(a + 5 + j * 14, y - 30, a + 14 + j * 14, y - 21), 4, fill=(70, 110, 126))
        for j in (12, 24, 52, 64): d.ellipse(R(a + j - 5, y - 10, a + j + 5, y), fill=dark)
    d.rectangle(R(x - 14, y - 14, x + 66, y - 8), fill=dark); d.rectangle(R(x - 12, y - 46, x + 12, y - 12), fill=plum); d.rounded_rectangle(R(x - 16, y - 51, x + 16, y - 45), 6, fill=dark)
    d.rounded_rectangle(R(x - 5, y - 41, x + 7, y - 29), 6, fill=(255, 232, 170)); d.rounded_rectangle(R(x + 10, y - 36, x + 58, y - 14), 14, fill=plum); d.rectangle(R(x + 50, y - 36, x + 62, y - 14), fill=dark)
    for g in (24, 38): d.rectangle(R(x + g, y - 36, x + g + 2, y - 14), fill=gold)
    d.rectangle(R(x + 51, y - 52, x + 58, y - 34), fill=dark); d.rectangle(R(x + 49, y - 55, x + 60, y - 51), fill=gold); d.pieslice(R(x + 26, y - 44, x + 38, y - 30), 180, 360, fill=gold)
    for w, r in ((2, 9), (26, 9), (44, 6), (57, 6)): d.ellipse(R(x + w - r, y - 2 * r, x + w + r, y), fill=dark); d.ellipse(R(x + w - r + 2.5, y - 2 * r + 2.5, x + w + r - 2.5, y - 2.5), fill=(200, 62, 50)); d.ellipse(R(x + w - 1.5, y - r - 1.5, x + w + 1.5, y - r + 1.5), fill=gold)
p = poster(400, 240); p.save("gfx/title.png")
p.crop((190, 104, 286, 200)).resize((48, 48), Image.LANCZOS).save("icon.png")

# ---- an original tune: a gentle walking waltz for celesta and plucked bass
SR = 16000; beat = .40
A, B_, C = [0, 4, 7], [5, 9, 12], [7, 11, 14]; Am = [9, 12, 16]
chords = [A, A, B_, A, Am, B_, C, C, A, Am, B_, C, B_, C, A, A]
tune = [(16,2),(14,1), (12,2),(7,1), (9,1),(12,1),(17,1), (16,3), (12,1),(16,1),(21,1), (19,2),(17,1), (14,1),(17,1),(16,1), (14,3),
        (16,1),(19,1),(24,1), (21,2),(16,1), (17,1),(16,1),(12,1), (14,2),(11,1), (9,1),(12,1),(17,1), (19,1),(14,1),(11,1), (12,3), (12,3)]
total = int(SR * beat * 48); buf = np.zeros(total + SR)
def note(t, semi, dur, amp, kind):
    f = 261.63 * 2 ** (semi / 12); L = int(SR * min(dur, 1.6)); x = np.arange(L) / SR; i = int(t * SR)
    if kind == "bell": s = np.sin(2*np.pi*f*x) * np.exp(-x*3.2) + .35*np.sin(2*np.pi*f*3.0*x) * np.exp(-x*8) + .2*np.sin(2*np.pi*f*2*x) * np.exp(-x*5)
    else: s = (np.sin(2*np.pi*f*x) + .3*np.sin(4*np.pi*f*x)) * np.exp(-x*4.5)
    s *= np.minimum(1, x * 300) * np.minimum(1, (L - np.arange(L)) / 200); buf[i:i+L] += s * amp
for b, c in enumerate(chords):
    t = b * 3 * beat; note(t, c[0] - 12, 1, .34, "pluck"); note(t + beat, c[1], .5, .12, "pluck"); note(t + beat, c[2], .5, .12, "pluck"); note(t + 2*beat, c[1], .5, .10, "pluck"); note(t + 2*beat, c[2], .5, .10, "pluck")
t = 0
for s, l in tune: note(t, s, 1.5, .26, "bell"); t += l * beat
assert abs(t - 48 * beat) < 1e-6
buf[:SR] += buf[total:]; buf = buf[:total]
(np.clip(buf / np.abs(buf).max() * .8, -1, 1) * 32767).astype("<i2").tofile("romfs/tune.raw")
