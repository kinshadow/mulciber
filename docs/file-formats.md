# File formats

## 3MF

3MF is Mulciber's own format as well as an exchange format. It is a zip package of XML and other
files. We read and write:

| Specification | Read | Write |
|---|---|---|
| Core | Yes | Yes |
| Production (objects in separate package parts) | Yes | When the source used it, or for a Bambu project |
| Materials and properties | Base materials, color groups; textures from M6 | Base materials, color groups; textures from M6.5 |
| Beam lattice, slices, volumetric, boolean operations | Reported as unsupported | No |
| Secure content (encrypted) | Refused, with a reason | No |

If a file **requires** an extension that we don't support, we say so and don't open it, as the core
specification demands.

### Why not only lib3mf

lib3mf is the consortium's own library and has a suitable license. But when its triangle reader
meets an attribute it doesn't know, it records a warning and drops the value. Bambu Studio stores
painting in exactly such attributes. A project opened and saved through lib3mf would lose them.

So Mulciber has its own reader and writer, built on miniz and Expat. lib3mf is used **in tests**,
as an independent check that what we write is valid.

### Keeping what we don't understand

The document holds on to the original package. On saving:

1. A package part with no changes is copied without being read again (BA3).
2. A known package part with changes is written again. Unknown elements and attributes that were
   read with an object, part, build item or triangle are written back with it, if it still exists.
3. An unknown package part is copied, with its relationships and content type.
4. A package part that the edit made wrong is removed, by the rules below.

A document without changes is saved by copying the whole file. A file that Mulciber wrote itself, with
nothing added by another program, is always written again.

In a model file, only the text of the elements that changed is replaced. The rest isn't written
again, so nothing in it can change by accident. New meshes go in files of their own,
`3D/Objects/mulciber_<id>.model`, or in the root model if the file doesn't use the Production
extension.

The original isn't kept open, since that would stop other programs from replacing it on Windows. Its
size and time are compared when saving, and every two seconds while the app is active. If they differ,
the user is asked which version to keep (DO6), and nothing is written before that.

If the user keeps their own version, the parts that the app doesn't read come from the latest recovery
copy, since the original is gone. Without such a copy, the app first says what is lost.

### Recovery copies

Each open document has a folder of its own in `recovery` in the app's local data folder (DO4):

| File | Content |
|---|---|
| `1.3mf`, `2.3mf`, `3.3mf` | The copy, written as if saving to a new file, so nothing is lost. A new one is written beside the one before |
| `copy.json` | Which of these is complete, the path of the document, and the size and time of its file |
| `lock` | Held while the app runs. The system frees it after a crash, so others know whose copy is left |

The first copy is written 10 seconds after a change. The next ones wait 20 times as long as writing
took, at least 20 and at most 90 seconds, so that large projects don't keep the computer busy. The
folder is removed when the document is closed. The copy is removed when it is saved.

### Data that Mulciber adds

Primitive sizes, holes that aren't cut yet, text settings, drawn outlines and dimensions (PR3, PR5, ME7, DT12,
DT16) go in `Metadata/mulciber.json`, linked by a relationship with our own type. Each entry but the dimensions holds
a hash of the mesh it describes. If another program has changed the mesh, the hash differs, and the entry is ignored.
If another program removes the file, the model is still complete, but its primitives are plain meshes.

```json
{
 "version": 1,
 "primitives": [
  {"object": 7, "mesh": "3a3b12c603345fa5", "shape": "tube", "size": [20, 20, 20], "wall": 3, "sides": 64}
 ],
 "other_parts": [
  {"object": 7, "mesh_object": 5, "mesh": "0f1e2d3c4b5a6978", "role": "negative_part", "place": 1,
   "transform": [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, -1]}
 ]
}
```

- `object` is the number of the mesh object in `3D/3dmodel.model`, and `mesh` is its hash (FNV-1a,
  64 bits, over the coordinates as 32-bit floats and then the corners of the triangles).
- `shape` is `box`, `cylinder`, `cone`, `pyramid`, `sphere`, `wedge`, `hexagonal_prism`,
  `tetrahedron`, `torus` or `tube`. `size` is in millimeters, before the object's own transform.
- `wall` is only for tubes, and `sides` only for round shapes.
- `other_parts` are holes, modifiers and support parts in a file that isn't a Bambu project, where the
  3MF format has no place for them. Their meshes are objects in the file that nothing uses, so other
  programs don't print them. `object` is what they belong to, `mesh_object` has the mesh, and `place` is
  the position in the list of its parts. `role` is as in Bambu Studio, and `transform` as in 3MF. They are
  only read if no other program changed the file.
- `outlines` are what solids were drawn from: `{"object": 7, "mesh": "…", "use": "raise", "depth": 10, "on_face": false,
  "turn": 360, "axis_level": false, "axis": 0, "shapes": […]}`. `use` is `raise`, `cut` or `turn`. Each shape has a
  `kind` and a `place`, and is a hole with `"hole": true`:
  - `rectangle` with `width`, `height` and `corner`, and its middle as the place;
  - `circle` with its diameter as `width`, and its middle as the place;
  - `path` with its start as the place. Each of its `steps` is `[x, y, bulge]`: where it ends, and the tangent of a
    quarter of the angle of its arc. That is 0 for a line, and positive for arcs that go counterclockwise.
- `dimensions` are measurements that stay in view: `{"kind": "planes", "ends": [{"object": 7, "copy": 0, "place": [5, 0, 1],
  "on_surface": [5, 0, 1], "outward": [1, 0, 0]}, {…}]}`.
  - `kind` is `distance`, `planes` (straight between parallel faces) or `diameter`.
  - `object` is the number of the object that is on the plate, and `copy` counts its items in the file from 0.
  - `place` is an end of the line, and `on_surface` the nearest point of the mesh. `outward` is only there for an end on
    a face. All are in the coordinates of the object.
  - A dimension is only read if both points are still at the surface of the meshes.
- `palette` has the painted colors of a file that isn't a Bambu project, as `[red, green, blue]`. See
  [painting](#painting).
- Files with none of these don't have this part.

## Bambu Studio projects

A Bambu project is a valid 3MF file, plus settings and private attributes. The facts here come from
reading the public Bambu Studio source on 24 December 2026 (`src/libslic3r/Format/bbs_3mf.cpp`,
`TriangleSelector.cpp` and `src/slic3r/GUI/PartPlate.cpp`, `master` branch). There is no official
specification, and any version may change them. **Confirm each against real files in M1.** That
source is AGPL-3.0: use it to understand the format, and don't copy or translate it (LI5).

### Recognizing one

The `Application` metadata in `3D/3dmodel.model` starts with `BambuStudio-`, followed by the
version. Forks such as OrcaSlicer use a similar layout. We treat them the same way where the files
match, but only Bambu Studio is tested for 1.0.

**This value must be kept when saving.** Without it, Bambu Studio treats the file as coming from
another program and ignores the project's settings. A new document that was never a Bambu project
says `Mulciber-<version>`.

### Contents

| Package part | Holds | Mulciber |
|---|---|---|
| `3D/3dmodel.model` | Objects, build items, metadata | Reads and writes |
| `3D/Objects/*.model` | Meshes, one file per object, with the Production extension | Reads and writes |
| `Metadata/model_settings.config` (XML) | Names, part roles, filament per object and part, plates and what is on them | Reads and writes; keeps unknown keys |
| `Metadata/project_settings.config` (JSON) | Every print setting. Includes `filament_colour` and the bed's shape | Reads a few keys; changes `filament_colour`, and `filament_multi_colour` if it is there, when the user does; keeps the rest |
| `Metadata/process_settings_*`, `filament_settings_*`, `machine_settings_*` | Presets stored in the project | Keeps |
| `Metadata/layer_heights_profile.txt`, `layer_config_ranges.xml`, `brim_ear_points.txt` | Settings by height or position, **by object number** | Renumbers; see below |
| `Metadata/custom_gcode_per_layer.xml` | Pauses and color changes, by plate | Keeps |
| `Metadata/cut_information.xml` | Links between the halves of a cut object | Keeps, or removes the entry of an object whose shape changed |
| `Metadata/assembly_*.json` | Assembly view | Keeps |
| `Metadata/plate_N.gcode`, `.md5`, `plate_N.json`, `slice_info.config` | Slicing results | Removes when out of date |
| `Metadata/plate_N.png`, `plate_N_small.png`, `plate_no_light_N.png` | Pictures of plates | Draws them again when the plate changed, without its surface or painting |
| `Metadata/top_N.png`, `pick_N.png` | Tell the printer where each object is | Removes when out of date. Bambu Studio makes them when slicing |
| `Auxiliaries/` | The author's pictures and documents | Keeps |

### Objects and parts

- A top-level object has components, and each one refers to a mesh object, often in another package
  part through `p:path`. A component's transform places the part in the object, and a build item's
  transform places the object in the world.
- `model_settings.config` describes the same objects and parts by ID. The role is in the part's
  `subtype`:

| `subtype` | Role in Mulciber | Shown as |
|---|---|---|
| `normal_part` | Normal | Solid |
| `negative_part` | Hole (negative part) | See-through, in the color of the cutters |
| `modifier_part` | Modifier | See-through |
| `support_blocker`, `support_enforcer` | Support blocker or enforcer | See-through |

- **A negative part cuts only the parts before it in its object.** Bambu Studio always shows it, also
  when it cuts nothing. So holes are written after the last normal part.
- The `extruder` key gives the filament, counting from 1. A part without one uses its object's. If an object
  has only one part, Bambu Studio 2.5 uses the object's, whatever the part says, and filament 1 if the object
  says nothing. Holes and modifiers count as parts here.
- Settings that apply to one object or part are other keys in the same place. They are kept, and
  copied when an object is duplicated or split.
- Several package parts refer to an object by its **place in the list**, counting from 1. Deleting,
  adding or reordering objects must update these, or a setting moves to the wrong object. This is
  the easiest way to damage a project without noticing, so it has its own tests.
- That place is the order of the first build item of each object, not the order of the resources.
- Bambu Studio finds shared meshes by their ID **without the path**. So a new mesh gets an ID that
  no mesh in the whole package has.
- It refuses a project in which something names an object that doesn't exist. This includes the
  assembly view (`assemble_item`), and any object listed twice.

### Plates

All plates share one world space, side by side. The build item's transform includes the plate's
position. With plates of width *w* and depth *d*, and *n* plates in total:

- columns = the square root of *n*, rounded up
- plate *i*, counting from 0, is at column *i* mod columns and row *i* div columns
- its origin is at (column × 1.2 *w*, −row × 1.2 *d*)

So adding or removing a plate can change the number of columns, and move every object on the others.
Positions are kept relative to the plate in the document, and turned into world positions when
reading and writing.

Bambu Studio can have 36 plates at most. In `project_settings.config`, `printable_area` has the
corners of the plate (a round one has many), `printable_height` the height, and `bed_exclude_area`
the corners of an area that can't be used.

An added plate gets a `<plate>` with `plater_id`, `plater_name`, `locked` and `thumbnail_file`, and
its pictures. Bambu Studio 2.5 fills in the rest, such as the place of the prime tower. Files that
aren't Bambu projects keep plates and their size in `Metadata/mulciber.json`.

When a plate is deleted, the later ones get other numbers, and what is about them follows:

| Where | What changes |
|---|---|
| `model_settings.config` | `<plate>`: `plater_id` and the names of files in it. Everything else stays |
| `plate_N.png` and the like | Drawn again for each plate with another number |
| `plate_N.gcode`, `slice_info.config` | Removed for each plate with another number |
| `custom_gcode_per_layer.xml` | `id` in `<plate_info>` |
| `project_settings.config` | `wipe_tower_x` and `wipe_tower_y` have one value for each plate |
| `filament_sequence.json` | Removed. Slicing makes it again |

Bambu Studio 2.5 sliced a project with five plates after the first was deleted. The size of the plate in
a Bambu project belongs to its printer, so Mulciber never changes it.

### Painting

Painting is stored on each `<triangle>`, in attributes without a namespace:

| Attribute | Meaning |
|---|---|
| `paint_color` | Filament |
| `paint_supports` | Support enforced or blocked |
| `paint_seam` | Seam preferred or avoided |
| `paint_fuzzy_skin` | Fuzzy skin |
| `face_property` | Other face data; kept but not read |

The value is a string of hexadecimal digits, **read from right to left**, that describes a tree.
Each digit is four bits. The low two bits say how many of the triangle's sides are split (0 to 3).

- **Not split:** the high two bits are the state, 0, 1 or 2. If they are 3, the state is 3 plus the
  next digit, and a next digit of 15 means to add the one after it as well.
- **Split:** the high two bits say which side is special. The smaller triangles follow, last one
  first.

How a triangle is split, with its corners *a*, *b* and *c* counted from the special side's number,
and the middle of an edge written as *ab*:

| Sides split | Smaller triangles, from first to last |
|---|---|
| 1 | *a b bc*; *bc c a* |
| 2 | *a ab ca*; *ab b ca*; *b c ca* |
| 3 | *a ab ca*; *ab b bc*; *bc c ca*; *ab bc ca* |

This table still has to be confirmed with a project painted in Bambu Studio.

State 0 means not painted. For color, state *k* is filament *k*. For supports and seams, 1 is
enforced and 2 is blocked. So a triangle painted entirely with filament 1 is `4`, with filament 2 is
`8`, and with filament 3 is `0C`.

What happens to painting when the shape changes:

| Edit | Painting |
|---|---|
| Move, rotate, scale, change filament | Unchanged |
| Mirror | Order of corners changes, so the tree is written again to match |
| Move vertices, smooth, flatten | Unchanged, since the triangles are the same |
| Extract, delete, stitch, fill holes | Triangles that remain keep theirs. New ones have none |
| Subdivide, resolve intersections | As for booleans |
| Extrude | Moved triangles keep theirs. New sides have none |
| Bake | Replaced by the result |
| Boolean, split, hollow | Triangles that weren't cut keep theirs. Pieces of a cut triangle are painted anew, divided as finely as needed, to 0.1 mm. New surfaces inside a cut have none, or what the user chose |
| Simplify | Lines between colors stay exactly, since the triangles along them do. Each of the others has the color that was there. Colors that change from corner to corner stay at the corners that are left |
| Remesh, wrap | Copied from the nearest point on the old surface |

For each boolean or split, the user can also drop the painting, or give the new surfaces a filament
(BO14). Then the save report says what an object lost.

When objects of different filaments are merged, the result has the filament of the first, and the
surfaces of the others are painted with theirs. Without filaments, the triangles get colors instead.

**Painting without filaments** (CO4, D109). A document that isn't a Bambu project gets a palette once something is
painted with the brush, and painting names its colors as it would name filaments. The palette is in
[`mulciber.json`](#data-that-mulciber-adds). Other programs don't know it, so the file also says it in their way:

- From its code, Bambu Studio reads `paint_color` in any 3MF file, and then doesn't ask which color gets which
  filament: what isn't painted gets filament 1. So everything whose color isn't the first of the palette is
  written as painted. The user chooses filaments in the palette's order there. Nobody has tried this in its window.
- Programs that only know the colors of triangles get the color of the largest area of each.
- Mulciber undoes both when it reads the file.

Painting for supports, seams and fuzzy skin follows the same rules, except that surfaces inside a cut
never get any. `face_property` and other attributes that Mulciber doesn't know go when the shape
changes. Repairing keeps painting in the same way.

### Results of slicing

If a plate's contents changed in any way, including position, its G-code, checksum, `plate_N.json`,
and its entry in `slice_info.config` and in the plate's metadata are removed. Other plates keep
theirs. A change to the filament list affects every plate.

### Test set

`tests/data/bambu/` holds small projects that we made ourselves, so they can be published:

- one plate and one object; several plates; the same object several times
- parts with each role; several filaments; color painting that splits triangles
- support, seam and fuzzy-skin painting; layer height profile and modifier by height
- a cut object with connectors; text and SVG shapes; sliced and not sliced
- file names and object names in other scripts

Each is saved from the oldest supported version and the newest. Projects from other people are
tested only on the developer's computer.

## Exporting

- Every copy becomes an object of its own, where it is in the world, in millimeters and with z up. Of a
  mirrored copy, the triangles are turned around, so that it isn't inside out.
- Holes and other parts that aren't printed are left out, unless an object has nothing else.
- **STL** gets everything as one mesh.
- **OBJ** has objects as `o` and parts as `g`. Colors of whole triangles become materials in an MTL file
  with the same name. Colors that blend inside triangles, or more than 1,000 of them, are written after
  the positions of the vertices.
- **PLY** gets everything as one mesh, in binary, with the colors of vertices if anything has a color.
- **glTF** has objects as nodes and parts as primitives. Its positions stay in millimeters with z up, and
  the matrix of the first node turns them into meters with y up. A `.glb` file holds everything, and
  can't be larger than 4 GB. A `.gltf` file has its numbers in a `.bin` file with the same name.
- PLY and glTF have one color for each vertex. Where colors meet at a vertex, it is there several times,
  in the same place. Importers join these again.
- A triangle that painting divides gets the color of the largest area.
- **On the command line:** `mulciber-cli convert <input> <output>` (IO6). Everything stays where it was in
  the file, except in a new 3MF file, where it is in the middle of the plate. A file whose unit is
  unknown and unlikely to be the millimeter is refused, unless `--unit` is given. `--up` turns a model.
- **Repairing on the command line:** `mulciber-cli repair <input> <output>` (AR11) runs a repair script on all
  objects. `--script` names it: `simple`, `standard` (the usual one), `rebuild`, or one of the user's own from the
  [profile](user-profile.md). `--repair-memory` is the limit in MB, instead of the one in the profile. From 3MF to
  3MF, all else in the file stays. It writes how many faults there were, what each step did, and how many are
  left. The exit code is 0 if none are, 3 if some are, 1 if nothing was written, and 2 for wrong use.
- After the export, a notice says what the file doesn't have (IO5). The document doesn't change.

## Other formats

**1.0** marks what IO1 requires. All are plugins, and all use the public interface (PL2).

| Format | Extensions | Import | Export | Library | Notes |
|---|---|---|---|---|---|
| STL | `.stl` | 1.0, M1 | 1.0, M2 | Own | Binary and text; writes binary. No unit, color or separate objects; joins identical corners |
| Wavefront OBJ | `.obj`, `.mtl` | 1.0, M1 | 1.0, M2 | tinyobjloader; own for export | Polygons, material and vertex colors. No unit. `o` lines give objects; groups that touch are one part |
| COLLADA | `.dae` | 1.0, M3 | No | Assimp | Reads the unit and which way is up. Files from Cryengine Converter, with textures and normal maps: M7, see [`game-assets.md`](game-assets.md) |
| PLY | `.ply` | 1.0, M3 | 1.0, M3 | Assimp; own for export | Common for scans; vertex colors. No unit |
| glTF 2.0 | `.gltf`, `.glb` | 1.0, M3 | 1.0, M3 | Assimp; own for export | Meters, Y-up. Not with Draco compression, and not `.glb` files of version 1 |
| OFF | `.off` | 1.0, M3 | No | Assimp | No unit. Up to 10 million vertices |
| 3D Studio | `.3ds` | 1.0, M3 | No | Assimp | No unit. Z-up |
| FBX | `.fbx` | 1.0, M3 | No | Assimp | Reads the unit and which way is up. Geometry and colors of materials |
| Star Citizen archive | `.p4k` | 1.0, M7 | No | Own | Browsed, not opened as a model. Holds CryEngine models |
| STEP | `.step`, `.stp` | 1.0, M6 | No | Open CASCADE | Exact surfaces become triangles, with a chosen precision |
| SVG | `.svg` | 1.0, M4 | No | Own | Shapes become solids 3 mm high (ME5). See [below](#svg) |
| AMF | `.amf` | Later | No | Own | Replaced by 3MF, but still found |
| IGES | `.igs`, `.iges` | Later | No | Open CASCADE | Comes at little cost with STEP |
| VRML, X3D | `.wrl`, `.x3d` | Later | No | Assimp | VRML must be turned on when building Assimp |
| USD | `.usdz` | Later | No | Assimp | Support in Assimp must be turned on and is young |
| Blender | `.blend` | No | No | | Assimp has deprecated it. Export from Blender instead |
| SolidWorks, Fusion and other CAD files | | No | No | | Need paid libraries. Use STEP |

Assimp also claims `.stp`, but STEP files from CAD programs hold exact surfaces, which need a CAD
kernel. That is why STEP has a separate, larger plugin.

### SVG

A drawing becomes one object that is 3 mm high. To change the height, type another Z size with
**Proportional** off.

- **Colors:** each becomes a part, named after it. Shapes hide what they cover, as in the drawing, so the
  parts lie side by side. A drawing with one color has one part without a color.
- **Size:** what the file says in mm, cm, in, pt or pc. Without that, 96 pixels are an inch, as in browsers.
- **Read:** paths, all basic shapes, lines with their width, ends, corners and dashes, transforms, groups,
  copies, symbols, clip paths and style sheets with names, classes, ids and what is inside of what.
- **Left out, with a notice:** text that isn't turned into paths, pictures, masks, patterns, and shapes
  that are mostly transparent, such as shadows. If everything is mostly transparent, everything is read.
  A gradient becomes the color of its first stop.
- Shapes outside the page are read too. Browsers cut them off.
- Curves become lines that differ by at most 0.01 mm, and less in small drawings, so that they can be made
  larger.

### Rules for every importer

- **Units:** use the file's. If there are none, assume millimeters, and ask if the largest side is
  under 1 mm or over 2 m (IO3).
- **Up:** convert to Z-up (IO4).
- **Wrong files:** the user can open a file again with another unit or direction (IO8). So positions stay
  in the unit of the file, and the importer only says what that unit is.
- **Structure:** keep names, and separate objects. Use shared meshes for copies; the plugin interface
  can't say that yet, so each copy has its own.
- **Colors:** of vertices, or else of materials.
- **Ignore, but report:** textures, animation, bones, cameras, lights.
- **Polygons** become triangles. Points and lines are skipped and reported.
- **Not a solid:** import it anyway, and mark it (RE2).
- **Numbers:** our own importers read text with fast_float or, for whole numbers, `std::from_chars`, never with
  functions that depend on the language.
