# How a character moves

`src/movement` holds the rules that the original took from Havok's character proxy. They decide how the game feels, so they are code of the
game and not of the physics. All that they ask of the physics is in `src/movement/world.h`; the calls behind it are in `world.cpp`.

## One step (`Proxy::slide`, 0x711090)
Up to ten rounds, until the time of the step is used up:

1. Cast the capsule along the way of the last round. What touches it at the start and the first thing on the way are the contacts of this round.
2. `update_planes`: a contact that continues a known plane replaces it. Two contacts are compared by one number: 10 x (1 - cosine) x weight²
   + 0.1 x (difference in speed)² + (difference in distance)². Below 1.1 a known plane goes on, below 0.1 a contact counts as known. Of the
   new contacts only the nearest are added, and the first one on the way.
3. Each plane becomes a surface with speed, friction and rank: things that stand still 2, things on rails 1, loose things 0. A plane that is
   steeper than the limit and still leads upwards gets a wall beside it, so that nobody climbs it. The game changes the surfaces through its listeners.
4. `solve` (below) chooses a way for the rest of the time.
5. Loose bodies are pushed: they get 0.9 of the difference in speed, at most as much as his strength gives, and his weight.
6. If the way differs from that of the last round by more than 0.001, it is cast. Something new on it becomes a plane, and he goes only so far.

## Speed between planes (`solve`, 0x773f10)
He goes straight until he reaches a plane. Up to four planes can stop him at once; those that he would not go through are dropped again:

- One plane: the speed into it is lost. Friction holds him if he slides more slowly than friction x lost speed. On a slope there is extra friction
  up or down, but not sideways.
- Two planes: he moves along the line in which they meet. If they are almost parallel, one follows the other, the higher rank last.
- Three planes: he moves as they do.
- Four planes: the one that contradicted the most others is left out for this step.

## Things to keep when the physics changes
- Contacts come sorted by distance, equal ones in the order in which the bodies appeared.
- Triggers hear of a character only through the casts of its phantom, so every cast has to be made, also when its answer is not used.
- `move_planes` adds three products in one order for the first of each four contacts and in another for the rest. The last digits depend on it.
- `remove_listener` with an unknown listener writes in front of the list, as the original does.

## Poses of ragdolls (`src/zge/poses.cpp`)
The model has more bones than the ragdoll has bodies. `find_pairs` connects both skeletons once, by names. A bone without a partner that lies
between two bones with partners belongs to a chain; the others are unpaired. `map_pose` then works from the root:

1. Paired bones follow their partner with the place that they had in the pose at rest.
2. The first bone of a chain follows its partner and then turns, until the last one lies in the right direction. The bones between keep
   their places in their parents.
3. Unpaired bones keep their place in their parent.
4. Bones marked `keeps_place` go back to the place they have in the parent, so that limbs never become longer. Only their turn stays.

## Layers
Every thing in the world has one number: 5 bits layer, 5 bits part, 5 bits part that it ignores, 16 bits group. Two parts of the same group
touch unless one ignores the other. All others touch if `LayerFilter::touched` allows it for their layers.
