# coil-vulkan API

Everything returns `Result<T, VkError>` where it can fail; `e.message()`
names the call and the `VkResult` (`vkCreateDevice: VK_ERROR_INITIALIZATION_FAILED`).
Handles are `int`s. The tests (`tests/headless.coil`, `tests/swapchain.coil`,
`tests/present.coil`) are worked examples of every module.

## vk::sys: the binding

Generated from `vk.xml` (`make gen`); the header comment of
`src/vk/sys.coil` has the full mapping. In short:

- Vulkan's own names: `VkBufferCreateInfo`, `vkCreateBuffer`,
  `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT`.
- `new_VkX()` is a zeroed struct with `sType` set. Pointer + count fields
  are `readonly Vec<T>` that Coil lends for the call (an empty Vec is NULL).
- Out-parameters: `mut S` for one struct, `Vec<int>` for arrays of handles.
- `pNext` is an address. Chained structs (and structs that commands take by
  address) live in C memory: `put_VkX(arena, s)` returns an address,
  `read_VkX(p)` reads one back, `put_VkX_array(arena, xs)` lays out an array.
- Vulkan 1.0–1.3 core commands and the surface and swapchain commands
  (`VK_KHR_surface`, `VK_KHR_swapchain`) are exported by the loader and
  called directly. Extension commands are loaded by pointer into a table:

  ```coil
  let accel = AccelerationStructureKHR::load(gpu.device);
  if accel.loaded { accel.vkCmdBuildAccelerationStructuresKHR(cb, ...); }
  ```

  Tables: `DebugUtilsEXT`, `DeferredHostOperationsKHR`,
  `AccelerationStructureKHR`, `MeshShaderEXT`,
  `PipelineExecutablePropertiesKHR`, `HeadlessSurfaceEXT`,
  `RayTracingPipelineKHR`. Ray queries need no commands of their own: enable
  `VK_KHR_ray_query` and its feature. `VK_EXT_shader_image_atomic_int64`,
  `VK_KHR_ray_tracing_position_fetch` and `VK_KHR_pipeline_library` bring
  their feature structs and constants only.

## vk::gpu

```coil
let gpu = Gpu::create(GpuOptions::headless("app"))?;
```

- `GpuOptions { app_name, instance_extensions, device_extensions, validation, present, feature_chain }`;
  `GpuOptions::headless(name)` has validation on and no window system.
  `feature_chain` is the address of extension feature structs to enable
  (`put_VkPhysicalDeviceMeshShaderFeaturesEXT(arena, f)`).
- `Gpu::create(options)`, `Gpu::create_with_surface(options, make_surface)`
  (the surface is made from the instance before a queue is picked).
- Fields: `instance`, `physical_device`, `device`, `queue`, `queue_family`,
  `api_version`, `device_name`, `validation`, `debug_utils`,
  `timeline_semaphores`, `buffer_device_address`, `descriptor_indexing`,
  `surface`.
- The device has dynamic rendering and synchronization2, plus timeline
  semaphores, buffer device address and descriptor indexing when present.
- `gpu.set_name(VK_OBJECT_TYPE_BUFFER, buffer, "name")`,
  `gpu.begin_label(cb, "pass")`, `gpu.end_label(cb)`: no-ops without
  debug utils.
- `validation_errors()` / `validation_warnings()`: messages the layer has
  reported so far (they are also printed to stderr).
- `gpu.destroy()`.

## vk::resources

- `Buffer::create(gpu, size, usage, memory_flags)`, `Buffer::host(gpu, size, usage)`
  (host-visible, mapped): `write_bytes`, `write_u32s`, `write_f32s`,
  `read_bytes(n)`, `read_u32s(n)`, fields `buffer`, `memory`, `mapped`,
  `address` (buffer device address when the usage asks for it), `destroy()`.
- `Image::create(gpu, w, h, format, usage)`: 2D, one mip, with a view when
  the usage needs one; `image.barrier(layout, ...)` tracks its layout.
- Sync2: `image_barrier`, `buffer_barrier`, `barriers(cb, images, buffers)`;
  copies `copy_image_to_buffer`, `copy_buffer_to_image`.
- `Commands::create(gpu)`: `begin()`, `submit(waits, signals)`, `wait()`,
  `run()` (submit + wait), `destroy()`.
- Semaphores: `binary_semaphore`, `timeline_semaphore(device, initial)`,
  `wait_timeline`, `signal_timeline`, `timeline_value`, `semaphore_info`.
- `shader_module(device, words)`.

## vk::pipeline

`binding`, `descriptor_set_layout`, `push_range`, `pipeline_layout`,
`compute_pipeline`, `graphics_pipeline(device, layout, vertex, fragment, color_formats)`
and `graphics_pipeline_stages` (dynamic rendering; viewport and scissor are
dynamic: `set_viewport`), `push_u32s`, `push_bytes`, `descriptor_pool`,
`allocate_set`, `write_storage_buffer`, `write_accel_structure`,
`timestamp_pool`, `query_results`, and a `destroy_*` for each.

## vk::accel

Ray queries over `VK_KHR_acceleration_structure`:
`accel_extensions()`, `accel_features(arena, next)` (feature chain),
`build_triangles(gpu, table, cmds, vertices, count)` (BLAS from a buffer
address of `vec3` floats), `instance(blas, index)`, `instance_buffer`,
`build_instances(...)` (TLAS); `AccelStructure { handle, buffer, address }`.

## vk::swapchain

`Swapchain::create(gpu, width, height, mode)` on `gpu.surface`:
`frame(fn (cb, image, view, w, h) => ...)` acquires, records, submits and
presents (two frames in flight); `clear`, `draw_triangle`, `draw_quad`,
`blit_rgba(pixels, w, h)`; `set_window_size(w, h)` (then the next frame
recreates), `set_present_mode`, `present_mode()`, `minimized()` (frames are
skipped while the window is 0×0), `destroy()`.

`PresentMode`: `Immediate`, `Mailbox`, `Fifo`. A mode the surface lacks
falls back to `Fifo`, which every surface has.

## vk::present

v1's API, in Coil. `from_window(window.ptr)` for an SDL3 window made with
`WINDOW_VULKAN` gives a `Context { gpu, swapchain, window }`:

| Call | Does |
|------|------|
| `clear_present(r, g, b, a)` | Clears the next image and presents it |
| `present_rgba(pixels, w, h)` | Uploads `w*h*4` RGBA bytes and blits them to the window |
| `draw_triangle()` | The built-in RGB triangle |
| `draw_quad(r, g, b, a)` | A full-window quad in one colour |
| `width()`, `height()` | The swapchain's size |
| `present_mode()`, `set_present_mode(mode)` | Present mode |
| `set_vsync(on)` | `Fifo`, or `Mailbox` (else `Immediate`) |
| `destroy()` | Also runs when the Context is dropped |

The window size is read on every call, so resizes need nothing from you.

## vk::mem

`Arena` (`alloc`, `u32s`, `u64s`, `f32s`, `bytes`, `c_string`, `c_strings`,
`reset`; freed when dropped) and `read_bytes`, `read_u32s`, `read_u64s`,
`read_c_string`, `write_bytes`, `write_u32s`, `write_u64s`, `write_f32s`
for C memory and mapped memory.
