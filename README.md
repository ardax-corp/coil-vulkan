# coil-vulkan

Vulkan 1.3 for [Coil](https://github.com/ardax-corp/coil-lang), called
directly: `vk::sys` is generated from the Vulkan registry (`vk.xml`), and
coil loads the Vulkan loader itself (`extern "vulkan"`). There is no C shim
and nothing to build.

On top of the binding:

| Module | What it gives |
|--------|---------------|
| `vk::sys` | Every Vulkan 1.3 core struct, enum, flag and command, plus tables for the optional extensions (`AccelerationStructureKHR::load(device)`, `MeshShaderEXT`, `DebugUtilsEXT`, `PipelineExecutablePropertiesKHR`, `HeadlessSurfaceEXT`, …) |
| `vk::gpu` | `Gpu::create(options)`: instance, validation layer + messenger, device with dynamic rendering, synchronization2, timeline semaphores, buffer device address and descriptor indexing; object names and command labels |
| `vk::resources` | `Buffer`, `Image`, `Commands`, sync2 barriers, copies, binary and timeline semaphores |
| `vk::pipeline` | Descriptor sets, pipeline layouts, push constants, compute and dynamic-rendering graphics pipelines, timestamp queries |
| `vk::accel` | Bottom- and top-level acceleration structures for ray queries |
| `vk::swapchain` | Swapchain with present modes, resize, minimize and frames in flight |
| `vk::present` | An SDL3 window's `Context`: `clear_present`, `present_rgba`, `draw_triangle`, `draw_quad`, `set_vsync`, `set_present_mode` |
| `vk::mem` | C memory (`Arena`) for pNext chains and mapped memory |
| `vk::shaders` | The SPIR-V of `shaders/` (examples and tests) |

Windows come from [coil-sdl](https://github.com/ardax-corp/coil-sdl)'s
`sdl3::` bindings (`SDL_Vulkan_CreateSurface`).

```coil
use sdl3::app::{Sdl, INIT_VIDEO};
use sdl3::video::{Window, WINDOW_VULKAN, WINDOW_RESIZABLE};
use vk::present::{from_window};

fn main() -> Result<(), string> {
    Sdl::init(INIT_VIDEO)?;
    let window = Window::create("demo", 800, 600, WINDOW_VULKAN | WINDOW_RESIZABLE)?;
    let ctx = match from_window(window.ptr) {
        Result::Ok(c) => c,
        Result::Err(e) => {
            return Result::Err(e.message());
        },
    };
    let _ = ctx.clear_present(30, 60, 90, 255);
    ctx.destroy();
    window.close();
    Sdl::quit();
    return Result::Ok(());
}
```

See [docs/api.md](docs/api.md) and [docs/consume.md](docs/consume.md).

## Requirements

- coil from current `main` / `edge` (callbacks during runtime extern calls,
  extern structs across modules: coil-lang #3311)
- The Vulkan loader, with its development symlink on Linux
  (`libvulkan-dev`: coil looks for `libvulkan.so`), and a Vulkan 1.3 driver
  (a GPU driver, MoltenVK, or Mesa's lavapipe for CPU rendering)
- SDL3 for `vk::present` (Ubuntu has no package yet: build it, or use
  `make -C ../coil-sdl sdl3`)
- Optional: `vulkan-validationlayers` (`GpuOptions.validation`)

## Developing

```bash
make test            # headless + swapchain tests, then present (SDL3 offscreen)
make examples-ci     # the examples, a few frames each
make gen-check       # vk::sys matches the pinned vk.xml
make shaders-check   # vk::shaders matches shaders/ (glslang)
make layout-check    # vk::sys struct layouts against the C headers
```

`make gen` fetches the pinned `vk.xml` (Vulkan-Headers v1.3.275, checked
against `gen/vk.xml.sha256`) and regenerates `src/vk/sys.coil` and
`native/layout_check.c`; `make shaders` recompiles `shaders/`.

`VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json` picks lavapipe,
as CI does.

## Status and limits

- Tested on Linux with lavapipe and the validation layer: headless
  rendering, compute, timestamps, timeline semaphores, buffer device
  address, mesh shaders, ray queries, debug names; a swapchain on
  `VK_EXT_headless_surface`; `vk::present` and the examples on SDL3's
  offscreen video driver.
- **Not yet run on a real GPU or a real window**, nor on macOS or Windows.
- Windows: `vk::mem` copies memory with C library functions it resolves
  through the Vulkan loader (`vulkan-1.dll`), which Windows does not
  re-export; it needs a fix before `vk::mem` works there.
- `VK_KHR_pipeline_executable_properties` is bound but untested (lavapipe
  lacks it).
