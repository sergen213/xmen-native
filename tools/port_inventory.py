#!/usr/bin/env python3
"""Lists the functions of the original program for the rewrite: address, size, owner, use. Needs the "capstone" package.

  tools/port_inventory.py functions EXE GHIDRA_INDEX OUT.tsv            complete list, with what the disassembler missed
  tools/port_inventory.py report                                        counts for docs/port-status.md
  tools/port_inventory.py todo FIRST LAST [--all]                       what is left between two addresses, callees first
  tools/port_inventory.py show ADDRESS...                               class, callers, callees, machine code and pseudocode of functions

GHIDRA_INDEX: lines "address name size=N callers=...". The last three read .local/port/functions.tsv (OUT.tsv), .local/port/used.txt (made
with XMN_COVERAGE, see src/port/coverage.h), .local/ghidra/Xmen.exe.c and the program. All of it comes from your own copy: keep it out of the repository.
Columns of OUT.tsv: address, size, how it was found, name, owner class, virtual tables ("class:slot"), callers.
"""
import argparse, bisect, collections, re, signal, struct, sys
from pathlib import Path

BASE = 0x400000


class Image:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        pe = struct.unpack_from("<I", self.data, 0x3C)[0]
        count, optional = struct.unpack_from("<H", self.data, pe + 6)[0], struct.unpack_from("<H", self.data, pe + 20)[0]
        self.sections = []
        for i in range(count):
            at = pe + 24 + optional + i * 40
            size, start, raw_size, raw = struct.unpack_from("<IIII", self.data, at + 8)
            self.sections.append((self.data[at : at + 8].rstrip(b"\0").decode(), BASE + start, min(size, raw_size), raw))
        _, self.start, size, raw = self.sections[0]
        self.text, self.end = self.data[raw : raw + size], self.start + size

    def offset(self, address):
        for _, start, size, raw in self.sections:
            if start <= address < start + size:
                return raw + address - start
        return None

    def word(self, address):
        at = self.offset(address)
        return struct.unpack_from("<I", self.data, at)[0] if at is not None and at + 4 <= len(self.data) else None

    def is_code(self, address):
        return address is not None and self.start <= address < self.end

    def is_jump_table(self, address):
        """Two addresses of code in a row; the first bytes of a function can look like one."""
        return self.is_code(self.word(address)) and self.is_code(self.word(address + 4))

    def may_start(self, address):
        """The compiler starts functions at multiples of 16, behind padding or directly behind the end of another one."""
        if not self.is_code(address) or address % 16:
            return False
        if address == self.start:
            return True
        at = address - self.start
        return self.text[at - 1] in (0xCC, 0x90, 0xC3) or self.text[at - 3] == 0xC2 or self.text[at - 5] == 0xE9


def readable(name):
    """'.?AVFoo@Bar@@' -> 'Bar::Foo'; templates stay as they are."""
    name = re.sub(r"^\.\?A[VUW]\d?", "", name)
    return "::".join(reversed(name.removesuffix("@@").split("@"))) if "?$" not in name else name


def virtual_tables(image, known):
    inside = bytearray(len(image.text) // 16 + 1)          # multiples of 16 in the middle of a known function
    for at, (_, size, _) in known.items():
        if image.is_code(at):
            for k in range((at - image.start) // 16 + 1, min((at - image.start + size - 1) // 16 + 1, len(inside))):
                inside[k] = 1
    # Behind a jump table there is no padding, so the bytes in front say nothing.
    method = lambda f: f in known or (image.is_code(f) and f % 16 == 0 and not inside[(f - image.start) // 16] and image.text[f - image.start] not in (0xCC, 0x90, 0)
                                      and not image.is_jump_table(f))
    """Run-time type information of Visual C++: type name <- locator <- word before each virtual table."""
    types = {}
    for m in re.finditer(rb"\.\?A[VUW][^\0]{1,400}\0", image.data):
        for _, start, size, raw in image.sections:
            if raw <= m.start() - 8 < raw + size:
                types[start + m.start() - 8 - raw] = readable(m.group()[:-1].decode("latin1"))
    constant = [s for s in image.sections if s[0] in (".rdata", ".data")]
    words = [(start + k, struct.unpack_from("<I", image.data, raw + k)[0]) for _, start, size, raw in constant for k in range(0, size - 3, 4)]
    locators = {}
    for at, value in words:
        if value == 0 and (kind := image.word(at + 12)) in types and (hierarchy := image.word(at + 16)) and image.word(hierarchy) == 0:
            locators[at] = (types[kind], image.word(at + 4), hierarchy)
    starts = {at + 4: locators[value] for at, value in words if value in locators}
    tables = []
    for at, (name, offset, hierarchy) in sorted(starts.items()):
        methods = []
        # Behind the table come constants, and some of them look like addresses of code.
        while method(f := image.word(at + 4 * len(methods))) and (not methods or at + 4 * len(methods) + 4 not in starts):
            methods.append(f)
        if methods:
            tables.append((at, name, offset, methods, base_names(image, types, hierarchy)))
    return tables


def base_names(image, types, hierarchy):
    count, array = image.word(hierarchy + 8) or 0, image.word(hierarchy + 12)
    names = []
    for i in range(min(count, 64)):
        described = image.word(array + 4 * i)
        names.append(types.get(image.word(described), "?") if described else "?")
    return names[1:]


def nearby(known, at):
    """Functions that may reach up to this place."""
    return (b for b in range(at - 4096, at) if b in known)


def owner_of(method, places, bases):
    """The most basic class among those whose tables contain the method is the one that defined it."""
    names = {name for name, _ in places}
    return min(names, key=lambda n: (len(bases.get(n, [])), n)) if names else ""


def functions(args):
    import capstone

    image = Image(args.exe)
    machine = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    known = {}
    for line in open(args.index):
        if m := re.match(r"([0-9a-f]{8}) (\S+) size=(\d+) callers=(.*)", line):
            known[int(m[1], 16)] = (m[2], int(m[3]), re.findall(r"\b[0-9a-f]{8}\b", m[4]))
    # The index lets some functions begin a few bytes late, behind their first instructions.
    for at in [a for a in known if image.is_code(a) and a % 16 and (a & ~15) not in known and image.text[(a & ~15) - image.start] not in (0xCC, 0x90, 0)]:
        start = at & ~15
        behind_padding = start > image.start and image.text[start - image.start - 1] in (0xCC, 0x90)
        begins_there = image.text[at - image.start : at - image.start + 2] == b"\x8b\xff"  # mov edi, edi
        if behind_padding and not begins_there and not any(start - 4096 < b < start < b + known[b][1] for b in nearby(known, start)):
            name, size, callers = known.pop(at)
            known[start] = (name, size + at - start, callers)
    tables = virtual_tables(image, known)
    bases = {name: base for _, name, offset, _, base in tables if offset == 0}
    places = collections.defaultdict(list)
    for _, name, offset, methods, _ in tables:
        for slot, method in enumerate(methods):
            places[method].append((name, f"{name}{'+%d' % offset if offset else ''}:{slot}"))

    covered = bytearray(len(image.text))
    for at, (_, size, _) in known.items():
        if image.is_code(at):
            covered[at - image.start : at - image.start + size] = b"\1" * len(covered[at - image.start : at - image.start + size])
    found = {f: "virtual" for f in places if f not in known}
    for _, start, size, raw in (s for s in image.sections if s[0] in (".rdata", ".data")):
        for (value,) in struct.iter_unpack("<I", image.data[raw : raw + size // 4 * 4]):
            if image.is_code(value) and value % 16 == 0 and not covered[value - image.start] and value not in known and value not in found:
                if image.text[value - image.start - 1] in (0xCC, 0x90, 0xC3):
                    found[value] = "pointer"
    for k in range(0, len(covered) - 3, 16):  # the compiler starts functions at multiples of 16, after padding
        if not covered[k] and image.text[k] not in (0xCC, 0x90, 0) and image.start + k not in found and image.start + k not in known and (k == 0 or image.text[k - 1] in (0xCC, 0x90)):
            found[image.start + k] = "gap"

    def extent(at, stop):
        far = at
        for i in machine.disasm(image.text[at - image.start : stop - image.start], at):
            after = i.address + i.size
            if i.mnemonic.startswith("j") and i.op_str.startswith("0x"):
                target = int(i.op_str, 16)
                far = max(far, target) if at <= target < stop else far
            if after > far and i.mnemonic in ("ret", "jmp", "int3"):
                return after - at
        return 0

    # What a known function calls is a function, too. New ones may call more.
    looked, waiting = set(), sorted(set(known) | set(found))
    while waiting:
        every = sorted(set(known) | set(found))
        targets = set()
        for at in waiting:
            looked.add(at)
            if not image.is_code(at) or (at in found and image.is_jump_table(at)):
                continue
            following = bisect.bisect_right(every, at)
            stop = min(every[following] if following < len(every) else image.end, at + (known[at][1] if at in known else 0x4000))
            for _, _, name, operand in machine.disasm_lite(image.text[at - image.start : stop - image.start], at):
                if name == "call" and operand.startswith("0x") and image.is_code(target := int(operand, 16)):
                    targets.add(target)
                elif name in ("push", "mov") and (m := re.search(r"(?:^|, )0x([0-9a-f]{6})$", operand)) and image.may_start(target := int(m[1], 16)) and not image.is_jump_table(target):
                    targets.add(target)                    # handed on as a function to call later
                elif at in found and name in ("int3", "ret"):
                    break
        new = {t for t in targets if t not in known and t not in found and (t % 16 == 0 or image.text[t - image.start - 1] in (0xCC, 0x90, 0xC3))}
        found |= {t: "called" for t in new}
        waiting = sorted(new)

    found |= {at: "called" for at in rewritten() if at not in known and at not in found}  # somebody has read their code

    # Some words of data only look like an address: what lies inside an earlier function is none.
    certain = sorted(a for a in set(known) | {f for f, how in found.items() if how in ("virtual", "called")} if image.is_code(a))
    rows, inside = [], 0
    for at in sorted(set(certain) | set(found)):
        name, size, callers = known.get(at, ("", 0, []))
        if at not in certain and at < inside:
            continue
        if at not in certain and image.is_jump_table(at):
            continue  # the jump table of a switch
        following = bisect.bisect_right(certain, at)
        size = size or extent(at, certain[following] if following < len(certain) else image.end)
        if at in found and size == 0:
            continue
        inside = max(inside, at + size)
        rows.append((at, size, found.get(at, "index"), name, owner_of(at, places[at], bases) if at in places else "",
                     " ".join(p for _, p in places.get(at, [])[:12]), " ".join(callers)))
    with open(args.out, "w") as f:
        for r in rows:
            f.write("\t".join([f"{r[0]:08x}", *map(str, r[1:])]) + "\n")
    print(len(rows), "functions,", sum(r[1] for r in rows) // 1024, "KB;", dict(collections.Counter(r[2] for r in rows)), "; classes with tables:", len(bases))


def read_list(path):
    rows = {}
    for line in open(path):
        at, size, how, name, owner, tables, callers = line.rstrip("\n").split("\t")
        rows[int(at, 16)] = dict(size=int(size), how=how, name=name, owner=owner, tables=tables.split(), callers=[int(c, 16) for c in callers.split()])
    return rows


ROOT = Path(__file__).resolve().parent.parent
AREAS = [("Foundation: texts, XML, objects, tuning", 0x401000, 0x448000), ("Scene, effects, meshes, menu engine", 0x448000, 0x4C8000),
         ("World: objects, spawning, AI", 0x4C8000, 0x568000), ("Missions, characters, attacks, cameras", 0x568000, 0x5E8000),
         ("Sound events, HUD, menus, main program", 0x5E8000, 0x630000), ("Library for films (CRI)", 0x630000, 0x66797B),
         ("Direct3D helpers (D3DX)", 0x66797B, 0x6CC000), ("Havok", 0x6CC000, 0x71A000), ("Scripts of menus: Lua bindings (Sidecar)", 0x71A000, 0x71EA00),
         ("Lua", 0x71EA00, 0x72E000), ("Packages and elements of menus (Sidecar)", 0x72E000, 0x73B700), ("Havok, second part", 0x73B700, 0x775000),
         ("Registrations at the start", 0x775000, 0x7AA000)]


def load():
    rows = read_list(ROOT / ".local/port/functions.tsv")
    first_caller = collections.defaultdict(set)
    for line in open(ROOT / ".local/port/used.txt"):
        at, caller = (int(x, 16) for x in line.split())
        first_caller[at if at in rows else at & ~15].add(caller)  # recorded before a late start was corrected
    return rows, first_caller


def rewritten():
    """Every line of a table in a bindings file has the address first: function<&f>(0x401000, "zge::f")."""
    found = {}
    for path in (ROOT / "src").rglob("*bindings*.cpp"):
        if "// Not installed" in (text := path.read_text()): # written, but the original runs
            continue
        for at, name in re.findall(r"\(0x([0-9a-f]+),\s*\"([^\"]+)\"[,)]", text):
            found[int(at, 16)] = name
    return found


def report(args):
    rows, used = load()
    done = rewritten()
    for at in set(done) - set(rows):
        print(f"warning: {done[at]} is bound to {at:#x}, which is no known function")
    line = lambda name, members: [name, len(members), sum(rows[a]["size"] for a in members) // 1024]
    # Written by the merges: every function that ran beside the original without a difference.
    compared = ROOT / ".local/port/compared.txt"
    compared = {int(l.split()[0], 16) for l in open(compared)} if compared.exists() else set()
    print("| Part | Functions | KB | Used in missions 1 to 24 | KB | Rewritten | KB | Share of the used code | Not compared |\n|---|---:|---:|---:|---:|---:|---:|---:|---:|")
    for name, first, last in AREAS + [("**Together**", 0, 1 << 32)]:
        members = [a for a in rows if first <= a < last]
        entered, new = [a for a in members if a in used], [a for a in members if a in done]
        bytes_used, bytes_new = (sum(rows[a]["size"] for a in s if a in used) for s in (entered, new))
        values = line(name, members) + line("", entered)[1:] + line("", new)[1:]
        print("| " + " | ".join(map(str, values)) + f" | {100 * bytes_new / max(bytes_used, 1):.1f} % | {len([a for a in new if a not in compared])} |")


def owners_of_calls(rows):
    """callee -> functions that call it, and the other way round"""
    starts = sorted(rows)
    callees = collections.defaultdict(set)
    for at, row in rows.items():
        for caller in row["callers"]:
            i = bisect.bisect_right(starts, caller) - 1
            if i >= 0:
                callees[starts[i]].add(at)
    return callees


def todo(args):
    rows, used = load()
    done, callees = rewritten(), owners_of_calls(rows)
    first, last = int(args.first, 16), int(args.last, 16)
    left = [a for a in rows if first <= a < last and a not in done and (args.all or a in used)]
    depth, inside = {}, set(left)

    def deep(a, path=()):
        if a not in depth:
            if a in path or len(path) > 200:
                return 0
            depth[a] = 1 + max((deep(c, path + (a,)) for c in callees[a] if c in inside), default=0)
        return depth[a]

    print(f"{len(left)} functions, {sum(rows[a]['size'] for a in left) // 1024} KB left; columns: depth, address, size, calls original code elsewhere, name or class:slot")
    for a in sorted(left, key=lambda a: (deep(a), a)):
        elsewhere = sum(c not in inside and c not in done for c in callees[a])
        print(f"{deep(a):3} {a:08x} {rows[a]['size']:5} {elsewhere:3} {rows[a]['name'].replace('FUN_%08x' % a, '')} {' '.join(rows[a]['tables'][:2])}")


def show(args):
    import subprocess

    rows, used = load()
    done, callees = rewritten(), owners_of_calls(rows)
    exe = next(p for p in (ROOT / ".local/game/X-Men").iterdir() if p.name.lower() == "xmen.exe")
    name = lambda a: done.get(a) or (rows[a]["tables"] or [rows[a]["name"]])[0] or "?" if a in rows else "?"
    try:
        import port_registers

        image = Image(exe)
        registers = port_registers.Registers(image.text, image.start, rows)
    except ImportError:
        registers = None
        print("no analysis of registers: run this with .local/venv/bin/python")
    pseudo = open(ROOT / ".local/ghidra/Xmen.exe.c", errors="replace").read()
    for at in (int(a, 16) for a in args.address):
        row = rows[at]
        print(f"==== {at:08x} {name(at)}, {row['size']} bytes, {'used' if at in used else 'never used in missions 1 to 24'}{', rewritten' if at in done else ''}")
        print("tables:", " ".join(row["tables"]) or "-", "\ncallers:", " ".join(f"{c:08x}({name(c)})" for c in row["callers"][:12]) or "-",
              "\nfirst return addresses:", " ".join(f"{c:08x}" for c in sorted(used.get(at, []))[:6]) or "-",
              "\ncallees:", " ".join(f"{c:08x}({name(c)})" for c in sorted(callees[at])) or "-")
        if registers:
            need, unsure = registers._inputs(at)
            places = lambda found: " ".join(f"{r}({' '.join(f'{p:x}' for p in at_calls)})" for r, at_calls in sorted(found.items())) or "-"
            results, kept = registers.results(at)
            print(f"registers read as arguments: {' '.join(sorted(need)) or '-'}{' (recursive, incomplete)' if unsure else ''}; results that callers read: {places(results)}; "
                  f"callers rely on these staying as they are: {places(kept)}")
        code = subprocess.run(["objdump", "-d", "-M", "intel", "--no-show-raw-insn", f"--start-address={at}", f"--stop-address={at + row['size']}", exe], capture_output=True, text=True).stdout
        print("\n".join(code.splitlines()[7:]))
        begin = pseudo.find(f"//==== {at:08x} ")
        if begin >= 0:
            print(re.sub(r"^.*\n", "", pseudo[begin : pseudo.find("//==== ", begin + 8)], count=1).strip())


def main():
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(required=True)
    p = commands.add_parser("functions")
    p.add_argument("exe"), p.add_argument("index"), p.add_argument("out")
    p.set_defaults(run=functions)
    commands.add_parser("report").set_defaults(run=report)
    p = commands.add_parser("todo")
    p.add_argument("first"), p.add_argument("last"), p.add_argument("--all", action="store_true", help="also what no mission has used")
    p.set_defaults(run=todo)
    p = commands.add_parser("show")
    p.add_argument("address", nargs="+")
    p.set_defaults(run=show)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    sys.exit(main())
