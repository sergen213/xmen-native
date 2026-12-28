# xmen-native

Play your own copy of *X-Men: The Official Game* (PC, 2006) on Linux without Wine or Proton.

**What it is:** a native Linux program that runs the game's original `Xmen.exe` from your installation and gives it native
versions of everything it needs from Windows: files, registry, windows, input, DirectSound and Direct3D 9. **The original
program still runs.** Its functions are being rewritten in C++ one after the other, until none of the original is left; about three quarters
of the code that the game uses are done ([docs/port-status.md](docs/port-status.md)). This project contains no game files.

**What you need:** your own copy of the game, a 64-bit x86 processor, and Vulkan 1.3 or OpenGL 4.5.

## Features
- Import from an installed folder, ZIP, RAR, 7z, ISO, BIN/CUE or several discs, with verification and repair
- Vulkan and OpenGL; window shapes from 5:4 to 21:9 tested, without stretched menus, with the field of view of each camera kept
- Classic picture, unchanged, or an enhanced one: anti-aliasing, better filtering, ambient occlusion, reflections, bloom, tone
  mapping, and smooth motion between the game's 30 steps per second
- Keyboard, mouse and game controllers with rumble and free bindings; several controllers and hot plug
- Saves in the original's own format: those of the original program can be imported; every save keeps its previous version
- Mods as separate folders; the installation is never changed
- An editor and inspectors for levels, models, animations, textures, sound and saves

## Start
1. Get the AppImage, or build it: [BUILDING.md](BUILDING.md).
2. Start it. The launcher asks for your copy of the game and imports it.
3. Press Play.

Without the launcher: `xmen-native --import-media PATH`, then `xmen-native --skip-launcher`. `xmen-native --help` lists the rest.

## State
See [docs/progress.md](docs/progress.md) for what has been tested and [KNOWN_ISSUES.md](KNOWN_ISSUES.md) for what is wrong or
untested.

## Documents
[Architecture](docs/architecture.md) · [Decisions](docs/architecture-decisions.md) · [Engine](docs/engine.md) ·
[File formats](docs/formats.md) · [Comparison with the original](docs/parity.md) · [Testing](docs/testing.md) ·
[Import](docs/media-import.md) · [Launcher](docs/launcher.md) · [Editor](docs/editor.md)

## Licence
GPL-3.0-only for this project's own code ([LICENSE](LICENSE)), third-party parts in [THIRD_PARTY.md](THIRD_PARTY.md). The game belongs to
its owners. This project is not connected with Activision, Marvel, Z-Axis or Beenox.
