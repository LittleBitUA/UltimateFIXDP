# 05. Graphics fixes

**Summary.** This document describes every graphics change UltimateFIXDP makes to *Deadly Premonition: The Director's Cut* (Steam, `DP.exe` 1.01b, 32-bit, image base 0x400000): what the player saw, what the cause is in the game's code or data, what the mod does about it, where the code is, and whether the result was ever seen in the running game. The mod is one proxy DLL; it changes the game by patching call sites and operands in `DP.exe` and by replacing slots in the Direct3D 9 device's virtual table. Every fix comes from static reverse engineering and from comparison with the Xbox 360 original. The author cannot run the game; a tester does, so each section ends with an honest status. Two long sections (river water, prologue smoke) tell the whole investigation, dead ends and the mod's own mistakes included.

## Contents

1. [Background: the frame and how the mod reaches it](#1-background-the-frame-and-how-the-mod-reaches-it)
2. [Output resolution and the sharp 2D layer](#2-output-resolution-and-the-sharp-2d-layer)
3. [Internal resolution (supersampling)](#3-internal-resolution-supersampling)
4. [Blur, bloom and depth-of-field size](#4-blur-bloom-and-depth-of-field-size)
5. [Half-pixel offset of the 2D layer](#5-half-pixel-offset-of-the-2d-layer)
6. [Fullscreen edge fix](#6-fullscreen-edge-fix)
7. [Near plane and far-texture flicker](#7-near-plane-and-far-texture-flicker)
8. [Shadows](#8-shadows)
9. [Anisotropic filtering](#9-anisotropic-filtering)
10. [Ambient occlusion (SSAO and HBAO)](#10-ambient-occlusion-ssao-and-hbao)
11. [Antialiasing (FXAA-like and SMAA)](#11-antialiasing-fxaa-like-and-smaa)
12. [Sharpening (unsharp mask and RCAS)](#12-sharpening-unsharp-mask-and-rcas)
13. [The Xbox 360 look](#13-the-xbox-360-look)
14. [Filters under the HUD](#14-filters-under-the-hud)
15. [River water](#15-river-water)
16. [The prologue smoke](#16-the-prologue-smoke)
17. [Texture replacement by hash](#17-texture-replacement-by-hash)
18. [Mipmaps for textures without them](#18-mipmaps-for-textures-without-them)
19. [Device Reset](#19-device-reset)
20. [Icon atlases for gamepads](#20-icon-atlases-for-gamepads)
21. [Smaller items: draw distance, reflection bias, the objective's light pillar](#21-smaller-items-draw-distance-reflection-bias-the-objectives-light-pillar)
22. [Reports that were not a port defect, and one that is the mod's](#22-reports-that-were-not-a-port-defect-and-one-that-is-the-mods)
23. [Debug tools used in these investigations](#23-debug-tools-used-in-these-investigations)
24. [Sources in the code](#24-sources-in-the-code)

Status wording used below, exactly one of:

- **confirmed in the game by the tester**
- **confirmed only in the one-player mirror test** (multiplayer only; not used in this document)
- **not confirmed in the game**

A feature is "confirmed" only when the tester said so. "Not confirmed" does not mean broken; it means nobody reported seeing it work.

---

## 1. Background: the frame and how the mod reaches it

**How the game draws a frame.** The renderer is a "light pre-pass" deferred renderer (a renderer that first writes depth and normals of the scene into a *G-buffer*, then accumulates lights in screen space, then draws the materials). In order:

1. Shadow maps: three sun cascades of 1024x1024 with 16-bit depth (a *cascade* is one shadow map covering one distance band from the camera), and 512x512 maps for single objects.
2. The G-buffer pass (depth and normal), drawn by FUN_006D69E0.
3. The light buffer: full-screen quads, 16 lights per quad (FUN_006DC930).
4. The material pass and translucent draws (FUN_006D6E70; its mesh draw returns to 0x6D7B53, an address that appears many times below).
5. Post-processing (FUN_006E9460): bloom, depth of field (DoF, the blur of what is out of focus).
6. The final composite (FUN_006E9F60): one full-screen quad that tone-maps the HDR scene (high dynamic range, a 16-bit float buffer) into the 8-bit back buffer.
7. The 2D layer: interface, text, fades, drawn in "logical" 1280x720 pixels.
8. Present.

The scene buffers are created once at start-up by FUN_006D1610 (scene) and FUN_006E8930 (post-processing). Both size everything from two float globals, the logical width at 0x01480974 and the logical height at 0x01480970, which hold 1280 and 720. The device pointer is at 0x01480984.

**How the mod reaches it.** Three mechanisms, all in the same DLL:

- *Call-site patches.* A `call rel32` in `DP.exe` is redirected to a function or a small generated stub of the mod. Every site is described in `src/sites.h` with its address and expected bytes; nothing is patched unless the bytes match 1.01b (`BytesMatch`), and `make test` checks every site against the real executable.
- *Operand and literal patches.* An immediate (`push 8`) or the address operand of an `fld` is rewritten.
- *Device vtable slots.* `Direct3DCreate9` is intercepted through the import table; the device's `CreateTexture`, `SetPixelShader`, `SetPixelShaderConstantF`, `SetVertexShaderConstantF`, `SetTexture` and a few other slots are replaced (`src/d3d/trace.cpp`). The texture loader is hooked at the D3DX import `D3DXCreateTextureFromFileInMemoryEx`.

The mod's own passes (ambient occlusion, antialiasing, sharpening, the menu) save the whole device state in a state block and restore it, so the game never notices them.

**What a state block does not put back (0.8.33).** A freshly made `D3DSBT_ALL` block, when applied, leaves the upper shader constants changed: in a player's log for issue #33 the first changed vertex constant was c128 and the first changed pixel constant c129, on every pass, and the fog parameter c252 read zero. The game writes several of those once for a whole pass. c254 (`g_vOffset2D`, section 2) is written when a target is bound and when the HUD begins, not per quad, and the 2D vertex shader computes the position as `(pixel - c254.xy) / c254.zw`: with c254 zero a quad is nowhere on the screen. That is how `[Experimental] SceneFloor` (0.8.19) made the game's videos black: its pass runs in front of the composite with a block of its own, and the video is the next 2D quad after the composite, drawn (call at 0x4016FC) before the HUD state at 0x401733 writes c254 again; the logo and the texts after it were drawn as usual, which is what the author's frame capture shows. So since 0.8.33 every pass reads vertex c0..c255 and pixel c0..c223 before it starts and writes them back after the block is applied (`RestoreConstants` in `src/ui/overlay.cpp`), past the mod's own hooks on the setters (`RawSetVsConstF`, `RawSetPsConstF`: the hooks rewrite the shadow map size and the half-pixel offset on the way in, and a value read back from the device has been through them already). The first 2000 passes of each kind (a block of the pass's own, the reused block) also compare and say in the log what the block left changed. Read from the capture and the code; not yet seen fixed in the game.

---

## 2. Output resolution and the sharp 2D layer

**Symptom.** The game always renders into a 1280x720 back buffer. On a larger monitor the finished picture is stretched, so both the 3D scene and the interface are blurred.

**Cause.** The 2D layer is authored in logical 1280x720 pixels. FUN_0044AD00 turns the current logical rectangle `(x, y, w, h)` into the vertex-shader constant c254 = `{x + w/2, y + h/2, w/2, h/2}`, and the 2D vertex shader maps a pixel to clip space as `(px - c254.xy) / c254.zw`. So the 2D layer fills any viewport, but only while the logical rectangle stays 1280x720. The logical rectangle is the same pair of globals the scene code reads, and the literals 1280 and 720 are read in about 110 places of the code. Simply making the globals larger would shrink the interface to `1280 / W` of the width and break many other things.

**Fix.** The back buffer gets the real output size, and two states are kept apart:

- **H state** (2D, composite, fades): the real Direct3D viewport is the whole `outW x outH` back buffer, the logical rectangle stays 1280x720, so c254 is unchanged and the 2D layer is rasterised at the output resolution.
- **S state** (scene): untouched; its size belongs to the render-scale module (section 3).

This is done without a Direct3D wrapper, by sixteen patches, all or nothing:

| What | Address | Change |
|---|---|---|
| Back buffer size in the device parameters | 0x6CC55A | jump to a thunk that writes `outW`, `outH` (windowed path only; fullscreen flag at 0x0148BBC0, Reset parameters at 0x0148BB70) |
| Final depth buffer height / width | 0x6D1EBC, 0x6D1EC1 | `push` literals 720 / 1280 replaced; the buffer must be at least as large as the scene buffer it is paired with |
| Frame begin (two branches) | 0x6CC7E9, 0x6CC8C0 | call FUN_005B49E0, then set the H state |
| Viewport restore after a render-target pop | 0x6CCC0F | back on the back buffer: H state |
| HUD start | 0x401733 | stub that sets the H state |
| Explicit 2D viewports (FUN_0044ADA0) | 0x44A0FF, 0x5F6972, 0x600CF4 | logical rectangle scaled to output pixels while the back buffer is the target |
| Viewport reset (FUN_005F8430) | 0x5F7304, 0x601B47 | H state on the back buffer |
| Map screen, four direct `SetViewport` loads | 0x65A1C3, 0x65D378, 0x65DD98, 0x65DEE0 | `mov reg, [reg+0BCh]` becomes `mov reg, imm32` pointing at a scaling `SetViewport` of the mod |

The output is always 16:9 (`height = width * 9 / 16`): the 2D layer scales every coordinate by the width ratio and the game's projection stays 16:9, so another height would stretch the picture. `OutputHeight` is ignored and the log says so. Accepted widths are 640 to 8192; a value wider than the monitor is cut for that run.

Presentation is in `display.cpp`. The game's single `Present` call at 0x6CC9F5 is always replaced by the mod's function. With `Borderless=1` the window becomes a borderless popup over the monitor. A back buffer that already has the window's size is presented as it is; any other size is copied with `StretchRect` (bilinear) into an extra swap chain attached to a child window, keeping 16:9 with black bars. If anything about the extra chain fails, the child window is hidden and the game's own `Present` is used.

An honest limit: the interface textures are atlases drawn for 720p. Geometry, glyph edges and positions become sharp, but the bitmaps are filtered once at the output resolution; truly native text would need new textures.

**Code.** `src/modules/output_resolution.cpp`, `src/modules/display.cpp`, sites `kOut*` in `src/sites.h`. Settings: `[Graphics] OutputWidth`, `[Display] Borderless`, `ScaleToWindow`.

**Status.** confirmed in the game by the tester (output resolution, borderless window and scaling).

---

## 3. Internal resolution (supersampling)

**Goal.** Draw the 3D scene with more pixels than the screen has and let the game average them down. This is *supersampling*: at 200 % each screen pixel is the average of 2x2 scene pixels, which removes most stair-stepping and shimmer.

**How the game does it.** Every scene buffer is created once, by FUN_006D1610 and FUN_006E8930, from the logical width and height. After that each buffer remembers its own size: when a target is bound (FUN_006B5DE0, about 50 call sites) the viewport, c254 and the pixel-size shader constants are derived from the bound buffer itself. This is the opposite of what DPfix has to do: DPfix enlarges targets at the Direct3D boundary and then repairs, by heuristics on size and value, the shader constants the game computed from 1280x720.

**Fix.** The two start-up calls (0x401902 to FUN_006D1610 and 0x401913 to FUN_006E8930) go through thunks that make the logical globals larger only while those two functions run and put 1280x720 back afterwards. Bigger buffers then exist everywhere they matter, and the game's own code keeps viewports and pixel constants right. The game's final pass downsamples the scene into the back buffer; the 2D layer is drawn on top at back-buffer size.

`RenderScale` is a percent of the output resolution when section 2 is active, otherwise of 1280x720. It is never below 100 and the scene is never wider than 7680 pixels (the log names the limit when it applies).

**Buffers that must grow with the scene.**

- *The final depth buffer* (0x6D1EBC / 0x6D1EC1): sized by `output_resolution.cpp` to the larger of scene and output. If it is smaller than the scene buffer, clearing depth in the HUD phase does nothing.
- *Blur and bloom storage.* Two pairs of buffers are sized by literals, not by the logical resolution: `push 504 / push 896` at 0x6E8A72 / 0x6E8A77 and `push 252 / push 448` at 0x6E8A97 / 0x6E8A9C. `ScalePostBuffers=1` multiplies them by scene width / 1280. It is off by default; section 4 and the smooth upscaling of section 13 cover the default case.
- *Shadow maps* do not follow the scene; they have their own setting (section 8).
- *The mod's ambient occlusion* is computed on at most 1080 rows (section 10).

**Memory.** The game is 32-bit. A tester's log showed 647 MB free and a largest free block of 255 MB after a minute at 200 % without the large-address flag; with `AutoLargeAddress` (the mod sets the 4 GB flag on a copy of `DP.exe` for the next start) the log showed 3130 MB free.

**What is not possible.** Real DLSS, DLAA or XeSS: the SDKs are 64-bit only, the game is 32-bit and has no per-object motion vectors. 200 % render scale is 4x supersampling, which is the same class of quality at a higher cost.

**Code.** `src/modules/render_scale.cpp` (`InstallRenderScale`, `RenderScalePercent`), sites `kSiteSceneInitCall`, `kSitePostInitCall`, `kSiteStorage*`.

**Status.** confirmed in the game by the tester (`RenderScale`). `ScalePostBuffers=1` has no separate confirmation on record.

### 3.1 Changed while the game runs

**Goal.** `RenderScale`, `ScalePostBuffers`, `KeepBlurLook`, `ShadowScale` and `ShadowPrecision` take effect at once in the F10 menu, without a restart.

**What the game offers.** FUN_006B5AD0 makes a drawing buffer from a 20h-byte target object. Called again on the same object it lets the old texture and its cached surface go, takes the old entry off the list the game restores after a lost device (0x148BBD8, entries of 18h bytes), makes the new texture, lists it and stores the new size at +0Ch / +0Eh. Whoever draws asks the object for its texture and size each time, so nothing of an old buffer survives a frame. Right after each frame the main loop calls FUN_004011B0 (from 0x700C22), whose dead branch would resize the scene through FUN_006D2290: a remainder of the console version, whose flag the PC game never sets to 1.

**What the mod does.** The call at 0x700C22 goes through the mod. When a setting has stood still for 0.3 s and the device is ready, every buffer whose size differs from what the settings ask for is made again: 34 known buffers (19 of the scene object at [0xBD7670], 15 of the post-processing object at [0xBD7790]; the table is `src/livebuf.h`). No device Reset is involved. New render targets are filled with black, so the one frame that might show them does not show leftovers of video memory.

- *The table is checked first.* Once, before anything is touched, each of the 34 objects must exist and have the size and use the table gives for the settings of the start. If one differs, the mod leaves all of them alone and the menu says "after a restart" as before.
- *Blur tables.* The game keeps three gaussian tables until their strength changes and does not know of a new buffer size (a flag at 0x1490C28, strengths at 0x1490D3C and 0x1490CD4). They are marked stale after every change.
- *Not enough video memory.* Everything goes back to the sizes that worked, the settings and the ini too, and the player is told. A buffer that could not be made stays on the game's Reset list, because the game looks entries up by the texture, and there is none: the mod takes it off with a stand-in, otherwise a later Alt+Tab would make it twice.
- *A device lost at that moment* refuses every buffer. The new sizes are listed all the same, and the game makes them after its Reset.

The output resolution (section 2) still needs a restart: it changes the back buffer, which Direct3D 9 only does in a Reset, and the window with it.

**Code.** `src/modules/live_buffers.cpp`, `src/livebuf.h`; sites `kSiteFrameTailCall`, `kSiteTargetMake`, `kSiteTargetUnlist`. Seven settings that are a few bytes of code (`ItemTimersByTime`, `EventSoundFade`, `MoreTickCounters`, `QteFix`, `FasterLoading`, `AimTolerance`, `LockOnAim`) are switched from the same place by `src/modules/live_options.cpp`, which puts the game's own bytes back when one is turned off.

**Checked outside the game.** `tests/test_livebuf.cpp` (the table) and `tools/live_buffers_check.py`: the game's own start-up code runs in an x86 emulator against a make-believe Direct3D device that counts every texture and reference, then the mod's code changes the settings. After a change to 150 % all buffers have the sizes the game's own start gives at 150 %; 13 shortages of memory at different points all ended in the previous state.

**Status.** not seen in the game yet.

---

## 4. Blur, bloom and depth-of-field size

**Symptom.** With a larger scene the game's blur, bloom (the glow around bright things) and depth of field become smaller on the screen than they were at 720p. At very large scales the depth of field showed doubled edges.

**Cause.** FUN_006EA470`(table, width, height, taps, sigma)` builds the gaussian sample offsets as `tap / buffer size` in UV units. A buffer twice as wide halves the blur on the screen. The number of taps is fixed in the pixel shaders.

**Fix.** With `KeepBlurLook=1` the six calls of FUN_006EA470 (0x6E99D2, 0x6E9A00, 0x6E9C15, 0x6E9C40, 0x6EA6C3, 0x6EA6ED) go through a hook that divides the size by `scene width / 1280`, which gives back the 720p offsets. Storage buffers left at their original size are skipped.

The mod's own mistake, fixed in 0.7.1: the first version compensated without a limit. At 300 % of a 1920 output the scale is 4.5, the fixed taps sat 4.5 texels apart, and the "blur" became a few shifted copies of the picture: the doubled depth-of-field edges. The compensation now stops at twice the spacing, where bilinear filtering of each tap still covers the gaps. On a very large scene the blur is a little narrower than at 1280, never doubled.

**Code.** `src/modules/blur_look.cpp`, sites `kGaussCalls`. Off by default (`KeepBlurLook=0`), changes at once (section 3.1).

**Status.** not confirmed in the game (no explicit confirmation on record for the option or for the 2x cap).

---

## 5. Half-pixel offset of the 2D layer

**Symptom.** With the 2D layer drawn at the real output resolution, icons showed a thin strip of the neighbouring icon of their atlas.

**Cause.** In Direct3D 9 pixel centres and texel centres are half a unit apart, so 2D code shifts its quads by half a pixel. The game hands its 2D vertex shader that offset in c0 = `{x, y, 0, 0}`, computed for 1280x720. At a larger viewport the offset is no longer half a pixel, and sprites sample across the cell border.

**Fix.** The `SetVertexShaderConstantF` slot is hooked. A one-register write to c0 with zero z and w, made while the current viewport is the whole output, is replaced by `{0.5 / vpW, 0.5 / vpH, 0, 0}`. The setting is read on every call, so the menu switches it at once in both directions.

**Code.** `H_SetVsConstF` in `src/d3d/trace.cpp`. Setting: `[Graphics] FixPixelOffset=1`.

**Status.** not confirmed in the game as a separate item (the output resolution it belongs to is confirmed; nobody reported on the switch itself).

---

## 6. Fullscreen edge fix

**Symptom.** Above 1280x720, fades, loading screens and the item notice left a one-pixel strip uncovered at the right and the bottom of the screen.

**Cause.** FUN_006E3360 (thiscall; the rectangle `{x0, y0, x1, y1}`, or 0 for the whole 2D layer, is the first stack argument; `ret 14h`) moves every corner of a full-screen quad half a unit left and up. Units are 1280x720, so on a 4K back buffer half a unit is 1.5 pixels. The defect and its three callers were found by ZachFix (its issue 10): 0x44A119 and 0x44ACC0 (the fade manager) and 0x61BF43 (the item notice).

**Fix.** The three calls go through a stub. When the rectangle is the whole layer (given as 0 with the logical size 1280x720, or given as `0, 0, 1280, 720`), it is replaced by `0, 0, 1281, 721`. What lies beyond the screen is clipped. Other rectangles pass unchanged. Active only when the output is wider than 1280.

**Code.** `FullQuadStub`, `ApplyEdgeFix` in `src/modules/graphics_tweaks.cpp`; sites `kSiteFullQuad`. Setting: `[Graphics] FullscreenEdgeFix=1`.

**Status.** not confirmed in the game (no explicit confirmation on record).

---

## 7. Near plane and far-texture flicker

**Symptom.** Far away, surfaces that lie on each other (road markings, roofs, decals) flicker as the camera moves. Players called it "flickering far textures".

**Cause.** The *near plane* is the distance at which the camera starts drawing. A depth buffer spends most of its precision close to the near plane, so a very small near distance leaves almost nothing for the distance. The game writes 1.0 (about 10 cm) into the play camera every frame (at 0x5D361A; the value is the float at render camera 0xBD9648 + 64h). With a 24-bit depth buffer and far planes up to 200000 units, two far surfaces a few units apart get the same depth value and fight (*z-fighting*).

**Fix.** Before the render camera is built (the call at 0x401BD1 to FUN_006B62E0) the mod raises the near plane to `NearPlane / 10`, 20.0 by default, and puts the game's value back after the frame. Guards:

- never farther than 30 % of the distance from the camera to the point it looks at, so close cameras (the save phone, a wall behind the player, running through a door) pull the plane in and nothing near the camera is cut;
- never in cutscenes (event cameras set their own plane) and never in the free camera, which flies close to things on purpose;
- only when the game's value is sane (above 0, at most 50) and the wanted one is larger;
- **never indoors (since 0.7.20).** When the value at CGame+0x834FE0 is not 0 (0 is the town), the game's own plane is used. Twenty units are about two metres: in a room or a corridor a wall beside the camera fell inside the raised plane and was cut open, which players saw as a hole in the wall ([#4](https://github.com/LittleBitUA/UltimateFIXDP/issues/4), section 22). Rooms are small, so the depth precision the raised plane buys is not needed there. Outdoors the plane stays raised, so a wall right beside the camera there can still be cut.

History: the default of the first test builds was 3.0; the tester then reported that at 20.0 the far textures do not flicker, and 20.0 became the default. An old ini that still holds 30 (tenths) is migrated once. The 30 % guard was added after the first builds cut the player model at the save phone and in doorways.

Two more changes of 0.7.0 belong to the same complaint: mipmaps for textures without them (section 18) and the shadow bias (section 8.3).

**York close to the camera (0.8.18).** The limit of 30 % of the way to the point the camera looks at does not help when the camera looks past York at something far: at the fishing spot a player saw York's face sliced open. The same 30 % now also applies to the distance from the camera to York himself (the nearest point between his feet and 20 units above them, `PlayerPlace`). Not confirmed in the game.

**On foot (0.8.19).** The reporter of #4 confirmed the indoor rule and showed the same hole outdoors: York beside the diner's wall, the wall next to the camera cut open. A wall that runs along the view at a distance L to the side of the camera is cut as soon as the near plane is farther than about L divided by the tangent of half the horizontal view angle, which is a little under L at 16:9. York walks along walls a few units away, so no plane much above 2 or 3 units is safe on foot, whatever the distance to York. While York is on foot (his state at player+654h is not 87h or 88h, the two driving states) the plane is therefore at most `NearPlaneOnFoot / 10`, 2.5 by default; `NearPlane` itself counts behind the wheel, where the camera sits far back over the road and the long views that flicker are. The price is depth precision on foot: 2.5 times the game's instead of up to 20 times. Not confirmed in the game.

**Code.** `GameNearBeforeBuild` in `src/modules/freecam.cpp`; site `kSiteCameraCall`. Settings: `[Graphics] NearPlane=200` and `NearPlaneOnFoot=25` (tenths, 10..200), change at once.

**Status.** confirmed in the game by the tester (the flicker is gone at 20.0). The 30 % guard has no separate confirmation on record. The indoor rule of 0.7.20 is not confirmed in the game: the reporter of #4 has not answered yet.

A near plane that follows the nearest geometry from the depth buffer, and reversed depth, were considered after the comparison with the Xbox 360 and not built ([09, section 13.1](09-xbox-360-comparison.md#131-the-near-plane-and-depth-precision)).

---

## 8. Shadows

### 8.1 Shadow precision

**Symptom.** Banding (visible steps) on shadow edges.

**Cause.** The shadow passes use 16-bit depth buffers (D3DFMT_D16).

**Fix.** In the `CreateTexture` hook, a square depth-stencil texture of 512 or more in the default pool asked for as D16 is created as 32-bit float (D3DFMT_D32F_LOCKABLE) instead. If the device refuses, the original format is used; one log line says which happened. DPfix and ZachFix do the same.

**Code.** `H_CreateTexture` in `src/d3d/trace.cpp`. Setting: `[Graphics] ShadowPrecision=1`, changes at once (section 3.1).

**Status.** not confirmed in the game (no explicit confirmation on record).

### 8.2 Shadow map size

**Goal.** Sharper shadows.

**How the game does it.** FUN_006D1610 creates the shadow buffers with twelve `push` literals (four of 200h and eight of 400h: the widths and heights of the 512 and 1024 maps), at 0x6D1E02 to 0x6D1F7B. Viewports come from the buffer itself, but the receiver pixel shader gets the map size separately, as c0 = `{512 or 1024, 0, 0, 0}` (`g_fTexsize`), to place its filter taps.

**What the mod does.** The literals are multiplied by `ShadowScale / 100` (up to 400 %). The `SetPixelShaderConstantF` slot is hooked so that a write of exactly `{512.0, 0, 0, 0}` or `{1024.0, 0, 0, 0}` to c0 becomes the enlarged size; otherwise the filter steps would no longer match the texels.

**Code.** `InstallShadowScale` in `src/modules/render_scale.cpp`, `H_SetPsConstF` in `src/d3d/trace.cpp`, table `kShadowSites`. Setting: `[Graphics] ShadowScale=100`, changes at once (section 3.1).

**Status.** not confirmed in the game (no explicit confirmation on record).

### 8.3 Cascade bias

**Symptom.** Shadow stripes crawl over far ground as the camera moves.

**Cause.** *Depth bias* pushes the shadow map a little away from the light so that a surface does not shadow itself. The sun's three cascades cover 1 to 50, 50 to 200 and 200 to 1000 units outdoors (distances in FUN_007334C0). The bias table at 0x00A00148 holds a `{constant, slope}` pair per cascade, and the game gives all three the same 2e-5 / 2.0, about one step of D16. In the far cascades one texel covers most of a world unit, and that bias is too small.

**Fix.** The table is in writable data, so it is rewritten in place: the middle cascade gets 6e-5 / 2.5, the far one 1.5e-4 / 3.0; the near one stays. The original 24 bytes are checked first.

**Code.** `ApplyShadowBias` in `src/modules/graphics_tweaks.cpp`. Setting: `[Graphics] ShadowBiasFix=1`, changes at once.

**Status.** not confirmed in the game as a separate item (the far-flicker complaint it was built for is confirmed gone, section 7).

### 8.4 Far shadow filter

**Symptom.** Far sun shadows (from about 200 units out) have hard, stair-stepped edges that crawl.

**Cause.** The 24 sun shadow receiver shaders (`ps_3_0` shaders whose constant table names `g_vCascade` and `g_tDepth2`: 12 plain ones from 0xA17B74 and 12 with a spot light from 0xA1E48C) read the two near cascades (samplers s4, s5) with four projected taps half a texel apart and average them, but the far cascade (s6) with one tap. Averaging several taps is *percentage-closer filtering*; the far cascade simply has none.

**Fix.** A copy of each shader gets the single far fetch replaced by the near cascades' own four taps. The patch is done on the bytecode tokens, with no HLSL round trip: a `def c31, 0.5, -0.5, 0.25, 0` is inserted, three temp registers above the highest used are taken, four `add` / `texldp` pairs sample s6 and the average is written to the register the shader reads. The pattern must match exactly (one projected tap on s6, four on s4 and s5, the fetch outside flow control, c31 unused); a shader that differs in any point is kept as the game's. The game always keeps its own shader object: the copy is bound in `SetPixelShader` while the option is on, so the menu toggles it at once.

The patch was checked offline on all 24 shaders of `DP.exe` 1.01b (`tests/test_farshadow.cpp`): every one matches. It is not a console feature.

**Code.** `src/farshadow.h` (`PatchFarCascade`), the `SetPixelShader` and shader-creation hooks in `src/d3d/trace.cpp`. Setting: `[Graphics] FarShadowFilter=1`.

**Status.** not confirmed in the game (one of the 0.7.8 options shipped without confirmation).

### 8.5 Experimental: the far end of the sun shadow, and the reach of lamp light

Two settings of 0.8.1 touch lighting distances. Both came out of the comparison with the Xbox 360 code, both are operand redirects that start with the game's own numbers, and neither has been run in the game. They are described with their addresses in document 09 and only named here:

- `[Experimental] SunShadowDistance=1000` (up to 3000): the distance at which the sun shadow ends, 1000 units in the game. Far objects change brightness as they cross that line ([#21](https://github.com/LittleBitUA/UltimateFIXDP/issues/21)); the mod's longer draw distance for doors and booths (section 21) makes more objects cross it. [09, section 8](09-xbox-360-comparison.md#8-the-far-end-of-the-sun-shadow).
- `[Graphics] LampLightDistance=200` (100 is the game, up to 400 %; out of the Experimental section since 0.8.4, confirmed by the reporter): the camera distance at which the light of lamps fades out, 200 units in the town and 140 elsewhere ([#26](https://github.com/LittleBitUA/UltimateFIXDP/issues/26)). [09, section 6](09-xbox-360-comparison.md#6-lamp-light-fade).

**Status.** not confirmed in the game.

### 8.6 Experimental: steady cascades (issue #39)

**Symptom.** The edges of sun shadows crawl and "dance" while the camera moves or turns ([#39](https://github.com/LittleBitUA/UltimateFIXDP/issues/39)). The game alone does it too; the reporter's own comparison shows that.

**Cause.** The sun shadow pass (`FUN_006D9480`, once a frame) calls `FUN_007334C0` at `0x6D95BC` for the three cascades. For each cascade that function copies the camera's view and projection, rewrites the projection's near and far to the cascade's slice of the view (`[2][2] = f / (f - n)`, `[3][2] = -n f / (f - n)`, `0x7335D0`..`0x7335FB`) and calls one of two fits, which turn the two copies into the light's matrices. Which one is decided by the scene's shadow mode (the dword at scene+6708h), and the mode is bit 1 of the game's flags at CGame+8C5ECh (`FUN_004508D0`, copied at `0x5D3123`), which 29 stage set-ups switch on (`or [..], 8006h`, from `0x41C8B4` on; the ones read load stage 0Dh). They are taken here to be the open world's, and the project owner's log agrees (below):

| | the open world (mode 1) | the other stages (mode 0) |
|---|---|---|
| slices of the view | 1..100, 100..300, 300..1000 | 1..50, 50..200, 200..1000 |
| the fit | `FUN_007336B0`, called at `0x73365D` | `FUN_00735220`, called at `0x733639` |
| method | a trapezoid map: the light's orthographic view of the slice, then a flat projective map that stretches the slice's trapezoid over the whole texture | a perspective warp along the view (light-space perspective shadow maps) and a box round the slice |
| first matrix on return | the light's whole view-projection (depth 0..1 along the light, w = 1) | the light's view |
| second matrix on return | the trapezoid map (x, y and w only) | the warp times an orthographic projection |
| depth margin towards the sun | 2000 units (`0x777074`) | about the slice's own depth |
| bias | a pair handed to the shaders (1.00025 and 1.2e-4 for the nearest cascade) | render states (2e-5 and a slope scale of 2) |

Both fits take the light's axes from the camera's direction and refit from nothing every frame, and neither has a rounding instruction. So the map turns with the camera, changes its size with the direction of the view, and no texel stays on the same spot of the ground from one frame to the next: every shadow edge is sampled anew each frame, which is the crawl.

Everything else follows from the two matrices: the game multiplies them itself right after the call (`0x73367D`) and takes the cascade's planes for the caster test, the casters' matrix and the receivers' matrices from the product; in the open world the depth that is stored and compared comes from the first matrix alone. The texel size the receivers use comes from the target, the split distances and the bias from literals and a table.

**How this was established.** The two fits were run outside the game (the executable's own code, with the five D3DX calls they make done by the test script) on a camera turned three ways and all slices. Both return a product of the same handedness (so the casters' face culling is the same in both and in the mod's fit); the open world's first matrix has w = 1 and a depth that grows along the light, with the slice's corners between 0.14 and 0.51 of the range. The first version of this option hooked only the mode 0 call on the assumption that it was the outdoor one; the project owner's log of that build shows the option switched on in the town and not one call of the hook, which is how the assumption was found wrong.

**Fix.** `[Experimental] StableShadows=1`. Both calls go through the mod (`CascadeFitHook`, `CascadeFitWorldHook`); with the option on they fill the two matrices with the mod's own fit (`ShadowFit` in `src/shadow_fit.h`) and return:

- the slice is read back from the projection it was given (near, far, the two tangents) and wrapped in the smallest sphere with its centre on the view axis. A sphere's size does not depend on where the camera looks, so the map covers the same square of ground while the camera turns;
- the light's axes come from the world: Z along the light, X across the world's up axis (across its X axis when the sun is within 8 degrees of overhead), Y the third. They do not depend on the camera at all;
- the map is a square of the sphere's diameter plus one texel on each side, and its centre is rounded to a whole texel. The offset written into the projection is a whole multiple of 2 / size, which a float holds exactly;
- the depth runs from `StableShadowsPad` units (2000, the game's own margin in the open world) in front of the sphere, towards the sun, to as many behind it;
- in the open world the pair handed back is that view times that projection, and the identity in place of the trapezoid map (`ShadowFitWhole`); in the other stages the view and the projection as they are.

The map's side is 1024 texels times `ShadowScale`. With the option off, and whenever the input is not what the arithmetic expects (a projection that is not a perspective one or has its centre more than a quarter of the screen off the middle, a scaled view matrix, a number that is not finite), the game's own fit runs as before, and the log says so for the first three times with the reason's number (`kShadowFit...` in `src/shadow_fit.h`) and the call's matrices. The calls are always redirected, so the option changes at once and the two fits can be compared on the same shadow.

**The game's camera is mirrored, and 0.8.34 did nothing because of it.** The camera's matrices are built by `FUN_006B62E0`: `D3DXMatrixLookAtLH` for the view, `D3DXMatrixPerspectiveFovLH` for the projection (near from the camera, far 200000 from the float at `0x826914`), and then, when its second argument is not zero, the projection's first element is multiplied by -1.0 (the double at `0x7749D0`, `0x6B63DE`..`0x6B63F6`). The main view passes 1 there (`0x401BC2`, `0x5584C0`), so in play the horizontal scale of the projection is negative: the picture is a mirror of the world. The result is copied to the renderer's block at `0x14811B8` (view, projection at +40h, their product at +80h), which is what the sun shadow pass hands to the fits. The fit of 0.8.34 asked for a positive scale and turned every call of the real game down, so the game's own fit ran every time and the option changed nothing; the reporter of #39 saw exactly that ("did nothing at all"). The test camera outside the game had a positive scale, which is why the check there passed. From 0.8.35 only the size of the scale is used: the slice is the same solid whichever way the picture is mirrored. The game's two fits were run again outside the game with the mirrored projection: they return the same matrices to the last digit as with the plain one, so the handedness the mod's fit was matched to holds.

**Checked outside the game.** `tests/test_shadow_fit.cpp` moves and turns a camera for 600 frames per slice (the six above) and map size (1024, 2048, 4096) and repeats the game's own steps in single precision (the two matrices multiplied, the eye's translation in front, a point relative to the eye): the slice's corners are never outside the map (0 of 86,400), a fixed point of the world moves in the map by whole texels to within 0.0098 of a texel, and a slice's radius does not change with the camera. For a 45 degree view at 16:9 the radii in the open world are 85.6, 253.5 and 845 units, so one texel of a 1024 map is 0.17, 0.50 and 1.65 units on the ground (a quarter of that at `ShadowScale=400`). The same test gives the fit the game's mirrored projection for all six slices: the matrices are the same to the last bit as with the plain one, the slice's corners lie inside the map, and each reason of a refusal is told apart.

**What it costs and what is not known.**

- The game's trapezoid spends most of a map close to the camera; an even grid makes the nearest shadows softer at the same map size. `ShadowScale` gives the texels back.
- The bias was tuned for the game's own depth range. The mod's range (twice the radius plus twice the margin) is of the same order in the open world (about 4200 to 5700 units against the game's 4100 to 5400 in the test runs), so the same bias means about the same distance; in the other stages it is many times the game's 170 to 2400, where the bias is small to begin with (2e-5 of the range). Stripes on lit surfaces or a shadow standing off its caster would be tuned with `StableShadowsPad`.
- The grid still re-forms when the field of view changes (aiming) and when the sun's direction changes.
- The list of casters is built from the camera's view earlier in the frame (`0x6D5CAF`), so an object off the screen still loses its shadow; this option does not change that.
- `FUN_006E1420` (tested at `0x6D95CB`) can skip the redrawing of the maps for a frame while the receivers get new matrices. What sets its flag was not read.
- The planes of the cascades are also kept at scene+5F88h and handed on in mode 1 (`0x6D2E8D`); who reads them there was not followed. They come from the same product, so they describe the mod's map.

**Code.** `src/shadow_fit.h`, the two hooks and their install in `src/modules/experimental.cpp`, `kSiteCascadeFitCall` and `kSiteCascadeFitCallWorld` in `src/sites.h`, `g_shadowMapSize` in `src/modules/render_scale.cpp`.

**What the log says (from 0.8.35), all lines begin with `stable shadows:`.** When the option is switched on: how many times the game has called each of its two fits since it started (none means no sun shadows are drawn there, as at night). For the first three calls after that (the three cascades of one frame): either `the mod fitted the slice A..B ...` with the radius and the texel size, or `the mod's fit turned this call down (reason N)`; in both cases the call's view, projection, eye, view direction and light as float bits, so the call can be repeated outside the game. After a fit the same call is also put through the game's own fit on copies, and two lines say where each map puts the slice's eight corners (x, y and depth in thousandths of the map): `the game's own map puts ...` and `the mod's map puts ...`. After 1800, 18000 and 180000 calls: how many were fitted and how many left to the game, by reason.

**Status.** not confirmed in the game. The first version (mode 0 only) did nothing in the open world; 0.8.34 hooked both fits and still did nothing, because its arithmetic refused the game's mirrored projection (above). 0.8.35 is the first version whose fit can engage in play, and nobody has seen its picture yet.

### 8.7 Experimental: soft sun shadows (1.0.4)

**Goal.** A wider, smoother edge of the sun's shadows. This is a look the game never had on any platform, asked for by the project owner; it is not a repair and not a console restoration.

**How the game does it.** The 24 receiver shaders of section 8.4 work out the shadow of all three cascades for every pixel in front of three nested branches (`ifc` on the pixel's distance against `g_vCascade`), and each branch then takes its own cascade's number: the average of four taps half a texel apart for the two near ones, one tap for the far one. The edge of a shadow is therefore about one texel of the map wide. The shadow coordinates come in `v1`, `v2`, `v3` (x, y and w; divided by w in the shader), and their depth either in the same register or, in half of the shaders, apart as `v4`, `v5`, `v6` (x / y).

**What the mod does.** `[Experimental] SoftShadows=1` or `2`. A copy of each shader gets, in front of the first branch, a grid of N x N taps for every cascade (N = 4 at level 1, 6 at level 2), around the place of the game's own taps, and each branch takes the grid's average in place of the game's number (a `mov` into the destination of the instruction that stands before the branch's `else`). The far cascade gets the same grid, so with this option on `FarShadowFilter` has nothing left to do. The taps stay outside flow control, as the game's own are; the game's taps stay in the shader with their results unused. The patch is done on the bytecode tokens: `def`s in c27 to c31, thirteen temp registers above the highest used. The shape must match exactly (three nested branches each ending in a write of one component of a temp register, texture coordinates 1 to 3 in `v1`..`v3`, one of the two depth layouts, c27 to c31 unused, no reading of the pixel's place yet); a shader that differs in any point is kept as the game's. As with the far filter, the game keeps its own shader object and the copy is bound in `SetPixelShader`, so the menu rows change the picture at once.

**Two kinds of grid**, by `[Experimental] SoftShadowWidth`:

- **0, one texel a step.** The taps are one texel of the map apart, all at the pixel's own depth, as the game's. Such a grid has no holes whether the card filters between the texels of a shadow map or not. Its edge is four or six texels wide, so the width on the ground follows the map's size. This was the whole option in its first build (1.0.3-test68), and the first run showed what that means: with maps of 4096 the nearest cascade's texel was 0.038 units (the log of the steady fit, section 8.6), the edge about 0.15 to 0.23 units, hardly wider than the game's own.
- **1, 2, 3, a fixed width.** The grid spans 6, 12 or 24 texels of a map of 1024 (the game's own size) in the nearest cascade whatever the real size, a third of that in the middle cascade and a tenth in the far one, whose maps cover that much more ground. With the steady fit and the slices of that run (the nearest map 154 units across) this is about 0.9, 1.8 and 3.6 units near the camera and the same in the middle cascade; with the game's own fit the map's reach on the ground changes with the view, and the width with it. In the far cascade a step is 0.1 to 0.6 of a texel of a map of 1024: where that is under a real texel, the card's own filtering between texels makes the edge, and far shadows keep the detail the game gives them.

A fixed-width grid differs from the first in two more points, both needed as soon as its steps are several texels:

1. **It is turned and shifted from pixel to pixel.** A grid with steps of several texels has holes, and the same grid in every pixel would show them as stripes along a shadow's edge. A number that differs from pixel to pixel (interleaved gradient noise of the pixel's place on the screen, `vPos`) gives the grid an angle and a shift of up to half a step each way, so the holes show as fine grain. The grain is averaged by a high 3D resolution and is finer with 36 taps than with 16.
2. **Every tap is taken at the depth the pixel's own surface has at the tap's place.** With the pixel's own depth for all taps, a lit surface that slopes away from the sun would shadow itself in the taps on its near side as soon as the grid is wider than the bias the maps are drawn with (section 8.3: a constant of about one step of D16 and a slope scale of 2, which covers about two texels). The shader takes the surface's slope in the map from how the place in the map and the depth change from this pixel to the next ones to the right and below (`dsx`, `dsy`). These are forward-drawn surfaces, so the card works those differences out inside one triangle and they are the triangle's own plane, also at its edges. The depth step is limited (0.004 of the map's depth from a tap to the next), and a surface for which the differences are zero keeps the pixel's own depth.

The wide copies are made only for the level and width in use, at the first use of each shader, from the bytecode the game's shader object gives back; changing either row releases them. A wide copy of 36 taps is 509 to 554 instruction slots, mostly past the 512 every `ps_3_0` device must take and within the 32768 the cards report; when the device refuses a copy, the copy of width 0 is used for that shader and the log says so.

**What it costs.** 57 readings of a shadow map for a pixel at level 1 and 117 at level 2, against the game's 9, in a pass that covers the whole 3D picture, at every width. The cost grows with the 3D resolution; it was not measured.

**How it was checked, outside the game.** [tests/softshadow_check.py](../../tests/softshadow_check.py) builds the patched bytecode a second time from the description alone and runs the game's shader and the patched one in a small interpreter of `ps_3_0` on made-up pixels. For width 0: with shadow maps that answer a plane (a value linear in the place and depth asked), a symmetric filter of any width answers the value at its centre, so the patched shader must give the game's picture in every cascade and behind the last one: it does, for all 24 shaders and both grids (the largest difference is 1e-7, the rounding of 1/36); the new taps are N x N a cascade, on the grid around the centre of the game's own taps and at their depth; the longest copy is 470 instruction slots. For widths 1 to 3 the interpreter runs a pixel with its two neighbours, on inputs that change across the screen as a flat surface's do: every tap stands on the turned and shifted grid the description gives (the expected steps are a table of the script, apart from the patch's numbers), every tap has the depth of the surface there (the surface is taken from the game's own taps in the three pixels, not from the patch), the depth step is the limit where the surface is steeper and zero where nothing changes between the pixels, and the game's shader with each map answering the average the new taps met gives the patched shader's picture. [tests/test_softshadow.cpp](../../tests/test_softshadow.cpp) then holds the C++ patch to that bytecode bit for bit (192 copies: 24 shaders, two grids, four widths) and checks that damaged shaders are refused. Each rule of the script and each guard of the patch was broken once to see its check fail. The tokens new to the mod (`dcl vPos.xy`, `sincos`, `frc`, `max`, the way `vPos` is read) are written as the game's own compiled shaders write them; `dsx` and `dsy` do not occur in the game's shaders and follow the Direct3D 9 token list.

**What the interpreter cannot tell.** How the picture looks. Whether real cards work the screen differences out as exactly as the interpreter: they are differences of 32-bit numbers near 0.5, so at a very high 3D resolution and close to a surface (a pixel's step in the map under a hundred of the number's own steps) the slope is known to a few per cent, and with the widest grid the outer taps could then miss the surface by more than the bias, which would show as speckles of shadow on lit surfaces right at the camera.

**What the log says**, lines beginning with `soft shadows:`. After the game has made its shaders: how many of the sun shadow shaders got a copy of width 0 for each level. When a level and width are first used: `level N in use (...), width W` with which copy is bound (the wide one or the narrow one), the filter the game has set on its first shadow map (`mag`, `min`: 2 means the card filters between texels, 1 that it does not) and how many instruction slots the device takes in a `ps_3_0` shader. `no wide copy ...`: the device or the patch refused a wide copy (at most three lines a setting). A copy of width 0 the device refuses gives a line `shadow: no soft copy ...` and that shader stays the game's.

**Code.** `src/softshadow.h` (`PatchSoftShadow`), `NoteFarShadowShader`, `SoftWideCopy`, `FarShadowSwap` and `H_SetPs` in `src/d3d/trace.cpp`. Settings: `[Experimental] SoftShadows=0`, `SoftShadowWidth=2`, both change at once.

**Status.** Width 0 ran in the game once (the owner's log of 2026-12-29, build 1.0.3-test68, a GeForce RTX 5070, 3D picture 7680x4320, maps of 4096): all 48 copies were made, level 2 was in use with no fault, and the game's shadow maps are read with filtering between texels (`mag 2, min 2`). Nobody has described the picture, and at those map sizes there was little to see. Widths 1 to 3 have not run in the game: neither whether the device takes them nor how they look is known.

---

## 9. Anisotropic filtering

**Goal.** Sharper textures at grazing angles. *Anisotropic filtering* takes several samples along the direction in which a texture is squeezed on screen.

**How the game does it.** Every frame it sets `MAXANISOTROPY` (sampler state 0Ah) to 8 for 12 samplers: `push 8 / push 0Ah / push <sampler>`, in two copies, one per branch.

**What the mod does.** The immediate of `push 8` at 0x6CC71A and 0x6CC811 is rewritten with the chosen value, 16 by default. The check accepts any current value in that byte, so the patch can be applied again from the menu.

**Code.** `ApplyGraphicsTweaks` in `src/modules/graphics_tweaks.cpp`; sites `kSiteAniso1`, `kSiteAniso2`. Setting: `[Graphics] Anisotropy=16`.

**Status.** not confirmed in the game (no explicit confirmation on record).

---

## 10. Ambient occlusion (SSAO and HBAO)

**Goal.** *Ambient occlusion* darkens creases, corners and contact areas (under a car, where a wall meets the floor) that ambient light reaches less. The port has none. *SSAO* (screen-space ambient occlusion) estimates it from the depth buffer; *HBAO* (horizon-based) is a more accurate variant.

**How the game does it.** The final composite FUN_006E9F60 draws one quad with a single `DrawPrimitive` through the device vtable, at 0x6EA39C. At that moment the HDR scene is bound as texture 0 (a 16-bit float texture) and the game's packed depth as texture 4 (an 8-bit texture: high byte, low byte and fraction of the depth in R, G, B).

**What the mod does.** The `DrawPrimitive` call is redirected to a function with the same signature. Before the game's draw it darkens the HDR scene in place, so the occlusion goes through the game's own tone mapping and lies under the interface. It runs only for the main composite (target as large as the back buffer, scene 16-bit float, depth of the same size) and only while a game world is played, never in the main menu.

- *Plain pass* (`AoMode=0`): 12 taps around the pixel; the depth of each sample is compared with the plane through the pixel, slope corrected, so flat walls and floors stay clean. No blur; radius up to 20 pixels.
- *Horizon-based pass* (`AoMode=1`, default): 8 directions turned per pixel, 4 steps each. For each direction the highest horizon above the surface's tangent plane counts, faded with distance. The result goes into its own texture and is blurred with depth-aware weights in two passes of 9 taps before it darkens the scene. Radius up to 40.

On a scene of 5760x3240 (render scale 300 %) a full-size horizon pass cost 11 ms, so the occlusion is worked out on at most 1080 rows and stretched over the scene with bilinear filtering; the depth is still read at full size.

Known defect and its repair: 0.7.1 listed "a light strip along some wall corners with HBAO". The surface slope was taken from the nearer one-sided difference, which near a corner of two walls could belong to the other wall; those pixels got a tilted plane and saw no occlusion. The shader now tests each side by how well its two texels extrapolate to the centre and takes the side that continues the surface. Whether the strip is gone in the game is not on record.

**A diagonal line across the picture (0.8.19, [#34](https://github.com/LittleBitUA/UltimateFIXDP/issues/34)).** A player saw a faint line across the road that followed the camera, with a different look on either side; it went away with the occlusion at 0. His scene was 2880x1620, so the occlusion was worked out at half size. Two flaws in the shaders fit that, both about which depth texel a point-filtered read lands on:

- At half size each occlusion pixel sits exactly on the corner of four depth texels. Which of the four the point filter took hung on the last bit of the interpolated coordinate, and that differs between the two triangles of the full-screen quad: a diagonal seam. The blur had the same flaw twice: its depth reads, and its steps of one and a half texels through the occlusion texture, which fall half-way between two texels. Now the shaders name the texel themselves (`floor(uv * size + 0.25) + 0.5`), and the occlusion texture is read with the linear filter in the blur, which at a half-way point is the mean of the two.
- A sample was read at the texel under the sample point, but the tangent plane was followed to the point itself. On a road seen at a low angle half a texel is many units of depth, more than the pass's tolerance (1 unit + 0.2 % of the depth), so from a certain distance on the road shaded itself: a border across the road at a fixed distance from the camera. The plane is now followed to the centre of the texel that is read, in both passes.

Both come from reading the shader, not from a capture; not confirmed in the game.

**Code.** `src/modules/ssao.cpp` (the hook), `AmbientOcclusionPass` and `HbaoPass` in `src/ui/overlay.cpp`; site `kSiteCompositeDraw`. Settings: `[Graphics] AmbientOcclusion` (0..100, 0 = off, the default), `AoRadius`, `AoMode`.

**Status.** confirmed in the game by the tester (SSAO and HBAO). The corner-strip repair is not confirmed in the game.

---

## 11. Antialiasing (FXAA-like and SMAA)

**Goal.** Smooth stair-stepped edges of the finished picture. The game has no antialiasing that the PC port uses (see the unused 4-tap filter in section 13.6).

**What the mod does.** Two post passes on the finished picture, chosen by `AntialiasMode`:

- *FXAA-like pass* (mode 0): the mod's own implementation of the well-known idea. The blur direction follows the luma gradient of the 2x2 neighbourhood, and the result is kept only if it stays inside the local brightness range.
- *SMAA 1x* (mode 1): the mod's own implementation of the published technique (Jimenez et al., 2012) without its diagonal patterns. Three full-screen passes per frame: edges (copy of the picture to an edge target), weights (edge target and two lookup tables to a weight target), blend (picture and weights to the back buffer). The two lookup tables are computed at first use by `src/smaa_lut.h`. `SmaaQuality` sets how far along an edge its end is searched: about 8, 16 or 32 pixels.

SMAA needs `ps_3_0` (texture fetches inside loops and branches). The two targets are default-pool textures of back-buffer size, released before a Reset and made again; the tables are managed textures and survive. Anything that fails (the HLSL compiler of `d3dx9_43`, a texture format) switches SMAA off for the run with one log line, and the FXAA-like pass takes over; the ini keeps the player's choice. The shaders could be run as C++ on the development machine (`tests/test_smaa.cpp`) but not through the real HLSL compiler; that happens on the player's machine.

**Code.** `src/ui/smaa.cpp`, `src/ui/smaa_shaders.h`, `src/smaa_lut.h`, `AntialiasFrame` in `src/ui/overlay.cpp`. Settings: `[Graphics] Antialias` (0..100), `AntialiasMode`, `SmaaQuality`.

**Status.** confirmed in the game by the tester (SMAA). The FXAA-like pass has no explicit confirmation on record.

**Tried and removed: smoothing over time (2026-12-22).** A pass of the mod's own laid every frame over the frames before it: each frame drawn a fraction of a pixel aside (the registers c245 and c246 of the view-projection upload moved, eight places in turn), each pixel of the kept picture fetched from where its world point was a frame ago (worked out from the packed depth, which is clip.w, and the two frames' matrices at `0x1481238`), clamped to the range of the pixel's neighbours. Its arithmetic passed a host test, and in the game the project owner found the result bad: heavy ghosting and a crooked picture. It was taken out the same day (the code is in the history, commit f053d0f). What it lacked is what the game does not give: motion vectors for things that move by themselves, and one place where every pass takes its matrix.

---

## 12. Sharpening (unsharp mask and RCAS)

**Goal.** Give back the crispness that supersampling and antialiasing soften.

**What the mod does.**

- `SharpenMode=0`, the old pass: an *unsharp mask* over the four neighbours, `c + (c - average) * amount`. It pushes every edge by the same amount, so a dark branch against the sky gets a bright rim that clips to white.
- `SharpenMode=1`, the default: the mod's own HLSL of the RCAS formula AMD published in FidelityFX FSR 1 (*robust contrast-adaptive sharpening*, MIT). It picks one negative lobe weight for the 4-neighbour cross: the largest that, from the ring's minimum and maximum, can never push a channel out of 0..1, capped at -0.1875 and scaled by the setting. A contrasty edge leaves little room and gets a small push; soft detail gets full strength. A denoise term lowers the lobe by up to half where the centre stands alone against its ring, so grain and dither are not sharpened into speckles. Two 1/256 terms are the mod's own: AMD's formula divides by zero on pure black (letterbox bars) and pure white.

AMD's sharpness is in stops; the mod maps 100 % to 0 stops and 50 % (the default) to 1 stop. RCAS is about 55 arithmetic slots, too close to the 64 of `ps_2_0`, so it is built only for the larger 2.x profiles. If its shader cannot be built the old pass takes over and the log says so.

**Code.** `kSharpenSource`, the RCAS source and the final-image passes in `src/ui/overlay.cpp`. Settings: `[Graphics] Sharpen=50`, `SharpenMode=1`.

**Status.** not confirmed in the game (RCAS shipped in 0.7.9 without confirmation; its HLSL was never compiled on the development machine).

---

## 13. The Xbox 360 look

Several separate things share the composite hook of section 10. They are listed one by one because their evidence differs.

### 13.1 Scene grading: the tone-map tail the port lost

**Symptom.** The PC picture has different colours from the console's: no per-hour contrast and colour shift.

**Cause.** *Tone mapping* turns HDR scene values into displayable ones. Every frame FUN_006E9F60 hands the tone-map pixel shader a contrast pair (c11 = k, c12 = 1 - 2k), a chroma value (c13) and a colour offset (c14). They come from the ENV block (CRdPost + 1F8h), filled from a table by hour and weather set (FUN_0066DBA0). No PC shader reads them. The game keeps 32 tone-map variants in a blob at 0xBCEE68; variants n and n + 16 are byte for byte the same, so the fifth switch of the variant index, which the game still sets (FUN_006EA8E0), selects nothing any more.

**Fix.** For the composite draw, the game's shader (variant 30, at 0xBD4638, 1000 bytes, recognised by its bytecode) is swapped for the mod's HLSL copy of it, statement for statement, with a tail put back: contrast, saturation, colour offset. The game's own record of the bound shader is respected: the device holds the game's shader again when its code continues.

What the tail looked like on the console **is known since 0.8.7**. The console loads its shaders from the disc (`UPDATA/COMPILED/*.XFX`), so they are not in the executable; a frame capture of the console version, run in an emulator that translates shader microcode one instruction at a time, holds the composite and its constants:

```
c = scene * (key / lum) + bloom * force
c = saturate((c - k) * (1 - 2k))
c = lerp(c, dot(c, (0.30, 0.59, 0.11)), chroma)
c += offset
```

In that frame k = 0.05, chroma = 0.5, offset = (0.04, 0, 0.02), key = 0.24: the same numbers the PC game hands over. So `XboxContrastFormula=1` and `XboxChromaFormula=1` are the console's; the other values stay only for comparing.

The capture also shows what the console does **not** have: the PC shader's night tone (`lerp(col, luma * (1.05, 0.97, 1.27), night)`, which replaces up to 63 % of the colour by a tinted grey in a dark scene), a clamp after the offset, and soft highlights. A player's side-by-side frame (PC with the look: washed out, magenta cast, lifted blacks; console: saturated, deep blacks) fits the night tone being the difference. That was an inference from one capture and one comparison. Since 2026-12-19 it is known from the console's own shader file that the console has exactly one composite and no night tone in any shader ([09, 14.3](09-xbox-360-comparison.md#143-the-composite-shader-in-full)); that the night tone explains that one side-by-side frame is still an inference. With the look on, the night tone is dropped in proportion to `XboxGrade`; `XboxNightTint=1` keeps it.

Only variant 30 is ported. Another variant, or another mod's shader, is reported once and its bytecode saved as `UltimateFix\composite_<fnv>.bin` for later support.

**Code.** `src/ui/xbox_look.cpp` (`XboxLookBegin`, `XboxLookEnd`), `src/modules/ssao.cpp`. Settings: `[Graphics] XboxLook=0`, `XboxGrade`, `XboxContrastFormula`, `XboxChromaFormula`, `XboxNightTint`.

**Status.** confirmed in the game by the tester (the look as a whole runs and was accepted). The formulas are the console's (read from a capture). The result without the night tone (0.8.7) is not confirmed in the game.

### 13.2 Exposure factors

**Symptom.** The PC picture is darker than the console's.

**Cause.** The port multiplies the exposure by 0.85 (`fmul` at 0x6EA202) and by 0.75 more in one cutscene state (0x6EA1A7). The console did not, according to the comparison the option was built on.

**Fix.** With `XboxExposure=1` the operand of both multiplies points at a 1.0 of the mod's.

**Code.** `ApplyGraphicsTweaks` in `src/modules/graphics_tweaks.cpp`; sites `kSiteExposure85`, `kSiteExposure75`. Off by default.

**Status.** not confirmed in the game (no explicit confirmation on record).

### 13.3 TV gamma

**Goal.** The console sends its picture to a TV through the BT.709 curve, which gives darker, deeper shadows than a PC monitor's sRGB curve.

**What the mod does.** A pass on the finished picture, interface included: sRGB decoded, BT.709 encoded, by a strength of 0..100 %. This is a general property of the console's video output, **not confirmed for this game**.

**Code.** The gamma pass in `src/ui/xbox_look.cpp`. Setting: `XboxGamma=0` since 0.8.7 (was 100; applies only with `XboxLook=1`). The console capture writes a plain 8-bit target with an identity gamma ramp, and a real console frame was brighter than the picture with this pass, so it is off by default.

**Status.** confirmed in the game by the tester only as part of the look; whether it matches the console is a hypothesis.

### 13.4 Bloom strength, exposure correction, soft highlights

**Goal.** Let the player tune the game's own glow and exposure.

**What the mod does.** For the composite draw only, c9.x (bloom force) is scaled by `BloomStrength` and c10.x (the exposure key) by `2^(ExposureComp / 10)`; both are put back after the draw. `XboxShoulder` rolls bright areas off smoothly above a luma of 0.6 instead of clipping. None of the three is a console feature.

**Code.** `TuneComposite` in `src/modules/ssao.cpp`; the shoulder in `src/ui/xbox_look.cpp`.

**Status.** not confirmed in the game (no explicit confirmation on record).

### 13.4a How fast the exposure follows the light

**Symptom.** The whole picture gets brighter and darker in jumps while the camera turns in a room, the more abruptly the higher the frame rate.

**Cause.** The pass that keeps the average luminance (`FUN_006E9D10`, pixel shader `0xBCE62C`) goes in every frame by `1 - 0.98^g_fElapsed` of the way to the luminance of the picture. `g_fElapsed` is not a time but a fixed number of `SCREEN.PEA` (field 2, 34 in most places), so that is half of the way in every frame: in 33 ms at 30 FPS, in 7 ms at 140. Measured in a player's recording of the sheriff's station: all parts of the picture change by the same factor, by up to 27 % from one recorded frame (1/30 s) to the next.

**Fix.** The number is scaled by the length of the frame (`0x6E9E86`), which with this formula is exact: the speed of 30 FPS at any frame rate. That is still quick, so `[Graphics] ExposureSpeed` (0..100 %, default 100) slows it down; 0 is the game's own, by the frame. The shader takes 1 and less for "at once", so the number stays over 1: at 200 FPS values under 20 % make no further difference.

**Code.** `src/eyeadapt.h`, `InstallEyeSpeed` in `src/modules/graphics_tweaks.cpp`, `BuildEyeSpeedStub` in `src/stubs.h`, `kSiteEyeSpeed` in `src/sites.h`.

**Status.** confirmed in the game (Steam) at 20 %. Not run on the GOG version; its address is worked out from the code around it (+90h).

### 13.5 Smooth bloom and dither

**Symptom.** At 1440p and 4K, halos of lamps and out-of-focus edges show the square steps of small buffers; night skies, fog and dark rooms show colour bands.

**Cause.** The composite reads the bloom (s1) and the blurred scene (s3) from small buffers with one bilinear fetch each, and writes the HDR scene into 8 bits per channel in one step.

**Fix.** The mod's copy of the composite reads both buffers with a cubic B-spline built from four bilinear fetches (`SmoothBloom=1`), and adds a fixed noise of plus or minus half an 8-bit level (interleaved gradient noise of the pixel position) right before the write (`Dither=1`). The noise does not move between frames. With `XboxLook` off the copy draws with neutral constants, so the colours stay the PC's. Eight variants of the copy exist (alias, smooth, dither bits), built when first needed; if one cannot be built, the lowest-priority feature is given up first, and the game's own shader draws if nothing builds.

**Code.** `src/ui/xbox_look.cpp`. Both on by default.

**Status.** not confirmed in the game (0.7.8 options shipped without confirmation).

### 13.6 The game's own unused 4-tap filter

**How the game does it.** Variant 31 of the tone-map blob (0xBD4A20, 1264 bytes) is variant 30 plus four diagonal taps of the scene at `uv +- c17` (`g_vAlias`), averaged. The port never selects it, though it still sets c17 every frame (FUN_006EAA40).

**What the mod does.** `GameAliasFilter=1` draws the composite with variant 31's own bytecode (a shader object the mod makes from the game's bytes); `2` also sets c17 to a quarter of an output pixel, which with a render scale above 100 % takes more of the scene's pixels into each screen pixel. Whether the Xbox 360 drew with this filter is **not known**.

**Code.** `GameAliasBegin` / `GameAliasEnd` in `src/ui/xbox_look.cpp`. Off by default.

**Status.** not confirmed in the game.

### 13.7 The console's blur: depth of field and soft focus

**Symptom.** Players who know the Xbox 360 version miss its depth of field and its soft picture; on PC the background and the whole frame are sharp.

**How both versions do it.** The composite mixes the sharp scene with a blurred copy of it. The share of the copy comes from the depth (1 nearer than `a`, 0 from `b` to `c`, 1 beyond `d`; the four distances are fields 9 to 12 of the hour's record in `SCREEN.PEA`) and from the soft focus of the hour (field 5; 0.24 in the town by day), which blurs a little everywhere. The table is byte for byte the same on both machines.

**Cause.** Two differences, found by decoding the console's composite from the shaders on its disc (`compiled.pkg` of the user's own dump, container at 7E40h) and checking it against a frame capture of the console version:

1. **The size of the copy.** The filter that makes the copy is weak on both machines: 3 taps of sigma 0.5 on PC (FUN_006E9AD0); on the console a loop over up to 8 weights whose values are set by code that is not on this machine, but the capture measures it: the sharp scene put through a box and 3 taps of about 0.2 / 0.6 / 0.2 gives the captured copy to 2.8 levels of 255, and wider kernels fit worse. The softness is the size of the copy. On the console it is 256x144 for a 1024x576 scene. On PC it is 0.35 of the scene: 448x252 at the game's own 1280x720, and it grows with the mod's 3D resolution (672x378 at 1920, 896x504 at 2560, 1344x756 at 3840; the last two read from players' logs). One of its texels covers 1.75 to 5 times less of the screen, so mixing it in changes little.
2. **The mix.** The console takes `t = d + (1 - d) * soft` (`d` = the depth curve), the PC `max(d, soft)`: equal where `d` is 0 or 1, the console more blurred between.

The depth curve itself matches (the console reads it from a 256x32 texture built from the four distances, the PC works it out from c15), apart from the guard of a zero-length slope (1 on the console, 0.1 on PC), which the mod leaves alone.

**Fix.** `[Experimental] ConsoleBlur=1`. In front of the composite draw `ConsoleBlurPass` makes a copy of the game's blurred scene with the console's 144 rows (the width follows the scene's proportions; `ConsoleBlurRows` changes the rows): one pass, 8x8 bilinear fetches spread over three texels of the small copy with gaussian weights of sigma 0.7 (the console's box and 3 taps together). The mod's copy of the composite then draws with that texture at stage 3 and with the console's mix (c22.x = 1); with `SmoothBloom` it is read through the cubic B-spline, so its texels do not show as squares. Works with or without `XboxLook`. The game's copy is put back at stage 3 after the draw. Only the main composite is touched (the one whose target is as large as the back buffer).

**Checked outside the game.** The pass was run as arithmetic on the console's own sharp scene from the capture, starting from a simulated PC copy of 448x252, 672x378 and 717x403: the result differs from the console's blurred copy by 2.3 to 2.8 levels of 255 (root mean square, clipped highlights left out), against 6.3 to 8.5 for the PC copy as it is.

**The bloom** has the same story and its own option, section 13.8.

**Code.** `ConsoleBlurPass` in `src/ui/overlay.cpp`; `ConsoleBlurBegin` / `ConsoleBlurEnd`, the `c22` line of the shader and point 7 of the header in `src/ui/xbox_look.cpp`. Off by default.

**Status.** tried by the project owner on 2026-12-19 ("seems to work": the shaders build and the blur shows); not compared side by side with the console, and no player's log with it has been seen yet. The HLSL is compiled on the player's machine (a compile error is written to the log and leaves the game's picture as it is). The log names the sizes: `console blur: the blurred scene of the composite is the mod's WxH copy`. The whole comparison behind it is in [09, section 14](09-xbox-360-comparison.md#14-the-consoles-own-files-2026-12-19).

### 13.8 The console's bloom size

**Symptom.** With a raised 3D resolution the glow round lamps and bright surfaces gets narrower than at the game's own 1280x720, and narrower than on the console.

**Cause.** The bloom is a small picture stretched over the screen: 256x144 on the console whatever the scene, 0.175 of the scene on PC (224x126 at 1280x720, 672x378 at 3840x2160). The same blur over a picture three times as large covers a third of the screen's width.

**Fix.** `[Experimental] ConsoleBloom=1`. The pass that makes the console-sized copy of the blurred scene (13.7) serves a second copy: from the game's bloom, with `ConsoleBloomRows` rows (144). The mod's copy of the composite draws with it at the bloom's stage and the game's texture is put back after the draw. At 1280x720 and below the game's bloom already has fewer rows than that and nothing is changed. With `SmoothBloom` the copy is read through the cubic B-spline; without it the squares of the small picture can show.

**Code.** `ConsoleBlurPass` (`which` = 1) in `src/ui/overlay.cpp`; `ConsoleCopyBegin` and `XboxLookBegin` in `src/ui/xbox_look.cpp`.

**Status.** ran on the project owner's machine on 2026-12-22 (the log: `console blur: the bloom of the composite is the mod's 256x144 copy (the game's is 1008x567 ...)`); how it looks was not reported, and it has not been compared with the console. Only the size comes from the console.

---

## 14. Filters under the HUD

**Symptom.** Antialiasing softened subtitles and icons; sharpening put halos around letters; a vignette or grain of the picture look landed on the interface.

**Cause.** The mod's post passes ran at Present, on the finished frame with the game's 2D layer already drawn.

**Fix.** The game's composite writes the finished 3D picture into the back buffer and only then draws the 2D layer. With `FiltersUnderHud=1` the smoothing, the sharpening and the in-game picture look run right after the composite draw (from the hook of section 10), so they change the 3D picture alone; Present then leaves out what already ran. A frame without such a composite (title, loading screens, videos), or whose composite drew into another target or on another thread, keeps everything at Present as before. The TV gamma stands for the screen and stays at Present, as do the photo mode's sliders.

Inside the game's frame `BeginScene` fails (the game is already in a scene), so no `EndScene` is sent, and the whole device state returns through the state block.

**Code.** `PostFiltersAfterComposite` and the `g_under*` bookkeeping in `src/ui/overlay.cpp`; called from `src/modules/ssao.cpp`.

**Status.** not confirmed in the game (a 0.7.8 option shipped without confirmation).

---

## 15. River water

**Symptom.** On PC the river is a flat blue strip, as if the water were missing. On the Xbox 360 it is grey-teal and covered with moving ripples and glints.

### What the Xbox 360 does

Read from the decompiled Xbox code: for each water object (object flags & 0x44000), `Function_8251D518` renders an animated 128x128 A8R8G8B8 texture every frame through the game callback `Function_822679C8`, case 0x10. Two UV rectangles are advanced by speeds from the object's *water record* (`rec+14h..+1Ah`, times 1e-4 times the frame time). The source texture is chosen by the record's type, and a mode picks one layer, an opaque layer plus an additive second one, or an unscrolled layer. The result is bound to sampler 1 of the water shader. The Xbox water *pixel shader formula* is not in the decompile.

### What the port lost

- The per-object animated texture is gone. The port replaced it with one global pass, FUN_006DB2C0: three scrolled layers of a height map embedded in the executable, turned into one normal map shared by all water. FUN_006D85F0 only calls the callback; the scroll variables from 0x138A714 on are dead.
- The water records still exist: resource 3A11h, a pointer at CGame + 835004h, 16 records of 2Ch bytes, matched by name (the name at +4). The port reads only the weight, the mix and the colour from a record (callback FUN_00474F70`(obj, 10h, out)`); the type, mode and speeds are unused.
- The water pixel shaders (272 of the 544 in the pack at 0xADCE20, the only ones whose constant table names `g_vMirror`) take s0 diffuse, s1 normal map, s5 reflection, s6 refraction, c10 = (distortion, reflection mix, alpha bias, alpha scale) and c13 = an added colour. c10 is written by FUN_006E0D20 from the mesh draw FUN_006D6E70.

### The investigation, dead ends included

1. **Forcing the reflection.** The river's draws arrive with c10.z = 1 (texture only). Forcing -0.75 gave black: the frame's single planar reflection (FUN_006D8B50, chosen at 0x6D44DF) belonged to another surface. A probe showed "no reflection source" at the river in play.
2. **`RiverReflections` and `RiverReflectionMix`** (a branch patch at 0x4750A7 with a weight floor at 0x4750B7, and a negative c10.z for the diffuse texture): the reflection pass then ran for the river, with no visible change. Both were removed at the project owner's request.
3. **The special-material slot hypothesis.** A table at 0xA000A0 (three entries of 38h bytes, registered by FUN_006D1610) looked like the lost water and smoke materials. This was **wrong**: the Xbox renderer has no material slots; the table is a Director's Cut addition, and on PC slot 0 already carries the river's textures, slot 1 the road grain, slot 2 the grass grain.
4. **A frame capture and a log-only build.** The capture showed the river as draws from 0x6D7B53 with water shader 0xB60A04: a 4x4 flat teal diffuse texture, the animated 256x256 normal target in s1. The log then dumped the water records: record 4, `_river`, has mix 100, weight 100 and no animated-texture type; but the river's draws arrive with c10 = (2, 0, 1, 1), the defaults of an object **that has no record at all**. Mix 0 zeroes the reflection, the lighting from the normal map and the specular glints, because the shader multiplies all three by c10.y.

No Xbox capture of the water could be used as a reference: the project's own Xbox recompilation also draws the water wrongly. The reference is the tester's real Xbox 360 screenshots and footage.

### What the mod restores

For a water draw that came with mix 0 and bias 1 (the record-less defaults), the mod writes what the `_river` record gives an object that has it: c10 = (x, mix, 1 - weight, w) and c13 = the record's colour. It also scales the wave map's UV (vertex shader constant c243.xy, the scroll scale) by 1/16: with the game's UV the shared normal map repeats below a pixel on the river and reads as white noise, while on the Xbox the wave cells are tens of pixels wide.

`[Fixes] RiverWater`: on or off (1 by default), and only in the scene by the river: the mod tests that a scene runs (bit 31 of the dword at 0x008A6074) and that its id at 0x008A6078 is 3. Everywhere else the port's water stays. Up to 0.8.9 there were three values, 1 meaning "always" and 2 "only in the scene"; "always" was removed in 0.8.10 at the owner's word after issue #33 (below), and both old values now read as on.

### What is still unknown

- Why the port does not apply the `_river` record by itself.
- The Xbox pixel shader formula for water.
- The Xbox's own UV scale: 1/16 was picked by the tester's eye against Xbox pictures. A script exists to read it from an emulator capture, but no usable capture exists.
- Other water (the lake, puddles, interiors) has not been compared with the console.
- The river's mesh is absent when the player flies there before its scene; whether that is level of detail or scene binding is not known.

**Which draw is the river (0.8.9, [#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)).** "A water draw that came with mix 0 and bias 1" is not only the river. The water shaders are half of the game's pixel shaders, and puddles and wet patches on roads, road markings and hair are drawn with them and arrive with the same record-less constants. With `RiverWater=1` all of them got the river's record, and showed as light blue patches (the reflection at full mix); in mode 2 the same happened inside the river's scene. A player's log named the mode, and his screenshot showed the patches on the asphalt by a railway crossing. Since 0.8.9 the record is given only to a draw whose diffuse texture (stage 0) is at most 8x8: the river's own is a flat 4x4 texture, as the frame capture of 0.7.10 showed. `RiverDiffuse` asks the texture's size once per pointer and logs the first twelve answers (`water: a record-less water draw with a WxH diffuse texture: ...`). Not confirmed in the game; if a stretch of the river elsewhere has a larger texture it will stay as the port draws it, and the log line will show it.

**Code.** The water constant hooks and `RiverWater` logic in `src/d3d/trace.cpp` (around the `WaterTest` and `RiverWater` comments); the diagnostics behind `[Debug] TraceWater`.

**Status.** confirmed in the game by the tester (the river in its scene, and the port's water right after it in mode 2).

---

## 16. The prologue smoke

**Symptom.** In the prologue, the smoke in a doorway is one uniform, opaque black blob with a straight rim, and a black wedge stands beside the door. On the Xbox 360 the smoke is also dark, but wispy, with lighter patches and see-through edges. A player suggested the defect may have begun with the PlayStation 3 version the PC port descends from; that is unverified.

### What the smoke is

Two skinned models of sheets (a *skinned* model is one deformed by bones, like a character), drawn from 0x6D7B53 with the lit particle pixel shader (forward variant at 0xABD8D0, deferred variant at 0xAD75D0). Blended, no depth writes. The textures are DXT3 with **black colour** and the cloud in the alpha channel:

- `d7a18744`: the 256x128 sheet (Xbox texture 11038, identical alpha);
- `c8c48237`: a 128x64 mask (Xbox 11039 and 11043);
- a grey 256x128 cloud (Xbox 11042) used by the console's second model is **absent** from the PC data.

On the Xbox each model is drawn once: `colour = (light buffer + lights) * sheet.rgb`, `alpha = sheet.a * mask.a * vertex alpha`, the mask read at a second UV, the sheet scrolled in V. The PC port draws each model as two separate sheets of one texture each: the black sheet without the mask, and the mask alone as a sheet of its own. They add up to a solid black blob.

### Dead ends, in order

1. **The G-buffer volume (`FogFix`).** A draw at 0x6D6E1B writes the smoke volume into the G-buffer like a solid wall (it discards pixels whose cloud alpha is under 0.953, and the 256x256 cloud target has alpha 255 everywhere on PC). Leaving that draw out changed nothing visible.
2. **Manual bisection** (hide half of the draws with two keys) ended at "draw 0": no half removed the blob. This led to the automatic draw scan (section 23).
3. **A wrong filter in the mod's own dump.** The first smoke dump matched opaque skinned characters (the same shader family) and its file cap ran out during loading. The second, restricted to blended draws with a DXT3 texture, showed the truth: sheets with UV 0..1 and all-black colour.
4. **A grey copy of the sheet** (colour = alpha). The colour changed on the right draws, but the tester's reference is a *dark* smoke with a grey streaky cloud over it. Wrong direction; dropped.
5. **Alpha for the cloud target.** Binding a copy of the noise with alpha = grey for the cloud writer (FUN_006DB2C0, first draw at 0x6DB5D9): no visible change, like `FogFix`.
6. **The special-material slot** (table at 0xA000A0, setter FUN_006E10F0). Giving the smoke's material slot 0 made the game pick shader 0xAD75D0 with specular, which does not read the cloud; the smoke got hard edges and stayed black. The table is for a normal map, a mask and specular, not for this smoke. A diagnostic of that build also hung the game for seconds by saving 31 MB PNGs of full-size targets; targets above 1024 are skipped since.
7. **An invented look.** The mod's own HLSL added the grey cloud over the smoke. The owner's verdict: "worked, but not like the Xbox: restore, do not add your own". This became a project rule.
8. **The game's own shader pair** (vertex shader 0xA36BE8, pixel shader 0xABE804). The smoke turned into hard black blocks: that vertex shader scales the UV by 1.5 and repeats the sheet's solid half.
9. **A shader restoration from the Xbox capture** (`[Debug] SmokeFix`, several test builds). The mask draws were left out and each sheet was drawn the Xbox way with the mask in s1. It never became right, for three reasons found one after another: the PC vertex data has no second UV (the "tangent" slot is not it and gave hard cut edges; the mask-copy mesh is not it either, its vertices lie 10 to 12 units away); the game sorts translucent draws by distance, so telling the two models apart by draw order failed; and the game picks a shader variant by the lights near the smoke, so a fixed bytecode missed the smoke at some camera places. The code remains, off, and is now redundant.

### The fix that shipped

- **The texture found by Darkanioid1997.** On 2026-11-23 the community author Darkanioid1997 shared the finding that the PC port uses a black texture for the smoke twice, and that replacing `c8c48237` with its Xbox 360 counterpart (256x128, with grey colour) repairs it. With permission, the file ships in the bundled texture mod "Fix" (`UltimateFix\mods\Fix`), together with three sign textures. It works through the ordinary replacement of section 17.
- **The mod-made sheet.** That texture alone was not enough: the other sheet, `d7a18744`, is still a solid black cloud with the sheet's straight rim showing. When the game loads it, the mod hands back a texture of its own, a plain A8R8G8B8 256x128, built from the game's own 4-bit alpha:
  - `curve`: thin parts get thinner (0 = the game's alpha, 1 = squared, 2 = to the fourth power, blended between);
  - `edge`: a smoothstep fade over the first part of the width, so the dense side fades in before the sheet's rim;
  - `density`: the alpha's scale;
  - `grey`: the colour.

  The game loads the texture more than once and draws with each copy, so the mod keeps every sheet it made (up to 16, one reference each).
- **The black shape behind the door.** With a thinner smoke a black wedge appeared: a mesh of 19 triangles with a plain black 8x8 DXT1 texture, drawn blended after the smoke. The console's dense smoke hides it. The tester found it with the draw scan. Every plain black 8x8 DXT1 texture is made again by the mod as a 32-bit texture whose alpha is a setting.

**The values and how they were chosen.** The four smoke values and the opacity of the black shape were live sliders in the F10 menu during testing; the tester tuned them in the game against the Xbox picture and reported the result as right: `SmokeDensity=25`, `SmokeCurve=15`, `SmokeEdge=6`, `SmokeGrey=0`, `SmokeVoid=0`. They became the defaults. The menu now shows only one switch, `[Fixes] SmokeSheet` (restart needed). They are a match by eye, not measured console values.

### Why the replacement is limited to the prologue

Two limits were added after the first version, both because a texture that looked unique was not.

1. *Plain black 8x8 textures* exist all over the game. Making all of them transparent was an open risk. Since 0.7.17 they are transparent only while the game holds one of the smoke sheets the mod made (a reference count above the mod's own, checked twice a second). A log confirmed "holds" on entering the prologue and "let go" a minute after leaving.
2. *`c8c48237` is not a prologue-only texture.* A reporter's log had the override applied 13 times around the town; the game loads that small black texture in many levels. Issue #10 (a wrong texture over the player while choosing a fishing rod) is suspected to be a result; that is a guess. From 0.7.19 the override for that hash is applied only while the prologue's smoke sheet is held. The game loads the sheet about 40 ms before the mask in the same level batch, an order seen in two players' logs. **If that order ever differs, the prologue smoke loses its grey wisps**; the log line `override c8c48237 (the prologue's smoke) left out here` tells.

The lesson recorded by the project: look at where else a texture loads before replacing it everywhere.

**Code.** `SmokeSheetLoad`, `SmokeFill`, `SmokeSheetHeldNow`, `VoidTextureLoad`, `SmokeLevelFrame` and the `c8c48237` rule in `src/modules/texture_override.cpp`; the old shader experiment (`[Debug] SmokeFix`) and `FogFix` in `src/d3d/trace.cpp`.

**Status.** confirmed in the game by the tester (the smoke, and the prologue-only limit of the black 8x8 textures, 0.7.17). The 0.7.19 rule for `c8c48237` is not confirmed in the game, and the prologue was not re-checked after that change.

---

## 17. Texture replacement by hash

**Goal.** Let players and translators replace any texture without touching the game's archives, in the format existing packs for DPfix and ZachFix already use.

**How the game does it.** Every texture is created through `D3DXCreateTextureFromFileInMemoryEx`.

**What the mod does.** The import is hooked. The name of a replacement is the 8-digit hexadecimal *SuperFastHash* (Paul Hsieh's public algorithm) of the original data and its size. For the DDS images embedded in the executable, whose size is passed as 0x7FFFFFFF, the hash covers `Width * Height / 2` bytes. Files `<hash>.dds` or `<hash>.png` are looked for in the `textures\` folders of the enabled mods, in their order, then in `UltimateFix\textures\override`, `dpfix\tex_override` and `ZachFix\textures\override`. The folders are indexed once at start. Order of preference: the hash, then `.dds` before `.png`, then the folder.

`[Debug] DumpTextures=1` writes the original data of every loaded texture to `UltimateFix\textures\dump\<hash>.dds`, so the hash of any texture can be found. Cube maps are dumped but not replaced. `TextureOverride=0` switches packs off even while the hook stays in for the icon atlases or the dump.

The mod's own mistake, fixed in 0.7.5: a texture inside a mod folder was found but never loaded, because the path was built from the wrong folder table; with such a mod present even the own override folders failed.

**The levels of a replacement (0.8.33, not yet seen in the game).** The game asks D3DX for as many levels as its own file has (section 18: for most world textures, one), and the hook passed that number on for the replacement too. So a replacement of a one-level texture was loaded with one level whatever its file held: a larger picture would shimmer far away, and it also lost the levels `GenerateMips` builds for the original. Now a replacement DDS that carries smaller levels of its own is loaded with them (`D3DX_FROM_FILE`). The bounds are those of `GenerateMips`: the option is on, the original is a plain DDS with power-of-two sides, not a cube map, usage 0; an interface atlas and a PNG keep the number the game asked for. The log says `override <hash> loaded with its own smaller levels` for the first five and every 500th.

**Mods' textures switched while the game runs (`[Graphics] LiveTextures`, 0.8.33, on by default; its switch is on the Mods page and is used from the next start; seen working in the game by the author with a pack of 114 textures).** A texture is made once, when the game loads it, and the game keeps the object, so switching a mod on the Mods page used to wait for a restart. With the option on, the texture folders of the mods that are off are indexed too, and for every texture some mod replaces the mod keeps a pair: the object the game holds and the other picture beside it. If the game was given a replacement, the game's own picture is made as well and kept (up to 256 MB of such originals; past that a texture follows the switch only after it is loaded again). If the game was given its own picture, nothing more is loaded until the mod with the replacement is switched on; its file is read then. When the game binds its object, the SetTexture hook passes on whichever of the two the switches ask for now (`TextureShown`); while nothing is switched the hook looks nothing up. The mod holds one reference of the game's object, so its address cannot pass to another texture while the pair lives; 256 pairs a frame are asked whether the game still holds theirs (a count of 1 means only the mod does) and a pair the game let go of is released whole. Only managed textures with no usage flags are paired, so a device Reset needs nothing. The table from the object to its pair is `src/pairtable.h` with a host test (`tests/test_pairtable.cpp`). A mod that holds nothing but `textures\` then needs no restart at all; a mod's texts and game files still wait for the next start, as does a change of the mods' order.

**Building a pack from the game's own textures.** `tools/xpc.py` reads the texture packs and gives every texture's hash without running the game (15,775 different textures in 3,812 packs, 2,230 MB as DDS; the hashes agree with the ones the game was logged replacing). `tools/texpack.py` enlarges them with a neural upscaler and writes a mod folder; what it does to each texture and what it leaves alone is in its header and in [tools/README.md](../../tools/README.md). The mod ships no such pack.

The hook also logs what loading costs (one line a second while loads run), which is how the slow mipmap path of section 18 was measured.

**Code.** `src/modules/texture_override.cpp` (`FromMemoryInner`, `OverrideLevels`, `ScanDir`, `Find`, `DumpTexture`); `tests/test_hash.cpp`.

**Status.** confirmed in the game by the tester (textures by hash from a mod folder).

---

## 18. Mipmaps for textures without them

**Symptom.** Far world textures shimmer and flicker as the camera moves.

**Cause.** *Mipmaps* are pre-shrunk copies of a texture; the video card picks a smaller copy for a far surface. The game stores most world textures with one level only, so a far surface is drawn from the full-size picture and aliases.

**Fix, first version, and why it was slow.** With `GenerateMips=1` the hook asked D3DX for "all levels" with a box filter. D3DX decodes, filters and re-encodes every level and talks to the device for each one. The game's device is shared between threads: the loader thread also presents during loading, and every Direct3D call from the loader waits while the picture's thread sits in `Present`. A player's log (issue #3, a 60 Hz screen) showed 11.3 of the 13 seconds of a loading screen spent there, about three frames per texture. This was the mod's own doing.

**Fix, current version.** `src/mipgen.h` builds the whole chain in memory, with no video card, and the texture goes to D3DX once with `D3DX_FROM_FILE`, exactly like a file that came with its levels.

- Applies to plain DDS textures with one level, 128 or more on each side, both sides powers of two (the interface atlases are not), not cube maps, usage 0.
- Formats: DXT1 (with its one-bit transparency), DXT3, DXT5 and plain 32-bit, up to 4096 on a side. Any other format falls back to the D3DX path, with a log line.
- Each level is the 2x2 box average of the one above.
- *The DXT packer.* DXT stores each 4x4 block as two 16-bit colours and 2-bit indices. The mod uses the quick method of real-time packers: the two end colours are the corners of the block's colour bounding box, taken along the diagonal the colours really lie on (the sign of the red-green and blue-green covariance tells which corners), moved a sixteenth inwards when the block has no transparent pixels. DXT1 blocks with pixels under alpha 128 use the three-colour mode with a transparent index. DXT3 alpha is rounded to 4 bits; DXT5 alpha takes the block's minimum and maximum as ends. This is good enough for smaller levels, which are seen far away.

**Host test results.** `tests/mipgen_test.cpp` runs on the development machine on real game textures (it is not part of `make test`, because it needs game files). For each DDS it builds the chain, decodes level 1 again and compares it with the 2x2 average of the decoded top level. It fails a file under 27 dB colour or 30 dB alpha (PSNR, a similarity measure where higher is closer); its note records about 29 dB for the hardest case, a sign with sharp letters. Per-file numbers were not kept in the sources.

**In the game.** On the reporter's save, the reload after a level change made its 244 textures in 1.7 s instead of 11.3 s, and the pause map, whose 64 tiles are exactly such textures, showed all tiles in its first frame.

**Code.** `src/mipgen.h` (`BuildChain`, `EncodeColor`, `EncodeAlpha3`, `EncodeAlpha5`), the `GenerateMips` branch of `FromMemoryInner` in `src/modules/texture_override.cpp`, `tests/mipgen_test.cpp`.

**Colour under transparent pixels (0.8.8, [#33](https://github.com/LittleBitUA/UltimateFIXDP/issues/33)).** A player on an RTX 3080 reported light blue hair, wires and road markings. `BuildChain` averaged the four pixels of a 2x2 block channel by channel, so a cut-out texture (hair, wires, markings), which keeps some other colour under its transparent pixels, got that colour mixed into the visible pixels of every smaller level. Now the colour is averaged by the alpha of each pixel, and a fully transparent pixel next to visible ones takes their colour, so filtering between the two fades only the alpha. A 32-bit texture is treated this way only when its header says it has alpha. `tests/mipgen_alpha_test.cpp` builds a cut-out picture (dark strands over a light blue transparent key) and checks that no level takes the key colour; the old code fails it. This was taken for the cause of #33 and was not: a second player had the same patches with `GenerateMips=0` (the cause is in section 15). The change stays as a correction of its own.

**Status.** confirmed in the game by the tester (0.7.18, the timings above); the 0.8.8 change is not confirmed in the game.

---

## 19. Device Reset

**Symptom.** After the video device was lost (locking Windows, a driver restart, sometimes Alt+Tab) the game hung forever. In the reported case the FPS panel was on.

**Cause.** The game's loop FUN_006CCEF0 calls `TestCooperativeLevel` before every frame. On "device not reset" it releases its default-pool resources (FUN_006CC030), calls `Reset` with the parameters at 0x0148BB70 and recreates them (FUN_006CBD00). If `Reset` fails it sleeps 50 ms and tries again, forever, without a word to the player. Direct3D 9 refuses a `Reset` while anything created on the device in the default pool, or any query, still exists. A crash dump from issue #7 held the result D3DERR_INVALIDCALL (0x8876086C).

An audit of everything the mod creates on the device found one thing never released: the GPU timing queries of the FPS panels. This is the likely cause, not a proven one.

**Fix.** The call to FUN_006CC030 at 0x6CCF4A is redirected to `PreResetHook`, which releases everything the mod owns on the device before the game releases its own: the extra swap chain, the default-pool targets of the post passes and SMAA, the cached state block, and now the timing queries (`ReleaseGpuTimers`). All are made again at next use. The hook also counts the tries and logs the reference count left on the back buffer (above 0 means somebody still holds it and the Reset will be refused).

Two older related fixes: the game's windowed Reset parameters have width and height 0, meaning "size of the window", which with the mod's enlarged window would build a wrong back buffer, so they are pinned; and a refresh-rate store after `CreateDevice` (0x6CC5BB) made a windowed Reset after Alt+Tab fail (`ResetRefreshFix`).

The extra swap chain is created, used and released under one lock, because the loading-screen thread presents too (FUN_0040A860).

**Code.** `PreResetHook`, `ReleaseChain` in `src/modules/display.cpp`; `ReleasePostResources`, `ReleaseGpuTimers` in `src/ui/overlay.cpp`; sites `kSitePreResetCall`, `kSiteResetRefresh`.

**Status.** confirmed in the game by the tester (device reset after Win+L with the FPS panel on, 0.7.19).

---

## 20. Icon atlases for gamepads

**Symptom.** Switching between keyboard and pad in the middle of the game showed pieces of the wrong button icons. PlayStation pads showed Xbox icons.

**Cause.** The game loads **one** atlas of button icons at start: 1024x1408 for the keyboard, or, when it starts in pad mode, its own pad atlas from the loose file `UPDATA\SOURCE\MESSAGE\BTNWIDE.XPC` (256x256 DXT3, cells of 32 pixels). When the input mode changes it only changes the coordinates, so every pad icon is read from the keyboard atlas at the wrong place.

**Fix.** The mod keeps the pad theme in a texture of its own (`UltimateFix\glyphs\gamepad\xbox.png` or `playstation.png`) and, in the `SetTexture` hook, hands it to the game in place of the atlas whenever pad mode is on. Three faults were found with a tester's DualSense Edge and fixed in 0.7.6:

- Started in pad mode, the game never loads the keyboard atlas, and the mod looked only for that one. The game's pad atlas is now unpacked at start (an XPC2 container with one zlib-packed DDS, read by `src/inflate.h`) and the game's load of that file is recognised by its bytes.
- A texture pack that replaces the atlas hid it. The atlas is now recognised by the game's original DDS header before any replacement.
- A DualSense over Bluetooth is found a few seconds after start, and the icon set was chosen once before that. The choice is now made on every use.

**Code.** `NoteAtlas`, `ReadGamePadFile`, `LoadGamePadAtlas`, `GlyphAtlasForImpl` in `src/modules/texture_override.cpp`; `H_SetTexture` in `src/d3d/trace.cpp`. Setting: `[Graphics] GlyphTheme` (0 off, 1 automatic, 2 Xbox, 3 PlayStation).

**Status.** confirmed in the game by the tester (DualSense icons), and by the tester EliParker with a DualSense Edge and an Xbox pad.

---

## 21. Smaller items: draw distance, reflection bias, the objective's light pillar

### Doors, booths and vending machines vanish at 500 units

**Symptom.** A building across the street shows an empty doorway; booths and vending machines pop in.

**Cause.** The camera function builds six far planes, one per visibility class, by loading six constants (200000, 80000, 20000, 5000, 1000, 500) at 0x6B654E to 0x6B658A. Objects that carry no class bit fall into the last class. The Xbox 360 version does not cut them there.

**Fix.** Each `fld` is pointed at a float slot of the mod (the constants are shared with other code and are not changed). `[World] FarClass5` is 3000 by default since 0.7.19, with a one-time migration of an old 500 or 2000.

**Code.** `src/modules/world_distance.cpp`; sites `kFarPlane`.

**Status.** confirmed in the game by the tester (doors drawn from afar, 0.7.19).

### The objective's light pillar is a solid white block up close (issue #28)

**Symptom.** The pillar of light that marks an objective is half transparent from afar and turns into a solid, single-coloured block when the player stands near it ([#28](https://github.com/LittleBitUA/UltimateFIXDP/issues/28)).

**Cause.** Read from a frame capture a player sent. The marker's model has two parts that share one 128x128 DXT5 texture; the upper half of the texture, the pillar's colour, has alpha about 0.46. The pillar itself (90 triangles) is drawn in the **opaque** pass: a mesh draw from the call site 0x6D7B53 of section 1 with depth write on and blending off, and before that in the depth pre-pass (the draw at 0x6D6E1B). The small part (8 triangles) is drawn in the transparent pass, also with blending off. So the pillar's colour is written as it is, and it hides what stands behind it.

**The first fix was wrong (0.8.0).** It blended any draw from 0x6D7B53 that had an alpha texture, depth write off and blending off. That matched only the 8-triangle part, so nothing changed on screen; the reporter's next screenshot showed the same white cylinder.

**Fix (0.8.3).** In the `DrawIndexedPrimitive` hook of the Direct3D layer, for draws whose first texture is the marker's (recognised by content: 128x128, DXT5, alpha near 117 in four blocks of the upper half and 0 in the lower left corner; the answer is kept per texture pointer for three seconds):

- in the depth pre-pass the draw is left out, so the pillar is not a wall for the scene behind it;
- in the opaque pass the draw is not made: its parameters and the whole device state (a state block, `D3DSBT_ALL`) are put aside, up to four per frame;
- when the transparent pass begins (the first draw from 0x6D7B53 with depth write off), or a draw comes from another call site, or render target 0 changes, the put-aside draws are made with source alpha / inverse source alpha blending, no depth write and a less-or-equal depth test, and the device state is put back from a second state block;
- the small part in the transparent pass is blended the same way.

Where the game blends the model itself, nothing is changed. The log says once: `marker: the objective's light pillar (N triangles) is taken out of the opaque pass and blended by its alpha`. Nothing in `DP.exe` is patched.

**Code.** `MarkerDrawHook`, `MarkerFlush`, `IsMarkerTexture` in `src/d3d/trace.cpp`; the render target hook `H_SetRt` is installed always for it. Setting: `[Fixes] MarkerLightFix=1`, in the panel under Graphics → Light and shadows; changes at once.

**Brightness (0.8.19).** The reporter showed that the unmodded game draws a solid white block at night: the game's exposure lifts the whole picture and the pillar's green goes past white. How the console keeps it green is not known. `[Fixes] MarkerBrightness` (10..200 %, default 100 = unchanged) scales the pillar's colour so a player can set it by eye. The blend states cannot scale a colour that is also weighted by its alpha, and the pixel shader is the game's, so the pillar is drawn with a copy of its texture whose colours are scaled (DXT5 and DXT3: the two 5:6:5 end colours of each block; A8R8G8B8: the bytes) and whose alpha is kept. The copy is made again when the game's texture or the number changes and every three seconds. `MarkerDimmed` in `src/d3d/trace.cpp`. Not confirmed in the game.

**0.8.5.** On the reporter's computer the 0.8.3 version changed nothing and his log had no `marker:` line: the texture was never recognised. The recognition was loosened (DXT3 and A8R8G8B8 are accepted beside DXT5) and the log now records what the fix sees: the first 128x128 textures of a model draw with their format, the result of the lock and six sampled alpha values, then the draws themselves. His next log showed alpha values `1 128 1 123 | 3 1`, which do not fit the expected picture of the texture (a flat 117 in the upper half), so the sampling places are still wrong for his copy of the texture. Open.

**0.8.10 to 0.8.12.** The reporter's log of 0.8.10 showed the fix at work for the first time, and something the first analysis had missed: on his machine the game blends this pillar itself (every draw arrives from 0x6D7B53 with blending on and depth write off), so all the mod did there was keep the model out of the depth pre-pass. His screenshot showed the pillar see-through but with its light bands burnt out to white; a frame of a console video shows it green with yellowish bands and no white. The reading (not proven: the blend factors were not in the log) is that the game adds the pillar to the picture, so the front and the back of the cylinder sum up. Since 0.8.12, when the game's destination factor is ONE, that draw is made with source alpha / inverse source alpha; any other factor is left alone. The log line `marker: the game blends it with source N, destination M (alpha test, cull)` records what the game really uses.

**Status.** the blending is confirmed by the reporter's log and screenshot (0.8.10); the look against the console is not settled (0.8.12 awaits his answer). Why the port puts some markers into the opaque pass was not looked for.

### Reflection bias matrix

**Cause.** FUN_006E07D0 asks for the width twice: the second call at 0x6E07F9 should be the height getter. Reflections are shifted slightly vertically.

**Fix.** The call target is corrected. Off by default until checked.

**Code.** `kSiteReflectionBias` and `ApplyGraphicsTweaks` in `src/modules/graphics_tweaks.cpp`. Setting: `[Graphics] ReflectionBiasFix=0`.

**Status.** not confirmed in the game.

---

## 22. Reports that were not a port defect, and one that is the mod's

### Neon green windows in a house interior (issue #8)

**Symptom.** In one house interior the windows glow neon green.

**Cause.** As far as the analysis goes, this is the game's own look: the scene's background colour seen through the glass. The issue arrived together with the `c8c48237` replacement being applied all over the town (section 16), so that was suspected first; nothing in the analysis ties the two.

**Fix.** None. The issue was closed as not the mod's.

**Evidence still missing.** The interior was not checked in a game without the mod.

**Status.** not confirmed in the game.

### Holes in a hotel corridor wall (issue #4)

**Symptom.** A hole in the wall of a hotel corridor.

**Cause.** The mod's own doing. The first suspect was the interior visibility bridge (`[World] InteriorVisibility`: the game's test FUN_006DBE40, called at 0x6D396F and 0x6D3D34, wrongly rejects props near walls and mirrors, and the mod bypasses it at one or both places). The reporter then found that the holes do not appear without the mod and that the indoor visibility setting changes nothing, which ruled that suspect out and pointed at the mod itself. The cause read from the code is the raised near plane of section 7: at 20 units a wall beside the camera in a narrow corridor lies in front of the plane and is not drawn.

**Fix.** Since 0.7.20 the game's own near plane is used indoors (section 7).

**Lesson.** The raised plane had been approved in the game for the far view it fixes; nobody had looked at it in a tight room. A global rendering change needs a check in the places it was not made for.

**Status.** not confirmed in the game: the issue stays open until the reporter says the holes are gone.

---

## 23. Debug tools used in these investigations

All are off by default, under `[Debug]` in `UltimateFix.ini`.

- **`FrameCapture=1`**, Numpad 0: the next frame is written draw by draw to `UltimateFix\capture_<time>\`: a text list of draws with their states, the disassembly of each shader, textures up to 1024 as PNG, and the finished frame. A RenderDoc-like capture for this Direct3D 9 game; it is how the PC smoke meshes and the river draws were read.
- **`TraceWater=1`**, Numpad 3, the *draw scan*: the game's draws of a frame are grouped by call site and pixel shader. The scan leaves out one group per frame and measures the brightness of the middle 64x64 pixels of the back buffer at Present (every 8th frame leaves out nothing, for the baseline). Groups whose absence brightens the middle are logged, and the three strongest are explained in `hunt_<caller>_<shader>.txt` with their textures. The tester used it to find the black shape behind the prologue door. Its own mistake: a `%+d` in a log format (the Windows `wsprintf` has no `+` flag) crashed the game at the end of a scan once.
- **`TraceWater=1`** also logs the water records, the constants of each distinct water draw, the frame's reflection source and the scene and event scripts running while the river is on screen.
- **`DumpTextures=1`**: section 17.
- **`SafeMode=1`** runs with fewer hooks; **`Bisect`** leaves hook groups out for one run.

Both capture tools shipped without a formal confirmation, though both were used successfully by the tester during the smoke investigation.

---

## 24. Sources in the code

| File | What it holds |
|---|---|
| `src/sites.h` | Every patched address with its expected bytes (`kOut*`, `kSiteSceneInitCall`, `kSitePostInitCall`, `kSiteStorage*`, `kShadowSites`, `kSiteAniso*`, `kSiteExposure*`, `kSiteCompositeDraw`, `kGaussCalls`, `kSiteFullQuad`, `kFarPlane`, `kSitePreResetCall`, `kCompositeShader`, `kCompositeAliasShader`) |
| `src/modules/output_resolution.cpp` | Back buffer of the output size, H and S states |
| `src/modules/render_scale.cpp` | Internal resolution, post storage buffers, shadow map size |
| `src/modules/blur_look.cpp` | Blur, bloom and DoF size compensation |
| `src/modules/graphics_tweaks.cpp` | Anisotropy, exposure factors, reflection bias, fullscreen edge fix, cascade bias |
| `src/modules/ssao.cpp` | The composite draw hook shared by AO, the Xbox look and the filters under the HUD |
| `src/modules/display.cpp` | Present hook, borderless window, extra swap chain, `PreResetHook` |
| `src/modules/texture_override.cpp` | Replacement by hash, dump, in-memory mipmaps call, smoke sheet, black shape, `c8c48237` rule, icon atlases, load timing |
| `src/mipgen.h` | Mip chain builder and DXT packer |
| `src/farshadow.h` | Token patch of the 24 sun shadow receivers |
| `src/softshadow.h` | The wider filter of the sun shadow in copies of the same shaders (`SoftShadows`) |
| `src/shadow_fit.h` | The steady cascade fit (`StableShadows`) |
| `src/modules/freecam.cpp` | Near plane (`GameNearBeforeBuild`) |
| `src/modules/world_distance.cpp`, `src/modules/world_extra.cpp` | Far planes; interior visibility bridge |
| `src/ui/overlay.cpp` | State block, post passes, FXAA-like pass, unsharp mask and RCAS, SSAO and HBAO, filters under the HUD, GPU timers, release before Reset |
| `src/ui/smaa.cpp`, `src/ui/smaa_shaders.h`, `src/smaa_lut.h` | SMAA 1x |
| `src/ui/xbox_look.cpp` | Composite copy: grading, 4-tap filter, smooth bloom, dither, TV gamma |
| `src/d3d/trace.cpp` | Device vtable hooks: shadow precision, shadow size constant, half-pixel constant, far shadow filter binding, river water, the objective's light pillar (`MarkerLightFix`), old smoke shader experiment, `FogFix`, frame capture, draw scan, water diagnostics |
| `src/modules/experimental.cpp` | Lamp light distance and the far end of the sun shadow (experimental; described in document 09) |
| `tests/test_farshadow.cpp`, `tests/mipgen_test.cpp`, `tests/test_smaa.cpp`, `tests/test_hash.cpp`, `tests/verify_sites.cpp` | Host tests |
