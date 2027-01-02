# Architecture

Follows the `desktop-standards` and `cpp-standards` skills. This document covers what is particular
to Mulciber.

## Layers

```
src/
├── main.cc
├── core/            # plain C++, no Qt
│   ├── geometry/    # shared base: meshes, neighbors, checks, primitives, booleans, picking
│   ├── mesh_ops/    # one independent module for each mesh operation
│   ├── mesh_ops/    # repairs, one module for each operation
│   ├── document/    # objects, plates, undo
│   ├── view/        # the camera
│   ├── input/       # actions, and which input starts them
│   ├── profile/     # the user's settings, as one XML file
│   └── io/          # 3MF, Bambu projects, zip and XML
├── platform/        # memory, loading libraries, starting programs found on the system
├── plugins/         # finds plugins, runs workers, checks results
├── worker/          # the mulciber_worker program, and a library for Python plugins
├── cli/             # the mulciber-cli program: converting files without a window
├── render/          # the viewport's drawing code
├── update/          # finds and downloads updates; the only user of Qt Network
└── ui/              # QML, view models, tools
sdk/                 # mulciber_plugin.h and .hpp, the Python module and examples
plugins/             # stl, obj, assimp, ply, gltf, step, cryengine, p4k, bake
```

Each folder is a library target, so CMake enforces the direction:

```
main → ui → render ──────────────┐
        ├──→ plugins → platform ─┴→ core
        └──→ update → platform
worker → platform, sdk, core/geometry
cli → plugins → core
```

**Difference from the standard:** it says that `core/` uses only the standard library. Here it also
uses small portable libraries without Qt: Manifold, meshoptimizer, miniz, Expat, pugixml and
nlohmann/json. The aim is the same: `core/` builds and is tested without Qt or a window. None of
their types appear in our public headers.

## Document model

```
Document
├── units, metadata, filaments (color, type, name)
├── package: the original 3MF, unchanged
├── plates[]: name, size, settings we keep but don't read
└── objects[]
    ├── name
    ├── instances[]: plate, transform on the plate, hidden, locked
    └── parts[]
        ├── name, role, filament, transform in the object
        ├── mesh ──▶ shared, never changes
        ├── source: primitive settings, text settings, or none
        └── kept: unknown attributes and settings
```

- **Meshes never change.** An edit makes a new mesh, and the part points to it. Copies, undo and
  background work can then share meshes safely. This is the case for `std::shared_ptr<const Mesh>`,
  as the C++ standard asks us to explain.
- Vertices and triangles are to be stored in blocks, so that a new mesh shares the blocks that
  didn't change, and small edits to a large mesh use little undo memory. This comes with mesh
  editing (M5). Until then each mesh has one list of each.
- **IDs** are ours, and stay the same for the life of the document. 3MF and Bambu numbers are worked
  out while saving.
- **Transforms** use `double`. Meshes use `float` for positions, because the graphics card needs
  that and 3D printing doesn't need more, except that text from a 3MF file is kept with the
  unchanged package part.
- A mesh holds positions, triangles, and optional layers: colors, painting, texture coordinates.

## Changing the document

Every change is a **command**: a new scene, with a name for the undo menu. Only the main thread
applies commands. An undo step is the whole scene from before, not instructions for reversing the
change, so undoing can't go wrong. It is small, because meshes are shared and a scene is mostly
pointers.

A slow operation goes like this:

1. The tool takes a snapshot. This is cheap, since it is pointers.
2. `QtConcurrent::run` does the work on the snapshot, with progress and a cancel flag. Repairs
   also have a memory limit; see [`mesh-editing.md`](mesh-editing.md#while-a-repair-runs).
3. The main thread gets the result, and checks that the inputs are still current.
4. It applies one command. If anything failed or was canceled, there is no command, and nothing
   changed (RO2).

A preview is the same up to step 3, and is drawn without a command.

## Geometry

**Manifold** does booleans, splitting, hulls, extrusion and revolving. It states a guarantee of
valid output for valid input, which is what BO2 needs, and has a suitable license. It refuses input
that isn't a solid, so the order is: check, offer repair, then boolean. It also reports which
original triangle each new one came from. BO6 is built on that.

Each part keeps its Manifold form in a cache, because building it takes time.

| Task | Approach |
|---|---|
| Checks (RE1) | Own; edge table, 0.1 s for 1.25 million triangles. Self-intersection with a bounding volume tree, 1 s, shown when it is ready |
| Repair (RE3, AR) | Own modules, run as a script, 13 s for 2.5 million triangles. Crossing shells are united by Manifold. From M5, if still not solid, offer to wrap: rebuild from a distance field, which loses detail and says so |
| Simplify (ME1, AE8) | Our own: takes out corners one at a time, and checks the distance at each step. Then measured, and looked at for crossings |
| Smooth (ME2, AE9) | Own; a low-pass filter on the surface, which keeps the size. Computed with Chebyshev polynomials, so it takes at most about 60 steps |
| Hollow (ME3) | Surface at one distance inside, from a distance field that is only calculated near it, on all cores. Fewer triangles with meshoptimizer, then subtract |
| Grow or shrink (DT14) | Every corner moves to where the planes of its faces meet after they moved, so edges stay sharp. Where the surface then runs into itself, the outside is kept. If that isn't right, up to 5,000 triangles: what each face, edge and corner sweeps over is merged or taken away with Manifold |
| Round or bevel edges (DT13) | A ball rolls along each edge to where it touches the surfaces on both sides, and a bar with that cross section is cut off or added with Manifold. Bars that go on without a corner are one. Where more meet, a part of a ball joins them exactly |
| Screw threads (DT18) | Own: the profile of ISO 68-1 at 32 to 120 angles around the axis, each a little higher than the one before. Bevels limit how far it reaches near an end. The result is closed without Boolean operations, and is a part of its own |
| Extrude down (ME6) | Cut at the height with Manifold. Then the faces on the cut move to the plate, and walls close the gap, so nothing has to be merged |
| Extrude (AE14) | Move the selection, and join its outline to the old surface with new triangles |
| Baking (BK) | Sample the texture over each triangle, and split until each piece has one filament |
| Measuring (VI6, DT1) | Own; corners, edges, faces and round holes are found from the bends of the mesh, 0.1 s for 1.2 million triangles. Shortest distances with a tree of boxes, in the background |
| Dimensions (DT16) | Own; each end is kept in the coordinates of its object, with the nearest point of the surface. `Document` takes them along with each change: with the part, with the size of a primitive, or by finding the same place on a new mesh. Only changed meshes are looked at |
| Text (ME4) | Qt gives the font's outlines, `core/` makes the solid. Outlines are saved, so the font isn't needed again (ME7) |
| Picking, thin walls | Bounding volume tree for each mesh |

Mesh operations are separate modules that can't depend on each other.
[`mesh-editing.md`](mesh-editing.md#modules) has the interface and the rules.

Rebuilding from a distance field is the least certain.

## Input

All input goes through one table (CT13):

```
key, button, wheel, gesture → InputMap (mode, input → action) → action → tool or command
```

- Every action has a fixed ID such as `camera.orbit`, a name, a group and its modes. Menus,
  tooltips, the Controls page and the shortcuts are all built from the same list.
- Actions are of two kinds: **once**, such as Undo, and **continuous**, such as Orbit, which gets
  movement until the input ends.
- `InputMap` is plain C++ in `core/`, so conflicts and updates are tested without a window. `ui/`
  turns Qt's events into its inputs.
- Defaults that are platform standards come from `StandardKey`. Only what the user changed is saved,
  by action ID, so new defaults can arrive without touching it (CT8). It is kept
  in the [user profile](user-profile.md).

## Drawing

The viewport is a `QQuickRhiItem`, which draws with Direct3D, Metal, Vulkan or OpenGL from one
source.

- **Why not Qt Quick 3D:** its open-source license is GPL-3.0 only, which conflicts with LI2. It is
  also made for scenes with materials, not for meshes with millions of triangles.
- **Cost:** the item is a public class, but the `QRhi` classes behind it are only promised to work
  with the Qt version they were built for. All use of them stays in `src/render/`, the Qt version is
  fixed, and each Qt update is tested on its own.
- **Threads:** Qt Quick draws on its own thread. The item copies pointers to a snapshot during
  synchronization, and shares nothing else.

| Step | What |
|---|---|
| 1 | Background, build plate, grid |
| 2 | Solid parts, one draw per part and color. Copies use instancing |
| 3 | Section caps, using the stencil buffer. Only for closed meshes, since others have no inside |
| 4 | See-through parts and X-ray, sorted by part |
| 5 | Selection outline, drawn from an ID image (for now a box around each object); holes and other faults; areas under repair |
| 6 | Handles and measurements, on top |

- Flat shading is worked out in the shader, so corners aren't duplicated. Edges use a second index
  buffer.
- Picking uses the bounding volume tree on the processor. It gives an exact point, and works the
  same on every graphics API. Until that tree exists, it looks at every triangle of the parts under
  the pointer. That took 18 ms for a project of 5 million triangles, and happens once for each drag.
- Painted triangles are split into smaller ones once, when loaded, following the painting tree.
- Large meshes are divided into blocks. Blocks out of view aren't drawn, and while the camera moves
  a simplified copy is used if frames take too long (PE4).

## Reading and writing

- The mesh XML can be hundreds of megabytes. **Expat** reads it as a stream, straight from the zip
  file. Package parts are to be read in parallel; one after the other,
  a project with 5 million triangles took 6.3 s of the 10 that PE3 allows. Small XML files use **pugixml**, which keeps the order
  of what we don't change.
- `project_settings.config` is JSON, and is written only if a filament changes, keeping the order of
  keys.
- Limits (SC2): 100,000 package parts; 16 GB unpacked; names are checked and nothing is unpacked to
  disk by name.
- The writer makes a new file from the old package and the changed package parts (DO5).

## Threads

| Thread | Does |
|---|---|
| Main | UI, commands |
| Qt Quick render | Drawing, uploading meshes a little at a time |
| Thread pool | Geometry, reading, writing |
| Worker processes | Plugins |

## Libraries

Licenses were checked in each project's repository on 24 December 2026, except those marked *, which
are to be checked when added. Fix the exact version when adding one, with a hash, as the C++
standard asks.

| Library | Current | License | Used for | Linked |
|---|---|---|---|---|
| Qt 6.8 or later: Core, Gui, Quick, Quick Controls, Quick Dialogs | | LGPL-3.0 | UI, drawing | Dynamically |
| Qt Network | | LGPL-3.0 | Updates only | Dynamically |
| Monocypher | 4.0.3 | BSD or CC0 | Checking update signatures | Statically |
| Qt Shader Tools | | LGPL-3.0 | Building only | Not included |
| Manifold | 4.0.0 | Apache-2.0 | Booleans | Statically |
| oneTBB* | | Apache-2.0 | Speeds up Manifold | Either |
| meshoptimizer | 1.3 | MIT | Simplifying inside hollow, drawing order | Statically |
| miniz | 3.1.2 | MIT | Packages | Statically |
| Expat* | | MIT | Streaming XML | Statically |
| pugixml | 1.16 | MIT | Small XML files, user profile | Statically |
| fast_float | 9.0.2 | MIT (also Apache-2.0, BSL-1.0) | Reading numbers from text | Header only |
| nlohmann/json* | | MIT | Bambu settings, plugin manifests, `update.json`, `gltf` plugin | Header only |
| tinyobjloader | 2.0.1 | MIT | `obj` plugin | In the plugin |
| Assimp | 6.0.6 | BSD | `assimp` plugin, only to read | In the plugin |
| Zstandard* | | BSD | `p4k` plugin | In the plugin |
| An AES-128 reader, and one for BC1 to BC7 textures (to choose, M7) | | Must fit LI2 | `p4k` and `cryengine` plugins | In the plugin |
| Open CASCADE | 8.0.2 | LGPL-2.1 with an exception | `step` plugin | Dynamically |
| CPython | 3.14.11, from python-build-standalone 20261215 | PSF | Python plugins | Included as files |
| NumPy, with OpenBLAS | 2.6.0 | BSD, with a runtime library under GPL-3.0 with an exception that allows this | Python plugins | Included as files |
| lib3mf | 2.5.0 | BSD | Tests only | Not included |
| GoogleTest | From the template | BSD | Tests only | Not included |

**Considered and not used:** Qt Quick 3D (GPL), CGAL (its mesh boolean packages are GPL*), and code
from any slicer (AGPL).

Manifold 4.0.0 is a new major version. It was compared with 3.5.5, and is the one to use; see
[the results](roadmap.md#results).

## Testing

| Kind | For |
|---|---|
| Unit | Everything in `core/` |
| Property | Undo, booleans, painting trees: random input, rules that must always hold |
| Contract | Every mesh operation, with one shared set (MO5) |
| Round trip | 3MF: open, save, compare package parts (BA3, BA4). Check with lib3mf |
| Fuzzing | Every reader, with `asan` |
| Image comparison | The viewport, with a tolerance; one set for each graphics API |
| UI | `tst_*.qml` |
| Benchmark | PE1–PE9. Runs every night, and warns when 20% slower |

The workflow needs a few changes from the template: remove Qt Multimedia, build the plugins, and
check the package without Qt, and with its own Python.
