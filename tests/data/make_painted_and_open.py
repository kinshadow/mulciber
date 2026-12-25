#!/usr/bin/env python3
"""Writes painted_and_open.3mf, which the UI tests open, beside this file."""

import pathlib
import zipfile

VERTICES = [(x, y, z) for z in (0, 20) for y in (0, 20) for x in (0, 20)]
# Bottom, front, right, back, left, and top. Counterclockwise from outside.
TRIANGLES = [
    (0, 2, 1), (1, 2, 3), (0, 1, 5), (0, 5, 4), (1, 3, 7), (1, 7, 5),
    (3, 2, 6), (3, 6, 7), (2, 0, 4), (2, 4, 6), (4, 5, 7), (4, 7, 6),
]
# One triangle in filament 2, and one divided between filament 3 and none.
PAINT = {2: "8", 3: "00C1"}


def mesh(triangles, paint):
    vertices = "".join(f'<vertex x="{x}" y="{y}" z="{z}"/>' for x, y, z in VERTICES)
    faces = "".join(
        f'<triangle v1="{a}" v2="{b}" v3="{c}"'
        + (f' paint_color="{paint[i]}"' if i in paint else "") + "/>"
        for i, (a, b, c) in enumerate(triangles))
    return f"<mesh><vertices>{vertices}</vertices><triangles>{faces}</triangles></mesh>"


MODEL = f"""<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">
<metadata name="Application">BambuStudio-02.07.00.00</metadata><resources>
<object id="1" type="model">{mesh(TRIANGLES[:10], PAINT)}</object>
<object id="2" type="model">{mesh(TRIANGLES, {})}</object></resources><build>
<item objectid="1" transform="1 0 0 0 1 0 0 0 1 90 100 0"/>
<item objectid="2" transform="1 0 0 0 1 0 0 0 1 130 100 0"/></build></model>"""

SETTINGS = """<?xml version="1.0" encoding="UTF-8"?><config>
<object id="1"><metadata key="name" value="Open"/><metadata key="extruder" value="1"/></object>
<object id="2"><metadata key="name" value="Solid"/><metadata key="extruder" value="4"/></object>
</config>"""

PROJECT = '{"filament_colour": ["#00FF00", "#FF0000", "#0000FF", "#808080"]}'

with zipfile.ZipFile(pathlib.Path(__file__).with_name("painted_and_open.3mf"), "w",
                     zipfile.ZIP_DEFLATED) as package:
    for name, text in (("3D/3dmodel.model", MODEL),
                       ("Metadata/model_settings.config", SETTINGS),
                       ("Metadata/project_settings.config", PROJECT)):
        # A fixed date, so that the file only changes when its contents do.
        package.writestr(zipfile.ZipInfo(name), text, zipfile.ZIP_DEFLATED)
