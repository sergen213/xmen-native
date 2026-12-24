# Graphics device

`src/gpu/gpu.h` is the interface. This file says how the two implementations keep its promises.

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
