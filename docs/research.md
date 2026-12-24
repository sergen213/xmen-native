# External research

State of 2026-12-24. What others know about the game, and what the supplied copy confirms.

- **Confirmed**: seen in the supplied files (path, or line of `.local/strings.txt`) or stated by a primary source.
- **Reported**: a web page says so; nobody here has reproduced it.
- **Hypothesis**: our conclusion.

Problems and fixes of the PC version are in [compatibility.md](compatibility.md).

## The game

| Fact | Status | Source |
|---|---|---|
| Made by Z-Axis, PC version by Beenox (Beenox Shift), published by Activision, 16 May 2006 | Reported | [PCGamingWiki](https://www.pcgamingwiki.com/wiki/X-Men:_The_Official_Game) |
| Linked on 19 April 2006 with linker 7.10 (Visual C++ .NET 2003) | Confirmed | PE header, `.local/pe.txt`; imports `msvcr71.dll` |
| Retail copies use SafeDisc 4; 4 CDs or 1 DVD | Reported | PCGamingWiki. The supplied program is an already modified one |
| European DVD has English, French, Spanish, Italian. The supplied copy also has `dutch.zst` and `german.zst` | Reported / confirmed | [MyAbandonware](https://www.myabandonware.com/game/x-men-the-official-game-ju6); `assets/Strings` |
| A PC demo exists; its registry key is `X-Men The Official Game Demo` | Reported | [WSGF forum](https://www.wsgf.org/phpBB3/viewtopic.php?t=13312) |

## Engine

**Confirmed: the engine is "zge", in a tree of its own beside the game code.** The program contains source paths under
`\Ports\XMen3\TnT\Xmen\Zge\` (Core, Components, Zgl) and `\Ports\XMen3\Xmen\src\com\Sidecar\` (strings 25552, 27848 to 28162).

**Zge is the Z-Axis engine of the BMX games.**

- BMX XXX runs on the engine of Aggressive Inline ([Wikipedia](https://en.wikipedia.org/wiki/BMX_XXX)). Reported.
- [catdevgame/z-axis](https://github.com/catdevgame/z-axis) (commit `5155dc7bcf54`) rebuilds three PS2 games and calls their engines
  ZGE2 (Dave Mirra Freestyle BMX 2), ZGE3 (Aggressive Inline) and ZGE4 (BMX XXX). Reported.
- Confirmed with our files: the archive format described there is the one used here, see below. So knowledge of the
  engine carries over. The number of our version is unknown.

**Do not copy code from catdevgame/z-axis.** It is marked GPL-3.0, but its README says each function starts as a literal translation of
the original program. Use it for facts about formats and concepts only.

| Component | Version | Status | Evidence |
|---|---|---|---|
| Havok | version number 30101 | Confirmed number | The start-up code passes `0x7595` to the world constructor `0x6f6df0` (caller `0x41d5a0`), which compares it with its own `0x7595` and otherwise prints "Havok libs built with version" |
| Havok | 3.1.x | Hypothesis | Reading 30101 as 3.1.1. It fits the date: [Havok 4.0 was announced on 12 July 2006](https://www.gamedeveloper.com/game-platforms/product-havok-releases-havok-4-0-development-suite), after this program was linked |
| Lua | 5.0 | Confirmed | string 27399 |
| CRI Sofdec | SFH 1.16 | Confirmed | strings 25892, 25893; films are `.sfd` |
| Direct3D | 9, shaders `vs.1.1` and `ps.1.1` | Confirmed | strings 25881, 28270, 28643; texts in `shaders/` |
| zlib | 1.1.4 | Confirmed | string 26820 |
| "Sidecar" user interface and script layer | – | Confirmed name | source paths. No public documentation found; the companies and mods called Sidecar that a search shows are unrelated |

Xbox origin: every sound bank of the PC version says `ZSNDXBOX`, and `.xpr` files (an Xbox texture package) lie beside the program.
Confirmed.

## Other games

| Title | Relation | Status |
|---|---|---|
| Aggressive Inline, BMX XXX, Dave Mirra Freestyle BMX 2 | Same developer and engine line, `ZDIR` archives, ZSND sound | Format confirmed by comparison, see below |
| X-Men Legends I and II, Marvel: Ultimate Alliance | Same ZSND sound container, different engine | Container confirmed by [vgmstream](https://github.com/vgmstream/vgmstream/blob/master/src/meta/zsnd.c) and [Zsnd-UI](https://github.com/ak2yny/Zsnd-UI) |
| X-Men on PS2, Xbox, Xbox 360 | Same game | Confirmed |
| X2: Wolverine's Revenge, Fantastic Four, Spider-Man ports by Beenox | – | No evidence of shared parts found. Not examined: we have no files of them |

Other Z-Axis games are listed on [Wikipedia](https://en.wikipedia.org/wiki/Underground_Development). The studio became Underground
Development in 2008 and closed in 2010.

## Resource formats known outside

The `Formats` documents have the details; this is what public sources add.

**ZAL archives (`ZDIR`).** The [watto page](https://www.watto.org/specs.html?specs=Archive_ZAL_ZDIR) lists the chunks but guesses that
lengths are "XOR'd" and marks the identifiers "Hash?". The description in catdevgame/z-axis (`engine/zal/zal_archive.h`) is better:

- The top four bits of a length are an alignment code. Confirmed: only 5 and 6 occur in our 561 entries.
- Identifiers are the ELF hash of the name in capitals. **Confirmed: 561 of 561 entries that have names, in 161 archives.**
- 154 of the 161 archives also have a chunk `CLEN` with stored lengths; their entries are compressed. The public sources do not read
  that. It is not zlib: 0 of 510 entries unpack with it.

**ZSND (`.zss`, `.zsd`).** All 194 files start with `ZSNDXBOX`. vgmstream therefore takes its Xbox path: Xbox IMA ADPCM, interleave
`0x9000 * 2 / channels`; table 2 entries are `0x14` bytes in `.zsd` and `0x1c` in other files, table 3 entries `0x54` bytes. Reported,
and not compared with this game by its authors: they name Legends II and Ultimate Alliance. On
[ZenHAX](https://zenhax.com/viewtopic.php%40t%3D4907.html) a QuickBMS script extracted this game's `.zsd` files, but the result had no
header and sounded noisy, which fits undecoded ADPCM (hypothesis).

**ADX and Sofdec.** vgmstream decodes CRI ADX. FFmpeg is the candidate for `.sfd` films. Not tested here.

## Missions

Names, order and characters come from the contents page of the BradyGames guide (PDF page 5, a scan without text). Level names come from
the program's level table (strings 21795 to 21832). The pairing is **confirmed** where `Fes.xml` or an objective identifier proves it, and
otherwise a **hypothesis** from the character code in the name and the order.

| # | Mission | Character | Level | Pairing |
|---|---|---|---|---|
| 1 | Lady Liberty | Wolverine | StatueB | hypothesis |
| 2 | Liberty Island | Iceman | StatueA | objectives name rings and the top of the statue |
| 3 | Alkali Lake | Nightcrawler | AlkNCA | hypothesis; `Fes.xml` sets Kurt |
| 4 | Generator Room | Nightcrawler | AlkNCE | objectives: disable generators, security room |
| 5 | Alkali Lab | Wolverine | AlkWOB | hypothesis |
| 6 | Holding Pens | Wolverine | AlkWOC | hypothesis |
| 7 | Testing Center | Wolverine | AlkWOD | hypothesis |
| 8 | Hangar | Wolverine | AlkWOF | hypothesis |
| 9 | Launching Bay | Nightcrawler | AlkNCC | objectives: Colossus, generator shields |
| 10 | Dark Cerebro | Nightcrawler | AlkNCD | objectives: Colossus, Sentinels |
| 11 | Fission Plant | Iceman | NuclearA | `Fes.xml` sets Bobby |
| 12 | Coolant Tunnels | Iceman | NuclearB | objectives: leaks, tunnel |
| 13 | Fire Serpent | Iceman | NuclearD | objective: defeat the serpent |
| 14 | Castle Gatehouse | Wolverine | SamuraiA | hypothesis; `Fes.xml` sets Logan |
| 15 | Zen Garden | Wolverine | SamuraiB | hypothesis; `Fes.xml` sets Logan |
| 16 | Brooklyn Bridge | Nightcrawler | BridgeA | hypothesis |
| 17 | Multiple Man | Nightcrawler | BridgeB | hypothesis |
| 18 | Warrior's Dojo | Wolverine | SamuraiC | hypothesis; `Fes.xml` sets Logan |
| 19 | Lady Deathstrike | Wolverine | SamuraiE | hypothesis; `Fes.xml` sets Logan |
| 20 | Silver Samurai | Wolverine | SamuraiF | hypothesis; `Fes.xml` sets Logan |
| 21 | Kowloon Highway | Iceman | ChaseA | hypothesis; `Fes.xml` sets Bobby |
| 22 | Downtown Kowloon | Iceman | ChaseAB | tuning has a number of Sentinels and a countdown (strings 22132 to 22135) |
| 23 | Giant Sentinel | Iceman | ChaseBB | hypothesis; `Fes.xml` sets Bobby |
| 24 | Augmentation Room | Wolverine | MMoldWOA | hypothesis |
| 25 | Master Mold Interior | Nightcrawler | MMoldNCA | hypothesis |
| 26 | Master Mold Reactor | Iceman | MMoldIMA | the only Iceman level of the group in the table |
| 27 | Telepurgatory | Nightcrawler | MMoldNCB | hypothesis |
| 28 | Sabretooth | Wolverine | MMoldWOB | hypothesis |

The guide draws the route with branches, so the missions of different characters overlap in time. The level table also has `DangerA`,
`DangerC` and `DangerE`, which the guide does not list as missions; they are probably the Danger Room (hypothesis).

`Fes.xml` is an older level menu: it names levels that the table lacks (`AlkNCB`, `ChaseB`, `ChaseC`, `ChaseD`, `SamuraiD`). Use the
table, not this file, as the list of playable levels.

## Not found

- An official patch, see [compatibility.md](compatibility.md).
- Any public tool for the PC version's models or animations, or any other native or source port of this game.
- WineHQ, ProtonDB or speedrun reports with technical content. [speedrun.com](https://www.speedrun.com/x-men_the_official_game/guides)
  has no guides for the game.
- MobyGames and the PCGamingWiki source view refused automatic access; their pages were not read in full.
