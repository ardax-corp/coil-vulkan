# Consuming coil-vulkan

Package name is `vk`. Put this package's `src/` **and** coil-sdl's `src/` on `[module] roots`. `extern "vk"` in `src/vk.hy` loads `dload("vk")`. Application code does not call `dload`.

Spool will own Coil-to-Coil deps once a public CLI can resolve git tags ([COI-219](https://linear.app/ardax/issue/COI-219)). Until then `{ git }` parses and the pin is `coil.lock`. Native `.so` / `.dylib` / `.dll` stay on `[ffi] search_paths` until [COI-60](https://linear.app/ardax/issue/COI-60).

## coil-sdl WSI pin

coil-sdl v1 at `9904b266` is renderer/RGBA blit only. This package needs the Vulkan WSI hooks:

- `create_vulkan` / `coil_sdl_window_new_vulkan`
- `vulkan_ext_count` / `vulkan_ext_at`
- `vulkan_create_surface` → `VkSurfaceKHR`

**Pin:** checkout coil-sdl at the merge commit of that WSI PR (or newer `main`). Record `rev` + `content_hash` below. CI checkouts the same `ref`.

Until spool resolves git deps, the working path is a **sibling clone**.

## Sibling checkout

```toml
[module]
roots = ["./src", "../coil-sdl/src"]

[ffi]
search_paths = ["./native", "../coil-sdl/native"]
```

This repo's `coil.toml` already lists `../coil-sdl/src` so `use sdl::{Window}` resolves for the facade.

`[dependencies]` git entries are optional spool metadata. The compiler does not follow them for discovery.

Build order:

```bash
make -C ../coil-sdl
make              # needs COIL_SDL_DIR=../coil-sdl (default)
```

`dload("vk")` finds `native/libvk.so`. `dload("sdl")` finds coil-sdl's `libsdl` on `search_paths`.

Then:

```coil
use sdl::{create_vulkan};
use vk::{init, from_window};

init()?;
let win = create_vulkan("hi", 640, 480)?;
let ctx = from_window(win)?;
ctx.clear_present(16, 32, 64, 255)?;
```

Run with `--allow-dload vk --allow-dload sdl`. `make test` writes native sha256 pins for both libraries.

## Git dep and coil.lock

```toml
[dependencies]
vk = { git = "https://github.com/ardax-corp/coil-vulkan.git" }
sdl = { git = "https://github.com/ardax-corp/coil-sdl.git" }

[module]
roots = ["./src", "./.spool/deps/vk/src", "./.spool/deps/sdl/src"]

[ffi]
search_paths = ["./.spool/deps/vk/native", "./.spool/deps/sdl/native"]
```

`coil.lock` (example shape; fill SHAs after checkout):

```
# spool lockfile v1
[[package]]
name = 'vk'
git = 'https://github.com/ardax-corp/coil-vulkan.git'
rev = '<commit SHA>'
content_hash = '<tree SHA>'

[[package]]
name = 'sdl'
git = 'https://github.com/ardax-corp/coil-sdl.git'
rev = '<WSI merge SHA>'
content_hash = '<tree SHA>'
```

```bash
git rev-parse HEAD
git rev-parse 'HEAD^{tree}'
```

## Lifecycle

- `sdl.create_vulkan` then `vk.from_window`.
- Drop `Context` before `Window`.
- `Window.drop` does not destroy `VkSurfaceKHR`; the context does.
- Call `vk.shutdown()` and `sdl.quit()` when finished.

## CI / headless

Ubuntu runners typically have no presentable Vulkan window. Install `libvulkan-dev` (and optionally `mesa-vulkan-drivers`) so the **cdylib compiles**. Runtime smoke must soft-skip when `available()` is false or `create_vulkan` fails (dummy video driver). Do not fail the package matrix on missing GPU.
