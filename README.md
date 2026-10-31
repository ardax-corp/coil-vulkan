# coil-vulkan

Vulkan present path for [Coil](https://github.com/ardax-corp/coil-lang) using [coil-sdl](https://github.com/ardax-corp/coil-sdl) for window/WSI. Package-native FFI (`extern "vk"`). Not coil-lang HostInvoke. Not a full Vulkan binding.

v1 creates an instance, picks a graphics+present queue, builds a swapchain from an SDL `VkSurfaceKHR`, and can **clear + present**, upload RGBA, or draw a **hard-coded triangle / colored quad** through a tiny graphics pipeline. Event polling stays on coil-sdl.

## Status

v1 — `init` / `available` / `from_window` / `clear_present` / `present_rgba` / `draw_triangle` / `draw_quad` / `set_vsync` / `set_present_mode`.

## How it uses coil-sdl

This package does **not** open windows. coil-sdl owns the window lifecycle:

1. `sdl.create_vulkan(title, w, h)` — `SDL_WINDOW_VULKAN` (no SDL renderer)
2. coil-vulkan reads `SDL_Vulkan_GetInstanceExtensions` and `SDL_Vulkan_CreateSurface` through coil-sdl's C ABI
3. coil-vulkan owns `VkInstance` / device / swapchain / present
4. `win.poll()` remains the event loop

Blit windows (`sdl.create`) are not valid Vulkan surfaces.

**coil-sdl pin:** `8a14390188164bdf7cb6a48b62e1563d3b0aa72e` on `main` (GetWindowSize / poll Other / examples-ci). See [docs/consume.md](docs/consume.md).

## Requirements

- coil-lang with finalizers (inherent `fn drop()`)
- libffi
- C11 toolchain
- **Vulkan** headers + loader (`libvulkan-dev`, MoltenVK / Vulkan SDK, or MSYS2 `mingw-w64-x86_64-vulkan-devel`)
- **coil-sdl** with Vulkan WSI, built (`libsdl`) and on `--ffi-search-path`
- SDL2 with Vulkan enabled (already required to build coil-sdl)

### Display / GPU

A real present needs:

- A display (X11/Wayland, Cocoa, Win32) — SDL dummy **cannot** create a Vulkan window
- A Vulkan ICD (GPU driver, MoltenVK, or lavapipe / `mesa-vulkan-drivers`)

Without an ICD: native **compile** still succeeds if headers/loader are present. `available()` is false; `make smoke`, `make test`, and `make examples-ci` **skip** present and exit 0. `make smoke` also runs headless `native/unit` checks (extent reject / fence hang / present-mode pick) that do not need a display.

Present returns `Swapchain` while the window is minimized (`0×0` current extent) instead of creating an invalid swapchain. Retry after restore.

macOS: MoltenVK if you want runtime; otherwise document-and-skip (CI does this). Windows: best-effort compile; runtime soft-skip is OK.

## Quick start

Sibling checkout (working consume path):

```bash
# next to this repo
# git clone https://github.com/ardax-corp/coil-sdl.git
# (WSI pin — see docs/consume.md)
make -C ../coil-sdl
make                    # native/libvk.{so,dylib,dll}
make smoke              # C ABI; skips present without ICD
make test               # coil harness (needs coil on PATH)
make examples-ci        # demos; soft-skip without ICD (needs sibling coil-sdl)
```

```coil
use sdl::{create_vulkan};
use vk::{init, from_window};

init()?;
let win = create_vulkan("hi", 640, 480)?;
let ctx = from_window(win.handle)?;
ctx.clear_present(0, 0, 32, 255)?;
ctx.present_rgba(pixels, w, h)?;
```

Demos (need display + ICD locally; print `skip:` without ICD/window):

```bash
FLAGS='--allow-env --allow-dload vk --allow-dload sdl --dload-trusted vk --dload-trusted sdl
  --ffi-search-path native --ffi-search-path ../coil-sdl/native --root ../coil-sdl/src'
coil $FLAGS examples/clear_loop.coil
coil $FLAGS examples/mandelbrot.coil
coil $FLAGS examples/triangle.coil
# COIL_VK_MODE=quad  — colored fullscreen quad instead of the triangle
```

Demos print avg FPS (`clock::mono_nanos` + `sdl.ticks_ms`) and quit on Quit / Esc. `COIL_VK_FRAMES` / `COIL_VK_SECONDS` cap the run. Locally, mandelbrot/triangle call `ctx.set_vsync(false)` (prefer IMMEDIATE, then MAILBOX, then FIFO) so FPS is not capped; CI leaves the default (MAILBOX then FIFO). The triangle demo draws through a render-pass pipeline (embedded SPIR-V), not `clear_present` / `present_rgba`.

The Mandelbrot demo **skips `fill_mandel` when zoom/center is unchanged** (default `COIL_VK_MANDEL_HOLD=3`, matching coil-sdl) but **presents every frame** from the last RGBA buffer. Same knobs as coil-sdl, with a `COIL_VK_` prefix:

| Env | Default | Role |
|-----|---------|------|
| `COIL_VK_MANDEL_EVERY` | `1` | recompute cadence (`0` = fill once then reuse) |
| `COIL_VK_MANDEL_HOLD` | `3` | hold the same view for N presents (`0` = static) |

## API pointers

| Coil | Role |
|------|------|
| `init` / `shutdown` | loader bookkeeping |
| `available()` | instance + ≥1 physical device |
| `from_window(win.handle)` | instance / surface / device / swapchain |
| `ctx.clear_present(r,g,b,a)` | clear swapchain image + present |
| `ctx.present_rgba(Vec<byte>, w, h)` | upload RGBA in one `rgba_push_n` + present |
| `ctx.draw_triangle()` | RGB triangle (embedded SPIR-V) + present |
| `ctx.draw_quad(r,g,b,a)` | fullscreen colored quad + present |
| `ctx.set_vsync(bool)` | off → IMMEDIATE/MAILBOX/FIFO; on → FIFO (recreates swapchain) |
| `ctx.set_present_mode` | `Immediate` / `Mailbox` / `Fifo` (fallback FIFO) |
| `sdl` `poll` | events (`Quit` / keys / mouse) |

See [docs/api.md](docs/api.md) and [docs/consume.md](docs/consume.md).

## License

MIT — see [LICENSE](LICENSE).
