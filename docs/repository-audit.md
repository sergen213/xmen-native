# Audit of our own repositories

State of 2026-12-24. The candidates with paths are in [reuse-matrix.md](reuse-matrix.md).

**Method.** `gh repo list sergen213` for the account; every commit below was compared with `git ls-remote` on this day. All file lists were
searched by name and content for the subjects this project lacks. *Read* means that the named files, or at least their headers, were opened.
*Search* means only the search and the README. **Nothing was built or run**; results of tests are those of the repositories' own documents.
Clones lie in `.references/` here or in sibling projects and were not changed.

**Licences**

| Mark | Meaning |
|---|---|
| GPL | GPL-3.0, the same as this project. Copy with a note of repository, commit and file |
| SA | "Source-available", all rights reserved by sergen213; it permits reading and personal builds, not reuse. He owns this project too, but **must agree before a file is copied here** |
| none | No licence file. Treat like SA |

GitHub lists `sergen213` as the only contributor of the twelve repositories checked, except joan-native, where 18 of 57 commits are
by `claude`.

## Same runtime family (the original program runs)

| Repository | Commit | Licence | Depth | What it is and what it offers here |
|---|---|---|---|---|
| Hooligans (local) | `976872a` | GPL | read | The seed of this tree: loader, 64/32-bit switch, exceptions, Win32, DirectDraw, launcher, packaging |
| FleshFeast (local) | `ffdb55c` | GPL | read | **Best donor.** GPU interface with Vulkan 1.3 and OpenGL 4.5, a full enhanced renderer, Direct3D game, 3D editor, sound streams |
| AirXonix (local) | `e57f35f` | GPL | read | Second enhanced renderer with cascaded sun shadows, temporal filters, FSR 1, ray tracing. Being worked on; its head has moved since |
| CM4 (local) | `a84aa4b` | GPL | search | GDI game. Compares C runtime results with the original (`scripts/reference/crt_oracle.c`) |
| [pizza2-native](https://github.com/sergen213/pizza2-native) | `9308cd29305b` | GPL | search | Origin of the runtime. 2D renderer, high-resolution art, release workflow |
| [axysnake-native](https://github.com/sergen213/axysnake-native) | `5aeaf5ab6520` | GPL | search | Older copy of AirXonix's renderer (`runtime/axy-runtime`), Qt editor with mesh and animation pages |
| [iron-john-hawk-native](https://github.com/sergen213/iron-john-hawk-native) | `a907edf42b42` | GPL | search | Replay of recorded draw lists as a test, inspector with export, gated release |

## 3D engines and renderers

| Repository | Commit | Licence | Depth | What it is and what it offers here |
|---|---|---|---|---|
| [supercan-linux](https://github.com/sergen213/supercan-linux) | `65a5c4acb00a` | SA | read | **The only Direct3D 9 code**: shader bytecode reader, translation to GLSL, fixed function on OpenGL 3.3 |
| [golazo99](https://github.com/sergen213/golazo99) | `78052d0f6051` | GPL | read | Vulkan ray tracing with skinned characters, denoiser, FSR 3, frame limiter, Jolt |
| [joan-native](https://github.com/sergen213/joan-native) | `8709901dbf12` | SA | read | Acceleration structures that follow meshes skinned by the CPU; probes, reflections, ImGui overlay, Tracy macros |
| [citroen-c4-robot-linux](https://github.com/sergen213/citroen-c4-robot-linux) | `c05095e9df44` | SA | read | Cascade fitting without dependencies, interpolation between ticks, ray tracing, benchmark script |
| [ChickenRun-Linux](https://github.com/sergen213/ChickenRun-Linux) (private) | `e5c3dcabe23e` | none | read | SSR, SVGF-like denoiser, global illumination, CORTAO, FSR 3. **Built from recovered original source**: only `game/compat` is our own work |
| [openunderworld](https://github.com/sergen213/openunderworld) | `e21296b57cbc` | SA | search | Animation blending and IK, hair, ocean, CORTAO, ray-traced indirect light, Anti-Lag, benchmark script |
| [sotr-native](https://github.com/sergen213/sotr-native) | `5126bf18669f` | none | search | Vulkan layer for a Linux game: ray-traced shadows with filter, CORTAO, FSR 4, latency |
| [pusu-uyanis-linux](https://github.com/sergen213/pusu-uyanis-linux) | `990d65c3597e` | SA | search | Ray queries, FSR 3, Jolt ragdoll, picture checks for ray tracing (`checks/`) |
| [kabus22-linux](https://github.com/sergen213/kabus22-linux) | `2b30b1663913` | SA | search | Ray-traced signals with temporal filter, FSR 3, texture enlargement |
| [ikv-linux](https://github.com/sergen213/ikv-linux) | `047bd84bd905` | SA | search | Ray-traced lighting, cascades in OpenGL and Vulkan, FSR 3 |
| [etiyami](https://github.com/sergen213/etiyami) | `3234fd6595af` | SA | search | Ray-query effects, FSR 3 |
| [bugs-bunny-time-linux](https://github.com/sergen213/bugs-bunny-time-linux) | `41f234893347` | SA | search | Fixed step with interpolation, cascades, FSR 3, sound through OpenAL |
| [toyota-trafik-oyunu](https://github.com/sergen213/toyota-trafik-oyunu) | `52d514669d5c` | SA | search | Ray-marched clouds, FSR 3, Jolt |
| [openanniversary](https://github.com/sergen213/openanniversary) | `441eda154b94` | SA | read | A logger that replaces entries of the Direct3D 9 function table inside a Wine prefix (`tools/dxhook`) |
| [hotrod-native](https://github.com/sergen213/hotrod-native) | `1900dc56a494` | GPL | search | Input bindings with conflict rules (`src/input/actions.h`), FSR, OpenGL and Vulkan |
| [worldcup98-native](https://github.com/sergen213/worldcup98-native) | `568a634e1787` | SA | search | Skinned models, sound through OpenAL. golazo99 has the newer form of the shared parts |
| [black-white-apple-silicon](https://github.com/sergen213/black-white-apple-silicon) (private, new) | `3311af6c83c7` | SA | search | Based on openblack, Metal on macOS. Nothing for us |

## Editors

| Repository | Commit | Licence | Depth | What it is and what it offers here |
|---|---|---|---|---|
| FleshFeast `src/editor` | `ffdb55c` | GPL | read | Qt editor with 3D view, properties, checks, sound player; about 4,400 lines |
| [ChickenRun-Editor](https://github.com/sergen213/ChickenRun-Editor) (private) | `58deb8423dad` | none | read | ImGui and ImGuizmo with the engine in one process; gizmo mathematics with tests |
| [openunderworld-editor](https://github.com/sergen213/openunderworld-editor) | `1110751ddcda` | SA | read | ImGui; animation editor, glTF and BVH import and export |
| BoarderZone (local, no Git) | – | GPL | search | Track browser and replay animation; not a game host |

Not relevant: `Hamsterball` (only a disc image), and the account's web, hotel and club projects, which were not opened.

## What no repository has

- **HRTF or 3D DirectSound buffers.** A content search found neither.
- **Shader model 1.1 completely.** supercan-linux stops at `sub`, `slt`, `lit`, `dst`, `m3x3`, `m4x4` and `expp`
  (`src/assets/d3d9_glsl.cpp`, `expression()`, ends in "unsupported executable opcode"). All seven occur in the texts of this game's
  shaders in `.local/game/X-Men/shaders`.
- **Tracy in use.** Only joan-native has macros for it, off by default (`src/engine/profile.hpp`).
- **Screen-space GI as a separate effect outside ChickenRun-Linux.** AirXonix adds one bounce inside its ambient occlusion.
- **Hardware rays tested on a real card in this family.** FleshFeast's were only checked with lavapipe, and the GTX 1080 Ti has no ray
  queries (`docs/ray-tracing.md` there).
