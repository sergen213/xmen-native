# Status of the rewrite

**The original program still runs inside ours.** This page counts how much of it has been replaced. How: [port-guide.md](port-guide.md).

| Part | Functions | KB | Used in missions 1 to 24 | KB | Rewritten | KB | Share of the used code | Not compared |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Foundation: texts, XML, objects, tuning | 1351 | 271 | 1129 | 235 | 1133 | 233 | 96.0 % | 138 |
| Scene, effects, meshes, menu engine | 2087 | 493 | 1436 | 350 | 1442 | 346 | 91.4 % | 283 |
| World: objects, spawning, AI | 3929 | 605 | 2312 | 428 | 2301 | 427 | 99.2 % | 99 |
| Missions, characters, attacks, cameras | 2124 | 491 | 1534 | 416 | 1638 | 421 | 100.0 % | 110 |
| Sound events, HUD, menus, main program | 1362 | 276 | 979 | 207 | 1180 | 236 | 99.9 % | 333 |
| Library for films (CRI) | 1727 | 201 | 215 | 14 | 0 | 0 | 0.0 % | 0 |
| Direct3D helpers (D3DX) | 1304 | 346 | 297 | 74 | 25 | 3 | 2.5 % | 8 |
| Havok | 1369 | 297 | 768 | 181 | 120 | 34 | 18.8 % | 6 |
| Scripts of menus: Lua bindings (Sidecar) | 90 | 17 | 74 | 13 | 0 | 0 | 0.0 % | 0 |
| Lua | 372 | 56 | 178 | 25 | 188 | 27 | 99.8 % | 28 |
| Packages and elements of menus (Sidecar) | 436 | 49 | 255 | 35 | 0 | 0 | 0.0 % | 0 |
| Havok, second part | 332 | 225 | 201 | 140 | 2 | 1 | 1.3 % | 0 |
| Registrations at the start | 4386 | 147 | 4167 | 143 | 4055 | 138 | 96.3 % | 0 |
| **Together** | 20869 | 3481 | 13545 | 2267 | 12084 | 1870 | 79.2 % | 1005 |

Made with `tools/port_inventory.py report`. "Used" means entered at least once while the campaign's missions 1 to 24 were played; the rest is
code for other situations, editors, consoles, or parts of libraries that the game never asks for. Missions 25 to 28 will add some.

"Rewritten" means that the running game uses the C++ function. "Not compared": it has not run beside the original from the same state yet. Reasons:

| Functions | Why not compared |
|---|---|
| files, chunk files, packs (`zge`) | they open or read files; a comparison ends there. Equal logs of all missions and tests with known contents |
| start and end of a level, loading screen, pads, saved games | they reach Windows in every call; equal courses of missions, restarts and the front end, and equal files |
| helpers that only new code calls and no mission has reached alone yet | list: compare `functions.txt` with `.local/port/compared.txt` |

One difference is intended: when a light turns, the original adds three words of old stack to its direction (`zge::light_updated`, 0x460ed0). In missions 1
to 24 that happened 865,034 times. The words are mostly 1/30, an address and 0, else places in the world, and they change from step to step. We add
0. All these lights were of kind 2, whose shader constants (0x487fc0) do not read the direction.

Functions that only new code calls are compared by switching them on alone (`scripts/port/inner.sh`).

## Open
Proof of 27 December 2026, 64 samples: missions 1 to 24 and their restarts repeat the recorded course exactly, and none of the functions compared
differs, neither inside others nor alone. No exception is left. `heroes::TargetPictures::show` differed in one byte of one comparison on 25 December
(mission 10); the cause was not found, and it has not differed since, in 2,857 comparisons of this proof.

Little proven, apart from the equal course of the missions: `heroes::make_edges` (0x5e0a20) has been compared twice, `world::effect_without_place`
(0x53ba10) never. Calls of the Direct3D device that hand nothing back are compared one by one since 27 December (`src/port/device_calls.h`). Functions that create or release
Direct3D objects cannot be compared; for the copies of meshes and models their fields were compared
instead (305 copies, 0 different), and for the drawing 41 pictures ([parity.md](parity.md)).

## Libraries
At the end no original instruction runs. What is replaced is not decompiled, so the two are kept apart (survey of 27 December 2026):

| Library | Plan |
|---|---|
| Havok | replaced by Jolt Physics ([architecture-decisions.md](architecture-decisions.md), decision 4). The rules by which characters move, poses, filter and lists are rewritten (`src/movement`) |
| CRI (films) | replaced by a player of ours |
| D3DX | done: arithmetic rewritten; textures, shaders and the cone of the flat shadow made by our own code with equal results. Only two debug dumps that nothing reaches still name it |
| Lua 5.0 | replaced by the public source of Lua 5.0 (MIT licence) |
| Sidecar: packages, elements, Lua bindings | rewritten |
| C library, also `msvcr71.dll` of the game | done in our C++ but for `pow`, `atexit`, `exit` ([port-guide.md](port-guide.md), "The start and the end of the process"); Havok and the start still call it |
