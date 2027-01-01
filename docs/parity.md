# Does xmen-native do what the original does?

Both programs get the same recorded input on the same schedule (one step, one picture, 33 ms). Then their state, pictures and draw
lists are compared at equal steps. The original runs under Wine, see [reference-baseline.md](reference-baseline.md).

```bash
scripts/parity/parity.py all wolverine iceman nightcrawler menus films
scripts/parity/parity.py native wolverine --state-only      # 10 s, enough after a change that does not touch the pictures
scripts/parity/parity.py original iceman --traces 1480 --shots 1500 --dumps 1356
scripts/parity/compare_draws.py .local/Reference/parity/iceman/original/01480.trace .local/Reference/parity/iceman/native/draws01480
```

Results are in `.local/Reference/parity/NAME`. `XMN_NATIVE` names another program, `XMN_PARITY_GPU=1` uses the graphics card.
Iceman's original must run on the graphics card. Classic mode, 1024x768, OpenGL, no mods.

## Result of 24 December 2026

| Run | State | Pictures: largest share of pixels that differ by more than 16 of 255 | Draw lists | |
|---|---|---|---|---|
| Wolverine, `Statue.StatueB`, 2999 steps | player, camera, health and all objects bit-equal; random generator differs in one step (A) | 0.001 % (9 pictures) | equal, 236 and 220 draws | PASS |
| Iceman, `Statue.StatueA`, 2999 steps | bit-equal | 0.13 % (9 pictures) (B) | equal, 119 and 135 draws | PASS |
| Nightcrawler, `Alk.AlkNCA`, 2999 steps | bit-equal | 0.001 % (9 pictures) | equal, 109 and 170 draws | PASS |
| New profile, save, mission map, briefing, difficulty, first mission, 1999 steps | bit-equal | below 0.001 %, 0.31 % in three pictures (C) (12 pictures) | not compared | PASS |
| Start with films, 682 steps | bit-equal | 2 of 255 at most in two of the film pictures; 1.6 % at step 480 (D) | not compared | PARTIAL |
| Sound of a mission, `Alk.AlkWOB`, 50 s | loudness over 5 s equal within 0.1 dB, over 0.1 s within 1.7 dB in 95 % of the time | | | PASS |
| Sound of the intro film | loudness over 2 s within 1.1 dB (E) | | | PARTIAL |

The input of the missions is random but fixed: walking, camera, jumps and attacks from step 300 on. "State" is the update counter, the
random generator (0x4BDF178), game state, level, time step, health, player position, camera matrix and the position of every object.
The random generator is the most sensitive sign: one more or one fewer draw anywhere changes it for good. "Draw lists" means order
and caller of the draws, primitives, shaders, about 4000 to 7600 vertex shader constants, blending, depth, stencil, alpha test,
culling, fog, viewport, and which texture is used where with its size. Contents of vertex buffers and textures are only
covered by the pictures.

## Differences and their causes

- **A, sound thread.** The game draws two random numbers when a sound starts or ends (0x466C1A, 0x467563). When that happens depends on
  its own streaming thread, which runs in real time in the original. In one run it was step 210, in another step 2564, always for
  one step. The original differs from itself in the same way. `--lockstep` has no such race any more.
- **B, leaves.** Single pixels at the edges of alpha-tested leaves. Not examined further.
- **C, mouse pointer.** Until the first mouse event the pointer is where the private X screen has it, at the top left; `xmen-native`
  puts it in the middle.
- **D, film picture.** Presumably one film picture earlier or later; films are decoded in real time in the original. **Hypothesis.**
- **E, two film voices.** The game plays two equal tracks at full level and starts them one after the other. In the recordings they were
  30.0 ms apart in the original and 16.0 ms in `xmen-native`. This gives a different comb filter and explains the small difference in
  loudness. The distance depends on the picture rate.
- **Animated materials** (scrolling, flicker) are changed on purpose: they follow real time and have their own random numbers
  (`src/game/loop.cpp`). The reference does the same with `like_native 1`; `--raw` leaves it alone.
- **Vertex shader registers c30 to c37**, y and z: the original sends uninitialised stack memory (0x4899E2). No shader reads it.
- **Fourth numbers of c31, c80, c84 and c88**: the original leaves stack memory there, the rewritten functions send 0 or other leftovers. 26 December 2026: 41
  pictures of missions 1, 3, 5, 7, 17, 19 and 21 with 15,384 draws, original against rewritten functions in software rendering. Apart from these numbers all
  draws are equal, and so is every finished picture, byte by byte. Do not compare runs that draw at different steps (`--picture-every`): the game itself then
  takes another course, also with the original functions.
- **Lights of effects.** The original compares four numbers of a light's place with those of the last step and enters the light into its sectors again when one
  differs; nobody sets the fourth, so what lay on the stack decided it, and with it the order in the lists of lights. Both versions now look at the three real
  numbers only (two patches in `src/game/guards.cpp`, 0x5BB9A3 and 0x5BB9D9), because any rewritten function changes what lies on the stack.
- **Alpha test.** `xmen-native` rounds alpha to 8 bits before the test, Wine does not. No visible effect was found.

Three differences were faults of the reference, not of `xmen-native`: Wine's own C runtime, resting particles that Wine
does not draw, and black objects on llvmpipe. They are described in [reference-baseline.md](reference-baseline.md).

## Limits

- One mission per character, 100 seconds each. Boss fights, Danger Room, and saving during a mission are not covered.
- Windows itself was not available. "Original" always means the original program on Wine.
- The pictures above were made with the software renderer. A `shot` in lockstep is step-exact on the graphics card too: two runs of
  the Wolverine mission on a GTX 1080 Ti gave bit-equal pictures at eight steps. Against the original, the largest share of pixels that
  differ by more than 16 of 255 was 0.007 % for Wolverine, 0.010 % for Nightcrawler (9 pictures each) and 0.31 % in the menus (C).
- The Vulkan renderer and Enhanced mode were not compared here.
- The sound recordings are single runs on a loaded machine (load average about 90).

## Words that are read before they are set

The original takes memory from its engine's heap and pools and reads these words before anything set them, so what the last user left
there decides. Both versions now set them when the object is made (ours in the constructor, the original's in `src/game/leftovers.cpp`).
The values are what the original usually finds, sampled in 24 missions and 24 restarts without any change.

| Word | We set | What the original mostly finds |
|---|---|---|
| `sounds::Bus::level` | `FLT_MIN` | a stale pointer, about 1e-36, in 4,800 of 4,800 |
| low two bits of the form of a material's rows (chunk `MTLT`, `zge::read_material_rows`) | 0 | not sampled; no mission reads such a chunk |
| `menus::MessageDisplay::input_pause` | 115 | 115 in 71 of 72 |
| `world::AIDefinition::looks_around` | 1 | not 0 in 85 % of later uses, 50 % of first uses |
| `world::IdleAction::limited`, `time` | 1, 0 | not 0 in 99 %, the time run out: the action ends at once |
| `world::MoveToPointAction::to`, `world::PatrolAction::at_before` | kept from the pool element's last owner, 0 in a new one | the last owner's value |
| `world::Mobile` flying sound, +0x60..0x6b | 0 | 0 or about 0 in most |
| `heroes::IceBeam::last_ice` | 0 | 0 or junk; both mean "far away" |
| Iceman's frozen pose, rotation keys | 0 | 0 in 18 of 21 |
| hero's `flags_504` | 0 | bit 0x10 clear in 71 % |
| Iceman's ice trail, the piece before the first one (`heroes::IceTrail::is_held`) | the last piece of the ring | whatever block lies in front of the ring: "held" in missions 12, 13 and 23, "loose" in 02, 11, 21 and 22 |
| Wolverine's last victim (`heroes::Wolverine::hit`, `WolverineCommands::strike`) | its serial number | its address; a new enemy in the memory of a dead one counted as the same: no fury for the hit, another blow |
| direction of Storm's lightning (on the stack, `heroes::StormLightning::hurt`) | 0, so the lightning takes its spare direction | nearly 0 in 16 of 23, straight down in 5, another in 2 |
| the two places of a scene's advance to an event of an animation (on the stack, `heroes::ActionEvent::fire_advance`), where the place or the actor gives none | 0 | not sampled: no file of the game was seen to use it in a mission |
| the place of an object that follows another (on the stack, `heroes::follow_locator`): the fourth number, and the rest when the other one gives no place | 0 | not sampled: never run in the 24 missions |
| the fourth numbers of the box of the menus' level (on the stack, `heroes::GameCamera::show_menu`) | 0 | not sampled |
| FuryMode's picture (on the stack, `heroes::FuryPicture::follow`): the place when the animation turns nothing and the object gives none, and the fourth number of the place of a new picture (`heroes::shoot_fury_picture`) | 0 | not sampled: never run in the 24 missions |

With `XMN_ENGINE_HEAP_FILL` 00, ff, 41 and unset, each of the 24 missions and 24 restart courses has one course, the same in the
original and native.

Words of the stack that are read before they are set, found by filling the stack of the original alone (`XMN_STACK_FILL`, all missions
and restarts). Open:

- Havok, two stack words (functions 0x704950 and 0x73c410; missions 08 and 15). Goes away with Jolt.
- Under `Entity::get_scene_object` (0x4127a0), 36 to 40 bytes below its entry (mission 17, fill 41). The reading instruction is not found.
- Restart course of mission 18, as it was before its script changed, near step 630,000. Not narrowed.

The blow direction of Nightcrawler's attack (`heroes::NightcrawlerCommands::attack_step`, 0x58e690) is read from the stack of the call
before (first read at 0x58b3a1); the rewritten function hands it on (`take_blow_direction`).

Two such words are seen only in the picture. No comparison of calls finds them, because both versions read the same leftover there; since
31 December 2026 they are defined in both versions:
- **Angle of flames**: `zge::start_plain` (0x4445b0), `start_in_a_row`, `heroes::place_particle` (0x5ba970) and 0x5ba860 hand on a birth record without
  its angle. In the real program it stood at 0x5265 to 0x5268, 0x4e00 or 0xbeda, by chance; now it is 0.
- **First form of a bolt of lightning**: `heroes::LightningStrip::create` (0x5a3e60) chooses the steps by flags that it sets only afterwards. In a new
  chunk of the pool they are 0 now.

With both, missions 02 to 06, 08, 10, 13, 24, 25 and others give equal pictures, point by point (`.local` script `pictures_modes.sh`: original against
rewritten functions, two steps for each mission).

## Seen on a real graphics card, 28 December 2026
GeForce GTX 1080 Ti, OpenGL, Classic, 640x480, original against rewritten functions, one or two pictures of each of the missions 1 to 24 (steps 600 and 1800): 41 of 48 are equal
in every value and point. Five could not be compared (the two runs wrote pictures of different steps), one shows the flames above. In mission 2 seven
draws of figures counted as 2D in ours: the test looked for the matrix in c10 to c13 only, and shaders for figures with sets of bones have it in c5 to c8
(repaired on 31 December; Enhanced left these figures out of its intermediate pictures and of the smoothing of edges). Not tried: Vulkan, enhanced graphics, sound.

## Kept different on purpose
- With `XMN_IMAGE=own`, the window that changes the keys draws its own letters: the original's picture of them lies inside the program. Ours is drawn from the
  game's `Fonts/Arial_16` into the original's places and widths, so no text moves; the letters look a little different (another size stretched to fit, and
  accented letters are a letter with a mark). Not compared as pictures.
- `Speech::speak`, when all 256 speeches are in use: the original leaves an object of its stack in the list of free ones. Ours takes it out. No recorded course gets there.
- `renew_drawable` leaves out the instruction `wbinvd`, which no Windows program may execute.
