#!/usr/bin/env python3
"""dsb.py - reader and writer for the event scripts of Deadly Premonition (UPDATA/EVENT/**/*.DSB).

A DSB file is bytecode for the game's event interpreter: magic '6BSD', version 11, one section, a table of
events and a stream of commands. The layout is described in docs/technical/02-engine-analysis.md ("DSB file
format"); this file is the same knowledge as code. Numbers are little-endian on PC and in the console's event.pkg.

Usage:
  python3 dsb.py info  FILE.DSB                 header, section, list of events
  python3 dsb.py dump  FILE.DSB [EVENT_ID ...]  the commands of all or of the named events
  python3 dsb.py names ROOT                     every event of every script under ROOT, as TSV
  python3 dsb.py op    ROOT HEX[,HEX] [LIMIT]   where the given opcodes are used, with their parameter bytes
  python3 dsb.py check ROOT                     parse every script and write it back; must be byte-identical
  python3 dsb.py diff  A.DSB B.DSB              the commands that differ between two builds of one script

As a module: parse(), serialize(), append_event(), build_new(), walk_event(), engine_find().
The scripts themselves are game data and are not part of this repository: extract them from your own copy
with dpserial.py (extract-all OUT --ext DSB).
License: MIT.
"""
import collections
import glob
import os
import struct
import sys

# Opcodes whose meaning was confirmed in the code (docs/technical/02-engine-analysis.md, "Opcodes").
# Anything not listed is printed by number only.
OPS = {
    0x01: "End", 0x02: "SetFlag", 0x03: "ToggleFlag", 0x04: "SetVar", 0x05: "Once", 0x06: "TestFlag",
    0x07: "TestFlagsAnd", 0x08: "TestFlagsOr", 0x09: "CmpVar", 0x0B: "Call", 0x0C: "Exit", 0x0F: "Wait",
    0x11: "WaitFor", 0x12: "SetSkippable", 0x1C: "Fork", 0x25: "ObjectEvent", 0x27: "ForkBlock",
    0x33: "Wait", 0x34: "WaitCamera", 0x38: "Comment", 0x3A: "TestButtons", 0x3D: "TestFlags3And",
    0x3E: "TestFlags3Or", 0x3F: "CopyVar", 0x40: "VarOp", 0x41: "Fork", 0x80: "ShowMessage", 0x83: "Choice",
    0x84: "Item", 0x85: "SetEventMode", 0x8F: "SystemCommand", 0x90: "Fade", 0xAC: "SetDestination",
    0xAE: "Weather", 0xB0: "TimeOfDay", 0xB1: "SetChapter",
}


class Cmd:
    """One command: an 8-byte header and its parameters."""
    __slots__ = ("blk", "op", "grp", "fl", "pad", "prm")

    def __init__(s, blk, op, grp, fl, pad, prm):
        s.blk, s.op, s.grp, s.fl, s.pad, s.prm = blk, op, grp, fl, pad, prm

    def pack(s):
        return struct.pack("<HHBBBB", s.blk, len(s.prm), s.op, s.grp, s.fl, s.pad) + s.prm


class Ev:
    """Event record, 0x20 bytes: script number, id, code offset, name offset, first message id or -1."""
    __slots__ = ("dsb", "id", "w4", "w8", "code_off", "name", "mes", "tail")


class Sec:
    """Section record, 0x20 bytes. Every retail file has exactly one."""
    __slots__ = ("id", "w4", "n", "evoff", "name1", "name2", "tail", "evs")


class Dsb:
    pass


def cstr(b, o):
    """The zero-terminated string at offset o, as bytes (names are cp932)."""
    return b[o:b.index(b"\0", o)]


def text(b, o):
    return cstr(b, o).decode("cp932", "replace") if o else ""


def parse(b):
    """Parse a version 11 file. Raises AssertionError on anything the format does not allow."""
    d = Dsb()
    d.raw = b
    assert b[:4] == b"6BSD", "not a DSB file"
    (d.w4, d.ver, d.wC, d.size, d.secoff, d.evoff, d.codeoff, d.nsec, d.nev) = struct.unpack_from("<9I", b, 4)
    assert d.ver == 11, "version %d (the game runs only version 11)" % d.ver
    assert d.size == len(b), "size field %d, file %d" % (d.size, len(b))
    d.date = b[0x28:0x30]
    d.fname = b[0x30:0x50]
    d.gname = b[0x50:0x80]
    d.secs = []
    stroffs = set()
    for i in range(d.nsec):
        o = d.secoff + i * 0x20
        s = Sec()
        s.id, s.w4, s.n, s.evoff, s.name1, s.name2 = struct.unpack_from("<6I", b, o)
        s.tail = b[o + 0x18:o + 0x20]
        s.evs = []
        for j in range(s.n):
            p = s.evoff + j * 0x20
            e = Ev()
            e.dsb, e.id, e.w4, e.w8, e.code_off, e.name, e.mes = struct.unpack_from("<HHIIIIi", b, p)
            e.tail = b[p + 0x18:p + 0x20]
            s.evs.append(e)
            stroffs.add(e.name)
        stroffs.add(s.name1)
        if s.name2:
            stroffs.add(s.name2)
        d.secs.append(s)
    # The string table follows the code: file name, group name, then the section and event names, then "!EOF".
    d.str_start = min(stroffs) if stroffs else len(b)
    evs = sorted((e for s in d.secs for e in s.evs), key=lambda e: e.code_off)
    pos = d.codeoff
    cmds = []
    starts = {}
    while pos + 8 <= d.str_start:
        blk, pl, op, grp, fl, pad = struct.unpack_from("<HHBBBB", b, pos)
        if pos + 8 + pl > d.str_start:
            break
        starts[pos] = len(cmds)
        cmds.append((pos, Cmd(blk, op, grp, fl, pad, b[pos + 8:pos + 8 + pl])))
        pos += 8 + pl
    d.code_end = pos
    d.cmds = cmds
    d.starts = starts
    d.strblob = b[pos:]
    # Events whose code lies behind the string table: only files made by append_event() have them.
    d.outside = [e for e in evs if e.code_off > pos]
    for e in evs:
        assert e.code_off in starts or e.code_off >= pos, "event code not on a command boundary: %X" % e.code_off
    for e in d.outside:
        walk_event(b, e.code_off)
    return d


def date(d):
    """The build stamp of the header: (year, month, day, hour, minute, second)."""
    return struct.unpack_from("<HBBBBB", d.date, 0)


def events(d):
    return [e for s in d.secs for e in s.evs]


def serialize(d):
    """Rebuild the file from the parsed fields (not a copy of the input)."""
    assert not d.outside, "serialize() handles the retail layout only"
    out = bytearray()
    out += b"6BSD" + struct.pack("<9I", d.w4, d.ver, d.wC, 0, d.secoff, d.evoff, d.codeoff, d.nsec, d.nev)
    out += d.date + d.fname + d.gname
    assert len(out) == 0x80
    body = {}
    for i, s in enumerate(d.secs):
        body[d.secoff + i * 0x20] = struct.pack("<6I", s.id, s.w4, s.n, s.evoff, s.name1, s.name2) + s.tail
        for j, e in enumerate(s.evs):
            body[s.evoff + j * 0x20] = struct.pack("<HHIIIIi", e.dsb, e.id, e.w4, e.w8, e.code_off, e.name, e.mes) + e.tail
    for pos, c in d.cmds:
        body[pos] = c.pack()
    body[d.code_end] = d.strblob
    for o in sorted(body):
        assert o >= len(out), "overlap at %X" % o
        out += b"\0" * (o - len(out)) + body[o]
    struct.pack_into("<I", out, 0x10, len(out))
    return bytes(out)


def walk_event(b, off, limit=None):
    """Decode one event the way the interpreter does: commands in a row, a command with flag 1 is followed
    by an embedded block of blk bytes, the event ends at the first opcode 01 outside every block.
    Returns ([(offset, depth, Cmd), ...], end offset)."""
    limit = limit or len(b)
    pos = off
    ends = []
    out = []
    while True:
        assert pos + 8 <= limit, "ran off the file"
        blk, pl, op, grp, fl, pad = struct.unpack_from("<HHBBBB", b, pos)
        body = pos + 8 + pl
        assert body <= limit, "ran off the file"
        while ends and pos >= ends[-1]:
            ends.pop()
        depth = len(ends)
        out.append((pos, depth, Cmd(blk, op, grp, fl, pad, b[pos + 8:body])))
        if fl & 1:
            ends.append(body + blk)
        pos = body
        if op == 1 and depth == 0 and not fl & 1:
            return out, pos


def engine_find(b, dsb_no, ev_id):
    """The game's lookup of an event's code (FUN_0072A6F0, FUN_0072A860, FUN_0072A800): section by number,
    event by id. Returns the code offset or None."""
    if struct.unpack_from("<I", b, 8)[0] != 11:
        return None
    nsec = struct.unpack_from("<I", b, 0x20)[0]
    secoff = struct.unpack_from("<I", b, 0x14)[0]
    for i in range(nsec):
        so = secoff + i * 0x20
        if struct.unpack_from("<h", b, so)[0] == dsb_no:
            n = struct.unpack_from("<h", b, so + 8)[0]
            eo = struct.unpack_from("<I", b, so + 0xC)[0]
            for j in range(n):
                if struct.unpack_from("<H", b, eo + j * 0x20 + 2)[0] == ev_id:
                    return struct.unpack_from("<I", b, eo + j * 0x20 + 0xC)[0]
    return None


def append_event(b, ev_id, name, cmds, sec_index=0, mes=-1):
    """Add one event without moving any existing byte except header and section fields: a new event table
    (the old records plus one), the new code and the new name go to the end of the file."""
    d = parse(b)
    s = d.secs[sec_index]
    assert all(e.id != ev_id for e in s.evs), "event id in use"
    out = bytearray(b)
    if out[-4:] == b"!EOF":
        del out[-4:]
    while len(out) % 4:
        out += b"\0"
    code_off = len(out)
    out += b"".join(c.pack() for c in cmds)
    name_off = len(out)
    out += name + b"\0"
    while len(out) % 4:
        out += b"\0"
    tab = len(out)
    out += b[s.evoff:s.evoff + s.n * 0x20]
    out += struct.pack("<HHIIIIi", s.id & 0xFFFF, ev_id, 0, 0, code_off, name_off, mes) + b"\0" * 8
    out += b"!EOF"
    so = d.secoff + sec_index * 0x20
    struct.pack_into("<I", out, so + 8, s.n + 1)
    struct.pack_into("<I", out, so + 0xC, tab)
    struct.pack_into("<I", out, 0x24, d.nev + 1)
    struct.pack_into("<I", out, 0x10, len(out))
    return bytes(out)


def build_new(dsb_no, fname, gname, sec_name, parent_name, evlist):
    """Assemble a new one-section script. evlist = [(event id, name bytes, [Cmd, ...]), ...]."""
    nev = len(evlist)
    secoff = 0x80
    evoff = 0xA0
    codeoff = evoff + nev * 0x20
    code = bytearray()
    code_offs = []
    for _, _, cmds in evlist:
        code_offs.append(codeoff + len(code))
        code += b"".join(c.pack() for c in cmds)
    strs = bytearray()
    base = codeoff + len(code)

    def add(s):
        o = base + len(strs)
        strs.extend(s + b"\0")
        return o

    add(fname)
    strs.extend(b"\0")          # the same order as the game's files: file name, an empty string, group name
    add(gname)
    n1 = add(sec_name)
    n2 = add(parent_name) if parent_name else 0
    names = [add(n) for _, n, _ in evlist]
    strs += b"!EOF"
    hdr = (b"6BSD" + struct.pack("<9I", 0, 11, 0, base + len(strs), secoff, evoff, codeoff, 1, nev) + b"\0" * 8
           + fname.ljust(0x20, b"\0") + gname.ljust(0x30, b"\0"))
    sec = struct.pack("<6I", dsb_no, 0, nev, evoff, n1, n2) + b"\0" * 8
    tab = b"".join(struct.pack("<HHIIIIi", dsb_no, eid, 0, 0, co, no, -1) + b"\0" * 8
                   for (eid, _, _), co, no in zip(evlist, code_offs, names))
    out = hdr + sec + tab + bytes(code) + bytes(strs)
    assert len(out) == base + len(strs)
    return out


# ---------------------------------------------------------------------------------------------------------
# Command line

def is_script(b):
    return b[:4] == b"6BSD" and len(b) >= 0x80 and struct.unpack_from("<I", b, 8)[0] == 11


def all_files(root):
    seen = {}
    for pat in ("*.DSB", "*.dsb"):
        for f in glob.glob(os.path.join(root, "**", pat), recursive=True):
            seen[os.path.normcase(f)] = f
    return sorted(seen.values())


def fmt_cmd(off, depth, c):
    name = OPS.get(c.op, "")
    return "%05X %s%02X%s g%d%s [%d] %s" % (off, "  " * depth, c.op, (" " + name) if name else "", c.grp,
                                             " block=%d" % c.blk if c.fl & 1 else "", len(c.prm), c.prm.hex(" "))


def cmd_info(path):
    b = open(path, "rb").read()
    d = parse(b)
    y, mo, da, h, mi, s = date(d)
    print("%s: %d bytes, version %d, built %04d-%02d-%02d %02d:%02d:%02d" % (os.path.basename(path), len(b), d.ver, y, mo, da, h, mi, s))
    print("file name %r, group %r" % (d.fname.split(b"\0")[0].decode("cp932", "replace"), d.gname.split(b"\0")[0].decode("cp932", "replace")))
    print("sections at %X, events at %X, code %X..%X, %d commands" % (d.secoff, d.evoff, d.codeoff, d.code_end, len(d.cmds)))
    for s in d.secs:
        print("section %d: name %r, parent %r, %d events" % (s.id, text(b, s.name1), text(b, s.name2), s.n))
        for e in s.evs:
            cm, end = walk_event(b, e.code_off)
            print("  event %5d  code %05X..%05X  %3d commands  first message %s  %s"
                  % (e.id, e.code_off, end, len(cm), ("%04X" % e.mes) if e.mes >= 0 else "  -1", text(b, e.name)))


def cmd_dump(path, want):
    b = open(path, "rb").read()
    d = parse(b)
    for e in events(d):
        if want and e.id not in want:
            continue
        cm, _ = walk_event(b, e.code_off)
        print('== event %d "%s", first message %d, %d commands' % (e.id, text(b, e.name), e.mes, len(cm)))
        for off, depth, c in cm:
            print("  " + fmt_cmd(off, depth, c))


def cmd_names(root):
    for f in all_files(root):
        b = open(f, "rb").read()
        if not is_script(b):
            continue
        d = parse(b)
        for e in events(d):
            print("%s\t%d\t%d\t%s" % (os.path.relpath(f, root), d.secs[0].id, e.id, text(b, e.name)))


def cmd_op(root, ops, limit):
    n = 0
    sizes = collections.Counter()
    for f in all_files(root):
        b = open(f, "rb").read()
        if not is_script(b):
            continue
        d = parse(b)
        evs = sorted(events(d), key=lambda e: e.code_off)
        for off, c in d.cmds:
            if c.op not in ops:
                continue
            sizes[(c.op, len(c.prm))] += 1
            if n < limit:
                own = [e for e in evs if e.code_off <= off]
                print("%s event %s | %s" % (os.path.relpath(f, root), own[-1].id if own else "?", fmt_cmd(off, 0, c)))
            n += 1
    print("%d uses; by (opcode, parameter length): %s" % (n, ", ".join("%02X/%d x%d" % (k[0], k[1], v) for k, v in sorted(sizes.items()))))


def cmd_check(root):
    ok = bad = other = nev = ncmd = 0
    for f in all_files(root):
        b = open(f, "rb").read()
        if not is_script(b):
            other += 1
            continue
        try:
            d = parse(b)
            if serialize(d) == b:
                ok += 1
            else:
                bad += 1
                print("DIFFERS", f)
            nev += d.nev
            ncmd += len(d.cmds)
        except Exception as ex:      # a format surprise is the finding here, so report and go on
            bad += 1
            print("ERROR", f, repr(ex))
    print("%d files written back byte-identical, %d not, %d of another version; %d events, %d commands" % (ok, bad, other, nev, ncmd))
    return 0 if not bad else 1


def cmd_diff(pa, pb):
    a = open(pa, "rb").read()
    b = open(pb, "rb").read()
    da = parse(a[:struct.unpack_from("<I", a, 0x10)[0]])
    db = parse(b[:struct.unpack_from("<I", b, 0x10)[0]])
    if da.raw == db.raw:
        print("identical")
        return 0
    if da.date != db.date:
        print("build stamp: %s | %s" % (date(da), date(db)))
    ea = {e.id: e for e in events(da)}
    eb = {e.id: e for e in events(db)}
    for i in sorted(set(ea) | set(eb)):
        if i not in ea or i not in eb:
            print("event %d only in %s" % (i, "B" if i not in ea else "A"))
            continue
        ca, _ = walk_event(da.raw, ea[i].code_off)
        cb, _ = walk_event(db.raw, eb[i].code_off)
        la = [(c.op, c.grp, c.fl, c.blk, c.prm) for _, _, c in ca]
        lb = [(c.op, c.grp, c.fl, c.blk, c.prm) for _, _, c in cb]
        if la == lb:
            continue
        print('event %d "%s": %d | %d commands' % (i, text(da.raw, ea[i].name), len(la), len(lb)))
        for k in range(max(len(la), len(lb))):
            xa = fmt_cmd(*ca[k]) if k < len(ca) else "(none)"
            xb = fmt_cmd(*cb[k]) if k < len(cb) else "(none)"
            if k >= len(la) or k >= len(lb) or la[k] != lb[k]:
                print("  A " + xa)
                print("  B " + xb)
    return 1


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    mode = argv[1]
    if mode == "info":
        cmd_info(argv[2])
    elif mode == "dump":
        cmd_dump(argv[2], {int(x, 0) for x in argv[3:]})
    elif mode == "names":
        cmd_names(argv[2])
    elif mode == "op" and len(argv) >= 4:
        cmd_op(argv[2], {int(x, 16) for x in argv[3].split(",")}, int(argv[4]) if len(argv) > 4 else 40)
    elif mode == "check":
        return cmd_check(argv[2])
    elif mode == "diff" and len(argv) >= 4:
        return cmd_diff(argv[2], argv[3])
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except BrokenPipeError:      # the reader of a pipe closed it (| head)
        sys.stderr.close()
