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

SRCS += src/d1interp.c

all: d1native gcndis gcnxlate

d1native: src/d1preview.h src/input_timing.h

.PHONY: check-interp
check-interp: build/interp_test build/preview_test build/input_latency_test build/display_cap_test
	./build/interp_test
	./build/preview_test
	./build/input_latency_test
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	    env -i ./build/display_cap_test "$$tmp"

build/display_cap_test: tools/display_cap_test.c src/settings.c src/settings.h src/d1.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -o $@ $< src/settings.c -lm

build/input_latency_test: tools/input_latency_test.c src/d1mouse.c
build/interp_test: tools/interp_test.c
build/interp_test build/input_latency_test: src/d1interp.c src/d1.h src/d1preview.h src/input_timing.h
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

d1native: build/hle_table.c $(SRCS) src/stub.S src/d1.h src/vk_int.h src/render_int.h src/gcn_translate.h src/spirv.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) build/hle_table.c build/nid_names.c src/stub.S $(LDFLAGS)

build/hle_table.c: gen_hle.py $(SRCS)
	@mkdir -p build
	python3 gen_hle.py build $(SRCS) $(if $(NAMES),--names $(NAMES))

# needs the Vulkan headers/loader (Fedora: vulkan-loader-devel)
xlate_vktest: tools/xlate_vktest.c $(XLATE) src/gcn_translate.h src/spirv.h src/gcn.h
	$(CC) -O2 -g -std=gnu11 -Wall -Wextra -Wno-missing-field-initializers -o $@ tools/xlate_vktest.c $(XLATE) -lvulkan -lm

clean:
	rm -rf build d1native gcndis gcnxlate xlate_vktest

.PHONY: all clean
