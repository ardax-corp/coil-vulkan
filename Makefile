# coil-vulkan — build the FFI artifact and run package tests.
#
# Targets:
#   make / make native  — build native/libvk.{so,dylib,dll}
#   make smoke          — C ABI smoke (skips present without ICD)
#   make test           — coil language harness (needs `coil` on PATH)
#   make clean          — remove build products
#
# Needs a coil-sdl checkout with Vulkan WSI (see docs/consume.md).
#   make COIL_SDL_DIR=/path/to/coil-sdl

.PHONY: all native smoke test clean dist

COIL ?= coil
COIL_SDL_DIR ?= ../coil-sdl

all: native

native:
	$(MAKE) -C native artifact COIL_SDL_DIR="$(COIL_SDL_DIR)"

smoke: native
	$(MAKE) -C native smoke COIL_SDL_DIR="$(COIL_SDL_DIR)"

# Host grant is CLI-only. Runtime dload still needs a native sha256 pin.
test: native
	@lib=native/libvk.so; \
	  if [ -f native/libvk.dylib ]; then lib=native/libvk.dylib; fi; \
	  if [ -f native/libvk.dll ]; then lib=native/libvk.dll; fi; \
	  sdl=native/libsdl.so; \
	  if [ -f "$(COIL_SDL_DIR)/native/libsdl.dylib" ]; then sdl="$(COIL_SDL_DIR)/native/libsdl.dylib"; \
	  elif [ -f "$(COIL_SDL_DIR)/native/libsdl.dll" ]; then sdl="$(COIL_SDL_DIR)/native/libsdl.dll"; \
	  elif [ -f "$(COIL_SDL_DIR)/native/libsdl.so" ]; then sdl="$(COIL_SDL_DIR)/native/libsdl.so"; fi; \
	  if command -v sha256sum >/dev/null 2>&1; then \
	    hash=$$(sha256sum "$$lib" | awk '{print $$1}'); \
	    sdlhash=$$(sha256sum "$$sdl" | awk '{print $$1}'); \
	  else \
	    hash=$$(shasum -a 256 "$$lib" | awk '{print $$1}'); \
	    sdlhash=$$(shasum -a 256 "$$sdl" | awk '{print $$1}'); \
	  fi; \
	  printf '%s\n' '[[package]]' "name = 'vk'" '[[package.native]]' "sha256 = '$$hash'" \
	    '[[package]]' "name = 'sdl'" '[[package.native]]' "sha256 = '$$sdlhash'" > coil.lock
	CI=true $(COIL) test --allow-dload vk --allow-dload sdl \
	  --ffi-search-path native --ffi-search-path "$(COIL_SDL_DIR)/native"

clean:
	$(MAKE) -C native clean

dist: native
	@$(MAKE) -C native print-artifact
