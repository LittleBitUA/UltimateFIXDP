"""What tools/gog_map.py and tools/gog_apply.py read the sources with."""
import glob, os, re

CODE_LO, DATA_LO = 0x401000, 0x885000  # .text and .rdata of DP.exe; .data and above did not move in the GOG build

LITERAL = re.compile(r'\b0x([0-9A-Fa-f]{6,8})(?=u?\b)')
# SiteDef initialisers: {"name", va, len, {bytes}}
SITE = re.compile(r'\{\s*"[^"]*",\s*(0x[0-9A-Fa-f]+),\s*(\d+),\s*\{([^{}]*)\}\s*\}')
# kName[n] = {0x.., ...}
ARRAY = re.compile(r'\b(k[A-Za-z0-9_]+)\[\d*\]\s*=\s*\{(\s*0x[0-9A-Fa-f]{1,2}\b[^{}]*)\}')

# Numbers in the range of an address that are not one: offsets into CGame, masks, a size, a Windows flag, instruction
# operands written by the stub builders.
NOT_ADDRESSES = {0x7A2620,                                          # the size of a save file
                 0x834FE0, 0x834FF4, 0x834FFC, 0x835000, 0x835004,  # CGame offsets
                 0x83500C, 0x835021,
                 0x800000, 0x7FFFFF, 0x7FFFFE, 0x7FFFF7}            # masks and compared values


def site_key(match):
    return 'site %s %s' % (match.group(1), match.group(0).split('"')[1])


def source_files(root):
    # proxy.cpp and rt.cpp are compiled once; proxy.cpp names no game address of its own
    return sorted(os.path.relpath(f, root) for f in glob.glob(os.path.join(root, 'src', '**', '*.[ch]*'), recursive=True)
                  if os.path.basename(f) not in ('launcher_stub.h',))


def strip_comments(s):
    """Comments blanked, positions kept (strings are left alone: inline assembly names addresses in them)."""
    def blank(m):
        t = m.group(0)
        return t if t[0] in '"\'' else re.sub(r'[^\n]', ' ', t)
    return re.sub(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|//[^\n]*|/\*.*?\*/', blank, s, flags=re.S)
