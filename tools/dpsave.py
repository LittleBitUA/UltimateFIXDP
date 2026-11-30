#!/usr/bin/env python3
"""Reads dp.sav of Deadly Premonition: The Director's Cut (PC) and prints what is in it. Read-only.

File: 0x120 bytes of header, then 28 records of 0x45CC0 bytes (8 005 152 bytes in all).
  Record 0 is the game in progress. Record 1 + n is the snapshot the game takes at the start of chapter n
  (script opcode C2), so records 1..27 are not free save slots.
  A record is a memory copy of CGame+0x8C568..+0xD2228; its fields are listed in dpsave_map.tsv next to this script
  (from the game's code: the initialiser FUN_00452BC0 and every function that touches the block; see
  docs/technical/10-save-format.md).

Usage:
  dpsave.py dp.sav                 one line per record, and the header
  dpsave.py dp.sav --record N      every field of record N that is not at its empty value
  dpsave.py dp.sav --record N --all   the same with empty fields too
  dpsave.py dp.sav --diff A B      the fields that differ between records A and B
  dpsave.py dp.sav --coverage      how much of the data the map explains
"""
import csv
import os
import re
import struct
import sys

HEADER, RECORD, COUNT = 0x120, 0x45CC0, 28
SCALAR = {'u8': 'B', 'i8': 'b', 'u16': 'H', 'i16': 'h', 'u32': 'I', 'i32': 'i', 'float': 'f', 'ptr': 'I'}


def load_map():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'dpsave_map.tsv')
    rows = []
    for r in csv.DictReader(open(path, encoding='utf-8'), delimiter='\t'):
        rows.append({'off': int(r['rec_offset'], 16), 'size': int(r['size'], 16), 'count': int(r['count']),
                     'type': r['type'], 'name': r['name'], 'conf': r['confidence']})
    rows.sort(key=lambda r: r['off'])
    return rows


def item_names():
    """English item names by id from the mod's own table (src/item_names.h), when the script runs inside the repository."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'item_names.h')
    try:
        text = open(path, encoding='utf-8').read()
    except OSError:
        return []
    body = text[text.index('kItemNames['):]
    return [m for m in re.findall(r'^\s*"((?:[^"\\]|\\.)*)",?\s*$', body, re.M)]


ITEMS = None


def base_type(t, size):
    t = t.split('[')[0]
    if t in SCALAR and struct.calcsize(SCALAR[t]) == size:
        return SCALAR[t]
    return None


def fmt(v):
    if isinstance(v, float):
        return '%g' % round(v, 4)
    return str(v)


def describe(rec, row, show_all):
    """Lines for one map row, or [] when it is empty and not asked for."""
    off, size, count = row['off'], row['size'], row['count']
    raw = rec[off:off + size * count]
    empty = not any(raw) or (raw.count(0xFF) == len(raw))
    if empty and not show_all:
        return []
    head = '+%05X %-9s %s [%s]' % (off, row['type'][:9], row['name'][:110], row['conf'])
    code = base_type(row['type'], size)
    if row['type'] == 'char[]':
        return [head, '    "%s"' % raw.split(b'\0')[0].decode('latin-1')]
    if code and count == 1:
        return [head, '    ' + fmt(struct.unpack_from('<' + code, raw)[0]) + ('  (0x%X)' % struct.unpack_from('<I', raw)[0] if size == 4 and code in 'Ii' else '')]
    if code and count <= 16:
        return [head, '    ' + ' '.join(fmt(v) for v in struct.unpack_from('<%d%s' % (count, code), raw))]
    if code and count == 379 and row['name'].startswith(('item count', 'backup of the carried')):  # one item per line, with its name
        global ITEMS
        if ITEMS is None:
            ITEMS = item_names()
        vals = struct.unpack_from('<%d%s' % (count, code), raw)
        out = [head]
        for i, v in enumerate(vals):
            if v:
                out.append('    %3d x%-4d %s' % (i, v, ITEMS[i] if i < len(ITEMS) else ''))
        return out
    if code:  # a long array: the entries that hold something
        vals = struct.unpack_from('<%d%s' % (count, code), raw)
        idle = max(set(vals), key=vals.count)
        used = [(i, v) for i, v in enumerate(vals) if v != idle]
        out = [head, '    %d entries, %d differ from %s' % (count, len(used), fmt(idle))]
        line = ''
        for i, v in used[:400]:
            piece = '%d:%s ' % (i, fmt(v))
            if len(line) + len(piece) > 150:
                out.append('    ' + line)
                line = ''
            line += piece
        if line:
            out.append('    ' + line)
        if len(used) > 400:
            out.append('    ... %d more' % (len(used) - 400))
        return out
    # structures and untyped ranges: the entries that are in use, as hex
    used = []
    for i in range(count):
        e = raw[i * size:(i + 1) * size]
        if any(e) and e.count(0xFF) != len(e) and not (size >= 4 and e[2:4] == b'\xFF\xFF' and not any(e[4:])):
            used.append((i, e))
    out = [head, '    %d entries of %d bytes, %d in use' % (count, size, len(used))]
    for i, e in used[:48]:
        out.append('    [%4d] %s' % (i, ' '.join('%02X' % b for b in e[:48]) + (' ...' if size > 48 else '')))
    if len(used) > 48:
        out.append('    ... %d more' % (len(used) - 48))
    return out


def record_line(i, r):
    secs = struct.unpack_from('<I', r, 0x42800)[0]
    day, hour, minute = struct.unpack_from('<3i', r, 0x8C + 4)
    return '%2d  episode %d chapter %2d.%d  day %d %02d:%02d  played %5.1f h  money %8.1f  suit %d/%d  kind %d  flags %08X' % (
        i, r[0xA0], r[0xA1], r[0xA2], day, hour, minute, secs / 3600.0, struct.unpack_from('<f', r, 0x88)[0], r[0x7C], r[0x7D],
        struct.unpack_from('<b', r, 0x4AA)[0], struct.unpack_from('<I', r, 0x84)[0])


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    d = open(argv[1], 'rb').read()
    recs = [d[HEADER + i * RECORD: HEADER + (i + 1) * RECORD] for i in range(COUNT)]
    if len(d) != HEADER + COUNT * RECORD:
        print('size %d, expected %d: not a whole dp.sav' % (len(d), HEADER + COUNT * RECORD))
    if '--record' in argv:
        n = int(argv[argv.index('--record') + 1])
        print(record_line(n, recs[n]))
        for row in load_map():
            for line in describe(recs[n], row, '--all' in argv):
                print(line)
        return 0
    if '--diff' in argv:
        a, b = int(argv[argv.index('--diff') + 1]), int(argv[argv.index('--diff') + 2])
        for row in load_map():
            s, e = row['off'], row['off'] + row['size'] * row['count']
            if recs[a][s:e] != recs[b][s:e]:
                changed = sum(1 for o in range(s, e) if recs[a][o] != recs[b][o])
                print('+%05X %-9s %5d bytes differ  %s' % (s, row['type'][:9], changed, row['name'][:100]))
        return 0
    if '--coverage' in argv:
        rows = load_map()
        total = {}
        for row in rows:
            s, e = row['off'], row['off'] + row['size'] * row['count']
            used = sum(1 for o in range(s, e) if any(r[o] for r in recs))
            total[row['conf']] = total.get(row['conf'], 0) + used
        every = sum(1 for o in range(RECORD) if any(r[o] for r in recs))
        print('bytes of a record that hold data in any of the 28 records: %d of %d' % (every, RECORD))
        for k in ('confirmed', 'likely', 'guess'):
            print('  in fields marked %-9s %6d' % (k, total.get(k, 0)))
        print('  in no field              %6d' % (every - sum(total.values())))
        return 0
    # the header
    print('header:')
    print('  +00 name       "%s"' % d[0:0x20].split(b'\0')[0].decode('latin-1'))
    print('  +20 money      %.1f' % struct.unpack_from('<f', d, 0x20)[0])
    print('  +24 saved      %04d-%02d-%02d %02d:%02d:%02d (the computer\'s clock)' % struct.unpack_from('<6I', d, 0x24))
    print('  +3C mirror     episode %d, chapter %d, sub-step %d, difficulty byte %02X' % (d[0x3C], d[0x3D], d[0x3E], d[0x3F]))
    print('  +40 options    %s' % ' '.join('%X' % v for v in struct.unpack_from('<13I', d, 0x40)))
    print('  +74 statistics %s' % ' '.join('%d' % v for v in struct.unpack_from('<39i', d, 0x74)))
    print('  +110 shared    %s' % ' '.join('%02X' % b for b in d[0x110:0x120]))
    print('records (0 = the game in progress, 1 + n = the snapshot at the start of chapter n):')
    for i, r in enumerate(recs):
        print(record_line(i, r) if any(r) else '%2d  empty' % i)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
