# How to rewrite a part of the game

Goal: the game plays without `Xmen.exe` ([architecture-decisions.md](architecture-decisions.md), decision 5), and 0 % of the original code is left,
libraries included (the user, 27 December 2026). What is done: [port-status.md](port-status.md). The original decides what is right.

"Original on purpose" means "later": such functions stay on a list with address and reason until they are rewritten, replaced, or shown to be
unreachable. Reports keep these three apart: a library that Jolt or a decoder of ours replaces is not decompiled.

## Layers

| Directory | What it holds |
|---|---|
| `src/zge` | The engine: texts, XML, objects, tuning values, scene, effects, menus, sound events, main loop |
| `src/world` | The game: objects, spawning, AI |
| `src/heroes` | The game: missions, characters, attacks, cameras |
| `src/menus` | Menus, displays during play, radar |
| `src/port` | Connects both to the running original, compares, measures. Goes away at the end |

In these three only files named `*bindings*.cpp` and `original*.h` may contain addresses of the original. Everything else is
the game as we would write it. `original*.h` holds calls of functions that are not rewritten yet; when one is, its callers use the C++
function directly and the entry disappears.

## Steps

1. **Choose** with `tools/port_inventory.py todo FIRST LAST`: only what missions use, callees first. Take groups that belong together, such as a
   class. `show ADDRESS...` prints class, callers, callees, machine code and pseudocode at once.
2. **Read the machine code**; the pseudocode loses argument registers, signs of compares, float widths and the order of calls. zword answers
   the rest: `mcp-zword xrefs`, `caller_args`, `read_class`, `decompile`, with `--path xmen/Xmen.exe`.
3. **Write** what the function means, not what the pseudocode says: no `iVar1`, no `FUN_`, no unexplained numbers. Keep behaviour that looks
   wrong and say so in a comment. Names of functions, variables, fields, types and files say in plain English what the thing is or does.
   `unknown_5c` is only for a field that nobody works with. Once a line uses it, name it after its meaning, or at least after what is
   observed (who writes it, who reads it). Texts of the game often tell: what `PercentSeriousDamage` fills is no `unknown_54`. Never invent
   a meaning; if none can be found, a comment at the field says what is known. `tools/port_names.py list src/...` finds what is left.
   Many functions that are not virtual take arguments in any register and return in `xmm0`: link-time optimisation. `show` lists the registers.
4. **Bind** it with one line in a table: `function<&name_hash>(0x407690, "zge::name_hash")` or `method<...>` for functions that take their object in
   ecx, `function_std<...>` when the function removes its arguments itself. Address and name stay in this form, the tools count them.
   Arguments in other registers: `registers<&f, At::Eax, At::Edi, At::St0>(0x..., "name")` gives the place of the result first (`At::None` without
   one), then those of the parameters; the rest is on the stack. `registers_std` for `ret N`. The same places call an original: `port::OriginalAt`.
   After a new function all registers but the declared result hold what they held before. Check mode warns when the original changed more
   (`changed=` in `XMN_PORT_REPORT`); mostly garbage, but look at what callers read after the call.
5. **Prove** it (below), commit, take the next group.

## The start and the end of the process

What runs between the entry point of `Xmen.exe` (0x775ba8, the start code of Visual C++ 7.1) and the first rewritten function, in order. "Falls away":
nothing of it is needed once the program is not loaded any more.

| Step | Who needs it | Without the program |
|---|---|---|
| exception frame (`__SEH_prolog`, 0x7760a0), check of the program's own header | the compiler, C library | falls away |
| `__set_app_type`, `__p__fmode`, `__p__commode`, `_adjust_fdiv` | msvcr71 | falls away |
| `__RTC_Initialize` (0x776246) | run-time checks; its table of functions | falls away |
| 0x7762e6 (returns 0), `__setusermatherr` | msvcr71's math errors | falls away |
| `__setdefaultprecision` (0x7762d4): `_controlfp`, x87 to 53 bits | **the game**: its x87 sums round so until Direct3D sets 24 bits | the host must set it |
| `_initterm` of the C initializers: one, 0x6239c0 = `menus::program::start_texts`, rewritten: the first of ours to run | **the game**: loads the texts, ends if another copy runs | the host calls it first |
| `_atexit(0x77628a)` | run-time checks at the end | falls away |
| `__getmainargs` | msvcr71 | falls away |
| `_initterm` of 2,266 C++ constructors (0x81f000 to 0x82136c) | **the game**: tuning values, pools, hashes, single objects. All are rewritten but one of the compiler (`__security_init_cookie`, 0x7761c8, falls away) and six of Havok, which register its classes (0x795f30 to 0x796950) | become static objects and tables of ours, in the order of this list |
| command line, `GetStartupInfoA`, `GetModuleHandleA` | arguments of `WinMain` | the host passes them |
| `WinMain` = `menus::program::start` (0x623ef0) | rewritten | |
| `exit`, `_cexit` | msvcr71 runs what `atexit` noted: the destructors of those objects | destructors of ours |

Our C++ calls msvcr71 only for `_CIpow` (below), `atexit` and `exit`. The rest is `core/c_library.h` (printf, scanf, strtod, qsort, arc functions, "C" locale),
`zge/runtime_types.h` (dynamic_cast, typeid) and `zge::c_malloc` (the same heap: a block of one may be freed by the other). On 31 December 2026 these were
compared with msvcr71 inside the running program on many random inputs: no difference in qsort, casts, names, `strtod`, arc functions, `_vsnprintf`.
Left: `sprintf` rounds the 17th digit of a number that lies exactly between two in another direction (8 of 300,000; the game prints at most 14), and
`scanf` rounds numbers below 1.2e-38 differently (21 of 200,000). `pow` stays msvcr71's: it takes an SSE2 routine with tables of its own
(`__use_sse2_mathfunc` is 1), and glibc's `pow` differed in about 1 of 1,000 inputs.

## Start values

The program's data hold numbers, tables, class tables and texts that our code reads. To run without the program, each stands in the source
of the module that uses it (`image/start.h`). Nothing is copied out of the program as addresses and words: `tools/image_data.py --list` says what is
still not declared, `--write DIR` makes a worklist in a scratch folder (never committed), `--classes ADDRESS[=NAME]... --module FILE` prints
class declarations to start from, `--unused` names declared class tables that no code names (`check_repository.py` runs it). No type information is
written into game memory: casts and `world.cpp` answer from the declared tables (`image/classes.h`). A class states its bases only if a cast or
`world.cpp` asks for one of them; a type that a cast names by address is declared with that address. A cast that meets an undeclared class or type
stops an own start and is listed at the end of an `XMN_IMAGE=compare` run ("image casts"). Leave out what only the original's own code, the C start, Havok or lines of `unreachable.tsv` read; zeros need no
entry. `XMN_IMAGE=compare` compares every declaration with the loaded program; a difference without a reason is a mistake.

| Kind | How | Example |
|---|---|---|
| constant that nobody writes | the address goes; a named `constexpr` value or typed table beside its use, computed where it is a formula | `pitches<100>(1200)` in `sounds/original.h` |
| variable with a start value | the value stands where the variable is declared; it stands for its address in the code | `image::Start<int32_t> window_width{0x838578, 640}` |
| list that starts empty | its head points to itself | `image::EmptyList kPlaying{0x85d058}` |
| computed table that code reads at its address | the formula fills it | `kLogarithms` in `sounds/original.h` |
| text whose address must be a constant (member of a constant table) | `image::text<ADDRESS, "...">()` | the end of `menus/original_names.h` |
| slot of the import table | by the function's name | `image::Import kSleep{0x7aa130, "kernel32", "Sleep"}` |
| text whose address the game keeps or passes on | `image::Text`; otherwise a literal at its use | `kPauseMenu` in `films/original.h` |
| class table with type information | `image::Type` (name, bases with offsets) and `image::Table` (address, type, functions): `image::fn<&Class::method>`, `image::bound("name")` for another module's, `image::pure`, `image::none` | the end of `movement/bindings.cpp` |
| table of names and functions | `image::Library` | the end of `lua/libraries.cpp` |

Texts that a player reads come from the game's files or are ours. The shader programs' texts are not start values: they are rewritten as a task of their own.

Converted: lua, films, sidecar, sounds, movement, bodies (its class tables), game, menus, effects. A value belongs to the first module that reads
it in the order zge, world, heroes, menus, effects, so a few that menus and effects read are still counted under zge and world. Left, in values of
`--list`:

| Module | Class tables | Texts | Word data | Types named by casts | Imports | Computed | Shader texts |
|---|---|---|---|---|---|---|---|
| zge | 249 | 1957 | 315 | 2 | 13 | | 440 |
| world | 462 | 788 | 82 | 48 | | 2 (switch tables in code) | |
| heroes | 169 | 225 | 68 | 20 | | | |

Until these are converted, `XMN_IMAGE=own` is not finished: it starts with zeros there.

## Live: the original under x64dbg

Reading does not tell who writes a word, which of two paths runs, or what a pointer leads to. The debugger does, in a minute. In the shell of the bash tool:

```sh
. scripts/port/live.sh; xmen_level NAME Statue.StatueB "what I want to find out"    # sets ID; stopped before the level loads
mcp-x64dbg execute_command $ID "bphws 41c230, x"; mcp-x64dbg go $ID                     # the level plays about 40 s later
mcp-x64dbg terminate_session $ID "what came out"                                        # always, also after a failure
```

- The program feeds its developer command line from an empty buffer; the function writes `-noMovies -Level=...` there (0x4496c7).
- Rewritten functions carry our names (`tools/x64dbg_names.py`, by the lead after each merge). A call that shows only `xmen.4B84F0` is not rewritten yet.
- Good for: who writes a variable (`bphws ADDRESS, w, 4`), order of calls, arguments, which virtual function is behind a slot, what a caller reads from a
  register afterwards, code that no recorded mission enters.
- No proof: it runs in real time, not in lockstep, and perhaps with Wine's C library, so numbers differ from the recordings. Bits are compared by `check` only.

## Rules that save time

- **Objects** keep the layout of the original until no original code uses them. One header per class; `static_assert` its size and the offsets
  that are known. Pointers inside are `port::Ptr<T>`, 4 bytes.
- **Numbers.** The original mixes the x87 and scalar SSE, in one function sometimes.
  - SSE code (`addss`, `mulss`): compute in `float`, in the same order.
  - x87 code: compute in `long double` (`zge::x87`) and convert to `float` or `double` exactly where the original stores one. The bridge leaves the
    control word of the original in force while a new function runs, so the processor rounds as it did: to 24 bits on the main thread once the
    graphics device exists (Direct3D 9 sets that), to 53 bits before that and on the loading thread. Never let the compiler fold such a formula:
    constants come from variables of type `float` or `double`, as in the original's data.
  - Write a constant as what it is (`1 / 480.0f`) or with nine digits: seven, as many listings print, can name the neighbour.
    `tools/port_floats.py .local/game/X-Men/Xmen.exe src/...` finds such decimals.
  - `fsin`, `fcos`, `fpatan`, `fsqrt`, `rsqrtss` and `rcpss` need the instruction itself: `zge/math.h`. No `-ffast-math`, no fused multiply-add.
- **Order** of random numbers, allocations and calls is behaviour.
- **Whole numbers** wrap around: use unsigned types where the original overflows.
- **Virtual functions** are called through the object's own table (`port::virtual_call`), so original and new classes mix.
- **Tiny functions that original code calls all the time** need not be bound: a crossing costs about 70 ns. New code uses its own inline version.
  Mention them in the table with `library`, so that they count, only when every caller is new.
- **Templates and copies:** many functions exist several times with other addresses. Write one and bind it to all.
- **Start-up registrations** (0x775000 to 0x7aa000) mostly create tuning values: name, smallest, largest, default, step. They become tables of data.
- **Libraries.** CRI (films, sound streams) is replaced by our own decoders behind the game's calls, not rewritten. Havok is replaced by Jolt Physics
  (decision 4): never rewrite its functions, and never use its classes or offsets in game code. Everything goes through `src/physics/physics.h`; what is
  missing there is requested from the lead.
- The hooks in `src/game` change some functions for wide screens and so on. `port::install` refuses those places. When you rewrite such a function,
  build the option into it and remove the hook; `rg -i ADDRESS src/game` finds it.

## Proof

```sh
export XMN_GAME_DIR=.local/game/X-Men
scripts/port/check.sh PROGRAM OUT check 01 09 21     # one mission of each character, both versions side by side; under a minute
scripts/port/inner.sh PROGRAM OUT/functions.txt OUT2 01 09 21   # compares what only new code calls (compared=0) by itself
scripts/port/check.sh PROGRAM OUT native             # missions 1 to 24 must repeat the recorded course exactly; about three minutes
scripts/port/frontend.sh PROGRAM OUT native          # menus: options, keys, profiles, files, pause, a save that is cut off or locked; log, saved games and registry must be equal
```

All three must end without a difference before a commit, at `XMN_PORT_SAMPLES=64`. `inner.sh` is not optional: on 26 December 2026 it found nine functions that
the other two had passed. `OUT/functions.txt` tells for each function how often it was called, compared, different, and
`outside`: the function reached Windows (files, graphics, sound), so that comparison could not be made. Such functions, and those that no mission calls,
need a test in `tests/<module>`, or are reported as "read only". A function counts as **compared** only when it was.
Calls of the Direct3D device that hand nothing back (states, textures, constants, Clear, draws), `GetViewport`, vertex and index buffers (created,
locked, released; the bytes under a lock are part of the list) new shaders and vertex
declarations (with what they are made from) and pages of `VirtualAlloc` are not `outside`: both sides only write them down, the
two lists must be equal, and the original's calls then reach the device once. The log counts them as "device calls compared"
(`src/port/device_calls.h`), `functions.txt` as `device=`. Equal calls prove the calls, not the picture.
DirectSound works alike (`src/port/sound_calls.h`, `sound=`): settings and Play/Stop are written down, questions (status, cursor, Lock) are asked once and answered
alike on both sides. A question behind a written-down call that would change its answer, creating and releasing still end as `outside`.
`XMN_PORT_SKIP=zge::DrawList.draw` makes both versions of that function return at once, so that everything that ends in drawing can be compared.

"0 different" says nothing about calls that end `outside`: a wrong message or a bad pointer that leads to the graphics stays hidden there. `native` over
all missions finds it, because the course changes; bisect with `XMN_PORT_ONLY`, which also compares functions that otherwise only run inside others.

The campaign never starts a level again. `XMN_COURSE=restart` plays the same missions with restarts and deaths (`scripts/campaign/restarts.list`):
run `native` and `check` with it as well after changes of anything that has a reset.

Missions in lockstep make no pictures. After changes in drawing, menus or effects also compare pictures: `scripts/parity/parity.py`.
Only the function that is compared is new: calls of other rewritten functions from original code inside it run the original on both sides.
Where the original leaves what happened to be on its stack (the fourth word of a vector, padding), write 0. When memory differs, the original
runs again with other garbage on a moved stack, and words that it does not repeat are skipped. So are words for which the original, up to 0x200 bytes
deeper above the leftovers that the game really had there, writes exactly what the new function wrote; these are
counted as `depth=`, and the log names the first call of each function. Where they come out equal by chance call
`port::garbage(place, bytes)` and say why in a comment. `functions.txt` counts both (`garbage`). A function that calls back into any part of the
game (a visitor of a list) calls `port::call_at_depth(bytes)` before: the callback then finds the stack as in the original.

**What old stack holds.** Some functions read words of their frame that they never set, so a result depends on what earlier calls left there. Make that
exact instead of excusing it, with the tools in `port/port.h`:

- `call_at_depth(bytes)` places the next call of original code where the original has it. `Deeper(bytes)` does that for everything that happens while
  one rewritten function calls another one directly. Count what the original pushes, return address and arguments of the call included.
- `AlignedFrame(alignment, bytes)` gives the local variables of a function that begins with `push ebp; mov ebp, esp; and esp, -alignment` the place
  they had, `frame.at<T>(offset)` for `[esp + offset]`. It does not protect that memory: temporaries of our own functions land on it. Use it for words that the
  function we call shall find there, never for data that we still need.
- Better still, find the one function that hands the unset word on, rewrite it and mark exactly that word with `port::garbage`, naming the instruction.
  `port::watch` marks it as well when the original of that function runs inside another comparison (`zge::body_updated`).
- `undefined_number()` is the last resort: a NaN in a comparison, which excuses every word it gets into. Each use names in a comment the instruction that
  shows that the original never sets the value, and the number must reach neither a branch nor anything that matters later. At present nothing uses it.

**Pictures.** The logs and the comparison of memory do not see everything that a player sees: a wrong light direction, for example, changes neither. After
changes in the scene, lights, effects, menus or drawing, compare pictures of the same step with `XMN_PORT=native` and `XMN_PORT=original` on the software
driver (`shot` in a script with `--lockstep`, or `scripts/parity/parity.py`) in at least three levels.
`XMN_PORT=original` is a test mode: it has no placement for wide windows and no forced subtitles, which now are options of the rewritten menus. Compare wide pictures with an earlier build.
`scripts/port/frontend.sh PROGRAM OUT pictures` compares the picture after every key in the menus. It draws every picture: the pause menu reads its keys
while it is drawn, so with `--picture-every 3` a short press can get lost, in the original as well.
`scripts/port/menu_lab.sh` (target `xmn_menu_lab`) compares the classes of the menus that the game itself hardly uses, with a menu script of its own. A colour that
is mixed with a property that does not exist is left out there: the original fills it with old stack.

Unused memory differs between runs: `XMN_HEAP_FILL=ff`, `00` or `41` fills new blocks, and no function may differ with any of them.
That is the C library's heap. `XMN_ENGINE_HEAP_FILL=xx` does the same for the engine's heap (0x9b4df0) and for everything that hands out its
memory again: the pools, the pools of classes, the menus' memory. It works in the original's code too (`XMN_PORT=original`); the original reads
some of this memory before it sets it, so the course of a mission may then change.

**Where a block lies must not matter either.** `XMN_ENGINE_HEAP_SCATTER=SEED` (with `XMN_PORT=native`) makes blocks of the engine's heap a little larger, so
that everything lies elsewhere and other blocks are used again. A mission must keep its course with any seed; otherwise every library that is replaced changes
courses, because it no longer takes its memory. Three causes were found on 30 December 2026: our autopilot knew enemies by their address and took a new one in
the memory of a dead one for the old one; the original does the same with Wolverine's last victim; and it reads in front of the ring of ice pieces (both in
docs/parity.md). **Never use an address as a name**, `Thing::serial` is one. Still open: in 02, 07, 12 and 23 the menu after the mission goes on one step
earlier or later.

**Two runs part, and every function is right?** `XMN_ORDER` (`src/port/order.h`) logs in which order a run enters functions of the original.
`tools/compare_order.py A B` shows the first step, and with `XMN_ORDER_FULL` the first entry, where two runs differ, with addresses replaced by the order
in which they appear. The cause lies right before that entry. 1,576 functions of Havok over 3,000 steps take 40 seconds. `--debug` in `XMN_OPTIONS` does
the same for the decisions of the autopilot: compare those first.

`XMN_STACK_FILL=xx` does it for the free stack of the program, below every call from our side into original code. With
`XMN_STACK_FILL_AT=address:length,...` it happens at the entry of these functions instead (length: whole instructions of at least 5 bytes
without relative addresses; not for a rewritten function; `@FILE` for every function with locals, from `tools/port_frames.py`): two runs of the original with different values differ exactly if something
below such a function reads a word of its frame that nothing set. `XMN_STACK_FILL_BYTES=m:n` fills only from m to n bytes below (default
0:16384), to find the word.
