#!/usr/bin/env python3
"""composite_check.py - evaluates the Xbox 360 composite formula on the textures of a captured frame and
compares the result with the frame's own final picture.

The formula was read from the console's composite shader (tools/xenosdis.py, compiled.pkg at 7E40h;
docs/technical/09-xbox-360-comparison.md, section 14.3):

  t   = curve + (1 - curve) * soft
  mix = lerp(scene, blurred, t)
  c   = saturate((mix * key / lum + bloom * force - k) * (1 - 2k))
  out = lerp(c, dot(c, (0.30, 0.59, 0.11)), chroma) + offset

Input: the folder of PNG textures written by dump_frame_rd.py from a RenderDoc capture of the console
version running in an emulator at twice the console's resolution. The texture numbers are those of the
project's capture and are given as options for another one:
  --scene 8130   the sharp scene             --blurred 8122   the blurred copy of the scene
  --bloom 8123   the bloom                   --curve 8124     the 256x32 depth-of-field curve
  --lum 8125     the 1x1 average luminance   --mask 2165      the mask whose green channel is the 8-bit depth
  --final 2175   the frame's final picture
The parameters of the frame (--key 0.24 --force 0.8 --k 0.05 --chroma 0.5 --offset 0.04,0,0.02 --soft 0.3)
are those of the captured frame: they stand in its constant buffer next to the luminance weights
(rdc_lz4.c finds it; dump_post_rd.py writes the same buffer out).

The final picture of that dump has red and blue exchanged relative to the float textures (why was not
established), so the comparison exchanges them back; --no-swap turns that off. Without the exchange the same
formula is off by about 20 levels with opposite signs in red and blue, which is how the exchange was found.

The figure quoted in the documents comes from this script: a median of 1.2 and a mean of 3.8 levels of 255
over the frame, a median of 0.5 in flat areas; without the soft focus 2.3 / 5.7; with the blurred copy and
the bloom exchanged 16 / 19.

Usage:  python3 composite_check.py TEX_DIR [options]
Needs numpy and Pillow. The capture and its textures are not part of this repository.
License: MIT.
"""
import os
import sys

import numpy as np
from PIL import Image


def opt(argv, name, default):
    return argv[argv.index(name) + 1] if name in argv else default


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


def main(argv):
    if len(argv) < 2 or argv[1].startswith("--"):
        print(__doc__)
        return 2
    base = argv[1]

    def load(name, default):
        path = os.path.join(base, opt(argv, "--" + name, default) + ".png")
        return np.asarray(Image.open(path).convert("RGBA")).astype(np.float64) / 255

    scene, blurred, bloom = load("scene", "8130"), load("blurred", "8122"), load("bloom", "8123")
    curve, mask, final = load("curve", "8124"), load("mask", "2165"), load("final", "2175")
    lum = load("lum", "8125")[0, 0, 0]
    key, force, k = float(opt(argv, "--key", 0.24)), float(opt(argv, "--force", 0.8)), float(opt(argv, "--k", 0.05))
    chroma, soft0 = float(opt(argv, "--chroma", 0.5)), float(opt(argv, "--soft", 0.3))
    offset = np.array([float(x) for x in str(opt(argv, "--offset", "0.04,0,0.02")).split(",")])

    # Everything is compared at the console's own 1024x576, at pixel centres.
    H, W = 576, 1024
    yy, xx = np.mgrid[0:H, 0:W]
    u = (xx + 0.5) / W
    v = (yy + 0.5) / H
    sc, bl, bm, mk = bilinear(scene, u, v), bilinear(blurred, u, v), bilinear(bloom, u, v), bilinear(mask, u, v)
    cv = bilinear(curve, mk[..., 1], np.full_like(u, 0.5))[..., 3:4]
    out = bilinear(final, u, v)[..., :3]
    if "--no-swap" not in argv:
        out = out[..., ::-1]

    def composite(soft, exchanged=False):
        t = cv + (1 - cv) * soft
        a, b = (bl, bm) if not exchanged else (bm, bl)
        mix = sc[..., :3] + (a[..., :3] - sc[..., :3]) * t
        c = np.clip((mix * key / lum + b[..., :3] * force - k) * (1 - 2 * k), 0, 1)
        y = (c * np.array([0.30, 0.59, 0.11])).sum(axis=2, keepdims=True)
        return np.clip(c + (y - c) * chroma + offset, 0, 1)

    # The PNGs are HDR textures cut at 1: a pixel with a clipped input cannot be checked.
    ok = (sc[..., :3].max(axis=2) < 0.97) & (bl[..., :3].max(axis=2) < 0.97) & (bm[..., :3].max(axis=2) < 0.97)
    gy, gx = np.gradient(sc[..., :3].mean(axis=2))
    flat = (np.hypot(gx, gy) < 0.004) & ok
    flat[:16] = flat[-16:] = False
    flat[:, :16] = flat[:, -16:] = False
    print("average luminance %.4f; pixels without a clipped input: %.0f%%; flat areas: %.0f%% of the frame" % (lum, ok.mean() * 100, flat.mean() * 100))
    print("difference from the frame's final picture, in levels of 255:")
    for label, kw in (("the formula", dict(soft=soft0)), ("without the soft focus", dict(soft=0.0)),
                      ("blurred copy and bloom exchanged", dict(soft=soft0, exchanged=True))):
        p = composite(**kw)
        e = np.abs(p - out) * 255
        print("  %-34s mean %5.2f, median %5.2f, 90%% of pixels within %5.2f; flat areas: mean %5.2f, median %5.2f; signed by channel %s"
              % (label, e[ok].mean(), np.median(e[ok]), np.percentile(e[ok], 90), e[flat].mean(), np.median(e[flat]),
                 np.round(((p - out)[ok] * 255).mean(axis=0), 1)))
    print("by soft focus (the frame does not pin this value: the error keeps falling):")
    for s in (0.0, 0.1, 0.2, 0.24, 0.3, 0.4, 0.5):
        print("  soft %.2f: mean %.2f" % (s, (np.abs(composite(s) - out) * 255)[ok].mean()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
