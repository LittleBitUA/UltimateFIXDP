#!/usr/bin/env python3
"""xop.py - reader for the object placement files of Deadly Premonition (UPDATA/XOP/<area>_<variant>.XOP).

An XOP file lists what stands in an area: props, doors, route nodes, the boxes that start script events.
What is known of the layout (checked on all 99 files of the PC version: 87 hold records, 12 are empty):

  +00  u32 record count n
  +04  n records of 0x3C bytes:
         +00 u8   low 4 bits: category 0..5; high 4 bits: flags (0, 4 or 8)
         +01 u8   unknown (FFh in most records)
         +02 u16  number inside the category
         +04 3 x f32 position      +10 3 x f32 rotation, radians      +1C 3 x f32 scale
         +28 u16, +2A u16, +2C i32 (-1 in most), +30 u32, +38 u32   unknown
         +34 u32  offset of the record's attributes inside block 2
       block 1: u32 size, data   (unknown)
       block 2: u32 size, data   attributes; the entries follow each other without gaps
       block 3: u32 size, data   (unknown)
       strings: u32 size, zero-terminated cp932 strings
  attributes of a record: u8 length, that many ASCII digits (padded with zeros), then one field per digit,
  the digit being the field's size in bytes: the same self-description as in the PRM tables. A 4-byte field
  holding the letters '@TXT' stands for a string: the i-th '@TXT' of block 2 is the i-th string of the file.

Known attribute sets:
  1111222211221111114444   a box (the scale is its size). Field 0 is the box's class, fields 4..6 are an
                           event group, a script number and an event id. Class 0 is the box that starts
                           a script event: all 251 of them name an event that exists, as do the eight
                           boxes of classes 4, 7, 9 and 10 that name one. The other 2,224 boxes have
                           script 0 and event 0, and what their classes do is not decoded.
The meaning of the other sets, of blocks 1 and 3 and of the unknown record fields is not decoded.

Usage:
  python3 xop.py FILE.XOP                       every record with its attributes
  python3 xop.py FILE.XOP --cat N               only the records of one category
  python3 xop.py FILE.XOP --triggers            only the boxes, with class, script and event
  python3 xop.py --stats DIR [--events ROOT]    counts over all files; ROOT is the folder of the DSB scripts

The files are game data and are not part of this repository (dpserial.py extract-all OUT --ext XOP).
License: MIT.
"""
import collections
import glob
import os
import struct
import sys

TRIGGER = b"1111222211221111114444"


class Rec:
    pass


class Xop:
    pass


def load(path):
    d = open(path, "rb").read()
    x = Xop()
    x.raw = d
    n = struct.unpack_from("<I", d, 0)[0]
    x.recs = []
    x.strings = []
    if n == 0:
        return x
    o = 4 + n * 0x3C
    x.blocks = []
    for _ in range(3):
        size = struct.unpack_from("<I", d, o)[0]
        x.blocks.append((o + 4, size))
        o += 4 + size
    size = struct.unpack_from("<I", d, o)[0]
    if o + 4 + size != len(d):
        raise ValueError("the string block does not end the file")
    x.strings = [s.decode("cp932", "replace") for s in d[o + 4:].split(b"\0")[:-1]]
    a_off, a_len = x.blocks[1]
    attrs = d[a_off:a_off + a_len]
    # the i-th '@TXT' of the attribute block is the i-th string
    marks = {}
    p = attrs.find(b"@TXT")
    while p >= 0:
        marks[p] = len(marks)
        p = attrs.find(b"@TXT", p + 1)
    for i in range(n):
        raw = d[4 + i * 0x3C:4 + (i + 1) * 0x3C]
        r = Rec()
        r.index = i
        r.cat = raw[0] & 0xF
        r.flags = raw[0] >> 4
        r.b1 = raw[1]
        r.sub = struct.unpack_from("<H", raw, 2)[0]
        r.pos = struct.unpack_from("<3f", raw, 4)
        r.rot = struct.unpack_from("<3f", raw, 0x10)
        r.scale = struct.unpack_from("<3f", raw, 0x1C)
        r.w28, r.w2a, r.d2c, r.d30, r.attr, r.d38 = struct.unpack_from("<HHiIII", raw, 0x28)
        if r.attr >= a_len:
            raise ValueError("record %d: attributes outside block 2" % i)
        ln = attrs[r.attr]
        r.sig = attrs[r.attr + 1:r.attr + 1 + ln].rstrip(b"\0")
        if not set(r.sig) <= set(b"124"):
            raise ValueError("record %d: attribute sizes are not the digits 1, 2, 4" % i)
        q = r.attr + 1 + ln
        r.data = attrs[q:q + sum(c - 0x30 for c in r.sig)]
        r.fields = []
        for c in r.sig:
            size = c - 0x30
            if size == 4 and q in marks and marks[q] < len(x.strings):
                r.fields.append(x.strings[marks[q]])
            else:
                r.fields.append(int.from_bytes(attrs[q:q + size], "little"))
            q += size
        x.recs.append(r)
    return x


def trigger(r):
    """(class, sub, event group, script number, event id, mode) of a box, or None."""
    if r.sig != TRIGGER:
        return None
    grp, dsb_no, ev = struct.unpack_from("<3H", r.data, 4)
    return r.data[0], r.data[1], grp, dsb_no, ev, r.data[0x14]


def fmt_fields(r):
    out = []
    for v in r.fields:
        out.append(repr(v) if isinstance(v, str) else ("%d" % v if v < 0x10000 else "0x%X" % v))
    return " ".join(out)


def show(path, cat=None, triggers=False):
    x = load(path)
    print("%s: %d records, %d strings" % (os.path.basename(path), len(x.recs), len(x.strings)))
    for r in x.recs:
        if cat is not None and r.cat != cat:
            continue
        where = "pos %9.2f %8.2f %9.2f  rot %6.3f %6.3f %6.3f  scale %.2f %.2f %.2f" % (r.pos + r.rot + r.scale)
        if triggers:
            t = trigger(r)
            if t:
                print("%5d  %s  class %d sub %d  group %d  script %d event %d  mode %d" % ((r.index, where) + t))
            continue
        print("%5d  cat %d sub %-4d flags %X  %s  [%s] %s" % (r.index, r.cat, r.sub, r.flags, where, r.sig.decode(), fmt_fields(r)))


def stats(root, events_root=None):
    known = None
    if events_root:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import dsb
        known = set()
        for f in dsb.all_files(events_root):
            b = open(f, "rb").read()
            if dsb.is_script(b):
                d = dsb.parse(b)
                known.update((d.secs[0].id, e.id) for e in dsb.events(d))
    files = {}
    for pat in ("*.XOP", "*.xop"):
        for f in glob.glob(os.path.join(root, "**", pat), recursive=True):
            files[os.path.normcase(f)] = f
    cats = collections.Counter()
    sigs = collections.Counter()
    trig = collections.Counter()
    empty = bad = 0
    for f in sorted(files.values()):
        try:
            x = load(f)
        except (ValueError, struct.error, IndexError) as ex:
            bad += 1
            print("%s: %s" % (os.path.relpath(f, root), ex))
            continue
        if not x.recs:
            empty += 1
        for r in x.recs:
            cats[r.cat] += 1
            sigs[(r.cat, r.sig)] += 1
            t = trigger(r)
            if t:
                if (t[3], t[4]) == (0, 0):
                    trig["boxes without an event (script 0, event 0)"] += 1
                elif known is None:
                    trig["boxes naming an event"] += 1
                elif (t[3], t[4]) in known:
                    trig["boxes naming an event that exists in the scripts"] += 1
                else:
                    trig["boxes naming an event that was NOT found in the scripts"] += 1
    print("%d files, %d empty, %d not readable" % (len(files), empty, bad))
    print("records by category:", ", ".join("%d: %d" % kv for kv in sorted(cats.items())))
    for k, v in sorted(trig.items()):
        print("%s: %d" % (k, v))
    print("attribute sets (category, sizes, records):")
    for (c, s), v in sigs.most_common():
        print("  %d  %-32s %d" % (c, s.decode() or "(none)", v))
    return 1 if bad else 0


def main(argv):
    args = [a for a in argv[1:] if not a.startswith("--")]
    if "--stats" in argv and args:
        ev = argv[argv.index("--events") + 1] if "--events" in argv else None
        return stats(args[0], ev)
    if not args:
        print(__doc__)
        return 2
    cat = int(argv[argv.index("--cat") + 1]) if "--cat" in argv else None
    show(args[0], cat=cat, triggers="--triggers" in argv)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except BrokenPipeError:      # the reader of a pipe closed it (| head)
        sys.stderr.close()
