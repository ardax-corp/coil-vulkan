# Build libvk for coil-vulkan FFI.
# coil-sdl is loaded at runtime (dlopen) for WSI; compile only needs Vulkan.

ARTIFACT_DIR ?= .

CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=c11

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
ifeq ($(VK_CFLAGS),)
  ifneq ($(wildcard /opt/homebrew/include/vulkan/vulkan.h),)
    VK_CFLAGS := -I/opt/homebrew/include
  else ifneq ($(wildcard /usr/local/include/vulkan/vulkan.h),)
    VK_CFLAGS := -I/usr/local/include
  endif
endif
ifeq ($(VK_LIBS),)
  ifneq ($(wildcard /opt/homebrew/lib/libvulkan.dylib),)
    VK_LIBS := -L/opt/homebrew/lib -lvulkan
  else ifneq ($(wildcard /usr/local/lib/libvulkan.dylib),)
    VK_LIBS := -L/usr/local/lib -lvulkan
  else
    VK_LIBS := -lvulkan
  endif
endif

ifeq ($(PLATFORM),macos)
  LIB := libvk.dylib
  CFLAGS_PIC := -fPIC
  LDFLAGS_SHLIB := -dynamiclib
  DL_LIBS :=
  SMOKE_RPATH :=
else ifeq ($(PLATFORM),windows)
  LIB := libvk.dll
  CFLAGS_PIC :=
  LDFLAGS_SHLIB := -shared
  DL_LIBS :=
  SMOKE_RPATH :=
else
  LIB := libvk.so
  CFLAGS_PIC := -fPIC
  LDFLAGS_SHLIB := -shared
  DL_LIBS := -ldl
  SMOKE_RPATH := -Wl,-rpath,'$$ORIGIN'
endif

LIB_PATH := $(ARTIFACT_DIR)/$(LIB)

.PHONY: all artifact clean smoke print-artifact print-platform shaders unit

all: artifact

artifact: $(LIB_PATH)

print-platform:
	@echo $(PLATFORM)

print-artifact:
	@echo $(LIB_PATH)

shaders:
	@command -v glslangValidator >/dev/null 2>&1 || { echo "glslangValidator required"; exit 1; }
	glslangValidator -V -S vert shaders/tri.vert -o shaders/tri.vert.spv
	glslangValidator -V -S vert shaders/quad.vert -o shaders/quad.vert.spv
	glslangValidator -V -S frag shaders/color.frag -o shaders/color.frag.spv
	python3 gen_shaders.py

vk_logic.o: vk_logic.c vk_logic.h
	$(CC) $(CFLAGS) $(CFLAGS_PIC) -c -o $@ vk_logic.c

vulkan.o: vulkan.c vulkan.h vk_logic.h shaders.inc
	$(CC) $(CFLAGS) $(CFLAGS_PIC) $(VK_CFLAGS) -c -o $@ vulkan.c

$(LIB_PATH): vulkan.o vk_logic.o
	$(CC) $(LDFLAGS_SHLIB) -o $@ $^ $(VK_LIBS) $(DL_LIBS)

unit.bin: unit.c vk_logic.o vk_logic.h
	$(CC) $(CFLAGS) -o $@ unit.c vk_logic.o

unit: unit.bin
	./unit.bin

smoke.bin: smoke.c vulkan.h $(LIB_PATH)
	$(CC) $(CFLAGS) $(VK_CFLAGS) -o $@ smoke.c -L$(ARTIFACT_DIR) -lvk $(SMOKE_RPATH) $(VK_LIBS)

smoke: unit smoke.bin
	CI=true ./smoke.bin

clean:
	rm -f vulkan.o vk_logic.o unit.bin smoke.bin smoke \
		$(ARTIFACT_DIR)/libvk.so \
		$(ARTIFACT_DIR)/libvk.dylib \
		$(ARTIFACT_DIR)/libvk.dll \
		$(ARTIFACT_DIR)/vk.dll
