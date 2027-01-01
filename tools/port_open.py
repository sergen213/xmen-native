#!/usr/bin/env python3
"""Functions of the original program about which nobody has decided yet.

    tools/port_open.py [OUT.tsv]       run in a worktree; prints a table by part, writes address, size, class, name and why it is open

port_reach.py asks what our code can still reach, and misses what it cannot follow. This asks the other way round. A function is settled when it is rewritten,
stands in src/port/unreachable.tsv, or when only settled functions call it and neither data of the program nor our sources name its address (then it was a
part of them). Everything
else is open. The libraries that were replaced as a whole and Havok are left out."""
import sys, re, pathlib, struct, collections, bisect
import port_inventory as inv
rows, used = inv.load(); done = inv.rewritten()
srcs = "".join(p.read_text() for p in pathlib.Path("src").rglob("*.*") if p.suffix in (".cpp", ".h"))
code_only = re.sub(r"//[^\n]*", "", "".join(p.read_text() for p in pathlib.Path("src").rglob("*.*") if p.suffix in (".cpp", ".h") and "/havok" not in str(p)))
ours_name = {int(a, 16) for a in re.findall(r"\b0x([0-9a-f]{6})\b", code_only)} # our code still calls or hands on what lies there
lib = {int(a, 16) for a in re.findall(r'(?:bind_library<[^;]*?>\("xmen", |plan\.(?:instead|jump)\(|library<[^>]*>\()0x([0-9a-f]+)', srcs)}
dead = {int(l.split("\t")[0], 16) for l in open("src/port/unreachable.tsv") if re.match(r"[0-9a-f]{6,8}\t", l)}
hav = lambda a: 0x6cc000 <= a < 0x71a000 or 0x73b700 <= a < 0x775000
WHOLE = [(lo, hi) for n, lo, hi in inv.AREAS if re.match(r"Library for films|Direct3D helpers|Lua$|Scripts of menus|Packages and elements|Havok", n)]
whole = lambda a: hav(a) or any(lo <= a < hi for lo, hi in WHOLE)
exe = open(next(pathlib.Path(".local/game/X-Men").glob("[Xx]men.exe")), "rb").read()
pe = struct.unpack_from("<I", exe, 0x3c)[0]; n = struct.unpack_from("<H", exe, pe + 6)[0]; o = pe + 24 + struct.unpack_from("<H", exe, pe + 20)[0]
secs = [struct.unpack_from("<IIII", exe, o + 40 * i + 8) for i in range(n)]
def raw(a, size):
    r = a - 0x400000
    for vs, va, rs, ro in secs:
        if va <= r < va + rs: return exe[ro + r - va:][:min(size, va + rs - r)]
    return b""
# The index of functions was made from calls that a disassembler followed. What it missed: code that is called or named at a place between two functions.
def add_missing():
    starts = sorted(rows); found = set()
    text = raw(0x401000, 0x3a4000)
    ends = lambda t: 0x401000 < t < 0x79e000 and t not in rows and t % 16 == 0
    after_code = lambda t: text[t - 0x401000 - 1] in (0xcc, 0x90, 0xc3) or text[t - 0x401000 - 3] == 0xc2 or text[t - 0x401000 - 5] == 0xe9
    # A word of the data that looks like an address is often just a number; a function starts where code ends, also behind a jump
    # through a register or a table (a destructor behind a tail call).
    after_jump = lambda t: (after_code(t) or text[t - 0x401000 - 2] == 0xeb or text[t - 0x401000 - 2] == 0xff and 0xe0 <= text[t - 0x401000 - 1] <= 0xe7
                            or text[t - 0x401000 - 3] == 0xff and 0x60 <= text[t - 0x401000 - 2] <= 0x67 or text[t - 0x401000 - 6] == 0xff and text[t - 0x401000 - 5] in (0x25, 0xa0, 0xa1, 0xa2))
    for lo, size in ((0x7aa000, 0x75000), (0x81f000, 0x9f000)):
        d = raw(lo, size)
        found |= {w for i in range(0, len(d) - 3, 4) if ends(w := struct.unpack_from("<I", d, i)[0]) and after_jump(w)}
    for i in range(1, len(text) - 4):
        w = struct.unpack_from("<I", text, i)[0]
        if text[i - 1] in (0xe8, 0xe9) and ends(t := 0x401000 + i + 4 + w & 0xffffffff): found.add(t)
        elif ends(w) and after_code(w) and text[i - 1] in (0x68, 0xb8, 0xb9, 0xba, 0xbb, 0xbe, 0xbf): found.add(w)
    # An address that our code only names (a patched place, a constant) is a function only if code ends before it.
    found |= {a for a in ours_name if ends(a) and a % 16 == 0 and after_code(a)}
    everything = sorted(set(starts) | found)
    for a, b in zip(everything, everything[1:]):
        if a in found: rows[a] = dict(rows[starts[0]], size=b - a, owner="", name="not in the index", callers=[])
        elif rows[a]["size"] > b - a: rows[a] = dict(rows[a], size=b - a)
    return found
missed = add_missing()
in_data = collections.defaultdict(list)                  # function -> places in the data that hold its address
for lo, size in ((0x7aa000, 0x75000), (0x81f000, 0x9f000)):
    d = raw(lo, size)
    for i in range(0, len(d) - 3, 4):
        w = struct.unpack_from("<I", d, i)[0]
        if w in rows: in_data[w].append(lo + i)
callers = collections.defaultdict(set); names = collections.defaultdict(set)
for a, r in rows.items():
    code = raw(a, r["size"])
    for i in range(len(code) - 3):
        w = struct.unpack_from("<I", code, i)[0]
        if w in rows and w != a: names[w].add(a)
        elif i and code[i - 1] in (0xe8, 0xe9) or i > 1 and code[i - 2] == 0x0f and code[i - 1] & 0xf0 == 0x80:
            t = a + i + 4 + w & 0xffffffff
            if t in rows and t != a: callers[t].add(a)
settled = set(done) | lib | dead | {a for a in rows if whole(a)}
alone = set()
while more := {a for a in rows if a not in settled and a not in ours_name and not in_data[a] and (callers[a] or names[a]) and callers[a] | names[a] <= settled}:
    settled |= more; alone |= more
unused = {a for a in rows if a not in settled and a not in ours_name and not in_data[a] and not callers[a] and not names[a]}
left = [a for a in sorted(rows) if a not in settled and a not in unused]
def why(a):
    if a in ours_name: return "our sources name it"
    if in_data[a]: return "in the data at " + " ".join(f"{p:x}" for p in in_data[a][:3])
    return "called by " + " ".join(f"{c:x}" for c in sorted((callers[a] | names[a]) - settled)[:3])
for i, (nm, lo, hi) in enumerate(inv.AREAS + [("all", 0, 1 << 32)]):
    s = lambda g: f"{sum(lo <= a < hi for a in g):5} {sum(rows[a]['size'] for a in g if lo <= a < hi):7}"
    if any(lo <= a < hi and not whole(a) for a in rows): print(f"{i:2} {nm:42} open {s(left)}   part of settled ones {s(alone)}   nobody names them {s(unused)}")
with open(sys.argv[1] if len(sys.argv) > 1 else "/dev/null", "w") as f:
    for a in left: print(f"{a:08x}\t{rows[a]['size']}\t{rows[a]['owner']}\t{rows[a]['name']}\t{why(a)}\t{'ran in a mission' if a in used else ''}", file=f)
