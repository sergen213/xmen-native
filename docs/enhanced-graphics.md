# Enhanced graphics

`src/render/enhanced` is a library of passes over `gpu::Device` (Vulkan and OpenGL). `Pipeline` runs them around the game's own draws;
`Graphics` in `src/core/config.h` switches each one. With every option off, as in Classic, no call reaches the device.

**State:** tested with hand-made scenes only. No recorded frame of the game has gone through these passes yet, so strengths and
distances are first guesses. What is still missing is listed at the end.

## Order

| Call | Passes |
|---|---|
| `begin_picture()` | next picture; `jitter()` is the sub-pixel shift for the draws of the 3D scene (TAA only) |
| `opaque_done()` | distance, normals, ambient occlusion, contact shadows, bounced light, reflections, then one blend into the scene |
| `scene_done()` | TAA, light in the air, bloom, exposure and tone curve, SMAA or FXAA, sharpening, then the result into the scene |
| `hdr_signal()` | the finished picture with the interface as PQ, BT.2020 |

`SceneInput` holds colour, depth, camera, viewport as recorded (with Direct3D's half-pixel shift) and lights. One unit of the world is
about one metre (`Tuning.xml`: running speed 5.95, camera distance 6.2); `SceneInput::metre` changes that.

- History starts anew when the caller says so, after pictures without a 3D scene, and when the camera turns by more than 35 degrees,
  moves more than 5 m or zooms by more than a quarter between two pictures.
- Multisampled targets: depth is read from the first sample. The opaque stage is blended so that each sample keeps its own colour.
  `scene_done()` writes one colour to all samples.
- Targets below 64 x 64 are left alone. Without a perspective camera only passes that need no depth run.
- `timings()` gives the GPU time of each pass, `notes()` the options that something simpler stands in for.

## What each effect is made from

| Option | Derived from | Limits |
|---|---|---|
| Normals (internal) | Differences of depth, on the side that continues the surface | Flat for each triangle. Noise far away, from the 24 bits of depth |
| SSAO, GTAO | Depth, normals; half size; 0.9 m and 1.6 m | Knows nothing off the screen or behind things. The game's colours contain ambient and direct light together: bright pixels are assumed to be lit directly and get less |
| Contact shadows | Depth and up to four lights; half size; 0.35 m | Nothing without lights in `SceneInput`. The share of a light is estimated from its strength against a fixed ambient light |
| Bounced light (GI) | The opaque picture as light, depth, normals; half size; 5 m; joined over 16 pictures | Only what is on the screen gives light. The colour of a surface is guessed from its lit colour, so dark corners receive too little |
| Reflections | Depth, the opaque picture; half size; 12 m | **Guess:** the game gives no roughness. Only even, level floors within 35 m reflect, 4 percent at a right angle. A `material` picture replaces the guess |
| Light in the air | Lights with a position, depth; a quarter of the size | Uniform dust. Low: no shadows. High: shadows of things on the screen. A sun is left out until there are shadow maps |
| Bloom | The finished scene, from about 72 percent brightness | In addition to the game's own glow |
| Tone curve (ACES, AgX) | The inverse curve turns display colours into light, the curve turns them back | Alone it changes nothing (at most 1 of 255). It shapes what other passes add |
| Exposure | Option; automatic: log average of the picture, centre first | Works only with a tone curve. Makes up 35 percent of the difference to a middle picture, at most 0.8 stops |
| FXAA, SMAA | Colour | SMAA is version 1x, preset High |
| TAA | Sub-pixel shift, depth, both cameras | Moving things need a `motion` picture; without it they are only limited to the colours around them |
| Sharpening | RCAS of FSR 1 | |
| Soft particles | `scene_distance()` and a few lines at the end of the game's pixel shader (`soft_particles.h`) | Not for unusual blend equations; then the draw stays as it is |
| HDR | Highlights of the tone curve above 70 percent | Needs a tone curve. The gain vanishes where the interface covers the scene, also under translucent parts |

Ray traced choices fall back to GTAO and the screen-space passes.

## Speed
GTX 1080 Ti, 2560 x 1440, `enhanced_bench`, averages of 60 pictures of a small scene. Median and range of three
runs while other programs used the graphics card too; one earlier run under heavy load gave twice the time for every pass.

| Preset | Vulkan | OpenGL | Largest passes on Vulkan (ms) |
|---|---|---|---|
| Low | 0.32 ms (0.29 to 0.32) | 0.34 ms (0.31 to 0.36) | FXAA 0.15, depth 0.11, store 0.06 |
| Medium | 1.64 ms (1.57 to 1.64) | 1.64 ms (1.63 to 1.93) | SMAA 0.36, bloom 0.32, ambient occlusion 0.24 |
| High | 3.20 ms (3.08 to 3.21) | 3.25 ms (3.24 to 3.29) | reflections 0.56, ambient occlusion 0.38, SMAA 0.34 |
| Ultra | 5.32 ms (5.32 to 5.56) | 5.56 ms (5.37 to 5.71) | global illumination 1.32, reflections 0.58, volumetric light 0.54 |

The aim was 4 ms for High and 8 ms for Ultra. The scene has one sun and eight lamps; contact shadows and light in the air depend on how many there are.

## Tests
`tests/render_enhanced` draws rectangles with a camera like the game's, casts rays through them on the CPU, and compares distance,
normals, the place of reflections, light in the air (against the integral), tone curves, PQ values and edges (against 64 samples a
pixel). Each option is also tested alone, with and without multisampling. Both interfaces, software drivers. `LVP_ICD` names lavapipe's
manifest; `XMN_FX_PICTURES=folder` saves the pictures.

## Origin
Adapted from projects of the same owner under GPL-3.0:
- FleshFeast (`src/renderer`): horizon search, 4 x 4 smoothing, screen-space reflection walk, phase function of the dust, set-up of SMAA.
- AirXonix (`runtime/axy-runtime/renderer`): bounce from the horizon search, temporal and spatial filter, TAA, bloom, FXAA, RCAS.
  Its `fxaa.comp` mixes up horizontal and vertical edges and hardly smooths; that is corrected here.

From others, MIT: SMAA (Jimenez et al., `smaa/LICENSE.txt`), RCAS (AMD FidelityFX). AgX follows Troy Sobotka's curve, ACES the fit by
Krzysztof Narkowicz.

## Not done yet
Real shadow maps, improved ice, ray tracing, lights read from the game's constants, motion and material pictures from the recorded
draws. All need recorded frames. `Pipeline` is not connected to `render::Hooks` yet.
