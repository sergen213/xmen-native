# X-Men Editor

`xmen-editor` shows what is in your own copy of the game and makes mods for it. It never writes to the installation. Changes live in a
project folder of yours; an export turns them into a mod that the launcher installs. `xmen-editor --help` lists all options.

## Looking
The left side has the levels in the order of the campaign, and all files with a search and a filter. Archives (`.zal`) unfold there.

| Opens | Shows |
|---|---|
| Level | All its scenes; lights, places, particles, walk grids, paths and collision can be shown (`Show`). Click to choose, F to frame. Right mouse button with W A S D Q E to fly, middle button to shift, wheel to go closer |
| Model, character | Levels of detail, materials, bones and weights, collision, shadow mesh; animations, also two blended |
| Textures, interface packages | Pictures with channels and smaller levels, export as PNG |
| Sounds | List, wave form, playback, export as WAV |
| `.xml`, `.xbf` | Values with search, the text, and the compiled form |
| Shaders (`shaders/`) | The instructions, and the GLSL that `xmen-native` makes of them; also what an edited text would become |
| Movies, saves, others | What the readers know about them, and the bytes |
| Frame of the game | A folder written by the script command `dump` of `xmen-native`: draws, passes, textures, programs |

Levels look as in the game, but without its moving lights, shadows, glow and particles.

## Changing
The first change asks for a project folder. All changes can be undone, are listed at the lower right, and are saved every 20 seconds as
a recovery copy beside the project.

| Change | Notes |
|---|---|
| Values in `.xml` files | The game opens the `.xml`; the mod also gets a matching `.xbf`. A number must stay a number |
| Textures | PNG or TGA. The size may differ; it is brought to powers of two and compressed like the original |
| Objects | Move, turn, copy, remove. Removed objects stay in the file, invisible and not solid: the program crashes when it leaves a level that lacks one |
| Lights | Move, colour, strength, range, angles, copy, remove. They light characters and part of the scenery; most scenery has baked light |
| Places, particle systems | Move and turn; places are where characters start and cameras stand |
| Materials | Texture and colour. Surfaces with baked light do not use the colour |
| Own models | `.obj`, `.gltf`, `.glb`, pictures as PNG. Collision: none, a box, or a convex hull |

Not possible: collision with the exact shape of an own model, because the game wants code from the Havok tools for it; animations and
characters of your own; sounds, movies and interface layouts.

`Test in game` starts `xmen-native` with the mod in the open level. It uses settings and saves of its own below `.test` in the project.

## Projects and mods
`project.json` holds only the changes; pictures and models are copied beside it. The exported mod (folder or `.zip`, format in
`src/installer/mods.h`) contains whole files, and so parts of the game. **Use the mod yourself; share the project instead.** It becomes
the same mod with the other person's copy of the game.

    xmen-editor --new-project DIR my-mod "My mod"
    xmen-editor --set-value DIR assets/Tuning.xml "Menu[Name=Wolverine] > Menu[Name=GroundState] > Variable[Name=RunSpeedMax]" Value 8
    xmen-editor --export-mod DIR --out my-mod.zip
    xmen-native --install-mod my-mod.zip

## Code and tests
`src/editor`: `write` changes the game's files, `project` keeps the changes, `Overlay` applies them for the views and for the export
alike, `level` and `views` make pictures of scenes, `*_tab` are the parts of the window.

- `tests/editor`: writers, projects and import with made-up data; no game files.
- `--check-levels [campaign]`, `--check-models`: open and draw everything in the installation.
- `--ui-shot FILE.png --script FILE`: the window without a display. Commands: `move`, `click`, `rclick`, `drag`, `wheel`, `key`, `type`,
  `wait`, `shot`.
