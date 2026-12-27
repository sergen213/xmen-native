#!/usr/bin/env python3
"""Finds names in the rewritten code that do not say what a thing is.

  port_names.py                 count per module
  port_names.py list [PATH...]  every place that uses such a name, as path:line
  port_names.py hints           fields of unknown meaning that a line with a text of the game fills or reads: the text often is the name

"gap" is a declaration (often only room in a structure of the original), "used" a line that works with the value. Judged by the text of one line,
so the split is approximate.
"""
import collections
import pathlib
import re
import signal
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MODULES = ("zge", "world", "heroes", "menus", "movement", "physics", "havok", "port", "game")
NAME = re.compile(r"\b(?:unknown\w*|sub_[0-9a-f]{5,}|FUN_\w+|DAT_\w+|LAB_\w+|param_\d+|local_[0-9a-f]+\b|[a-z]{1,2}Var\d+|(?:field|word|dword|byte|data|flag|slot)_(?:0x)?[0-9a-f]*\d[0-9a-f]*\b)")
TEXT = re.compile(r'"(?:\\.|[^"\\])*"')
DECLARATION = re.compile(r"\s*(?:struct \w+[^{]*\{\s*)?(?:(?:mutable|const|volatile|static) )*[\w:]+(?:<[^()]*>)?[ *&](?:[^()=.]|\{\})*$")


def places(paths):
    for path in paths:
        for number, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
            code = TEXT.sub('""', line).split("//")[0]
            for found in NAME.finditer(code):
                before = code[: found.start()]
                gap = not re.search(r"(\.|->)\s*$", before) and bool(DECLARATION.match(before))
                yield path, number, found[0], gap, line.strip()


def sources(wanted):
    if wanted:
        for name in wanted:
            path = pathlib.Path(name)
            yield from sorted(p for p in path.rglob("*") if p.suffix in (".h", ".cpp")) if path.is_dir() else [path]
        return
    for module in MODULES:
        yield from sorted(p for p in (ROOT / "src" / module).rglob("*") if p.suffix in (".h", ".cpp"))


def main():
    mode, wanted = (sys.argv[1] if len(sys.argv) > 1 else "count"), sys.argv[2:]
    if mode not in ("count", "list", "hints"):
        sys.exit(__doc__)
    found = list(places(sources(wanted)))
    if mode == "count":
        gaps, used = collections.Counter(), collections.Counter()
        for path, _, _, gap, _ in found:
            (gaps if gap else used)[path.relative_to(ROOT / "src").parts[0]] += 1
        print("| Module | Used | Gaps |\n|---|---:|---:|")
        for module in MODULES:
            if gaps[module] or used[module]:
                print(f"| `src/{module}` | {used[module]} | {gaps[module]} |")
        print(f"| **Together** | {sum(used.values())} | {sum(gaps.values())} |")
        return
    for path, number, name, gap, line in found:
        if gap or (mode == "hints" and not TEXT.search(line)):
            continue
        print(f"{path.resolve().relative_to(ROOT)}:{number}: {name}: {line[:170]}")


if __name__ == "__main__":
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)
    main()
