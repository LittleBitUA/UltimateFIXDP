#!/usr/bin/env python3
"""Checks what the compiler cannot: that the mod calls the game's functions with as many arguments as they take off the stack.

A thiscall function of the game cleans its own arguments (`ret N`). A wrong count in one of our casts, or in a hook set over a call,
shifts the stack and crashes at the next return. Compares N with the casts `((T(THISCALL*)(...))(uintptr_t)0xVA)`, and with the
declared arguments of every hook set over a call (sites.h knows the call's bytes, so its target).

    python3 tools/check_calls.py DP.exe      (needs capstone)
"""
import glob
import re
import struct
import sys

from capstone import CS_ARCH_X86, CS_MODE_32, Cs

DELTA = 0x400C00
md = Cs(CS_ARCH_X86, CS_MODE_32)


def rets(exe, va):
    """The set of N of every reachable `ret N`; 'other' = the function ends in a jump to a place only known when it runs."""
    seen, todo, out = set(), [va], set()
    while todo:
        a = todo.pop()
        while a not in seen:
            seen.add(a)
            i = next(md.disasm(exe[a - DELTA:a - DELTA + 16], a), None)
            if i is None or i.mnemonic == "int3":
                out.add("other")
                break
            if i.mnemonic == "ret":
                out.add(int(i.op_str, 16) if i.op_str else 0)
                break
            if i.mnemonic == "jmp":
                if not i.op_str.startswith("0x"):
                    out.add("other")
                    break
                a = int(i.op_str, 16)
                continue
            if i.mnemonic[0] == "j" and i.op_str.startswith("0x"):
                todo.append(int(i.op_str, 16))
            a += i.size
    return out


def wants(conv, args):
    n = len([a for a in args.split(",") if a.strip() and a.strip() != "void"])
    return 4 * (n - 1) if conv and "this" in conv.lower() else 0


def main():
    exe = open(sys.argv[1], "rb").read()
    text = {f: open(f, encoding="utf-8").read() for f in sorted(glob.glob("src/**/*.cpp", recursive=True))}
    sites = {}
    header = open("src/sites.h", encoding="utf-8").read()
    for name, va, raw in re.findall(r"constexpr SiteDef (\w+) = \{\"[^\"]*\", (0x[0-9A-Fa-f]+), \d+, \{([^}]*)\}", header):
        b = bytes(int(x, 16) for x in raw.split(","))
        if b[0] == 0xE8 and len(b) >= 5:
            sites[name] = int(va, 16) + 5 + struct.unpack("<i", b[1:5])[0]
    this = r"(THISCALL|__cdecl|__thiscall|__attribute__\(\(thiscall\)\))"
    checked = bad = 0

    def look(where, va, want):
        nonlocal checked, bad
        has = rets(exe, va)
        if has - {"other"} and has - {"other"} != {want}:
            bad += 1
            print("%s: %08X takes %s bytes of arguments, called with %d" % (where, va, sorted(has - {"other"}), want))
        checked += 1

    for f, s in text.items():
        for m in re.finditer(r"\(\((?:const )?[\w ]+\*?\(" + this + r"? ?\*\)\(([^()]*)\)\)\(uintptr_t\)(0x[0-9A-Fa-f]{6})\)", s):
            look("%s:%d" % (f, s[: m.start()].count("\n") + 1), int(m.group(3), 16), wants(m.group(1), m.group(2)))
        for site, hook in re.findall(r"Call\((kSite\w+)(?:\.va[^;]*?)?, \(const void\*\)&?(\w+)\)", s):
            d = re.search(r"[\w*] ?" + this + r" " + hook + r"\(([^()]*)\) ?\{", s)
            if site in sites and d:
                look("%s: %s over %s" % (f, hook, site), sites[site], wants(d.group(1), d.group(2)))
    print("%d calls of the game's functions checked, %d wrong" % (checked, bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
