# Direct3D 9 front end

`src/d3d9` gives the game its `IDirect3D9` and everything below it. Nothing is drawn there: the calls of one picture become a
`Frame` (`frame.h`), a complete list of draws and copies that the render thread executes (`docs/rendering.md`).

| File | Content |
|---|---|
| `device.cpp` | `IDirect3D9`, the device, state blocks, capabilities |
| `resources.cpp` | textures, surfaces, volumes, buffers, declarations, shaders, queries |
| `draw.cpp` | device state to pipelines, uniform blocks and draws; clears; submission |
| `fast.cpp`, `fast32.S` | the most frequent setters as 32-bit guest code |
| `formats.cpp` | formats of the game's data and their conversion |

## Rules of the implementation
- **One lock.** Every host function holds `g_lock` (`Lock`), so the device can be used from several guest threads.
- **Two counts.** An object lives while the game holds references (`ComObject::refs`) or the device, a state block or a surface uses
  it (`private_refs`). Surfaces and volumes of a texture share the count of the texture. The device does not count its resources:
  its `Release` returns 0 while some are alive, and they may be released later.
- **Order is everything.** Uploads, clears, copies and draws are commands in call order. An object ends with a Destroy command, so
  whatever was recorded before stays valid.
- **The guest writes into a copy.** Locks return guest memory; the data goes into the frame at Unlock. A texture that the GPU has
  written (render targets, `StretchRect`, `ColorFill`) is read back at the next lock, which submits a partial frame and waits.

### Dynamic buffers
The game declares nearly all buffers `D3DUSAGE_DYNAMIC` and writes most of them once. Draws copy the vertices and indices they use
from guest memory into the frame, so the lock flags do not matter: `DISCARD`, `NOOVERWRITE` and 0 all give the right picture. A
buffer that stays unchanged for three pictures moves to GPU memory. A later write brings the copies back at once, and the next move
needs twice as many quiet pictures.

When a stream comes from the frame, only the range given by the draw call is there. All other streams of the draw are moved by the
same number of vertices, and `base_vertex` makes up for it. The ranges the game passes (`MinVertexIndex`, `NumVertices`) were checked
against 800,000 of its indexed draws in Alk.AlkWOB: all correct.

### Guest-side setters
About 90 % of the game's calls only store a value. A switch from 32-bit to 64-bit code and back costs more than that, so twelve
setters run as guest code: render, stage and sampler states, transforms, float constants, textures, streams, indices, declaration
and shaders. Values go directly into `State`, which lies in guest memory for this purpose. Objects are left in a slot and assigned by
the next host call, before it does anything else; so `SetTexture` followed by `Release` is safe. The ordinary functions take over
while a state block is recorded, for arguments that must be refused, and for the whole run when `XMN_TRACE` is set.

## Behaviour worth knowing
- Stream 0 and the indices are unset after `Draw...UP`. Declared streams without a buffer read (0, 0, 0, 1).
- A draw with no primitives succeeds and does nothing.
- `Clear` obeys viewport and scissor rectangle, not the colour masks. Asking for depth without a depth buffer fails and clears nothing.
- Destination alpha counts as one in targets without alpha (`X8R8G8B8`, `R5G6B5`), although the memory behind them has some.
- A texture stage that needs a texture and has none passes on the colour of the stage before it.
- `DISCARD` means nothing for buffers that are not dynamic.
- A query that is issued again before its answer arrived never returns the older answer.

## Not supported
`GetDC`, `ProcessVertices`, patches, more than one swap chain, more than four vertex streams or eight pixel samplers in one draw,
palettes, sRGB writes (reported as missing), `GetNPatchMode`. Event queries are always finished. `Reset` accepts resources that
Direct3D would want released first. `GetFrontBufferData` returns the back buffer.

## Tests
`tests/d3d9` calls the objects through their vtables from a guest thread, as the game does. `test_d3d9` checks the recorded frames;
`test_d3d9_pixels` draws small scenes through `src/render` on llvmpipe and compares pixels.

## Cost
Alk.AlkWOB at its first message box, 1000 draws per picture, frames discarded. Processor time of the game's thread on a Ryzen 7 5700X3D with a
load average of 133 from other programs, two runs of each version in turn. **Provisional**: to be repeated on a quiet machine.

| Per picture | First version | Now |
|---|---|---|
| Host calls | 11,900 | about 1,300 |
| Data in the frame | 3.4 MB | 1.6 MB |
| Host code: front end, copies, thunks | 2.07 ms, 2.08 ms | 0.84 ms, 1.02 ms |
| Guest code, with its half of the switches | 1.99 ms, 1.97 ms | 1.32 ms, 1.56 ms |

With a load of about 105 the host code took 0.67 ms. What is left is mostly `record()` (0.27 µs per draw), the switches of the draw
calls themselves and copies of vertex constants.
