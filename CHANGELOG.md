# Changelog

## 0.2.0 (28 December 2026, preview)
About 74 % of the game code in use is rewritten in C++; the rest of the original `Xmen.exe` still runs.

- Rewritten: characters, attacks, cameras, enemies, world, menus, saved games, input, sound, effects, most of the drawing, start and main loop
- Films are played by decoders of our own; new setting for films in the language of the game (off by default)
- Print Screen saves a screenshot, as F12 does
- A damaged saved game no longer crashes the program

## 0.1.0 (25 December 2026, preview)
First version. It runs the original `Xmen.exe` of your own copy of the game on Linux without Wine. About a quarter of the game code in use is
already rewritten in C++.

- Import from folders, archives and discs, with verification and repair
- Vulkan and OpenGL, any window shape, Classic and enhanced picture
- Keyboard, mouse and game controllers
- Mods, an editor and inspectors
