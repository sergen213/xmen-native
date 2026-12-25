# Status of the rewrite

**The original program still runs inside ours.** This page counts how much of it has been replaced. How: [port-guide.md](port-guide.md).

| Part | Functions | KB | Used in missions 1 to 24 | KB | Rewritten | KB | Share of the used code |
|---|---:|---:|---:|---:|---:|---:|---:|
| Foundation: texts, XML, objects, tuning | 1341 | 267 | 1117 | 226 | 271 | 49 | 21.9 % |
| Scene, effects, meshes, menu engine | 2074 | 490 | 1426 | 349 | 12 | 1 | 0.5 % |
| World: objects, spawning, AI | 3911 | 603 | 2301 | 426 | 0 | 0 | 0.0 % |
| Missions, characters, attacks, cameras | 2114 | 490 | 1528 | 415 | 0 | 0 | 0.0 % |
| Sound events, HUD, menus, main program | 1347 | 273 | 970 | 204 | 0 | 0 | 0.0 % |
| Libraries for films and sound | 3017 | 545 | 512 | 88 | 0 | 0 | 0.0 % |
| Havok | 1414 | 306 | 809 | 188 | 0 | 0 | 0.0 % |
| Libraries | 965 | 196 | 557 | 135 | 0 | 0 | 0.0 % |
| Havok, second part, and C library | 215 | 144 | 108 | 73 | 0 | 0 | 0.0 % |
| Registrations at the start | 4380 | 147 | 4167 | 143 | 4055 | 138 | 96.3 % |
| **Together** | 20778 | 3464 | 13495 | 2250 | 4338 | 190 | 8.4 % |

Made with `tools/port_inventory.py report`. "Used" means entered at least once while the campaign's missions 1 to 24 were played; the rest is
code for other situations, editors, consoles, or parts of libraries that the game never asks for. Missions 25 to 28 will add some.

"Rewritten" means that the running game uses the C++ function. All of these were also run beside the original from the same state, without a difference,
unless listed here:

| Function | Why not compared |
|---|---|
| `zge::XmlDocument.load` | reads files; a comparison ends there. Every mission loads its data through it |
| `zge::Entity.destroy_and_free`, `zge::Pose.shift_times`, `zge::PoseStep.release`, `zge::PoseStep.run`, `zge::add_pose_step`, `zge::normalize`, `zge::speed` | not reached on their own in the missions compared so far; tests are being written |

Functions that only new code calls are compared by switching them on alone (`scripts/port/inner.sh`).

## Open decisions
- **Havok 3** (about 260 KB of used code): rewrite what the game uses, or adapt another physics library. Only the first can repeat the original exactly.
- The libraries for films and sound are not rewritten; our own decoders take their place.
