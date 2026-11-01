# coil-vulkan — build the FFI artifact and run package tests.
#
# Targets:
#   make / make native  — build native/libvk.{so,dylib,dll}
#   make smoke          — C ABI smoke (skips present without ICD)
#   make test           — coil language harness (needs `coil` on PATH)
#   make examples-ci    — short demos (soft-skip without ICD/display)
#   make clean          — remove build products
#
# Present needs coil-sdl WSI at runtime (see docs/consume.md).
# Native compile only needs Vulkan headers + loader.

.PHONY: all native smoke test examples-ci clean dist

COIL ?= coil
COIL_SDL ?= ../coil-sdl

all: native

native:
	$(MAKE) -C native artifact

smoke: native
	$(MAKE) -C native smoke

# SHA-256 of a built native library ($(1) = path without extension). coil's
# dload gate needs `--dload-pin STEM=SHA256` (or `--dload-trusted STEM`).
lib_sha = $(shell lib=$(1).so; [ -f $(1).dylib ] && lib=$(1).dylib; [ -f $(1).dll ] && lib=$(1).dll; \
	if command -v sha256sum >/dev/null 2>&1; then sha256sum "$$lib"; else shasum -a 256 "$$lib"; fi 2>/dev/null | awk '{print $$1}')
VK_PIN = --dload-pin vk=$(call lib_sha,native/libvk)
# Empty when the sibling libsdl is missing; examples-ci skips then.
SDL_PIN = --dload-pin sdl=$(call lib_sha,$(COIL_SDL)/native/libsdl)

test: native
	CI=true $(COIL) test --allow-dload vk $(VK_PIN) --ffi-search-path native

# Soft-skip demos: one shell so `exit 0` actually stops the target.
examples-ci: native
	@if [ ! -d "$(COIL_SDL)/src" ]; then echo "skip: no sibling coil-sdl at $(COIL_SDL)"; exit 0; fi; \
	if [ ! -f "$(COIL_SDL)/native/libsdl.so" ] && [ ! -f "$(COIL_SDL)/native/libsdl.dylib" ] && [ ! -f "$(COIL_SDL)/native/libsdl.dll" ]; then \
	  echo "skip: coil-sdl native lib missing (make -C $(COIL_SDL))"; exit 0; fi; \
	run() { \
	  CI=true SDL_VIDEODRIVER=dummy \
	    LD_LIBRARY_PATH="$(COIL_SDL)/native:native:$${LD_LIBRARY_PATH}" \
	    $(COIL) --allow-env --allow-dload vk --allow-dload sdl $(VK_PIN) $(SDL_PIN) \
	    --ffi-search-path native --ffi-search-path "$(COIL_SDL)/native" \
	    --root src --root "$(COIL_SDL)/src" \
	    "$$1"; \
	}; \
	run examples/clear_loop.coil; \
	run examples/mandelbrot.coil; \
	run examples/triangle.coil

clean:
	$(MAKE) -C native clean

dist: native
	@$(MAKE) -C native print-artifact
