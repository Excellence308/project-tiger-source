# SPDX-License-Identifier: GPL-2.0-or-later
# d1native - standalone loader for the Destiny 1 PS4 executable (Linux x86-64 only)
#
#   make                                  build ./d1native
#   make NAMES=~/src/project-tiger-shadps4/src/core/aerolib/aerolib.inl
#                                         ...with readable function names in the logs
#   ./d1native /path/to/CUSA00219         run against your own copy of the game
#   ./gcndis <capture dir>                disassemble a frame capture's shaders (also built by make)

CC ?= gcc
CFLAGS ?= -O3 -g
CFLAGS += -fPIE -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-missing-field-initializers -mstackrealign -fno-omit-frame-pointer -Ibuild -Isrc
LDFLAGS += -pthread -pie -ldl -lm
NAMES ?=
SRCS := src/loader.c src/fsr.c src/d1rate.c src/d1interp.c src/detour.c src/d1guard.c src/settings.c src/ui.c src/d1mouse.c src/d1tele.c src/d1glyphs.c src/shadnet.c src/hle_kernel.c src/hle_system.c src/hle_av.c src/hle_gpu.c src/input.c src/hle_net.c src/gpu_capture.c \
        src/vk.c src/draw.c src/render.c src/gcn_tile.c src/gcn.c src/gcn_translate.c src/spirv.c

all: d1native gcndis gcnxlate

gcndis: tools/gcndis.c src/gcn.c src/gcn.h
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -o $@ tools/gcndis.c src/gcn.c

XLATE = src/gcn_translate.c src/spirv.c src/gcn.c
XLATE_HEADERS = src/gcn_translate.h src/d1translation.h src/spirv.h src/gcn.h
gcnxlate: tools/gcnxlate.c $(XLATE) $(XLATE_HEADERS)
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -o $@ tools/gcnxlate.c $(XLATE) -pthread -ldl -lm

# Build with link-time optimisation by default so small helpers inline across files.
# LTO= (empty) turns it off; PGO=gen / PGO=use enable profile-guided optimisation.
LTO ?= -flto=auto
PGO ?=
PGO_DIR ?= $(CURDIR)/build/pgo
ifeq ($(PGO),gen)
  PGO_FLAGS := -fprofile-generate=$(PGO_DIR) -fprofile-update=atomic -DD1_PGO_GEN
  PGO_LD := -fprofile-generate=$(PGO_DIR)
else ifeq ($(PGO),use)
  PGO_FLAGS := -fprofile-use=$(PGO_DIR) -fprofile-correction -Wno-missing-profile
  PGO_LD := -fprofile-use=$(PGO_DIR)
else
  PGO_FLAGS :=
  PGO_LD :=
endif
OBJS := $(SRCS:src/%.c=build/%.o) build/stub.o build/hle_table.o build/nid_names.o
.PHONY: FORCE
build/flags: FORCE
	@mkdir -p build
	@printf '%s\n' '$(CC)' '$(CPPFLAGS)' '$(CFLAGS)' '$(LDFLAGS)' '$(LTO)' '$(PGO)' '$(PGO_DIR)' > $@.tmp
	@cmp -s $@.tmp $@ || mv $@.tmp $@

build/names: FORCE
	@mkdir -p build
	@printf '%s\n' '$(NAMES)' '$(SRCS)' > $@.tmp
	@cmp -s $@.tmp $@ || mv $@.tmp $@

d1native: $(OBJS)
	$(CC) $(CFLAGS) $(LTO) $(PGO_LD) -o $@ $^ $(LDFLAGS)

build/%.o: src/%.c build/flags
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LTO) $(PGO_FLAGS) -MMD -MP -c $< -o $@

build/stub.o: src/stub.S build/flags
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

# gen_hle.py declares symbols only to take their addresses. Keep those
# deliberately opaque declarations out of the link-time type analysis.
build/hle_table.o: build/hle_table.c build/flags
	$(CC) $(CPPFLAGS) $(CFLAGS) -fno-lto -MMD -MP -c $< -o $@

build/nid_names.o: build/nid_names.c build/flags
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LTO) $(PGO_FLAGS) -MMD -MP -c $< -o $@

-include $(OBJS:.o=.d)

build/hle_table.c build/nid_names.c &: gen_hle.py $(SRCS) build/names $(NAMES)
	python3 gen_hle.py build $(SRCS) $(if $(NAMES),--names $(NAMES))

# needs the Vulkan headers/loader (Fedora: vulkan-loader-devel)
xlate_vktest: tools/xlate_vktest.c $(XLATE) $(XLATE_HEADERS)
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers -o $@ tools/xlate_vktest.c $(XLATE) -lvulkan -pthread -ldl -lm

.PHONY: check-xlate
check-xlate: xlate_vktest
	./xlate_vktest
	@set -e; for fmt in 4 5 6; do XLATE_EXPORT=$$fmt ./xlate_vktest; done
	@set -e; for test in 1 2 3 4 5; do XLATE_NUMERIC=$$test ./xlate_vktest; done

# Linux, Vulkan headers only. The tests include the production code and discard
# unused sections so no device or game inputs are needed.
PACING_TESTS := gcn_tile sampler gcn_features np_id frame_stats vram_invalidation write_watch shadow_prof detile shader_pair draw_delivery pcache descriptor_set cascade pipeline_prewarm pipeline_overlap recording translation_cache \
                texture_ranges pass_merge flat_cache gpu_work gpu_sched gpu_commands frame_pacing display_pacer input_latency event_queue kernel_hle net_contained interp mouse_device glyphs
check-pacing: $(addprefix build/,$(addsuffix _test,$(PACING_TESTS)))
	@set -e; for t in $^; do ./$$t; done
	D1_SYNC_SHADERS=1 ./build/shader_pair_test

# The production loader maps the private ELF at 0x400000, so these tests need PIE.
.PHONY: check-guards check-capabilities
check-guards: build/render_guard_test build/wx_trampoline_test check-capabilities
	./build/render_guard_test
	./build/wx_trampoline_test

check-capabilities: d1native
	@set -eu; caps=$$(./d1native --capabilities); \
	for cap in native-client contained-net low-port-offset wx-sealed ymm-trampolines decoupled-interp relay-items-env; do \
	    printf '%s\n' "$$caps" | grep -qx "$$cap" || { echo "missing capability: $$cap" >&2; exit 1; }; \
	done; \
	echo "d1native --capabilities passed"

build/render_guard_test: tools/render_guard_test.c src/loader.c src/d1guard.c src/detour.c $(wildcard src/*.h)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< src/detour.c $(LDFLAGS)

build/wx_trampoline_test: tools/wx_trampoline_test.c src/detour.c src/d1interp.c $(wildcard src/*.h)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< $(LDFLAGS)

# Run the launcher adapter with a settings-only executable in an empty directory.
check-settings: build/settings_test
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	cp d1native-emu.sh "$$tmp/"; cp $< "$$tmp/d1native"; \
	env -i PATH="$$PATH" HOME="$$tmp" D1_FPS=60 D1_FPS60=1 D1_USER_NAME=test D1_GAMEMODE=0 \
	    bash "$$tmp/d1native-emu.sh" -g "$$tmp/eboot.bin"
	bash tools/gamemode_test.sh

build/settings_test: src/settings.c src/ui.c
build/settings_test: EXTRA_SRC = src/settings.c

# Synthetic display tests. Only the shader test requires a Vulkan device.
check-display: build/video_gamma_test build/fsr_test build/display_format_test build/swapchain_test
	./build/display_format_test
	./build/swapchain_test
	./build/video_gamma_test
	./build/fsr_test
	./build/fsr_test --10bit

build/np_id_test: src/hle_net.c
build/net_contained_test: src/hle_net.c
build/kernel_hle_test: src/hle_kernel.c
build/gcn_tile_test: CPPFLAGS += -DGCN_TILE_REFERENCE
build/gcn_tile_test build/texture_ranges_test build/write_watch_test build/draw_delivery_test: EXTRA_SRC = src/gcn_tile.c
build/gcn_tile_test build/texture_ranges_test build/write_watch_test build/draw_delivery_test: src/gcn_tile.c
build/frame_pacing_test: EXTRA_SRC = src/draw.c
build/display_pacer_test: src/d1rate.c src/detour.c
build/interp_test: src/d1interp.c
build/mouse_device_test: src/d1mouse.c src/d1tele.c
build/glyphs_test: src/d1glyphs.c
build/input_latency_test: src/d1interp.c src/d1mouse.c src/hle_gpu.c
build/event_queue_test: src/hle_kernel.c
build/swapchain_test: src/vk.c
build/video_gamma_test build/gpu_sched_test build/gpu_commands_test: src/hle_gpu.c
build/fsr_test: tools/fsr_test.c src/fsr.c src/spirv.c src/fsr.h src/spirv.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< src/fsr.c src/spirv.c -lvulkan -lm

build/shader_pair_test build/translation_cache_test build/sampler_test build/gcn_features_test: EXTRA_SRC = $(XLATE)
build/shader_pair_test build/translation_cache_test build/sampler_test build/gcn_features_test: $(XLATE)
# The synthetic tests use assertions for both setup and verification.
build/%_test: tools/%_test.c src/draw.c src/render.c $(wildcard src/*.h)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -no-pie -o $@ $< $(EXTRA_SRC) -pthread -ldl -lm

clean:
	rm -rf build d1native gcndis gcnxlate xlate_vktest

.PHONY: all clean check-pacing check-display check-settings
