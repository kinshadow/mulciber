"""Makes the Python that comes with Mulciber, from a standalone build of CPython and NumPy.

    python make_python.py <destination> <python> <numpy> [<python> <numpy>]

`python` and `numpy` are folders with the unpacked downloads. A second pair is for the other kind of
Mac, and both become one. Leaves out what plugins don't need, such as tests, pip and windows. Keeps
the module `mulciber`, which is built separately, if it is already there.

Runs with the downloaded Python itself, so that building needs no other.
"""

import os
import pathlib
import shutil
import subprocess
import sys

# Folders and files with these names, wherever they are.
LEFT_OUT = {
    "__phello__", "__pycache__", "_pyrepl", "curses", "ensurepip", "f2py", "idlelib", "include",
    "pydoc_data", "site-packages", "test", "tests", "tkinter", "turtle.py", "turtledemo",
}
# And those that begin with one of these. _dbm is for Berkeley DB, which has the AGPL.
LEFT_OUT_BEGINNINGS = (
    "_ctypes_test", "_curses", "_dbm", "_remote_debugging", "_testbuffer", "_testcapi", "_testclinic",
    "_testconsole", "_testimport", "_testinternal", "_testlimited", "_testmulti", "_testsingle",
    "_tkinter", "_xxtest", "config-", "libtommath", "readline.", "tcl9", "xxlimited", "xxsubtype",
    "zlib1",
)
LEFT_OUT_ENDINGS = (".a", ".lib", ".pdb", ".pyi")
WINDOWS_FILES = ("LICENSE.txt", "python.exe", "python3.dll", "python314.dll", "vcruntime140.dll",
                 "vcruntime140_1.dll")
# What most plugins use. They start faster if Python doesn't have to compile it each time.
COMPILED = """
import csv, ctypes, importlib, json, logging, math, numpy, numpy.linalg, pathlib, re, struct
import tempfile, traceback, xml.etree.ElementTree, zipfile
import py_compile, sys
for module in list(sys.modules.values()):
    file = getattr(module, "__file__", None) or ""
    if file.endswith(".py"):
        # Doesn't look at the time of the file, which packing changes.
        py_compile.compile(file, doraise=True,
                           invalidation_mode=py_compile.PycInvalidationMode.UNCHECKED_HASH)
"""


def left_out(_folder, names):
    return {name for name in names
            if name in LEFT_OUT or name.startswith(LEFT_OUT_BEGINNINGS)
            or name.endswith(LEFT_OUT_ENDINGS)}


def site_packages(folder: pathlib.Path) -> pathlib.Path:
    return folder / ("Lib" if sys.platform == "win32" else "lib/python3.14") / "site-packages"


def copy_parts(destination: pathlib.Path, python: pathlib.Path, numpy: pathlib.Path) -> None:
    if sys.platform == "win32":
        destination.mkdir(parents=True)
        for name in WINDOWS_FILES:
            shutil.copy2(python / name, destination / name)
        shutil.copytree(python / "DLLs", destination / "DLLs", ignore=left_out)
        shutil.copytree(python / "Lib", destination / "Lib", ignore=left_out)
    else:
        (destination / "bin").mkdir(parents=True)
        shutil.copy2(python / "bin/python3.14", destination / "bin/python3")
        shutil.copytree(python / "lib/python3.14", destination / "lib/python3.14", ignore=left_out)
    for folder in numpy.iterdir():
        if folder.is_dir():
            shutil.copytree(folder, site_packages(destination) / folder.name, ignore=left_out)


def is_mac_program(path: pathlib.Path) -> bool:
    with open(path, "rb") as file:
        return file.read(4) == b"\xcf\xfa\xed\xfe"


def merge(destination: pathlib.Path, other: pathlib.Path) -> None:
    """Adds the programs and libraries for the other kind of Mac."""
    for path in other.rglob("*"):
        target = destination / path.relative_to(other)
        if path.is_dir() or path.is_symlink():
            continue
        if not target.exists():
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, target)
        elif is_mac_program(path):
            subprocess.run(["lipo", "-create", target, path, "-output", target], check=True)


def main() -> None:
    destination, *sources = (pathlib.Path(argument) for argument in sys.argv[1:])
    unfinished = destination.with_name(destination.name + ".new")
    shutil.rmtree(unfinished, ignore_errors=True)
    copy_parts(unfinished, *sources[:2])
    if len(sources) > 2:
        other = destination.with_name(destination.name + ".other")
        shutil.rmtree(other, ignore_errors=True)
        copy_parts(other, *sources[2:])
        merge(unfinished, other)
        shutil.rmtree(other)
    program = "python.exe" if sys.platform == "win32" else "bin/python3"
    subprocess.run([unfinished / program, "-I", "-c", COMPILED], check=True)

    own = site_packages(destination) / "mulciber"
    if own.exists():
        os.rename(own, site_packages(unfinished) / "mulciber")
    if destination.exists():
        shutil.rmtree(destination)
    os.rename(unfinished, destination)


main()
