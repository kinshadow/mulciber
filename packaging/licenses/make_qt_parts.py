#!/usr/bin/env python3
"""Collects the notices of the parts by others inside Qt, from Qt's own source code.

    python3 -I make_qt_parts.py <folder with qtbase, qtdeclarative and qtsvg>

Run it again for each new version of Qt, with the sources of exactly that version.
"""

import json
import pathlib
import sys

REPOSITORIES = ("qtbase", "qtdeclarative", "qtsvg")
# Not in our packages: tests, examples, tools for building, other systems, and unused modules.
NOT_INCLUDED = (
    "cmake/3rdparty", "examples", "src/testlib", "src/testinternal", "src/3rdparty/android",
    "src/3rdparty/gradle", "src/3rdparty/sqlite", "src/3rdparty/wasm",
)
RULE = "=" * 80


def attributions(root: pathlib.Path):
    """Each part, with the folder that describes it."""
    for repository in REPOSITORIES:
        found = sorted((root / repository).rglob("qt_attribution.json"))
        if not found:
            sys.exit(f"nothing found in {root / repository}")
        for path in found:
            inside = path.parent.relative_to(root / repository).as_posix()
            if inside.startswith(NOT_INCLUDED):
                continue
            entries = json.loads(path.read_text(encoding="utf-8"), strict=False)
            for entry in entries if isinstance(entries, list) else [entries]:
                yield repository, path.parent, entry


def license_texts(repository: pathlib.Path, folder: pathlib.Path, entry: dict) -> list[str]:
    names = entry.get("LicenseFiles") or entry.get("LicenseFile")
    if names:
        files = [folder / name for name in ([names] if isinstance(names, str) else names)]
    else:
        # Only named, so take the general text of each license.
        ids = [word for word in entry["LicenseId"].split() if word not in ("AND", "OR")]
        files = [repository / "LICENSES" / f"{name}.txt" for name in ids]
    return [file.read_text(encoding="utf-8", errors="replace").strip() for file in files]


def main() -> None:
    root = pathlib.Path(sys.argv[1])
    parts: dict[str, list[str]] = {}  # From a license text to the parts that have it.
    for repository, folder, entry in attributions(root):
        copyrights = entry.get("Copyright", [])
        copyrights = [copyrights] if isinstance(copyrights, str) else copyrights
        lines = [entry["Name"], f"License: {entry.get('License', entry['LicenseId'])}"]
        lines += [line.strip() for text in copyrights for line in text.splitlines() if line.strip()]
        text = "\n\n".join(license_texts(root / repository, folder, entry))
        parts.setdefault(text, []).append("\n".join(lines))

    version = (root / "qtbase" / ".cmake.conf").read_text(encoding="utf-8")
    version = version.split('QT_REPO_MODULE_VERSION "')[1].split('"')[0]
    sections = [f"Parts by others inside Qt {version}, with their licenses.\n"
                "Which of them are in a package depends on the operating system."]
    for text, owners in sorted(parts.items(), key=lambda item: item[1][0].lower()):
        sections.append("\n\n".join(owners) + "\n\n" + text)
    result = f"\n\n{RULE}\n\n".join(sections) + "\n"
    result = "\n".join(line.rstrip() for line in result.replace("\f", "").splitlines()) + "\n"
    output = pathlib.Path(__file__).resolve().parent / "Parts of Qt.txt"
    output.write_text(result, encoding="utf-8")


if __name__ == "__main__":
    main()
