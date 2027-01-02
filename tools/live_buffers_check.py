# -*- coding: utf-8 -*-
"""Checks the change of resolution and shadows in a running game (src/modules/live_buffers.cpp) without the game: the game's own
code of DP.exe makes its drawing buffers on a make-believe video card, then the mod's code changes them.

    make menu-preview; python3 tools/live_buffers_check.py DP.exe GAMEDIR

Every texture is counted: what is alive, who holds it, how much memory it takes. What it does not show: the picture."""
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'menu_preview'))
import preview
from preview import Menu, UC_X86_REG_ESP, UC_X86_REG_ECX, UC_X86_REG_EIP, STACK, STOP
from unicorn import UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.x86_const import UC_X86_REG_FPCW

SCENE, POST = 0x68000000, 0x68010000
BYTES = {21: 4, 75: 4, 113: 8, 80: 2}
# The game's functions that have nothing to do with the buffers (shaders, files, lists): address, bytes of arguments.
QUIET = {0x6D2880: 0, 0x6C7BA0: 0, 0x6E1D70: 4, 0x6E20A0: 4, 0x6B0DD0: 0, 0x6B58D0: 16, 0x6E10D0: 8, 0x407080: 0, 0x6DD8E0: 0}
bad = 0


def check(ok, what):
    global bad
    if not ok:
        bad += 1
        print('FAILED:', what)


class Game(Menu):
    def __init__(self, exe, game):
        super().__init__(exe, game)
        u = self.u
        u.mem_map(SCENE, 0x20000)
        u.mem_map(0, 0x1000)  # fs:[0], where the game's functions keep their exception frames; anything else there is a null pointer
        u.hook_add(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, self.on_null, begin=4, end=0xFFF)
        self.alive, self.limit, self.lost, self.made, self.peak, self.filled = {}, 1 << 40, False, 0, 0, 0
        self.notices = 0
        self.w32(self.sym('ufx::(anonymous namespace)::g_allowed'), 1)
        for at, n in QUIET.items():
            u.mem_write(at, b'\x31\xC0\xC2' + struct.pack('<H', n))
        self.device = self.thing('Dev', 120, {2: 4, 3: 4, 23: 36, 35: 16})
        self.tex_vt = self.table('Tex', 24, {2: 4, 18: 12})
        self.surf_vt = self.table('Surf', 20, {2: 4})
        for a, v in ((0x1480984, self.device), (0xBD7670, SCENE), (0xBD7790, POST)): self.w32(a, v)
        self.sizes['new'] = 0
        for at, name in ((0x74EEEB, 'new'), (0x74F33A, 'new'), (0x74F89B, 'wrong')):  # new, malloc, a list's index out of range
            self.sizes[name] = 0
            u.mem_write(at, b'\xE9' + struct.pack('<i', self.trap(name) - at - 5))
        u.mem_write(0x74F25D, b'\xC3')  # free
        u.reg_write(UC_X86_REG_FPCW, 0x007F)  # Direct3D leaves the unit at 24 bits
        self.hook('ufx::ShowNotice(', self.Notice)
        u.hook_add(preview.UC_HOOK_CODE, self.on_hook, begin=self.sym('ufx::ShowNotice('), end=self.sym('ufx::ShowNotice('))

    def on_null(self, u, kind, a, size, value, _): check(False, 'a null pointer + %X used' % a)
    def Notice(self, p): self.notices += 1
    def W_wrong(self, p):
        esp = p - 4
        print('stack:', ' '.join('%X' % v for v in (self.u32(esp + 4 * i) for i in range(60)) if 0x401000 <= v < 0x76F000))
        raise SystemExit('the game found an error in its list')
    def W_VirtualProtect(self, p): return 1
    def W_FlushInstructionCache(self, p): return 1
    def W_new(self, p): return self.alloc(self.u32(p) + 16)
    def table(self, kind, n, sizes):
        vt = self.alloc(4 * n)
        for i in range(n):
            name = '%s%d' % (kind, i)
            self.sizes[name] = sizes.get(i, 0)
            self.w32(vt + 4 * i, self.trap(name))
        return vt
    def thing(self, kind, n, sizes):
        at = self.alloc(16)
        self.w32(at, self.table(kind, n, sizes))
        return at
    # ---- the video card
    def memory(self): return sum(t['bytes'] for t in self.alive.values())
    def W_Dev3(self, p): return 0x88760868 if self.lost else 0
    def W_Dev23(self, p):
        w, h, levels, usage, fmt, pool, out = (self.u32(p + 4 * i) for i in range(1, 8))
        n = w * h * BYTES[fmt]
        if self.lost or self.memory() + n > self.limit:
            self.w32(out, 0)
            return 0x8876017C
        t = self.alloc(16)
        self.w32(t, self.tex_vt)
        self.alive[t] = dict(w=w, h=h, usage=usage, fmt=fmt, bytes=n, refs=1)
        self.w32(out, t)
        self.made += 1
        self.peak = max(self.peak, self.memory())
        return 0
    def drop(self, t):
        self.alive[t]['refs'] -= 1
        if not self.alive[t]['refs']: del self.alive[t]
        return 0
    def W_Tex2(self, p): return self.drop(self.u32(p))
    def W_Tex18(self, p):
        t = self.u32(p)
        s = self.alloc(16)
        self.w32(s, self.surf_vt); self.w32(s + 4, t)
        self.alive[t]['refs'] += 1
        self.w32(self.u32(p + 8), s)
        return 0
    def W_Surf2(self, p): return self.drop(self.u32(self.u32(p) + 4))
    def W_Dev35(self, p): self.filled += 1; return 0
    # ---- the game's code
    def thiscall(self, at, this, *args):
        esp = STACK + 0x1F0000
        for a in reversed(args):
            esp -= 4
            self.w32(esp, a)
        esp -= 4
        self.w32(esp, STOP)
        self.u.reg_write(UC_X86_REG_ESP, esp)
        self.u.reg_write(UC_X86_REG_ECX, this)
        try: self.u.emu_start(at, STOP)
        except preview.UcError as e: raise SystemExit('%s at %08X, called from %08X' % (e, self.u.reg_read(UC_X86_REG_EIP), self.u32(self.u.reg_read(UC_X86_REG_ESP))))
        check(self.u.reg_read(UC_X86_REG_ESP) == esp + 4 + 4 * len(args), 'stack after %X' % at)
    def start(self, w, h):
        self.u.mem_write(0x1480974, struct.pack('<f', w)); self.u.mem_write(0x1480970, struct.pack('<f', h))
        self.u.mem_write(0x74F52B, b'\x31\xC0\xC3')  # atexit
        self.thiscall(0x76D730, 0)  # the list's own constructor
        self.thiscall(0x6D1610, SCENE)
        self.thiscall(0x6E8930, POST)
    def objects(self):
        out = {}
        for a in (0x60A8, 0x60C8, 0x60E8, 0x61E8, 0x5F44, 0x5F64, 0x6228, 0x6248, 0x6268, 0x6288, 0x62A8, 0x62C8, 0x6208, 0x62E8, 0x6308, 0x6328, 0x6348,
                  0x6368, 0x6388): out[a] = SCENE + a
        for a in (0x114, 0x134): out[a] = POST + a
        for a in range(0x1C4, 0x1F8, 4): out[a] = self.u32(POST + a)
        return out
    def sizes_now(self):
        return {k: struct.unpack('<HH', self.u.mem_read(o + 0xC, 4)) for k, o in self.objects().items()}
    def consistent(self, what):
        first, last = self.u32(0x148BBD8 + 0xC), self.u32(0x148BBD8 + 0x10)
        listed = {self.u32(first + i * 24 + 16): struct.unpack('<4I', self.u.mem_read(first + i * 24, 16)) for i in range((last - first) // 24)}
        check(len(listed) == (last - first) // 24, what + ': a buffer is listed twice')
        for k, o in self.objects().items():
            t = self.alive.get(self.u32(o + 0x14))
            w, h = struct.unpack('<HH', self.u.mem_read(o + 0xC, 4))
            check(t and (t['w'], t['h']) == (w, h), '%s: %X has no texture of its size' % (what, k))
            check(listed.get(o + 0x14, (0,))[:2] == (w, h), '%s: %X is not in the list of the Reset' % (what, k))
        check(len(self.alive) == len(listed), '%s: %d textures alive, %d listed' % (what, len(self.alive), len(listed)))
        check(all(t['refs'] == 1 for t in self.alive.values()), what + ': a surface was not given back')
    # ---- the mod's code
    def cfg(self, field):  # the place of a setting in g_cfg, from a small program of the compiler
        return self.sym('ufx::g_cfg') + OFFSETS[field]
    def frame(self, ms=16):
        self.ticks += ms
        self.call('ufx::(anonymous namespace)::FrameTail()')
    def settle_frames(self):
        for _ in range(30): self.frame()


# Settings that are a few bytes of the game's code (live_options.cpp): name, off, on, the places, does it work here.
OPTIONS = [('expItemTimers', 0, 1, (0x505504, 0x5064BE), True), ('expEventFade', 1, 4, (0x46DE82, 0x46DE92), True), ('qteFix', 0, 1, (), True), ('dartSpinFix', 0, 1, (0x569751, 0x569764, 0x5697F9), True), ('suitFliesFix', 0, 1, (0x4FC9D6, 0x4FCADF), True), ('motionMarkFix', 0, 1, (0x6C3447,), True), ('motionEndFix', 0, 1, (0x6B82F1, 0x6B8AD7), True), ('clockFix', 0, 1, (0x5C94C6,), True), ('tvStaticFix', 0, 1, (0x5B5680,), True), ('steadyTv', 0, 1, (0x5B55FE,), True), ('menuStageFix', 0, 1, (0x65218E,), True),
           ('fasterLoading', 0, 1, (), True), ('aimTolerance', 0, 1, (), True), ('lockOnAim', 0, 1, (), True), ('expMoreTicks', 0, 1, (), False)]


def options():
    g = begin(1920, 100)
    for name, off, on, places, works in OPTIONS: g.w32(g.cfg(name), off)
    code = lambda: bytes(g.u.mem_read(0x401000, 0x36B000))
    own = code()
    g.call('ufx::InitLiveOptions()')
    g.settle_frames()
    check(code() == own, 'options: the code changed with everything off')
    for name, off, on, places, works in OPTIONS:
        live = lambda: g.call('ufx::LiveOption(', g.cfg(name)) & 0xFF
        check(live() == 1, name + ': not known')
        g.w32(g.cfg(name), on); g.frame()
        first = code()
        n = sum(1 for a, b in zip(own, first) if a != b)
        check((n > 0) == works and live() == works, '%s: %d bytes changed' % (name, n))
        check(all(own[a - 0x401000:a - 0x401000 + 5] != first[a - 0x401000:a - 0x401000 + 5] for a in places), name + ': not at its places')
        g.w32(g.cfg(name), off); g.frame()
        check(code() == own, name + ': the game\'s own bytes are not back')
        g.w32(g.cfg(name), on); g.frame()
        check(code() == first, name + ': another code the second time')
        g.w32(g.cfg(name), off); g.frame()
        check(code() == own, name + ': the game\'s own bytes are not back again')
    print('options in the code: %d switched on and off twice' % sum(o[4] for o in OPTIONS))


def offsets(root):
    import subprocess, tempfile
    names = ['renderScale', 'scalePostBuffers', 'shadowScale', 'shadowPrecision', 'keepBlurLook'] + [o[0] for o in OPTIONS]
    with tempfile.TemporaryDirectory() as d:
        src = os.path.join(d, 'o.cpp')
        open(src, 'w').write('#include <stddef.h>\n#include "base.h"\nextern const int kO[];\nconst int kO[] = {%s};\n' %
                             ', '.join('(int)((char*)&ufx::g_cfg.%s - (char*)&ufx::g_cfg)' % n for n in names))
        # asm text: one .long for each
        out = subprocess.run(['i686-w64-mingw32-g++', '-std=c++17', '-O2', '-S', '-o', '-', '-I' + os.path.join(root, 'src'), src], capture_output=True, text=True)
        v = [int(l.split()[1]) for l in out.stdout.splitlines() if l.strip().startswith('.long')]
        if len(v) != len(names): raise SystemExit(out.stderr or out.stdout)
        return dict(zip(names, v))


OFFSETS = offsets(preview.ROOT)


def begin(out_w, percent, shadow=100, stores=0):
    g = Game(sys.argv[1], sys.argv[2])
    for f, v in (('renderScale', percent), ('shadowScale', shadow), ('scalePostBuffers', stores), ('shadowPrecision', 1), ('keepBlurLook', 1)): g.w32(g.cfg(f), v)
    g.w32(g.sym('ufx::g_outputW'), out_w); g.w32(g.sym('ufx::g_outputH'), out_w * 9 // 16)
    w = (out_w or 1280) * percent // 100
    if shadow != 100 or stores: raise SystemExit('start with the game\'s own shadows and stores')
    g.start(w, w * 9 // 16)
    return g


def main():
    for out_w, percent in ((0, 100), (1920, 100), (2560, 200)):
        g = begin(out_w, percent)
        name = 'output %d, %d %%' % (out_w, percent)
        g.consistent(name + ', the start')
        first, made = g.sizes_now(), g.made
        g.settle_frames()
        check(g.made == made, name + ': touched without a change')
        check(g.u.mem_read(g.sym('ufx::(anonymous namespace)::g_buffersLive'), 1) == b'\1', name + ': the table does not fit: ' + '; '.join(g.log[-2:]))
        memory = g.memory()
        base = out_w or 1280
        for new, shadow, stores in ((150, 100, 0), (200, 400, 1), (300, 200, 1), (100, 200, 0), (125, 100, 1)):
            if base * new // 100 > 7680: continue
            g.w32(g.cfg('renderScale'), new); g.w32(g.cfg('shadowScale'), shadow); g.w32(g.cfg('scalePostBuffers'), stores)
            g.settle_frames()
            step = '%s -> %d %%, shadows %d, stores %d' % (name, new, shadow, stores)
            g.consistent(step)
            w = base * new // 100
            s = g.sizes_now()
            check(s[0x60A8] == (w, base * 9 // 16 * new // 100), step + ': scene %s' % (s[0x60A8],))
            check(s[0x6388] == (1024 * shadow // 100,) * 2, step + ': shadows')
            check(s[0x6208][0] >= max(w, base), step + ': final depth')
            check(g.u32(0x1490C28) == 0 and g.u32(0x1490D3C) == 0xC640E400, step + ': blur tables kept')
            # the same sizes as the game's own code makes when it starts with this scene
            if (new, shadow, stores) in ((150, 100, 0),):
                other = begin(out_w, new).sizes_now()
                check({k: v for k, v in s.items() if k != 0x6208} == {k: v for k, v in other.items() if k != 0x6208}, step + ': not what a restart gives')
        g.w32(g.cfg('renderScale'), percent); g.w32(g.cfg('shadowScale'), 100); g.w32(g.cfg('scalePostBuffers'), 0)
        g.settle_frames()
        now = g.sizes_now()
        check({k: v for k, v in now.items() if k != 0x6208} == {k: v for k, v in first.items() if k != 0x6208}, name + ': back again')
        print('%s: memory %d MB, after the round %d MB, %d buffers made' % (name, memory >> 20, g.memory() >> 20, g.made))

    g = begin(1920, 100)
    g.settle_frames()
    # a slider on its way: one change at its end
    made = g.made
    for v in range(125, 325, 25):
        g.w32(g.cfg('renderScale'), v)
        for _ in range(5): g.frame()
    check(g.made == made, 'made on the way of a slider')
    g.settle_frames()
    check(g.sizes_now()[0x60A8] == (5760, 3240), 'the end of the slider')
    # the depth of the shadows alone: the four depth buffers
    made = g.made
    g.w32(g.cfg('shadowPrecision'), 0); g.settle_frames()
    check(g.made - made == 4, 'shadow depth: %d buffers' % (g.made - made))
    # the look of the blur alone: only the tables
    made = g.made
    g.w32(0x1490C28, 1); g.w32(g.cfg('keepBlurLook'), 0); g.settle_frames()
    check(g.made == made and g.u32(0x1490C28) == 0, 'blur look')
    # not enough memory at each point of the way
    g.w32(g.cfg('renderScale'), 100); g.settle_frames()
    before, tries = g.sizes_now(), 0
    room = g.memory()
    for extra in range(1, 520, 40):
        g.limit = room + (extra << 20)
        g.notices = 0
        g.w32(g.cfg('renderScale'), 400); g.settle_frames()
        if g.sizes_now()[0x60A8][0] == 7680: break
        tries += 1
        g.consistent('after a failure with %d MB more' % extra)
        check({k: v for k, v in g.sizes_now().items() if k != 0x6208} == {k: v for k, v in before.items() if k != 0x6208} and g.u32(g.cfg('renderScale')) == 100 and g.notices == 1, 'back after a failure')
        g.frame(1200)
    check(tries > 3, 'the failures were tried')
    print('not enough memory: %d times, every time back to what worked' % tries)
    # a device lost: nothing is touched until it is back
    g.limit = 1 << 40
    g.w32(g.cfg('renderScale'), 100); g.frame(1200); g.settle_frames()
    made = g.made
    g.lost = True
    g.w32(g.cfg('renderScale'), 200); g.settle_frames()
    check(g.made == made, 'touched while the device is lost')
    g.lost = False
    g.settle_frames()
    check(g.sizes_now()[0x60A8] == (3840, 2160), 'after the device is back')
    g.consistent('after the device is back')
    # other sizes than the table's: hands off
    g = begin(1920, 100)
    g.u.mem_write(SCENE + 0x60A8 + 0xC, struct.pack('<HH', 1600, 900))
    g.settle_frames()
    made = g.made
    g.w32(g.cfg('renderScale'), 200); g.settle_frames()
    check(g.made == made, 'touched buffers it does not know')
    options()
    print('live buffers: %s' % ('%d checks failed' % bad if bad else 'all checks passed'))
    return 1 if bad else 0


if __name__ == '__main__':
    if len(sys.argv) < 3: raise SystemExit(__doc__)
    sys.exit(main())
