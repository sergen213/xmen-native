# Campaign tests

The autopilot plays missions with a pad, as a player would, and shows that they can be completed by their own goals. It reads the
level's state and never writes to it. Runs need no GPU, no sound and no window.

| Part | Where |
|---|---|
| What the game's memory says about the level | `src/game/world.h` |
| Orders, waits, menus' hints, walking: shared by all characters | `src/app/autopilot_core.h`, `src/app/autopilot.cpp` |
| Steering and fighting of one character | `src/app/autopilot_wolverine.cpp`, `..._nightcrawler.cpp`, `..._iceman.cpp` |
| Ways over the level's walk grids | `src/app/path_grid.h` |
| Scripts and their runner | `scripts/campaign/` |

## Run
```
XMN=build/linux-release/src/app/xmen-native XMN_GAME_DIR=/path/to/X-Men \
    scripts/campaign/run.sh /tmp/run1 new-profile 01-StatueB next-mission 02-StatueA next-mission 03-AlkNCA next-mission arrive
```
`new-profile` goes from the main menu to the first mission, `next-mission` from "Mission Complete" through the upgrade, saving, map,
briefing and difficulty to the next one, and `arrive` waits until that one has begun. The last line gives the result:

| Result | Meaning |
|---|---|
| PASS | Every order was done. A mission counts as completed only if its script waits for `won` |
| PARTIAL | As PASS, but the script used `auto invincible`. It proves no mission. Exit status 3 |
| FAIL | An order was not done. `stopped.txt` in the output folder describes the level at that moment |

`XMN_SAVES=FOLDER` starts from saved games, with `continue` as the first part instead of `new-profile`. The folder is the output folder
of an earlier run, so a mission can be tried again without playing the ones before it. After the last part of a chain, give
`next-mission`: it buys, saves and starts the next one; `XMN_OPTIONS=--debug` logs every step.
`--level Alk.AlkNCA` is good for trying things out, but it skips the menus and gives other health, so it proves less.

## The whole campaign
```
XMN=... XMN_GAME_DIR=... scripts/campaign/all.sh /tmp/campaign1 [LAST]
```
plays the missions in the order of the campaign and prints one line for each: PASS or FAIL, steps, hash of the state log, hash of the
save. It stops at the first that is not PASS; the same command goes on there. LAST is the number of the last mission to play.

**Each mission runs in a process of its own**, which starts from the save that the mission before left. So the proof is a campaign with
a restart of the program between missions, not one played in one sitting. Every run goes on after the victory, over results, upgrades,
saving, map and briefing, until the next mission is loaded and could be played for 80 steps, so the change of level inside one process
is covered for every mission too.

The final proof is all 28 missions, twice, from a new profile, with one committed program and equal lines. It has not been done yet.
Hashes are comparable only between runs of one program; between programs compare that the missions are won and the saves are valid.

## Core and characters
Every script depends on the shared part, so it changes only after an agreement, and then the results below are run again. What is
special to a character is an override of `Pilot` in his own file. New orders and numeric options go into his `kVerbs` and `kNumbers`.

## Orders
Each is a line `auto ...` in a script. It needs `--lockstep`. All commands of scripts are in `src/app/script.h`.

| Order | Does |
|---|---|
| `goto X Y Z`, `goto NAME`, `goto objective` | walks or flies there; `objective` is the game's radar mark |
| `jump X Y Z` | jumps there; `run N` runs N steps first |
| `hop X Y Z` | Nightcrawler: goes to a place at any height by teleports, jumps and on foot |
| `survey` | Nightcrawler: logs the places that he can teleport to from here, each with the `yaw` and `pitch` that show it |
| `lure` | Nightcrawler: wakes seeker drones and lets them blow up beside the Sentinel |
| `blast NAME` | Nightcrawler: lets them blow up beside an object, until it is destroyed; `within M` is how far from it he waits for them |
| `teleport X Y Z` | Nightcrawler: turns the camera until the game offers a target within `within` metres of the place |
| `look X Y Z` | turns the camera |
| `use NAME` | goes to a button and presses it |
| `destroy NAME` | attacks one object |
| `fight` | attacks enemies until none is left, or until the condition |
| `heal` | Wolverine and Nightcrawler: heals while standing still |
| `play` | fights, and follows the radar marks when there is nobody to fight. Needs `until` |
| `wait` | waits. Needs `until` |
| `dump FILE` | writes everything that is known about the level |
| `invincible` | the character cannot die from here on; the run is PARTIAL |

| Option | Meaning |
|---|---|
| `within M`, `radius M` | how close is close enough; how far away enemies matter |
| `steps N` | the most that the order may take (1800, a minute); after that the run fails |
| `with XXY` | buttons of the attack, `.` is a pause |
| `leap M`, `hunt M` | Nightcrawler: teleports to enemies up to M metres away; hops after those up to M metres away |
| `yaw N`, `pitch N` | Nightcrawler `teleport`: where to look beside the place, in hundredths of a radian; `survey` and every teleport log them |
| `air N` | Nightcrawler `teleport`: N steps of run-up towards the place, a jump, and the teleport in the air |
| `retreat P` | Nightcrawler: below P percent of health he teleports away from all enemies, heals until well and goes on with the order; `heal` with it gets away again when somebody comes. With it he also jumps down from a perch only onto floor |
| `unbroken` | `use`: when a blow broke the work off he begins anew, and with `until` also while the condition does not hold; with `fighting` he first beats whoever stands close |
| `fuse N` | Nightcrawler `lure`, `blast`: he leaves a drone that has stood still for N steps (25) |
| `guard P` | Wolverine: blocks below P percent of health (70) |
| `fighting` | deals with enemies on the way |
| `until C` | `won`, `step N`, `active NAME`, `complete NAME`, `dead NAME`, `alive NAME`, `state S`, `health N`, `enemies N`. Several may be given; the first one ends the order |

## Write a script for a mission
1. Read the level's logic in the game's own files: the director file of the level names triggers, buttons, waves and goals, and the
   order in which they start each other. A script may name them, but it must not contain text of those files.
2. Start the level with `--level` and `auto dump FILE`. The file lists goals, marks and all objects with positions.
3. Go on one order at a time. After a failure, `stopped.txt` and `--debug` say where the character was and what he tried.
4. End with `auto wait until won`. The core state `failed` follows a victory too, so it proves nothing.
5. Run it after `new-profile` or from a saved game, on the difficulty the game proposes (Hero), then twice more, and compare the logs.

What helped so far:
- y points down. Positions are metres.
- A door may open some seconds after its button; wait before walking.
- Grids cover floors only. For pipes, ledges, boards and corridors without a grid, give the places in between.
- Nightcrawler jumps about 7 m far and 3 m high, and teleports up to 20 m. Iceman climbs and dives at 45 degrees at most.
- Blocking all the time stops some lessons from counting hits.
- Hints that stop the game are answered on the way, unless the order waits for `state message`.

## Repeatable runs
In `--lockstep` the clock moves only with the steps, and the game's own threads (sound, saves, loading picture) take turns with the
main thread. Before that, two runs differed after some thousand steps, because the threads got further when the machine was less busy.
`state.log` has one line for each step with state, level, character, health, position and the game's random number; two equal scripts
must give equal files. `--picture-every N` changes how often the game draws, and with it the random numbers and the course of a fight:
with 8, `01-StatueB` stopped at step 7,523 without a way to the next place. The scripts are proven only with a picture after each step.

## Results
A change to a character's tactics changes the course of his missions and their logs, but should not change whether they are won or what
is saved; after one, play his missions again.

| Mission | Script | Result |
|---|---|---|
| Statue.StatueB | `01-StatueB` | completed |
| Statue.StatueA | `02-StatueA` | completed |
| Alk.AlkNCA | `03-AlkNCA` | completed, and Alk.AlkNCE starts after it |
| Alk.AlkNCE | `04-AlkNCE` | completed from the save after 03, twice with equal logs; Alk.AlkNCC and Alk.AlkWOB start after it |

The first three in one run from a new profile on Hero, without `invincible`, twice with equal logs. The other missions are NOT TESTED.

## The map's branches
After 04-AlkNCE the map stands on 09-AlkNCC, and 05-AlkWOB is to its left; both can be played at once. That mission also gives two
mutation points, so its menus need one more key: `next-mission-2`, or `next-mission-2-left` for the branch to the left. From a save,
`continue` and `continue-left` do the same.

## Limits
- A script is proven for one course of events. A change to the simulation, or to the order of its random numbers, can make it fail.
- The runs draw no pictures, so they say nothing about how a mission looks.
- They do not cover films (`--no-movies`), keyboard and mouse, or other difficulties.
- `World` has no hint texts, checkpoints, or special lists for pickups and doors; these appear in `things` with their class and place.
- The menu parts count steps, so they depend on `--no-movies` and on the picture size of `run.sh`.

## Addresses
Found in the program that `AGENTS.md` names by its checksum, and used by the runs above.

| What | Where |
|---|---|
| level `L` | [[0x822e40] + 0xc] |
| objects by class | [`L` + 0x38]: list of (class, list of (name, object, serial)); in a list the items are at +0, their number at +8 |
| object | name hash +0xc, serial +0x10; position by virtual function +0x34, matrix by +0x38 |
| radar marks | 0x8ddbb8, their number at 0x8dddb8; kinds: 1 enemy, 2 aimed at, 3 mission object or button, 5 friend |
| character of the computer | team +0x514, definition +0x4d0, task [[+0x4e4] + 4] |
| Wolverine | fury +0xf30 (0 to 100), active +0xf34, "can heal" 0x5db6d0 |
| Nightcrawler | list of teleport targets +0xf74; its current target +0x20, the place of that +0xc0 |
| goals | [0x8cad90]; hash 0x4250e05 complete, 0x4588ea5 active |
| invincibility of the original | 0x8d7680 |
| random numbers | 0x4bdf178 |
