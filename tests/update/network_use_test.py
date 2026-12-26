"""Checks that only src/update/ can use the network (SC1)."""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
NETWORK = re.compile(r"QNetwork|QTcp|QUdp|QSsl|QHttp|QWebSocket|XMLHttpRequest|WebSocket|Qt6::Network|"
                     r"\bQtNetwork\b|winhttp|wininet|winsock|ws2_32|sys/socket\.h|curl/")
SUFFIXES = {".cc", ".h", ".c", ".qml", ".txt", ".cmake"}

found = []
for folder in ("src", "plugins", "sdk"):
    for path in sorted((ROOT / folder).rglob("*")):
        if path.suffix not in SUFFIXES or path.is_relative_to(ROOT / "src" / "update"):
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            if NETWORK.search(line):
                found.append(f"{path.relative_to(ROOT)}:{number}: {line.strip()}")

# src/CMakeLists.txt links it once, for update/.
expected = ["PUBLIC Qt6::Core Qt6::Network"]
if [entry.split(": ", 1)[1] for entry in found] != expected:
    sys.exit("The network is used outside src/update/:\n" + "\n".join(found))
