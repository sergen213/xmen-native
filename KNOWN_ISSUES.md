# Known issues

[docs/progress.md](docs/progress.md) lists what has been tested.

## Open faults
- **Quitting a level that was started with `--level` leads to a list of levels, not to the main menu.** It is a leftover of the
  developers. Its entry `Fes` crashed the program and now opens the list again. A normal start does not get there.
- **A crash on quitting right after a save** was seen once in a test (`0x47f0f5`) and could not be repeated in nine attempts. Saves
  are meant to be replaced only when completely written; whether that holds for a crash at any moment is being tested.
- **Two builds can play the same input differently.** Seen once, after 38,937 equal steps. One build always repeats itself. The cause
  is not known; recordings are therefore only reliable with the build that made them.
- **The first picture after an update can take seconds.** Shaders are compiled then and kept for later starts.
- **Moving characters have rougher edges in Ultra.** Temporal smoothing leaves them out, because it smeared them.

## Limits
- The original program still runs inside this one, so an x86-64 processor and a kernel that allows 32-bit code segments
  (`CONFIG_MODIFY_LDT_SYSCALL`) are needed.
- The supplied `Xmen.exe` was already changed by third parties. It is the only version tested; a second known one is accepted but
  was never started. No unchanged original was available.
- The shape of the window and the angle of view change small things in the simulation, as in the original: the game leaves out
  some work for what is not visible. Recordings repeat only with the same settings.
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
