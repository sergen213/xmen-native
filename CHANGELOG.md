# Changelog

## Not released yet
More than 80 % of the game code in use is rewritten in C++; the rest of the original `Xmen.exe` still runs.

- Storm collides with her surroundings as in the original (0.2.0 gave her the wrong kind of body)
- Rewritten: the script language of the menus (Lua), the writing of saved games, shadows, cloth, textures and pictures, sound streams, the mouse in the menus
- Music and speech follow their own volume settings again (0.2.0 played both at the volume of the effects)
- Rewritten since: the sound mixer, the frame of the whole drawing, half of the library of the menus, areas and triggers of the physics
- Microsoft's helper library D3DX is no longer used
- Enhanced graphics: figures with many bones (for example in mission 2) take part in the intermediate pictures and the smoothing of edges
- Flames and bolts of lightning no longer depend on chance leftovers in memory
- All 28 missions have been won by the autopilot, the laser turrets of missions 25 and 26 and Nightcrawler's choice of targets are as in the original
- Words of memory that the original reads without ever setting them have fixed values now, so the game no longer depends on what stood there before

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
