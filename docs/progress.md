# Progress

State of 31 December 2026. **The original `Xmen.exe` is still loaded and parts of it still run**, above all its physics (Havok). What is left:
[port-status.md](port-status.md).

PASS: done and checked as described. PARTIAL: part of it. NOT TESTED: exists, nobody has checked it. OPEN: not finished.
All hardware results are from one computer: GTX 1080 Ti, driver 580.196.11, shared with other jobs.

## The program

| Area | State | Evidence |
|---|---|---|
| Original program runs without Wine | PASS | All 28 missions and 3 danger rooms start and run on Vulkan or OpenGL for about 300 steps (smoke run, every level on one of the two) |
| Same behaviour as the original | PASS for the first mission of each character | Player, camera, health and all objects bit-equal to Wine for 2999 steps; [parity.md](parity.md) |
| Picture, Classic | PASS there | At most 0.13 % of pixels differ by more than 16/255 in those runs, on software OpenGL |
| Speed of the game at any picture rate | PASS | 30.23 to 30.30 steps per second at 30, 60, 90, 120, 144, 165 and 240 pictures per second and without a limit (681 per second over 40 s) |
| Films | PARTIAL | Decoders of our own: all 43 decode; pictures differ by 0.12 of 255 on average, 8 at most; the sound of the intro equals an independent decoder. Never seen or heard on a real device |
| Random input without a crash | PASS | 42 runs of 1200 inputs, all levels and the menu; without pictures and films |
| Sound | PARTIAL | Loudness of one mission within 0.1 dB of the original, intro film within 1.1 dB; never judged by ear on a real device |
| Menus, new profile, saving | PASS | Bit-equal run from the menu into the first mission |
| Saves survive a crash | PASS | The program was killed before each of the 19 file operations of a save: always the complete old or new save. Loss of power NOT TESTED |
| Window shapes 4:3, 5:4, 16:9, 21:9 | PASS | Looked at on software OpenGL. 32:9 NOT TESTED in the game |
| Keyboard, mouse | PASS | Real events in a private desktop, Wayland and X11 |
| Game controllers | PARTIAL | Virtual controllers only, no real one |
| Enhanced picture | PARTIAL | High and Ultra ran 10 minutes each on the card, in 6 parts of 105 s in 6 missions, without a driver fault or growing memory. Two kinds of flicker were found there and fixed; the fix for smoke has not run on the card yet |
| Ray tracing | PARTIAL | Works on a software driver; NOT TESTED on hardware, the card has no ray queries |
| HDR | PARTIAL | A real HDR10 window worked in a private desktop on a software driver. An HDR screen and a window in scRGB NOT TESTED |

## Campaign
A mission is won through its own goals with controller input from the autopilot, without the engine's test switches, on the
difficulty Hero, from the save that the missions before it left. The final proof is the whole campaign, twice, on one frozen
build, with a restart of the program between missions ([campaign-testing.md](campaign-testing.md)). **It has not been run yet.**

| Missions | State |
|---|---|
| 1 to 24 | PASS. Won one after the other from a new profile; repeated on clean builds of committed code with equal logs and saves. The game's own save marks them as completed |
| 25 to 28 | PASS on their own branch: won in a row from the save after 24, twice, with equal logs, up to the credits. Not yet repeated on the joint program; the scripts of 25 and 27 fit only this exact course |

Of the three danger rooms, A was finished from the real save after mission 10, and E from a rehearsal save; neither within the time for
the extra credit. C was tried twice and lost.

In one sitting, without a restart, 1 to 4 were won twice with equal logs. Later missions fit only the course after a restart.

## Tools

| Area | State | Evidence |
|---|---|---|
| Import | PASS for ZIP and folders | The supplied 2.7 GB ZIP: import, verify, damage, repair. Discs, InstallShield and several discs only with made-up media |
| Launcher | PASS | Pages looked at in three languages |
| Editor | PASS | 156 of 156 level files and 295 model files open; a changed value and texture work in the game |
| AppImage | PARTIAL | A build with the editor (741dcbe) passed import, play and the editor in a clean Ubuntu 24.04. The final one is not built yet |
| Tests | PASS | 420 of 422 on software drivers; 2 skipped (Turkish locale, real installer media) |

## Next
1. Havok out: win the missions on our own physics (`XMN_PHYSICS=own`), then make it the default ([physics.md](physics.md)).
2. The last 108 functions of the world part, among them the objects ChaseDestructible and TriggerWater ([port-status.md](port-status.md)).
3. The program's data in our sources: engine, world and heroes are left ([port-guide.md](port-guide.md), "Start values"). Then `XMN_IMAGE=own`, which opens no
   program file of the original, can start a mission; today it cannot.
4. Our shaders (`XMN_SHADERS=own`) as default; then loader, 32-bit segment and comparison leave the normal build, and the installer needs no `Xmen.exe`.
