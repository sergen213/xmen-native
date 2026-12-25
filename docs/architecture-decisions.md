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

## 4. Havok stays the original's
The physics library is part of `Xmen.exe` and runs unchanged. Jolt is not used in this version.

## 5. The game as native source code (decided by the user; started on 25 December 2026)
The game itself is rewritten as readable C++ that needs no `.exe` or `.dll` of the original. `goal.md` section 0 holds the rule. The current runtime is the
reference: original and new functions run side by side on the same state, function by function, and the game stays playable in between.

- The user first wanted this version finished and packaged, then asked for the rewrite at once.
- The recorded campaign is the test: missions 1 to 24 must repeat their course step by step. A run takes about three minutes.
- Those runs also tell which functions the game enters: 13,495 of 20,778. The others come last.
- Open: Havok 3, and the publication of reconstructed code, which only the user can decide.
