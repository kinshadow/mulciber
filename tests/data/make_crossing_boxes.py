#!/usr/bin/env python3
"""Writes crossing_boxes.stl beside this file: two boxes of 20 mm, each with a corner in the other."""

import pathlib

# Bottom, top, front, right, back, and left. Counterclockwise from outside.
TRIANGLES = [
    (0, 2, 3), (0, 3, 1), (4, 5, 7), (4, 7, 6), (0, 1, 5), (0, 5, 4),
    (1, 3, 7), (1, 7, 5), (3, 2, 6), (3, 6, 7), (2, 0, 4), (2, 4, 6),
]


def box(start):
    corners = [tuple(start + 20 * (i >> axis & 1) for axis in range(3)) for i in range(8)]
    for triangle in TRIANGLES:
        vertices = "".join("vertex {} {} {}\n".format(*corners[i]) for i in triangle)
        yield f"facet normal 0 0 0\nouter loop\n{vertices}endloop\nendfacet\n"


pathlib.Path(__file__).with_name("crossing_boxes.stl").write_text(
    "solid boxes\n" + "".join(box(0)) + "".join(box(10)) + "endsolid boxes\n", newline="\n")
