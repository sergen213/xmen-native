# Physics

Jolt Physics 5.6.0 takes the place of Havok (decision 4 in [architecture-decisions.md](architecture-decisions.md)). `src/physics/physics.h`
is the only door to it. **State: the module exists and is measured; the game still runs on the original Havok code.**

## Measured against Havok
`XMN_PHYSICS_PROBE=FILE` stops a running mission now and then, builds everything that is in Havok's world in Jolt too, and sends 2,000 random
rays around the player through both. 25 December 2026, missions 1 to 24, software rendering, one probe every 600 steps, 412 probes:

| | |
|---|---|
| Rays | 824,000 |
| Both hit nothing | 482,882 |
| Both hit something | 341,086 |
| Only Havok hits | 14 |
| Only Jolt hits | 18 |
| Another direction of the surface (more than 2.5 degrees) | 106 |
| Usual difference in place | below 0.001 mm |
| Largest level | 33,754 triangles, built in 16 ms |

Some rays differ by more. The worst six of each probe are logged; what they show:

- **Mission 12**: four convex bodies of the level contradict themselves. Their stored faces are up to 7 m away from their corner points. Havok uses
  the faces for rays and the points for contacts; Jolt uses the points for both.
- **Mission 4** has the largest differences in place, up to 27 m: Jolt reports a surface within about 3 cm of the start of the ray, Havok one farther
  away or none. The cause is not known; missions 9 and 12 have such rays too.
- In missions 9, 14, 15, 20 and 21 Havok alone hits something in a few rays, perhaps at an edge between two triangles (*hypothesis*).
- 22 of the 24 missions kept their recorded course while they were probed; 15 and 17 left it, because the probe itself asks the game's world.
- In 1,341 cases two bodies share a surface, and each engine names another one of them.

## Rules taken from the original
- Layers and groups: `Filter` has the bits of Havok's group filter (0x6d6200): layer 0 to 4, part 5 to 9, avoided part 10 to 14, group 16 to 31. The table
  of layers is at +0x1c of the filter object (0x4aaf3a4), filled by 0x4d3800.
- Rays hit triangles from both sides, and the normal looks towards the start. A ray that starts inside a convex body does not hit it.
- Boxes, cylinders and convex bodies carry an extra radius around them. For boxes and cylinders it belongs to the surface that is hit.
- Parts of a level that stand mirrored in x share the data of the unmirrored part (classes with "Mirrored" in the name).

## Still to be done
Movement of characters (Havok's character proxy), areas, constraints and ragdolls, falling bodies measured against the original, and the change of
the game code to `physics.h`.
