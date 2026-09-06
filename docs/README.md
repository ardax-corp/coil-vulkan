# coil-vulkan docs

- [API](api.md) — `init` / `from_window` / `clear_present` / `present_rgba` / `draw_triangle` / `draw_quad` / `set_vsync` / `set_present_mode`
- [Consuming in a project](consume.md) — sibling coil-sdl pin and `coil.lock`

Native code lives in `native/` (`libvk`). The Coil facade is `src/vk.hy` (`extern "vk"`). Window/WSI is [coil-sdl](https://github.com/ardax-corp/coil-sdl). This is not a coil-lang HostInvoke and not a full Vulkan API dump.
