#!/usr/bin/env python3
"""d3d9dis.py - disassembler for the Direct3D 9 shaders stored inside DP.exe (Deadly Premonition, PC).

The PC version keeps its shaders as compiled Direct3D 9 bytecode in the data section of the executable.
This prints one of them as assembly with its constant table (names and registers), which is how the mod's
documents quote the game's shaders (docs/technical/05-fixes-graphics.md, 09-xbox-360-comparison.md).

A shader is addressed by its virtual address in DP.exe. The variants of one effect sit behind a small table:
  +00 u32 1     +04 u32 count     +08 u32 offset[count], from the table's start
(seen on the composite's table at 0xBCEE68 of the Steam executable, 32 variants; variant 30 is the one the
game uses with every post effect on).

Usage:
  python3 d3d9dis.py DP.exe BD4638 [VA ...]     disassemble the shaders at these addresses (hexadecimal)
  python3 d3d9dis.py DP.exe --table BCEE68      list the variants of a table: index, address, version, size
  python3 d3d9dis.py FILE --raw [OFFSET ...]    FILE is a bare shader blob (or any file), offsets instead of addresses

Only the instructions this game's shaders use are named; an unknown one prints as opN with its operands.
The executable is the game's and is not part of this repository.
License: MIT.
"""
import struct
import sys

d = b""
base = 0
secs = []


def load(path, raw=False):
    """Read the file; unless raw, map the PE sections so that shaders can be named by virtual address."""
    global d, base, secs
    d = open(path, "rb").read()
    secs = []
    base = 0
    if raw:
        return
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    opt = struct.unpack_from("<H", d, pe + 20)[0]
    base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
    for i in range(nsec):
        o = pe + 24 + opt + 40 * i
        vs, va, rs, ro = struct.unpack_from("<IIII", d, o + 8)
        secs.append((va, max(vs, rs), ro))


def va2off(va):
    if not secs:
        return va
    rva = va - base
    for a, s, ro in secs:
        if a <= rva < a + s:
            return rva - a + ro
    raise ValueError("address %X is not inside a section" % va)


OPS={0:'nop',1:'mov',2:'add',3:'sub',4:'mad',5:'mul',6:'rcp',7:'rsq',8:'dp3',9:'dp4',10:'min',11:'max',12:'slt',13:'sge',14:'exp',15:'log',16:'lit',17:'dst',18:'lrp',19:'frc',31:'dcl',32:'pow',33:'crs',34:'sgn',35:'abs',36:'nrm',37:'sincos',65:'texkill',66:'texld',81:'def',88:'cmp',90:'dp2add',91:'dsx',92:'dsy',93:'texldd',95:'texldl'}
RT={0:'r',1:'v',2:'c',3:'t',8:'oC',9:'oDepth',10:'s',17:'vMisc'}
def reg(t):
    typ=((t>>28)&7)|((t>>8)&0x18); return RT.get(typ,'?%d_'%typ)+str(t&0x7ff)
def dst(t):
    m=(t>>16)&0xf; s=reg(t)
    if m!=0xf: s+='.'+''.join('xyzw'[i] for i in range(4) if m&(1<<i))
    if (t>>20)&1: s+=' [sat]'
    return s
def src(t):
    sw=(t>>16)&0xff; s=reg(t); z=''.join('xyzw'[(sw>>(2*i))&3] for i in range(4))
    if z!='xyzw':
        while len(z)>1 and z[-1]==z[-2]: z=z[:-1]
        s+='.'+z
    mod=(t>>24)&0xf
    return {0:'%s',1:'-%s',11:'abs(%s)',12:'-abs(%s)'}.get(mod,'mod%d(%%s)'%mod)%s

def dis(va):
    """Print the shader at va; returns its size in bytes."""
    o=va2off(va); p=o
    ver=struct.unpack_from('<I',d,p)[0]; p+=4
    print('version %08x at VA %X file %X'%(ver,va,o))
    while True:
        t=struct.unpack_from('<I',d,p)[0]
        op=t&0xffff
        if op==0xffff: p+=4; break
        if op==0xfffe:
            n=(t>>16)&0x7fff
            body=d[p+4:p+4+4*n]
            if body[:4]==b'CTAB':
                c=body[4:]
                size,creator,cver,ncon,cinfo,flags,target=struct.unpack_from('<7I',c,0)
                def cs(x): return c[x:c.index(b'\0',x)].decode('latin1')
                print('  CTAB',cs(target),cs(creator))
                for i in range(ncon):
                    nm,rs,ri,rc,rsv,ti,dv=struct.unpack_from('<IHHHHII',c,cinfo+20*i)
                    cls,typ,rows,cols,el,mem=struct.unpack_from('<6H',c,ti)
                    print('    %-16s %s%d count %d %dx%d'%(cs(nm),'bifs'[rs],ri,rc,rows,cols))
            p+=4+4*n; continue
        n=(t>>24)&0xf
        toks=struct.unpack_from('<%dI'%n,d,p+4)
        name=OPS.get(op,'op%d'%op)
        if op==81:
            print('  def %s = (%s)'%(reg(toks[0]),', '.join('%.9g'%struct.unpack('<f',struct.pack('<I',x))[0] for x in toks[1:5])))
        elif op==31:
            u=toks[0]; print('  dcl usage=%d idx=%d samp=%d %s'%(u&0x1f,(u>>16)&0xf,(u>>27)&0xf,dst(toks[1])))
        else:
            print('  %s %s'%(name,', '.join([dst(toks[0])]+[src(x) for x in toks[1:]])) if n else '  '+name)
        p+=4+4*n
    print('  size',p-o)
    return p-o


def size_of(va):
    """Length of the shader at va without printing it."""
    o = va2off(va)
    p = o + 4
    while True:
        t = struct.unpack_from('<I', d, p)[0]
        if t & 0xffff == 0xffff:
            return p + 4 - o
        p += 4 + 4 * (((t >> 16) & 0x7fff) if t & 0xffff == 0xfffe else ((t >> 24) & 0xf))


def table(va):
    o = va2off(va)
    one, n = struct.unpack_from('<II', d, o)
    if n == 0 or n > 4096 or struct.unpack_from('<I', d, o + 8)[0] != 8 + 4 * n:
        print('no variant table at %X' % va)
        return 1
    print('table at %X: first word %d, %d variants' % (va, one, n))
    for i, x in enumerate(struct.unpack_from('<%dI' % n, d, o + 8)):
        ver = struct.unpack_from('<I', d, o + x)[0]
        kind = {0xffff: 'ps', 0xfffe: 'vs'}.get(ver >> 16, '??')
        print('  %3d  %X  %s_%d_%d  %d bytes' % (i, va + x, kind, (ver >> 8) & 0xff, ver & 0xff, size_of(va + x)))
    return 0


def main(argv):
    args = [a for a in argv[1:] if not a.startswith('--')]
    if not args:
        print(__doc__)
        return 2
    load(args[0], raw='--raw' in argv)
    if '--table' in argv:
        return table(int(args[1], 16))
    for a in args[1:] or (['0'] if '--raw' in argv else []):
        dis(int(a, 16))
        print()
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv))
    except BrokenPipeError:      # the reader of a pipe closed it (| head)
        sys.stderr.close()
