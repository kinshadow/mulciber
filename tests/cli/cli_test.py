"""Runs mulciber-cli as a user would. Its only argument is the program."""

import json
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
import zipfile

PROGRAM = sys.argv.pop(1)

# A corner of a box, 10 mm wide, 20 mm deep and 30 mm high, away from the origin.
OFF = """OFF
4 4 6
100 0 5
110 0 5
100 20 5
100 0 35
3 0 2 1
3 0 1 3
3 1 2 3
3 2 0 3
"""


def bounds(stl: bytes) -> tuple[list[float], list[float]]:
    count = struct.unpack_from("<I", stl, 80)[0]
    corners = [
        struct.unpack_from("<3f", stl, 84 + 50 * i + 12 + 12 * j) for i in range(count) for j in range(3)
    ]
    return [min(axis) for axis in zip(*corners)], [max(axis) for axis in zip(*corners)]


class CommandTest(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = pathlib.Path(folder.name) / "模型 é"
        self.folder.mkdir()
        self.write("corner.off", OFF)

    def write(self, name: str, text: str) -> None:
        (self.folder / name).write_text(text, encoding="utf-8")

    def run_program(self, *arguments: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [PROGRAM, *arguments], cwd=self.folder, capture_output=True, encoding="utf-8", timeout=60
        )

    def convert(self, *arguments: str) -> str:
        """Returns the notes."""
        result = self.run_program("convert", *arguments)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stderr

    def expect_bounds(self, name: str, lowest: list[float], highest: list[float]) -> None:
        for found, expected in zip(bounds((self.folder / name).read_bytes()), (lowest, highest)):
            for a, b in zip(found, expected):
                self.assertAlmostEqual(a, b, places=2)


class ConvertTest(CommandTest):
    def test_a_plugin_that_the_user_turned_off_is_not_used(self) -> None:
        profile = self.folder / "profile.xml"
        self.write(
            "profile.xml",
            '<mulciberProfile version="1"><plugins>'
            '<plugin id="io.github.kinshadow.stl" enabled="false"/></plugins></mulciberProfile>',
        )
        with unittest.mock.patch.dict(os.environ, MULCIBER_PROFILE=str(profile)):
            self.fail_to_convert("corner.off", "corner.stl")
        self.assertFalse((self.folder / "corner.stl").exists())
        self.convert("corner.off", "corner.stl")

    def fail_to_convert(self, *arguments: str) -> str:
        result = self.run_program("convert", *arguments)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(result.stdout, "")
        return result.stderr

    def test_everything_stays_in_its_place(self) -> None:
        self.convert("corner.off", "a.glb")
        self.convert("a.glb", "b.ply")
        self.convert("b.ply", "c.obj")
        self.convert("c.obj", "d é.stl")
        self.expect_bounds("d é.stl", [100, 0, 5], [110, 20, 35])

    def test_writes_gltf_with_its_numbers(self) -> None:
        self.convert("corner.off", "a.gltf")
        buffer = json.loads((self.folder / "a.gltf").read_text(encoding="utf-8"))["buffers"][0]
        self.assertEqual((self.folder / buffer["uri"]).stat().st_size, buffer["byteLength"])

    def test_3mf_files_stand_on_the_plate(self) -> None:
        self.convert("corner.off", "a.3mf")
        self.convert("a.3mf", "b.stl")
        lowest, highest = bounds((self.folder / "b.stl").read_bytes())
        self.assertAlmostEqual(lowest[2], 0, places=2)
        self.assertAlmostEqual(highest[2], 30, places=2)

    def test_uses_the_unit_that_is_given(self) -> None:
        self.convert("corner.off", "a.stl", "--unit", "in")
        self.expect_bounds("a.stl", [2540, 0, 127], [2794, 508, 889])
        self.assertIn("um, mm", self.run_program("convert", "corner.off", "b.stl", "--unit", "mile").stderr)

    def test_turns_what_lies_on_its_side(self) -> None:
        self.convert("corner.off", "a.stl", "--up", "y")
        self.expect_bounds("a.stl", [100, -35, 0], [110, -5, 20])
        self.convert("corner.off", "b.stl", "--up", "-x")
        self.expect_bounds("b.stl", [5, 0, -110], [35, 20, -100])
        self.assertIn("-z", self.run_program("convert", "corner.off", "c.stl", "--up", "w").stderr)

    def test_does_not_guess_an_unlikely_unit(self) -> None:
        self.write("tiny.off", OFF.replace("110", "100.001").replace("20", "0.002").replace("35", "5.003"))
        self.assertIn("--unit", self.fail_to_convert("tiny.off", "a.stl"))
        self.assertFalse((self.folder / "a.stl").exists())
        self.convert("tiny.off", "a.stl", "--unit", "m")

    def test_replaces_files_only_if_asked(self) -> None:
        self.write("a.stl", "old")
        self.write("b.bin", "old")
        for name in ("a.stl", "b.gltf"):
            self.assertIn("--overwrite", self.fail_to_convert("corner.off", name))
        self.assertEqual((self.folder / "a.stl").read_text(), "old")
        self.convert("corner.off", "a.stl", "--overwrite")
        self.assertIn("is the input", self.fail_to_convert("corner.off", "corner.off", "--overwrite"))

    def test_says_what_is_wrong(self) -> None:
        self.write("damaged.ply", "ply\n")
        self.write("text.txt", "hello")
        for arguments, message in (
            (("missing.stl", "a.obj"), "exists"),
            (("damaged.ply", "a.obj"), "damaged"),
            (("text.txt", "a.obj"), "format of the input"),
            (("corner.off", "a.xyz"), "extension of the output"),
            (("corner.off", "missing/a.stl"), "can't be written"),
            (("a.3mf", "b.3mf"), "nothing to convert"),
        ):
            with self.subTest(arguments):
                self.assertIn(message, self.fail_to_convert(*arguments))

    def test_wrong_use_shows_the_help(self) -> None:
        for arguments in ((), ("convert", "corner.off"), ("print", "a", "b")):
            result = self.run_program(*arguments)
            self.assertEqual(result.returncode, 2)
            self.assertIn("--overwrite", result.stderr)

    def test_says_what_the_output_lacks(self) -> None:
        self.write("two.obj", "v 0 0 0\nv 9 0 0\nv 0 9 0\nv 0 0 9\no a\nf 1 2 3\no b\nf 1 2 4\n")
        self.assertIn("separate objects", self.convert("two.obj", "a.ply"))


class RepairTest(CommandTest):
    def setUp(self) -> None:
        super().setUp()
        self.write("open.off", OFF.replace("4 4 6", "4 3 6").replace("3 0 1 3\n", ""))

    def repair(self, *arguments: str, code: int = 0) -> subprocess.CompletedProcess[str]:
        result = self.run_program("repair", *arguments)
        self.assertEqual(result.returncode, code, result.stderr)
        return result

    def test_repairs_and_says_what_it_did(self) -> None:
        self.assertEqual(
            self.repair("open.off", "a.stl").stdout, "Faults before: 1\nFill holes: 1\nFaults left: 0\n"
        )
        self.expect_bounds("a.stl", [100, 0, 5], [110, 20, 35])
        self.assertEqual(self.repair("a.stl", "b.obj").stdout, "Faults before: 0\nFaults left: 0\n")

    def test_uses_the_scripts_and_the_limit_of_the_user(self) -> None:
        profile = self.folder / "profile.xml"
        self.write(
            "profile.xml",
            '<mulciberProfile version="1"><repair memoryLimitMiB="300">'
            '<script name="Größe"><step operation="stitch" version="99" distance="0.1"/></script>'
            '<script name="odd"><step operation="delete"/></script></repair></mulciberProfile>',
        )
        with unittest.mock.patch.dict(os.environ, MULCIBER_PROFILE=str(profile)):
            result = self.repair("open.off", "a.stl", "--script", "Größe", code=3)
            self.assertIn("Faults left: 1", result.stdout)
            self.assertIn("another version", result.stderr)
            unknown = self.repair("open.off", "b.stl", "--script", "x", code=1).stderr
            self.assertIn("simple, standard, rebuild, Größe, odd", unknown)
            self.assertIn("in a script", self.repair("open.off", "b.stl", "--script", "odd", code=1).stderr)
            self.assertFalse((self.folder / "b.stl").exists())
        self.repair("open.off", "b.stl", "--script", "simple", "--repair-memory", "0")

    def test_keeps_what_else_is_in_a_3mf_file(self) -> None:
        self.convert("open.off", "own.3mf")
        # As if another program had written it.
        with zipfile.ZipFile(self.folder / "own.3mf") as own, zipfile.ZipFile(
            self.folder / "a.3mf", "w"
        ) as other:
            for name in own.namelist():
                other.writestr(name, own.read(name).replace(b"Mulciber", b"Other"))
            other.writestr("Metadata/notes.txt", "keep me")
        self.assertIn("Faults left: 0", self.repair("a.3mf", "b.3mf").stdout)
        with zipfile.ZipFile(self.folder / "b.3mf") as repaired:
            self.assertEqual(repaired.read("Metadata/notes.txt"), b"keep me")
        self.assertIn("Faults before: 0", self.repair("b.3mf", "c.stl").stdout)

    def test_checks_how_it_is_used(self) -> None:
        for arguments in (
            ("repair", "open.off", "a.stl", "--repair-memory", "5"),
            ("repair", "open.off", "a.stl", "--repair-memory", "much"),
            ("convert", "open.off", "a.stl", "--script", "simple"),
        ):
            self.assertEqual(self.run_program(*arguments).returncode, 2)
        self.assertIn("is the input", self.repair("open.off", "open.off", "--overwrite", code=1).stderr)


if __name__ == "__main__":
    unittest.main()
