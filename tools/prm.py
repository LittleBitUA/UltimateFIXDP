#!/usr/bin/env python3
"""prm.py - reader for the parameter tables of Deadly Premonition (*.PRM: ITEM.PRM, CARSPEC.PRM, timetables...).

A PRM file is a table that describes itself:
  +00  u32   number of fields in a record
  +04  char  one ASCII digit per field: its size in bytes ('1', '2' or '4')
       pad to a multiple of 4
       u32   record count; when it is 0, a second u32 follows and that one is the count
       records, packed without padding, to the end of the file
All 410 PRM files of the PC version fit this (84 with one count, 326 with the zero and a second count).
What the leading zero means is not known. The digits give sizes only, so this tool has to guess how to
show a value: a run of four or more 1-byte fields that holds printable text is shown as a string, a 4-byte
field as a float when its bits look like one, otherwise as an integer. Use --raw when the guess is in the way.

Usage:
  python3 prm.py FILE.PRM              header and every record
  python3 prm.py FILE.PRM --tsv        the same as tab-separated values, one record a line
  python3 prm.py FILE.PRM --raw        integers only, no strings and no floats
  python3 prm.py FILE.PRM --row N      one record with the offset of every field
  python3 prm.py --check DIR           try every *.PRM under DIR and report those that do not fit

The tables are game data and are not part of this repository (dpserial.py extract-all OUT --ext PRM).
License: MIT.
"""
import glob
import os
import struct
import sys


class Prm:
    pass


def load(path):
    d = open(path, "rb").read()
    p = Prm()
    p.nf = struct.unpack_from("<I", d, 0)[0]
    types = d[4:4 + p.nf]
    if len(types) != p.nf or not set(types) <= set(b"124"):
        raise ValueError("field types are not the digits 1, 2, 4")
    p.sizes = [t - 0x30 for t in types]
    p.recsize = sum(p.sizes)
    o = (4 + p.nf + 3) & ~3
    p.count = struct.unpack_from("<I", d, o)[0]
    o += 4
    p.second_count = False
    if p.count == 0 and len(d) >= o + 4:
        p.count = struct.unpack_from("<I", d, o)[0]
        o += 4
        p.second_count = True
    p.data = o
    if len(d) != o + p.count * p.recsize:
        raise ValueError("%d records of %d bytes do not fill the file (%d bytes left)" % (p.count, p.recsize, len(d) - o))
    p.raw = d
    p.offsets = []
    q = 0
    for s in p.sizes:
        p.offsets.append(q)
        q += s
    return p


def looks_float(v):
    """True when the 32 bits read better as a float than as an integer."""
    if v == 0:
        return False
    e = (v >> 23) & 0xFF
    return 0x60 <= e <= 0x9F      # magnitudes of about 1e-9 .. 4e9; small integers have exponent 0


def columns(p, raw=False):
    """Group the fields into columns: [(first field, field count, kind)], kind is 's' (text), 1, 2 or 4."""
    cols = []
    i = 0
    while i < p.nf:
        if not raw and p.sizes[i] == 1:
            j = i
            while j < p.nf and p.sizes[j] == 1:
                j += 1
            if j - i >= 4 and is_text(p, i, j):
                cols.append((i, j - i, "s"))
                i = j
                continue
        cols.append((i, 1, p.sizes[i]))
        i += 1
    return cols


def is_text(p, i, j):
    o = p.offsets[i]
    n = j - i
    seen = False
    for r in range(p.count):
        b = p.raw[p.data + r * p.recsize + o:p.data + r * p.recsize + o + n].split(b"\0")[0]
        if any(c < 0x20 or c > 0x7E for c in b):
            return False
        seen = seen or len(b) >= 2
    return seen


def value(p, r, col, raw=False):
    i, n, kind = col
    o = p.data + r * p.recsize + p.offsets[i]
    if kind == "s":
        return p.raw[o:o + n].split(b"\0")[0].decode("latin1")
    if kind == 1:
        return str(p.raw[o])
    if kind == 2:
        return str(struct.unpack_from("<h", p.raw, o)[0])
    v = struct.unpack_from("<I", p.raw, o)[0]
    if not raw and looks_float(v):
        return "%.6g" % struct.unpack_from("<f", p.raw, o)[0]
    return str(struct.unpack_from("<i", p.raw, o)[0])


def show(path, raw=False, tsv=False, row=None):
    p = load(path)
    cols = columns(p, raw)
    if row is not None:
        print("record %d of %d at file offset 0x%X" % (row, p.count, p.data + row * p.recsize))
        for c in cols:
            print("  +0x%03X field %3d %-4s %s" % (p.offsets[c[0]], c[0], "text" if c[2] == "s" else "%db" % c[2], value(p, row, c, raw)))
        return
    if not tsv:
        print("%s: %d fields, record %d bytes, %d records at 0x%X%s" % (os.path.basename(path), p.nf, p.recsize, p.count, p.data,
                                                                        " (zero, then the count)" if p.second_count else ""))
    print("\t".join(["#"] + ["+%X" % p.offsets[c[0]] for c in cols]))
    for r in range(p.count):
        print("\t".join([str(r)] + [value(p, r, c, raw) for c in cols]))


def check(root):
    seen = {}
    for pat in ("*.PRM", "*.prm"):
        for f in glob.glob(os.path.join(root, "**", pat), recursive=True):
            seen[os.path.normcase(f)] = f
    bad = 0
    for f in sorted(seen.values()):
        try:
            load(f)
        except (ValueError, struct.error) as ex:
            bad += 1
            print("%s: %s" % (os.path.relpath(f, root), ex))
    print("%d files, %d do not fit" % (len(seen), bad))
    return 1 if bad else 0


def main(argv):
    args = [a for a in argv[1:] if not a.startswith("--")]
    if "--check" in argv and args:
        return check(args[0])
    if not args:
        print(__doc__)
        return 2
    row = None
    if "--row" in argv:
        row = int(argv[argv.index("--row") + 1])
        args = [a for a in args if a != argv[argv.index("--row") + 1]] or args
    show(args[0], raw="--raw" in argv, tsv="--tsv" in argv, row=row)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except BrokenPipeError:      # the reader of a pipe closed it (| head)
        sys.stderr.close()
