# Known issues

[docs/progress.md](docs/progress.md) lists what has been tested.

## Open faults
- **The missions have not been won in a row by one profile.** Each of the 28 has been won, from the save of the one before. The scripts of the autopilot fit one
  exact course: started 7 or 20 steps later they win 21 and 22 of 28.
- **A graphics card fault of 24 December 2026 is fixed.** Temporal smoothing together with MSAA mixed two sample counts and could stop the driver
  (NVIDIA, Vulkan). Release 0.1.0 then ran 97 seconds on the same card (GTX 1080 Ti) with the same settings, menu and first mission, without a fault.
  Longer play with these settings, other missions and other cards have not been tested.
- **Quitting a level that was started with `--level` leads to a list of levels, not to the main menu.** It is a leftover of the
  developers. Its entry `Fes` crashed the program and now opens the list again. A normal start does not get there.
- **The first picture after an update can take seconds.** Shaders are compiled then and kept for later starts.
- **Moving characters have rougher edges in Ultra.** Temporal smoothing leaves them out, because it smeared them.

## Limits
- If the very first save of a new installation is cut off by a crash, there is no older one to fall back on. A loss of power while
  saving was not tested.
- The original program still runs inside this one, so an x86-64 processor and a kernel that allows 32-bit code segments
  (`CONFIG_MODIFY_LDT_SYSCALL`) are needed.
- The supplied `Xmen.exe` was already changed by third parties. It is the only version tested; a second known one is accepted but
  was never started. No unchanged original was available.
- The shape of the window and the angle of view change small things in the simulation, as in the original: the game leaves out
  some work for what is not visible. Recordings repeat only with the same settings. The option for a larger draw distance,
  part of the presets from Low to Cinematic, does the same.
- With a controller connected, the game uses its table for Xbox 360 controllers. Nightcrawler's quick teleport then has no mouse
  button by default.
- `reduced_flashing` slows the missile warning only; the grey flash after a hit remains.
- Ray tracing needs Vulkan ray queries. Without them the next simpler effect is used.
- Reflections appear only on surfaces that the artists marked as shiny.

## Not tested
- AMD and Intel graphics, Steam Deck, HDR screens, surround sound, real game controllers
- Real discs, InstallShield installers, sets of several discs
- Loading a save made here in the original program
- Windows wider than 21:9
- Languages other than English
- Distributions other than Arch and Ubuntu 24.04
