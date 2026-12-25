# Rendering

How a recorded frame of the game becomes a picture. The Direct3D 9 front end (`src/d3d9`) records each picture as a
`d3d9::Frame`; `src/render` executes it on a `gpu::Device` and shows it.

```
submit()  ->  queue (one frame waits)  ->  Executor  ->  picture  ->  Presenter  ->  overlay  ->  window
guest thread                               render thread
```

| File | Purpose |
|---|---|
| `renderer.cpp` | The render thread: queue, settings, pacing, device loss, screenshots, statistics |
| `executor.cpp` | Resources, passes, draws, copies, queries |
| `pipelines.cpp`, `keys.h` | Shader translation, programs, pipelines, the list of known pipelines on disk |
| `present.cpp` | Scaling, black bars, the game's gamma ramp |
| `enhance.cpp`, `enhanced/` | Connects the enhanced passes with the frames; the passes themselves |
| `interpolate.cpp` | Pictures between two simulation steps |
| `overlay.cpp` | Developer overlay (Dear ImGui, `third_party/imgui`) |
| `dump.cpp`, `picture.cpp` | Frame dump, PNG |

## Passes
`Executor::collect()` reads the commands up to the point where a pass must end. It does everything that belongs outside a pass
and resolves the draws to GPU objects. `record()` then issues the pass.

- A clear of a whole target waits until the target is used and becomes the load operation of that pass.
- An update between two draws moves in front of the pass when no earlier draw of the pass read that part of the buffer or that
  texture. If one did and the game discards the old content, the buffer gets new memory. Otherwise the pass ends.
- A multisampled target is resolved once before it is sampled, copied or read.
- A draw that samples the target it writes gets a copy of the target.
- All targets of a pass get the same number of samples. The game combines the depth buffer, which may be multisampled without its
  knowledge, with textures of its own. Unequal counts are invalid and made the NVIDIA driver report a GPU fault.
- When the driver does not support a sample count, the next higher one is used, else the next lower one.
- New render targets start black. Direct3D 9 leaves them undefined.

## Shaders and pipelines
Shader text is made on worker threads as soon as a frame that needs it is submitted. Every combination of shaders, state and
target formats is written to `pipelines.bin` in the cache folder, together with the shader bytecode. At the next start the
render thread builds these pipelines while it has nothing else to do, or for at most 2 ms per picture. The file contains game
data and never belongs in a bug report or the repository. A change of `PipelineDesc` or the shader keys needs a new `kKeyVersion`.

## Time
- One frame may wait while another is executed. More would only add delay.
- `fps_limit` and `background_fps` sleep until the next multiple of the interval, without spinning. A hidden window shows nothing
  and runs at `background_fps` (30 when that is 0).
- **Frame interpolation** (option, off in Classic) draws the newest step again and again with constants between the previous step and
  the newest one. The picture is always one step, 33 ms, behind the simulation. Nothing is extrapolated.
  - Draws are matched by pipeline, buffers, index range, first texture and caller. The game passes most meshes along with the draw, so
    samples of the indices and texture coordinates stand in for the identity of a mesh. What is left over is compared again without
    texture and pipeline, then without the samples. Among several copies of one object the nearest one is the partner, after the
    camera's movement is taken out. In `Alk.AlkWOB`, while walking, 97 to 100 % of the 3D draws of most steps found their partner.
  - Smoke, fire and sparks have another number of vertices in each step, so the number does not count for them. Several clouds may stand
    at one place: the partner is the one with the most similar constants, and none when more than a tenth of them differ.
  - Vertex and pixel constants, fixed-function matrices, and positions of vertices that the game computes itself are blended.
  - Nothing is blended after a camera cut (the camera turned by more than 30 degrees, half of the objects moved by more than half
    a screen half, or less than half of the draws were found again). An object that jumps, or turns by more than 45 degrees in a step,
    is not blended either. Draws without perspective, such as the HUD, are never blended.
  - The game gets its own picture when it reads a target back.

## Device loss
The renderer keeps the content of textures and buffers in main memory. After a loss it opens a new device and fills them again;
render targets start black. After more than three losses in a minute, or when no device opens, `lost()` returns true. The game
then keeps running without a picture, and read-backs return nothing.

## What a frame looks like
Seen in `Alk.AlkWOB` with about 1000 draws and 11 passes:

1. Solid world, front to back in one run, then blended world surfaces.
2. Shadows: volumes write only stencil, into a target of their own that shares the depth buffer. The result is laid over the scene.
3. Characters, then particles and other transparent things.
4. Glow: `StretchRect` of the back buffer to 512, 256, 128 and 64 pixels, added over the scene.
5. The depth buffer is cleared, then the HUD.

## Hook points for enhanced graphics
`render::Hooks` in `executor.h`. The calls come between passes. All `gpu::Device` calls are allowed; the executor binds everything
again afterwards. `analyse_scene()` finds the places.

| Call | State of the targets |
|---|---|
| `frame_begins` | Nothing is drawn yet. The whole frame can be inspected, for example to draw a shadow map |
| `opaque_done` | After the last draw that writes depth without blending: everything solid is in colour and depth |
| `leave_out` | For each draw, once its pipeline exists: true and it is not drawn (the game's own shadows and ice, when something replaces them) |
| `scene_pipeline` | For each blended 3D draw of the main scene; may return another pipeline (soft particles) |
| `scene_shift` | Asked once after `frame_begins`: pixels added to the viewport of the 3D draws (temporal anti-aliasing) |
| `scene_done` | After the last 3D draw, before the game's glow |
| `before_hud` | After the glow; the next draw belongs to the HUD. Not called when the frame has no HUD |
| `device_lost` | Drop every GPU object |

A frame without 3D draws (menus, films, loading) only gets `frame_begins`; `ScenePoint::targets` is then null.

- Colour and depth: `targets->color[0]` and `targets->depth`. `Executor::readable()` returns them resolved and ready to sample,
  `Executor::lend()` returns the texture itself for reading and writing.
- Camera: `ScenePoint::view` and `projection` when `has_camera`, as row vectors, at the moment that the picture shows.
- Constants: read them from `ScenePoint::data`, not `Frame::data`; with interpolation only the former matches the picture.
- 3D or 2D: `is_flat_draw()`. The rows of the object-to-clip matrix are in c10 to c13 of every vertex shader of the game.
- `Executor::draw_again()` repeats a draw of the frame with another pipeline and, if wanted, other vertex constants (shadow maps, materials, ice).
- What a `ReadTexture` command returns must not change.

`Enhancer` (`enhance.cpp`) implements the hooks with `enhanced::Pipeline`. Classic and Classic Plus never call it.

## Developer tools
- `dump_frame()` writes one frame: `frame.json`, the shaders, the targets after each pass and the textures.
- The overlay shows frame times, GPU time per pass, the draws with their state, constants and shaders, textures and the camera.
  "Freeze frame" repeats one frame, holds the game and allows stepping through the draws.

## Tests and measurements
- `xmn_render_tests`: a device without GPU that checks the rules of `gpu.h`. Also run with ThreadSanitizer.
- `xmn_render_picture_tests`: pictures from Vulkan and OpenGL with software drivers, compared pixel by pixel. `LVP_ICD` names the
  lavapipe manifest when it is not installed system-wide.
- `xmn_render_bench [draws] [frames]`: CPU time of the renderer without a driver.
- `-DXMN_TRACY=ON` adds zones for the Tracy profiler (`profile.h`). Not built or tested so far.

Provisional numbers from a Ryzen 9 5950X and a GeForce GTX 1080 Ti that other programs kept busy (load average 60 to 95):

| What | Result |
|---|---|
| Renderer alone, 3000 draws (median) | 0.37 ms, 122 ns per draw |
| Interpolation, 3000 draws (median) | 2.5 ms to match (once per step), 0.43 ms to blend (once per picture) |
| `Alk.AlkWOB`, 1280x720, about 1040 draws, Vulkan | 2.6 ms CPU of the render thread including the driver, 0.9 ms GPU |
| The same with OpenGL | 3.6 ms CPU, 5 to 8 ms GPU |
| First picture of the level, OpenGL | 4.1 s without the list of known pipelines, 0.28 s with it |
