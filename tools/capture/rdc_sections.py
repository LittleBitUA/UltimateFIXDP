#!/usr/bin/env python3
"""rdc_sections.py - lists the sections of a RenderDoc capture file (.rdc).

A capture starts with a header (u64 magic, u32 version, u32 header length); after it come sections, each:
a zero byte and three bytes of padding, u32 type, u64 stored size, u64 unpacked size, u64 version, u32 flags, u32 name length, the name,
then the data. The frame itself is the section "renderdoc/internal/framecapture", stored as LZ4 blocks.
The offsets printed here are what rdc_lz4.c takes to unpack that section and search it for a byte pattern
(for example four floats known from a shader), without opening RenderDoc.

Usage:  python3 rdc_sections.py CAPTURE.rdc
RenderDoc is free software by Baldur Karlsson (MIT licence); this reader was written from looking at the
files and covers only what is said above.
License: MIT.
"""
import os
import struct
import sys


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    size = os.path.getsize(argv[1])
    with open(argv[1], "rb") as f:
        magic, version, hlen = struct.unpack_from("<QII", f.read(64), 0)
        print("magic %X, version %X, header %d bytes, file %d bytes" % (magic, version, hlen, size))
        f.seek(hlen)
        while f.tell() + 40 <= size:
            pos = f.tell()
            head = f.read(4)
            if head[0] != 0:
                print("at %d: a section with a text header (%r...), not read further" % (pos, head))
                break
            kind, stored, unpacked, ver, flags, nlen = struct.unpack("<IQQQII", f.read(36))
            name = f.read(nlen).rstrip(b"\0").decode("latin1")
            print("section at %d: type %d, stored %d, unpacked %d, version %d, flags %X, name %r, data at %d"
                  % (pos, kind, stored, unpacked, ver, flags, name, f.tell()))
            f.seek(stored, 1)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
