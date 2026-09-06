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

.PHONY: all native smoke test write-lock examples-ci clean dist

COIL ?= coil
COIL_SDL ?= ../coil-sdl

all: native

native:
	$(MAKE) -C native artifact

smoke: native
	$(MAKE) -C native smoke

# Host grant is CLI-only. Runtime dload still needs a native sha256 pin.
write-lock: native
	@lib=native/libvk.so; \
	  if [ -f native/libvk.dylib ]; then lib=native/libvk.dylib; fi; \
	  if [ -f native/libvk.dll ]; then lib=native/libvk.dll; fi; \
	  if command -v sha256sum >/dev/null 2>&1; then hash=$$(sha256sum "$$lib" | awk '{print $$1}'); \
	  else hash=$$(shasum -a 256 "$$lib" | awk '{print $$1}'); fi; \
	  printf '%s\n' '[[package]]' "name = 'vk'" '[[package.native]]' "sha256 = '$$hash'" > coil.lock; \
	  sdl=; \
	  if [ -f "$(COIL_SDL)/native/libsdl.so" ]; then sdl="$(COIL_SDL)/native/libsdl.so"; fi; \
	  if [ -f "$(COIL_SDL)/native/libsdl.dylib" ]; then sdl="$(COIL_SDL)/native/libsdl.dylib"; fi; \
	  if [ -f "$(COIL_SDL)/native/libsdl.dll" ]; then sdl="$(COIL_SDL)/native/libsdl.dll"; fi; \
	  if [ -n "$$sdl" ]; then \
	    if command -v sha256sum >/dev/null 2>&1; then sh=$$(sha256sum "$$sdl" | awk '{print $$1}'); \
	    else sh=$$(shasum -a 256 "$$sdl" | awk '{print $$1}'); fi; \
	    printf '\n%s\n' '[[package]]' "name = 'sdl'" '[[package.native]]' "sha256 = '$$sh'" >> coil.lock; \
	  fi

test: write-lock
	CI=true $(COIL) test --allow-dload vk --ffi-search-path native

# Soft-skip demos: CI / missing ICD already exits 0 (see examples/).
examples-ci: write-lock
	@if [ ! -d "$(COIL_SDL)/src" ]; then echo "skip: no sibling coil-sdl at $(COIL_SDL)"; exit 0; fi
	@if [ ! -f "$(COIL_SDL)/native/libsdl.so" ] && [ ! -f "$(COIL_SDL)/native/libsdl.dylib" ] && [ ! -f "$(COIL_SDL)/native/libsdl.dll" ]; then \
	  echo "skip: coil-sdl native lib missing (make -C $(COIL_SDL))"; exit 0; fi
	CI=true SDL_VIDEODRIVER=dummy \
	  LD_LIBRARY_PATH="$(COIL_SDL)/native:native:$${LD_LIBRARY_PATH}" \
	  $(COIL) --allow-dload vk --allow-dload sdl \
	  --ffi-search-path native --ffi-search-path "$(COIL_SDL)/native" \
	  --root src --root "$(COIL_SDL)/src" \
	  examples/clear_loop.hy
	CI=true SDL_VIDEODRIVER=dummy \
	  LD_LIBRARY_PATH="$(COIL_SDL)/native:native:$${LD_LIBRARY_PATH}" \
	  $(COIL) --allow-dload vk --allow-dload sdl \
	  --ffi-search-path native --ffi-search-path "$(COIL_SDL)/native" \
	  --root src --root "$(COIL_SDL)/src" \
	  examples/mandelbrot.hy
	CI=true SDL_VIDEODRIVER=dummy \
	  LD_LIBRARY_PATH="$(COIL_SDL)/native:native:$${LD_LIBRARY_PATH}" \
	  $(COIL) --allow-dload vk --allow-dload sdl \
	  --ffi-search-path native --ffi-search-path "$(COIL_SDL)/native" \
	  --root src --root "$(COIL_SDL)/src" \
	  examples/triangle.hy

clean:
	$(MAKE) -C native clean

dist: native
	@$(MAKE) -C native print-artifact
