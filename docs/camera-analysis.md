# Camera, widescreen and interface geometry

Read from the code of `444ddaa60ee7...` unless marked *hypothesis*. The section "What the host does" has been tried in the game.

## In short
- The 3D view is **already correct in widescreen**: vertical FOV fixed, more picture at the sides ("Hor+"). Nothing to patch for 16:9,
  21:9 or 32:9. Below 4:3 (5:4, portrait) the picture is right, but objects can vanish at the edges.
- The **interface is stretched**: a canvas of 600x450 units is scaled to the whole window. A 16:9 layout (800x450) exists in the code
  but nothing turns it on.
- **Movies are stretched**: full window width and 0.779 of the window height, whatever the shape of the window.

## From camera to screen
| Step | Where |
|---|---|
| game camera `xmenCamera`, object [0x8bdd48] | update 0x5c27c0(dt), once per simulation step |
| active behaviour | stack in the camera object, count at +0xf4, pointers from +0xd0. 0x5c1bb0 pushes, 0x5c13b0 pops |
| behaviour computes | virtual function 1: `(dt, position*, matrix*, u16 *fov)` |
| modifiers (shake) | list in the behaviour, applied afterwards |
| engine camera ("view") | object of 0x770 bytes, from 0x40e9d0; FOV set with 0x40e870, matrix with 0x40ee10 |
| drawing | 0x45d2d0 builds projection, view and frustum, then `SetViewport` and `SetTransform` |

Engine camera fields: +0x20 viewport (left, top, right, bottom), +0x30 scissor, +0x40 near, +0x44 far (at most 10000), +0x48 FOV,
+0x60 to +0x68 fog, +0x80 view matrix, +0xc0 camera matrix (position at +0xf0), +0x1a0 frustum values, +0x420 inverse projection,
+0x460 the view matrix given to Direct3D. Angles are 16 bit: 65536 = 360 degrees, 0x2aaa = 60 degrees.

### Projection
0x45cb90, called from 0x45d2d0:

```
fovy   = FOV * 0.75                     (0.75 at 0x800990)
aspect = width / height                 (0x85cdac, set in 0x420920 from 0x838578 / 0x83857c)
P[5]   = 1 / tan(fovy / 2),   P[0] = P[5] / aspect
```
So the "FOV" of `Tuning.xml` is a nominal horizontal angle at 4:3. FOV 60 means 45 degrees vertically, and really 57.8 degrees
horizontally at 4:3, 72.7 at 16:9.

The game reads the FOV of its camera back in several places (transitions, scripts), so a changed value must not stay in the view. The host
writes it before a picture and restores it afterwards.

### Culling frustum
0x45bb00 computes the half sizes at distance 1 from the viewport size and `aspect * 0.75`:

```
half width  = (W / H) * aspect * 0.75 * tan(fovy / 2)
half height =           aspect * 0.75 * tan(fovy / 2)
```
This equals the projection only at 4:3.

| Window | Half width, needed = 1 | Half height, needed = 1 | Result |
|---|---|---|---|
| 4:3 | 1.00 | 1.00 | exact |
| 16:9 | 1.33 | 1.33 | draws too much, nothing missing |
| 21:9 (2.37) | 1.78 | 1.78 | draws too much |
| 32:9 | 2.67 | 2.67 | draws far too much |
| 5:4 | 0.94 | 0.94 | **objects disappear at the borders** |

The six world planes at +0x2c0 are built from the corner points with these half sizes, and the sphere test 0x45c850 uses them for every
object and group. The function also stores planes in camera space (+0x1d0) with a fixed side angle of FOV / 2, which would be too narrow for
16:9, but no reader of them was found.

Correction: replace the factor `aspect * 0.75` by 1. The two loads are at 0x45bb62 (`fld [0x85cdac]`) and 0x45bb6b
(`fmul [0x800990]`); point both to constants 1.0. This also saves work in wide windows. The original does not do it, so it needs an option.

## FOV per camera
The values are objects with the number at offset 8. The file is read at start (0x4ce433); the table shows value address and number in
the supplied `Tuning.xml`.

| Camera | Address | Value |
|---|---|---|
| Wolverine.Camera.FOV | 0x8d7314 | 65 |
| Iceman.Camera.FOV | 0x8d7044 | 60 |
| Camera.Follow.Preset 1 ... 9 | 0x8d660c + 0xfc * (n - 1) | 57, 75, 60, 60, 60, 60, 60, 65, 75 |
| Camera.SplineCam.BossCamExtraFOV | 0x8d7204 | 15 |
| Camera.Axis Align.Preset n | only in the file | 60 to 65 |

Selection at level start (0x4d1410), by character:

| Character | Behaviour | FOV |
|---|---|---|
| Wolverine (0) | `xmenWolverineCamBehavior` (0x5cbfc0) | Wolverine.Camera.FOV |
| Nightcrawler (2) | `xmenFollowCamBehavior` (0x5c5500) with preset 2 (0x8d6eb8) | preset 2 = 75 |
| Iceman (7) | `xmenIcemanFlyCamBehavior` (0x5c6a90) | Iceman.Camera.FOV |

Others replace it for a time: spline, point, teleport, target and boss cameras, the Iceman cameras for turning and looking back, and the
trigger cameras of the level scripts. The script command `XMenCameraInterpolateFOV` (event at 0x7ab2d8) moves the FOV to a target.
Cutscenes use `xmenAnimCamBehavior`; FOV is a channel named "FOV" of the director, 60 when missing (0x4d2550, 0x4d2940).

A change of the tuning values has an effect at once for Iceman (observed), but not for the follow camera where the level sets its own
distance (observed in Bridge.BridgeA and Alk.AlkNCA).

## In-game display
- Manager [0x4aaf3ac]. Canvas size at +0x3e0 and +0x3e4, scale at +0x3d0 and +0x3d4. Callback 0x41eef0 computes, for every drawn frame,
  `scale = window size / canvas size`, separately for x and y.
- Canvas functions: 0x41f6c0 returns the width (600, or 800 if 0x85cdb0 is not 0), 0x41f6e0 returns 450. They are called when a level, movie or
  loading screen starts. The old front end (0x5c1bd0) writes 640x480.
- 600x450 is 4:3 and 800x450 is 16:9. The flag **0x85cdb0** is a remainder of the Xbox version. It is only read, and is 0 in the PC version.
  When it is set: 0x61a1a0 moves the parts of the display (`HudElementsFore`, `HUD.INFOPOPUP`, `HUD.SUBTITLES`, `HUD.WRONGWAY`,
  `Pause` by +100; `HUD.BOSS`, `HUD.PICKUPS`, `HUD.TIMER` by +200), the radar and target marks use 16:9, layouts marked
  `screenmode="wide"` are chosen (0x40ab90), and movie subtitles move by +100. So left parts stay left, centred parts stay
  centred, right parts stay right.

Marks above enemies are projected with the camera and then divided by the scale, so they need the same canvas width.

## Menus and mouse
The menus (Sidecar) use a canvas of 640x480 for the whole window. 0x615bc0 converts the mouse:
`Mouse/PosX = x / width * 640`, `Mouse/PosY = y / height * 480`. The Beenox pages (key binding, 0x620000 to 0x62a000) multiply their
positions by width / 640 and height / 480 (0x449bf0 and others). When the host draws a menu in a centred 4:3 rectangle, it must convert
the cursor and `WM_MOUSEMOVE` positions the same way.

In play, 0x449ab0 puts the cursor into the middle of the window in every pass; mouse movement comes from DirectInput.
In menus it keeps the cursor 10 pixels inside the right and lower border.

## Movies
0x4d86e0 draws a black rectangle over the window and then the picture, centred, with the size from 0x44af10(movie, float *w, float *h):
w = window width, h = window height * 0.73; h is then multiplied by 1.06667 (window height above 511) and, only when 0x85cdb0 is set,
by 1.33333.

At 4:3 this gives a picture of 1.71:1 with bars above and below. The stream says 640x352 with pixel ratio 200:219, which is 1.66:1. At
16:9 the same formula gives 2.28:1, a third too wide. Correction: hook 0x44af10 and return w and h so that, after the factor,
w / h = 1.712, with w at most the window width and h at most the window height.

## What the host does
Checked with pictures at 4:3, 5:4, 16:9 and 21:9 (software OpenGL). At 4:3 every number below equals the original.

- **Canvas.** Width 450 * W / H units and height 450 (narrower than 4:3: width 600 and more height), divided by the size of the display chosen
  in the settings. When it is not 600x450, 0x85cdb0 is 1 and the constants behind it are replaced by the real numbers. At 16:9 this is the
  layout of the developers.
- **Parts.** 0x61a1a0 is replaced: parts keep their distance to the left, the middle or the right, and to the top, middle or bottom
  (table in `src/game/interface.cpp`). When the window or the setting changes, the parts of the loaded screens move by the difference.
- **Plain rectangles** that darken the display have 800x600 units and are made wider.
- **Radar.** 96 units from the right and 81 from the bottom, as at 16:9; its sizes are tuning values and get the factor of the setting.
- **Names of keys** on the pause screens (Beenox) are recognised by their position (0x4a14f2 and following) and placed in 640ths of the
  window. Both numbers are replaced.
- **Pause and other screens** always use the canvas without the setting. The setting stops where message boxes, 528 units, no longer fit.
- **Menus.** Sidecar draws through 0x44b470 with a matrix, which now places the picture in a centred 4:3 area. The art of the menus is
  wider than 640 units and fills 16:9 by itself. The key binding page draws from 0x624000 to 0x62a000 straight to the device; the
  viewports of these draws are changed when the picture is handed to the renderer.
- **Mouse.** The window procedure 0x623d20 gets positions stretched from the 4:3 area to the window; everything behind it is unchanged.
- **Films** are as large as fits with 1.712:1. The film `intro` has a black frame of its own.
- **Camera distance** moves the camera for the picture only, away from a point 1 unit above the player's feet, and puts it back
  afterwards; the simulation does not notice. It applies while one of these behaviours is active: follow, spline, Wolverine, Iceman
  flying, turning and looking back. A ray through the Havok world (0x6f5f20, collision filter 6, the one of the game's camera) stops it
  0.4 units before a wall; after a wall or another camera it returns slowly. Multiplying the tuning values, the first attempt, worked
  only for Iceman: the levels give the follow camera a distance of their own (+0x24, used when bit 2 of +0x1c is not set), and the
  levels tried with Wolverine (Alk.AlkWOB, AlkWOC, Samurai.SamuraiA, MMold.MMoldWOA) use `xmenSplineCamBehavior`.
- **Shaking** is multiplied in 0x5c76a0. The moved camera takes part in the simulation, so another value can change what happens next
  (seen in Samurai.SamuraiA).
