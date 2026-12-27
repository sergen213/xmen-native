# Bodies, shapes and ragdolls

What the game builds in its physics, from the rewritten code: `src/zge/shape_file.cpp` (files), `bodies.cpp` (one body for one object),
`ragdoll.cpp`, `mirrored_shapes.cpp`. `src/zge/physics_original.h` lists every function and field of Havok that these use. Lengths are metres,
angles in files are degrees.

## A body in a file (`HR1D`, 0x67 bytes without padding)

| Offset | | |
|---|---|---|
| 0 | bone | hash of the name; 0 outside of ragdolls |
| 04 | place (3), 10 turn (quaternion) | of the body within its object |
| 20 | mass | |
| 24 | damping | taken for the speed **and** for the spin |
| 28 | damping of the spin | read, never used |
| 2c | friction, 30 bounce | |
| 34 | centre of the mass (3) | |
| 40 | inertia (3 x 3) | column by column |
| 64 | kind of motion | 1 dynamic, 2 sphere, 3 stabilised sphere, 4 box, 5 stabilised box, 6 moved by the game, 7 fixed, 8 thin box |
| 65 | layer | 0 to 31, see the table of layers in `docs/physics.md` |
| 66 | awake | 0: put to sleep when it enters the world |

- A body of kind 6 or 7 that has a mass is made as kind 1 and then changed. It keeps its mass and inertia for the time when it is let loose.
- `SingleBody::restart()` lets it loose or brings it back: out of the world, to the place of its object, layer and kind from the file, back in
  if the object is in the world, asleep if the file says so. It does not reset the damping or friction.
- The body carries property 1: the pointer to its `BodyLink` (`SingleBody` or `Ragdoll`). A ragdoll answers `is_ragdoll()`; nearly all
  questions "which object is this" ignore ragdolls.

## Shapes
Every shape carries the address of its material as user data. Shapes that change another one take over its material.

| Chunk | Shape | Data |
|---|---|---|
| `HBOS` | box | half size (3), material; plus the common extra radius (0x85b1ec) |
| `HSPS` | sphere | radius, material |
| `HCAS` | capsule | two ends, radius, material |
| `HCYS` | cylinder | two ends, radius, material; plus the common extra radius |
| `HCOS` | convex body | u16 corners, u16 sides, material; corners (3 floats), planes (4 floats); plus the common extra radius |
| `HCLS` > `HC1S` | shifted | the shape inside, moved by 3 floats |
| `HCFS` > `HC2S` | placed | the shape inside; 4 rows of 3 floats |
| `HLIS` | several shapes in one body | |
| `HTMS` > `HT2S` | triangles | name of a mesh of the renderer and a list of materials. Uses the vertices of the mesh (16 bytes each) and the three point numbers in its faces (8 bytes each, see `TGFP`). Havok is told nothing about materials: the user data of the shape is the list of their addresses, the slot of the face its index (*hypothesis*: the reader of the hits is not rewritten yet) |
| `HMOS` > `HMCS` | a triangle shape with its search tree | code of the tree, read by Havok |

Objects that stand mirrored in x get a second set of shapes, made at the first need: spheres and boxes are shared, corners and planes of
convex bodies get x * -1, shifts and places are mirrored, triangles keep their data and are turned round while they are asked. The centre of
the mass and the products of inertia with x change their sign.

## Movement between object and body
- `follow(0)`: the body stands at the place of the object at once, speed and spin become 0. The axes are made orthogonal first, a mirrored
  object is unmirrored. A **fixed** body leaves the world and enters it again.
- `follow(1)`: Havok's hard key frame: the body gets the speed that brings it there at the end of this frame. A frame without time does nothing.
- `lead()`: the object goes where the body is, scale does not survive.
- Children of an object follow with it.

## Joints
`HHNC` hinge and `HRAC` ragdoll joint begin with the bone of the parent and the bone, then a place and two directions of each of the two, always parent first.
- `HHNC`: the directions are the axis of the hinge and a side across it. Then lowest and highest angle (degrees), friction, u8 limited. Without limits it is another Havok class.
- `HRAC`: the directions are the plane axis and the twist axis (B: 46,200 joints in play). Then twist from and to, plane from and to, cone from
  and to (degrees), friction. The cone lies between the twist axes of the two bodies (`+30`, `+60`), and the plane limit is the arcsine of the twist
  axis of the one times the plane axis of the other. A cone that is not symmetric is made by turning the axis at `+60` round the one at `+50`, by half
  the sum; the half difference is its opening.
- The limits belong to the file; every ragdoll gets a copy.

## Ragdolls (`Ragdoll`)
A model may become one when its geometry has bodies, and exactly one joint less than bodies. All bodies get the layer number that the caller gives
(it holds the group of the character, so that parts of one do not touch). Two skeletons exist: the bones of the model and one bone for each body.
Havok finds the pairs by the names of the bones. Bones without a body keep their place within their parent.

- `pose()`: the bodies stand in a given pose at once and enter the world.
- `follow(seconds)`: pulls the bodies into the pose of the model, with Havok's gains: hierarchy 0.17, velocity 0.6, position 0.05, acceleration 1,
  highest speed 1.4, highest spin 1.8, snap 0.1 up to 0.3, 0.3, 0.03, 0.1. The first pull after `pose()` uses only acceleration 1 and a highest speed and spin of 30.
- `lead()`: the pose of the bodies becomes the pose of the model, before drawing.
- `set_strength(s)`: position gain s * s, all other gains 0. With 0 the ragdoll falls freely, and from then on the object moves with its first body.
- A ragdoll of which only some bodies are in the world is taken out piece by piece.
