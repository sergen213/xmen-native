# Third-party notices

xmen-native is licensed under GPL-3.0 (see [LICENSE](LICENSE)). It contains no part of *X-Men: The Official Game*.

## Source of this tree

The project was seeded from [hooligans-native](https://github.com/sergen213/hooligans-native), commit `976872a`, GPL-3.0, by the same
owner.

## Compiled into the programs

| Component | Licence |
|---|---|
| [nlohmann/json](https://github.com/nlohmann/json) | MIT, © Niels Lohmann. Parts: © Björn Hoehrmann (MIT), © Florian Loitsch (MIT), © The Abseil Authors (Apache-2.0), © Evan Nemerson (CC0-1.0) |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT, © Omar Cornut |
| [SMAA](https://github.com/iryoku/smaa) | MIT, © Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro, Diego Gutierrez |
| [FidelityFX Super Resolution 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) (sharpening only) | MIT, © Advanced Micro Devices, Inc. |
| [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) | MIT, © Advanced Micro Devices, Inc. |

The full texts are in `packaging/licences/compiled-in`.

## Shared libraries

| Component | Licence |
|---|---|
| [SDL 3](https://www.libsdl.org/) | Zlib |
| [shaderc](https://github.com/google/shaderc) | Apache-2.0 |
| [glslang](https://github.com/KhronosGroup/glslang) (needed by shaderc) | BSD-3-Clause and others, see its licence text |
| [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) (needed by shaderc) | Apache-2.0 |
| [Qt 6](https://www.qt.io/) (Widgets, Svg, Concurrent) | LGPL-3.0 |
| [GLib](https://gitlab.gnome.org/GNOME/glib) (needed by Qt) | LGPL-2.1-or-later |
| [OpenSSL](https://www.openssl.org/) | Apache-2.0 |
| [libarchive](https://www.libarchive.org/) | BSD-2-Clause, some files under other BSD terms |
| [zlib](https://zlib.net/) | Zlib |

An AppImage also contains libraries that these need. The packaging scripts collect their licence texts and versions, and the
source code of the LGPL parts, into the image; `packaging/component-licences.json` lists them.

## Packaging

| Component | Licence |
|---|---|
| [innoextract](https://constexpr.org/innoextract/) 1.9, a separate program in the AppImage | Zlib; the static build contains Boost, bzip2, xz, zlib |
| [AppImage runtime](https://github.com/AppImage/type2-runtime) | MIT; contains libfuse (LGPL-2.1), squashfuse (BSD-2-Clause), musl (MIT), zstd (BSD-3-Clause), zlib, mimalloc (MIT). Texts in `packaging/licences/appimage-runtime` |

## Knowledge, no code

- The reader for InstallShield cabinets was written for this project with format knowledge from
  [unshield](https://github.com/twogood/unshield) (MIT, © 2003 David Eriksson).
- Facts about the game's behaviour on Windows come from the issue trackers of
  [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) (MIT) and [DDrawCompat](https://github.com/narzoul/DDrawCompat) (0BSD), see
  [docs/external-research.md](docs/external-research.md).

If code from another project is added, it is listed here first, with commit, file and licence.
