# Consuming coil-vulkan

Package name is `vk`. Put this package's `src/` **and** coil-sdl's `src/` on `[module] roots`. `extern "vk"` in `src/vk.hy` loads `dload("vk")`. Application code does not call `dload`.

Spool will own Coil-to-Coil deps once a public CLI can resolve git tags ([COI-219](https://linear.app/ardax/issue/COI-219)). Until then `{ git }` parses and the pin is `coil.lock`. Native `.so` / `.dylib` / `.dll` stay on `[ffi] search_paths` until [COI-60](https://linear.app/ardax/issue/COI-60).

## coil-sdl WSI pin

coil-sdl v1 at `9904b266` is renderer/RGBA blit only. This package needs the Vulkan WSI hooks:

- `create_vulkan` / `coil_sdl_window_new_vulkan`
- `vulkan_ext_count` / `vulkan_ext_at`
- `vulkan_create_surface` → `VkSurfaceKHR`

**Pin (main):** `8a14390188164bdf7cb6a48b62e1563d3b0aa72e` — GetWindowSize / poll Other / examples-ci (includes WSI). Newer `main` is fine if it still has those symbols.

coil-sdl `2f9eaa70400bc26820ac6d4b3bb1efb4cdf90f67` adds bulk `rgba_push_n` on the **SDL blit** path. This package mirrors that ABI in `libvk` (`coil_vk_rgba_push_n`); it does **not** call SDL's push. The WSI pin above is still enough to consume windows.

This package **dlopens** `libsdl` at runtime. Native compile does not need a coil-sdl checkout (CI only installs Vulkan headers/loader). Present still needs `libsdl` on the dynamic loader / `[ffi] search_paths`.

Until spool resolves git deps, the working path is a **sibling clone**.

## Sibling checkout

```toml
[module]
roots = ["./src", "../coil-sdl/src"]

[ffi]
search_paths = ["./native", "../coil-sdl/native"]
```

`[dependencies]` git entries are optional spool metadata. The compiler does not follow them for discovery.

Build order:

```bash
make -C ../coil-sdl   # WSI pin 8a143901+
make
```

`dload("vk")` finds `native/libvk.so`. `dload("sdl")` finds coil-sdl's `libsdl` on `search_paths`. `libvk` dlopens `libsdl` for WSI.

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

Run with `--allow-dload vk --allow-dload sdl`. Each stem also needs `--dload-pin STEM=SHA256` or `--dload-trusted STEM`; spool passes them from `coil.lock` (`[[package.native]] sha256`) or `trusted = true` dependencies. `make test` pins the `libvk` it builds.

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
rev = '8a14390188164bdf7cb6a48b62e1563d3b0aa72e'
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

CI after `make test` runs `make examples-ci` (`clear_loop` / `mandelbrot` / `triangle`) when a sibling coil-sdl tree is present (pin above). Soft-skip is exit 0 (no ICD, dummy video, or missing sibling). GitHub Actions `GITHUB_TOKEN` cannot clone a **private** coil-sdl; set repo/org secret `COIL_CI_TOKEN` (classic PAT with `repo`) to check it out. Native compile of this package still does not require coil-sdl headers.
