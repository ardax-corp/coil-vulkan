# coil-vulkan — build the FFI artifact and run package tests.
#
# Targets:
#   make / make native  — build native/libvk.{so,dylib,dll}
#   make smoke          — C ABI smoke (skips present without ICD)
#   make test           — coil language harness (needs `coil` on PATH)
#   make clean          — remove build products
#
# Present needs coil-sdl WSI at runtime (see docs/consume.md).
# Native compile only needs Vulkan headers + loader.

.PHONY: all native smoke test clean dist

COIL ?= coil

all: native

native:
	$(MAKE) -C native artifact

smoke: native
	$(MAKE) -C native smoke

# Host grant is CLI-only. Runtime dload still needs a native sha256 pin.
test: native
	@lib=native/libvk.so; \
	  if [ -f native/libvk.dylib ]; then lib=native/libvk.dylib; fi; \
	  if [ -f native/libvk.dll ]; then lib=native/libvk.dll; fi; \
	  if command -v sha256sum >/dev/null 2>&1; then hash=$$(sha256sum "$$lib" | awk '{print $$1}'); \
	  else hash=$$(shasum -a 256 "$$lib" | awk '{print $$1}'); fi; \
	  printf '%s\n' '[[package]]' "name = 'vk'" '[[package.native]]' "sha256 = '$$hash'" > coil.lock
	CI=true $(COIL) test --allow-dload vk --ffi-search-path native

clean:
	$(MAKE) -C native clean

dist: native
	@$(MAKE) -C native print-artifact
