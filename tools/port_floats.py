#!/usr/bin/env python3
"""Finds decimals of the rewrite that miss a number of the original program by a few steps, as after copying from a rounded listing.

  tools/port_floats.py EXE SOURCE... [--all]        EXE: Xmen.exe of your own copy; SOURCE: files, or folders with *.cpp and *.h

0.002083333f is not the float next to 1/480, which the program has: seven digits do not name every float, nine do. Prints file and line, what the
source says and the shortest decimal that gives the neighbour in the program. --all also prints decimals without a neighbour there, which can be
numbers of our own. Exit status 1: something misses a number of the program.
"""
import argparse, re, struct, sys
from pathlib import Path

from port_inventory import Image

STEPS = 16                                      # how far a rounded decimal may be off
LITERAL = re.compile(r"(?<![\w.])((?:\d+\.\d*|\.\d+)(?:[eE][-+]?\d+)?|\d+[eE][-+]?\d+)([fFlL]?)(?![\w.])")
TEXT_OR_COMMENT = re.compile(r'"(?:\\.|[^"\\])*"|//.*')


class Numbers:
    def __init__(self, exe):
        image = Image(exe)
        self.everything = image.data
        self.words = set()                      # of the data, where the compiler keeps constants
        for name, _, size, raw in image.sections:
            if name != ".text":
                part = image.data[raw : raw + size]
                self.words.update(struct.unpack(f"<{len(part) // 4}I", part[: len(part) & ~3]))

    def has(self, value, format):
        return struct.pack(format, value) in self.everything

    def neighbour(self, value):
        bits = struct.unpack("<I", struct.pack("<f", value))[0]
        for step in range(1, STEPS + 1):
            for near in (bits - step, bits + step):
                if near in self.words:
                    return struct.unpack("<f", struct.pack("<I", near))[0], step
        return None


def shortest(value):
    for digits in range(1, 10):
        text = f"{value:.{digits}g}"
        if struct.pack("<f", float(text)) == struct.pack("<f", value):
            return text


def sources(paths):
    for path in map(Path, paths):
        yield from (sorted(p for p in path.rglob("*") if p.suffix in (".cpp", ".h")) if path.is_dir() else [path])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("exe")
    parser.add_argument("sources", nargs="+")
    parser.add_argument("--all", action="store_true")
    options = parser.parse_args()
    numbers, count, misses = Numbers(options.exe), 0, 0
    for path in sources(options.sources):
        for line, text in enumerate(path.read_text().splitlines(), 1):
            for literal, suffix in LITERAL.findall(TEXT_OR_COMMENT.sub("", text)):
                value = float(literal)
                count += 1
                if suffix in ("l", "L") or value == 0 or abs(value) > 3.4e38 or numbers.has(value, "<f") or not suffix and numbers.has(value, "<d"):
                    continue
                if near := numbers.neighbour(value):
                    misses += 1
                    print(f"{path}:{line}: {literal}{suffix} misses {shortest(near[0])}f by {near[1]} step{'s' if near[1] > 1 else ''}")
                elif options.all:
                    print(f"{path}:{line}: {literal}{suffix} is not in the program")
    print(f"{count} decimals, {misses} miss a number of the program", file=sys.stderr)
    return misses > 0


if __name__ == "__main__":
    sys.exit(main())
