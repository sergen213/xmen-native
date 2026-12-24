# Building

No game files are needed to build or to run the tests.

```sh
scripts/install-deps.sh          # shows what is missing, then installs it; --check only reports
scripts/build.sh                 # configures, builds and tests the preset linux-release
```

`--preset NAME` chooses another preset, `--clang` uses Clang, `--no-test` skips the tests. The same by hand:

```sh
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
```

or without presets:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

| Preset | Use |
|---|---|
| `linux-release`, `linux-debug`, `linux-relwithdebinfo` | ordinary builds |
| `linux-asan`, `linux-ubsan` | sanitizers; undefined behaviour ends the program, so tests notice it |
| `linux-tsan` | thread sanitizer, for modules that run no 32-bit code |
| `linux-profile` | optimised, with frame pointers for `perf` |

| CMake option | Default | Meaning |
|---|---|---|
| `XMN_BUILD_TESTS` | on | needs GoogleTest |
| `XMN_BUILD_LAUNCHER` | on | needs Qt 6.5 |
| `XMN_WERROR` | off | warnings are errors, as in CI |
| `XMN_MODULES` | all | a list such as `"core;shader;gpu"` builds only these folders of `src` and their tests. The program itself needs all of them |

## Requirements

Linux on x86-64, CMake 3.30, Ninja, and GCC 14 or Clang 18 or newer. CMake names everything that is missing in one message.

| System | Notes |
|---|---|
| Arch, CachyOS, Fedora, Debian 13 | Everything is packaged |
| Ubuntu 24.04 | Its Qt 6.4 is too old for the launcher: `scripts/build.sh -- -DXMN_BUILD_LAUNCHER=OFF`, or everything with `packaging/build-in-container.sh`. The script installs CMake 4.4.6 and builds SDL 3.4.18 in `build/deps`, because the packages are missing or too old |

Downloads are pinned and checked by SHA-256. `scripts/build.sh` finds `build/deps` by itself; for plain CMake add
`-DCMAKE_PREFIX_PATH=$PWD/build/deps`. An ordinary build uses no network.

The dependency script was tested against stand-ins for the package managers of all three families (`packaging/tests/test_scripts.py`).
It has not installed anything on Ubuntu, Debian or Fedora yet.

## Install

```sh
cmake --install build/linux-release --prefix ~/.local     # programs, menu entry, icon, licences
```

For a file to pass on, see [packaging.md](packaging.md).
