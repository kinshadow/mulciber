#!/usr/bin/env python3
"""Writes crossing.3mf, which the UI tests open, beside this file."""

import pathlib
import zipfile

TRIANGLES = [
    (0, 2, 1), (1, 2, 3), (0, 1, 5), (0, 5, 4), (1, 3, 7), (1, 7, 5),
    (3, 2, 6), (3, 6, 7), (2, 0, 4), (2, 4, 6), (4, 5, 7), (4, 7, 6),
]
# Two boxes of 20 mm in one mesh. A corner of each is inside the other.
vertices = "".join(
    f'<vertex x="{x + shift}" y="{y + shift}" z="{z + shift}"/>'
    for shift in (0, 10) for z in (0, 20) for y in (0, 20) for x in (0, 20))
faces = "".join(
    f'<triangle v1="{a + first}" v2="{b + first}" v3="{c + first}"/>'
    for first in (0, 8) for a, b, c in TRIANGLES)

MODEL = f"""<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">
<resources><object id="1" name="Crossing" type="model"><mesh><vertices>{vertices}</vertices>
<triangles>{faces}</triangles></mesh></object></resources><build>
<item objectid="1" transform="1 0 0 0 1 0 0 0 1 100 100 0"/></build></model>"""

RELATIONSHIPS = """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Target="/3D/3dmodel.model" Id="rel0"
 Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>"""

with zipfile.ZipFile(pathlib.Path(__file__).with_name("crossing.3mf"), "w",
                     zipfile.ZIP_DEFLATED) as package:
    for name, text in (("3D/3dmodel.model", MODEL), ("_rels/.rels", RELATIONSHIPS)):
        # A fixed date, so that the file only changes when its contents do.
        package.writestr(zipfile.ZipInfo(name), text, zipfile.ZIP_DEFLATED)
