# Compatibility of the original PC version

State of 2026-12-24. What is known about the Windows version on newer systems, and what it means for xmen-native. Nothing in the table of
reported problems was reproduced here. Test results of xmen-native itself do not belong in this file.

## Program versions in the supplied archives

| File | SHA-256 | Remark |
|---|---|---|
| `Xmen.exe` in the installation | `444ddaa60ee7` | |
| "Fixed EXE" | `444ddaa60ee7` | the same file |
| "NoCD #1" | `444ddaa60ee7` | the same file |
| "NoCD #2" | `42c9bc56bc42` | different file, same size (4,980,736 bytes) |

So there are only two programs. MyAbandonware says the "fixed" one performs better on 64-bit systems than the old one; since it is
identical to "NoCD #1", that claim can only be about "NoCD #2". No unmodified retail program is available here.

## Official patches

**None found.** Searches for a patch or version 1.1 gave only the demo and trainers
([gamepressure](http://www.gamepressure.com/download/x-men-the-official-game-demo/z42f6f)). WSGF names its tested version "Retail
Version 1". PCGamingWiki, which is only a stub for this game, lists no patch. Absence is not proven: Activision's old support pages were
not found in an archive.

## Reported problems

| Problem | Source | What it means here |
|---|---|---|
| The menu offers only 4:3 resolutions; `width` and `height` in the registry accept others | [WSGF](https://www.wsgf.org/dr/x-men-official-game) | Set both values in our registry |
| Wide pictures show more at the sides (Hor+), also in scenes drawn by the engine | WSGF | No camera change is needed for 16:9 and 21:9 |
| Status display and films are stretched on wide screens | WSGF | Needs our own correction, as an option |
| 2560x1600 fails at start with an error nobody could read; 1920x1200 works | [WSGF forum](https://www.wsgf.org/phpBB3/viewtopic.php?t=13312), 2008 | Unknown limit or a problem of that time. WSGF lists 4K as working. Test large sizes |
| Random crashes to the desktop | [MyAbandonware](https://www.myabandonware.com/game/x-men-the-official-game-ju6) | No address or cause given. Keep crash reports |
| "DirectX 9" error at start; "can't initialize Direct3D" | MyAbandonware, comments | Causes unknown. Our Direct3D must answer capability questions as a card of 2006 would |
| Runs at 165 pictures per second but looks like 30 | MyAbandonware, one comment | Hypothesis: something advances at 30 Hz. To be measured |
| 6 pictures per second | MyAbandonware, one comment | Unknown cause |
| Does not start with Proton | MyAbandonware, one comment | No details |
| 3D sounds come from random directions | [PCGamingWiki](https://www.pcgamingwiki.com/wiki/X-Men:_The_Official_Game) | See below |

On the Xbox version, the emulator xemu shows [wrong shadows](https://xemu.app/titles/41560046). That is a hint that shadows use an unusual
method, not a problem of the PC version.

## Resolution and field of view

- Registry: `HKCU\Software\Activision\X-Men The Official Game\Profile<n>`, values `height` and `width`. Confirmed: function
  `0x61f000` builds `Profile%d\height` and `\width`, and also `useAntiAliasing`, `useShadow` and `MouseSensitivity`.
- Field of view: 21 values in `assets/Tuning.xml`. Confirmed: 20 are called `FOV`, 57 to 75 degrees; the first is
  `BossCamExtraFOV`, 15 with a maximum of 45, so it is an addition to the angle, not an angle to raise like the others.
- **Open**: `Tuning.xbf` lies beside `Tuning.xml`. The guides change only the XML file and report success, so the game seems to
  prefer it. Check that before relying on it.
- For us: change the value in memory. The user's files stay untouched.
- The PS2 version has [16:9 patches](https://github.com/PCSX2/pcsx2_patches/blob/main/patches/SLUS-21107_AEFCA55C.pnach) for
  PCSX2. Their addresses are useless for the PC version.

## Sound

- PCGamingWiki reports "extremely glitchy 3D positional audio calls that play in random directions" and up to 7.0 output with
  DirectSound3D restoration. MyAbandonware repeats it.
- Advice there: [DSOAL](https://github.com/kcat/dsoal) 1.1, marked "citation needed". Nobody explains the cause or why that version.
- Hypothesis: the game sends changing or invalid listener orientations or positions, which stereo output without hardware sound hid.
  To check: log listener and buffer positions of one scene before writing a correction.
- DSOAL works by reporting hardware sound and doing the 3D work and EAX (up to 4) with OpenAL Soft. This is the way for our own
  DirectSound: first correct 3D stereo, then HRTF through OpenAL Soft as an option.

## Saves

Saves lie in `Documents\Activision\X-Men The Official Game\Saves\Current_Profile` according to the note beside the supplied save
game, which consists of `Data.Dat` and `saveimage.dat`.

## Checks this list asks for

1. Start at 1280x720, 1920x1080, 2560x1600, 3440x1440 and 3840x2160.
2. Compare the game's speed at 30, 60, 144 and unlimited pictures per second.
3. Log the 3D sound calls of one level.
4. Change one `FOV` value in a copied installation, first in the XML file, then with the XML file removed.
