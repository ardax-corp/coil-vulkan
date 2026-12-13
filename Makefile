# coil-vulkan: a direct Vulkan 1.3 binding (vk::sys) generated from vk.xml,
# with a Coil helper layer (vk::gpu, vk::resources, vk::pipeline, vk::accel,
# vk::swapchain) and SDL3 presentation (vk::present). No C shim: coil loads
# the Vulkan loader itself.
#
# Targets:
#   make test           — headless tests (lavapipe works), then the SDL3 present
#                         tests when libSDL3 is found (offscreen video driver)
#   make gen            — fetch the pinned vk.xml and regenerate src/vk/sys.coil
#                         and native/layout_check.c
#   make gen-check      — the committed binding matches the pinned vk.xml
#   make shaders        — recompile shaders/ into src/vk/shaders.coil (glslang)
#   make shaders-check  — src/vk/shaders.coil matches shaders/
#   make layout-check   — vk::sys struct layouts against the Vulkan headers
#   make sdl3           — CI-only SDL3 build (offscreen + dummy video, no audio)
#                         into build/sdl3; use a system SDL3 for real windows
#   make examples-ci    — the examples, a few frames each (offscreen driver)

.PHONY: all test test-headless test-present gen gen-check shaders shaders-check layout-check sdl3 examples-ci clean

COIL ?= coil
COIL_SDL ?= ../coil-sdl
COIL_STDLIB ?= $(firstword $(wildcard .deps/coil-stdlib/src ../coil-stdlib/src))
PYTHON ?= python3

VK_XML_VERSION ?= v1.3.275

# Where the Vulkan loader (libvulkan.so / libvulkan.dylib) is. coil looks
# for `libvulkan.so`, the name the -dev package links, not `libvulkan.so.1`.
VULKAN_LIBDIR ?= $(firstword $(dir $(wildcard /usr/lib/x86_64-linux-gnu/libvulkan.so /usr/lib/aarch64-linux-gnu/libvulkan.so /usr/lib64/libvulkan.so /usr/lib/libvulkan.so /usr/local/lib/libvulkan.dylib /opt/homebrew/lib/libvulkan.dylib)) /usr/lib)

SDL3_PREFIX ?= $(firstword $(wildcard $(CURDIR)/build/sdl3) $(shell pkg-config --variable=prefix sdl3 2>/dev/null) /usr/local)
SDL3_LIBDIR = $(firstword $(dir $(wildcard $(SDL3_PREFIX)/lib/libSDL3.so $(SDL3_PREFIX)/lib/libSDL3.dylib $(SDL3_PREFIX)/lib64/libSDL3.so $(SDL3_PREFIX)/lib/x86_64-linux-gnu/libSDL3.so)))
SDL3_VERSION ?= 3.4.22
SDL3_SHA256 ?= 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427

ROOTS = --root src $(if $(COIL_STDLIB),--root $(COIL_STDLIB)) --root $(COIL_SDL)/src
VK_GRANTS = --allow-env --ffi-search-path $(VULKAN_LIBDIR) --allow-dload vulkan --dload-trusted vulkan
SDL3_GRANTS = --ffi-search-path $(SDL3_LIBDIR) --allow-dload SDL3 --dload-trusted SDL3

all: test

test: test-headless test-present

test-headless:
	CI=true $(COIL) test $(VK_GRANTS) $(ROOTS) tests/headless.coil tests/swapchain.coil

test-present:
ifeq ($(SDL3_LIBDIR),)
	@echo "test-present: no libSDL3 under $(SDL3_PREFIX) (make sdl3, or SDL3_PREFIX=...): skipped"
else
	CI=true SDL_VIDEODRIVER=offscreen $(COIL) test -j 1 $(VK_GRANTS) $(SDL3_GRANTS) $(ROOTS) tests/present.coil
endif

gen/vk.xml:
	curl -fsSL -o $@ https://raw.githubusercontent.com/KhronosGroup/Vulkan-Headers/$(VK_XML_VERSION)/registry/vk.xml
	sha256sum -c gen/vk.xml.sha256

gen: gen/vk.xml
	$(PYTHON) gen/vkgen.py gen/vk.xml

gen-check: gen/vk.xml
	$(PYTHON) gen/vkgen.py gen/vk.xml --check

shaders:
	$(PYTHON) gen/spirv.py

shaders-check:
	$(PYTHON) gen/spirv.py --check

layout-check:
	@mkdir -p build
	$(CC) -std=c11 -o build/layout_check native/layout_check.c
	./build/layout_check

# Enough SDL3 for CI: the offscreen video driver makes Vulkan windows
# without a display. Real windows need SDL3 with X11/Wayland/Cocoa/Win32,
# from your system or `make -C ../coil-sdl sdl3`.
sdl3:
	@mkdir -p build
	test -f build/SDL3-$(SDL3_VERSION).tar.gz || curl -fsSL -o build/SDL3-$(SDL3_VERSION).tar.gz \
		https://github.com/libsdl-org/SDL/releases/download/release-$(SDL3_VERSION)/SDL3-$(SDL3_VERSION).tar.gz
	echo "$(SDL3_SHA256)  build/SDL3-$(SDL3_VERSION).tar.gz" | sha256sum -c -
	rm -rf build/SDL3-$(SDL3_VERSION) && tar -C build -xzf build/SDL3-$(SDL3_VERSION).tar.gz
	cmake -S build/SDL3-$(SDL3_VERSION) -B build/sdl3-build -DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX=$(CURDIR)/build/sdl3 -DSDL_TESTS=OFF -DSDL_STATIC=OFF \
		-DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_AUDIO=OFF -DSDL_UNIX_CONSOLE_BUILD=ON
	cmake --build build/sdl3-build -j 4 && cmake --install build/sdl3-build

examples-ci:
ifeq ($(SDL3_LIBDIR),)
	@echo "examples-ci: no libSDL3 under $(SDL3_PREFIX): skipped"
else
	@set -e; for f in examples/clear_loop.coil examples/triangle.coil examples/mandelbrot.coil; do \
	  CI=true SDL_VIDEODRIVER=offscreen $(COIL) $(VK_GRANTS) $(SDL3_GRANTS) $(ROOTS) "$$f"; \
	done
endif

clean:
	rm -rf build/layout_check gen/vk.xml
