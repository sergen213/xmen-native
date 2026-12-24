#!/usr/bin/env python3
"""Compares the draws of one picture: a trace of the original against a frame dump of xmen-native. docs/parity.md.

    scripts/parity/compare_draws.py TRACE FOLDER [--list N]

TRACE comes from the probe ("trace NAME N", with the clock "steps"), FOLDER from --dump-frame or "dump FOLDER" in a test script. The
picture with the same simulation step is taken. The two programs number textures, shaders and states differently, so for these the
check is that every value of the one always stands for the same value of the other. Numbers must be equal.
"""
import argparse
import collections
import json
import pathlib
import re
import struct
import sys


def real(word):
    return struct.unpack("<f", struct.pack("<I", word))[0]


def read_trace(path, step):
    """The draws of the picture of this step, with the shader constants that were set when they were made."""
    constants, pixel_constants, transforms = {}, {}, {}
    viewport = scissor = None
    draws, clears, copies, found = [], [], [], None
    summary, rubbish = None, False
    for line in path.read_text().splitlines():
        if line.startswith("# picture"):
            if found is not None:
                break
            if int(line.split()[-1]) == step:
                found, draws, clears, copies = step, [], [], []
            continue
        if line.startswith("= draw"):
            summary = line
            continue
        head, _, data = line.partition(" : ")
        words = [int(w, 16) for w in data.split()]
        part = head.split()
        method, arguments, caller = part[1].split(".")[1], [int(a, 16) for a in part[2:-1]], part[-1][1:]
        if method in ("SetVertexShaderConstantF", "SetPixelShaderConstantF"):
            if method.startswith("SetV") and arguments[0] <= 30 < arguments[0] + arguments[2]:
                rubbish = caller == "4899e2"
            target = constants if method.startswith("SetV") else pixel_constants
            for n in range(arguments[2]):
                target[arguments[0] + n] = tuple(words[4 * n:4 * n + 4])
        elif method == "SetTransform":
            transforms[arguments[0]] = words
        elif method == "SetRenderTarget" and arguments[0] == 0:
            viewport = None                     # Direct3D sets it to the whole target
        elif method == "SetViewport":
            viewport = words[:4] + [real(words[4]), real(words[5])]
        elif method == "SetScissorRect":
            scissor = [words[0], words[1], words[2] - words[0], words[3] - words[1]]
        elif found is not None and method == "Clear":
            clears.append((arguments[2], arguments[3], real(arguments[4]), arguments[5]))
        elif found is not None and method == "StretchRect":
            copies.append(arguments[-1])
        elif summary and method.startswith("Draw"):
            field = dict(re.findall(r"(\w+)=(\[[^\]]*\]|\S+)", summary))
            draws.append(dict(method=method, caller=caller, field=field, constants=dict(constants), pixel=dict(pixel_constants),
                              viewport=viewport, scissor=scissor, transforms=dict(transforms), primitives=int(field["count"]), rubbish=rubbish))
            summary = None
    return found, draws, clears, copies


def indices(primitive, count):
    return {4: count * 3, 5: count + 2, 2: count * 2, 3: count + 1, 1: count, 6: count + 2}[primitive]


class Mapping:
    """Checks that two sets of names stand for the same things."""
    def __init__(self, name):
        self.many = name == "vertex shader"     # a shader has one program for each set of outputs that is needed
        self.name, self.there, self.back, self.wrong = name, {}, {}, []

    def add(self, draw, one, two):
        if self.there.setdefault(one, two) != two or (self.back.setdefault(two, one) != one and not self.many):
            self.wrong.append((draw, one, two, self.there[one], self.back.get(two)))


# Written from uninitialised stack memory at 0x4899e2 except for x and w, and read only as x and w: the light tables of the shaders.
STACK_RUBBISH = {30 + n for n in range(8)}


def close(a, b):
    return a == b or (a is not None and b is not None and abs(a - b) <= 2e-5 * max(1.0, abs(a), abs(b)))


def compare(trace, folder, most=8):
    frame = json.loads((folder / "frame.json").read_text())
    step, one, clears, copies = read_trace(trace, frame["step"])
    if step is None:
        print(f"{trace} has no picture of step {frame['step']}")
        return 1
    commands = frame["commands"]
    two = [c for c in commands if c["type"] == "Draw"]
    problems = collections.Counter()
    examples = collections.defaultdict(list)

    def problem(kind, text):
        problems[kind] += 1
        if len(examples[kind]) < most:
            examples[kind].append(text)

    print(f"step {step}: {len(one)} draws of the original, {len(two)} of xmen-native")
    other_clears = [c for c in commands if c["type"] == "Clear"]
    other_copies = [c for c in commands if c["type"] == "StretchRect"]
    if len(clears) != len(other_clears):
        problem("clears", f"{len(clears)} / {len(other_clears)}")
    if len(copies) != len(other_copies):
        problem("copies", f"{len(copies)} / {len(other_copies)}")
    order = [d["caller"].lstrip("0") for d in one]
    other_order = [d["caller"].lstrip("0") for d in two]
    if order != other_order:
        at = next((n for n, (a, b) in enumerate(zip(order, other_order)) if a != b), min(len(one), len(two)))
        problem("order", f"draw {at}: called from {order[at:at + 3]} / {other_order[at:at + 3]}")

    maps = {name: Mapping(name) for name in ("texture", "vertex shader", "cull", "depth function", "blend", "stencil", "topology", "vertex layout", "alpha function")}
    compared, pixel_programs = 0, {}
    for n, (a, b) in enumerate(zip(one, two)):
        f = a["field"]
        primitive = int(f["primitive"])
        maps["topology"].add(n, primitive, b["topology"])
        if indices(primitive, a["primitives"]) != b["count"]:
            problem("count", f"draw {n}: {indices(primitive, a['primitives'])} / {b['count']}")
        vertex_program, pixel_program = b["program"].split()
        maps["vertex shader"].add(n, vertex_program, f["vs"])
        stages = f["ps"] if f["ps"] != "fixed" else " ".join(f[f"stage{i}"] for i in range(4) if f"stage{i}" in f)
        variant = f"{stages} fog {f['fog'][0]} test {f['test'][0] != '0' and f['test'][2] != '8'} textures {[i for i in range(4) if f'tex{i}' in f]}"
        if pixel_programs.setdefault(variant, pixel_program) != pixel_program:       # one program may serve several variants
            problem("pixel program", f"draw {n}: {variant} is {pixel_program}, before {pixel_programs[variant]}")
        size = "x".join(map(str, frame["targets"][b["targets"]]["size"]))
        if f" {size} " not in f["target"] or (f["depth"] == "[none]") != (frame["targets"][b["targets"]]["depth"] is None):
            problem("target", f"draw {n}: {f['target']} {f['depth']} / {frame['targets'][b['targets']]}")
        maps["cull"].add(n, f["cull"], b["cull"])
        layout = json.dumps([(x["location"], x["format"], x["offset"]) for x in b["attributes"]])
        maps["vertex layout"].add(n, f["vertex"] + f["vs"], layout + f["vs"])
        z = f["z"].split(",")
        if (z[0] != "0") != b["depth_test"] or (z[0] != "0" and (z[1] != "0") != b["depth_write"]):
            problem("depth", f"draw {n}: {f['z']} / {b['depth_test']},{b['depth_write']}")
        if z[0] != "0":
            maps["depth function"].add(n, z[2], b["depth_compare"])
        on, _, factors = f["blend"].partition(":")
        if (on != "0") != b["blend"]:
            problem("blend", f"draw {n}: {f['blend']} / {b['blend']}")
        elif on != "0":
            for x, y, what in zip(factors.split(","), (b["blend_src"], b["blend_dst"], b["blend_op"]), ("factor", "factor", "operation")):
                maps["blend"].add(n, what + x, what + str(y))
        if int(f["mask"], 16) != b["write_mask"]:
            problem("colour mask", f"draw {n}: {f['mask']} / {b['write_mask']}")
        s_on, _, stencil = f["stencil"].partition(":")
        no_effect = s_on != "0" and re.match(r"(3,1,1,1,ref=0,|8,1,1,1,)", stencil)      # always passes and keeps the value
        if no_effect:
            pass
        elif (s_on != "0") != ("stencil" in b):
            problem("stencil", f"draw {n}: {f['stencil']} / {b.get('stencil')}")
        elif s_on != "0":
            v, other = re.split(r"[,=]", stencil), b["stencil"]
            maps["stencil"].add(n, "function" + v[0], f"function{other['compare']}")
            for x, y in zip(v[1:4], (other["pass"], other["fail"], other["depth_fail"])):
                maps["stencil"].add(n, "operation" + x, f"operation{y}")
            if int(v[5], 16) != b["stencil_reference"] & 0xFFFFFFFF or int(v[7], 16) & 255 != other["read"] & 255 or int(v[9], 16) & 255 != other["write"] & 255:
                problem("stencil numbers", f"draw {n}: {stencil} / {b['stencil_reference']} {other}")
        # xmen-native moves the viewport by half a pixel, because Direct3D 9 has its pixel centres at whole numbers.
        if a["viewport"] and not all(close(x, y) for x, y in zip(a["viewport"], [b["viewport"][0] - 0.5, b["viewport"][1] - 0.5, *b["viewport"][2:]])):
            problem("viewport", f"draw {n}: {a['viewport']} / {b['viewport']}")
        if f["scissor"] != "0" and a["scissor"] and a["scissor"] != b["scissor"]:
            problem("scissor", f"draw {n}: {a['scissor']} / {b['scissor']}")
        if not close(float(f["bias"]), b["depth_bias"]):
            problem("depth bias", f"draw {n}: {f['bias']} / {b['depth_bias']}")
        textures = {i: f[f"tex{i}"].strip("[]").split() for i in range(4) if f"tex{i}" in f}
        for i, name in enumerate(b["textures"]):
            if name is None or i not in textures:
                continue                        # a texture that no stage reads is left out of the dump
            maps["texture"].add(n, textures[i][0], name)
            size = "x".join(map(str, frame["textures"][str(name)]["size"][:2]))
            if size != textures[i][2]:
                problem("texture size", f"draw {n} stage {i}: {textures[i][1:4]} / {size}")
        if "alpha" in b:
            t_on, _, test = f["test"].partition(":")
            maps["alpha function"].add(n, test.split(",")[0] if t_on != "0" else "8", b["alpha"][0])
            if t_on != "0" and abs(int(test.split(",")[1]) / 255 - b["alpha"][1]) > 0.003 and abs(int(test.split(",")[1]) - b["alpha"][1]) > 0.003:
                problem("alpha reference", f"draw {n}: {test} / {b['alpha']}")
        if "fog" in b:
            fog = f["fog"].split(",")
            if (f["fog"][0] != "0") != bool(b["fog"]["enable"]):
                problem("fog", f"draw {n}: {f['fog']} / {b['fog']}")
            elif f["fog"][0] != "0" and not (close(float(fog[1]), round(b["fog"]["start"], 6)) and close(float(fog[2]), b["fog"]["end"])):
                problem("fog range", f"draw {n}: {f['fog']} / {b['fog']}")
        if f["vs"] != "fixed" and "vs_float" in b:
            for register, value in enumerate(b["vs_float"]):
                words = a["constants"].get(register)
                if words is None:
                    continue
                compared += 1
                if not all(close(real(w), v) for i, (w, v) in enumerate(zip(words, value))
                           if v is not None and abs(real(w)) < 1e30 and not (register in STACK_RUBBISH and i in (1, 2) and a["rubbish"])):
                    problem(f"vertex constant c{register}", f"draw {n}: {[round(real(w), 5) for w in words]} / {value}")
        if f["ps"] != "fixed" and "ps_float" in b:
            for register, value in enumerate(b["ps_float"]):
                words = a["pixel"].get(register)
                if words is not None and not all(close(real(w), v) for w, v in zip(words, value) if v is not None):
                    problem(f"pixel constant c{register}", f"draw {n}: {[round(real(w), 5) for w in words]} / {value}")
    for m in maps.values():
        for draw, x, y, was, back in m.wrong:
            problem(m.name, f"draw {draw}: {x} is {y}, before {was}; {y} was {back}")
    print(f"  {compared} vertex shader constants compared; {', '.join(f'{len(m.there)} {m.name}' for m in maps.values())}")
    for kind, count in problems.most_common():
        print(f"  {kind}: {count} different")
        for text in examples[kind]:
            print("     " + text[:400])
    if not problems:
        print("  equal")
    return 1 if problems else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("trace", type=pathlib.Path)
    parser.add_argument("folder", type=pathlib.Path)
    parser.add_argument("--list", type=int, default=8, help="examples per kind of difference")
    options = parser.parse_args()
    return compare(options.trace, options.folder, options.list)


if __name__ == "__main__":
    sys.exit(main())
