"""Finds iterators of std::array that are kept as pointers, which MSVC refuses."""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
# Only the iterators of arrays and views can be pointers, and then not with every compiler.
POINTER = re.compile(r"\bauto\s*\*[^=;(){}]*=\s*std::(ranges::)?"
                     r"(find|lower_bound|upper_bound|min_element|max_element|search|adjacent_find)")

found = []
for folder in ("src", "plugins", "sdk", "tests", "tools"):
    for path in sorted((ROOT / folder).rglob("*")):
        if path.suffix in {".cc", ".h"}:
            text = path.read_text(encoding="utf-8")
            for match in POINTER.finditer(text):
                number = text.count("\n", 0, match.start()) + 1
                found.append(f"{path.relative_to(ROOT)}:{number}")
if found:
    sys.exit("MSVC can't compile these. Use a loop:\n" + "\n".join(found))
