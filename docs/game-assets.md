# Game assets and baking

Three plugins, due in M7, that together turn a textured game model into a colored print:

| Plugin | Kind | Does |
|---|---|---|
| `cryengine` | Importer | Opens the files that Cryengine Converter writes, with textures and normals |
| `p4k` | Browser | Looks through Star Citizen's `.p4k` files, and opens models from them |
| `bake` | Tool | Turns textures and shading into 3MF painting, adding triangles where detail needs them |

Requirements: GA (game assets) and BK (baking) in
[`requirements.md`](requirements.md#game-assets-and-baking). Each plugin is useful without the
others: `bake` works on any model with textures, such as glTF or OBJ, and on images that were put on an
object in Mulciber (CO7).

What is said here about the two projects comes from reading their source and documents in December
2026, not from trying their files. The first step of M7 is to try real ones (roadmap, S9).

## Shared parts

These belong to the app and the plugin interface, not to one plugin, and most are due in M6 with
CO6:

- **Textured meshes.** A mesh can carry texture coordinates (more than one set), a normal for each
  corner, and materials with a color texture and a normal map. The plugin interface gets functions
  to give and read them.
- **Image formats.** PNG, JPEG, TGA and TIFF, plus DDS with BC1 to BC7 compression, which games use.
- **Normal maps.** Two-channel ones have the third rebuilt. The importer says which way green points,
  since formats differ.

## Importing from Cryengine Converter

[Cryengine Converter](https://github.com/Markemp/Cryengine-Converter) turns CryEngine models into
other formats. It writes USD unless asked otherwise, and COLLADA (`-dae`) or glTF (`-gltf`, `-glb`)
on request. The plugin reads its COLLADA and its glTF files.

| In its COLLADA files | What the plugin must do |
|---|---|
| Z is up, and the unit is the meter | Convert to millimeters. Offer a scale, since a ship is far larger than a plate |
| Normals for each corner | Keep them for shading and baking |
| Color texture as `diffuse` | Use as the base color |
| Normal map in an `extra` block with the profile `FCOLLADA`, as `bump` | Read it. A general COLLADA importer may drop it |
| Textures are the game's DDS files, or PNG, TGA or TIFF copies if those exist | Read all of them, and join DDS files that are split into numbered pieces |
| Texture paths are relative to the `.dae`, and usually lead up and out of its folder | See below |
| Bones and animation | Ignore and report, as for every importer |

glTF files hold the same model with the color and normal textures in the standard places, and `.glb`
has them inside, so nothing can be missing. The app suggests it when textures can't be found.

**Finding textures:** SC3 forbids following a path that leaves the model's folder. Here the user is
asked once for the **texture folder**, normally the one given to the converter as `-objectdir`. Paths
may then lead anywhere inside that folder, and nowhere else. Missing textures are listed, and the
model opens without them.

**License:** the converter is under the GPL, version 2. The plugin only reads files that it wrote. It
must not include, translate or start the converter (LI2, LI6).

## Browsing p4k files

A `.p4k` is one large archive, about 165 GB with 1.4 million files in Star Citizen's case.
[unp4k](https://github.com/dolkensp/unp4k) has a window for exploring them, and is the model for this
one.

```
┌ Data.p4k ────────────────────────────────────────────────────────────────┐
│ ◀ ▶ ▲  Data ▸ Objects ▸ Spaceships ▸ Ships            [Search…        ]  │
│ Show: [Models] [Textures] [Materials] [All]                              │
├───────────────────┬──────────────────────────────┬───────────────────────┤
│ ▾ Objects         │ Name             Kind   Size │                       │
│   ▾ Spaceships    │ body.cga        Model  4 MB  │      (preview,        │
│     ▸ Ships       │ wing_left.cga   Model  1 MB  │   turns as usual)     │
│   ▸ Weapons       │ hull_diff.dds   Image  9 MB  │                       │
│ ▸ Textures        │                              │ 48,210 triangles      │
├───────────────────┴──────────────────────────────┴───────────────────────┤
│ 2 selected                                  [Extract…]  [Add to plate]   │
└──────────────────────────────────────────────────────────────────────────┘
```

| Part | Does |
|---|---|
| Folders, list, path bar | Move around as in a file manager, sort by name, kind or size |
| Kinds | Hide what isn't wanted, and folders that hold none of it |
| Search | Every word must be in the path. Results appear while typing |
| Related files | Geometry, levels of detail and texture pieces are shown under the file they belong to |
| Preview | Models with textures, images, and materials as text |
| Thumbnails | Small pictures in the list, made in the background and [kept for the next time](after-1.0.md#ai-and-the-other-plugins) (GA10) |
| Add to plate | Puts the model in the document with its textures, ready for repair and baking |
| Extract | Writes chosen files to a folder, as stored, or with textures as PNG |

Leaving out, at least at first: sounds, animation, the game database (`.dcb`), and so ships with
their equipment and paint schemes, which are described there. A ship therefore opens as the parts in
its model file, in the colors of its materials.

**How it reads:** p4k files are zip files with the maker's own additions: 64-bit sizes, Zstandard
compression, and AES encryption for some files, with a key that unp4k publishes. The list of files is
read once. File contents are read only when shown, so nothing is unpacked first. Models are in the
game's own formats (`.cgf`, `.cga`, `.skin`, `.chr`), so the plugin needs its own reader for them.

**Safety:** the archive is never written to. Its contents are checked like any file from a stranger
(RO1, SC2). The browser uses no network, and only opens files the user chooses.

**License:** unp4k is under the MIT license and describes both formats in its documents. The plugin
may use those, with its notice. Part of its knowledge of models came from Cryengine Converter, so our
model reader is written from the description, and code isn't translated without checking where it
came from.

**Star Citizen's own terms** are a separate question from the licenses of these tools, and haven't
been checked. See Q9 in the [roadmap](roadmap.md#open-questions). Mulciber never includes or shares
any game files, and is not connected with the game's makers.

### A new kind of plugin

An importer answers one request and ends. A browser stays open while its window is. The plugin gives
lists of entries, previews and models. The app draws the window, as it draws every plugin's settings,
so it looks and works the same for any later archive format. The worker still runs apart from the app,
under the same limits, and a crash only closes the browser.

Everything the window shows also works without it (GA11), for Python scripts, and for
[AI after 1.0](after-1.0.md#ai-and-the-other-plugins).

## Baking into painting

A printer lays down one filament at a time, so a texture has to become areas of a few colors.
`bake` samples the texture and the normal map all over the surface, and paints each spot with the
filament that is closest.

```
textures ─────────────► base color ─┐
normal map + light ───► shading ────┴► color ─► nearest filament ─► painted triangles
                                                       ▲                  │
                                            split where one triangle ◄────┘
                                            would hold several colors
```

| Setting | Choices |
|---|---|
| Bake | Color, shading, or both |
| Filaments | Use the project's, or choose 2 to 16 colors that suit the texture |
| Light | From above the plate, from the camera, or any direction; strength; shadows in crevices |
| Detail | Smallest detail in millimeters. At first, the width of a printed line, since finer can't be printed |
| Limit | Most triangles to make |
| Blending | Off, or a fine pattern of two filaments for shades between them |

**Shading** is color, not shape: panel lines and rivets that exist only in the normal map become
darker and lighter paint, as if lit from the chosen direction. The surface itself stays as smooth as
it was. It needs filaments in several tones to show.

**Adding triangles only where needed:**

1. Start with the triangles of the model. Sample the baked color over each one, closely enough for the
   chosen detail.
2. A triangle with one filament stays whole. Any other is split, and its pieces are looked at again,
   until each has one color or has reached the smallest detail.
3. Splits that Bambu Studio's painting can express [inside a triangle](file-formats.md#painting) are
   stored that way, and leave the shape's own triangles alone. Where that isn't deep or exact enough,
   the mesh itself gets more triangles. New corners lie on the old surface, and neighbors are split to
   match, so a closed mesh stays closed.
4. At the limit, the places with the largest error in color are split first. The result says how much
   detail was left out.

Splitting stops being useful at the width of a printed line, and sides print in whole layers, so the
default suits a 0.4 mm nozzle.

**Repaired models:** game models are seldom closed. Repairing or wrapping makes a new surface with no
texture coordinates. So the original can be used as the source, and its color is taken from the
nearest point (BK7).

**Speed and memory:** the work is done in a worker, shows its progress, can be canceled, and says
beforehand about how many triangles it will make. The original is unchanged until the result is
applied, which is one undo step.

## Tests

- **Import:** small models of our own, passed through formats of the same layout as the converter's:
  textures outside the folder, missing textures, split DDS files, two-channel normal maps. No game
  files are kept in the repository.
- **Browser:** archives made by a script, with each kind of compression and encryption, a million
  entries, and damage of every sort; fuzzing of the archive and model readers.
- **Baking:** a checkerboard, a fade and a normal map with a known slope, whose results can be
  calculated. Closed stays closed, the limit is kept, and no new corner leaves the old surface.
  Round-trip test with Bambu Studio.
