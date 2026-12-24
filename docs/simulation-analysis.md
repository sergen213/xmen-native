# Time, physics and test hooks

Read from the code of `444ddaa60ee7...` unless marked *hypothesis* or *run*. Addresses are guest addresses.

## Main loop
0x449ab0, one pass:

1. leave when 0x49cf32c, 0x85cd94 (update asked to end) or 0x49cf324 says so
2. 0x623c50 `TestCooperativeLevel`, reset when needed
3. 0x62ccc0 empties the message queue (`PeekMessageA`)
4. keep the cursor inside the window or in its middle (`SetCursorPos`)
5. apply a changed resolution, reload changed controls
6. 0x449840: **one update or one picture**

There is no `Sleep` and no frame limiter. Only the presentation interval of Direct3D (0 = wait for the display) slows the loop.

## Clock
0x449840 works on milliseconds since the first call:

```
t = QueryPerformanceCounter in ms - start              (stored as float32)
if t - acc > 500:      acc = t - 33.333                (a long pause is dropped)
if t - acc >= 33.333:  acc += 33 (integer); update with dt = 1/30 s
else:                  draw and present
```
`acc` is the integer 0x49cf1fc, `start` 0x4ab6b48, the result "update is due" the byte 0x4ab6b44.

- **Fixed step.** dt is the constant 0x3d088889 (1/30) in the instruction at 0x449a54. It never depends on the real time.
- The rate is 1000/33 = 30.30 updates per second, so the game runs 1 % faster than its own dt.
- After a delay below 500 ms the missed updates run one after another without a picture in between.
- More pictures per second do not speed the game up. The extra pictures show the same state: there is no interpolation. For
  smooth motion a host has to interpolate itself.
- `t` loses precision with time: steps of 1 ms after 2.3 hours, 2 ms after 4.7 hours.
- 0x85cf48 and 0x85cf44 hold the measured updates and pictures per second (average of 60 and 30).

### One update
0x424bf0(dt):

1. callback list 8: file requests, interface
2. game tick 0x4d8090: scaled dt = dt * 0x8c39b4 (tuning value General.GameSpeed) * 0x8c1910 (slow motion); the result is in 0x8c1908 and
   drives everything below; 0x8c190c is a second factor. Then the core update 0x4ce8c0: sound, state machine (0x4d3450 in play:
   scripts, artificial intelligence, mission, player), then camera 0x5c27c0
3. callback list 9: Havok (0x41d470), animation of models, objects, particles 0x440330, save messages
4. callback list 10: input for the next update

One picture is 0x422f30: callback list 0, all views 0x421a30, `Present`, movie decoder 0x4b7aa0.
The lists are at 0x49c55e4, 16 bytes each. 0x422d50 adds a function (list in edi, priority in bl).

## What depends on the picture rate
**Animated materials.** 0x43e080 (moving texture coordinates, picture sequences) runs from the drawing of each camera (0x420c10). It is
protected by the scene counter of 0x4aa800, which also grows once per drawn scene, and each time it adds a full dt times the rate at
0x4bdf174. So these animations run with the number of *pictures*: at 60 Hz twice as fast as at the 30 updates the constants were made
for, at 240 Hz eight times. A host that draws faster must correct this, for example by replacing the value at 0x4bdf174 (operand of the
`mulss` at 0x43e0e6) by the rate times *time since the last picture / (1/30 s)*. Classic should behave like 60 pictures per second,
what players of the original saw on a 60 Hz display. The pause code saves the rate and sets it to 0 (0x43e020, 0x43e010).

**Shader time.** Constant c9 of the vertex shaders is 0x49cf1fc modulo 16000 ms, times 0.001, 0.0005 and 0.00025. It follows the clock,
not the picture count, but moves in steps of 33 ms.

**Render callbacks** (list 1: lightning 0x5a6490, markers 0x5acd60, surface patches 0x5ae240, tracers 0x5b7840). *Not examined* for
changes of state; compare a run at 60 and 240 pictures per second.

**Movies** are paced by the CRI library with its own clock; the server runs once per picture. Below about 30 pictures per second
frames are dropped (*hypothesis*).

Scripts, animation, artificial intelligence, camera, particles and interface get dt from the update and do not depend on the picture
rate. Several interface elements subtract the constant 1/30 per update.

## Havok
- Statically linked; class names and timer names (`TtSimulate`, `LtTOI`) belong to a 3.x release (*hypothesis*, no version text found).
- World at 0x4aaf3a0, created in 0x41d5a0: continuous simulation, gravity 9.8, collision tolerance 0.04, world box = level box + 10.
- Step function 0x41d470, callback list 9. Remaining time + dt is divided by the largest step 0.04 s (0x85cd20). With dt = 1/30 this
  is **one step of 1/30 s per update** (0x6f5e80); shorter remains than 0.0105 s are kept for the next update.
- Characters use Havok character proxies (`xmenCharacterProxy`), Iceman a phantom.
- Results feed back into the game, so physics must keep running with the original step.

## Floating point
The device is created without `D3DCREATE_FPU_PRESERVE` (flags 0x54). Microsoft's Direct3D 9 then sets the x87 unit of the calling thread
to **single precision** (24 bit), after the C runtime had selected 53 bit (0x7762d4). The game never sets it back. The code mixes x87
and SSE, so the precision influences physics, artificial intelligence and random numbers.
*Consequence for the host:* `CreateDevice` and `Reset` should set the x87 precision control of the calling guest thread to 24 bit.
Compare the control word with a Wine run before relying on it.
A side effect in the original: `QueryPerformanceCounter` is turned into milliseconds in this precision, so with a counter that grew
since days the clock moves in steps of 8 ms or more. A host whose counter starts near 0 avoids this.

## Randomness
Main generator: 32-bit state at 0x4bdf178, set with 0x4340c0, read with 0x4340d0. Level start sets it to 0xdeadbeef (0x4d156d). The
choice of the loading picture saves and restores it. Material animation (0x43e080) uses the same generator while a picture is drawn, so
in the original the number of pictures changes the simulation; the host gives it a generator of its own.
*Run:* with `--lockstep` and the same script, 508 steps of Alk.AlkWOB (walking and fighting) gave two equal state logs. The draw
distance changed nothing. A wider window gave another log from step 274 on, and a wider field of view one from step 400 on: the program
updates some things only while they are in the picture. Comparisons therefore need the same window shape and angle. To make it repeatable the host needs a virtual clock: `QueryPerformanceCounter`, `GetTickCount`, and an
update to every second or n-th picture.

## Hooks for automatic tests
### Start a level
Set the command line (see `docs/engine.md`), for example `-noMovies -Level=Alk.AlkWOB`. While the game runs: write the level to 0x8bd9fc,
the character to 0x8bda00 (9 = as the level wants), and call 0x4cea00(0) (cdecl), or write 0 to the "next" field of the current state
at 0x822e3c + 20 * [0x8bdd3c]. The same works from inside a level.

The menu does the same through the property `Application/LaunchMission` (0x612fd0). The properties `Debug/Mission_To_Launch` and
`Debug/Stage_To_Launch` start any level by name.

### State to read
| What | Where |
|---|---|
| core state, next state | 0x8bdd3c; 0x822e3c + 20 * state |
| level, character | 0x8bd9fc, 0x8bda00 |
| game data `G` | [0x822e40] while the state is 0; `[G+8]` points to the sub-state record, whose first word is the number |
| level object `L` | [G+0xc]; `L`+0 level, +0x2b*4 player object |
| player character `P` | [[L+0xac]+0xd4], also returned by 0x5cd600(0) |
| health | float at P+0xd8; maximum: virtual function 2 of the interface at P+0x28, argument 0; set by 0x5cd550 |
| position | virtual function 13 (0x412a60, `this` in ecx) returns a pointer to three floats |
| camera | position: virtual function 13 of the camera object [0x8bdd48]. The view that was drawn last: [0x49b5100], position at +0xf0, FOV at +0x48 |
| objectives `M` | [0x8cad90]: list of pointers at +0x28, count at +0x2c, mission state at +0x5c |
| one objective | +0 hash of the name, +4 type, +8 required or optional, +0xc state |
| profile in use | [0x8dd25c]; profiles at 0x8dd260 + 0x208 * n; without a profile 0x8dd050 |

Hashes: active 0x4588ea5, complete 0x4250e05; types mission 0x1e87e6e, hidden 0x4cd889e; required 0xa69e3f4; mission failed 0x2588a45.
Any name can be hashed with 0x407690(0, name).

Checkpoints are director triggers (`TriggeredCheckPoint`, `funcCheckPointReached`). A restart runs 0x5031c0 and sends
`ObjectiveMissionReset` and `<Level>_ObjectiveMissionReset`. Where the active checkpoint is stored was *not* found.

### Developer switches
All 1519 tuning values of `Tuning.xml` are static objects; the value is at offset 8. Useful bytes:

| Address | Name | Effect when 1 |
|---|---|---|
| 0x8cade8 | ObjectiveSystem.UnconditionalCompletion | completes all objectives in the next update (clears itself) |
| 0x8cadf4 | ObjectiveSystem.UnconditionalFailure | fails the mission |
| 0x8d7680 | Prototype.In-vince-ability | health never falls |
| 0x8d768c | Prototype.IgnoreDamage | Wolverine takes no damage |
| 0x8d7698 | Prototype.Give20KPoints | points |
| 0x8c8870 | Prototype.Ghost Mode | read by the game, not examined |
| 0x8cc250 | Debug.AI.IdleAllBrains | no reader found, probably dead in this build |

They are for tests only. A mission completed with them is not a validated mission.
The developer pause menu (sub-state 2, `Debug.zsc`, "Gameplay Debug Menu", "Motion Viewer") is still in the program: 0x4d13e0(2)
enters it. *Not tried.*
