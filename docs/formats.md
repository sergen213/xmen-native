# File formats

What the files below `assets` contain and how sure we are. `src/formats` reads them, `tools/` shows them.

Marks: **C** confirmed (the parser checks it in every file, or the loader in `Xmen.exe` at the given address does it), **B** seen in
the bytes of all files but not followed in the program, **H** hypothesis. All numbers are little-endian. Offsets are hexadecimal.

## Result over the supplied installation

`xmen-asset-info .local/game/X-Men` (24 December 2026, also under ASan and UBSan). Archive entries count like files.

| Kind | Extension | Files + entries | Read | Failed |
|---|---|---|---|---|
| Archive | .zal | 161 | 161 | 0 |
| Textures, materials | .txr | 254 | 254 | 0 |
| Bitmaps | .zmp, TBMP, .tga, .raw | 48 | 48 | 0 |
| Xbox textures | .xpr | 3 | 2 | 1, volume texture `wave.xpr`; the program does not name this file |
| Geometry | .geo | 254 | 254 | 0 |
| Instances | .ins | 234 | 234 | 0 |
| Characters | .zit in `Players`, `npc.zal` and others | 41 | 41 | 0 |
| Animations | .nad, .zan, entries | 1113 | 1053 | 60, damaged in the original (see below) |
| Blend times | .mad | 13 | 13 | 0 |
| Walk grids | .nav | 34 | 34 | 0 |
| Scene data | .dat | 257 | 257 | 0 |
| Scenes, index | .zit, .zix | 514 | 514 | 0 |
| Compiled XML | .xbf | 875 | 875 | 0 |
| XML | .xml | 875 | 874 | 1, `AIAttack/GiaSent.xml` has a value without quotes; its .xbf is fine |
| Texts | .zst | 6 | 6 | 0 |
| Sound banks | .zss, .zsd | 194 | 194 | 0 |
| Movies | .sfd | 43 | 43 | 0 |
| Interface | .zif in `uilib.zal`, .pkg, .abc | 31 | 31 | 0 |
| Empty `FORM` | | 190 | 190 | 0 |

Only identified, not parsed: SQLite databases (.db, 135), Havok data (`penshape.dat`, 3), `shaders.dat` (Xbox shader code), plain
text, `dsstdfx.bin` and `scratchimg.bin`.

## Common ground

- **Chunks (C, `0x44a970` registers the handlers, `0x449fc0` opens).** Four letters, u32 size of the data, data. No padding between chunks.
  Unknown chunks are skipped by the game. A resource file is one `FORM` chunk. Many files are longer than the chunk says: the
  tools wrote over older files, the rest is garbage (**B**).
- **`ZLZO` (C, `0x446f60`).** u32 size after decompression, then one LZO1X stream. Its content is a chunk that takes its place. Up to
  seven unused bytes can follow the stream.
- **Names are hashes (C).** 28-bit PJW hash of the upper-case name (`0x407690`). The 74,165 rows of the .zix files and the 39,059
  names in the .db files all agree with it. The .db files are left-over tool databases with name, hash, kind and author path: the
  best dictionary for hashes, but nothing in the program names them.
- **Axes (C by data).** x right, **y down**, right-handed: characters stand with their head at negative y, gravity has a positive y,
  and lettering in the levels is not mirrored. Triangles are counter-clockwise seen from outside. Quaternions are x y z w and turn
  with `q v q*`; "no rotation" is stored as w = -1.

## .zal: archive (C)

`ZDIR` chunk with the directory, then the entries, aligned to 64 bytes (compressed archives: 16).

| Chunk | Content |
|---|---|
| `DIDF` | u32 count, u32 flags: 1 = entries compressed, 2 = has names |
| `GRID` | u32 id for each entry: hash of the name |
| `DLEN` | u32 size after decompression in the low 28 bits; high bits 5 or 6, meaning unknown |
| `OFST` | u32 offset in the file |
| `CLEN` | u32 stored size, same high bits; only in compressed archives |
| `NAME` | names, each with a zero byte; `uilib.zal` has none |

A compressed entry is a bare LZO1X stream. This agrees with the ZDIR notes of Watto/Game Extractor except for the high bits.

## Textures

**.txr**: `FORM` with `TXRC` chunks and one `SMTL` (materials).

- `TXRC` (C, `0x4800d0`): `TXRH` + the pixels. `TXRH` is 52 bytes: 00 id, 04 u16 width, 06 u16 height, 08 zero, 0c kind 0 to 5
  (**H**), 10 zero, 14 name\[32].
- Pixels: `TXPR` (u32 flag, then an XPR0 file, C `0x4813e0`), `TBMP`/`TZMP` (Windows bitmap; in `TZMP` the fourth byte of a palette
  colour is alpha, **B**, exported pictures look right), `TTGA`. Several bitmaps in one `TXRC` are the mip levels.
- **XPR0** (C): u32 magic, u32 total size, u32 header size, Direct3D 8 texture objects of 20 bytes (common, data offset, lock,
  format, size) up to `ffffffff`, pixels from the header size on. Format word: bits 8-15 pixel format (0c DXT1, 0e DXT3, 0f DXT5,
  28 V8U8, 3a Q8W8V8U8), 16-19 levels, 20-23 and 24-27 logarithm of width and height. All 5524 textures in .txr files are DXT. Formats
  without blocks are swizzled (Morton order). The PC program accepts only the DXT ones in `TXPR`.
- `SMTL`: `SMTH` u32 count, then `MTL2` materials: `MTLD` 00 flags, 04 zero, 08 id, 0c texture id or 0, 10 RGBA colour (missing in old
  files); `MTLS` render state, parsed by `0x4b96e0`, and `MTLT`: not decoded.

**.zmp** is a normal 8-bit bitmap with alpha in the palette. **.raw** (loading screens) is 512 pixels wide RGB without a header, 448 or
512 rows. **.xpr** as above.

## Geometry

**.geo**: `FORM` with `HMTD` (u32 height, u32 width, width x height bytes; becomes a small texture at `0x450420`, use unknown) and `TGEO`:

| Chunk | Content |
|---|---|
| `TGHD` | bounds min, max; id; name\[32]; id twice (C `0x4476c0`) |
| `TGTD` | hash of a type name ("terrain", "PropDef", "AISpawn", "Trigger", ...) and the raw values of that type. The values contain addresses from the memory of the tool. |
| `TGFR` | u16 flags, u16 number of levels of detail |
| `TGPT` | a mesh |
| `TGLO` | belongs to the mesh before it: f32 distance, f32 zero, u32 checksum of the mesh |
| `TMT2` / `TMTB` | materials of the mesh: u16 indices in the .txr (`ffff` pads), or the materials themselves |
| `HRBM` | Havok bodies |
| `ZHRC`, `TGCI` | older forms of collision and strips in test levels, not decoded |

**`TGPT`** (C, `0x447a00`), 19,078 meshes checked:

| Chunk | Content |
|---|---|
| `TGPH` | u16 flags (2: skinned, 800: joined to the mesh before it, probably for its shadow, **H**), u8 4, u8 0, u16 vertices, u16 faces, u16 strips, u16 0, u8 bones, u8 0, u8 material slots, u8 0, u32 checksum |
| `TGVP` `TGVN` `TGVC` `TGVU` | position, normal, colour (RGBA, red first), texture coordinate for each vertex |
| `TGFN` | normal of each face |
| `TIVN` `TIVC` `TIVU` `TIFN` | the same as `TIDA` (table) + `TII8` or `TII6` (indices of 8 or 16 bits, padded) |
| `TGFP` | faces of 8 bytes: u8 material slot, u8 edge flags, 3 u16 vertices |
| `TGFM` | strips: u8 4 x number of the bone list, u8 slot, u16 count, u16 indices, padded to 4 |
| `TGVI` | four pairs (u8 bone, u8 weight) for each vertex; the weights sum to 255. The bone is a position, from 1, in the bone list of the strip that draws the vertex; in meshes without lists it is the number of the bone, from 1 (B: only so the vertices lie near their bones). The reader turns both into skeleton indices. |
| `TGPB` | u32 number from 1, pivot of the bone in the model |
| `TGBP` | bone lists of the strips: u16 count, then u16 count + u8 numbers of bones from 1. The lists of a shadow mesh number the bones of the drawn mesh before it (B). In the shadow of `NPC.SilvSam` strips with different lists share a few vertices, which then follow two neighbouring bones; the reader keeps the bone of the first strip. |
| `MOBO` | skeleton |
| `TGFE`, `TGFT` | edge tables, not decoded |

Strip indices have two flags (**B**): in strips whose first index has bit 15, bit 15 means "no triangle ends here" and bit 14 "this triangle
is turned"; the other strips alternate. With this rule the strips give exactly the faces of `TGFP` in 97% of the sampled meshes; the rest
differs by a few doubled or degenerate faces.

**Skeleton** (`MDLB`, `MOBO`; C): u16 count, u16 60, u32 0, u32 model id, then bones: u16 number from 1, u16 parent or 0, offset from
the parent, id, name\[32], parent id, id. The bind pose has no rotations.

**Havok** (`HRBM` > `HRBD`; B): `HR1D` body properties (see [bodies.md](bodies.md), which also has the fields of shapes and joints), shapes `HBOS` box (half size), `HSPS` sphere (radius),
`HCAS` capsule, `HCYS` cylinder, `HCOS` convex (u16 points, u16 planes, u32, points, planes), `HMOS` mesh with search tree: `HMCS` Havok MOPP
code, `HTMS` > `HT1S` own mesh (`TGPT`) or `HT2S` faces of the drawn mesh with that checksum. `HLIS`, `HCFS`, `HCLS` group and place shapes.

**.ins**: `TGIN` placements and `MDL2` > `MDLB` skeletons. `TGIH` (112 bytes, C `0x447010`): 00 flags, 08 quaternion, 18 position, 24 bounds in
the world, 40 geometry id, 44 parent id, 48 id, 50 name\[32]. `TGIT`: type hash and values, as `TGTD`. Placing the vertices reproduces
the stored bounds for most objects; the others have old bounds.

**Characters** are `FMDL` > `MODL` with textures, `HMTD`, `TGEO`, `TGIN` and `HRDM` (ragdoll: bodies and constraints `HHNC` hinge, `HRAC` ragdoll,
**H**). The .zit files in `Players` and most entries of `npc.zal` are characters.

## Animations

**.nad**, entries of `lvlanim.zal` and of the character archives: `FORM` > `ANIM`. **.zan**: pairs of `ZAFE` (name\[64]) and `ANIM`.

| Chunk | Content (C, handlers `0x414f30` to `0x4166b0`) |
|---|---|
| `DEFI` | u32 id, then nodes of 36 bytes: name\[28], f32 (left-over memory in many files), id. The game hashes the name again. |
| `AFLR` | u32 8 or 16, for the next track. The value is not used (`0x415340` only notes that the chunk was there). |
| `AROT` | u32 node, keys: f32 seconds, quaternion. The game keeps 16-bit numbers and turns the sign so that w is not negative. |
| `ATRA`, `ATRW` | u32 node, keys: seconds, 3 floats. How the two differ is open. |
| `ASCA` | scale, same layout |
| `AGCB` | u32 node, u32 hash of a property ("FOV", "Multiplier"), u32 1 or 3 numbers, keys |
| `ACBI`, `ACBH`, `ACBD` | events: index; kinds (hash, size, members as hash + type + offset, 0); events (hash, f32 seconds, data) up to 0 |

**Damaged files (B).** 60 animations were once copied in text mode: each `0a` byte became `0d 0a`, so all sizes are wrong. These are
`kneel_*.nad`, `Turrets/TrtAnims.zal` and the archives of the test levels Travis2 and Travis3. Taking the `0d` out repairs 53 of them;
the other seven also have real `0d 0a` pairs. The parser reports them and does not guess.

**.mad** (B): "madd", u32 1, records of 12 bytes: from id, to id (0: any), time in 1/2^24 s (**H**: gives 0.15 and 0.3 s).

## Scenes

- **.zit**: `FSCN` > `TERR` > `TEHD` (bounds max, min, more) and the file names `ZFTX` .txr, `ZFGE` .geo, `ZFIS` .ins, `ZFSD` .dat, `ZFAN` .zan, `NMFE` .nav. (C)
- **.zix**: text table of the tools: hash, name, file kind, offset. (C)
- **.nav** `SDNM` (C `0x438540`): u16 1, u16 count; each grid: min, max, f32 cell size, u32 bytes, one bit for each square, column by column along z,
  low bit first. A set bit means walkable (**H**, the pictures look like floor plans).
- **.dat**: a list of objects:

| Chunk | Content |
|---|---|
| `SDPT` | place: u32 48, ..., 08 id, 14 position, 20 quaternion, 30 type hash and values (B) |
| `SDDA` | attachment: u32 44, id, instance, bone, position, quaternion, then type and values (B) |
| `SDST` | texts of the scripts (B), not decoded |
| `SPLN` | spline: id at 04, u32 count at 0c, from 14: point, in and out handle, flags (40 bytes each) (B) |
| `SDNP` | navigation graph (C `0x436470`): u16 version 2 or 3, u16 nodes, u16 links, u16 second links; nodes of 52 bytes, each followed by as many bytes of values as its word at 20 says; then the links as u16 |
| `ZLIT` > `LITO` | light: id, flags, position at 10, direction at 1c, angles at 2c and 30, range in metres at 28, colour at 38, a counter at 3c, strength at 40, negative takes light away (C `0x4617e0`; range and strength also tried in the game) |
| `ZPVS` > `PVSO` | visibility: id, box, u32 count, from 34 ids of the volumes that can be seen (B) |
| `WSMC` > `WSMO` | force: id, acceleration at 08 (B) |
| `ZPEF` > `ZPED` | particle system: id at 08, geometry 14, name 1c, force 108; the other values are not named yet; `MTL2` material |
| `ZPEI` > `ZPID` | placed particle system: id 04, system 08, position 14, quaternion 20, name 30 (B) |
| `ZSCR`, `ZSCD`, `ZPDN`, `ZFPH`, `ZFPD`, `NPTH` | scripts, cloth and ropes, fast paths: not decoded |

Many instances of a level refer to geometry of another scene of the same level (`Design.ZIT` uses models of the main .zit), so
`xmen-level-inspect` lists them as "not in this scene". That is normal.

## .xbf: compiled XML (C, `0x4079c0`)

"ZXBF", u16 1, u16 1, u32 size rounded up to 4, u32 1, u32 offset of the root. Element: name hash, offset of the parent, u16 children, u16
attributes, offset of the list of children (u32 offsets), offset of the attributes (name hash, offset of the text). Text between
elements and comments are lost. The loader takes this form when a file starts with "ZXBF", but the program opens the .xml names: a traced level start
opened 55 .xml and no .xbf. To change the game, change the .xml. All 874 pairs with a readable .xml have equal elements, names and values;
only white space inside values was shortened.

## .zst: texts (B)

"ZSTR", u32 1, u32 size, u32 count, sorted pairs (hash, index), count offsets, text with a zero byte. Six languages with 1011 texts each.

## Sound

**.zss** (streamed) and **.zsd** (loaded) are `ZSND` banks with the platform mark "XBOX", also in this PC version. The table layout is that of
X-Men Legends II, **the codec is not**: vgmstream takes Xbox ADPCM with 36-byte blocks for this mark. Here the data is plain IMA
ADPCM without block headers.

- Header (C `0x47e3b0`): magic, platform, u32 reserved size, u32 end of the tables. From 10 tables of (count, ids, records): cues of 24 bytes, sounds
  28, files 84, two unused, tracks 16, unused, unused, unused. The ids are sorted pairs (hash, index).
- Sound: u16 file, u16 flags (1: loop), u32 rate, 8 bytes zero, u32 loop end in frames, u32 0, u8 channels.
- File: u32 offset, u32 size, u32 codec (always 6a), 8 bytes zero, name of the .wav\[64].
- Codec (C `0x62da70`, `0x62db80`): IMA steps, start at 0/0, low nibble first. Stereo: low nibble left, high nibble right, one byte a frame. The
  game drops the last two samples of mono sounds.
- Contents: 16,711 sounds; 16,522 mono, 189 stereo; 16 to 48.7 kHz. 565 have the loop flag. Loops often have odd rates (32,016 Hz) because the
  tool stretched them to whole blocks (**H**).
- Tracks point to small `ZTRK` sequences: 4 bytes of name, then commands. The low three bits of the first byte say how the time before the command is
  written (0 to 3: none, 4 and 5: a byte or a 32-bit number after one unused byte, and so on), the upper five are the command: 0 and 1 play a note, 2 sets a
  value, 3 is a mark (1: the end), 4 sets a register, 6 jumps, 9 waits, 10 and 20 skip commands by chance, 11 limits how many of the same track play,
  12 to 14 range, side and repeat, 15 where to go on, 16 plays another cue, 17 stops all notes, 19 sets the priority; 31 takes the command from the next byte
  and four parameters of any kind. `src/sounds/sequences.cpp` runs them. The hash of a track is that of the .wav name without `_01.wav`.

**.sfd** (C, compared with ffprobe): MPEG-1 program stream, video 640x352 at 29.97, ADX stereo at 48 kHz. 42 movies have five sound streams (c0
to c4) and one has four, probably one for each language (**H**).

## Interface

- **`ULIB`** (B): `HLIB` source path, then `UAST` for each asset: `HAST` path, `UMTL` or `UFNT` with `TXRC`. `HFNT`: u16 height, u16 count, 5 bytes, name of the
  texture\[37], glyphs of 12 bytes: u16 code, x, y, 1, width, height.
- **.pkg** (B): package of Sidecar SDK. u32 header size, 20 bytes, u32 count, sections (offset, size, kind, count) that fill the file without gaps. A section of kind 1
  lists the pieces of the section before it (u32 0 or 2, first number, count, 0, then offset, size, kind, end); kind 2 has the names (count, pairs
  of number and offset). Pieces of the kind `0080029a` are pictures: 0c offset of the pixels, 14 of the palette, 18 width, 1c height, 20 bits (8 or 32);
  **red comes first**, unlike everywhere else. The objects of the menus themselves are not decoded.
- **.abc** (B): u32 4, u32 height, width, height and depth of the texture, u16 first and last character, u32 count, glyphs of 24 bytes: four floats u v u v, u16,
  i16 before, width, after.

## Saves

`Save/Data.Dat`, 2092 bytes (C: names and offsets from `0x614620`). 00 is meant for a checksum, but both hash functions of the PC version are empty
(`0x4b9370`, `0x6d6400`): it writes left-over memory and never compares. Do not reject a save because of it. 04 has 8 bytes 0, then four
profiles of 520 bytes:

| Offset | Content |
|---|---|
| 00 | name\[32] |
| 20, 21 | valid; current mission from 0 |
| 24 | Danger Room |
| 28 | costume of Wolverine, Iceman, Nightcrawler |
| 2b | 3 x 5 levels of mutations |
| 3a | 3 x 3 costumes locked |
| 44 | points |
| 48 .. 68 | music, effects, dialogue volume; sound mode; brightness; subtitles of movies, of the game; widescreen; difficulty |
| 70 .. 7c | rumble, invert x, y, pitch |
| 84 | 31 missions of 12 bytes: completed, Sentinel tech, Weapon X files, mutations, u32, u32 (written at the end of a mission, unknown) |
| 1f8 | 9 bonus items locked |
| 201 | 7 bytes, probably a date (**H**) |

`saveimage.dat` is an XPR0 with one DXT1 picture of 64x64.

## Inspectors

`xmen-asset-info`, `xmen-archive-inspect`, `xmen-texture-inspect`, `xmen-mesh-inspect`, `xmen-animation-inspect`, `xmen-audio-inspect`,
`xmen-level-inspect`, `xmen-save-inspect`, `xmen-config-validate`. All have `--help` and `--json`. They never write to their input;
`--export FOLDER` refuses a folder inside it. Exports are pictures as PNG, models and whole scenes as OBJ (y up), sounds as WAV, keys as JSON,
walk grids as PNG. Exported files are the property of the rights holders of the game; do not share them.

## Tests

`tests/formats` builds one small file of each kind in code. A mutation test damages each of them 400 times. `XMN_FUZZ=ON` with Clang builds
the libFuzzer target `xmn_formats_fuzz`; `XMN_FUZZ_SEEDS=FOLDER` writes the samples as a first corpus.
