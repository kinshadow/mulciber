# Requirements

Mulciber runs on Windows, macOS and Linux from one source. "Must" is required for 1.0. "Should" is
wanted, and may move to a later release if the roadmap says so. The milestone (M0–M8, with M6.5
between M6 and M7) is when it is first due; see [`roadmap.md`](roadmap.md).

Numbers are never reused. Refer to them in reviews, commits and tests.

- [Portability](#portability): P, U, G, F
- [Features](#features): DO, VI, PV, SE, TR, DT, CT, PR, BO, ME, RE, AE, AR, MO, CO, IO, BA, PL,
  GA, BK, DW, CF, IN, UP
- [Quality](#quality): PE, RO, SC, LI

# Portability

These come from the project template. Changes from it:

- **P1, P5:** every platform is built and tested for every change, but Windows is released first.
- **F1:** the user may choose where the profile is.
- **G3, G6, G7:** specific to a 3D viewport.
- **M1–M6 (audio and video)** are removed, because Mulciber has none. This also removes the Qt
  Multimedia module and FFmpeg from the package.

## Platforms

| ID | Requirement | Checked by |
|---|---|---|
| P1 | Must run on Windows 10 22H2 and later (x64), macOS 13 and later (Apple silicon and Intel), and Ubuntu 24.04 (x64, X11 and Wayland). Release packages and the release checklist cover Windows from M2, and all three by 1.0 (M8). | Workflow builds; release checklist |
| P2 | Must build from one source with the same CMake presets on every platform, with no warnings in our code. | Workflow |
| P3 | Operating-system code must stay in `src/platform/`, behind one interface with an implementation per platform. No `#ifdef` for a platform anywhere else. | Review |
| P4 | Must install and run on a computer without Qt, Python or a compiler. | Workflow, with Qt hidden; release checklist |
| P5 | A change must pass on all three platforms before it is merged, from M0 on. | Workflow |

## User interface

| ID | Requirement | Checked by |
|---|---|---|
| U1 | Every platform must have the same screens, layout, wording and features. | Review of one QML source |
| U2 | Must use one control style, set in `main.cc`, on every platform. | Review |
| U3 | Must follow each platform's conventions where users expect them: standard shortcuts (until the user changes them), the menu bar's position, file dialogs, and where files are stored. | Default controls; use of `MenuBar`, `FileDialog`, `StandardPaths` |
| U4 | Must follow the system's light or dark setting, including the viewport's background and grid. | Release checklist |
| U5 | Must be sharp and correctly laid out at 100%, 150% and 200% scaling, and when moved between screens with different scaling. | Release checklist |
| U6 | Must be usable by keyboard alone, and every control must have a name for screen readers. Every viewport drag must have a number box or command that does the same. | Release checklist |
| U7 | Text shown to users must be translatable (`qsTr`), and layouts must allow for text 40% longer. | Review |
| U8 | Must not use color alone to show meaning, such as an error or which axis is which. | Review |
| U9 | From M4, every command in the toolbar must have an icon with its name, in one style of our own that stays clear in light and dark and at every scaling (U5). Showing names can be turned off, and the tooltip then has them. | Release checklist; image comparison |
| U10 | From M4, whatever is on or off, or one of several modes, must be a button that shows its state by its shape as well as its color (U8). Modes that exclude each other must be grouped, such as shaded, edges, wireframe and X-ray. | UI test |
| U11 | Every button must have a tooltip that says in a sentence what it does, except where its text already says it all. If it has a shortcut, the tooltip must show the one that is set now (CT7). A dimmed one must say what is needed. | M4 | Test that finds buttons without one; UI test |
| U12 | Must be able to turn tooltips off, next to the choice for names in the toolbar (U9). If the names are off, a tooltip still shows the name. | M4 | UI test |
| U13 | Must offer a simple mode for new users, which shows only what is needed to insert shapes, combine them, look at the result and save. Must not change what a document holds, or hide that it has more. | M7.5 | UI test; tried by a new user |
| U14 | At the first start, must ask which mode to use, and say what the difference is. In simple mode, a button that is always in sight must switch to everything, and a setting must switch back. | M7.5 | UI test |
| U15 | Must be usable with a touchscreen alone: select, orbit, pan, zoom, drag handles, open menus, and type numbers. What needs a held key or hovering must have another way. Mouse, pen and touch must work in turn without a setting. | M7.5 | UI test with simulated touches; release checklist on a real one |
| U16 | Must regroup and rename menus and toolbar tabs, so that each name fits all that is in it, and none is crowded. A document with the new names and groups must be reviewed by the owner before any code changes. | M4.5 | Owner's review; UI test that every command is in a menu |
| U17 | Must have a button at the upper right of the window that switches between light and dark for this session only. It must not change the setting for the start, and must be forgotten when the app closes. | M4.5 | UI test |
| U18 | Must have a button beside it that hides and shows the object list. | M4.5 | UI test |
| U19 | Must allow choosing the colors that carry meaning: selection, new and unpainted objects, background, grid, axes, outlines of cuts, faults, overhangs, and holes. Light and dark must have their own. Each, and all, can be reset. Must offer sets that people with the common kinds of color blindness can tell apart. | M4.5 | UI test; test that colors of a set differ enough for each kind |
| U20 | Must warn if a chosen color can hardly be seen on its background. | M4.5 | Tests |

## Graphics

| ID | Requirement | Checked by |
|---|---|---|
| G1 | Must draw through Qt, which uses Direct3D on Windows, Metal on macOS, and OpenGL or Vulkan on Linux. No direct calls to a graphics API outside `src/platform/`. | Review |
| G2 | Shaders must have one source, compiled at build time for every graphics API. | `qt_add_shaders`; viewport tests |
| G3 | When no graphics driver is available, must show a clear message in place of the viewport. Opening, converting and saving must still work. | Run with `QT_QUICK_BACKEND=software` |
| G4 | Must show which graphics API is in use, to help diagnose reports. | About box; `--self-check` |
| G5 | Must not depend on the refresh rate. Animations are based on time, not on frames. | Review |
| G6 | Must draw only when something changes, so an idle window uses no graphics power. | Frame counter test |
| G7 | Must recover when the graphics device is lost, such as by a driver update or sleep. | Test that forces a scene graph reset; release checklist |

## Files and settings

| ID | Requirement | Checked by |
|---|---|---|
| F1 | Must find folders with `StandardPaths`, never with a fixed path. The user may choose another place for the profile (CF3). | Review |
| F2 | Must handle spaces and non-English characters in paths, and must not depend on upper or lower case in file names. | Tests |
| F3 | Files shared between platforms must have a defined encoding (UTF-8), byte order and line ending. Numbers in files must not depend on the system's language. | Tests, including one in a locale with decimal commas |

# Features

## Documents

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| DO1 | Must create, open, save, and save as. The native format is 3MF; there is no private format. | M1 | Tests |
| DO2 | Must undo and redo every change to the document, at least 100 steps, limited by a memory budget that the user can set. | M1 | Property test: random edits, undo all, compare |
| DO3 | Must ask before discarding unsaved changes. | M1 | UI test |
| DO4 | Must save a recovery copy while there are unsaved changes, at most two minutes behind, and offer it after a crash. | M2 | Test that ends the process |
| DO5 | Must save without risking the old file: write a new file beside it, check it, then replace. | M1 | Test with a full disk and a locked file |
| DO6 | Must notice when an open file was changed by another program, and offer to reload. This is common when Bambu Studio has it open too. | M2 | Test |
| DO7 | Should open several documents, each in its own window. | M4 | UI test |
| DO8 | Must open files given on the command line, dropped on the window, or opened from the file manager. | M1 | UI test; release checklist |
| DO9 | Must accept dropped files of every type that the installed plugins can import, and 3MF. Everything that dropping does must also be possible from the menu (U6). | M1 | UI test |
| DO10 | While files are dragged over the window, must highlight where they can be dropped and say what will happen, such as "Add to Plate 1". Must show that a type isn't supported before the drop where the system allows, and after it otherwise. | M1 | UI test; release checklist |
| DO11 | When nothing is open, the window must invite the user to drop a file, beside the Open button. | M1 | UI test |
| DO12 | A model other than 3MF that is dropped on an open document must be added to it as one undo step, on the plate under the pointer, if the user chooses that (DO13). | M2 | UI test |
| DO13 | When a model is dropped on an open document, must ask whether to open it in place of that, as the project or as a new one, or to add its objects. | M2 | UI test |
| DO14 | Must accept several files at once, arrange them without overlap, keep the objects of each file as they are to each other, add them as one undo step, and list any that failed together at the end. One failure must not stop the others. | M2 | Tests |
| DO15 | A dropped plugin or user profile must start the usual installation or import, with its warnings (PL7, CF13). It must never take effect from the drop alone. | M2; M3 for plugins | UI test |
| DO16 | Should accept a dropped folder, and import the supported files directly inside it, asking first if there are more than 20. | M3 | Tests |

## Viewing

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| VI1 | Must orbit, pan and zoom with a mouse, a trackpad and the keyboard, and zoom towards the pointer. | M1 | UI test |
| VI2 | Must offer front, back, left, right, top, bottom and isometric views, zoom to fit, zoom to selection, and perspective or orthographic projection. | M1 | UI test |
| VI3 | Must draw shaded, shaded with edges, wireframe, and X-ray. | M1 | Image comparison |
| VI4 | Must show a movable section plane with the cut filled in. | M3 | Image comparison |
| VI5 | Must show the build plate with a grid and size, and mark objects that are outside it. | M1 | Tests |
| VI6 | Must measure: size of the selection, volume, surface area, distance between two points, and angle between two faces. DT1 adds distances between objects. | M3 | Tests against known shapes |
| VI7 | Must highlight surfaces steeper than a chosen overhang angle. | M4 | Tests |
| VI8 | Should highlight walls thinner than a chosen thickness. | M6 | Tests |
| VI9 | Should include presets for the controls that follow 3D Builder, Bambu Studio and Blender. | M4 | UI test |
| VI10 | Must orbit around the point under the pointer, the middle of the selection, or the middle of the view, as chosen in settings. At first: the selection if there is one, otherwise the point under the pointer. | M1 | Tests |
| VI11 | Must show a view cube that shows which way the camera faces. Clicking a face, edge or corner turns to that view, and dragging it orbits. It can be hidden. | M2 | UI test |
| VI12 | Must isolate the selection: show it alone, then bring back exactly what was visible before. Isolating must not change the document. | M2 | Tests |
| VI13 | Should offer flat or smooth shading. | M4 | Image comparison |

## Plates and ground

Two ways to look at the same document: **print preview** shows the plates, much like a slicer, and
**design** shows an endless ground. Details are in [`ui.md`](ui.md#print-preview-and-design). Neither
slices anything.

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| PV1 | Must switch between print preview and design at any time, from the View tab, the menu and a key. Switching must not change the document. | M3 | Tests; UI test |
| PV2 | Must have a setting for the plate: width, depth and height, rectangular or round, and areas that can't be used. Must come with the sizes of common printers, and keep the user's own by name. | M3 | Tests |
| PV3 | A new document must use the plate chosen as the default. A Bambu project must show the plate of its own printer. Showing it with another size must not change its print settings, and the app must say so. | M3 | Round-trip test |
| PV4 | Must have settings for how plates are used: the margin at the edge, the gap between objects, and one plate or as many as needed. Must show how much of each plate is used, and mark what is outside, too high, or in an area that can't be used. | M3 | Tests |
| PV5 | Must have settings for how plates are shown: grid and its step, size, name and number, outline of the height, and color. Each can be turned off. | M3 | Image comparison |
| PV6 | Must arrange the selection or everything on the plates, as one undo step. If one plate isn't enough, must add plates and show each at its place, in the same rows and order as Bambu Studio. Must leave locked objects where they are, and name what fits on no plate. | M3 | Tests: no overlap, nothing outside; round-trip test with Bambu Studio |
| PV7 | Design must show a ground that seems endless: a grid that fades with distance, with no edge, flicker or gaps, whose step follows the zoom or is fixed. | M3 | Image comparison, from close up to 1 km away |
| PV8 | Design must mark the origin, and label the axes with their letters and with distances in the chosen unit. Labels must stay readable at every zoom, and not cover each other. | M3 | Image comparison, in millimeters and inches |
| PV9 | Must have settings for the ground: grid, axes, labels and origin on or off, the step, and upright grids along the other axes. The origin may be the corner or the middle of the first plate, or a point that the user places. | M3 | UI test |
| PV10 | Design must not hold objects to a plate: they may be anywhere, also below the ground. Print preview must then mark those that can't be printed there. | M3 | Tests |
| PV11 | Positions must be measured from the plate's corner in print preview, and from the origin in design. The app must show which. | M3 | Tests |
| PV12 | Should snap to the lines of the grid. | M3 | Tests |

## Selection and organizing

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| SE1 | Must select by clicking, by dragging a box, and from the object list, with the usual keys to add and remove. | M1 | UI test |
| SE2 | Must show an object list with plates, objects and parts, and allow renaming, hiding, locking and reordering. | M2 | UI test |
| SE3 | Must select faces: one triangle, a flat region, or a connected smooth region up to a chosen angle. | M4 | Tests |
| SE4 | Must group and ungroup. A group is a 3MF object with several parts. | M2 | Tests |
| SE5 | Must separate an object into its disconnected pieces. | M2 | Tests |
| SE6 | Must invert the selection: select every object that is not selected, and only those. Hidden and locked ones stay out. | M3 | UI test |
| SE7 | Must show a small picture of each object in the object list, with its colors. Must make them in the background, so that large models don't hold anything up. | M4.5 | Image comparison; PE tests |
| SE8 | Must allow dragging the edge of the object list to change its width. Below a certain width, must show only the pictures, with names as tooltips. The width is kept in the profile. | M4.5 | UI test |
| SE9 | Must show the state of each object in the list, also when only pictures are shown: needs repair, hidden, locked, outside its plate. Must not use color alone (U8), and the tooltip must say it in words. | M4.5 | UI test |
| SE10 | Selecting something must never change the size of the view. Without a list with names, faults and properties of the selection must be on a card over the view, which can be folded to one line. | M4.5 | UI test |

## Arranging

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| TR1 | Must move, rotate and scale the selection by dragging handles. | M2 | UI test |
| TR2 | Must accept exact numbers for position, rotation, size in units, and scale in percent. | M2 | UI test |
| TR3 | Must scale all axes together or separately, and allow locking the proportions. | M2 | Tests |
| TR4 | Must snap to a chosen step for distance and angle, and allow turning that off with a held key. | M2 | Tests |
| TR5 | Must mirror along any axis, with the result still a valid solid. | M2 | Tests |
| TR6 | Must drop the selection onto the plate, and lay a chosen face on the plate. | M2 | Tests |
| TR7 | Must copy, paste and duplicate. Should make rows and grids of copies. Aligning is in DT6. | M2; M4 | Tests |
| TR8 | Must work in millimeters and show millimeters or inches. | M2 | Tests |
| TR9 | Must rotate and scale around the middle of the selection, each object's own middle, or a point the user places. | M2 | Tests |
| TR10 | Must move, rotate and scale along the plate's axes or the object's own, with a visible switch. At first: the plate's axes and the middle of the selection. | M2 | Tests |

## Design tools

Simple tools for exact work on whole objects. They need no sketches with constraints and no feature
history. Details are in [`ui.md`](ui.md#design-tools).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| DT1 | Must measure between two objects: the shortest distance, with a line where it is, and the distance along each axis. Must also measure between chosen corners, edges, faces, and the middles of round holes, and show the diameter of a round hole. | M3 | Tests against known shapes |
| DT2 | Must let a measured distance be typed, which moves one of the two objects, and must show which one. | M4 | Tests |
| DT3 | Must place objects directly against each other: click a face on each, and the first moves and turns until the faces touch. Should allow a gap, a shift, turning on the face, and the same side instead of the opposite one. | M4 | Tests: faces in one plane, exact gap |
| DT4 | Must put objects side by side along an axis until they touch, by their real shape and not only by the box around it. | M4 | Tests on slanted and round shapes |
| DT5 | Must align round holes, pins and cylinders by their axis. | M4 | Tests |
| DT6 | Must align the sides or middles of several objects along an axis, and distribute them with equal gaps. | M4 | Tests |
| DT7 | While dragging, must snap to corners, edges, faces and middles of other objects, show what it snaps to, and use the same held key as TR4 to turn that off. | M4 | UI test |
| DT8 | Must make holes for screws, at a clicked place on a face: plain, countersunk or counterbored, for heat-set inserts or for nuts, by metric and inch sizes, with an allowance for printing. | M4 | Tests on size and solidity |
| DT9 | Must move a flat face of a solid in or out along its direction, with the sides following. | M4 | Tests: volume, stays solid |
| DT10 | Must make copies in a circle, and mirrored copies about a plane. Rows and grids are in TR7. | M4 | Tests |
| DT11 | Must allow a work plane on any flat face or at any height and angle. The grid, new primitives and measured positions then follow it. | M4 | UI test |
| DT12 | Must draw flat outlines on a work plane, of lines, arcs, circles and rectangles with exact sizes, and raise, cut or turn them into a solid. The drawing can be changed later. | M6 | Tests |
| DT13 | Should round or bevel chosen edges by an exact size. | M6 | Tests: stays solid, exact size |
| DT14 | Should grow or shrink a part by an exact distance, so that parts fit into each other. | M6 | Tests on distance |
| DT15 | Must check whether parts fit: highlight where two objects overlap, and where they are closer than a chosen gap. | M4 | Tests |
| DT16 | Should keep measurements in view as dimension lines that follow the objects, and save them in the file without other programs being disturbed. | M6 | Round-trip test |
| DT17 | Should show the center of mass, and warn if an object would fall over on the plate. | M4 | Tests |
| DT18 | Should make screw threads, inside and outside, by metric and inch sizes. | M6 | Tests; printed sample |

## Controls

Covers every mouse, trackpad and keyboard input, in the normal view and in mesh editing mode.
Details are in [`ui.md`](ui.md#customizing-controls).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| CT1 | Must have a Controls page in settings that lists every action with its current inputs, and can be searched by action or by pressing an input. | M2 | UI test |
| CT2 | Must let the user change, add and remove the inputs of every action: keyboard shortcuts, mouse buttons and drags, the wheel, trackpad gestures, and held keys such as the one that turns snapping off. An action may have several, or none. | M2 | UI test; test that no action is missing from the list |
| CT3 | Must show a conflict before accepting an input that is already used, name the other action, and offer to replace it or cancel. The same input may be used in different modes, once there are some (M5). | M2 | Tests |
| CT4 | Must refuse inputs that the operating system keeps for itself, where that can be known, and say why. | M2 | Tests on each platform |
| CT5 | Must reset one action, one group, or everything to the defaults. | M2 | Tests |
| CT6 | Must not allow the user to be locked out: every action stays in a menu or button, and the Controls page can always be reached and used with an unchanged mouse and keyboard. | M2 | Test with every input removed |
| CT7 | Changes must work at once, without a restart, and be shown in menus, tooltips and help. | M2 | UI test |
| CT8 | Must keep the user's changes when Mulciber is updated. A new default must never replace or take over an input that the user has set. | M2 | Tests with settings from older versions |
| CT9 | Must save, load and share sets of controls as files, and start from a preset. VI9 says which presets. | M4 | Round-trip test |
| CT10 | Must have settings for orbit, pan and zoom speed, and for reversing the direction of each. | M2 | Tests |
| CT11 | Should offer an area on the Controls page to try out changes on a sample model. | M4 | UI test |
| CT12 | Must list the tools that plugins add, so that they can be given inputs too. | M6 | Test with an example plugin |
| CT13 | All input must go through one table of actions. No view or tool may test for a fixed key or button. | M1 | Review; workflow check |

## Primitives

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| PR1 | Must insert a box, cylinder, cone, pyramid, sphere, wedge, hexagonal prism, tetrahedron, torus and tube. | M2 | Tests: solid, and expected volume |
| PR2 | Must let the size and smoothness of a primitive be changed at any time until its mesh is edited. | M2 | Tests |
| PR3 | Must keep this ability after saving and opening in Mulciber. | M2 | Round-trip test |
| PR4 | New primitives must rest on the plate, in a free place in view, and be selected. | M2 | Tests |
| PR5 | Must allow a primitive to be inserted as a hole: a negative part of the selected object, which can be moved before it is applied. | M3 | Round-trip test with Bambu Studio |
| PR6 | Must insert text as an object of its own, which stands or lies on the plate: several lines, with a choice of font, bold, italic, size, depth, spacing and alignment. It must be a solid that can be used like any other primitive, and stay editable (ME7). | M4 | Tests: solid, also for letters that overlap; letters with holes |

## Boolean operations

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| BO1 | Must merge, subtract and intersect two or more solids. | M2 | Tests |
| BO2 | The result must always be a valid solid, or empty with a message. | M2 | Property test on random solids and on touching, coplanar and identical shapes |
| BO3 | For subtract, must make clear which object is cut and which are the cutters, and allow swapping. | M2 | UI test |
| BO4 | Must show the result before it is applied. | M2 | UI test |
| BO5 | Must offer to repair an input that is not a solid. Must never use it silently. | M2 | Tests |
| BO6 | Must be able to carry colors and painting over from both inputs, following [`file-formats.md`](file-formats.md#painting). BO14 makes it a choice. | M3 | Tests |
| BO7 | Must split by a plane at any position and angle, keeping either side or both, with the cut closed. Should add pins and matching holes. | M2; M6 | Tests |
| BO8 | Must run in the background, show progress, and be cancelable without changing the document. | M2 | Tests |
| BO14 | Must let the user choose, for each boolean and split, whether painting is kept. If it is, must also offer a filament for the new surfaces inside a cut: none, that of the cutter, or a chosen one. Must show the painting in the preview, and remember the last choice. | M3 | Tests; UI test |
| BO15 | Before a split is applied, must show where it will cut: a line on the surface wherever the plane meets it, also visible through the model, the cut faces filled in, and the two sides told apart by more than color. Should pull the sides apart in the view, to look inside. Must follow the plane while it is dragged. | M4 | Image comparison; benchmark with 1 million triangles |
| BO16 | Must subtract the selection from every other object that it overlaps, all at once: an object, a group, or several. Must show the result first, name the objects that will be cut, and be one undo step. Must offer to keep what was subtracted. Hidden and locked objects stay as they are, and must be named if they would have been cut. | M4 | Tests: each result is a solid with the expected volume; objects that only touch or are apart don't change |

Joining objects that lie directly against each other:

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| BO9 | Must join solids whose faces touch, or are within a chosen distance, into one solid, with no gap, thin sheet or wall left between them. | M4 | Property test: one shell, solid, expected volume |
| BO10 | Where holes through both objects meet at the joined faces, must keep the passage open from one to the other. If the holes differ in size or are not quite in line, must show the step, and offer to line them up first (DT5). | M4 | Tests: passage open, for equal and different holes |
| BO11 | Must join objects whose surfaces are not closed where their openings meet or nearly meet, into one object with one closed surface. Nothing may be left between them. If other openings remain, or two can't be joined, must say which, and offer to fill or repair them (AR3). | M4 | Tests: one shell, closed, no triangle inside |
| BO12 | Must show which holes or openings belong together before joining, and allow changing that. Must name those that have no partner. | M4 | UI test |
| BO13 | Must make openings fit that don't: align their edges by moving corners up to a chosen distance, add corners where one edge has fewer, and add triangles to bridge what is still apart or differs in shape. Must change nothing farther from the opening than that distance, and must show what is moved and added before it is applied. | M4 | Tests: different numbers of corners, a gap, a shift, a round opening on a square one; the rest unchanged |

## Mesh editing

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| ME1 | Must reduce the number of triangles to a chosen count or a chosen maximum change in shape. | M4 | Tests on distance from the original |
| ME2 | Must smooth, with a chosen strength. | M4 | Tests |
| ME3 | Must hollow to a chosen wall thickness, and optionally add drain holes. | M4 | Tests on wall thickness |
| ME4 | Must emboss text, raised or cut, on flat surfaces, with a choice of font, size and depth. ME8 adds curved ones. | M4 | Tests |
| ME5 | Must make solids from SVG shapes. Should make a relief from an image. | M4; M6 | Tests |
| ME6 | Must extrude down: remove what is below a height and extend the outline there to the plate. | M4 | Tests |
| ME7 | Text must stay editable, including after saving and opening in Mulciber, and must look the same on a computer without the font. | M4 | Round-trip test |
| ME8 | Must lay text on any surface, also a curved one: raised, cut in, or only as painting. Dragging must move it over the surface, and it can be turned and resized. Letters must keep their size measured along the surface. Must say so if the surface bends too sharply for the text, and must never give a mesh that crosses itself. | M6.5 | Tests on plane, cylinder, sphere and a rough mesh: solid, size of letters |

## Checking and repair

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| RE1 | Must check every imported mesh for holes, edges shared by more than two faces, wrong or mixed facing, duplicate and zero-area faces, and self-intersection. | M1 | Tests with one broken file per fault |
| RE2 | Must mark faulty objects in the list and the viewport, and say what is wrong. | M1 | UI test |
| RE3 | Must repair on request with one click, then report what was changed and show the change in shape. | M3 | Tests |
| RE4 | Must not repair a file merely because it was opened. Joining identical STL corners is not a repair. | M1 | Round-trip test |
| RE5 | Must detect every mesh that is not closed, when it is opened and again after every change, and say so in words, such as "Not closed: 3 holes". | M1 | Tests: closed, one missing triangle, many holes, and an unjoined STL that is really closed |
| RE6 | Must highlight where a mesh is not closed, in the normal view as well as in mesh editing mode: the outline of each hole, visible through the model, and a marker that stays findable when the hole is tiny on screen. | M1 | Image comparison |
| RE7 | Must list the holes with their size, and move the view to the one chosen. | M1 | UI test |
| RE8 | Must tell holes apart from edges shared by too many triangles, since they need different repairs. | M1 | Tests |

## Mesh editing mode

Works on the triangles of one part. The normal tools above act on whole objects. Details are in
[`mesh-editing.md`](mesh-editing.md).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| AE1 | Must offer a separate mode for editing the mesh of one part. A mesh may be broken between steps there, with faults counted and shown. | M5 | UI test |
| AE2 | On leaving the mode, must check the part, and offer to repair it, keep it marked as faulty, or continue editing. | M5 | UI test |
| AE3 | Must select vertices, edges, triangles and shells, one or many: by clicking, box, lasso and brush; by region, loop, fault and size; and must grow, shrink, invert and convert a selection. | M5 | Tests |
| AE4 | Must list the shells of a part with size, volume and faults, and extract chosen shells to a new object or part, in the same place and with the same colors and settings. | M5 | Tests |
| AE5 | Must extract selected triangles the same way, optionally closing both sides. | M5 | Tests |
| AE6 | Must move, rotate and scale one or many vertices, by handles and by exact numbers. Should offer a soft falloff around them. | M5 | Tests |
| AE7 | Must delete, merge, flatten and line up vertices; delete, add and subdivide triangles; and bridge two edge loops. | M5 | Tests |
| AE8 | Must simplify the selected area only, or the whole part, leaving the outline of the selection in place. | M5 | Tests |
| AE9 | Must smooth selected surfaces or vertices only, with a chosen strength and number of passes, leaving everything else in place. | M5 | Tests |
| AE10 | Must remesh a selection or part to even triangles of a chosen size, close to the old surface. The outline of a selection must stay in place. | M5 | Tests |
| AE11 | Must make each action one undo step, which still works after leaving the mode. | M5 | Property test |
| AE12 | Must ask before a primitive or text becomes a plain mesh, and whether to change all copies of a shared mesh or only one. | M5 | UI test |
| AE13 | Must extract selected vertices as a separate mesh, together with the triangles between them, to a new object or part in the same place, with the same colors. Must offer to leave the original in place, to include the triangles around the selection, and to make one mesh for each separate group. | M5 | Tests |
| AE14 | Must extrude selected triangles, edges or vertices in any direction: along their normal, an axis, the line of view, an edge, or a direction set by handle or exact numbers. New sides must join the old surface, so that a closed mesh stays closed. | M5 | Tests: closed stays closed; volume and direction |

## Advanced repair

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| AR1 | Must show the number and place of each kind of fault, and step through them one at a time. | M5 | UI test |
| AR2 | Must stitch open edges that are within a chosen distance. Choosing it in the app is due in M5. | M3; M5 | Tests |
| AR3 | Must fill one, several or all holes, up to a chosen size, by a flat, curved or simple method. Curved, and choosing the size and method in the app, are due in M5. | M3; M5 | Tests |
| AR4 | Must correct the facing of triangles, automatically or for a selection. The selection is due in M5. | M3; M5 | Tests |
| AR5 | Must remove double and zero-area triangles. | M3 | Tests |
| AR6 | Must separate edges and vertices shared by too many triangles. | M3 | Tests |
| AR7 | Must find self-intersections, and resolve them into one outer surface: between shells in M3, and within one shell in M5. | M3; M5 | Tests |
| AR8 | Must remove small, hidden or inside-out shells, after listing them, and must not remove a cavity unless asked. The one-click repair must remove specks that are too thin and small to print, and say how many. | M5; specks M3 | Tests |
| AR9 | Must rebuild a badly broken part by wrapping it in a new closed surface of a chosen precision. | M5 | Tests: always a solid, and within the precision |
| AR10 | Must run repairs as scripts: included ones, and ones that the user makes, saves and shares. | M5 | Tests |
| AR11 | Must run a repair script on several objects, and from the command line. | M5 | Tests |
| AR12 | Must show the original and the result together, with the largest change in shape. | M5 | Tests |
| AR13 | Must allow canceling any repair, including the one-click one, at any time. It must stop within 1 second in our own code, and within 3 seconds inside a library, and leave the document as it was. | M3 | Contract tests; test that cancels at random moments |
| AR14 | When canceling a script, must also offer to stop and keep the steps that are finished, as one undo step. | M5 | Tests |
| AR15 | Must have a setting that limits the memory a repair may use, off at first. It must apply to one-click repairs, and from M5 to scripts and the command line, which can't repair before. | M3; M5 | Tests with low limits |
| AR16 | A repair that reaches the limit must stop, leave the document as it was, and say which step it was, about how much it needs, and what else to try. It must never lower the quality on its own to fit. | M3 | Tests that fail at each allocation |
| AR17 | Must estimate the memory before each step, and warn if it is more than the limit or than what is free on the computer. | M3 | Tests: estimate against measured use, for each operation |
| AR18 | Must show a repair while it runs: the current step, the area being worked on, what has been fixed so far, and the number of faults left. | M3 | UI test; image comparison |
| AR19 | The model must be free to orbit and zoom during a repair. Showing the repair must not make it more than 10% slower, and must be possible to turn off. | M3 | Benchmark |
| AR20 | Must give a surface that isn't closed a chosen thickness, so that it becomes a closed solid. The old surface must stay exactly as it is, and only gets a second one behind it and sides along its openings. | M5 | Property test: solid, and every old triangle still there |
| AR21 | For AR20, must suggest a direction: to the hollow side, since such surfaces are mostly the outside of something. Must show it on the model, and allow the other side, along an axis, or any direction. | M5 | Tests on bowls, half pipes and open boxes, facing in and out |
| AR22 | What AR20 adds must not cross the old surface or itself. Where there isn't enough room, must merge or simplify the new corners, and show where the result is thinner than chosen. If that isn't possible, must say where and change nothing, unless the user allows cutting the old surface there. A surface that crosses itself already may always be cut there. | M5 | Property test on tight bends, folds and surfaces near each other: no crossings |
| AR23 | Should rebuild only the selected area of a part, and join it to the rest, which must stay exactly as it is. If that isn't possible, must say where, and change nothing. | M5 | Tests: nothing outside the selection moves; image comparison |

## Independent mesh operations

These apply to every operation in the two sections above, and to simplify, smooth and repair (ME1,
ME2, RE3) in the normal tools, which use the same modules.

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| MO1 | Each operation must be its own module and library target, which depends only on the shared operation interface and geometry base, never on another operation. | M3 | Workflow check of links and includes |
| MO2 | An operation must have no effect except its returned result, and must not know about the document, the UI or file formats. | M3 | Contract tests; review |
| MO3 | Any one operation must be removable from the build, with everything else still building and passing its tests. | M3 | Workflow that leaves out each in turn |
| MO4 | A new operation must need no change to the UI, to scripts or to other operations. | M3 | Test with an example operation |
| MO5 | Every operation must pass one shared set of contract tests, and have its own reference results. | M3 | Workflow |
| MO6 | A change to the shared base must run the tests of every operation, and show which results changed. | M3 | Workflow |
| MO7 | Colors, painting, undo and progress must be handled in one shared place, not in each operation. | M3 | Review |
| MO8 | Every operation must report progress and changed areas, notice a cancel, and ask for large memory through the shared interface. An operation must not draw anything itself. | M3 | Contract tests |

## Color

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| CO1 | Must show colors from 3MF base materials and color groups, from Bambu filaments and painting, and from formats that have vertex or face colors. | M1 | Image comparison |
| CO2 | Must set the color of an object, a part, or selected faces. | M4 | Tests |
| CO3 | In a Bambu project, a color must be one of the project's filaments, and must be stored as Bambu Studio stores it. | M4 | Round-trip test with Bambu Studio |
| CO4 | Should paint freely with a brush whose edge doesn't follow the triangles. | M6 | Tests |
| CO5 | Must show support, seam and fuzzy-skin painting. Should edit it. | M3; after 1.0 | Image comparison |
| CO6 | Should show textures, and convert them to a chosen number of filaments. | M6 | Tests |
| CO7 | Must put an image (PNG or JPEG) on an object or on selected faces: flat, around a cylinder, around a sphere, or as a box from six sides. Must allow moving, turning, scaling and repeating it in the view, and must show the result at once. | M6.5 | Image comparison; UI test |
| CO8 | An image put on in Mulciber must be the same kind of texture as an imported one, so that CO6 and baking (BK1) turn it into painting with no extra step. It must be kept when the project is saved and opened again, without disturbing Bambu Studio. | M6.5 | Round-trip tests; release checklist |
| CO9 | Should keep the image in place on what is left of a surface after a boolean, a split or a repair. | M6.5 | Tests |
| CO10 | Must take over the color of a place that is clicked, and say which color or filament it is before the click. | M4 | Tests; UI test |
| CO11 | Must let the user change, add and remove the colors to choose from, keep them in the profile, and reset them to the usual ones or another preset. | M4 | Tests; UI test |
| CO12 | In a Bambu project, must let the user change the colors of its filaments, set them to a preset, and go back to those in the file. Adding and removing filaments is left to Bambu Studio, since they have print settings. | M4 | Round-trip test with Bambu Studio |

## Import and export

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| IO1 | Must import the formats marked "1.0" in [`file-formats.md`](file-formats.md#other-formats). | M1–M7 | Sample files for each |
| IO2 | Must recognize a file by its contents as well as its extension. | M1 | Tests with wrong extensions |
| IO3 | Must ask for the unit when a format has none and the size is unlikely, and remember the answer for that import. | M1 | Tests |
| IO4 | Must turn models from Y-up formats so that they stand upright. | M3 | Tests |
| IO5 | Must export the selection, or everything, to STL, OBJ, PLY and glTF, and say what the format can't hold. | M2; M3 | Round-trip tests |
| IO6 | Must convert files from the command line without opening a window. | M3 | Tests |
| IO7 | Must open the current model in Bambu Studio, or another program the user chooses, when it is installed. | M2 | Release checklist |
| IO8 | Must offer to repeat an import with other settings when a file is opened wrongly. | M3 | UI test |
| IO9 | Must let the user choose the slicer from a list: Bambu Studio (the default), OrcaSlicer, PrusaSlicer, UltiMaker Cura, and one the user defines by name and program. Must say which of them were found. The menu, the button and their tooltips must name the chosen one. | M6 | UI test |
| IO10 | Must show the command line that starts the slicer, and allow changing and resetting it, for each slicer and operating system. `{file}` stands for the model. | M6 | Tests with a test program that writes down what it gets |
| IO11 | Must start the program directly and never through a shell, so that nothing in a file's name can run as a command. A command line from someone else's profile must not be taken over unless the user chooses it. | M6 | Tests with unusual file names; UI test |
| IO12 | Must let the user choose what a slicer gets: the project, a 3MF without the settings for Bambu Studio, or an STL. Must start with what is known to work for each. | M6 | Release checklist: Bambu Studio in depth; the others open one model |

## Bambu Studio projects

Details are in [`file-formats.md`](file-formats.md#bambu-studio-projects).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| BA1 | Must open project files from Bambu Studio 1.9 and later, with every object, part, copy and plate in the right place. | M1 | Test set |
| BA2 | Must show plates and their names, part roles, filament colors and painting. | M1; M3 | Test set |
| BA3 | Opening and saving with no change must keep the contents of every package part byte for byte. | M1 | Test set |
| BA4 | After an edit, everything the edit didn't affect must be unchanged: presets, project settings, custom G-code, attachments, and package parts that Mulciber doesn't know. | M2 | Test set: compare packages part by part |
| BA5 | Bambu Studio must open a saved project as its own project, with settings and without a warning. | M2 | Release checklist, on the newest and oldest supported versions |
| BA6 | Sliced G-code and its summary must be removed from a plate whose contents changed. A plate must never pair old G-code with a new shape. | M2 | Tests |
| BA7 | Before saving, must list anything that will be lost or approximated, and allow canceling. | M2 | Tests |
| BA8 | Must open sliced-only files (`.gcode.3mf`) enough to explain that they hold no editable model. | M2 | Tests |
| BA9 | Should move objects between plates, and add, name and remove plates. | M3 | Round-trip test with Bambu Studio |
| BA10 | Must open a project from a newer Bambu Studio than was tested, with a notice. | M1 | Test with a raised version number |

## Plugins

Details are in [`plugins.md`](plugins.md).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| PL1 | Must load native plugins through a versioned C interface that doesn't depend on the compiler or on Qt. | M1 | Test plugin written in C, built with each compiler |
| PL2 | Every importer except 3MF must use the same interface that others get. | M1 | Review |
| PL3 | Must run Python plugins with a Python that comes with Mulciber. | M6 | Test that other Pythons are ignored; workflow |
| PL4 | A plugin that crashes, hangs or uses too much memory must not harm the open document. | M1 | Tests with plugins that do each |
| PL5 | Must support importers and exporters. Must support tools that change the selection, from M6, tools that make drawings, from M6.5, and browsers of archives, from M7. | M1; M6; M6.5; M7 | Tests |
| PL6 | Must list plugins with name, version, author and license, and allow installing, disabling and removing them. | M3 | UI test |
| PL7 | Must tell the user, before installing a plugin, that it can do anything the user can. | M3 | UI test |
| PL8 | A plugin built for interface 1.x must work in every Mulciber that supports interface 1. | M8 | Workflow: run plugins built for older versions |
| PL9 | Must come with documentation, a header, and a working example in C++ and in Python. | M8 | Workflow builds the examples |

## Game assets and baking

Details are in [`game-assets.md`](game-assets.md).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| GA1 | Must import the COLLADA and glTF files that Cryengine Converter writes, with their normals, color textures and normal maps, at the right size and the right way up. | M7 | Sample files of the same layout; release checklist |
| GA2 | Must read textures in DDS, including compressed ones and ones split into several files, as well as PNG, TGA and TIFF. | M7 | Tests |
| GA3 | When a texture is outside the model's folder, must ask for a texture folder, remember it, and never read outside it. Must list missing textures and open the model without them. | M7 | Tests |
| GA4 | Must browse a Star Citizen `.p4k` file: folders, a list that can be sorted, kinds of file, and search in all paths. | M7 | UI test with a made-up archive |
| GA5 | Must preview models with their textures, and images, before anything is extracted. | M7 | Tests |
| GA6 | Must add a chosen model to the plate with its textures, and extract chosen files to a folder. | M7 | Tests |
| GA7 | Must never change a `.p4k` file. Must not write its files to disk unless asked, except for thumbnails (GA10). | M7 | Tests |
| GA8 | Must list an archive with 1.5 million files within 10 seconds, and answer a search within 0.5 seconds. | M7 | Benchmark |
| GA9 | Should open ships with their default equipment and paint schemes from the game's database. | After 1.0 | Tests |
| GA10 | Must show thumbnails of models and images in the browser. They are made in the background, those in sight first, and kept on disk for the next time, also after an update of the game for files that didn't change. The size must have a limit, and a button must delete them. | M7 | Tests; benchmark |
| GA11 | The browser's plugin interface must give search, thumbnails, facts such as size and triangles, and attachment places without a window, so that scripts and AI can use them. | M7 | Tests |
| BK1 | Must turn color textures into painting with the project's filaments, or with a chosen number of colors that suit the texture. | M7 | Tests |
| BK2 | Must turn the shading of normals and normal maps into painting, under a light whose direction and strength can be set, alone or together with color. | M7 | Tests with a known slope |
| BK3 | Must add triangles only where the painting needs them, down to a chosen smallest detail and up to a chosen number of triangles, and say how much was left out. | M7 | Tests |
| BK4 | Must not move the surface when adding triangles, and must keep a closed mesh closed. | M7 | Property test |
| BK5 | The result must open in Bambu Studio with the same painting. | M7 | Round-trip test; release checklist |
| BK6 | Must show a preview, progress and the expected number of triangles, allow canceling, and be one undo step. | M7 | UI test |
| BK7 | Should bake from one object onto another, such as from a textured original onto its repaired or wrapped copy. | M7 | Tests |
| BK8 | Should mix two filaments in a fine pattern for shades in between. | M7 | Image comparison |

## After 1.0: sculpting

Reasons, and the survey behind it, are in [`after-1.0.md`](after-1.0.md#sculpting).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| SU1 | Must have a Sculpt tab of its own, for one part at a time. Must show the brush on the surface, with size and strength that can also be typed. | M9 | UI test |
| SU2 | Must have brushes that add or carve, build up like clay, smooth, move, flatten, inflate, and pinch or crease. A held key must turn each around, and another must smooth. | M9 | Tests of shape and volume |
| SU3 | Must change only the selected area, if there is one, and must have a brush that protects areas. | M9 | Tests |
| SU4 | Must sculpt on both sides of a plane at once. | M9 | Tests |
| SU5 | Must be able to make triangles finer under the brush where they are needed, with a limit the user can set. | M9 | Tests |
| SU6 | Must make each stroke one undo step, and keep colors and painting. | M9 | Tests |
| SU7 | Must be able to keep the flat bottom flat. On leaving, must check the part, as mesh editing mode does (AE2). | M9 | Tests |
| SU8 | Should use the pressure of a pen. | M9 | Release checklist |
| SU9 | Should have brushes that drag out horns, stamp a picture, and pull a surface to another object. | After M9 | Tests |

## After 1.0: help from AI

Ideas, limits and levels are in [`after-1.0.md`](after-1.0.md#help-from-ai).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| AI1 | AI must only come through plugins, which aren't installed at first. Without one, nothing in the app may mention, ask for or contact an AI service. | M10 | Test that records all requests |
| AI2 | Must let the user limit what AI can see and change: the selection (objects, parts or faces), chosen objects, or everything. The app must enforce it, not the plugin or the AI. | M10 | Tests that try to go beyond it |
| AI3 | Before anything is sent for the first time, must show what it is and to whom. Must be able to show it for each request. | M10 | UI test |
| AI4 | AI must be able to select objects, parts, faces and faults, and to show a place. A selection it makes must be an ordinary one that every tool can use. | M10 | Tests |
| AI5 | Changes by AI must use the same tools as the user's, show a preview, and wait for approval, unless the user has allowed them for this session. A request must be one undo step. | M10 | Tests |
| AI6 | Sizes, faults, fit and strength must be calculated by the app. An answer must show which numbers were calculated, and which are the AI's opinion. | M10 | Review; tests |
| AI7 | Keys must be kept in the system's store for passwords, never in the profile, a document or a log. | M10 | Tests |
| AI8 | Must show what a request will cost before it is sent, if the service charges for each, and what was used afterwards. | M10 | UI test |
| AI9 | Text in a model, such as names and notes, must be treated as data, and must not be able to give AI more rights. | M10 | Tests with such files |
| AI10 | A shape made by AI must be checked and offered for repair like any other import, in the size the user gives. | M10 | Tests |
| AI11 | Must have a chat window in the app that knows the selection, shows what AI is doing, can be stopped at any time, and has answers that lead to places on the model. The app must draw it, so that plugins for other AI services need no window. | M10 | UI test with a made-up service |
| AI12 | AI programs outside must be able to use the same tools through a local MCP server, with the same limits and approvals. It must be off until the user turns it on, and only work within the same computer. | M10 | Tests |
| AI13 | AI must be able to use other plugins, such as importers, tools, generators and archive browsers, from the description each has anyway. The user must allow each one, and the app must start it as if the user had. | M10 | Test with the example plugins |
| AI14 | AI must be able to search an archive, see thumbnails and facts of the results, show a choice to the user, and add chosen models to the document. | M10 | Tests with a made-up archive |
| AI15 | Should put models together by the attachment places in their files, and otherwise by the tools for placing. Must show which of the two was used. | M10 | Tests |

## After 1.0: working closer with slicers

What is possible is in [`after-1.0.md`](after-1.0.md#working-closer-with-slicers).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| SL1 | Should let an installed Bambu Studio slice a plate in the background, and show its warnings, time and filament. Must leave the document as it is. | M11 | Tests with recorded output; release checklist |
| SL2 | Should have a plugin for slicers that allow one, starting with OrcaSlicer, which opens the selected object in Mulciber and takes the changed one back in its place, with its settings. | M11 | Release checklist |
| SL3 | The connection must be off until the user turns it on, and must only work within the same computer. | M11 | Tests |

## After 1.0: phones and tablets

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| MB1 | Should run on Android and iPadOS tablets, and later on phones, with the same documents. | M12 | Test set |
| MB2 | Must keep all data of a Bambu project there too, also for features that are missing on the device. | M12 | Test set |
| MB3 | Must open files from other apps and pass them on, the way each system does it. | M12 | Release checklist |
| MB4 | Must keep unsaved work if the system ends the app in the background. | M12 | Tests |

## Drawings

A plugin that makes a sheet with views and measurements of an object, like a technical drawing. Details
are in [`ui.md`](ui.md#drawings).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| DW1 | Must make a drawing of the selected object with the views the user chooses: front, back, left, right, top, bottom and isometric. Views must line up with each other, by the European (first-angle) or American (third-angle) order. | M6.5 | Image comparison |
| DW2 | Must draw outlines and sharp edges as clean lines, not the triangles. Hidden edges must be dashed, and can be left out. | M6.5 | Image comparison, on flat, round and rough shapes |
| DW3 | Must add measurements by itself: the size along each axis, and the diameter and place of round holes. The user must be able to add, move and remove measurements. They must not cover each other or the lines of the object. | M6.5 | Tests against known shapes; image comparison |
| DW4 | Must use a chosen paper size and a usual scale, such as 1:2, and state the scale and the unit. Must have a title block with name, date and notes. | M6.5 | Tests |
| DW5 | Must save as PDF, SVG and PNG, and print. On paper, lengths must be right for the stated scale. | M6.5 | Tests on lengths in the files; release checklist |
| DW6 | Must be a plugin that uses only what other plugins can use too. | M6.5 | Review |
| DW7 | Should add a section through the object, and an enlarged view of a detail. | After 1.0 | Image comparison |

## User profile

Details are in [`user-profile.md`](user-profile.md).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| CF1 | Must keep all user configuration in one XML file, the user profile. Nothing that the user can configure may be stored anywhere else, such as the Windows registry. | M1 | Test that every setting survives moving only this file; review |
| CF2 | The same profile must work on Windows, macOS and Linux. | M1 | Workflow: files made on each are read on the others |
| CF3 | Must use the profile named by the environment variable `MULCIBER_PROFILE` if it is set, as a file or a folder. `--profile` on the command line must win over it, and without either, the platform's standard folder is used. | M1 | Tests |
| CF4 | If the place chosen can't be used, must say so and offer to try again or go on with defaults. Must never use or write another profile without saying so. | M1 | Tests |
| CF5 | Must show which profile is in use, and what chose it. | M1 | UI test |
| CF6 | Must keep things that belong to one computer, such as recent files and window positions, out of the profile, in local data that can be lost without harm. | M1 | Review |
| CF7 | Must replace the file safely, and keep one earlier copy. | M1 | Test that ends the process while writing |
| CF8 | A damaged profile must not stop the app from starting, and must not be overwritten. | M1 | Tests; fuzzing |
| CF9 | Must keep elements that it doesn't know, and read profiles from every earlier release. | M1 | Tests with a saved profile from each release |
| CF10 | Must notice changes made to the file by another window or program, and not undo them when saving. | M2 | Tests |
| CF11 | Must work with a read-only profile, and say that changes won't be kept. | M1 | Tests |
| CF12 | Must export and import the whole profile or chosen sections, and reset it to the defaults. | M2 | Tests |
| CF13 | Importing must show what will change, and must ask before accepting the path of a program. | M2 | Tests |
| CF14 | The format must be documented with a schema, and readable and editable by hand. | M1 | Saved files are checked against the schema |

## Installing

Details are in [`distribution.md`](distribution.md).

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| IN1 | Must come with an installer on Windows, and with the usual equivalent elsewhere: a `.dmg` on macOS and an AppImage on Linux. | M2; M8 | Workflow |
| IN2 | Must install for one user without administrator rights. Must offer to install for everyone. | M2 | Release checklist |
| IN3 | Must include everything needed to run, without downloading anything (P4). | M2 | Workflow, offline |
| IN4 | Must install over an older version, keeping the profile, plugins and earlier choices. | M2 | Test from each earlier release |
| IN5 | Must offer to open 3MF, STL, OBJ and other files that it can read with Mulciber, and must never change which program opens them without asking. | M2 | Release checklist |
| IN6 | Must uninstall completely. Must keep the profile and the user's plugins unless asked to remove them, and never remove a profile outside the standard folder. | M2 | Workflow: compare before and after |
| IN7 | Must install and uninstall from the command line without questions. | M2 | Workflow |
| IN8 | Must also offer a package that runs without installing. Every Windows release, previews included, must have both: an `.exe` installer and a portable `.zip`. | M2 | Workflow |
| IN9 | Released packages must be signed, and notarized on macOS. Previews may be unsigned if the download page says so. | M8 | Release checklist |
| IN10 | Must not add other software, advertising or background programs. | M2 | Review |

## Updating

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| UP1 | Must be able to check the releases on GitHub for a newer version, download it and install it, from inside the app. | M3; M8 for macOS and Linux | Workflow with a test release |
| UP2 | Must ask on first start whether to check, contact nothing before that, and allow a manual check at any time. | M3 | Test that records all requests |
| UP3 | Must never install without the user agreeing to that update. | M3 | Tests |
| UP4 | Must check a signature made with our own key, and the size and checksum, before running anything it downloaded. | M3 | Tests with changed files, a wrong key, and a cut-off download |
| UP5 | Must never install an older version. | M3 | Tests |
| UP6 | Must show what is new, and offer to update, wait, or skip this version. | M3 | UI test |
| UP7 | Must not interrupt work: no dialog on start, downloading in the background, and unsaved changes handled as for closing. | M3 | UI test |
| UP8 | If anything fails, the installed version must still work, and the message must say what to do. | M3 | Tests that fail at each step |
| UP9 | Must have a stable and a preview channel. | M3 | Tests |
| UP10 | Must be possible to turn off for package managers and administrators. | M3 | Tests |
| UP11 | Where the app can't update itself, must show the download page instead. | M3 | Tests |
| UP12 | Checking must work without a GitHub account or token, and being offline must cause no error message, except after a manual check. | M3 | Tests |

# Quality

## Performance

First targets, to be confirmed against real measurements in M1. The reference computer is a 6-core
processor from about 2020, integrated graphics, 16 GB of memory and an SSD.

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| PE1 | Must be ready to use within 2 seconds of starting. | M1 | Benchmark |
| PE2 | Must show a binary STL with 1 million triangles within 2 seconds. | M1 | Benchmark |
| PE3 | Must show a Bambu project with 5 million triangles within 10 seconds. | M1 | Benchmark |
| PE4 | Must orbit 5 million triangles at 30 frames per second or more, and 1 million at 60. | M1 | Benchmark on a real computer |
| PE5 | Must subtract one 100,000-triangle solid from another within 1 second. | M2 | Benchmark |
| PE6 | Must answer input within 100 ms at all times, whatever is running in the background. | M1 | Main-thread watchdog in debug builds |
| PE7 | Must open a 10-million-triangle model without running out of memory. | M3 | Benchmark |
| PE8 | In mesh editing mode, with 1 million triangles, must select a region within 100 ms and drag 10,000 vertices at 30 frames per second. | M5 | Benchmark |
| PE9 | Must find and highlight the holes in a mesh of 1 million triangles within 0.5 seconds, without delaying its first display. | M1 | Benchmark |

## Robustness

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| RO1 | A damaged or hostile file must give an error message, never a crash, a hang or a huge allocation. | M1 | Fuzzing of each reader; `asan` preset |
| RO2 | A failed or canceled operation must leave the document exactly as it was. | M1 | Tests that fail at each step |
| RO3 | Error messages must say what happened, to which file or object, and what to do next. | M1 | Review |
| RO4 | Must write a local log that the user can attach to a report. It must not hold file contents. | M1 | Review |

## Security and privacy

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| SC1 | Must use the network only to check for and download updates, only after the user has agreed or asked, and must send nothing about the user, the computer or files. Plugins are separate programs and may use it. | M0 | Workflow check that only `src/update/` links Qt Network; test that records all requests |
| SC2 | Must limit the unpacked size and number of package parts, and reject names that point outside the package. | M1 | Tests |
| SC3 | Must not follow external entities in XML, or absolute or parent paths in materials and textures. The one exception is a texture folder that the user has chosen for that model (GA3): paths may lead anywhere inside it. | M1 | Tests |
| SC4 | Must never run anything found inside a model file, or load plugins from the folder a model is in. | M1 | Tests |
| SC5 | Signing keys must never be in the repository or in the app. The key that signs updates must not be stored on GitHub at all. | M2 | Review |

## Licensing

Not legal advice. See [`architecture.md`](architecture.md#libraries) for each library.

| ID | Requirement | Due | Checked by |
|---|---|---|---|
| LI1 | Mulciber's source must be under the Apache License 2.0. | M0 | `LICENSE` |
| LI2 | Must not include GPL-only or AGPL code or libraries, in the app or in the plugins that come with it. | M0 | Review of each new dependency |
| LI3 | LGPL libraries (Qt, and Open CASCADE in the STEP plugin) must be linked dynamically and be replaceable. | M0 | Package check |
| LI4 | Must show the license of everything it includes, and packages must contain the texts. | M2 | Package check |
| LI5 | No code may be copied or translated from Bambu Studio (AGPL-3.0). The format is described in our own words. | M0 | Review |
| LI6 | No code may be copied or translated from Cryengine Converter (GPL-2.0), and it must not be included. Code or descriptions used from unp4k (MIT) must keep its notice. | M7 | Review |

# Release checklist

Automated checks can't cover these. Do them on each released platform, on a real computer, with the
packaged app:

- [ ] Starts after installing on a computer without developer tools (P4)
- [ ] Light and dark modes both look right, in the viewport too (U4)
- [ ] 100%, 150% and 200% scaling, and moving between screens (U5)
- [ ] Every action works from the keyboard; screen reader names the controls (U6)
- [ ] Orbit, pan and zoom with a mouse and with a trackpad (VI1)
- [ ] Sleep and wake with a model open (G7)
- [ ] Opens from the file manager by double-clicking a 3MF, STL and OBJ file (DO8)
- [ ] Dropping one file and several from the file manager works, on Linux with X11 and Wayland (DO9, DO14)
- [ ] The Bambu test set opens in the newest and oldest supported Bambu Studio after editing here
  (BA5)
- [ ] "Open in Bambu Studio" works, with and without it installed (IO7)
- [ ] Installs, uses and removes a native and a Python plugin (PL6)
- [ ] A model from Cryengine Converter, and one from a real `.p4k`, open with textures, and bake to a
  project that Bambu Studio shows the same way (GA1, GA6, BK5)
- [ ] Performance benchmarks pass on the reference computer
- [ ] Installs for one user without administrator rights, and for everyone (IN2)
- [ ] Updates from the previous release, from inside the app (UP1)
- [ ] Uninstalls cleanly and keeps the profile (IN6)
- [ ] A profile from another platform works, through `MULCIBER_PROFILE` (CF2, CF3)
- [ ] Signed, and opens without a security warning (Windows and macOS)
- [ ] Linux: tested on both X11 and Wayland
