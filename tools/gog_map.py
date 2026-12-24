#!/usr/bin/env python3
"""Writes tools/gog_map.json: how the addresses and expected bytes of DP.exe 1.01b (Steam) read in the GOG build.

    python3 tools/gog_map.py <Steam DP.exe> <GOG DP.exe>        (needs capstone; run it again after adding an address)

Both executables are one game built twice (the GOG one without steam_api): .data lies at the same addresses, code and
constants moved. The instructions of the two are aligned, every address the mod's sources name is looked up in that
alignment, and every expected byte run is read from the GOG file at the translated place and compared with the Steam
one: the two may differ only where an address or a relative branch moved. Anything that cannot be proven stops the run.
The build itself does not need the executables: tools/gog_apply.py applies the table.
"""
import bisect, collections, glob, hashlib, json, marshal, os, re, struct, sys

import capstone

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from gog_common import CODE_LO, DATA_LO, LITERAL, NOT_ADDRESSES, ARRAY, SITE, site_key, source_files, strip_comments


class Exe:
    def __init__(self, path):
        b = self.b = open(path, 'rb').read()
        pe = struct.unpack_from('<I', b, 0x3C)[0]
        n = struct.unpack_from('<H', b, pe + 6)[0]
        opt = struct.unpack_from('<H', b, pe + 20)[0]
        self.stamp = struct.unpack_from('<I', b, pe + 8)[0]
        o = pe + 24
        self.base = struct.unpack_from('<I', b, o + 28)[0]
        self.secs = {}
        for i in range(n):
            s = o + opt + 40 * i
            name = b[s:s + 8].rstrip(b'\0').decode()
            vs, va, rs, ro = struct.unpack_from('<IIII', b, s + 8)
            self.secs[name] = (self.base + va, vs, rs, ro)
        self.imports = {}
        d = self.off(self.base + struct.unpack_from('<I', b, o + 104)[0])
        while True:
            ilt, _, _, name, iat = struct.unpack_from('<5I', b, d)
            if not name:
                break
            dll = self.cstr(self.base + name).lower()
            k = 0
            while True:
                t = struct.unpack_from('<I', b, self.off(self.base + (ilt or iat)) + 4 * k)[0]
                if not t:
                    break
                if not t & 0x80000000:
                    self.imports[(dll, self.cstr(self.base + t + 2))] = self.base + iat + 4 * k
                k += 1
            d += 20

    def off(self, va):
        for v, vs, rs, ro in self.secs.values():
            if v <= va < v + rs:
                return ro + va - v
        return None

    def read(self, va, n):
        o = self.off(va)
        return None if o is None else self.b[o:o + n]

    def cstr(self, va):
        o = self.off(va)
        return self.b[o:self.b.index(b'\0', o)].decode('latin1')


md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
md.detail = True
IMG = (0x401000, 0x14B5000)


def tokens(exe):
    va, vs, rs, ro = exe.secs['.text']
    d = exe.b[ro:ro + min(rs, vs)]
    toks, adr = [], []
    off = 0
    while off < len(d):
        moved = False
        for i in md.disasm(d[off:off + 0x10000], va + off):
            raw = bytearray(i.bytes)
            if i.disp_size == 4 and IMG[0] <= (i.disp & 0xFFFFFFFF) < IMG[1]:
                raw[i.disp_offset:i.disp_offset + 4] = b'AAAA'
            if i.imm_size == 4:
                v = struct.unpack_from('<I', raw, i.imm_offset)[0]
                if raw[0] in (0xE8, 0xE9) or (raw[0] == 0x0F and 0x80 <= raw[1] < 0x90):
                    raw[i.imm_offset:i.imm_offset + 4] = b'RRRR'
                elif IMG[0] <= v < IMG[1]:
                    raw[i.imm_offset:i.imm_offset + 4] = b'AAAA'
            toks.append(bytes(raw))
            adr.append(i.address)
            off = i.address - va + i.size
            moved = True
            if len(toks) % 4096 == 0:
                break
        if not moved:
            toks.append(b'?' + d[off:off + 1])
            adr.append(va + off)
            off += 1
    return toks, adr


def align(ta, tg, k=6):
    def grams(t):
        d = collections.defaultdict(list)
        for i in range(len(t) - k):
            d[b'|'.join(t[i:i + k])].append(i)
        return d
    da, dg = grams(ta), grams(tg)
    runs, covered = set(), {}
    for key, v in da.items():
        if len(v) != 1 or len(dg.get(key, ())) != 1:
            continue
        i, j = v[0], dg[key][0]
        if covered.get(i) == j - i:
            continue
        a = i
        while a > 0 and j - (i - a) > 0 and ta[a - 1] == tg[a - 1 + j - i]:
            a -= 1
        b = i
        while b < len(ta) and b + j - i < len(tg) and ta[b] == tg[b + j - i]:
            b += 1
        runs.add((b - a, a, j - i))
        for x in range(a, b):
            covered[x] = j - i
    m = [None] * len(ta)
    for n, a, d in sorted(runs, reverse=True):
        for x in range(a, a + n):
            if m[x] is None:
                m[x] = x + d
    for rng, st in ((range(1, len(ta)), 1), (range(len(ta) - 2, -1, -1), -1)):
        for i in rng:
            if m[i] is None and m[i - st] is not None:
                j = m[i - st] + st
                if 0 <= j < len(tg) and ta[i] == tg[j]:
                    m[i] = j
    return m


class Map:
    def __init__(self, steam, gog):
        self.s, self.g = steam, gog
        # The alignment depends on the two executables and on this file alone, so it is kept in build/ under their hash.
        h = hashlib.sha256(open(os.path.abspath(__file__), 'rb').read() + capstone.__version__.encode())
        h.update(hashlib.sha256(steam.b).digest() + hashlib.sha256(gog.b).digest())
        kept = os.path.join(ROOT, 'build', 'gog_align_%s.bin' % h.hexdigest()[:16])
        try:
            with open(kept, 'rb') as f:
                self.code, votes = marshal.load(f)
        except (OSError, ValueError, EOFError, TypeError):
            self.code, votes = self.read_both(steam, gog)
            os.makedirs(os.path.dirname(kept), exist_ok=True)
            with open(kept + '.new', 'wb') as f:
                marshal.dump((self.code, votes), f)
            os.replace(kept + '.new', kept)
        self.starts = sorted(self.code)
        self.votes = {u: collections.Counter(v) for u, v in votes.items()}
        self.refs = sorted(self.votes)
        self.iat = {va: gog.imports.get(name) for name, va in steam.imports.items()}
        self.notes = []

    @staticmethod
    def read_both(steam, gog):
        ta, aa = tokens(steam)
        tg, ag = tokens(gog)
        m = align(ta, tg)
        code = {aa[i]: ag[j] for i, j in enumerate(m) if j is not None}
        votes = collections.defaultdict(collections.Counter)
        for i, j in enumerate(m):
            if j is None:
                continue
            x, y = steam.read(aa[i], 16), gog.read(ag[j], 16)
            p = next(md.disasm(x, aa[i], 1), None)
            q = next(md.disasm(y, ag[j], 1), None)
            if not p or not q or p.size != q.size or p.mnemonic != q.mnemonic:
                continue
            for off, size in ((p.disp_offset, p.disp_size), (p.imm_offset, p.imm_size)):
                if size != 4:
                    continue
                u = struct.unpack_from('<I', p.bytes, off)[0]
                v = struct.unpack_from('<I', q.bytes, off)[0]
                b0 = p.bytes[0]
                if b0 in (0xE8, 0xE9) or (b0 == 0x0F and 0x80 <= p.bytes[1] < 0x90):
                    u = (u + p.address + p.size) & 0xFFFFFFFF
                    v = (v + q.address + q.size) & 0xFFFFFFFF
                if IMG[0] <= u < IMG[1]:
                    votes[u][v] += 1
        return code, {u: dict(v) for u, v in votes.items()}

    def tr(self, va):
        """The GOG address of a Steam address, or None."""
        if va >= DATA_LO or va < CODE_LO:
            return va
        if va in self.iat:
            return self.iat[va]
        tv, tvs = self.s.secs['.text'][0], self.s.secs['.text'][1]
        if va == tv + tvs:  # the end of the code
            return self.g.secs['.text'][0] + self.g.secs['.text'][1]
        rv = self.s.secs['.rdata'][0]
        if va < rv:
            if va in self.code:
                return self.code[va]
            k = bisect.bisect_right(self.starts, va) - 1
            s = self.starts[k]
            if va - s < 16:  # inside an instruction
                return self.code[s] + (va - s)
            if va in self.votes:
                return self.votes[va].most_common(1)[0][0]
            # a table of code pointers inside .text: it moved as the code before it did, and its entries say so
            return self.table(va, self.code[s] - s)
        if va == rv:
            return va
        if va in self.votes:
            return self.votes[va].most_common(1)[0][0]
        # a constant the code does not name itself (inside a table, say): its referenced neighbours moved by one step
        k = bisect.bisect_left(self.refs, va)
        near = []
        for j in (k - 1, k):
            if 0 <= j < len(self.refs) and self.refs[j] >= rv and abs(self.refs[j] - va) <= 0x100:
                near.append(self.votes[self.refs[j]].most_common(1)[0][0] - self.refs[j])
        for d in near:
            if self.s.read(va, 8) == self.g.read(va + d, 8):
                self.notes.append('%08X: not named by the code, moved as its neighbour (%+d)' % (va, d))
                return va + d
        # a slot inside a table of pointers (a vtable): the table moved as a whole from its referenced start
        for j in range(k - 1, -1, -1):
            r = self.refs[j]
            if r < rv or va - r > 0x400:
                break
            t = self.table(va, self.votes[r].most_common(1)[0][0] - r)
            if t is not None:
                return t
        return None

    def table(self, va, step):
        for k in range(2):
            x = self.s.read(va + 4 * k, 4)
            y = self.g.read(va + step + 4 * k, 4)
            if x is None or y is None:
                return None
            u, v = struct.unpack('<I', x)[0], struct.unpack('<I', y)[0]
            if not (CODE_LO <= u < DATA_LO) or u not in self.code or self.code[u] != v:
                return None
        self.notes.append('%08X: a pointer table, moved by %+d; its entries agree' % (va, step))
        return va + step

    def equivalent(self, a, sva, b, gva):
        """Steam bytes a at sva and GOG bytes b at gva differ only where an address or a branch target moved."""
        k, n = 0, len(a)
        while k < n:
            if a[k] == b[k]:
                k += 1
                continue
            for s in range(k, max(k - 4, -1), -1):
                if s + 4 > n:
                    continue
                u = struct.unpack_from('<I', a, s)[0]
                v = struct.unpack_from('<I', b, s)[0]
                if (CODE_LO <= u < DATA_LO and self.tr(u) == v) or \
                   self.tr((sva + s + 4 + u) & 0xFFFFFFFF) == (gva + s + 4 + v) & 0xFFFFFFFF:
                    k = s + 4
                    break
            else:
                # an address cut off by the end of the run: compare what the whole one gives
                full = False
                for s in range(k, max(k - 4, -1), -1):
                    x, y = self.s.read(sva + s, 4), self.g.read(gva + s, 4)
                    u, v = struct.unpack('<I', x)[0], struct.unpack('<I', y)[0]
                    if s + 4 > n and (self.tr(u) == v or self.tr((sva + s + 4 + u) & 0xFFFFFFFF) == (gva + s + 4 + v) & 0xFFFFFFFF):
                        full = True
                        break
                if not full:
                    return False
                k = n
        return True

    def convert(self, data, sva):
        """Replacement bytes meant to be written at sva: their embedded addresses and branch targets for the GOG place."""
        out = bytearray(data)
        gva = self.tr(sva)
        for i in md.disasm(bytes(data), sva):
            at = i.address - sva
            b0 = i.bytes[0]
            if i.imm_size == 4:
                v = struct.unpack_from('<I', i.bytes, i.imm_offset)[0]
                if b0 in (0xE8, 0xE9):
                    target = (v + i.address + i.size) & 0xFFFFFFFF
                    t = self.tr(target)
                    struct.pack_into('<I', out, at + i.imm_offset, (t - (gva + at + i.size)) & 0xFFFFFFFF)
                elif CODE_LO <= v < DATA_LO:
                    struct.pack_into('<I', out, at + i.imm_offset, self.tr(v))
            if i.disp_size == 4 and CODE_LO <= (i.disp & 0xFFFFFFFF) < DATA_LO:
                struct.pack_into('<I', out, at + i.disp_offset, self.tr(i.disp & 0xFFFFFFFF))
        return bytes(out)


def parse_bytes(text):
    return bytes(int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{1,2})\b', text))


def main():
    steam, gog = Exe(sys.argv[1]), Exe(sys.argv[2])
    m = Map(steam, gog)
    errors = []
    literals = {}
    all_addresses = set()
    texts = {f: strip_comments(open(os.path.join(ROOT, f), encoding='utf-8').read()) for f in source_files(ROOT)}

    for f, s in texts.items():
        for x in LITERAL.finditer(s):
            v = int(x.group(1), 16)
            if not CODE_LO <= v < DATA_LO or v in NOT_ADDRESSES:
                continue
            all_addresses.add(v)
            t = m.tr(v)
            if t is None:
                errors.append('%s: no GOG address for %08X' % (f, v))
            else:
                literals['%08X' % v] = '%08X' % t
    literals['%08X' % steam.stamp] = '%08X' % gog.stamp

    # expected byte runs of the SiteDefs (name, va, len, bytes), wherever they are declared
    arrays = {}

    def keep(f, key, new):
        if arrays.setdefault(f, {}).setdefault(key, new.hex()) != new.hex():
            errors.append('%s: two different GOG forms for %s' % (f, key))

    for f, s in texts.items():
        for x in SITE.finditer(s):
            va, data = int(x.group(1), 16), parse_bytes(x.group(3))
            gva = m.tr(va)  # data keeps its address, but a code pointer stored there moved
            if gva is None or steam.read(va, len(data)) is None:
                continue
            have = steam.read(va, len(data))
            if have != data:
                errors.append('%s: site %08X does not match the Steam file' % (f, va))
                continue
            new = gog.read(gva, len(data))
            if not m.equivalent(data, va, new, gva):
                errors.append('%s: site %08X -> %08X differs beyond moved addresses: %s / %s' % (f, va, gva, data.hex(' '), new.hex(' ')))
            elif new != data:
                keep(f, site_key(x), new)

    # byte arrays: where do they stand in the Steam file (a check), or at which site are they written (a replacement)
    named = {}
    for f, s in texts.items():
        for x in re.finditer(r'(k[A-Za-z0-9_]+)\s*=\s*(0x[0-9A-Fa-f]{6,8})', s):
            named[x.group(1)] = int(x.group(2), 16)
        for x in re.finditer(r'(k[A-Za-z0-9_]+)\s*=\s*\{\s*"[^"]*",\s*(0x[0-9A-Fa-f]+)', s):
            named[x.group(1)] = int(x.group(2), 16)
    sitevas = set(all_addresses)
    for f, s in texts.items():
        sitevas |= {int(x.group(1), 16) for x in SITE.finditer(s)}
    sitevas |= {v + 16 for v in list(sitevas)} | {v + 5 for v in list(sitevas)}
    # replacement code: which site it is written over
    written_at = {'kReflectionBiasFixed': 'kSiteReflectionBias', 'kInputCommitSwapped': 'kSiteInputCommit',
                  'kInputPollSwapped': 'kSiteInputPoll', 'kEffectStepAFixed': 'kSiteEffectStepA',
                  'kEffectStepBFixed': 'kSiteEffectStepB', 'kByteTextFixed': 'kSiteByteText'}
    for f, s in texts.items():
        for x in ARRAY.finditer(s):
            name, body = x.group(1), x.group(2)
            data = parse_bytes(body)
            if len(data) < 3 or len(set(data)) == 1:
                continue
            if name in written_at:
                at = named.get(written_at[name])
                if at is None:
                    errors.append('%s: no address for the replacement %s' % (f, name))
                    continue
                new = m.convert(data, at)
                if new != data:
                    keep(f, 'array ' + name, new)
                continue
            hits = sorted(v for v in sitevas if steam.read(v, len(data)) == data)
            if not hits:
                continue  # not game bytes (a table of the mod's own)
            news = {gog.read(m.tr(v), len(data)) for v in hits if m.tr(v) is not None and
                    m.equivalent(data, v, gog.read(m.tr(v), len(data)), m.tr(v))}
            if len(news) != 1:
                errors.append('%s: %s at %s has no single GOG form' % (f, name, ', '.join('%08X' % v for v in hits[:4])))
                continue
            new = news.pop()
            if new != data:
                keep(f, 'array ' + name, new)

    for n in sorted(set(m.notes)):
        print('note', n)
    for e in errors:
        print('ERROR', e)
    print('%d addresses, %d moved; %d byte runs change' %
          (len(literals), sum(1 for k, v in literals.items() if k != v), sum(len(v) for v in arrays.values())))
    if errors:
        sys.exit(1)
    json.dump({'literals': literals, 'arrays': arrays}, open(os.path.join(ROOT, 'tools', 'gog_map.json'), 'w'),
              indent=1, sort_keys=True)


if __name__ == '__main__':
    main()
