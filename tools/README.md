# Tools

Everything the project uses besides the mod itself: the readers of the game's file formats, the scripts that took the measurements quoted in the technical documents, and the helpers of the build.

**No game data is here.** Every script reads files from your own copy of the game (PC archives, an Xbox 360 dump, a frame capture) and takes their paths as arguments. The format readers need Python 3.8 or newer and nothing else. The three scripts of `capture/` that work on pictures need numpy and Pillow; two build helpers name their own needs below.

The formats were worked out by reading the game's code and checking against its data. Where a field is only a guess, the script's own header says so. A reader that was checked on every file of its kind says that too, with the count.

## Readers of the game's formats

| Script | Format | What it does | Checked on |
|---|---|---|---|
| [dpserial.py](dpserial.py) | `DPSerial.001/.002/.003`, the PC archives; their index is inside `DP.exe` | list, inspect and extract resources (unpacks the `XZP1` wrapper) | the index of 18,340 records |
| [dsb.py](dsb.py) | `*.DSB`, the event scripts (`6BSD`, version 11) | header, events, commands with the known opcode names; search by opcode; compare two builds of a script; also a library that writes scripts | all 617 version 11 scripts are written back byte for byte |
| [mes.py](mes.py) | `MES_ALL.MES`, the game's text | print records by id, search text | the US file, 17,237 records |
| [prm.py](prm.py) | `*.PRM`, parameter tables (items, cars, timetables, ...) | print a table; the file describes its own fields | all 410 files |
| [xop.py](xop.py) | `*.XOP`, what stands where in an area | records with position, rotation, scale and attributes; the boxes that start script events | all 99 files; attributes only partly understood |
| [screenpea.py](screenpea.py) | `SCREEN.PEA`, the picture table by area, set and hour | bloom, exposure key, soft focus, contrast, chroma, depth of field, colour offset | the PC file and the console's `screen.pkg` (identical) |
| [dpsave.py](dpsave.py) with [dpsave_map.tsv](dpsave_map.tsv) | `dp.sav`, the save file | every mapped field of every record | see [docs/technical/10-save-format.md](../docs/technical/10-save-format.md) |
| [d3d9dis.py](d3d9dis.py) | Direct3D 9 shader bytecode inside `DP.exe` | assembly listing with constant names; lists the variants of a shader table | the composite's table; the same output on the Steam and GOG executables |
| [xpc.py](xpc.py) | `*.XPC`, texture packs (`XPC2`) | lists and extracts the DDS textures; `inventory` makes a table of every texture of the game with the hash the mod looks replacements up by; `hash` gives that hash for any file | 3,812 of the 3,819 packs (the other seven are an older `XPC1` kind the script does not read); the hash against textures the game was logged replacing |
| [mes_dump.cpp](mes_dump.cpp) | `MES_ALL.MES` | every record in the form of the mod's text files (uses the mod's own `src/mes.h`) | |

Xbox 360 side (the comparison is [docs/technical/09-xbox-360-comparison.md](../docs/technical/09-xbox-360-comparison.md), section 14):

| Script | Format | What it does | Checked on |
|---|---|---|---|
| [x360pkg.py](x360pkg.py) | the disc's `.pkg` files: rows of ordinary resources | says what a package holds; unpacks `XZP1` blobs; splits `event.pkg` into scripts; compares scripts and blobs with the PC version | `event.pkg` (655 of 656 scripts equal the PC ones), `effect.pkg`, `light.pkg` |
| [xenosdis.py](xenosdis.py) | `compiled.pkg`: the console's shaders as Xenos microcode | lists the 9 sets and 992 shaders with their constant names; disassembles | all 992 shaders decode; the composite's arithmetic was confirmed on a captured frame (`capture/composite_check.py`) |

The usual first steps on PC data:

```
python3 tools/dpserial.py --exe DP.exe --arch <folder with DPSerial.00x> extract-all out --ext DSB
python3 tools/dsb.py dump out/UPDATA/EVENT/COMMON/0_0003.DSB 0 6
python3 tools/dsb.py op out/UPDATA/EVENT 3a
python3 tools/mes.py MES_ALL.MES 0x34A4
python3 tools/prm.py out/UPDATA/PRM/CARSPEC.PRM
```

## Texture packs

[texpack.py](texpack.py) builds a texture pack for the mod out of the game's own textures enlarged by a neural upscaler: it reads the packs with `xpc.py`, enlarges each different texture once, and writes `<hash>.dds` files with all their smaller levels, a `mod.ini` and a list of what it made into a folder that goes into `UltimateFix\mods`. `sheet` makes one before-and-after picture of chosen textures for judging a model by eye. The script's own header says what is done to each texture and why (transparency, tiling, tone, normal maps, the interface).

```
python3 tools/dpserial.py --exe DP.exe --arch <folder with DPSerial.00x> extract-all packs --ext XPC
python3 tools/xpc.py inventory packs textures.tsv
python3 tools/texpack.py sheet --packs packs --model model.onnx --out sheet.png --pick 7efc09de,dee7abaa
python3 tools/texpack.py build --packs packs --model model.onnx --out "HD-Field" --match BG/00/00/FIELD.XPC
```

It needs Pillow 11.2 or newer, numpy and onnxruntime, and a super-resolution model saved as ONNX (four times, input 1x3xHxW in 0..1); none comes with the mod. It was tried with Real-ESRGAN's two published models. Nothing of this has been seen in the game yet: the pictures were judged on the sheets only. A pack made this way consists of the game's pictures, so whether and how to share one is for whoever builds it to decide.

## Frame captures and measurements (`capture/`)

The console's picture was studied from RenderDoc captures of the Xbox 360 version running in an emulator. The `dump_*_rd.py` scripts run inside RenderDoc (Window, Python Shell, Run Script) and write a folder next to the capture; the others run anywhere on what was written.

| Script | What it does |
|---|---|
| [capture/dump_frame_rd.py](capture/dump_frame_rd.py) | a whole frame: every draw, the shaders, the textures as PNG |
| [capture/dump_post_rd.py](capture/dump_post_rd.py) | the post-processing passes with their constants and textures |
| [capture/dump_consts_rd.py](capture/dump_consts_rd.py), [dump_vsout_rd.py](capture/dump_vsout_rd.py), [dump_water_rd.py](capture/dump_water_rd.py) | constants and vertex outputs of chosen draws (the smoke), the river |
| [capture/rdc_sections.py](capture/rdc_sections.py), [rdc_lz4.c](capture/rdc_lz4.c) | read a `.rdc` without RenderDoc: list its sections, unpack the frame and find a constant buffer by four known floats |
| [capture/composite_check.py](capture/composite_check.py) | the console's composite formula evaluated on a frame's textures against the frame's final picture (the "median of 1.2 levels" of the documents) |
| [capture/blur_fit.py](capture/blur_fit.py) | which filter turns the console's sharp scene into its blurred copy |
| [capture/blur_sim.py](capture/blur_sim.py) | the arithmetic of the mod's ConsoleBlur pass on the console's own frame |

## Build helpers

| Script | What it does |
|---|---|
| [extract_lang.py](extract_lang.py) | collects the interface strings into `UltimateFix/lang/*.json`; `--check` is part of `make test` |
| [check_layout.py](check_layout.py) | every menu row must be placed in `src/ui/menu_layout.h`; part of `make test` |
| [gog_map.py](gog_map.py), [gog_apply.py](gog_apply.py), [gog_common.py](gog_common.py), `gog_map.json` | find every address the mod uses in the GOG executable and build the GOG copy of the code |
| [build_lab_dsb.py](build_lab_dsb.py) | builds the mod's own event script (number 900) into `src/lab_dsb.h`; without arguments it checks that the header is current (part of `make test`) |
| [make_glyph_atlas.py](make_glyph_atlas.py) | the gamepad button atlases from the Kenney Input Prompts pack (needs Pillow) |
| [gen_item_limits.py](gen_item_limits.py) | `src/item_limits.h` from the game's `ITEM.PRM` |
| [emu_resguard.py](emu_resguard.py) | runs the game's resource readers with and without the mod's guard in an x86 emulator (needs Unicorn) |
| [live_buffers_check.py](live_buffers_check.py) | the change of resolution and shadows in a running game, tried with the game's own code on a make-believe video card (needs Unicorn and `make menu-preview`) |
| [laa_patch.cpp](laa_patch.cpp), [ufx_play.cpp](ufx_play.cpp), [netbot.cpp](netbot.cpp), [textfix_check.cpp](textfix_check.cpp) | the large-address patcher, the launcher, a stand-in second player for multiplayer tests, a checker of text fix files |

## Credits

The Xenos microcode encoding in `xenosdis.py` was learnt from the Xenia emulator's description of it (`src/xenia/gpu/ucode.h`, BSD licence); no code of Xenia is included. RenderDoc is by Baldur Karlsson. Everything here is under the project's MIT licence.

## menu_preview/preview.py

Draws the F10 menu without the game: `make menu-preview` builds the mod's DLL with its symbols, the script runs the menu's real
32-bit code in unicorn, answers its Windows calls and paints its drawing calls with Pillow. It needs your own `DP.exe` and a folder
with `UltimateFix/fonts` and `UltimateFix/menu` (from `assets/`).

    python3 tools/menu_preview/preview.py DP.exe GAMEDIR OUTDIR script.txt

A script has one command a line: `lang en`, `back picture.jpg`, `open`, `key E`, `key CTRL F`, `pad RB`, `type ABC`, `mouse X Y`,
`click X Y`, `shot Name`, `text`. `SCALE=1.5` draws at 1920x1080. The before and after view and the game's own data are not there.
