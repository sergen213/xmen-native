#!/usr/bin/env python3
"""Refuses a package that contains anything except this project's own files and reviewed runtime libraries.

    content_gate.py [--originals DIR]... APPDIR|IMAGE.AppImage
    content_gate.py --write-hashes PATH...      refresh original-files.sha256 from the supplied archives and the extracted game

The licence texts and the source list for the bundled libraries must be complete.

A file must pass every rule: its path is on the allow list, its content matches its type (ELF, text, icon), it is not
an original game file (SHA-256), its extension is not a game or media format, and it is below the size limits. No
program or library may contain a 32-bit Windows program, a film, sound, a disc image or one of the game's containers.
original-files.sha256 holds only hashes, so CI can check without owning the game. With --originals (media or an
extracted game) our own files are also searched for pieces of those files.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
HASHES = HERE / "original-files.sha256"
APP_ID = "io.github.sergen213.XmenNative"
MAX_FILE = 48 << 20
MAX_TOTAL = 320 << 20

# path pattern -> kind of content
ALLOWED = [(re.compile(p), kind) for p, kind in [
    (r"AppRun", "script"),
    (r"usr/bin/(xmen-native|xmen-launcher|xmen-editor|innoextract)", "elf"),
    (r"usr/bin/qt\.conf", "text"),
    (r"usr/lib/[A-Za-z0-9_+.-]+\.so(\.[0-9]+)*", "elf"),
    (r"usr/lib/qt6/plugins/[a-z-]+/[A-Za-z0-9_-]+\.so", "elf"),
    (r"(usr/share/applications/)?xmen-native\.desktop|usr/share/applications/xmen-editor\.desktop", "text"),
    (rf"usr/share/metainfo/{re.escape(APP_ID)}(\.Editor)?\.(metainfo|appdata)\.xml", "text"),
    (r"(\.DirIcon|xmen-native\.(svg|png)|usr/share/icons/hicolor/[a-z0-9]+/apps/xmen-native\.(svg|png))", "icon"),
    (r"usr/share/licenses/[A-Za-z0-9_+./-]+", "text"),
    (r"usr/share/doc/xmen-native/[A-Za-z0-9_-]+\.(md|txt|json)", "text"),
]]
GAME_EXTENSIONS = frozenset(
    ".abc .dat .db .geo .ins .mad .nad .nav .pkg .raw .sfd .txr .xbf .xpr .zal .zan .zit .zix .zmp .zsd .zss .zst"
    " .exe .ex_ .dll .sys .bat .inf .inx .hdr .cab .msi .iso .bin .cue .img .sub .ccd .mdf .mds .nrg .chd"
    " .zip .7z .rar .avi .mpg .mp4 .wav .cda .flac .ogg .mp3 .mid .tga .pcx .bmp .ico .jpg .jpeg .gif .webp .ttf .otf .reg"
    " .dmp .sav .doc .pdf .nfo".split())
MIN_ORIGINAL = 32  # shorter files say nothing: the game has some of a few bytes that could equal something harmless


def sha256(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def originals_in(*places):
    found = (p for place in places for p in ([place] if place.is_file() else place.rglob("*")))
    return sorted(p for p in found if p.is_file() and not p.is_symlink() and p.stat().st_size >= MIN_ORIGINAL)


def original_hashes(path):
    """Of the file and, for a ZIP archive, of everything inside."""
    result = {sha256(path)}
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as archive:
            for member in archive.infolist():
                if member.file_size >= MIN_ORIGINAL and not member.is_dir():
                    with archive.open(member) as f:
                        digest = hashlib.sha256()
                        while block := f.read(1 << 20):
                            digest.update(block)
                    result.add(digest.hexdigest())
    return result


def content_error(path, kind):
    data = path.read_bytes()
    if kind == "elf":
        if data[:6] != b"\x7fELF\x02\x01" or data[18:20] != b"\x3e\x00":
            return "not an x86-64 ELF file"
    elif kind == "icon":
        if len(data) > 512 << 10:
            return "icon larger than 512 KiB"
        if data[:8] != b"\x89PNG\r\n\x1a\n" and data != (HERE / "icon/xmen-native.svg").read_bytes():
            return "not the project icon"
    else:
        if len(data) > 2 << 20 or b"\0" in data:
            return "not a text file"
    return None


def number(data, at, size=4):
    return int.from_bytes(data[at:at + size], "little")


def is_windows_program(data, at):
    header = number(data, at + 60)
    return 64 <= header < 4096 and data[at + header:at + header + 6] == b"PE\0\0\x4c\x01"


def is_riff(data, at):
    if data[at + 8:at + 12] == b"AVI ":
        return data[at + 12:at + 16] == b"LIST"
    return data[at + 8:at + 16] == b"WAVEfmt "


def is_sound_bank(data, at):
    """ZSND, the platform, the size of the bank and of its header."""
    size, header = number(data, at + 8), number(data, at + 12)
    return data[at + 4:at + 8].strip().isalnum() and 64 < header <= size < 1 << 30


def is_sofdec(data, at):
    """An MPEG-1 pack header followed by the system header."""
    return data[at + 4:at + 5] == b"\x21" and data[at + 12:at + 16] == b"\0\0\1\xbb"


def is_sqlite(data, at):
    page = int.from_bytes(data[at + 16:at + 18], "big")
    return page >= 512 and page.bit_count() == 1 and data[at + 21:at + 24] == b"\x40\x20\x20"


# magic -> (what it is, function that tells a real one from the same letters by chance)
EMBEDDED = {
    b"MZ": ("a 32-bit Windows program", is_windows_program),
    b"RIFF": ("a film or a sound", is_riff),
    b"\0\0\1\xba": ("a film", is_sofdec),
    b"ZDIR": ("a game archive", lambda data, at: data[at + 8:at + 12] == b"DIDF" and 0 < number(data, at + 4) < 1 << 20),
    b"ZSND": ("a sound bank", is_sound_bank),
    b"ZXBF": ("a compiled game table", lambda data, at: number(data, at + 4) == 0x10001 and number(data, at + 8) > 32),
    b"ZSTR": ("a text table of the game", lambda data, at: number(data, at + 4) == 1 and number(data, at + 8) > 32),
    b"FORM": ("a model, texture or animation of the game",
              lambda data, at: number(data, at + 4) > 8 and data[at + 8:at + 12] in (b"HMTD", b"ZLZO", b"WSMC", b"ANIM", b"SDNM")),
    b"SQLite format 3\0": ("a database", is_sqlite),
    b"ISc(": ("an InstallShield cabinet", lambda data, at: number(data, at + 12) == 512),
    b"\1CD001\1": ("a disc image", lambda data, at: b"\xffCD001\1" in data[at:at + 65536]),
    b"\0" + b"\xff" * 10 + b"\0": ("raw disc sectors", lambda data, at: data[at + 2352:at + 2364] == data[at:at + 12]),
}


def embedded_error(data, samples=()):
    """Looks for foreign formats and for pieces of original files anywhere in a file."""
    for magic, (what, is_real) in EMBEDDED.items():
        at = data.find(magic)
        while at >= 0:
            if is_real(data, at):
                return f"contains {what} at offset {at:#x}"
            at = data.find(magic, at + 1)
    for name, sample in samples:
        if sample in data:
            return f"contains data from the original file {name}"
    return None


def variety(window):
    """Distinct values, or distinct steps between them if those are fewer: a table that only counts up is in many programs."""
    return min(len(set(window)), len({(b - a) & 255 for a, b in zip(window, window[1:])}))


def fingerprints(originals):
    """Up to eight varied 64-byte samples from every original, spread over the file."""
    result = []
    for path in originals:
        size = path.stat().st_size
        with path.open("rb") as f:
            for part in range(8 if size >= 1 << 16 else 1):
                f.seek(size * (2 * part + 1) // 16 if size >= 1 << 16 else size // 3)
                block = f.read(8192)
                windows = (block[i:i + 64] for i in range(0, max(len(block) - 63, 0), 32))
                best = max(windows, key=variety, default=b"")
                if variety(best) >= 16:
                    result.append((path.name, best))
    return result


def licence_errors(root):
    """Every licence text that a notice refers to must be in the package, and every library must be named."""
    notices = root / "usr/share/licenses"
    texts = [p.read_text(errors="replace") for p in notices.rglob("*") if p.is_file()] if notices.is_dir() else []
    names = {n for t in texts for n in re.findall(r"/usr/share/common-licenses/([A-Za-z0-9+-]+(?:\.[0-9]+)*)", t)}
    problems = [] if not (root / "usr/bin/innoextract").exists() or any((notices / "innoextract").glob("*")) else ["the licence of innoextract is missing"]
    problems += [f"licence text {n} is referred to but missing" for n in sorted(names) if not (notices / "common" / n).is_file()]
    listing = root / "usr/share/doc/xmen-native/bundled-libraries.json"
    if listing.is_file():
        packages = json.loads(listing.read_text())["packages"]
        problems += [f"{name}: licence is not named" for name, entry in packages.items() if not entry.get("licence") or "see " in entry["licence"]]
        named = {f for entry in packages.values() for f in entry["files"]}
        problems += [f"{p.relative_to(root)}: not in bundled-libraries.json" for p in sorted((root / "usr/lib").rglob("*.so*"))
                     if p.relative_to(root).as_posix() not in named]
        if not (listing.parent / "SOURCES.md").is_file():
            problems.append("SOURCES.md is missing")
    elif (root / "usr/lib").is_dir():
        problems.append("bundled-libraries.json is missing")
    return problems


def check(root, *, originals=(), hashes=None):
    """Returns the list of violations; empty means the tree may be packaged."""
    root = Path(root)
    problems, total = [], 0
    if hashes is None:
        hashes = set(HASHES.read_text().split()) if HASHES.is_file() else set()
    packaged = [Path(directory) / name for directory, _, names in os.walk(root) for name in names]
    sizes = {p.stat().st_size for p in packaged if not p.is_symlink()}
    files = originals_in(*originals)
    hashes = hashes | {sha256(p) for p in files if p.stat().st_size in sizes}  # disc images are large: only possible matches
    if not hashes and not files:
        problems.append("no original-file hashes are available, so the check would be incomplete")
    samples = fingerprints(files)
    for path in packaged:
        relative = path.relative_to(root).as_posix()
        fail = lambda reason: problems.append(f"{relative}: {reason}")
        if path.is_symlink():
            target = Path(os.path.realpath(path))
            if not target.is_relative_to(root.resolve()) or not target.is_file():
                fail("link leaves the package or is broken")
            continue
        size = path.stat().st_size
        total += size
        if sha256(path) in hashes:
            fail("is an original game file")
        if path.suffix.lower() in GAME_EXTENSIONS:
            fail(f"extension {path.suffix} is not allowed")
        if size > MAX_FILE:
            fail(f"{size} bytes, larger than {MAX_FILE}")
            continue
        kind = next((k for pattern, k in ALLOWED if pattern.fullmatch(relative)), None)
        if kind is None:
            fail("not on the list of expected files")
        elif error := content_error(path, kind):
            fail(error)
        # Libraries come from distributions; searching them for thousands of samples would only cost time.
        if error := embedded_error(path.read_bytes(), () if relative.startswith("usr/lib/") else samples):
            fail(error)
    problems += licence_errors(root)
    if total > MAX_TOTAL:
        problems.append(f"{total} bytes in total, more than {MAX_TOTAL}")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("target", nargs="?", type=Path)
    parser.add_argument("--originals", type=Path, action="append", default=[], metavar="DIR", help="media or extracted game to compare with")
    parser.add_argument("--write-hashes", type=Path, nargs="+", metavar="PATH")
    args = parser.parse_args()
    if args.write_hashes:
        with ThreadPoolExecutor() as pool:
            found = sorted(set().union(*pool.map(original_hashes, originals_in(*args.write_hashes))))
        HASHES.write_text("\n".join(found) + "\n")
        print(f"{HASHES}: {len(found)} hashes")
        return 0
    if not args.target:
        parser.error("an AppDir or AppImage is required")
    if missing := [str(p) for p in args.originals if not p.exists()]:
        parser.error(f"not found: {' '.join(missing)}")
    target = args.target.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="xmn-gate-") as scratch:
        if target.is_file():
            subprocess.run([target, "--appimage-extract"], cwd=scratch, check=True, stdout=subprocess.DEVNULL)
            target = Path(scratch) / "squashfs-root"
        problems = check(target, originals=args.originals)
    for problem in problems:
        print("content gate:", problem, file=sys.stderr)
    print(f"content gate: {'REFUSED, ' + str(len(problems)) + ' problem(s)' if problems else 'passed'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
