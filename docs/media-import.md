# Importing the game

`src/installer` copies the game from what the user owns into a folder of xmen-native. It never writes to the original, runs
nothing from it and downloads nothing. The launcher and the command line use the same code.

## What can be imported

| Medium | How it is read | Checked with |
|---|---|---|
| Folder of an installed or extracted game | Directly | The real game, synthetic tests |
| ZIP, 7z, RAR, CAB, also in parts (`.part1.rar`, `.r00`, `.001`) | libarchive, straight into the new folder | The user's 2.7 GB ZIP; synthetic ZIP, 7z, `.001`. RAR and CAB: only listing, with files of other games |
| ISO 9660 and Joliet images under any name, raw images (2352, 2336, 2448 bytes per sector), BIN/CUE | Own reader | Synthetic |
| InstallShield 6 to 16 setups (`data1.hdr`, `dataN.cab`) | Own reader, format known from unshield | Synthetic; the real discs of this game were not available |
| Several discs (four CDs) | See below | Synthetic |
| Disc in a drive, or mounted | Block device or folder | Folder only |
| Inno Setup and GOG installers | The program `innoextract` | Its list of a real GOG installer of another game; a stand-in in the tests |
| Discs or a setup inside an archive, an archive in an archive | Unpacked to a temporary folder first | Synthetic |

Not readable: discs with only a UDF file system, Windows Installer (`.msi`) packages, setup programs of other makers. For those
the message says to install the game in Windows or Wine and to choose the folder.

**Several discs.** Discs named alike (`X CD1.iso`, `X CD2.iso`; `Disc 1`, `Disc 2`) are found together. Otherwise the import
asks for the disc that has the next needed file, and names that file. Cabinets are read in their order, so every disc is needed
once, also when all of them go through the same drive.

**What is copied.** Everything of the known game, and other files in its data folders (own levels, other languages). Of programs
only `Xmen.exe` and `msvcr71.dll`; tools, trainers and scripts that somebody added stay out.

## Versions of the program

Recognised by the SHA-256 of `Xmen.exe`:

| SHA-256 | Label | Started |
|---|---|---|
| `444ddaa60ee7…` | Modified by third parties. The one in the installation this project was made with | Yes |
| `42c9bc56bc42…` | Another modification. Same section layout, differs in 3,889 bytes in the headers, import data and `.rdata` | Yes, NOT TESTED |
| Any other with the same headers | Unverified: same entry point (`0x775ba8`), base, image size and all eight sections | Yes, may fail |
| Any other | Foreign, for example wrapped by copy protection | No |

No unmodified program was available. The importer says "modified by third parties" and uses the file as the user supplied it. It
removes no protection.

`known_files.inc` holds name, size and SHA-256 of the 5,367 files of the known installation. It is a sorted constant table with
a binary search, so it costs no start-up time. Files that differ from it are reported as "another edition", not as damage.

## Where things go

| Path | Content |
|---|---|
| `<data>/installations/xmen`, `xmen-2`, … | An imported game and its `manifest.json` (hash of every file as imported) |
| `<data>/installations.json` | Other destination folders, and installations used in place |
| `<state>/logs/import-<time>.log` | One log for each import, repair or move |

`<data>` is `$XDG_DATA_HOME/xmen-native`. Portable: a folder `xmen-native-data` beside the AppImage or the program holds data,
settings, cache and logs. `--data-dir` and `--config-dir` win over both.

An import is written to `xmen.staging-<random>` next to its destination, flushed to the disk and renamed into place, so there is
never a half-imported game. A cancelled import cleans up at once, a killed one at the next start. An import that replaces another
one (`--replace`) swaps the two folders in one step and keeps files the player added.

## Safety

Media are untrusted. Names with `..`, absolute paths, drive letters or control characters end the import. Links are skipped,
in archives always and in folders when they lead outside. Sizes and counts are bounded and must match the list. The tests damage
headers and directories at random and require a clean error.

## Command line

`xmen-native` and scripts share these (`src/installer/cli.h` has the exit codes):

```
--inspect-media PATH            what it is, without writing anything
--import-media PATH [--disc PATH]... [--game-dir PARENT] [--replace]
--validate-assets               presence, size, program (0.1 s)
--verify-installation           SHA-256 of every file (2 s here)
--repair-installation [PATH]    restores bad files only; default: the medium of the import
--move-installation PARENT
--list-installations            also those in Steam, Wine, Lutris, Bottles and Heroic
--import-saves PATH, --export-saves ZIP, --backup-saves, --list-saves
--install-mod PATH, --list-mods
```

## Measured with the real ZIP

| Step | Result |
|---|---|
| `--inspect-media` | 0.15 s, recognised, nothing missing |
| `--import-media` | 17 s, on the busy machine 42 s; 5,367 files, identical to the extracted game except for empty folders, which are not made |
| `--verify-installation` | 1.9 s, no problem |
| `--move-installation` | Every file compared on the way, settings follow |
| One file changed, one cut short, one deleted, then repair | All three found; repair 2.7 s; verification clean again |
