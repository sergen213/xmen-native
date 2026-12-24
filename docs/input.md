# Input

Addresses belong to `Xmen.exe` 444ddaa60ee7. The model comes from reading the code. "Measured" means seen
in the original program running in our host, without pictures, with input from the host's functions. Nothing was compared with Windows or Wine yet.

## What the game does

Everything runs through one object of 0x12a8c bytes, the input manager of the PC port, at `[0x8e0470]`.

| Step | Address | Read from the code |
|---|---|---|
| Load | 0x62a200 | `LoadLibrary("<system>\dinput8.dll")`, `GetProcAddress("DirectInput8Create")` |
| Create | 0x62bfc0 | Version 0x800, `IDirectInput8A` |
| Find devices | 0x62bc10 | `EnumDevices(GAMECTRL, ATTACHEDONLY)`, up to 10 controllers, then keyboard and mouse |
| Add a controller | 0x62b9c0 | Format, cooperative level, axis ranges, one constant force |
| Read | 0x62b400 | Immediate state of all devices, never buffered data |
| Watch for a lost controller | 0x613ff0 | `Poll`, then `Unacquire` and `Acquire` until it works. Runs in menus only (measured) |

| Device | Format | Cooperative level | State |
|---|---|---|---|
| Keyboard | `c_dfDIKeyboard` | 0x16: foreground, shared, no Windows key | 256 bytes |
| Mouse | `c_dfDIMouse2`, relative | 0x06: foreground, shared | 20 bytes |
| Controller | `c_dfDIJoystick2`, absolute | 0x05: foreground, exclusive | 272 bytes, every axis set to -1000..1000 |

- **When controllers are found.** The first search, at start, may not add any (0x62c031). The window procedure searches again with
  permission to add on every `WM_SETFOCUS` (0x623ddd), unless the program is inactive (`[0x49cf330]`). A new controller is otherwise
  noticed only after a lost one: the game shows a message, and Space searches again (0x4a7090).
  `WM_SETFOCUS` before `DirectInput8Create` would read a null pointer. The window is created invisible, so it must come with `ShowWindow`.
- **Rate.** The game reads its input once per step of 1/30 s (0x449840; measured: about 30 per second at any picture rate). The mouse counts of a step do not depend on the frame rate.
- **Dead zone.** 250 of 1000, for each of the first six axes alone, without rescaling (`[manager+4]`, set at 0x623ef0).
- **Mouse.** Counts times `(MouseSensitivity * 0.005)^2 + 0.02` (0x61f8a0); the default setting is 50. When an axis stands still, half of its last
  value is used once more and halved again in each step (0x62b400, `[manager+0]`).
- **Menus** read keys and controllers through DirectInput and the pointer through window messages (0x6261d0). `[0x8e02d6]` is 1 in menus.
  The wheel scrolls lists. In text fields (`[0x8e02ac]`) letters come from key codes plus `ToUnicode` (0x613ff0).

### Control codes

A binding is a pair of type and code. Types: 1 keyboard, 2 mouse, 3 to 12 controller 0 to 9.

| Type | Codes |
|---|---|
| Keyboard | DirectInput key code |
| Mouse | 0 wheel, 1 wheel up, 2 wheel down, 3 y, 4 x, 5 up, 6 down, 7 left, 8 right, 9 to 11 left, right, middle button |
| Controller | 1/2 x +/-, 3/4 y, 5/6 z, 7/8 x rotation, 9/10 y rotation, 11/12 z rotation, 13 to 16 sliders, 17 to 20 POV right, left, down, up, from 21 on buttons |

Each action has six places. The first two are the columns of the control screen; the game stores them as DWORD `type << 16 | code` in
`HKCU\Software\Activision\X-Men The Official Game\Profile<n>\Controls\<Wolverine, NightCrawler or Iceman>\<ACTION><1 or 2>` (0x61ec70, 0x61f1d0).
A place without a binding holds 0xffff. The other places are fixed (0x61ed50): Escape and the start button pause, and the mouse moves the camera of
Wolverine and Nightcrawler. For Nightcrawler left and right of the mouse are bound to the opposite camera actions. Iceman has no mouse axes.

### Default bindings

The game picks one of five tables of 38 entries by the product GUID of the first controller (0x61dae0): 0x831450 no controller, 0x832ae0 Xbox 360
(045e:028e), 0x834170, 0x835800, 0x836e90 others. A profile that was saved without a controller has no controller bindings later either.

| Key | Xbox 360 | Wolverine | Nightcrawler | Iceman |
|---|---|---|---|---|
| W A S D | Left stick | Move | Move | Move |
| Space | A | Jump | Jump | Boost |
| K | B | Area attack | Teleport to enemy | Hailstorm |
| J | X | Quick attack | Punch | Ice beam |
| L | Y | Heavy attack | Kick | Ice shield |
| ; | LB | Fury | Target lock | Brake (pad: RB) |
| Left Shift | RB | Block | Quick teleport (without pad also left mouse button) | Target (pad: LB) |
| U | RT (Iceman LT) | Claws, heal | | Camera lock |
| I | RT | | Shadowmeld, heal | Turn around |
| O | LT (Iceman right stick button) | Team mate | Team mate | Look back |
| H | Right stick button | | Centre camera | |
| Arrows | Right stick | Camera | Camera | |

The Xbox 360 table binds the game's "camera right" to the left half of the right stick and "camera up" to its lower half; the tables of the other
controllers do the opposite. "Camera up" lifts the camera, so the player looks down. Measured, where the player's view turns to:

| Input | Wolverine | Nightcrawler |
|---|---|---|
| Xbox 360 stick right | **left** | right |
| Right arrow | right | **left** |
| Mouse right | right | right |
| Xbox 360 stick up | up | up |
| Up arrow, mouse up | down | down |

Iceman's view did not react to stick, arrows or mouse.

### Vibration

`Options/GamePlay/Dual_Shock` turns it on. The game has two motor speeds from 0 to 65535 and turns them into one endless constant force on two axes:
the direction is (left, right), the strength their length, up to 1.41 times the nominal maximum (0x62ad00). Both are scaled by the
`dwFFForceResolution` of the axes and cut to integers. Speed 0 for both stops the effect. The Xbox 360 driver of the time offered no force
feedback to DirectInput, so that controller did not vibrate.

## What the port does

`src/win32/dinput8.cpp` implements `IDirectInput8`, `IDirectInputDevice8` (A and W) and `IDirectInputEffect`; `src/win32/input.h` is its host side.
Not offered, with the documented error: action maps, effect files, condition and custom forces.

- **Focus.** Losing it releases all keys and takes the devices away: `DIERR_INPUTLOST` until the game tries to acquire them, then
  `DIERR_NOTACQUIRED`. The host sets the focus before it posts the window messages.
- **Mouse.** Counts are summed, fractions are kept for the next motion.
- **Controllers** always look like an Xbox 360 controller, so the button order and the default bindings are fixed. All controllers drive the first slot, and
  the one used last is in charge. Controllers unknown to SDL get a common layout; `SDL_GAMECONTROLLERCONFIG` can correct it.
- **Unplugging** is reported after the next complete read, so that in menus the game notices the loss. In play it just goes on without the controller.
  Plugging in again restores it in both cases (measured).
- **Motors.** The two speeds are recovered from the force and scaled by the vibration setting. Measured with the game's own routine 0x62ad00:
  (65534, 0), (0, 65535) and (32766, 16384) arrive as 1.0/0, 0/1.0 and 0.5/0.25.
- **Bindings** (`src/app/gamepad.*`) go from a physical control to an action, and from there to the control that the Xbox 360 table has for it. The camera
  actions of our settings mean the direction in which the player looks, and by default the right stick passes unchanged, as in the original. Bindings
  changed in the game's own menu come on top. `Gamepads::mirror_camera` corrects the reversed stick of Wolverine; the Classic profile leaves it off.
- **Dead zones** are round and rescaled to start at the game's 25 %.

| Option (`input::Options`) | On | Off (Classic) |
|---|---|---|
| `pad_always_listed` | The first slot exists from the start, so controllers can be plugged in at any time. The game then uses the Xbox 360 table, in which Nightcrawler's left mouse button has no default. | Only connected controllers |
| `announce_pads` | A new controller makes the host post `WM_SETFOCUS` | The player has to leave the window and return |
| `keep_short_presses` | A key pressed and released within one step is seen once | Missed, as in the original |

`tests/win32/dinput_test.cpp` drives the objects on a guest thread and the controllers through SDL's virtual joystick. Real controllers, the Steam Deck and
vibration during a fight are not tested.
