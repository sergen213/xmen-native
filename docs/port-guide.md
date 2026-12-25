# How to rewrite a part of the game

Goal: the game plays without `Xmen.exe` ([architecture-decisions.md](architecture-decisions.md), decision 5). What is done:
[port-status.md](port-status.md). The original decides what is right.

## Layers

| Directory | What it holds |
|---|---|
| `src/zge` | The engine: texts, XML, objects, tuning values, scene, effects, menus, sound events, main loop |
| `src/world` | The game: objects, spawning, AI |
| `src/heroes` | The game: missions, characters, attacks, cameras |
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
   wrong and say so in a comment. Invent no meaning: an unclear field is `unknown_5c`.
4. **Bind** it with one line in a table: `function<&name_hash>(0x407690, "zge::name_hash")` or `method<...>` for functions that take their object in
   ecx, `function_std<...>` when the function removes its arguments itself. Address and name stay in this form, the tools count them.
5. **Prove** it (below), commit, take the next group.

## Rules that save time

- **Objects** keep the layout of the original until no original code uses them. One header per class; `static_assert` its size and the offsets
  that are known. Pointers inside are `port::Ptr<T>`, 4 bytes.
- **Numbers.** The original uses the x87 with 53 bits of precision *and* scalar SSE, in one function sometimes. x87 code: compute in `double`, round
  to `float` only where the original stores one. SSE code (`addss`, `mulss`): compute in `float`, in the same order. `fsin`, `fcos`, `fpatan` differ from
  the C library: use the ones in `zge/math.h` (write them with inline assembly when they are first needed). `rsqrtss` and `rcpss` need the
  instruction itself. No `-ffast-math`, no fused multiply-add.
- **Order** of random numbers, allocations and calls is behaviour.
- **Whole numbers** wrap around: use unsigned types where the original overflows.
- **Virtual functions** are called through the object's own table (`port::virtual_call`), so original and new classes mix.
- **Tiny functions that original code calls all the time** need not be bound: a crossing costs about 60 ns. New code uses its own inline version.
  Mention them in the table with `library`, so that they count, only when every caller is new.
- **Templates and copies:** many functions exist several times with other addresses. Write one and bind it to all.
- **Start-up registrations** (0x775000 to 0x7aa000) mostly create tuning values: name, smallest, largest, default, step. They become tables of data.
- **Libraries.** CRI (films, sound streams) is replaced by our own decoders behind the game's calls, not rewritten. Havok is not to be touched yet.
- The hooks in `src/game` change some functions for wide screens and so on. `port::install` refuses those places. When you rewrite such a function,
  build the option into it and remove the hook; `rg -i ADDRESS src/game` finds it.

## Proof

```sh
export XMN_GAME_DIR=.local/game/X-Men
scripts/port/check.sh PROGRAM OUT check 01 09 21     # one mission of each character, both versions side by side; under a minute
scripts/port/check.sh PROGRAM OUT native             # missions 1 to 24 must repeat the recorded course exactly; about three minutes
```

Both must end with SAME for every mission before a commit. `OUT/functions.txt` tells for each function how often it was called, compared, different, and
`outside`: the function reached Windows (files, graphics, sound), so that comparison could not be made. Such functions, and those that no mission calls,
need a test in `tests/<module>`, or are reported as "read only". A function counts as **compared** only when it was.

Missions in lockstep make no pictures. After changes in drawing, menus or effects also compare pictures: `scripts/parity/parity.py`.
Unused memory differs between runs: `XMN_HEAP_FILL=ff`, `00` or `41` fills new blocks, and no function may differ with any of them.
