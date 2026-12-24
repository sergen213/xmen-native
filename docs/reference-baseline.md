# The original game as a reference

How the original program behaves under Wine, and how to repeat every observation. Everything here was observed on 24 December
2026 with the supplied `Xmen.exe` (SHA-256 `444ddaa60ee7...`), Wine 11.23 and this machine's GTX 1080 Ti or Mesa's llvmpipe,
unless a line says **code** (read in the disassembly) or **hypothesis**. Windows itself was not available for comparison.

## Running it

```
scripts/reference/run.sh setup                         game copy, tools, Wine prefix
scripts/reference/run.sh first-mission                 a scenario from scripts/reference/scenarios
XMN_REF_GPU=1 XMN_REF_SCREEN=1920x1080 XMN_REF_OUT=1920x1080 scripts/reference/run.sh iceman
scripts/reference/run.sh live [name]                   commands appended to captures/<name>/live.txt are executed at once
```

The game runs in a private compositor, X server, network-less sandbox and Wine prefix below `.local/Reference`; its sound ends
in a private null sink. `run.sh` without arguments lists the settings. `launch.exe` starts the game with `probe.dll`, which
replaces import and method table entries in memory, plays the scenario from inside and takes pictures from the back buffer.

Results per run, below `.local/Reference/captures/<folder>/<scenario>/`:

| File | Content |
|---|---|
| `*.png`, `run.json` | Pictures; time, picture number, draws and simulation step of each |
| `events.log` | First uses of every method; all registry, file, window, thread and device calls; the scenario |
| `frames.csv` | One line per Present: time, draws, triangles, clock reads, sleeps, simulation steps, hash of the drawing input |
| `<name>.json`, `totals.json` | Statistics over some pictures and over the whole run |
| `<name>.trace` | Every Direct3D call of some pictures, see below |
| `shaders/` | Bytecode, named by version and FNV-1a hash |
| `settings.reg`, `Save/` | What the game left behind |

### Scenario format

One command per line; `#` starts a comment. Times in milliseconds, time limits in seconds, key names as in X11 (`Return`,
`Escape`, `space`, `Up`, `w`). A command that fails ends the run with a picture `failed.png` and exit status 3.

| Command | Effect |
|---|---|
| `wait MS`, `frames N`, `steps N` | Time, pictures of the main thread, simulation steps |
| `key K`, `hold K MS`, `press K`, `release K`, `text T` | Keyboard, through `SendInput` |
| `move X Y`, `click X Y [right]`, `click_part FX FY`, `look DX DY`, `button left MS` | Mouse; `click_part` takes fractions of the picture |
| `wait_file PART SECONDS` | The next opened file whose name contains PART; `skip_files` forgets the files so far |
| `wait_quiet MS SECONDS`, `wait_draws LOW HIGH SECONDS`, `wait_value ADDRESS VALUE SECONDS` | No file opened for a time; ten pictures with so many draws; a 32-bit value in memory |
| `shot NAME.png`, `stats NAME N`, `trace NAME N` | Picture; statistics or trace over N pictures |
| `peek ADDRESS BYTES`, `pace MS`, `quit` | Memory into the log; slower pictures; end |

`#@` lines at the top: `include NAME`, `save none|supplied|SCENARIO` (the save that a scenario leaves behind),
`set KEY\NAME=NUMBER` (registry), `arguments TEXT`,
`clock MS`, `clock steps`, `pace MS`, `screen default`, `input FILE`, `trace_state [N,...]`, `like_native 1`, `fix_particles 1`.

`clock 16.6666667` gives the game a clock that advances by one 60th of a second with each picture of the main thread, and the
scenario acts only between two pictures. Runs then no longer depend on the speed of the machine. Films and loading still
follow real time in part, so film pictures can differ; see Repeatability.

`clock steps` is the schedule of `xmen-native --lockstep`: one simulation step, one picture, and 33 ms more on the clock with
each step. DirectSound's play positions then follow this clock too. With it, `input FILE` plays a recording made by `--record-input`,
`at_step N SECONDS` waits for a step, and `trace_state` writes `state.bin`, one record per step (`src/app/state_trace.h`); a list of
steps adds all variables of the program (71 MB each). The last two options remove known differences, see [parity.md](parity.md).
`XMN_PROBE_WATCH=ADDRESS,FIRST,LAST` logs who writes a variable in these steps; `XMN_REF_RECORD=FILE` records the sound.

`arguments` feeds the program's developer command line, for example `-noMovies -Level=Statue.StatueB`. **Code:** the published
`WinMain` (0x623EF0) passes an empty text to 0x449520 and ignores its real command line, but the parser still exists: 0x4496C7
calls 0x448C30 to split a zeroed 254-byte buffer, 0x5C0C30 looks the words up in 26 entries at 0x7AB070. The probe fills the
buffer. Observed: `Statue.StatueB` starts the first mission directly, without films and menus.

### Trace format

```
<picture> <Interface>.<Method> <arguments, hex> @<return address>[ : <data, 32-bit words in hex>]
= draw <number in the picture> <method> primitive= count= vs= ps= target=[] depth=[] vertex=[] blend= test= z= cull= ...
```

Arguments leave out the object. Floats appear as their bits. The data follow for shader constants, matrices, viewports,
scissors and the vertices of the `UP` draws. The `=` line stands before the call line of its draw and says what the state adds
up to: `blend=on:src,dst,op`, `test=on:func,ref`, `z=enable,write,func`, `fog=on:tablemode,start,end,colour`,
`stencil=on:func,pass,fail,zfail,ref,mask,write`, `texN=[pointer format size levels address=u,v filter=mag,min,mip bias]`,
`stageN=[colorop:arg1,arg2 alphaop:arg1,arg2]` (only without a pixel shader), `vertex=[stream+offset:type.usage.index]`.
Numbers are the Direct3D constants. Traces: `game` in `first-mission`, `menu` in `supplied-menu`, `iceman`, `nightcrawler`,
`pictures` and `moving` in `two-pictures` (four successive pictures each).

## Start

Order of the start, from `events.log`:

1. `dict_en.txt`; `FindFirstFile` for `d3d9.dll` and `dinput8.dll` in the system folder. Mutex `XMEN3-PC-BEENOX` (**code**).
2. `SystemParametersInfo` reads mouse speed, sticky keys and screen saver time and switches the sticky keys' hotkey; then the
   registry (below).
3. Window class `XMEN3` (style 0x40 `CS_CLASSDC`, window procedure 0x623D20), window title `X-Men`, style `WS_POPUP`, extended
   style `WS_EX_TOPMOST`, at 0,0 with the size from the registry.
4. DirectSound (ordinal 11), cooperative level `DSSCL_PRIORITY`. DirectInput 8: `EnumDevices(4 = game controllers, attached
   only)`, system keyboard (non-exclusive, foreground, no Windows key), system mouse (non-exclusive, foreground).
5. `d3d9.dll` is loaded for the adapter's modes and capabilities, released, unloaded and loaded again; then the device.
6. `ASSETS\LOADING\LOAD1.RAW`, `Scene.Txt`, `ASSETS\EXTRASCN.TXT`, `assets\Strings\*.zst` (six languages), `assets\uilib.zal`,
   `Assets\Tuning.xml`, a second DirectSound object, `IGUI\cursor_*.png`, `levelsload\shell.xml`, `audio\ui.zsd`,
   `levelsload\common.xml`, `audio\common.zsd`, `audio\music.zss`, `audio\sliders.xml`, `SaveIcon.XPR`, `Sidecar\*.pkg`,
   `LEVELS\FES\FES\FES.*`, `levels\Fes\Fes\director.xml`, then `Movie\intro.sfd`.

`SystemParametersInfo(SPI_SETSCREENSAVETIMEOUT, 300)` is called again and again, about 50 times a second. No
`ChangeDisplaySettings` call was seen: the mode change is left to Direct3D. File access is mostly
`CreateFile` with `FILE_FLAG_SEQUENTIAL_SCAN` (0x8000080); sound streams use `FILE_FLAG_RANDOM_ACCESS` (0x10000080).
Names mix upper and lower case and both kinds of slashes.

### Device

`CreateDevice(adapter 0, HAL, behaviour 0x54 = HARDWARE_VERTEXPROCESSING | PUREDEVICE | MULTITHREADED)` with
`X8R8G8B8`, one back buffer, no multisampling, `SWAPEFFECT_DISCARD`, exclusive (`Windowed=0`), automatic `D24S8`, 60 Hz,
`PRESENT_INTERVAL_DEFAULT`. Size 800x600 without registry values. Entering a profile calls `Reset` with the values of that
profile. `SetGammaRamp` applies brightness.

x87 control word at library calls: 0x027F on the main thread before `CreateDevice` and 0x007F after it (single precision, as
`D3DCREATE_FPU_PRESERVE` is not set); 0x027F on the loading thread. MXCSR 0x1F80 on both.

### Threads

| Start address | Role |
|---|---|
| main | Everything, including all simulation and drawing |
| 0x42FC60 | Loading picture: draws and presents about 60 times a second while the main thread loads |
| 0x47CD60 (priority 2) | Sound streams: `Sleep(10)` loop, new one after each stop of the sound system |
| 0x47F8E0, 0x47FA30, 0x47F9B0 | Saved games: check at the start, reading, writing; they talk to the main thread through message rings and `Sleep(16)` |

### Registry

`HKCU\Software\Activision\X-Men The Official Game`, with `HKLM` as second choice for every value. Nothing is written before a
profile exists. All values are DWORDs.

| Key | Values (defaults written with a new profile) |
|---|---|
| (top) | `LastProfile` (0) |
| `Profile<n>` | `width`, `height` (800, 600), `useShadow` (1), `useAntiAliasing` (0), `MouseSensitivity` (50) |
| `Profile<n>\Controls\Wolverine` | `MOVEMENT_FORWARD1/2`, `..._BACKWARD`, `..._LEFT`, `..._RIGHT`, `CAMERA_UP`, `..._DOWN`, `..._LEFT`, `..._RIGHT`, `W_QUICK_ATTACK`, `W_HEAVY_ATTACK`, `W_JUMP`, `W_BLOCK`, `W_FURY`, `W_AREA_OF_EFFECT_ATTACK`, `W_TOGGLE_CLAWS_HEAL`, `W_TEAMMATE_ACTION` |
| `Profile<n>\Controls\NightCrawler` | movement, camera, `W_TEAMMATE_ACTION`, `NC_PUNCH`, `NC_KICK`, `NC_JUMP`, `NC_TELEPORT_TO_ENEMY`, `NC_QUICK_TELEPORT`, `NC_TARGET_LOCK`, `NC_CENTER_CAMERA`, `NC_SHADOWMELD_HEAL` |
| `Profile<n>\Controls\Iceman` | movement, `IM_ICE_BEAM`, `IM_HAILSTORM`, `IM_ICE_SHIELD`, `IM_BOOST`, `IM_BRAKE`, `IM_180_REVERSE`, `IM_LOOK_BACK`, `IM_CAMERA_LOCK`, `IM_TARGET` |

Each control has two bindings, names ending in 1 and 2. A value is `device << 16 | code`; device 1 is the keyboard with
DirectInput scan codes, 0xFFFF means unbound. Defaults: W A S D, arrow keys for the camera, J quick attack / punch / ice beam,
L heavy attack / kick / shield, K area attack / teleport to enemy / hailstorm, space jump / boost, I Iceman's turn, Escape pause.

### Saved games

`Documents\Activision\X-Men The Official Game\Save\` with `Data.Dat` (2092 bytes) and `saveimage.dat` (4096 bytes), found with
`SHGetFolderPath(CSIDL_PERSONAL)`. Writing deletes `Data.Dat` first and creates both files anew. The profile's name stands at
offset 12 of `Data.Dat`. The game asks before saving, after a new profile and after leaving a mission.

## From the start to each character

Films end with **Escape**; Return does nothing there.

| Step | Input | Remark |
|---|---|---|
| Intro film | Escape | Loading picture, title and disk check pass by themselves |
| Profile list | Return on NEW, name, CREATE, Return, Return | Saves at once; an existing profile needs one Return |
| Main menu | Return | Its entrance animation takes more than 10 s; keys in the first 3 s were ignored |
| Mission map | Up and Down between rows, Left and Right in a row | Return opens the briefing |
| Briefing, difficulty | Return, Return | Hero is preselected |
| Mission film | Escape | Only some missions have one |
| Mission | - | |

Scenarios: `boot`, `new-profile`, `first-mission`, `supplied-menu`, `iceman`, `nightcrawler`, `two-pictures`, `cadence-wolverine`.
Simulation steps since the start in `first-mission`: profile list 474, main menu complete 903, mission map 1099, briefing 1226,
difficulty 1306, first picture with the objective 1606, player in control by 1848. Pictures at 1024x768
(llvmpipe) and 1920x1080 (graphics card) are in `captures/` and `captures/1920x1080/`; `captures/repeat1` has the graphics
card at 1024x768.

| Mission | Character | Level | Film | First playable |
|---|---|---|---|---|
| 1 Lady Liberty | Wolverine | `Statue.StatueB` | `Logan\cs10.sfd` | New game |
| 2 Liberty Island | Iceman | `Statue.StatueA` | none | After mission 1 |
| 3 Alkali Lake | Nightcrawler | `Alk.AlkNCA` | `Kurt\cs40.sfd` | After mission 2 |

The unlock order for 2 and 3 is read from the map of the supplied save game; it was not played through. That save (profile
"Unleashed") loads without complaint and has every mission at 100 %, so it gives direct access to all of them. The map's rows
from the bottom: Lady Liberty; Liberty Island; Alkali Lake; Generator Room; Alkali Lab and at least one more; Holding Pens and
another; Testing Center; Hangar; Fission Plant, Castle Gatehouse, Brooklyn Bridge; Coolant Tunnels, Zen Garden and another;
Fire Serpent; Warrior's Dojo; Lady Deathstrike; Silver Samurai; Kowloon Highway; Downtown Kowloon; Giant Sentinel;
Augmentation Room, Master Mold Interior; Master Mold Reactor; Telepurgatory; Sabretooth. "Another" stands for a node that was
seen but not selected.

## Time

**Code**, 0x449840, once per pass of the main loop: read `QueryPerformanceCounter`; if the simulation is 33.333 ms or more
behind, run exactly one step with a fixed 1/30 s (0x424BF0, step counter 0x04BDF17C) and advance its time by 33 ms; otherwise
draw and present one picture (0x422F30). When it is more than 500 ms behind, the difference is dropped.

Measured with the graphics card, 280 pictures of the first mission (`cadence-wolverine`): 58 to 60 pictures per second (vertical
sync at 60 Hz) and 30.31 steps per second, that is 1000/33. So:

- The logic runs at 30 Hz whatever the picture rate, about 1 % faster than its own step length says.
- The picture rate is limited only by `Present`. With llvmpipe, which had no vertical sync here, film pictures came as close as
  0.2 ms after one another.
- A slow machine drops pictures, not logic (**code**: until it is 500 ms behind).

Between two steps the original draws the same scene again. In `two-pictures`, two pictures of one step differed in 82 of 4285
calls: the offset of scrolling textures (constants c30-c33 set at 0x48A2AF) and a flickering light (c0, set at 0x48A477,
0x48A4D9 and 0x4AC9DD). Camera, characters and objects were identical, so above 30 pictures per second the original looks no
smoother. During films all input was identical.

Clock readers: 0x449852 (main loop), 0x421BEA, 0x421E51 and 0x4AFE02 (once per picture), 0x61F976 and 0x6279EB
(`GetTickCount`), 0x4D730D, 0x64CB90, 0x656F15, 0x656FE7 (film sound).

## Camera and wide screens

With 1920x1080 from the registry the original already widens the view: the projection keeps its vertical scale (2.6571 in the
first mission, 41.2 degrees) and changes only the horizontal one (1.9928 at 4:3, 1.4946 at 16:9). Menus, texts and the pause
screen are stretched to the full width. Films keep their shape, with bars.

## Direct3D use

Averages per picture at 1024x768 (`menu` is the main menu, the others the first mission of each character):

| | menu | Wolverine | Iceman | Nightcrawler |
|---|---|---|---|---|
| Draws | 297 | 332 to 343 | 95 | 525 |
| `DrawIndexedPrimitive` | 103 | 306 | 50 | 444 |
| `DrawPrimitiveUP` / `DrawIndexedPrimitiveUP` | 187 / 6 | 14 / 6 | 31 / 14 | 61 / 18 |
| Vertex shader + fixed pixel stages | 69 | 293 | 70 | 438 |
| Vertex + pixel shader | 40 | 36 | 11 | 66 |
| Fixed function only | 188 | 3 | 14 | 20 |
| `SetRenderState` / `SetSamplerState` | 318 / 232 | 820 / 525 | 412 / 183 | 596 / 871 |
| `SetVertexShaderConstantF` | 1026 | 1628 | 642 | 2911 |
| `SetRenderTarget` / `StretchRect` | 0 / 0 | 15 / 3 | 15 / 3 | 15 / 4 |

Never called in these missions: queries, state blocks, `GetRenderTargetData`, `UpdateTexture`, `UpdateSurface`, `ColorFill`,
locks of render targets, lights, materials, clip planes, cube and volume textures, multiple render targets, `GetRenderState` and
its relatives (the device is pure). `GetTexture`, `GetViewport`, `GetRenderTarget` and `GetDepthStencilSurface` are used.

- **Primitives:** mostly triangle strips; triangle lists for effects and texts; line lists in Nightcrawler's mission.
- **Vertex shaders:** version 1.1, 59 seen, up to 110 instructions (`mov add mul mad dp3 dp4 min max rsq rcp dst slt expp m3x3
  m4x4`), ten or more with address register, constants c0 to c95, nearly all write `oFog`.
- **Pixel shaders:** version 1.1, 9 seen, up to 4 textures (`tex mul mad add mov dp3 lrp`, one `1-` source, one `_sat`).
- **Fixed pixel stages:** `MODULATE`, `SELECTARG1`, `DISABLE` with texture, diffuse and current, on stages 0 to 2. No texture
  matrices. **Fixed vertex processing:** `LIGHTING` always 0; one FVF 0x144 with transformed vertices.
- **Render states, all values seen:** SRCBLEND 1 2 5; DESTBLEND 1 2 6; BLENDOP 1 3; ALPHAFUNC 2 5 7 8; ALPHAREF 1 8 0x70; ZFUNC 2
  8; CULLMODE 1 2 3; COLORWRITEENABLE 0 0xF; DEPTHBIAS 0 and -1e-5; SCISSORTESTENABLE 0 1; FOGTABLEMODE 3 with FOGSTART and
  FOGEND in view units; stencil functions 3 6 8, operations 1 to 5, reference 0 0xFF, mask 0xFF and 0xFFFFFFDF; SPECULARENABLE 0;
  FILLMODE 3.
- **Samplers 0 to 3:** wrap and clamp; point and linear; mipmap filter 1 and 2; LOD bias 0, -0.75, -2, -6.
- **Textures:** A8R8G8B8, DXT1, DXT5, all managed and filled with `LockRect`; one A4R4G4B4 font texture made by D3DX.
- **Buffers:** vertex buffers mostly usage 0x208 in the default pool, locked in part with flags 0 or whole with
  `D3DLOCK_DISCARD`; index buffers 16 bit. 18 vertex declarations, all with one stream; types FLOAT1 to FLOAT4, D3DCOLOR, SHORT4.
- **Render targets:** A8R8G8B8 textures: two of the size of the back buffer, 512, three 256, 128, 64; a D24S8 256x256 depth
  surface. Every picture of a mission is copied with a linear `StretchRect` to 256, 128 and 64 (512 as well in Nightcrawler's
  mission), blurred with the four-texture shader and added again.

## Sound

Two DirectSound objects, both `DSSCL_PRIORITY`: one for films (CRI, 0x62DA6B), one for the game (0x47A036). Primary buffer with
`SetFormat`, 3D listener with deferred settings that are committed once per picture. Secondary buffers are 16-bit PCM:

| Flags | Use | Format |
|---|---|---|
| 0xB0 | 3D sound effects (`CTRL3D`, `CTRLVOLUME`, `CTRLFREQUENCY`), mono | mostly 32000 Hz, also 16000 to 44100 |
| 0xE0 | 2D sounds and streams (volume, pan, frequency) | 44100 Hz, mono and stereo |
| 0x100E8 | Film sound (`GETCURRENTPOSITION2`, software) | 44100 Hz, stereo |

Film buffers play with `DSBPLAY_LOOPING`. Streams are refilled by `Lock`/`Unlock` from the 10 ms thread, which asks
for `GetCurrentPosition`. No effects, no notifications.

## Repeatability

`first-mission` was run twice on the graphics card with the simulated clock: 15 of 16 pictures were identical in every pixel,
including 500 steps of fighting; only the film differed, since it follows real time. Two runs of `iceman` were identical for the
first 10 of 13 pictures; the last three, more than 1780 steps after the start, showed the same scene with other wave and light
phases (cause unknown).

The same scenario on llvmpipe, at the same steps, differs from the graphics card by at most 4 of 255 in the menus. In the mission
at most 0.01 % of the pixels differ by more than 16. Pictures of the native program can therefore be compared at equal
simulation steps; the step of every picture is in `run.json`.

One side effect of the simulated clock: with it, the main menu that follows the creation of a profile usually ignores all input
(with the real clock it worked in 3 of 3 runs). `first-mission` therefore starts from the save that `new-profile` leaves behind.

## Faults of Wine that look like faults of the game

- **C runtime:** Wine replaces `msvcr71.dll` by its own version, which rounds some functions differently in the last bit. After
  1300 steps that moved the player. `run.sh` now forces the file that comes with the game (`msvcr71=n`). Pictures and logs from
  before 24 December 2026, 13:20 were made with Wine's version.
- **Resting particles** (light shafts, haze) are not drawn, on llvmpipe and on the graphics card: their vertex shader computes
  `rsq(0) * 0`. `fix_particles 1` shows them.
- **llvmpipe only:** in Iceman's first mission characters, the statue and the ground are black. The graphics card draws them
  correctly, so Iceman's reference pictures must come from there (`XMN_REF_GPU=1 XMN_REF_NAME=gpu`). Cause not looked for.

## Limits

- Only the first mission of each character was played. Counts and shaders of later missions are missing.
- The pictures come from Wine's Direct3D on OpenGL. Differences to Windows drivers cannot be ruled out.
- Controllers were not present; the program only asked for them.
