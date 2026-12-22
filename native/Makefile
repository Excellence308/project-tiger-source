# SPDX-License-Identifier: GPL-2.0-or-later
# d1native - standalone loader for the Destiny 1 PS4 executable (Linux x86-64 only)
#
#   make                                  build ./d1native
#   make NAMES=~/src/project-tiger-shadps4/src/core/aerolib/aerolib.inl
#                                         ...with readable function names in the logs
#   ./d1native /path/to/CUSA00219         run against your own copy of the game
#   ./gcndis <capture dir>                disassemble a frame capture's shaders (also built by make)

CC ?= gcc
CFLAGS ?= -O2 -g
CFLAGS += -fPIE -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-missing-field-initializers -mstackrealign -fno-omit-frame-pointer -Ibuild -Isrc
LDFLAGS += -pthread -pie -ldl -lm
NAMES ?=
SRCS := src/loader.c src/fsr.c src/d1rate.c src/detour.c src/d1guard.c src/settings.c src/ui.c src/d1mouse.c src/d1tele.c src/shadnet.c src/hle_kernel.c src/hle_system.c src/hle_av.c src/hle_gpu.c src/input.c src/hle_net.c src/gpu_capture.c \
        src/vk.c src/draw.c src/render.c src/gcn.c src/gcn_translate.c src/spirv.c

all: d1native gcndis gcnxlate

gcndis: tools/gcndis.c src/gcn.c src/gcn.h
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -o $@ tools/gcndis.c src/gcn.c

XLATE = src/gcn_translate.c src/spirv.c src/gcn.c
XLATE_HEADERS = src/gcn_translate.h src/d1translation.h src/spirv.h src/gcn.h
gcnxlate: tools/gcnxlate.c $(XLATE) $(XLATE_HEADERS)
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -o $@ tools/gcnxlate.c $(XLATE) -pthread -ldl -lm

d1native: build/hle_table.c $(SRCS) src/stub.S src/d1.h src/fsr.h src/ui.h src/frame_stats.h src/input_timing.h src/vk_int.h src/render_int.h src/d1cascade.h src/d1detile.h src/d1prewarm.h src/gcn_tile.h $(XLATE_HEADERS)
	$(CC) $(CFLAGS) -o $@ $(SRCS) build/hle_table.c build/nid_names.c src/stub.S $(LDFLAGS)

build/hle_table.c: gen_hle.py $(SRCS)
	@mkdir -p build
	python3 gen_hle.py build $(SRCS) $(if $(NAMES),--names $(NAMES))

# needs the Vulkan headers/loader (Fedora: vulkan-loader-devel)
xlate_vktest: tools/xlate_vktest.c $(XLATE) $(XLATE_HEADERS)
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers -o $@ tools/xlate_vktest.c $(XLATE) -lvulkan -pthread -ldl -lm

# Linux, Vulkan headers only. The tests include the production code and discard
# unused sections so no device or game inputs are needed.
PACING_TESTS := frame_stats vram_invalidation shadow_prof detile shader_pair draw_delivery pcache descriptor_set cascade pipeline_prewarm recording translation_cache \
                pipeline_overlap texture_ranges gpu_work frame_pacing input_present
check-pacing: $(addprefix build/,$(addsuffix _test,$(PACING_TESTS)))
	@set -e; for t in $^; do ./$$t; done
	D1_SYNC_SHADERS=1 ./build/shader_pair_test

# Synthetic display tests. Only the shader test requires a Vulkan device.
check-display: build/video_gamma_test build/fsr_test
	./build/video_gamma_test
	./build/fsr_test

build/frame_pacing_test: EXTRA_SRC = src/draw.c
build/input_present_test: src/hle_gpu.c
build/video_gamma_test: src/hle_gpu.c
build/fsr_test: tools/fsr_test.c src/fsr.c src/spirv.c src/fsr.h src/spirv.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< src/fsr.c src/spirv.c -lvulkan -lm

build/shader_pair_test build/translation_cache_test: EXTRA_SRC = $(XLATE)
build/shader_pair_test build/translation_cache_test: $(XLATE)
# The synthetic tests use assertions for both setup and verification.
build/%_test: tools/%_test.c src/draw.c src/render.c $(wildcard src/*.h)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -no-pie -o $@ $< $(EXTRA_SRC) -pthread -ldl -lm

clean:
	rm -rf build d1native gcndis gcnxlate xlate_vktest

.PHONY: all clean check-pacing check-display
