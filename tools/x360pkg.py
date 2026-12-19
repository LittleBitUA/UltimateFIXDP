#!/usr/bin/env python3
"""x360pkg.py - looks into the .pkg files of the Xbox 360 version of Deadly Premonition and compares
them with the PC version's data.

On the console disc a .pkg is not one format: each file is simply a row of the game's ordinary resources.
What this tool knows (docs/technical/09-xbox-360-comparison.md, section 14.1):

  event.pkg     PROJECT.DPB ('6BPD') followed by every event script ('6BSD', see dsb.py), back to back,
                each padded with zeros to a multiple of 4. Little-endian, the same bytes as on PC.
  effect.pkg,   packed blobs, each: 'XZP1', u32 distance to the next blob (the header and the data,
  light.pkg     rounded up to 16), u32 packed size, u32 unpacked size, then a zlib stream.
                The same wrapper as inside the PC archives (dpserial.py). The blobs carry no names;
                unpacked they start with 'XPC2' (textures) or 'XMD3' (models). A few resources lie
                between the blobs without packing; the tool lists them as "not packed".
  screen.pkg    one resource, the picture table: read it with screenpea.py.
  compiled.pkg  the compiled shaders: read it with xenosdis.py.

Usage:
  python3 x360pkg.py info FILE.pkg                       what the file holds
  python3 x360pkg.py blobs FILE.pkg [--out DIR]          the packed blobs: offset, sizes, first bytes, MD5;
                                                         with --out each is unpacked to DIR/NNN.bin
  python3 x360pkg.py scripts event.pkg [--out DIR]       the scripts: group, name, size, build stamp;
                                                         with --out each is written to DIR/<group>/<name>
  python3 x360pkg.py cmp-scripts event.pkg PC_EVENT_DIR  compare with the PC scripts (extracted with dpserial.py)
  python3 x360pkg.py cmp-blobs FILE.pkg --exe DP.exe --arch DIR [--under UPDATA/EFFECT]
                                                         which blobs equal a PC resource byte for byte

The packages are the game's data: dump them from your own disc. They are not part of this repository.
License: MIT.
"""
import collections
import hashlib
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))


def blobs(d):
    """([(offset, packed size, unpacked size, data or None)], [(offset, bytes)]): every XZP1 blob, and the
    stretches between blobs that hold something other than zeros (resources stored without packing)."""
    out = []
    loose = []
    i = 0
    while i < len(d):
        if d[i:i + 4] != b"XZP1":
            j = d.find(b"XZP1", i)
            j = len(d) if j < 0 else j
            seg = d[i:j].rstrip(b"\0")
            if seg:
                loose.append((i, seg))
            i = j
            continue
        step, comp, unc = struct.unpack_from("<III", d, i + 4)
        try:
            data = zlib.decompress(d[i + 16:i + 16 + comp])
        except zlib.error:
            data = None
        out.append((i, comp, unc, data))
        i += max(step, 16)
    return out, loose


def scripts(d):
    """[(offset, bytes)] of every '6BSD' script, cut by the size field of its header."""
    out = []
    for m in re.finditer(b"6BSD", d):
        o = m.start()
        if o + 0x80 > len(d):
            continue
        size = struct.unpack_from("<I", d, o + 0x10)[0]
        if struct.unpack_from("<I", d, o + 0x14)[0] != 0x80 or o + size > len(d):
            continue        # the letters inside another script's data
        out.append((o, d[o:o + size]))
    return out


def script_key(b):
    """(group, file name) from a script's header, upper case."""
    name = b[0x30:0x50].split(b"\0")[0].decode("latin1").upper()
    group = b[0x50:0x80].split(b"\0")[0].decode("latin1").upper()
    return group, name


def stamp(b):
    return "%04d-%02d-%02d %02d:%02d:%02d" % struct.unpack_from("<HBBBBB", b, 0x28)


def cmd_info(path):
    d = open(path, "rb").read()
    print("%s: %d bytes, MD5 %s" % (os.path.basename(path), len(d), hashlib.md5(d).hexdigest()))
    bl, loose = blobs(d)
    sc = scripts(d)
    if bl:
        bad = sum(1 for b in bl if b[3] is None)
        print("  %d packed blobs (XZP1), %d bytes unpacked, %d not unpackable; %d stretches stored without packing (%d bytes)"
              % (len(bl), sum(len(b[3]) for b in bl if b[3] is not None), bad, len(loose), sum(len(x[1]) for x in loose)))
    if sc:
        print("  %d event scripts (6BSD)%s" % (len(sc), ", after PROJECT.DPB" if d[:4] == b"6BPD" else ""))
    if struct.unpack_from("<I", d, 0)[0] == 0x10 and d[struct.unpack_from("<I", d, 0x10)[0]:][:3] == b"\x10\x2a\x11":
        print("  compiled shaders: use xenosdis.py")
    if len(d) >= 0x200 + 0x5C and len(d) > 0x200 and (len(d) - 0x200) % (0x5C * 24) == 0 and not bl and not sc:
        print("  the size fits a picture table of %d sets: try screenpea.py" % ((len(d) - 0x200) // (0x5C * 24)))


def cmd_blobs(path, out):
    d = open(path, "rb").read()
    bl, loose = blobs(d)
    heads = collections.Counter()
    for k, (o, comp, unc, data) in enumerate(bl):
        if data is None:
            print("%3d  at 0x%07X  packed %7d  NOT UNPACKABLE" % (k, o, comp))
            continue
        heads[data[:4]] += 1
        print("%3d  at 0x%07X  packed %7d  unpacked %8d%s  %s  %s" % (k, o, comp, len(data), "" if len(data) == unc else " (header says %d)" % unc,
                                                                        data[:8].hex(" "), hashlib.md5(data).hexdigest()))
        if out:
            os.makedirs(out, exist_ok=True)
            open(os.path.join(out, "%03d.bin" % k), "wb").write(data)
    for o, seg in loose:
        print("not packed: at 0x%07X  %8d bytes  %s  %s" % (o, len(seg), seg[:8].hex(" "), hashlib.md5(seg).hexdigest()))
    print("%d blobs, %d stretches stored without packing" % (len(bl), len(loose)))
    print("first four bytes:", ", ".join("%s x%d" % (k.hex(), v) for k, v in heads.most_common()))


def cmd_scripts(path, out):
    d = open(path, "rb").read()
    sc = scripts(d)
    if d[:4] == b"6BPD":
        end = sc[0][0] if sc else len(d)
        print("PROJECT.DPB: %d bytes" % len(d[:end].rstrip(b"\0")))
        if out:
            os.makedirs(out, exist_ok=True)
            open(os.path.join(out, "PROJECT.DPB"), "wb").write(d[:end])
    for o, b in sc:
        group, name = script_key(b)
        print("at 0x%07X  %-10s %-12s %6d bytes  version %d  %s" % (o, group, name, len(b), struct.unpack_from("<I", b, 8)[0], stamp(b)))
        if out:
            safe = [re.sub(r"[^A-Za-z0-9_.-]", "_", x) or "_" for x in (group, name)]
            os.makedirs(os.path.join(out, safe[0]), exist_ok=True)
            open(os.path.join(out, safe[0], safe[1]), "wb").write(b)
    print("%d scripts, the newest built %s" % (len(sc), max(stamp(b) for _, b in sc) if sc else "-"))


def cmd_cmp_scripts(path, pcdir):
    d = open(path, "rb").read()
    xb = {}
    for _, b in scripts(d):
        xb[script_key(b)] = b
    pc = {}
    for root, _, files in os.walk(pcdir):
        for f in files:
            if not f.upper().endswith(".DSB"):
                continue
            b = open(os.path.join(root, f), "rb").read()
            if b[:4] == b"6BSD" and len(b) >= 0x80:
                pc[script_key(b)] = b
    print("console scripts: %d, PC scripts: %d" % (len(xb), len(pc)))
    for label, only in (("only on the console", sorted(set(xb) - set(pc))), ("only on PC", sorted(set(pc) - set(xb)))):
        if only:
            print("%s: %s" % (label, ", ".join("%s/%s" % k for k in only)))
    same = 0
    differ = []
    for k in sorted(set(xb) & set(pc)):
        if xb[k] == pc[k]:
            same += 1
        else:
            differ.append(k)
    print("identical to the last byte: %d, different: %d" % (same, len(differ)))
    for k in differ:
        a, b = xb[k], pc[k]
        print("%s/%s: console %d bytes, PC %d bytes; stamps %s | %s" % (k[0], k[1], len(a), len(b), stamp(a), stamp(b)))
        if len(a) == len(b):
            diff = [i for i in range(len(a)) if a[i] != b[i]]
            print("  %d bytes differ: %s%s" % (len(diff), ", ".join("0x%X console %d PC %d" % (i, a[i], b[i]) for i in diff[:16]), " ..." if len(diff) > 16 else ""))
            print("  (python3 dsb.py diff on the two files shows the commands)")
    return 0 if not differ else 1


def cmd_cmp_blobs(path, exe, arch, under):
    sys.path.insert(0, HERE)
    import dpserial
    d = open(path, "rb").read()
    bl, _ = blobs(d)
    recs = dpserial.load_index(dpserial.Exe(exe))
    pc = {}
    for r in recs:
        if not r.name or dpserial.is_missing(r) or dpserial.is_dir(r):
            continue
        if under and not r.name.upper().startswith(under.upper()):
            continue
        try:
            pc[hashlib.md5(dpserial.read_rec(r, arch)).hexdigest()] = r.name
        except (SystemExit, OSError, zlib.error):
            pass                # a resource of an archive that is not on this machine
    print("PC resources read%s: %d" % (" under " + under if under else "", len(pc)))
    hit = 0
    for k, (o, comp, unc, data) in enumerate(bl):
        name = pc.get(hashlib.md5(data).hexdigest()) if data is not None else None
        if name:
            hit += 1
            print("%3d  at 0x%07X  %8d bytes  = %s" % (k, o, len(data), name))
    print("%d of %d blobs equal a PC resource byte for byte" % (hit, len(bl)))


def opt(argv, name):
    return argv[argv.index(name) + 1] if name in argv and argv.index(name) + 1 < len(argv) else None


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    mode, path = argv[1], argv[2]
    if mode == "info":
        cmd_info(path)
    elif mode == "blobs":
        cmd_blobs(path, opt(argv, "--out"))
    elif mode == "scripts":
        cmd_scripts(path, opt(argv, "--out"))
    elif mode == "cmp-scripts" and len(argv) > 3:
        return cmd_cmp_scripts(path, argv[3])
    elif mode == "cmp-blobs" and opt(argv, "--exe") and opt(argv, "--arch"):
        cmd_cmp_blobs(path, opt(argv, "--exe"), opt(argv, "--arch"), opt(argv, "--under"))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except BrokenPipeError:      # the reader of a pipe closed it (| head)
        sys.stderr.close()
