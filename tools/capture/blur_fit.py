#!/usr/bin/env python3
"""blur_fit.py - which filter turns the console's sharp scene into its blurred copy?

Both textures come from one captured frame of the Xbox 360 version (an emulator at twice the console's
resolution): the sharp scene, 2048x1152, and the blurred copy the composite mixes in, 512x288 (the console's
own are 1024x576 and 256x144). The script reduces the sharp scene with candidate filters and prints how far
each result is from the real blurred copy (root mean square, levels of 255).

What it showed (docs/technical/09-xbox-360-comparison.md, section 14.4): the best fit is a plain average
down to the small size followed by three taps of about 0.19 / 0.62 / 0.19 a texel apart (2.8 of 255). The
filter is weak; the console's blur comes from the size of the copy, 256x144, not from the filter.

Usage:  python3 blur_fit.py TEX_DIR [--scene 8130] [--blurred 8122]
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


def conv(a, k, axis):
    r = len(k) // 2
    pad = [(0, 0)] * 3
    pad[axis] = (r, r)
    p = np.pad(a, pad, mode="edge")
    n = a.shape[axis]

    def cut(i):
        return tuple(slice(i, i + n) if ax == axis else slice(None) for ax in range(3))

    return sum(k[i] * p[cut(i)] for i in range(len(k)))


def gauss(sigma):
    r = int(max(2, sigma * 4))
    x = np.arange(-r, r + 1)
    k = np.exp(-x * x / (2 * sigma * sigma))
    return k / k.sum()


def main(argv):
    if len(argv) < 2 or argv[1].startswith("--"):
        print(__doc__)
        return 2

    def load(name, default):
        return np.asarray(Image.open(os.path.join(argv[1], opt(argv, "--" + name, default) + ".png")).convert("RGB")).astype(np.float64) / 255

    sc, bl = load("scene", "8130"), load("blurred", "8122")
    small = box(sc, sc.shape[0] // bl.shape[0])          # the sharp scene at the size of the blurred copy
    # Compare only where neither picture is clipped (the PNGs are HDR textures cut at 1) and nothing clipped is near.
    m = np.zeros(small.shape[:2], bool)
    m[16:-16, 16:-16] = ((small.max(axis=2) < 0.97) & (bl.max(axis=2) < 0.97))[16:-16, 16:-16]
    clipped = (small.max(axis=2) >= 0.97).astype(float)[:, :, None]
    m &= conv(conv(clipped, np.ones(17) / 17, 0), np.ones(17) / 17, 1)[:, :, 0] < 0.001

    def err(g):
        return np.sqrt(((g - bl)[m] ** 2).mean()) * 255

    print("share of the picture compared: %.2f" % m.mean())
    print("A: a gaussian, sigma in console texels")
    for sigma in (0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 1.2):
        k = gauss(sigma * 2)
        print("  sigma %.2f -> %.2f" % (sigma, err(conv(conv(small, k, 1), k, 0))))
    print("B: a plain average down to the console's size, then 3 taps one console texel apart with side weight w")
    for w in (0.0, 0.05, 0.107, 0.15, 0.2, 0.25, 0.3, 1 / 3):
        k = np.array([w, 0, 1 - 2 * w, 0, w])
        print("  w %.3f -> %.2f" % (w, err(conv(conv(small, k, 1), k, 0))))
    print("C: 5 taps one console texel apart, gaussian weights of sigma s")
    for s in (0.5, 0.7, 0.85, 1.0, 1.2, 1.5):
        x = np.array([-2, -1, 0, 1, 2])
        kk = np.exp(-x * x / (2 * s * s))
        kk /= kk.sum()
        k = np.zeros(9)
        k[::2] = kk
        print("  s %.2f -> %.2f" % (s, err(conv(conv(small, k, 1), k, 0))))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
