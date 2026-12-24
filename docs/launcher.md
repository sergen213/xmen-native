# Launcher

`src/launcher` is the Qt 6 program `xmen-launcher`. It edits the settings file, imports the game and starts `xmen-native
--skip-launcher` beside it. All pictures are drawn for this project (`src/launcher/art`, `packaging/icon`).

| Page | Content |
|---|---|
| Play | Start, preset, skip the films, skip the launcher |
| Graphics | Presets and every single switch |
| Display | Window, picture size and shape, field of view of each camera, comfort, frame rate |
| Controls | Keys, mouse and controller buttons of every action, camera, dead zones, vibration |
| Audio | Device, four volumes, speakers, 3D sound for headphones |
| Saves | Import, export, backups, original settings from the registry |
| Mods | On, off, order, profiles, safe mode |
| Installation | Verify, repair, import again, move, delete, other copies |
| Diagnostics | Self-test, benchmark, report |

Languages: English, German, Turkish. After changing visible text run the target `update_translations` and fill in
`i18n/xmen-launcher_de.ts` and `_tr.ts`.

A controller works everywhere: D-pad or left stick moves the focus, A chooses, B goes back to the menu, the shoulder buttons
change the page, the right stick scrolls, Start starts the game. `Ctrl+1` to `Ctrl+9` open the pages.

## Settings

`src/core/config.h` is the only settings structure. `<config>/config.ini` is its text form: unknown keys survive, damaged lines
and values are ignored with a warning, and the file is replaced atomically. `Settings::graphics()` gives the switches in force:
those of the preset (one table in `config.cpp`) or, for `custom`, the player's own. Changing one switch copies the present preset
into `custom` first, and trying a preset does not lose the own choice.

Key names are SDL scancode names, so the place of a key counts, not what is printed on it. Names of controller controls are those
of SDL mappings, sticks with a direction (`lefty-`). Defaults are the tables at `0x831450` and `0x832ae0` of the executable.

## Saves

`<data>/saves`, or the folder set on the page, stands for `Documents/Activision/X-Men The Official Game`. The game uses the first
folder in it whose name does not start with a dot (`0x62f180`), so only `Save` may lie there; backups are in `<data>/save-backups`.

`Save/Data.Dat` has 2,092 bytes: 4 the program reads but does not check, 8 not understood, then four profiles of 520 bytes, each
starting with its name. The size check is that of the program (`0x47f650`, reading of code); the layout of the profiles is taken
from one supplied save. The launcher compares only the size, so other damage is not noticed.

The original keeps key assignments, resolution, shadows, anti-aliasing and mouse speed in the registry. They can be imported from
Wine's `user.reg` or an export of regedit into `<config>/registry.reg`.

## Mods

A mod is a folder in `<data>/mods` with a `mod.json` and a folder `files` that mirrors the game's folder. Its files are used
instead of the game's, which never changes.

```json
{
  "id": "clear-ice",
  "name": "Clear ice",
  "version": "1.2",
  "author": "Ada",
  "description": "Own ice textures.",
  "requires": ["texture-base", {"id": "tools", "version": "2.0"}],
  "conflicts": ["old-ice"],
  "native": "0.1"
}
```

Only `id` is required (small letters, digits, `-`, `_`, `.`). Versions are the lowest that will do; `native` is that of
xmen-native. When two mods have the same file, the later one in the order wins. A mod is left out, with the reason shown, when
something it needs is missing, off or too old, when it conflicts with an earlier one, or when it holds a program (`.exe`,
`.dll`). Safe mode (`game.mods = false`) starts the game without any mod. Choice and order are in `<config>/mods.json`.

`mods::overlays()` in `src/installer/mods.h` gives the runtime the folders to look into, highest priority first.

## Tests

`tests/launcher/test_ui.cpp` drives the real window offscreen with a stand-in for the installer, also with a virtual controller.
`launcher_capture <folder> [en|de|tr] [light|dark]` renders every page and wizard state to PNG files; `XMN_CAPTURE_SIZE=1280x800`
sets the window size and `QT_SCALE_FACTOR=2` the scale.
