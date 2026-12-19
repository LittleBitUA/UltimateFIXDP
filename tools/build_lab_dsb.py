#!/usr/bin/env python3
"""build_lab_dsb.py - builds the mod's own event script (number 900) and writes it as src/lab_dsb.h.

The mod runs events of its own through the game's interpreter (docs/technical/06-multiplayer-and-quest-editor.md,
section 16). They live in a small DSB file that is compiled into the DLL as a byte array. This is the generator
of that array. Every parameter block below is copied from a command of a real script of the game; the comments
name the script and the offset it was taken from.

Usage:
  python3 tools/build_lab_dsb.py                      check: the result must equal src/lab_dsb.h
  python3 tools/build_lab_dsb.py --write              rewrite src/lab_dsb.h
  python3 tools/build_lab_dsb.py --dsb OUT.DSB        also save the script as a file
  python3 tools/build_lab_dsb.py --listing            print the events and their commands
License: MIT.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dsb as A

C = A.Cmd
H = lambda s: bytes.fromhex(s.replace(' ', ''))
DSB=900; M=[None]+[0x4413+i for i in range(9)]          # M[1]..M[9]
u32=lambda v: struct.pack('<I',v&0xffffffff)
def call(cond,dsb,ev): return C(0,0x0B,2,0,0,struct.pack('<HHHHH',cond,0,dsb,ev,0xFFFF))
def msg(m): return C(0,0x80,3,0,0,u32(m)+H('ff ff 00 00'))
def wait(kind): return C(0,0x11,2,0,0,struct.pack('<HH',kind,0xFFFF))
END=C(0,0x01,0,0,0,b'')
# event mode on / off (opcode 85h, CEvent+34h): while it is on the game does not move the player, so W / S in a choice do not walk York
EVMODE_ON=C(0,0x85,2,0,0,H('01 00 00 00')); EVMODE_OFF=C(0,0x85,2,0,0,H('00 00 00 00'))
# the game's own talk wrappers (COMMON 0_0003 ev6 = 85 01 00 01 00: the framed talk, York turns to the partner; ev74 ends it).
# They need a talk partner: the mod runs these events with the actor 7F64h and its doll in CGame+8C57Ch (00439A00).
TALK_ON=[call(0,3,6), wait(0)]; TALK_OFF=[call(0,3,74)]
JINGLE=H('08 00 67 6d 73 65 30 35 37 00 00 00 b4 00 00 00 00 00 ff ff 00 00 ff ff ff ff ff ff'+' 00'*16)
assert len(JINGLE)==44
FADE_OUT=H('1e 00 00 00 01 00 00 00 00 ff'); FADE_IN=H('3c 00 00 00 00 00 00 00 00 ff')
ev_talk=[ call(0,3,6),                       # TALK/0_0440 ev3 @00232  0B 00 00 00 00 03 00 06 00 ff ff
          wait(0),                           # @00244
          msg(M[1]), wait(0),                # @00358/@00368 (ev5): 80 .. ff ff 00 00 ; 11 00 00 ff ff
          msg(M[2]), wait(1),                # @00250/@00260: the message in front of a choice is followed by 11 01 00 ff ff
          C(0,0x83,5,0,0,u32(M[3])+u32(M[4])+u32(-1)+H('00 00 00 00 00 00')),   # @0026C
          wait(0),                           # @00286
          C(0,0x09,3,0,0,H('ff ff 00 00 00 00 00 00')),                          # @00292  local -1 == 0 ?
          call(1,DSB,11),                    # @002A2  0B 01 00 00 00 b8 01 04 00 ff ff
          call(2,DSB,12),                    # @002B4
          wait(0),                           # @002C6
          call(0,3,74),                      # SUBEVENT/0_0076 ev29 @04440  0B 00 00 00 00 03 00 4a 00 ff ff
          END ]
ev_yes=[msg(M[5]),wait(0),END]               # TALK/0_0440 ev5 @00358..00374
ev_no =[msg(M[6]),wait(0),END]
ev_banner=[ wait(1),                         # SUBEVENT/0_0076 ev24 @03A3B
            C(0,0x12,1,0,0,b'\x00'),         # @03A47
            wait(0),                         # @03A50
            msg(M[7]),                       # @03A5C
            C(0,0x8D,13,0,0,JINGLE),         # @03A77
            wait(0),                         # @03AAB
            C(0,0x12,1,0,0,b'\x01'),         # SUBEVENT/0_0081 @00E77
            END ]
ev_min=[ C(0,0x90,3,0,0,FADE_OUT),           # COMMON/0_0003 ev0 @010F8
         wait(0x65),                         # @0110A
         C(0,0x0F,1,0,0,u32(30)),            # @01116
         C(0,0x90,3,0,0,FADE_IN),            # @01122
         END ]
# isolating variants (0.7.12-test2: the full lab_talk crashed): the choice without the talk wrappers, and the wrappers alone
ev_choice=[EVMODE_ON]+[c for c in ev_talk[2:12]]+[EVMODE_OFF,END]   # msg M1, wait, msg M2, wait 1, 83, wait, 09, call yes, call no, wait
ev_wrap=[call(0,3,6), wait(0), call(0,3,74), END]
# step 3: a gift from the character that was put. Item giving copied from EVENT/86/0_0240 ev40 @01CE7: 85 01, 84 (sub 0, id, 0, 0), 11, 85 00
GIFT_ITEM=100                                # Cherry Pie
ev_gift=TALK_ON+[msg(M[8]), wait(1),
         C(0,0x83,5,0,0,u32(M[3])+u32(M[4])+u32(-1)+H('00 00 00 00 00 00')), wait(0),
         C(0,0x09,3,0,0,H('ff ff 00 00 00 00 00 00')),
         call(1,DSB,13), call(2,DSB,12), wait(0)]+TALK_OFF+[END]
# (0.7.12-test9: the script's own give command 84h gave nothing here; the mod gives the item itself when it sees this event run)
ev_take=[msg(M[9]), wait(0), END]
# the mission editor's events: the texts are the fixed message ids 4420h..4426h, which the mod rewrites when a mission starts
MB,ML,MQ,MY,MN,MAY,MAN=[0x4420+i for i in range(7)]   # banner, line, question, yes, no, after yes, after no
GIVE_MARK=0x7777                                       # found below, then replaced: the mod patches the item id in the loaded copy
def choice_then(yes_ev,no_ev):
    return TALK_ON+[msg(ML), wait(0), msg(MQ), wait(1),
            C(0,0x83,5,0,0,u32(MY)+u32(MN)+u32(-1)+H('00 00 00 00 00 00')), wait(0),
            C(0,0x09,3,0,0,H('ff ff 00 00 00 00 00 00')),
            call(1,DSB,yes_ev), call(2,DSB,no_ev), wait(0)]+TALK_OFF+[END]
ms_banner=[wait(1), C(0,0x12,1,0,0,b'\x00'), wait(0), msg(MB), C(0,0x8D,13,0,0,JINGLE), wait(0), C(0,0x12,1,0,0,b'\x01'), END]
ms_talk_gift=choice_then(22,23)
ms_talk_plain=choice_then(24,23)
ms_yes_gift=[msg(MAY), wait(0), C(0,0x0F,1,0,0,u32(1)), END]   # (the wait of one frame keeps it distinct from ms_yes_plain)
ms_no=[msg(MAN), wait(0), END]
ms_yes_plain=[msg(MAY), wait(0), END]
ms_say=TALK_ON+[msg(ML), wait(0)]+TALK_OFF+[END]   # a line without a choice (quest steps of the kind "say")
events=[(1,b'lab_talk',ev_talk,M[1]),(2,b'lab_banner',ev_banner,M[7]),(3,b'lab_min',ev_min,-1),
        (20,b'ms_banner',ms_banner,MB),(21,b'ms_talk_gift',ms_talk_gift,ML),(22,b'ms_yes_gift',ms_yes_gift,MAY),
        (23,b'ms_no',ms_no,MAN),(24,b'ms_yes_plain',ms_yes_plain,MAY),(25,b'ms_talk_plain',ms_talk_plain,ML),(26,b'ms_say',ms_say,ML),
        (5,b'lab_choice',ev_choice,M[1]),(6,b'lab_wrap',ev_wrap,-1),(7,b'lab_gift',ev_gift,M[8]),(13,b'lab_take',ev_take,M[9]),
        (11,b'lab_yes',ev_yes,M[5]),(12,b'lab_no',ev_no,M[6])]
b=bytearray(A.build_new(DSB,b'0_0900.dsb',b'common',b'ufx_lab',b'UFX',[(i,n,c) for i,n,c,_ in events]))
b[0x28:0x30]=struct.pack('<HBBBBBB',2026,11,22,12,0,0,0)        # like retail: u16 year, month, day, h, m, s, 0
for k,(_,_,_,m) in enumerate(events): struct.pack_into('<i',b,0xA0+k*0x20+0x14,m)   # ev+14h = first message, as retail
b=bytes(b)
d=A.parse(b); assert A.serialize(d)==b
for i,n,c,_ in events:
    o=A.engine_find(b,DSB,i); cm,end=A.walk_event(b,o); assert [x.pack() for _,_,x in cm]==[x.pack() for x in c],(i)
# relocation list, modelled on FUN_0072A5A0
rel=[]; so=d.secoff
for s in range(d.nsec):
    o=so+s*0x20; rel.append((o+0x10,'section name'))
    if struct.unpack_from('<I',b,o+0x14)[0]: rel.append((o+0x14,'section parent name'))
    n=struct.unpack_from('<h',b,o+8)[0]; eo=struct.unpack_from('<I',b,o+0xC)[0]
    for j in range(n): rel.append((eo+j*0x20+0x10,'event %d name'%struct.unpack_from('<H',b,eo+j*0x20+2)[0]))
for o,_ in rel: assert 0<struct.unpack_from('<I',b,o)[0]<len(b)
# header
h=['// Generated by tools/build_lab_dsb.py: test script, dsbNo 900 (6BSD v11, one section). Do not edit.',
   '// The loader FUN_0070DD40 -> FUN_0072A5A0 adds the buffer address to the dwords listed in kLabDsbReloc, IN PLACE:',
   '// give it a writable copy of this array (never the array itself, and never the same copy twice).',
   '#pragma once','',
   'constexpr unsigned kLabDsbNo = %d;'%DSB,
   'constexpr unsigned kLabDsbSize = %d;'%len(b),
   'constexpr unsigned kLabEvTalk = 1, kLabEvBanner = 2, kLabEvMin = 3, kLabEvChoice = 5, kLabEvWrap = 6, kLabEvGift = 7, kLabEvYes = 11, kLabEvNo = 12, kLabEvTake = 13;',
   'constexpr unsigned kLabMsgFirst = 0x4413, kLabMsgCount = 7;  // M1..M7',
   'constexpr unsigned kMsEvBanner = 20, kMsEvTalkGift = 21, kMsEvTalkPlain = 25, kMsEvSay = 26;  // the mission editor\'s events',
   'constexpr unsigned kMsMsgBanner = 0x4420, kMsMsgLine = 0x4421, kMsMsgQuestion = 0x4422, kMsMsgYes = 0x4423, kMsMsgNo = 0x4424, kMsMsgAfterYes = 0x4425, kMsMsgAfterNo = 0x4426;',
   'constexpr unsigned kMsEvYesGift = 22, kLabEvTakeGift = 13;  // the events whose running means: the first answer was picked, give the item',
   'constexpr unsigned kLabDsbVersionOff = 0x08;   // u32 11, checked by 0072A5DB',
   'constexpr unsigned kLabDsbGroupOff = 0x0C;     // u8 0, compared with the event group by 0070E6C0',
   'constexpr unsigned kLabDsbSectionOff = 0x%X, kLabDsbEventsOff = 0x%X, kLabDsbEventCount = %d;'%(d.secoff,d.evoff,d.nev),
   '// Offsets of the dwords the game relocates (file offset -> pointer):']
h.append('constexpr unsigned kLabDsbReloc[] = {'+', '.join('0x%03X'%o for o,_ in rel)+'};')
h+=['//   '+'0x%03X %s'%(o,w) for o,w in rel]
h.append('// Not relocated (used as offset + base at run time): section +0Ch (event table), event +0Ch (code).')
h.append('const unsigned char kLabDsb[%d] = {'%len(b))
for i in range(0,len(b),16): h.append('    '+', '.join('0x%02X'%x for x in b[i:i+16])+',')
h.append('};')

def listing():
    L = ['0_0900.DSB  %d bytes  script %d  version %d  sections @%X  events @%X  code @%X  strings @%X'
         % (len(b), DSB, d.ver, d.secoff, d.evoff, d.codeoff, d.code_end)]
    for e in A.events(d):
        cm, _ = A.walk_event(b, e.code_off)
        L.append('== event %d "%s" first message %s, code @%05X (%d commands)'
                 % (e.id, A.text(b, e.name), ('%04X' % e.mes) if e.mes >= 0 else '-1', e.code_off, len(cm)))
        L += ['  ' + A.fmt_cmd(*c) for c in cm]
    L.append('relocations (the loader FUN_0072A5A0 adds the buffer address to these dwords):')
    L += ['  +%03X  %s -> "%s"' % (o, w, A.cstr(b, struct.unpack_from('<I', b, o)[0]).decode()) for o, w in rel]
    return L


def main(argv):
    here = os.path.dirname(os.path.abspath(__file__))
    target = os.path.join(here, '..', 'src', 'lab_dsb.h')
    text = '\n'.join(h) + '\n'
    if '--listing' in argv:
        print('\n'.join(listing()))
    if '--dsb' in argv:
        open(argv[argv.index('--dsb') + 1], 'wb').write(b)
    if '--write' in argv:
        open(target, 'w', newline='\n').write(text)
        print('wrote', os.path.normpath(target))
        return 0
    same = os.path.exists(target) and open(target, newline='').read() == text
    print('src/lab_dsb.h %s the generated script (%d bytes, %d events)' % ('matches' if same else 'DIFFERS from', len(b), d.nev))
    return 0 if same else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
