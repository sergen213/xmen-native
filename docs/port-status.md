# Status of the rewrite

**The original program still runs inside ours.** This page counts how much of it has been replaced. How: [port-guide.md](port-guide.md).

Counted on 31 December 2026, in the evening (`tools/port_open.py`). 14,533 functions of the original are bound to C++ of ours, 2,206 KB.

| Part | Open | KB | Part of settled ones | KB | Named by nothing | KB |
|---|---:|---:|---:|---:|---:|---:|
| Foundation: texts, XML, objects, tuning | 0 | 0 | 53 | 9.9 | 12 | 3.3 |
| Scene, effects, meshes, menu engine | 0 | 0 | 115 | 28.6 | 11 | 5.4 |
| World: objects, spawning, AI | 108 | 9.6 | 100 | 17.4 | 2 | 0.7 |
| Missions, characters, attacks, cameras | 0 | 0 | 62 | 8.1 | 7 | 3.5 |
| Sound events, HUD, menus, main program | 0 | 0 | 41 | 9.2 | 5 | 1.3 |
| Registrations at the start | 0 | 0 | 91 | 2.8 | 3 | 0.6 |
| **Together** | **108** | **9.6** | 462 | 76.0 | 40 | 14.7 |

- **Open:** neither rewritten nor shown to be dead. Each one gets one of these two ends; the reasons for dead ones are in `src/port/unreachable.tsv`.
- **Part of settled ones:** only rewritten or dead functions call it, so the rewrite has taken it in.
- **Named by nothing:** no call, no data and no source of ours holds its address. Not looked at one by one.
- **Not in this table:** Havok, the largest piece that still runs (`XMN_PHYSICS=own` replaces it; 15 of the 28 missions were won with it in the last full run,
  so it is not the default, see [physics.md](physics.md)) and the libraries that were replaced as a
  whole. The program's data (class tables, numbers, texts, shader texts) is a count of its own: [port-guide.md](port-guide.md), "Start values".

Until 31 December this page gave shares of the code that the missions use. They were too high: the list of functions behind them did not know some that do run.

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
| CRI (films) | done: replaced by a player of ours |
| D3DX | done: arithmetic rewritten; textures, shaders and the cone of the flat shadow made by our own code with equal results. Only two debug dumps that nothing reaches still name it |
| Lua 5.0 | replaced by the public source of Lua 5.0 (MIT licence) |
| Sidecar: packages, elements, Lua bindings | rewritten |
| C library, also `msvcr71.dll` of the game | done in our C++ but for `pow`, `atexit`, `exit` ([port-guide.md](port-guide.md), "The start and the end of the process"); Havok and the start still call it |
