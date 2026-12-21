#!/usr/bin/env python3
"""xpc.py: the game's texture packs (`*.XPC`, format XPC2) and the names their textures have for the mod's replacement.

    python3 tools/xpc.py list FILE.XPC [FILE.XPC ...]      one line per texture: hash, size, format, mip levels, name
    python3 tools/xpc.py extract FILE.XPC OUTDIR           writes every texture as OUTDIR/<hash>.dds
    python3 tools/xpc.py inventory DIR OUT.tsv             every texture of every pack under DIR, as a table
    python3 tools/xpc.py hash FILE.dds [...]               the replacement name of a dumped original

The packs come out of the PC archives with dpserial.py (`extract-all out --ext XPC`).

The format (read in the game's parser FUN_006B5190, see docs/technical/02-engine-analysis.md): 'XPC2', +4 file size, +8 u16 texture
count, +0xA u16 B, +0xC u8 A (A*B descriptor slots), +0x20 table offset, +0x24 data start. A descriptor is 0x20 bytes: +0 name[16],
+0x10 stream offset, +0x14 packed size (0 = empty slot), +0x1C flag byte, +0x1D u24 unpacked size. Each stream is zlib and
inflates to a whole DDS file.

The hash is the one the mod and the older fixes use for replacement files: Paul Hsieh's SuperFastHash over the DDS exactly as
the game hands it to Direct3D (src/hash.h). A file named <hash>.dds or <hash>.png in a mod's `textures` folder replaces that
texture. Checked against textures dumped by the running game: see `hash`.

The hash is slow in plain Python (about a megabyte a second). When a C compiler is on the path a small helper is built into the
system's temporary folder and used instead; the result is the same.
"""
import ctypes, os, struct, subprocess, sys, tempfile, zlib

C_SOURCE = r"""
#include <stdint.h>
static uint32_t g16(const uint8_t* d) { return (uint32_t)d[0] | ((uint32_t)d[1] << 8); }
uint32_t sfh(const uint8_t* data, int len) {
    if (len <= 0 || !data) return 0;
    uint32_t hash = (uint32_t)len, tmp;
    int rem = len & 3;
    len >>= 2;
    for (; len > 0; --len) {
        hash += g16(data);
        tmp = (g16(data + 2) << 11) ^ hash;
        hash = (hash << 16) ^ tmp;
        data += 4;
        hash += hash >> 11;
    }
    switch (rem) {
        case 3: hash += g16(data); hash ^= hash << 16; hash ^= (uint32_t)((int)(signed char)data[2] << 18); hash += hash >> 11; break;
        case 2: hash += g16(data); hash ^= hash << 11; hash += hash >> 17; break;
        case 1: hash += (uint32_t)(int)(signed char)*data; hash ^= hash << 10; hash += hash >> 1;
    }
    hash ^= hash << 3; hash += hash >> 5; hash ^= hash << 4; hash += hash >> 17; hash ^= hash << 25; hash += hash >> 6;
    return hash;
}
"""

M = 0xFFFFFFFF


def _s8(b):
    return b - 256 if b > 127 else b


def sfh_python(data):
    n = len(data)
    if n <= 0:
        return 0
    h = n & M
    words = struct.unpack_from("<%dH" % (n // 4 * 2), data, 0)
    for i in range(0, len(words), 2):
        h = (h + words[i]) & M
        tmp = ((words[i + 1] << 11) & M) ^ h
        h = ((h << 16) & M) ^ tmp
        h = (h + (h >> 11)) & M
    rem, at = n & 3, n & ~3
    if rem == 3:
        h = (h + (data[at] | (data[at + 1] << 8))) & M
        h ^= (h << 16) & M
        h ^= (_s8(data[at + 2]) << 18) & M
        h = (h + (h >> 11)) & M
    elif rem == 2:
        h = (h + (data[at] | (data[at + 1] << 8))) & M
        h ^= (h << 11) & M
        h = (h + (h >> 17)) & M
    elif rem == 1:
        h = (h + _s8(data[at])) & M
        h ^= (h << 10) & M
        h = (h + (h >> 1)) & M
    h ^= (h << 3) & M
    h = (h + (h >> 5)) & M
    h ^= (h << 4) & M
    h = (h + (h >> 17)) & M
    h ^= (h << 25) & M
    h = (h + (h >> 6)) & M
    return h


_fast = None


def _build_fast():
    """The C helper, or None when there is no compiler."""
    global _fast
    if _fast is not None:
        return _fast or None
    _fast = False
    try:
        d = tempfile.mkdtemp(prefix="xpc_sfh_")
        src, lib = os.path.join(d, "sfh.c"), os.path.join(d, "sfh.so")
        open(src, "w").write(C_SOURCE)
        subprocess.run(["cc", "-O2", "-shared", "-fPIC", "-o", lib, src], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        f = ctypes.CDLL(lib).sfh
        f.restype = ctypes.c_uint32
        f.argtypes = [ctypes.c_char_p, ctypes.c_int]
        probe = bytes(range(251)) * 3
        if f(probe, len(probe)) == sfh_python(probe) and f(probe, 7) == sfh_python(probe[:7]):
            _fast = f
    except Exception:
        _fast = False
    return _fast or None


def sfh(data):
    f = _build_fast()
    return f(bytes(data), len(data)) if f else sfh_python(data)


def dds_info(d):
    """(width, height, format, mip levels) of a DDS file, or None."""
    if len(d) < 128 or d[:4] != b"DDS ":
        return None
    height, width = struct.unpack_from("<II", d, 12)
    mips = struct.unpack_from("<I", d, 28)[0] or 1
    flags, fourcc, bits = struct.unpack_from("<I4sI", d, 80)
    if flags & 4:
        fmt = fourcc.decode("latin1").strip("\0 ")
    else:
        fmt = "RGB%d%s" % (bits, "A" if flags & 1 else "")
    caps2 = struct.unpack_from("<I", d, 112)[0]
    if caps2 & 0x200:
        fmt += "-cube"
    return width, height, fmt, mips


def textures(path):
    """Yields (slot, name, dds bytes) for every texture of an XPC2 file."""
    d = open(path, "rb").read()
    if d[:4] != b"XPC2":
        raise ValueError("%s: not XPC2 (%r)" % (path, d[:4]))
    count, b = struct.unpack_from("<HH", d, 8)
    a = d[0xC]
    table = struct.unpack_from("<I", d, 0x20)[0]
    slots = max(count, a * b)
    for i in range(slots):
        o = table + i * 0x20
        if o + 0x20 > len(d):
            break
        name = d[o:o + 16].split(b"\0")[0].decode("latin1")
        off, packed = struct.unpack_from("<II", d, o + 0x10)
        size = struct.unpack_from("<I", d, o + 0x1C)[0] >> 8
        if not packed or off + packed > len(d):
            continue
        try:
            dds = zlib.decompress(d[off:off + packed])
        except zlib.error:
            continue
        # the game hands Direct3D the size of the descriptor (FUN_006B5190 sizes its buffer from it)
        if size and size <= len(dds):
            dds = dds[:size]
        yield i, name, dds


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    cmd = sys.argv[1]
    if cmd == "hash":
        for p in sys.argv[2:]:
            d = open(p, "rb").read()
            print("%08x  %s  %s" % (sfh(d), dds_info(d), p))
    elif cmd == "list":
        for p in sys.argv[2:]:
            for i, name, dds in textures(p):
                info = dds_info(dds) or (0, 0, "?", 0)
                print("%08x  %4dx%-4d %-5s mips %-2d %8d  %-16s %s[%d]" % (sfh(dds), info[0], info[1], info[2], info[3], len(dds), name, os.path.basename(p), i))
    elif cmd == "extract":
        out = sys.argv[3]
        os.makedirs(out, exist_ok=True)
        n = 0
        for i, name, dds in textures(sys.argv[2]):
            open(os.path.join(out, "%08x.dds" % sfh(dds)), "wb").write(dds)
            n += 1
        print("%d textures" % n)
    elif cmd == "inventory":
        root, out = sys.argv[2], sys.argv[3]
        rows, bad = 0, 0
        with open(out, "w") as f:
            f.write("hash\twidth\theight\tformat\tmips\tbytes\tname\tpack\tslot\n")
            for folder, dirs, files in sorted(os.walk(root)):
                for fn in sorted(files):
                    if not fn.upper().endswith(".XPC"):
                        continue
                    p = os.path.join(folder, fn)
                    try:
                        for i, name, dds in textures(p):
                            info = dds_info(dds) or (0, 0, "?", 0)
                            f.write("%08x\t%d\t%d\t%s\t%d\t%d\t%s\t%s\t%d\n" % (sfh(dds), info[0], info[1], info[2], info[3], len(dds), name, os.path.relpath(p, root), i))
                            rows += 1
                    except ValueError:
                        bad += 1
        print("%d textures, %d files that are not XPC2" % (rows, bad))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
