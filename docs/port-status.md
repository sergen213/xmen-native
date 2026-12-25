# Status of the rewrite

**The original program still runs inside ours.** This page counts how much of it has been replaced. How: [port-guide.md](port-guide.md).

warning: world::VortexBehavior::create is bound to 0x54a170, which is no known function
| Part | Functions | KB | Used in missions 1 to 24 | KB | Rewritten | KB | Share of the used code | Not compared |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Foundation: texts, XML, objects, tuning | 1351 | 271 | 1129 | 235 | 573 | 107 | 45.3 % | 36 |
| Scene, effects, meshes, menu engine | 2087 | 493 | 1436 | 350 | 110 | 20 | 5.9 % | 13 |
| World: objects, spawning, AI | 3929 | 605 | 2312 | 428 | 907 | 152 | 35.3 % | 40 |
| Missions, characters, attacks, cameras | 2124 | 491 | 1534 | 416 | 241 | 69 | 16.4 % | 27 |
| Sound events, HUD, menus, main program | 1362 | 276 | 979 | 207 | 0 | 0 | 0.0 % | 0 |
| Libraries for films and sound | 3026 | 547 | 512 | 88 | 0 | 0 | 0.0 % | 0 |
| Havok | 1416 | 306 | 809 | 188 | 0 | 0 | 0.0 % | 0 |
| Libraries | 968 | 196 | 559 | 135 | 0 | 0 | 0.0 % | 0 |
| Havok, second part, and C library | 215 | 144 | 108 | 73 | 0 | 0 | 0.0 % | 0 |
| Registrations at the start | 4386 | 147 | 4167 | 143 | 4055 | 138 | 96.3 % | 0 |
| **Together** | 20864 | 3480 | 13545 | 2267 | 5886 | 488 | 21.4 % | 116 |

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

## Open decisions
- **Havok 3** (about 260 KB of used code): rewrite what the game uses, or adapt another physics library. Only the first can repeat the original exactly.
- The libraries for films and sound are not rewritten; our own decoders take their place.
