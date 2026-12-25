"""Which registers carry arguments and results? The original was built with link-time code generation, so its functions follow no fixed
convention. Used by port_inventory.py; needs the "capstone" package.

inputs(f):  registers that f, or a function it calls, may read before writing them. Saving a register with push is no use of it.
results(f): registers that some caller reads after its call of f, before writing them, although f or its callees write them.
Both follow every path inside a function. Checked with the virtual functions, which can take ecx only: eax, ecx, edx and xmm are right in 1,914 of 1,916,
ebx, esi, edi, ebp and st0 are listed without need in about 6 %. A register that is only pushed as an argument of a call may be missing.
 Indirect calls count as calls of an ordinary thiscall function. "?" marks an analysis that had to give up."""
import bisect, collections, functools

import capstone
from capstone import x86

GENERAL = {"eax": "eax", "ax": "eax", "al": "eax", "ah": "eax", "ecx": "ecx", "cx": "ecx", "cl": "ecx", "ch": "ecx", "edx": "edx", "dx": "edx", "dl": "edx",
           "dh": "edx", "ebx": "ebx", "bx": "ebx", "bl": "ebx", "bh": "ebx", "esi": "esi", "si": "esi", "edi": "edi", "di": "edi", "ebp": "ebp", "bp": "ebp"}
PROLOGUE = 0x7760A0  # _SEH_prolog of the C library: rearranges the registers of its caller
SCRATCH = {"eax", "ecx", "edx"} | {f"xmm{n}" for n in range(8)}
POP = {"fstp", "faddp", "fsubp", "fsubrp", "fmulp", "fdivp", "fdivrp", "fcomp", "fucomp", "fistp", "fisttp", "fcomip", "fucomip", "fcompi", "fucompi", "fxch"}
PUSH = {"fld", "fild", "fldz", "fld1", "fldpi", "fldl2e", "fldlg2", "fldln2"}


class Registers:
    def __init__(self, text, start, rows):
        self.text, self.start, self.rows, self.starts = text, start, rows, sorted(rows)
        self.machine = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.machine.detail = True
        self.active = set()

    @functools.lru_cache(maxsize=None)
    def code(self, at):
        size = self.rows[at]["size"]
        return {i.address: i for i in self.machine.disasm(self.text[at - self.start : at - self.start + size], at)}

    @functools.lru_cache(maxsize=None)
    def steps(self, at):
        """address -> (read, written, following addresses, called function, x87 depth change)"""
        code, result = self.code(at), {}
        for address, i in code.items():
            read, written = self.access(i, self.room(at))
            name, following, called = i.mnemonic, [address + i.size], None
            target = i.operands[0].imm if i.operands and i.operands[0].type == x86.X86_OP_IMM else None
            if name == "call":
                called = target if target is not None else 0
            elif name == "ret" or name == "int3":
                following = []
            elif name == "jmp":
                if target is None:
                    following = [a for a in self.table(i) if a in code]
                    called = None if following else 0
                elif target in code:
                    following = [target]
                else:
                    following, called = [], target
            elif name.startswith("j") and target is not None:
                following.append(target)
            result[address] = (read, written, [a for a in following if a in code], called, name)
        return result

    def table(self, i):
        """Targets of a jump through a table inside the code."""
        operand = i.operands[0]
        if operand.type != x86.X86_OP_MEM or not operand.mem.disp:
            return []
        targets, at = [], operand.mem.disp - self.start
        while 0 <= at + 4 <= len(self.text) and self.start <= (value := int.from_bytes(self.text[at : at + 4], "little")) < self.start + len(self.text) and len(targets) < 256:
            targets.append(value)
            at += 4
        return targets

    @functools.lru_cache(maxsize=None)
    def room(self, at):
        """Pushes of ecx in front of everything else only make room on the stack."""
        found = set()
        for i in self.code(at).values():
            if i.mnemonic == "push" and i.op_str == "ecx":
                found.add(i.address)
            elif i.mnemonic not in ("push", "mov", "sub"):
                break
        return found

    def access(self, i, room):
        name = i.mnemonic
        read, written = (set(map(i.reg_name, r)) for r in i.regs_access())
        read, written = ({GENERAL.get(r, r) for r in s if r in GENERAL or r.startswith("xmm")} for s in (read, written))
        same = len(i.operands) == 2 and all(o.type == x86.X86_OP_REG for o in i.operands) and i.operands[0].reg == i.operands[1].reg
        if same and name in ("xor", "sub", "pxor", "xorps", "xorpd", "sbb"):
            read = set()
        elif (same and name == "mov") or (name == "lea" and i.operands[1].mem.base == i.operands[0].reg and not i.operands[1].mem.index and not i.operands[1].mem.disp):
            read, written = set(), set()  # padding
        elif name in ("or", "and") and i.operands[0].type == x86.X86_OP_REG and i.operands[1].type == x86.X86_OP_IMM and i.operands[1].imm == (-1 if name == "or" else 0):
            read = set()  # a constant
        elif name == "push" and i.address in room:
            read = set()
        elif name.startswith(("movss", "movsd", "movaps", "movups", "movd", "movlps", "movhps", "cvt")) and i.operands[0].type == x86.X86_OP_REG:
            if name.startswith(("movss", "movsd", "cvt")) and i.operands[1].type == x86.X86_OP_MEM:
                written |= {i.reg_name(i.operands[0].reg)} if i.reg_name(i.operands[0].reg).startswith("xmm") else set()
            read -= written - {i.reg_name(o.reg) for o in i.operands[1:] if o.type == x86.X86_OP_REG}
        return read, written - {"esp"}

    @functools.lru_cache(maxsize=None)
    def writes(self, at, depth=0):
        if at not in self.rows or depth > 6:
            return frozenset(SCRATCH)
        found = set()
        for _, written, _, called, name in self.steps(at).values():
            if name != "pop":
                found |= written
            if called is not None:
                found |= self.writes(called, depth + 1) if called else SCRATCH
        return frozenset(found & SCRATCH)

    def inputs(self, at):
        return self._inputs(at)[0]

    @functools.lru_cache(maxsize=None)
    def _inputs(self, at, depth=0):
        if at not in self.rows or not self.rows[at]["size"] or at == PROLOGUE:
            return frozenset(), False
        if at in self.active or depth > 12:
            return frozenset(), True
        self.active.add(at)
        found, unsure = self.live(at, at, depth)
        self.active.discard(at)
        return frozenset(found), unsure

    def live(self, at, begin, depth):
        """Registers read before they are written, from `begin` on. x87: a value taken that was never put there is "st0"."""
        steps, found, unsure = self.steps(at), set(), False
        code, keeps = self.code(at), {"ebx", "esi", "edi", "ebp"} if begin == at else set()
        seen = collections.defaultdict(lambda: None)
        work = [(begin, frozenset(), 0, frozenset())]
        while work:
            address, defined, height, saved = work.pop()
            known = seen[address]
            if known is not None and known <= defined:
                continue
            seen[address] = defined if known is None else known & defined
            defined = seen[address]
            if address not in steps:
                continue
            read, written, following, called, name = steps[address]
            if name == "push" and (register := code[address].op_str) in keeps - saved - defined:
                read, saved = set(), saved | {register}  # the first push on this way keeps the caller's value
            elif name == "pop" and code[address].op_str in saved:
                saved, defined, written = saved - {code[address].op_str}, defined - {code[address].op_str}, set()  # and here it is back
            found |= read - defined
            if name.startswith("f") and not name.startswith(("fld", "fild", "fn", "fst ")) and height <= 0 and self.needs_stack(address, at):
                found.add("st0")
            height += name in PUSH
            height -= name in POP and name != "fxch"
            if called is not None:
                need, more = self._inputs(called, depth + 1) if called else (frozenset(), False)
                unsure |= more
                if "st0" in need and height > 0:
                    need, height = need - {"st0"}, height - 1
                found |= set(need) - defined
                written = written | (self.writes(called) if called else SCRATCH)
                height = max(height, 0) + (1 if not called or self.leaves_float(called) else 0)
            for a in following:
                work.append((a, defined | written, height, saved))
        return found, unsure

    def needs_stack(self, address, at):
        i = self.code(at)[address]
        return i.mnemonic not in PUSH and i.mnemonic not in ("fninit", "fldcw", "fnstcw", "fwait", "fnstsw", "fnclex", "femms", "ffree", "fincstp", "fdecstp")

    @functools.lru_cache(maxsize=None)
    def leaves_float(self, at, depth=0):
        if at not in self.rows or depth > 4:
            return False
        steps, seen, work = self.steps(at), set(), [(at, 0)]
        while work:
            address, height = work.pop()
            if address in seen or address not in steps:
                continue
            seen.add(address)
            _, _, following, called, name = steps[address]
            height += (name in PUSH) - (name in POP and name != "fxch")
            if called:
                height += self.leaves_float(called, depth + 1)
            if not following:
                if name == "ret" or called:
                    return height > 0
                continue
            work += [(a, height) for a in following]
        return False

    def results(self, at):
        """Two maps register -> up to three calls after which it is read: written by the function (a result), or not (the caller keeps something there)."""
        found, kept = collections.defaultdict(list), collections.defaultdict(list)
        written = self.writes(at)
        for caller in self.rows[at]["callers"]:
            k = bisect.bisect_right(self.starts, caller) - 1
            owner = self.starts[k] if k >= 0 else None
            if owner is None or not self.rows[owner]["size"]:
                continue
            for address, (_, _, following, called, _) in self.steps(owner).items():
                if called != at:
                    continue
                for a in following:
                    for r in self.live(owner, a, 0)[0] & (SCRATCH | ({"st0"} if self.leaves_float(at) else set())):
                        places = found if r in written or r == "st0" else kept
                        if len(places[r]) < 3:
                            places[r].append(address)
        return found, kept
