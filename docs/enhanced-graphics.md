# Enhanced graphics

`src/render/enhanced` is a library of passes over `gpu::Device` (Vulkan and OpenGL). `Pipeline` runs them around the game's own draws;
`Graphics` in `src/core/config.h` switches each one. With every option off, as in Classic, no call reaches the device.

**State:** connected to the game through `render::Enhancer` (`src/render/enhance.cpp`) and tested with recorded frames of seven levels and
with short live runs. The interface, films, menus and black bars are not touched. Ray tracing has only run on a software driver.

## Order

| Call | Passes |
|---|---|
| `begin_picture()` | next picture; `jitter()` is the sub-pixel shift for the draws of the 3D scene (TAA only) |
| `opaque_done()` | distance, normals, ambient occlusion, contact shadows, bounced light, reflections, then one blend into the scene |
| `scene_done()` | TAA, light in the air, bloom, exposure and tone curve, SMAA or FXAA, sharpening, then the result into the scene |
| `hdr_light()` | HDR windows only: the finished picture with the interface as linear light, 1.0 = 80 cd/m² |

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
| Reflections | Depth, the opaque picture; half size; 12 m | The game gives no roughness. Only what the `material` picture marks reflects, with one roughness for all |
| Light in the air | Lights with a position, depth; a quarter of the size | Uniform dust, only near lamps that are seen. Low: no shadows. High: shadows of things on the screen. A sun is left out |
| Bloom | The finished scene, from about 72 percent brightness | In addition to the game's own glow |
| Tone curve (ACES, AgX) | The inverse curve turns display colours into light, the curve turns them back | Alone it changes nothing (at most 1 of 255). It shapes what other passes add |
| Exposure | Option; automatic: log average of the picture, centre first | Works only with a tone curve. Makes up 25 percent of the difference to a middle picture, at most 0.35 stops brighter or 0.175 darker |
| FXAA, SMAA | Colour | SMAA is version 1x, preset High |
| TAA | Sub-pixel shift, depth, both cameras | Characters are left out; other moving things are limited to the colours around them |
| Sharpening | RCAS of FSR 1 | |
| Soft particles | `scene_distance()` and a few lines at the end of the game's pixel shader (`soft_particles.h`) | Not for unusual blend equations; then the draw stays as it is |
| HDR | Highlights of the tone curve above 70 percent | Needs a tone curve. The gain vanishes where the interface covers the scene, also under translucent parts |

## What comes from the game
`SceneReader` (`src/render/scene.cpp`) reads each vertex shader once and finds out which constants hold the matrix, lights and eye.
Nothing depends on fixed register numbers.

| Thing | Source | Limits |
|---|---|---|
| Lights | Constants of the lit draws, moved to world space, each once | The game names only lights of what it draws; they fade in within 0.25 s and out within 1 s. Many are invisible fill lights, so air glows only where something bright is seen near the lamp |
| Fog | Parameters of the draws | Darkening a surface leaves the fog in front of it alone |
| Character shadows | The light in the game's shadow volumes, one tile of a shadow map for each character | Only characters cast: the light of the levels is painted into them already. The game's volumes are left out. A character that is not drawn, or fades, casts from the shape of its volume, which is a little simpler |
| Shiny surfaces | Draws that the artists gave a mirrored picture, with the strength from the texture | Nothing else reflects. Characters do not |
| Ice | Draws with the known ice textures (by content) | Refraction shows the solid scene only, not other transparent things |
| What moves by itself | The character draws, in blue of the `material` picture | TAA uses no earlier pictures there, so characters have no ghost; their edges are as smooth as MSAA makes them |

The world's y axis points down.

## Ray tracing
`RayScene` builds the geometry from the solid draws: still meshes once, characters bent on the CPU for each picture. With `ray_query`,
`RayTraced` replaces ambient occlusion, character shadows, reflections and bounced light; without it `notes()` names the stand-ins.
What a ray meets has the colour of the picture where it is on the screen, else the average vertex colour of its mesh. Geometry that the
game leaves out because the camera cannot see it is missing for rays too.

Tested on lavapipe only. **Not tested on hardware**: the GTX 1080 Ti has no ray query. No speed is known.

## HDR
`display.hdr` asks for an HDR window (Vulkan only): HDR10 when the desktop offers it, else linear scRGB, else an ordinary one.
`Device::color_space()` tells which one it is, `peak_nits()` how bright the display gets as far as the desktop says; 1000 cd/m² is
assumed when it does not. A change needs a restart of the game.

Every picture, also Classic, films and menus, goes through `hdr_light()`. White is `display.paper_white` (200 cd/m², 80 to 500). Only
highlights of the 3D scene go beyond it, and only with a tone curve; not where the interface covers them. `Presenter` scales the light
and writes it in the units of the window as the last step. With an ordinary window none of this runs. Saved pictures are ordinary ones.

Tested in a private KWin session with software drivers: an HDR10 window shows the same picture as an ordinary one, up to 6 percent
darker in the middle tones; the brightest parts are lower because that desktop has no HDR screen. **Not tested on an HDR display.**

## Pictures
What Classic and the presets look like side by side:
- Laboratory (`Alk.AlkWOB`): soft shadows that begin at the feet replace the hard black shapes; the metal floor mirrors the consoles faintly.
- Old tunnels (`Alk.AlkNCA`): lamps have a small glow in the dust, the picture is a little brighter.
- Statue (`Statue.StatueB`): boards darken where characters stand; the lit canvas and the night sky keep their colours.
- Garden (`Samurai.SamuraiA`): darker corners between the bamboo; blades and lanterns glow slightly more.
- Power plant (`Nuclear.NuclearA`): the bright sky makes exposure darken the picture by about a tenth.
- Tunnel (`Chase.ChaseA`): fog and the blue trail stay as they are; the ice slide bends the ground behind it.

## Speed
GTX 1080 Ti, Vulkan, 2560 x 1440, recorded frames drawn 60 times, average of the last 30, sum of the enhanced passes. The computer was
busy with other work.

| Frame, samples | Medium | High | Ultra |
|---|---|---|---|
| `Alk.AlkWOB`, 2 | 2.53 ms | 3.84 ms | 6.11 ms |
| `Alk.AlkWOB`, 4 | 2.32 ms | 3.93 ms | 6.12 ms |
| `Samurai.SamuraiA`, 2 | 2.07 ms | 3.63 ms | 5.54 ms |
| `Statue.StatueB`, 2 | 1.96 ms | 3.20 ms | 5.02 ms |

The aim is 4 ms for High and 8 ms for Ultra. An earlier run gave 4.63 ms for High with 4 samples, so the margin of High is small.
Largest passes of Ultra: bounced light 1.4, character shadows 1.0, light in the air 0.5, reflections 0.5. The shadow maps themselves
take 0.05 ms. OpenGL was measured with a made-up scene only and was at most 5 percent slower.

With the picture rate limited to 30 the card lowers its clock and the same passes take longer: 5.0 ms for High instead of 3.3, 7.5 ms
for Ultra instead of 5.2 (laboratory, 2 samples or 4).

## Long runs
Six missions of the campaign (1 to 5 and 11), 105 seconds each, in Classic, High and Ultra on the GTX 1080 Ti: one picture for each step
of the game, at its real speed, 2560 x 1440. No fault of the card and no renderer error. Memory stood still after the level was loaded
(video memory about 0.7 GB in High and 1.1 GB in Ultra, program about 0.5 GB). These were separate programs of 105 seconds, not one of ten minutes.

Every picture was compared with the same step in Classic: a place that changes for one picture while Classic stands still is flicker. That
found lamps that went dark for one picture, and smoke that vanished between two steps. What is left is up to 14 of 255 at places where
the shadow of a fast limb or a dark edge passes; Classic does not draw those.

## Tests
`tests/render_enhanced` draws rectangles with a camera like the game's, casts rays through them on the CPU, and compares distance,
normals, the place of reflections, shadows (against the geometry), light in the air (against the integral), rays, tone curves, PQ values and edges (against 64 samples a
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
- Motion of characters for TAA.
- Ray tracing on hardware.
