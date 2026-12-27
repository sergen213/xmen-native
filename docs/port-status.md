# Status of the rewrite

**The original program still runs inside ours.** This page counts how much of it has been replaced. How: [port-guide.md](port-guide.md).

| Part | Functions | KB | Used in missions 1 to 24 | KB | Rewritten | KB | Share of the used code | Not compared |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Foundation: texts, XML, objects, tuning | 1351 | 271 | 1129 | 235 | 847 | 161 | 67.9 % | 121 |
| Scene, effects, meshes, menu engine | 2087 | 493 | 1436 | 350 | 704 | 158 | 38.5 % | 392 |
| World: objects, spawning, AI | 3929 | 605 | 2312 | 428 | 2128 | 409 | 95.1 % | 252 |
| Missions, characters, attacks, cameras | 2124 | 491 | 1534 | 416 | 1638 | 421 | 100.0 % | 429 |
| Sound events, HUD, menus, main program | 1362 | 276 | 979 | 207 | 179 | 25 | 11.6 % | 31 |
| Libraries for films and sound | 3026 | 547 | 512 | 88 | 0 | 0 | 0.0 % | 0 |
| Havok | 1416 | 306 | 809 | 188 | 0 | 0 | 0.0 % | 0 |
| Libraries | 968 | 196 | 559 | 135 | 0 | 0 | 0.0 % | 0 |
| Havok, second part, and C library | 215 | 144 | 108 | 73 | 0 | 0 | 0.0 % | 0 |
| Registrations at the start | 4386 | 147 | 4167 | 143 | 4055 | 138 | 96.3 % | 0 |
| **Together** | 20864 | 3480 | 13545 | 2267 | 9551 | 1314 | 56.5 % | 1225 |

Made with `tools/port_inventory.py report`. "Used" means entered at least once while the campaign's missions 1 to 24 were played; the rest is
code for other situations, editors, consoles, or parts of libraries that the game never asks for. Missions 25 to 28 will add some.

"Rewritten" means that the running game uses the C++ function. "Not compared": it has not run beside the original from the same state yet. Reasons:

| Functions | Why not compared |
|---|---|
| files, chunk files, packs (`zge`) | they open or read files; a comparison ends there. Equal logs of all missions and tests with known contents |
| `reset` of every level and what belongs to it (`heroes`) | no recorded mission starts a level again; such recordings are being made |
| helpers that only new code calls and no mission has reached alone yet | list: compare `functions.txt` with `.local/port/compared.txt` |

One difference is intended: when a light turns, the original adds three words of old stack to its direction (`zge::light_updated`, 0x460ed0). In missions 1
to 24 that happened 865,034 times. The words are mostly 1/30, an address and 0, else places in the world, and they change from step to step. We add
0. All these lights were of kind 2, whose shader constants (0x487fc0) do not read the direction.

Functions that only new code calls are compared by switching them on alone (`scripts/port/inner.sh`).

## Open
Proof of 26 December 2026, 64 samples: missions 1 to 24 and their restarts repeat the recorded course exactly, and none of the functions compared differs, apart
from these two.

| Function | Differences | |
|---|---|---|
| `heroes::TargetPictures::show` (0x5d58f0) | 1 of 3,355 comparisons on 25 December, 0 of 3,054 on the 26th | mission 10, one byte at 0xbdde6f. The cause has not been found |
| `zge::read_mesh_shape` (0x4bf970) | each of 1,281, only when compared alone | one byte of padding |

Little proven, apart from the equal course of the missions: `heroes::make_edges` (0x5e0a20) has been compared twice, `world::effect_without_place`
(0x53ba10) never. Functions that create or release Direct3D objects cannot be compared at all; for the copies of meshes and models their fields were compared
instead (305 copies, 0 different), and for the drawing 41 pictures ([parity.md](parity.md)).

## Libraries
- Havok is not rewritten: Jolt Physics takes its place ([architecture-decisions.md](architecture-decisions.md), decision 4).
- The libraries for films and sound are not rewritten; our own decoders take their place.
