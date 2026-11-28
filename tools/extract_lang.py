#!/usr/bin/env python3
"""Writes lang/en.json (the template for translators) and lang/uk.json (the English text next to the Ukrainian one) from the
sources: every place where the code holds a Ukrainian and an English string side by side.

    python3 tools/extract_lang.py            writes the two files
    python3 tools/extract_lang.py --check    fails when they no longer match the sources (make test)
    python3 tools/extract_lang.py --report   also lists the Ukrainian strings that have no English twin
"""
import glob
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
CYRILLIC = re.compile('[\u0400-\u04ff]')
TOKEN = re.compile(r'''
    //[^\n]* | /\*.*?\*/                         # comments
  | (?P<str> L"(?:[^"\\\n]|\\.)*" )
  | (?P<nstr> "(?:[^"\\\n]|\\.)*" )             # a narrow string, or a piece of a wide one that goes on
  | '(?:[^'\\\n]|\\.)*'
  | (?P<punct> [,:] )
  | (?P<other> [A-Za-z_]\w* | \d+ | \S )
''', re.S | re.X)
SIMPLE = {'n': '\n', 't': '\t', 'r': '', '"': '"', '\\': '\\', "'": "'", '0': ''}


def unescape(body):
    def one(m):
        e = m.group(1)
        if e[0] in 'xu':
            return chr(int(e[1:], 16))
        return SIMPLE.get(e, e)
    return re.sub(r'\\(u[0-9A-Fa-f]{4}|x[0-9A-Fa-f]+|.)', one, body)


def tokens(source):
    """('s', text, line) for a wide string with its continuation pieces joined, ('p', ',' or ':') and ('o', word)."""
    out = []
    for m in TOKEN.finditer(source):
        if m.lastgroup == 'str':
            text = unescape(m.group('str')[2:-1])
            if out and out[-1][0] == 's':
                out[-1] = ('s', out[-1][1] + text, out[-1][2])
            else:
                out.append(('s', text, source.count('\n', 0, m.start()) + 1))
        elif m.lastgroup == 'nstr':
            if out and out[-1][0] == 's':
                out[-1] = ('s', out[-1][1] + unescape(m.group('nstr')[1:-1]), out[-1][2])
            else:
                out.append(('o', '"', 0))
        elif m.lastgroup == 'punct':
            out.append(('p', m.group('punct'), 0))
        elif m.lastgroup == 'other':
            out.append(('o', m.group('other'), 0))
    return out


def arrays(toks):
    """name -> strings for `Name[...] = {L"..", L"..", ...}`, for the pairs of arrays namesUk / namesEn."""
    found = {}
    for i, t in enumerate(toks):
        if t[0] != 'o' or not re.search(r'(Uk|En)$', t[1]):
            continue
        j = i + 1
        while j < len(toks) and toks[j][1] != '{' and j < i + 8:
            j += 1
        if j >= len(toks) or toks[j][1] != '{':
            continue
        items = []
        for u in toks[j + 1:]:
            if u[1] == '}' and u[0] == 'o':
                break
            if u[0] == 's':
                items.append(u[1])
        if items:
            found[t[1]] = items
    return found


def special(toks, pairs, used):
    """The two forms that do not hold the strings side by side."""
    n = len(toks)
    # on ? L"uk on" : L"uk off", on ? L"en on" : L"en off"
    for i in range(n - 2):
        a, c, b = toks[i], toks[i + 1], toks[i + 2]
        if a[0] != 's' or c != ('p', ':', 0) or b[0] != 's' or not (CYRILLIC.search(a[1]) and CYRILLIC.search(b[1])):
            continue
        if i + 3 >= n or toks[i + 3][1] != ',':
            continue
        for j in range(i + 4, min(i + 14, n - 2)):
            x, y, z = toks[j], toks[j + 1], toks[j + 2]
            if x[0] == 's' and y == ('p', ':', 0) and z[0] == 's' and not CYRILLIC.search(x[1] + z[1]):
                pairs.setdefault(x[1], a[1])
                pairs.setdefault(z[1], b[1])
                used.update((i, i + 2, j, j + 2))
                break
    # lstrcpyW(titleUk, L"..") ... lstrcpyW(titleEn, L".."), in the order they stand
    waiting = {}
    for i in range(n - 4):
        if toks[i][1] != 'lstrcpyW' or toks[i + 1][1] != '(' or toks[i + 3][1] != ',' or toks[i + 4][0] != 's':
            continue
        name, text = toks[i + 2][1], toks[i + 4][1]
        if name == 'uk' or name.endswith('Uk'):
            waiting.setdefault(name[:-2], []).append(text)
            used.add(i + 4)
        elif name == 'en' or name.endswith('En'):
            queue = waiting.get(name[:-2])
            if queue:
                pairs.setdefault(text, queue.pop(0))
                used.add(i + 4)


def collect():
    pairs = {}
    lonely = []
    files = sorted(glob.glob(os.path.join(ROOT, 'src', '**', '*.cpp'), recursive=True) +
                   glob.glob(os.path.join(ROOT, 'src', '**', '*.h'), recursive=True))
    for path in files:
        toks = tokens(open(path, encoding='utf-8').read())
        used = set()
        names = arrays(toks)
        for name, items in names.items():
            twin = names.get(name[:-2] + 'En') if name.endswith('Uk') else None
            if twin and len(twin) == len(items):
                for uk, en in zip(items, twin):
                    if CYRILLIC.search(uk) and not CYRILLIC.search(en):
                        pairs.setdefault(en, uk)
        special(toks, pairs, used)
        for i in range(len(toks) - 2):
            a, sep, b = toks[i], toks[i + 1], toks[i + 2]
            if a[0] != 's' or sep[0] != 'p' or b[0] != 's' or i in used or i + 2 in used:
                continue
            ca, cb = bool(CYRILLIC.search(a[1])), bool(CYRILLIC.search(b[1]))
            if ca == cb:
                continue
            uk, en = (a[1], b[1]) if ca else (b[1], a[1])
            if re.search('[A-Za-z]', en) is None:
                continue
            pairs.setdefault(en, uk)
            used.update((i, i + 2))
        paired = set(pairs.values())
        for t in toks:
            if t[0] == 's' and CYRILLIC.search(t[1]) and t[1] not in paired:
                lonely.append((os.path.relpath(path, ROOT), t[2], t[1]))
    return pairs, lonely


def quote(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\t', '\\t') + '"'


def document(name, pairs, identity):
    lines = ['{', '  "_name": %s,' % quote(name)]
    keys = sorted(pairs, key=lambda k: (k.lower(), k))
    for n, en in enumerate(keys):
        value = en if identity else pairs[en]
        lines.append('  %s: %s%s' % (quote(en), quote(value), ',' if n + 1 < len(keys) else ''))
    lines.append('}')
    return '\n'.join(lines) + '\n'


def main():
    pairs, lonely = collect()
    if '--report' in sys.argv:  # a pair whose conversions differ is two strings that do not belong together
        spec = re.compile(r'%(?:%|[-+#0-9.]*[lh]*[sSdiuxXc])')
        for en, uk in pairs.items():
            if sorted(x[-1].lower() for x in spec.findall(en)) != sorted(x[-1].lower() for x in spec.findall(uk)):
                print('MISMATCH  %r  <->  %r' % (en[:60], uk[:60]))
            elif len(en) > 25 and (len(uk) > 3 * len(en) or len(en) > 3 * len(uk)):
                print('LENGTH    %r  <->  %r' % (en[:60], uk[:60]))
    wanted = {'en.json': document('English', pairs, True), 'uk.json': document('Українська', pairs, False)}
    folder = os.path.join(ROOT, 'lang')
    if '--check' in sys.argv:
        for name, text in wanted.items():
            path = os.path.join(folder, name)
            if not os.path.exists(path) or open(path, encoding='utf-8').read() != text:
                print('lang/%s is out of date: run python3 tools/extract_lang.py' % name)
                return 1
        print('lang: en.json and uk.json match the sources, %d lines' % len(pairs))
        return 0
    os.makedirs(folder, exist_ok=True)
    for name, text in wanted.items():
        open(os.path.join(folder, name), 'w', encoding='utf-8').write(text)
    print('%d lines written, %d Ukrainian strings without an English twin' % (len(pairs), len(lonely)))
    if '--report' in sys.argv:
        for path, line, text in lonely:
            print('%s:%d  %s' % (path, line, text.replace('\n', ' ')[:70]))
    return 0


if __name__ == '__main__':
    sys.exit(main())
