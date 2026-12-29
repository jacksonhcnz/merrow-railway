#!/usr/bin/env python3
"""Paints gfx/surface/*.png: the 128-pixel textures for everything in the 3D views.

Mid grey means "leave the colour alone": the game multiplies its own colours by twice the texture.
Needs numpy and Pillow. The results are kept in the repository, so this only runs when a texture changes.
"""
import math, random
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

N, R = 128, np.random.default_rng(7)
random.seed(7)

def noise(cells, n=N):
    """Smooth noise that wraps, 0..1."""
    g = R.random((cells, cells)); t = np.arange(n) * cells / n; i = t.astype(int); f = t - i; f = f * f * (3 - 2 * f); j = (i + 1) % cells
    a = g[np.ix_(i, i)] * (1 - f)[None, :] + g[np.ix_(i, j)] * f[None, :]; b = g[np.ix_(j, i)] * (1 - f)[None, :] + g[np.ix_(j, j)] * f[None, :]
    return a * (1 - f)[:, None] + b * f[:, None]
def fbm(start=4, octaves=5): return sum(noise(min(N, start << k)) * .5 ** k for k in range(octaves)) / sum(.5 ** k for k in range(octaves))
def centred(a, spread):
    a = (a - a.mean()) / (a.std() + 1e-6); return np.clip(.5 + a * spread, .06, .97)
def solid(grey, tint=None, alpha=None):
    out = np.ones((N, N, 4)); out[..., :3] = grey[..., None] if grey.ndim == 2 else grey
    if tint is not None: out[..., :3] *= tint
    if alpha is not None: out[..., 3] = alpha
    return np.clip(out, 0, 1)
def canvas(k=4): return Image.new("RGBA", (N * k, N * k), (0, 0, 0, 0))
def shrink(im):
    a = np.asarray(im.resize((N, N), Image.LANCZOS)).astype(float) / 255; mask = a[..., 3] > .5
    a[~mask, :3] = a[mask, :3].mean(0)  # hidden pixels take the average, so edges stay clean when small
    return a

def grass():
    k = 4; im = Image.new("RGB", (N * k, N * k), (108, 112, 100)); d = ImageDraw.Draw(im)
    for _ in range(9000):
        x, y, l = random.random() * N * k, random.random() * N * k, random.uniform(10, 30); v = random.gauss(126, 34); w = random.gauss(0, 9)
        for ox in (-N * k, 0, N * k):
            for oy in (-N * k, 0, N * k):
                if -40 < x + ox < N * k + 40 and -40 < y + oy < N * k + 40: d.line((x + ox, y + oy, x + ox + w, y + oy - l), fill=(int(v + 8), int(v + 2), int(v - 14)), width=3)
    a = np.asarray(im.resize((N, N), Image.LANCZOS)).astype(float) / 255; a *= (.8 + .4 * fbm(3, 4))[..., None]
    return solid(np.clip(.5 + (a - a.mean()) * 1.15, 0, 1))
def stones(count, spread, warm=.03):
    p = R.random((count, 2)) * N; yy, xx = np.mgrid[0:N, 0:N]; d = np.stack([np.hypot((xx - q[0] + N / 2) % N - N / 2, (yy - q[1] + N / 2) % N - N / 2) for q in p]); o = np.sort(d, 0); who = d.argmin(0)
    tone = R.normal(0, .5, count)[who]; edge = np.clip((o[1] - o[0]) / 3.2, 0, 1); q = p[who]; slope = (((yy - q[..., 1] + N / 2) % N - N / 2) + ((xx - q[..., 0] + N / 2) % N - N / 2)) / 9
    g = centred(edge * 1.5 + tone * .5 - slope * .55 + fbm(16, 3) * .5, spread); t = R.normal(0, warm, count)[who]
    return solid(np.stack([g * (1 + t), g, g * (1 - t)], -1))
def wood():
    y = np.arange(N)[:, None]; x = np.arange(N)[None, :]; g = noise(4) * .6 + np.repeat(noise(64)[:, :1], N, 1) * 1.1 + .25 * np.sin((y + 9 * noise(3)) * .55)
    plank = np.minimum(y % 32, 31 - y % 32); g = g - (plank < 1) * 1.5 + np.repeat(R.random(4), 32)[:, None] * .5 + fbm(16, 3) * .5
    return solid(centred(g, .13), np.array([1.04, 1, .94]))
def courses(h, w, spread, mortar, rough):
    yy, xx = np.mgrid[0:N, 0:N]; row = yy // h; x = (xx + (row % 2) * w // 2) % N; col = x // w; fy, fx = yy % h, x % w
    tone = R.normal(0, 1, (N // h + 1, N // w + 1))[row, col]; edge = np.minimum(np.minimum(fy, h - 1 - fy), np.minimum(fx, w - 1 - fx))
    g = tone * .55 + fbm(12, 4) * rough + (fy == 1) * .5 - (fy == h - 1) * .6; g = np.where(edge < 1, mortar, g); g = centred(g, spread); t = tone * .035
    return solid(np.stack([g * (1 + t), g, g * (1 - t)], -1))
def slates():
    h, w = 12, 16; yy, xx = np.mgrid[0:N, 0:N]; row = yy // h; x = (xx + (row % 2) * w // 2) % N; tone = R.normal(0, 1, (N // h + 1, N // w + 1))[row, x // w]
    g = tone * .5 + (yy % h) / h * .9 - (yy % h == h - 1) * 2.4 - (x % w == 0) * 1.2 + fbm(10, 4) * 1.6
    return solid(centred(g, .12))
def metal():
    g = fbm(3, 5) * .5 + np.repeat(noise(8)[:, :1], N, 1) * .12; g = centred(g, .035); d = np.zeros((N, N))
    for y in (6, 121):
        for x in range(8, N, 16): d[y - 1:y + 2, x - 1:x + 2] += .07; d[y + 2, x - 1:x + 3] -= .13; d[y - 1:y + 3, x + 2] -= .1
    d[0] -= .12; d[-1] -= .12
    return solid(np.clip(g + d, 0, 1))
def leaves():
    k = 4; S = N * k; im = canvas(k); d = ImageDraw.Draw(im); d.polygon([(S * .47, S), (S * .54, S), (S * .52, S * .45), (S * .49, S * .45)], fill=(116, 92, 88, 255))
    for a, b in ((.34, .45), (.66, .42), (.42, .33), (.6, .3)): d.line((S * .505, S * .72, S * a, S * b), fill=(104, 82, 78, 255), width=8)
    blobs = [(.5, .3, .25), (.3, .42, .2), (.7, .4, .21), (.4, .2, .17), (.62, .2, .17), (.2, .54, .15), (.81, .53, .15), (.42, .56, .2), (.61, .57, .2), (.5, .43, .24)]
    pts = []
    for bx, by, br in blobs:
        for _ in range(520):
            a, q = random.random() * 6.283, math.sqrt(random.random()); x, y = math.cos(a) * q, math.sin(a) * q; light = .5 - .34 * y - .16 * x + .12 * math.sqrt(max(0, 1 - q * q)) - (by - .35) * .35
            pts.append((random.random() + (1 - q) * .6 - by, bx + x * br * 1.05, by + y * br, light))
    for _, x, y, l in sorted(pts):
        v = max(.12, min(.95, l * .9 + random.gauss(0, .1))) * 255; r = random.uniform(5, 10); X, Y = x * S, y * S; t = random.gauss(0, 7)
        d.ellipse((X - r, Y - r * .7, X + r, Y + r * .7), fill=(int(min(255, v + 6 + t)), int(v), int(max(0, v - 16)), 255))
    return shrink(im)
def pine():
    k = 4; S = N * k; im = canvas(k); d = ImageDraw.Draw(im); d.polygon([(S * .475, S), (S * .525, S), (S * .505, S * .06), (S * .495, S * .06)], fill=(110, 86, 82, 255))
    for i in range(1500):
        q = i / 1500; y = .05 + .85 * (1 - q); w = (y - .02) * .44; tier = .72 + .28 * ((y * 11) % 1); a = random.uniform(-1, 1); x = a * w * tier; droop = abs(a) * .06 + random.uniform(0, .03)
        v = (.62 - .34 * abs(a) * (1 if a > 0 else .55) - .22 * (1 - (y * 11) % 1) + random.gauss(0, .1)) * 255; v = max(26, min(240, v)); X, Y = (.5 + x) * S, (y + droop) * S; l = random.uniform(10, 26)
        d.line((X, Y, X + (l if a > 0 else -l), Y + l * .5), fill=(int(v), int(v), int(v * .94), 255), width=6)
    return shrink(im)
def tuft():
    k = 4; S = N * k; im = canvas(k); d = ImageDraw.Draw(im)
    for i in range(150):
        x = random.gauss(.5, .15); h = random.uniform(.35, .95) * (1 - abs(x - .5) * 1.3); lean = (x - .5) * .7 + random.gauss(0, .1); v = random.uniform(70, 190); X = x * S
        q = [(X + lean * S * t * t, S - h * S * t) for t in np.linspace(0, 1, 7)]
        for j in range(6): c = int(v * (.55 + .13 * j)); d.line((*q[j], *q[j + 1]), fill=(min(255, c + 8), min(255, c + 2), max(0, c - 12), 255), width=max(2, 9 - j))
    return shrink(im)
def puff():
    yy, xx = np.mgrid[0:N, 0:N] / (N - 1) * 2 - 1; r = np.hypot(xx, yy); f = fbm(3, 5); f = (f - f.min()) / (f.max() - f.min()); a = np.clip((1 - r - (1 - f) * .42) * 2.3, 0, 1); a = a * a * (3 - 2 * a)
    return solid(np.clip(.5 - yy * .055 - xx * .02 + (f - .5) * .07, 0, 1), np.array([1, 1.0, 1.0]), a)
def shadow():
    yy, xx = np.mgrid[0:N, 0:N] / (N - 1) * 2 - 1; f = lambda q: (lambda t: t * t * (3 - 2 * t))(np.clip((1 - abs(q)) / .55, 0, 1)); return solid(np.full((N, N), .5), None, f(xx) * f(yy))
def gloss():
    """What shiny paint reflects, sky at the top. The colour multiplies the paint; the alpha is white light added on top."""
    e = 1 - np.arange(N)[:, None] / (N - 1) * 2; tree = .04 + .1 * noise(6)[:1] + .05 * noise(24)[:1]; cloud = fbm(3, 4); step = lambda q: (lambda t: t * t * (3 - 2 * t))(np.clip(q, 0, 1))
    k = step((e - tree + .1) / .24); g = (.36 + .05 * step(-e)) * (1 - k) + (.6 - .1 * np.clip(e, 0, 1)) * k
    a = k * (.1 - .06 * np.clip(e, 0, 1)) * (.6 + .8 * cloud) + .4 * np.exp(-((e - .8) / .09) ** 2) + .1 * np.exp(-((e - .76) / .22) ** 2); return solid(g, None, np.clip(a, .004, 1))
def wheel():
    k = 4; S = N * k; im = canvas(k); d = ImageDraw.Draw(im); c = S / 2; ring = lambda r0, col, w: d.ellipse((c - r0 * c, c - r0 * c, c + r0 * c, c + r0 * c), outline=(col, col, col, 255), width=int(w * c))
    for i in range(12):
        a = i * math.pi / 6; x, y = math.cos(a), math.sin(a); v = int(128 + 26 * (-y - x)); d.line((c, c, c + x * c * .84, c + y * c * .84), fill=(v, v, v, 255), width=int(S * .038))
    ring(.87, 132, .11); ring(.87, 165, .025); ring(.78, 90, .02)
    d.ellipse((c * .78, c * .78, c * 1.22, c * 1.22), fill=(120, 120, 120, 255)); d.ellipse((c * .86, c * .84, c * 1.12, c * 1.1), fill=(190, 190, 190, 255))
    d.pieslice((c * .12, c * .12, c * 1.88, c * 1.88), 60, 120, fill=(118, 118, 118, 255)); d.ellipse((c * .92, c * 1.36, c * 1.08, c * 1.52), fill=(205, 205, 205, 255))
    return shrink(im)
def tyre():
    yy, xx = np.mgrid[0:N, 0:N] / (N - 1) * 2 - 1; r = np.hypot(xx, yy); a = np.arctan2(yy, xx); g = np.where(r > .87, .52 + .16 * np.cos(2 * a + 1.6), .085); g = np.where((r > .955), .3, g)
    return solid(g, None, (r < .985) * 1.0)
def water():
    y = np.arange(N)[:, None] / N * 6.2832; x = np.arange(N)[None, :] / N * 6.2832; w = noise(4) * 5; g = np.sin(y * 9 + w + np.sin(x * 2) * 1.2) * .5 + np.sin(y * 17 + x * 2 + w * 1.7) * .35 + fbm(8, 4) * 1.6
    g = centred(g, .075); return solid(np.clip(g + (g > .63) * .1, 0, 1))
def window():
    yy, xx = np.mgrid[0:N, 0:N] / (N - 1); g = .74 - .5 * yy + .16 * ((xx + yy * .6) % .55 < .16) + .06 * fbm(3, 3); frame = (np.minimum(xx, 1 - xx) < .05) | (np.minimum(yy, 1 - yy) < .05) | (abs(xx - .5) < .022) | (abs(yy - .42) < .022)
    g = np.where((np.minimum(xx, 1 - xx) < .075) | (np.minimum(yy, 1 - yy) < .075), g * .55, g); return solid(np.where(frame, .93, g))

tiles = {
    "plain": solid(np.full((N, N), .5)), "grass": grass(), "ballast": stones(330, .15), "wood": wood(), "brick": courses(8, 21, .1, -1.6, 1.4), "stone": courses(21, 42, .1, -1.9, 2.2), "slate": slates(), "metal": metal(),
    "leaf": leaves(), "pine": pine(), "puff": puff(), "shadow": shadow(), "water": water(), "grain": solid(centred(fbm(24, 3) + noise(64) * .5 + fbm(3, 2) * .6, .055)), "tuft": tuft(), "window": window(), "gloss": gloss(), "wheel": wheel(), "tyre": tyre()}
out = Path(__file__).parent.parent / "gfx" / "surface"; out.mkdir(exist_ok=True)
for name, t in tiles.items():
    if name in ("plain", "grass", "ballast", "wood", "brick", "stone", "slate", "metal", "water", "grain", "window"): t = t[..., :3]
    Image.fromarray((np.clip(t, 0, 1) * 255 + .5).astype(np.uint8)).save(out / f"{name}.png", optimize=True)
