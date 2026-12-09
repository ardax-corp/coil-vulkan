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

## Building for another target

`libvk` is a C shim that links the Vulkan loader (`vulkan-1.dll`, `libvulkan.so.1`, `libvulkan.1.dylib`) as a shared library. It does not link SDL2 or `libsdl`: it opens `libsdl` at run time for WSI. A build for another target needs a C compiler for that target (`zig cc -target …`, the same cross toolchain coil uses), the [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers) (`include/vulkan` and `include/vk_video`; the same on every target), and the loader's link library for the target. That is only an import library or a `.so` / `.dylib` to link against: the program loads the real loader, and through it the GPU driver, from the target system at run time.

Set `PLATFORM` (`linux`, `linux-musl`, `macos` or `windows`): the Makefile otherwise picks the build machine's. `VK_CFLAGS` and `VK_LIBS` replace what `pkg-config vulkan` would give. For Linux ARM64 from Linux x86-64:

```bash
make -C native artifact PLATFORM=linux CC="zig cc -target aarch64-linux-gnu" \
  VK_CFLAGS="-IVulkan-Headers/include" VK_LIBS="-L$ARM64_LIBS -lvulkan"
```

where `$ARM64_LIBS` holds `libvulkan.so` (a link to `libvulkan.so.1` from the `arm64` `libvulkan1` package).

| Target | Loader link library | Where it comes from | At run time |
|--------|---------------------|---------------------|-------------|
| `x86_64-pc-windows-gnu` | `libvulkan-1.dll.a` (import library) | MSYS2 `mingw-w64-x86_64-vulkan-loader`, the LunarG Vulkan SDK's `Lib/vulkan-1.lib`, or made with `zig dlltool` (below) | `vulkan-1.dll`, installed with every Windows GPU driver |
| `aarch64-unknown-linux-gnu` | `libvulkan.so.1` | Debian / Ubuntu `libvulkan1` for `arm64` (`dpkg-deb -x`), or a target sysroot | the target's `libvulkan1` package and a driver (ICD) |
| `x86_64-unknown-linux-musl` | `libvulkan.so.1` | Alpine `vulkan-loader` (`apk fetch vulkan-loader`, or build inside Alpine) | the target's `vulkan-loader` and a driver |
| `aarch64-apple-darwin` | `libvulkan.1.dylib` | the LunarG Vulkan SDK for macOS, or Homebrew's `vulkan-loader` | the loader plus MoltenVK, in the app bundle or installed |
| `x86_64-apple-darwin` | `libvulkan.1.dylib` | the LunarG Vulkan SDK for macOS, or Homebrew's `vulkan-loader` | the loader plus MoltenVK, in the app bundle or installed |
| `x86_64-unknown-linux-gnu` (host) | `libvulkan.so` | `libvulkan-dev` | `libvulkan1` |

Without an SDK, a Windows import library can be made from the functions `libvk` calls, all of them `vk*` exports of `vulkan-1.dll`:

```bash
zig cc -target x86_64-windows-gnu -O2 -std=c11 -IVulkan-Headers/include -c -o vulkan.o native/vulkan.c
{ echo "LIBRARY vulkan-1.dll"; echo EXPORTS; nm -u vulkan.o | awk '$2 ~ /^vk/ { print $2 }' | sort -u; } > vulkan-1.def
zig dlltool -m i386:x86-64 -d vulkan-1.def -l libvulkan-1.dll.a
make -C native artifact PLATFORM=windows CC="zig cc -target x86_64-windows-gnu" \
  VK_CFLAGS="-IVulkan-Headers/include" VK_LIBS="$PWD/libvulkan-1.dll.a"
```

Checked from Linux x86-64 with zig 0.17: `x86_64-pc-windows-gnu` (a `libvk.dll` importing `vulkan-1.dll`, import library made as above) and `aarch64-unknown-linux-gnu` (a `libvk.so` needing `libvulkan.so.1`). The macOS row is untested.

Build coil-sdl's `libsdl` for the same target ([coil-sdl consume.md](https://github.com/ardax-corp/coil-sdl/blob/main/docs/consume.md#building-for-another-target)) and put both libraries where the build for that target looks for natives: its `--ffi-search-path` and the `path` of the `vk` and `sdl` `--ffi-native` rows (`[[ffi.native]]` with spool).

## Lifecycle

- `sdl.create_vulkan` then `vk.from_window`.
- Drop `Context` before `Window`.
- `Window.drop` does not destroy `VkSurfaceKHR`; the context does.
- Call `vk.shutdown()` and `sdl.quit()` when finished.

## CI / headless

Ubuntu runners typically have no presentable Vulkan window. Install `libvulkan-dev` (and optionally `mesa-vulkan-drivers`) so the **cdylib compiles**. Runtime smoke must soft-skip when `available()` is false or `create_vulkan` fails (dummy video driver). Do not fail the package matrix on missing GPU.

CI after `make test` runs `make examples-ci` (`clear_loop` / `mandelbrot` / `triangle`) when a sibling coil-sdl tree is present (pin above). Soft-skip is exit 0 (no ICD, dummy video, or missing sibling). GitHub Actions `GITHUB_TOKEN` cannot clone a **private** coil-sdl; set repo/org secret `COIL_CI_TOKEN` (classic PAT with `repo`) to check it out. Native compile of this package still does not require coil-sdl headers.
