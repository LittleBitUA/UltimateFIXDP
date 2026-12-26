# UltimateFIXDP: what was new in earlier versions

The two newest versions are in the [README](README.md). The Releases page keeps only the newest version; the source of every version is under its tag.

## What's new in 0.8.10 to 0.8.42

- 0.8.42: **Co-op: play the whole story together, now in an ordinary release** (_experimental, switched off_). It first came in the test version 0.8.41. The server's player starts a new game or loads a save, and the others go over into the same game: cutscenes, talks, quests, items, money, time, weather and enemies are shared.
- 0.8.42: **How to switch it on**, for every player: **F10 → World → Experimental → "Co-op: play the story together"**, then restart the game. "Online" appears in the main menu. While it is off, this mode's code does not touch the game.
- 0.8.42: **Doors, lifts, heavy doors**: one player opens them, they open for everybody.
- 0.8.42: **Crates, cupboards, gates, barriers** change for everybody at once. In 0.8.41 this showed only on the next visit.
- 0.8.42: **Loot** from enemies and broken things lies in every game; who picks it up first takes it, and it goes to everybody. Before, there could be twice as many items.
- 0.8.42: **Barrels of powder, cracks and broken windows** are the same for everybody. You hear the other players' steps.
- 0.8.42: **Bosses**: who joins the fight late sees the health the boss has left.
- 0.8.42: **Two players changing one thing at the same moment** end with one state, which the server decides.
- 0.8.42: **Not checked in the game**: everything above from the doors on was made from the game's code and tested outside the game. Seen in the game so far: two windows on one computer, the opening and the first forest scenes, talks in step. Nobody has tried a game between two computers yet.
- 0.8.42: **Known gaps**: the town's people make their small movements in each game by themselves; a boss stands in a different place for each player, though his health is common.
- 0.8.42: **Every player needs 0.8.42**: the co-op does not start with an older version. Only the server's player saves. **Copy `savedata\dp.sav` before the first try.**
- 0.8.42: **Please test the co-op**, above all as two players on two computers. Tell us in an [issue](https://github.com/LittleBitUA/UltimateFIXDP/issues) what worked and what did not, with `UltimateFix\ufx.log` from every player (the second window writes `ufx2.log`).
- 0.8.41: **It was a pre-release, only for testing.** Everything new is in the multiplayer; without a session the game works as in 0.8.40.
- 0.8.41: **Co-op: play the whole story together** (_experimental, switched off_). The server's player starts a new game or loads a save, and the others go over into the same game. Switch it on for every player: **F10 → World → Experimental → "Co-op: play the story together"**, then restart the game. While it is off, there is neither the menu entry nor any code hook of it.
- 0.8.41: **"Online" in the game's main menu**: start a server or join one, in the game's own style and with the game's own buttons.
- 0.8.41: **Shared by everybody**: cutscenes, talks, answers, quests, chapters, items, money, time, weather, doors and locks, things picked up or broken, enemies and their health. Suit, health, hunger and the weapon in the hand are each player's own. Players cannot hurt each other.
- 0.8.41: **Skipping**: any player can skip a scene, a film or the profiling, and it ends for everybody, part by part.
- 0.8.41: **Saving**: only the server's player saves, a guest's game never writes `dp.sav`. **Copy `savedata\dp.sav` before the first try.**
- 0.8.41: **You see more of the others**: in any session their torch and a mark over the name of who is in the menu, and players stop each other instead of walking through. In the co-op also how they pick up, look at things and talk; `/come` brings you to another player.
- 0.8.41: **A second game window** for trying it alone (_experimental_): one computer, two games, the pad in the first and the keyboard in the second. **F10 → Multiplayer**, once the co-op is on.
- 0.8.41: **One place is gone from `/go`**, because it gives the story away.
- 0.8.41: **Seen in the game**: two windows on one computer, the opening and the first forest scenes, talks in step, York stopped by another figure, a bot's hits on enemies. **Not yet**: skipping for all, doors that open for everybody, gestures, the torch, the menu mark, common ambushes and weather; the rest of the story; a game between two computers.
- 0.8.41: **Known gaps**: opened cupboards and moved crates show to the others on the next visit; the town's people make their small movements in each game by themselves; a boss stands in a different place for each player, his health is common.
- 0.8.41: **Every player needs the same version.** Please send `UltimateFix\ufx.log` from every player (the second window writes `ufx2.log`).
- 0.8.40: **The game is no longer saved during the multiplayer** (_the multiplayer is still being tested_). A telephone, a bed and the end of a chapter do not open the save screen in a session, and the file `dp.sav` stays as it was. Before, a state the story does not expect could get into your only save.
- 0.8.40: **After the session** you can save again. If the multiplayer took you to another place, changed the time or the hero, or put your car on the grid of a race, load a save from the main menu first.
- 0.8.40: **Save before you start or join a server**: nothing that happens in a session gets into the save.
- 0.8.40: **Checked in the game**: going into buildings, alone or with everybody, no longer crashes the game, and the bot appears inside. That was one computer with a bot; a game between different computers has not been tried.
- 0.8.40: **The bot walks where you have walked**, a few steps behind. Before, it kept to your side and went through walls and furniture, because it does not see the game's geometry. A real player was never affected: his own game stops him. Checked outside the game only.
- 0.8.40: **Every player should have 0.8.40**: it connects to 0.8.38 and 0.8.39, but there the save is not protected during a session.
- 0.8.39: **The multiplayer is still being tested, and we ask you to join in** (_experimental_). Below is everything new in it since 0.8.38.
- 0.8.39: **A crash on changing the location is fixed**: with a session running, going into a building could crash the game, because the other players' figures outlived the old location. The mod now takes them away before the change and puts them back after it. Fixed from two logs and the game's code, not yet run in the game.
- 0.8.39: **Places**: `/go` in the chat or the Multiplayer page takes you to 19 buildings of the town, inside or to the door; `/all` gathers every player there.
- 0.8.39: **Friendly fire** (`/ff`): players can hurt each other. The beaten one gets no Game Over: he falls, his health comes back, and nobody can touch him for five seconds. Everybody has a health bar over the head. `/heal` restores your health, but not within ten seconds of the last hit.
- 0.8.39: **Races** on the town's three circuits for all players: `/race 1`, `2` or `3`.
- 0.8.39: **Time and weather for everybody**: `/time 18:30`, `/weather rain`.
- 0.8.39: **Administrators**: `/kick`, `/ban`, `/mute`, `/lock`; the server's owner gives the rights with `/admin`. Hold **Tab** for the players' list with ping and health; `/help` shows the other commands.
- 0.8.39: **Players on the big map** with a number and a name; `/skin` and `/switch` change the suit and the hero.
- 0.8.39: **Riding in another player's car**: the car should no longer turn see-through, **E** leads straight to the passenger's seat, and Escape shows the usual pause.
- 0.8.39: **Bots** wear suits of their own, aim at the one they shoot at, and no longer repeat your flinch as if they were hurt themselves.
- 0.8.39: **What was checked in the game**: one player with bots on one computer. The players' list, `/kick`, fire both ways, the health bar, the time and the weather worked. Not checked: going into buildings after the fix, fights indoors, `/heal`, a race to its finish, and a game between different computers.
- 0.8.39: **Every player of a session needs 0.8.39**: it connects to 0.8.38, but the new things are missing there. Outside the multiplayer nothing changes.
- 0.8.38: **Multiplayer for up to four players** (_experimental, we ask you to test it_). One player starts a server, up to three join. Every player has a figure of their own, with their name, suit, weapon, shots and car. **F10 → Multiplayer**.
- 0.8.38: **A ride together**: a car takes two passengers, one beside the driver and one behind, with a camera of their own.
- 0.8.38: **Smoother and in step**: the other players' movement, the motions of their bodies, the clock and the weather follow the server; the car has its engine sound; the other players are on the minimap.
- 0.8.38: **A guarded connection**: only numbers and short text go between the games, never a file, a program or a script. Every packet carries a key given to that address, impossible values are refused, and a flood of packets is cut off. It is not encrypted and a server has no password yet, so give your address only to people you know.
- 0.8.38: **Bots to try it alone**: with your own server running, the same page starts a double that repeats you, a walker or a car (the small program `UltimateFix\tools\netbot.exe`).
- 0.8.38: **What is tested**: one player with two bots on one computer, in the open town. In that test the figures, chat, weapons, a shot and the double's car worked; what the test showed to be wrong was fixed afterwards, and those fixes have not been run in the game yet. A game between different computers has not been tried.
- 0.8.38: **Every player needs 0.8.38**: it does not connect to older versions. If you do not use multiplayer, nothing changes for you.
- 0.8.37: **The shadows' spray as on the Xbox 360** ([#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41)): when a shadow is hit, the console shows bright magenta drops and the PC version a dark splash. The cause is found in the game's files: the Director's Cut keeps one and the same effect under the five names of the spray effects, with two darkened pictures, where the console has five different effects and bright pictures. The console's set is still in the game's archives in another colour, and the mod can now rebuild it from there when the game starts; the five rebuilt effect files equal the console's byte for byte. **F10 → Game and world → Experimental → "Shadows' spray as on the Xbox 360"**, then restart the game. Nothing is downloaded and the game's files are not changed. Not checked in the game yet. The dark cloud a shadow dies with on the console is a separate difference, and its cause is not found.
- 0.8.37: **A second way to keep the car on four wheels** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): a new row in the same place, **"Full weight of bodies in the physics"**, switches off the division of weight in the game's physics library that 0.8.36 found, instead of pushing the car down. The springs then carry the car's whole weight, which is what "Car's downforce" at Medium reaches by its push; the difference is that this row acts on every car and every loose body of the game, at any speed. It is there for comparison: drive with the downforce, then with this row instead (while it is on, the downforce row does nothing). Also read from the reporter's trace: the inner front wheel leaves the road first because the front suspension has less room to extend than the rear. Not checked in the game.
- 0.8.36: **The car on two wheels: the cause is found, and the downforce is now strong enough to matter** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): the player who reports on the car's handling sent a full trace of a drive, 20,715 physics steps. It shows that while all four wheels are on the road they carry only a quarter of the car's weight: the game's physics library divides gravity by the number of things the body touches. So the suspension stands almost fully extended, and when the body leans by two degrees in a turn, the inner wheels hang in the air; in half of the cases the first wheel to leave the road is the inner front one. The trace also shows why our earlier rows did not help. The downforce of 0.8.30 added about a tenth to the wheels' load, because a push down is divided the same way and our figure for the car's weight was half the real one. Moving the mass centre makes things worse in both directions. **F10 → Game and world → Experimental → "Car's downforce"** is rebuilt from what was measured: every wheel touching the road carries 1.5, 2 or 3 times what it carries when the car stands, with no push in the air and none at rest, and the mass centre is raised by as much as the push presses the body down, so that it stays level with the road, where the game keeps it. Start with "Medium (x2)". Not checked in the game yet: a drive with "Full car trace to a file" on will show whether the wheels stay down.
- 0.8.35: **"Steady sun shadows" did nothing in 0.8.34; now it can work** ([#39](https://github.com/LittleBitUA/UltimateFIXDP/issues/39)): with the option on, the shadows stayed exactly as they were. The fault was the mod's. The game draws its picture as a mirror of the world (its camera's horizontal scale is negative), the mod's arithmetic took such a camera for "not what it expects" and handed every shadow map back to the game's own fit. We found it by reading how the game builds its camera, after the reporter wrote that nothing had changed. From this version the option does engage. Nobody has seen its picture in the game yet, so please try it again in daylight: **F10 → Game and world → Experimental → "Steady sun shadows"**, and send a screenshot and `UltimateFix\ufx.log`. The log now tells every case apart in lines that begin with `stable shadows:`: whether the game drew sun shadows at all, whether the mod fitted the maps, and if not, why.
- 0.8.34: **Steady sun shadows** ([#39](https://github.com/LittleBitUA/UltimateFIXDP/issues/39)): the edges of shadows crawl and "dance" as the camera moves or turns, in the game without the mod too. The game fits its three shadow maps to the view anew every frame, turned along the camera's direction, so no pixel of a map stays on its spot of the ground. With **F10 → Game and world → Experimental → "Steady sun shadows"** the mod fits them: a map keeps its direction in the world and moves by whole pixels only. It changes at once, so switch it on and off while looking at the same shadow. Nobody has seen this version in the game yet. Possible price: softer nearest shadows (raise "Shadow map size"), thin stripes on lit surfaces, a shadow standing off its object.
- 0.8.34: **Console bloom**: the glow round lamps and bright surfaces is a small picture stretched over the screen: 256x144 on the Xbox 360 at any resolution, but on PC it grows with the 3D resolution, so the higher the resolution, the narrower the glow. **F10 → Game and world → Experimental → "Console bloom"** makes it the console's size. It ran on the author's machine; it has not been compared with the console. Changes nothing at 1280x720 and below.
- 0.8.34: **Frame time breakdown in the log**: if the game is slow for you, switch on **F10 → System → Diagnostics → "Frame time breakdown in the log"**, play a few minutes where it is slow and send `ufx.log`. Every ten seconds it writes what a frame was spent on: the game's world, the physics, the drawing, the mod itself, showing the frame. It changes nothing in the game and tells us what to speed up.
- 0.8.33: **Why the videos were black, found and fixed**: the game places every flat picture (a frame of a video, the interface) by one shader constant, and a pass of the mod that ran before the final picture left that constant changed, so the video was drawn off the screen. Every pass of the mod now writes the shader constants back itself. The mod's author ran it: videos play with "Dark particles as on the console" switched on. That row stays off by default.
- 0.8.33: **A mod's textures switch without a restart**: switching a mod with textures on or off on the Mods page now shows in the running game at once (seen working by the mod's author). On by default; the switch "Textures without a restart" at the top of the Mods page turns it off and is used from the next start. A mod's texts and game files still need a restart.
- 0.8.33: **A replacement texture keeps its own smaller levels**: a DDS replacement that carries its own mip levels is now loaded with them. Before, a texture the game keeps in one level got one level of the replacement too.
- 0.8.33: **A placed dog stood like a person**: the "Character" row of the photo page gave every model the residents' stance, and on a dog that bent the body into a person's pose. A dog now gets the dogs' own stance, and its body-motion row walks the dogs' motions. Not run in the game.
- 0.8.32: **Black videos with "Dark particles as on the console" on**: with this row of the Experimental tab switched on (it is off by default), the game's videos were a black screen, in every version from 0.8.19 to 0.8.31. Found by the mod's author. This version switches the row off once for everyone who had it on, and the option now works only in the game world: not in menus, scenes and videos. How it reaches the video's picture is not found yet, so that second part is not confirmed in the game. **If your videos are black, keep this row off**: F10 → Experimental, or `SceneFloor=0` under `[Experimental]` in `UltimateFix.ini`.
- 0.8.31: **The car's mass centre now goes up, not down** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): the player who reports on the car's handling drove 0.8.30 and sent the log. With the mass centre 10 cm lower all four wheels carried the car in only 49 % of the physics steps, with 30 cm lower in 14 %, against about 70 % at the game's height; the downforce changed nothing. So the row "Car's mass centre" now raises it by 10, 20 or 30 cm instead. A value kept in the ini from 0.8.30 now means the opposite direction. Not run in the game.
- 0.8.31: **Full car trace to a file**, a new row on the Experimental tab, asked for by the same player: while the car moves, every call of its control becomes one line of `UltimateFix\car_trace.csv` with the body's place, tilt, velocity and rotation and, for every wheel, its load, contact, slip, suspension, steering angle and torques, plus what the mod's own rules did. It changes nothing in the game. About 4 MB a minute, 48 MB at most.
- 0.8.31: The log's numbers also showed where the game keeps the car's mass centre: level with the road at rest and below it at speed. Whether that is what tips the car is what the trace is for.
- 0.8.30: **The car that will not stay on its wheels** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): the player who reports on the car's handling drove 0.8.29 and sent the log. "Grip on two wheels" helped a little at Mild only, and the log says why: in ordinary driving all four wheels carry the car in only about two thirds of the physics steps (in corners it rides on the outer pair, over crests it leaves the road), so the rule cut the grip in about a third of all steps. The game's own code has two levers against that, and two new rows on the Experimental tab add to them:
  - **Car's mass centre** (10, 20 or 30 cm lower): the game itself lowers the mass centre the faster the car goes; the mod puts it lower still, so the car leans less and the inner wheels stay on the road longer.
  - **Car's downforce** (25, 50 or 100 % of the car's weight at its top speed, growing with the square of the speed, nothing at rest): the game pushes the car down only while the hand brake is on; with the push the wheels keep their load over crests and in corners.
- 0.8.30: Both are off by default and were not run in the game. The description of "Grip on two wheels" now says what the player found.
- 0.8.30: With the car record on, the log also gives each wheel's place in the car's body and the heights of the mass centre the game set: the numbers still missing to tell how far the car leans.
- 0.8.29: **Grip on two wheels** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a new row on the Experimental tab (Mild, Medium, Strong). The player who reports on the car's handling drove with the record of 0.8.28 on and sent ten spins, step by step. They guessed right: before nine of the ten the car is not on its wheels. It rides on the outer pair or on a single wheel, or is in the air, and the wheel that still touches the road passes on a sideways force far beyond its load, up to about 240 times it. In one record a wheel carrying a twelfth of the car's weight and then more of it turned the whole car's direction of travel by 24 degrees in a twentieth of a second. On four wheels that same grip is simply the game's handling, so the new row leaves it alone there: only while fewer than three wheels carry the car does it lower the sideways force of the tyres (to 10, 3 or 1 % of the game's), and it brings the force back over a third of a second once the car is down again, so a wheel does not grab the moment it lands. The force is only ever lowered. Not checked in the game yet; by the record's numbers Medium and Strong are the ones that should be felt.
- 0.8.29: With that row or the car record on, the log's ten-second line about the car also counts in how many physics steps four, three, two, one and no wheels carried it.
- 0.8.28: **A record of the car around a spin** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), the row "Car record in the log" on the Experimental tab: the sixteen physics steps around a sudden spin go into the log with every wheel's contact, load and slip. It changes nothing in the game. Run by a player; its ten records are what the new row is built on.
- 0.8.28: With the record on, the log also notes once what the game gives the car's body and wheels (mass, damping, the limit of the turn rate, the suspension), and with a tyre grip row in use the tyre curves as the game hands them to the library.
- 0.8.28: The "Sideways tyre grip" row's description no longer says the two tyre curves might be the wrong way round: the physics library names its own functions, and the one this row scales is the sideways one.
- 0.8.27: **The car stability aid of 0.8.26 had a fault** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): when the car's path turned faster than its body, the rule sped the body up to follow, so it could spin the car instead of holding it. The player who tried it found the car worse, and their log shows why. Now the rule can only take rotation off the body. If you turned "Car stability aid" on in 0.8.26, update.
- 0.8.27: **Sideways tyre grip**, a new row on the Experimental tab. The same log is the first measurement of this car, and it shows a car that does not slide at all: its path turns as fast as its body or faster, so it pivots like a toy. The port multiplies the tyre force by 15 against the console's number; the new row lowers the sideways force alone (try 50, 25, 15), so the pull and the brakes keep their grip. Not checked in the game yet.
- 0.8.26: **A stability aid for your car** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a new row on the Experimental tab, "Car stability aid" (Off, Mild, Strong). The player who reported the handling tried the Xbox 360 car setup of 0.8.23 and found it worse, so carrying the console's numbers over is a dead end. The new option leaves steering, engine, tyres and suspension as the game has them and watches the car itself instead: before every physics step it compares how fast the body turns with how fast the car's path turns. While the two agree, nothing is done; when the body starts to come round much faster than the path (a spin on a bump or in a sharp move), the extra turn is taken off and the slide is held near 30 degrees (Mild) or 15 (Strong). Off at low speed. The rule is tested on a car model; it has not been driven in the game yet.
- 0.8.25: **Console blur, after the first try**: the author ran it and the blur shows, so the row's description in the menu no longer says "not checked" (it still has not been compared with the console side by side, and stays on the Experimental tab). Nothing else changes in the game. The research behind it is now written up: [the Xbox 360 comparison, section 14](docs/technical/09-xbox-360-comparison.md#14-the-consoles-own-files-2026-12-19).
- 0.8.24: **The console's blur: depth of field and soft focus** (asked for by players): the game mixes the sharp picture with a blurred copy of it, more far away and up close and a little everywhere. Comparing the Xbox 360's shaders and a frame of it with the PC game showed why the blur is nearly gone on PC: the copy is soft only because it is small, 256x144 on the console at any resolution, while on PC it grows with the 3D resolution (448x252 at 1280x720, 1344x756 at 4K). A new row on the Experimental tab, "Console blur", makes a copy of the console's size and mixes it by the console's formula; it works with or without the Xbox 360 look. Tried by the author (the blur shows); not yet compared with the console side by side. The whole comparison is written up in [the Xbox 360 comparison, section 14](docs/technical/09-xbox-360-comparison.md#14-the-consoles-own-files-2026-12-19).
- 0.8.23: **The car you drive, set up as on the Xbox 360** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)): comparing the car code of the two versions showed that the port multiplies the suspension spring by 0.9, the damper by 12 and the tyre force by 15, while the car's numbers in the game files are still the console's. A new row on the Experimental tab, "Car setup", takes those factors out: the suspension alone, or the suspension and the tyres (the second is a test). Not checked in the game yet.
- 0.8.22: **The right stick turned by 90 degrees after an update** (a player's report): since 0.8.18 the mod corrects the right stick of an Xbox pad when Windows describes its axes wrongly, which mostly happens with the game started through Steam. Players who had already corrected the stick with a Steam Input layout got it turned twice. There is a switch for it now, "Correct the right stick's axes" (F10, Controls): turn it off to keep your Steam layout, or leave it on and put the default layout back in Steam. Not checked in the game yet.
- 0.8.21: **A crash in the collision code** ([#45](https://github.com/LittleBitUA/UltimateFIXDP/issues/45)): the same fault as in 0.8.18's fix, in a second place that reads the same list: a collision hit named a polygon its model does not have. That place is guarded too now. In the same player's session the first guard had already caught such hits ten times, so it does its job. Built from the crash dump; not checked in the game yet.
- 0.8.21: **Steering speed of your car** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a new option on the Experimental tab: the game swings the wheels from straight to full lock in about 0.2 seconds, which on a keyboard makes the car jerk and slide at speed. A lower number turns the wheel more gently (try 40 to 60). Not checked in the game yet.
- 0.8.20: **A far hillside that turns dark and bright as the camera turns** ([#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21)): the game gives the sun's light only to objects within 1000 units along the view; beyond that an object is drawn with ambient light alone. A new option on the Experimental tab, "Sun light distance", moves that limit (try 5000). Off by default; worked out from the code, not checked in the game yet.
- 0.8.19: **Holes in walls beside the camera, outdoors** ([#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4)): on foot the camera's near plane now has a value of its own (2.5), so a wall York walks along is no longer cut open; behind the wheel the far value stays. New row "Near plane on foot". The price is a little more far flicker on foot. Not checked in the game yet.
- 0.8.19: **A diagonal line from the ambient occlusion** ([#34](https://github.com/LittleBitUA/UltimateFIXDP/issues/34)): the occlusion shaders left it to rounding which depth pixel they read, and on a road seen at a low angle they shaded the road itself. Both repaired from reading the shader; not checked in the game yet.
- 0.8.19: **Brightness of the objective's light pillar** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): a new row under "Objective light pillar". At night the game burns the pillar to white; lower the number until it is green again. Not checked in the game yet.
- 0.8.19: **A talk stuck on a line whose voice never ends** ([#24](https://github.com/LittleBitUA/UltimateFIXDP/issues/24), York's mumbling in the third storeroom job): the wait is now written to the log, and a new option on the Experimental tab stops such a voice after a number of seconds. Off by default; not checked in the game yet.
- 0.8.19: **The shadows' black spray** ([#41](https://github.com/LittleBitUA/UltimateFIXDP/issues/41)): on the console it is purple. A likely cause from the code: effects that take light away push the PC picture below zero, where the console stops at zero. A new option on the Experimental tab, "Dark particles as on the console", stops it at zero too. Off by default; not checked in the game yet.
- 0.8.19: **A check for the bridge without an underside** ([#19](https://github.com/LittleBitUA/UltimateFIXDP/issues/19)): an option on the Experimental tab draws every model from both sides, to tell whether the underside is there. For testing only.
- 0.8.18: **a crash after leaving a house** ([#43](https://github.com/LittleBitUA/UltimateFIXDP/issues/43)): the game looked up a ground polygon that the collision model does not have and read outside it. Such a hit is now passed over. Built from a player's crash dump; not checked in the game yet.
- 0.8.18: **York cut open while fishing**: the mod moves the camera's near plane away for a steadier far picture, and where the camera stands right beside York and looks past him, his face was sliced. The plane now also stays close whenever York is close to the camera. Not checked in the game yet.
- 0.8.18: **tyre grip of your car** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a third option on the Experimental tab next to engine pull and brake force: more grip, and the car slides and spins less. Not checked in the game yet.
- 0.8.18: **Xbox button names in the settings** ([#44](https://github.com/LittleBitUA/UltimateFIXDP/issues/44)): the texts said L1, L2, R1, R2 whatever the pad. They now say LB, RB, LT, RT on an Xbox pad and the PlayStation names on a Sony one.
- 0.8.18: **right stick with the axes exchanged** when the game is started through Steam ([#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42)): the stick is checked against XInput and read from it when Windows describes its axes wrongly. Not checked in the game yet.
- 0.8.17: **a gamepad that Windows also lists as a device without sticks** ([#42](https://github.com/LittleBitUA/UltimateFIXDP/issues/42)). Some pads in the Xbox mode (an 8BitDo Ultimate 2C in the report) appear in the old Windows joystick list as a device with no axes at all. The game took that device for the gamepad: the button prompts showed, no button worked and the menu scrolled on its own. Such a device is no longer taken for a gamepad, and the pad is read through XInput instead. Not checked in the game yet.
- The light blue patches ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)) are gone since 0.8.15, confirmed by two players.
- 0.8.16: **engine pull and brake force of your car** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), two new options on the Experimental tab. The game multiplies the pull and the brake force of the wheels by the frame time, so at 60 frames a second the car has half the pull and half the brakes it has at 30, the console's rate (a player measured it: reversing at a 30 frame limit matches the console, at 60 it is slower). Both can now be set in percent of what the game gives: 100 is the game, 200 at 60 frames is the console's car. Not checked in the game yet.
- 0.8.15: **light blue patches, another attempt** ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)). 0.8.14 did not cure them. Every log with the patches has one thing in common: the mod's fix for the objective's light pillar had redrawn a pillar in that frame. After that redraw the shader constants are now written back one by one, and the log records whether anything had been left changed. Not checked in the game yet. Until it is confirmed: switching "Objective light pillar" off (F10 → Graphics → Light and shadows, `[Fixes] MarkerLightFix=0`) should remove the patches.
- 0.8.14: a first attempt at the light blue patches ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)) that did not cure them. With the picture drawn at the screen's own size (render scale 100 %), a correction meant for the 2D interface also overwrote a number of the 3D scene's shaders, and some surfaces came out as flat fog colour. The correction now touches only what really is the interface's value. Not checked in the game yet.
- **A freeze where the game reloads textures** ([#35](https://github.com/LittleBitUA/UltimateFIXDP/issues/35)): the smaller copies of textures were built again every time the game reloaded the same textures (438 of them every few seconds at one corner of the police station). They are now kept and reused. Not checked in the game yet.
- 0.8.13: **steering that eases off with speed** ([#38](https://github.com/LittleBitUA/UltimateFIXDP/issues/38)), a new option on the Experimental tab, off by default: the faster the car goes, the less the wheels may turn, so the car is less twitchy at speed, most of all from the keyboard. Not checked in the game yet.
- 0.8.12: **the objective's light pillar, closer to the console** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): where the game adds the pillar to the picture, its light bands burnt out to white. It is now drawn by its own transparency, as a frame from a player's console video shows it. The log also records how the game blends the pillar. Not checked in the game yet.
- 0.8.11: **the map's edges at once** ([#36](https://github.com/LittleBitUA/UltimateFIXDP/issues/36)): a map that opens zoomed out did not let the cursor reach the edges until the zoom was changed. Found in the mod's own code; not checked in the game yet.
- 0.8.10: **river water: the "Always" mode is gone.** The setting is now a plain switch and works only in the scene by the river, where the fix is needed. "Always" was what turned puddles, road markings and hair light blue ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)); an ini that had it now gets the river's scene only.

## What's new in 0.8.6 to 0.8.9

- 0.8.9: **light blue patches on roads, light blue hair** ([#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)), the real cause. With "River water as on the Xbox 360" set to "Always", the mod gave the river's look to everything the game draws with the same family of shaders: puddles and wet patches on the asphalt, road markings, hair. Found from a player's log. The river's look now goes only to the river itself. Not checked in the game yet.
- 0.8.8: generated smaller copies of textures take their colour only from the visible parts of a texture. This was thought to be the cause of #33 and was not; it stays as a correction of its own.
- 0.8.7: **Xbox 360 look, corrected against the console.** The console's final shader was read from a captured frame of the console version: the PC shader's bluish-grey night tone, which the console lacks, is dropped with the look on, and the TV gamma is off by default. Not checked in the game yet.
- 0.8.6: **fire on R2 while aiming with L2** ([#32](https://github.com/LittleBitUA/UltimateFIXDP/issues/32)) on gamepads of other makers that work in the Xbox mode (Logitech, 8BitDo, PowerA, Razer and others). Not checked in the game yet.

## What's new in 0.8.3 to 0.8.5

- 0.8.5: **the objective's light pillar** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)): the fix of 0.8.3 did nothing on the reporter's computer and his log did not say why. The pillar's texture is now recognised more loosely, and the log records what the fix sees (lines starting with `marker:`). Still not confirmed.
- 0.8.4: **lamp light from farther away** ([#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26)) is out of the Experimental tab: a player confirmed it in the game. The light of street lamps now reaches twice as far by default; the setting is in F10 → Graphics → Light and shadows.
- 0.8.3: **the objective's light pillar, second try** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)). The fix of 0.8.0 blended the wrong part of the model. The mod now takes the pillar out of the solid objects and draws it half transparent. Not checked in the game yet.

## What's new in 0.8.2

![The Xbox 360 scene camera on PC](docs/screenshots/scene-camera-prologue.jpg)

- **The Xbox 360 scene cameras are on for everyone.** In some places of the stages (the first one is on the forest path of the prologue) the camera becomes a fixed view of York from above or from the side, as on the Xbox 360. Confirmed in the game. Walking now turns with the view ("stick up" walks up the screen); that part is not checked yet. To turn the cameras off: `[World] SceneCameras=0` in `UltimateFix.ini`.
- **Milk Barn storeroom seen from above** ([#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25)) is on by default too (`[World] WarehouseTopView=0` turns it off). Not checked in the game yet.
- **The frame statistics panel names your computer:** processor, video card, memory, and temperatures where they can be read (the video card on NVIDIA; the processor only while the Core Temp program runs, since Windows does not give it to ordinary programs).
- The quality presets are on the home page only; the Screen tab no longer repeats them.

## What's new in 0.8.1

**Nothing in this list has been checked in the game** (the scene cameras that came with it are confirmed and moved out of the tab in 0.8.2). It comes from comparing the game's code with the Xbox 360 build. Everything is off until you turn it on in a new tab: F10 → Game and world → **Experimental**. Turn things on one at a time; if something misbehaves, turn it off and send `UltimateFix\ufx.log`. What proves itself moves to the main sections.

- **Lamp light distance** ([#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26)): street lamps go out 200 units from the camera in the town and 140 elsewhere; the distance can be raised up to four times.
- **Tip time** ([#16](https://github.com/LittleBitUA/UltimateFIXDP/issues/16)): a tip window stays for 2 seconds whatever its length; now up to 8.
- **Sun shadow distance** ([#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21)): the shadows end at 1000 units and far objects change brightness as they cross that line; the line can be moved out to 3000.
- **Item effects by time, not frames:** the effect of food and drinks on hunger and sleep ended twice as early at 60 frames/s as on the Xbox 360.
- **Chapter replay balance, as on the Xbox 360:** enemies by the chapter of your real save and the difficulty chosen in the replay menu.
- **Sound fade after an event** ([#29](https://github.com/LittleBitUA/UltimateFIXDP/issues/29)): the jingle after a race is cut in one second; the fade can last up to 10.
- **13 more counters for high FPS** that stand still above 120 frames/s, the play time counter among them.

## What's new in 0.8.0

A large update. The panel, the languages, the mod library, the before / after view and dragging characters are confirmed in the game; the rest is marked.

- **A new F10 panel.** Sections with tabs, a start page with ready presets, "Basic / All settings", a search (Ctrl+F) and a description under every setting. The photo mode, the free camera and the quest editor open as their own windows.
- **Interface languages.** Every text of the panel lives in a file in `UltimateFix\lang`; Ukrainian and English come with the mod, and anyone can add a language ([how](lang/README.md)). Fonts for Japanese, Chinese and Korean are taken from Windows.
- **Mod library.** Mods are tiles with a cover and a green dot while they are on. A new mod folder appears without a restart. A mod can name its GitHub repository and the page then offers its updates. Only game files are accepted: archives are checked when opened and when installed, programs and scripts are refused ([for mod authors](docs/MODS.md)).
- **Before / after.** V (or L3) shows the picture with and without the mod's graphics, with a line you drag.
- **Photo mode.** Works from a gamepad; York and the placed character can be dragged with the mouse, by the body or by the axis handles over the head; "Hide York" and "Hide the others".
- **DPQuest Studio.** A separate program for making quests: blocks on a canvas, the game's own map, "Run in the game". Quests are `.dpquest` files (data only), and a mod can bring them in a `quests` folder. Open it from F10 → Tools → quest editor. Not yet checked on a second machine.
- **Game speed.** Without a frame limit the game ran up to 1.7 times too fast between 61 and 139 frames a second. Fixed; not confirmed in the game yet.
- **The objective's light pillar** ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)) is half transparent again instead of a solid white block. Not checked in the game yet.
- **English text corrections** ([#27](https://github.com/LittleBitUA/UltimateFIXDP/issues/27), [#22](https://github.com/LittleBitUA/UltimateFIXDP/issues/22)) come with the Fix mod. They apply only while the game still has the original English line, so a translation is never touched.
- **DualSense:** the car's trigger effects are on by default and can be felt at once while you set them; no vibration or trigger effect while the pause map is open.
- **The log** starts with the mod's version, Steam or GOG, the date and the Windows build.

## What's new in 0.7.22

- **The GOG version of the game is supported.** Until now the mod saw another `DP.exe` and switched itself off. The same DLL now works with both the Steam and the GOG release. Every patched place is checked against the GOG file, but the mod has not been played on it yet, so please report what does not work (with `UltimateFix\ufx.log`).
- **Milk Barn storeroom seen from above** ([#25](https://github.com/LittleBitUA/UltimateFIXDP/issues/25)), as on the Xbox 360: F10 → Game and world. Experimental, off by default, not checked in the game yet.

## What's new in 0.7.21

- **Siren / boost in a car with gas and brake on the triggers** ([#2](https://github.com/LittleBitUA/UltimateFIXDP/issues/2)). It was lost through the mod's own doing since 0.7.15: the mod keeps the trigger axis away from the game, while two of the game's actions stayed bound to that axis behind the wheel. They are on the shoulder buttons now (siren / boost on L1, emergency brake on R1). The shoulder brake and gas added in 0.7.20 are gone. Confirmed in the game by the reporter.

## What's new in 0.7.20

More fixes from players' reports. Most of them are not checked in the game yet; if one does not help, please say so.

- **Holes in walls indoors** ([#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4)). This was the mod's own doing: to stop far textures from flickering it moves the camera's near plane out to about two metres, and a wall beside the camera was cut open. Indoors the game's own plane is used now. Outdoors it stays raised, so a wall right beside the camera there could still be cut.
- **The performance panels are yours to arrange:** drag the FPS panel and the frame statistics panel with the mouse while the F10 menu is open (double click puts one back), set their size and how opaque the background is, and switch the FPS panel to a single line ([#14](https://github.com/LittleBitUA/UltimateFIXDP/issues/14)).
- **Waypoint:** in the world F7 takes a set waypoint away instead of moving it to your feet ([#12](https://github.com/LittleBitUA/UltimateFIXDP/issues/12)); off the screen its distance is not shown, like the game's own marks, and F10 can bring it back ([#18](https://github.com/LittleBitUA/UltimateFIXDP/issues/18)).
- **Map:** zoomed out, the cursor reaches nearly to the edges ([#20](https://github.com/LittleBitUA/UltimateFIXDP/issues/20)).
- **Keys while the game is not in front** (Alt+Tab) no longer reach it ([#23](https://github.com/LittleBitUA/UltimateFIXDP/issues/23)).
- **[Technical documentation](docs/technical/)** in English: how the mod works, an analysis of the game's engine, every fix with its cause, and the open problems.

## What's new in 0.7.19

Fixes from players' reports ([#5](https://github.com/LittleBitUA/UltimateFIXDP/issues/5)–[#11](https://github.com/LittleBitUA/UltimateFIXDP/issues/11)); thank you for the dumps, logs and saves.

- **A hang after the video device was lost** (locking Windows, a driver restart, sometimes Alt+Tab) with the FPS panel on. The game then resets the device and tries again forever when the reset is refused; the mod left its timing queries on the device. They are released now. Checked in the game. The log now also says when a reset is tried and whether something still holds the picture's buffer.
- **A crash after a long session** (`DP.exe+1E1A3C`): the game asked its navigation table for a node that does not exist. Guarded, like the neighbouring lookup the mod guarded before. From a player's dump; it cannot be reproduced on purpose.
- **Doors of buildings seen from afar.** The game draws doors, booths and vending machines only up to 500 units, so a building across the street showed an empty doorway. The default is 3000 now, and an old ini that still says 500 or 2000 is moved once. F10 → Game and world → "Doors, booths and vending machines". Checked in the game.
- **The smoke texture of the Fix mod only in the prologue.** The game uses that small texture in many places of the town, and it was replaced everywhere. It may have been what covered York with a wrong texture while choosing a fishing rod ([#10](https://github.com/LittleBitUA/UltimateFIXDP/issues/10)); that is not confirmed.
- **Map:** the zoom gauge follows the mod's zoom range (its mark left the track at small zooms). Checked in the game.
- **Your own waypoint is orange** in the world and on the map, as its chevrons on the minimap are; red stays for the story's objective. Checked in the game.
- **The FPS panel can sit in any corner:** F10 → Screen and graphics → "Where the FPS panel sits" (the top left one lies over the health bars). Checked in the game.

## What's new in 0.7.18

**Shorter loading screens and a faster pause map.** For textures the game stores without mipmaps the mod makes them at load (that removes the shimmer far away). Until now a system library made them level by level through the video card, and each step waited for the frame being shown: on a 60 Hz screen about three frames per texture, most of a loading screen (11 of 13 seconds in a player's log). The mod now builds the levels itself in memory and hands the texture over in one call. The pause map gains the most: its 64 tiles are exactly such textures.
- Found from a player's report ([#3](https://github.com/LittleBitUA/UltimateFIXDP/issues/3)). Checked in the game on that player's save: the reload after the window peek made its 244 textures in 1.7 s (11.3 s in his log), and the pause map showed all 64 tiles in its first frame.
- If far textures look wrong, F10 → Screen and graphics → "Mipmaps for textures without them" switches the feature off (`[Graphics] GenerateMips=0`).

**A crash on leaving the window peek.** Leaving the peek reloads the level; the mod's waypoint code still read York's place from memory the game had already freed (the same report, from its crash dump). The mod now checks that the object is still there. Checked on the player's save: the peek was entered and left twice without a crash. The same check protects four more places that took the object the same way.

## What's new in 0.7.17

**The smoke of the prologue is smoke again.** On PC it was a solid black blob with a straight rim and a black wedge next to the door. Now it is a dark smoke with grey wisps, as on the console. Checked in the game.
- The fix has two halves: a smoke texture from the Xbox 360 version, found and shared by **Darkanioid1997**, and the mod's own repair of the second smoke sheet and of the black shape behind the door. It works only in the prologue.
- One switch: F10 → Fixes → "Prologue smoke fix" (on by default, needs a restart).

**The texture mod "Fix" by Darkanioid1997 comes with the mod** (`UltimateFix\mods\Fix`, switched on by itself, F10 → Mods): the smoke texture above and three signs that say Greenvale instead of the town's old name. The signs are not checked in the game yet.

**Multiplayer for two** (_experimental_; so far it was tried by one player with a test copy of himself, never between two computers). F10 → Multiplayer: your name, "Start a server", joining by address, a list of the servers of your network.
- Each player stays in their own game with their own story; the other one is shown as a second York with his name over the head, his suit, his motions, the weapon in his hand, aiming and the flash and sound of his shots (they hurt nobody), and the car he drives.
- **Chat on T**, with `/nick`, `/tp` (go to the other player), `/clear`, `/help`. A mark with the name on the pause map.
- Not there: more than two players, riding as a passenger, shared cars, time, weather and enemies, a server list of the whole internet (over the internet: the host's address and UDP port 47900 open there, or a virtual network).

**Quest editor** (_experimental_): the map is the game's own, a light, dark and game-coloured theme, markers are dragged on the map, a "Nodes" view where steps are linked by dragging, a check of the quest, a car can be put beside, behind or at an exact place, a step with a character waits while York drives.

**Small things:** giving an item says honestly when the game refuses it (some weapons can only be owned in their other version).

## What's new in 0.7.16

**A quest editor in the browser** (_experimental, not yet checked in the game_; needs `[Debug] MissionLab=1` in `UltimateFix.ini`). F10 → Mission editor → "Open the quest editor (browser)" opens a page served by the mod itself on this computer only (`http://127.0.0.1:47800/`), next to the running game:
- **Layout:** the quest and its steps on the left, a top-view map with York's place live and a graph of the quest's flow in the middle, the properties of the selected step on the right. Save, run, run from the first step and stop are in the top bar; a quest can be exported to a file and imported.
- **Quests of up to 16 steps:** a talk with a choice of two answers, a line without a choice, reaching a place, waiting for an hour. Each answer leads to the next step, to any other step or to the end.
- **When a step begins** it can move York (inside one zone), set the hour and the weather and put a car; a step can reward with an item and money.
- **Progress** is kept in `UltimateFix\missions\progress.ini`, not in the game's save. A mission file of 0.7.12–0.7.15 is read as a quest of one step.
- Not there yet: enemies, several characters at once, a "bring an item" step, a marker on the game's map.

**A guard against a crash at a level change.** A player's crash on entering a building (`DP.exe+55C49`): at a level change the game used an object of its grass pool that was already freed. The mod now checks that object first and skips a dead one, with a line in `ufx.log`. Part of `[Debug] CrashGuards` (on by default). Built from one crash dump; not reproduced in the game.

## What's new in 0.7.15

**Driving on the triggers.** Behind the wheel the gas is on R2 / RT and the brake (and reverse, when the car stands) on L2 / LT, as on the console. The car's other buttons stay where the game has them. On by default; the row "Gas on R2, brake on L2 in the car" on the Controls page (`[Input] TriggerDrive`) puts the game's layout back (brake L1, gas R1) at once. Checked in the game.

**DualSense adaptive triggers in the car, each on its own.** A group "Triggers in the car (DualSense)" on the Controls page with three rows for the gas trigger and three for the brake:
- **Effect:** off, resistance, a click (a wall that gives way) or vibration.
- **Strength**, 0–100 %.
- **Where it begins** along the trigger's travel, 0 (at once) to 8 (near the end).

The effect stays while the F10 menu is open, so you can tune it on the road: change a row, press the trigger. By default both triggers push back (gas 30 %, brake 60 %). It needs "DualSense adaptive triggers" on and Steam Input off for the game. Checked in the game.

Earlier versions: [CHANGELOG.md](CHANGELOG.md).

## What's new in 0.7.14

**An important fix: missing buildings and a freeze while driving.** If Greenvale had no buildings at all, or the game froze while you drove through it, this was the mod's own fault, in every version from 0.7.1 to 0.7.13.
- **What went wrong.** The fix "Game threads in turn (world)" (`[Fixes] SerialSetThread`, on by default) woke the game's thread that builds the objects of the open world and at once took away its sign to work. Buildings were built only when that thread happened to run first, which depends on the processor and the load: fine on most computers, never on some. The requests piled up, and when all 4096 places of the game's queue were taken, the game froze for good.
- **What changed.** The thread now keeps its sign until it has finished its turn (one millisecond, as in the game itself). Checked in the game on the save a player sent: the buildings are back, the queue stays empty, the frame rate is the same.
- **If you switched the fix off** to get your buildings back, you can switch it on again (F10 → Fixes → "Game threads in turn (world)").
- A line `world build: …` goes to `ufx.log` if that queue ever grows again.

**The photo mode in a window of its own** (_not yet checked in the game_). The photo key (F6) or "Open the photo mode" on the cheats page opens a window with five sections in place of the menu's own: camera and picture, picture look, suits, motions, spawner. Every section has "Back to the menu".

**For finding faults:** `[Debug] Bisect` in `UltimateFix.ini` leaves groups of the mod's hooks out for one run (the numbers are in the source, `main.cpp`). This is how the fault above was narrowed down.

## What's new in 0.7.13

A small update after 0.7.12.
- **The partner on the gamepad** (still experimental): its standing, walking and running motions are learnt once each from a steady York, so it no longer copies York's turns, aiming and door motions (it looked as if it answered the keyboard, and its motions fell apart); it comes along when York changes location or teleports instead of staying behind. Still to do: the camera does not follow it, it walks through walls and doors, it does not find the ground.
- **The update card** no longer cuts its second line with "…" when a gamepad is in use.
- **No spoilers in the menu:** the playable characters past York and Emily are not named in the "Play as" row.
- **The talk with a placed character** (mission editor, `[Debug] MissionLab=1`) runs in the game's own talk mode: York turns to the character and the camera frames it.

## What's new in 0.7.12

**Photo mode: a whole scene, not only York.** The second picture at the top of the README was made entirely in the mod's photo mode.
- **A character next to York.** Any of Greenvale's 49 residents can be put in front of York as a still figure for the picture: no behaviour, no schedule, never in a save. It has its own rows to move it left / right, back / forward, lower / higher and to turn it, its own body motion (set, number, frame, playback), and the page's face rows work on it too ("The face of: York / The character"). One stands at a time; it goes when the photo mode ends or a cutscene begins.
- **York placed by hand.** Four rows move York from where he stood (sideways, forward, up) and turn him; zeros put him back on the ground.
- **One row of suits.** All the game's suits in one row of 30 instead of a set and a suit.

**Cheats: play as, spawner.**
- **Play as** another of the game's own playable characters, with its model and motions: York, Emily and three more (not named here: spoilers). It works in free play, no photo mode needed. The game writes who you play into the save: put your own character back before saving.
- **Spawner.** Any of the game's 16 cars by name, put in front of York (outdoors in Greenvale); any item by number and name, given with the game's own call.
- **A partner on the gamepad** (_experimental, not yet checked in the game_): a second character walks by the gamepad's left stick while York keeps the keyboard and mouse. A first try at local co-op: the partner is a figure that enemies do not see, it does not fight, and it keeps York's height instead of finding the ground.

**Mission editor, a first version** (_experimental_; needs `[Debug] MissionLab=1` in `UltimateFix.ini`). F10 → Mission editor: a mission is one character, a talk with a choice of two answers and an item for the first one, and a start banner. Its texts live in `UltimateFix\missions\missionN.ini` (the editor opens it in Notepad), the rest is picked in the menu; "Run the mission now" puts the character, shows the banner and waits for you to walk up and press E. The talk runs in the game's own dialogue mode, with the mod's texts added to the game's messages. Checked in the game so far: the banner, the character, the talk and the choice. Not yet: the item, and what the talk looks like in every place.

## What's new in 0.7.11

**The river fix now belongs to its scene.** In 0.7.10 the river was drawn with its ripples, glints and reflection everywhere. From 0.7.11 the fix works by default only in the scene by the river, "Welcome to Greenvale" (York's arrival), the one place the game shows the river up close; everywhere else the water stays as the port draws it. The row "River water as on the Xbox 360" on the Fixes page has three values: Off, Always, Only in the river scene (`[Fixes] RiverWater=0 / 1 / 2`), switched at once. Checked in the game: fixed in the scene, the port's water right after it. A file that still had the 0.7.10 default (Always) is moved to the new default once; pick Always again if you prefer it.

## What's new in 0.7.10

**The river has water again.** On PC the river was a flat blue strip; on the Xbox 360 it is grey-teal, with moving ripples and glints. Two things were lost in the port: the river's own entry of the game's water table (`_river`: reflection 100 %) is never applied, so the shader multiplied the reflection, the lit waves and the glints by zero; and the wave map repeated so often that the waves were smaller than a pixel. The mod gives the river the values of its entry and draws the wave map 16 times larger (picked by eye against Xbox 360 footage). On by default, row "River water as on the Xbox 360" on the Fixes page (`[Fixes] RiverWater`), switched at once. Checked in the game at the river; other water (the lake, puddles, interiors) has not been compared yet. The full story is under [Engine fixes](README.md#engine-fixes-re-based).

**Photo mode: York's face.** A "York's face" group on the photo page: emotion, brows, lids and mouth, each picked by name with its own strength, plus a wrinkled nose, "over the game's face" and "no blinking". The parts mix (a sad emotion with sceptical brows). Works in the game.

**Photo mode, smaller things:**
- **Suits as you scroll.** York wears the suit the list rests on (after a third of a second); the "Wear" button is gone.
- **Body motions** (_experimental_): any motion of York, the residents, the cutscenes or the Raincoat Killer by number, held on a frame or played. Not yet confirmed in the game.
- **Leaving the photo mode** puts York's own motion and face back, however it is closed.
- **F4 hides the minimap too**, not only the rest of the interface.
- **No dimming behind the menu** on any page: the game's brightness no longer jumps between sections.

## What's new in 0.7.9

**The Mods page, redesigned.** A list on the left (the mod's picture, name, version and author, its switch) and a card on the right for the selected mod: its **picture (350×350)**, name, version, author, whether it is on, what it brings, buttons to move it up or down and to open its folder, and its **whole description**. How to give your mod a picture and a description: see [Making a mod](README.md#making-a-mod).

**The F10 menu on a gamepad.** View + Menu together (on a DualSense Create + Options) opens and closes it. The D-pad or the left stick moves (held, it repeats; sliders speed up), A / Cross picks, B / Circle goes back, Y / Triangle puts the default back, LB / RB change the section, LT / RT scroll a screen, R3 shows a whole description, X / Square opens a mod's folder. The hints show the pad's own button icons (PlayStation ones on a DualSense). While the menu is open the game does not see the pad. Row "Gamepad control of the menu" (`[Menu] PadControl`).

**No more stutter without a gamepad.** With no pad plugged in, Windows took 18–62 ms to answer the game's question about it, twice a second. A background thread asks now, and the game gets the last answer at once (`[Input] PadPollThread`).

**Smaller things:**
- The mouse no longer takes the selection away from the arrows or the pad; the cursor hides while a pad drives the menu.
- Moving the panel (its top strip) and resizing it (the bottom right corner) work on every page.
- Questions (restore defaults, restart) show which button is focused; ← → change it.
- The About page has the website link and an "Open the log folder" button.
- **You can see what waits for a restart.** The "restart" tag turns amber only on a setting whose value differs from what runs now, and its description says what runs. The sidebar counts these settings and offers "Restart the game" (a click, R, or X / Square on a pad). It asks first, because progress since the last save is lost, and it refuses while the game is writing its save (seen with the save protection on).
- **Long descriptions in full.** A description too long for its box ends with "… F1 / R3: in full". F1, R3 on a pad or a click on the box opens it on a card over the list, scrolled with ↑ ↓ or the wheel, with the default, the value now and when a change applies. Esc, F1, B or a click outside closes it. A setting without a description (the photo sliders) gets one from its range and default.
- **An honest photo preview.** The photo mode page no longer darkens the whole picture, so brightness, contrast and the filters are judged on the real image; the list keeps enough opacity to stay readable. Hold the right mouse button (L3 on a pad) to fade the panel away and look at the picture; the game still sees no input, and a small note says to let go. "Picture" is now the second row, under the free camera. With the menu closed, a quiet strip at the bottom names the flying keys and F11 / F4 / F10 / F6 for 6 seconds (again after any F key). It is drawn after the screenshot is taken, so it is never in a picture.
- **Adaptive sharpening** (`SharpenMode=1`): sharpening now follows AMD FidelityFX RCAS. Soft detail gets the full strength and contrasty edges only a little, so branches against the sky and wires get no bright halos. `SharpenMode=0` brings back the old unsharp mask. Not yet checked in the game.

## What's new in 0.7.8

**A redesigned F10 menu:**
- **Crisp text at any resolution.** Text and lines sit on whole pixels, so the menu is as sharp as Windows text at 1080p and 1440p, also after dragging the panel. Titles and headings are set in Segoe UI Semibold.
- **One calm palette, the same as the website.** No green any more. Switches are red or grey pills with a round knob, and buttons and cards have rounded corners.
- **Quiet motion.** The menu fades in, the selection glides between rows, and a switch knob slides. Closing stays instant. You can turn it off with the row "Menu animation" (`[Menu] Animations`).
- **You can see what you changed.** A changed setting gets a grey dot, the sidebar shows how many settings changed in each section, and a slider marks its default. Backspace puts the selected setting back to its default.
- **Notices.** A notice is coloured by what it means (grey for information, amber for a warning, coral for an error). Up to three wait their turn, and with the menu open they appear inside the panel instead of over its title.

**Graphics (F10 → Screen and graphics; each can be switched off):**
- **Filters under the interface** (`FiltersUnderHud=1`): smoothing (SMAA/FXAA), sharpening and the game look apply to the 3D picture only, so subtitles and icons stay sharp.
- **Smoother far shadows** (`FarShadowFilter=1`): the far sun shadow cascade is filtered with the same four taps the game uses for the near ones. Distant shadow edges no longer step and crawl.
- **Smooth glow and depth of field** (`SmoothBloom=1`): the bloom and the blur are upscaled with a cubic filter. Halos around lamps and the out-of-focus background have no square steps at 1440p/4K.
- **Dither against banding** (`Dither=1`): a fixed, invisible noise removes the colour bands in skies, fog and dark gradients.
- **The game's own edge filter** (`GameAliasFilter`, off by default): a 4-tap filter the game has in its final shader but never uses. 1 = as written in the game, 2 = adjusted to the render scale. It is not known whether the Xbox used it.

**Also:**
- `DumpTextures` writes every texture, cube maps included, with no size limit.
- For testers: `[Debug] FrameCapture=1` + Numpad 0 writes one frame draw by draw (shaders, states and textures), a RenderDoc-like capture for this Direct3D 9 game.

## What's new in 0.7.7

- **An Xbox pad without Steam Input.** The game reads pads only through the old Windows joystick interface (WinMM), where an Xbox pad is not listed when Steam Input is off: the pad did nothing at all. The mod then hands the game the pad it reads through XInput, which needs `[Input] XInputFallback=1` (the default; in the F10 menu "Gamepad through XInput (fallback)"). If an older setup has it at 0, switch it on.
- **The log says why a pad is not seen**: the fallback switched off, no XInput library, or what XInput answers for each of its four slots.
- Tested by **EliParker**: an Xbox pad and a DualSense Edge both work, with the automatic icons (PlayStation on the DualSense, Xbox on the Xbox pad). Thank you!

## What's new in 0.7.6

- **PlayStation icons on a DualSense, the Edge included.** With `GlyphTheme=1` (automatic) the icons stayed Xbox for three reasons, all fixed:
  - When the game starts with the pad, it loads its own pad icon atlas (`UPDATA\SOURCE\MESSAGE\BTNWIDE.XPC`) instead of the keyboard one, and the mod looked only for the keyboard atlas, so it changed nothing. The mod now recognises the game's pad atlas by its bytes.
  - A texture pack that replaces the icon atlas hid it from the mod. The atlas is now recognised by the game's original file, before any replacement.
  - A DualSense over Bluetooth is found a few seconds after the start, and the icon set was chosen once, before that. It is now checked on every use.
- **Xbox icons from the mod's drawing again** (`UltimateFix\glyphs\gamepad\xbox.png`), the same look as the PlayStation set. The game's own Xbox atlas is used only when that file is missing.
- Thanks to **EliParker** for the reports and logs with a DualSense Edge.

## What's new in 0.7.5

- **Texture replacements from mods work.** A texture in a mod folder (`UltimateFix\mods\<mod>\textures\<hash>.dds` or `.png`) was found but never loaded (`could not be loaded (88760B59)` in the log): the mod looked for the file in the wrong folder. With a mod that carried textures, the own folders (`UltimateFix\textures\override\`, the DPfix and ZachFix folders) failed the same way. Fixed.

## What's new in 0.7.4

- **York flies** (F10 → Cheats, or F3): WASD relative to the camera, the mouse or Q/E turn, Space up, Ctrl down, Shift four times faster, speed slider on the page. Handy for testing a translation. While he flies the game sees no input, and his physics (ground, fall, collisions) waits; turning it off lands him through the game's own teleport sync. Turn it off near the ground: from a height he falls (invulnerability helps).
- **The lock-on aims at the chest.** The game aims at the enemy's waist and lowers the point by a tenth of the distance, so a few metres away it was the hips or the knees. Now the point stays a little above the waist (`[Fixes] LockOnAim`, `LockOnHeight`).
- **DualSense Edge**: when a Sony pad cannot be opened (another program such as DSX, DS4Windows or HidHide holds or hides it) or reports another model, the log now says so.
- For testers: `[Debug] TraceCamera=1` + Numpad 2 marks the camera at a moment; `[Debug] TraceWater=1` logs how the game draws water and which reflection it renders (Numpad 1 tries other water settings).
- The mod list in the log shows Cyrillic names correctly.

## What's new in 0.7.3

- **A mod describes itself in a plain text file.** Put `mod.txt` (or `info.txt`, or the old `mod.ini`) in the mod folder, and F10 → Mods shows its name, version, author and description:
  ```
  Name: Ukrainian translation
  Author: Little Bit
  Version: 1.0
  Description: The whole game text in Ukrainian
  ```
  Ukrainian keys work too (`Назва`, `Автор`, `Версія`, `Опис`), `:` or `=`, in any encoding Notepad saves (UTF-8, UTF-16, ANSI). A `readme.txt` in a mod folder is no longer taken for a game file.
- For testers: `[Debug] TraceWater=1` logs how the game draws water (for the coming water fix).

## What's new in 0.7.2

- **Updates itself.** At the start the mod asks GitHub once whether a newer release is out (one anonymous request). If so, the start card says so: **F9** downloads it, checks every file, replaces `X3DAudio1_7.dll` and the icons, and restarts the game. `UltimateFix.ini`, mods and save backups stay. If anything fails, everything stays as it was. Off: F10 → "Check for updates" or `[Menu] CheckUpdates=0`.
- **A smaller archive**: only the mod itself (`X3DAudio1_7.dll`, `UltimateFix`, a short readme). The untested DXVK and the separate tools are gone: the mod sets 4 GB and skips the launcher window by itself.
- **The QTE fix can be switched** (F10 → Fixes → "QTE at high FPS").
- The sampling profiler moved to **Ctrl+F9**.

## What's new in 0.7.1

- **Stability.**
  - The world builder and the main thread take turns, and a level change waits for the route thread: the crashes and hangs on entering buildings with company, the ones the Windows 98 compatibility mode used to hide.
  - Residents with a missing route stay in place instead of vanishing to (0, 0, 0).
  - The loader waits 1 ms instead of 16 between requests: fewer hitches while the town streams in.
  - No white "not responding" window during long loads.
  - A memory line in the log every minute, and a notice to save and restart when memory runs low.
- **4 GB of memory by itself**: the mod gives `DP.exe` the 4 GB flag (from the next start), no separate tool needed.
- **The stick-waggle QTE works at high FPS** again (every swap counts as at 60 FPS).
- **Saves.**
  - Every save is checked: the money, the story position and the play time must agree between the header and the record, or the mod warns.
  - 60 backups named by episode, chapter and play time, in a compressed folder (about 1 MB each instead of 8).
- **Graphics.**
  - Any photo filter or your own preset can stay on all the time.
  - Bloom strength and exposure correction.
  - The Xbox 360 look stays on in cutscenes and scripted scenes.
  - No doubled depth-of-field edges at render scale 300 %.
  - Fades, loading screens and the item notice cover the screen to the last pixel above 720p.
  - The near plane follows close cameras, so York is no longer cut at the save phone or in doorways.
- **The game's own Xbox pad icons** instead of the mod's drawing (unpacked from the game's `BTNWIDE.XPC`).
- **Screenshots**: Shift+F11 without the HUD, and "with every filter" in photo mode.
- **Mouse**: sensitivity 25–400 % that really turns faster, and inversion per axis.

Known issues: a light strip along some wall corners with HBAO, the X on the pause map drifts while the map pans, some rare scenes use another tone-map shader where the Xbox 360 look is not applied yet (the mod saves it as `UltimateFix\composite_*.bin` for support).

## What's new in 0.7.0

- **Mod manager** (F10 → Mods): every folder in `UltimateFix\mods\` is a mod; switch them on and off and set their order. A mod can carry a translation (`text\`: `mes_all.json` and `glyphmap.json` of the SWERY Localization Tool), textures (`textures\<hash>.dds`, hashes from `[Debug] DumpTextures=1`), or any game file by its name right in the mod folder (`fontwide.xpc`, `mes_all.mes`, `FONTWIDE.DDS` for the picture inside an XPC). Its name, author and version go in `mod.txt` (`Name: …`, `Author: …`, `Version: …`, `Description: …`).
- **Far texture flicker fixed**: the near plane of the play camera (20.0 instead of 1.0), mipmaps built for textures that have none, steadier far shadows.
- **HBAO**: horizon-based ambient occlusion with a depth-aware blur, worked out at up to 1080 rows on large render scales; **SMAA**; **Xbox 360 look**.
- **High FPS**: physics and the game's other timers at 120–180 FPS; the FPS is unlocked by default, the 60 limit stays on 61–139 Hz screens.
- **Camera**: field of view in play, Xbox 360 quick turn, mouse sensitivity (25–400 %) and inversion per axis.
- **Story page** (episode, chapter, side quests, where to go next by name) and **Residents page** (every resident's timetable, rooms and actions named).
- **Waypoint** as the game's own objective: its beacon over the place, arrows on the minimap edge; shown only in its own area.
- **Photo mode**: 13 filters, temperature, tint, sepia, fade, grain, chromatic aberration, letterbox, four presets of your own.
- **Stability**: no endless hang on an angle that is not a number, XAudio2 kept in memory, the x87 precision of Direct3D 9, a clear message when the graphics device cannot be created.
- **Saves**: 60 backups, each named by episode, chapter and play time.
- A start card that the settings are on **F10**; shorter menu labels; draw distance sliders stop where more adds nothing.

Known issues of 0.7.0, see 0.7.1 above for what is fixed.

