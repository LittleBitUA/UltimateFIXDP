#!/usr/bin/env python3
"""Reads UPDATA/SCREEN/SCREEN.PEA, the game's table of picture settings by area, set and hour.

The file (resource 3FFBh; the same bytes on the Xbox 360 disc and in the PC archives) is big-endian:
  0x000  128 x { s16 first set, s16 number of sets }   one pair per area
  0x200  records of 0x5C bytes (46 x s16), 24 per set: one for each hour
The game copies the table once (FUN_005D86B0) and fills the ENV block of the post-processing object from the record of the
current set and hour (FUN_0066DBA0). The fields this tool names are the ones whose use was read from the two versions'
composite shaders; they are stored in hundredths, except the four distances of the depth of field.

  python3 tools/screenpea.py SCREEN.PEA                 the areas and how many sets each has
  python3 tools/screenpea.py SCREEN.PEA --set 0         the 24 hours of set 0, named fields
  python3 tools/screenpea.py SCREEN.PEA --set 0 --raw   all 46 numbers of every hour

Get the file out of the PC archives with tools/dpserial.py (extract UPDATA/SCREEN/SCREEN.PEA).
"""
import argparse
import struct
import sys

HEADER = 0x200
RECORD = 0x5C
HOURS = 24
# index of the s16, name, divisor
FIELDS = [
    (0, "bloom", 100), (1, "key", 100), (5, "soft", 100), (6, "contrast", 100), (7, "chroma", 100),
    (9, "dofA", 1), (10, "dofB", 1), (11, "dofC", 1), (12, "dofD", 1),
    (13, "addR", 100), (14, "addG", 100), (15, "addB", 100),
]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("file")
    ap.add_argument("--set", type=int, help="print the 24 hours of this set")
    ap.add_argument("--raw", action="store_true", help="with --set: all 46 numbers of each hour")
    a = ap.parse_args()
    data = open(a.file, "rb").read()
    if len(data) < HEADER + RECORD * HOURS or (len(data) - HEADER) % (RECORD * HOURS):
        sys.exit("not a SCREEN.PEA: %d bytes is not 0x200 + sets x 24 x 0x5C" % len(data))
    sets = (len(data) - HEADER) // (RECORD * HOURS)
    areas = [struct.unpack_from(">hh", data, i * 4) for i in range(128)]
    if a.set is None:
        print("%d bytes, %d sets of %d hours" % (len(data), sets, HOURS))
        for i, (first, count) in enumerate(areas):
            if count:
                print("area %3d: sets %d..%d" % (i, first, first + count - 1))
        return
    if not 0 <= a.set < sets:
        sys.exit("set %d is not in 0..%d" % (a.set, sets - 1))
    if not a.raw:
        print("hour " + " ".join("%8s" % name for _, name, _ in FIELDS))
    for hour in range(HOURS):
        rec = struct.unpack_from(">46h", data, HEADER + (a.set * HOURS + hour) * RECORD)
        if a.raw:
            print("%2d: %s" % (hour, " ".join("%d" % v for v in rec)))
        else:
            print("%4d " % hour + " ".join(("%8.2f" % (rec[i] / d)) if d != 1 else ("%8d" % rec[i]) for i, _, d in FIELDS))


if __name__ == "__main__":
    main()
