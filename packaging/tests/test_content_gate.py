#!/usr/bin/env python3
"""The content gate against a synthetic AppDir and synthetic "original" files."""
import hashlib
import json
from pathlib import Path
import random
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import content_gate  # noqa: E402

ELF = b"\x7fELF\x02\x01\x01" + bytes(11) + b"\x3e\x00" + bytes(200)
ORIGINAL = random.Random(1).randbytes(9000)
PE32 = b"MZ" + bytes(58) + (128).to_bytes(4, "little") + bytes(64) + b"PE\0\0\x4c\x01" + bytes(64)

ARCHIVE = b"ZDIR8\0\0\0DIDF\x08\0\0\0" + bytes(8)


class ContentGate(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.app, self.game = Path(scratch.name) / "app", Path(scratch.name) / "game"
        self.game.mkdir()
        (self.game / "level1.zal").write_bytes(ORIGINAL)
        self.put("AppRun", b"#!/bin/sh\n")
        self.put("usr/bin/xmen-native", ELF)
        self.put("usr/lib/libSDL3.so.0", ELF + b"sdl")
        self.put("usr/share/licenses/sdl3/LICENSE.txt", b"text\n")
        self.libraries("Zlib", "usr/lib/libSDL3.so.0")
        self.put("usr/share/doc/xmen-native/SOURCES.md", b"text\n")

    def libraries(self, licence, *files):
        data = {"packages": {"sdl3": {"version": "3", "licence": licence, "files": files}}}
        self.put("usr/share/doc/xmen-native/bundled-libraries.json", json.dumps(data).encode())

    def put(self, name, data):
        path = self.app / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def problems(self):
        return content_gate.check(self.app, originals=[self.game], hashes=set())

    def refused(self, expected):
        problems = self.problems()
        self.assertTrue(any(expected in p for p in problems), problems)

    def test_clean_tree_passes(self):
        self.assertEqual(self.problems(), [])

    def test_original_under_an_expected_name(self):
        self.put("usr/lib/liblevel.so.1", ORIGINAL)
        self.refused("liblevel.so.1: is an original game file")

    def test_original_known_only_by_hash(self):
        self.put("usr/share/licenses/x/NOTICE", b"readme of the game\n")
        digest = hashlib.sha256(b"readme of the game\n").hexdigest()
        self.assertTrue(any("original" in p for p in content_gate.check(self.app, hashes={digest})))

    def test_modified_original_by_extension(self):
        self.put("usr/lib/level1.zal", ORIGINAL + b"x")
        self.refused("extension .zal")

    def test_unknown_file(self):
        self.put("usr/share/extra", b"text")
        self.refused("usr/share/extra: not on the list")

    def test_binary_disguised_as_licence(self):
        self.put("usr/share/licenses/x/NOTICE", ORIGINAL + b"\0")
        self.refused("not a text file")

    def test_game_data_inside_our_program(self):
        self.put("usr/bin/xmen-native", ELF + ORIGINAL)
        self.refused("data from the original file level1.zal")

    def test_a_counting_table_proves_nothing(self):
        (self.game / "level2.geo").write_bytes(bytes(range(256)))
        self.put("usr/bin/xmen-native", ELF + bytes(range(256)))
        self.assertEqual(self.problems(), [])

    def test_windows_program_inside_our_program(self):
        self.put("usr/bin/xmen-native", ELF + PE32)
        self.refused("32-bit Windows program")

    def test_foreign_formats_inside_a_library(self):
        size = (5000).to_bytes(4, "little")
        for what, data in {
            "a film or a sound": b"RIFF" + size + b"AVI LIST",
            "a film or a sound ": b"RIFF" + size + b"WAVEfmt ",
            "a film": b"\0\0\1\xba\x21" + bytes(7) + b"\0\0\1\xbb",
            "a game archive": ARCHIVE,
            "a sound bank": b"ZSNDXBOX" + size + (132).to_bytes(4, "little"),
            "a compiled game table": b"ZXBF\1\0\1\0" + size,
            "a text table": b"ZSTR\1\0\0\0" + size,
            "a model, texture or animation": b"FORM" + size + b"ZLZO",
            "a database": b"SQLite format 3\0\x04\0\1\1\0\x40\x20\x20",
            "an InstallShield cabinet": b"ISc(" + bytes(8) + (512).to_bytes(4, "little"),
            "a disc image": b"\1CD001\1" + bytes(2040) + b"\xffCD001\1",
            "raw disc sectors": (b"\0" + b"\xff" * 10 + b"\0" + bytes(2340)) * 2,
        }.items():
            with self.subTest(what):
                self.put("usr/lib/libSDL3.so.0", ELF + data + bytes(3000))
                self.refused("libSDL3.so.0: contains " + what.strip())

    def test_names_of_formats_alone_are_allowed(self):
        self.put("usr/bin/xmen-native", ELF + b"MZ RIFF ZDIR DIDF ZSNDXBOX ZXBF ZSTR FORM ZLZO SQLite format 3\0 ISc( AVI LIST WAVEfmt \1CD001\1" + bytes(100))
        self.assertEqual(self.problems(), [])

    def test_game_text_with_a_new_name(self):
        manual = b"".join(b"Chapter %d of the manual tells about unit %d.\n" % (n, n * n) for n in range(200))
        (self.game / "manual.htm").write_bytes(manual)
        self.put("usr/share/licenses/x/NOTICE", b"Notice\n" + manual)
        self.refused("NOTICE: contains data from the original file manual.htm")

    def test_oversized_file(self):
        with (self.app / "usr/lib/libbig.so").open("wb") as f:
            f.write(ELF)
            f.truncate(content_gate.MAX_FILE + 1)
        self.refused("larger than")

    def test_link_leaving_the_package(self):
        (self.app / "usr/lib/libx.so").symlink_to("/etc/hostname")
        self.refused("link leaves the package")

    def test_missing_common_licence(self):
        self.put("usr/share/licenses/x/copyright", b"see /usr/share/common-licenses/LGPL-2.1.\n")
        self.refused("LGPL-2.1 is referred to but missing")
        self.put("usr/share/licenses/common/LGPL-2.1", b"text\n")
        self.assertEqual(self.problems(), [])

    def test_unnamed_licence_and_unlisted_library(self):
        self.libraries("see copyright")
        self.refused("sdl3: licence is not named")
        self.refused("libSDL3.so.0: not in bundled-libraries.json")

    def test_missing_source_list(self):
        (self.app / "usr/share/doc/xmen-native/SOURCES.md").unlink()
        self.refused("SOURCES.md is missing")

    def test_no_hashes_at_all(self):
        self.assertTrue(content_gate.check(self.app, hashes=set()))

    def test_innoextract_needs_its_licence(self):
        self.put("usr/bin/innoextract", ELF)
        self.refused("licence of innoextract")
        self.put("usr/share/licenses/innoextract/LICENSE", b"text\n")
        self.assertEqual(self.problems(), [])

    def test_members_of_an_archive_are_hashed(self):
        with zipfile.ZipFile(self.game / "game.zip", "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("folder/a.txt", ORIGINAL)
            archive.writestr("tiny.txt", b"x")
        found = content_gate.original_hashes(self.game / "game.zip")
        self.assertEqual(len(found), 2)
        self.assertIn(hashlib.sha256(ORIGINAL).hexdigest(), found)

    def test_this_game_is_known(self):
        """The formats and hashes against real files, when the game is here. Nothing is copied."""
        game = Path(__file__).resolve().parents[2] / ".local/game"
        if not game.is_dir():
            self.skipTest("no extracted game below .local")
        hashes = set(content_gate.HASHES.read_text().split())
        magic = {".zal", ".zsd", ".zss", ".xbf", ".zst", ".geo", ".txr", ".nad", ".sfd", ".exe", ".db"}
        for suffix in sorted(magic | {".xml", ".ins", ".mad", ".dll", ".ini", ".raw"}):
            sample = next((p for p in content_gate.originals_in(game) if p.suffix.lower() == suffix), None)
            if sample:
                with self.subTest(suffix):
                    self.assertIn(content_gate.sha256(sample), hashes)
                    if suffix in magic:
                        self.assertIsNotNone(content_gate.embedded_error(sample.read_bytes()))


if __name__ == "__main__":
    unittest.main()
