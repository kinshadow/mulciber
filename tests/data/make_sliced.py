#!/usr/bin/env python3
"""Writes Bambu-like projects that the UI tests change, beside this file.

sliced.3mf has G-code, two_plates.3mf a second plate with nothing on it, and two_copies.3mf the same
object twice.
"""

import pathlib
import zipfile

VERTICES = [(x, y, z) for z in (0, 20) for y in (0, 20) for x in (0, 20)]
# Bottom, front, right, back, left, and top. Counterclockwise from outside.
TRIANGLES = [
    (0, 2, 1), (1, 2, 3), (0, 1, 5), (0, 5, 4), (1, 3, 7), (1, 7, 5),
    (3, 2, 6), (3, 6, 7), (2, 0, 4), (2, 4, 6), (4, 5, 7), (4, 7, 6),
]
CORE = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
PRODUCTION = "http://schemas.microsoft.com/3dmanufacturing/production/2015/06"
MODEL_TYPE = "http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"
START = f"""<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xmlns="{CORE}" xmlns:p="{PRODUCTION}" requiredextensions="p">"""


def relationship(target, kind):
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Target="{target}" Id="rel-1" Type="{kind}"/></Relationships>"""


VERTEX_TEXT = "".join(f'<vertex x="{x}" y="{y}" z="{z}"/>' for x, y, z in VERTICES)
TRIANGLE_TEXT = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in TRIANGLES)

PARTS = {
    "[Content_Types].xml": """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
<Default Extension="gcode" ContentType="text/x.gcode"/></Types>""",
    "_rels/.rels": relationship("/3D/3dmodel.model", MODEL_TYPE),
    "3D/3dmodel.model": f"""{START}
<metadata name="Application">BambuStudio-02.07.00.00</metadata><resources>
<object id="2" p:UUID="00000001-61cb-4c03-9d28-80fed5dfa1dc" type="model"><components>
<component p:path="/3D/Objects/object_1.model" objectid="1"/></components></object></resources>
<build><item objectid="2" transform="1 0 0 0 1 0 0 0 1 100 100 0" printable="1"/></build></model>""",
    "3D/_rels/3dmodel.model.rels": relationship("/3D/Objects/object_1.model", MODEL_TYPE),
    "3D/Objects/object_1.model": f"""{START}<resources><object id="1" type="model"><mesh>
<vertices>{VERTEX_TEXT}</vertices><triangles>{TRIANGLE_TEXT}</triangles></mesh></object>
</resources><build/></model>""",
    "Metadata/model_settings.config": """<?xml version="1.0" encoding="UTF-8"?><config>
<object id="2"><metadata key="name" value="Cube"/><metadata key="extruder" value="1"/>
<part id="1" subtype="normal_part"><metadata key="name" value="Cube"/></part></object>
<plate><metadata key="plater_id" value="1"/><metadata key="plater_name" value=""/>
<metadata key="gcode_file" value="Metadata/plate_1.gcode"/><model_instance>
<metadata key="object_id" value="2"/><metadata key="instance_id" value="0"/>
<metadata key="identify_id" value="7"/></model_instance></plate></config>""",
    "Metadata/project_settings.config": '{"filament_colour": ["#00FF00"]}',
    "Metadata/plate_1.gcode": "G28\n",
}

SETTINGS = "Metadata/model_settings.config"
TWO_PLATES = PARTS | {SETTINGS: PARTS[SETTINGS].replace(
    "</config>", '<plate><metadata key="plater_id" value="2"/></plate></config>')}

MODEL = "3D/3dmodel.model"
ITEM = '<item objectid="2" transform="1 0 0 0 1 0 0 0 1 {x} 100 0" printable="1"/>'
TWO_COPIES = PARTS | {
    MODEL: PARTS[MODEL].replace("</build>", ITEM.format(x=160) + "</build>"),
    SETTINGS: PARTS[SETTINGS].replace(
        "</model_instance>",
        '</model_instance><model_instance><metadata key="object_id" value="2"/>'
        '<metadata key="instance_id" value="1"/><metadata key="identify_id" value="8"/>'
        "</model_instance>").replace(
            '<metadata key="gcode_file" value="Metadata/plate_1.gcode"/>', "")}
del TWO_COPIES["Metadata/plate_1.gcode"]


def write(file_name, parts):
    with zipfile.ZipFile(pathlib.Path(__file__).with_name(file_name), "w",
                         zipfile.ZIP_DEFLATED) as package:
        for name, text in parts.items():
            # A fixed date, so that the file only changes when its contents do.
            package.writestr(zipfile.ZipInfo(name), text, zipfile.ZIP_DEFLATED)


write("sliced.3mf", PARTS)
write("two_plates.3mf", TWO_PLATES)
write("two_copies.3mf", TWO_COPIES)
