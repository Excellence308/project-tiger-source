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
SRCS := src/loader.c src/fsr.c src/d1rate.c src/d1interp.c src/detour.c src/d1guard.c src/settings.c src/ui.c src/d1mouse.c src/d1tele.c src/d1glyphs.c src/d1prompts.c src/shadnet.c src/hle_kernel.c src/hle_system.c src/hle_av.c src/hle_gpu.c src/drawq.c src/input.c src/hle_net.c src/gpu_capture.c \
        src/vk.c src/draw.c src/render.c src/gcn_tile.c src/gcn.c src/gcn_translate.c src/spirv.c

all: d1native gcndis gcnxlate

.PHONY: check-interp
check-interp: build/interp_test build/preview_test build/input_latency_test build/display_cap_test build/normalized_test build/event_queue_test build/render_guard_test build/stage_key_test build/audio_port_lifetime_test build/np_id_test build/swapchain_test build/video_gamma_test build/earlyz_test build/controls_replay_test build/sdl_lookup_test
	./build/controls_replay_test
	./build/sdl_lookup_test
	./build/interp_test
	./build/preview_test
	./build/input_latency_test
	./build/stage_key_test
	./build/audio_port_lifetime_test
	./build/swapchain_test
	env -u D1_GCN_UNORM_PACK ./build/normalized_test
	D1_GCN_UNORM_PACK=1 ./build/normalized_test unsigned
	./build/event_queue_test
	./build/np_id_test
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

build/display_cap_test: tools/display_cap_test.c src/settings.c src/settings.h src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $< src/settings.c -lm

build/stage_key_test: tools/stage_key_test.c src/render_int.h src/d1.h src/gcn_translate.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $<

build/audio_port_lifetime_test: tools/audio_port_lifetime_test.c src/hle_av.c src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -lm

build/normalized_test: tools/normalized_test.c src/gcn.c src/gcn_translate.c src/spirv.c
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $^ -lm

build/earlyz_test: tools/earlyz_test.c src/gcn.c src/gcn_translate.c src/spirv.c
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $^ -lm

build/preview_test: tools/preview_test.c src/d1preview.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $< -lm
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
	for phase in save reload; do \
	    env -i PATH="$$PATH" HOME="$$tmp" D1_GAMEMODE=0 D1_FPS=60 D1_FPS60=1 D1_USER_NAME=test \
	        SETTINGS_TEST=$$phase bash "$$tmp/d1native-emu.sh" -g "$$tmp/eboot.bin"; \
	done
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
build/mouse_device_test: EXTRA_SRC = src/d1glyphs.c
build/mouse_device_test: src/d1mouse.c src/d1tele.c src/d1glyphs.c
build/glyphs_test: src/d1glyphs.c
build/input_latency_test: src/d1interp.c src/d1mouse.c src/d1glyphs.c src/hle_gpu.c
build/event_queue_test: src/hle_kernel.c
build/swapchain_test: src/vk.c
build/gpu_sched_test build/gpu_commands_test: EXTRA_SRC = src/drawq.c
build/input_latency_test: EXTRA_SRC = src/drawq.c src/d1glyphs.c
build/video_gamma_test build/gpu_sched_test build/gpu_commands_test: src/hle_gpu.c src/drawq.c
build/fsr_test: tools/fsr_test.c src/fsr.c src/spirv.c src/fsr.h src/spirv.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< src/fsr.c src/spirv.c -lvulkan -lm

build/shader_pair_test build/translation_cache_test build/sampler_test build/gcn_features_test: EXTRA_SRC = $(XLATE)
build/shader_pair_test build/translation_cache_test build/sampler_test build/gcn_features_test: $(XLATE)
# The synthetic tests use assertions for both setup and verification.
build/%_test: tools/%_test.c src/draw.c src/render.c $(wildcard src/*.h)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -no-pie -o $@ $< $(EXTRA_SRC) -pthread -ldl -lm

build/controls_replay_test: tools/controls_replay_test.c src/input.c src/d1mouse.c src/settings.c src/d1glyphs.c src/d1.h src/settings.h src/ui.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< src/d1glyphs.c -pthread -ldl -lm

build/sdl_lookup_test: tools/sdl_lookup_test.c src/input.c src/d1.h src/settings.h src/ui.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -ldl -lm

build/swapchain_test: tools/swapchain_test.c src/vk.c src/vk_int.h src/d1.h src/settings.h src/ui.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -o $@ $< -pthread -ldl -lm

# needs a Vulkan device (lavapipe works), so not part of check-interp
fsr_test: tools/fsr_test.c src/fsr.c src/spirv.c src/fsr.h src/spirv.h
	$(CC) $(CPPFLAGS) -O2 -g -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers -o $@ tools/fsr_test.c src/fsr.c src/spirv.c -lvulkan -lm

clean:
	rm -rf build d1native gcndis gcnxlate xlate_vktest fsr_test

.PHONY: all clean check-pacing check-display check-settings

# Discover offline programs by convention. New standalone tests need no registration;
# add a build rule for extra sources or a run rule for a special fixture. longjmp_test
# requires a private libc.prx. lock_test checks Win32 semantics, not POSIX locks.
CHECK_TESTS := $(notdir $(basename $(wildcard tools/*test.c)))
# run by check-interp, check-pacing, check-guards, check-display and check-settings on Linux
CHECK_INTERP := audio_port_lifetime_test controls_replay_test display_cap_test display_format_test earlyz_test event_queue_test input_latency_test interp_test \
    normalized_test np_id_test preview_test render_guard_test sdl_lookup_test settings_test stage_key_test swapchain_test video_gamma_test wx_trampoline_test \
    $(addsuffix _test,$(PACING_TESTS))
CHECK_PLATFORM ?= $(if $(filter Windows_NT,$(OS)),windows,linux)
ifeq ($(CHECK_PLATFORM),windows)
# These tests use Linux interfaces/adapters or a Vulkan software device on Linux CI.
CHECK_SKIP := longjmp_test fsr_test xlate_vktest settings_path_test cvars_test http_body_test shader_lookup_test shader_reuse_test button_picture_test $(filter-out preview_test,$(CHECK_INTERP))
CHECK_SUFFIX := .exe
CHECK_WIN_FLAGS := -Isrc/win32 -include d1_win.h
CHECK_WIN_LIBS := -pthread -lshell32 -lws2_32
else ifeq ($(CHECK_PLATFORM),linux)
CHECK_SKIP := longjmp_test lock_test $(CHECK_INTERP)
# Keep the existing multi-mode and fresh-directory runners.
check: check-interp check-pacing check-guards check-settings
else
$(error unsupported CHECK_PLATFORM=$(CHECK_PLATFORM))
endif

CHECK_NAMES := $(filter-out $(CHECK_SKIP),$(CHECK_TESTS))
CHECK_RUNS := $(addprefix run-offline-,$(CHECK_NAMES))
.PHONY: check $(CHECK_RUNS)
check: $(CHECK_RUNS)
$(filter-out run-offline-xlate_vktest run-offline-settings_path_test,$(CHECK_RUNS)): run-offline-%: build/check/%$(CHECK_SUFFIX)
	./$<

run-offline-xlate_vktest: xlate_vktest
	./$<
	D1_SHADER_IFS=0 ./$<

run-offline-settings_path_test: build/check/settings_path_test
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; env -i ./$< "$$tmp"

# Changes to embedded implementation files must rebuild the corresponding tests.
build/check/http_body_test: src/hle_net.c
build/check/shader_lookup_test: src/render.c
build/check/pad_select_test$(CHECK_SUFFIX): src/pad_select.h
build/check/button_picture_test: src/d1prompts.c src/d1.h src/settings.h
# Same-translation-unit tests retain only the offline functions they exercise.
build/check/button_picture_test build/check/http_body_test build/check/render_guard_test build/check/shader_lookup_test build/check/shader_reuse_test: CHECK_EXTRA := -ffunction-sections -fdata-sections -Wl,--gc-sections
build/check/render_guard_test: CHECK_SOURCES := src/detour.c
build/check/render_guard_test: CHECK_LIBS := -pthread -ldl
build/check/render_guard_test: src/loader.c src/d1guard.c src/detour.c src/d1.h
build/check/shader_reuse_test: CHECK_SOURCES := $(XLATE)
build/check/shader_reuse_test: CHECK_LIBS := -pthread
build/check/shader_reuse_test: src/render.c src/render_int.h src/d1.h src/gcn.h src/gcn_translate.h src/spirv.h $(XLATE)
build/check/gcn_tile_test$(CHECK_SUFFIX): CHECK_EXTRA := -DGCN_TILE_REFERENCE
build/check/gcn_tile_test$(CHECK_SUFFIX): CHECK_SOURCES := src/gcn_tile.c
build/check/gcn_tile_test$(CHECK_SUFFIX): src/gcn_tile.c src/gcn_tile.h
build/check/drawq_test: CHECK_LIBS := -pthread
build/check/drawq_test$(CHECK_SUFFIX): src/drawq.c src/drawq.h src/d1.h
build/check/settings_path_test: CHECK_SOURCES := src/settings.c
build/check/settings_path_test: src/settings.c src/settings.h
build/check/cvars_test: CHECK_SOURCES := src/settings.c
build/check/cvars_test: src/settings.c src/settings.h
build/check/fsr_test: CHECK_SOURCES := src/fsr.c src/spirv.c
build/check/fsr_test: CHECK_LIBS := -lvulkan
build/check/fsr_test: src/fsr.c src/spirv.c

build/check/%$(CHECK_SUFFIX): tools/%.c
	@mkdir -p build/check
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG $(CHECK_WIN_FLAGS) $(CHECK_EXTRA) -o $@ $< $(CHECK_SOURCES) $(CHECK_LIBS) $(CHECK_WIN_LIBS) -lm
