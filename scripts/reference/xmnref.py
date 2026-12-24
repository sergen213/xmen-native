#!/usr/bin/env python3
"""Starts the original game with the probe, once per scenario, and collects the results. Run through run.sh.

A scenario is a text file with one command per line; the probe executes it inside the game's process, see
docs/reference-baseline.md. Lines "#@ key value" at its top are for this program:

    #@ save none|supplied|NAME       the saved game to start with (default none): the one supplied with the game, or the
                                     one that scenario NAME leaves behind (that scenario is played first if necessary)
    #@ set NAME=NUMBER               a DWORD below HKCU\\Software\\Activision\\X-Men The Official Game (key\\NAME allowed)
    #@ arguments TEXT                developer command line, for example -noMovies -Level=Alk.AlkWOB
    #@ screen default                leave width and height unset, as after an installation
    #@ pace MS                       at least this long between two pictures
    #@ clock MS                      simulated clock: this far with each picture; runs become repeatable
    #@ clock steps                   steps and pictures alternate, as in xmen-native --lockstep
    #@ input FILE                    a recording of xmen-native --record-input, below .local/Reference
    #@ like_native 1                 animated materials as in xmen-native, see docs/parity.md
    #@ fix_particles 1               show the resting particles that Wine loses, as on Direct3D 9 hardware
    #@ trace_state [N,N...]          state.bin with one record per step, and all variables before these steps
    #@ include NAME                  the commands of another scenario come first
"""
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time

from PIL import Image

HERE = pathlib.Path(__file__).resolve().parent
BASE = HERE.parents[1] / ".local/Reference"
GAME = pathlib.Path(os.environ["XMN_REF_GAME"])
PREFIX = pathlib.Path(os.environ["WINEPREFIX"])
KEY = r"HKCU\Software\Activision\X-Men The Official Game"


def windows(path):
    return "z:\\" + str(path.relative_to(BASE)).replace("/", "\\")


def load(name):
    path = pathlib.Path(os.environ["XMN_REF_CWD"], name)
    if not path.suffix:
        path = HERE / "scenarios" / f"{name}.txt"
    options, commands = {"set": []}, []
    for line in path.read_text().splitlines():
        if not line.startswith("#@"):
            commands.append(line)
            continue
        key, _, value = line[2:].strip().partition(" ")
        if key == "include":
            other, before = load(value.strip())
            options = {**other, **options, "set": other["set"] + options["set"]}
            commands += [entry for entry in before if entry.strip() != "quit"]
        elif key == "set":
            options["set"].append(value.strip())
        else:
            options[key] = value.strip()
    return options, commands


def wine(*arguments):
    # No pipes: Wine's services inherit them, and a reader would wait for the services to end.
    subprocess.run(["wine", *arguments], env={**os.environ, "WINEDEBUG": "-all"}, stdin=subprocess.DEVNULL,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def save_folder():
    return next((PREFIX / "drive_c/users").glob("player/Documents")) / "Activision/X-Men The Official Game/Save"


def prepare(options):
    folder = save_folder()
    if not os.environ.get("XMN_REF_KEEP"):
        shutil.rmtree(folder.parent, ignore_errors=True)
        wine("reg", "delete", KEY, "/f")
        if options.get("save", "none") != "none":
            shutil.copytree(BASE / "saves" / options["save"], folder)
    width, height = os.environ["XMN_REF_SCREEN"].split("x")
    screen = [rf"Profile0\width={width}", rf"Profile0\height={height}"] if options.get("screen") != "default" else []
    for entry in screen + options["set"]:
        name, value = entry.split("=")
        *keys, name = name.split("\\")
        wine("reg", "add", "\\".join([KEY, *keys]), "/v", name, "/t", "REG_DWORD", "/d", value, "/f")


def play(name, live=False):
    options, commands = ({"set": [], "save": os.environ.get("XMN_REF_SAVE", "none")}, []) if live else load(name)
    save = options.get("save", "none")
    if save not in ("none", "supplied") and not (BASE / "saves" / save).exists() and play(save):
        return 1
    out = BASE / "captures" / os.environ.get("XMN_REF_OUT", "") / pathlib.Path(name).stem
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    prepare(options)
    script = out / ("live.txt" if live else "scenario.txt")
    script.write_text("".join(line + "\n" for line in commands))
    environment = {**os.environ, "XMN_PROBE_OUT": windows(out), "XMN_PROBE_SCRIPT": windows(script)}
    environment.setdefault("WINEDEBUG", "-all")
    environment.setdefault("XMN_PROBE_PACE", options.get("pace", "0"))
    environment.setdefault("XMN_PROBE_ARGUMENTS", options.get("arguments", ""))
    environment.setdefault("XMN_PROBE_CLOCK", options.get("clock", "0"))
    if live:
        environment["XMN_PROBE_FOLLOW"] = "1"
    if "input" in options:
        environment["XMN_PROBE_INPUT"] = windows(BASE / options["input"])
    environment.setdefault("XMN_PROBE_LIKE_NATIVE", options.get("like_native", "0"))
    environment.setdefault("XMN_PROBE_FIX_PARTICLES", options.get("fix_particles", "0"))
    if "trace_state" in options:
        environment |= {"XMN_STATE_TRACE": windows(out / "state.bin"), "XMN_STATE_DUMP": options["trace_state"]}
    started = time.time()
    with open(out / "wine.log", "wb") as log:
        status = subprocess.run(["wine", windows(BASE / "tools/launch.exe"), windows(BASE / "tools/probe.dll"), "Xmen.exe"],
                                cwd=GAME, env=environment, stdin=subprocess.DEVNULL, stdout=log, stderr=log).returncode
    if save_folder().exists():
        shutil.copytree(save_folder(), out / "Save")
        if (HERE / "scenarios" / f"{name}.txt").exists() and status == 0 and options.get("save", "none") == "none":
            shutil.copytree(save_folder(), BASE / "saves" / name, dirs_exist_ok=True)
    export = out / "settings.reg"
    wine("reg", "export", KEY, windows(export), "/y")
    events = (out / "events.log").read_text(errors="replace") if (out / "events.log").exists() else ""
    shots = {}
    for match in re.finditer(r"^ *([\d.]+) +(\d+) \w+ shot (\S+)\.bmp draws=(\d+) steps=(\d+)$", events, re.M):
        picture = out / f"{match[3]}.bmp"
        with Image.open(picture) as image:
            image.convert("RGB").save(picture.with_suffix(".png"))
        picture.unlink()
        shots[match[3] + ".png"] = {"ms": float(match[1]), "frame": int(match[2]), "draws": int(match[4]), "steps": int(match[5])}
    (out / "run.json").write_text(json.dumps({
        "scenario": name, "screen": os.environ["XMN_REF_SCREEN"], "status": status, "seconds": round(time.time() - started, 1),
        "renderer": "gpu" if os.environ.get("XMN_REF_GPU") else "llvmpipe", "options": options, "shots": shots}, indent=1) + "\n")
    print(f"{name}: status {status}, {len(shots)} pictures in {out}")
    return status


def main():
    if sys.argv[1] == "live":
        return play(sys.argv[2] if len(sys.argv) > 2 else "live", live=True)
    return max(abs(play(name)) for name in sys.argv[1:])


sys.exit(main())
