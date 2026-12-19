#!/usr/bin/env python3
"""blur_sim.py - does the mod's ConsoleBlur pass reproduce the console's blurred copy of the scene?

The mod's pass (ConsoleBlurPass in src/ui/overlay.cpp) reduces the game's blurred copy of the scene to 144
rows with 8x8 bilinear reads weighted by a gaussian of sigma 0.7 of a texel of the small copy. This script
does the same arithmetic on the console's own sharp scene from a captured frame and compares the result with
the console's blurred copy of the same frame (root mean square, levels of 255).

It imitates what the PC game hands to the pass: its own blurred copy is 0.35 of the scene's size (448x252
for a 1280-wide scene, 672x378 for 1920) after a weak 3-tap filter. Result quoted in the documents
(docs/technical/05-fixes-graphics.md, 13.7): 2.3 to 2.8 of 255 through the mod's pass, against 6.3 to 8.5
for the PC copy as it is.

This is arithmetic on pictures, not the shader: the pass itself was only seen working in the game by the
project owner. The game's own reduction is taken as a bilinear resample, which is an assumption.

Usage:  python3 blur_sim.py TEX_DIR [--scene 8130] [--blurred 8122]
TEX_DIR is the folder of PNGs written by dump_frame_rd.py. Needs numpy and Pillow.
License: MIT.
"""
import os
import sys

import numpy as np
from PIL import Image


def opt(argv, name, default):
    return argv[argv.index(name) + 1] if name in argv else default


def box(a, n):
    h, w, c = a.shape
    return a.reshape(h // n, n, w // n, n, c).mean(axis=(1, 3))


def bilinear(img, u, v):
    """Direct3D bilinear read with clamping; u, v are 0..1."""
    h, w, _ = img.shape
    fx = u * w - 0.5
    fy = v * h - 0.5
    x0 = np.floor(fx).astype(int)
    y0 = np.floor(fy).astype(int)
    ax = (fx - x0)[..., None]
    ay = (fy - y0)[..., None]

    def at(x, y):
        return img[np.clip(y, 0, h - 1), np.clip(x, 0, w - 1)]

    return (at(x0, y0) * (1 - ax) + at(x0 + 1, y0) * ax) * (1 - ay) + (at(x0, y0 + 1) * (1 - ax) + at(x0 + 1, y0 + 1) * ax) * ay


def centres(w, h):
    yy, xx = np.mgrid[0:h, 0:w]
    return (xx + 0.5) / w, (yy + 0.5) / h


def resample(img, w, h):
    return bilinear(img, *centres(w, h))


def tap3(a, wt=0.107):
    """The game's own blur: 3 taps of sigma 0.5 in each direction (FUN_006E9AD0)."""
    p = np.pad(a, ((0, 0), (1, 1), (0, 0)), mode="edge")
    a = wt * p[:, :-2] + (1 - 2 * wt) * p[:, 1:-1] + wt * p[:, 2:]
    p = np.pad(a, ((1, 1), (0, 0), (0, 0)), mode="edge")
    return wt * p[:-2] + (1 - 2 * wt) * p[1:-1] + wt * p[2:]


def mod_pass(src, w=256, h=144, sigma=0.7):
    """The arithmetic of kConsoleBlurSource: 8x8 bilinear reads, 0.375 of an output texel apart."""
    u, v = centres(w, h)
    out = np.zeros((h, w, 3))
    total = 0.0
    for y in range(8):
        for x in range(8):
            ox = (x - 3.5) * 0.375
            oy = (y - 3.5) * 0.375
            wgt = np.exp(-(ox * ox + oy * oy) / (2 * sigma * sigma))
            out += bilinear(src, u + ox / w, v + oy / h) * wgt
            total += wgt
    return out / total


def grow(mask, steps):
    """Widen a mask by `steps` texels (up, down, left, right each step)."""
    m = mask.copy()
    for _ in range(steps):
        n = m.copy()
        n[1:] |= m[:-1]
        n[:-1] |= m[1:]
        n[:, 1:] |= m[:, :-1]
        n[:, :-1] |= m[:, 1:]
        m = n
    return m


def main(argv):
    if len(argv) < 2 or argv[1].startswith("--"):
        print(__doc__)
        return 2

    def load(name, default):
        return np.asarray(Image.open(os.path.join(argv[1], opt(argv, "--" + name, default) + ".png")).convert("RGB")).astype(np.float64) / 255

    sc, bl = load("scene", "8130"), load("blurred", "8122")       # 2048x1152 and 512x288: the emulator runs at 2x
    ref = box(bl, 2)                                              # the console's 256x144
    # Keep away from clipped highlights: the PNGs are HDR textures cut at 1.
    clipped = (box(sc, 8).max(axis=2) >= 0.97) | (ref.max(axis=2) >= 0.97)
    m = ~grow(clipped, 4)
    m[:4] = m[-4:] = False
    m[:, :4] = m[:, -4:] = False

    def err(a):
        return np.sqrt(((a - ref)[m] ** 2).mean()) * 255

    print("share of texels compared: %.2f" % m.mean())
    print("no blur at all (the sharp scene read at the 256x144 centres): %.2f" % err(resample(sc, 256, 144)))
    for name, (w, h) in (("the PC copy of a 1280-wide scene, 448x252", (448, 252)), ("of a 1920-wide scene, 672x378", (672, 378)),
                         ("of a 2048-wide scene, 717x403", (717, 403))):
        src = tap3(resample(box(sc, 2), w, h))
        print("%s: as the game shows it %.2f, through the mod's pass %.2f" % (name, err(resample(src, 256, 144)), err(mod_pass(src))))
    print("the mod's pass straight from the 2048-wide sharp scene: %.2f" % err(mod_pass(sc)))
    src = tap3(resample(box(sc, 2), 717, 403))
    for sigma in (0.5, 0.6, 0.7, 0.8, 0.9):
        print("  sigma %.1f from the 717x403 copy: %.2f" % (sigma, err(mod_pass(src, sigma=sigma))))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
