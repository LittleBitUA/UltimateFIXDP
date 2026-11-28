#!/usr/bin/env python3
"""make test: every setting of the F10 menu has a line in src/ui/menu_layout.h and every line there names a setting."""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
ARRAYS = ('g_pageDisplay', 'g_pageGraphics', 'g_pageWorld', 'g_pageGameplay', 'g_pageMapItems', 'g_pageInput',
          'g_pageFixes', 'g_pageSave', 'g_pageDiag', 'g_pageCheats')


def main():
    menu = open(os.path.join(ROOT, 'src/ui/menu.cpp'), encoding='utf-8').read()
    layout = open(os.path.join(ROOT, 'src/ui/menu_layout.h'), encoding='utf-8').read()
    rows = []
    for name in ARRAYS:
        m = re.search(r'^Item %s\[\] = \{(.*?)^\};' % name, menu, re.S | re.M)
        if not m:
            print('layout: array %s not found' % name)
            return 1
        rows += re.findall(r'^\s*\{\{L"((?:[^"\\]|\\.)*)",\s*L"', m.group(1), re.M)
    placed = re.findall(r'^\s*\{L"((?:[^"\\]|\\.)*)", k\w+, [01],', layout, re.M)
    bad = ['no place for the setting: ' + r for r in rows if r not in placed]
    bad += ['no such setting: ' + p for p in placed if p not in rows]
    bad += ['placed twice: ' + p for p in sorted({p for p in placed if placed.count(p) > 1})]
    bad += ['two settings with one label: ' + r for r in sorted({r for r in rows if rows.count(r) > 1})]
    for line in bad:
        print('layout: ' + line)
    if not bad:
        print('layout: %d settings, all placed' % len(rows))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
