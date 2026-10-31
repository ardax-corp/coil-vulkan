# Consuming coil-vulkan

Package name is `vk`. Put this package's `src/` **and** coil-sdl's `src/` on `--root`. `extern "vk"` in `src/vk.coil` loads `dload("vk")`. Application code does not call `dload`.

## coil-sdl WSI pin

coil-sdl v1 at `9904b266` is renderer/RGBA blit only. This package needs the Vulkan WSI hooks:

- `create_vulkan` / `coil_sdl_window_new_vulkan`
- `vulkan_ext_count` / `vulkan_ext_at`
- `vulkan_create_surface` → `VkSurfaceKHR`

**Pin (main):** `8a14390188164bdf7cb6a48b62e1563d3b0aa72e` — GetWindowSize / poll Other / examples-ci (includes WSI). Newer `main` is fine if it still has those symbols.

coil-sdl `2f9eaa70400bc26820ac6d4b3bb1efb4cdf90f67` adds bulk `rgba_push_n` on the **SDL blit** path. This package mirrors that ABI in `libvk` (`coil_vk_rgba_push_n`); it does **not** call SDL's push. The WSI pin above is still enough to consume windows.

This package **dlopens** `libsdl` at runtime. Native compile does not need a coil-sdl checkout (CI only installs Vulkan headers/loader). Present still needs `libsdl` on the dynamic loader / `--ffi-search-path`.

## Sibling checkout

Clone this repo next to coil-sdl. coil reads no `coil.toml` and no `coil.lock`, so pass roots, search paths and grants as flags (below).

Build order:

```bash
make -C ../coil-sdl   # WSI pin 8a143901+
make
```

`dload("vk")` finds `native/libvk.so`. `dload("sdl")` finds coil-sdl's `libsdl` through `--ffi-search-path`. `libvk` dlopens `libsdl` for WSI.

Then:

```coil
use sdl::{create_vulkan};
use vk::{init, from_window};

init()?;
let win = create_vulkan("hi", 640, 480)?;
let ctx = from_window(win.handle)?;
ctx.clear_present(16, 32, 64, 255)?;
ctx.draw_triangle()?;
ctx.draw_quad(32, 96, 160, 255)?;
```

Run with both stems granted and pinned or trusted:

```bash
coil --root ../coil-vulkan/src --root ../coil-sdl/src \
  --ffi-search-path ../coil-vulkan/native --ffi-search-path ../coil-sdl/native \
  --allow-dload vk --allow-dload sdl --dload-trusted vk --dload-trusted sdl main.coil
```

`--dload-pin STEM=SHA256` instead of `--dload-trusted STEM` pins a build. `make test` pins the `libvk` it builds.

## With spool

```bash
spool add vk --git https://github.com/ardax-corp/coil-vulkan.git --rev <commit SHA>
```

spool would write `coil.lock`, link `.spool/deps/vk` and `.spool/deps/sdl` and pass their `--root`s. Today this fails: this repo's `coil.toml` declares `sdl` as a git dep with no `version` or `rev`, and coil-sdl has no tags, so spool finds no matching tag. Until coil-sdl is tagged (or pinned here), use the sibling checkout. spool does not build `libvk` or `libsdl` either; the consumer `coil.toml` grants them:

```toml
[ffi]
search_paths = ["../coil-vulkan/native", "../coil-sdl/native"]
allow = ["vk", "sdl"]
```

plus `trusted = true` on the `vk` and `sdl` dependencies (or `[[package.native]]` `sha256` rows in `coil.lock`).

## Lifecycle

- `sdl.create_vulkan` then `vk.from_window`.
- Drop `Context` before `Window`.
- `Window.drop` does not destroy `VkSurfaceKHR`; the context does.
- Call `vk.shutdown()` and `sdl.quit()` when finished.

## CI / headless

Ubuntu runners typically have no presentable Vulkan window. Install `libvulkan-dev` (and optionally `mesa-vulkan-drivers`) so the **cdylib compiles**. Runtime smoke must soft-skip when `available()` is false or `create_vulkan` fails (dummy video driver). Do not fail the package matrix on missing GPU.

CI after `make test` runs `make examples-ci` (`clear_loop` / `mandelbrot` / `triangle`) when a sibling coil-sdl tree is present (pin above). Soft-skip is exit 0 (no ICD, dummy video, or missing sibling). GitHub Actions `GITHUB_TOKEN` cannot clone a **private** coil-sdl; set repo/org secret `COIL_CI_TOKEN` (classic PAT with `repo`) to check it out. Native compile of this package still does not require coil-sdl headers.
