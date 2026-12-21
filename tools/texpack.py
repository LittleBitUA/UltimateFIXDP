#!/usr/bin/env python3
"""texpack.py: builds a texture pack for the mod out of the game's own textures, enlarged by a neural upscaler.

    python3 tools/texpack.py build --packs DIR --model MODEL.onnx --out MODFOLDER [--scale 2] [--only BG,CHARA]
                                   [--match TEXT[,TEXT]] [--limit N] [--max-side 2048] [--min-side 32] [--name "HD textures"]
                                   [--ui] [--providers NAME,NAME] [--again]
    python3 tools/texpack.py sheet --packs DIR --model MODEL.onnx --out SHEET.png --pick HASH[,HASH...] [--scale 2]

DIR is the folder of `*.XPC` packs that dpserial.py extracted from your own copy of the game (`extract-all DIR --ext XPC`).
`build` writes MODFOLDER/textures/<hash>.dds for every texture it enlarged, MODFOLDER/mod.ini and MODFOLDER/readme.txt (the list); put
the folder into UltimateFix\\mods and switch it on in the F10 menu. `sheet` writes one picture that shows chosen textures
before and after, for judging a model by eye. Nothing of the game is in this repository, and a pack built with this tool is
made of the game's pictures: whether and how to share one is for you to decide.

Needs Pillow 11.2 or newer (it writes DXT), numpy and onnxruntime. The model is any super-resolution network saved as ONNX
that takes one picture as 1x3xHxW floats in 0..1 and gives it back four times larger; one with a fixed input size (128x128 is
common) is fed in tiles. No model comes with the mod. Real-ESRGAN's published models work.

What is done to each texture, and why:
  - Textures are told apart by the hash the mod looks replacements up by (xpc.py), so the same picture used in fifty places
    is enlarged once.
  - The colour under fully transparent pixels is filled in from the visible pixels next to them before enlarging, when that
    colour is one flat filler. A cut-out texture (hair, leaves, wires) keeps black or some other colour there, and a network
    that sees it paints a dark rim. Where the hidden colour is a picture of its own (the fourth channel is then a mask of
    something else, not transparency), nothing is filled in.
  - The picture is padded by wrapping round (walls, ground, cloth repeat) or by repeating its edge (interface pictures), so
    the network does not invent a border at the edge.
  - The network enlarges four times; the result is then reduced to the scale asked for (2 by default), which keeps it sharper
    than a network that enlarges two times.
  - The large-scale colour of the original is put back: networks shift tones a little, and the game's look depends on them.
  - Transparency is enlarged by ordinary resampling, not by the network.
  - Normal maps (the game names them NAME_N; also anything mostly blue) are left as the game has them: they hold
    directions, not colours, and one only resampled larger shows what the video card's own filtering shows, for four times
    the memory.
  - Left out as well: cube maps, textures that are not DXT-compressed (a handful of gradients and tables that compression
    would spoil), and, unless --ui is given, the interface (the groups MENU, PROFILE and the like, and every texture whose
    sides are not powers of two: those are the interface's atlases). Whether the game lays its interface out by a texture's
    own size has not been checked, so an enlarged interface picture may come out twice as large on screen.
  - The result is written in the original's kind of compression (DXT1 without transparency, DXT5 with it) with every
    smaller level, averaged by transparency. The mod (0.8.32 and later) loads a replacement with the levels its file has; an
    earlier version gave it only as many as the game's own file had, which for most world textures is one.

Memory: a texture twice as large takes four times the memory, and the game is a 32-bit program. Build a pack for one group
at a time (--only, --match) and try it in the game before enlarging everything.

Time: the network runs on the processor by default. Real-ESRGAN's small "general x4v3" model takes about 0.2 s for a tile of
128x128 on a recent laptop, the large "x4plus" about fifteen times that. --providers names onnxruntime's execution providers
to try first (DmlExecutionProvider or CUDAExecutionProvider with a video card, when your onnxruntime has them).
"""
import argparse, io, os, struct, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xpc  # noqa: E402

UI_GROUPS = {"MENU", "PROFILE", "CLEAR", "TITLE", "CREDIT", "MESSAGE", "COCKPIT", "SCENE", "FONT"}


def group_of(pack):
    parts = pack.replace("\\", "/").split("/")
    for p in parts[:-1]:
        if p not in ("UPDATA", ""):
            return p.lstrip("_") if p.startswith("_") and len(p) == 3 else p
    return "?"


def collect(root, only=None, match=None):
    """Every unique texture under root: hash -> (name, pack, slot, group); the first place a texture is seen names it."""
    seen = {}
    for folder, dirs, files in sorted(os.walk(root)):
        dirs.sort()
        for fn in sorted(files):
            if not fn.upper().endswith(".XPC"):
                continue
            p = os.path.join(folder, fn)
            rel = os.path.relpath(p, root)
            g = group_of(rel)
            if only and g not in only:
                continue
            if match and not any(m in rel.replace(os.sep, "/").lower() for m in match):
                continue
            try:
                for slot, name, dds in xpc.textures(p):
                    h = xpc.sfh(dds)
                    if h not in seen:
                        seen[h] = (name, rel, slot, g, p)
            except ValueError:
                continue
    return seen


def load_texture(path, slot):
    for i, name, dds in xpc.textures(path):
        if i == slot:
            return dds
    return None


class Upscaler:
    def __init__(self, model, providers=None):
        import numpy as np
        import onnxruntime as ort
        self.np = np
        opts = ort.SessionOptions()
        opts.log_severity_level = 3
        have = ort.get_available_providers()
        want = [p.strip() for p in (providers or "").split(",") if p.strip()]
        for p in want:
            if p not in have:
                print("%s is not in this onnxruntime (it has: %s)" % (p, ", ".join(have)))
        use = [p for p in want if p in have] + ["CPUExecutionProvider"]
        self.s = ort.InferenceSession(model, sess_options=opts, providers=use)
        i = self.s.get_inputs()[0]
        self.name = i.name
        shape = i.shape
        self.tile = shape[2] if isinstance(shape[2], int) else 128
        self.fixed = isinstance(shape[2], int)

    def x4(self, rgb, wrap):
        """rgb: HxWx3 float32 0..1. Returns 4H x 4W x 3."""
        np = self.np
        h, w, _ = rgb.shape
        t, ov = self.tile, 12
        step = t - 2 * ov
        ny, nx = -(-h // step), -(-w // step)
        ph, pw = ny * step + 2 * ov, nx * step + 2 * ov
        mode = "wrap" if wrap else "edge"
        pad = np.pad(rgb, ((ov, ph - h - ov), (ov, pw - w - ov), (0, 0)), mode=mode)
        out = np.zeros((ny * step * 4, nx * step * 4, 3), np.float32)
        for j in range(ny):
            for i in range(nx):
                tile = pad[j * step:j * step + t, i * step:i * step + t]
                x = np.ascontiguousarray(tile.transpose(2, 0, 1)[None])
                y = self.s.run(None, {self.name: x})[0][0].transpose(1, 2, 0)
                out[j * step * 4:(j + 1) * step * 4, i * step * 4:(i + 1) * step * 4] = y[ov * 4:(t - ov) * 4, ov * 4:(t - ov) * 4]
        return np.clip(out[:h * 4, :w * 4], 0.0, 1.0)


def fill_under_transparent(rgb, alpha, np, rounds=24):
    """Visible colour spreads into fully transparent pixels, a pixel a round. Only when the hidden colour is one flat filler:
    a hidden picture means the fourth channel is not transparency, and that picture is kept."""
    known = alpha > 0.02
    if known.all() or not known.any():
        return rgb
    if float(rgb[~known].std(axis=0).max()) > 0.04:
        return rgb
    rgb = rgb.copy()
    for _ in range(rounds):
        if known.all():
            break
        acc = np.zeros_like(rgb)
        cnt = np.zeros(known.shape, np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            k = np.roll(known, (dy, dx), (0, 1))
            acc += np.roll(rgb, (dy, dx), (0, 1)) * k[..., None]
            cnt += k
        new = (~known) & (cnt > 0)
        rgb[new] = acc[new] / cnt[new][..., None]
        known = known | new
    if not known.all():  # far from anything visible: the mean visible colour
        rgb[~known] = rgb[known].mean(axis=0)
    return rgb


def resize(arr, size, np, wrap=False):
    """HxWxC float array to (w, h) with Lanczos, channel by channel."""
    from PIL import Image
    chans = []
    for c in range(arr.shape[2]):
        im = Image.fromarray(np.ascontiguousarray(arr[..., c], np.float32)).resize(size, Image.LANCZOS)
        chans.append(np.asarray(im, np.float32))
    return np.stack(chans, axis=2)


def looks_like_normal_map(rgb, np):
    m = rgb.reshape(-1, 3).mean(axis=0)
    return m[2] > 0.78 and 0.40 < m[0] < 0.60 and 0.40 < m[1] < 0.60


def is_normal_map(dds, name, np):
    """The game names its normal maps NAME_N; a picture that is mostly the blue of a flat normal counts as one too."""
    from PIL import Image
    if name.upper().split(".")[0].endswith("_N"):
        return True
    try:
        im = Image.open(io.BytesIO(dds))
        im.draft("RGB", (64, 64))
        return looks_like_normal_map(np.asarray(im.convert("RGB").resize((64, 64)), np.float32) / 255.0, np)
    except Exception:
        return False


def enlarge(dds, up, scale, wrap, name=""):
    """Returns (RGBA uint8 array, had transparency, how it was made) or None when the picture cannot be read."""
    from PIL import Image
    np = up.np
    try:
        im = Image.open(io.BytesIO(dds))
        im.load()
    except Exception:
        return None
    rgba = np.asarray(im.convert("RGBA"), np.float32) / 255.0
    rgb, alpha = rgba[..., :3], rgba[..., 3]
    has_alpha = bool((alpha < 0.996).any())
    h, w = alpha.shape
    size = (w * scale, h * scale)
    src = fill_under_transparent(rgb, alpha, np) if has_alpha else rgb
    big4 = up.x4(src.astype(np.float32), wrap)
    big = resize(big4, size, np) if scale != 4 else big4
    # the original's large-scale colour back: what the result lost or gained when seen at the original's size
    low = resize(big, (w, h), np)
    big = np.clip(big + resize(src - low, size, np), 0.0, 1.0)  # Lanczos overshoots at hard edges; unclipped, a byte wraps round
    how = "network, filled under transparency" if src is not rgb else "network"
    a = resize(alpha[..., None], size, np)[..., 0] if has_alpha else np.ones((h * scale, w * scale), np.float32)
    out = np.concatenate([big, np.clip(a, 0.0, 1.0)[..., None]], axis=2)
    return (out * 255.0 + 0.5).astype(np.uint8), has_alpha, how


def mip_chain(rgba, np):
    """Every level down to 1x1; colour averaged by transparency."""
    levels = [rgba]
    cur = rgba.astype(np.float32)
    while cur.shape[0] > 1 or cur.shape[1] > 1:
        h, w = cur.shape[:2]
        if h > 1 and h % 2:
            cur = cur[:h - 1]
        if w > 1 and w % 2:
            cur = cur[:, :w - 1]
        fy, fx = (2 if cur.shape[0] > 1 else 1), (2 if cur.shape[1] > 1 else 1)
        b = cur.reshape(cur.shape[0] // fy, fy, cur.shape[1] // fx, fx, 4)
        a = b[..., 3:4]
        wsum = a.sum(axis=(1, 3))
        col = (b[..., :3] * a).sum(axis=(1, 3)) / np.maximum(wsum, 1e-6)
        plain = b[..., :3].mean(axis=(1, 3))
        col = np.where(wsum > 1e-3, col, plain)
        cur = np.concatenate([col, a.mean(axis=(1, 3))], axis=2)
        levels.append((cur + 0.5).astype(np.uint8))
    return levels


def write_dds(levels, has_alpha):
    """A DDS file (DXT1 or DXT5) with the given levels. Pillow packs each level; the header is written here."""
    import numpy as np
    from PIL import Image
    fmt = "DXT5" if has_alpha else "DXT1"
    body = b""
    first = 0
    for lv in levels:
        im = Image.fromarray(np.ascontiguousarray(lv))
        b = io.BytesIO()
        (im if has_alpha else im.convert("RGB")).save(b, "DDS", pixel_format=fmt)
        data = b.getvalue()[128:]
        if not first:
            first = len(data)
        body += data
    h, w = levels[0].shape[:2]
    flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000 | 0x20000  # caps, height, width, pixel format, linear size, mip count
    head = struct.pack("<4sIIIIIII", b"DDS ", 124, flags, h, w, first, 0, len(levels)) + b"\0" * 44
    head += struct.pack("<II4sIIIII", 32, 0x4, fmt.encode(), 0, 0, 0, 0, 0)
    head += struct.pack("<IIIII", 0x1000 | 0x8 | 0x400000, 0, 0, 0, 0)
    assert len(head) == 128
    return head + body


def cmd_build(a):
    import numpy as np
    only = set(x.strip().upper() for x in a.only.split(",")) if a.only else None
    match = [m.strip().lower() for m in a.match.split(",") if m.strip()] if a.match else None
    seen = collect(a.packs, only, match)
    print("%d different textures" % len(seen))
    up = Upscaler(a.model, a.providers)
    out = os.path.join(a.out, "textures")
    os.makedirs(out, exist_ok=True)
    done = 0
    left = {}  # why -> how many
    t0 = time.time()
    before = after = 0
    # a run that was stopped is carried on: what is already written keeps its line of the list
    # The list is readme.txt: the mod's check of a mod folder allows only game data, pictures and texts, and takes a
    # readme.txt for a description, not for a game file.
    listed = {}
    mpath = os.path.join(a.out, "readme.txt")
    if os.path.exists(mpath) and not a.again:
        for line in open(mpath, encoding="utf-8"):
            if len(line) > 9 and line[8] == "\t":
                listed[line[:8]] = line
    with open(mpath, "w", encoding="utf-8") as man:
        man.write("%s\nBuilt by tools/texpack.py of UltimateFIXDP from the game's own textures, enlarged %d times.\n\n" % (a.name, a.scale))
        man.write("hash\tname\tpack\tfrom\tto\tformat\thow\n")
        for h in sorted(seen):
            if a.limit and done >= a.limit:
                break
            name, rel, slot, g, path = seen[h]
            dds = load_texture(path, slot)
            info = xpc.dds_info(dds) if dds else None
            why = None
            if not info:
                why = "not a DDS the tool reads"
            elif "cube" in info[2]:
                why = "cube map"
            elif not info[2].startswith("DXT"):
                why = "not DXT-compressed"
            elif min(info[0], info[1]) < a.min_side:
                why = "smaller than --min-side"
            elif max(info[0], info[1]) * a.scale > a.max_side:
                why = "would be over --max-side"
            elif not a.ui and (g in UI_GROUPS or info[0] & (info[0] - 1) or info[1] & (info[1] - 1)):
                why = "interface (give --ui to take it)"
            elif is_normal_map(dds, name, np):
                why = "normal map"
            if why:
                left[why] = left.get(why, 0) + 1
                continue
            target = os.path.join(out, "%08x.dds" % h)
            if os.path.exists(target) and not a.again:
                man.write(listed.get("%08x" % h, "%08x\t%s\t%s\t%dx%d\t?\t?\twritten by an earlier run\n" % (h, name, rel, info[0], info[1])))
                done += 1
                continue
            r = enlarge(dds, up, a.scale, g not in UI_GROUPS, name)
            if not r:
                left["could not be read"] = left.get("could not be read", 0) + 1
                continue
            rgba, has_alpha, how = r
            data = write_dds(mip_chain(rgba, np), has_alpha)
            with open(target + ".part", "wb") as f:  # a stopped run leaves no half-written texture under its final name
                f.write(data)
            os.replace(target + ".part", target)
            before += len(dds)
            after += len(data)

            man.write("%08x\t%s\t%s\t%dx%d\t%dx%d\t%s\t%s\n" % (h, name, rel, info[0], info[1], info[0] * a.scale, info[1] * a.scale, "DXT5" if has_alpha else "DXT1", how))
            man.flush()
            done += 1
            if done % 20 == 0:
                print("  %d done, %.0f s" % (done, time.time() - t0), flush=True)
    with open(os.path.join(a.out, "mod.ini"), "w", encoding="utf-8") as f:
        f.write("Name=%s\nVersion=1.0\nDescription=The game's own textures enlarged %d times by a neural upscaler (%d textures).\n" % (a.name, a.scale, done))
    print("%d textures in the pack, %.0f s; written this run: %.1f MB of originals -> %.1f MB" % (done, time.time() - t0, before / 1048576.0, after / 1048576.0))
    for why in sorted(left, key=lambda k: -left[k]):
        print("  left as the game has them: %d, %s" % (left[why], why))


def cmd_sheet(a):
    import numpy as np
    from PIL import Image, ImageDraw
    want = [int(x, 16) for x in a.pick.split(",") if x.strip()]
    seen = collect(a.packs)
    up = Upscaler(a.model, a.providers)
    rows = []
    for h in want:
        if h not in seen:
            print("%08x: not in the packs" % h)
            continue
        name, rel, slot, g, path = seen[h]
        dds = load_texture(path, slot)
        if is_normal_map(dds, name, np):
            print("%08x %s: a normal map, left as the game has it" % (h, name))
            continue
        r = enlarge(dds, up, a.scale, g not in UI_GROUPS, name)
        if not r:
            continue
        rgba, has_alpha, how = r
        # what the game would show: packed to DXT and unpacked again
        packed = Image.open(io.BytesIO(write_dds([rgba], has_alpha))).convert("RGBA")
        orig = Image.open(io.BytesIO(dds)).convert("RGBA")
        rows.append((h, name, rel, orig, packed, how))
        print("%08x %s: %dx%d -> %dx%d, %s" % (h, name, orig.width, orig.height, packed.width, packed.height, how))
    if not rows:
        return
    cell = a.cell
    sheet = Image.new("RGB", (cell * 2 + 30, (cell + 34) * len(rows) + 10), (40, 40, 44))
    d = ImageDraw.Draw(sheet)
    for i, (h, name, rel, orig, packed, how) in enumerate(rows):
        y = 10 + i * (cell + 34)
        # the same part of both, shown at the same size: the original enlarged without smoothing, so its real pixels are seen
        cw = min(orig.width, max(32, cell // (a.scale * a.zoom)))
        ch = min(orig.height, cw)
        ox, oy = (orig.width - cw) // 2, (orig.height - ch) // 2
        bg = Image.new("RGBA", (cell, cell), (90, 90, 96, 255))
        left = orig.crop((ox, oy, ox + cw, oy + ch)).resize((cell, cell), Image.NEAREST)
        right = packed.crop((ox * a.scale, oy * a.scale, (ox + cw) * a.scale, (oy + ch) * a.scale)).resize((cell, cell), Image.LANCZOS)
        sheet.paste(Image.alpha_composite(bg, left).convert("RGB"), (10, y + 24))
        sheet.paste(Image.alpha_composite(bg, right).convert("RGB"), (20 + cell, y + 24))
        d.text((10, y + 4), "%08x  %s  %dx%d  (%s)" % (h, name, orig.width, orig.height, rel), fill=(230, 230, 230))
        d.text((20 + cell, y + 4), "x%d, %s" % (a.scale, how), fill=(230, 230, 230))
    sheet.save(a.out)
    print("sheet: %s" % a.out)


def main():
    ap = argparse.ArgumentParser(description="Texture packs for the mod from the game's own textures.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("build", "sheet"):
        p = sub.add_parser(name)
        p.add_argument("--packs", required=True)
        p.add_argument("--model", required=True)
        p.add_argument("--out", required=True)
        p.add_argument("--scale", type=int, default=2, choices=(2, 4))
        p.add_argument("--providers", help="onnxruntime execution providers to try before the processor, comma-separated")
        if name == "build":
            p.add_argument("--only")
            p.add_argument("--match", help="only packs whose path holds one of these texts, comma-separated (BG/00/00/FIELD.XPC or CHARA/01_PL,CHARA/02_NM)")
            p.add_argument("--limit", type=int, default=0)
            p.add_argument("--max-side", type=int, default=2048)
            p.add_argument("--min-side", type=int, default=32)
            p.add_argument("--name", default="HD textures")
            p.add_argument("--again", action="store_true", help="enlarge again what the output folder already has")
            p.add_argument("--ui", action="store_true", help="take the interface's textures too (untested in the game)")
        else:
            p.add_argument("--pick", required=True)
            p.add_argument("--cell", type=int, default=512)
            p.add_argument("--zoom", type=int, default=1, help="2 or 4 shows a smaller part of each texture, larger")
    a = ap.parse_args()
    (cmd_build if a.cmd == "build" else cmd_sheet)(a)


if __name__ == "__main__":
    main()
