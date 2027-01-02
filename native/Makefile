# SPDX-License-Identifier: GPL-2.0-or-later
# d1native - standalone loader for the Destiny 1 PS4 executable (Linux x86-64 only)
#
#   make                                  build ./d1native
#   make -j6 d1native-dev                 incremental debug build without LTO or PGO
#   make NAMES=../emulator/src/core/aerolib/aerolib.inl
#                                         ...with readable function names in the logs
#   ./d1native /path/to/CUSA00219         run against your own copy of the game
#   make PGO=gen                          instrumented build (profile written to PGO_DIR=$D1_PGO_DIR)
#   make PGO=use                          rebuild optimised with that profile
#   ./gcndis <capture dir>                disassemble a frame capture's shaders (also built by make)

CC ?= gcc
CFLAGS ?= -O3 -g
CFLAGS += -fPIE -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-missing-field-initializers -mstackrealign -fno-omit-frame-pointer -Ibuild -Isrc
LDFLAGS += -pthread -pie -ldl -lm
NAMES ?=
SRCS := src/loader.c src/fsr.c src/d1scene.c src/upscale.c src/upscale_xess.c src/upscale_pass.c src/d1upscale.c src/d1rate.c src/detour.c src/d1guard.c src/d1ammo.c src/settings.c src/ui.c src/d1mouse.c src/d1tele.c src/d1mission.c src/d1prompts.c src/shadnet.c src/gcn_tile.c src/hle_kernel.c src/hle_system.c src/hle_av.c src/hle_gpu.c src/drawq.c src/recpool.c src/input.c src/hle_net.c src/gpu_capture.c \
        src/vk.c src/draw.c src/render.c src/gcn.c src/gcn_translate.c src/spirv.c

SRCS += src/d1interp.c src/d1precomp.c src/d1jobs.c src/d1mods.c src/d1abilities.c src/d1sprint.c src/d1sparrow.c src/d1damage.c src/d1camera.c src/d1play.c src/d1discord.c src/d1travel.c src/d1bots.c src/d1again.c
# A lab build loads a library of your own again while the game runs (src/d1lab.h). `make clean` when you switch.
ifdef LAB
SRCS += src/d1lab.c
CFLAGS += -DD1_LAB
endif

# mods (../mods/runtime, C with quickjs-ng): linked into the game; the rules are at the end
MODS := ../mods/runtime
QJS ?= $(MODS)/third_party/quickjs-ng
MOD_OBJS := build/mods/d1mod.o build/mods/d1mod_os.o build/mods/quickjs.o
CFLAGS += -I$(MODS)

all: d1native gcndis gcnxlate

d1native d1native-dev: src/d1preview.h src/input_timing.h src/d1pacer.h

.PHONY: check-interp
check-interp: build/interp_test build/preview_test build/input_latency_test build/display_pacer_test build/display_cap_test build/normalized_test build/event_queue_test build/kernel_hle_test build/render_guard_test build/stage_key_test build/audio_port_lifetime_test build/np_id_test build/sysevent_test build/swapchain_test build/video_gamma_test build/earlyz_test build/controls_replay_test build/sdl_lookup_test build/mouse_device_test build/win_compat_test build/wx_trampoline_test build/mods_glue_test build/again_test
	./build/again_test
	./build/win_compat_test
	./build/wx_trampoline_test
	./build/controls_replay_test
	./build/mods_glue_test
	./build/sdl_lookup_test
	./build/mouse_device_test
	./build/interp_test
	./build/preview_test
	./build/input_latency_test
	./build/display_pacer_test
	./build/stage_key_test
	./build/audio_port_lifetime_test
	./build/swapchain_test
	env -u D1_GCN_UNORM_PACK ./build/normalized_test
	D1_GCN_UNORM_PACK=0 ./build/normalized_test signed
	./build/event_queue_test
	./build/kernel_hle_test
	./build/np_id_test
	./build/sysevent_test
	./build/video_gamma_test
	./build/render_guard_test
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	    env -u D1_NO_EARLYZ_OPT ./build/earlyz_test --dump "$$tmp"; \
	    D1_NO_EARLYZ_OPT=1 ./build/earlyz_test no-earlyz --dump "$$tmp"; \
	    if command -v spirv-val >/dev/null 2>&1; then \
	        for f in "$$tmp"/*.spv; do spirv-val --target-env vulkan1.2 "$$f"; done; \
	    fi
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	    env -i ./build/display_cap_test "$$tmp"

build/win_compat_test: tools/win_compat_test.c src/guest_fmt.h src/guest_time.h src/d1_ticks.h $(wildcard src/hle_*.c)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $<

build/wx_trampoline_test: tools/wx_trampoline_test.c src/detour.c src/d1interp.c src/d1tele.c src/trampoline.h src/d1rules.h src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< src/d1tele.c -pthread -lm

build/event_queue_test: tools/event_queue_test.c src/hle_kernel.c src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -lm

build/kernel_hle_test: tools/kernel_hle_test.c src/hle_kernel.c src/d1.h src/guest_time.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -lm

build/np_id_test: tools/np_id_test.c src/hle_net.c src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -ldl -lm

build/again_test: tools/again_test.c src/d1again.c src/d1again.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $< -pthread

build/sysevent_test: tools/sysevent_test.c src/hle_system.c src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -ldl -lm

build/video_gamma_test: tools/video_gamma_test.c src/hle_gpu.c src/d1.h src/render_int.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -lm

build/render_guard_test: tools/render_guard_test.c src/loader.c src/d1guard.c src/detour.c src/trampoline.h src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< src/detour.c -pthread -ldl -lm

build/display_cap_test: tools/display_cap_test.c src/settings.c src/settings.h src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $< src/settings.c -lm

build/stage_key_test: tools/stage_key_test.c src/render_int.h src/d1.h src/gcn_translate.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $<

build/display_pacer_test: tools/display_pacer_test.c src/d1rate.c src/d1ticks.h src/detour.c src/d1pacer.h src/d1rules.h src/d1.h src/settings.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -lm

build/input_latency_test: tools/input_latency_test.c src/d1mouse.c
build/interp_test: tools/interp_test.c
build/audio_port_lifetime_test: tools/audio_port_lifetime_test.c src/hle_av.c
build/interp_test build/input_latency_test build/audio_port_lifetime_test: src/d1interp.c src/trampoline.h src/d1.h src/d1preview.h src/input_timing.h src/settings.h src/ui.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ tools/$(@F).c -pthread -lm

build/preview_test: tools/preview_test.c src/d1preview.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $< -lm

gcndis: tools/gcndis.c src/gcn.c src/gcn.h
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -o $@ tools/gcndis.c src/gcn.c

XLATE = src/gcn_translate.c src/spirv.c src/gcn.c
gcnxlate: tools/gcnxlate.c $(XLATE) src/gcn_translate.h src/spirv.h src/gcn.h
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -o $@ tools/gcnxlate.c $(XLATE) -lm

# One object per source (make -jN builds them side by side; headers are tracked by -MMD), linked
# with link-time optimisation so small helpers inline across files (memory checks in draw
# recording, for one). LTO= (empty) turns it off.
LTO ?= -flto=auto
PGO ?=
PGO_DIR ?= $(D1_PGO_DIR)
ifeq ($(PGO),gen)
PGOFLAGS := -fprofile-generate=$(abspath $(PGO_DIR)) -DD1_PGO_GEN
else ifeq ($(PGO),use)
# threads update the counters without locks; code the run never reached stays optimised for speed
PGOFLAGS := -fprofile-use=$(abspath $(PGO_DIR)) -fprofile-correction -fprofile-partial-training -Wno-coverage-mismatch
endif
ifneq ($(PGO),)
ifeq ($(PGO_DIR),)
$(error PGO=$(PGO) needs PGO_DIR or D1_PGO_DIR, the profile folder)
endif
endif
# rewritten only when the mode changes: a gen, use or plain build then recompiles everything, at the
# same object paths (gcc names the profile files after them)
$(shell mkdir -p build; echo '$(PGOFLAGS)' | cmp -s - build/pgo-mode || echo '$(PGOFLAGS)' > build/pgo-mode)

# Switching targets must not mix debug and optimised objects. Both builds
# use the same generated tables and uninstrumented mod runtime.
OBJS := $(SRCS:src/%.c=build/obj/%.o)
DEV_OBJS := $(SRCS:src/%.c=build/dev/%.o)
$(OBJS): build/obj/%.o: src/%.c
$(DEV_OBJS): build/dev/%.o: src/%.c
$(OBJS) $(DEV_OBJS): | build/hle_table.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(NATIVE_OPT) -MMD -MP -c -o $@ $<

ifeq ($(shell uname -s),Darwin)
# Apple Silicon: the game's code goes through the emulator's translator, which takes the place of stub.S. Its libraries
# are the emulator's (EXTERNALS; build ZYDIS_LIBS there first, or point them elsewhere).
EXTERNALS ?= ../emulator/externals
ZYDIS_LIBS ?= ../emulator/build-arm64/externals/zydis/libZydis.a ../emulator/build-arm64/externals/zydis/zycore/libZycore.a
LTO := -flto=thin
CFLAGS := $(filter-out -mstackrealign -fPIE,$(CFLAGS)) -include mac/mac_compat.h -Imac -Imac/include -isystem $(EXTERNALS)/vulkan-headers/include -Wno-format -Wno-unused-const-variable
LDFLAGS := -lc++ -framework CoreFoundation -framework Foundation -framework Metal $(ZYDIS_LIBS)
MAC_CXXFLAGS := -std=c++23 -O2 -g -fno-omit-frame-pointer -Imac/shim -I../emulator/src -isystem $(EXTERNALS)/fmt/include -isystem $(EXTERNALS)/zydis/include \
	-isystem $(EXTERNALS)/zydis/dependencies/zycore/include -DFMT_HEADER_ONLY -Wall -Wno-bitwise-op-parentheses
MAC_OBJS := build/mac/jit_glue.o build/mac/guest_cpu.o build/mac/mac_sys.o build/mac/pixel_to_compute.o build/mac/rect_vertex.o build/mac/gpu_awake.o build/mac/hitch.o build/mac/bots_port.o
build/mac/guest_cpu.o: ../emulator/src/core/arm64/guest_cpu.cpp $(wildcard ../emulator/src/core/arm64/*)
build/mac/jit_glue.o: mac/jit_glue.cpp ../emulator/src/core/arm64/guest_cpu.h
build/mac/guest_cpu.o build/mac/jit_glue.o:
	@mkdir -p $(@D)
	$(CXX) $(MAC_CXXFLAGS) -c -o $@ $(filter %.cpp,$^)
build/mac/rect_vertex.o: mac/rect_vertex.cpp mac/rect_vertex.h
build/mac/pixel_to_compute.o: mac/pixel_to_compute.cpp mac/pixel_to_compute.h
build/mac/rect_vertex.o build/mac/pixel_to_compute.o:
	@mkdir -p $(@D)
	$(CXX) -std=c++23 -O2 -g -Wall -isystem $(EXTERNALS)/sirit/externals/SPIRV-Headers/include -c -o $@ $(filter %.cpp,$^)
build/mac/mac_sys.o: mac/mac_sys.c mac/mac_compat.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<
build/mac/bots_port.o: mac/bots_port.c mac/mac_compat.h mac/mac_jit.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<
build/mac/hitch.o: mac/hitch.c
	@mkdir -p $(@D)
	clang -O2 -g -std=gnu11 -Wall -c -o $@ $<
build/mac/gpu_awake.o: mac/gpu_awake.m
	@mkdir -p $(@D)
	clang -fobjc-arc -O2 -g -Wall -c -o $@ $<
$(OBJS) $(DEV_OBJS): mac/mac_compat.h
OBJS += $(MAC_OBJS)
DEV_OBJS += $(MAC_OBJS)

# FSR 3.1.4 as a Mac library (AMD's SDK 1.1.4 behind the ffx_api interface): the
# upscaler shaders compiled with glslangValidator into build/fsr3, the ffx-api and
# its VK backend into libd1fsr3.dylib, plus a smoke test. Not a default target;
# the provider list is ours (fsr3_provider.cpp) and the blob lookup serves the
# glslang compiled tables instead of AMD's offline compiled ones.
ifneq ($(filter fsr3-mac,$(MAKECMDGOALS)),)
ifeq ($(strip $(FFX_SDK)),)
$(error fsr3-mac needs FFX_SDK, AMD's fidelityfx-sdk-1.1.4 tree)
endif
endif
FSR3_CXXFLAGS := -std=c++17 -O2 -g -fPIC -fms-extensions -DFFX_BACKEND_VK=1 -include mac/fsr3/fsr3_compat.h \
	-Ibuild/fsr3 -I$(FFX_SDK)/ffx-api/include -I$(FFX_SDK)/ffx-api/src -I$(FFX_SDK)/sdk/include \
	-I$(FFX_SDK)/sdk/src/components/fsr3upscaler -I$(FFX_SDK)/sdk/src/backends/shared \
	-I$(FFX_SDK)/sdk/src/shared -I/opt/homebrew/include -Wall -Wno-deprecated-declarations
FSR3_OBJS := build/fsr3/ffx_api.o build/fsr3/ffx_provider_fsr3upscale.o build/fsr3/backends.o \
	build/fsr3/validation.o build/fsr3/ffx_fsr3upscaler.o build/fsr3/ffx_assert.o build/fsr3/ffx_message.o \
	build/fsr3/ffx_object_management.o build/fsr3/ffx_breadcrumbs_list.o build/fsr3/ffx_vk.o \
	build/fsr3/fsr3_blobs.o build/fsr3/fsr3_provider.o build/fsr3/fsr3_vulkan.o

build/fsr3/ffx_api.o build/fsr3/ffx_provider_fsr3upscale.o build/fsr3/backends.o build/fsr3/validation.o: build/fsr3/%.o: $(FFX_SDK)/ffx-api/src/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(FSR3_CXXFLAGS) -c -o $@ $<
build/fsr3/ffx_fsr3upscaler.o: build/fsr3/%.o: $(FFX_SDK)/sdk/src/components/fsr3upscaler/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(FSR3_CXXFLAGS) -c -o $@ $<
build/fsr3/ffx_assert.o build/fsr3/ffx_message.o build/fsr3/ffx_object_management.o \
build/fsr3/ffx_breadcrumbs_list.o: build/fsr3/%.o: $(FFX_SDK)/sdk/src/shared/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(FSR3_CXXFLAGS) -c -o $@ $<
# Apple silicon has one memory type, local and host visible at once; AMD's search refuses it for textures.
# The copy takes it when there is no purely local one (the build stops if AMD's line changes).
build/fsr3/ffx_vk.cpp: $(FFX_SDK)/sdk/src/backends/vk/ffx_vk.cpp Makefile
	@mkdir -p build/fsr3
	sed 's/if (requestedProperties == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT \&\& (/if (bestCandidate != UINT32_MAX \&\& requestedProperties == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT \&\& (/' $< > $@.tmp
	test "$$(grep -c 'if (bestCandidate != UINT32_MAX && requested' $@.tmp)" = 1 && mv $@.tmp $@
# a changed flag rebuilds them all: a stale object with another wchar_t size matches no name
$(FSR3_OBJS): Makefile mac/fsr3/fsr3_compat.h
build/fsr3/ffx_vk.o: FSR3_CXXFLAGS += -I$(FFX_SDK)/sdk/src/backends/vk
build/fsr3/ffx_vk.o: build/fsr3/%.o: build/fsr3/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(FSR3_CXXFLAGS) -c -o $@ $<
build/fsr3/fsr3_provider.o: build/fsr3/fsr3_blobs.h
build/fsr3/fsr3_provider.o build/fsr3/fsr3_vulkan.o: build/fsr3/%.o: mac/fsr3/%.cpp mac/fsr3/fsr3_compat.h
	@mkdir -p $(@D)
	$(CXX) $(FSR3_CXXFLAGS) -c -o $@ $<
build/fsr3/fsr3_blobs.o: build/fsr3/fsr3_blobs.cpp build/fsr3/fsr3_blobs.h
	@mkdir -p $(@D)
	$(CXX) $(FSR3_CXXFLAGS) -c -o $@ $<

build/fsr3/fsr3_blobs.h: mac/fsr3/gen_shaders.py
	@mkdir -p build/fsr3
	FFX_SDK=$(FFX_SDK) python3 mac/fsr3/gen_shaders.py > build/fsr3/gen.log 2>&1; status=$$?; cat build/fsr3/gen.log; exit $$status
build/fsr3/fsr3_blobs.cpp: build/fsr3/fsr3_blobs.h
	@true

build/fsr3/libd1fsr3.dylib: $(FSR3_OBJS)
	$(CXX) -dynamiclib -o $@ $(FSR3_OBJS) -lc++

build/fsr3/fsr3_mac_test: mac/fsr3/fsr3_mac_test.c
	@mkdir -p $(@D)
	$(CXX) -O2 -g -std=c++17 -fms-extensions -x c++ -Wall -o $@ $< -include mac/fsr3/fsr3_compat.h \
	-I/opt/homebrew/include -I$(FFX_SDK)/ffx-api/include -I$(FFX_SDK)/sdk/include -Wl,-rpath,/opt/homebrew/lib

.PHONY: fsr3-mac
fsr3-mac: build/fsr3/libd1fsr3.dylib build/fsr3/fsr3_mac_test
	./build/fsr3/fsr3_mac_test
else
OBJS += build/obj/stub.o
DEV_OBJS += build/dev/stub.o
endif

OBJS += build/obj/hle_table.o build/obj/nid_names.o
DEV_OBJS += build/dev/hle_table.o build/dev/nid_names.o
NATIVE_OPT = $(LTO) $(PGOFLAGS)
$(DEV_OBJS) d1native-dev: NATIVE_OPT := -Og

build/obj/hle_table.o build/dev/hle_table.o: build/hle_table.c  # no LTO: it only takes addresses (declared loosely)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<
build/obj/nid_names.o build/dev/nid_names.o: build/hle_table.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(NATIVE_OPT) -c -o $@ build/nid_names.c
build/obj/stub.o build/dev/stub.o: src/stub.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

$(OBJS): build/pgo-mode

d1native: $(OBJS) $(MOD_OBJS)
d1native-dev: $(DEV_OBJS) $(MOD_OBJS)
d1native d1native-dev:
	$(CC) $(CFLAGS) $(NATIVE_OPT) -o $@ $(filter %.o,$^) $(LDFLAGS)

-include $(wildcard build/obj/*.d build/dev/*.d)

build/hle_table.c: gen_hle.py $(SRCS)
	@mkdir -p build
	python3 gen_hle.py build $(SRCS) $(if $(NAMES),--names $(NAMES))

# Run the launcher adapter with a settings-only executable in an empty directory.
.PHONY: check-settings
check-settings: build/settings_test
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	cp d1native-emu.sh "$$tmp/"; cp $< "$$tmp/d1native"; \
	for phase in save reload; do \
	    env -i PATH="$$PATH" HOME="$$tmp" D1_GAMEMODE=0 D1_FPS=60 D1_FPS60=1 D1_USER_NAME=test \
	        SETTINGS_TEST=$$phase bash "$$tmp/d1native-emu.sh" -g "$$tmp/eboot.bin"; \
	done
	bash tools/gamemode_test.sh

build/settings_test: tools/settings_test.c src/settings.c src/d1mission.c src/d1mission.h src/ui.c src/d1bots.h src/settings.h src/ui.h src/d1.h $(MOD_OBJS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< src/settings.c src/d1mission.c $(MOD_OBJS) $(LDFLAGS)

# needs the Vulkan headers/loader (Fedora: vulkan-loader-devel)
xlate_vktest: tools/xlate_vktest.c $(XLATE) src/gcn_translate.h src/spirv.h src/gcn.h
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers -o $@ tools/xlate_vktest.c $(XLATE) -lvulkan -lm

build/controls_replay_test: tools/controls_replay_test.c src/input.c src/d1mouse.c src/settings.c src/d1.h src/settings.h src/ui.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -ldl -lm

build/mods_glue_test: tools/mods_glue_test.c src/input.c src/d1mouse.c src/settings.c src/d1mods.c src/d1mods.h src/d1abilities.c src/d1abilities.h src/d1sprint.h src/d1sparrow.h src/d1rules.h src/d1travel.c src/d1travel.h src/d1again.c src/d1again.h src/ui.h $(MOD_OBJS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -DD1MOD_DEV -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< $(MOD_OBJS) -pthread -ldl -lm

build/mouse_device_test: tools/mouse_device_test.c src/d1mouse.c src/d1.h src/settings.h src/ui.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -lm

build/sdl_lookup_test: tools/sdl_lookup_test.c src/input.c src/d1.h src/settings.h src/ui.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -ldl -lm

build/swapchain_test: tools/swapchain_test.c src/vk.c src/vk_int.h src/d1.h src/settings.h src/ui.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -ldl -lm

# needs a Vulkan device (lavapipe works), so not part of check-interp
fsr_test: tools/fsr_test.c src/fsr.c src/spirv.c src/fsr.h src/spirv.h
	$(CC) $(CPPFLAGS) -O2 -g -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers -o $@ tools/fsr_test.c src/fsr.c src/spirv.c -lvulkan -lm

# AMD's FSR 3.1 for Linux, from AMD's source: needs the network and glslang-tools (fsr31/build.sh). d1native runs without it.
.PHONY: fsr31
fsr31:
	bash fsr31/build.sh

clean:
	rm -rf build d1native d1native-dev gcndis gcnxlate xlate_vktest fsr_test libd1fsr3.so libd1fsr3.LICENSE.txt

.PHONY: all clean

# Discover offline programs by convention. New standalone tests need no registration;
# add a build rule for extra sources or a run rule for a special fixture. longjmp_test
# requires a private libc.prx. lock_test, low_room_test and udp_reset_test check Win32 semantics.
CHECK_TESTS := $(notdir $(basename $(wildcard tools/*test.c)))
DRAW_TESTS := pass_merge_test reader_test direct_vsharp_test copy_spare_test tex_evict_test eds3_gpl_test record_parallel_test
# run by check-interp and check-settings on Linux, with rules of their own above
CHECK_INTERP := audio_port_lifetime_test controls_replay_test display_cap_test display_pacer_test earlyz_test event_queue_test input_latency_test interp_test \
    again_test kernel_hle_test mods_glue_test mouse_device_test normalized_test np_id_test preview_test sysevent_test render_guard_test sdl_lookup_test settings_test stage_key_test swapchain_test video_gamma_test win_compat_test wx_trampoline_test
CHECK_PLATFORM ?= $(if $(filter Windows_NT,$(OS)),windows,linux)
ifeq ($(CHECK_PLATFORM),windows)
# These tests use Linux interfaces/adapters or a Vulkan software device on Linux CI.
# clock_hooks_test, film_fov_test and scene_test need the executable's own addresses, which a test program on Windows doesn't get.
CHECK_SKIP := longjmp_test upscale_test upscale_fsr_test net_bind_test fsr_test xlate_vktest settings_path_test cvars_test http_body_test shader_lookup_test shader_reuse_test button_picture_test clock_hooks_test film_fov_test scene_test staging_spill_test precomp_test $(DRAW_TESTS) $(filter-out kernel_hle_test preview_test win_compat_test,$(CHECK_INTERP))
CHECK_SUFFIX := .exe
CHECK_WIN_FLAGS := -Isrc/win32 -include d1_win.h
CHECK_WIN_LIBS := -pthread -lshell32 -lws2_32
else ifeq ($(CHECK_PLATFORM),linux)
CHECK_SKIP := longjmp_test lock_test udp_reset_test low_room_test $(CHECK_INTERP)
else
$(error unsupported CHECK_PLATFORM=$(CHECK_PLATFORM))
endif

CHECK_NAMES := $(filter-out $(CHECK_SKIP),$(CHECK_TESTS))
CHECK_RUNS := $(addprefix run-offline-,$(CHECK_NAMES))
.PHONY: check $(CHECK_RUNS)
ifeq ($(CHECK_PLATFORM),linux)
# Link a small existing Vulkan test first so a missing loader fails early.
# Leave the test run in its usual place and respect the selected test set.
check: $(if $(filter fsr_test,$(CHECK_NAMES)),build/check/fsr_test) check-interp check-settings
endif
check: $(CHECK_RUNS)
$(filter-out run-offline-xlate_vktest run-offline-settings_path_test,$(CHECK_RUNS)): run-offline-%: build/check/%$(CHECK_SUFFIX)
	./$<

run-offline-xlate_vktest: xlate_vktest
	./$<
	D1_DIRECT_VSHARP=1 ./$<
	D1_DIRECT_VSHARP=1 X8=1 ./$<
	D1_DIRECT_VSHARP=1 VERTEX=1 ./$<
	D1_SHADER_IFS=0 ./$<

run-offline-settings_path_test: build/check/settings_path_test
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; env -i ./$< "$$tmp"

# Share the translator across offline tests. Keep the platform flags and assertions
# separate from the LTO/PGO objects linked into d1native and the standalone tools.
TEST_XLATE := $(patsubst src/%.c,build/check/$(CHECK_PLATFORM)/%.o,$(XLATE))
$(TEST_XLATE): build/check/$(CHECK_PLATFORM)/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $(CHECK_WIN_FLAGS) -MMD -MP -c -o $@ $<
-include $(TEST_XLATE:.o=.d)

build/normalized_test build/earlyz_test: build/%: tools/%.c $(TEST_XLATE)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $^ -lm

# Changes to embedded implementation files must rebuild the corresponding tests.
build/check/http_body_test: src/hle_net.c
build/check/shader_lookup_test: src/render.c
build/check/pad_select_test$(CHECK_SUFFIX): src/pad_select.h
build/check/geo_slots_test$(CHECK_SUFFIX): src/geo_slots.h
build/check/clock_test$(CHECK_SUFFIX): src/d1clock.h
build/check/clock_hooks_test$(CHECK_SUFFIX): src/d1clock.h src/d1rate.c src/d1ticks.h src/d1pacer.h src/detour.c src/d1.h
build/check/clock_hooks_test$(CHECK_SUFFIX): CHECK_SOURCES := src/detour.c
build/check/clock_hooks_test$(CHECK_SUFFIX): CHECK_EXTRA := -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -fno-asynchronous-unwind-tables
build/check/clock_hooks_test$(CHECK_SUFFIX): CHECK_LIBS := -pthread -lm
build/check/rate_pacer_test$(CHECK_SUFFIX): src/d1clock.h
build/check/staging_spill_test$(CHECK_SUFFIX): src/tex_stage.h src/vk_int.h src/d1.h
build/check/rate_pacer_test$(CHECK_SUFFIX): src/d1rate.c src/d1ticks.h src/d1pacer.h src/detour.c src/d1.h
build/check/rate_pacer_test$(CHECK_SUFFIX): CHECK_SOURCES := src/detour.c
build/check/rate_pacer_test$(CHECK_SUFFIX): CHECK_EXTRA := -ffunction-sections -fdata-sections -Wl,--gc-sections -fno-asynchronous-unwind-tables
build/check/rate_pacer_test$(CHECK_SUFFIX): CHECK_LIBS := -pthread -lm
ifeq ($(CHECK_PLATFORM),windows)
build/check/rate_pacer_test.exe: CHECK_SOURCES := src/detour.c src/win32.c
endif
build/check/button_picture_test: src/d1prompts.c src/d1padart.h src/pad_map.h src/d1.h src/settings.h
# another controller's buttons; pad_icons_test <file>.ppm draws them all
build/check/pad_icons_test$(CHECK_SUFFIX): src/d1prompts.c src/d1padart.h src/pad_map.h src/input.c src/d1.h src/settings.h src/ui.h ../mods/button-icons/mod.json
build/check/pad_icons_test$(CHECK_SUFFIX): CHECK_EXTRA := -fwhole-program
build/check/pad_icons_test$(CHECK_SUFFIX): CHECK_LIBS := -pthread
DRAW_CHECKS := $(addprefix build/check/,$(DRAW_TESTS))
$(DRAW_CHECKS): src/recpool.c src/recpool.h src/draw.c src/render_int.h src/d1precomp.h src/vk_int.h src/spirv.h src/gcn_tile.h src/d1.h
# Same-translation-unit tests retain only the offline functions they exercise.
build/check/button_picture_test build/check/http_body_test build/check/net_bind_test $(DRAW_CHECKS) build/check/render_guard_test build/check/shader_lookup_test build/check/shader_reuse_test: CHECK_EXTRA := -ffunction-sections -fdata-sections -Wl,--gc-sections
$(DRAW_CHECKS): CHECK_SOURCES := src/recpool.c
$(DRAW_CHECKS): CHECK_LIBS := -pthread
# the flat loads take 40-bit pointers: the test's tables must lie low
build/check/direct_vsharp_test build/check/reader_test: CHECK_EXTRA += -fno-pie -no-pie
build/check/film_fov_test$(CHECK_SUFFIX): src/d1mouse.c src/d1.h src/settings.h src/ui.h
build/check/film_fov_test$(CHECK_SUFFIX): CHECK_EXTRA := -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections
build/check/film_fov_test$(CHECK_SUFFIX): CHECK_LIBS := -pthread -lm
build/check/discord_test$(CHECK_SUFFIX): src/d1discord.c src/d1.h
build/check/jobs_test$(CHECK_SUFFIX): src/d1jobs.c src/d1.h
build/check/jobs_test$(CHECK_SUFFIX): CHECK_EXTRA := -UNDEBUG
build/check/abilities_test$(CHECK_SUFFIX): src/d1abilities.c src/d1abilities.h src/d1mods.h src/d1.h
build/check/abilities_test$(CHECK_SUFFIX): CHECK_EXTRA := -UNDEBUG
build/check/sprint_test$(CHECK_SUFFIX): src/d1sprint.c src/d1sprint.h src/d1content.h src/d1.h
build/check/sprint_test$(CHECK_SUFFIX): CHECK_EXTRA := -UNDEBUG
build/check/sparrow_test$(CHECK_SUFFIX): src/d1sparrow.c src/d1sparrow.h src/d1content.h src/d1.h
build/check/sparrow_test$(CHECK_SUFFIX): CHECK_EXTRA := -UNDEBUG
build/check/damage_test$(CHECK_SUFFIX): src/d1damage.c src/d1damage.h src/d1.h
build/check/damage_test$(CHECK_SUFFIX): CHECK_EXTRA := -UNDEBUG
build/check/travel_test$(CHECK_SUFFIX): src/d1travel.c src/d1travel.h src/d1.h
build/check/travel_test$(CHECK_SUFFIX): CHECK_EXTRA := -UNDEBUG
# gcc 16 stops here as gcc 15 does on win_compat_test: an internal error (choose_baseaddr), see there
build/check/travel_test.exe: CHECK_EXTRA := -UNDEBUG -fno-asynchronous-unwind-tables
build/check/discord_test$(CHECK_SUFFIX): CHECK_LIBS := -pthread
build/check/code_poke_test$(CHECK_SUFFIX): src/detour.c src/trampoline.h src/d1.h
build/check/code_poke_test$(CHECK_SUFFIX): CHECK_EXTRA := -ffunction-sections -fdata-sections -Wl,--gc-sections -fno-asynchronous-unwind-tables
build/check/code_poke_test$(CHECK_SUFFIX): CHECK_LIBS := -pthread
ifeq ($(CHECK_PLATFORM),windows)
build/check/code_poke_test.exe: CHECK_SOURCES := src/win32.c
endif
build/check/kernel_hle_test.exe: src/hle_kernel.c src/d1.h src/guest_time.h src/win32.c
build/check/kernel_hle_test.exe: CHECK_EXTRA := -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -fno-asynchronous-unwind-tables
build/check/kernel_hle_test.exe: CHECK_SOURCES := src/win32.c
build/check/render_guard_test: CHECK_SOURCES := src/detour.c
build/check/render_guard_test: CHECK_LIBS := -pthread -ldl
build/check/render_guard_test: src/loader.c src/d1guard.c src/detour.c src/d1precomp.h src/d1.h
build/check/precomp_test: CHECK_SOURCES := src/d1precomp.c $(TEST_XLATE)
build/check/precomp_test: CHECK_LIBS := -pthread
build/check/precomp_test: src/d1precomp.c src/d1precomp.h src/gcn.h src/gcn_translate.h src/spirv.h src/render_int.h src/d1.h $(TEST_XLATE)
build/check/shader_reuse_test: CHECK_LIBS := -pthread
build/check/shader_reuse_test: src/render.c src/render_int.h src/d1.h
XLATE_TESTS := build/check/shader_reuse_test build/check/gcn_features_test$(CHECK_SUFFIX) build/check/gcn_image_test$(CHECK_SUFFIX)
$(XLATE_TESTS): CHECK_SOURCES := $(TEST_XLATE)
$(XLATE_TESTS): src/gcn.h src/gcn_translate.h src/spirv.h $(TEST_XLATE)
build/check/gcn_tile_test$(CHECK_SUFFIX): CHECK_EXTRA := -DGCN_TILE_REFERENCE
build/check/gcn_tile_test$(CHECK_SUFFIX): CHECK_SOURCES := src/gcn_tile.c src/recpool.c
build/check/gcn_tile_test$(CHECK_SUFFIX): CHECK_LIBS := -pthread
build/check/gcn_tile_test$(CHECK_SUFFIX): src/gcn_tile.c src/gcn_tile.h src/recpool.c src/recpool.h
ifeq ($(CHECK_PLATFORM),windows)
build/check/gcn_tile_test.exe: CHECK_SOURCES := src/gcn_tile.c src/recpool.c src/win32.c
build/check/gcn_tile_test.exe: CHECK_EXTRA := -DGCN_TILE_REFERENCE -ffunction-sections -fdata-sections -Wl,--gc-sections -fno-asynchronous-unwind-tables
endif
# gcc 15 stops with an internal error (choose_baseaddr) on this one's realigned stack plus unwind tables (build-win.ps1)
build/check/win_compat_test.exe: CHECK_EXTRA := -fno-asynchronous-unwind-tables
build/check/udp_reset_test.exe: CHECK_SOURCES := src/win_net.c
build/check/udp_reset_test.exe: src/win_net.c src/win32/netcompat.h
build/check/rules_test$(CHECK_SUFFIX): src/d1rules.h
build/check/net_bind_test: src/hle_net.c src/d1.h src/d1_moved.h
build/check/net_moved_test$(CHECK_SUFFIX): src/d1_moved.h
build/check/net_bind_test: CHECK_LIBS := -pthread -ldl
build/check/drawq_test: CHECK_LIBS := -pthread
build/check/drawq_test$(CHECK_SUFFIX): src/drawq.c src/recpool.c src/drawq.h src/d1.h
build/check/settings_path_test: CHECK_SOURCES := src/settings.c
build/check/settings_path_test: src/settings.c src/settings.h
build/check/cvars_test: CHECK_SOURCES := src/settings.c
build/check/cvars_test: src/settings.c src/settings.h
build/check/fsr_test: CHECK_SOURCES := src/fsr.c src/spirv.c
build/check/fsr_test: CHECK_LIBS := -lvulkan
build/check/fsr_test: src/fsr.c src/spirv.c
build/check/upscale_fsr_test: CHECK_SOURCES := src/upscale_xess.c
build/check/upscale_fsr_test: CHECK_LIBS := -lvulkan -ldl
build/check/upscale_fsr_test: src/upscale.c src/upscale.h src/ffx_api.h src/upscale_xess.c

build/check/%$(CHECK_SUFFIX): tools/%.c
	@mkdir -p build/check
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $(CHECK_WIN_FLAGS) $(CHECK_EXTRA) -o $@ $< $(CHECK_SOURCES) $(CHECK_LIBS) $(CHECK_WIN_LIBS) -lm

# The mod runtime both games link (../mods/runtime): its objects, its headless host and its tests
# (make mods, and part of make check).
MOD_CFLAGS := -fPIE -O2 -g -std=c11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -I$(MODS) -I$(QJS)
MOD_LIBS := -pthread -lm $(if $(filter linux,$(CHECK_PLATFORM)),-ldl)
MODRUN := build/mods/modrun$(CHECK_SUFFIX)
MODS_TEST := build/mods/mods_test$(CHECK_SUFFIX)

build/mods/quickjs.o: $(QJS)/quickjs-amalgam.c
	@mkdir -p build/mods
	$(CC) -fPIE -O2 -g -std=gnu11 -w -D_GNU_SOURCE -c -o $@ $<
build/mods/%.o: $(MODS)/%.c $(MODS)/d1mod.h $(MODS)/d1mod_os.h $(MODS)/d1mod_js.h
	@mkdir -p build/mods
	$(CC) $(MOD_CFLAGS) -c -o $@ $<
$(MODRUN): $(MODS)/tools/modrun.c $(MOD_OBJS)
	$(CC) $(MOD_CFLAGS) -o $@ $^ $(MOD_LIBS)
$(MODS_TEST): $(MODS)/tests/mods_test.c $(MODS)/d1mod_js.h $(MOD_OBJS)
	$(CC) $(MOD_CFLAGS) -o $@ $< $(MOD_OBJS) $(MOD_LIBS)

.PHONY: mods run-mods
mods: $(MODRUN)
run-mods: $(MODS_TEST) $(MODRUN)
	rm -rf build/mods/tmp
	./$(MODS_TEST) ../mods build/mods/tmp src/settings.c
	set -e; for mod in $$(ls -d ../mods/*/mod.json); do mod=$$(dirname $$mod); id=$$(basename $$mod); \
		./$(MODRUN) $$mod $$mod/events.txt > build/mods/$$id-session.txt; done
check: run-mods
