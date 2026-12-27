# Physics

Jolt Physics 5.6.0 takes the place of Havok (decision 4 in [architecture-decisions.md](architecture-decisions.md)). `src/physics/physics.h`
is the only door to it. **State: the game runs on the original Havok code. As a test, Jolt can answer rays and shapes on their way.**

`src/havok` connects the two while original code is left: it keeps a second copy of Havok's world in Jolt and answers in Havok's format.

| `XMN_PHYSICS=` | |
|---|---|
| not set | Havok only; every recorded course stays as it is |
| `bodies` | As `jolt`, and Jolt also moves loose bodies and ragdolls. Havok still makes the same step before, for areas, contact events and sleep |
| `compare` | Havok answers the game, Jolt gets the same questions; `XMN_PHYSICS_REPORT=FILE` lists how far it is off. |
| `jolt` | Jolt answers rays (0x6f5f20), moving shapes (0x6f6620, 0x6f9d80, 0x6fd8f0), so also what characters bump into, and what a shape touches (0x6fdba0, 0x6f9060, 0x6f9210). Falling bodies, areas and joints stay with Havok |

## Playing with Jolt's answers
Missions 1 to 24 with the autopilot, 26 December 2026. Its scripts were written for the course that Havok gives, so a lost fight proves no fault
in the physics, and a win proves only that the mission can be won.

| | Won | Lost or stuck | Crashed |
|---|---:|---:|---:|
| Rays only | 23, of these 17 step by step as recorded | 1 | 0 |
| Rays and moving shapes | 16 | 8: missions 1, 4, 7, 9, 10, 13, 15, 17 | 0 |

On the course of the lost missions Havok was asked the same questions (`XMN_PHYSICS=jolt` with `XMN_PHYSICS_REPORT`). It names the same walls: in missions 1
and 10, where the autopilot stays at one place, no body stops it that Havok would let pass. In mission 9 the
camera grazes the edge of a pillar for a while; Jolt calls that a hit, Havok does not (241 times). In mission 1 the two courses stay within millimetres for 1,800 steps of fighting.

## Questions of the game, answered by both
`compare`, missions 1, 3, 4, 6, 12 and 24. "Start points" are the surfaces around a character when it begins to move.

| | Both hit | Only Havok | Only Jolt |
|---|---:|---:|---:|
| Rays | 25,211 | 1,782 | 399 |
| Moving shapes | 39,007 | 559 | 175 |
| Start points | 512,506 | 3,610 | 170 |

- Rays that only Havok hits: in mission 24 all 363 end exactly on a surface, so the last digit decides. Those of the other missions were not all
  looked at; mission 4 has 1,151.
- Havok can name one body twice at the start, with equal values. These count as "only Havok".
- Mission 12: bodies that contradict themselves (below) give differences of metres.

**Two more questions, 27 December 2026.** What a shape touches where it is: the claws of Wolverine (0x6f9060, missions 1 to 24) and whether there is room for a
character (0x6f9210).

| | Both | Only Havok | Only Jolt |
|---|---:|---:|---:|
| Points near the claws | 13,895 | 2 | 1 |
| Things a character would touch | 34,200 | 15 | 0 |

- The points are at most 4.9 cm apart, usually much less than 1 mm.
- No recorded mission asks the second question. The numbers are from random places near the player in ten missions, asked by a temporary build. Of the 15
  that only Havok names 14 are triggers (`hkBvShape`), which `room_in_physics` leaves out by their entity (read, not tested); the other one was not looked into.
- Asking Havok as well changes nothing on any of the 22 shifted courses (11 missions; mission 15 only after the repair described below).

**"Won" is a weak measure.** The scripts were written for one exact course. With Havok alone and a start only one step later, the autopilot won 18 of 24 missions
(26 December 2026; lost: 5, 7, 10, 11, 15, 17). Compare Jolt with that, on the same shifted courses, not with 24.

## Falling bodies, one step at a time
`compare` also gives Jolt the state of all loose bodies before each step of Havok (1/30 s) and compares after it. Missions 1 and 16, 26 December 2026:

| | Bodies | Place, median | 90 % | 99 % |
|---|---:|---:|---:|---:|
| In the air, mission 1 | 1,246 | 0.003 mm | 5.1 mm | 94 mm |
| In the air, mission 16 | 85,856 | below 0.001 mm | below 0.001 mm | 0.004 mm |
| With contact, mission 1 | 3,148 | 0.8 mm | 11 mm | 79 mm |
| Parts of ragdolls, both | 75,075 | 5 mm | 21 to 25 mm | 80 to 81 mm |

Mass, centre, inertia, damping and gravity are therefore taken over correctly. "In the air" means that Jolt saw no contact; Havok may have seen one, which
explains part of the large values (*hypothesis*). Bodies pass through areas and characters, as in Havok.

Contacts begin where Havok's do, at 0.04 m (its collision input, world +74, +8). Havok does not look ahead: a fast body goes on into the ground and bounces in
the next step. A look-ahead that grows with the speed raised the median difference of the contacts in mission 23 from 7 to 333 mm. Of the first
14 differences above 0.4 m there, 11 were bodies of 100 kg falling straight down that are gone after their first contact, probably broken by the game
(*hypothesis*): Jolt computes a bounce that nobody sees.

The skin of 0.05 m around triangles and convex bodies also holds falling bodies apart. Without it ragdolls at rest hang above the floor for Jolt, and it lets
them fall: the mean difference in speed was then 0.24 m/s in mission 16, with it 0.0001 m/s.

### Joints
Read from the limits of Havok (kinds 0x7f090c and 0x7f2ff0), and confirmed on 46,200 ragdoll joints and 23,100 hinges of these missions: the angles that Havok
allows itself lie within the limits, apart from its softness of 0.02 to 0.08 rad. The ends of its joints stand 7 mm apart on average; those of Jolt do not give.

| Ragdoll joint | Offset | |
|---|---|---|
| Ends a, b | 10, 40 | |
| Side of a, b | 20, 50 | what Havok calls the plane axis |
| Axis of a, b | 30, 60 | what Havok calls the twist axis |
| Cone | 70 | most angle between the two axes |
| Tilt, from and to | 74, 78 | of the axis of **a** towards the side of **b** |
| Turn, from and to | 7c, 80 | round the axis; the same both ways in all files seen |
| Friction | 84 | torque |

Hinge: lowest, highest, friction at 0c, 10, 14; ends 20, 60; axes 30, 70; sides 50, 80. The angle is that of a against b.

## Random rays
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
- **Not every triangle of a level is solid.** The physics uses the mesh that is drawn; triangles behind the end of its table of materials (built by
  0x450530) are for the eye only. Havok's tree does not contain them.
- Triangles (+0x30 of the mesh) and convex bodies (+0x0c) are thicker for shapes than for rays, mostly by 0.05 m. A list that mixes them with other
  shapes is still without it.
- A shape that already touches something at its start is stopped only if it goes deeper than the caller allows (0.01 m for characters). Found by
  measuring, not yet seen in the code.
- The game looks up the material under a foot with the number of the part that was hit: the triangle, or the place in a list of shapes. A missing
  number makes it read outside of its table.
- A trigger in a box of its own (0x7b9c30) is not hit by rays and shapes, but **a cast of a character is what tells it that somebody comes or goes**: the
  agent of the trigger (0x6f1f00, 0x6f2210) looks at each question of a caching phantom whether the way hits the box or begins near it. Without that no
  trigger notices characters. In mission 13 fire raptors then flew on that are gone at that moment with Havok, and the tanks were lost. On eight courses
  (start 3 to 10 steps later) Havok won all, Jolt none; since the triggers are told, Jolt wins all of the eight that were run (0 and 3 to 9 steps).
- Moving a phantom (0x6f9d80, 0x6fd8f0) asks only the things on its own list (+120), the last first, and does not look at the filters again. Only
  0x6f6620 asks the whole world.
- What a character touches where it stands (0x6fdba0) comes from the same agents, so it has to be answered by the same engine as the casts.
- **A comparison can hide a fault.** With `XMN_PHYSICS_REPORT` Havok is asked too, and its side effects reach the game. The course with and without it must be
  the same, step by step; a difference means that something besides the answers is missing. 27 December 2026, all missions with `jolt`: 24 of 24 equal on a
  course that starts one step later, 23 of 24 on one that starts two steps later. Open: mission 15 there, where after 125,000 equal questions a ray starts
  1.4 cm beside the other. With `bodies` 18 of 24 were equal. Of the other six, run again after the order below was made to depend on the game only, 5 and 9
  are equal, too. The last cases (mission 15 with `jolt`; 7, 16, 18 and 24 with
  `bodies`; 15 and 18 with `compare`) had one cause in the comparison itself, found on 27 December: its list of points had room for 8. A question with 9
  took memory of Havok for a longer list, so everything made later got another address, and the course changed thousands of steps later. The lists now have
  room for 1,024. Repeated after that: 5, 7, 15, 24 with `jolt`, 1, 5, 7, 9, 13, 16, 18, 24 with `bodies`, 15 and 18 with `compare`; all equal.
- **Order.** Two things hit at the same distance come in the order in which they appeared in the world, never by address or by Jolt's number.
- **Areas compare boxes, not shapes.** An area (phantom) keeps a list of everything whose box around it touches its own (0x6f5b90, 0x6ffb60, 0x6ffa40; the
  boxes are wider by half the tolerance at +8 of the world's collision input). Its listeners hear who comes and goes. The exact shapes are only used when the
  game then asks for contacts.

## Still to be done
The nine missions above, areas, constraints and ragdolls, falling bodies measured against the original, the rules by which a character slides along
surfaces (0x711090, to be rewritten as code of the game), and the change of the game code to `physics.h`.

## What the game still asks of Havok, 27 December 2026
816 functions of Havok (199 KB) run in missions 1 to 24. The game enters them at **155** places: 130 are called by rewritten code (the
`physics_original.h` of each module), 46 by game code that is still original (21 by both). When these 155 are answered by code of ours, nothing of Havok
runs any more. Bodies in motion, triggers and events come out of the step 0x6f5e80 besides.

| Group | Entries | How |
|---|---:|---|
| Shapes, convex points | 24 | own small objects; `src/physics` builds them already (`shapes.cpp` reads Havok's) |
| Ragdolls: joints, poses, in and out | 30 | joints are in Jolt; finding pairs of bones and mapping poses (0x6cf760, 0x6d1570) are plain arithmetic |
| World and bodies: in, out, motion, properties, listeners | 26 | a body object of ours that owns its Jolt body; the twin goes away |
| Areas | 11 | boxes in Jolt's broad phase, own lists, and the triggers that casts tell (see docs/physics.md) |
| Questions to the world | 4 | done: Jolt answers all four |
| Characters: sliding, support, states | 24 | rewrite as game code (0x711090, 0x711ac0, states, solver 0x773f10); recordings prove it bit by bit |
| Filter, collectors, rotations | 14 | small |
| Arrays, maps, memory, files | 22 | our own containers; physics files are read by `shape_file.cpp` |

Order: 1. what recordings can prove while Havok still runs: characters, rotations, containers, poses, filter (a rewrite like any other, about 68 entries).
2. Areas in Jolt, strict check as for casts. 3. Own shape and body objects, then the step with contact events and sleep.
4. The twin and `src/havok` go away.

### Areas and lists of phantoms (read on 27 December 2026, nothing written yet)
- An area (0x6fb720) and a phantom with a shape (0x6fa350, and the caching kind) keep a list of the things whose boxes overlap theirs. Shapes are not asked:
  only boxes, which the shape gives for its place, wider by half the contact distance (0x6fc490, 0x6fc4f0), and for a cast along the whole way (0x6fd8f0).
- All of them go through one function, 0x6f5b90: it hands the new box to the broad phase at +0x64 of the world, gets the pairs that begin and end, takes out those
  that both lists name (0x774680), asks the filter for new pairs (0x774530), then tells the phantom and its listeners.
- While the world is locked (+0x88, +0x8c) the change is put into a queue and made afterwards. That order is behaviour.
- A ray through an area (0x6fb480) asks every shape on the list, from the first to the last.
- So our own version needs no shapes of Jolt, but the same boxes, the same pairs and the same order of the list.
- First step: compute the overlaps ourselves beside Havok, after every call of 0x6f5b90, and compare the lists of all missions. Open: how Havok rounds the
  boxes in its broad phase, and when the boxes of bodies are brought up to date in a step.
