#!/usr/bin/env python3
"""The start values of the original's data that the rewritten game needs: what is left to declare, and a worklist by module.

    tools/image_data.py Xmen.exe --index Xmen.exe.idx [--list FILE] [--write DIR]
    tools/image_data.py Xmen.exe --classes 0xADDRESS[=NAME]... --module menus/bindings.cpp
    tools/image_data.py --unused

A developer's tool: it reads the user's own program. The values themselves are declared by hand in the sources
(image/start.h); what --write DIR writes is data of the program in another notation and must never be committed. Roots are the
addresses of data that our sources name; what they point to follows. --list writes one line for each that is not declared yet:
address, size, type, start value kind, module, name, users. Type information, zeros and the paths of the original's source files
need no declaration. --unused names the class tables that are declared but that no code of ours names.
"""
import argparse, bisect, collections, math, os, re, struct, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
# Modules whose numbers are addresses of the original; the others name colours, file formats and the like.
MODULES = ["zge", "world", "heroes", "menus", "effects", "sidecar", "sounds", "lua", "films", "movement", "game", "havok", "bodies", "app"]
CODE = (0x401000, 0x7a5000)
RDATA = (0x7aa000, 0x81e205)
DATA = (0x81f000, 0x4bdf4c4)
INITIALIZED_END = 0x8be000                              # behind it .data starts as zero
PURECALL = 0x7759ba                                     # the compiler's entry for a pure virtual function: never called
# Written by hand, by what they are: (address, size, module, how). Some stand in the code section; a switch of the compiler is one.
SPECIAL = [
    (0x4d6354, 19, "world", "switch table of the loading times"), (0x4db4a8, 9, "world", "switch table of the repeated missions"),
    (0x667990, 164 * 16, "menus", "DirectInput joystick format"), (0x6683d0, 11 * 16, "menus", "DirectInput mouse format"),
    (0x668480, 256 * 16, "menus", "DirectInput keyboard format"), (0x7dd15c, 24, "menus", "DirectInput joystick format"),
    (0x7dd364, 24, "menus", "DirectInput mouse format"), (0x7dd56c, 24, "menus", "DirectInput keyboard format"),
    (0x7c8fe8, 201 * 8 * 4, "heroes", "camera smoothing, computed"), (0x85d700, 1024, "menus", "CRC-32 table, computed"),
    (0x85ebe8, 5938, "menus", "glyphs of the key window's font"), (0x860320, 0x40012, "menus", "picture of that font, our own drawing"),
]
SOURCE_PATH = re.compile(rb"^(\.\\|\\Ports\\|[cd]:\\).*\.(c|h|cpp)$", re.IGNORECASE)
RTTI = ("locator", "type", "hierarchy", "base list", "base")
DECLARATION = re.compile(r"\b(?:image::(Start<[^;{]*?>|EmptyList|Text|Import|Table|Library|Type)|(Identifier))\s+(?=\w)")
SHADER = re.compile(rb"(^|\n)\s*(vs|ps)\.1\.\d|ShaderFragment_|#define\s|(^|\n)\s*(mov|add|sub|mul|mad|dp3|dp4|m3x[234]|m4x[34]|lrp|rsq|rcp|tex|texld|texm3x\w+|texbem\w*|def|sge|slt|min|max|frc|expp|logp|lit|dst|cnd|cmp)(_\w+)*\s+[a-z]+\w*[\.\[,]")


class Program:
    def __init__(self, path):
        self.bytes = open(path, "rb").read()
        pe = struct.unpack_from("<I", self.bytes, 0x3c)[0]
        count, optional = struct.unpack_from("<H", self.bytes, pe + 6)[0], struct.unpack_from("<H", self.bytes, pe + 20)[0]
        self.base = struct.unpack_from("<I", self.bytes, pe + 24 + 28)[0]
        self.sections = []
        for i in range(count):
            _, vsize, rva, raw_size, raw = struct.unpack_from("<8sIIII", self.bytes, pe + 24 + optional + 40 * i)
            self.sections.append((self.base + rva, max(vsize, raw_size), raw_size, raw))
        self.imports = {}
        table = self.base + struct.unpack_from("<I", self.bytes, pe + 24 + 96 + 8)[0]
        while True:
            names, _, _, dll, first = struct.unpack("<5I", self.read(table, 20))
            if not first:
                break
            library = self.string(self.base + dll).decode().lower().removesuffix(".dll")
            for k in range(1 << 16):
                entry = self.word(self.base + (names or first) + 4 * k)
                if not entry:
                    break
                name = f"#{entry & 0xffff}" if entry >> 31 else self.string(self.base + entry + 2).decode()
                self.imports[self.base + first + 4 * k] = (library, name)
            table += 20

    def read(self, at, size):
        for start, extent, raw_size, raw in self.sections:
            if start <= at < start + extent:
                o = at - start
                piece = self.bytes[raw + o:raw + min(o + size, raw_size)] if o < raw_size else b""
                return piece + bytes(size - len(piece))
        return bytes(size)

    def word(self, at):
        return struct.unpack("<I", self.read(at, 4))[0]

    def string(self, at):
        out = b""
        while True:
            piece = self.read(at + len(out), 64)
            end = piece.find(0)
            if end >= 0:
                return out + piece[:end]
            out += piece


def in_data(v):
    return RDATA[0] <= v < RDATA[1] or DATA[0] <= v < DATA[1]


def is_code(v):
    return CODE[0] <= v < CODE[1]


def printable(c):
    return 32 <= c < 127 or c in (9, 10, 13) or c >= 0xa0


class Sources:
    """The addresses that our sources name, with the modules, the names given to them and the types they are read as."""

    def __init__(self):
        self.users = collections.defaultdict(list)          # address -> [(module, "file:line")]
        self.names = {}
        self.types = collections.defaultdict(set)
        self.bound = {}                                     # address of a function -> name of its binding
        self.declared = collections.defaultdict(set)        # kind of declaration -> addresses
        self.tables = []                                    # (address as written, its number, file) of each declared table
        self.code = {}                                      # file -> its lines without comments
        self.shader_names = {}                              # address of a shader text -> the name of its binding's row
        files = []
        for module in sorted(os.listdir(os.path.join(ROOT, "src"))):
            for folder, _, names in os.walk(os.path.join(ROOT, "src", module)):
                for name in sorted(names):
                    if name.endswith((".cpp", ".h", ".inc")) and not name.startswith("start_") and module not in ("image", "port"):
                        files.append((module, os.path.join(folder, name)))
        constants = self.constants = {}
        self.scoped = collections.defaultdict(list)         # name -> [(namespaces and struct around it, module, address)]
        literal = re.compile(r"(?<![\w.])0x([0-9a-f']{6,9})\b")
        named = re.compile(r"\b(k[A-Z]\w*|[a-z_]\w*)\s*[={]\s*(0x[0-9a-f]{6,7})\b")
        typed = re.compile(r"(?:ref|ptr|Global|Tuning)<([^()]*?)>\s*[({]\s*(0x[0-9a-f]{6,7}|k[A-Z]\w*)\b")
        bound = re.compile(r"(0x[0-9a-f]{6}),\s*\"([^\"]+)\"|\{at\((0x[0-9a-f]{6}),\s*\"([^\"]+)\"")
        shader_row = re.compile(r"\{at\(0x[0-9a-f]+, \"(ShaderFragment_\w+)\"\), 0x[0-9a-f]+, 0x[0-9a-f]+, (0x[0-9a-f]+)\}")
        lines = []
        for module, path in files:
            with open(path, errors="replace") as f:
                self.code[path] = [re.sub(r'(?<!["\\])//.*', "", line) for line in f]
                scopes, depth = [], 0                       # (name, depth at which it opened)
                for number, code in enumerate(self.code[path], 1):
                    if opened := re.match(r"\s*(?:inline\s+)?(?:template\s*<[^>]*>\s*)?(?:namespace|struct|class)\s+([\w:]+)[^;={]*\{", code):
                        scopes.append((opened.group(1), depth))
                    for m in re.finditer(r"\b(k\w+)\s*=\s*(0x[0-9a-f]{6,7})\b", code):
                        self.scoped[m.group(1)].append(("::".join(n for n, _ in scopes).split("::"), module, int(m.group(2), 16)))
                    braces = re.sub(r'"(\\.|[^"\\])*"', '""', code)
                    depth += braces.count("{") - braces.count("}")
                    while scopes and depth <= scopes[-1][1]:
                        scopes.pop()
                    for m in shader_row.finditer(code):
                        self.shader_names[int(m.group(2), 16)] = m.group(1)
                    for m in bound.finditer(code):
                        at = int(m.group(1) or m.group(3), 16)
                        if is_code(at):
                            self.bound.setdefault(at, m.group(2) or m.group(4))
                    for m in named.finditer(code):
                        constants.setdefault(m.group(1), int(m.group(2), 16))
                        if in_data(int(m.group(2), 16)):
                            if len(m.group(1)) > 2:
                                self.names.setdefault(int(m.group(2), 16), m.group(1))
                    lines.append(code)
                    if module not in MODULES:
                        continue
                    for m in literal.finditer(code):
                        at = int(m.group(1).replace("'", ""), 16)
                        if in_data(at):
                            self.users[at].append((module, f"{os.path.relpath(path, ROOT)}:{number}"))
        # Computed tables (start_*.cpp) and the declarations in all files.
        for folder, _, names in os.walk(os.path.join(ROOT, "src")):
            for name in names:
                path = os.path.join(folder, name)
                if name.startswith("start_") and name.endswith(".cpp") and os.path.basename(folder) != "app":
                    with open(path, errors="replace") as f:
                        self.code.setdefault(path, [re.sub(r'(?<!["\\])//.*', "", line) for line in f])
        for path, code in self.code.items():
            if os.path.basename(os.path.dirname(path)) != "image":
                self.declarations(path, "".join(code))
        for code in lines:
            for m in typed.finditer(code):
                at = int(m.group(2), 16) if m.group(2).startswith("0x") else constants.get(m.group(2))
                if at:
                    self.types[at].add(m.group(1).strip())


    def number_of(self, text, path):
        """The address that a literal or a constant's name stands for in this file: of several constants of one name, the one
        whose namespaces hold the qualifiers, then the one of the same module."""
        text = text.strip()
        if re.fullmatch(r"0x[0-9a-f']+", text):
            return int(text.replace("'", ""), 16)
        *qualifiers, name = text.split("::")
        found = self.scoped.get(name, [])
        if qualifiers:
            found = [c for c in found if all(q in c[0] for q in qualifiers)] or found
        module = os.path.relpath(path, ROOT).split(os.sep)[1]
        found = sorted(found, key=lambda c: (c[1] != module, len(c[0])))
        return found[0][2] if found else self.constants.get(name)

    def declarations(self, path, text):
        """The addresses that image::... declarations give. In a statement, each declarator's braces start with its address;
        in the braces of an array or of a library, every inner pair of braces does. image::text<ADDRESS, "..."> declares a text."""
        self.declared["Text"].update(int(m.group(1), 16) for m in re.finditer(r"\bimage::text<\s*(0x[0-9a-f]+)\s*,", text))
        for m in DECLARATION.finditer(text):
            kind, depth, i, quoted, groups = (m.group(1) or m.group(2)).split("<")[0], 0, m.end(), False, []
            while i < len(text) and (depth or quoted or text[i] != ";"):
                c = text[i]
                if quoted:
                    i += c == "\\"
                    quoted = c != '"'
                elif c == '"':
                    quoted = True
                elif c == "{":
                    groups.append((depth, i + 1))
                    depth += 1
                elif c == "}":
                    depth -= 1
                i += 1
            statement = text[m.end():i]
            if kind == "Type":                              # the address under which a cast names it is its last argument
                for value in re.findall(r",\s*(0x[0-9a-f]{6,7}|[\w:]*\bk\w+Type)\s*\}", statement):
                    if (at := self.number_of(value, path)) is not None:
                        self.declared["Type"].add(at)
                continue
            array = re.match(r"\w+\s*\[", statement) or kind == "Library"
            for level, start in groups:
                if level == 0 or (level == 1 and array):
                    first = re.match(r"\s*([\w:']+)\s*[,}]", text[start:start + 120])
                    at = first and self.number_of(first.group(1), path)
                    if at is not None and in_data(at):
                        self.declared[kind].add(at)
                        if kind == "Table" and level == 0:
                            self.tables.append((first.group(1), at, path))

    def unused_tables(self):
        """Declared class tables whose address no code of ours names outside the declaration: nothing puts them into an object."""
        out = []
        for written, at, path in self.tables:
            names = {n for n, found in self.scoped.items() if any(v == at for _, _, v in found)}
            use = re.compile(rf"\b0x{at:x}\b" + "".join(rf"|\b{n}\b" for n in sorted(names)))
            definition = re.compile(rf"\bk\w+\s*=\s*0x{at:x}\b|\bimage::Table\b")
            if not any(use.search(definition.sub("", line)) for code in self.code.values() for line in code):
                out.append(f"{os.path.relpath(path, ROOT)}: the table {written} ({at:#x}) is declared, but no code names it")
        return out


def code_references(program, index, bound):
    """Data addresses that the machine code names: all, and those named by functions that are rewritten."""
    import capstone
    every, rewritten = set(), set()
    disassembler = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    disassembler.detail = True
    for line in open(index):
        parts = line.split()
        start, size = int(parts[0], 16), int(parts[2].split("=")[1])
        for ins in disassembler.disasm(program.read(start, size), start):
            for op in ins.operands:
                v = None
                if op.type == capstone.x86.X86_OP_IMM:
                    v = op.imm & 0xffffffff
                elif op.type == capstone.x86.X86_OP_MEM:
                    v = op.mem.disp & 0xffffffff
                if v is not None and in_data(v):
                    every.add(v)
                    if start in bound:
                        rewritten.add(v)
    return every, rewritten


class Item:
    def __init__(self, at, kind, size, module, value=None):
        self.at, self.kind, self.size, self.module, self.value = at, kind, size, module, value


class Extractor:
    def __init__(self, program, sources, references):
        self.p, self.src = program, sources
        self.code_refs, self.used_refs = references
        pointed = set()
        for start, end in (RDATA, (DATA[0], INITIALIZED_END)):
            for at in range(start, end - 3, 4):
                v = program.word(at)
                if in_data(v):
                    pointed.add(v)
        self.pointed = pointed
        self.locators = self.find_locators()
        self.items = {}
        self.order = collections.deque()
        self.queued = {}
        self.roots = sorted(sources.users)

    def find_locators(self):
        out = set()
        for at in range(RDATA[0], RDATA[1] - 20, 4):
            signature, offset, cd, type_, hierarchy = struct.unpack("<5I", self.p.read(at, 20))
            if signature == 0 and DATA[0] <= type_ < INITIALIZED_END and self.is_type(type_) and RDATA[0] <= hierarchy < RDATA[1]:
                out.add(at)
        return out

    def is_type(self, at):
        return self.p.read(at + 8, 4) in (b".?AV", b".?AU", b".?AW")

    def boundary(self, at):
        return at in self.code_refs or at in self.pointed or at in self.src.users

    def want(self, at, module, why):
        if not (RDATA[0] <= at < RDATA[1] or DATA[0] <= at < INITIALIZED_END or at in self.special) or at in self.items or at in self.queued:
            return
        self.queued[at] = (module, why)
        self.order.append(at)

    def run(self):
        for at, size, module, how in SPECIAL:
            self.add(Item(at, "computed", size, module, how))
        for at in self.roots:
            module = min((u[0] for u in self.src.users[at]), key=MODULES.index)
            self.want(at, module, "source")
        while self.order:
            at = self.order.popleft()
            module, _ = self.queued[at]
            if at not in self.items and not self.covered(at):
                self.take(at, module)

    def covered(self, at):
        keys = self.keys
        i = bisect.bisect_right(keys, at) - 1
        return i >= 0 and keys[i] <= at < keys[i] + self.items[keys[i]].size

    keys = []
    special = {s[0] for s in SPECIAL}

    def add(self, item):
        self.items[item.at] = item
        bisect.insort(self.keys, item.at)

    def kind_of(self, at):
        p = self.p
        if at in p.imports:
            return "import"
        if p.word(at - 4) in self.locators or (at in self.locators and False):
            return "table"
        if at in self.locators:
            return "locator"
        if DATA[0] <= at and self.is_type(at):
            return "type"
        v = p.word(at)
        words = p.read(at, 4)
        short_text = words[0] and all(printable(c) for c in words.split(b"\0")[0]) and b"\0" in words
        if is_code(v) and not short_text and (v in self.src.bound or is_code(p.word(at + 4))):
            return "table"
        hints = self.src.types.get(at, set())
        numeric = any(h.startswith(("float", "double", "int", "uint", "int32", "uint32", "bool")) for h in hints)
        first = p.read(at, 4)
        if first[0] and first[1] == 0 and printable(first[0]) and first[2] and printable(first[2]) and first[3] == 0 and not numeric:
            return "wide"
        raw = p.read(at, 0x8000)
        end = raw.find(0)
        if end >= 1 and all(printable(c) for c in raw[:end]) and not numeric and not is_code(v) and not in_data(v):
            if SHADER.search(raw[:end]):
                return "shader"
            if end >= 2 or at % 4 or v < 0x100:
                return "text"
        return "words"

    def take(self, at, module):
        kind = self.kind_of(at)
        p = self.p
        if kind == "import":
            self.add(Item(at, "import", 4, module, p.imports[at]))
        elif kind == "table":
            entries = []
            while True:
                here = at + 4 * len(entries)
                v = p.word(here)
                if not is_code(v) or (entries and (here in self.code_refs or here in self.src.users)):
                    break
                entries.append(v)
            locator = p.word(at - 4) if p.word(at - 4) in self.locators else None
            start = at - 4 if locator else at
            item = Item(start, "table", at + 4 * len(entries) - start, module, (locator, entries))
            self.add(item)
            if locator:
                self.want(locator, module, "locator")
        elif kind == "locator":
            _, offset, cd, type_, hierarchy = struct.unpack("<5I", p.read(at, 20))
            self.add(Item(at, "locator", 20, module, (offset, cd, type_, hierarchy)))
            self.want(type_, module, "type")
            if hierarchy not in self.items:
                _, flags, count, array = struct.unpack("<4I", p.read(hierarchy, 16))
                bases = [p.word(array + 4 * i) for i in range(count)]
                self.add(Item(hierarchy, "hierarchy", 16, module, (flags, array, bases)))
                self.add(Item(array, "base list", 4 * count, module, bases))
                for base in bases:
                    if base not in self.items:
                        t, inside, in_class, table, in_table, base_flags = struct.unpack("<IIiiiI", p.read(base, 24))
                        self.add(Item(base, "base", 24, module, (t, inside, in_class, table, in_table, base_flags)))
                        self.want(t, module, "type")
        elif kind == "type":
            name = p.string(at + 8)
            self.add(Item(at, "type", 9 + len(name), module, (p.word(at), name)))
            self.want(p.word(at), module, "type table")
        elif kind in ("text", "shader"):
            text = p.string(at)
            self.add(Item(at, kind, len(text) + 1, module, text))
            self.follow_texts(at + len(text) + 1, module)
        elif kind == "wide":
            chars = []
            while True:
                c = struct.unpack("<H", p.read(at + 2 * len(chars), 2))[0]
                if not c:
                    break
                chars.append(c)
            self.add(Item(at, "wide", 2 * len(chars) + 2, module, chars))
        else:
            self.take_words(at, module)

    def follow_texts(self, at, module):
        """A text that stands behind another one and that nothing names is part of the same array of texts."""
        p = self.p
        while True:
            start = at
            while start < at + 256 and not p.read(start, 1)[0]:
                start += 1
            if not p.read(start, 1)[0] or self.boundary(start) or self.boundary(start & ~3) or start >= INITIALIZED_END:
                return
            text = p.string(start)
            if len(text) < 1 or not all(printable(c) for c in text) or (start & 3 and start != at):
                return
            self.add(Item(start, "shader" if SHADER.search(text) else "text", len(text) + 1, module, text))
            at = start + len(text) + 1

    def take_words(self, at, module):
        p = self.p
        end = at + 4
        limit = RDATA[1] if at < RDATA[1] else INITIALIZED_END
        if at % 4:
            end = at + 1
            while end % 4 and not self.boundary(end):
                end += 1
            self.add(Item(at, "bytes", end - at, module, p.read(at, end - at)))
            return
        while end + 4 <= limit and end not in self.src.users and end not in self.items and end not in self.special:
            if end in self.code_refs or end in self.pointed:
                if end not in self.used_refs or self.kind_of(end) != "words":
                    break
            elif self.kind_of(end) in ("locator", "type") or re.match(rb"[ -~\t\r\n]{5,}\0", p.read(end, 0x400)):
                break
            if any(self.boundary(end + k) for k in (1, 2, 3)):
                break                                               # a byte or a text of its own follows
            end += 4
        words = [p.word(a) for a in range(at, end, 4)]
        while len(words) > 1 and not words[-1]:
            words.pop()
        self.add(Item(at, "words", 4 * len(words), module, words))
        for v in words:
            if in_data(v):
                self.want(v, module, "pointer")


def number(word, hints):
    """The C++ for one word that is neither a pointer into the data nor a function."""
    f = struct.unpack("<f", struct.pack("<I", word))[0]
    signed = word - (1 << 32) if word >> 31 else word
    floating = any(h.startswith("float") for h in hints) or (0x2f000000 <= (word & 0x7fffffff) <= 0x4f800000)
    if word and floating and math.isfinite(f) and (f == 0 or 1e-30 < abs(f) < 1e30):
        for precision in range(1, 10):
            text = f"{f:.{precision}g}"
            if struct.pack("<f", float(text)) == struct.pack("<I", word):
                if not any(c in text for c in ".e"):
                    text += ".0"
                return text + "f"
    if -0x10000 <= signed <= 0x10000:
        return str(signed)
    return f"0x{word:x}u"


def quoted(raw):
    out, hexed = '"', False
    for c in raw:
        if c in (34, 92):
            piece = "\\" + chr(c)
        elif c == 10:
            piece = "\\n"
        elif c == 13:
            piece = "\\r"
        elif c == 9:
            piece = "\\t"
        elif 32 <= c < 127:
            piece = chr(c)
            if hexed and piece in "0123456789abcdefABCDEF":
                piece = '" "' + piece
        else:
            piece = f"\\x{c:02x}"
        hexed = piece.startswith("\\x")
        out += piece
    return out + '"'


def wrapped(values, indent, width=140):
    lines, line = [], ""
    for v in values:
        piece = v + ", "
        if line and len(indent) + len(line) + len(piece) > width:
            lines.append(indent + line.rstrip())
            line = ""
        line += piece
    if line:
        lines.append(indent + line.rstrip().rstrip(","))
    return "\n".join(lines)


class Emitter:
    def __init__(self, extractor):
        self.x, self.src = extractor, extractor.src

    def pointer_or_number(self, word, hints):
        if in_data(word) and (word >= INITIALIZED_END or self.x.boundary(word) or word in self.x.items):
            return f"to(0x{word:x})"
        if is_code(word) and word in self.src.bound:
            return f"code(0x{word:x})"
        return number(word, hints)

    def title(self, item):
        at = item.at + 4 if item.kind == "table" and item.value[0] else item.at
        return self.src.names.get(at, "")

    def class_name(self, locator):
        type_ = self.x.p.word(locator + 12)
        parts = self.x.p.string(type_ + 8)[4:].decode("latin-1").rstrip("@").split("@")
        return "::".join(reversed(parts))

    def statement(self, item):
        at, v = item.at, item.value
        if item.kind == "computed":
            return ""
        if item.kind == "shader":
            name = self.src.shader_names.get(at) or self.title(item)
            return f'    w.shader_text(0x{at:x}, "{name}");'
        if item.kind == "import":
            return f'    w.import(0x{at:x}, "{v[0]}", "{v[1]}");'
        if item.kind == "text":
            return f"    w.text(0x{at:x}, {quoted(v)});"
        if item.kind == "wide":
            return f'    w.wide(0x{at:x}, u{quoted(bytes(c for c in v))});' if all(c < 128 for c in v) else f"    w.shorts(0x{at:x}, {{{', '.join(map(str, v + [0]))}}});"
        if item.kind == "bytes":
            return f"    w.bytes(0x{at:x}, {{{', '.join(map(str, v))}}});"
        if item.kind == "table":
            locator, entries = v
            table = at + 4 if locator else at
            names = [f"        0x{e:x}, // {self.src.bound.get(e, 'pure virtual call' if e == PURECALL else 'not rewritten')}" for e in entries]
            title = self.src.names.get(table) or (self.class_name(locator) if locator else "")
            head = f"    w.class_table(0x{table:x}, 0x{locator or 0:x}, {{" + (f" // {title}" if title else "")
            return "\n".join([head, *names, "    });"])
        if item.kind == "locator":
            return f"    w.locator(0x{at:x}, {v[0]}, {v[1]}, 0x{v[2]:x}, 0x{v[3]:x});"
        if item.kind == "type":
            return f"    w.type(0x{at:x}, 0x{v[0]:x}, {quoted(v[1])});"
        if item.kind == "hierarchy":
            flags, array, bases = v
            return f"    w.hierarchy(0x{at:x}, {flags}, 0x{array:x}, {{{', '.join(f'0x{b:x}' for b in bases)}}});"
        if item.kind == "base list":
            return ""                                               # written with its hierarchy
        if item.kind == "base":
            t, inside, in_class, table, in_table, flags = v
            return f"    w.base_class(0x{at:x}, 0x{t:x}, {inside}, {in_class}, {table}, {in_table}, {flags});"
        hints = self.src.types.get(at, set())
        words = v
        if len(words) == 1 and not words[0]:
            return f"    w.zero(0x{at:x}, 4);" if at < INITIALIZED_END else ""
        name = self.src.names.get(at, "")
        comment = f" // {name}" if name else ""
        if any(h == "double" or h.startswith("double[") for h in hints) and len(words) % 2 == 0:
            values = [repr(struct.unpack("<d", struct.pack("<II", words[i], words[i + 1]))[0]) for i in range(0, len(words), 2)]
            return f"    w.doubles(0x{at:x}, {{{', '.join(values)}}});{comment}"
        out = [self.pointer_or_number(word, hints) for word in words]
        if all(o.endswith("f") and not o.startswith(("to(", "0x")) or o == "0" for o in out) and any(o != "0" for o in out):
            method, out = "floats", ["0.0f" if o == "0" else o for o in out]
        elif all(re.fullmatch(r"-?\d+", o) for o in out):
            method = "ints"
        elif all(o.startswith("to(") or o == "0" for o in out):
            method = "pointers"
        else:
            method = "record"
        if method == "pointers":
            out = [o[3:-1] if o.startswith("to(") else o for o in out]
        head = f"    w.{method}(0x{at:x}, {{"
        one = head + ", ".join(out) + "});" + comment
        if len(one) <= 140:
            return one
        return head + comment + "\n" + wrapped(out, "        ") + "\n    });"


HEADER = """// Worklist made by tools/image_data.py from the user's program. NOT for the repository.
#include "image/writer.h"

namespace xmn::{module} {{
"""


def emit(extractor, module, statements):
    # Long functions compile slowly: parts of a few hundred values.
    parts, part, size = [], [], 0
    for s in statements:
        part.append(s)
        size += s.count("\n") + 1
        if size > 600:
            parts.append(part)
            part, size = [], 0
    if part:
        parts.append(part)
    out = HEADER.format(module=module) + "namespace {\n"
    for i, part in enumerate(parts):
        body = "\n".join(part)
        uses = [u for u in ("to", "code") if re.search(rf"(?<![\w.]){u}\(0x", body)]
        out += f"void values_{i + 1}(image::Writer& w) {{\n" + "".join(f"    using image::{u};\n" for u in uses) + body + "\n}\n"
    out += "} // namespace\n\nvoid start_state(image::Writer& w) {\n"
    out += "".join(f"    values_{i + 1}(w);\n" for i in range(len(parts)))
    return out + f"}}\n}} // namespace xmn::{module}\n"


def describe_classes(program, tables, module):
    """The declarations (image/start.h) for the class tables at these addresses (ADDRESS or ADDRESS=name), with the C++ functions
    that are bound there. A type whose address our sources name (a cast) gets that address. A class states its bases only if
    somebody asks for one of them: a cast, or the diagnostics of game/world.cpp."""
    wanted = dict((int(a, 16), name) for a, _, name in (t.partition("=") for t in tables))
    addresses = list(wanted)
    casts = set()
    expressions = {}
    # the whole template argument, wrappers included (plain<&Class::method>): the binding is keyed by it
    row = re.compile(r"\b(?:method|function|function_std)<(.*)>\s*\(\s*(0x[0-9a-f]{6}),\s*\"([^\"]+)\"")
    for folder, _, names in os.walk(os.path.join(ROOT, "src")):
        for name in names:
            if name.endswith(".cpp"):
                for m in row.finditer(open(os.path.join(folder, name), errors="replace").read()):
                    text = m.group(1)
                    text = re.sub(r",\s*Convention::\w+$", "", text)
                    own = os.path.relpath(os.path.join(folder, name), os.path.join(ROOT, "src")) == module
                    at = int(m.group(2), 16)
                    if own or at not in expressions:        # another module's function is named, not referenced: no link to it
                        expressions[at] = f"image::fn<{text}>" if own else f'image::bound("{m.group(3)}")'
    names = {}                                              # address -> the constant that names it, with its class
    for folder, _, files in os.walk(os.path.join(ROOT, "src")):
        for name in sorted(files):
            if not name.endswith(".h"):
                continue
            scope, depth = "", 0
            for line in open(os.path.join(folder, name), errors="replace"):
                casts.update(int(v, 16) for v in re.findall(r"\bk\w+Type\s*=\s*(0x[0-9a-f]{6,7})\b", line))
                opened = re.match(r"(?:template\s*<[^>]*>\s*)?(?:struct|class)\s+(\w+)[^;]*\{", line)
                if opened:
                    scope, depth = opened.group(1) + "::", line.count("{") - line.count("}")
                    continue
                for m in re.finditer(r"\b(k\w+)\s*=\s*(0x[0-9a-f]{6,7})\b", line):
                    names.setdefault(int(m.group(2), 16), scope + m.group(1) if scope else "original::" + m.group(1))
                if scope:
                    depth += line.count("{") - line.count("}")
                    if depth <= 0:
                        scope = ""
    types = {}                                              # descriptor -> variable name

    def declare_type(at):
        if at in types:
            return types[at]
        decorated = program.string(at + 8).decode("latin-1")
        name = re.sub(r"\W+", "_", "_".join(reversed(decorated[4:].rstrip("@").split("@")))) + "_type"
        types[at] = name
        return name

    def bases_of(locator):
        hierarchy = program.word(locator + 16)
        count, array = program.word(hierarchy + 8), program.word(hierarchy + 12)
        return [struct.unpack("<IIiiiI", program.read(program.word(array + 4 * i), 24)) for i in range(count)]

    declared, lines = set(), []

    def declare(flat, offset):
        """flat: the list of all bases in preorder; declares the direct bases first."""
        head, rest, direct = flat[0], flat[1:], []
        while rest:
            child = rest[:rest[0][1] + 1]
            direct.append((declare(child, child[0][2]), child[0][2] - offset))
            rest = rest[len(child):]
        name = declare_type(head[0])
        if head[0] not in declared:
            declared.add(head[0])
            if offset is None:                              # nobody asks for a base: the class alone
                suffix = f", {{}}, 0x{head[0]:x}" if head[0] in casts else ""
                lines.append(f'const image::Type {name}{{"{program.string(head[0] + 8).decode("latin-1")}"{suffix}}};')
                return name
            bases = ", ".join(f"{{&{n}, {o}}}" if o else f"{{&{n}}}" for n, o in direct)
            text = program.string(head[0] + 8).decode("latin-1")
            tail = f", {{{bases}}}" if direct else ""
            if head[0] in casts:
                tail = f", {{{bases}}}, 0x{head[0]:x}"
            lines.append(f'const image::Type {name}{{"{text}"{tail}}};')
        return name

    with open(os.path.join(ROOT, "src", "game", "world.cpp"), errors="replace") as f:
        asked = {f".?AV{n}@@".encode() for n in re.findall(r'base\("(\w+)"\)', f.read())}
    asked.update(program.string(at + 8) for at in casts if program.read(at + 8, 3) == b".?A")
    classes = {}                                            # table -> (offset in the object, its list of bases)
    for table in addresses:
        locator = program.word(table - 4)
        if RDATA[0] <= locator < RDATA[1] and program.word(locator) == 0:
            classes[table] = (program.word(locator + 4), bases_of(locator))
    # Classes with an asked base first: a type that two tables share states its bases if either needs them.
    wanted_bases = {t for t, (_, flat) in classes.items() if any(program.string(b[0] + 8) in asked for b in flat[1:])}
    type_names = {}
    for table in sorted(classes, key=lambda t: t not in wanted_bases):
        offset, flat = classes[table]
        type_names[table] = declare(flat, 0) if table in wanted_bases else declare(flat[:1], None)
    for table in addresses:
        offset, type_name = (classes[table][0], "&" + type_names[table]) if table in classes else (0, "nullptr")
        entries = []
        while True:
            at = table + 4 * len(entries)
            v = program.word(at)
            if not is_code(v) or (entries and at in addresses):
                break
            entries.append(expressions[v] if v in expressions else "image::pure" if v == PURECALL else "image::none")
            if at + 4 in addresses or program.word(at + 4) in range(RDATA[0], RDATA[1]):
                break
        constant = names.get(table)
        variable = wanted[table] or (re.sub(r"(?<!^)(?=[A-Z])", "_", constant.replace("original::", "").replace("::", "").replace("k", "", 1)).lower() if constant else f"table_{table:x}")
        at = constant or f"0x{table:x}"
        lines.append(f"const image::Table {variable}{{{at}, {type_name}, {{{', '.join(entries)}}}{f', {offset}' if offset else ''}}};")
    print("\n".join(lines))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--classes", nargs="+", metavar="ADDRESS", help="print the declarations of these class tables")
    parser.add_argument("--module", help="with --classes: the file below src that takes them, e.g. movement/bindings.cpp")
    parser.add_argument("program", nargs="?")
    parser.add_argument("--index", help="function list: address name size=N (for --list and --write)")
    parser.add_argument("--list")
    parser.add_argument("--write", metavar="DIR", help="a worklist for the conversion, not for the repository")
    parser.add_argument("--unused", action="store_true", help="declared class tables that no code names")
    args = parser.parse_args()
    if args.unused:
        unused = Sources().unused_tables()
        print("\n".join(unused) or "every declared class table is named by code")
        return bool(unused)
    if not args.program:
        parser.error("the program is needed")
    if args.classes:
        return describe_classes(Program(args.program), args.classes, args.module)
    program, sources = Program(args.program), Sources()
    x = Extractor(program, sources, code_references(program, args.index, sources.bound))
    x.run()
    emitter = Emitter(x)

    # What is needed: every address that the sources name, and what the words of a needed item point to. What is left of it: not
    # declared. Type information is not written, and the paths of source files are not taken over.
    declared = sorted(set().union(*sources.declared.values()))
    needed, order = set(), [at for at in x.items if at in sources.users or x.items[at].kind == "table" and at + 4 in sources.users]
    order += [at for at in x.items if x.items[at].kind == "computed"]
    order += [x.keys[i] for at in sources.users if (i := bisect.bisect_right(x.keys, at) - 1) >= 0 and at < x.keys[i] + x.items[x.keys[i]].size]
    while order:
        at = order.pop()
        if at in needed:
            continue
        needed.add(at)
        item = x.items[at]
        if item.kind == "words":
            order += [w for w in item.value if w in x.items]

    def done(item):
        if item.kind == "computed":
            return item.module != "world"                   # the world's are switch tables in code
        if item.kind == "type":
            return item.at not in sources.users or item.at in sources.declared["Type"]
        if item.kind in RTTI or item.kind == "text" and SOURCE_PATH.match(item.value):
            return True
        i = bisect.bisect_left(declared, item.at)
        if i < len(declared) and declared[i] < item.at + item.size:
            return True
        return not any(program.read(item.at, item.size))

    left = sorted(at for at in needed if not done(x.items[at]))
    by_module = collections.Counter((x.items[at].module, x.items[at].kind) for at in left)
    print(f"{len(left)} values are not declared:")
    for (module, kind), count in sorted(by_module.items()):
        print(f"  {module:10} {kind:12} {count:6}")

    rows, totals = [], collections.Counter()
    for at in left:
        item = x.items[at]
        data = program.read(at, item.size)
        kind = {"import": "import", "table": "class table" if item.kind == "table" and item.value[0] else "table", "text": "text",
                "wide": "text", "shader": "shader text", "computed": "computed", "type": "rtti", "locator": "rtti", "hierarchy": "rtti",
                "base list": "rtti", "base": "rtti"}.get(item.kind)
        if not kind:
            words = item.value if item.kind == "words" else []
            if not any(data):
                kind = "zero"
            elif any(in_data(w) and (x.boundary(w) or w in x.items) for w in words):
                kind = "pointer"
            elif any(is_code(w) and w in sources.bound for w in words):
                kind = "table"
            else:
                kind = "number"
        rows.append((at, item.size, item.kind, kind, item.module))
    for _, size, _, kind, _ in rows:
        totals[kind] += 1
        totals[kind, "bytes"] += size
    for kind in sorted(k for k in totals if isinstance(k, str)):
        print(f"  {kind:12} {totals[kind]:6} {totals[kind, 'bytes']:8} bytes")
    unbound = collections.Counter(e for i in x.items.values() if i.kind == "table" for e in i.value[1] if e not in sources.bound)
    print(f"functions in tables that are not rewritten: {len(unbound)}")
    if args.list:
        with open(args.list, "w") as f:
            f.write("address\tsize\ttype\tstart\tmodule\tname\tusers\n")
            for at, size, kind, start, module in rows:
                users = sorted({u[1] for u in sources.users.get(at, []) + (sources.users.get(at + 4, []) if kind == "table" else [])})
                name = sources.names.get(at, "") or sources.names.get(at + 4, "") if kind == "table" else sources.names.get(at, "")
                f.write(f"{at:08x}\t{size}\t{kind}\t{start}\t{module}\t{name}\t{' '.join(users[:4])}\n")
    if args.write:
        by_module = collections.defaultdict(list)
        for at in sorted(x.items):
            item = x.items[at]
            statement = emitter.statement(item)
            if statement:
                by_module[item.module].append(statement)
        for module, statements in sorted(by_module.items()):
            with open(os.path.join(args.write, module + ".cpp"), "w") as f:
                f.write(emit(x, module, statements))
            print(f"{module}.cpp: {len(statements)} values")
        print("modules:", " ".join(sorted(by_module)))


if __name__ == "__main__":
    main()
