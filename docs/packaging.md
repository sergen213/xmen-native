# Packaging

```sh
packaging/build-in-container.sh                                   # the AppImage to hand out
packaging/smoke-test.sh dist/xmen-native-linux-x86_64-*.AppImage  # in a clean system
cd build/linux-release && cpack                                   # portable archive, .tar.xz and .sha256
```

| In `packaging/` | Purpose |
|---|---|
| `build-appimage.sh` | AppImage from this machine's libraries, for this machine |
| `build-in-container.sh` | the same inside Ubuntu 24.04, for everybody |
| `smoke-test.sh` | starts an AppImage in a clean Ubuntu 24.04 or openSUSE Leap 15.6; with `--media` also import and game |
| `content_gate.py` | refuses game files and anything unexpected |
| `check_repository.py` | the same for files tracked by Git, and decompiler output |
| `bundle_runtime.py` | copies libraries, Qt plugins and their licence texts |
| `collect_sources.py` | packs and checks the source code of the bundled LGPL components |
| `PKGBUILD` | package for Arch Linux from a release tag |

The version in the file name is that of CMake on a release tag, otherwise `<version>-dev.<commit>`, with `-dirty` for uncommitted
changes. The same commit gives the same file times in the image.

## What is where

| Program | AppImage | Portable archive, `cmake --install` | What it is |
|---|---|---|---|
| `xmen-native` | yes | yes | the game |
| `xmen-launcher` | yes | yes | import, settings, saves, mods |
| `xmen-editor` | yes, with `--editor` | yes | [editor for levels and mods](editor.md) |
| `innoextract` | yes | no | reads GOG installers for the importer; the host's own is preferred |
| `xmen-*-inspect`, `xmen-asset-info`, `xmen-config-validate` | no | yes | command-line inspectors of the game's files, for developers |

## AppImage

Contents: the programs above, SDL 3, Qt 6 with the
Wayland, xcb and offscreen platforms, libarchive in a small build of our own, OpenSSL's libcrypto, zlib and what these need, menu
entry, AppStream data, icon, licence texts and `bundled-libraries.json`.

Taken from the host: C and C++ runtime, graphics drivers and loaders, X11 and Wayland client libraries, sound, D-Bus, fontconfig
and freetype.

Without arguments, or with `--launcher`, the image starts the launcher; `--editor` starts the editor with all options behind it, for
example `--editor --list-levels`. Everything else goes to `xmen-native`. No library path is
exported to child programs.

`build-in-container.sh` uses podman, docker or bubblewrap, in this order. Bubblewrap needs no daemon and no root: the script unpacks
Ubuntu's base image below `build/container`. The first run downloads about 1 GB and takes several minutes. The build fails when a file
needs more than glibc 2.38 or the C++ runtime of GCC 14.

## Portable archive

It holds the programs without libraries: the system must have those of [building.md](building.md), and its glibc and C++ runtime must be
as new as those of the computer that made the archive.

## Content gate

It runs on the folder and again on the finished image, and stops the build when a file

- equals an original file. `original-files.sha256` holds only hashes, so CI needs no game. It covers the supplied archives, their
  contents, the executables and the guide. Files below 32 bytes are left out,
- is not on the list of expected paths, or its content does not match its type,
- has an extension of the game or of media, or is too large,
- contains a 32-bit Windows program, a Sofdec, AVI or WAV file, one of the game's containers (`ZDIR`, `ZSND`, `ZXBF`, `ZSTR`, `FORM`),
  an SQLite database, a cabinet, a disc image or disc sectors, whatever its name,
- is one of our own files and contains a sample from the originals below `.local/game` and `.local/extra`.

Originals that were changed and then compiled into a program would not be recognised. After a new original version:
`packaging/content_gate.py --write-hashes .local/game .local/extra ./*.zip ./*.pdf`.

## Releases

`appimage.yml` builds a test image for every push to `main`. `release.yml` starts only by hand, from a tag, with a typed
confirmation, and waits for approval of the `release` environment. **That environment must be created with required reviewers in the
repository settings first; without them GitHub does not ask.** It creates a draft with the image, the portable archive, the source
archive and checksums. It needs a passed CI run and `docs/release-notes/<tag>.md` without a line that starts with `DRAFT`.

Before publishing the draft, download its image and play it.

## Licences and source code

A library whose licence is not in `component-licences.json` stops the build. `SOURCES.md` in the image names the exact source packages
of the LGPL components. Publish the archive of `collect_sources.py` beside the image. Images built directly on Arch or Fedora are
refused there, because they are for local use.
