# -*- coding: utf-8 -*-
"""The F10 menu without the game and without Windows: the mod's own code runs in a processor emulator (unicorn), the drawing
primitives and the Windows calls it makes are answered here, and the menu's frames come out as pictures.

    python3 tools/menu_preview/preview.py EXE GAMEDIR OUTDIR [script ...]

EXE is DP.exe 1.01b, GAMEDIR a folder laid out like the game's (UltimateFix/fonts, menu, lang, mods ...), nothing in it is
written. Needs unicorn, Pillow and pefile, and build/preview/menu.dll from `make menu-preview`. A script is a text file: one
command a line, see run().

What it does not show: ClearType, the real fonts of a Windows without the mod's fonts, the game's own picture."""
import ctypes, os, struct, subprocess, sys, time
import pefile
from PIL import Image, ImageChops, ImageDraw, ImageFont
from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE, UC_HOOK_MEM_INVALID
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
BUILD = os.path.join(ROOT, 'build', 'preview')
SS = 4  # shapes with soft edges are drawn this much larger, then brought down
VK = dict(LBUTTON=1, RBUTTON=2, BACK=8, TAB=9, ENTER=13, SHIFT=16, CTRL=17, ESC=27, SPACE=32, PGUP=33, PGDN=34, LEFT=37, UP=38,
          RIGHT=39, DOWN=40, DEL=46, F1=112, F3=114, F9=120, F10=121)
PAD = {n: 1 << i for i, n in enumerate('UP DOWN LEFT RIGHT A B LB RB LT RT Y OPEN X R3 L3'.split())}
STOP, TRAPS, FLD, HEAP, STACK, MEM = 0x7F000000, 0x7F001000, 0x7F000100, 0x60000000, 0x6F000000, 0x7F000200


def icon_table(done=[]):
    """number: (strokes, rings, line width), read from src/ui/icon_shapes.h"""
    if done: return done[0]
    import re
    t = open(os.path.join(ROOT, 'src', 'ui', 'icon_shapes.h'), encoding='utf-8').read()
    names = re.search(r'enum Icon \{(.*?)\}', t, re.S)[1].replace(' ', '').split(',')
    lists = {}
    for m in re.finditer(r'static const (?:IconStroke|Ring) (\w+)\[\] = \{(.*?)\};', t, re.S):
        lists[m[1]] = [tuple(float(v.strip().rstrip('f')) for v in g.split(',')) for g in re.findall(r'\{([^{}]*)\}', m[2])]
    out = {}
    for i, n in enumerate(names):
        line = re.search(r'case %s: (.*?) break;' % n, t)[1]
        s, r, w = (re.search(p, line) for p in (r'\bs = (\w+)', r'\bring = (\w+)', r'width = ([\d.]+)f'))
        out[i] = lists[s[1] if s else 'search'], lists[r[1]] if r else [], float(w[1]) if w else 0.105
    done.append(out)
    return out


class Menu:
    def __init__(self, exe, game, scale=1.0, hidpi=1):
        self.game, self.scale = game, scale
        self.w, self.h = int(1280 * scale), int(720 * scale)
        self.keys, self.mouse, self.ticks = set(), (640, 700), 100000
        self.ini, self.fade, self.log = {}, 1.0, []
        self.fonts, self.textures, self.texts, self.files, self.finds = {}, {}, [], {}, {}
        self.missing = {}
        self.pad = None
        u = self.u = Uc(UC_ARCH_X86, UC_MODE_32)
        u.mem_map(0x400000, 0x1C00000)  # the game: its code, its data and what follows them
        pe = pefile.PE(exe, fast_load=True)
        for s in pe.sections:
            u.mem_write(0x400000 + s.VirtualAddress, s.get_data()[:max(s.Misc_VirtualSize, s.SizeOfRawData)])
        u.mem_write(0x400000, pe.header)
        dll = os.path.join(BUILD, 'menu.dll')
        pe = pefile.PE(dll)
        self.base = pe.OPTIONAL_HEADER.ImageBase
        size = (pe.OPTIONAL_HEADER.SizeOfImage + 0xFFFF) & ~0xFFFF
        u.mem_map(self.base, size)
        for s in pe.sections:
            if s.SizeOfRawData:
                u.mem_write(self.base + s.VirtualAddress, s.get_data())
        u.mem_map(0x7F000000, 0x10000)
        u.mem_map(HEAP, 0x4000000)
        u.mem_map(STACK, 0x200000)
        self.heap = HEAP
        self.traps = []
        self.sizes = self.import_sizes()
        for d in pe.DIRECTORY_ENTRY_IMPORT:
            for i in d.imports:
                self.w32(i.address, self.trap(i.name.decode()))
        self.symbols = {}
        out = subprocess.run(['i686-w64-mingw32-nm', '-C', dll], capture_output=True, text=True).stdout
        for line in out.splitlines():
            p = line.split(' ', 2)
            if len(p) == 3 and p[0]:
                self.symbols[p[2]] = int(p[0], 16)
        u.mem_write(FLD, b'\xD9\x05' + struct.pack('<I', MEM) + b'\xC3')
        self.hooks = {}
        for name in ('OverlayBegin OverlayEnd FillRect FillRound FillRoundFramed FillGradient DrawIcon Switch TextFit ImageTexture '
                     'DrawImage SetOverlayFade').split():
            self.hook('ufx::ui::' + name + '(', getattr(self, name))
        self.hook('DrawTextRaw(', self.DrawTextRaw)
        self.hook('TextWidthRaw(', self.TextWidthRaw)
        self.hooks[next(v for k, v in self.symbols.items() if k.endswith('::PadFrame()'))] = self.PadFrame
        self.hook('ufx::Log(', self.Log)
        self.hook('ufx::ui::VideoCardName(', lambda a: self.put_a(self.u32(a), 'GeForce RTX 3060'))
        u.hook_add(UC_HOOK_CODE, self.on_trap, begin=TRAPS, end=TRAPS + 0xFFF)
        for at in self.hooks:
            u.hook_add(UC_HOOK_CODE, self.on_hook, begin=at, end=at)
        u.hook_add(UC_HOOK_MEM_INVALID, self.on_bad)
        self.w32(self.sym('ufx::r_dummy') if 'ufx::r_dummy' in self.symbols else MEM + 16, 0)
        window = 0x00010001
        self.w32(self.game_window(), window)
        self.window = window
        paths = self.sym('ufx::g_paths')
        for i, p in enumerate(('C:\\game\\', 'C:\\game\\UltimateFix\\', 'C:\\game\\UltimateFix.ini', 'C:\\game\\UltimateFix\\savebackups\\')):
            self.put_w(paths + i * 520, p)
        self.new_picture(None)

    # ---- memory
    def u32(self, a): return struct.unpack('<I', self.u.mem_read(a, 4))[0]
    def i32(self, a): return struct.unpack('<i', self.u.mem_read(a, 4))[0]
    def f32(self, a): return struct.unpack('<f', self.u.mem_read(a, 4))[0]
    def w32(self, a, v): self.u.mem_write(a, struct.pack('<I', v & 0xFFFFFFFF))
    def wstr(self, a, n=4096):
        if not a: return ''
        out = bytearray()
        while len(out) < 2 * n:
            c = self.u.mem_read(a + len(out), 2)
            if c == b'\0\0': break
            out += c
        return out.decode('utf-16le', 'replace')
    def astr(self, a, n=4096):
        out = bytearray()
        while a and len(out) < n:
            c = self.u.mem_read(a + len(out), 1)
            if c == b'\0': break
            out += c
        return out.decode('utf-8', 'replace')
    def put_w(self, a, s): self.u.mem_write(a, s.encode('utf-16le') + b'\0\0')
    def put_a(self, a, s): self.u.mem_write(a, s.encode('utf-8') + b'\0')
    def alloc(self, n):
        a = self.heap
        self.heap += (n + 15) & ~15
        return a
    def sym(self, name):
        if name in self.symbols: return self.symbols[name]
        for k, v in self.symbols.items():
            if k.startswith(name): return v
        raise KeyError(name)
    def game_window(self):  # kGameWindowVa of base.h
        out = subprocess.run(['grep', '-rhoE', 'kGameWindowVa *= *0x[0-9A-Fa-f]+', os.path.join(ROOT, 'src')], capture_output=True, text=True).stdout
        return int(out.split('=')[1].split()[0], 16)

    # ---- calls
    def import_sizes(self):
        sizes = {}
        import glob
        objects = glob.glob(os.path.join(ROOT, 'build', 'obj', '*.o'))
        out = subprocess.run(['i686-w64-mingw32-nm', '-u'] + objects, capture_output=True, text=True).stdout
        for line in out.split():
            if '@' in line and line.rsplit('@', 1)[1].isdigit():
                name, n = line.rsplit('@', 1)
                sizes[name[7:] if name.startswith('__imp__') else name[1:]] = int(n)
        return sizes
    def trap(self, name):
        self.traps.append(name)
        return TRAPS + (len(self.traps) - 1) * 4
    def on_trap(self, u, at, size, _):
        name = self.traps[(at - TRAPS) // 4]
        esp = u.reg_read(UC_X86_REG_ESP)
        f = getattr(self, 'W_' + name, None)
        if f is None:
            self.missing[name] = self.missing.get(name, 0) + 1
            r = 0
        else:
            r = f(esp + 4)
        u.reg_write(UC_X86_REG_EAX, (r or 0) & 0xFFFFFFFF)
        u.reg_write(UC_X86_REG_ESP, esp + 4 + self.sizes.get(name, 0))
        u.reg_write(UC_X86_REG_EIP, self.u32(esp))
    def hook(self, prefix, f):
        found = [v for k, v in self.symbols.items() if prefix in k and k.split(prefix)[0] in ('', 'ufx::ui::', 'float ', 'ufx::')]
        if not found: raise SystemExit('no symbol ' + prefix)
        for a in found: self.hooks[a] = f
    def on_hook(self, u, at, size, _):
        esp = u.reg_read(UC_X86_REG_ESP)
        r = self.hooks[at](esp + 4)
        if isinstance(r, float):
            u.mem_write(MEM, struct.pack('<f', r))
            u.reg_write(UC_X86_REG_EIP, FLD)
            return
        u.reg_write(UC_X86_REG_EAX, (int(r) if r else 0) & 0xFFFFFFFF)
        u.reg_write(UC_X86_REG_ESP, esp + 4)
        u.reg_write(UC_X86_REG_EIP, self.u32(esp))
    def on_bad(self, u, kind, a, size, value, _):
        eip = u.reg_read(UC_X86_REG_EIP)
        near = max((v, k) for k, v in self.symbols.items() if v <= eip)
        print('bad access to %08X from %08X (%s+%X)' % (a, eip, near[1], eip - near[0]))
        return False
    def call(self, name, *args):
        esp = STACK + 0x1F0000
        for a in reversed(args):
            esp -= 4
            self.w32(esp, a)
        esp -= 4
        self.w32(esp, STOP)
        self.u.reg_write(UC_X86_REG_ESP, esp)
        self.u.emu_start(self.sym(name), STOP)
        return self.u.reg_read(UC_X86_REG_EAX)

    # ---- the picture
    def new_picture(self, back):
        self.im = back.resize((self.w, self.h)).convert('RGB') if back else Image.new('RGB', (self.w, self.h), (90, 84, 78))
    def colour(self, c):
        return ((c >> 16) & 255, (c >> 8) & 255, c & 255), (c >> 24) / 255.0 * self.fade
    def snap(self, x, w):
        s = self.scale
        a = round(x * s + 1e-4)
        n = w * s
        return a, (a + max(1, round(n))) if n < 3 else round((x + w) * s + 1e-4)
    def paint(self, mask, at, c):
        rgb, a = self.colour(c)
        if a <= 0: return
        if a < 1: mask = mask.point(lambda v: int(v * a + 0.5))
        self.im.paste(rgb, at, mask)
    def FillRect(self, p):
        x, y, w, h = (self.f32(p + 4 * i) for i in range(4))
        if w == 0 or h == 0: return
        (x0, x1), (y0, y1) = self.snap(x, w), self.snap(y, h)
        if x1 > x0 and y1 > y0: self.paint(Image.new('L', (x1 - x0, y1 - y0), 255), (x0, y0), self.u32(p + 16))
    def rounded(self, x0, y0, x1, y1, r, c):
        if x1 <= x0 or y1 <= y0: return
        w, h = int(x1 - x0), int(y1 - y0)
        m = Image.new('L', (w * SS, h * SS), 0)
        ImageDraw.Draw(m).rounded_rectangle((0, 0, w * SS - 1, h * SS - 1), min(r, w / 2, h / 2) * SS, 255)
        self.paint(m.resize((w, h), Image.BOX), (int(x0), int(y0)), c)
    def FillRound(self, p):
        x, y, w, h, r = (self.f32(p + 4 * i) for i in range(5))
        (x0, x1), (y0, y1) = self.snap(x, w), self.snap(y, h)
        self.rounded(x0, y0, x1, y1, r * self.scale, self.u32(p + 20))
    def FillRoundFramed(self, p):
        x, y, w, h, r = (self.f32(p + 4 * i) for i in range(5))
        (x0, x1), (y0, y1), b = self.snap(x, w), self.snap(y, h), max(1, round(self.f32(p + 28) * self.scale))
        self.rounded(x0, y0, x1, y1, r * self.scale, self.u32(p + 24))
        self.rounded(x0 + b, y0 + b, x1 - b, y1 - b, max(0, r * self.scale - b), self.u32(p + 20))
    def FillGradient(self, p):
        x, y, w, h = (self.f32(p + 4 * i) for i in range(4))
        a, b, across = self.u32(p + 16), self.u32(p + 20), self.u32(p + 24) & 255
        (x0, x1), (y0, y1) = self.snap(x, w), self.snap(y, h)
        n = (x1 - x0) if across else (y1 - y0)
        if n < 1: return
        ca, cb = self.colour(a), self.colour(b)
        m = Image.new('L', (n, 1) if across else (1, n))
        m.putdata([int(255 * (ca[1] + (cb[1] - ca[1]) * (i + 0.5) / n) + 0.5) for i in range(n)])
        self.im.paste(ca[0], (x0, y0), m.resize((x1 - x0, y1 - y0)))
    def DrawIcon(self, p):
        icon, x, y, size = self.u32(p), self.f32(p + 4), self.f32(p + 8), self.f32(p + 12)
        px = int(size * self.scale + 0.5)
        strokes, rings, wide = icon_table()[icon]
        n = px * SS
        m = Image.new('L', (n, n))
        d = ImageDraw.Draw(m)
        w = max(1, int(n * wide))
        for a, b, c, e in strokes:
            d.line((a * n, b * n, c * n, e * n), 255, w)
            for u, v in ((a, b), (c, e)): d.ellipse((u * n - w / 2, v * n - w / 2, u * n + w / 2, v * n + w / 2), 255)
        for a, b, r in rings: d.ellipse(((a - r) * n - w / 2, (b - r) * n - w / 2, (a + r) * n + w / 2, (b + r) * n + w / 2), None, 255, w)
        self.paint(m.resize((px, px), Image.BOX), (round(x * self.scale), round(y * self.scale)), self.u32(p + 16))
    def Switch(self, p):
        x, y, on, travel, light = self.f32(p), self.f32(p + 4), self.u32(p + 8) & 255, self.f32(p + 12), self.u32(p + 16) & 255
        (x0, x1), (y0, y1) = self.snap(x, 44), self.snap(y, 22)
        i = round(3 * self.scale)
        k = y1 - y0 - 2 * i
        self.rounded(x0, y0, x1, y1, (y1 - y0) / 2, 0xFFC8203A if on else 0xFF7C7C82 if light else 0xFF56565C)
        a = x1 - i - k if on else x0 + i
        self.rounded(a, y0 + i, a + k, y0 + i + k, k / 2, 0xFFFFFFFF)

    # ---- text
    def font(self, px, weight, text=''):
        name = {1700: 'FiraSansExtraCondensed-Bold', 1800: 'FiraSansExtraCondensed-ExtraBold', 500: 'FiraSans-Medium', 600: 'FiraSans-SemiBold'}.get(weight, 'FiraSans-Regular')
        k = (name, px)
        if k not in self.fonts: self.fonts[k] = ImageFont.truetype(os.path.join(self.game, 'UltimateFix', 'fonts', name + '.ttf'), px)
        return self.fonts[k]
    def width(self, s, px, weight): return int(self.font(px, weight).getlength(s) + 0.99)
    def fpx(self, px): return max(1, int(px * self.scale + 0.5))
    def TextWidthRaw(self, p):
        s = self.wstr(self.u32(p))
        return self.width(s, self.fpx(self.i32(p + 4)), self.i32(p + 8)) / self.scale if s else 0.0
    def TextFit(self, p):
        s, n = self.wstr(self.u32(p)), self.i32(p + 4)
        px, weight, room = self.fpx(self.i32(p + 12)), self.i32(p + 16), self.f32(p + 8) * self.scale
        f, k = self.font(px, weight), 0
        while k < min(n, len(s)) and f.getlength(s[:k + 1]) <= room: k += 1
        return k
    def DrawTextRaw(self, p):
        s, x, y, c, px, weight = self.wstr(self.u32(p)), self.f32(p + 4), self.f32(p + 8), self.u32(p + 12), self.fpx(self.i32(p + 16)), self.i32(p + 20)
        if not s: return 0.0
        f, w = self.font(px, weight), self.width(s, px, weight)
        if self.fade > 0: self.texts.append((s, x, y, w / self.scale, self.i32(p + 16), weight))
        asc, desc = f.getmetrics()
        m = Image.new('L', (w + 8, asc + desc + 8))
        ImageDraw.Draw(m).text((4, 4), s, 255, f)
        X, Y = round(x * self.scale + 1e-4), round(y * self.scale + (px * 1.33 - asc - desc) / 2)
        self.paint(m, (X - 4, Y - 4), c)
        return w / self.scale

    # ---- pictures
    def path(self, p):
        if not p.lower().startswith('c:\\game\\'): return None
        return os.path.join(self.game, *p[8:].split('\\'))
    def ImageTexture(self, p):
        path = self.path(self.wstr(self.u32(p)))
        if path not in self.textures:
            try: im = Image.open(path).convert('RGBA')
            except Exception: im = None
            self.textures[path] = (0x50000000 + len(self.textures) + 1, im)
        h, im = self.textures[path]
        if not im: return 0
        for a, v in ((self.u32(p + 4), im.width), (self.u32(p + 8), im.height)):
            if a: self.w32(a, v)
        return h
    def DrawImage(self, p):
        im = next((i for h, i in self.textures.values() if h == self.u32(p)), None)
        if im is None: return
        x, y, w, h, u0, v0, u1, v1 = (self.f32(p + 4 + 4 * i) for i in range(8))
        (x0, x1), (y0, y1) = self.snap(x, w), self.snap(y, h)
        im = im.resize((x1 - x0, y1 - y0), Image.LANCZOS, (u0 * im.width, v0 * im.height, u1 * im.width, v1 * im.height))
        a = (self.u32(p + 36) >> 24) / 255.0 * self.fade
        self.im.paste(im.convert('RGB'), (x0, y0), im.getchannel('A').point(lambda v: int(v * a)))
    def OverlayBegin(self, p): return 1
    def OverlayEnd(self, p): return 0
    def SetOverlayFade(self, p): self.fade = max(0.0, min(1.0, self.f32(p)))
    def Log(self, p):
        self.log.append(self.fmt(self.astr(self.u32(p)), p + 4, False))

    def PadFrame(self, p):
        bits, self.pad = self.pad or 0, None
        if bits: self.u.mem_write(self.sym('ufx::ui::(anonymous namespace)::g_padMode'), b'\1')
        return bits

    # ---- Windows
    def fmt(self, f, args, wide):
        out, i = '', 0
        while i < len(f):
            if f[i] != '%':
                out += f[i]; i += 1; continue
            i += 1; spec = ''
            while f[i] in '-0123456789.lh#': spec += f[i]; i += 1
            c = f[i]; i += 1
            if c == '%': out += '%'; continue
            if c == 'f':
                v = struct.unpack('<d', self.u.mem_read(args, 8))[0]; args += 8
                out += ('%' + spec + 'f') % v; continue
            v = self.u32(args); args += 4
            long = 'l' in spec
            spec = spec.replace('l', '').replace('h', '')
            if c in 'di': out += ('%' + spec + 'd') % (v - (1 << 32) if v >> 31 else v)
            elif c in 'uxX': out += ('%' + spec + c.replace('u', 'd')) % v
            elif c in 'sS': out += ('%' + spec + 's') % (self.wstr(v) if long or (c == 's') == wide else self.astr(v))
            elif c in 'cC': out += chr(v & 0xFFFF)
            else: out += '?'
        return out
    def W_wsprintfW(self, p):
        s = self.fmt(self.wstr(self.u32(p + 4)), p + 8, True); self.put_w(self.u32(p), s); return len(s)
    def W_wsprintfA(self, p):
        s = self.fmt(self.astr(self.u32(p + 4)), p + 8, False); self.put_a(self.u32(p), s); return len(s)
    def W_lstrlenW(self, p): return len(self.wstr(self.u32(p)))
    def W_lstrlenA(self, p): return len(self.astr(self.u32(p)).encode())
    def W_lstrcpyW(self, p): self.put_w(self.u32(p), self.wstr(self.u32(p + 4))); return self.u32(p)
    def W_lstrcpyA(self, p): self.put_a(self.u32(p), self.astr(self.u32(p + 4))); return self.u32(p)
    def W_lstrcpynW(self, p): self.put_w(self.u32(p), self.wstr(self.u32(p + 4))[:max(0, self.i32(p + 8) - 1)]); return self.u32(p)
    def W_lstrcatW(self, p): self.put_w(self.u32(p) + 2 * len(self.wstr(self.u32(p))), self.wstr(self.u32(p + 4))); return self.u32(p)
    def W_lstrcmpW(self, p):
        a, b = self.wstr(self.u32(p)), self.wstr(self.u32(p + 4)); return (a > b) - (a < b)
    def W_lstrcmpiW(self, p):
        a, b = self.wstr(self.u32(p)).lower(), self.wstr(self.u32(p + 4)).lower(); return (a > b) - (a < b)
    def W_lstrcmpA(self, p):
        a, b = self.astr(self.u32(p)), self.astr(self.u32(p + 4)); return (a > b) - (a < b)
    def W_CharLowerW(self, p): self.put_w(self.u32(p), self.wstr(self.u32(p)).lower()); return self.u32(p)
    def W_GetModuleHandleW(self, p): return 0 if self.u32(p) else 0x400000
    def W_GetTickCount(self, p): return self.ticks
    def W_QueryPerformanceFrequency(self, p): self.u.mem_write(self.u32(p), struct.pack('<q', 1000)); return 1
    def W_QueryPerformanceCounter(self, p): self.u.mem_write(self.u32(p), struct.pack('<q', self.ticks)); return 1
    def W_GetAsyncKeyState(self, p): return 0x8000 if self.i32(p) in self.keys else 0
    def W_GetKeyState(self, p): return 0
    def W_GetForegroundWindow(self, p): return self.window
    def W_GetWindowThreadProcessId(self, p): return 1
    def W_GetCurrentThreadId(self, p): return 1
    def W_ScreenToClient(self, p): return 1
    def W_GetCursorPos(self, p): self.u.mem_write(self.u32(p), struct.pack('<ii', *map(int, self.mouse))); return 1
    def W_MapVirtualKeyExW(self, p): return self.u32(p)
    def W_ToUnicodeEx(self, p):
        v = self.u32(p); self.put_w(self.u32(p + 12), chr(v).lower()); return 1
    def W_GetSystemMetrics(self, p): return {0: 1920, 1: 1080}.get(self.i32(p), 0)
    def W_IsBadReadPtr(self, p): return 1
    def W_InterlockedExchange(self, p): v = self.u32(self.u32(p)); self.w32(self.u32(p), self.u32(p + 4)); return v
    def W_MulDiv(self, p): return self.i32(p) * self.i32(p + 4) // max(1, self.i32(p + 8))
    def W_HeapAlloc(self, p): return self.alloc(self.u32(p + 8) + 16)
    def W_VirtualAlloc(self, p): return self.alloc(self.u32(p + 4) + 4096)
    def W_LocalAlloc(self, p): return self.alloc(self.u32(p + 4) + 16)
    def W_GetNativeSystemInfo(self, p): self.u.mem_write(self.u32(p), b'\0' * 36); self.w32(self.u32(p) + 20, 16); return 0
    def W_GetProcessHeap(self, p): return 1
    def W_HeapFree(self, p): return 1
    def W_VirtualFree(self, p): return 1
    def W_VirtualQuery(self, p): return 0
    def W_MultiByteToWideChar(self, p):
        n = self.i32(p + 12)
        data = self.astr(self.u32(p + 8)).encode('utf-8') if n < 0 else bytes(self.u.mem_read(self.u32(p + 8), n))
        s = data.decode('utf-8', 'replace') + ('\0' if n < 0 else '')
        if self.i32(p + 20): self.u.mem_write(self.u32(p + 16), s.encode('utf-16le')[:2 * self.i32(p + 20)])
        return len(s)
    def W_GetWindowRect(self, p): self.u.mem_write(self.u32(p + 4), struct.pack('<4i', 0, 0, self.w, self.h)); return 1
    def W_GetUserDefaultUILanguage(self, p): return 0x22
    def ini_of(self, path):
        if path.lower().endswith('defaults.tmp'):
            d, section = {}, ''
            for line in self.files.get(path, b'').decode('utf-8', 'replace').splitlines():
                if line.startswith('['): section = line[1:line.index(']')].lower()
                elif '=' in line and not line.startswith(';'): d[(section, line.split('=')[0].strip().lower())] = line.split('=', 1)[1].strip()
            return d
        if path.lower().endswith('ultimatefix.ini'): return self.ini
        d, section = {}, ''
        try: text = open(self.path(path), encoding='utf-8').read()
        except Exception: return d
        for line in text.splitlines():
            if line.startswith('['): section = line[1:line.index(']')].lower()
            elif '=' in line: d[(section, line.split('=')[0].strip().lower())] = line.split('=', 1)[1].strip()
        return d
    def W_GetPrivateProfileIntW(self, p):
        path = self.wstr(self.u32(p + 12))
        if not hasattr(self, 'cache') or self.cache[0] != path or path.lower().endswith('ultimatefix.ini'): self.cache = (path, self.ini_of(path))
        v = self.cache[1].get((self.wstr(self.u32(p)).lower(), self.wstr(self.u32(p + 4)).lower()))
        try: return int(v)
        except (TypeError, ValueError): return self.u32(p + 8)
    def W_GetPrivateProfileStringW(self, p):
        v = self.ini_of(self.wstr(self.u32(p + 20))).get((self.wstr(self.u32(p)).lower(), self.wstr(self.u32(p + 4)).lower()), self.wstr(self.u32(p + 8)))
        v = v[:max(0, self.u32(p + 16) - 1)]; self.put_w(self.u32(p + 12), v); return len(v)
    def W_WritePrivateProfileStringW(self, p):
        self.ini[(self.wstr(self.u32(p)).lower(), self.wstr(self.u32(p + 4)).lower())] = self.wstr(self.u32(p + 8)); return 1
    def W_CreateFileW(self, p):
        path = self.wstr(self.u32(p))
        h = 0x300 + 4 * len(self.finds) + 4
        if self.u32(p + 4) & 0x40000000:
            self.files[path] = b''; self.finds[h] = ['w', path]; self.cache = ('', {}); return h
        try: data = open(self.path(path), 'rb').read()
        except Exception: return 0xFFFFFFFF
        self.finds[h] = ['r', data, 0]; return h
    def W_WriteFile(self, p):
        f = self.finds.get(self.u32(p)); n = self.u32(p + 8)
        if f and f[0] == 'w': self.files[f[1]] += bytes(self.u.mem_read(self.u32(p + 4), n))
        if self.u32(p + 12): self.w32(self.u32(p + 12), n)
        return 1
    def W_ReadFile(self, p):
        f = self.finds[self.u32(p)]; part = f[1][f[2]:f[2] + self.u32(p + 8)]; f[2] += len(part)
        self.u.mem_write(self.u32(p + 4), part); self.w32(self.u32(p + 12), len(part)); return 1
    def W_GetFileSize(self, p): return len(self.finds[self.u32(p)][1])
    def W_GetFileSizeEx(self, p): self.u.mem_write(self.u32(p + 4), struct.pack('<q', len(self.finds[self.u32(p)][1]))); return 1
    def W_CloseHandle(self, p): return 1
    def W_FindClose(self, p): return 1
    def W_GetFileAttributesW(self, p):
        path = self.path(self.wstr(self.u32(p)))
        return 0xFFFFFFFF if not path or not os.path.exists(path) else 0x10 if os.path.isdir(path) else 0x80
    def find(self, h, to):
        f = self.finds[h]
        if not f[1]: return 0
        name, isdir = f[1].pop(0)
        self.u.mem_write(to, struct.pack('<I', 0x10 if isdir else 0x80) + b'\0' * 40)
        self.put_w(to + 44, name); return 1
    def W_FindFirstFileW(self, p):
        import fnmatch
        pattern = self.wstr(self.u32(p)); folder, mask = pattern.rsplit('\\', 1); folder = self.path(folder + '\\')
        if not folder or not os.path.isdir(folder): return 0xFFFFFFFF
        names = [(n, os.path.isdir(os.path.join(folder, n))) for n in sorted(os.listdir(folder)) if mask in ('*', '*.*') or fnmatch.fnmatch(n.lower(), mask.lower())]
        h = 0x300 + 4 * len(self.finds) + 4
        self.finds[h] = ['f', names]
        return h if self.find(h, self.u32(p + 4)) else 0xFFFFFFFF
    def W_FindNextFileW(self, p): return self.find(self.u32(p), self.u32(p + 4))

    # ---- frames
    def frame(self, back=None):
        self.ticks += 16
        self.fade, self.texts = 1.0, []
        self.new_picture(back)
        self.call('ufx::ui::OnFrame(void*)', 0)
    def stats(self, back):
        """the frame statistics panel over a plain frame, with made-up numbers"""
        for i in range(140):
            v = 6.0 + (i * 7 % 11) * 0.12
            self.call('ufx::ui::FrameStatsPush(double)', *struct.unpack('<2I', struct.pack('<d', 14.6 if i == 100 else v)))
        self.ticks += 1000
        a = [w for v in (6.37, 5.08, 0.0, 0.79, 14.6, 6.02) for w in struct.unpack('<2I', struct.pack('<d', v))]
        for _ in range(2):
            self.frame(back)
            self.call('ufx::ui::FrameStatsPanel(void*, double', 1, *a)
    def update(self, state):
        """the start card's news: 1 out, 2 downloading, 3 installed, 4 failed"""
        text = self.alloc(16); self.put_a(text, '1.0.1')
        for name, r in (('ufx::UpdateState(', state), ('ufx::UpdateVersion(', text)):
            at = self.sym(name)
            if at not in self.hooks: self.u.hook_add(UC_HOOK_CODE, self.on_hook, begin=at, end=at)
            self.hooks[at] = lambda a, r=r: r
    def tap(self, *names):
        codes = {VK[n] if n in VK else ord(n) for n in names}
        self.keys |= codes; self.frame(); self.keys -= codes; self.frame()
    def settle(self, back=None):
        for _ in range(3): self.ticks += 200; self.frame(back)


# The commands of a script:
#   lang en|uk          the menu's language          back FILE    the picture behind the menu
#   key NAME [NAME..]   keys pressed together        type WORD    keys one after another
#   pad NAME [NAME..]   the pad's buttons one after another (as the menu names them: A B X Y LB RB LT RT ...)
#   config              the settings only, no menu   stats NAME   a picture with the frame statistics panel
#   update N            the start card's news          pads         a gamepad was seen
#   grab / drop         the left button goes down, up
#   wait MS             time passes
#   mouse X Y           the mouse there              click X Y    and its left button
#   set FIELD VALUE     an ini value: section.key=v before the start       open   starts the mod's code and opens the menu
#   shot NAME           a picture of the frame       text         prints the texts of the frame with their places
def run(menu, script, out):
    back = None
    for line in script.splitlines():
        a = line.split()
        if not a or a[0].startswith('#'): continue
        c = a[0]
        if c == 'lang': menu.ini[('menu', 'language')] = '1' if a[1] == 'en' else '0'
        elif c == 'set': menu.ini[tuple(a[1].lower().split('.'))] = a[2]
        elif c == 'back': back = Image.open(a[1]).convert('RGB')
        elif c == 'open':
            menu.call('ufx::LoadConfig(', menu.sym('ufx::g_paths') + 1040)
            menu.call('ufx::ScanMods()')
            menu.tap('F10')
        elif c == 'config': menu.call('ufx::LoadConfig(', menu.sym('ufx::g_paths') + 1040)
        elif c == 'update': menu.update(int(a[1]))
        elif c == 'pads': menu.w32(menu.sym('ufx::ui::(anonymous namespace)::g_padSeenAt'), 1); menu.w32(menu.sym('ufx::ui::(anonymous namespace)::r_joyGetPosEx'), 1)
        elif c == 'grab': menu.keys.add(1); menu.frame()
        elif c == 'drop': menu.keys.discard(1); menu.frame()
        elif c == 'wait': menu.ticks += int(a[1]); menu.frame(back)
        elif c == 'stats': menu.stats(back); menu.im.save(os.path.join(out, a[1] + '.png'))
        elif c == 'key': menu.tap(*a[1:])
        elif c == 'pad':
            for n in a[1:]:
                menu.pad = PAD[n]; menu.frame()
        elif c == 'type':
            for ch in a[1].upper(): menu.tap(ch)
        elif c in ('mouse', 'click'):
            menu.mouse = (float(a[1]) * menu.scale, float(a[2]) * menu.scale); menu.frame()
            if c == 'click': menu.tap('LBUTTON')
        elif c == 'shot':
            menu.settle(back); menu.im.save(os.path.join(out, a[1] + '.png'))
        elif c == 'text':
            menu.settle(back)
            for t in menu.texts: print('%6.1f %6.1f %6.1f %3d %4d  %s' % (t[1], t[2], t[3], t[4], t[5], t[0]))
        else: raise SystemExit('unknown command: ' + line)


if __name__ == '__main__':
    if len(sys.argv) < 5: raise SystemExit(__doc__)
    os.makedirs(sys.argv[3], exist_ok=True)
    for name in sys.argv[4:]:
        t = time.time()
        m = Menu(sys.argv[1], sys.argv[2], float(os.environ.get('SCALE', '1')))
        run(m, open(name, encoding='utf-8').read(), sys.argv[3])
        print('%s: %.1f s; not answered: %s' % (os.path.basename(name), time.time() - t, ', '.join(sorted(m.missing)) or 'nothing'))
        if os.environ.get('LOG'): print('\n'.join(m.log))
