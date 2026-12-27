"""Checks that no mesh operation uses another one, or anything but the shared base (MO1, MO2)."""

import pathlib
import re
import sys

SOURCE = pathlib.Path(__file__).resolve().parents[2] / "src"
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"')
OPERATIONS = SOURCE / "core" / "mesh_ops"
SHARED = ("core/geometry/", "core/mesh_ops/api/")


def included(folder):
    for path in sorted(folder.rglob("*")):
        if path.suffix in {".cc", ".h", ".in"}:
            for line in path.read_text(encoding="utf-8").splitlines():
                if match := INCLUDE.match(line):
                    yield path, match.group(1)


problems = []
folders = [folder for folder in OPERATIONS.iterdir() if folder.is_dir() and folder.name != "runner"]
if len(folders) < 2:
    sys.exit("The operations weren't found.")
for folder in folders:
    allowed = SHARED if folder.name == "api" else (*SHARED, f"core/mesh_ops/{folder.name}/")
    for path, name in included(folder):
        if not name.startswith(allowed):
            problems.append(f"{path.relative_to(SOURCE)} includes {name}")
for path, name in included(SOURCE / "core" / "geometry"):
    if "mesh_ops" in name or "document" in name:
        problems.append(f"{path.relative_to(SOURCE)} includes {name}")
if problems:
    sys.exit("\n".join(problems))
