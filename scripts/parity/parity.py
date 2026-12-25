#!/usr/bin/env python3
"""Runs the original (Wine) and xmen-native with the same input on the same schedule and compares what they do. docs/parity.md.

    scripts/parity/parity.py input  NAME                 writes the recorded input of a run
    scripts/parity/parity.py original NAME [--raw]       runs the original; --raw leaves its animated materials alone
    scripts/parity/parity.py native NAME                 runs xmen-native
    scripts/parity/parity.py compare NAME                compares state and pictures of both
    scripts/parity/parity.py all NAME...

Steps and pictures alternate in both programs and the clock moves 33 ms with each step, so equal input at equal steps must give
equal runs. Results: .local/Reference/parity/NAME/{original,native}, or another name of the folder from XMN_PARITY_VARIANT.
XMN_PARITY_GPU=1 draws with the graphics card in both. XMN_NATIVE names the program (build/Reference/src/app/xmen-native).
"""
import argparse
import json
import os
import pathlib
import random
import shutil
import struct
import subprocess
import sys

import numpy
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[2]
BASE = ROOT / ".local/Reference"
OUT = BASE / "parity"
SCREEN = (1024, 768)
KEYS = {"W": 17, "A": 30, "S": 31, "D": 32, "I": 23, "O": 24, "J": 36, "K": 37, "L": 38, ";": 39, "'": 40, "Space": 57, "U": 22,
        "Up": 200, "Down": 208, "Left": 203, "Right": 205}

# level, first step with input, last step, keys that are held, keys that are tapped
RUNS = {
    "wolverine": dict(level="Statue.StatueB", begin=300, end=3000, hold="W A S D Left Right '", tap="J J J L L K Space", seed=1),
    "iceman": dict(level="Statue.StatueA", begin=300, end=3000, hold="W A D S Space", tap="J K L I ;", seed=2),
    "nightcrawler": dict(level="Alk.AlkNCA", begin=300, end=3000, hold="W W A S D Left Right", tap="Space Space J L K '", seed=3),
}


def tap(step, key, code):
    """A key of the menus, as a window message and in DirectInput: virtual key and scan code."""
    return [f"{step} key {key} {code} 0 1 0", f"{step} game_key {code} 1", f"{step + 3} key {key} {code} 0 0 0", f"{step + 3} game_key {code} 0"]


ENTER = (13, 28)
RUNS["menus"] = dict(level=None, end=2000, shots=[150, 300, 400, 429, 490, 590, 890, 1050, 1190, 1290, 1500, 1900], events=[
    *tap(320, *ENTER),                                                   # the first, empty profile
    *(e for n, (letter, code) in enumerate([("L", 38), ("O", 24), ("G", 34), ("A", 30), ("N", 49)])
      for e in (*tap(402 + 5 * n, ord(letter), code), f"{402 + 5 * n} text {letter}")),
    "430 pointer 602 520", "432 button 0 1 602 520", "435 button 0 0 602 520",
    *tap(500, *ENTER), *tap(600, *ENTER),                                # save, go on
    *tap(910, *ENTER), *tap(1070, *ENTER), *tap(1200, *ENTER), *tap(1300, *ENTER)])     # mission map, briefing, difficulty, start
RUNS["films"] = dict(level=None, end=700, shots=[120, 240, 360, 480, 600, 690], events=[], films=True)


def make_input(name):
    """Held and tapped keys at random, from a fixed seed; the format is that of --record-input."""
    run = RUNS[name]
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    if "events" in run:
        lines = sorted(run["events"], key=lambda e: int(e.split()[0])) + [f"{run['end']} game_key 57 0"]
        (folder / "input.txt").write_text(f"xmen-native-input 1\nscreen {SCREEN[0]} {SCREEN[1]}\n" + "\n".join(lines) + "\n")
        return
    rng = random.Random(run["seed"])
    events = []
    step, hold, tap = run["begin"], run["hold"].split(), run["tap"].split()
    while step < run["end"] - 80:
        key = KEYS[rng.choice(hold)]
        length = rng.randint(10, 60)
        events += [(step, key, 1), (step + length, key, 0)]
        for _ in range(rng.randint(0, 4)):
            at, other = step + rng.randint(0, length), KEYS[rng.choice(tap)]
            events += [(at, other, 1), (at + rng.randint(2, 5), other, 0)]
        step += length + rng.randint(1, 12)
    # Overlapping presses of one key: only the first press and the last release count, as on a keyboard.
    down, lines = {}, []
    for at, key, press in sorted(events, key=lambda e: (e[0], e[2])):
        count = down.get(key, 0) + (1 if press else -1)
        if count == press:
            lines.append(f"{at} game_key {key} {press}")
        down[key] = count
    lines.append(f"{run['end']} game_key 57 0")
    (folder / "input.txt").write_text(f"xmen-native-input 1\nscreen {SCREEN[0]} {SCREEN[1]}\n" + "\n".join(lines) + "\n")


def shots(name):
    run = RUNS[name]
    return run["shots"] if "shots" in run else list(range(run["begin"], run["end"], 300))


def script_steps(name):
    """The pictures and draw lists of a run in the order of their steps."""
    return sorted([(s, "shot") for s in shots(name)] + [(s, "trace") for s in RUNS[name].get("traces", [])])


def original(name, raw):
    run, folder = RUNS[name], OUT / name
    arguments = " ".join(([] if run.get("films") else ["-noMovies"]) + ([f"-Level={run['level']}"] if run["level"] else []))
    text = [*([f"#@ arguments {arguments}"] if arguments else []), "#@ clock steps", f"#@ input parity/{name}/input.txt",
            f"#@ trace_state {run.get('dumps', '')}".rstrip(), f"#@ like_native {0 if raw else 1}", f"#@ fix_particles {0 if raw else 1}"]
    for step, what in script_steps(name):
        # Both programs write a draw list a few pictures early or late; compare_draws.py takes the picture of the same step.
        text += [f"at_step {step - 2} 3000", f"shot {step:05}.png"] if what == "shot" else [f"at_step {step - 4} 3000", f"trace {step:05} 5"]
    text += [f"at_step {run['end']} 3000", "quit"]
    variant = os.environ.get("XMN_PARITY_VARIANT", "original-raw" if raw else "original")
    scenario = folder / f"{name}-{variant}.txt"
    scenario.write_text("\n".join(text) + "\n")
    environment = {**os.environ, "XMN_REF_OUT": "parity", "XMN_REF_SCREEN": f"{SCREEN[0]}x{SCREEN[1]}"}
    if os.environ.get("XMN_PARITY_GPU"):
        environment |= {"XMN_REF_GPU": "1", "XMN_REF_NAME": "gpu"}
    status = subprocess.run([ROOT / "scripts/reference/run.sh", scenario], cwd=ROOT, env=environment).returncode
    target = folder / variant
    shutil.rmtree(target, ignore_errors=True)
    shutil.move(BASE / "captures/parity" / scenario.stem, target)
    return status


def native(name, pictures=True):
    run, folder = RUNS[name], OUT / name
    target = folder / os.environ.get("XMN_PARITY_VARIANT", "native" if pictures else "native-state")
    shutil.rmtree(target, ignore_errors=True)
    target.mkdir(parents=True)
    script, last = ["limit 3000"], 0
    for step, what in script_steps(name) if pictures else []:
        # The original answers with the picture it presents after the step it was asked in; a shot of xmen-native shows the step
        # before the one it is held at. So the native run is asked one step earlier than NAME says, the original two.
        at = step - 1 if what == "shot" else step
        script += [f"wait_steps {at - last}", f"shot {step:05}.png" if what == "shot" else f"dump draws{step:05}"]
        last = at if what == "shot" else step + 6     # a dump lets the game go on for six steps, see src/app/script.cpp
    script += [f"wait_steps {run['end'] - last}", "quit"]
    (target / "script.txt").write_text("\n".join(script) + "\n")
    program = os.environ.get("XMN_NATIVE", ROOT / "build/Reference/src/app/xmen-native")
    # Logs and shader caches of a test must not land among the player's own.
    environment = {"XDG_STATE_HOME": str(target / "state"), "XDG_CACHE_HOME": str(ROOT / ".local/parity/cache"),
                   **os.environ, "XMN_STATE_TRACE": str(target / "state.bin"), "XMN_STATE_DUMP": run.get("dumps", ""),
                   "SDL_AUDIO_DRIVER": "dummy", "LIBGL_ALWAYS_SOFTWARE": "1", "__GLX_VENDOR_LIBRARY_NAME": "mesa",
                   "__EGL_VENDOR_LIBRARY_FILENAMES": "/usr/share/glvnd/egl_vendor.d/50_mesa.json"}
    command = [program, "--skip-launcher", "--headless", "--classic", "--no-mods", "--lockstep",
               *([] if run.get("films") else ["--no-movies"]), *(["--level", run["level"]] if run["level"] else []),
               "--game-dir", ROOT / ".local/game/X-Men", "--data-dir", target / "data", "--config-dir", target / "config",
               "--renderer", "opengl", "--render-size", f"{SCREEN[0]}x{SCREEN[1]}", "--play-input", folder / "input.txt",
               "--script", target / "script.txt", "--output-dir", target]
    if os.environ.get("XMN_PARITY_GPU"):
        for name_ in ("LIBGL_ALWAYS_SOFTWARE", "__GLX_VENDOR_LIBRARY_NAME", "__EGL_VENDOR_LIBRARY_FILENAMES"):
            environment.pop(name_, None)
        command.insert(0, ROOT / "scripts/gpu.sh")
    if not pictures:
        command[command.index("--renderer"):command.index("--renderer") + 2] = ["--no-pictures"]
    with open(target / "log.txt", "w") as log:
        return subprocess.run(list(map(str, command)), cwd=ROOT, env=environment, stdout=log, stderr=log).returncode


# ---- comparison -------------------------------------------------------------------------------------------------------
HEADER = struct.Struct("<8I2f3f16fI")       # Step in src/app/state_trace.h
ENTITY = numpy.dtype([("table", "<u4"), ("name", "<u4"), ("serial", "<u4"), ("position", "<f4", 3)])
FIELDS = ["updates", "random", "booked", "state", "sub_state", "level", "dt", "health", "player", "camera", "entities"]


def read_trace(path):
    # The original's record is written before the pass books its 33 ms, that of xmen-native after.
    booked = 33 if "original" in path.parent.name else 0
    data, at, steps = path.read_bytes(), 0, {}
    while at + HEADER.size <= len(data):
        v = HEADER.unpack_from(data, at)
        at += HEADER.size
        if v[0] != 0x50455453 or at + v[-1] * ENTITY.itemsize > len(data):
            break
        steps[v[1]] = dict(updates=v[2], random=v[3], booked=v[4] + booked, state=v[5], sub_state=v[6], level=v[7], dt=v[8], health=v[9],
                           player=v[10:13], camera=v[13:29], entities=numpy.frombuffer(data, ENTITY, v[-1], at))
        at += v[-1] * ENTITY.itemsize
    return steps


def same(a, b):
    return a.tobytes() == b.tobytes() if isinstance(a, numpy.ndarray) else numpy.array_equal(a, b)


def compare_state(one, two):
    common = sorted(one.keys() & two.keys())
    first = {}
    for step in common:
        for field in FIELDS:
            if field not in first and not same(one[step][field], two[step][field]):
                first[field] = step
    equal = min(first.values()) - 1 if first else common[-1]
    print(f"  state: {len(common)} common steps, bit-equal up to step {equal}" + ("" if first else " (all)"))
    for field, step in sorted(first.items(), key=lambda e: e[1]):
        a, b = one[step][field], two[step][field]
        if field == "entities":
            if len(a) != len(b):
                text = f"{len(a)} / {len(b)} objects"
            else:
                rows = [i for i in range(len(a)) if a[i].tobytes() != b[i].tobytes()]
                text = f"{len(rows)} of {len(a)} objects, first: {a[rows[0]]} / {b[rows[0]]}"
        elif field == "random":
            text = f"{a:08x} / {b:08x}"
        else:
            text = f"{a} / {b}"
        print(f"    {field}: first different at step {step}: {text}")
    return first, common


def compare_pictures(one, two, folder):
    results = []
    for path in sorted(one.glob("*.png")):
        other = two / path.name
        if not path.stem.isdigit() or not other.exists():
            continue
        a, b = (numpy.asarray(Image.open(p).convert("RGB")).astype(int) for p in (path, other))
        if a.shape != b.shape:
            print(f"  picture {path.stem}: size {a.shape} / {b.shape}")
            continue
        d = numpy.abs(a - b).max(axis=2)
        results.append((path.stem, int(d.max()), float(d.mean()), 100 * float((d > 16).mean())))
        folder.mkdir(exist_ok=True)
        Image.fromarray(numpy.clip(d * 8, 0, 255).astype(numpy.uint8)).save(folder / path.name)
        print(f"  picture {path.stem}: max {d.max()}, mean {d.mean():.3f}, above 16: {100 * (d > 16).mean():.3f} %")
    return results


def compare(name, raw=False):
    folder = OUT / name
    a, b = folder / ("original-raw" if raw else "original"), folder / "native"
    if not (b / "state.bin").exists() or (folder / "native-state/state.bin").exists() and (folder / "native-state/state.bin").stat().st_mtime > (b / "state.bin").stat().st_mtime:
        b = folder / "native-state"
    print(name + (" (original with its own animation)" if raw else ""))
    first, common = compare_state(read_trace(a / "state.bin"), read_trace(b / "state.bin"))
    pictures = compare_pictures(a, b, folder / "difference")
    (folder / "result.json").write_text(json.dumps({"steps": len(common), "first_difference": first, "pictures": pictures}, indent=1) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", choices=["input", "original", "native", "compare", "all"])
    parser.add_argument("names", nargs="+", choices=RUNS)
    parser.add_argument("--raw", action="store_true")
    parser.add_argument("--state-only", action="store_true", help="native run without pictures, faster")
    parser.add_argument("--steps", type=int, help="end the runs at this step")
    parser.add_argument("--shots", help="steps of the pictures, separated by commas")
    parser.add_argument("--traces", help="steps at which both write their draw list, for compare_draws.py")
    parser.add_argument("--dumps", help="steps at which both write the game's variables, 71 MB each")
    options = parser.parse_args()
    status = 0
    for name in options.names:
        if options.steps:
            RUNS[name]["end"] = options.steps
        for key in ("shots", "traces"):
            if getattr(options, key) is not None:
                RUNS[name][key] = [int(s) for s in getattr(options, key).split(",") if s]
        if options.dumps:
            RUNS[name]["dumps"] = options.dumps
        if options.what in ("input", "all"):
            make_input(name)
        if options.what in ("original", "all"):
            status |= original(name, options.raw)
        if options.what in ("native", "all"):
            status |= native(name, not options.state_only)
        if options.what in ("compare", "all"):
            compare(name, options.raw)
    return 1 if status else 0


if __name__ == "__main__":
    sys.exit(main())
