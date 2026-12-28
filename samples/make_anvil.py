#!/usr/bin/env python3
"""Writes anvil.3mf beside this file: the anvil of the app's icon, as a model for printing.

Needs manifold3d, and what make_icon.py needs. Run it only after changing the shapes there: the
result is in the repository.
"""

import pathlib
import sys
import zipfile

import numpy as np
from manifold3d import Manifold, Mesh

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "packaging" / "icon"))
import make_icon  # noqa: E402

HEIGHT = 40.0  # In mm. The anvil is 1 high there.
GLOWING = 0.88  # From this height, the top has a color of its own.
HOLE_BOTTOM = 0.8

CONTENT_TYPES = """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
 <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
 <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
</Types>
"""
RELATIONSHIPS = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
 <Relationship Target="/3D/3dmodel.model" Id="rel0" \
Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
</Relationships>
"""


def through(steps: list[list[make_icon.Point]]) -> Manifold:
    """The solid through outlines that don't bend inwards."""
    solid = Manifold()
    for first, second in zip(steps, steps[1:]):
        solid += Manifold.hull_points(np.array(first + second))
    return solid


def anvil() -> Manifold:
    # The outline of the body bends inwards below the heel, so it is made of two blocks.
    front, back = make_icon.body()
    heel, middle = ([[side[i] for i in corners] for side in (front, back)]
                    for corners in ((0, 1, 2), (3, 4, 5)))
    top = max(z for _, _, z in front)
    for block, at in ((heel, 2), (middle, 0)):
        for side in block:
            x, y, _ = side[at]
            side.append((x, y, top))
    solid = (through(make_icon.foot()) + through(make_icon.waist()) + through(heel)
             + through(middle) + through(make_icon.horn()))
    return solid - through([make_icon.hole(HOLE_BOTTOM), make_icon.hole(top + 1)])


def as_object(number: int, name: str, material: int, mesh: Mesh) -> str:
    vertices = "".join(f'<vertex x="{x:.4f}" y="{y:.4f}" z="{z:.4f}"/>\n'
                       for x, y, z in mesh.vert_properties[:, :3])
    triangles = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>\n' for a, b, c in mesh.tri_verts)
    return (f'<object id="{number}" name="{name}" type="model" pid="1" pindex="{material}">\n'
            f"<mesh><vertices>\n{vertices}</vertices><triangles>\n{triangles}</triangles></mesh>\n"
            "</object>\n")


def main() -> None:
    top, below = (anvil().scale((HEIGHT,) * 3).simplify(0.002)
                  .split_by_plane((0, 0, 1), GLOWING * HEIGHT))
    colors = "".join(f'<base name="{name}" displaycolor="#{r:02X}{g:02X}{b:02X}"/>\n'
                     for name, (r, g, b) in (("Steel", make_icon.STEEL), ("Glow", make_icon.GLOW)))
    model = ('<?xml version="1.0" encoding="UTF-8"?>\n'
             '<model unit="millimeter" '
             'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">\n'
             '<metadata name="Title">Anvil</metadata>\n<resources>\n'
             f'<basematerials id="1">\n{colors}</basematerials>\n'
             + as_object(2, "Steel", 0, below.to_mesh()) + as_object(3, "Glowing top", 1, top.to_mesh())
             + '<object id="4" name="Anvil" type="model"><components>'
             '<component objectid="2"/><component objectid="3"/></components></object>\n'
             '</resources>\n<build><item objectid="4" transform="1 0 0 0 1 0 0 0 1 128 128 0"/>'
             "</build>\n</model>\n")
    with zipfile.ZipFile(pathlib.Path(__file__).with_name("anvil.3mf"), "w") as package:
        for name, text in (("[Content_Types].xml", CONTENT_TYPES), ("_rels/.rels", RELATIONSHIPS),
                           ("3D/3dmodel.model", model)):
            # A fixed date, so that the file only changes when its contents do.
            package.writestr(zipfile.ZipInfo(name), text, zipfile.ZIP_DEFLATED)
    for name, part in (("steel", below), ("top", top)):
        print(name, part.status(), part.num_tri(), "triangles", round(part.volume()), "mm3",
              "pieces:", len(part.decompose()), "box:", [round(v, 2) for v in part.bounding_box()])


if __name__ == "__main__":
    main()
