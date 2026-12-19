#!/usr/bin/env python3
"""mes.py - quick reader for the text file of Deadly Premonition (MES_ALL.MES).

The format is described in docs/technical/02-engine-analysis.md ("MES_ALL.MES format"); the mod's full
implementation, the one that also writes records, is src/mes.h with the host tool tools/mes_dump.cpp.
This script is the short version for looking a record up while reading a script (dsb.py prints message ids).

  +00 '.MES'   +04 u32 1   +08 u32 id count   +0C u32 offset[count] from the file start, 0 = no record
  record: u16 window style, u16 line count, u16 flags, u16 frames of the first page, then lines.
  A line starts with its width in half cells; a word below FFEFh is a cell of the font atlas.
  FFFF end of record, FFFE new line, FFF2 t new page (t frames), FFF1 s glyph size, FFF0 size back,
  FFFA r g b colour, FFF9 colour back, FFF4 i button icon, FFF5 marker of a record without a window.

A cell has no character code of its own: the atlas of the western versions holds ASCII at cell = code - 20h
and Latin-1 letters at cells 80h..DFh, which is what this script prints; any other cell is shown as <cell>.

Usage:
  python3 mes.py MES_ALL.MES 0x1234 [0x2000-0x2010 ...]   the named records
  python3 mes.py MES_ALL.MES --all                        every record, one a line
  python3 mes.py MES_ALL.MES --find TEXT                  records whose text contains TEXT (case-insensitive)

The file is game data and is not part of this repository (dpserial.py extract UPDATA_EU/_US/MESSAGE/OUTPUT/MES_ALL.MES).
License: MIT.
"""
import struct
import sys

PARAMS = {0xFFFA: 3, 0xFFF1: 1, 0xFFF4: 1, 0xFFF0: 0, 0xFFF5: 0, 0xFFF9: 0}
NAMES = {0xFFFA: "COLOUR", 0xFFF1: "SIZE", 0xFFF4: "ICON", 0xFFF0: "SIZE_BACK", 0xFFF5: "MARK", 0xFFF9: "COLOUR_BACK"}


class Mes:
    def __init__(self, path):
        self.d = open(path, "rb").read()
        if self.d[:4] != b".MES":
            raise ValueError("not a MES file")
        self.count = struct.unpack_from("<I", self.d, 8)[0]

    def record(self, i):
        """(style, lines, flags, frames, text) or None when the id has no record."""
        if not 0 <= i < self.count:
            return None
        o = struct.unpack_from("<I", self.d, 0xC + i * 4)[0]
        if not o:
            return None
        d = self.d
        head = struct.unpack_from("<4H", d, o)
        o += 8
        out = []
        new_line = True
        while o + 2 <= len(d):
            if new_line:
                o += 2                      # the width word of the line
                new_line = False
                if o + 2 > len(d):
                    break
            c = struct.unpack_from("<H", d, o)[0]
            o += 2
            if c == 0xFFFF:
                break
            if c == 0xFFFE:
                out.append(" / ")
                new_line = True
            elif c == 0xFFF2:
                out.append(" //%d// " % struct.unpack_from("<H", d, o)[0])
                o += 2
                new_line = True
            elif c in PARAMS:
                n = PARAMS[c]
                args = struct.unpack_from("<%dH" % n, d, o)
                o += 2 * n
                out.append("{%s%s}" % (NAMES[c], "".join(" %d" % a for a in args)))
            elif c >= 0xFFEF:
                out.append("{%04X}" % c)
            elif c <= 0x5E or 0x80 <= c <= 0xDF:
                out.append(chr(c + 0x20))
            else:
                out.append("<%X>" % c)
        return head + ("".join(out),)


def show(m, i):
    r = m.record(i)
    if r is None:
        print("%04X (no record)" % i)
    else:
        print("%04X style %d, lines %d, flags %04X, frames %d: %s" % ((i,) + r))


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    m = Mes(argv[1])
    if argv[2] == "--all":
        for i in range(m.count):
            if m.record(i) is not None:
                show(m, i)
    elif argv[2] == "--find" and len(argv) > 3:
        want = argv[3].lower()
        for i in range(m.count):
            r = m.record(i)
            if r is not None and want in r[4].lower():
                show(m, i)
    else:
        for a in argv[2:]:
            lo, _, hi = a.partition("-")
            lo = int(lo, 16)
            hi = int(hi, 16) if hi else lo
            for i in range(lo, hi + 1):
                show(m, i)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except BrokenPipeError:      # the reader of a pipe closed it (| head)
        sys.stderr.close()
