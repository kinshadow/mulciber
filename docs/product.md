# Product specification

## Purpose

Microsoft no longer supports 3D Builder and removed it from the Store in July 2024. It was the
easiest way on Windows to open a model, cut it, add a hole or some text, and print it. Slicers have
taken over some of this, but they are print-preparation tools first. CAD and sculpting programs do
far more and take far longer to learn.

Mulciber fills that gap: quick, forgiving, solid editing of printable models, in a file that goes to
Bambu Studio and back undamaged.

## Users

| User | Typical task | Needs most |
|---|---|---|
| **Maker** with a Bambu Lab printer | Open a downloaded project, cut a part or add a hole, return to Bambu Studio | Plates, filaments and settings survive |
| **Former 3D Builder user** | Put simple shapes together, add a name, print | Familiar tools, no training |
| **Model collector** | See what is in a folder of STL, OBJ and 3MF files | Fast opening, many formats |
| **Fixer** of scans and broken downloads | Remove fragments, close holes, smooth one area | Control over each repair step |
| **Tinkerer** | Support an unusual format or automate a repeated edit | A documented plugin interface |

## Principles

1. **Never lose the user's work.** Data that Mulciber doesn't understand is kept. Anything that must
   be dropped is named before saving.
2. **Solid in, solid out.** Every normal tool gives a printable solid, or fails with a reason and
   changes nothing. Mesh editing mode may pass through broken states, shows them, and checks the
   result on leaving.
3. **Direct first, exact when wanted.** Every drag has a number box beside it.
4. **Everything can be undone.**
5. **Offline and private.** No account and no telemetry. The network is used only for updates, and
   only if the user agrees.

## Scope of 1.0

- View models: orbit, section, wireframe, X-ray, measurements, print-related warnings
- Create primitives and 3D text, also on curved surfaces; arrange, group, align and duplicate objects
- Two views of a document: plates as in a slicer, and an endless ground for designing
- Simple CAD tools: measure between objects, place them against each other, make screw holes, check
  the fit
- Merge, subtract, intersect and split; join touching objects with their holes
- Change whole objects: simplify, smooth, hollow, emboss, extrude down, repair
- Edit the mesh itself in a separate mode: shells, triangles, edges and vertices, with
  extracting, extruding and advanced repair
- Color objects and faces, linked to filaments in a Bambu project; put images on objects
- Make drawings with views and measurements
- Open and save 3MF, including Bambu Studio projects with several plates
- Import STL, OBJ, COLLADA, PLY, glTF, OFF, 3DS, FBX, SVG and STEP through plugins; export STL, OBJ, PLY
  and glTF
- Native plugins through a C interface, and Python plugins
- Textured game models: import from Cryengine Converter, browse Star Citizen `.p4k` files, and bake
  textures and shading into painting
- One portable profile file for all of the user's settings
- An installer, and updates from inside the app
- A Windows release, then macOS and Linux

## Not in scope

| Not doing | Why | Instead |
|---|---|---|
| Slicing, or making or previewing G-code. Print preview shows plates, not layers | Bambu Studio does it well | "Open in Bambu Studio" |
| Controlling a printer | Same | Same |
| Editing print settings and presets | Meaning changes with each slicer version | Kept unchanged |
| Constraint sketches and a feature history (parametric CAD) | A different, much larger product | Primitives stay adjustable until they are combined. Simple outlines with exact sizes, and the design tools (DT) |
| Sculpting with brushes (in 1.0) | Large, and most prints don't need it | Mesh editing mode for exact changes. [Planned for later](after-1.0.md#sculpting) |
| Rigging, animation, rendering | Not needed for printing | Blender |
| Help from AI, plugins for slicers, phones (in 1.0) | Each builds on what 1.0 fixes first | [Planned for later](after-1.0.md) |
| 3D mice, shadows (in 1.0) | Few users, or little help for printing | Planned for later |
| Online model library, accounts, cloud storage | Principle 5 | Files |
| Plugin store | Needs moderation and signing services | Install from a file |

## Comparison with 3D Builder

What 3D Builder did, and what Mulciber will do. **Source** says how well the 3D Builder behavior is
known: *documented* is supported by published guides seen while writing this, and *recalled* is not.
Check the recalled rows against an installed copy before building them (roadmap, Q4).

| 3D Builder | Source | Mulciber | Requirements |
|---|---|---|---|
| Insert cube, sphere, cylinder, cone, pyramid | Documented | Same, with exact sizes that stay adjustable | PR1, PR2 |
| Insert wedge, hexagon, tetrahedron, torus | Recalled | Same, plus tube | PR1 |
| Move, rotate, scale with handles and numbers | Documented | Same | TR1–TR4 |
| Settle on the build plate | Documented | Same, plus "lay this face down" | TR6 |
| Mirror, duplicate, group | Documented | Same, plus align and linear or grid copies | TR5, TR7, SE4 |
| Merge, subtract, intersect | Documented | Same, with a preview | BO1–BO6 |
| Split at an angle and height, keeping one or both sides | Documented | Same; pins for reassembly later | BO7 |
| Simplify | Documented | Same, with a limit on the change in shape | ME1 |
| Smooth | Documented | Same | ME2 |
| Emboss text, shapes and images | Documented | Same, raised or cut, also on curved surfaces | ME4, ME5, ME8 |
| Extrude down to the build plate | Documented | Same | ME6 |
| Hollow | Documented in one source | Same, with wall thickness and drain holes | ME3 |
| Repair on opening | Recalled | Same, with a report of what changed | RE1–RE4 |
| Paint color and material | Documented | Color by object, face and area, linked to filaments | CO1–CO5 |
| Texture images | Documented | Put on objects, and turned into colors. The image itself can't be edited | CO6–CO8 |
| X-ray, wireframe, shadows, reflections | Documented | X-ray, wireframe, section, measuring. Shadows later. No reflections | VI3–VI6 |
| Print through Windows or an online service | Recalled | No. Hands over to a slicer | IO7 |
| Scan with a webcam or Kinect | Recalled | No | |

## Success measures

- A former 3D Builder user can open an STL, subtract a cylinder and save, without help, in under two
  minutes.
- Every project in the Bambu test set survives open, edit and save with nothing lost that isn't
  listed in the save report.
- No tool ever saves a broken solid without saying so.

## Glossary

| Term | Meaning |
|---|---|
| **Solid** (manifold) | A closed surface with a clear inside and outside. Slicers need this |
| **Object** | One thing on the plate, which can be moved and named. Made of one or more parts |
| **Part** | One mesh in an object, with its own role and filament. Bambu Studio also calls it a volume |
| **Role** | What a part does: normal, negative (removes material), modifier, support blocker or enforcer |
| **Instance** | One placed copy of an object. Copies share the mesh |
| **Shell** | A connected surface. A part can have several, such as fragments or an inner cavity |
| **Plate** | One print bed. A Bambu project can have several |
| **Hole**, **opening** | A hole goes into or through a solid, as for a screw. An opening is a place where a surface isn't closed, which is a fault in a finished model. Repair tools call that a hole too, as other programs do |
| **Print preview**, **design** | The two ways to show a document: on its plates, or on an endless ground |
| **Package part** | One file inside the 3MF zip |
| **Boolean** | Merge (union), subtract (difference) or intersect |
