# Shaders

`src/shader` turns Direct3D 9 shader bytecode and fixed-function state into GLSL for `gpu::ProgramDesc`. The interface is
`src/shader/shader.h`: varyings, uniform blocks, texture numbers and keys are described there. All functions are pure.

| File | Contents |
|---|---|
| `bytecode.*` | Tokens to a checked list of instructions, `length`, `inspect`, `disassemble` |
| `translate.cpp` | Shader models 1.0 to 3.0 to GLSL |
| `fixed.cpp` | Fixed-function vertex and pixel stage |
| `glsl.*` | Expressions, the `DrawParams` block, fog, alpha test, clip planes, `inject_epilogue` |

## What the generated code looks like
One instruction becomes one statement that reads the old register values. `def` constants are written into the text, the constant
block is as long as the highest constant used (256 or 224 with relative addressing). Members of the blocks have different names in
the two stages (`vc`, `vi`, `vb` and `pc`, `pi`, `pb`), because OpenGL has one name space for a program. A temporary register is
declared at its first full write; if a component is read before it was written, the register starts as zero.

`gl_Position` is `invariant`, so passes with different shaders but the same position code give the same depth.

## Rules that are easy to get wrong
- **Pairs** (`+` in 1.x): both halves read the values from before the pair. The halves are swapped or one goes through a variable.
- **Range of ps_1_0 to 1_3**: registers are limited to -8..8. The translator follows the possible range of every register and
  writes the `clamp` only where a result can leave it. Constants are limited to -1..1 in all of 1.x, also those of `def`. `r0` is
  limited to 0..1 at the end.
- **0 times infinity is 0.** Infinity can only start at `rcp`, `rsq`, `exp`, `log`, `pow` and `lit`; these saturate at the largest
  float. A product with such a value can overflow, so later products with it go through `mulz()`, which returns 0 when a factor is 0.
  Normalising (`x * rsq(dot(x, x))`) and `x * rsq(x)` are recognised as finite and stay plain. With flow control, registers are not
  followed: every product with a temporary register is guarded if one of those instructions occurs. Not covered: an overflow made
  only of ordinary products, and infinities or NaN in constants and vertex data.
- **`mov a0.x`** rounds down in 1.1, `mova` and later versions round to the nearest integer. A constant outside the file reads as 0.
- **Matrix instructions** write as many components as they have rows; `m3x3 r0, ...` leaves `r0.w` alone.
- **Scalar instructions** read the last component of the swizzle; an assembler only accepts a replicated one.
- **`texcoord`** in 1.1 to 1.3 is limited to 0..1 with alpha 1. **`texkill`** looks at xyz in 1.x and at the write mask later. The pixel is
  discarded at the end, so that derivatives of the neighbours stay valid.
- **Projected coordinates** divide by w. `D3DTTFF_COUNT3 | PROJECTED` divides by the third component: the fixed vertex stage copies it to w.
  A vertex shader that writes `oT0.xy` only gets w = 1.
- **`texbeml`** and `BUMPENVMAPLUMINANCE` limit the luminance factor to 0..1.
- **Fog** exists up to ps_2_x, not in 3.0. Order: stages or shader, specular, fog, alpha test. The alpha test compares in steps of 1/255.
- **Colours and `oFog`** are limited to 0..1 before interpolation, except in 3.0.

## Fixed function
- Lighting is in view space with unscaled light directions. Normals use the inverse transpose of the world-view matrix. A material
  source that names a missing vertex colour falls back to the material.
- A texture coordinate of n < 4 components gets a 1 as component n + 1 before a texture matrix. Pre-transformed vertices ignore matrices.
- A stage without a texture reads opaque black. The factor for vertex fog without a mode is the alpha of the vertex's specular colour.
- `D3DTOP_PREMODULATE` multiplies the result with the texture of the next stage. No reference was available for it.
- z of pre-transformed vertices is a depth value; the range of the viewport is taken out before the viewport puts it in again.

## What the caller has to know
- `gl_PointSize` is `oPts * viewport_depth[2]`. Without `oPts` it is `viewport_depth[2]`, so put `D3DRS_POINTSIZE` times the scale there
  when `info.writes_point_size` is false.
- Every vertex stage reads `DrawParams`, and so does every pixel stage up to 2.x.
- `FixedVertexKey::texcoord_index[n]` has to be n for the usual state; its default is 0 for all stages.
- Point sprites (`PixelKey::point_sprite`) read `gl_PointCoord`, which has to be (0, 0) at the top left. With the clip control of `gpu.h`
  OpenGL needs `GL_POINT_SPRITE_COORD_ORIGIN = GL_LOWER_LEFT` for that.
- `vFace` is positive for `gl_FrontFacing`, which has to mean clockwise on the screen.
- Semantics of 3.0 outside COLOR0..1, TEXCOORD0..7 and FOG are numbered within one shader. Two stages agree only if they
  declare the same ones.
- `ret` inside a block of the main program is refused; subroutines may be called up to four levels deep, and only forwards.

## Tests
`tests/shader` has a small assembler (`asm.*`), also for shader texts with `#define`. The numeric tests run the GLSL on Mesa's llvmpipe
without a window, and compile the same text for Vulkan with glslang and validate the SPIR-V. They refuse to run on a graphics
card. `xmn_shader_fuzz` feeds changed bytecode and random keys under the address and undefined behaviour sanitizers.

With `XMN_GAME_DIR` set to the folder of the game, all its shader texts are assembled, translated, linked with the other stage and
compared with an interpreter in the test, on random input.
