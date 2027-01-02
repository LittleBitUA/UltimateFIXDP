# Cross-build of X3DAudio1_7.dll (32-bit Windows) with mingw-w64:  make
# Host check of every patch site against a real DP.exe:            make test DPEXE=/path/to/DP.exe
ifeq ($(origin CXX),default)
CXX := i686-w64-mingw32-g++
endif
HOSTCXX  ?= c++
OUT      := build
SRC      := src/main.cpp src/proxy.cpp src/log.cpp src/config.cpp src/pe.cpp src/patch.cpp src/rt.cpp \
            src/modules/qpc_time.cpp src/modules/zero_delta.cpp src/modules/saves.cpp src/modules/small_fixes.cpp src/modules/display.cpp src/modules/output_resolution.cpp src/modules/render_scale.cpp src/modules/world_distance.cpp src/modules/sony_layout.cpp src/d3d/trace.cpp src/modules/graphics_tweaks.cpp src/modules/gameplay.cpp src/modules/frame_pacer.cpp src/modules/camera_trace.cpp src/modules/input_auto.cpp src/modules/stick_profile.cpp src/modules/input_extras.cpp src/modules/crash_handler.cpp src/modules/world_extra.cpp src/modules/vehicle_triggers.cpp src/modules/vibration.cpp src/modules/xinput_input.cpp src/modules/dualsense.cpp src/modules/dualsense_out.cpp src/modules/adaptive_triggers.cpp src/modules/crash_guards.cpp src/modules/map_fix.cpp src/modules/freecam.cpp src/modules/ssao.cpp src/modules/blur_look.cpp src/modules/combat_strafe.cpp src/modules/world_alt3d.cpp src/modules/phys_freeze.cpp src/modules/frame_profile.cpp src/modules/cheats.cpp src/modules/launcher_install.cpp src/modules/cpu_tweaks.cpp src/modules/waypoint.cpp src/modules/texture_override.cpp src/ui/overlay.cpp src/ui/menu.cpp
SRC      += src/modules/studio_view.cpp src/modules/studio_edit.cpp
SRC      += src/modules/resource_guard.cpp src/modules/diagnostics.cpp
SRC      += src/modules/text_overlay.cpp src/modules/experimental.cpp
# SMAA 1x: the pass, its shader texts (src/ui/smaa_shaders.h) and its lookup tables (src/smaa_lut.h)
SRC      += src/ui/smaa.cpp
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -ffreestanding -fno-builtin -fno-exceptions -fno-rtti \
            -fno-threadsafe-statics -fno-asynchronous-unwind-tables -fno-unwind-tables \
            -fno-stack-protector -fno-tree-loop-distribute-patterns -fno-ident
LDFLAGS  := -shared -nostdlib -nostartfiles -Wl,-e,_DllEntry@12 -Wl,--kill-at -Wl,--dynamicbase \
            -Wl,--nxcompat -s
LIBS     := -lkernel32 -luser32 -lgdi32 -lgcc
SRC      += src/ui/xbox_look.cpp src/ui/hits.cpp
SRC      += src/modules/quick_turn.cpp
SRC      += src/modules/npc_map.cpp src/ui/residents.cpp
SRC      += src/modules/missions.cpp src/modules/world_stream.cpp src/modules/editor_server.cpp src/modules/net_coop.cpp src/modules/net_world.cpp src/modules/net_fight.cpp src/modules/net_race.cpp src/modules/net_place.cpp src/modules/net_save.cpp src/modules/net_story.cpp src/modules/net_foe.cpp src/modules/net_games.cpp src/modules/net_title.cpp src/modules/net_chat.cpp src/modules/two_windows.cpp
SRC      += src/modules/mods.cpp src/ui/mods_page.cpp src/ui/net_page.cpp src/modules/game_files.cpp src/modules/laa_self.cpp src/modules/updater.cpp
SRC      += src/modules/stability.cpp
SRC      += src/modules/game_sound.cpp
# community translations of the interface (src/l10n.h)
SRC      += src/ui/l10n.cpp
# updates of mods from GitHub (the rules of what they may hold: src/modcheck.h)
SRC      += src/modules/mod_update.cpp
# Resolution and shadows changed while the game runs
SRC      += src/modules/live_buffers.cpp src/modules/live_options.cpp
# [Debug] CharacterWatch
SRC      += src/modules/char_watch.cpp

all: $(OUT)/X3DAudio1_7.dll $(OUT)/ufx_laa.exe $(OUT)/ufx_play.exe

src/launcher_stub.h: $(OUT)/ufx_play.exe
	( echo "// Generated from build/ufx_play.exe by the Makefile: the quick-start launcher the mod puts in place of DPLauncher.exe."; \
	  echo "static const unsigned char kLauncherStub[] = {"; xxd -i < $< ; echo "};" ) > $@

# Every header the sources include (src/ui, src/d3d, src/modules too) and the Makefile itself (a flag change rebuilds).
# The two copies compile side by side under `make -j`.
$(OUT)/obj/done: $(SRC) src/launcher_stub.h $(wildcard src/*.h src/ui/*.h src/d3d/*.h src/modules/*.h) Makefile
	@mkdir -p $(OUT)/obj
	printf '%s\n' $(SRC) | xargs -P 6 -n 1 sh -c '$(CXX) $(CXXFLAGS) -c -o $(OUT)/obj/$$(basename $$0 .cpp).o $$0'
	@touch $@
$(OUT)/X3DAudio1_7.dll: $(OUT)/obj/done $(OUT)/gog.o src/proxy.def Makefile
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(patsubst %.cpp,$(OUT)/obj/%.o,$(notdir $(SRC))) $(OUT)/gog.o src/proxy.def $(LIBS)

# The GOG copy of the mod, linked into the same DLL (main.cpp picks one at start): the sources with the GOG addresses
# (tools/gog_apply.py), compiled into the namespace ufxgog; what is left global (extern "C" names) gets the prefix gog_.
# rt.cpp (memcpy and such) names no address and is not copied. This rule stands below the last "SRC +=".
CROSS   = $(patsubst %g++,%,$(CXX))
GOG_SRC = $(filter-out src/rt.cpp,$(SRC))
$(OUT)/gog.o: $(GOG_SRC) src/launcher_stub.h $(wildcard src/*.h src/ui/*.h src/d3d/*.h src/modules/*.h) tools/gog_apply.py tools/gog_common.py tools/gog_map.json Makefile
	@mkdir -p $(OUT)/gog/obj
	python3 tools/gog_apply.py $(OUT)/gog
	printf '%s\n' $(GOG_SRC) | xargs -P 6 -n 1 sh -c '$(CXX) $(CXXFLAGS) -Dufx=ufxgog -DUFX_GOG_COPY -c -o $(OUT)/gog/obj/$$(basename $$0 .cpp).o $(OUT)/gog/$$0'
	$(CROSS)ld -r -o $(OUT)/gog/all.o $(patsubst %.cpp,$(OUT)/gog/obj/%.o,$(notdir $(GOG_SRC)))
	$(CROSS)nm -g --defined-only $(OUT)/gog/all.o | awk '$$3 !~ /ufxgog|^\./ { n = $$3; if (sub(/^_/, "_gog_", n)) print $$3, n }' > $(OUT)/gog/rename.txt
	$(CROSS)objcopy --redefine-syms=$(OUT)/gog/rename.txt $(OUT)/gog/all.o $@

$(OUT)/ufx_laa.exe: tools/laa_patch.cpp Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 -Os -ffreestanding -fno-builtin -fno-exceptions -fno-rtti -fno-stack-protector -fno-ident \
	    -nostdlib -nostartfiles -Wl,-e,_Start -Wl,--subsystem,windows -s -o $@ tools/laa_patch.cpp -lkernel32 -luser32 -lgcc

# No link timestamp: the same source gives the same bytes, so the stub embedded in the DLL matches a ufx_play.exe of the
# same release (the DLL also recognises other releases by their texts, launcher_install.cpp).
$(OUT)/ufx_play.exe: tools/ufx_play.cpp Makefile
	@mkdir -p $(OUT)
	$(CXX) -std=c++17 -Os -ffreestanding -fno-builtin -fno-exceptions -fno-rtti -fno-stack-protector -fno-ident \
	    -nostdlib -nostartfiles -Wl,-e,_Begin -Wl,--subsystem,windows -Wl,--no-insert-timestamp -s -o $@ tools/ufx_play.cpp \
	    -lkernel32 -luser32 -lgcc

$(OUT)/verify_sites: tests/verify_sites.cpp src/sites.h src/story.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/verify_sites.cpp

$(OUT)/test_dsreport: tests/test_dsreport.cpp src/dsreport.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/test_dsreport.cpp

$(OUT)/test_hash: tests/test_hash.cpp src/hash.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/test_hash.cpp

$(OUT)/test_pacer: tests/test_pacer.cpp src/pacer.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/test_pacer.cpp

$(OUT)/test_stepplan: tests/test_stepplan.cpp src/stepplan.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/test_stepplan.cpp

# Part of `make test`, kept as a target of its own so that the list of the main rule does not grow by one more name per test.
test: test-stepplan
test-stepplan: $(OUT)/test_stepplan
	$(OUT)/test_stepplan

# The car stability rule (src/carstab.h) on a single-track car model: signs, limits, a car within its grip is left alone.
$(OUT)/test_carstab: tests/test_carstab.cpp src/carstab.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Isrc -o $@ tests/test_carstab.cpp

test: test-shadowfit
test-shadowfit: $(OUT)/test_shadow_fit
	$(OUT)/test_shadow_fit
$(OUT)/test_shadow_fit: tests/test_shadow_fit.cpp src/shadow_fit.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -O1 -Wall -o $@ tests/test_shadow_fit.cpp

test: test-carstab
test-carstab: $(OUT)/test_carstab
	$(OUT)/test_carstab

# The F10 menu's pad reader (src/menupad.h): edges, hold-to-repeat, the stick's hysteresis; part of `make test`.
$(OUT)/test_menupad: tests/test_menupad.cpp src/menupad.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Isrc -o $@ tests/test_menupad.cpp

test: test-menupad
test-menupad: $(OUT)/test_menupad
	$(OUT)/test_menupad

$(OUT)/test_surround: tests/test_surround.cpp src/surround.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/test_surround.cpp

# MES=/path/to/MES_ALL.MES also writes a real file as the tools' mes_all.json and reads that back: every record must come out as it is.
$(OUT)/test_mes: tests/test_mes.cpp src/mes.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Isrc -o $@ tests/test_mes.cpp

test: $(OUT)/test_mes

$(OUT)/test_l10n: tests/test_l10n.cpp src/l10n.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Isrc -o $@ tests/test_l10n.cpp

$(OUT)/test_modcheck: tests/test_modcheck.cpp src/modcheck.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Isrc -o $@ tests/test_modcheck.cpp

$(OUT)/test_recommend: tests/test_recommend.cpp src/recommend.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Isrc -o $@ tests/test_recommend.cpp

test: test-recommend
test-recommend: $(OUT)/test_recommend
	$(OUT)/test_recommend

test: test-modcheck
test-modcheck: $(OUT)/test_modcheck
	$(OUT)/test_modcheck

$(OUT)/test_viewblock: tests/test_viewblock.cpp src/viewblock.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_viewblock.cpp
test: test-viewblock
test-viewblock: $(OUT)/test_viewblock
	$(OUT)/test_viewblock studio/tests/block.bin

$(OUT)/test_planmap: tests/test_planmap.cpp src/planmap.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_planmap.cpp
test: test-planmap
test-planmap: $(OUT)/test_planmap
	$(OUT)/test_planmap $(DPEXE) $(GOGEXE)

$(OUT)/test_dpquest: tests/test_dpquest.cpp src/dpquest.h src/questgoal.h src/questsound.h src/scenebuild.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_dpquest.cpp

$(OUT)/test_netproto: tests/test_netproto.cpp tools/nettrail.h src/netproto.h src/netrace.h src/netplace.h src/netstory.h src/netfoe.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_netproto.cpp

# netbot: a stand-in for the second player (tools/netbot.cpp), for trying the multiplayer with one running game.
netbot: $(OUT)/netbot.exe
$(OUT)/netbot.exe: tools/netbot.cpp tools/nettrail.h src/netplay.h src/netproto.h src/netrace.h src/netplace.h src/netstory.h src/netfoe.h
	@mkdir -p $(OUT)
	$(CROSS)g++ -std=c++17 -O2 -Wall -Wextra -static -s -o $@ tools/netbot.cpp -lws2_32

test: test-netproto test-netstory test-netplay test-netfoe test-netgames test-netbody test-narrow
# A number too wide for its field of a message is cut off without a word: the doors' numbers were lost that way for two builds.
# The compiler says nothing of a 16-bit number shifted out of its own width, so those are looked for in the text.
test-narrow: $(OUT)/narrow
$(OUT)/narrow: $(wildcard src/modules/net_*.cpp) $(wildcard src/*.h src/modules/*.h) Makefile
	@mkdir -p $(OUT)
	@! grep -nE '\.a = .*<< *(16|24)' $(wildcard src/modules/net_*.cpp) src/netstory.h src/netplay.h
	@printf '%s\n' $(wildcard src/modules/net_*.cpp) | xargs -P 5 -n 1 sh -c '$(CXX) $(CXXFLAGS) -Wconversion -Werror=conversion -c -o /dev/null $$0' && echo "narrow: no number is cut off in the multiplayer's messages"
	@touch $@
test: test-livebuf
test-livebuf: $(OUT)/test_livebuf
	$(OUT)/test_livebuf
$(OUT)/test_livebuf: tests/test_livebuf.cpp src/livebuf.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_livebuf.cpp
test-netbody: $(OUT)/test_netbody
	$(OUT)/test_netbody
$(OUT)/test_netbody: tests/test_netbody.cpp src/netbody.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_netbody.cpp
test-netgames: $(OUT)/test_netgames
	$(OUT)/test_netgames
$(OUT)/test_netgames: tests/test_netgames.cpp src/netgames.h src/netstory.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_netgames.cpp
test-netfoe: $(OUT)/test_netfoe
	$(OUT)/test_netfoe
$(OUT)/test_netfoe: tests/test_netfoe.cpp src/netfoe.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_netfoe.cpp
test-netplay: $(OUT)/test_netplay
	$(OUT)/test_netplay
$(OUT)/test_netplay: tests/test_netplay.cpp src/netplay.h src/netstory.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_netplay.cpp
test-netstory: $(OUT)/test_netstory
	$(OUT)/test_netstory
$(OUT)/test_netstory: tests/test_netstory.cpp src/netstory.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_netstory.cpp
test-netproto: $(OUT)/test_netproto
	$(OUT)/test_netproto

# the console's spray of the shadows rebuilt from the PC game's green set (src/spray.h, issue 41)
$(OUT)/test_spray: tests/test_spray.cpp src/spray.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_spray.cpp
test: test-spray test-dxtsolid
test-spray: $(OUT)/test_spray
	$(OUT)/test_spray

$(OUT)/test_dxtsolid: tests/test_dxtsolid.cpp src/dxtsolid.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_dxtsolid.cpp
test: test-dxtsolid
test-dxtsolid: $(OUT)/test_dxtsolid
	$(OUT)/test_dxtsolid

# the table of switchable textures (LiveTextures), driven as texture_override.cpp drives it
$(OUT)/test_pairtable: tests/test_pairtable.cpp src/pairtable.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_pairtable.cpp

# The look-over of a mod's model: the Python test writes a made-up model (the game's own are not in the repository), checks
# tools/xmd.py on it and its copy of the rules; the C++ test then runs the DLL's rules on the same file.
$(OUT)/test_xmdcheck: tests/test_xmdcheck.cpp src/xmdcheck.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_xmdcheck.cpp
test: test-xmd
test-xmd: $(OUT)/test_xmdcheck
	python3 tests/test_xmd.py $(OUT)/synthetic.XMD
	$(OUT)/test_xmdcheck $(OUT)/synthetic.XMD $(OUT)/synthetic_rigid.XMD

# The remaster tool's own rules (tools/remaster.py); needs neither the game nor a video card.
test: test-remaster
test-remaster:
	python3 tests/test_remaster.py

# The corrections of the game's scripts. SCRIPTS=<folder UPDATA/EVENT of the unpacked game> also checks the table against the
# game's own files (they are not in the repository).
$(OUT)/test_scriptfix: tests/test_scriptfix.cpp src/scriptfix.h src/routinefix.h src/clothstep.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ tests/test_scriptfix.cpp
test: test-scriptfix
test-scriptfix: $(OUT)/test_scriptfix
	$(OUT)/test_scriptfix $(SCRIPTS)

test: test-pairtable
test-pairtable: $(OUT)/test_pairtable
	$(OUT)/test_pairtable

test: test-dpquest
test-dpquest: $(OUT)/test_dpquest
	$(OUT)/test_dpquest

test: test-l10n
test-l10n: $(OUT)/test_l10n
	$(OUT)/test_l10n
	python3 tools/extract_lang.py --check
	python3 tools/check_layout.py
	python3 tools/build_lab_dsb.py

# The SMAA shader bodies are written out as files and compiled into the test as C++ (tests/hlsl_host.h), so the test runs
# the very texts the DLL hands to the HLSL compiler.
$(OUT)/smaa_dump: tests/smaa_dump.cpp src/ui/smaa_shaders.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/smaa_dump.cpp

$(OUT)/smaa_edge_body.inc: $(OUT)/smaa_dump
	$(OUT)/smaa_dump $(OUT)

$(OUT)/test_smaa: tests/test_smaa.cpp tests/hlsl_host.h src/smaa_lut.h $(OUT)/smaa_edge_body.inc
	$(HOSTCXX) -std=c++17 -O2 -Isrc -I$(OUT) -o $@ tests/test_smaa.cpp

# Optional second opinion on the syntax of the SMAA shaders: glslang's HLSL front end (not the compiler of d3dx9_43 that the
# game machine uses, and not part of "make test"):  make hlslcheck GLSLANG=/path/to/glslang
$(OUT)/dump_stub: src/locksnap.h

hlslcheck: $(OUT)/smaa_edge_body.inc
	for f in edge weight blend; do "$(GLSLANG)" -D -S frag -e main --hlsl-dx9-compatible -V -o $(OUT)/smaa_$$f.spv $(OUT)/smaa_$$f.hlsl || exit 1; done

$(OUT)/dump_stub: tests/dump_stub.cpp src/stubs.h src/sites.h src/carcam.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/dump_stub.cpp

test: $(OUT)/test_smaa
test: $(OUT)/verify_sites $(OUT)/dump_stub $(OUT)/test_pacer $(OUT)/test_hash $(OUT)/test_dsreport $(OUT)/test_surround
	$(OUT)/test_surround
	$(OUT)/test_smaa
	$(OUT)/test_pacer
	$(OUT)/test_hash
	$(OUT)/test_dsreport
	$(OUT)/test_mes $(if $(MES),"$(MES)")
	$(OUT)/verify_sites "$(DPEXE)"
	@if python3 -c "import capstone" 2>/dev/null; then python3 tools/check_calls.py "$(DPEXE)"; else echo "capstone is not installed: the arguments of the calls into the game were not checked"; fi
	@if [ -n "$(GOGEXE)" ]; then python3 tools/gog_apply.py $(OUT)/gogtest && $(HOSTCXX) -std=c++17 -I$(OUT)/gogtest/src -o $(OUT)/verify_sites_gog tests/verify_sites.cpp && $(OUT)/verify_sites_gog "$(GOGEXE)" | tail -n 2; else echo "GOGEXE not given: the GOG sites were not checked"; fi
	$(OUT)/dump_stub $(OUT)/zero_delta_stub.bin $(OUT)/scale_thunk.bin $(OUT)/backbuffer_thunk.bin $(OUT)/hud_stub.bin $(OUT)/diff_store.bin $(OUT)/title_dialog.bin $(OUT)/aim_h.bin $(OUT)/aim_v.bin $(OUT)/stick_orig.bin $(OUT)/aim_shape.bin $(OUT)/vis_bridge.bin $(OUT)/trig1.bin $(OUT)/trig2.bin $(OUT)/trig3.bin $(OUT)/nav1.bin $(OUT)/nav2.bin $(OUT)/cambridge.bin $(OUT)/strafebridge.bin $(OUT)/entryhook.bin

# The resource read guard's decisions, the unpack loop against the host's zlib (runs before the other tests).
$(OUT)/test_resguard: tests/test_resguard.cpp src/resguard.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/test_resguard.cpp -lz

test_resguard: $(OUT)/test_resguard
	$(OUT)/test_resguard

test: test_resguard
.PHONY: test_resguard

# The residents' timetable lookup (src/schedule.h, used by modules/npc_map.cpp), part of "make test".
$(OUT)/test_schedule: tests/test_schedule.cpp src/schedule.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Isrc -o $@ tests/test_schedule.cpp

test-schedule: $(OUT)/test_schedule
	$(OUT)/test_schedule

test: test-schedule

# FarShadowFilter's token patch (src/farshadow.h) on the 24 sun shadow shaders of the DP.exe given as DPEXE, part of "make test".
$(OUT)/test_farshadow: tests/test_farshadow.cpp src/farshadow.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Isrc -o $@ tests/test_farshadow.cpp

test-farshadow: $(OUT)/test_farshadow
	$(OUT)/test_farshadow "$(DPEXE)"

test: test-farshadow

# SoftShadows' token patch (src/softshadow.h) on the same 24 shaders, against the bytecode tests/softshadow_check.py builds and
# runs in its own interpreter of ps_3_0 (that script needs only the DP.exe and runs in "make test-softshadow" too).
$(OUT)/test_softshadow: tests/test_softshadow.cpp src/softshadow.h
	@mkdir -p $(OUT)
	$(HOSTCXX) -std=c++17 -Wall -Wextra -Isrc -o $@ tests/test_softshadow.cpp

test-softshadow: $(OUT)/test_softshadow
	$(OUT)/test_softshadow "$(DPEXE)"
	@if [ -f "$(DPEXE)" ]; then python3 tests/softshadow_check.py "$(DPEXE)"; else echo "softshadow_check: no DP.exe given, skipped"; fi

test: test-softshadow

clean:
	rm -rf $(OUT)

.PHONY: all test test-stepplan test-menupad test-carstab clean hlslcheck test-schedule

# The menu's code as a DLL for tools/menu_preview/preview.py: symbols kept, the drawing calls not inlined.
PREVIEW_UI := $(filter src/ui/%,$(SRC))
menu-preview: $(OUT)/obj/done $(OUT)/gog.o
	@mkdir -p $(OUT)/preview
	printf '%s\n' $(PREVIEW_UI) | xargs -P 6 -n 1 sh -c '$(CXX) $(filter-out -O2,$(CXXFLAGS)) -O1 -fno-inline -fno-ipa-sra -fno-ipa-cp -c -o $(OUT)/preview/$$(basename $$0 .cpp).o $$0'
	$(CXX) $(CXXFLAGS) $(filter-out -s,$(LDFLAGS)) -o $(OUT)/preview/menu.dll $(foreach s,$(SRC),$(if $(filter $(s),$(PREVIEW_UI)),$(OUT)/preview,$(OUT)/obj)/$(notdir $(s:.cpp=.o))) $(OUT)/gog.o src/proxy.def $(LIBS)
