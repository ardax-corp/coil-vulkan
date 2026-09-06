# Build libvk for coil-vulkan FFI.

ARTIFACT_DIR ?= .

CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11

# Sibling checkout or CI path to coil-sdl (WSI + window).
COIL_SDL_DIR ?= ../coil-sdl
COIL_SDL_NATIVE ?= $(COIL_SDL_DIR)/native

UNAME_S := $(shell uname -s 2>/dev/null)

ifdef MSYSTEM
  PLATFORM := windows
else ifeq ($(OS),Windows_NT)
  PLATFORM := windows
else ifeq ($(UNAME_S),Darwin)
  PLATFORM := macos
else
  PLATFORM := linux
  ifneq ($(shell $(CC) -dumpmachine 2>/dev/null | grep -o musl),)
    PLATFORM := linux-musl
  endif
endif

VK_CFLAGS := $(shell pkg-config --cflags vulkan 2>/dev/null)
VK_LIBS := $(shell pkg-config --libs vulkan 2>/dev/null)
ifeq ($(VK_LIBS),)
  ifeq ($(PLATFORM),macos)
    VK_LIBS := -lvulkan
  else ifeq ($(PLATFORM),windows)
    VK_LIBS := -lvulkan
  else
    VK_LIBS := -lvulkan
  endif
endif

SDL_LIB :=
ifeq ($(PLATFORM),windows)
  ifneq ($(wildcard $(COIL_SDL_NATIVE)/libsdl.dll),)
    SDL_LIB := $(COIL_SDL_NATIVE)/libsdl.dll
  endif
else ifeq ($(PLATFORM),macos)
  ifneq ($(wildcard $(COIL_SDL_NATIVE)/libsdl.dylib),)
    SDL_LIB := $(COIL_SDL_NATIVE)/libsdl.dylib
  endif
else
  ifneq ($(wildcard $(COIL_SDL_NATIVE)/libsdl.so),)
    SDL_LIB := $(COIL_SDL_NATIVE)/libsdl.so
  endif
endif

ifeq ($(PLATFORM),macos)
  LIB := libvk.dylib
  CFLAGS_PIC := -fPIC
  LDFLAGS_SHLIB := -dynamiclib
  SMOKE_RPATH :=
else ifeq ($(PLATFORM),windows)
  LIB := libvk.dll
  CFLAGS_PIC :=
  LDFLAGS_SHLIB := -shared
  SMOKE_RPATH :=
else
  LIB := libvk.so
  CFLAGS_PIC := -fPIC
  LDFLAGS_SHLIB := -shared
  SMOKE_RPATH := -Wl,-rpath,'$$ORIGIN' -Wl,-rpath,'$(COIL_SDL_NATIVE)'
endif

LIB_PATH := $(ARTIFACT_DIR)/$(LIB)
SDL_LINK := -L$(COIL_SDL_NATIVE) -lsdl

.PHONY: all artifact clean smoke print-artifact print-platform

all: artifact

artifact: $(LIB_PATH)

print-platform:
	@echo $(PLATFORM)

print-artifact:
	@echo $(LIB_PATH)

vulkan.o: vulkan.c vulkan.h
	$(CC) $(CFLAGS) $(CFLAGS_PIC) $(VK_CFLAGS) -c -o $@ vulkan.c

$(LIB_PATH): vulkan.o
	@if [ ! -d "$(COIL_SDL_NATIVE)" ]; then \
	  echo "coil-sdl native dir missing: $(COIL_SDL_NATIVE)"; \
	  echo "clone ardax-corp/coil-sdl (WSI pin in docs/consume.md) as a sibling"; \
	  exit 1; \
	fi
	$(CC) $(LDFLAGS_SHLIB) -o $@ $^ $(SDL_LINK) $(VK_LIBS)

smoke.bin: smoke.c vulkan.h $(LIB_PATH)
	$(CC) $(CFLAGS) $(VK_CFLAGS) -o $@ smoke.c -L$(ARTIFACT_DIR) -lvk $(SMOKE_RPATH) $(SDL_LINK) $(VK_LIBS)

smoke: smoke.bin
	CI=true LD_LIBRARY_PATH="$(COIL_SDL_NATIVE):$(ARTIFACT_DIR):$$LD_LIBRARY_PATH" \
	  DYLD_LIBRARY_PATH="$(COIL_SDL_NATIVE):$(ARTIFACT_DIR):$$DYLD_LIBRARY_PATH" \
	  ./smoke.bin

clean:
	rm -f vulkan.o smoke.bin smoke \
		$(ARTIFACT_DIR)/libvk.so \
		$(ARTIFACT_DIR)/libvk.dylib \
		$(ARTIFACT_DIR)/libvk.dll \
		$(ARTIFACT_DIR)/vk.dll
