#!/usr/bin/env python3
"""Functions of the original program that are not rewritten and that our code can still reach.

    tools/port_reach.py [OUT.tsv]       run in a worktree; prints a table, writes address, size, name, class, why, "used" (ran in a mission)

A function counts as reachable when our sources name it (calls through original*.h, any address of a function), when it stands in a class table that our
sources name or that such a function names, when the game's start data pair it with a name (the kinds of objects, tasks and impulses that levels and scripts
create by name), or when such a function calls it. `src/port/unreachable.tsv` lists functions that were read and can never be called, each with its reason; they
do not count, nor what only they call. Havok is counted by itself: it goes as a whole (docs/physics.md)."""
import sys, re, pathlib, struct, collections, bisect
import port_inventory as inv
rows, used = inv.load(); done = inv.rewritten()
lib = set()
srcs = {p: p.read_text() for p in pathlib.Path("src").rglob("*.*") if p.suffix in (".cpp", ".h")}
for t in srcs.values():
    for a in re.findall(r'(?:bind_library<[^;]*?>\("xmen", |plan\.instead\(|library<[^>]*>\()0x([0-9a-f]+)', t): lib.add(int(a, 16))
dead = pathlib.Path("src/port/unreachable.tsv")
covered = set(done) | lib | ({int(l.split("\t")[0], 16) for l in dead.read_text().splitlines() if l and l[0] != "#"} if dead.exists() else set())
exe = open(next(pathlib.Path(".local/game/X-Men").glob("[Xx]men.exe")), "rb").read()
pe = struct.unpack_from("<I", exe, 0x3c)[0]; n = struct.unpack_from("<H", exe, pe + 6)[0]; o = pe + 24 + struct.unpack_from("<H", exe, pe + 20)[0]
secs = [struct.unpack_from("<IIII", exe, o + 40 * i + 8) for i in range(n)]
def word(a):
    r = a - 0x400000
    for vs, va, rs, ro in secs:
        if va <= r < va + rs - 3: return struct.unpack_from("<I", exe, ro + r - va)[0]
    return 0
words = collections.Counter(w for t in srcs.values() for w in re.findall(r"\w+", re.sub(r"//[^\n]*", "", t)))
named = collections.defaultdict(set); stale = []
def live(t, p):                                          # drops one-line declarations of originals whose name occurs nowhere else
    out = []
    for l in t.split("\n"):
        m = re.match(r"\s*(?:inline )?constexpr (?:auto|addr|\S+) (\w+)\s*(?:=|\{)", l)
        if m and "original" in p.name and l.rstrip().endswith(";") and "," not in re.sub(r"\([^()]*\)|<[^;]*>", "", l) and words[m[1]] < 2: stale.append((p.name, m[1])); continue
        out.append(l)
    return "\n".join(out)
for p, t in srcs.items():
    if "havok" in str(p) or "/physics" in str(p): continue
    t = live(re.sub(r"//[^\n]*", "", t), p)
    for m in re.findall(r"0x([0-9a-f]{6})\b", t):
        a = int(m, 16)
        if a in rows and a not in covered: named[a].add(p.name)
        elif 0x7aa000 <= a < 0x8b0000:                       # a class table?
            k = 0
            while k < 400 and word(a + 4 * k) in rows:
                f = word(a + 4 * k)
                if f not in covered: named[f].add(f"table {a:x}+{4*k:x} in {p.name}")
                k += 1
def text(a):
    r = a - 0x400000
    for vs, va, rs, ro in secs:
        if va <= r < va + rs: return re.match(rb"[A-Za-z][\w .]{2,}(?=\0)", exe[ro + r - va:][:64])
hav = lambda a: 0x6cc000 <= a < 0x71a000 or 0x73b700 <= a < 0x775000
for a in range(0x81f000, 0x8be000, 4):                       # {name, function that creates it}
    f = word(a + 4)
    if f in rows and f not in covered and not hav(f) and 0x7aa000 <= word(a) < 0x81f000 and (m := text(word(a))): named[f].add(f"created by the name {m[0].decode()}")
def leads_to(a, calls=True):                                         # what the code of an original function calls, names, or names a class table of
    r = a - 0x400000
    for vs, va, rs, ro in secs:
        if va <= r < va + rs: code = exe[ro + r - va:][:rows[a]["size"]]
    for i in range(len(code) - 3):
        t, k = struct.unpack_from("<I", code, i)[0], 0
        if t in rows: yield t
        elif calls and i and code[i - 1] in (0xe8, 0xe9) and (called := a + i + 4 + t & 0xffffffff) in rows: yield called
        while 0x7aa000 <= t < 0x81f000 and k < 400 and word(t + 4 * k) in rows: yield word(t + 4 * k); k += 1
callees = collections.defaultdict(set); starts = sorted(rows)
for at, r in rows.items():
    for c in r["callers"]:
        i = bisect.bisect_right(starts, c) - 1
        if i >= 0: callees[starts[i]].add(at)
# What a rewritten function hands on in the original: a function pointer or a class table. Ours hands on the same, so their entries can be called, too.
for a in done:
    if a in rows and not hav(a):
        for c in leads_to(a, calls=False):
            if c in rows and c not in covered: named[c].add(f"handed on by {done[a]}")
reach, todo = dict.fromkeys(named, 0), list(named)
while todo:
    a = todo.pop()
    for c in callees[a] | (set() if hav(a) else set(leads_to(a))):
        if c not in reach and c not in covered: reach[c] = a; todo.append(c)
for i, (nm, lo, hi) in enumerate(inv.AREAS + [("all", 0, 1 << 32)]):
    d = [a for a in named if lo <= a < hi]; m = [a for a in reach if lo <= a < hi]
    print(f"{i:2} {nm:42} named {len(d):5} {sum(rows[a]['size'] for a in d):7}   reachable {len(m):5} {sum(rows[a]['size'] for a in m):8}")
print("declarations of originals that nothing uses:", " ".join(f"{p}:{n}" for p, n in stale[:12]), "..." if len(stale) > 12 else "")
with open(sys.argv[1] if len(sys.argv) > 1 else "/dev/null", "w") as f:
    for a in sorted(reach): print(f"{a:08x}\t{rows[a]['size']}\t{rows[a]['name']}\t{rows[a]['owner']}\t{'; '.join(sorted(named[a])[:3]) if a in named else f'called by {reach[a]:x}'}\t{'used' if a in used else ''}", file=f)
