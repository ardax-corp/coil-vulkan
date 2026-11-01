# API

Module: `use vk::{…};` (package name `vk` from `coil.toml`). Window types come from `use sdl::{…}`.

Native instance / device / swapchain / present lives in this package's `native/` tree. It is not a coil-lang HostInvoke and not a complete Vulkan binding.

## Types

```coil
enum VkError { Init, Instance, Device, Surface, Swapchain, Present, Invalid, Unavailable }
enum PresentMode { Immediate, Mailbox, Fifo }

class Context { handle: int }
```

Handles are opaque native pointers cast to `int`. `Context` runs `coil_vk_context_free` from inherent `fn drop()`. Destroy the context before the SDL window.

## Functions

| Function | Description |
|----------|-------------|
| `init()` | Bookkeeping (idempotent) |
| `shutdown()` | Clear package state |
| `available()` | Loader works and ≥1 physical device exists |
| `from_window(int)` | Build a present context from `sdl.create_vulkan` (`win.handle`) |
| `last_error()` | Last native error string |

`Window` must be a Vulkan SDL window (`create_vulkan`). Blit windows return `Unavailable` / `Surface`.

`Context`:

| Method | Description |
|--------|-------------|
| `width` / `height` | Swapchain extent |
| `clear_present(r,g,b,a)` | Clear (0–255) + present |
| `present_rgba(Vec<byte>, w, h)` | Upload `w×h×4` RGBA in one `rgba_push_n` + present (fullscreen blit) |
| `rgba_begin` / `rgba_push` / `rgba_finish` | Incremental fill, then present (`rgba_push` stays for compatibility) |
| `draw_triangle()` | Hard-coded RGB triangle + present |
| `draw_quad(r,g,b,a)` | Fullscreen colored quad (0–255) + present |
| `present_mode()` | Mode last chosen for the swapchain |
| `set_present_mode(PresentMode)` | Prefer Immediate / Mailbox / Fifo (FIFO fallback) and recreate |
| `set_vsync(bool)` | `true` → FIFO; `false` → IMMEDIATE then MAILBOX then FIFO; recreates |

Coil FFI strings reject interior NULs, so RGBA cannot go over `string`. Arrays / `Vec<byte>` marshal as `ptr`: the VM copies each element to an `int64_t` scratch buffer. `present_rgba` uploads that buffer in one `coil_vk_rgba_push_n` after `rgba_begin` (then `rgba_finish`). Per-pixel `coil_vk_rgba_push` stays for native / compatibility. Native copies into a host-visible staging buffer, then into an `R8G8B8A8` image and **blits** to the swapchain (scale + format convert). If blit is unavailable, it copies 1:1 (swizzle to BGRA when needed) and clears the leftover region black.

C callers can use `coil_vk_present_rgba(ctx, int64_t *components, n, w, h)` (same begin / `push_n` / finish path; one `int64` per channel). `coil_vk_present_rgba` and `coil_vk_rgba_begin` reject `w`/`h` above 16384 or a `w*h` overflow.

`clear_present` / `present_rgba` use transfer commands. `draw_triangle` / `draw_quad` use a render pass and an embedded SPIR-V graphics pipeline (`gl_VertexIndex`, no vertex buffer; quad color is a push constant). The surface must support `TRANSFER_DST` (clear/rgba) and `COLOR_ATTACHMENT` (draw). Resize (`VK_ERROR_OUT_OF_DATE_KHR`) rebuilds the swapchain, image views, and framebuffers.

A `0×0` surface extent (minimized window, or some WSI) is **not** turned into a swapchain. Present returns `Swapchain` and leaves the context intact — retry after the window has a nonzero size. Failed acquire / begin / submit does not leave a frame fence unsignaled (that would deadlock the next `WaitForFences`).

Default present-mode pick is MAILBOX then FIFO (same as before this API). `set_vsync` / `set_present_mode` rebuild the swapchain through the same recreate path as resize / `OUT_OF_DATE`. FIFO is always the last fallback. C ABI: `coil_vk_set_vsync`, `coil_vk_set_present_mode` (`0` Immediate / `1` Mailbox / `2` Fifo), `coil_vk_present_mode`.

## Errors

| Variant | When |
|---------|------|
| `Init` | Reserved |
| `Instance` | `vkCreateInstance` failed |
| `Device` | Device create / queue pick failed |
| `Surface` | SDL surface create failed |
| `Swapchain` | Swapchain create failed, or present while the surface extent is `0×0` (minimized) |
| `Present` | Acquire / submit / present / upload failed |
| `Invalid` | Bad handle, size, or buffer length |
| `Unavailable` | No ICD, no present-capable device, or non-Vulkan window |

When `CI=true` or no device, prefer `available()` and skip present instead of treating it as a hard test failure. `examples/mandelbrot.coil` and `examples/triangle.coil` follow the same skip pattern as `examples/clear_loop.coil`.

## C ABI (FFI)

Declared in `extern "vk"` inside `vk.coil` (`coil_vk_*`). Loading needs `--allow-dload vk` **and** `--allow-dload sdl` (the cdylib links coil-sdl WSI). Both stems also need `--dload-pin STEM=SHA256` or `--dload-trusted STEM` (spool passes them from `[ffi] allow` plus `coil.lock` / `trusted = true`; see [consume.md](consume.md)).
