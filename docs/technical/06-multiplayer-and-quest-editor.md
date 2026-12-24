# 06. Multiplayer and the quest editor

**Summary.** This document describes two experimental features of UltimateFIXDP that add something to *Deadly Premonition: The Director's Cut* (`DP.exe` 1.01b, 32-bit, base 0x400000) instead of repairing it. *Multiplayer for two* lets two running games show each other's player character: each player keeps their own game and story, and the other one appears as a second character object with the player's model, suit, motions, weapon and car, fed by a small UDP protocol. The *quest editor* lets a player write a short quest in a browser page served by the mod and run it in the game through the game's own event script interpreter, message system and talk mode. Since 0.8.0 a quest can also be made in a separate program, DPQuest Studio, and kept as a `.dpquest` file that a mod can carry. Both are built from static reverse engineering; the author cannot run the game. Multiplayer was only ever tried by one tester alone, against a delayed copy of himself (the "mirror"), never between two computers; that limit is stated in every status line.

## Contents

**Part A. Multiplayer**

1. [The design decision](#1-the-design-decision)
2. [The other player's figure](#2-the-other-players-figure)
3. [Motions by resource id](#3-motions-by-resource-id)
4. [The upper-body layer: aiming, shooting, reloading](#4-the-upper-body-layer-aiming-shooting-reloading)
5. [The waist turn](#5-the-waist-turn)
6. [The weapon object](#6-the-weapon-object)
7. [The shot flash](#7-the-shot-flash)
8. [The car](#8-the-car)
9. [The network protocol](#9-the-network-protocol)
10. [The mirror test mode](#10-the-mirror-test-mode)
11. [The F10 page](#11-the-f10-page)
12. [Chat, name label and map mark](#12-chat-name-label-and-map-mark)
13. [What is not synchronised and why](#13-what-is-not-synchronised-and-why)
14. [Risks and switches](#14-risks-and-switches)

**Part B. The quest editor**

15. [Overview](#15-overview)
16. [The mod's own DSB script](#16-the-mods-own-dsb-script)
17. [Extra MES text records](#17-extra-mes-text-records)
18. [The game's talk mode](#18-the-games-talk-mode)
19. [The step runner](#19-the-step-runner)
20. [The browser editor and its local HTTP API](#20-the-browser-editor-and-its-local-http-api)
21. [Map tiles from the game's archives](#21-map-tiles-from-the-games-archives)
22. [Limits and what is missing](#22-limits-and-what-is-missing)
23. [DPQuest Studio and `.dpquest` files (0.8.0)](#23-dpquest-studio-and-dpquest-files-080)
24. [Sources in the code](#24-sources-in-the-code)
25. [The multiplayer since 0.8.38](#25-the-multiplayer-since-0838)

Status wording, exactly one of:

- **confirmed in the game by the tester**
- **confirmed only in the one-player mirror test**
- **not confirmed in the game**

Terms used throughout. *The player object* is the game's object for the player character (class `CPlayer`, vtable 0x7767FC); its handle is at 0x8A9BA4. *CGame* is the game's main state object. *The figure* (called "the doll" in the code) is the second character object the mod creates. *Thiscall* is the calling convention where `ecx` holds the object. Offsets such as `+58h` are hexadecimal offsets into an object.

---

# Part A. Multiplayer

## 1. The design decision

**Goal.** Two people play at the same time and see each other in the town.

**How the game does it.** It does not. The game has no network code at all: its import table has no `ws2_32`, and of Steam it uses only login and achievements. More important, the game is built around one player:

- The player's handle at 0x8A9BA4 is referenced **8390 times** in the code, 275 of them in the enemies' AI. Enemies, the camera, the HUD, events and the clock all take the player from there and nowhere else.
- The story runs through 8919 script events that set 6190 flags, started by the local player's actions, with cutscenes for one actor.
- The simulation is not deterministic: one shared random generator used by logic and drawing alike, a variable frame time, PhysX, and objects built on a background thread. Running the same inputs on two machines (lockstep) cannot work.
- World objects (enemies, residents) exist only in the cells around each machine's own camera.

So a fully shared story, where two players are in one world and the same enemies attack both, is not feasible without rewriting the game.

**What the mod does.** The design agreed with the project owner is "online-first, each in their own game": each player runs their own game with their own story, enemies and clock, and the other player is *shown* there as a second character and his car. Nothing the other game sends changes the local story or save. The plan is layered: position first (done), then cars (the driven car is done), then time and weather, then enemies; the later layers are not built.

The game already shows that a second copy of the player model is safe: its own "smoke and wait" scene creates a plain character object of type 13h with the player's model beside the player, and the wardrobe screen creates ten at once.

**Code.** `src/modules/net_coop.cpp` (session and protocol), `src/modules/combat_strafe.cpp` (the figure), `src/modules/cheats.cpp` (the car), `src/modules/net_chat.cpp`, `src/ui/net_page.cpp`.

**Status.** not confirmed in the game (a session between two computers has never been run; see the sections below for what the mirror test covered).

---

## 2. The other player's figure

**Goal.** A character that looks like the other player, standing where the other game says.

**How the game does it.** The game makes "plain characters" itself: class `CCharacter` (vtable 0x770224), object type 13h, with no AI, no schedule and nothing in the save. At 0x4B04BC it creates one with the object factory FUN_005E7620 (thiscall on 0x0143C078; arguments type and 0), gives it a model with FUN_006BE6E0`(obj, model, textures, nodes, 0)`, sets bits 100400h at `+DCh`, and plays a motion through virtual slot `+54h`.

The player's model depends on his suit. Three tables of 41 rows at 0x008C3380, 0x008C3428 and 0x008C34D0 hold the model, texture and node resource ids of each row. The game computes the row (FUN_005FB4D0) as: the value at CGame + CED48h, plus 10 when the byte at CGame + 8CA12h (the playable character kind) is 4, plus 20 when the byte at CGame + 8C5E4h is not 1, and row 40 for one special combination.

**What the mod does.** The mod's photo mode already made such an object from a resident's model. For multiplayer the same code takes the model from the suit tables instead:

1. Each game sends its own suit row. The receiver asks for a figure in that row.
2. The three resources are loaded with the game's loader FUN_0040B330`(CGame, id, group, 1)` in the game's own costume group 0Ah, whose resources survive a door (those of group 0Bh do not everywhere); the object itself must not, see below.
3. The factory makes a type 13h object; the mod checks that its vtable is 0x770224, sets the model, links the model's face set, and plays an idle motion.
4. Every update the figure's position (`+58h..+60h`) and heading (`+7Ch`) are written from the last state received, eased over a few frames; a jump of more than 40 units is applied at once.
5. When the other player wears another suit, the figure is deleted (FUN_006C5DA0) and made again in the new row. If a row does not load, the plain suit (row 0) stands in and that row is remembered as failed.
6. When the other player is in another location or silent, the figure is parked 400 units under the ground rather than deleted.

Type 13h objects die at the end of a scene and at a full reload. A level change does not delete them: `FUN_005E0F50`, which clears the old level, goes through a list of object types (6, 8 to 12h, 16h to 1Ch) and 13h is not on it. A figure left standing then keeps pointers to hair and clothes of the physics scene that is gone, and the game crashes in `FUN_007184F0` (seen at `00718859` and `00718888`, half a second after the change). So the mod wraps the two calls of that function in the field task (`005D414D`, `005D44B1`) and removes its figures, their weapons and the borrowed cars first (`NetLevelGoes`). The mod looks the figure up by its handle before every use and asks for a new one (at most every 3 seconds, in free play only).

The figure is visible only while both games report the same *zone triple*: the three dwords at CGame + 834FE0h, + 834FE4h and + 834FE8h, which identify the place.

The mod's own mistake, fixed in a test build: the byte at CGame + 8C5E4h was first read as four bytes. The comparison "not 1" was then always true, the row was always off by 20, and the figure stood without his jacket. Reading a game byte as a dword gives a wrong result silently; it is listed among the project's lessons.

Before any of the game's functions is called, its first 8 bytes are compared with the bytes of 1.01b. If one differs, the feature does nothing and says so in the log.

**Code.** `DollSpawn`, `DollRemove`, `DollAlive`, `NetPartnerStep`, `PartnerTick` in `src/modules/combat_strafe.cpp`.

**Status.** confirmed only in the one-player mirror test (the figure as the player's model with a name over the head). The suit-row fix (bytes instead of dwords) is not confirmed in the game.

---

## 3. Motions by resource id

**Goal.** The figure plays the very motion the other player's character plays: walking, running, opening a door, sitting at the wheel.

**How the game does it.** An actor keeps its main animator inside itself at `+178h`: the current motion pointer at `+18Ch`, the time in frames at `+194h`. Motions are resources with numbers. FUN_006B2D50`(resourceManager, pointer)` gives the resource id of a motion pointer; FUN_006B2BE0`(resourceManager, id, 1)` gives the pointer for an id, or 0 when that motion is not in memory. A motion is started through the actor's virtual slot `+54h`.

**What the mod does.** A pointer means nothing in another process, but the resource id is the same in both games. Each game sends the id of its player's current motion. The receiver looks the id up; if the motion is in memory there, the figure plays it.

When the id is unknown or the motion is not loaded on the receiving side, a fallback is used: three motions *learnt* from the local player. The mod watches the local player's speed over the ground (under 0.5 units per second = standing, under 9 = walking, otherwise running) and remembers the motion he kept for half a second at each speed, plus his sitting motion at the wheel. The packet carries the sender's kind (0 stands, 1 walks, 2 runs, 3 at the wheel), and the figure plays the learnt motion of that kind. This learning came from the earlier local "partner on the gamepad" experiment, where its first version copied whatever motion the player had every update, so his turns, aiming and door motions became the partner's "standing".

**Code.** `NetPartnerStep` (sending `me.motion`, looking up `g_netMotion`) and `PartnerTick` (learning and playing) in `src/modules/combat_strafe.cpp`.

**Status.** confirmed only in the one-player mirror test (the tester's confirmation covers the figure as a whole; single motions were not itemised, and in the mirror every motion the local player plays is in memory by definition, so the "not loaded on the other side" fallback was not exercised).

---

## 4. The upper-body layer: aiming, shooting, reloading

**Goal.** The figure raises his weapon, fires and reloads when the other player does.

**How the game does it.** Aiming, firing and reloading never reach the main motion. The game plays them on *layer 0* of the actor, over the upper body only (the subtree of the skeleton node `N_BODY1`):

- `obj->vtbl[58h](layer, motion, 0, 0, 1)` starts a motion on the layer (FUN_00416E80 for these classes);
- `obj->vtbl[5Ch](layer, "N_BODY1", blend)` blends the layer in over that subtree; a negative blend takes it off (FUN_0040FCF0).

The layer's animator is at `obj+280h` (motion at `+14h`, time at `+1Ch`); bit 0 of the word at `obj+288h` says the layer is on.

**What the mod does.**

*Sending* (`NetArmsMine`): when the local player's layer is on, the mod turns its motion pointer into a resource id and sends it with a flag. It also sends a *restart counter*, which goes up when the motion pointer changes or when the layer's time jumps back by more than half a frame. Without the counter, a second shot (the same motion started again) would look like nothing happened.

*Showing* (`NetArmsShow`): when the received id or counter differs from what the figure plays, the mod looks the motion up by id and calls the two virtual functions on the figure, with a blend of 5 the first time and 0 for a restart. When the flag goes off, the layer is blended out with -5.

The whole part runs only if the figure's two virtual slots hold exactly the expected functions and the weapon functions' bytes match 1.01b.

**Code.** `NetArmsOk`, `NetArmsMine`, `NetArmsShow` in `src/modules/combat_strafe.cpp`. Switch: `[Coop] NetWeapons`.

**Status.** confirmed only in the one-player mirror test (aiming).

---

## 5. The waist turn

**Goal.** The figure aims up and down as the other player does.

**How the game does it.** The aim pitch is not part of any motion. The game turns the skeleton node `PM_WAIST` by hand: it writes a quaternion (four floats describing a rotation) into that node's record. The node records are an array at `[obj+1E4h]`, A0h bytes each; the index of the waist node is the 16-bit value at `obj+5FEh`.

**What the mod does.** While the local player's layer is on, the four floats are read from his waist record and sent with a flag. On the other side they are written into the figure's waist record every update while its layer is on. The receiver accepts only finite values within plus or minus 1.01, as a quaternion's components must be, and checks that the node index is in range and the record's memory is readable before writing.

**Code.** `NetArmsMine`, `NetArmsShow` in `src/modules/combat_strafe.cpp`; validation in `Pump` in `src/modules/net_coop.cpp`.

**Status.** confirmed only in the one-player mirror test (aiming; the up and down turn was not itemised separately).

---

## 6. The weapon object

**Goal.** The figure holds the weapon the other player holds.

**How the game does it.** A held weapon is an object of its own (type 14h), made by FUN_004DEDA0`(owner, item, hand, 1)` with hand 1 for the right hand; the game uses the same call for residents (FUN_00479C70). The weapon reads its owner through a **bare pointer** every frame. The player's weapon handle is at `player+864h` and the weapon's item id at `weapon+4A8h`. The item table is a pointer at CGame + 835000h, DCh bytes per item, starting with the item's name.

**What the mod does.** Each game sends the item id of the weapon in its player's hand (0 for none). The receiver:

1. Builds the model and texture names from the item's name (`<name>.XMD`, `<name>.XPC`) and asks the resource manager for them by name (FUN_006B2C30). If they are not in memory in this game, the weapon is not shown and the log says so. It asks again at most every 2 seconds.
2. Calls FUN_004DEDA0 with the figure as owner.
3. Deletes the weapon when the item changes, when the figure is hidden, and always **before** the figure is deleted, because of the bare owner pointer. Deletion detaches it first if it is attached, then uses the game's own deferred delete (the object's virtual slot `+30h`).

**Code.** `NetWeaponAlive`, `NetWeaponDrop`, `NetArmsShow` in `src/modules/combat_strafe.cpp`.

**Status.** confirmed only in the one-player mirror test (the weapon in the figure's hand). In the mirror the weapon's model is always in memory; the "not loaded here" case was not exercised.

---

## 7. The shot flash

**Goal.** See and hear the other player's shots, without hurting anything.

**How the game does it.** The muzzle flash and the bang are one effect call: FUN_0044D710`(fx, matrix, 0, mode, 0, 0)`, where `fx` is the 16-bit value at offset CCh of the item's table entry and `matrix` is the world matrix of the weapon's node `PN_MUZZLE` (FUN_006C3B80 gives a node's matrix). Bullets are separate. Every shot takes one round from the clip, a float at CGame + 98E50h + item * 4; the item in hand is at CGame + 98E48h. Even the endless pistol passes through the same decrement.

**What the mod does.** *Sending:* a shot counter goes up whenever the clip of the item in hand went down between two updates (a drop of 50 or more is ignored as a reload or item change). *Showing:* when the received counter is higher than the last one, by fewer than 8, and the figure holds a weapon, the mod calls the effect function at the figure's muzzle node. No bullet is created, so the other player's shots hurt nobody and nothing in the local story.

**Code.** `NetArmsMine` (the counter), `NetArmsShow` (the effect) in `src/modules/combat_strafe.cpp`.

**Status.** confirmed only in the one-player mirror test (flash and sound).

---

## 8. The car

**Goal.** When the other player drives, his car is seen driving, with him at the wheel, and it can be bumped into, without ever harming the local player.

### 8.1 Which game car is used

**How the game does it.** Cars are numbered objects (vtable 0x773F74; the number is the 16-bit value at `car+2Eh`, and can be 0). The mod's car spawner already asks the game for a numbered car with FUN_005F1840`(0x0143C078, number, -1, 1)`. A driver is attached to his car: bit 4 of `player+DCh` is set and the car's handle is at `player+21Ch`. The player state at `+654h` is 87h at the wheel and 88h while getting out.

**What the mod does.** Each game sends the number of the car its player drives. The receiver takes **one of the local game's own numbered cars** with the spawner's call and moves it. Accepted numbers are 7, 8 and 77 to 90; any other number, including 0, falls back to car 7. The car is shown only in free play outdoors in the town: gameplay mode 3, no event running, the world-streaming bit set, zone 0.

### 8.2 Pose

**How the game does it.** FUN_00541760`(car, position, rotation)` writes the car's place (`+58h..+60h`) and its three angles (pitch, heading, roll at `+78h`, `+7Ch`, `+80h`) and rebuilds the picture. It touches no physics. It also raises bit 20000000h at `car+434h`, which the car's own update answers by tearing down its physics actors.

**What the mod does.** The received place and angles are eased (angles the short way round; a jump of more than 60 units at once) and written every update with that function; the teardown bit is cleared again right after.

The mod's own mistake, fixed in a test build: the height first sent was the player's own height in the seat, which a log showed to be 3.3 units under the car's own origin, so the other car drove half sunk in the road. The car's own position is sent now.

### 8.3 The kinematic collision boxes

**How the game does it.** What can be bumped into, for a parked car, is a set of boxes the game builds once (FUN_0054F000) when the player comes within 100 units. They are *static* physics actors and never move. A car moved by the mod would drive away from its own collision.

**What the mod does.** With `NetCarCollision=1`, when the other car comes within 90 units of the local player the mod frees the game's static boxes (FUN_00718F00) and builds them again as *kinematic* ones: actors that are moved by code and push other bodies. It does this by changing one byte for one call: the creation flags at 0x0054F2A8 from 44h to 42h, then back. FUN_00719990`(car, -1, 1)` ties the boxes to the car's bones, and the engine then carries them along every frame, tilt included. `car+12F0h = 1` keeps the game's own box code off. Beyond 110 units the boxes are freed.

### 8.4 The driver's seat

**How the game does it.** Drivers and passengers are attached to a named node of the car's model with FUN_006C2880`(child, parent, parentNode, ...)`; the seat nodes are `PM_SEAT_ML`, `FL`, `MR`, `FR`, `MB`, `FB`. FUN_006C2B70 updates an attached object.

**What the mod does.** The figure is attached to `PM_SEAT_ML`, or `PM_SEAT_FL` when the model has no such node, and then rides with the car by itself; the attach update is called in the same game update so the figure does not lag one frame. A flag at `figure+24h` (8000h) keeps the figure from being deleted with the car. If the model has neither node, the figure is hidden. The figure plays the sitting motion (received by id, or the learnt one).

### 8.5 The rules that avoid throwing the local player

Three rules exist because of things seen in test builds:

1. **Never place the other car within 22 units of the local player.** A car put on top of the player threw him under the ground. Inside that radius the car is simply not moved.
2. **Never ask the game for the number of the car the local player himself drives.** The game would put that car back at its spawn place, under him. If both players drive the same number, the receiver uses 8 instead of 7 or 7 instead of anything else. If the game still hands back the very object the local player sits in, another number is tried and the object is refused.
3. **Let go cleanly.** When the other player gets out or leaves the place, the kinematic boxes are freed and the car stays where it is as an ordinary parked car of the local game.

**Code.** `NetCarAt`, `NetCarRelease`, `NetCarBoxesOff` in `src/modules/cheats.cpp`; `DrivenCar`, `NetSeat`, `NetUnseat` and the car branch of `NetPartnerStep` in `src/modules/combat_strafe.cpp`.

**Status.** confirmed only in the one-player mirror test for the car being shown at the right height. Not confirmed in the game: the driver on the seat, the kinematic collision boxes, and rules 1 and 2 after their fixes (the faults were seen; the fixes were not reported on). Note that in the mirror the "same car number" case of rule 2 happens on every frame, so it is the best-exercised path.

---

## 9. The network protocol

**Goal.** A transport simple enough to audit, that never blocks the game and never trusts what it receives.

**What the mod does.** `ws2_32.dll` is loaded at run time, only when a session is started, so a game that never uses multiplayer starts exactly as before. One non-blocking UDP socket is used by both the game's update and the picture's frame, behind one small spin lock. The protocol version is **6**; every datagram carries a four-byte mark and the version, and a datagram of another version is dropped.

### Packets

| Datagram | Mark | Size | Content |
|---|---|---|---|
| State | `UFXP` | 144 bytes | sequence number, zone triple, position, heading, flags (bit 0 at the wheel, bit 1 upper-body motion on, bit 2 waist turn given), car number, car position and three angles, main motion id, suit row, upper-body motion id, weapon item, shot counter, restart counter, name (16 characters), waist quaternion |
| Chat | `UFXC` | 204 bytes | line id, text (96 characters) |
| Query | `UFXQ` | 8 bytes | "is a server here?" |
| Info | `UFXI` | 88 bytes | server name (24 characters), host's name (16), players 1 or 2 |

### Rates

- The state goes out at most every 50 ms (about 20 a second), from the game's update, only once a peer is known.
- Incoming datagrams are read from the game's update and also from the picture's frame, so they are still read while the game is paused or the menu is open. At most 48 are read per call.
- A peer is "seen" while its last state is under 3 seconds old; after 5 seconds of silence a notice says the player is gone.

### Validation

A state datagram is used only if all of these hold:

- exact size, mark and version;
- it comes from the one peer's address and port (see below);
- its sequence number is newer than the last one (a number more than 2000 behind is taken as "the other game was started again");
- kind 0..3; heading and car angles finite and within 100; positions finite and within 1,000,000; car number under 10000h; motion ids between -1 and FFFFh; suit row 0..40; weapon item 0..16Dh; waist components within 1.01.

Names and chat lines are forcibly terminated and control characters are replaced by spaces. On top of the packet checks, every pointer derived from received numbers (a motion looked up by id, an item table entry, a node record) is checked for readable memory before it is used.

### Host and client

One game is the *server* (host): it binds `[Coop] NetPort` (47900) exactly and waits. The other *joins* by address (`a.b.c.d` or `a.b.c.d:port`); if port 47900 is taken on its machine, it takes any free one, which also lets a second game on the same computer join. The server **takes its first caller** as its peer and ignores everyone else until that peer has been silent for 5 seconds; then the place is free again. There are two players, no more. The last four joined addresses are kept in the ini (`Recent1..4`).

Over the internet the host needs UDP port 47900 reachable, or both players use a virtual network (ZeroTier, Radmin VPN, Hamachi and the like).

### LAN discovery

The list of servers is asked for with a broadcast query on the server port, plus one query to each recent address. Every server answers with an info datagram. A server that has not answered for 9 seconds leaves the list. There is no internet-wide list: that needs a master server somebody hosts, and the project has none.

### Chat reliability

UDP loses packets, and there is no acknowledgement. Each chat line gets an id (from the tick count and a running counter) and is sent **six times**, 150 ms apart. The receiver keeps the last 16 ids and shows a line once. Up to four outgoing lines wait at a time.

**Code.** `Packet`, `ChatPacket`, `QueryPacket`, `InfoPacket`, `Pump`, `NetCoopExchange`, `NetCoopPeer`, `NetDiscover`, `NetHostStart`, `NetJoin` in `src/modules/net_coop.cpp`; the state structure `NetPeerState` in `src/base.h`.

**Status.** not confirmed in the game (no datagram has ever travelled between two games in a test; the mirror does not use the socket).

---

## 10. The mirror test mode

**Goal.** Test the figure, the weapon and the car alone, because the author cannot run the game and the tester had one computer.

**What the mod does.** In mirror mode no socket is opened. Every 50 ms the local player's own state is stored in a ring of 64 entries with the position and car position shifted 30 units along x. "The peer" is the newest entry at least 1.5 seconds old (and not older than 4 seconds), so the figure repeats the player a second and a half late, 30 units aside. A chat line is said back after the same delay. The peer's name is the player's own.

What the mirror does **not** test: the socket, packet validation, host and client roles, discovery, two different sets of loaded resources (a motion or weapon model missing on one side), two different zone triples, two different stories, and real network jitter.

The mirror button is hidden by default: the project owner did not want a "test for one" visible to players. `[Coop] NetTest=1` shows it; `NetPartner=1` with `NetPeer=mirror` starts it with the game.

**Code.** The `kNetMirror` branches of `NetCoopExchange` and `NetCoopPeer`, `NetMirrorStart` in `src/modules/net_coop.cpp`.

**Status.** confirmed in the game by the tester (the mode itself is what the tester used).

---

## 11. The F10 page

**Goal.** Start and join a session without editing the ini.

**What the mod does.** The page "Multiplayer" of the mod's F10 menu has:

- the session's state (off, waiting for a player, who is heard and where);
- your name (`NetNick`) and your server's name (`ServerName`), typed in the page;
- "Start a server" and "Leave";
- joining by a typed address;
- the list: servers of the local network that answered (asked again every few seconds while the page is shown), then recent addresses that did not answer;
- this computer's own IPv4 addresses, to tell the other player;
- with `NetTest=1`, the mirror button.

Mouse and keyboard work; on a pad, up and down walk the list and A joins the chosen server.

**Code.** `src/ui/net_page.cpp`.

**Status.** not confirmed in the game (the page and the LAN list shipped without confirmation).

---

## 12. Chat, name label and map mark

**Goal.** Talk to the other player, know who the figure is, find him on the map.

**What the mod does.** All three are drawn with the mod's own font (so Ukrainian works), once per frame from the Present hook.

- **Chat.** `T` opens a line (in the game window, with the F10 menu closed, in a played world); Enter sends, Esc closes, Tab completes a command. While the line is open the game sees no keys. Letters come from the key state through `ToUnicodeEx` with the game window's keyboard layout, so the Windows layout switch works. Commands: `/nick name`, `/tp` (the local player is moved next to the other one; same location only), `/clear`, `/help`. Lines fade after 12 seconds.
- **Name label.** The figure's position plus 21 units of height is multiplied by the game's view-projection matrix and drawn as the other player's name when it lies in front of the camera and on screen. The position must be fresher than a quarter of a second.
- **Map mark.** On the pause map a blue dot with the name is drawn at the other player's place when both are in the same area. The place is converted with the pause map's own centre (`+8ED0h`, `+8ED8h`) and zoom (`+8EE0h`). It is drawn only with the mod's map fix active and the map north-up or south-up; the stock map turns with the player and that turn is not reproduced.

**Code.** `src/modules/net_chat.cpp` (`NetChatFrame`, `NetFigureAt`, `NetMapMark`); the map conversion in `src/modules/waypoint.cpp`.

**Status.** confirmed only in the one-player mirror test for the chat on T and the name over the head. The pause-map mark is not confirmed in the game.

---

## 13. What is not synchronised and why

This table describes the multiplayer up to 0.8.37. The clock and the weather, the other car's wheels, steering and lamps, the passenger seat and more than two players came with 0.8.38 ([section 25](#25-the-multiplayer-since-0838)).

| Not shared | Why |
|---|---|
| The story, cutscenes, quests, flags | Local by design (section 1). Each player has their own. |
| Enemies and damage | Enemies target only the local player's handle and exist only around the local camera. The other player's shots are an effect without a bullet. |
| Time of day and weather | Planned as the next layer; the recipe is known (the clock object pointed to by 0xBE1EA0: an accumulator at `+18h`, a rate at `+1Ch`) but not built. Local scripts and sleeping also set the time themselves and would have to be muted on the guest's side. |
| Parked and other cars | Only the car the other player drives is shown. Each game has its own parked cars, so **the other player's car can stand inside one of yours**. |
| A passenger seat | No passenger state was found in the game for the player; attaching the figure to another seat node is possible but not built. You cannot ride in the other player's car. |
| The other car's wheels and steering | Only place and three angles are sent. |
| Cars whose number is 0 | They fall back to car 7; spawning by model is not built. |
| Residents | Each game runs its own schedule; they agree only as far as the two clocks agree. |
| More than two players | One figure, one peer address (up to 0.8.37; four players since 0.8.38, section 25). |
| Indoor cars | The car is shown only outdoors in the town, in free play. |

---

## 14. Risks and switches

**Risks.**

- **Untested between two machines.** Everything in section 9 runs for the first time when two players try it.
- **Different loaded resources.** A motion, suit or weapon model that is not in memory on the receiving side is skipped (fallback motion, plain suit, no weapon); these paths were never exercised.
- **Calling game functions from outside their usual context.** The weapon, attach, effect and car box functions are called with objects the game did not prepare for them. Each is guarded by a byte check of the function and by memory checks of the arguments, but a guard is not a proof.
- **The patched byte at 0x0054F2A8** is changed for the duration of one call on the game thread and restored; if another thread built car boxes at that instant it would get kinematic ones. No such thread is known.
- **Running two games on one computer.** The game creates named mutexes (`Change[Player]`, `CarPhysics`, `ObjectSignal`) that two copies would share, and Steam normally refuses a second copy on one account. A real test needs two computers.
- **Trust.** The peer is whoever called the server first. Packets are range-checked and nothing received reaches the save, but there is no authentication or encryption.

**Switches** (`[Coop]` in `UltimateFix.ini`):

| Key | Meaning |
|---|---|
| `NetNick`, `ServerName` | Names shown to the other player |
| `NetPort=47900` | UDP port of a server and of the LAN search |
| `Recent1..4` | Addresses joined last |
| `NetPartner=1`, `NetPeer=` | Start with the game: an address joins, `mirror` is the test, empty is a server |
| `NetTest=1` | Show the mirror button on the page |
| `NetCarCollision=1` | The kinematic boxes of section 8.3; 0 leaves the other car a picture you pass through |
| `NetWeapons=1` | Weapon, upper-body layer, waist turn and shot flash; 0 leaves a figure that only walks and drives |

The two last switches turn off the two riskiest parts without giving up the rest.

---

# Part B. The quest editor

## 15. Overview

**Goal.** Let a player build a short quest (talk to a character, choose an answer, go somewhere, wait for an hour, get a reward) and play it in the game, without tools outside the mod.

**How the game does it.** Quests and cutscenes are *DSB scripts*: bytecode files (`UPDATA/EVENT/<NN>/0_NNNN.DSB`, 617 files, 8919 events) run by an interpreter inside the game. Each event runs as a "thread" (80 slots, a static array at 0xBDC960, C4h bytes each) inside a "process" (32 slots at 0xBDBEE0, 54h bytes each), under an event core object (pointer at 0xBD9FE8). All text comes from *MES* message files by record id.

**What the mod does.** A hybrid. Bytecode is good at what the game's own scripts do (dialogue windows, choices, banners, fades), and cannot do some things at all (spawn a character at an arbitrary point, trigger on arriving somewhere). So:

- a small DSB script of the mod's own provides the dialogue, choice and banner events (section 16);
- its texts are extra MES records rewritten for each step (section 17);
- the character is the mod's figure from Part A's section 2, with a resident's model;
- everything else (placing, arrival, waiting, rewards, order of steps) is native code in the mod (section 19);
- the quest is edited in a browser page served by the mod (section 20) or in DPQuest Studio (section 23).

Until 0.7.22 everything in Part B needed `[Debug] MissionLab=1`. Since 0.8.0 the quests' text records are added with `[Debug] QuestTexts=1`, which is the default, so quests run without the lab switch; `MissionLab=1` now only turns on the lab's own experiment keys (Numpad 7 and its neighbours). That quests run this way without the lab switch has not been confirmed in the game.

---

## 16. The mod's own DSB script

**Goal.** Run events of the mod's making through the game's own interpreter.

**How the game does it.** A DSB file starts with the tag `6BSD`, a version (11) at `+08h`, a section table at 80h and an event table at A0h. Each event record (20h bytes) holds the script number, the event id, a code offset and a name. The loader FUN_0070DD40`(core, buffer, 4)` registers a script buffer in a slot table of the event core (0xBE06A0, 10h bytes per slot, 384 slots, at least 35 free) and *relocates it in place*: it adds the buffer's address to a list of dwords (the name pointers). The slot is never cleared by a zone change, the title screen or a load. Scripts are found by the number inside the file, not by file name; numbers from 698 up are free.

Events are started from native code with FUN_0043C140, `RunEvent(0, scriptNumber, eventId, a, actor, flags)`, a thiscall on the event object (pointer at 0xBD9E58) that returns the process slot or -1.

A command in the bytecode is an 8-byte header (block length, parameter length, opcode, group, flags, zero) followed by its parameters. The project's study decoded the opcodes needed here: 80h and 83h for dialogue and choice, 84h for giving an item, calls and conditions, and the wrappers of the game's shared script COMMON 3.

**What the mod does.**

1. *Build time.* A Python script (`tools/build_lab_dsb.py`, on top of the script library `tools/dsb.py`) assembles script **900** and writes it as a byte array into `src/lab_dsb.h` (2577 bytes, 16 events), with the list of offsets the game will relocate.
2. *Registration* (`LabRegister`). The first 8 bytes of the loader and of `RunEvent` are checked. The event core must be ready (its slot table pointer at `+AECh` equals 0xBE06A0). The array is copied into a fresh read-write buffer that is **never freed**, because running threads point into it, and because relocation is not idempotent: the same copy must never be given twice. Then the loader is called.
3. *Running.* `RunEvent(0, 900, event, 0, actor, 0)`. The mod refuses unless the game is in free play: gameplay mode 3, no script event active, no scene, no video, no event block.
4. *Knowing when it is over* (`LabProcess`). The mod scans the 32 processes for one whose event record pointer (`+48h`) lies inside its buffer.

Events in script 900: test events of the first experiments (a fade, a line with a yes/no choice, a banner with its sound, a talk with a gift), and the quest runner's own: banner (20), talk with a choice and a gift (21), the first answer's branch (22), a plain talk (25), a single line (26).

A dead end worth knowing: the script's own give-item command (opcode 84h) gave nothing when run from the mod's events. The mod therefore watches for the first answer's branch itself (`LabWatchFrame`: an event thread of script 900 running event 22 or 13, or that pair as the event core's last called event) and gives the item with the game's native call FUN_005019B0`(CGame, id, count, 1, 0, 0)` when the event is over. That call answers -2 when the game's item table lets the player own none of an item; several weapons can only be owned in their other version, and the mod says so instead of pretending.

**Code.** `src/lab_dsb.h`; `LabRegister`, `LabRegistered`, `LabProcess`, `LabTick`, `LabWatchFrame` in `src/modules/combat_strafe.cpp`; `GiveItemNow` in `src/modules/cheats.cpp`.

**Status.** confirmed in the game by the tester (the mod's own script running: fade, banner, dialogue with a yes/no choice). The item for the first answer is not confirmed in the game.

---

## 17. Extra MES text records

**Goal.** Show the quest author's own text in the game's dialogue window, banner and choice list.

**How the game does it.** Script commands name texts by MES record id. The loaded message file is a table of offsets and the packed records; text uses the game's own character codes and inline markers. Ids 4413h to 4E1Fh are empty in the game's file.

**What the mod does.** The mod already has a text overlay for translators that builds a merged copy of the message file in memory. With `[Debug] QuestTexts=1` (the default since 0.8.0) or the mission lab on, that copy also gets new records appended behind the last one, with their offsets written into the table:

- 4413h to 4419h: the texts of the first experiments;
- 4420h to 4426h: the quest runner's seven texts: banner, line, question, first answer, second answer, the line after each answer.

Each record has a **fixed room of 512 bytes** (255 character words at most, plus the end word). That is what lets `LabSetText` rewrite a record in place when a step begins, without moving anything the game holds pointers to. The author's text is taken as UTF-8, braces are removed (they would be read as markers), and it is encoded with the same encoder the overlay uses; a text that cannot be encoded or does not fit is refused and logged.

This works together with a translation mod that ships its own message file as a game file: the lab records are appended to whatever file ends up bound.

**Code.** `WithLabRecords`, `LabSetText`, `LabTextsIn` in `src/modules/text_overlay.cpp`; the encoder in `src/mes.h`; ids in `src/lab_dsb.h`.

**Status.** confirmed in the game by the tester (the mod's texts shown in the game's dialogue and banner).

---

## 18. The game's talk mode

**Goal.** A talk that looks like the game's own: the framed dialogue, the player character turned to the one he talks to, the camera on both.

**How the game does it.** The shared script COMMON 3 has wrapper events for a talk (events 6 and 74 for its start and end). The wrapper takes the talk partner from the process's actor, the fifth argument of `RunEvent`. The actor value 7F64h is the game's own case for "the object whose pointer is in CGame + 8C57Ch" (handled at 0x439A00; the object is read for its position at `+58h`).

**What the mod does.** When the player stands within 12 units of the placed character and presses E:

1. the current value of CGame + 8C57Ch is saved;
2. the figure's pointer is written there;
3. the talk event of script 900 is run with actor 7F64h;
4. when the event's process ends, the saved value is put back. This matters because that field is part of the save.

Two crashes on the way, both the mod's: the first version ran the wrapper with no partner at all, and the wrapper read a null partner (a crash at 0x4BA360); the second gave actor 7F64h without an object in CGame + 8C57Ch (a crash at 0x417F8B). The working order above came from reading the game's code at both places.

One open observation: in this talk the player character is drawn translucent. The guess is that it is the game's own fade when the camera is close; the tester was asked to compare with a native talk and no answer is on record.

**Code.** `DollTalkTick` and the end-of-event restore in `LabTick`, `src/modules/combat_strafe.cpp`.

**Status.** confirmed in the game by the tester (the talk through the game's own talk mode). The translucent player is unexplained.

---

## 19. The step runner

**Goal.** Run a quest of several steps with branches, and keep its progress.

**What the mod does.** A quest in slots 1 to 9 is a text file, `UltimateFix\missions\missionN.ini`, UTF-8 or UTF-16, written by the editor or by hand. Slots from 10 up are `.dpquest` files (section 23); the runner holds both forms in the same structure, so everything below applies to both. `[Mission]` holds the name, author, start banner, end text and the number of steps (1 to 16). Each `[StepN]` has:

| Group | Keys |
|---|---|
| Kind | 0 a talk with a choice of two answers, 1 a line without a choice, 2 reach a place, 3 wait for an hour |
| Objective | `Title`, shown when the step begins |
| Talk or line | `Resident` (1..49), `Placed` and `X Y Z Yaw` (thousandths of a unit) or in front of the player, `MotionSet`, `Motion`, and the texts `Line`, `Question`, `Yes`, `No`, `AfterYes`, `AfterNo` |
| Reach | `X Y Z`, `Radius` in metres (about 4 units to a metre), `Zone` (-1 for any) |
| Wait | `Hour` (0..23) |
| When it begins | `Teleport` with a place, `SetHour`, `Weather`, `Car` with `CarPlace` (behind, well ahead, or at an exact place) |
| When it is done | `GiveItem`, `GiveCount`, `Money` (for a talk, only with the first answer) |
| Then | `NextYes`, `NextNo`: 0 the following step, -1 the quest ends, N step N |

`MissionTick` runs from the player's update on the game thread:

- A request from the menu or the editor (run, run from the first step, stop) is picked up there; the server thread never touches the game.
- If the quest has a banner, the banner event runs first and the first step waits for it.
- **A step begins** only in free play. A talk or line step also waits while the player is at the wheel (states 87h and 88h): a character would be put under the car. Beginning a step applies its world changes, places the character (the figure, with the resident's model and the chosen pose), rewrites the seven MES records and shows the objective.
- **A talk or line step** ends when the talk event reports which answer was picked. If one of the game's own scenes took the character away (type 13h objects die at a scene's end), the step begins again after the scene.
- **A reach step** ends when the player is within the radius in the horizontal plane and, if a zone is given, in that zone.
- **A wait step** ends when the hour of the game's clock (the object pointed to by 0xBE1EA0, hour at `+0Ch`) equals the wanted hour.
- **Completing** gives the reward and follows `NextYes` or `NextNo`.

Progress is kept in `missions\progress.ini`, never in the game's save. One character stands at a time: the one of the running step. A file of the first editor version (`[Actor]` and `[Talk]` sections) is read as a quest of one talk.

**Code.** `src/modules/missions.cpp` (`MissionLoad`, `Run`, `BeginStep`, `CompleteStep`, `MissionTick`, `MissionRequest`).

**Status.** confirmed in the game by the tester for a quest of one talk started from the first, in-menu editor (banner, character, talk on E, choice). Not confirmed in the game: multi-step quests, reach and wait steps, world changes at a step's start, rewards, branches and saved progress.

---

## 20. The browser editor and its local HTTP API

**Goal.** A comfortable editor beside the game, in the style of a 3D tool (list of steps, a view, properties), rather than more pages in the F10 menu. That was the project owner's choice.

**What the mod does.** The editor is one web page, `UltimateFix\editor\index.html` (HTML, CSS and plain JavaScript in one file, no libraries). "Open the quest editor (browser)" in the F10 menu starts a tiny HTTP server inside the mod and asks the shell to open the page.

**The server.**

- It listens on **127.0.0.1 only**, on the first free port of 47800 to 47809, and only after that menu row was pressed in this run.
- Winsock and the shell library are loaded at that moment, not at start.
- A request that names **another site as its origin is refused**, so a page on the internet cannot drive the game through the player's browser.
- The server thread never calls into the game. It reads a few values from static memory for the state, and leaves requests that the game thread picks up.

**The API.**

| Request | Answer or effect |
|---|---|
| `GET /` | The page |
| `GET /api/state` | JSON: mod version, whether a game world is played, whether it is free play, the player's place and heading (thousandths), zone, hour and minute, the quest slot, whether a quest runs, the step and step count, the menu language, the runner's state text |
| `GET /api/lists` | JSON: the 49 residents by name, the items by name with how many the game lets the player own, the 16 cars of the spawner |
| `GET /api/maptile?n=0..63` | One tile of the game's own map as a DDS file (section 21) |
| `GET /api/mission?slot=N` | The quest file as it is on disk; 404 for an empty slot |
| `POST /api/mission?slot=N` | The file written from the request's body |
| `POST /api/cmd?do=...` | `run`, `restart`, `stop` (with `slot`); `tele` (x, y, z, yaw); `hour`, `weather`, `car`, `item` (with `v` and `n`) |

**The page.** A top bar (quest slot, save, run, run from the first step, stop, export, import, a live "game connected" dot), a left pane with the quest and its steps, a centre with two workspaces, and a right pane with the properties of the selected step.

- *Scene* workspace: a top-view map with the player's arrow live (polled from `/api/state`), a marker for each step's place that can be dragged, and a strip with the quest's flow.
- *Nodes* workspace: the steps as boxes; a link is made by dragging from an answer to another step.
- *Check*: a pass over the quest that reports steps no link leads to, links to missing steps and similar faults.
- Buttons that fill a field from the game: "take the player's place", "go there" (teleport), put a car.
- Three themes (light by default, dark, and one in the game's colours) and the menu's language (Ukrainian or English); settings live in the browser's local storage.

The page parses and writes the same ini format as section 19, so a quest can still be edited in a text editor.

**Code.** `src/modules/editor_server.cpp` (`Handle`, `State`, `Lists`, `Command`, the map tile reader); `editor/index.html`.

**Status.** not confirmed in the game (the browser editor shipped at the owner's request for players to test). What the tester did see in a browser: the page opens, a first-version mission reads as a quest of one step, the player's arrow shows live on the map, and the position on the map is right. Nodes, the check, marker dragging, the car place and the wait while driving are not confirmed in the game.

---

## 21. Map tiles from the game's archives

**Goal.** The editor's map should be the game's own map of the town, not a drawing.

**How the game does it.** The pause map is 64 tiles: resources 937h + n, each an `XPC2` container with one zlib-packed DDS of 1024x1024 in DXT1. Tile n sits at column `n & 7`, row `n >> 3`; one tile covers 10000 world units; z grows down the screen. The files lie in the game's archives `UPDATA\_FLINK\DPSERIAL.00N`. A resource index inside the executable image (20h bytes per record from 0x008D8D78) says where: `+0` the record's place in the archive (the data starts 104h further), `+8` the size, `+0Ch` the archive number.

**What the mod does.** `/api/maptile` looks the resource up in that index, reads the bytes from the archive file **on the server thread with ordinary file calls**, unpacks the zlib stream with the mod's own inflate (`src/inflate.h`) and returns the DDS. Nothing of the running game is touched. The page decodes DXT1 in JavaScript, tints the tiles to the chosen theme, and maps world to map as `px = (x + 40000) / 80000`, `py = (40000 - z) / 80000`.

How it was checked: with a copy of the game's archive and a mock server in a headless browser on the development machine, then by the tester, who confirmed that the player's position on the map is right.

**Code.** The map tile part of `src/modules/editor_server.cpp`; `ddsImage`, `loadTiles`, `drawMap` in `editor/index.html`; `tests/test_inflate.cpp`.

**Status.** confirmed in the game by the tester (the map shows and the player's place on it is right).

---

## 22. Limits and what is missing

**Limits of what exists.**

- At most 16 steps; one character at a time; a text of at most 255 characters per record.
- A step with a character begins only in free play and not while driving.
- The character is a figure: it has no AI, does not walk, and the game finds no ground for it. A character dragged on the map is not snapped to the ground; its height is whatever was taken from the player's place.
- A teleport works inside one zone only.
- The town map is shown even when the quest's steps are indoors.
- The quest's objective is a notice of the mod, not a marker on the game's map or minimap.
- Progress is not in the game's save, so loading an older save does not rewind a quest.
- The character disappears when one of the game's scenes runs and the step starts again afterwards.

**Not built.**

- Enemies in a quest. The native spawn call is known (FUN_004AB200 with a record of kind 3) but was never called by the mod.
- Several characters at once.
- A "bring an item" step.
- A marker on the game's map.
- Cutscenes with sound and camera control, which the project owner asked for; custom sounds and driving the camera from a quest step have not been researched.
- In-game text input for quest texts.

**Unverified.** See the status lines above: most of the multi-step runner and the whole browser workflow have never been reported on from the running game. The same holds for quests from `.dpquest` files and for DPQuest Studio (section 23).

---

## 23. DPQuest Studio and `.dpquest` files (0.8.0)

**Goal.** A quest editor that is a program of its own, with a canvas of blocks, and quests as files that can be shared and shipped inside a mod. The project owner wanted the editor as a program of its own beside the game.

### The program

DPQuest Studio is a separate Windows program written in Rust (`mod/studio/`, the `eframe` / `egui` user interface library; built with `cargo build --release --target x86_64-pc-windows-gnu`), shipped in the release archive as `UltimateFix\studio\DPQuestStudio.exe`. It is not part of the DLL and does not touch the game's memory. It shows a quest as blocks on a canvas with the links between them, the properties of the selected step, and the game's own map of the town.

"Open DPQuest Studio" in the F10 panel (Tools → quest editor) starts the local HTTP interface of section 20 if it is not running, then starts the program with `--port <n>` (and `--en` when the menu is in English). Started by hand, the program looks for the interface on the ports 47800 to 47809 by itself. Everything it does with the game goes through the same API the browser page uses:

| What the Studio does | Request |
|---|---|
| Shows where York stands, the zone, the clock, the runner's state | `GET /api/state`, polled on a worker thread so the window never waits for the game |
| Fills its lists of residents, items and cars | `GET /api/lists` |
| Draws the map | `GET /api/maptile?n=0..63`; each tile is reduced to 256x256 from the DXT1 data |
| "Run in the game" | `POST /api/mission?slot=9` with the quest in the runner's ini form, then `POST /api/cmd?do=restart&slot=9` |
| Stop | `POST /api/cmd?do=stop&slot=9` |

So a quest sent from the Studio lives in **slot 9** of the mod, as `missions\mission9.ini`, and runs like any other. The server reads and writes the slots 1 to 9 only (any other slot number is taken as 1), so a quest file of slot 10 or above cannot be written through the API.

### The `.dpquest` format

A `.dpquest` file is JSON, UTF-8, and **data only: texts and numbers**. There is nothing in it that could be executed, and the mod does nothing with it but copy the values into the runner's structure. The format is defined in `studio/src/model.rs` (what the program writes) and read by `src/dpquest.h` (what the mod reads).

| Key | Meaning |
|---|---|
| `format` | must be the text `dpquest` |
| `version` | must be 1 |
| `name`, `author`, `banner`, `end_text` | the quest's texts |
| `steps` | an array of at most 16 steps; further ones are read and dropped |

A step:

| Key | Meaning |
|---|---|
| `kind` | `talk`, `line`, `reach` or `wait` |
| `title`, `line`, `question`, `yes`, `no`, `after_yes`, `after_no` | the step's texts |
| `resident`, `motion_set`, `motion` | the character of a talk or line and its pose |
| `character_at` | `{x, y, z, yaw}` in world units and radians, or `null` for "in front of York" |
| `target`, `radius`, `zone` | the place of a reach step |
| `hour` | the hour of a wait step |
| `teleport`, `set_hour`, `weather`, `car`, `car_place`, `car_at` | what happens when the step begins |
| `give_item`, `give_count`, `money` | the reward |
| `next_yes`, `next_no` | the step after it |

The reader in `src/dpquest.h` is written for hostile input, since such a file may come from anyone:

- it is a small JSON reader of its own, without Windows headers and without the C library; it takes the keys it knows and skips the others, so a file of a later Studio still loads;
- no length in the file is trusted: every text is cut to the room of its field, a line break or a tab inside a text becomes a space, the nesting depth is limited;
- a file without the right `format` and `version`, or one that is broken, is refused as a whole and the slot is logged as unreadable (`mission: the quest file of slot N could not be read (not a .dpquest of version 1, or broken)`);
- the mod refuses a file of 400 000 bytes or more.

`tests/test_dpquest.cpp` runs the reader on the host with the address and undefined-behaviour sanitisers; `cargo test` in `studio/` checks the program's two file forms.

### Quest files in the game and in mods

`MissionFilesRefresh` collects `*.dpquest` from `UltimateFix\quests\` and from the `quests\` folder of every enabled mod, 32 files at most, in the order they are found. They become the quest **slots 10 and up** of the F10 panel's quest editor. Such a slot can be run and stopped; it cannot be edited in Notepad from the panel and is never written to (a place taken from the game for it holds for the run only): the file belongs to its mod.

For mods, `dpquest` is one of the allowed kinds of file and `quests` one of the known folders of a mod archive, so a quest pack passes the archive check and can be updated from GitHub like any other mod ([04, section 7.5](04-fixes-input-world-gameplay.md#75-what-a-mod-may-hold-and-updates-from-github-080)).

**Code.** `src/dpquest.h` (`Mission`, `MissionStep`, `DpquestParse`); `MissionFilesRefresh`, `LoadQuestFile`, `MissionLoad` in `src/modules/missions.cpp`; `EditorOpenStudio` and the slot limit in `src/modules/editor_server.cpp`; `studio/src/main.rs` (the window), `studio/src/model.rs` (the two file forms), `studio/src/game.rs` (the link to the game).

**Status.** not confirmed in the game. A quest from a `.dpquest` file, a quest pack inside a mod, "Run in the game" from the Studio and the Studio's map have not been reported on, and the program has not been tried on a second machine.

---

## 24. Sources in the code

| File | What it holds |
|---|---|
| `src/modules/net_coop.cpp` | Sessions, the UDP socket, the four datagrams, validation, host and client, discovery, chat transport, the mirror |
| `src/base.h` | `NetPeerState`, `NetServer`, the mode constants |
| `src/modules/combat_strafe.cpp` | The figure (`DollSpawn`, `DollRemove`), `PartnerTick`, `NetPartnerStep`, `NetArmsMine`, `NetArmsShow`, `NetSeat`, the weapon object; the mission lab (`LabRegister`, `LabTick`, `DollTalkTick`, `LabWatchFrame`) |
| `src/modules/cheats.cpp` | `NetCarAt`, `NetCarRelease`, the kinematic boxes; `GiveItemNow`; the car and item spawner the editor's commands use |
| `src/modules/net_chat.cpp` | Chat line and commands, name label, map mark drawing |
| `src/ui/net_page.cpp` | The F10 "Multiplayer" page |
| `src/modules/waypoint.cpp` | Pause-map conversion for the other player's mark |
| `src/lab_dsb.h` | Script 900 as bytes, its event and message ids, relocation offsets |
| `src/modules/text_overlay.cpp`, `src/mes.h` | Extra MES records (`WithLabRecords`, `LabSetText`), the text encoder |
| `src/modules/missions.cpp` | Quest file format and the step runner; quest files of slots 10 and up |
| `src/dpquest.h` | The quest structure and the `.dpquest` reader |
| `studio/` | DPQuest Studio (Rust): `src/main.rs`, `src/model.rs`, `src/game.rs` |
| `src/modules/editor_server.cpp` | The local HTTP server, its API, the map tile reader |
| `src/inflate.h` | zlib unpacking for map tiles |
| `editor/index.html` | The editor page |
| `tests/test_inflate.cpp`, `tests/test_mes.cpp`, `tests/test_dpquest.cpp` | Host tests |

---

## 25. The multiplayer since 0.8.38

**Released in 0.8.38 (2026-12-24, protocol 9), experimental.** Up to 0.8.37 the releases carried the multiplayer that sections 1 to 14 describe (protocol 6); this section is the history of what replaced it, written while it was not released. Since 2026-11-29 the `main` branch carries a reworked one that speaks **protocol 7** (protocol 9 since 2026-12-24, see below) and has not been released: releases 0.8.6 to 0.8.8 were built from the 0.8.5 code with single fixes on top, so that this work does not reach players before it is confirmed. A game on a released version and one built from `main` do not see each other.

**What changed in the code.**

- **A portable protocol core**, `src/netproto.h`: the wire structures, validation of a received state, the conversion to and from the wire form, sequence comparison, a snapshot buffer, a loss meter and the round-trip time. It builds on the development machine too, and `tests/test_netproto.cpp` runs it under sanitizers as part of `make test`.
- **The state datagram** is 184 bytes, sent about 21 times a second: place, heading, zone, motion id with its frame and rate, suit, the car's number, pose, speed, steering and lamp bits, weapon, the upper-body layer, shots, waist turn, name, the sender's clock with an echo (for the ping), the game clock and the weather profile. Flag bits: at the wheel, layer, waist, paused, passenger in the receiver's car.
- **Smooth movement.** The other player is shown 100 ms in the past by the sender's own clock, interpolated between two received states, and carried on for at most 250 ms when states are missing.
- **Sessions.** A goodbye packet (left, or server full), a notice for a version mismatch and for no answer, a keep-alive four times a second from the picture's frame while the game's update stands still, and a first "here I am" state before the first update (a server says nothing until it hears its caller).
- **The world.** `src/modules/net_world.cpp`: the client's clock follows the server's by nudging the game's own time accumulator, never across a day boundary; the weather profile is copied only where the game's own code would allow it.
- **The other car.** Wheels, steering, lamps and the engine sound follow the received speed and steering (`NetCarDrive` in `src/modules/cheats.cpp`).
- **The figure.** Motions are played the way the game plays the player's own (the frame and rate are sent and resynchronised).
- **A passenger seat.** The game has no passenger state for the player. The mod wraps the game's own get-in at both of its entries (the call at `0x453691` and the tail jump at `0x4DE8D9`, which is the path a button press really takes) and its get-out calls (`0x4537A7`, `0x4DECBD`): at the friend's car the driver's seat is never taken and the seat beside the driver is given instead.
- **A stand-in player for tests**, `tools/netbot.cpp` (`make netbot`): the player's own double, a walker on a circle, a car that drives a circle and waits for a walker, or a server with its own clock and weather; with simulated packet loss. The F10 page has buttons that start it.

**What has been seen in the game** (one game and the stand-in player, by the project owner): the stand-in joins, with a ping of 0 to 10 ms and no loss; the figure appears in the right suit; the friend's car is shown and drives with its driver seated; the local player is attached at the seat beside the driver and rides.

**What has not been confirmed or does not work yet:** the figure's walking and running animation, the weapon on the figure, wheels, steering, lamps and engine sound, the clock and weather following, the sitting pose and getting in with the game's own button, the passenger's camera, the driver's instruments showing for the passenger, shots at the friend's car, a mark of the friend on the minimap, and more than two players.

**The project owner's later run (reported 2026-12-21).** He played the last test build and reports that the multiplayer works as a whole but is not finished; no list of the remaining faults and no log came with that, so the items above stay unconfirmed one by one.

**Changes of 2026-12-21** (protocol 7 unchanged; the portable parts are covered by `tests/test_netproto.cpp`, none of it has run in a game yet):

- **A precise clock.** States were stamped and read back with `GetTickCount`, which steps by 15.6 ms: a state read every 16.7 ms carried a stamp up to 15.6 ms off, and the moment the figure is drawn for advanced by 15.6 or 31.2 ms a frame. At a car's speed that is up to about half a metre of shaking. Stamps, arrival times and the ping now use the performance counter (`NetClock`, `net::ClockMs`); timeouts keep the old clock.
- **The cycle of a looping motion.** The figure's frame was compared with the sender's as plain numbers, so at every pass through the start of a cycle (his frame 29, the figure's frame 1) the difference read as large and the figure's cycle was set back. It is compared round the cycle now (`net::FrameAhead`).
- **More values between two states.** The car's speed (wheels, engine sound), its steering angle and the waist's turn were the older state's and changed twenty times a second; they are interpolated like the place.
- **The delay follows the route.** The other player is shown 100 ms in the past on an even route. When states arrive in bursts or some are lost, the delay grows to the longest gap of the last seconds plus 40 ms, at most 300 ms, and shrinks again; it changes by at most 4 ms a state. The log has a line with the ping, the loss and this delay once a minute.
- **A restarted game** is recognised at once (its state numbers begin anew while its computer's clock went on) instead of after five seconds of apparent silence, and a server takes the same computer calling from another port as the same player once the old port has been silent for a second.
- **The keep-alive** no longer depends on the computer's uptime (after about 25 days the first "here I am" state of a game that joined from the menu was never sent).
- **The passenger's gauges.** A car nobody has driven has no tank size and no durability (the game loads them when the player takes the wheel, `FUN_0054E2E0`), and the gauges divide by them (fuel at `0x5F6330`, `0x62E75B`, `0x631AB3`; durability at `0x631ADA`): the passenger saw "-2147483648 %" of fuel. Such a car gets full values when the ride begins; a car that has its own keeps them.
- **The other player on the minimap.** He is one more entry of the game's map point list (id `0xFFFE`, type 10, next to the waypoint's `0xFFFF`; `[Coop] NetMinimap`), so the minimap's arrows point at him and the pause map shows an objective icon where he is. He looks like an objective, not like a player: the game has no map icon for one.
- **The stand-in player** stamps with the same precise clock, and as the player's double it sends where he was exactly 1.5 s earlier, interpolated, instead of his newest state that old with its own stamp (up to 50 ms off, which showed as a shaking double). The one-player mirror does the same.

**Change of 2026-12-22: the passenger's camera** (not run in a game). The game's car camera belongs to the car the player drives, and for a passenger it had to be guessed at (`NetRideCamera` 2 keeps that attempt, 3 the walking camera). The default, `[Coop] NetRideCamera=1`, is now the mod's own view: while the ride lasts `RideCamera` (`src/modules/freecam.cpp`) writes the eye, the target and the up axis of the render camera right before the game builds its matrices, 62 units behind the car and 24 above it, looking 11 units above its middle, and the direction follows the car's heading smoothly (five times the difference per second, so most of a turn is closed in about half a second). The car's place and heading come from `RideCarPose` (`src/modules/combat_strafe.cpp`: car+58h and car+7Ch). It steps aside for the photo mode's camera, a cutscene and the storeroom. Whether the heading's sense puts the view behind the car and not in front of it has to be seen in a game.

**Change of 2026-12-24: more than two players, protocol 8** (not run in a game; the session logic was run on the development machine: the checks of `tests/test_netproto.cpp`, and a stand-in server with three stand-in callers and a fourth that was refused).

- **Numbers.** The server's player is number 0; those who join are 1, 2 and 3 in the order the server took them (`net::kMaxPlayers` = 4). A caller talks to the server only. The state datagram keeps its 184 bytes: four bytes that were spare now say whose state it is (`who`), which number the receiver has (`you`, set by the server), who is in the session (`present`, one bit a player, set by the server) and, for a passenger, whose car the player rides in (`rideWith`). Versions 7 and 8 do not talk to each other, and each says so in a notice.
- **The server passes things on.** Every state a caller sends goes on to the other callers at once with `who` set and without the echo of the clock (that echo answers the server, so a caller measures a ping to the server only). Chat lines are passed on the same way; a line carries its author's name in its text. A caller that the server no longer names in `present` is taken as gone by the others. A fourth caller gets the "server is full" goodbye.
- **One book for a player.** `net::PeerView` holds what a game knows of one other player (the last state, the snapshot buffer, the loss meter, the ping, the name) and `net::Roster` the server's seats by address. `src/modules/net_coop.cpp` and `tools/netbot.cpp` both use them, so the bookkeeping the stand-ins exercise on the development machine is the game's own. The rule that a caller from a known address but a new port is the same player (when the old port has been silent for a second) is per seat now.
- **One figure so far.** The code of the figure, its car, its weapon and the passenger seat (`src/modules/combat_strafe.cpp`, `cheats.cpp`) holds one other player. `net::FigurePlayer` chooses whom it shows: the player it shows already while that player is in the local player's location, otherwise the first one heard who is there. When it turns to another player the figure is hidden for one update, so that the first player's car, weapon and shot count are let go by the existing code. The other players in the same location are drawn as a point with their name where they are (`NetOthers`, drawn by `src/modules/net_chat.cpp`) and as points on the pause map; the minimap's point is the figure's player only. A figure for every player needs the figure's state made per player (one figure object, car, weapon and seat for each), and that needs a game to try it in.
- **The clock and the weather** are followed from the server's state (`NetCoopServer`), whoever the figure shows.
- **The stand-in program**: `netbot --host` is a passing-on server for three callers; `netbot <address> --players N` joins as two or three players from one program (two that follow the player, and a car). The F10 page has a "Two bots" button, shows a server's players as "N of 4" and names every player heard.

**Change of 2026-12-24: a figure for every player** (first run in a game the same day, see the end of this part). Every other player has their own figure, car, weapon, name and passenger seat. The state that belonged to the one figure is one record per figure (`NetFig`, `FigKeep` in `src/modules/combat_strafe.cpp`), exchanged with the working variables round each figure's step, and one car slot per player number (`NetCarSlot` in `cheats.cpp`). A figure keeps its player while that player is heard (`net::FigureSlots`). Two players in the same car model get different cars of the game (`net::CarNumberFor`), and a car has two passenger seats, beside the driver and behind (`net::FreeSeat`; the state says which one was taken). This replaces the "one figure so far" of protocol 8 above.

**Change of 2026-12-24: the guarded connection, protocol 9** (first run in a game the same day; the session logic is tested on the development machine, see the end of this part).

*What the connection carries.* Datagrams of eight fixed sizes (state 192 bytes, chat line 208, list question 96, list answer 92, goodbye 16, key 24, and since the administrators below an act of 20 and the players' list of 36) made of numbers and short texts. There is no message that carries a file, a path, a script or a command in words (an administrator's act is one of twelve fixed numbers; the hits and the races at the end of this section added two datagrams of numbers, 28 and 40 bytes), and nothing received is written to disk (except cleaned names in the log), loaded or run. What is left to guard is what a hostile number, text or flood could make the receiving game do.

- **One session core.** `net::Session` in `src/netproto.h` decides everything about a datagram: whether it is taken, what it changes, what is answered. The game (`net_coop.cpp`) and the stand-in player (`tools/netbot.cpp`) only move bytes between it and their sockets, so the tests exercise the game's own path.
- **Keys.** A server makes a random 128-bit secret for each session. The key of an address is the SipHash-2-4 of that address under the secret, so the server stores nothing for addresses that have not proved they receive there. The first state of a caller comes without a key; the server answers with the key alone and uses nothing of the state. Everything after that must carry it. The other way round the caller picks a key and the server must repeat it. Somebody who knows the addresses but cannot read the traffic can neither speak for a player nor end the session.
- **Numbers.** Every field is checked, and what reaches the game is narrowed to what a player's own game can send. The motion number is the important one: until protocol 8 any number from `0x2400` to `0x2BFF` was accepted, and 45 of those are not motions in the game's resource index (a text file, two textures, eleven screen layouts, 31 folder records). The accepted set is now the exact table of the 2447 character motion files. Of those, the figure plays only the ones made for the player's skeleton: all 323 motions of the player's own folder move 71 bones, while the table also holds motions of dogs (47), things (1 to 13) and large enemies (up to 110). Before, the upper-body layer was played without that check. Weapons must be weapon items, the waist's turn must be a turn.
- **Texts.** Names, chat lines and server names lose control characters, invisible and blank characters, marks that turn the direction of a line, private-use characters and stacks of combining marks (`net::CleanText`). A chat line no longer carries its author's name: the server stamps the author's number and every game puts the name it knows in front; two equal names get their numbers. Names are never used as a format string or a path.
- **Budgets.** States, chat lines, key answers, list answers and "server is full" answers have a budget per source (`net::Meter`); the log and the notices have one as well. Changes that make the receiving game work (another suit, another car, in and out of a car, another place, a jump) are ten at once and one a second after that; a player who goes past it is not shown for 10, 30, then 60 seconds. On top of that a figure changes its suit at most once in 5 seconds, its car once in 2, and shows at most 25 shots a second. A car that jumps loses its collision boxes for a second, so that it cannot throw the local player, and does not take a passenger along.
- **No amplifier.** An answer to an address outside the session is never heavier than what came from there (the list question is padded for this), and there are at most eight list answers a second.

*What is not guarded.* The traffic is not encrypted: whoever can read it (the same open wireless network, the provider) can read the chat, and can take part in the session as if they were a player of it. A server is open to whoever knows its address; there is no password yet. A player in the session can still be a nuisance within the limits above: drive into the local player's car, or, as the server, set the clock and weather that the others follow (`[Coop] NetWorldSync=0` turns that off). Everybody in a session learns the server's address, and the server learns everybody's.

*How it was tested.* `tests/test_netproto.cpp` runs sessions of four over a pretend network and then attacks them: forged states, goodbyes, chat lines and keys in a player's or the server's name, floods, wrong sizes, played-back recordings, and 400,000 bent or random datagrams under the address and undefined-behaviour sanitizers, after which the session has to be whole again. Each of 54 guards was then weakened in a copy to see that a test fails; 53 did, and the last (a key that happens to be zero, once in four billion) cannot be reached by a test. Stand-in players were run over real sockets, one session of three while 42,360 hostile datagrams came in 12 seconds: no state was lost, and half a per cent of the attacker's bytes went back.

**What the physics library says about the other car** (read in the game's code against the method numbering of PhysX 2.8.1, see [09, section 13.11](09-xbox-360-comparison.md)): the boxes of the other player's car are carried by `FUN_007178C0` through the actor's method at `+0x34`, which by that numbering is `moveGlobalPose`, the call meant for bodies moved by hand: the library derives their speed from the movement, so they push the local car and loose objects as a moving body should. A body moved this way cannot be pushed back, which is why on each machine the local car always loses against the image of the other player's car. A hit still reaches the other car's owner, but by another road than one would expect: on the owner's machine the local player's car is in turn an image moved by hand, and it pushes the owner's real car wherever the two overlap there. That push is weak and uneven, because the local car has already been stopped at the owner's image on its own machine, and because each machine shows the other car some 100 to 300 ms in the past, so the two machines do not agree on where the cars touched. (An earlier wording of this paragraph said nothing reaches the owner; that was wrong.)

**Why the other player could seem to push a car** (a deduction from the code, not seen). The figure of the other player has physics bodies tied to its bones (bit 100000h of `+DCh`, built at `+264h`: hair and clothes). They are moved by hand like the car's boxes, so on a driver's own machine the figure of a friend could shove the driver's real car. The mod has a step that puts those bodies away (`NetBodiesAway` in `src/modules/combat_strafe.cpp`).

**How the clock is followed** (`src/modules/net_world.cpp`; the recipe was read in the code first). Nothing writes the hour or the minute. The accumulator of the game's clock gets a push while the game itself would let the clock run, so every minute, hour and day handler fires in order: forwards when this game is behind, and held back, never backwards, when it is ahead. It rests in scenes and while a scripted fast-forward runs. For the weather only the day's profile is copied, and never over weather a script has forced; with the same profile and the same clock both games then come to the same weather by themselves. The fields are in [02, Clock, day and night, weather](02-engine-analysis.md#clock-day-and-night-weather).

**Two facts learnt from logs of those runs.** The game's driving code crashes at `0x558B95` when the local player becomes the driver of the car the mod moves by hand (it reads an engine voice the mod's car does not have), which is why the driver's seat of that car is never given. And a check of the bytes of a game function must not be made on a function the mod itself has hooked: one such check kept the passenger code from running in five test builds.

**The first run of protocol 9 in a game, 2026-12-24** (one player, two stand-in players on the same computer, the open town, under a minute of log and one picture). Both figures appeared at once, each under its own name and in the right suit, and their walking and running played; no line about a foreign skeleton, a muted player or a flood. Weapons, a ride, the chat and other people's computers were not tried. What it showed, and what was changed after it (the changes themselves have not been run in a game):

- **A figure that stood still was put in step again and again**, twelve times in 0.7 s. A motion at rate 1 plays 60 frames a second, twenty states a second are three frames apart, and the frame of the last state was used as it came; seen through the double (two such steps) it was more than the four frames that were allowed. `SnapBuffer::Sample` now carries the frame on by the time since that state, and `net::CycleJump` makes a difference of up to twelve frames good by the pace (a fifth faster or slower at most); only a larger one is jumped over.
- **A figure was made twice**, first in the wrong suit. A game or a stand-in that has no York yet sent zeros for its place, and 0 0 0 is the open town. It now sends `net::kNowhere`, and a figure is made only once its player is in this place.
- **A stand-in walker slid through the player's car in a sitting pose.** It learnt its motions from the player's by his speed alone, so getting into the car became its "standing". It now takes only a motion that goes round (`net::CycleWatch`), and while the player sits in a car it walks a wider circle round the spot he left. It still knows no walls. The mod's own stand-in motions had the same gap for state 38h (getting in), closed too. The cause was read from the code and fits the picture. (Not enough: the next run showed motion 258Bh, a cycle, in the walker again. York sits in it while he is still getting in. On foot the stand-in now takes only the player's own motions, 2413h to 2554h.)
- **The stand-in's ping read 15 ms on the same computer**: a sleep of 5 ms took a whole step of Windows' clock. It now waits on its sockets.

**The second run, the same night** (test23, the same player with two stand-in players, 65 s in the session, 90 frames a second). Seen working in the log: both figures, a chat line, four weapons in the double's hand, a shot, the double's own car with him at the wheel, 0 % of states lost. Found in it, and changed after it (these changes have not been run in a game):

- **The clock of the multiplayer moved in steps of 128 ms.** The game sent 7 to 8 states a second instead of 20, the figures' motions changed every 128 ms, and they were shown 168 ms in the past. `ClockMs` worked with `double`, but Direct3D 9 sets the x87 unit to 24 bits when it creates its device (the reason for the mod's own `qpc` fix, section 1 of [03](03-fixes-stability-timing-saves.md)), and the performance counter runs since the computer was switched on: 24 bits hold milliseconds in steps of 64 after six to twelve days and of 128 after twelve to twenty-five, which is 7.8 states a second. The stand-in program is a process without Direct3D and was not affected. The clock uses whole numbers now. Only the unreleased multiplayer had this clock.
- **Standing, walking and running changed places several times a second.** They were told from the speed between two frames. Above 60 frames a second the game moves York in whole steps of 1/60 s, so that speed is nothing in one frame and too high in the next. `net::PaceWatch` measures over a tenth of a second.
- **The figure was set back by 20 frames each time York stopped.** The game starts some motions in play mode 0: the animator (`obj+178h`, step at `006B8080`) then stays in state 1 (`+30h`), holds the motion at its start frame (`+24h`) and counts the fade in the field of the frame (`+1Ch`, up to `+2Ch`); mode 800h goes to state 2, where the motion runs during the fade. The state now carries the start frame and, as a rate below zero, the frames of the fade that are left; the figure plays the motion the same way.
- **A friend's car went out of sight for as long as he and York were on two sides of a border in the open town.** All three numbers of the place were compared. In area 0 only the first one is compared now (`net::SamePlace`): the town has one set of coordinates. That the other two change while driving is inferred from this log; the mod now writes York's place to the log when it changes.

**The first runs of 0.8.38 itself, 2026-12-24** (one player, one or two stand-in players on the same computer). Confirmed by the log: 19 to 21 states a second (it was 7 to 8), 0 % lost, a ping of 1 to 4 ms, the stand-ins' motions on foot are walking and running, and a ride in the stand-in's car works by G and by the game's own button. Three faults of the ride were seen. They are fixed in the code, and **the fixes have not been run in a game**:

- **The car went see-through around its passenger.** The game takes from a car's opacity (`car+1344h`, 0 to 1; `005468A2..00546A40`) while the car's middle is nearer to the camera than York plus one unit. A passenger sits farther from the camera behind the car than its middle, so his own car faded. The ride now writes 2 there in every update, and the game's own limit makes it 1.
- **With the game's button York was seen taking the wheel and then sat beside it.** State `38h` plays getting in through the driver's door, and only its end asked for the seat. The game has no motion for the other door. The seat is now taken as soon as that state begins at the friend's car (the car of the state is `CGame+8C57Ch`), without a motion; the same state after `87h` or `88h` is getting out of his own car and is left alone.
- **The pause during a ride showed the wrong room and ended the ride.** The pause draws a room of its own through the same render camera, and the mod's view from behind the car stood in its way. The ride's camera now rests while York's own update stands still (60 ms), and the camera as the game had written it is put back. York's update standing still for more than half a second was also taken for the end of the ride; the time of the pause no longer counts.

**Administrators, chat commands and the list of players** (after 0.8.38, not run in a game yet). The protocol number stays 9: a game of 0.8.38 ignores the two new datagrams and leaves on a goodbye whatever its reason.

| Who | Commands |
| --- | --- |
| everybody | `/nick name`, `/skin 1..20`, `/switch`, `/players`, `/tp player`, `/go place`, `/heal`, `/clear`, `/help` |
| administrators and the server's player | `/kick`, `/ban`, `/mute`, `/unmute` and a player; `/lock`, `/unlock`; `/ff`, `/time`, `/weather`, `/race` (see the end) |
| the server's player alone | `/admin player` (a second time takes the right back), `/bans`, `/unban number` |

`/switch` uses the game's own change of the playable character (`FUN_0044F360`, the "Play as" row of the Cheats page) between York and the last kind of that row. The other games see it, because the suit row they receive already carries the kind (`+10`). The game writes the kind into the save, and the chat says so.

A player is named by the number in the list or by the beginning of the name. While **Tab** is held the list is on the screen: number, name, role, what the player does, ping, losses, time in the session.

- **Who decides.** Only the server. An administrator's game sends the number of an act and of a player (`net::WireAdmin`, sent four times within half a second, with an id that makes it count once); the server looks up the right by the key and address of the sender, so a caller cannot claim it. The right belongs to the seat: it ends when the player leaves or returns from another port, and is never stored. Nobody can act on themselves, the server's player or another administrator.
- **Kick** keeps the address out for 30 seconds. **Ban** goes by the IP address, up to 32, kept in the server's `UltimateFix.ini` (`[Coop] Ban1..32`). Everybody behind the same address is banned with that player, and a player whose provider gives a new address can come back. It is a tool against a nuisance, not a proof of who somebody is.
- **Mute** is done by the server: it does not pass the lines on. **Lock** refuses new players; those inside stay.
- **The list** (`net::WireList`) goes from the server to every caller once a second with each player's ping, losses, minutes, rights and the lock. A caller takes it only from the server's address with the caller's key, and numbers outside their range are refused.

**Seen working in a game** (test25, 2026-12-24, one player with stand-in players): the list on Tab and `/kick`. The stand-in players wore the player's own suit until then; each has one of its own now.

*How it was tested.* The new rules have tests of their own, with forged and played-back datagrams, under the sanitizers. Each rule was weakened in a copy to see a test fail. Three did not fail by themselves, because a second check stands behind each of them: the right is looked up twice, the server's player is also protected by having no seat, and the right is also cleared when a seat is given out.

**Friendly fire, the time, the weather and races** (after 0.8.38; friendly fire both ways, the call of a race, the grid and the start were seen in a game with stand-in players on 2026-12-24, the rest was not). The protocol number stays 9; a game of 0.8.38 ignores the new datagrams. All of these are for the server's player and administrators, and the act that travels is one of twelve fixed numbers with one small value.

- **`/ff`** (`src/modules/net_fight.cpp`). A shot or a blow that lands on another player's figure goes to the server as numbers: who, the weapon, how many rays. The server checks the distance, the place, the pace of the hits and whether friendly fire is on, and passes it to the one who was hit; that player's own game works out the damage. Being beaten is never a Game Over.
- **`/time 18:30`, `/time stop`, `/time go`, `/weather clear|cloudy|rain|game`** (`src/modules/net_world.cpp`). The server's own game changes, and the others follow it as before (`[Coop] NetWorldSync`).
- **`/race 1|2|3`, `/race stop`**, and buttons on the page. The three circuits are the game's own, with its own start places and its 14 markers and finish. In straight lines from marker to marker they are about 1.4, 1.8 and 2.6 km; the roads are longer.

*How a race runs* (`src/netrace.h`, the same code in the game, the stand-in player and the tests). It is called, and 20 seconds are given to sit down at the wheel in the town. Whoever sits there then takes part: the cars go to a grid of two by two and are held for 8 seconds. After the start only the server judges. It takes the car places out of the players' ordinary states and counts a marker when the way driven between two states comes within 150 units (about 15 m) of it. A leap of 600 units or more is no driving, and on foot nothing counts. The player's ping is taken off the finishing time. The race ends when everybody is there or gone, 90 seconds after the first at the finish, or after 10 minutes. The server sends where the race stands four times a second (`net::WireRace`, 40 bytes, numbers only). A caller drops a race the server has not mentioned for 4 seconds.

*What the game does not do.* Its race scripts are never started, so no flag, reward or time of a race gets into the save. The mod's own time limits are used, because those of the scripts were not decoded.

*Holding a car on the grid* (`src/modules/net_race.cpp`), read in the code and not tried: `FUN_00541760` writes the place and angles; bits `20000400h` of `car+434h` make the car's update `FUN_005502C0` free its physics and lay it on the ground, and with the byte `car+12F0h` at 0 it stands idle. Bit `8000000h`, which York raises when he takes the wheel (`FUN_004DCED0`), builds the physics again. The same step lets the car go when the session ends in the middle of the count.

*Where the circuits come from.* The race scripts name destinations by number. A destination is a record of type `4A7h` in `UPDATA/XOP/00_00.XOP`; its number is the dword at `block 3 + record[+38h] + name length (the byte at +7 there) + 14h` (code at `0x5B1822`). There are 140, all numbers different.

*How it was tested.* The rules have tests under the sanitizers, with forged datagrams and players who leave; 41 rules were weakened one at a time in a copy, and each time a test failed. Three stand-in players raced each circuit over real sockets, one with 10 % of datagrams lost, and all three reported the same order and times. The stand-ins drive in straight lines, through houses.

**Places, health, the big map** (0.8.39; the health bar was seen in the game, going to a building crashed in the test build and works since the fix, with a bot inside).

- **`/go`** lists nineteen buildings (number 5 is closed, because what is there gives the story away; the others keep their numbers), `/go 2` goes inside one, `/go 2 out` to its door. **`/all 2`** is an administrator's and takes everybody. The page has the same as buttons. What travels is the number of a place in `src/netplace.h`, nothing else; a number outside the table is refused by the server and by the callers. Who joins later is not moved.
- **How York gets there** (`src/modules/net_place.cpp`). The mod makes the call a door makes: `FUN_005DF190` on the level task `0x13936F0` with area, variant, entry, mode and force ([02, Zones and level changes](02-engine-analysis.md)). It waits up to half a minute until the player's update runs in free play with York on foot and no other level change under way. A building's story events can begin there exactly as they would behind its door. From areas outside the table and from a building's story variant nobody is taken.
- **Fights indoors.** Nothing was found that forbids weapons in the ordinary buildings: the refusal comes from bits of three action masks (`CGame+8C5D0h`, `+8C5D4h`, `+8C5D8h`) that only scripts set (opcode `0ADh`, 162 uses), and only about eleven of those uses set the weapons' bits. Two seconds after York comes to another place the log says what the masks are. One fault of the mod did stand in the way: two players counted as being in one place only when the third zone number agreed as well, which is merely the room or the door one came by. Only area and variant are compared now.
- **Health** goes with every state (bits 8 to 15 of its flags, whole percent, 0 = not told) and is drawn as a bar under the name and in the list on Tab. It is only shown: the damage is still worked out by the game of the one who is hit. A game of 0.8.38 sends 0, and no bar is drawn.
- **The big map** shows every player heard, with the number of the Tab list and the name; one who is indoors stands at the building's door, one beyond the frame on its edge. The number is also printed in the game's own font, by the same way as the waypoint's X. Each time the map opens the log says who was drawn and where.
- **`/heal`** makes York's health full (`CGame+CEB88h + kind * 4`, the full value at `+CEB74h`). It is refused for ten seconds after another player's hit while friendly fire is on. Nothing travels for it: the new health goes out with the next state.
- **No saving in a session** (0.8.40, `src/modules/net_save.cpp`). The save screen is opened by the script command `0C2h` (`FUN_00439160`, called at `00447F39` and `004482AC`). The game passes that command over in a chapter's replay, when bit 8 of the word at `CGame+83500Ch` is set; the mod sets the bit for the length of the call while a session runs. Any other write of `dp.sav` gets a handle to `NUL`, so the file stays as it was. When the session moved York (a place, the time, the grid of a race, the other hero), saving stays off after it until a save is loaded from the title (the byte `0xBE5AD0` is the state of the save screen).
- **The co-op story** (0.8.41, a test, `[Coop] CoopStory=0` by default) has a page of its own: [11](11-co-op-story.md).
- **The stand-in walks where the player has walked** (0.8.40, `tools/nettrail.h`; run with stand-ins only, not in a game). It has no access to the game's geometry, so 30 units to the player's side it went through walls and furniture. It now keeps the player's places a unit apart and walks along them, 9 units behind; a second one is 17 behind. After a jump of more than 40 units or a change of place it starts 5 units to his side, the only place he has not been at. `--circle` keeps the old round. A real player's figure never needed this: his own game stops him.
