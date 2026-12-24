# 10. The save file

> Part of the technical documents of UltimateFIXDP. This one describes `savedata\dp.sav` of *Deadly Premonition: The Director's Cut* (PC, `DP.exe` 1.01b): the file, the header and every field of a record that the game's code touches.

## How this was established

- **From the code.** A record is a memory copy of a block of the game's main object (`CGame`, pointer at `0xBDA004`, getter `FUN_0040A320`): `CGame+0x8C568` to `CGame+0xD2228`. The function that fills the block for a new game (`FUN_00452BC0`) walks it from start to end, so sizes and element counts come from its loops and copy lengths. Every other function that uses a constant offset inside the block was collected (about 450 offsets) and read for the meaning.
- **Against a real save.** A finished game's `dp.sav` (28 records) was compared with the map. Of 285 888 bytes in a record, 37 698 hold data in at least one of the 28 records; 37 455 of them fall into fields marked *confirmed* below, 216 into *likely*, 23 into *guess*, 4 into no field. The three ranges no code refers to (`+0xB96`, `+0x41680`, `+0x42290`, together 43 546 bytes) are zero in every record.
- **Not done.** Nothing here was checked by changing a save and loading it in the game. "Confirmed" means the code shows the meaning, not that an edit was tried.

## The file

`dp.sav` is always `0x7A2620` (8 005 152) bytes: a header of `0x120` bytes and 28 records of `0x45CC0` bytes. There is no checksum, magic number or version.

| File offset | Size | Content |
|---|---|---|
| `0x000` | `0x120` | header |
| `0x120` | `0x45CC0` | record 0: the game in progress |
| `0x120 + (1 + n) * 0x45CC0` | `0x45CC0` | record 1 + n: the snapshot taken at the start of chapter n |

**Records 1..27 are not free save slots.** Script opcode CD (`FUN_00430660`; an earlier version of this page said C2, which is the command that opens the save screen, `FUN_00439160`) calls `FUN_00452720(slot)` with slot 0 while the episode is 0 and chapter + 1 afterwards: each record is the state at the start of one chapter, which the chapter replay menu loads. When such a record is loaded (`FUN_004548F0`), `FUN_0044FE00` copies the lasting things back from the game in progress: money, health and gauges, the item lists, clip rounds, play time, the bit set at `+0x42818` and the counters.

The file image is built by `FUN_006ACAB0` and read by `FUN_00465170` and `FUN_00464590`; the file itself is written by `FUN_00408BD0` and read by `FUN_00408C80` (see document 03, section 9, for what the mod does around them).

## The header

| Offset | Type | Content | Status |
|---|---|---|---|
| `+0x00` | string | copied from record `+0x04`; empty in the save examined, and no code that writes it was found | likely |
| `+0x20` | float | money, copy of record `+0x88` | confirmed |
| `+0x24` | 6 × u32 | year, month, day, hour, minute, second of the save, by the computer's clock | confirmed |
| `+0x3C` | 4 × u8 | mirror of record `+0xA0..+0xA3`: episode, chapter, sub-step, difficulty | confirmed |
| `+0x40` | 13 × u32 | the options (`CGame+0x82EB08`): camera inversion bits, eight action bindings, other settings | confirmed |
| `+0x74` | 39 × i32 | statistics counters (`CGame+0x82EB3C`), clamped by `FUN_00450EF0` and `FUN_004517C0` | confirmed |
| `+0x110` | 16 bytes | shared by all records: mirror of record `+0x439B4`, written back on load | confirmed |

## The record

Offsets are from the start of a record; add `0x8C568` for the offset in `CGame`. The same table, in a form a program can read, is `tools/dpsave_map.tsv`.

| Record offset | Type | Count | Content | Status |
|---|---|---|---|---|
| `+0x0` | u32 | 1 | record start; G+0x8C568 is returned by the record getter; first dword not seen accessed | guess |
| `+0x4` | char[] | 16 | zero-terminated string copied to file header +0x00 by the save-image builder (strcpy from record+4); no writer found by constant offset, so the meaning "name/comment" is not shown by code | likely |
| `+0x14` | ptr | 1 | current action / talk packet (0x48 bytes to 0x8C5C4): +0 object pointer (talk partner; runtime pointer saved incidentally) | confirmed |
| `+0x18` | float[4] | 4 | action packet: position x,y,z,w | confirmed |
| `+0x38` | float | 1 | action packet: angle | confirmed |
| `+0x3C` | u32 | 1 | action packet: kind/code (compared with 4, 5, <10, >0x79) | likely |
| `+0x40` | i32 | 1 | action packet: target id, -1 = none (default -1) | likely |
| `+0x48` | u32 | 1 | action packet: sub-kind byte (index into table 0x8C4048) | likely |
| `+0x4C` | u32 | 1 | action packet: field cleared by 0050a060 | guess |
| `+0x50` | i32 | 1 | action packet: requested action number (0xF..0x14, -1) | likely |
| `+0x60` | u32[2] | 2 | 64-bit player action flags (set/clear/test) | confirmed |
| `+0x68` | u32 | 1 | mask of actions the scenario forbids | confirmed |
| `+0x6C` | u32 | 1 | second action mask (set together with 0x8C5D0 by 0042f320) | likely |
| `+0x70` | u32 | 1 | third action mask | likely |
| `+0x74` | u32 | 1 | value used by 0x527660..0x527AC0 (player helper), cleared there | guess |
| `+0x78` | u32 | 1 | flag word: low bits tested as 1<<n by the streaming code (005ecf90, 005ef6f0); bits 0x8000/0x10000/0x20000 set by script opcode; carried over a slot load | confirmed |
| `+0x7C` | u8 | 1 | current suit digit (default 1) | confirmed |
| `+0x7D` | u8 | 1 | suit variant 1..10 (default 1) | confirmed |
| `+0x7E` | u8 | 1 | wanted/previous suit digit (default 1, 0xFF = none) | likely |
| `+0x7F` | u8 | 1 | wanted/previous suit variant | likely |
| `+0x80` | u16 | 1 | written 0x3C4C by 004376b0 (script op) | guess |
| `+0x84` | u32 | 1 | game flags. Bits seen: 1 (script), 2 open town field, 4 (getter 004508e0), 8/0x10/0x40/0x200/0x400/0x800/0x20000 (script opcodes), 0x20 sound state, 0x80 night, 0x100 "0x9906E valid", 0x1000 escort state saved, 0x2000 alternate inventory active, 0x4000 returned from chapter replay, 0x8000 (getter 004508f0), 0x10000 (getter 00450900), 0x80000 and 0x400000 (save kind), 0x1000000 resume event valid, 0x4000000 keep position, 0x10000000 HUD off, 0x80000000 slot loaded | confirmed |
| `+0x88` | float | 1 | money (default 150.0) | confirmed |
| `+0x8C` | i32 | 1 | small counter kept modulo 10 (adds, then -10 when >9) | guess |
| `+0x90` | i32[4] | 4 | saved clock: day, hour (default 7), minute, second; copied from/to CTimer+8..+0x14 | confirmed |
| `+0xA0` | u8 | 1 | episode | confirmed |
| `+0xA1` | i8 | 1 | chapter 0..0x1A | confirmed |
| `+0xA2` | u8 | 1 | sub-step / timetable variant of the day | confirmed |
| `+0xA3` | u8 | 1 | difficulty in low 7 bits, bit 7 = game completed | confirmed |
| `+0xA4` | i8[4] | 4 | four bytes, default 0xFF; when the save image is built they are filled in the image (record +0xA4..+0xA7) from the object of 0042a4a0: +0x1B8, +0x1C0, +0x1BC, +0x1C4, each plus 1 | likely |
| `+0xA8` | i16[512] | 512 | list of "seen" ids, -1 = free; wiped by SetTimeOfDay | confirmed |
| `+0x4A8` | i8 | 1 | byte set by script opcode, read by 00441470 | guess |
| `+0x4A9` | i8 | 1 | small counter/selector (script, NPC code 004aeca0/004c0010) | guess |
| `+0x4AA` | i8 | 1 | playable-character kind loaded (0..4); index for the per-kind arrays at 0xCEB74.. | confirmed |
| `+0x4AB` | i8 | 1 | playable-character kind wanted | confirmed |
| `+0x4AC` | u8[50] | 50 | side-mission counter kind 0 (incremented by 0044f9b0) | confirmed |
| `+0x4DE` | u8[50] | 50 | side-mission counter kind 1 | confirmed |
| `+0x510` | u8[50] | 50 | side mission: chapter when taken | confirmed |
| `+0x542` | u8[50] | 50 | side mission: chapter when done | confirmed |
| `+0x574` | i32[199] | 199 | script variables | confirmed |
| `+0x890` | u8[774] | 774 | story flag bit array (6190 bits) | confirmed |
| `+0xB96` | ? | 42394 | NOT REFERENCED by any constant offset in the decompilation (0xA59A bytes). Only the whole-record memset/memcpy touch it; likely unused reserve | guess |
| `+0xB130` | i32[379] | 379 | item count, list 1 of 3 (the mod calls it "stored"); capped so that it plus 0x97C84 stays <= item max (ITEM.PRM +0x30). Indexed by item id 0..378 | confirmed |
| `+0xB71C` | i32[379] | 379 | item count, list 2 of 3 (second storage; counted per category by 004fd540; durability table for it at 0xD1164) | confirmed |
| `+0xBD08` | i32[379] | 379 | item count carried (pockets); durability table 0xD00A4. Ids 236..300 (0x98620, 65 entries) are counted as one collection (trading cards, stat 0x82EB90), ids 301..310 at 0x98724; defaults: item 22 = 1, items 301,302,303 = 1 | confirmed |
| `+0xC2F4` | i32[379] | 379 | backup of the carried list while flag 0x2000 (alternate inventory) is active; 0x98C0C/0x98D10 are its ids 236.. and 301.. | confirmed |
| `+0xC8E0` | i32[2] | 2 | equipped item per slot (slot 0 in hands) | confirmed |
| `+0xC8E8` | float[67] | 67 | rounds in the clip per weapon item 0..66 (default from ITEM.PRM, 100.0 for infinite) | confirmed |
| `+0xC9F4` | u8[48] | 48 | bit set by item id (12 dwords copied on slot load): "item ever obtained" style flags | likely |
| `+0xCA24` | u32[4] | 4 | four dwords carried over a slot load; no other reference | guess |
| `+0xCA34` | i32[28] | 28 | achievement/record counters by kind 0..27 (kind 1 counts to 10; several are one-shot), carried over a slot load | confirmed |
| `+0xCAA4` | i8 | 1 | level 0..8+ used by the 0x5FB8C0 screen (beard/shave stage?) | guess |
| `+0xCAA5` | i8 | 1 | previous value of 0x9900C | guess |
| `+0xCAA8` | float[10] | 10 | per suit row (index 0xCED48) value 0..100 that grows with use (suit dirtiness) | likely |
| `+0xCAD0` | i32 | 1 | counter used with the suit dirt logic | guess |
| `+0xCAD4` | i32 | 1 | counter 0..20 used with the suit dirt logic | guess |
| `+0xCAD8` | i8 | 1 | saved interior mark (G+0x834FE4) | confirmed |
| `+0xCAD9` | i8 | 1 | saved zone id (G+0x834FE0) | confirmed |
| `+0xCADA` | i8 | 1 | saved G+0x834FEC on save, restored into G+0x834FE8 (sub-zone); 0xFF = none | confirmed |
| `+0xCADB` | i8 | 1 | saved G+0x834FF8 | confirmed |
| `+0xCADC` | u16 | 1 | start point number (loaded into 0x13936FC) | likely |
| `+0xCAE0` | float[4] | 4 | saved player position (object +0x58) | confirmed |
| `+0xCAF0` | float[4] | 4 | saved player rotation (object +0x78) | confirmed |
| `+0xCB00` | u32 | 1 | bit mask built from 64 slots at 0x1437688 at save time | likely |
| `+0xCB04` | u16 | 1 | current script/area id (zeroed on slot load) | likely |
| `+0xCB06` | u16 | 1 | value valid while flag 0x100 is set | confirmed |
| `+0xCB08` | i32 | 1 | id, -1 = none (default -1; set from object +0x9F4) | likely |
| `+0xCB0C` | i32 | 1 | script stopwatch running flag (start time at 0xCED78) | likely |
| `+0xCB10` | struct[50] | 50 | resident (NPC) record by id: +0 u8 (default 1, costume), +1 u8 (default 1), +2 flag bits, +3 i8 timetable/travel state, +6 i8 forced timetable slot, +8.. timetable entry data | confirmed |
| `+0xE280` | struct[50] | 50 | second resident record by id: +0 and +0x10 16-byte vectors, +0x20 byte, +0x24 u32 flags, +0x28 u32 | confirmed |
| `+0xEF00` | struct[256] | 256 | character state records: +0 flag byte (0x40 used, 0x20, 4), +1..+5 bytes, +6 u16 key (-1 free), +8 u32, +0xC u16, +0xE u16 health, +0x10 position 4 floats, +0x20 angle. Entries 0..99 keyed (004b0f80), entries 100..255 (from 0x9C278) rewritten at each save from live characters | confirmed |
| `+0x11300` | u8[4][256] | 256 | table of 256 four-byte entries used by the NPC manager | confirmed |
| `+0x11700` | struct[4608] | 4608 | per-place object state: +0 i8 zone, +1 i8 interior, +2 i16 node id (-1 free), +4 u32 flags, +8..+0x27 eight dwords of object data. Looked up by (zone, interior, node) by about 20 object classes | confirmed |
| `+0x3E700` | struct[256] | 256 | per-place state, 8 bytes: zone, interior, i16 node (-1 free), 2 x u16 | confirmed |
| `+0x3EF00` | struct[512] | 512 | list A of (zone, interior, i16 node): objects removed/taken for good (kept across chapter slot loads) | confirmed |
| `+0x3F700` | struct[64] | 64 | list B of (zone, interior, i16 node): same use, second class (object byte +0x499 != 0) | confirmed |
| `+0x3F800` | struct[256] | 256 | (zone, interior, i16 node, u16, i16): node value override applied to the navigation node +0x28 when the zone loads | confirmed |
| `+0x40000` | struct[128] | 128 | placed/dropped object: position x,y,z (3 floats) + i32 id (-1 free) | confirmed |
| `+0x40800` | struct[128] | 128 | (zone, interior, i16 node, u8 state default 1, u8, u16 default 100) - switchable object state (handler of object type 0x6B and others) | confirmed |
| `+0x40C00` | struct[128] | 128 | list of (zone, interior, i16 node) already visited/used by the player (first time raises statistics 0x12/0x13) | confirmed |
| `+0x40E00` | u8[4][128] | 128 | time windows of destinations, town | confirmed |
| `+0x41000` | u8[4][13][32] | 416 | time windows of destinations, 13 other areas (zones 1..6, 8..11, 0x28..0x2A) | confirmed |
| `+0x41680` | ? | 384 | not referenced | guess |
| `+0x41800` | u8 | 1 | weather: rain flag | confirmed |
| `+0x41801` | u8 | 1 | weather: profile | confirmed |
| `+0x41802` | u8 | 1 | weather: type 0 clear,1 cloudy,2 rain | confirmed |
| `+0x41803` | u8[5] | 5 | weather: more state bytes (+3, +4, +6, +7) | confirmed |
| `+0x41808` | u32 | 1 | weather: preset row / value | confirmed |
| `+0x4180C` | float | 1 | script-set float, default 300.0 | likely |
| `+0x41810` | float | 1 | script-set float, default 50.0 (read by 0043d400) | likely |
| `+0x41814` | i32 | 1 | event core snapshot has flag 0x2000 mark | likely |
| `+0x41818` | u32[28] | 28 | event core snapshot (core +8..+0x24 and +0xA0..+0xEC), written at each save | confirmed |
| `+0x41888` | u16[2][128] | 128 | once-only list kind 0: pairs (script number, event id) | confirmed |
| `+0x41A88` | u16[2][128] | 128 | once-only list kind 1 | confirmed |
| `+0x41C88` | u16[2][128] | 128 | once-only list kind 2: resume points already saved (opcode CD) | confirmed |
| `+0x41E88` | u16[2][128] | 128 | once-only list kind 3 | likely |
| `+0x42088` | i16 | 1 | current music track number (sound manager) | likely |
| `+0x42090` | u16[2][128] | 128 | pair list (add 0044f720, test 0044f760) | confirmed |
| `+0x42290` | ? | 768 | not referenced | guess |
| `+0x42590` | i16[4] | 4 | four counters (-1 = off), incremented by 0x60FB90..0x60FF10 | likely |
| `+0x42598` | u8[3] | 3 | three option bytes of the 0x60F/0x614 module (its +0x634, +0x638, +0x640) | likely |
| `+0x4259C` | u32[6] | 6 | block of the 0x604..0x60A module: +0 flags (bits 1, 0x80), +4.. three ids (0x3520, 0x351E, 0x351F), then u16 values (defaults 0x7E1, 0x5CA, 0x3E6, 0x7E1); carried over a slot load (0xCEB04..0xCEB18) | likely |
| `+0x425B4` | u32 | 1 | bit mask; all of the low 9 bits set gives an achievement; kept across slot loads | confirmed |
| `+0x425B8` | ptr | 1 | scripted camera request: object pointer (runtime) | confirmed |
| `+0x425BC` | float[4] | 4 | scripted camera request: position | confirmed |
| `+0x425CC` | float[8] | 8 | scripted camera request: two 4-float vectors | confirmed |
| `+0x425EC` | i32 | 1 | scripted camera request: active flag | confirmed |
| `+0x425F0` | u32 | 1 | scripted camera request: handle | confirmed |
| `+0x425F4` | i32 | 1 | scripted camera request: kind (6, 7, 8) | confirmed |
| `+0x425F8` | float[2] | 2 | scripted camera request: two floats (100.0 default) | confirmed |
| `+0x42600` | u32[2] | 2 | two object handles (runtime) | likely |
| `+0x42608` | float | 1 | car value handed over from the car object +0x11D8 (fuel; -100 = empty) | likely |
| `+0x4260C` | float[5] | 5 | max health per character kind (defaults 100, 85, 100, 1000, 100) | confirmed |
| `+0x42620` | float[5] | 5 | health per character kind | confirmed |
| `+0x42634` | float[5] | 5 | shown health per kind (moves toward health) | likely |
| `+0x42648` | float | 1 | value set by 004fe590 | guess |
| `+0x4264C` | float | 1 | pulse/stamina limit (default 100.0) | likely |
| `+0x42650` | float | 1 | pulse/stamina value (rises, compared with the limit) | likely |
| `+0x42654` | ? | 1 | not referenced separately (copied on slot load) | guess |
| `+0x42658` | float | 1 | recovery delay timer (set to 300.0) | likely |
| `+0x4265C` | float[5] | 5 | pulse rate multiplier per kind (reset to 100.0) | likely |
| `+0x42670` | float[5] | 5 | timer of that multiplier per kind | likely |
| `+0x42684` | float[5] | 5 | gauge A per kind, 0..100 (hunger or sleepiness) | likely |
| `+0x42698` | float[5] | 5 | gauge A second value (kept >= 0) | guess |
| `+0x426AC` | float[5] | 5 | gauge A rate multiplier (reset to 100.0) | likely |
| `+0x426C0` | float[5] | 5 | gauge A multiplier timer | likely |
| `+0x426D4` | float[5] | 5 | gauge B per kind, 0..100 (the other of hunger/sleepiness) | likely |
| `+0x426E8` | float[5] | 5 | gauge B second value | guess |
| `+0x426FC` | float[5] | 5 | gauge B rate multiplier | likely |
| `+0x42710` | float[5] | 5 | gauge B multiplier timer | likely |
| `+0x42724` | i32[4] | 4 | clock (day, hour, minute, second) at the start of the chapter | confirmed |
| `+0x42734` | u32 | 1 | chapter counter compared with rank thresholds on the result screen | likely |
| `+0x42738` | u32 | 1 | chapter counter (adds a short from 0044e120) | likely |
| `+0x4273C` | u32 | 1 | chapter counter (added in the player update 0052ebc0) | likely |
| `+0x42740` | struct[10] | 10 | per suit row: i32, i32, float, float (suit cleaning state used by 0x5FB8C0) | likely |
| `+0x427E0` | i32 | 1 | suit row | confirmed |
| `+0x427E4` | i32 | 1 | previous suit row | likely |
| `+0x427E8` | u8 | 1 | byte, carried over a slot load | guess |
| `+0x427E9` | i8 | 1 | level -1..n (default -1) compared by the 0x56F9A0 / 0x62E640 code; kept across slot loads when not -1 | likely |
| `+0x427EA` | u16 | 1 | zeroed by the initialiser only | guess |
| `+0x427EC` | u16[2] | 2 | resume event: script number, event id | confirmed |
| `+0x427F0` | float | 1 | real time spent in the chapter (frame delta added by the field task) | likely |
| `+0x427F4` | i32 | 1 | counter (0064fa30) | guess |
| `+0x427F8` | u32 | 1 | bit mask 1<<zone set on entering a zone | confirmed |
| `+0x427FC` | u8 | 1 | toggle used by 0x64FA30 / 0x650C60 | guess |
| `+0x427FD` | u8 | 1 | flag set by script opcode, read by the player code | likely |
| `+0x427FE` | u8[2] | 2 | two values 0..2 picked by NPC code (rand % 3) | likely |
| `+0x42800` | u64 | 2 | play time in seconds (low, high); kept across slot loads | confirmed |
| `+0x42808` | ? | 1 | not referenced | guess |
| `+0x4280C` | float | 1 | timer reset at chapter start | likely |
| `+0x42810` | u64 | 2 | play time at the start of the script stopwatch | likely |
| `+0x42818` | u8[4096] | 4096 | bit set (32768 bits); first setting of a bit bumps counter kind 1; carried over a slot load | confirmed |
| `+0x43818` | u32[2] | 2 | escort/chase mission state saved from CEvent+0x3000/+0x3004 (type 0x1F5) | confirmed |
| `+0x43820` | u8[2] | 2 | two field-task flags | likely |
| `+0x43822` | i16 | 1 | field-task value (seconds-like, scaled) | likely |
| `+0x43828` | u64[16] | 16 | 64-bit mask per index (object byte +0x152F) used by the 0x62E/0x62F code | likely |
| `+0x438A8` | i32 | 1 | one-shot flag | likely |
| `+0x438AC` | float | 1 | car value handed over from the car object +0x11F4 (durability; -100 = wrecked) | likely |
| `+0x438B0` | i32 | 1 | NPC manager mode (setter 004b21b0) | likely |
| `+0x438B4` | u32[64] | 64 | event core snapshot, second part (core +0x428, 0x100 bytes) | confirmed |
| `+0x439B4` | u32[4] | 4 | 16 bytes shared by all records: copied to header +0x110 on save and from the header on load; carried over a slot load | confirmed |
| `+0x439C4` | i32 | 1 | counter capped at 10 | confirmed |
| `+0x439C8` | i32 | 1 | counter capped at 10, multiplies the salary (SALARY.PRM) | confirmed |
| `+0x439CC` | i32[2] | 2 | weather override: day, part of day | confirmed |
| `+0x439D4` | i8 | 1 | weather override value, -1 = none | confirmed |
| `+0x439D5` | u8 | 1 | field-task flag | likely |
| `+0x439E4` | i32[4] | 4 | two pairs of frame counters (previous, current), capped at 36000 | likely |
| `+0x439F4` | u32[27] | 27 | per-chapter table 1 (0x6C bytes, result screen) | likely |
| `+0x43A60` | u32 | 1 | value zeroed by the initialiser, used by the result screen | guess |
| `+0x43A64` | u32[27] | 27 | per-chapter table 2: result written at index chapter+1 | confirmed |
| `+0x43AD0` | u32[27] | 27 | per-chapter table 3 | likely |
| `+0x43B3C` | float[67][16] | 1072 | weapon durability, carried: 16 floats per weapon item 0..66 (one per held piece, sorted) | confirmed |
| `+0x44BFC` | float[67][16] | 1072 | weapon durability, list 2 (0x97C84) | confirmed |
| `+0x45CBC` | ? | 1 | last dword of the record, not referenced | guess |

## What is still open

- Which of the two stored item lists (`+0xB130`, `+0xB71C`) is the toolbox: the mod's code calls the first "stored", but the weapon durability table pairs with the second.
- Which gauge is hunger and which is sleepiness (`+0x42684` and `+0x426D4`).
- The fields of a per-place object entry (`+0x11700`, 4608 entries of 0x28 bytes) beyond its key and flags: they belong to about twenty object classes, each with its own use of the eight data words.
- The meaning of single bits in the story flag array (`+0x890`, 6190 bits) and in the 32 768-bit set at `+0x42818`.
- The minigame blocks at `+0x42590..+0x425B4`, the three per-chapter tables at `+0x439F4` and the masks at `+0x43828`.
- A field reached only through a record pointer with a record-relative offset would not have been found by the scan of constant offsets.

## The tool

`tools/dpsave.py` reads a `dp.sav` and never writes it:

```
python3 tools/dpsave.py dp.sav                  the header and one line per record
python3 tools/dpsave.py dp.sav --record 0       every field of record 0 that holds something
python3 tools/dpsave.py dp.sav --diff 5 6       the fields that differ between two records
python3 tools/dpsave.py dp.sav --coverage       how much of the data the map explains
```

Item lists are printed with the items' English names.
