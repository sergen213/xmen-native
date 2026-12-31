#!/usr/bin/env python3
"""compare_order.py A B [CONTEXT]: where two logs of XMN_ORDER (src/port/order.h) part. Reads A.full and B.full if they exist: the first entry whose function,
caller or argument differs when every address of memory is replaced by the order in which it appears."""
import pathlib, sys
a, b = sys.argv[1:3]; context = int(sys.argv[3]) if len(sys.argv) > 3 else 12
steps = [[l.split() for l in open(p)] for p in (a, b)]
part = [int(x[0]) for x, y in zip(*steps) if x != y]
print(f'steps {len(steps[0])} and {len(steps[1])}, other order of functions in {len(part)}, first {part[:5]}')
if not pathlib.Path(a + '.full').exists(): sys.exit()
def in_memory(v):                                   # the heap of the engine lies among the variables of the program
    return 0x9b5000 <= v < 0x49b5000 or 0x10000 <= v < 0x400000 or 0x4be1000 <= v < 0xc0000000
def entries(path):
    names, out = {}, []
    for l in open(path):
        step, *words = l.split()
        out.append((step, *[f'#{names.setdefault(w, len(names))}' if in_memory(int(w, 16)) else w for w in words]))
    return out
x, y = entries(a + '.full'), entries(b + '.full')
for what, first, last in (('function or caller', 1, 3), ('object or argument', 3, 7)):
    n = next((i for i, (p, q) in enumerate(zip(x, y)) if p[first:last] != q[first:last]), None)
    print(f'--- {what}: ' + (f'entry {n} of {len(x)}, step {x[n][0]}' if n is not None else 'no difference'))
    if n is not None:
        for i in range(max(0, n - context), min(n + 4, len(x), len(y))): print('  ' if x[i] == y[i] else '* ', ' '.join(x[i][1:]), '' if x[i] == y[i] else '   |   ' + ' '.join(y[i][1:]))
