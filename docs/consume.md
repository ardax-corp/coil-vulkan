# Consuming coil-vulkan

The package is `vk`. It has no native code of its own: `extern "vulkan"`
loads the system's Vulkan loader, and `vk::present` uses coil-sdl's
`sdl3::` bindings, which load SDL3. Both are system libraries, so a program
grants them by stem and trusts them (or pins their sha256).

## What the machine needs

- The Vulkan loader. coil looks for the name the loader's development
  package installs: `libvulkan.so` on Linux (`libvulkan-dev` on Debian and
  Ubuntu, `vulkan-loader-devel` on Fedora), `libvulkan.dylib` on macOS
  (`brew install vulkan-loader molten-vk`). Pass its directory with
  `--ffi-search-path` when it is not on the default path.
- A Vulkan 1.3 driver: a GPU driver, MoltenVK on macOS, or Mesa's lavapipe
  (`mesa-vulkan-drivers`) for CPU rendering without a GPU.
- SDL3 (for `vk::present`): from your system, or
  `make -C ../coil-sdl sdl3` (installs into `../coil-sdl/build/sdl3`).
- Optional: the Khronos validation layer (`vulkan-validationlayers`).
  `GpuOptions.validation` turns it on when it is installed.

## Sibling checkout

Clone coil-vulkan, coil-sdl and coil-stdlib next to each other. coil reads
no `coil.toml`, so pass roots, search paths and grants as flags:

```bash
coil --allow-env \
  --root ../coil-vulkan/src --root ../coil-sdl/src --root ../coil-stdlib/src \
  --ffi-search-path /usr/lib/x86_64-linux-gnu \
  --ffi-search-path ../coil-sdl/build/sdl3/lib \
  --allow-dload vulkan --dload-trusted vulkan \
  --allow-dload SDL3 --dload-trusted SDL3 \
  main.coil
```

`--dload-pin vulkan=SHA256` instead of `--dload-trusted vulkan` pins the
exact loader. A program that only computes (no window) needs neither SDL3
nor coil-sdl's root.

## With spool

```bash
spool add vk --git https://github.com/ardax-corp/coil-vulkan.git --rev <commit SHA>
spool add sdl --git https://github.com/ardax-corp/coil-sdl.git --rev <commit SHA>
```

and in your `coil.toml`:

```toml
[ffi]
allow = ["vulkan", "SDL3"]
```

plus `--dload-trusted vulkan --dload-trusted SDL3` (or pins) when you run.

## No GPU, no display

- `GpuOptions::headless(name)` needs no window system: compute, offscreen
  rendering and ray queries work on lavapipe
  (`VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json`).
- A swapchain without a window: `VK_EXT_headless_surface`
  (`tests/swapchain.coil` shows how).
- `vk::present` without a display: SDL3's `offscreen` video driver
  (`SDL_VIDEODRIVER=offscreen`) makes Vulkan windows; SDL's `dummy` driver
  cannot, and `Window::create` fails with it.

## Platforms

Tested on Linux x86_64 only (lavapipe, offscreen SDL3). Not yet run on a
real GPU or a real window. macOS (MoltenVK) should work through the same
loader (`vk::gpu` asks for portability enumeration and enables
`VK_KHR_portability_subset`), but it has not been run there. Windows
does not work yet: `vk::mem` resolves `memcpy`-style functions through the
loader, which `vulkan-1.dll` does not re-export.
