#!/usr/bin/env python3
"""Collects the license texts of the libraries inside the Python that comes with Mulciber.

    python3 -I make_python_parts.py <folder "licenses" of a full build>

The full builds are beside the ones that cmake/Python.cmake downloads, with "full" in their names. All
have the same texts. Run it again for each new version.
"""

import pathlib
import sys

# Those of the modules that packaging/python/make_python.py keeps.
PARTS = {
    "bzip2": "bzip2", "expat": "Expat", "libffi": "libffi", "liblzma": "liblzma",
    "libuuid": "libuuid", "mpdecimal": "mpdecimal", "openssl-3": "OpenSSL", "sqlite": "SQLite",
    "zlib": "zlib", "zlib-ng": "zlib-ng", "zstd": "Zstandard",
}
# Only for modules that are left out.
LEFT_OUT = {
    "bdb", "fontconfig", "freetype", "libX11", "libXau", "libXft", "libXrender", "libedit", "libxcb",
    "ncurses", "tcl", "tix",
}
RULE = "=" * 80

folder = pathlib.Path(sys.argv[1])
found = {path.name.removeprefix("LICENSE.").removesuffix(".txt") for path in folder.iterdir()}
if found != PARTS.keys() | LEFT_OUT | {"cpython"}:
    sys.exit(f"not expected: {sorted(found ^ (PARTS.keys() | LEFT_OUT | {'cpython'}))}")
texts = ["Python contains these libraries. Not each of them is in the package for every system."]
for part, name in PARTS.items():
    text = (folder / f"LICENSE.{part}.txt").read_text("utf-8").strip()
    texts.append(f"{RULE}\n{name}\n{RULE}\n\n{text}")
target = pathlib.Path(__file__).with_name("Parts of Python.txt")
target.write_text("\n\n".join(texts) + "\n", "utf-8")
