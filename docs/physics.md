# Physics

Jolt Physics 5.6.0 takes the place of Havok (decision 4 in [architecture-decisions.md](architecture-decisions.md)). `src/physics/physics.h`
is the only door to it. **State: areas (which boxes overlap, and the lists of phantoms) are ours; everything else is still the original Havok code. As a
test, Jolt can answer rays and shapes on their way.**

`src/havok` connects the two while original code is left: it answers in Havok's format, and for Jolt it keeps a second copy of Havok's world.

| `XMN_PHYSICS=` | |
|---|---|
| not set | `areas`; with `XMN_PORT=original` and `XMN_PORT=check` it is `havok` |
| `areas` | Our broad phase (`src/physics/broad_phase.h`) and our lists of areas (`src/havok/phantoms.cpp`); everything else is Havok's. Recorded courses hold |
| `havok` | Havok alone, as the original program has it; for comparisons |
| `jolt` | As `areas`, and Jolt answers rays (0x6f5f20), moving shapes (0x6f6620, 0x6f9d80, 0x6fd8f0), so also what characters bump into, and what a shape touches (0x6fdba0, 0x6f9060, 0x6f9210). Falling bodies and joints stay with Havok |
| `bodies` | As `jolt`, and Jolt also moves loose bodies and ragdolls. Havok still makes the same step before, for contact events, sleep and the boxes of moving bodies |
| `own` | Only our objects (shapes, bodies, world, phantoms, joints, ragdolls) and our step; nothing of Havok is made or stepped. Works with `XMN_PORT=native` and `original`. See "Our step" |
| `compare` | Havok answers the game, Jolt gets the same questions; `XMN_PHYSICS_REPORT=FILE` lists how far it is off. |
| `boxes` | Havok answers, and our broad phase (`src/physics/broad_phase.h`) gets the same calls; `compare` does this too. See "The broad phase" below |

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

The same on 28 December 2026, with our broad phase. Lost: the mission failed. Stuck: the script gave up.

| Missions 1 to 24 | Won | Lost | Stuck |
|---|---:|---|---|
| Havok | 24 | | |
| `areas` | 24 | | |
| `jolt` | 16 | 6: missions 7, 9, 11, 15, 17, 19 | 2: missions 1, 4 |
| `bodies` | 14 | 6: missions 7, 9, 11, 16, 18, 20 | 4: missions 1, 5, 6, 15 |

With `jolt` and with `bodies`, a run with our broad phase and one with Havok's went the same way step by step in all 24 missions (before the merge of
that day; after it ours repeated its own runs step by step).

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
The nine missions above, constraints and ragdolls, falling bodies measured against the original, the rules by which a character slides along
surfaces (0x711090, to be rewritten as code of the game), and the change of the game code to `physics.h`.

## What the game still asks of Havok, 27 December 2026
881 functions of Havok run in missions 1 to 24 with our areas. The game enters them at **150** places: 141 are called by rewritten code, 22 by game code
that is still original (13 by both); before the containers and the ragdoll arithmetic were ours there were 169. When these are answered by code of ours,
nothing of Havok runs any more. Bodies in motion, triggers and events come out of the step 0x6f5e80 besides. The entry numbers in the table are those of
27 December, when there were 155.

| Group | Entries | How |
|---|---:|---|
| Shapes, convex points | 24 | own small objects; `src/physics` builds them already (`shapes.cpp` reads Havok's) |
| Ragdolls: joints, poses, in and out | 30 | arithmetic ours (below); making a ragdoll, putting it into the world and taking it out: still Havok |
| World and bodies: in, out, motion, properties, listeners | 26 | a body object of ours that owns its Jolt body; the twin goes away |
| Areas | 11 | done, 30 December 2026 (below) |
| Questions to the world | 4 | done: Jolt answers all four |
| Characters: sliding, support, states | 24 | rewrite as game code (0x711090, 0x711ac0, states, solver 0x773f10); recordings prove it bit by bit |
| Filter, collectors, rotations | 14 | ours; the collectors of rays and casts belong to the questions, which Jolt answers |
| Arrays, maps, memory, files | 22 | containers, maps, readers, start and end of the library ours (below); physics files are also read by `shape_file.cpp` |

Order: what a recording can prove while Havok steps (characters, rotations, containers, poses, filter) is done; next is the design below.

### Containers, files and ragdoll arithmetic (ours since 30 December 2026)
These work while Havok still steps, so each is compared with the original like any other function (`XMN_PORT=check`), on Havok's own objects.

- `containers.cpp`, `files.cpp`, `collectors.cpp`: map and array helpers, properties of bodies, start and end of the library, the memory reader and the
  archive of physics files, the collectors of points and ray hits.
- `ragdoll.cpp`: setting up the joints' data, ordering bodies and joints as a tree, moving the bodies' frames onto the pivots, the skeleton of a ragdoll,
  reading and setting its pose. `pose_pull.cpp`: the controller that pulls a ragdoll into a pose.

**Proof**, 30 December 2026, missions 1, 9, 13, 17, 21 and 24 with 64 samples: all functions of the program together and the inner ones alone, none
different; all 24 missions and the course with restarts native, all equal to their recording. The game pulls with `hierarchy_gain` and `snap_gain` 0 and
mostly with the other gains 0 too, so a temporary build gave both sides other settings before each call of 0x718540: 2,464 calls in missions 1 and 17,
none different. The same for the conversion of old joint data (0x6ce450), 6 calls with made-up angles.

**Never compared**: the destructors of the memory reader and of the archive (no mission calls them).

### Areas and lists of phantoms (ours since 30 December 2026)
`src/havok/phantoms.cpp`, on our broad phase. The phantoms, the world, the shapes and the collision agents are still Havok's objects; code of Havok and of
the game that reads them finds the same fields.

- An area (0x6fb720) and a phantom with a shape (0x6fa350, and the caching kind) keep a list of the things whose boxes overlap theirs. Shapes are not asked:
  only boxes, which the shape gives for its place, wider by half the contact distance (0x6fc490, 0x6fc4f0), and for a cast along the whole way (0x6fd8f0).
- A box goes in (0x6ffa40 body, 0x6ffb60 phantom), moves (0x6f5b90) and goes out (0x6ffc60, 0x6ffd40). The pairs that begin and end are told to the
  listener for their two kinds (0x774530, 0x7745a0); the filter is asked about those that begin, not about those that end. For a phantom that listener
  (0x703e50, 0x703eb0) puts the other one into its list or takes it out.
- A move can name a pair as beginning and as ending: then it is neither (0x774680, `physics::drop_named_in_both`). Ends are told before beginnings.
- While the world is locked (+0x88, +0x8c) a move waits in Havok's queue, and whoever unlocks last makes it. That order is behaviour.
- A list is changed only by these calls: a new one is appended at the end (nothing looks whether it is there already); one that leaves is replaced by the
  last. Who is taken in is the phantom's own rule, after the filter: its listeners can refuse (0x6f9cf0, the last registered asked first), the ice beam
  (0x59ea30) and Iceman's wall (0x5d0700) take only some, and something without a shape never gets into a phantom with a shape. A caching phantom makes a
  collision agent of Havok's for each entry.
- A filter that changed (0x6f78b0 for a phantom; for a body Havok's 0x6f7ae0 still, which comes to the same 0x6f5e00) puts in and takes out as it says now.
- A ray through an area (0x6fb480) asks every shape on the list, from the first to the last, in the shape's own space.
- A trigger (a box around a shape) is told by its agent: a cast (0x6f1f00) or a question for the nearest points (0x6f2210) of a caching phantom first
  asks the box; while it is hit, the agent of the inner shape exists, and making and dropping that one is what the trigger hears.

**Proof**, 30 December 2026. With `areas` as the default, missions 1 to 24 repeat their recorded course step by step, and so does the course with restarts.
`XMN_PHYSICS=areas XMN_PORT=check` compares what only works on the program's memory with the original: 23 functions were called by themselves in missions
1, 9, 13, 17, 21 and 24 (the lists, the telling of pairs, the ray, both calls of the trigger agent); all equal but one call of 3,073 of 0x774680. There a
list had 32 or more pairs: the original counts them in a hash map that it takes from Havok's heap and releases, ours does not, so a free block keeps its
old bytes.

**Never compared**: what changes our broad phase (0x6f5b90, 0x6ffa40, 0x6ffb60, 0x6ffc60, 0x6ffd40, 0x6f78b0, 0x6fc490, 0x6fc4f0, 0x6fb380), because
it is not part of the program's memory; the recorded courses prove these. 0x6f9cf0 and 0x6f9d40 are compared only inside their callers.

**What no longer runs** (missions 1 to 24): the 34 functions of `phantoms.cpp` (6,026 bytes), and ten that only they called (1,214 bytes: the hash map,
and 0x6f5740, which drops listeners that left).

### The broad phase (read on 28 December 2026)

### The broad phase (read on 28 December 2026)
One object of the class `hk3AxisSweep`, at +0x64 of the world, made with the world (0x759f70, from the pointer at 0x85c7d0) for the world box: the bounds of
the level and 10 m around. Everybody reaches it through its table (0x7f7694); no code outside of it reads its fields.

| Slot | | Arguments | Called by |
|---|---|---|---|
| +0x08 | add one (0x7572f0) | handle, box, pairs that begin | 0x6ffa40, 0x6ffb60 |
| +0x0c | add many (0x75b780) | list of handles, list of boxes, begin | 0x6f7ef0 |
| +0x10 | remove one (0x757870) | handle, pairs that end | 0x6ffc60, 0x6ffd40, 0x6fac60 |
| +0x14 | remove many (0x75bf20) | list of handles, end | 0x6f8400 |
| +0x18 | move (0x7563f0) | handles, boxes, count, begin, end | 0x6f5b90, the step (0x7530f0, 0x701610) |
| +0x28 | what touches this box (0x757cc0) | box, pairs whose first is null | 0x6f9060, 0x6f9210 |
| +0x2c | ask again (0x757180) | handle, pairs | 0x6f78b0, 0x6f7ae0 (a filter changed) |
| +0x38, +0x44 | ray, moving box | | 0x6f5f20, 0x6f6620: in mode `jolt` Jolt answers and they are not called |

Slot 0 destroys it. The other slots are never called in missions 1 to 24.

- **Handle**: at +0x14 of a collidable: a number that the broad phase keeps (+0), the kind (+4: 1 body, 2 phantom) and the way back to the collidable
  (+5). A **pair** is two handles. Answers are appended to lists that grow; nothing is cut off (world +0x298, 512, is only their first size). Numbers inside
  are 16 bits, so at most 32,766 boxes; above 16,384 its own tests would wrap around. The most seen in a mission are a few hundred.
- **Rounding**: a 16-bit sweep along three axes. A corner becomes `(corner + shift) * scale`, held within 0 to 65,532, rounded to 1/128 (it is added to
  65,536 as a float) and cut to a whole number; lower corners then go down to an even number, upper ones up to an odd one. `scale` is 65,532 / size of the
  world box; the shift of lower corners is -least, of upper ones -least + size / 65,532, one step more. So a lower and an upper end are never equal, and two
  boxes are a pair when on all three axes each begins before the other ends. The broad phase adds no margin of its own: the callers widen the boxes.
- **Never paired**: nothing, except its own first node, which stands for the world. Bodies with bodies and phantoms, phantoms with phantoms, things that
  cannot move with each other: all are named. What becomes of a pair is decided afterwards: the filter (world +0x78) is asked about pairs that begin, not
  about those that end; the table of kinds (world +0x68) sends body-body pairs to the contact agents and everything with a phantom to its lists.
- **Order**. Every box has a place in a list of boxes: added ones at the end; removing one moves the last into the gap.
  - Add one, remove one, ask again, what touches: the others in the order of that list. A pair is {the box asked about, the other}.
  - Add many: the new ends are sorted (a quicksort, so equal ends come out in an order that depends on the input) and merged in front of equal old
    ones; then one sweep along x over everything, with a list of the boxes open there. Remove many makes the same sweep, then fills the gaps from the back.
  - Move: box after box, and for each the x, y and z axis; on an axis the lower end goes down, the upper end up, the upper end down, the lower end up. A
    pair is named when an end passes one of the other kind and the other two axes overlap **at that moment**, so one call can name a pair both as
    beginning and as ending. The world takes out what both lists name (0x774680; above 31 entries in both it does so in another way, which orders them
    differently), then tells the ends, then the beginnings.
- **When the boxes of moving bodies are brought up to date.** A step (0x6f5e80 to 0x755080) first solves and moves the bodies (0x701130), then collides
  (0x754550): for each island that is awake, the boxes of all its bodies are computed at once (0x7530f0) and handed to one move, and the pairs are told
  before the contacts are looked for. Such a box is the box of the shape at its new place, wider by half the contact distance and by how far a turn can
  carry a corner, cut to the box of a ball around the centre, and then stretched back along the way of the centre in this step. Phantoms and bodies that the
  game places are updated at once, one at a time (0x6f5b90); while the world is locked, this is queued.

- **Rays and moving boxes** (slots +0x38 and +0x44) first name the boxes that the way begins in, in the order of their places. Then the ends on all three
  axes are walked together from the start, the nearest next; of equal ones the later axis. A box is named when the way is inside its range on all three.
  The collector answers how far along the way still matters. Along a moving box the back leaves before the front enters at the same distance, and a box
  that the way is in is named again when the front passes its far end.

Ours is `physics::BroadPhase` (`src/physics/broad_phase.h`): the same grid, a sweep and prune with the same order, and the same walks; plain data, no
addresses in any order. A box that is added or removed alone costs a look at every other one; a move costs as many steps as it passes ends. With 3,000
boxes of which 300 move, a step of moves takes about 0.04 ms.

**Ours answers** (`src/havok/areas.cpp`): the factory that the world calls (0x75b680) gives an object of ours with the same table. Slots 0, 2 to 6, 10,
11, 14 and 17 are written; the others end the program with their number. The number in a handle is kept as Havok keeps it.

The object takes nothing from Havok's heap. Until 30 December 2026 it took and left unused the blocks that Havok's broad phase took, because 8 of the 24
courses parted without that. Mission courses do not depend on where a block lies any more (port-guide.md, "Where a block lies"): without them all 24
missions keep their course, and 23 of 24 with restarts. Mission 12 with restarts parts from its recording at step 4230 with and without the blocks.

**Proof**, 28 December 2026, missions 1 to 24:

- `areas`: all 24 equal to their recorded course step by step, and all 24 of the course with restarts (`XMN_COURSE=restart`). Rays and casts were Havok's,
  over our walks.
- `XMN_PHYSICS=boxes` (Havok answers, ours gets the same calls), all 24 equal to their course: every call below the same pairs in the same order; a
  walk the same boxes in the same order.

| Call | Calls | Boxes | Pairs or boxes named | Others, or another order |
|---|---:|---:|---:|---:|
| Add one | 125,487 | 125,487 | 705,386 | 0 |
| Add many | 734 | 9,706 | 63,627 | 0 |
| Remove one | 125,487 | 125,487 | 648,458 | 0 |
| Remove many | 734 | 9,706 | 52,886 | 0 |
| Move | 7,796,749 | 8,530,583 | 1,574,241 | 0 |
| What touches this box | 94,630 | 94,630 | 11,235,370 | 0 |
| Ask again | 72,314 | 72,314 | 165,248 | 0 |
| Ray | 248,926 | 248,926 | 1,608,863 | 0 |
| Box on its way | 100,397 | 100,397 | 753,491 | 0 |

Grids: 120, boxes on the grid: 8,665,776, none differs. At most 1,424 boxes in one broad phase.

**Lists of phantoms**: 1,763,698 comparisons with 4,413,330 entries, all the same entries in the same order. This proves that Havok's lists follow from our
pairs; it does not prove the rules by which a phantom takes somebody in, which were read from Havok's list: of the new pairs that did not get in, the
filter kept out 400,342, having no shape 60,428, the class or a listener 68,425. A list is compared after the call that changes it, and now and then all.

**Time**, in the same run (302,364 steps of the world, software rendering, a loaded machine): per step Havok's 38 microseconds, ours 23; of these rays
and boxes on their way, without what their collectors do, 8.6 and 6.3. Havok's has a crossing into the program and back in it for each call, about 4
microseconds of the 38 (*estimate*). The heaviest mission, 12, has 168 against 100. Asking again is the one call where ours is slower.

**Memory**: most that one broad phase held: Havok's 82 KB, ours 103 KB of its own.

**What no longer runs** (`XMN_COVERAGE` over the functions of Havok, missions 1 to 24): 24 functions, 22,018 bytes, all of `hk3AxisSweep` and its
helpers. 913 functions of Havok are entered without, 889 with `areas`; none is new.

## Jolt takes over the step for good: design, 30 December 2026
Built with `XMN_PHYSICS=own` (see "Our step" below; it is not the default yet). The step is 0x6f5e80 (`hkWorld::stepDeltaTime`); today `XMN_PHYSICS=bodies` lets Havok make it first and Jolt after it.

### Used code of Havok
`XMN_COVERAGE` over the functions of Havok, missions 1 to 24. KB are the sizes of the functions that run.

| | Functions | KB |
|---|---:|---:|
| The original program (`XMN_PORT=original XMN_PHYSICS=havok`) | 938 | 318 |
| Replaced by ours, default mode | 198 | 54 |
| No longer run, default mode (broad phase, its helpers) | 65 | 32 |
| Still Havok's, default mode | 675 | 233 |

The 675 by part; a function without a name is counted with the class of the named one before it, so the split is an estimate:

| Part | Functions | KB | Goes in slice |
|---|---:|---:|---|
| Shapes, MOPP, convex points | 114 | 26 | 5 |
| World, entities, rigid bodies, phantoms | 87 | 45 | 5 |
| Collision agents, contacts, dispatcher | 169 | 45 | 5 |
| Solver, islands, motions, integration, deactivation | 133 | 34 | 5 |
| Ragdolls and their constraints | 122 | 80 | 4 (in and out), 5 |
| Base: collectors, streams, filters | 49 | 3 | 6 |
| Characters | 1 | 0 | done but for this one (0x711090, 0x711ac0, 0x773f10 are ours) |

### Our objects
The game keeps addresses of Havok's objects and reads their fields, so ours lie in the program's memory with the same places for those fields, a table of
ours for their virtual functions, and the number of their Jolt counterpart (`physics::BodyId`, `physics::ShapeRef`) kept in a table of ours by address.
Jolt has the truth: after a step the fields are written from it, and a change by the game goes through a function that tells Jolt.

| Object | Fields that are known to be read | Owns in Jolt |
|---|---|---|
| Shape | table, counted header (+4 size, +6 users), radius, convex points, children of a list | `physics::ShapeRef` |
| Body (collidable at +14) | name +10, shape +14, kind +18, transform pointer +1c, owner offset +24, broad-phase handle +28, filter +30, properties +44, motion +50 | a body |
| Motion | virtual 2 (kind), 21 (set velocity), 22 (set spin); transform +10, centre +60, turn +80, centre in the body +90, velocity +d0, spin +e0 | the same body |
| World (0x4aaf3a0) | broad phase +64, pair listeners +68, collision input +74 (contact distance at +8), filter +78, queue and locks +80 to +90 | `physics::World` |
| Joint instance | data +0c, child, parent; data as in "Joints" above | a constraint |
| Ragdoll | bodies and joints as arrays, skeleton +20 | nothing of its own |

The table lists the fields that decide the layout; all that is read and written is in "Fields of Havok's objects" below.

`physics.h` lacks for this: whether a body sleeps and putting it to sleep, its bounds, its centre of mass and mass back, contacts that last and end (now
only begin and speed), a ray against one shape, a shape's bounds at a place, and its points.

### The step, contacts, sleep, joints
- **Step**: take what the game changed (led bodies: `move_to`), `World::step(seconds)`, write places and speeds to the records, move the boxes in our
  broad phase (body after body in the order in which they came into the world) and tell the lists, then tell contacts, then wake and sleep.
- **Contacts**: Jolt's listener only collects. After the step they are sorted by the order in which the two bodies came into the world and by part,
  never by address or Jolt's number, and the game's listeners are called on the game's thread, so they may add and remove bodies. Callbacks of the game
  known by name: `xmenDynamicEntityCollisionListener`, `xmenAmbientPathObjCollisionListener`, `xmenTriggerPhantom`, the listeners of the character
  proxy, the action `xmenJetPackAction` (runs before the solver: we call it before the step). Which
  methods the game uses, and the one that refuses a contact, are in "Calls from Havok into the game" below.
- **Sleep**: Jolt's deactivation. 0x6f4ed0 (wake) becomes `World::wake`; if the game listens for bodies that fall asleep, they are told after contacts, in
  world order.
- **Joints**: `World::join` from the data of the joint (table "Joints"); the game's pull controller sets velocities (`pose_pull.cpp`), so no motors.
- **Making ragdolls**: 0x7189a0 (bodies and joints from the files), 0x718890 (into the world), 0x718920 (out), 0x717ac0 (delete the skeleton), 0x6cde30, 0x6fc990,
  0x6fd370 (joints). Ordering, skeleton and poses are ours already and work on any record with the fields above. Moving a body's frame needs a shifted
  shape (0x6d6ba0), which is `physics::placed`.

### Slices, each at most 200 requests
Havok's step needs Havok's objects, so slices 2 to 4 cannot be switched on alone: they are built beside Havok, proven by the same calls on both, and
take over together in slice 5. Little of the 233 KB goes before that.

| | Work | Proof | KB of Havok that stop running |
|---|---|---|---:|
| 1 | Record, over all missions, every read and write of game code in Havok's objects and every call from Havok into the game, with their order. Remove the imitation of Havok's heap blocks in `areas.cpp` | tables in this file; 24 and 24 restart native | 0 |
| 2 | Shapes of ours: from the files and the constructors; bounds, points, ray | beside Havok's, per shape and call: points and boxes equal bit by bit where the arithmetic allows, else the largest distance | 0 |
| 3 | What `physics.h` lacks; bodies, motions, world: add, remove, properties, filters, velocities, listeners | tests in `tests/physics`; beside Havok's, every field of every record after every call | 0 |
| 4 | Joints and ragdolls: make, put, take, delete | joints and bodies equal to Havok's after each call (bit by bit, Havok still steps) | 0 until 5 |
| 5 | The step with contacts, sleep and our broad phase; `XMN_PHYSICS=own`, then default | below | about 230 |
| 6 | Delete Havok's twin, `compare.cpp`, `areas.cpp`, `boxes.cpp`, the old answers in `bindings.cpp`; what stays moves out of `src/havok` | builds, all tests, coverage: no function of Havok runs | the rest (base) |

Slice 5 is likely more than one run of an agent; split it at contacts and sleep if so.

### What slices 2 to 4 found (31 December 2026)
While Havok steps, ours are compared beside its own: `XMN_BODIES_COMPARE=FILE` (shapes), `XMN_BODY_COMPARE=FILE` (bodies and worlds) and, with
the latter, `XMN_RAGDOLL_COMPARE=FILE` (joint data, joints, ragdolls, the moves of bodies' frames).

- **The game makes no joint outside ragdolls.** Its bodies call 0x6fd370 (from 0x4694e0); the other callers are Havok's own (a contact's
  constraint, the copy of a ragdoll, which nothing asks for), and only a ragdoll's in and out adds constraints to a world (0x6f6390).
- **Moving a body's frame** (0x717b40) ends in the game's own flattening (0x775520, 0x775260): the shifted transform shape becomes a capsule,
  cylinder, shifted or placed shape wherever one of them can say it. In missions 1 to 26 it gave capsules and shifted shapes only.
- **Bodies without a counterpart in Jolt** are the fixed ones whose shape is a trigger (106 in nine missions); they need sensors.
- **Order of bodies**: ours is the order in which they came into the world, also in Jolt when a body is made again (`BodySettings::order`).
  Havok keeps bodies by islands, which ours does not have.

### How we measure once the step is ours
Havok's course cannot come out of another engine, so today's recordings end with slice 5.

- **Our code against the original code** stays as it is, if our physics is installed under `XMN_PORT=original` too, as `areas` is today: the original
  game code on our physics records the course, and the native run must repeat it step by step (missions 1 to 24, and with restarts). `check` goes on
  comparing every function of the game, and the functions of `ragdoll.cpp` and `pose_pull.cpp`, which only need the fields above.
- **Our physics against itself**: every mission twice, equal step by step (Jolt on one thread, the same build). From then on the recordings are a guard
  against changes, not a proof of the original.
- **Our physics against Havok's**, by measure, taken before the switch with both running:
  - from the same state, one step of each: place and velocity (today's figures in "Falling bodies" are the limit), contacts that begin and end (share
    of Havok's that ours has in the same or the next step), steps until sleep;
  - per mission, counts from both: triggers entered, contacts that did damage, things broken, ragdolls made, and bodies that end below the level;
  - the autopilot wins all 24 (its scripts will need changes: they were written for Havok's course), and a course shifted by a step no worse than
    Havok's 18 of 24;
  - a person plays it.

**To decide** before slice 5: that equality with the original program ends for everything the physics moves, and that the autopilot's scripts are made
again for the new course.

## Our step (`XMN_PHYSICS=own`, 31 December 2026)
`src/bodies/own.cpp` installs our functions at Havok's entries, `step.cpp` steps, `contacts.cpp` tells the game who touched whom. The broad
phase and the lists of phantoms are those of `src/havok`, on our objects; the questions of the game are answered by `src/havok/bindings.cpp` out of
our world. A trigger has an agent of ours in a caching phantom's list.

One step: Jolt; places and speeds into the records; boxes in our broad phase in the order in which the bodies came into the world, phantoms told;
contacts that began and ended, to the listeners of the first body, then of the second; then what waited while the world was locked. No listener of
the game can refuse a contact: `Destructible::collided` writes 0 into a status word (event +1c) that is 0 already.

**Triggers in the step.** A trigger's box also hears of the falling bodies that are in it (Havok has an agent for each such pair; measured in
missions 1 to 24: six entries, all of falling spheres and boxes). Led and fixed bodies do not collide with a fixed one in Havok, so they are not asked.
The question is whether the two overlap, after the boxes are moved and before contacts are told; a body or a trigger that goes is told as left.

**Havok's functions that the game's code reaches** are ours: the casts, box query, part and key functions of shapes that the game's mirrored classes
keep or call (`original_slots` in `shape.cpp`), the triangle ray with Havok's arithmetic (beside Havok's in mission 12: 52,748 rays, 14,485 hits, none
on one side only, at most 0.000054 of the way apart), the world's description, the two collectors of all hits, the closest ray, actions (the game's jet
pack, which no mission of 1 to 24 has: never run), and a few functions of constant answers. A list, mesh or tree casts through its parts as in the
original, so a collector of all hits hears of each.

**Differs:** the box query of a tree names fewer triangles than Havok's quantized tree does (mission 12, beside Havok: 508,715 queries, 162,414 of
238,615 keys not named, 23 named that Havok does not; Havok's extra ones lie outside the box by up to 39 m).

**Runs**, 31 December 2026, missions 1 to 28 with the autopilot and its scripts for Havok's course: 1 to 6, 8 to 14, 16, 18, 19, 21 to 24, 26 and 27
end as the script says. Not through:

| Mission | Where the script stops |
|---|---|
| 7, 15, 17, 20 | The hero is killed |
| 25 | A drone hits Nightcrawler while he rewires the first panel, the panel stays unwired; the teleport that follows is then not offered from where he stands |
| 28 | A fight does not end in time |

Missions 1, 9, 12 and 26 gave equal state logs twice with `native` and with `XMN_PORT=original`. Of Havok, 12 functions (787 bytes) still run in
missions 1, 7, 12, 16 and 26: its base library's static constructors and single objects (streams, monitor, error stream) at program start and end.

**Not done:** the order of a step's contacts and phantoms was not compared with Havok's from the same state.

## Fields of Havok's objects that the game reads and writes (measured on 30 December 2026)
Missions 1 to 24, `XMN_PORT=native`, all 24 finished (23 on their recorded course; mission 16 left it at step 7,720, probably because Havok's blocks
lay elsewhere). All blocks of Havok's memory (0x4639c0) lay in pages behind a protection key; a breakpoint at a function of Havok opened them until
it returned, one at a game function that Havok calls closed them again, and every access that faulted was noted with its instruction. So the table has
what ran: original code, and our rewritten code, but not Havok's and not `src/havok`. Left out: what is only read inside arrays behind a field (the
tracer could not name their owners reliably; the field that leads to them is here), the autopilot's readings, copies by the C library, and math and
matrix helpers that the linker put into the game's part and Havok calls too. Code is the address of the function and our name; offsets are from the
start of the object; `r` read, `w` written. An original function that no mission runs is not here.

**Written without a call of Havok** (beside the reference count +06 of everything): a body's +0c (set once, `make_rigid_body`), +10 (ragdoll bodies)
and +30 (the collision filter word: Iceman's boulder, `set_body_group`, `change_foot`); a motion's +b8 (most turn per second, set to 600 degrees) and
+cc (set to 0.33) in `Dynamic::construct`; a phantom's +30 (its filter) and, when our subclasses make one, its table and owner. Everything else that
changes a body goes through a function, which can tell Jolt. Offsets of a phantom from +a0 on include the game's own fields of its subclasses
(a timer at +a0, the owner at +130).

**Arrays behind fields**, from the code: a body's and a phantom's properties (+44, records of 16 bytes: key, one word, two words of value), a
phantom's list of neighbours (+120, 4 or 8 bytes each), the bodies and joints of a ragdoll, the contacts and listeners of the character proxy.

| Object | Offset | Size | r/w | Code (most used first) |
|---|---|---|---|---|
| rigid body | 00 | 4 | r | zge::original::remove_user, 50a700 world::Trigger::construct, 4f57d0 world::Curtain::destruct |
| rigid body | 04 | 2 | r | zge::original::remove_user, 456d10 zge::set_body_place, 50a700 world::Trigger::construct +5 |
| rigid body | 06 | 2 | w | zge::original::remove_user, 456d10 zge::set_body_place, 50a700 world::Trigger::construct +5 |
| rigid body | 08 | 4 | r | 50a1a0 world::Trigger::step, 50bb70 world::HurtTrigger::step, 456d10 zge::set_body_place +18 |
| rigid body | 0c | 4 | w | 4604c0 zge::make_rigid_body |
| rigid body | 10 | 4 | w | zge::Ragdoll::make_bodies |
| rigid body | 14 | 4 | r | 4e1890 world::choose_victim, 4ccd60 world::CharacterProxy::find_ground, 56eb90 heroes::Vortex::catch_things +12 |
| rigid body | 18 | 4 | r | 607b90 world::play_contact |
| rigid body | 1c | 4 | r | 4e1890 world::choose_victim, 4e1f30 world::nearest_enemy_in_view |
| rigid body | 20 | 4 | r | 4ccc80 world::CharacterProxy::takes, 5e0b00 heroes::add_wall_hit, 522b60 world::ragdoll_touches +4 |
| rigid body | 24 | 4 | r | 41e3d0 zge::body_of_collidable, 70fa70 movement::Proxy::difference, 7123b0 movement::Proxy::update_planes +26 |
| rigid body | 2c | 1 | r | 41e3d0 zge::body_of_collidable, 4e0630 world::entity_of_place, 4e1890 world::choose_victim +37 |
| rigid body | 2d | 1 | r | 4578f0 (original), 492da0 world::ImpulseEvent::fire |
| rigid body | 30 | 2, 4 | rw | 4cc700 world::ground_kind, 5a6100 heroes::IceBoulder::arm, 5a6220 heroes::IceBoulder::update +10 |
| rigid body | 44 to 4c | 4 | r | 41e340 zge::property_of, 41e450 zge::owner_of_body, 495a30 (original) +9 |
| rigid body | 50 | 4 | r | 716850 zge::pull_body, a copy of a matrix, movement::world::centre +33 |
| rigid body | 91 | 1 | r | 5b0010 heroes::add_wall_picture, 4cc7e0 world::collect_contacts, 4e2880 world::room_in_physics +8 |
| rigid body | 92 | 1 | r | 495a30 (original), movement::world::is_unmovable, 4cd860 world::ProxyListener::hear_of_planes +2 |
| character proxy (ours) | 00 | 4, 8 | rw | movement::Proxy::make_surfaces, 711090 movement::Proxy::slide, world::original::step_proxy +6 |
| character proxy (ours) | 04 | 2, 4, 8, 16 | rw | 711090 movement::Proxy::slide, 70fbc0 movement::Proxy::set_speed, 526370 world::update_physics +8 |
| character proxy (ours) | 06 | 2 | w | 51f970 world::destroy_physics, heroes::PhysicsObject::release, 4fad60 world::Mobile::remove_body +1 |
| character proxy (ours) | 08 | 4, 8 | rw | 711090 movement::Proxy::slide, 526370 world::update_physics, 4cd0a0 world::CharacterProxy::construct |
| character proxy (ours) | 0c | 4 | r | 711090 movement::Proxy::slide, 526370 world::update_physics, 5ced60 heroes::move_capsule |
| character proxy (ours) | 14 | 4, 16 | rw | 711090 movement::Proxy::slide, zge::rotations::nearly, 70f720 movement::Proxy::move_planes +2 |
| character proxy (ours) | 18 to 20 | 4 | r | zge::rotations::nearly, 70f720 movement::Proxy::move_planes, zge::rotations::dot_zyx |
| character proxy (ours) | 24 | 4 | rw | 70fb80 movement::Proxy::place, 711090 movement::Proxy::slide, 711ac0 movement::Proxy::find_touched +9 |
| character proxy (ours) | 28 | 4, 8 | rw | 70f850 movement::Proxy::make_surface, 70fd00 movement::Proxy::set |
| character proxy (ours) | 2c | 4 | r | 70f850 movement::Proxy::make_surface |
| character proxy (ours) | 34 | 4, 16 | rw | zge::rotations::dot_zyx, 711090 movement::Proxy::slide, 711b80 movement::Proxy::find_support_with +1 |
| character proxy (ours) | 38 to 40 | 4 | r | zge::rotations::dot_zyx, 70fd00 movement::Proxy::set |
| character proxy (ours) | 40 | 4 | r | 70fd00 movement::Proxy::set |
| character proxy (ours) | 44 | 4, 16 | rw | 70f850 movement::Proxy::make_surface, 70fd00 movement::Proxy::set |
| character proxy (ours) | 48 | 4 | r | 70f850 movement::Proxy::make_surface |
| character proxy (ours) | 4c | 4 | r | 711090 movement::Proxy::slide, 70f850 movement::Proxy::make_surface, 711ac0 movement::Proxy::find_touched +4 |
| character proxy (ours) | 50 | 4 | r | 711090 movement::Proxy::slide, 711ac0 movement::Proxy::find_touched, 70fb90 movement::Proxy::set_place +1 |
| character proxy (ours) | 54 | 4 | rw | 70fa70 movement::Proxy::difference, 70fd00 movement::Proxy::set |
| character proxy (ours) | 58 | 4 | rw | 711090 movement::Proxy::slide, movement::Proxy::make_surfaces, 711b80 movement::Proxy::find_support_with +4 |
| character proxy (ours) | 5c | 4, 8 | rw | 711090 movement::Proxy::slide, 711b80 movement::Proxy::find_support_with, 70fd00 movement::Proxy::set |
| character proxy (ours) | 60 | 4 | r | 710160 movement::Proxy::push_bodies |
| character proxy (ours) | 64 | 4 | rw | 710160 movement::Proxy::push_bodies, 70fd00 movement::Proxy::set |
| character proxy (ours) | 68 | 4, 8 | rw | 7123b0 movement::Proxy::update_planes, 710160 movement::Proxy::push_bodies, zge::PhysicsArray<movement::Contact>::operator[] +17 |
| character proxy (ours) | 6c | 4 | rw | 7123b0 movement::Proxy::update_planes, movement::Proxy::make_surfaces, 4cd860 world::ProxyListener::hear_of_planes +19 |
| character proxy (ours) | 70 | 4, 8 | rw | zge::PhysicsArray<movement::Contact>::size, 6d23c0 zge::reserve_array, 711090 movement::Proxy::slide +2 |
| character proxy (ours) | 74 | 4 | rw | >::operator[], 710160 movement::Proxy::push_bodies, 6d23c0 zge::reserve_array +3 |
| character proxy (ours) | 78 | 4, 8 | rw | movement::Proxy::ask_listeners, 710160 movement::Proxy::push_bodies, movement::Proxy::call_changes +5 |
| character proxy (ours) | 7c | 4 | rw | 6d23c0 zge::reserve_array, 710680 movement::Proxy::add_listener, 710ef0 movement::Proxy::destruct |
| character proxy (ours) | 80 | 4, 8 | rw | 7123b0 movement::Proxy::update_planes, >::operator[], 6d23c0 zge::reserve_array +4 |
| character proxy (ours) | 84 | 4 | rw | movement::Proxy::stop_listening, 7123b0 movement::Proxy::update_planes, 6d23c0 zge::reserve_array +3 |
| character proxy (ours) | 88 | 4, 8 | rw | 7123b0 movement::Proxy::update_planes, 6d23c0 zge::reserve_array, 710e40 movement::Proxy::construct +1 |
| character proxy (ours) | 8c | 4 | rw | 7123b0 movement::Proxy::update_planes, >::operator[], 6d23c0 zge::reserve_array +3 |
| character proxy (ours) | 90 | 4, 8 | rw | movement::Proxy::stop_listening, 7123b0 movement::Proxy::update_planes, 4cce50 world::CharacterProxy::forget +4 |
| character proxy (ours) | 94 | 4 | rw | 7123b0 movement::Proxy::update_planes, 6d23c0 zge::reserve_array, 710ef0 movement::Proxy::destruct |
| character proxy (ours) | 98 | 4, 8 | rw | movement::Proxy::make_surfaces, 711b80 movement::Proxy::find_support_with, 70fd00 movement::Proxy::set |
| character proxy (ours) | 9c | 4 | r | 70f850 movement::Proxy::make_surface |
| character proxy (ours) | a4 | 4 | rw | 521900 world::collides_with_other, 4cd780 world::ProxyListener::hear_of_push, 4cd0a0 world::CharacterProxy::construct |
| character proxy (ours) | b4 | 4, 8, 16 | rw | 5ced60 heroes::move_capsule, 5ce1a0 heroes::Hero::set_mover_place, 560550 world::Storm::set_place +7 |
| character proxy (ours) | b8 | 4 | r | 5ce1a0 heroes::Hero::set_mover_place, 5ced60 heroes::move_capsule, 560550 world::Storm::set_place +2 |
| character proxy (ours) | bc to c4 | 4 | rw | 5ced60 heroes::move_capsule, 5ce1a0 heroes::Hero::set_mover_place, 560550 world::Storm::set_place +4 |
| character proxy (ours) | c4 to d0 | 4, 8 | rw | 4ccc80 world::CharacterProxy::takes, 4cd1d0 world::CharacterProxy::ignore, 5d0190 heroes::share_bodies +5 |
| character proxy (ours) | cc | 4 | rw | 4cd1d0 world::CharacterProxy::ignore, 4cd170 world::CharacterProxy::destruct, 6d23c0 zge::reserve_array |
| character proxy (ours) | d0 to e8 | 4 | rw | 4ccc80 world::CharacterProxy::takes, 5d0190 heroes::share_bodies, 4cd1d0 world::CharacterProxy::ignore +1 |
| character proxy (ours) | e8 to f0 | 4 | rw | 4cd1d0 world::CharacterProxy::ignore |
| character proxy (ours) | f0 | 4 | rw | 4ccc30 world::CharacterProxy::cast, 5ce940 heroes::choose_constraints, 4cd0a0 world::CharacterProxy::construct |
| hinge data | 00 | 4 | r | zge::original::type_of_joint, zge::original::remove_user |
| hinge data | 04 | 2 | r | zge::original::remove_user, 460830 zge::copy_joint |
| hinge data | 06 | 2 | w | zge::original::remove_user, 460830 zge::copy_joint |
| hinge data | 0c to 18 | 4 | w | 4bff50 zge::read_hinge |
| joint instance | 04 | 2 | r | zge::original::remove_user |
| joint instance | 06 | 2 | w | zge::original::remove_user |
| ragdoll joint data | 00 | 4 | r | zge::original::type_of_joint, zge::original::remove_user |
| ragdoll joint data | 04 | 2 | r | zge::original::remove_user, 460830 zge::copy_joint |
| ragdoll joint data | 06 | 2 | w | zge::original::remove_user, 460830 zge::copy_joint |
| ragdoll joint data | 0c | 1 | rw | zge::Ragdoll::make_bodies |
| ragdoll joint data | 50 to 5c | 4 | r | 70c490 zge::rotations::turn_around |
| ragdoll joint data | 60 | 16 | rw | 4bfe30 (original) |
| ragdoll joint data | 70 | 4 | w | 4bfe30 (original) |
| ragdoll joint data | 74 to 84 | 4 | w | 4c01f0 zge::read_ragdoll_joint |
| motion, every kind | 00 | 4 | r | 42eb60 zge::find_world, 716850 zge::pull_body, 4f50f0 (original) +13 |
| motion, every kind | 10 | 4, 8, 16 | r | a copy of a matrix, zge::multiply, world/bindings_life.cpp:17 +2 |
| motion, every kind | 14 | 4 | r | 4577d0 (original), 70c810 zge::rotations::place |
| motion, every kind | 18 to 28 | 4, 8 | r | zge::multiply, a copy of a matrix, 4577d0 (original) +1 |
| motion, every kind | 24 | 4 | r | 4577d0 (original), 70c810 zge::rotations::place |
| motion, every kind | 28 | 4 | r | a copy of a matrix, zge::multiply, 4577d0 (original) +1 |
| motion, every kind | 30 | 4, 8 | r | a copy of a matrix, 4577d0 (original), 70c810 zge::rotations::place |
| motion, every kind | 34 | 4 | r | 4577d0 (original), 70c810 zge::rotations::place |
| motion, every kind | 38 | 4 | r | a copy of a matrix, 4577d0 (original), 70c810 zge::rotations::place |
| motion, every kind | 40 | 4, 8, 16 | r | 4e1890 world::choose_victim, a copy of a matrix, world::move_points +7 |
| motion, every kind | 44 | 4 | r | 56e5e0 heroes::Vortex::blow, 4577d0 (original), 70c810 zge::rotations::place +1 |
| motion, every kind | 48 | 4, 8 | r | 4e1890 world::choose_victim, a copy of a matrix, world::move_points +5 |
| motion, every kind | 4c | 4 | r | 56e5e0 heroes::Vortex::blow, 492da0 world::ImpulseEvent::fire |
| motion, every kind | 50 to 60 | 4 | r | 70f850 movement::Proxy::make_surface |
| motion, every kind | 60 | 4, 16 | r | movement::world::speed_at, 716850 zge::pull_body, 4f50f0 (original) +5 |
| motion, every kind | 64 to 6c | 4 | r | 716850 zge::pull_body, 70f850 movement::Proxy::make_surface, 4cd860 world::ProxyListener::hear_of_planes +1 |
| motion, every kind | 6c | 4 | r | 716850 zge::pull_body, 70f850 movement::Proxy::make_surface |
| motion, every kind | 80 | 4, 16 | r | 70d750 zge::rotations::difference, 4f50f0 (original) |
| motion, every kind | 84 to 8c | 4 | r | 70d750 zge::rotations::difference |
| motion, every kind | 8c | 4 | r | 70d750 zge::rotations::difference, 4f50f0 (original) |
| motion, every kind | 90 | 4, 16 | r | zge::rotations::turned, zge::rotations::cross, 4f50f0 (original) |
| motion, every kind | 94 to 9c | 4 | r | zge::rotations::turned, zge::rotations::cross |
| motion, every kind | 9c | 4 | r | zge::rotations::turned |
| motion, every kind | a0 to ac | 4 | r | 70f850 movement::Proxy::make_surface |
| motion, every kind | b8 | 4 | w | 4f7cb0 world::Dynamic::construct |
| motion, every kind | c0 | 4 | r | movement::world::inverse_mass |
| motion, every kind | cc | 4 | w | 4f7cb0 world::Dynamic::construct |
| motion, every kind | d0 | 4, 8, 16 | r | movement::world::speed_at, 4f50f0 (original), world::move_points +5 |
| motion, every kind | d4 | 4 | r | 56e5e0 heroes::Vortex::blow, 4f7fd0 world::Dynamic::collided, 4cd860 world::ProxyListener::hear_of_planes |
| motion, every kind | d8 | 4 | r | world::move_points, 56e5e0 heroes::Vortex::blow, 4f7fd0 world::Dynamic::collided +2 |
| motion, every kind | dc | 4 | r | 56e5e0 heroes::Vortex::blow |
| motion, every kind | e0 | 4, 16 | r | movement::world::speed_at, 4f50f0 (original), 4cd6d0 (original) +1 |
| motion, every kind | e4 to ec | 4 | r | 4cd860 world::ProxyListener::hear_of_planes |
| phantom, every kind | 00 | 4 | rw | movement::world::cast, movement::world::touch, send_sphere +17 |
| phantom, every kind | 04 | 2 | r | heroes::PhysicsObject::release, 70fd00 movement::Proxy::set, 710ef0 movement::Proxy::destruct +8 |
| phantom, every kind | 06 | 2 | w | heroes::PhysicsObject::release, 70fd00 movement::Proxy::set, 710ef0 movement::Proxy::destruct +8 |
| phantom, every kind | 08 | 4 | r | 50a1a0 world::Trigger::step, 504930 world::Pickup::step, 50bb70 world::HurtTrigger::step +17 |
| phantom, every kind | 0c | 4 | rw | 50a700 world::Trigger::construct, 50aba0 world::Trigger::destruct, 509870 world::shape_touched +1 |
| phantom, every kind | 14 | 4 | r | 4e1890 world::choose_victim, 56eb90 heroes::Vortex::catch_things, 5398e0 world::update_phantom_melee +2 |
| phantom, every kind | 18 | 4 | r | 59f180 heroes::add_beam_contact |
| phantom, every kind | 1c | 4 | r | movement::world::place, 4e1890 world::choose_victim, 56eb90 heroes::Vortex::catch_things +1 |
| phantom, every kind | 20 | 4 | r | 4ccc80 world::CharacterProxy::takes, 5e0b00 heroes::add_wall_hit, 59f180 heroes::add_beam_contact |
| phantom, every kind | 24 | 4 | r | 4e0630 world::entity_of_place, 4e1890 world::choose_victim, 7123b0 movement::Proxy::update_planes +7 |
| phantom, every kind | 2c | 1 | r | 4e0630 world::entity_of_place, 4e1890 world::choose_victim, 70fa70 movement::Proxy::difference +29 |
| phantom, every kind | 2d | 1 | r | 4578f0 (original), 492da0 world::ImpulseEvent::fire |
| phantom, every kind | 30 | 2, 4 | rw | 5cd620 heroes::is_solid, 4e2880 world::room_in_physics, 4e2260 world::explode +5 |
| phantom, every kind | 44 | 4 | r | walker_property, 41e450 zge::owner_of_body |
| phantom, every kind | 48 | 4 | r | movement::world::walker_of, 41e450 zge::owner_of_body, movement::world::set_walker |
| phantom, every kind | 70 | 4, 16 | r | world::turn_body, 70c4d0 zge::rotations::turn_of |
| phantom, every kind | 74 to 7c | 4 | r | 70c4d0 zge::rotations::turn_of |
| phantom, every kind | 80 | 4, 16 | r | world::turn_body, 70c4d0 zge::rotations::turn_of |
| phantom, every kind | 84 to 8c | 4 | r | 70c4d0 zge::rotations::turn_of |
| phantom, every kind | 90 | 4, 16 | rw | world::turn_body, 70c4d0 zge::rotations::turn_of, 6d23c0 zge::reserve_array |
| phantom, every kind | 94 | 4 | r | 70c4d0 zge::rotations::turn_of, 6d23c0 zge::reserve_array, 6d2430 zge::grow_array |
| phantom, every kind | 98 | 4 | rw | 70c4d0 zge::rotations::turn_of, 6d23c0 zge::reserve_array |
| phantom, every kind | a0 | 4, 8, 16 | rw | 4e1890 world::choose_victim, 711090 movement::Proxy::slide, 525fb0 world::step_proxy +12 |
| phantom, every kind | a4 | 4 | rw | 526370 world::update_physics, 56eb90 heroes::Vortex::catch_things, 521730 world::bone_at_height +2 |
| phantom, every kind | a8 | 4, 8 | rw | 4e1890 world::choose_victim, world::move_proxy, 5ced60 heroes::move_capsule +5 |
| phantom, every kind | ac | 4, 8 | rw | 4f61a0 world::StepTimer::construct, 4cd350 world::CharacterProxy::ground_lies_below |
| phantom, every kind | b4 | 1 | w | 4f61a0 world::StepTimer::construct |
| phantom, every kind | 120 | 4 | rw | 6d23c0 zge::reserve_array |
| phantom, every kind | 124 | 4 | r | 6d23c0 zge::reserve_array, 6d2430 zge::grow_array |
| phantom, every kind | 128 | 4 | rw | 6d23c0 zge::reserve_array |
| phantom, every kind | 130 | 4 | rw | 4e0630 world::entity_of_place, 46be40 world::EntityPhantom::construct, 463550 zge::EntityShapePhantom::create |
| ragdoll instance | 04 | 2 | r | zge::original::remove_user |
| ragdoll instance | 06 | 2 | w | zge::original::remove_user |
| ragdoll instance | 08 | 4 | r | zge::Ragdoll::body_number, zge::Ragdoll::in_world, zge::Ragdoll::bone_of_body +5 |
| ragdoll instance | 0c | 4 | r | zge::Ragdoll::body_number, 523c70 world::update_physics_orders, zge::Ragdoll::end +2 |
| ragdoll instance | 14 to 1c | 4 | r | zge::Ragdoll::end |
| ragdoll instance | 20 | 4 | r | zge::Ragdoll::follow, zge::Ragdoll::model_pose, zge::Ragdoll::bone_of_body +1 |
| skeleton mapper | 00 | 4 | w | 6d1140 zge::Mapper::destroy |
| skeleton mapper | 04 | 2 | r | zge::original::remove_user |
| skeleton mapper | 06 | 2 | w | zge::original::remove_user |
| skeleton mapper | 08 | 4 | w | 6d11a0 zge::SkeletonPairs::set |
| skeleton mapper | 0c | 4 | rw | 6d1570 zge::map_pose, 6d11a0 zge::SkeletonPairs::set |
| skeleton mapper | 10 | 4, 8 | rw | 6d1570 zge::map_pose, 6cf660 zge::find_pair, 6d11a0 zge::SkeletonPairs::set +2 |
| skeleton mapper | 18 | 4 | rw | 6d11a0 zge::SkeletonPairs::set, 468ff0 zge::SkeletonPairs::free |
| skeleton mapper | 1c | 4 | rw | 6d1570 zge::map_pose, 6d11a0 zge::SkeletonPairs::set, 468ff0 zge::SkeletonPairs::free |
| skeleton mapper | 20 | 4, 8 | rw | 6d1570 zge::map_pose, 6d11a0 zge::SkeletonPairs::set, 6d1ca0 zge::Mapper::construct |
| skeleton mapper | 24 | 4 | rw | 6d11a0 zge::SkeletonPairs::set, 468ff0 zge::SkeletonPairs::free |
| skeleton mapper | 28 | 4, 8 | rw | 6d1570 zge::map_pose, 6d11a0 zge::SkeletonPairs::set, 6d1ca0 zge::Mapper::construct +1 |
| skeleton mapper | 2c | 4 | rw | 6d1570 zge::map_pose, 6d11a0 zge::SkeletonPairs::set |
| skeleton mapper | 30 | 4 | rw | 6d11a0 zge::SkeletonPairs::set, 6d1ca0 zge::Mapper::construct, 468ff0 zge::SkeletonPairs::free |
| skeleton mapper | 34 | 1 | rw | 6d1570 zge::map_pose, 6d11a0 zge::SkeletonPairs::set |
| hkBoxShape | 00 | 4 | r | 4505f0 (original), 4601e0 zge::drop_shapes, 50a700 world::Trigger::construct +4 |
| hkBoxShape | 04 | 2 | r | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, zge::original::remove_user +7 |
| hkBoxShape | 06 | 2 | w | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, zge::original::remove_user +7 |
| hkBoxShape | 08 | 4 | rw | 4505f0 (original), 4bed00 zge::read_box, zge::mirrored_shifted +3 |
| hkBoxShape | 0c | 4 | r | 4b91d0 zge::mirrored_in_x |
| hkBoxShape | 10 to 1c | 4 | r | 50a700 world::Trigger::construct |
| hkBvShape | 00 | 4 | w | destruct_trigger_shape, a copy of a matrix |
| hkBvShape | 04 | 2 | r | 50a700 world::Trigger::construct |
| hkBvShape | 06 | 2 | w | 50a700 world::Trigger::construct |
| hkBvShape | 0c | 4 | rw | 5b0010 heroes::add_wall_picture, 50a700 world::Trigger::construct, destruct_trigger_shape |
| hkBvShape | 10 | 4 | rw | 50a700 world::Trigger::construct, destruct_trigger_shape |
| hkCapsuleShape | 00 | 4 | r | 538810 world::parts_of_way, 4505f0 (original), 4601e0 zge::drop_shapes +3 |
| hkCapsuleShape | 04 | 2 | r | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, world::drop_reference +3 |
| hkCapsuleShape | 06 | 2 | w | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, world::drop_reference +3 |
| hkCapsuleShape | 08 | 4 | rw | 4beef0 zge::read_capsule, 4505f0 (original) |
| hkCapsuleShape | 0c to 2c | 4 | r | 538810 world::parts_of_way |
| hkConvexTransformShape | 04 | 2 | r | 4bf820 zge::read_shape_list, zge::original::remove_user, zge::original::add_user |
| hkConvexTransformShape | 06 | 2 | w | 4bf820 zge::read_shape_list, zge::original::remove_user, zge::original::add_user |
| hkConvexTransformShape | 08 | 4 | rw | 4505f0 (original), 4bf620 zge::read_placed |
| hkConvexTransformShape | 10 | 4 | r | zge::mirrored_placed |
| hkConvexTransformShape | 20 to 60 | 16 | r | zge::mirrored_placed |
| hkConvexTranslateShape | 00 | 4 | r | 4505f0 (original) |
| hkConvexTranslateShape | 04 | 2 | r | 4bf820 zge::read_shape_list, zge::original::remove_user, zge::original::add_user |
| hkConvexTranslateShape | 06 | 2 | w | 4bf820 zge::read_shape_list, zge::original::remove_user, zge::original::add_user |
| hkConvexTranslateShape | 08 | 4 | rw | 4505f0 (original), 4bf460 zge::read_shifted |
| hkConvexTranslateShape | 10 | 4 | r | zge::mirrored_shifted |
| hkConvexTranslateShape | 20 | 16 | r | zge::mirrored_shifted |
| hkConvexVerticesShape | 00 | 4 | rw | 4505f0 (original), 4b87d0 (original), 4601e0 zge::drop_shapes +3 |
| hkConvexVerticesShape | 04 | 2 | r | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, 50a700 world::Trigger::construct +2 |
| hkConvexVerticesShape | 06 | 2 | w | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, 50a700 world::Trigger::construct +2 |
| hkConvexVerticesShape | 08 | 4 | rw | 4bf170 zge::read_convex, 4505f0 (original), zge::mirrored_points +1 |
| hkConvexVerticesShape | 0c | 4 | r | zge::mirrored_points |
| hkConvexVerticesShape | 30 to 3c | 4 | r | 4b87d0 (original) |
| hkConvexVerticesShape | 40 | 4 | r | 4b87d0 (original), zge::mirrored_points |
| hkConvexVerticesShape | 44 | 4 | r | zge::mirrored_points |
| hkConvexVerticesShape | 48 | 4 | r | 4b87d0 (original) |
| hkCylinderShape | 00 | 4 | r | 4505f0 (original), 504af0 world::Pickup::create_body, 4601e0 zge::drop_shapes +3 |
| hkCylinderShape | 04 | 2 | r | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, 4bf820 zge::read_shape_list +2 |
| hkCylinderShape | 06 | 2 | w | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, 4bf820 zge::read_shape_list +2 |
| hkCylinderShape | 08 | 4 | rw | 4bf030 zge::read_cylinder, 4505f0 (original) |
| hkListShape | 00 | 4 | rw | 6d6270 movement::ray_touches, 4505f0 (original), zge::original::child_count +3 |
| hkListShape | 04 | 2 | r | 4bfbd0 zge::read_tree, 4601e0 zge::drop_shapes, 4600c0 zge::copy_description |
| hkListShape | 06 | 2 | w | 4bfbd0 zge::read_tree, 4601e0 zge::drop_shapes, 4600c0 zge::copy_description |
| hkListShape | 08 | 4 | r | 4bfbd0 zge::read_tree |
| hkListShape | 10 | 4 | r | zge::mirrored_list |
| hkListShape | 14 | 4 | r | zge/bindings_base.cpp:25 |
| hkMeshShape | 00 | 4 | rw | 6d6270 movement::ray_touches, 5aeb90 heroes::cut_out, 4505f0 (original) +2 |
| hkMeshShape | 04 | 2 | r | 4bfbd0 zge::read_tree |
| hkMeshShape | 06 | 2 | w | 4bfbd0 zge::read_tree |
| hkMeshShape | 08 | 4 | rw | 4505f0 (original), 4bf9d0 zge::read_triangles, 4bfbd0 zge::read_tree +1 |
| hkMeshShape | 20 | 4 | r | zge::mirrored_mesh |
| hkMeshShape | 24 | 4 | r | zge::last_part, 4c1890 zge::destruct_mesh_shape, zge::AnyPtr::get |
| hkMeshShape | 28 | 4 | r | zge::last_part |
| hkMeshShape | 2c | 4 | r | 4c1890 zge::destruct_mesh_shape |
| hkMeshShape | 30 | 4 | r | zge::mirrored_mesh |
| hkMoppBvTreeShape | 00 | 4 | rw | 4505f0 (original), 4601e0 zge::drop_shapes, 50a700 world::Trigger::construct +5 |
| hkMoppBvTreeShape | 04 | 2 | r | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, 50a700 world::Trigger::construct +1 |
| hkMoppBvTreeShape | 06 | 2 | w | 4601e0 zge::drop_shapes, 4600c0 zge::copy_description, 50a700 world::Trigger::construct +1 |
| hkMoppBvTreeShape | 08 | 4 | rw | 4bfbd0 zge::read_tree, zge::mirrored_tree |
| hkMoppBvTreeShape | 0c | 4 | r | 4505f0 (original), heroes/bindings.cpp:148, 5b0010 heroes::add_wall_picture +2 |
| hkMoppBvTreeShape | 10 | 4 | r | zge::AnyPtr::get |
| hkMoppCode | 04 | 2 | r | 4bfbd0 zge::read_tree |
| hkMoppCode | 06 | 2 | w | 4bfbd0 zge::read_tree |
| hkSphereShape | 00 | 4 | r | 4505f0 (original), 4601e0 zge::drop_shapes, 50a700 world::Trigger::construct +2 |
| hkSphereShape | 04 | 2 | r | heroes::PhysicsObject::release, 4601e0 zge::drop_shapes, 4600c0 zge::copy_description +5 |
| hkSphereShape | 06 | 2 | w | heroes::PhysicsObject::release, 4601e0 zge::drop_shapes, 4600c0 zge::copy_description +5 |
| hkSphereShape | 08 | 4 | rw | 4bee10 zge::read_sphere, 4505f0 (original), 4bf460 zge::read_shifted |
| hkSphereShape | 0c | 4 | rw | 59f3a0 heroes::IceBeam::update, 5d69e0 heroes::Nightcrawler::set_punch_radius, 50a700 world::Trigger::construct |
| zhkMirroredMoppBvTreeShape | 00 | 4 | r | 4505f0 (original), 4601e0 zge::drop_shapes, 4f6b90 world::Destructible::step |
| zhkMirroredMoppBvTreeShape | 04 | 2 | r | 4601e0 zge::drop_shapes |
| zhkMirroredMoppBvTreeShape | 06 | 2 | w | 4601e0 zge::drop_shapes |
| zhkMirroredMoppBvTreeShape | 08 | 4 | w | a copy of a matrix |
| zhkMirroredMoppBvTreeShape | 0c | 4 | r | 4505f0 (original), heroes/bindings.cpp:148, 5b0010 heroes::add_wall_picture +1 |
| group filter | 04 | 2, 4 | rw | 5293c0 world::construct_entity, 6d6330 movement::LayerFilter::construct, 41d770 zge::destroy_physics_world +2 |
| group filter | 06 | 2 | w | 6d6330 movement::LayerFilter::construct, 41d770 zge::destroy_physics_world |
| group filter | 08 | 4, 16 | w | 6d62a0 movement::LayerFilter::allow, 6d6330 movement::LayerFilter::construct |
| group filter | 0c to 18 | 4 | w | 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid |
| group filter | 18 | 4, 16 | w | 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid, 6d6330 movement::LayerFilter::construct |
| group filter | 1c to 24 | 4 | rw | 6d6200 movement::LayerFilter::touch, 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid |
| group filter | 24 | 4 | w | 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid |
| group filter | 28 | 4, 16 | w | 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid, 6d6330 movement::LayerFilter::construct |
| group filter | 2c to 38 | 4 | w | 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid |
| group filter | 38 | 4, 16 | w | 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid, 6d6330 movement::LayerFilter::construct |
| group filter | 3c to 48 | 4 | w | 6d62e0 movement::LayerFilter::forbid, 6d62a0 movement::LayerFilter::allow |
| group filter | 48 | 4, 16 | w | 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid, 6d6330 movement::LayerFilter::construct |
| group filter | 4c to 58 | 4 | w | 6d62a0 movement::LayerFilter::allow, 6d62e0 movement::LayerFilter::forbid |
| group filter | 58 | 4, 16 | w | 6d62e0 movement::LayerFilter::forbid, 6d62a0 movement::LayerFilter::allow, 6d6330 movement::LayerFilter::construct |
| group filter | 5c to 68 | 4 | w | 6d62e0 movement::LayerFilter::forbid, 6d62a0 movement::LayerFilter::allow |
| group filter | 68 | 4, 16 | w | 6d62e0 movement::LayerFilter::forbid, 6d62a0 movement::LayerFilter::allow, 6d6330 movement::LayerFilter::construct |
| group filter | 6c to 78 | 4 | w | 6d62e0 movement::LayerFilter::forbid, 6d62a0 movement::LayerFilter::allow |
| group filter | 78 | 4, 16 | w | 6d62e0 movement::LayerFilter::forbid, 6d6330 movement::LayerFilter::construct, 6d62a0 movement::LayerFilter::allow |
| group filter | 7c to 88 | 4 | w | 6d62e0 movement::LayerFilter::forbid, 6d62a0 movement::LayerFilter::allow |
| island | 34 to 44 | 4 | r | 495a30 (original) |
| world | 04 | 2 | r | 41d770 zge::destroy_physics_world |
| world | 06 | 2 | w | 41d770 zge::destroy_physics_world |
| world | 0c | 4 | r | heroes::Hero::move, 58e690 heroes::NightcrawlerCommands::attack_step |
| world | 20 | 4, 16 | r | 525fb0 world::step_proxy, 710160 movement::Proxy::push_bodies |
| world | 24 to 2c | 4 | r | 710160 movement::Proxy::push_bodies |
| world | 38 to 40 | 4 | r | 495a30 (original) |
| world | 64 | 4 | r | world::original::broad_phase_of, 5b0010 heroes::add_wall_picture, 56eb90 heroes::Vortex::catch_things +3 |
| world | 74 | 4 | r | movement::world::touch, 5ddfb0 heroes::Wolverine::fight |
| world | 78 | 4 | r | 4e2880 world::room_in_physics |
| world | 7c | 4 | r | 41d5a0 zge::create_physics_world |
| world | 270 to 284 | 4 | r | 41d7f0 zge::is_inside_world |
| world | 284 | 4 | r | 526370 world::update_physics, 41d7f0 zge::is_inside_world |
| world | 288 | 4 | r | 41d7f0 zge::is_inside_world |

## Calls from Havok into the game (measured on 30 December 2026)
Missions 1 to 24, `XMN_PORT=native`, with a breakpoint at every function of the game and a count of the calls made while Havok's code was running. Our
replacements of Havok's functions (`phantoms.cpp`) count as Havok. "In step": below 0x6f5e80. Counts are calls; names are ours.

| What | Class and method slot | Code | From | In step | Outside | Can it refuse or change? |
|---|---|---|---|---:|---:|---|
| Contact begins | `xmenDynamicEntityCollisionListener` 0 | 0x4f7b90 `BodyListener::touched` → `Dynamic::collided`, `Destructible::collided` | 0x700c40 | 67,419 | 0 | **Yes**: `Destructible::collided` (0x4f68c0) clears the event's accept word (+1c) once its first health pool is empty, which the call itself can bring about |
| Contact ends | same, 2 | 0x4f7ba0 `BodyListener::parted` | 0x700d60 | 34,433 | 32,188 | no |
| Contact of a ragdoll begins | `xmenRagdollCollisionListener` 0 | 0x522b60 `ragdoll_touches` | 0x700c40 | 57,537 | 0 | no |
| Contact of a ragdoll ends | same, 2 | 0x522c60 `ragdoll_leaves` | 0x700d60 | 45,796 | 11,741 | no |
| Body taken out of the world | `BodyListener` as `hkEntityListener` 4 | 0x4f7bb0 `body_gone` | 0x700c10 | 0 | 3,997 | takes itself off |
| Trigger volume on a shape: enters, leaves | `xmenTriggerPhantom` 7, 8 | 0x509870 `shape_touched`, 0x509ce0 `shape_left` | 0x6e9ba0, 0x6e9ab0 | 6, 0 | 421, 427 | no |
| Something comes into or leaves a trigger | `xmenTrigger` and its kinds 0, 1 | 0x509ef0 `Trigger::touched`, 0x50a0a0 `Trigger::left` | lists of phantoms | 743, 3,574 | 13,379, 42,380 | no |
| Listeners of a phantom that may refuse an entry | melee weapons, AI, ice beam, Iceman's wall | 0x5385f0, 0x539370, 0x521aa0, 0x59ea30, 0x5d0700 | lists of phantoms | 256 | 190,441 | **yes**, by clearing the event |
| Other listeners of a phantom | characters, pickups, force areas, ledge finder | 0x5cd920, 0x504a80, 0x4f77d0, 0x4f4b70, 0x5d7170 | lists of phantoms | 309 | 50,890 | no |
| Body or phantom taken out: the character's lists | `xmenCharacterProxy` as listener | 0x7106c0, 0x710a10 (ours) | 0x700e80, 0x6f5780 | 0 | 649 | no |
| A question finds a point | the collectors of the game | 0x4ccce0, 0x4ccd10, 0x59f180, 0x5d2490, 0x5e0b00 | Havok's agents | 0 | 1,686,442 | sets how far the question goes on |
| A shape of the game's meshes is asked | `XBoxMesh`, the mirrored shapes | 0x41d8f0, 0x41e560, 0x492bf0, 0x5e3620, 0x4c18c0, 0x4c19e0, 0x4c1ac0 and others of 0x4c17f0 to 0x4c1b30 | agents, MOPP | 81,349 | 1,111,234 | data only |
| Who collides with whom | `hkGroupFilter` (ours) | 0x6d6270 | 0x6dcf30, 0x73f310 | 0 | 393,254 | yes, decides pairs |

Also called: the memory (0x463ba0, 0x463bb0), the error handler (0x495510, 0x495540) and, inline code that the linker put into the game's part, math
and the velocity of a point (0x4cd6d0). Never called in missions 1 to 24: the confirmed and process slots of the three contact listeners (empty,
0x4f8c00), the contact slots of `xmenAmbientPathObjCollisionListener` (0x4ef6d0, 0x4ef6e0), the action `xmenJetPackAction` (0x551b20). No listener for
sleep or waking exists in the game.

**Order within a step.** Listeners of phantoms are called first: boxes are moved and pairs told before contacts are looked for (in 904 steps a phantom
left before a ragdoll contact began, in 806 before one ended; the other order came in fewer than 35 steps, if at all). Contacts then come pair by pair in
the order of the agents, ends and beginnings mixed; there is no pass of all ends or all beginnings. Sleep tells nobody.

**What this means for our step.** Ends, ragdoll contacts and phantoms can be told after `World::step` in an order of ours. The beginning of a contact of
a destructible can not without a change: told afterwards, its refusal comes one step late, and Jolt has already pushed the two apart. Either the two
destructible listeners run inside the step (Jolt's contact listener on one thread; the contact is made a sensor when refused), or the late refusal is
accepted as a difference.

## Our step beside Havok's, measured (31 December 2026)

Two ways of measuring, both in missions 01 04 07 09 13 16 21 24. "Before" is the step as it was in d1ce197, "after" with the repairs below.

- `XMN_STEP_COMPARE=FILE`: Havok drives the game. Before every step our physics takes over Havok's bodies, both make the same step, and the two results
  are compared. A second copy takes over only what the game changes and runs on by itself for 5 s; it shows where falling things end up and who goes to
  sleep. The course of the game is not changed by it (equal state logs).
- `XMN_PHYSICS_COUNTS=FILE`: what a player can notice over a whole run, counted alike with either physics.

### One step from the same state
How to read it: "9 in 10 within" is the distance between the two results of one step (1/30 s) that 9 bodies in 10 stay below. A "new contact" counts
as ours too when ours already touched there or does so one step later (ours looks for contacts before the bodies move, Havok after, so ours is often
one step, 33 ms, later). "Points" are the single reports the game hears.

| Mission | | Ragdoll part, 9 in 10 within (mm; degrees) | Loose thing that touches, 9 in 10 within (mm) | New contacts of Havok's that ours has | Contact points told, ours for 100 of Havok's | Asleep within 5 s: both / only Havok / only ours | Entries and exits of areas ours has too | After 60 steps, ragdoll part, median (mm) |
|---|---|---|---:|---:|---:|---|---:|---:|
| 01 | before | 16; 6.2 | 15 | 95 % | 48 | 16 / 0 / 18 | 90 % | 228 |
|  | after | 15; 6.1 | 14 | 95 % | 91 | 13 / 3 / 0 | 91 % | 239 |
| 04 | before | 22; 8.1 | 109 | 98 % | 46 | 8 / 1 / 0 | 93 % | 453 |
|  | after | 21; 8.0 | 109 | 98 % | 90 | 6 / 3 / 0 | 93 % | 453 |
| 07 | before | 25; 8.9 | 31 | 92 % | 39 | 116 / 2 / 59 | 84 % | 431 |
|  | after | 23; 8.7 | 31 | 92 % | 108 | 116 / 2 / 16 | 84 % | 397 |
| 09 | before | 29; 9.3 | 159 | 65 % | 37 | 0 / 0 / 0 | 85 % | 1700 |
|  | after | 27; 9.1 | 159 | 65 % | 97 | 0 / 0 / 0 | 86 % | 1732 |
| 13 | before | -; - | 37 | 53 % | 26 | 61 / 3 / 12 | 83 % | - |
|  | after | -; - | 37 | 53 % | 84 | 31 / 33 / 9 | 83 % | - |
| 16 | before | 18; 7.1 | - | 98 % | 36 | 363 / 33 / 66 | 92 % | 380 |
|  | after | 18; 7.1 | - | 98 % | 55 | 154 / 242 / 0 | 92 % | 380 |
| 21 | before | -; - | 47 | 29 % | 25 | 20 / 2 / 7 | 100 % | - |
|  | after | -; - | 47 | 29 % | 85 | 20 / 2 / 5 | 100 % | - |
| 24 | before | 32; 9.8 | 18 | 96 % | 75 | 1137 / 0 / 33 | 89 % | 462 |
|  | after | 32; 9.8 | 14 | 96 % | 126 | 1114 / 23 / 10 | 89 % | 462 |

The 5 s copy starts with our count of quiet looks at zero while Havok's counts go on from before, so ours falls asleep later in this measure (mission 24:
median 37 steps against 9). That explains part of "only Havok"; in missions 13 and 16 it is larger than before the repairs, and in 16 the bodies in question
are balls that the game keeps kicking (their speeds agree with Havok's to 0.01 m/s). Not settled.

### Whole missions
The autopilot's scripts were recorded on Havok's course, so our course parts from it; "(lost)" means that the script did not get through, and then the
counts cover only part of the mission. "Bodies below the level" are things more than 2 m under the lowest fixed geometry.

| Mission | | Contacts told of bodies | Contacts told of ragdolls | Damage by contacts | Things broken | Sounds of impact | Triggers entered | Ragdolls made | Bodies below the level | Largest ragdoll part speed |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 01 | Havok | 597 | 973 | 16 | 9 | 687 | 37 | 23 | 1 | 15.23 |
|  | before | 275 | 619 | 12 | 8 | 196 | 47 | 25 | 1 | 17.97 |
|  | after | 937 | 648 | 14 | 10 | 820 | 37 | 24 | 1 | 17.81 |
| 04 | Havok | 0 | 1796 | 0 | 0 | 209 | 19 | 17 | 0 | 21.26 |
|  | before | 0 | 922 | 0 | 0 | 0 | 18 | 17 | 0 | 17.19 |
|  | after (lost) | 0 | 926 | 0 | 0 | 129 | 16 | 16 | 0 | 16.25 |
| 07 | Havok | 3490 | 12754 | 0 | 17 | 2532 | 362 | 111 | 12 | 39.99 |
|  | before (lost) | 526 | 2060 | 0 | 2 | 83 | 123 | 43 | 0 | 20.02 |
|  | after (lost) | 3366 | 5780 | 0 | 12 | 870 | 227 | 78 | 0 | 46.12 |
| 09 | Havok | 0 | 3849 | 0 | 4 | 632 | 83 | 37 | 30 | 45.97 |
|  | before (lost) | 0 | 299 | 0 | 0 | 0 | 24 | 5 | 0 | 41.69 |
|  | after (lost) | 0 | 410 | 0 | 0 | 47 | 27 | 5 | 0 | 47.69 |
| 13 | Havok | 2598 | 0 | 240 | 7 | 1650 | 8 | 0 | 0 | 0.00 |
|  | before | 1155 | 0 | 245 | 8 | 586 | 10 | 0 | 1 | 0.00 |
|  | after | 3975 | 0 | 245 | 8 | 1499 | 10 | 0 | 1 | 0.00 |
| 16 | Havok | 72 | 4961 | 0 | 0 | 74 | 19 | 52 | 0 | 19.23 |
|  | before | 17 | 1788 | 0 | 0 | 0 | 22 | 52 | 0 | 18.01 |
|  | after | 0 | 2729 | 0 | 0 | 81 | 21 | 52 | 0 | 18.01 |
| 21 | Havok | 5710 | 0 | 3211 | 53 | 1209 | 28 | 0 | 29 | 0.00 |
|  | before | 4219 | 0 | 2972 | 52 | 509 | 28 | 0 | 0 | 0.00 |
|  | after | 12614 | 0 | 2966 | 51 | 1108 | 28 | 0 | 2 | 0.00 |
| 24 | Havok | 634 | 8213 | 0 | 3 | 1292 | 1 | 100 | 2 | 19.43 |
|  | before | 378 | 5800 | 0 | 3 | 202 | 1 | 100 | 1 | 18.74 |
|  | after | 993 | 8601 | 0 | 4 | 1362 | 1 | 100 | 1 | 21.26 |

### What was repaired
| What a player could notice | Cause | Now |
|---|---|---|
| Ragdolls went silent after their first touches; a thing that was hit looked at itself | Havok names the falling body first and the fixed one last; ours named the older one | Falling, then led, then fixed |
| Fewer damage and sound reports | One report for a pair of parts; Havok tells every point of the contact | One report for each point, when it comes and when it goes; the deepest first |
| Impacts told 0.33 m/s too hard | The speed included gravity of the step under way | Left out |
| Things bounced more | Jolt takes the larger bounce of the two, Havok the middle (square root of the product) | The middle |
| Spinning debris turned too slowly (30 degrees a step) | We held bodies to their most spin of 10.5 rad/s, Havok does not | 90 rad/s |
| Ragdolls lay down after 0.7 s, Havok's after 4 s | Jolt's own rule of sleep | The original's rule (0x709910, 0x709a10): every 0.1 s within 1 cm and 5 mm of turn at the rim, every 1 s within 10 cm and 20 cm, five looks in a row, for a whole group of touching or joined bodies |

### What still differs
- Jolt's joints are not Havok's: after one step a ragdoll part is within about 2 cm and 8 degrees (9 in 10), after 5 s of its own the median part lies
  40 cm away. The solver's passes as Havok's (4 instead of 10) brought 2 mm, but ragdoll parts then flew apart at 200 m/s in mission 09: left at 10.
- A contact is often told one step later than Havok's.
- In the busiest missions of crates (13, 21) ours tells two to three times as many contacts of bodies over a whole run as Havok; damage and breaking agree.
- In own mode one phantom that stands still is told as leaving and entering a trigger every step (mission 16); the trigger does not count it.
