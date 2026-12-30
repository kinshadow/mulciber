#!/usr/bin/env python3
"""Writes two_shells.stl beside this file: a box of 2 mm without one triangle, and one of 20 mm."""

import pathlib

# Bottom, top, front, right, back, and left. Counterclockwise from outside.
TRIANGLES = [
    (0, 2, 3), (0, 3, 1), (4, 5, 7), (4, 7, 6), (0, 1, 5), (0, 5, 4),
    (1, 3, 7), (1, 7, 5), (3, 2, 6), (3, 6, 7), (2, 0, 4), (2, 4, 6),
]


def box(x, size, count):
    corners = [(x + size * (i & 1), size * (i >> 1 & 1), size * (i >> 2)) for i in range(8)]
    for triangle in TRIANGLES[:count]:
        vertices = "".join("vertex {} {} {}\n".format(*corners[i]) for i in triangle)
        yield f"facet normal 0 0 0\nouter loop\n{vertices}endloop\nendfacet\n"


pathlib.Path(__file__).with_name("two_shells.stl").write_text(
    "solid shells\n" + "".join(box(0, 2, 11)) + "".join(box(10, 20, 12)) + "endsolid shells\n",
    newline="\n")
