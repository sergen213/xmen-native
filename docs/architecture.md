# Architecture

`xmen-native` is one 64-bit Linux process. The game's original 32-bit `Xmen.exe` and `msvcr71.dll` are mapped into its lower
4 GiB and executed by the processor in 32-bit mode. Each function they import from Windows leads into native C++.

```mermaid
flowchart LR
    subgraph guest["Guest threads (32-bit code)"]
        exe["Xmen.exe, msvcr71.dll"]
    end
    subgraph api["Native Windows functions (64-bit)"]
        win32["src/win32"]
        d3d9["src/d3d9"]
    end
    subgraph main["Main thread"]
        app["src/app: window, input"]
    end
    subgraph render["Render thread"]
        renderer["src/render"]
        gpu["src/gpu: Vulkan or OpenGL"]
    end
    exe --> win32
    exe --> d3d9
    d3d9 -->|"frame: list of draws"| renderer
    renderer --> gpu
    app -->|"keys, mouse, pads"| win32
```

## From 32 to 64 bit (`src/runtime`)
Guest pointers are plain addresses below 4 GiB, so host code reads guest memory directly. An import is a small piece of guest
code that jumps into the 64-bit code segment, switches stacks and the FS register, and calls a C++ handler. Windows structured
exceptions, including processor faults, are delivered to the guest's own handlers. Very frequent calls stay in 32-bit code
(`src/win32/fast32.S`, `src/d3d9/fast32.S`).

With `XMN_DIRECT=on` (native play only, off by default) a call of an address that ends in such a handler (a rewritten or
hooked function, an import) runs the C++ function at once, on the same guest stack and registers, and a thread whose start
function is one of these begins in C++. The 32-bit shortcuts are then not installed. Only code that nobody has rewritten
is still run through the segment; `XMN_DIRECT=strict` names each such target and its caller in the log.

## Files and settings (`src/win32`)
The game sees `C:\X-Men`, a merged view of the read-only installation, mods and a folder for whatever it writes, and
`C:\Documents` for saved games. The registry is a text file in the format of `regedit`.

## Pictures
The Direct3D 9 front end keeps the device state and turns each draw into a self-contained record; vertex data that changes is
copied at the time of the draw. The render thread gets whole pictures. Classic executes them unchanged. Enhanced adds passes
around them and can draw a picture between two steps of the simulation, because it knows both.

## Time
The simulation has a fixed step of 33 ms. Pictures do not influence it. For tests a manual clock moves only with the steps, so
that equal input gives equal runs.

## What the game layer changes (`src/game`)
A few places in the program are hooked, always after comparing the code with the known version: start options, the picture's
shape (culling, interface, films), time handling, repeated pictures, and guards for known faults. `docs/engine.md` lists every
address.
