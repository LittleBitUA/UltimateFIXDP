#!/usr/bin/env python3
"""xenosdis.py - disassembler for the compiled shaders of the Xbox 360 version of Deadly Premonition.

The console keeps its shaders in compiled.pkg as microcode for the Xenos GPU, each with the table of its
constants (names and registers), so a listing shows what a shader computes with the game's own names:
g_fSoftFocus, g_fChroma and so on. docs/technical/09-xbox-360-comparison.md, section 14.3, is what was read
from the composite shader with this tool.

The package is a row of sets, one after another (9 in the retail file, 992 shaders in all):
  +00 u32 offset of table A (10h)     +04 u32 offset of table B
  +08 u32 entries in table A          +0C u32 entries in table B
  table A: offsets of the vertex shaders, table B: offsets of the pixel shaders, from the start of the set;
  the last entry of each table is 0. The numbers of this header are little-endian, the shaders big-endian.
A shader: u32 102A1100h (pixel) or 102A1101h (vertex), u32 header size, u32 body size, offsets of the
constant table and of the definitions; the body holds the float literals and then the microcode, 12 bytes
an instruction (control flow first, then the ALU and fetch instructions it points at).

Usage:
  python3 xenosdis.py compiled.pkg --list              the sets and their shaders: offset, kind, size, constants
  python3 xenosdis.py compiled.pkg --find g_fChroma    the shaders that have a constant of this name
  python3 xenosdis.py compiled.pkg 7E40 8C2C           disassemble the shaders at these offsets (hexadecimal)
  python3 xenosdis.py compiled.pkg --all               disassemble every shader

The instruction encoding was learnt from the description of the Xenos microcode in the Xenia emulator
(src/xenia/gpu/ucode.h, BSD licence); no code of Xenia is included here. The listing uses Xenia's names
for the operations. Checked only on this game's shaders: an operation the game never uses may print wrongly.
The package is the game's data and is not part of this repository.
License: MIT.
"""
import struct
import sys

d = b""        # the package; set by load()


def load(path):
    global d
    d = open(path, "rb").read()


VEC=['add','mul','max','min','seq','sgt','sge','sne','frc','trunc','floor','mad','cndeq','cndge','cndgt','dp4','dp3','dp2add','cube','max4','setp_eq_push','setp_ne_push','setp_gt_push','setp_ge_push','kill_eq','kill_gt','kill_ge','kill_ne','dst','maxa']
VEC_N=[2,2,2,2,2,2,2,2,1,1,1,3,3,3,3,2,2,3,2,1,2,2,2,2,2,2,2,2,2,2]
SCA={0:('adds',2),1:('adds_prev',1),2:('muls',2),3:('muls_prev',1),4:('muls_prev2',2),5:('maxs',2),6:('mins',2),7:('seqs',1),8:('sgts',1),9:('sges',1),10:('snes',1),11:('frcs',1),12:('truncs',1),13:('floors',1),14:('exp',1),15:('logc',1),16:('log',1),17:('rcpc',1),18:('rcpf',1),19:('rcp',1),20:('rsqc',1),21:('rsqf',1),22:('rsq',1),23:('maxas',2),24:('maxasf',2),25:('subs',2),26:('subs_prev',1),27:('setp_eq',1),28:('setp_ne',1),29:('setp_gt',1),30:('setp_ge',1),31:('setp_inv',1),32:('setp_pop',1),33:('setp_clr',0),34:('setp_rstr',1),35:('kills_eq',1),36:('kills_gt',1),37:('kills_ge',1),38:('kills_ne',1),39:('kills_one',1),40:('sqrt',1),42:('mulsc',3),43:('mulsc',3),44:('addsc',3),45:('addsc',3),46:('subsc',3),47:('subsc',3),48:('sin',1),49:('cos',1),50:('retain_prev',0)}
CF=['nop','exec','exece','cexec','cexece','cexec_pred','cexec_pred_e','loop','endloop','ccall','ret','cjmp','alloc','cexec_pred_clean','cexec_pred_clean_e','vfetch_done']
C='xyzw'
def bits(w,lo,n): return (w>>lo)&((1<<n)-1)
def sx(v,n): return v-(1<<n) if v&(1<<(n-1)) else v

def swz(s,n=4):
    return ''.join(C[((s>>(2*i))+i)&3] for i in range(n))
def mask(m): return ''.join(C[i] for i in range(4) if m&(1<<i))

def src(w0,w1,w2,i,is_ps):
    reg=bits(w2,{1:16,2:8,3:0}[i],8); sel=bits(w2,{1:31,2:30,3:29}[i],1)
    sw=bits(w1,{1:16,2:8,3:0}[i],8); neg=bits(w1,{1:26,2:25,3:24}[i],1)
    if sel:
        s='r%d'%(reg&0x3f)
        if reg&0x40: s+='[aL]'
        s+='.'+swz(sw)
        if reg&0x80: s='abs(%s)'%s
    else:
        s='c%d.%s'%(reg,swz(sw))
        if bits(w0,7,1): s='abs(%s)'%s
    return ('-' if neg else '')+s, sw, reg, sel, neg

def alu(w0,w1,w2,is_ps):
    vdest=bits(w0,0,6); sdest=bits(w0,8,6); exp=bits(w0,15,1)
    vwm=bits(w0,16,4); swm=bits(w0,20,4); vcl=bits(w0,24,1); scl=bits(w0,25,1); sopc=bits(w0,26,6)
    vopc=bits(w2,24,5)
    out=[]
    pred=''
    if bits(w1,28,1): pred='(%sp0) '%('' if bits(w1,27,1) else '!')
    def dname(r):
        if exp:
            if is_ps: return {0:'oC0',1:'oC1',2:'oC2',3:'oC3',61:'oDepth'}.get(r,'oEXP%d'%r)
            return {62:'oPos',63:'oPts'}.get(r,'o%d'%r)
        return 'r%d'%r
    vm=vwm; sm=swm
    if exp:
        vm=vwm&~swm; sm=swm&~vwm
    c1=vwm&swm if exp else 0
    c0=(0xf&~(vwm|swm)) if (exp and bits(w0,14,1)) else 0
    if vm or (vopc>=20 and vopc<=27) :
        n=VEC_N[vopc]
        ops=[src(w0,w1,w2,i+1,is_ps)[0] for i in range(n)]
        out.append('%s%s%s %s.%s = %s'%(pred,VEC[vopc],'_sat' if vcl else '',dname(vdest),mask(vm),', '.join(ops)))
    sname,sn=SCA.get(sopc,('s?%d'%sopc,1))
    if sm or (sopc not in (50,) and sopc>=27 and sopc<=39):
        s3,sw,reg,sel,neg=src(w0,w1,w2,3,is_ps)
        a=C[((sw>>6)+3)&3]; b=C[(sw+0)&3]
        if sn==0: ops=[]
        elif sn==1:
            nm=('r%d'%(reg&0x3f)) if sel else 'c%d'%reg
            t='%s.%s'%(nm,a)
            if (sel and reg&0x80) or (not sel and bits(w0,7,1)): t='abs(%s)'%t
            ops=[('-' if neg else '')+t]
        elif sn==2:
            nm=('r%d'%(reg&0x3f)) if sel else 'c%d'%reg
            ab=bool((sel and reg&0x80) or (not sel and bits(w0,7,1)))
            f=lambda c:('-' if neg else '')+(('abs(%s.%s)' if ab else '%s.%s')%(nm,c))
            ops=[f(a),f(b)]
        else:
            treg=(sopc&1)|(sel<<1)|(sw&0x3c)
            cc='c%d.%s'%(reg,a)
            if bits(w0,7,1): cc='abs(%s)'%cc
            tt='r%d.%s'%(treg,b)
            if bits(w0,7,1): tt='abs(%s)'%tt
            ops=[('-' if neg else '')+cc,('-' if neg else '')+tt]
        out.append('%s%s%s %s.%s = %s'%(pred,sname,'_sat' if scl else '',dname(vdest if exp else sdest),mask(sm),', '.join(ops)))
    if c1: out.append('  const1 -> %s.%s'%(dname(vdest),mask(c1)))
    if c0: out.append('  const0 -> %s.%s'%(dname(vdest),mask(c0)))
    if not out: out.append('nop (vopc=%s sopc=%s)'%(VEC[vopc],sname))
    return out

FILT=['point','linear','basemap','fetchconst']
def fetch(w0,w1,w2):
    opc=bits(w0,0,5)
    if opc==0:
        return ['vfetch r%d.%s = r%d.%s  vf%d fmt=%d stride=%d offset=%d signed=%d norm=%d mini=%d'%(bits(w0,12,6),dsw(bits(w1,0,12)),bits(w0,5,6),C[bits(w0,30,2)],bits(w0,20,5)*3+bits(w0,25,2),bits(w1,16,6),bits(w2,0,8),sx(bits(w2,8,23),23),bits(w1,12,1),1-bits(w1,13,1),bits(w1,30,1))]
    names={1:'tfetch',16:'getBCF',17:'getCompTexLOD',18:'getGradients',19:'getWeights',24:'setTexLOD',25:'setGradientH',26:'setGradientV'}
    dim=bits(w2,14,2)
    sw=bits(w0,26,6)
    ssw=''.join(C[(sw>>(2*i))&3] for i in range([1,2,3,3][dim]))
    extra=[]
    for nm,lo in (('mag',12),('min',14),('mip',16)):
        v=bits(w1,lo,2)
        if v!=3: extra.append('%s=%s'%(nm,FILT[v]))
    an=bits(w1,18,3)
    if an!=7: extra.append('aniso=%d'%an)
    if bits(w0,25,1): extra.append('UnnormalizedTextureCoords')
    if bits(w1,28,1)==0: extra.append('UseComputedLOD=false')
    if bits(w1,29,1): extra.append('UseRegisterLOD')
    if bits(w2,0,1): extra.append('UseRegisterGradients')
    lb=sx(bits(w2,2,7),7)
    if lb: extra.append('LODBias=%g'%(lb/16.0))
    ox,oy,oz=sx(bits(w2,16,5),5),sx(bits(w2,21,5),5),sx(bits(w2,26,5),5)
    if ox or oy or oz: extra.append('Offset=(%g,%g,%g)'%(ox/2,oy/2,oz/2))
    pred=''
    if bits(w1,31,1): pred='(%sp0) '%('' if bits(w2,31,1) else '!')
    return ['%s%s%s r%d.%s = r%d.%s, tf%d  %s'%(pred,names.get(opc,'f?%d'%opc),['1D','2D','3D','Cube'][dim],bits(w0,12,6),dsw(bits(w1,0,12)),bits(w0,5,6),ssw,bits(w0,20,5),' '.join(extra))]
def dsw(s):
    return ''.join('xyzw01?_'[(s>>(3*i))&7] for i in range(4))

def ctab(o,size):
    t=d[o:o+size]
    sz,creator,ver,n,cinfo,flags,target=struct.unpack('>7I',t[:28])
    res=[]
    def cstr(p):
        e=t.index(b'\0',p); return t[p:e].decode('latin1')
    for i in range(n):
        name,rset,ridx,rcnt,resv,tinfo,dflt=struct.unpack('>IHHHHII',t[cinfo+20*i:cinfo+20*i+20])
        cls,typ,rows,cols,elems,members=struct.unpack('>6H',t[tinfo:tinfo+12])
        res.append((cstr(name),'bifs'[rset] if rset<4 else '?',ridx,rcnt,'%dx%d[%d] cls%d typ%d'%(rows,cols,elems,cls,typ)))
    return res,cstr(target),cstr(creator)

def dis(o,verbose=True):
    magic=struct.unpack('>I',d[o:o+4])[0]
    is_ps=(magic&0xff)==0
    hsize,csize,z0,ctoff,defoff_a,defoff,z1,z2=struct.unpack('>8I',d[o+4:o+36])
    print('=== %s at 0x%X: header 0x%X, body 0x%X, total 0x%X (next 0x%X)'%('PS' if is_ps else 'VS',o,hsize,csize,hsize+csize,o+hsize+csize))
    ctsize=struct.unpack('>I',d[o+0x24:o+0x28])[0]
    if ctsize:
        res,target,creator=ctab(o+0x28,ctsize)
        print('  CTAB',target,creator)
        for r in sorted(res,key=lambda r:(r[1],r[2])):
            print('    %-22s %s%d count %d  %s'%r)
    if defoff_a:
        print('  sectA @0x%X:'%defoff_a, d[o+defoff_a:o+defoff].hex(' ',4))
    print('  def @0x%X:'%defoff, d[o+defoff:o+hsize].hex(' ',4))
    litsize,ucsize=struct.unpack('>II',d[o+defoff:o+defoff+8])
    body=o+hsize
    if litsize:
        f=struct.unpack('>%df'%(litsize//4),d[body:body+litsize])
        for i in range(0,len(f),4):
            print('  literal[%d] = (%s)'%(i//4,', '.join('%.9g'%x for x in f[i:i+4])), d[body+i*4:body+i*4+16].hex(' ',4))
    uc=body+litsize
    n=ucsize//12
    words=[struct.unpack('>3I',d[uc+12*i:uc+12*i+12]) for i in range(n)]
    # control flow
    kinds={}
    cfend=None
    i=0
    cfs=[]
    done=False
    while i<n and not done:
        w0,w1,w2=words[i]
        a=(w0,w1&0xffff); b=((w1>>16)|((w2<<16)&0xffffffff),w2>>16)
        for k,(d0,d1) in enumerate((a,b)):
            opc=(d1>>12)&0xf
            cfs.append((i,k,opc,d0,d1))
            if opc in (1,2,3,4,5,6,13,14):
                addr=d0&0xfff; cnt=(d0>>12)&7; seq=(d0>>16)&0xfff
                for j in range(cnt):
                    kinds[addr+j]=(seq>>(2*j))&3
                if cfend is None or addr<cfend: cfend=addr
            if opc in (2,4,6,14): done=True
        i+=1
        if cfend is not None and i>=cfend: break
    for (i,k,opc,d0,d1) in cfs:
        s='  cf%d.%d %s'%(i,k,CF[opc])
        if opc in (1,2,3,4,5,6,13,14):
            s+=' addr=%d cnt=%d seq=%03x'%(d0&0xfff,(d0>>12)&7,(d0>>16)&0xfff)
            if opc in (3,4): s+=' bool=%d cond=%d'%((d1>>2)&0xff,(d1>>10)&1)
            if opc in (5,6,13,14): s+=' cond=%d'%((d1>>10)&1)
        elif opc==12: s+=' size=%d type=%d'%(d0&7,(d1>>9)&3)
        elif opc in (7,8,9,11): s+=' addr=%d raw=%08x %04x'%(d0&0x1fff,d0,d1)
        print(s)
    for idx in range(n):
        if idx in kinds:
            w0,w1,w2=words[idx]
            k=kinds[idx]
            lines=fetch(w0,w1,w2) if k&1 else alu(w0,w1,w2,is_ps)
            for j,l in enumerate(lines):
                print('  %3d%s %08x %08x %08x  %s'%(idx,'S' if k&2 else ' ',w0,w1,w2,l) if j==0 else '      %26s  %s'%('',l))
    return o+hsize+csize



def sets():
    """[(offset of the set, [vertex shader offsets], [pixel shader offsets])], offsets from the file start."""
    out = []
    pos = 0
    while pos + 16 <= len(d):
        a, b, na, nb = struct.unpack_from('<4I', d, pos)
        if a != 0x10 or b != 0x10 + na * 4:
            break
        ta = [pos + o for o in struct.unpack_from('<%dI' % na, d, pos + a) if o]
        tb = [pos + o for o in struct.unpack_from('<%dI' % nb, d, pos + b) if o]
        end = pos + b + nb * 4
        for o in ta + tb:
            hsize, csize = struct.unpack_from('>II', d, o + 4)
            end = max(end, o + hsize + csize)
        out.append((pos, ta, tb))
        pos = end
    return out


def constants(o):
    """The constant table of the shader at o: [(name, register set, index, count, type)]."""
    ctsize = struct.unpack('>I', d[o + 0x24:o + 0x28])[0]
    return ctab(o + 0x28, ctsize)[0] if ctsize else []


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    load(argv[1])
    if argv[2] in ('--list', '--find', '--all'):
        want = argv[3] if argv[2] == '--find' and len(argv) > 3 else None
        all_sets = sets()
        if not all_sets:
            print('no shader sets found: not a compiled.pkg?')
            return 1
        n = 0
        for k, (pos, vs, ps) in enumerate(all_sets):
            if argv[2] == '--list':
                print('set %d at 0x%X: %d vertex, %d pixel shaders' % (k, pos, len(vs), len(ps)))
            for kind, offs in (('VS', vs), ('PS', ps)):
                for i, o in enumerate(offs):
                    n += 1
                    if argv[2] == '--all':
                        dis(o)
                        print()
                        continue
                    names = sorted(c[0] for c in constants(o))
                    if want and want not in names:
                        continue
                    hsize, csize = struct.unpack_from('>II', d, o + 4)
                    print('  %s %3d at 0x%06X  %5d bytes  %s' % (kind, i, o, hsize + csize, ' '.join(names)))
        if argv[2] == '--list':
            print('%d shaders in %d sets' % (n, len(all_sets)))
        return 0
    for a in argv[2:]:
        dis(int(a, 16))
        print()
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv))
    except BrokenPipeError:      # the reader of a pipe closed it (| head)
        sys.stderr.close()
