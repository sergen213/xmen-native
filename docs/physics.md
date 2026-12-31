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

Order: 1. what recordings can prove while Havok still runs: characters, rotations, containers, poses, filter (a rewrite like any other, about 68 entries).
2. The lists of areas, on our broad phase. 3. Own shape and body objects, then the step with contact events and sleep.
4. The twin and `src/havok` go away.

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

The object also takes from Havok's heap what Havok's broad phase took (the object of 0x80 bytes and four arrays, grown in the same sizes at the same
moments) and keeps nothing in them. Without that 8 of the 24 recorded courses parted after thousands of steps, first in the game's random numbers,
with all pairs equal: something in the program finds its way by what lies where in that heap (*what, was not looked into*; with a Havok broad phase run
beside ours only for its memory, the two missions tried held, with the stack behind it zeroed as well). Goes away with Havok's heap.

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

**Memory**: most that one broad phase held: Havok's 82 KB, ours 103 KB of its own, besides the blocks in Havok's heap (above).

**What no longer runs** (`XMN_COVERAGE` over the functions of Havok, missions 1 to 24): 24 functions, 22,018 bytes, all of `hk3AxisSweep` and its
helpers. 913 functions of Havok are entered without, 889 with `areas`; none is new.
