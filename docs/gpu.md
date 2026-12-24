# Graphics device

`src/gpu/gpu.h` is the interface. This file says how the two implementations keep its promises.

## Vulkan

`src/gpu/vk`, Vulkan 1.3 core. `libvulkan.so.1` is opened at run time, so the program also starts without it and reports the reason.

### Extensions
| Extension | Used for | Without it |
|---|---|---|
| `EXT_extended_dynamic_state3` | blending, write mask, fill mode, sample mask, depth clamp as commands | part of the pipeline |
| `EXT_vertex_input_dynamic_state` | vertex layout as a command | part of the pipeline |
| `KHR_push_descriptor` | textures and storage | descriptor sets from pools |
| `EXT_custom_border_color` | any border colour | nearest of black, white, transparent |
| `EXT_depth_bias_control` | constant bias with float depth | right for depths from 0.5 to 1 |
| `KHR_acceleration_structure`, `KHR_ray_query` | `ray_tracing()` | null |
| `EXT_debug_utils` | names, scopes, validation messages | none |

`XMN_VK_DISABLE` turns them off, for tests and for drivers with defects: `all`, or a list of `blend`, `input`, `push`, `borders`, `bias`,
`rays`, `warmup`. `XMN_VK_LOSE_AFTER=n` pretends that submission n lost the device.

### Pipelines without stutter
With the first two extensions a pipeline depends only on program, target formats, sample count and kind of primitive, so a new
combination of render states never compiles anything. The cache folder `<cache>/vulkan` holds SPIR-V by the hash of the full text, the
driver's pipeline cache, and the list of pipelines that were used. The next start makes those in a worker thread; a draw that needs one
of them early takes it over. All files have checksums and are replaced atomically; they are written at the end and at most every 30
seconds. `prepare_program` fills the SPIR-V cache from any thread.

### Resources
- **Uniform blocks** are eight dynamic offsets into one descriptor set per combination of buffers: new constants cost one bind call.
  The set always covers 64 KiB behind the offset, for which buffers with `uniform` are made larger. A buffer without that flag must not
  be bound with `set_uniforms`.
- **Textures and storage** are pushed, only those that changed. All ordinary programs share one layout, so a new program keeps them.
- An unset texture, one of the wrong kind, and one that is also a target are replaced by opaque black.
- **Uploads** come from chunks of 8 MiB, preferably in graphics memory that the CPU can write. They are used again when the GPU has
  finished with the frame; chunks left from a peak are freed after about 120 submissions.
- Every submission has a number on a timeline semaphore. Objects are destroyed when the last submission that could use them is complete.

### Barriers and passes
Each texture has one layout for the whole image. Before a pass, every sampled texture that was written goes into its reading layout.
Buffer writes share one global barrier, set only when something depends on it. `begin_pass` does nothing until the first draw: a full
`clear_attachments` before that becomes the clear of the pass. If a draw needs something that is not allowed in a pass (a barrier, a
read-only depth target, an upload), the pass is interrupted and continued; queries are sums over such parts, may overlap and may span
passes.

### Window
`create_device` and the replacement of a lost surface use `SDL_RunOnMainThread`; the rules under "Window and threads" apply here too.
The format of the texture from `acquire_backbuffer` tells what the display expects: `BGRA8` or `RGBA8` sRGB-encoded values, and with
`hdr` either `RGB10A2` (HDR10, PQ and BT.2020) or `RGBA16F` (linear scRGB, 1.0 is 80 cd/m²); `color_space()` says which. Without `vsync` the order is mailbox,
immediate, FIFO. A hidden window gives no picture within 100 ms; `acquire_backbuffer` then returns null, as it does when minimised.

### Wrong passes
Both backends check every pass (`src/gpu/checks.h`), because hardware does not: attachments with different sample counts have already
caused a fault of the graphics card (Xid 13). Such a pass, and one with a wrong format, level, layer or resolve target, is left out with
all its draws and named once in the log. Attachments may differ in size; drawing is limited to the smallest. Pipelines take formats and
sample count from the pass, so they cannot differ from it. A sample count that the driver lacks becomes the nearest one it has;
`desc().samples` tells the real one.

### Loss of the device
After an error of the driver, or 30 seconds without progress (10 minutes on a software driver), `lost()` is true. All calls stay harmless: reads return zeros, queries
return 0, nothing is submitted. Make a new device.

## OpenGL

`src/gpu/gl`, OpenGL 4.5 core with direct state access. Nothing but the driver's own library is needed at run time; the functions
come from `SDL_GL_GetProcAddress`, or from `eglGetProcAddress` without a window. There is no ray tracing.

### Window and threads
1. The main thread calls `prepare_window(Api::OpenGL)`, creates the window with the returned flags, then starts the render thread.
2. The render thread calls `create_device`. SDL creates contexts only on the main thread, so the call hands that step over with
   `SDL_RunOnMainThread` and waits. **The main thread must keep pumping events until `create_device` has returned**; if it waits for
   the render thread instead, both hang. The context then belongs to the render thread.
3. The main thread reports `SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED` with `window_resized`, and 0 x 0 while the window is minimised.
4. The render thread destroys the device before the main thread destroys the window.

One thread can use one OpenGL device. The window system chooses the graphics card; `DeviceDesc::gpu` works only without a window.

### The same picture as Direct3D
- `glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE)` makes row 0 the top row. NVIDIA's driver then also gives edge pixels to the shape
  below them, as Direct3D does. Mesa does the opposite, which would move every picture of the user interface by one row. The device
  tests this when it starts; if needed it takes the lower-left origin and adds a line to vertex shaders that mirrors `gl_Position.y`.
- The size of a polygon offset unit is measured at the start for 16 bit, 24 bit and float depth, so a constant bias is plain depth.
  With float depth this holds only for depths from 0.5 to 1; closer surfaces get less bias, as the unit follows the exponent.
- Colour targets that the fragment shader does not write are masked, because NVIDIA's driver repeats the first output there.

### Limits
- Uniform blocks of the two stages share one name space: blocks with different contents need different member names, or NVIDIA's
  driver refuses to link them.
- Occlusion queries cannot overlap; the second one returns 0. Blits from multisampled textures cannot scale.
- Which sample a depth resolve takes is up to the driver. HDR output is not supported.
- `Statistics::pipelines_created` stays 0, since OpenGL has no pipeline objects.

### Speed
`gl_bench [draws] [frames]` measures the CPU time of small draws with new constants each. The program files in `<cache>/opengl` belong
to one driver version and are rewritten after an update. `__GL_THREADED_OPTIMIZATIONS=1` in the environment moves much of the work of
NVIDIA's driver to another thread.

### Checks
`DeviceDesc::validation` turns on `GL_KHR_debug`: errors go to the log and count in `opengl_validation_messages()`, and objects, passes
and scopes get their names in RenderDoc. Shader errors come back through `last_error()` only.

## Tests
`tests/gpu/common_*.cpp` run against both interfaces, `vk_*.cpp` and `gl_*.cpp` against one. They use software drivers unless
`XMN_TEST_HARDWARE=1`; the comment in `harness.h` explains the variables. `LVP_ICD` names a lavapipe manifest outside the system
folders. Validation messages, including those of synchronisation validation, fail a test. `vk_bench [vulkan|opengl] [frames]` measures
the CPU time of 3000 draws and of new programs.
