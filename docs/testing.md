# Testing

No check may open a window on your desktop or play sound. Results are PASS, FAIL, PARTIAL, BLOCKED or NOT TESTED.

| Check | Needs | Command |
|---|---|---|
| Automated tests | nothing | `scripts/build.sh`, or `ctest --preset linux-release` |
| Static analysis | clang-tidy | `scripts/analyse.sh` |
| Self-test | nothing; more with the game | `xmen-native --self-test`, `--self-test-json FILE` |
| Test scripts | the game | `xmen-native --headless --script FILE --output-dir DIR` |
| Recorded input | the game | `--record-input FILE`, `--play-input FILE`, `--state-log FILE`, `--sound-log FILE` |
| Real window and mouse | the game, KWin | `scripts/headless.sh --size 1600x1000 -- scripts/tests/window.sh BUILD_DIR GAME_DIR`, `scripts/tests/real-input.sh` |
| Keys, mouse and controller together | the game, KWin | `scripts/headless.sh --size 1280x960 scripts/tests/rebind.sh BUILD_DIR GAME_DIR SAVES OUTPUT_DIR` |
| Speed | the game | `--benchmark [SECONDS]`, `--benchmark-all-missions` |
| Comparison with the original | the game, Wine | `scripts/reference/run.sh`, then `scripts/compare-shots.py` |
| Clean system | bubblewrap, podman or docker | `packaging/smoke-test.sh IMAGE` |

Set `XMN_GAME_DIR` to the folder of your copy for the automated tests that can use it. They are skipped without it.

## Graphics

Tests use Mesa's software drivers (`LIBGL_ALWAYS_SOFTWARE=1`, lavapipe). They prove what is drawn, not how fast. Programs that
open a real graphics card go through `scripts/gpu.sh`, one at a time.

`scripts/headless.sh` opens an invisible desktop (KWin with a virtual output) with its own D-Bus session and no sound device, and runs
any program in it:

```sh
scripts/headless.sh --size 2560x1440 --scale 1.5 --shot-after 5:/tmp/window.png -- xmen-native --game-dir DIR
```

`--headless` of xmen-native is something else: no window at all.

The test scripts keep logs and shader caches below `.local/headless` or with their results, not in the folders of the player, unless
`XDG_STATE_HOME` and `XDG_CACHE_HOME` are set. With `--output-dir` the log of the game is `DIR/xmen-native.log`. If you start
`xmen-native` by hand for a test, use one of the two.

## Test scripts

`src/app/script.h` lists the commands. A script waits for states and simulation steps, never for seconds, so a slow computer does not
change its result. A mistake in a script is reported before the game starts. `scripts/tests/menu.txt` and `level.txt` are examples.

```sh
xmen-native --headless --no-movies --level Statue.StatueB --window-size=1280x720 \
    --game-dir DIR --config-dir /tmp/c --data-dir /tmp/d --script scripts/tests/level.txt --output-dir /tmp/shots
```

Exit status: 0 the script ran to its end, 1 it failed or the game crashed, 2 wrong options or script.

| Option | Use |
|---|---|
| `--lockstep` | The clock moves only with the steps, so equal input gives equal runs, whatever the computer. No sound |
| `--no-pictures` | With `--headless`: no graphics device at all. `shot`, `window`, `dump` and `wait_stable` fail |
| `--picture-every N` | With `--lockstep`: one picture after N steps. Faster, but the game draws random numbers for its pictures, so the run is another one. The pause menu reads its keys while a picture is drawn and misses short presses then: draw every picture for menus |

In lockstep the game is held while the script works. A `shot` then shows the last finished step, the one that `state` describes, on
every driver, and takes no step. Without `--lockstep` it shows the picture that comes next.

`XMN_SHADERS=own` makes the shaders from our own steps (`src/zge/shader_steps.h`) instead of the texts in the user's program; `exe`, the
default, takes the texts. `xmn_zge_tests --gtest_filter=ShaderSteps.*` compares the two (needs `XMN_GAME_DIR`).

`auto` orders let the autopilot play, see [campaign-testing.md](campaign-testing.md). They need `--lockstep`, and no option of a normal
start leads to them. `XMN_STATE_TRACE` and `XMN_STATE_DUMP` ([parity.md](parity.md)) are likewise read in lockstep only.

## Recorded input

A recording is text: the number of the simulation step, then what the game got in it. While recording, input waits for the next step
(at most 33 ms), so that playback gives it at the same moment. During playback the keyboard and mouse are ignored. With `--lockstep`
the clock of the game moves only with its steps; then two runs of one recording must give equal `--state-log` files.

## Speed

The simulation runs at a fixed 30.3 steps a second. `steps_per_second` must stay there at every picture rate; a different value is a
defect, not speed. The pictures in between repeat the last step unless frame interpolation is on. Measure with a closed browser and
`--vsync off`; numbers from a software driver mean nothing.

## Sanitizers

```sh
scripts/build.sh --preset linux-asan        # also linux-ubsan
scripts/build.sh --preset linux-tsan -- -DXMN_MODULES="core;formats;installer;audio"
```

Sanitizers check our code only, not the original program. The AddressSanitizer runs without its search for leaks: LLVM inside Mesa keeps memory, and
the tests keep Direct3D objects as the game does. It also runs without `detect_stack_use_after_return`, whose helper needs the thread's own
storage, which is not there yet when 32-bit code writes to a watched page. ThreadSanitizer cannot follow 32-bit
code: the modules `runtime`, `win32` and all that build on them crash at the first call into it. `tests/tsan.supp` silences Mesa and LLVM,
which were built without it; the tests of `render` pass with it when given time, those of `gpu` and `shader` take hours.
