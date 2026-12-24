# Third-party register

Outside projects that were examined for xmen-native, and what may be done with each. What the programs really contain is listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md); a component moves there when its code or library is added. Our own repositories are
in [docs/reuse-matrix.md](docs/reuse-matrix.md). State of 2026-12-24; commits are the heads of that day.

## Candidates

| Project | Commit | Licence | Use |
|---|---|---|---|
| [MojoShader](https://github.com/icculus/mojoshader) | `d4b40d87737d` | Zlib | Direct3D shader bytecode to GLSL or SPIR-V |
| [OpenAL Soft](https://github.com/kcat/openal-soft) | `a4e571f67b1a` | LGPL, text of version 2 in `COPYING` | 3D sound and HRTF, as a shared library |
| [Dear ImGui](https://github.com/ocornut/imgui) | `34e18a4b854a` | MIT | Developer overlay |
| [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | `5b473bc30438` | MIT | Editor |
| [Tracy](https://github.com/wolfpld/tracy) | `7b9b4c137296` | BSD-3-Clause | Profiling, development builds only |
| [CORTAO](https://github.com/theagentd/CORTAO) | `420b168d88dd` | MIT | Ambient occlusion, if the GTAO of our siblings is not enough |

These come along when the parts named in the reuse matrix are copied:

| Project | Licence | With |
|---|---|---|
| [SMAA](https://github.com/iryoku/smaa) `71c806a838bd` | MIT | FleshFeast, AirXonix |
| [FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) | MIT | AirXonix |
| [FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) (FSR 3) | MIT, read in golazo99's copy (`third_party/FidelityFX-SDK/LICENSE.txt`) | golazo99 |

## Knowledge only, no code

| Project | Licence | What it taught us |
|---|---|---|
| [vgmstream](https://github.com/vgmstream/vgmstream) `cd98dc3337de` | ISC-style, see `COPYING` | Layout and codec of ZSND files (`src/meta/zsnd.c`). Its licence would allow use with a notice |
| [Zsnd-UI](https://github.com/ak2yny/Zsnd-UI) `66761489e05c` | GPL-3.0 | ZSND tables of the Raven games |
| [Game Extractor](https://github.com/wattostudios/GameExtractor) `1d3201e2fff3` | GPL-2.0 according to GitHub | Chunks of ZAL and ZSND archives. GPL-2.0 code may not fit GPL-3.0: take none |
| [QuickBMS mirror](https://github.com/LittleBigBug/QuickBMS) `5315ffe664b8` | GPL-2.0 according to GitHub | Nothing beyond the above |
| [DSOAL](https://github.com/kcat/dsoal) `7ce0fbd4a2f4` | LGPL-2.1 | How DirectSound3D and EAX map to OpenAL |

## Not to be used

| Project | Reason |
|---|---|
| [catdevgame/z-axis](https://github.com/catdevgame/z-axis) `5155dc7bcf54` | Says GPL-3.0, but the code is derived from original Z-Axis programs. Facts about formats only |
| Modified game programs and their notes | Nothing from them enters this repository |
