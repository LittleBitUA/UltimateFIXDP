#!/usr/bin/env python3
"""Writes the sources of the GOG copy of the mod: src/ with the addresses and expected bytes of tools/gog_map.json.

    python3 tools/gog_apply.py <output directory>

Fails when the sources name an address the table does not have: run tools/gog_map.py with both executables again.
"""
import json, os, shutil, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from gog_common import CODE_LO, DATA_LO, LITERAL, NOT_ADDRESSES, ARRAY, SITE, site_key, source_files, strip_comments

STEAM_STAMP = 0x529721DC


def main():
    out = sys.argv[1]
    table = json.load(open(os.path.join(ROOT, 'tools', 'gog_map.json')))
    literals = {int(k, 16): int(v, 16) for k, v in table['literals'].items()}
    shutil.copytree(os.path.join(ROOT, 'src'), os.path.join(out, 'src'), dirs_exist_ok=True)
    errors, used = [], set()
    for f in source_files(ROOT):
        text = open(os.path.join(ROOT, f), encoding='utf-8').read()
        code = strip_comments(text)  # same positions as text
        edits = []
        wanted = table['arrays'].get(f, {})
        for pattern, key, group in ((SITE, site_key, 3), (ARRAY, lambda x: 'array ' + x.group(1), 2)):
            for x in pattern.finditer(code):
                k = key(x)
                if k in wanted:
                    new = ', '.join('0x%02X' % b for b in bytes.fromhex(wanted[k]))
                    edits.append((x.start(group), x.end(group), new))
                    used.add((f, k))
        taken = [(a, b) for a, b, _ in edits]
        for x in LITERAL.finditer(code):
            v = int(x.group(1), 16)
            if v != STEAM_STAMP and (not CODE_LO <= v < DATA_LO or v in NOT_ADDRESSES):
                continue
            if any(a <= x.start() < b for a, b in taken):
                continue
            if v not in literals:
                errors.append('%s: %08X is not in tools/gog_map.json' % (f, v))
                continue
            if literals[v] != v:
                edits.append((x.start(1), x.end(1), '%08X' % literals[v]))
        for a, b, new in sorted(edits, reverse=True):
            text = text[:a] + new + text[b:]
        open(os.path.join(out, f), 'w', encoding='utf-8').write(text)
    for f, keys in table['arrays'].items():
        errors += ['%s: %s of tools/gog_map.json is not in the sources' % (f, k) for k in keys if (f, k) not in used]
    for e in errors:
        print('ERROR', e)
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
