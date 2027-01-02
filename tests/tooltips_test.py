"""Finds buttons without a tooltip, and dimmed ones that don't say what is needed (U11).

The buttons of the toolbar get theirs from tool_tips.cc, which tst_main.qml checks."""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
BUTTON = re.compile(r"(?<![\w.])(?:PushButton|ActionButton|RowButton|TickBox|ChoiceButton|BarButton"
                    r"|HeldBox|PenButton|UseButton) \{")
# Made from those in the same file. Their uses have the tooltips.
COMPONENT = re.compile(r"component (?:BarButton|HeldBox|PenButton|UseButton): $")
# These have no tooltip of ours. The files that make our own ones from them are left out.
PLAIN = re.compile(r"(?<![\w.])(?:Button|ToolButton|RoundButton|CheckBox|RadioButton|Switch) \{"
                   r"|\bToolTip\.")
BASES = {"PushButton.qml", "ActionButton.qml", "RowButton.qml", "TickBox.qml", "ChoiceButton.qml",
         "HelpTip.qml"}
# Their text says it all, in the place where they are.
CLEAR = {
    "Add", "Apply", "Bold", "Cancel", "Close", "Done", "Import", "Install", "Italic", "No", "Remove",
    "Replace", "Reset", "Save and Open", "Try Again", "Yes", "&Add All",
    # Tick boxes that are whole phrases.
    "A mark at the origin", "Add plates if one isn't enough",
    "Ask before a repair that may need more memory than is free",
    "Download updates without asking. Installing always asks", "Grid with a line every",
    "In these groups, reset what the file doesn't mention", "Letters and distances",
    "Limit memory for repairs to about, in MB", "Lines", "Look for updates once a day",
    "Names and numbers", "Offer previews too. There are only previews before version 1.0",
    "On the ground", "Orbit left and right", "Orbit up and down",
    "Outline of the space that the printer reaches", "Pan", "Show faults on the model", "Size",
    "Snap to its lines when moving, also on plates", "Upright, seen from the front",
    "Upright, seen from the side", "Zoom",
    # Says what it does or that it did it.
    "Use for New Documents", "New documents have this plate", "Export…",
}
# Keys to hold, groups of settings that are named beside them, and settings of a repair step, whose
# names are whole phrases.
CLEAR_NAMES = {"section.modelData.name", "row.modelData.name", "setting.about.name"}


def line_of(text, position):
    return text.count("\n", 0, position) + 1


def body_after(text, start):
    depth = 1
    end = start
    while depth:
        depth += {"{": 1, "}": -1}.get(text[end], 0)
        end += 1
    return text[start:end - 1]


def own_lines(body):
    """The properties of the item itself, without those of items in it."""
    depth = 0
    lines = []
    for line in body.split("\n"):
        if depth == 0:
            lines.append(line.strip())
        depth += line.count("{") - line.count("}")
    return dict(line.split(": ", 1) for line in lines if ": " in line)


found = []
count = 0
for path in sorted((ROOT / "src" / "ui").glob("*.qml")):
    if path.name in BASES:
        continue
    content = path.read_text(encoding="utf-8")
    for match in PLAIN.finditer(content):
        if path.name != "IconButton.qml":
            found.append(f"{path.name}:{line_of(content, match.start())}: use PushButton or another "
                         "of our own")
    for match in BUTTON.finditer(content):
        if COMPONENT.search(content[:match.start()]):
            continue
        count += 1
        values = own_lines(body_after(content, match.end()))
        place = f"{path.name}:{line_of(content, match.start())}"
        text = values.get("text", "")
        names = re.findall(r'qsTr\("([^"]*)"\)', text)
        is_clear = text in CLEAR_NAMES or match.group(0).startswith("HeldBox") or \
            (names and all(name in CLEAR for name in names))
        if "tip" not in values and not is_clear:
            found.append(f"{place}: no tooltip for {text or 'a button without text'}")
        if "enabled" in values and "need" not in values and names != [
                "New documents have this plate", "Use for New Documents"]:
            found.append(f"{place}: doesn't say what is needed while it is dimmed")
if count < 100:
    found.append(f"Only {count} buttons were found, so this test looks for the wrong thing.")
if found:
    sys.exit("\n".join(found))
