#!/usr/bin/env python3
"""Writes supported.3mf, which the UI tests open, beside this file."""

import pathlib
import zipfile

VERTICES = [(x, y, z) for z in (0, 20) for y in (0, 20) for x in (0, 20)]
# Counterclockwise from outside. The last two are the top: the first one is the front right half.
TRIANGLES = [
    (0, 2, 1), (1, 2, 3), (0, 1, 5), (0, 5, 4), (1, 3, 7), (1, 7, 5),
    (3, 2, 6), (3, 6, 7), (2, 0, 4), (2, 4, 6), (4, 5, 7), (4, 7, 6),
]
# On the top: filament 2 all over, supports on one half, and none wanted on the other.
PAINT = {10: 'paint_color="8" paint_supports="4"', 11: 'paint_color="8" paint_supports="8"'}

vertices = "".join(f'<vertex x="{x}" y="{y}" z="{z}"/>' for x, y, z in VERTICES)
triangles = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}" {PAINT.get(i, "")}/>'
                    for i, (a, b, c) in enumerate(TRIANGLES))
MODEL = f"""<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">
<metadata name="Application">BambuStudio-02.07.00.00</metadata><resources>
<object id="1" type="model"><mesh><vertices>{vertices}</vertices><triangles>{triangles}</triangles>
</mesh></object></resources><build>
<item objectid="1" transform="1 0 0 0 1 0 0 0 1 100 100 0"/></build></model>"""

SETTINGS = """<?xml version="1.0" encoding="UTF-8"?><config>
<object id="1"><metadata key="name" value="Cube"/><metadata key="extruder" value="1"/></object>
</config>"""

PROJECT = '{"filament_colour": ["#00FF00", "#FFFF00"]}'

with zipfile.ZipFile(pathlib.Path(__file__).with_name("supported.3mf"), "w",
                     zipfile.ZIP_DEFLATED) as package:
    for name, text in (("3D/3dmodel.model", MODEL),
                       ("Metadata/model_settings.config", SETTINGS),
                       ("Metadata/project_settings.config", PROJECT)):
        # A fixed date, so that the file only changes when its contents do.
        package.writestr(zipfile.ZipInfo(name), text, zipfile.ZIP_DEFLATED)
