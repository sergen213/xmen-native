# Engine notes: Xmen.exe

Executable: SHA-256 `444ddaa60ee7...`, PE32, base 0x400000, no relocations. Everything here was **read from the code** (instruction
bytes, RTTI, strings, data tables) unless marked *hypothesis*. "What the host changes" at the end lists what `src/game` does with it;
those places have run in the game. The names are ours; they are also stored as annotations in zword.

See also `docs/simulation-analysis.md` (time, physics, tests) and `docs/camera-analysis.md` (projection, interface, widescreen).

## Parts
| Part | Evidence |
|---|---|
| zge, "Z-Axis Gaming Environment", ported from the Xbox | source paths `\Ports\XMen3\TnT\Xmen\Zge\...`, window title "XBox Engine", drive letters `D:\`, `U:\` in strings |
| Game code | source paths `\Ports\XMen3\Xmen\src\com\...`; every campaign level is a C++ class `xmen<Level>DLL_Mission` inside the executable |
| Interface | "Sidecar" property tree with Lua behaviours (`assets/Sidecar`, menus) and the zge GUI with `.zsc` scripts (`assets/uilib.zal`, in-game display) |
| Physics | Havok, statically linked; wrapper `zhk.cpp` |
| Movies | CRI Sofdec "MWSFD/PC Ver.3.00", January 2004 |
| Port layer by Beenox | names with `BX`; device creation, input, registry, cursor |

## Start
`WinMain` 0x623ef0, called from the C runtime entry 0x775ba8. Order:

1. `CreateMutexA("XMEN3-PC-BEENOX")`. `GetLastError` 183 or 5: message box, exit code -1.
2. 0x622a90 tests CPUID inside a structured exception handler. Missing: a message only.
3. 0x622b10 tests SSE (CPUID 1, EDX bit 25). Missing: Yes/No box, "No" ends the program.
4. 0x62cc30 changes system settings: sticky keys off, screen saver timeout kept alive (`SystemParametersInfoA`).
5. Registry object (0x8e0b28), input object (0x8e0470), registry settings of the last profile (0x61f5e0).
6. Window 0x62cbc0: `RegisterClassExW`, `CreateWindowExW`. Style `WS_POPUP`, topmost and desktop size when the byte 0x838575 is set
   (it is 1 in the file). Window procedure 0x623d20.
7. Input 0x62bfc0, list of display modes 0x61f420.
8. Graphics and game 0x449520. Failure: message box `UNABLE_TO_INIT_D3D`, exit.
9. Main loop 0x449ab0.

There is no disc check, no version check of Windows or DirectX, and no import of `GetDriveTypeA`. The texts of the boxes come from
`dict_xx.txt`.

Window messages with an effect: `WM_DESTROY` and Alt+F4 set the quit flag 0x49cf32c; `WM_ACTIVATEAPP` sets or clears the pause flag
0x49cf330 and the active byte 0x83b300; `WM_ACTIVATE` re-creates the input devices and polls them; `WM_SETCURSOR` hides the cursor;
mouse messages store position and left button in 0x8e02b4, 0x8e02b8 and 0x8e02b1. While the program is inactive the loop runs but
neither updates nor draws.

### Libraries loaded at run time
| Library | How | Functions |
|---|---|---|
| dinput8.dll | system directory + `LoadLibraryA`, 0x62a200 | `DirectInput8Create` |
| d3d9.dll | the same, 0x62d740, then `FreeLibrary` | `Direct3DCreate9(0x20)`, only to list display modes |
| d3d9.dll | delay load, slot 0x8bd49c, thunk 0x669480 | `Direct3DCreate9(0x80000020)`, the real device |
| DSOUND.dll | delay load, slot 0x8bd494, thunk 0x667960 | ordinal 11, `DirectSoundCreate8` |
| shell32.dll | system directory, 0x62c810 | `SHGetFolderPathA`, folder 5 (Documents) |
| d3d9.dll, d3d9d.dll | `GetModuleHandleA`, 0x670f07 (inside D3DX) | `DebugSetMute`, optional |
| imagehlp.dll | 0x6d4080, only for Havok's stack trace | `SymInitialize`, `StackWalk`, ... |

The delay-load helper is 0x775660 and uses `LoadLibraryA` and `GetProcAddress`.

### Direct3D device
Device creation 0x448ff0, reset 0x623a30. The present parameters are at 0x49cf154: size, X8R8G8B8, one back buffer, DISCARD, D24S8,
presentation interval 0 (synchronised with the display). Hardware device, behaviour flags 0x54: hardware vertex processing, pure
device, multithreaded. **`D3DCREATE_FPU_PRESERVE` is not set**, see "Floating point" in `docs/simulation-analysis.md`. The adapter
name is searched for "GeForce3", "GeForce4", "RADEON 8500/9000/9200/9250" (reduced effects) and "NVIDIA" (0x8e02d4).

## Command line
The engine keeps a parser (0x4cad50, table 0x7ab070 of name and handler), but the PC version hands it an empty text: 0x4496b0 pushes
a zeroed 256-byte buffer to the tokenizer 0x448c30. The rewritten start takes the text from
`menus::program::host_options()`.
Tokens are separated by blank, comma, tab or newline, at most 127 characters and 15 tokens.
Syntax: `-Name=Value` or `/Name=Value`, without regard to case.

| Option | Effect |
|---|---|
| `Level=Mission.Stage` | start this level, for example `Level=Alk.AlkWOB`. An unknown name gives level -1, which is not caught |
| `Character=Wolverine`, `Nightcrawler`, `Iceman` (or `Hero=`) | 0, 2, 7 in 0x8bda00; without it the level decides (9) |
| `noMovies` | sets 0x8c3a04, every movie is skipped |
| `AutoRun=Minutes` | ends the level after this time (default 120 s), like a player who gives up; records the step lengths in `timelog_autorun_<level>.csv` |
| `Shell`, `Scene`, `FES`, `Store`, `MotView` | other start states, not examined |
| `Language=English`, `French`, `Spanish`, `German`, `Italian`, `Dutch` | 0, 2, 3, 4, 5, 6 in 0x8bdd5c |
| `Replay=File`, `Sidecar`, `noSidecar`, `LoadingScreen`, `MemDumpOnLoad`, `GenUsageFiles`, ... | not examined |

## States
Global 0x8bdd3c, table 0x822e30 (enter, update, exit, next, data; 20 bytes per state). 0x4cea00 requests a change; it happens at the
start of the next update.

| State | Meaning |
|---|---|
| 0 | game: enter 0x4d1410, update 0x4d1030, exit 0x4d10d0 |
| 1 | main menu (Sidecar) |
| 2 | old front end (`Fes` level) |
| 3 | short wait between states, plays the mission movie |
| 4 | movie |
| 6 | start: waits 3 seconds, then 0 when a level is set, else 1 |

Inside state 0 a second table (0x8230d8, 20 bytes each; switch function 0x4d13e0) selects: 1 play, 2 developer pause menu, 3 message
or mission end, 4 cutscene, 5 pause menu, 7 mission failed or restart. The names of 3 and 7 come from their callers.

## Levels and missions
Current level: 0x8bd9fc. The level names are at 0x824678; the identifier is the position among the stage names. The level files are in
`assets/levels/<Mission>/<Stage>`, the preload list in `assets/levelsload/<stage>.xml`. The mission table is at 0x824a08, 28 entries
of 36 bytes: level, three numbers for the map screen, movie before, movie after, two alternative movies, character. All movies named
there exist in the supplied installation.

| Mission | Level | Name | Character | Map | Movie before | Movie after | Alternatives |
|---|---|---|---|---|---|---|---|
| 0 | 31 | Statue.StatueB | Wolverine | 0/0/0 | Logan/cs10 | Logan/cs20 | |
| 1 | 30 | Statue.StatueA | Iceman | 0/0/1 | | Bobby/cs30 | |
| 2 | 1 | Alk.AlkNCA | Nightcrawler | 0/0/2 | Kurt/cs40 | | |
| 3 | 4 | Alk.AlkNCE | Nightcrawler | 0/0/3 | Kurt/cs50 | Kurt/cs55 | |
| 4 | 5 | Alk.AlkWOB | Wolverine | 1/0/0 | Logan/cs60 | Logan/cs70 | |
| 5 | 6 | Alk.AlkWOC | Wolverine | 1/0/1 | | | |
| 6 | 8 | Alk.AlkWOF | Wolverine | 1/0/2 | | | |
| 7 | 7 | Alk.AlkWOD | Wolverine | 1/0/3 | Logan/cs80 | Logan/cs90 | after: cs90e |
| 8 | 2 | Alk.AlkNCC | Nightcrawler | 1/1/0 | Kurt/cs95 | | |
| 9 | 3 | Alk.AlkNCD | Nightcrawler | 1/1/1 | Kurt/cs100 | Kurt/cs105 | after: cs105e |
| 10 | 22 | Nuclear.NuclearA | Iceman | 2/0/0 | Bobby/cs120 | | before: cs120e |
| 11 | 23 | Nuclear.NuclearB | Iceman | 2/0/1 | Bobby/cs130 | | |
| 12 | 24 | Nuclear.NuclearD | Iceman | 2/0/2 | Bobby/cs133 | Bobby/cs136 | |
| 13 | 25 | Samurai.SamuraiA | Wolverine | 2/2/0 | Logan/cs140 | | before: cs140e |
| 14 | 27 | Samurai.SamuraiC | Wolverine | 2/2/1 | | | |
| 15 | 9 | Bridge.BridgeA | Nightcrawler | 2/1/0 | Kurt/cs150 | | before: cs150e |
| 16 | 10 | Bridge.BridgeB | Nightcrawler | 2/1/1 | Kurt/cs160 | Kurt/cs170 | |
| 17 | 26 | Samurai.SamuraiB | Wolverine | 3/0/0 | | | |
| 18 | 28 | Samurai.SamuraiE | Wolverine | 3/0/1 | Logan/cs180 | Logan/cs185 | |
| 19 | 29 | Samurai.SamuraiF | Wolverine | 3/0/2 | Logan/cs190 | Logan/cs200 | |
| 20 | 11 | Chase.ChaseA | Iceman | 3/0/3 | Bobby/cs210 | | |
| 21 | 12 | Chase.ChaseAB | Iceman | 3/0/4 | | | |
| 22 | 13 | Chase.ChaseBB | Iceman | 3/0/5 | | Bobby/cs220 | |
| 23 | 20 | MMold.MMoldWOA | Wolverine | 4/0/0 | Logan/cs230 | Logan/cs240 | |
| 24 | 18 | MMold.MMoldNCA | Nightcrawler | 4/1/0 | Kurt/cs250 | Kurt/cs260 | |
| 25 | 17 | MMold.MMoldIMA | Iceman | 5/0/0 | Bobby/cs270 | Bobby/cs280 | |
| 26 | 19 | MMold.MMoldNCB | Nightcrawler | 5/0/1 | Kurt/cs290 | Kurt/cs300 | |
| 27 | 21 | MMold.MMoldWOB | Wolverine | 5/0/2 | Logan/cs310 | Logan/cs320 | |

The Danger Room levels are not in the table: missions 28, 29 and 30 mean the levels 16 (DangerE), 14 (DangerA) and 15 (DangerC).
Level 32 is the old front end.

## Registry
Key `HKCU\Software\Activision\X-Men The Official Game`; reading falls back to the same key in `HKLM`. All values are DWORD.
Read by 0x61f5e0 (settings) and 0x61f2c0 (controls), written by 0x61f000.

| Value | Default when missing | Global |
|---|---|---|
| `LastProfile` | 0 | |
| `Profile<n>\width`, `height` | 800, 600 | 0x838578, 0x83857c |
| `Profile<n>\useAntiAliasing` | 0 | 0x8e02cc, position in a list of modes; 0 if the device cannot do it |
| `Profile<n>\useShadow` | 1 | 0x8e02d1 |
| `Profile<n>\MouseSensitivity` | 50 | 0x83859c |
| `Profile<n>\Controls\<Set>\<Action>0` and `...1` | table in the executable | first and second binding |

`<n>` is 0 to 3 and equals the position in the save file. The 640x480 in the file is used only if `LastProfile` is negative.
`ScreenWidth` and `ScreenHeight` are not registry names but variables of the interface scripts.

Control sets: `NightCrawler`, `Wolverine`, `Iceman`. Actions of all sets: `MOVEMENT_FORWARD`, `_BACKWARD`, `_LEFT`, `_RIGHT`.
- NightCrawler: `NC_JUMP`, `NC_TELEPORT_TO_ENEMY`, `NC_PUNCH`, `NC_KICK`, `NC_SHADOWMELD_HEAL`, `W_TEAMMATE_ACTION`,
  `NC_QUICK_TELEPORT`, `NC_TARGET_LOCK`, `NC_CENTER_CAMERA`, `CAMERA_UP`, `_DOWN`, `_LEFT`, `_RIGHT`
- Wolverine: `W_JUMP`, `W_AREA_OF_EFFECT_ATTACK`, `W_QUICK_ATTACK`, `W_HEAVY_ATTACK`, `W_TOGGLE_CLAWS_HEAL`, `W_TEAMMATE_ACTION`,
  `W_FURY`, `W_BLOCK`, `CAMERA_UP`, `_DOWN`, `_LEFT`, `_RIGHT`
- Iceman: `IM_BOOST`, `IM_HAILSTORM`, `IM_ICE_BEAM`, `IM_ICE_SHIELD`, `IM_LOOK_BACK`, `IM_180_REVERSE`, `IM_BRAKE`,
  `IM_CAMERA_LOCK`, `IM_TARGET`

The default bindings depend on the product GUID of the first game controller (0x61dae0): Xbox 360 pad `028E045E`, `0007045E`,
`C208046D`, `C211046D`, else a general table.

## Saved games
Folder: `<Documents>\Activision\X-Men The Official Game\Save\` (0x47eaf0 sets the names, 0x62f280 creates it). One pair of files holds
all four profiles. The game deletes and rewrites `Data.Dat` directly, without a temporary file: a crash while saving loses all
profiles. `saveimage.dat` (4096 bytes) is a copy of `assets\SaveIcon.XPR` and is never read.

`Data.Dat` is 2092 (0x82c) bytes:

| Offset | Content |
|---|---|
| 0x000 | "checksum": the checksum function 0x6d6400 is an empty stub, so this is a random stack value. It is read and **not** checked |
| 0x004 | u32, a copy of 0x8dd258 |
| 0x008 | i32 current profile, 0 to 3, -1 none (0x8dd25c) |
| 0x00c | four profiles of 0x208 bytes (0x8dd260) |

On a wrong file size the loader closes the handle and then reads from it anyway.

Profile:

| Offset | Content |
|---|---|
| 0x00 | name, text of 32 bytes |
| 0x20 | u8, 1 = in use |
| 0x21 | u8, current mission, 0-based (table above) |
| 0x24 | u32, Danger Room mode |
| 0x28 | u8[3], selected costume minus 1: Wolverine, Iceman, Nightcrawler |
| 0x2b | u8[3][5], level of each of the five upgrades, same order of characters |
| 0x3a | u8[3][3], 1 = costume locked |
| 0x44 | u32, points |
| 0x48, 0x4c, 0x50 | u32, volume of music, effects, dialogue, 0 to 100 |
| 0x54 | u32, sound mode |
| 0x58 | u32, brightness, 25 to 75 |
| 0x5c, 0x60 | u32, subtitles in movies, in the game |
| 0x64 | u32, "widescreen"; stored, but it changes nothing in this executable |
| 0x6c | u32, difficulty, 0-based |
| 0x70, 0x74, 0x78, 0x7c | u32, vibration, invert X, invert Y, invert pitch |
| 0x84 | 31 records of 12 bytes, one per mission |
| 0x1f8 | u8[9], 1 = bonus item locked |
| 0x201, 0x204 | u8[3] each, collected per character: sentinel parts, Weapon X files |

Mission record: +0 completed, +1 sentinel parts, +2 Weapon X files, +3 mutations, +4 and +8 not decoded (8 holds 0x7e in the supplied
save). The unlock rules are in 0x4db410 (movies), 0x4df670 and 0x4df6f0 (bonus items: 55 or 35 parts, 11 or 7 files).

**Check against the supplied save**: size, the name "Unleashed" at 0x0c, profile in use, mission 27, all 15 upgrades at 5, volumes 100,
brightness 50 and the mission records fit this layout. The other three profiles hold the defaults that 0x60de60 writes.

In memory the interface uses a property tree, not these bytes: `Saves/Profile%i/...`, `Missions/Mission%i/...`,
`Character_Customization/<Name>/...`, `Options/...`. 0x614da0 copies a profile to the tree, 0x614620 copies the tree back.

## Movies
- Start: 0x4d85e0(name, next state, ...). It checks the 44 names at 0x824df8 and that `assets\movie\<name>.sfd` exists, then enters
  state 4. A missing file or `noMovies` goes straight to the next state.
- Each file has one MPEG-1 picture stream (640x352, 29.97 pictures a second), ADX sound streams (stereo, 48 kHz) and texts in four
  languages (private stream 2, tags "SUBTITLE"). The language of the game (0x8bdd5c) selects the texts: English, French, Spanish, Italian
  are channels 0 to 3; German has none and gets English (0x4d8e2e). **It does not select the sound**: 0x44adc0 takes it and drops it. The
  original always plays the streams c0 and c1 together. In 42 films c0 is silent and c1 to c4 are four different voices, by the order of the texts
  English, French, Spanish and Italian (*inferred, nobody has listened to them*). `intro` has four equal streams and is therefore 6 dB
  louder than meant.
- `src/films` plays them with decoders of our own (`src/formats/mpeg_video.cpp`, `program_stream.cpp`) in place of the library CRI Sofdec.
  Compared with the original on 400 pictures of `cs120`: 90.5 % of the colour values equal, 9.4 % off by 1 or 2 of 255, the worst by 8, 0.12
  on average (another inverse cosine transform). The sound samples are equal bit by bit.
- 0x4b7aa0 is called once per drawn picture and does all the work. The time of a film is that of its sound. The original's library decodes
  too little sound per call to keep up below about 42 pictures a second, so films ran slower there, in lockstep (one picture for each step) at
  73 % of their speed: `intro` 2,065 steps instead of 1,509. Ours do not depend on the number of pictures.
- The game's slider hardly changes the volume of films: 0x4b8490 computes decibels, the library takes tenths of them. Kept.
- 0x4d86e0 draws a black rectangle and the picture as two quads in a render callback. Size: see `docs/camera-analysis.md`.
- Skip: button bit 0x4000 (Escape) always, bit 0x80 (Return) only in "attract", from any pad (0x4d8ee2, 0x4d8f20; seen in a run).
- Subtitles go to `PauseMenu.Subtitle.text` and appear only when the profile wants them.
- Real-time cutscenes are game sub-state 4 (0x4d2eb0, 0x4d3080) and use the director system, not Sofdec.

## Files
- zge file layer: `zfile.c`, open 0x406770, close 0x406970, exists 0x406670. A file system is a table of functions; several are
  registered (Windows files 0x48f..., containers). Requests can be queued (0x406170) and are worked off by the pre-update callback
  0x405d20.
- Windows reads (0x48f940) use `ReadFileEx` with **one static OVERLAPPED** at 0x4aaf638 on a handle opened without
  `FILE_FLAG_OVERLAPPED`, then `GetOverlappedResult(wait)`. The completion routine 0x48edc0 can only run in the alertable
  `WaitForSingleObjectEx(..., 0, TRUE)` at 0x420c10, once per camera and frame. The host has to deliver these calls there.
- `.xbf` is the binary form of the `.xml` next to it. Names are compared by hash 0x407690: shift by 4, add the upper-case character,
  fold the top 4 bits (ELF hash), 28 bits.
- The sound streaming thread reads files on its own handles with `SetFilePointer` and `ReadFile` (0x47d6b0).

## Threads
| Thread | Created | Notes |
|---|---|---|
| main | | game, drawing, movies |
| sound streams | 0x47cc20, priority 2 | loop of service 0x47cd80 and `Sleep(10)`, lock 0x4a9b948 |
| save, load, delete | 0x47ee30, 0x47ee80, 0x47eed0 | short; talk to the main thread through message queues |
| start picture | 0x42fe20 | only if the picture in `assets\loading` opens; shares the device through the semaphore 0x4aaf464 |
| loading group | 0x4c0ac0 | only for groups named `ls_...`; draws from its own thread |

## How a picture is put together

`src/zge/scene_objects.*`, `particles_drawing.cpp`, `bloom.*` and `xbox_material.*` hold the details.

- **Sections.** A camera draws up to three depths of the picture, near to far, kept apart by the stencil (value = section x 2, 0x20 more for some materials). Each
  has its own bloom, saturation and clearing of the depth (`Camera::section`).
- **Lists.** Every object is looked at once for each section (`sort_groups`). The kind of a group's first material decides: glass, haze and ripples, see-through
  things and lines go into one of fourteen lists, there with the function that draws them; all others are collected in one array, sorted by material and drawn in one go.
- **Distance.** An item is ordered by 16 bits of its distance, from behind for what lets the picture through.
- **Bloom** is an effect ("Bloom") that a director event `SetBloomEvent` starts, changes, saves for a section and brings back. With a duration it fades.
  `clearZ` of the event lets the objects of that section wait for the last list.
- **Saturation** is the game's name for the overlay that mixes the blurred picture into the sharp one, with three constants for the pixel shader.
- **Iceman's sled** ("Skin_IcemanSled") is only drawn after a figure called "Skin_Object_Bobby", "...BobbyComic" or "...BobbySC", and the processor moves its vertices.
- **Emitters** are drawn as meshes, as lines from here to the place in the next picture, or as squares whose corners the vertex shader moves by itself: it gets the
  force, the speeds and up to eight colours and sizes over the life of a particle.
- **Pictures and steps.** Materials take their time and random numbers from the picture (`set_material_clock`), not from the simulation. No recorded mission has a
  material that needs random numbers. With two pictures for each step seven of eight missions keep their course.
  **Open:** 04-AlkNCE leaves it at step 1464, with the original's functions alone in the same way. So something drawn there changes the simulation; it matters for
  smooth pictures.

### Mistakes of the original that are kept

- A mesh emitter whose particles are turned once (type 5) stretches the third axis by a number that nobody set.
- The library's transposition of a matrix changes a signalling NaN in seven of the sixteen places. Some matrices have garbage in the fourth column, so this shows.
- `0x85d220` is written before each sorted list and never read.

## Suspicious code (candidates for the reported random crashes)
None of these is proven to be a crash players see.

1. **Killing the sound thread.** Every change of a level or menu calls 0x600270, which calls `TerminateThread` on the streaming thread
   (0x47ccb0) without taking its lock, and then deletes the lock. The thread may be inside `ReadFile`, a DirectSound buffer lock or
   its critical section. On Windows this can leave a lock held for ever. *Host:* let the thread reach its `Sleep` before ending it.
2. **One OVERLAPPED for all reads.** Each finished read queues a completion call; all look at the same globals. A synchronous read
   followed by an asynchronous one before the next frame runs the asynchronous callback too early or twice (*hypothesis*).
   *Host:* when the global callback 0x4aaf664 is 0 at the time of the call, the completion call has no effect the caller needs, so it
   can be left out.
3. **Load after a wrong size** uses a closed handle (0x47f650).
4. **Fixed buffers without checks**: the save functions use 260 bytes for path plus name, 0x48f830 uses 128 bytes for any file name
   and overwrites the stack beyond that; 0x406770 copies the name into a record with 128 bytes. A long installation folder does not
   matter because names are relative to the game folder.
5. **Level -1** from an unknown name is used as an index.
6. Shared random generator 0x4bdf178: particles, artificial intelligence and presentation all advance it, so a different drawing order
   changes the behaviour of the game.
7. **A level without a character** (proven, 0x4da5b3). The constructor 0x4da520 creates a character only for 0, 2 and 7. For any
   other number it leaves the pointer at +0xd4 of the slot uninitialised and calls a function through it. Level 32, `Fes.Fes`, is the
   front end of the console version and has no character, so 0x8bda00 stays 9. The way there: when the game was started with `-Level`
   (0x8dd044 = 1), leaving a level opens the developers' list of levels (`Debug.pkg`) instead of the menu, and that list offers `Fes`.
   The program without any change of `src/game` crashes at the same address with `-Level=Fes.Fes`. Not checked under Wine. In the
   original, WinMain passes an empty command line, so players should not see the list (*reading of the code*).
8. **Closing the window during the film before a mission** (seen in every run: 0x409874, null pointer). The end of the program
   (0x449ec0, 0x424d00, 0x40cb10) deletes all objects of the scene, and some of them still belong to the heap at 0x4a56800, which is
   empty by then. Whether the original also fails there was not checked.
9. **Films in a window smaller than 640x352** stay black and never end in the original. 0x4b7b00 creates the decoder for pictures up to
   the size of the window (seen at 320x240). The original has no such window size; our own player has no such limit.
10. **Closing the window around a save** (proven, 0x47f0f5). The save thread (0x47f9b0, handle at 0x4a9ce78) shows "Saving Successful"
    and then looks every 16 ms for the player's answer in the queue at 0x4bdf15c. The end of the program does not wait for it: 0x47e900
    frees the save data and 0x47ec00 both queues, and the thread reads address 4. The original fails at the same address, seen under
    Wine in the only attempt (new profile, then Alt+F4 1.5 s after the save was confirmed). The save is complete by then.
11. **A save is not safe while it is written.** 0x47f530 first deletes `Data.Dat` (call at 0x47f5a5), then writes the new one and after it
    `saveimage.dat`. When the program ends in between, there is no `Data.Dat`. Seen here with `SIGKILL` at seven points between the deletion
    and the last step, and also when the window was closed normally in that time.

## What the host changes
`src/game` writes into the program after it is mapped. `src/game/code.h` compares the original bytes of all places first and refuses an
executable that differs. Every value that instructions read now is a cell in guest memory (`Cells` in `src/game/internal.h`).

| Address | Change | Why |
|---|---|---|
| 0x4496b8 and `menus::program::host_options()` | gets our text instead of an empty one | options `-Level`, `-noMovies`, ... |
| 0x4cb0cc | an unknown level name, or `Fes.Fes`, becomes level 0, which starts the menu | level -1 would index tables (5); level 32 has no character (7) |
| `menus::sidecar::FrontEnd` | `Fes` chosen in the list of levels opens the list again (state 1 is entered once more) | the same (7); after a choice the list accepts no input |
| 0x40cb10 | nothing is deleted from the scene when the program ends | objects of a heap that is gone (8) |
| 0x62429e and `menus::program::host_options()` | before the program ends it answers the save thread and waits for it | the save is finished, and nothing is freed under the thread (10, 11) |
| 0x47f5a4 | `Data.Dat` is not deleted before a save | the host writes beside it and replaces it in one step, so a complete file is always there (11) |
| 0x4d5d7d | a character other than 0, 2 and 7 becomes Wolverine | the same (7), for levels of others |
| 0x449875 and `menus::program::host_options()` | the time of the main loop is computed in 64 bit; waiting instead of drawing a step twice, when asked | clock, see `docs/simulation-analysis.md` |
| 0x449a29 and `menus::program::host_options()` | our function around the drawing of a picture | field of view, place of the camera, draw distance, materials |
| 0x43e080, 0x43e0e6 | material animation with the time since the last picture and with random numbers of its own | pictures must not change the simulation |
| `zge::view_options()` | the view volume without the factor aspect * 0.75 (in `zge::build_view_volume`) | culling volume equals the picture |
| `zge::view_options()` | distance for the level of detail divided by the draw distance (in `zge::detail_for_distance` and `zge::draw_everywhere`) | setting |
| `menus::options()` | canvas in the shape of the window; the front end and its mouse in a 4:3 area | `docs/camera-analysis.md` |
| 0x42fbd1 | start picture in a 4:3 area | the same |
| `films::options()` | films keep their shape; `intro` can be left out; voices in the language of the game | the same; settings |
| `films::options()`, `menus::options()` | subtitles can be forced on or off without a change of the profile | setting |
| `zge::open_windows_file` (0x48f830) | names above 127 characters are refused as a file that does not exist; `zge::open` (0x406770) does the same | both copy into 128 bytes (4) |
| 0x47f6e1 | `Data.Dat` with a wrong size takes the way of a file that cannot be opened | the original reads from a closed file (3) |
| `zge::read_windows_file` (0x48f940) | a read that waits gets a completion call that does nothing | the call would run the callback of another request (2) |

The numbers in brackets refer to the list above. Killing of the sound thread (1) is handled in `src/runtime`.
The game's thread calls 0x43e080 with **two** arguments, the materials and a matrix that may be 0.
