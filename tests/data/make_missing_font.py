#!/usr/bin/env python3
"""Makes missing_font.3mf: a letter "I" in a font that no computer has."""

import json
import pathlib
import struct
import zipfile

VERTICES = [(x, y, z) for z in (0, 3) for y in (-5, 5) for x in (-1, 1)]
TRIANGLES = [(0, 2, 3), (0, 3, 1), (4, 5, 7), (4, 7, 6), (0, 1, 5), (0, 5, 4),
             (2, 6, 7), (2, 7, 3), (0, 4, 6), (0, 6, 2), (1, 3, 7), (1, 7, 5)]


def mesh_hash() -> str:
    """The same as HashOf() in src/core/io/primitive_records.cc."""
    result = 0xCBF29CE484222325
    numbers = [struct.unpack("<I", struct.pack("<f", value + 0.0))[0]
               for vertex in VERTICES for value in vertex]
    for number in numbers + [corner for triangle in TRIANGLES for corner in triangle]:
        result = ((result ^ number) * 0x100000001B3) % 2**64
    return f"{result:016x}"


MODEL = f"""<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">
 <resources>
  <object id="1" type="model" name="I">
   <mesh>
    <vertices>
{"".join(f'     <vertex x="{x}" y="{y}" z="{z}"/>' + chr(10) for x, y, z in VERTICES)}    </vertices>
    <triangles>
{"".join(f'     <triangle v1="{a}" v2="{b}" v3="{c}"/>' + chr(10) for a, b, c in TRIANGLES)}    </triangles>
   </mesh>
  </object>
 </resources>
 <build>
  <item objectid="1" transform="1 0 0 0 1 0 0 0 1 100 100 0"/>
 </build>
</model>
"""

TEXT = {
    "object": 1, "mesh": mesh_hash(), "text": "I", "font": "No Such Font", "bold": False,
    "italic": False, "use": "lying", "align": "middle", "height": 10.0, "depth": 3.0,
    "letter_gap": 0.0, "line_distance": 1.0, "line_height": 1.6,
    "glyphs": [[[[0, 0], [0.2, 0], [0.2, 1], [0, 1]]]],
    "lines": [{"glyphs": [[0, 0, 0, 0]], "letters": 1, "width": 0.2}],
}

FILES = {
    "[Content_Types].xml": """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
 <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
 <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>
 <Default Extension="json" ContentType="application/json"/>
</Types>
""",
    "_rels/.rels": """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
 <Relationship Target="/3D/3dmodel.model" Id="rel-1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>
 <Relationship Target="/Metadata/mulciber.json" Id="rel-2" Type="https://kinshadow.github.io/mulciber/2026/data"/>
</Relationships>
""",
    "3D/3dmodel.model": MODEL,
    "Metadata/mulciber.json": json.dumps({"version": 1, "primitives": [], "texts": [TEXT]}),
}

with zipfile.ZipFile(pathlib.Path(__file__).with_name("missing_font.3mf"), "w",
                     zipfile.ZIP_DEFLATED) as package:
    for name, content in FILES.items():
        package.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), content)
