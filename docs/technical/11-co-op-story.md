# 11. The co-op story: how the game keeps its story, and how the mod shares it

**State: an experiment, off by default; a test in the pre-release 0.8.41, in the ordinary releases since 0.8.42; this text describes 1.0.0 and what was added after it (channel 7: the first boss, the residents, fishing, darts and shops; then the catch, the line and the darts in the board; none of it seen in the game yet).** Seen in the running game so far, by one person with stand-in players and with two game windows on one computer: the way into the same new game, the opening, the first forest scenes, talks in step, money and items told, York stopped by another figure, a stand-in's hits on enemies. Not seen: the skip for everybody in its present form, gestures, the torch, the menu mark, common ambushes, one sky, a fence broken by another player, everything after the first chapter's beginning. On 2026-12-26 two players on two computers played it for the first time: joining, the common scenes and the skip by both worked; what they found wrong is dealt with below under "rooms", "barred", "suits" and "turned", and those cures have not been seen in the game yet. The facts about the game are read in the code of `DP.exe` 1.01b; the rules of the mod are tested on the build computer, with stand-in players and lost datagrams. Switches: `[Coop] CoopStory` (0 by default; the whole mode and all of its hooks, needs a restart) and `[Coop] CoopFoes` (common enemies). Outside a co-op session the hooks hand every call on unchanged.

The multiplayer under it (the connection, the figures, the ride in one car, the chat) is described in [06](06-multiplayer-and-quest-editor.md).

Contents: [1. The idea](#1-the-idea) · [2. Into the same game](#2-into-the-same-game) · [3. The shared state](#3-the-shared-state) · [4. Scenes and scripts](#4-scenes-and-scripts) · [5. Places and their things](#5-places-and-their-things) · [6. Enemies](#6-enemies) · [7. Rules of the mode](#7-rules-of-the-mode) · [8. The main menu](#8-the-main-menu) · [9. What goes over the wire](#9-what-goes-over-the-wire) · [10. What is not shared](#10-what-is-not-shared) · [11. How it was tested](#11-how-it-was-tested)

## 1. The idea

The engine knows one player: his object is looked up by one handle (`008A9BA4h`) in hundreds of places. Two players inside one running copy would mean rewriting all of them. So every player's own game runs the whole story, and the mod keeps the copies in step:

- **state** (what the players own and what has happened) is compared ten times a second, and changes are told;
- **scenes** start in every game together, and what one player or the dice decide is told to the others;
- **enemies** are each run by one game and shown by the rest.

The server's player is the one whose save it is. Guests never write a save.

**The co-op story has a save file of its own**, `savedata\dp_coop.sav`; `dp.sav` is never written by a shared game (`src/modules/saves.cpp`).

- The game opens its save in one place for reading and one for writing, both through `CreateFileA`, so the name is changed there. At the main menu the co-op file is used while a story server is up; in play it is used as long as the game in play came from a shared one, also after the session ended.
- The game reads the file before its main menu and keeps all of it at `BE5EF0h` (0x7A2620 bytes); the load screen and `FUN_00465170` take it from there. A server is put up after that. So when the choice changes while the menu is open, the mod reads the other file into the same place and does what `FUN_00464590` does after the game's own reading: the header's copy at `1388510h`, the statistics, the cards, "there is a save" (`BE5BDEh`, `147372Ch`). The settings in the header (13 words at +40h) are left as the player has them.
- When there is no co-op save yet, the page offers to copy the player's own one. An existing file is never overwritten by that.
- Backups are `coop_*.sav` in `UltimateFix\savebackups`, counted apart from `dp_*.sav`.

## 2. Into the same game

The server has a **run** number. It goes up when its player starts a new game, loads a save, replays a chapter or tries again after a Game Over. A guest whose run differs goes over:

1. The server waits for a calm moment (no scene, no script in control) and tells the beginning: the place, the chapter, the clock, then the whole shared state.
2. The guest's game leaves what it was doing through the game's own soft restart (`00502FC4..0050309A`), without its saving.
3. The title launches the game as if a save were loaded. In place of the save the mod runs the reset of a new game (`FUN_00452BC0`) and writes the told state over it. The game does the rest.

A new game on the server is a new game for the guests as well. Until a guest's game is in the same run, its state goes into a separate block of memory, so nothing half-told reaches a running game. The other way round the server takes nothing from a guest who is still in the run before: a load would otherwise fill up with what the abandoned game did. The enemies' records carry the run as well.

A guest whose connection broke says his run again when the server is back, and is told the whole state.

## 3. The shared state

Everything the game saves lies in one object, `CGame` (`FUN_0040A320`); its map is in [10](10-save-format.md). The mod shares a fixed list of fields of it, each with bounds, and nothing outside that list can be written from the network.

| What | How changes travel |
| --- | --- |
| money, items carried, in the box and waiting for it | as differences, so two players can earn or spend at once |
| the scripts' flags, items ever had, messages read, cards, goods seen | bits that are set or cleared |
| the scripts' variables, side stories, times of the destinations, wear of the weapons | the new value |
| what was taken, doors, locks, lamps, events that have been | entries of the game's own tables, by their key and not by their row |
| the list of the best at darts (that its rules have been told: a bit), the chapter in which the goods sold once a chapter were bought last | the new value |
| the chapter and its part | through the game's own function (`004526D0`), which also refreshes the timetable |

A sum over the state is compared every five seconds; where it differs, the server tells its state again. Not shared on purpose: health, hunger, sleepiness, the weapon in the hand, the suit, the beard, the statistics.

While a mirrored scene runs (section 4), what it changes is held back until it ends, because the same scene changes the same things in every game.

## 4. Scenes and scripts

Every event of the story is a DSB script started by one function, `FUN_0070E300` (95 callers). The mod asks the script itself what it is: whether it takes the controls away, shows a scene or a film, changes the place or the chapter. Those are shared; pedestrians' routines and clock scripts stay each game's own.

- Whoever's game starts such an event **leads** it. The others start the same event of their own copy: a **mirror**.
- The start waits up to 2.5 seconds for players nearby and up to 25 seconds for one who is on the way from another place, or whose game is still loading.
- A place's own script (event 30001, started by `FUN_00446AF0` at every arrival) begins its scenes with the command `0Bh`, which runs another script inside the same process, so `FUN_0070E300` never hears of them. The opening scene of a new game is one of these. The mod looks at that command in such scripts (and at its condition, `FUN_007239A0`) and shares the scene by itself; the rest of the place's script stays each game's own. The event a save or a retry goes on with (`00446F12`, `00447012`) is shared too: the server holds it for up to nine seconds, until the others are told the beginning.
- A game that comes into the story while a scene runs is told the start, what was decided so far and whether the scene was skipped. The same telling repairs a link that broke. A start that is known already is not begun twice.
- Answers, timed buttons and random numbers are the leader's. `FUN_00447B50` runs every command of a script; when a mirror comes to a command whose result the leader decided, it waits for that value and takes it. A command is known by its place in the script: the interpreter (`FUN_00722B70`) copies each header to the same spot on the stack (`FUN_00448C20`), so the pointer a command gets says nothing.
- Pages of a talk turn when the leader turns them; a player whose leader is at another page already, or who has waited eight seconds, turns his own. A scene or a film is skipped only when **everybody who sees it** wants that (`net::SkipVote`): a press is a wish that counts for ten seconds and is told with the number of the scene and its part, a line at the top, in the game's own letters, says who is waited for (the overlay's letters only where the game draws no 2D of its own, as under a film), and players elsewhere are not asked. The word of a skip counts after the word of the end too: a short script ends in the same update it is skipped in, and both arrive together.
- A command that waits for one button ("start profiling", command `10h` with its time without end) is answered by whoever presses first, for all.
- York is put where the scene begins **before** its script starts, with the camera, and the script waits 0.4 s: a script that sets no camera of its own keeps the one it began with (`FUN_00537270`). If there is no ground under him in this game he is held there for six seconds and then goes back; the scene then only gives its state. A York who falls through the ground at any time in the story (more than five metres, faster than 45 units a second: `net::FallWatch`) is put beside another player or where he last stood.
- An event whose script begins with "only once" (command `05h`) and that has been on this screen does not begin again for five minutes, whoever starts it (`net::OnceBook`).
- What one player reads by himself (a look at a thing, a word in passing) is shown to the others near him as text; an item one player got is shown to all by the game's own card or line.
- If the leader leaves or says nothing for long, the mirror decides for itself. Nothing waits for ever.
- The same event begun in two games at once is led by the lower number.
- Scripts the game asks for only once, such as what follows an enemy's death (`0049973B`), are begun after another player's scene instead of being refused.

### An event waits for everybody

Nobody is carried to an event of the story any more: it waits until all have come (`WaitBook` in `src/netplay.h`, `WaitsForAll` in `net_story.cpp`).

- The flags of a start tell who asks for it: `2000h` a zone (`FUN_00433550`), `1000h` a press at a thing or a person (`FUN_004471A0`), `10000000h` a talk (`FUN_00440140`), `200000h` the partner's (`FUN_0043C7E0`). Those wait when the script belongs to the story, and inside a building of the story also when a zone begins any scene. A death (`4000h`), an hour of the day (`8000h`), the end of an enemy (`10000h`) or a boss (`20000h`) and what the game's own code begins (0) do not wait.
- While it waits the start is answered with -1, as the game does when an event may not begin. A zone asks again in every update and begins by itself when all are near. A press, or a zone that looks only at the step into it, asks once; it is begun by the mod when the others are there and York still stands within 4 m.
- Near = the same place, within 9 m in the open and 6 m inside, 3 m up or down. Who is not heard for 20 s is not waited for.
- `/start` begins it at once and brings the others, as before; `/come` takes the one who is waited for there. He sees who waits and how far, and in the open country the waypoint shows where.
- Still brought to a scene: when a place's own script begins it on arrival, when the clock does, and after a boss. Whoever stays outside a building of the story is brought in after 20 s (it was 3 s).
- What one player looks at inside a building still runs for all, but moves nobody who is further than 8 m away.

## 5. Places and their things

When the story changes the place, everybody goes. The game goes there by its own return after a Game Over (`0061B51F`: `CEvent+29h` lets the place's own script run). An event the game keeps for its next start (`CGame+8C5ECh`, bit `1000000h`) is put aside on the way, or it would run in the wrong place. Into the story's buildings the others follow by themselves; elsewhere players may be apart. `/come` takes York to another player.

The game's tables of a place are read when a thing is **made**, so a changed table alone would show only after leaving and coming back. For the place York stands in the mod does this at once:

| Table in `CGame` | What | At once |
| --- | --- | --- |
| `CB468h`, `CBC68h` | taken items (for a visit, for good) | the item that lies here is removed (`FUN_006C5DA0`) |
| `CBD68h` | locks | `FUN_00454110` writes them into the place's nodes, as at its beginning |
| `CCD68h` | lamps | the lamp gets the message the place itself sends when it is made (`6Ah` on, `6Bh` off) |
| `CAC68h` | doors: how far a swing door stands open (`+4`), flags (`+6`, bit 0 = locked) | a door gets its own message, `68h` locked or `69h` unlocked (`FUN_005711C0`; scripts send the same ones through `FUN_005EA350`); the open leaf and the other marks get theirs, see below |
| `9DC68h` | crates, cupboards, windows: 4608 records of 40 bytes: area, variant, number, flags (`+4`), then what the kind needs, mostly place and turn; flag 2 = opened or broken | a thing that breaks (eight classes, tables `77C564`, `77C614`, `77C824`, `77C404`, `77F1EC`, `77C1F4`, `77C144`, `77F3A4`) gets its own message `7Bh`, "break at once", through its function table (`+A4h`); class `77B9B4` (`FUN_005A2BB0`, three models that are swapped for broken ones) has none and is given an ordinary hit; the other kinds are listed under "What each kind keeps"; a new place and the common marks are described below |

**What a door understands** (message kind `19h`, handled in `FUN_005711C0`; the number is the low half of the second word). Its flags are at `+434h`, its record in the table above:

| Message | What it does | Flag at `+434h` | Bit of the record's `+6` |
| --- | --- | --- | --- |
| `64h` / `65h` | stands open / closes. Side, leaf (0, 1, 2 = both) and degrees follow the number; the first word is the time, 0 = at once. The record keeps `side << 12, leaf << 8, degrees` | `10h`, `80h` / `20h` | 2 |
| `68h` / `69h` | locked / unlocked | 1 | 1 |
| `12Fh` | plays motion `2C7Bh` and stays so | `1000h` | 4 |
| `C9h` | a mark, not understood | `40h` | 8 |
| `C8h` | takes the two before away | | |
| `12Eh` / `12Dh` | a mark set / taken away, not understood | `400h` | `10h` |

A door York walks through is another matter. In its own update the door offers itself to him (`FUN_005C6E00`, kinds `45h` to `4Ch`); when he takes the handle, `FUN_005716E0` calls `FUN_0056E6E0` with the side he comes from (0 to 3, 8; 4 and 5 are a locked one being tried) and whether he pushes, and sets bit 4 of `+434h`. When the motion is over the door shuts by itself (`FUN_00570FC0`). The mod tells that one call (kind 55) and makes it in the other games, so the door opens there as well. (By reading, not seen in the game yet. Two classes go another way:

- The heavy door `77AC64h` is pushed along by the player and falls shut (`FUN_005722D0`, `FUN_00572040`). While it moves the game writes its angle in degrees into the word of its record, and reads it when the door is made (`FUN_00571EA0`). The other games turn the leaf (node `N_SDOOR`, quaternion about the upright) to the same angle.
- The door of a lift, `77AB9Ch`, answers message `46h` with its word `3Ch` = 0 (`FUN_005747C0`): up, a wait, down, by itself. Its state is `+4A8h`: -1 at rest, 0 up, 1 waits, 2 down (`FUN_0056EC60`). A door that leaves rest is told as kind 55 with side 9.)

**A thing's new place.** Flag `4000000h` of the record says that the eight words after the flags are its place (`+58h` of the object) and turn (`+78h`). Two sorts write it:

- The crates York pushes (tables `77C4B4h`, `77C6C4h`, `77C354h`; `FUN_0053D960`, `FUN_0055FE10`, `FUN_005A48F0`) are moved by the game's own code. Their state is the low bits of `+434h`: 1 at rest, 2 pushed. In the other games they glide after the record while they are at rest there.
- Things with a free body (`77C144h`, `77C404h`; `FUN_0059E380`, `FUN_005C59E0`) read their place from the body at every update. The game frees that body when York is far and builds it anew where the thing stands. The mod uses just that: once the thing lies still for the others it is put there and its body is freed (`FUN_00718F00`).

A moving thing is told four times a second and once more, exactly, when it has rested for 0.4 s. A thing with a body would answer every such word with its own old place; that one answer is recognised and not told, or two games would contradict each other for ever. A crate waits while a York stands where it should go.

**Marks every thing has** (`FUN_005C8C40` reads them when a thing is made; the mod calls it when another player's game has set one): `100000h` gone, `200000h` hidden and let through, `400000h` without its body, `10000000h`, `20000000h`, `40000000h` a lamp green, red, dark, `8000000h` stopped, and three bits for its `+1Ch`. (All of this by reading, not seen in the game yet.)

**What each kind keeps.** `FUN_005E7620` makes a thing by its sort (`+30h`), the constructors set the function table, `FUN_005C92C0` hands every message on (table `+84h` when it is made, `+A4h` for a message, a function of the sort for each update). These are all the sorts that use the record at all; "made" is what the game does when the thing is made, "told" is what the mod does when the record changes in another player's game.

| Sort | Table | Record (flags `+4`, words from `+8`) | At once in the other games |
| --- | --- | --- | --- |
| 48h | `77B4E4` | a window: 1 cracked, 2 broken; `4000000h` place | cracked: its strength (`+4FAh`) is set to the first bound (`+4FEh`) and it gets a blow of no weight; broken: message `7Bh` |
| 49h, 74h, 83h, 88h, 94h, 96h | `77F3A4`, `77C1F4`, `77C564`, `77C614`, `77F1EC`, `77C824` | 1 damaged, 2 broken | broken: message `7Bh`; damaged: see below |
| 73h, 7Fh | `77C144`, `77C404` | the same, and `4000000h` place and turn | the same; the place by its body, see above |
| 4Ah | `77B7A4` | `4000000h`: tilted for good, `+78h` = 45 degrees | `+78h` set |
| 4Ch | `77B854` | `4000000h`: has gone down | `+434h` = 2, as its message `6Ch` does (`FUN_005BF1D0`) |
| 4Dh, 4Eh | `77F454`, `77F504` | `4000000h`: its five parts are done | next visit |
| 50h | `77B9B4` | 2 broken | an ordinary hit |
| 5Bh | `77BB14` | `4000000h`: has appeared (fades in, `+458h` to 1) | message `64h` |
| 60h | `77D7A4` | 1 runs | `6Ah` / `6Bh` |
| 68h | `77ADDC` | 1 open, the word: degrees (0 = 90) | `64h` with the degrees / `65h`; both wings swing by themselves (`FUN_0056F840`) |
| 69h | `77DA64` | the word: turn `+80h` | set |
| 6Dh | `77DE84` | 1 raised by twice its own height | `64h` / `65h`, 60 ticks |
| 70h | `77BD24` | 2 gone | taken out |
| 79h, AAh | `77CC44` | `4000000h` place only, written when it is put down (`1Bh`) | placed, body freed |
| 7Ah | `77AE8C` | 1: the way is barred (8 or 16 parts, the door locked with it) | `6Ah` / `6Bh` |
| ACh | `77AF3C` | 1: the same over one door | `6Ah` / `6Bh` |
| 7Eh, 82h, 89h | `77C354`, `77C4B4`, `77C6C4` | crates York pushes | glide, see above |
| 80h, 81h | `77DFE4`, `77E094` | `4000000h`: what hung there was shot down (the pair is marked together) | the hit itself, sent to 81h |
| 86h | `77D644` | three words: place, follows another thing | set |
| 8Fh | `77DB14` | `10h` a set that is on; 1, 2, 4, 8: the picture shown | `6Ah` / `6Bh`, `6Fh` with the picture |
| 90h | `77C774` | only cleared | |
| 98h | `7787FC` | 1 turned, the word: by how much (radians) | `6Ah` with the degrees, 30 ticks |
| A8h, A9h, ABh, B4h | `77CAE4`, `77CB94`, `77CDA4`, `77CCF4` | 2 gone (it fades out some time after it was knocked away) | taken out of the world as by itself |
| B3h | `77CE54` | `4000000h` place and turn | placed, body freed |
| 84h | `778B9C` | 2 gone, `4000000h` place and turn | both of the above |
| BCh | `77D6F4` | the word: turn `+7Ch` | set |

A thing is changed only when it is not that way already, so nothing swings or sounds twice. (By reading; not seen in the game yet.)

### What the others see of a player

- **Steps.** The game sounds a step when a foot node (`N_FOOTL2`, `N_FOOTR2`) comes within half a unit of the ground (`FUN_00417020`), with a sound of `50h` + twice the row of the ground (`FUN_004154D0`, `FUN_00469590`, from the mask at `+420h`). The figures' type is left out at `4761B8h`. The row goes with the player's state (bits 20 to 23), the rest is done on the figure.

- **Gestures.** The step this mod works from runs only while the player leads York (`FUN_00503C60`, called at `52F4BB`). While a script holds him (he picks something up, looks at something, talks) it did not run and his figure froze. The step is now run from the game's event update (`5D3E1D`) then. Not in a scene, where the figures are away.
- **In a common scene** the other players' figures are away, also in the scenes that are played in the open world: such a scene moves one York, and both games put theirs on the same spot. When it is over and two stand in one another, the one with the higher number walks out (`net::StepAside`; the walls still decide).
- **Suits.** The wardrobe (`FUN_005FB8C0`) loads the suits of its list as resource group 5Eh and lets the whole group go when York leaves it (`FUN_006B29E0`), whoever else uses one. A figure in such a suit was left without its model, which is the likely cause of a crash two players had. What a figure wears is moved to group 0Ah.
- **Clothes.** Coat, hair and tie are bodies of the physics. When a figure's fly, or a long chain of them stands above the bone it hangs on for 1.5 s while York's own hang, they are made anew.
- **The menu.** The pause menu's own "open" is the byte `1476A1Eh`. A state sent while it is set says so, and a mark stands over the name.
- **The torch.** York's is two light objects (`player+848h`, `+84Ch`), led along the node `PN_LIGHT` by `FUN_004FFF40`. A figure whose player has it on gets a pair with the same numbers. It points where the figure faces; up or down it follows his camera (the upright part of the direction, `+16Ch`, goes with the state as one byte).
- **The sky.** Outside the town the weather is set once, by a script or by the hour, so two games could differ (rain in one window only). The row of the game's table a sky went to (`CWeather+1275h`) goes with the server's state; a game in the same place that differs for four seconds fades to it with `FUN_00471E30`.

**Fishing, darts and shops.** While York fishes the game hides him and moves a copy (`1470684h`). The figure now takes its place, turn, motion and rod from that copy, and the rod bends with the motion. At darts it holds a dart. What a player is busy with goes in four spare bits of his state (`NetPeerState.busy`), and the Tab list says it in words. The motions and models these need may not be in memory in another player's game; they are then read from the game's own files, by numbers from a fixed range, each at most once a minute (`net::Fetches`).

- **The catch.** The free values of the same four bits say what an angler holds up (4..12: the three things from the water, the six fishes; `net::CatchOf`). The figure gets an object of its own in the node `PN_HANDL`, made as `614555h..614A72h` makes it for the angler, without the callback `612BA0h` and without bodies of the physics, so a fish hangs stiff.
- **The line.** 13 = the line is in the water (modes 6, 7 and 10 of the line's object, `angler+83Ch`, `+9CCh`), and the place of the car, which an angler does not have, carries the point where it meets it (`+9E4h`). A thing with the bit `8000h` at `+D8h` is asked in the transparent pass to draw what is its own (message `0Fh`, sent at `6D52F7h`). The figure gets that bit, and the mod answers there with the game's own piece of line, `FUN_006127B0`: from ring to ring along the rod (`PN_STRING1`..`8` or `14`), then to the water. The throw through the air, the float and the rings on the water are not shown.
- **Darts in the board** (`src/modules/net_games.cpp`, `src/netgames.h`, kinds 65 and 66 of the story's channel, so only while a story is shared). A dart is told when it has stuck in the board or a wall, with its place and two angles. The others make one of the game's own (type `A0h`, `FUN_005E7620`, `FUN_006BAB80`) that is stuck already. It hits nothing and goes after seven seconds by the game's own step (`FUN_00569360`). The board's state (`+458h`) and the part that was hit (`+474h`) are told too, so the others see it light up. The game writes to the part's node without asking whether there is one, so only the numbers its own code can give are taken.

(All three by reading, not yet seen in the game.)

**A shop** makes its list when the counter is opened, so a thing there is only one of could be bought twice. Now the purchase asks first (`ShopHook`): what York or his box already has is refused with the game's own "no", and no money is taken. (By reading, not yet seen in the game.)

### Skipping

The other players' figures, their cars and torches go away when a scene of module `8A6074h` begins and come back with free play. This is asked around the event update: York's own update has a branch (`52F11Dh`) that is not run in a scene at all.

A scene may be cut into parts by its script (command `11h`, "wait for the skip"), and each part is skipped by itself. The number of the part goes with a skip, so a skip of the first part does not end the second. Films, the scenes of module `8A6074h` and the profiling (`FUN_00627AB0`, four places that ask for the button) have a number of their own. Any player's button counts: one who does not lead the scene asks the one who does.

### Damage and blasts

Every kind that breaks has a stage (0, 1, 2), a strength and a bound for the first stage, only at different places: `77B4E4` `+500h`, `+4FAh`, `+4FEh`; `77C564` `+458h`, `+45Ch`, `+45Eh`; `77C614` `+458h`, `+45Eh`, `+45Ch`; `77C824` `+6B9h`, `+6BAh`, `+6BEh`; `77C404` `+45Eh`, `+458h`, `+45Ch`; `77F1EC` `+458h`, `+45Ah`, `+45Eh`; `77F3A4` `+6C0h`, `+6BAh`, `+6BEh`; `77C1F4`, `77C144` `+464h`, `+45Eh`, `+462h`. For a thing damaged elsewhere the strength is put to the bound and it gets a blow of no weight: the game then draws the cracks itself.

A barrel of powder is `77CCF4` (sort B4h). Its byte `+51Bh` is the fuse (1 lit, 2 gone off), `+51Ch` the ticks left; `FUN_0057CC90` then hits everything within 50 units with kind `18h`. The lit fuse is told (kind 55, side 10) and lit in the others. Each York is hurt by the blast in his own game. What the blast takes from enemies and what falls out around it is told by the game that lit it, so for 0.7 s it does not count in the others.

### What falls out

Everything that falls out of a thing or an enemy is made by `FUN_00457E70` (the item, where, its turn, flags, two owners) and laid down by `FUN_0058D0E0`. An enemy leaves it the moment he is put into the state of falling (`FUN_004A0740`, `FUN_0049C640`) and his weapon while he falls (`FUN_004A0C10`). A thing broken in one game is broken in all, and each would leave its own; so only the game of the player who did it lets anything fall, and that is told.

What can be picked up again has flag 800h. `FUN_00450C70` gives it a place in a table of the game, `CGame+CC568h`: 128 places of 16 bytes, x, y, z and the item, -1 = free. The index is kept at `+4C0h` of the item, `FUN_00450CE0` frees it when the item leaves the world, and `FUN_005EBEE0` makes the items again from it after a load. The mod watches that table (`net::StoryDrops`). A new entry is told (kind 57) and laid down in the other games. An entry that goes while York is within 60 units was picked up by him: that is told 0.3 s later, and the others lose theirs. An item has no number, so it is known by what it is and where it fell. Who comes to a place where another player has been for a while is told what lies there. Two players who pick the same thing up within one delay of the network both get it.

`FUN_00457E70` must not be made to return nothing to just anybody: `FUN_0047DC70`, `FUN_0047D4C0`, `FUN_005BB1F0`, `FUN_005BB6A0`, `FUN_004C2300` and the script command `FUN_0042FF40` use the result unseen. So only items with flag 800h are held back, and `FUN_0058D0E0` is made to do nothing without an item. (By reading; not seen in the game yet.)

### Two at once

Two players who change one thing within a delay of the network would each end with the other's value. Every word goes by way of the server, so its order decides: when somebody else spoke of the same thing within the last 1.5 s, the server passes a word back to its speaker as well (`net::StoryLastWord`).

A set with four pictures (`77DB14`, the picture at `+45Ch`) and a knob (`7787FC`, bit 0 of `+434h` while it turns, `+458h` how far) can do the same thing twice while their records stay as they are. So the act itself is told: kind 55 with 11 or 12 in its low byte.

### Three traps of the records

- **A thing writes its own place back.** The update of a pushed crate (`FUN_0055FE10`, label `5604AAh`) and of every thing with a body copies where it stands into the record at each step. A place that comes from another game is gone from the record one frame later, so it is kept apart until the thing stands there, and what the thing writes on its way is told to nobody.
- **An empty record can mean something.** A barrier (`77AE8Ch`) that the files switch on counts as free as soon as it has a record without flag 1 (`FUN_005754D0`). Two more kinds (`77AF3Ch`, `77DB14h`) are switched off with nothing left in the flags either. The mod sets a mark of its own there, bit `40000h`, which none of the constants the game passes to its flag functions (`FUN_00455690`, `FUN_004556C0`, `FUN_004556F0`) uses; it is only ever set in a shared story.
- **A heavy door pushed as far as it goes stays open for good** (`+434h` bit `20000000h`, `FUN_005722D0`): nobody can take hold of it again. The mark goes with the angle, or another player's York could let the door fall shut for the one who opened it.

### Rooms

A building is not one piece. Each room has a model and a ground of its own, `UPDATA/BG/<area>/<variant>/<room>/LEVEL<room>.XMD`, loaded as group 18h + room. The third number of a place (`CGame+834FE8h`) is the room York is in. The objects of the loaded rooms are at `1437688h` (64 pointers); the ground is there once `+274h` of the object is set.

- A door loads the room it leads to. Boxes on the floor (`FUN_005026B0`, kind 6) load the next ones with `FUN_005DF5B0(13936F0h, room)` and drop others with `FUN_005DAAE0`.
- A return to the record of the last place (a loaded save, "again" after a Game Over, and the way this mod takes York to the story) loads the rooms of a **mask** in that record, `CGame+99068h`, written by `FUN_00451450` (`FUN_005D2100`, `FUN_005E10A0` read it). The mod wrote the new place into the record and left the old mask, so the room York came into was often not loaded and he fell out of the map. The mask now names the new room.
- York is put somewhere else in the same place (a scene begins there, he fell, a barred way) only when that room's ground has come; if it is not in memory it is asked for the way the boxes do it. A room that has not come after six seconds has no model of its own. The picture is dark meanwhile, with the name of the player he goes to.

### Barred ways

A fight bars the exits (sorts 7Ah and ACh). The bar is common, so a player who came a moment later stood before it and could not get in. A bar that another player's game put up, or that stood there when York came, lets him through: when he has stood within 22 units of it for 1.5 s and another player on foot is behind it, he is put beside that player (`net::BarredWay`). The bar of York's own fight does not.

## 6. Enemies

`src/netfoe.h`, `src/modules/net_foe.cpp`. Each enemy is **led** by one game, which runs him as ever: he sees, chases and grips that game's York. The lead goes to whoever's York is clearly nearer, so an enemy turns on the player beside him. The others call the game's own step for him with the enemy paused, then put him where the leader's stands, in the same motion.

- An enemy in the files of a place has the game's own number for his save record; the same number means the same enemy everywhere.
- The ones the open country makes at night have none. `FUN_004B3570` makes them by chance (kind, weapon). The game that made one gives him a number and tells what he is, and the others make the same one where he stands. He counts towards the game's own limit in every game, so more players do not mean more enemies.
- A hit works at once where it was made; the health it took is taken off everywhere. A death is final everywhere.
- A boss has one health for all. `CGame+CEB20h` holds the boss, `boss+624h` his block (`+2Ch` the whole, `+34h` what is left, `+4` what he heals of himself, `FUN_0069F160`), `CGame+CEB5Ch` which one he is, `CGame+CEB60h` and `+CEB64h` the bar on the screen. The blows are told one by one (kind 50); every two seconds each game says what share is left and how long it has fought (kind 56), and the longest fight is right, so one who joins late does not meet a fresh boss.
- For two of the bosses the stage of the fight is worked out from the share that is left (`FUN_0068D280`, `FUN_006981D0`), and others compare it with fixed bounds, so common health gives a common stage.
- Where a boss stands and what he does is led by one game, chosen like any enemy's leader and told in the same datagram under a key no file uses (`net::BossKey`: his class and the part of the fight). All six classes that are led keep the same fields: place `+58h`, turn `+6Ch` and `+7Ch`, state `+698h`, its step `+6A0h`, the time in it `+6A4h`. The others put him in the leader's place and begin the leader's states with the class's own function (`67B750h`, `681210h`, `687200h`, `68D1B0h`, `6934D0h`, `6980B0h`). His own head is not held still there, because it makes his blows, sparks and sounds; so he may choose something else for a moment and is put right a quarter of a second later (`net::BossFollow`). In a model of two bosses that choose by dice they do the same 87 % of the time and are never apart for more than 0.4 s, 84 % and 0.6 s with 30 % of the datagrams lost.
- A state in which a boss holds a York, falls, or goes over to the next part of the fight is never begun from outside, and while he is in one here, or holds this York, he is left alone. (By reading, not yet seen in the game.)
- The first boss is built in another way: his fight goes from tier to tier (`+98Ch`, `+A4Ch`), and his ways and blows belong to the tier he is on. His leader tells the tier too (`net::BossTier`). On the same tier the others put him where the leader's stands; when the two have been on different tiers for 2.5 s, he is sent to the leader's by the game's own way of moving him (`+9E8h`, `+9ECh`, `+9F4h`). His state 7, the blow that stuns whoever stands near, was left out at first. Its steps wait for this game's York and strike him alone, and the game itself begins it out of state 0 the same way (`6A85E8h`), so it is begun with the leader's now. (By reading, not yet seen in the game.)
- Many enemies are made with the place and lie hidden until a York walks into their zone (message `277Eh`, `FUN_0049F090`). Every game asks only its own York, so one player had an enemy the other did not see. Now whoever's York wakes him first says so (kind 54) and he comes out in every game.

**One who holds a York.** While the game that leads an enemy has him in states `Ch` or `Dh` (the grip), the other games refuse every hit on him: `FUN_0048DCF0`, which the hit handler asks first, answers no. Before that, a shot from the side made him reel or die in one game while he went on gripping in the other. A blow that was already on its way does not count either, unless it was the last one: he then falls when the grip is over.

**The same fall.** A hit is told with the state and the step it began (`net::FoeFall`: reeling, thrown back, knocked down, falling dead) and the way it went (`+744h`), and the others begin the same one. The game throws dice for one of two ways to fall dead (`FUN_00499170`, motions `2800h` and `2801h`); in the story the number of the enemy decides, so the body lies the same way and fades at the same time. (By reading, not yet seen in the game.)

**Turned.** An enemy that goes on walls and ceilings has bit 80h of `+DCh`: he is turned by a quaternion (`+78h`, set by `FUN_00478940`), and `FUN_0047A160` then only notes his yaw. The yaw alone was told, so he stood askew in the other games. The quaternion now goes with his place (four numbers of 16 bits, refused unless its length is one).

**Residents.** Each game walks its residents by its own timetable and the common clock, along the same nodes, so they are nearly in the same places without help. The rest is put right after the resident's own step (`ManStep`, `net::ManFollow`), from the same records as the enemies, under keys of their own (`net::ManKey`):

- on the same leg of the way he is drawn towards the leader's place, at 5 units a second at most;
- on another leg, or far behind, he is put on the leader's leg after 1.5 s, but only when this York is more than 250 units away or the resident has just been met;
- when he stands and does the same thing in the same place (within 6 units), he plays the same motion from the same moment. If the game puts its own motion back twice, it is left alone.

He is not touched while a scene has him, in his car, or farther than 400 units from York. (By reading, not yet seen in the game.)

## 7. Rules of the mode

No damage between players. A blow that would kill knocks York down instead: he gets up with 35 % of his health and is safe for three seconds. Some grips and timed buttons can still end in a Game Over; a guest who tries again comes back beside the server's York, and when the server's player tries again, everybody goes back with him. Races, `/go`, `/all`, `/switch` and friendly fire are off, because they would pull the story apart.

## 8. The main menu

The title is one function (`FUN_00642640`) with a state number. The mod adds the entry in the free place of its second row and a page behind it, drawn with the game's letters and moved through with the game's buttons and sounds. If the code of the title or of the scripts differs from 1.01b, the entry does not appear and nothing is hooked.

The guests see what the server's player does there: his cursor, a new game, the difficulty he looks at, the save he chooses.

## 9. What goes over the wire

Records of four numbers (`net::StoryMsg`, 16 bytes) in order and without loss, and datagrams of enemies ten times a second. A field is named by its row in the mod's own list, a script by its number in the game's own list, a place by its area. There is no text, path, address or code, and a number outside its bounds is refused and counted. The server writes whose record it is, so nobody can speak for another player.

Channel 7 brings no new record, but more shared fields (section 3), which changes the numbers of the rows after them. That is why both sides need the same channel.

Added with channel 6: `64` an event waits for the others: on or off, the place, x and z.

Records added with channel 4: `58` a wish to skip, `59` a text that is read, `60` an item somebody got, `61` what the server's player does in the title, `62` the button a scene waits for, `63` the mark of F7. A text is told as the number of the message and its line, never as letters. Its voice is the file with the same number (`VO_%05d`, `FUN_0046A430`); it is played at the place of the player who reads (`FUN_0046B050`). A mark set on the game's own map goes out from the picture's frame, since nothing of the event module runs while that map is open.

## 10. What is not shared

- Residents in their cars, and the crowd.
- A few kinds of things (the "next visit" rows of the table in section 5) show their change only after a player has left and come back.
- Players stop each other (`src/netbody.h`, `[Coop] NetBodies`): the one who walks is stopped at 7 units, and is let through after pressing on for 1.5 s, so nobody can be locked in a doorway.
- A zone of the forest begins its scene three times in three updates and the script ends the copies. Only the first start is told.
- Fishing, darts and the other small games are played by one player. The others see him do it, with his catch, his line, and the darts in the board, but not the throw of the line, the float, a dart on its way, or the score. The results (items, money, flags, the list of the best at darts) are common.
- Two purchases of the same single thing within about a tenth of a second can both go through.

## 11. How it was tested

`tests/test_netstory.cpp`, `test_netplay.cpp`, `test_netfoe.cpp` and `test_netproto.cpp` drive the same headers the game uses, under the sanitizers, with up to 35 % of datagrams lost. `tools/check_calls.py` compares the arguments of every call into the game, and of every hook set over a call, with what the function takes off the stack. The guards were weakened one at a time in a copy; the two whose loss no test noticed got a test. The stand-in player can take either side: `netbot <address> --story` joins a story, `netbot --host --story` is a server of one. It has no world, so what its blows do is worked out: it takes health from an enemy the server told it of, and says that it struck (kind 52). The server then does what the game does for York's own knife: it casts the game's ray (`FUN_006C86C0`) from the figure's chest and hands the thing it meets the game's own hit.

### How a hit reaches a thing

Every sender in the game does the same: the listener at `148132Ch`, if there is one, then the handler at `+44h` of the thing met, both with `(thing, 1Ch, record)`. The record is 50h bytes: place `+0`, direction `+10h`, the attacker `+20h` and his handle `+2Ch`, angle `+34h`, the part met `+38h`, the weapon `+40h`, damage `+44h`, kind `+46h`. For a blow, damage, kind and the byte after it come from the weapon's row (`CGame+835000h`, DCh bytes each: `+76h`, `+71h`, `+AEh`). Class `77B9B4` (`FUN_005A2780`) asks which way the attacker faces and refuses who stands behind it; anybody but York must also be within ten units of its middle. (By reading; the log names every thing a caller's blow meets.)

### Two windows

F10, Multiplayer, "Second game window" starts `DP.exe` again beside the first (`src/modules/two_windows.cpp`): the first keeps the pad, the second has the keyboard and mouse and joins by itself. Three mutexes of the game have names (`Change[Player]`, `CarPhysics`, `ObjectSignal`) and would be one for both copies, so the second's carry its process number. The second has a copy of the settings, a log of its own (`ufx2.log`) and never writes `dp.sav`.
