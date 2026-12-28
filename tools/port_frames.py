#!/usr/bin/env python3
"""Lists for XMN_STACK_FILL_AT=@FILE every function of the original program that has local variables on the stack: address, bytes of
the whole instructions at its start that a jump may replace, bytes that are filled (its frame and a margin), those first bytes, and
where in them a call or jump holds a distance that the copy must adjust.
With all of them filled, a function that reads a local variable which nothing set gets the fill. Needs the "capstone" package.

    tools/port_frames.py EXE FUNCTIONS.tsv > FILE            (the list of `port_inventory.py functions`)
"""
import argparse, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from port_inventory import Image, read_list

CHKSTK, MARGIN, DEFAULT_FRAME = 0x775A30, 0x100, 0x40


def main():
    import capstone
    from capstone.x86 import X86_OP_IMM, X86_OP_REG, X86_REG_EAX, X86_REG_ESP

    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("exe")
    parser.add_argument("functions")
    args = parser.parse_args()
    image = Image(args.exe)
    machine = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    machine.detail = True
    counts = {"listed": 0, "without locals": 0, "start cannot be replaced": 0}
    for at, row in sorted(read_list(args.functions).items()):
        if not image.is_code(at):
            continue
        code = image.text[at - image.start : at - image.start + row["size"]]
        start, frame, last_eax, targets, replaceable, distances = 0, 0, 0, set(), True, []
        for index, i in enumerate(machine.disasm(bytes(code), at)):
            relative = i.group(capstone.CS_GRP_BRANCH_RELATIVE)
            if start < 5:
                if relative and i.size == 5 and i.bytes[0] in (0xE8, 0xE9):
                    distances.append(start + 1)
                elif relative:
                    replaceable = False
                replaceable &= not i.group(capstone.CS_GRP_RET) and i.mnemonic != "int3"
                start += i.size
            operands = i.operands
            if relative and operands[0].type == X86_OP_IMM:
                targets.add(operands[0].imm)
                if i.mnemonic == "call" and operands[0].imm == CHKSTK:
                    frame = max(frame, last_eax)
            if len(operands) == 2 and operands[0].type == X86_OP_REG and operands[1].type == X86_OP_IMM:
                if operands[0].reg == X86_REG_ESP and i.mnemonic in ("sub", "add"):
                    value = operands[1].imm & 0xFFFFFFFF
                    if i.mnemonic == "add":
                        value = (1 << 32) - value
                    if value < 1 << 20:
                        frame = max(frame, value)
                elif operands[0].reg == X86_REG_EAX and i.mnemonic == "mov":
                    last_eax = operands[1].imm
            if index < 8 and i.mnemonic == "push" and i.op_str in ("ecx", "eax"):  # room for a local of 4 bytes
                frame = max(frame, DEFAULT_FRAME)
        if not frame:
            counts["without locals"] += 1
        elif not replaceable or start < 5 or any(at < t < at + start for t in targets):
            counts["start cannot be replaced"] += 1
        else:
            counts["listed"] += 1
            print(f"{at:x} {start} {frame + MARGIN} {bytes(code[:start]).hex()}", *distances)
    print(counts, file=sys.stderr)


if __name__ == "__main__":
    main()
