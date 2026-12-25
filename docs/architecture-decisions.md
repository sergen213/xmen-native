# Architecture decisions

## 1. The original program runs inside a native process (24 December 2026)
`Xmen.exe` (32-bit, fixed base, no relocations) is mapped into our 64-bit process and executed through a 32-bit code segment.
`msvcr71.dll`, which the game brings along, runs the same way, so the C runtime and C++ exceptions behave exactly as before.
Windows, Direct3D 9, DirectSound and DirectInput are native C++. Wine is used for reference captures only.

**Until decision 5 is carried out, the original program still runs. Documents and reports must say so.**

## 2. Our own Direct3D 9 front end instead of DXVK
The front end records every picture as a complete list of draws, and a render thread executes it on Vulkan 1.3 or OpenGL 4.5.
Reasons: DXVK has no OpenGL output; a 64-bit host needs its own 32-bit COM objects and low memory for locked buffers anyway; and
the whole list of a picture is what enhanced lighting, frame interpolation and comparisons with the original need. The game
uses a small part of Direct3D 9 (docs/reference-baseline.md).

## 3. Shaders become GLSL
Shader bytecode and fixed-function state are translated to one GLSL dialect, which OpenGL compiles directly and Vulkan
through shaderc.

## 4. Jolt Physics replaces Havok (decided by the user, 25 December 2026)
The native game uses [Jolt Physics](https://github.com/jrouwe/JoltPhysics) (MIT), as the owner's projects golazo99, pusu-uyanis-linux and toyota-trafik-oyunu do:
a pinned release, linked statically, in its cross-platform deterministic mode, visible to one module only (`src/physics`). This replaces the earlier
decision to keep Havok, and the sentence in `goal.md` section 10 against an automatic replacement.

- The game code speaks to `src/physics/physics.h`, an interface of our own: bodies, shapes, rays and casts, areas, character movement, ragdolls, contacts.
- While the rest is being rewritten, that interface is served by the original Havok code. So the recorded campaign goes on proving everything else step by step.
- Then Jolt takes its place. From that moment a mission no longer repeats its recorded steps: physics feeds back into the game. The proof becomes: single
  questions (rays, casts, slides of a character, resting places) agree with the original within stated limits, every mission can be won, and equal
  inputs give equal runs.

## 5. The game as native source code (decided by the user; started on 25 December 2026)
The game itself is rewritten as readable C++ that needs no `.exe` or `.dll` of the original. `goal.md` section 0 holds the rule. The current runtime is the
reference: original and new functions run side by side on the same state, function by function, and the game stays playable in between.

- The user first wanted this version finished and packaged, then asked for the rewrite at once.
- The recorded campaign is the test: missions 1 to 24 must repeat their course step by step. A run takes about three minutes.
- Those runs also tell which functions the game enters: 13,534 of 20,863. The others come last.
- The rewritten functions are published with the rest of the source (decided by the user, 25 December 2026). Game files and decompiler output are not.
