# Reuse matrix

State of 2026-12-24. Commits and licence marks (GPL, SA, none) are explained in [repository-audit.md](repository-audit.md). SA and "none"
need the owner's agreement before anything is copied.

**Validation** says what is known today. *Theirs* = tests or measurements recorded in the source repository. *None here* applies to every
row: nothing has been built in this project yet. When a part is taken, add its state and list it in `THIRD_PARTY_NOTICES.md`.

Folders: `FF` = `/mnt/1TBNVME/Projects/FleshFeast`, `AX` = `/mnt/1TBNVME/Projects/AirXonix/runtime/axy-runtime/renderer`,
`REF` = `/mnt/1TBNVME/Projects/PizzaConnection2/.references`, `IJH` = `/mnt/1TBNVME/Projects/IronJohnHawkTheShardsOfPower/.references`,
`CM4` = `/mnt/1TBNVME/Projects/CM4/.references`.

## Take first

| Need | Source | Licence | Changes needed | Validation |
|---|---|---|---|---|
| Device interface, Vulkan 1.3 and OpenGL 4.5 | `FF/src/renderer/gpu.h`, `vulkan/`, `opengl/gl_device.cpp`, `embed_shader.cmake`, `shaders.cmake`, `shaders/bindings.glsl` | GPL | Add what Direct3D 9 needs: index buffers, BC and 16-bit formats, stencil, cube and volume textures, more blend operations, separate alpha blending, depth bias, fill mode, mirrored addressing | Theirs: `tests/renderer`, both backends |
| Shader bytecode to GLSL | `REF/supercan-linux/src/assets/d3d9_shader.*`, `d3d9_glsl.*`, `tests/d3d9_shader_test.cpp` | SA | Add the seven missing instructions; OpenGL uniforms to our binding macros | Theirs: 884 lines of tests |
| The same, from outside | [MojoShader](https://github.com/icculus/mojoshader) `d4b40d87737d` | Zlib | C library; reads shader models 1 to 3, has GLSL and SPIR-V output and an assembler | Not tried. **The choice if the owner does not release supercan's code** |
| Fixed function | `REF/supercan-linux/src/render/d3d9_device.*` | SA | Use as a list of rules (half-pixel shift, clip depth, winding, state defaults; comment at the top of the header). It is bound to OpenGL 3.3 and draws indexed lists only | Theirs |
| Recorded draw lists for comparison | `REF/openanniversary/tools/dxhook/` | SA | Log shaders, constants and render states, and other draw calls | Theirs: used with Wine and DXVK |

## Enhanced picture

| Need | Source | Licence | Changes needed | Validation |
|---|---|---|---|---|
| Ambient occlusion | `FF/src/renderer/shaders/occlusion*`, `enhanced/occlusion.*`; or `AX/shaders/ambient.comp` (GTAO with one light bounce) | GPL | Need depth and normals of our scene | Theirs: part of measured presets |
| Reflections | `FF/src/renderer/shaders/reflections*`; `AX/shaders/reflect.comp` | GPL | Need material values the game does not have | Theirs |
| Light in fog | `FF/src/renderer/shaders/fog.comp`, `fog_smooth.comp`, `enhanced/atmosphere.*` | GPL | Walks through lamps, not a froxel grid; needs a lamp list | Theirs |
| Lamp shadows | `FF/src/renderer/enhanced/shadow_maps.*`, `shaders/world_shadows.glsl` | GPL | Skinned meshes change in every picture, so the cache helps only for static parts | Theirs |
| Sun shadows in cascades | `AX/shaders/sun.comp`, `shadow_range.comp`, `common/prepare.cpp`; fitting alone: `REF/citroen-c4-robot-linux/src/rendering/quality/ShadowCascades.*` | GPL; SA | The citroen file depends only on the standard library | Theirs |
| Bounced light | `FF/src/renderer/enhanced/probe_grid.*`, `ray_level.*`, `ray_trees.*`, `shaders/probes*`, `rays.glsl` | GPL | Level triangles from our draw list | Theirs: 0.4 to 0.6 ms with software rays on a GTX 1080 Ti |
| Bloom, SMAA, FXAA, HDR10 | `FF/src/renderer/enhanced/bloom.*`, `anti_aliasing.*`, `smaa/`, `shaders/` | GPL, SMAA is MIT | Namespaces | Theirs |
| Temporal anti-aliasing, FSR 1 | `AX/shaders/taa.comp`, `easu.comp`, `rcas.comp`, `third_party/fsr1` | GPL, FSR is MIT | TAA needs motion vectors | Theirs |
| FSR 3 | `REF/golazo99/renderer/vulkan/fsr/fsr3.*`, `tools/ffx_fsr3_blobs.py`, `third_party/FidelityFX-SDK` | GPL; the SDK's `LICENSE.txt` is MIT | Vulkan only, motion vectors | Theirs |

## Ray tracing

| Need | Source | Licence | Changes needed | Validation |
|---|---|---|---|---|
| Structures behind the device interface | `FF/src/renderer/vulkan/vk_rays.cpp` | GPL | Add refitting for animated meshes | Theirs: lavapipe with validation; no real card |
| Characters skinned on the GPU | `REF/golazo99/renderer/vulkan/src/vk_rt.cpp`, `shaders/rt_skin.comp` | GPL | Our vertices, bone constants from the shader registers | Theirs |
| Characters skinned by the CPU | `REF/joan-native/src/engine/vk_rt.*` | SA | Refits, rebuilds every 64th update | Theirs: smoke and fallback tests |
| Denoiser | `REF/golazo99/renderer/vulkan/shaders/rt_temporal.comp`, `rt_atrous.comp`, `rt_upsample.comp`; `AX/shaders/temporal.comp`, `spatial.comp` | GPL | Motion vectors | Theirs |
| Shadows, one bounce | `REF/golazo99/renderer/vulkan/shaders/rt_shadow.comp`, `rt_gi.comp` | GPL | Scene layout | Theirs |

## Motion, sound, tools

| Need | Source | Licence | Changes needed | Validation |
|---|---|---|---|---|
| Even frame limiter | `REF/golazo99/renderer/include/f99/renderer/frame_pacer.hpp` | GPL | None; spins for up to 1.5 ms | Theirs |
| Interpolation between ticks | `REF/citroen-c4-robot-linux/src/core/frame_interpolation.*` | SA | Its matrix blend is general; matching draws between pictures is our work | Theirs: `frame_interpolation_test.cpp` |
| Mixer with streams and a voice group | `FF/src/audio/mixer.*` | GPL | 3D buffers, listener, and HRTF are missing | Theirs |
| HRTF | [OpenAL Soft](https://github.com/kcat/openal-soft) `a4e571f67b1a` | LGPL (`COPYING`) | Link as a shared library | Not tried |
| Developer overlay | [Dear ImGui](https://github.com/ocornut/imgui), [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) `5b473bc30438`; example `REF/joan-native/src/engine/dev_overlay.cpp` | MIT; SA | Draw through `gpu.h` | Not tried |
| Profiler | [Tracy](https://github.com/wolfpld/tracy) `7b9b4c137296`; macros as in `REF/joan-native/src/engine/profile.hpp` | BSD-3-Clause; SA | The macros are ten lines: write our own | Not tried |
| Editor with 3D view | `FF/src/editor` | GPL | Qt, not ImGui; our formats | Theirs |
| Gizmo and picking | `IJH/ChickenRun-Editor/src/editor/viewport/Gizmo*` | none | ImGuizmo itself is enough for most uses | Theirs: `ViewportGizmoTest.cpp` |
| Animation tools, glTF and BVH | `IJH/openunderworld-editor/src/edit/Anim*` | SA | Our skeletons | Theirs |
| Blending and IK | `CM4/openunderworld/src/anim/Blend.cpp`, `Ik.cpp` | SA | Only for tools; the game animates itself | Theirs |
| Benchmark of the enhanced picture | `FF/tests/renderer/bench_enhanced.cpp` | GPL | Our scene | Theirs |
| Input bindings | `REF/hotrod-native/src/input/actions.h` | GPL | Output must be DirectInput states | Theirs |

## Do not take

| Source | Reason |
|---|---|
| ChickenRun-Linux outside `game/compat` | Recovered source of the original game |
| [catdevgame/z-axis](https://github.com/catdevgame/z-axis) | Code derived from the original programs, whatever its licence says |
| FSR 4 parts of sotr-native and openunderworld | No licence check done; no use on the target card |
| Jolt Physics for the game | Replaces Havok in the native game (decision 4); set-up as in golazo99 and toyota-trafik-oyunu |
