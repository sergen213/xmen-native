# Progress

State of 24 December 2026, 17:30. **The original `Xmen.exe` still runs**; the rewrite as native source has not begun
([architecture-decisions.md](architecture-decisions.md), decision 5).

PASS: done and checked as described. PARTIAL: part of it. NOT TESTED: exists, nobody has checked it. OPEN: not finished.
All hardware results are from one computer: GTX 1080 Ti, driver 580.196.11, shared with other jobs.

## The program

| Area | State | Evidence |
|---|---|---|
| Original program runs without Wine | PASS | All 28 missions and 3 danger rooms start and run on Vulkan or OpenGL for about 300 steps (smoke run, every level on one of the two) |
| Same behaviour as the original | PASS for the first mission of each character | Player, camera, health and all objects bit-equal to Wine for 2999 steps; [parity.md](parity.md) |
| Picture, Classic | PASS there | At most 0.13 % of pixels differ by more than 16/255 in those runs, on software OpenGL |
| Speed of the game at any picture rate | PASS | 30.23 to 30.30 steps per second at 30, 60, 90, 120, 144, 165 and 240 pictures per second and without a limit (681 per second over 40 s) |
| Films | PARTIAL | They play; one compared picture was probably one film picture early or late |
| Sound | PARTIAL | Loudness of one mission within 0.1 dB of the original, intro film within 1.1 dB; never judged by ear on a real device |
| Menus, new profile, saving | PASS | Bit-equal run from the menu into the first mission |
| Window shapes 4:3, 5:4, 16:9, 21:9 | PASS | Looked at on software OpenGL. 32:9 NOT TESTED in the game |
| Keyboard, mouse | PASS | Real events in a private desktop, Wayland and X11 |
| Game controllers | PARTIAL | Virtual controllers only, no real one |
| Enhanced picture | PASS on Vulkan, short runs | Up to the preset Ultra on the card, about 15 s each; long runs OPEN |
| Ray tracing | PARTIAL | Works on a software driver; NOT TESTED on hardware, the card has no ray queries |
| HDR | OPEN | Being built; no HDR screen here |

## Campaign
A mission counts only when it was won through its own goals with controller input, without the engine's test switches, twice with
the same result, and from the save that the missions before it left.

| Missions | State |
|---|---|
| 1, 2, 3 | PASS, in one run from a new profile on Hero |
| 4 to 28 | OPEN. Several have been won when started on their own, which does not count yet |

## Tools

| Area | State | Evidence |
|---|---|---|
| Import | PASS for ZIP and folders | The supplied 2.7 GB ZIP: import, verify, damage, repair. Discs, InstallShield and several discs only with made-up media |
| Launcher | PASS | Pages looked at in three languages |
| Editor | PASS | 156 of 156 level files and 295 model files open; a changed value and texture work in the game |
| AppImage | PARTIAL | An older build passed in a clean Ubuntu 24.04. The editor is not in it yet |
| Tests | PASS | 383 of 386, 2 skipped, and 1 whose expectation was out of date and has been corrected |

## Next
1. Win missions 4 to 28 in order.
2. Long runs of the enhanced presets; a long run with random input after the fix for the crash described in
   [KNOWN_ISSUES.md](../KNOWN_ISSUES.md).
3. Final AppImage with the editor.
4. Then the rewrite as native source.
