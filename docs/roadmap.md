# Roadmap

Each milestone ends with something that can be used. No dates are given, since they depend on how
much time goes into it.

| | Name | Delivers | Finished when |
|---|---|---|---|
| **M0** | Foundation | Template example replaced by an empty viewport; `core/` with mesh and undo; libraries building on all three platforms; license | The workflow passes on all three, and the app draws a box |
| **M1** | Viewer | Opens 3MF, Bambu projects, STL and OBJ; views, checks with holes highlighted, object list; save without changes; plugin worker; user profile | It is the better way to look at a downloaded model. BA3 passes for the whole test set |
| **M2** | Editor | Primitives, arranging, customizable controls, booleans, split, Bambu saving; recovery; Windows installer; **first public Windows preview** | "Open a project, cut a hole, print it" works from start to end |
| **M3** | Formats and depth | Updates from inside the app; COLLADA, PLY, glTF, OFF, 3DS, FBX; export; plugin manager; section, measure, repair, holes; plates that can be configured and arranged, with print preview and design modes; painting kept through booleans, if wanted; the framework for mesh operations, with canceling, memory limit and live display | Someone else's native plugin can be installed |
| **M4** | 3D Builder and design tools | First: placing objects against each other, aligning, snapping, screw holes, joining touching objects with their holes, a clear view of where a split will cut, and a toolbar with icons and toggles. Then: text as a primitive and on flat faces, SVG, hollow, simplify, smooth, extrude down, coloring; subtracting from everything at once; tooltips on all buttons | Two halves of a case can be lined up, screwed together and checked for fit. Every "Must" in the comparison table is done |
| **M4.5** | Clearer interface | Menus and tabs with new groups and names, after a document about them was reviewed; buttons for light or dark and for the object list; a better object list with pictures, a width that can be changed, and marks for states; colors that can be chosen | Every command is where its name says. The list works at any width, down to only pictures. All marks can be told apart by people with the common kinds of color blindness |
| **M5** | Mesh editing | Mesh editing mode: selection, shells, vertices, extracting, extruding in any direction, partial smoothing and simplifying; advanced repair and scripts; giving thickness to surfaces that aren't closed | A scan with fragments, holes and crossing surfaces can be made printable without another program |
| **M6** | Python and CAD | Python plugins, tool plugins, STEP, brush, textures; a choice of slicers with their command lines; flat outlines made into solids, rounded edges, exact offsets, threads | Both example plugins work on a clean computer |
| **M6.5** | Pictures, text and drawings | Text on curved surfaces; images on objects, ready to be baked in M7; a plugin that makes drawings with measurements | A mug can get a name and a picture, and a bracket can be handed over as a drawing with its sizes |
| **M7** | Game assets and baking | Plugins that import from Cryengine Converter with textures and normals, browse Star Citizen `.p4k` files, and bake textures and shading into painting | A textured game model can be found, repaired, baked and printed in color, using only Mulciber and Bambu Studio |
| **M7.5** | Easy to start | A simple mode for new users, chosen at the first start; touchscreens | Someone who has never used a 3D program makes and saves a box with a hole, without help. The same works on a tablet, by touch alone |
| **M8** | 1.0 | Signed releases for Windows, macOS and Linux, all with updates; interface 1.0 fixed; user guide | The whole release checklist passes on all three |
| **M9** | Sculpting | A Sculpt tab with the most useful brushes, both sides at once, and triangles that get finer under the brush | A scanned figure gets a new nose and a repaired ear, and prints |
| **M10** | Help from AI | A chat in the app with limits the user sets, which can also use other plugins; plugins for Claude and Meshy; Claude's own app using Mulciber | "Why won't this print?" gets a right answer that shows the places, and the offered repair works. A game model is found, fetched and put together by asking |
| **M11** | Closer to the slicer | Slicing in the background with Bambu Studio; a plugin for OrcaSlicer | An object goes from the slicer to Mulciber and back in its place with one click each way |
| **M12** | Tablets and phones | Android, iPadOS, then phones | A project is opened, changed and saved on a tablet with nothing lost |

M1 and M2 come first because keeping Bambu projects whole is the main promise and the largest
unknown.

M9 to M12 come after 1.0, and are described in [`after-1.0.md`](after-1.0.md). They don't need each other, so their
order can change.

### M1: done

- Opens 3MF files, Bambu projects, STL and OBJ, and shows plates, copies, colors and painting. Bambu
  projects, painted ones included, looked right to the user who compared them.
- **Nobody has tried** opening from the Finder. The test set for BA1 to BA3 needs more real projects.
- **Known gap in PE6:** copying a model to the graphics card holds up input once: 0.1 s for 5 million
  triangles, about 0.3 s with edges, and 0.4 s for 1.2 million painted ones. Prepare edges and
  painting in the background if that is noticed. Debug builds log every wait over 100 ms.

### M2: done, and released as 0.1.0 on 26 December 2026

- **Done:** moving, turning and scaling with handles, with exact numbers and with keys; steps for
  distance and angle, and a held key that turns them off; proportions locked or not; mirroring,
  settling on the plate, laying a face on it; cut, copy, paste, duplicate and delete; millimeters or
  inches; a choice of pivot and of axes. That is all of TR1 to TR10 that M2 needs.
- **Done:** the ten primitives, whose size and smoothness stay changeable, also in saved files (PR1 to
  PR4).
- **Done:** merging, subtracting, intersecting, and splitting along a plane, with the result shown
  before it is applied (BO1 to BO4, BO7, BO8). BO5 is half done: an object that isn't a solid is
  refused by name, and the offer to repair it came with RE3 in M3.
- **Done:** saving changed Bambu projects. Only what changed is written again. The app first lists what
  is lost, and saving can be canceled (BA4, BA6 to BA8). A project with a
  duplicated, cut and moved object opened in Bambu Studio without an error (BA5).
- **Done:** grouping, ungrouping and separating, and the object list with renaming, hiding, locking,
  reordering and isolating (SE2, SE4, SE5, VI12). A grouped project opened in Bambu Studio
  without an error, as one object.
- **Done:** adding files to an open document, by dropping them or from the menu (DO12 to DO14).
- **Done:** the Controls page: every action with its keys, clicks, drags and gestures, which can be
  searched, changed and reset (CT1 to CT8, CT10). Menus and tooltips show them.
- **Done:** recovering unsaved work after a crash, and asking when another program changes the open file
  (DO4, DO6).
- **Done:** exporting everything or the selection to STL and OBJ, and opening the project in Bambu Studio
  or another program (IO5 without PLY and glTF, IO7).
- **Done:** the view cube (VI11).
- **Done:** exporting, importing and resetting all settings or groups of them, also by dropping a file,
  and noticing changes to the settings file (CF10, CF12, CF13, DO15 for profiles).
- **Done:** the Windows installer beside the portable `.zip`, both made and tried by the workflow (IN1 to
  IN8, IN10), and an About window with every license (LI4).
- 0.1.0 isn't signed for Windows (Q6).
- **Confirmed by hand:** Bambu Studio shows mirrored objects correctly (TR5). Version 2.8.2 says "invalid
  config" for every 3MF file without print settings, which is harmless. From 2.8.3 on, its source no
  longer counts that as invalid.

### M3: done

- **Done:** updates from inside the app on Windows (UP1 to UP12), tested with a server and a key that are
  only for tests. The installer can replace the running app and start the new version.
- **Done:** the owner made the two keys, and the app has the public ones.
- **Done:** importing PLY, glTF, COLLADA, FBX, 3DS and OFF, and exporting PLY and glTF (IO1, IO4, IO5).
  About 180 sample files of Assimp were tried: all that hold surfaces open, except glTF with Draco
  compression and one `.glb` file of version 1.
- **Done:** converting files on the command line (IO6), and opening a file again with another unit or
  direction (IO8).
- **Done:** installing, turning off and removing plugins, choosing between plugins for a format, and turning
  off one that keeps crashing (PL6, PL7, DO15 for plugins).
- **Done:** a section view with the cut filled in (VI4), and measuring (VI6, DT1).
- **Done:** the framework for mesh operations with its first seven, and repairing with one click or one hole
  at a time: progress on the model, cancel, memory limit, and a report (RE3, BO5, AR2 to AR7, AR13,
  AR15 to AR19, MO1 to MO8). Filling is flat so far, and a surface that crosses itself stays.
  Choosing the distance for stitching and the largest hole, turning selected triangles, and repairing
  from the command line come with mesh editing and repair scripts in M5.
- **Done:** shapes as holes that can be moved until they are cut, or left to the slicer (PR5), and
  arranging single parts of an object.
- **Done:** plates: their size and looks, how full they are, arranging, and adding, naming, deleting
  and moving to them (PV2 to PV6, BA9). Bambu Studio 2.5 sliced a project that was spread over five
  plates, and the same after one was deleted.
- **Done:** design mode (PV1, PV7 to PV12).
- **Nobody has tried** a real update from one release to the next. 0.1.0 has no updater, so the first
  can be from 0.2.0 to the version after it. The files and the signature of 0.2.0 were checked after it was
  published.
- **Done:** keeping colors and painting when objects are cut, merged or repaired, with a choice for the
  surfaces inside a cut (BO6, BO14). Bambu Studio's slicer took a painted cube with a hole that was cut
  in Mulciber, and used every filament.
- **Done:** showing painting for supports, the seam and fuzzy skin (CO5 without editing).
- **Done:** plugins can say which way is up, and place copies of an object that share its mesh. Settings
  for plugins moved to M6, where tools need them. An engine from Khronos' glTF samples now has 29
  meshes for its 67 parts.
- **Done:** the experiments S5 and S6, for M4 and M5.
- **Done:** stored results for each mesh operation, which show what a change moves (MO5, MO6).
- **Nobody has tried** a plugin that someone else made.
- **Done:** dropping a folder (DO16), and a check that the app builds and works without any one mesh
  operation (MO3).

### M6: started

- **Done:** the experiment S21, and the choice of slicer with its command line and what it gets (IO9 to IO12).
  A box with a hole was sent from the app to PrusaSlicer on Linux, and arrived with the hole cut.
- **Done:** importers and exporters in Python, with the Python that comes with Mulciber (PL3, PL5 in part), and an
  example that reads terrain and writes OFF. A Python plugin opens a small file in 0.1 s.
- **Done:** tools of plugins, native and in Python, with settings, a preview, and keys of their own (PL5 for M6, CT12).
  Python has the app's shapes, booleans and split. An example drills a grid of holes.
- **Done:** painting with a brush (CO4), and a Paint tab. Bambu Studio sliced a project painted that way with both
  filaments. On a ball of a million triangles, a movement of the brush takes 33 ms.
- **Done:** drawing lines, arcs, rectangles and circles with exact sizes on the ground, the work plane or a face, and
  raising, cutting or turning them into a solid whose drawing can be changed later (DT12).
- **Done:** marking walls that are thinner than a limit, with how thin each object gets (VI8).
- **Done:** growing and shrinking objects by an exact distance (DT14).
- **Done:** rounding and beveling edges by an exact size (DT13).
- **Done:** screw threads in holes, on pins and on faces, in metric and inch sizes (DT18). Bambu Studio slices an M12
  hole with the right width and pitch. A printed screw fits its printed hole with the usual allowance. Rounded and
  beveled edges were printed too.
- **Done:** measurements that stay in view as dimension lines, follow the objects and are saved (DT16). Bambu Studio
  slices a file the same with and without them.
- **Nobody has tried** the brush on a graphics card, or opening a painted document without filaments in Bambu Studio.
- **Later:** tools that work on selected triangles and vertices, or call the app's mesh operations.
- **Nobody has tried** the other slicers on Windows and macOS. Where they are installed there is known only from
  their installers.

### M5: done


- **Done:** the mode for editing the mesh of one part, with a check when leaving (AE2, AE11, AE12). Selecting
  vertices, edges, triangles and shells by clicking, box, region and loop, and growing, shrinking, inverting
  and converting (AE3 in part). Deleting (AE7 in part). Selecting is within PE8.
- **Done:** the list of shells with size and faults, and extracting shells, triangles, edges and vertices to
  objects or parts (AE4, AE5, AE13). With a million triangles, both take under 0.2 s.
- **Done:** moving, turning and scaling vertices, edges, triangles and shells, also with the surroundings
  following (AE6), and extruding them in any direction (AE14).
- **Done:** merging and lining up vertices, adding faces and bridges, dividing (AE7), and simplifying or
  smoothing only an area (AE8, AE9).
- **Done:** a brush for selecting, which the Owner asked for, and undoing what was selected.
- **Done:** stepping through the faults (AR1), and repairing one, several or all: stitching within a distance,
  filling holes flat or curved, turning faces, removing faulty ones and separating shared edges (AR2 to AR6).
  Selecting small, hidden or inside-out shells to remove them (AR8).
- **Done:** resolving crossings within one shell (AR7), and wrapping what can't be repaired otherwise (AR9).
- **Done:** repair scripts that the user makes and shares (AR10), also on the command line (AR11, AR15), stopping
  with what is finished (AR14), and comparing the result with the original (AR12).
- **Done:** even triangles of a chosen size, for an area or everything (AE10).
- **Done:** rebuilding only a selected area, and showing where it can't be joined (AR23).
- **Done:** thickness for open surfaces, in the mesh mode and for whole objects (AR20 to AR22). Scans that fold onto themselves often
  can't be done. The app then says where.
- **Done:** the other ways of selecting: a lasso, all faults of a kind, triangles by size, and names for selections
  (AE3).
- **Nobody has tried** slicing what was rebuilt or got a thickness in Bambu Studio.

### M4.5: done, and released with M3 and M4 as 0.2.0 on 30 December 2026

- **Done:** new groups and names for menus and tabs (U16), after the owner's review.
- **Done:** buttons for dark or light and for the object list (U17, U18). Neither is saved.
- **Done:** pictures and marks in the object list, and an edge that can be dragged until only pictures are
  left (SE7 to SE9).
- **Done:** the user's own colors for the view, sets for color blindness, and a warning for colors that can
  hardly be seen (U19, U20).
- **Nobody with color blindness** has tried the sets yet.

### M4: done

- **Done:** a clear view of where a split will cut (BO15). Finding the line takes 2 ms with a million
  triangles, so it follows the plane while that is dragged.
- **Done:** placing objects against each other by two faces (DT3), and putting two holes or pins in line
  (DT5). Round holes and flat faces are now also found in rough meshes (S12).
- **Done:** aligning sides and middles, and equal gaps (DT6).
- **Done:** snapping to other objects while dragging (DT7), and pushing until something touches (DT4).
  Corners and edges inside a slanted or curved shape aren't snapped to. For those there is Place Against.
- **Done:** holes for screws, inserts and nuts (DT8), and typing a measured distance (DT2).
- **Done:** a toolbar with tabs, icons and toggles (U9, U10).
- **Done:** joining objects that lie against each other, with their holes and openings (BO9 to BO13).
- **Done:** moving a flat face, with the sides following (DT9).
- **Done:** copies in rows, in a circle and mirrored at a plane, also of a hole in an object (TR7, DT10).
- **Done:** a work plane on a face or at any height and angle (DT11), checking fit (DT15), and the center
  of mass with a warning if something would fall over (DT17).
- **Done:** text as an object, and raised or cut on flat faces. It stays editable (PR6, ME4, ME7).
- **Done:** solids from SVG drawings, with a part for each color (ME5).
- Embossing (ME4) is done with text on a face. Curved surfaces and pictures come later (ME8).
- **Done:** hollowing, with drain holes (ME3). It uses a coarser grid than S5 did, and meshoptimizer: a bumpy
  sphere of 150 mm with 200,000 triangles takes 4 s, and a ball of 250 mm 13 s (walls of 2 mm).
- **Done:** simplifying to a largest change or a count, with colors and painting (ME1). A bumpy ball with 2
  million triangles goes to 60,000 within 0.05 mm in 8 s, with 4 processor cores. A real model with 4.5
  million and many faults takes 73 s.
- **Done:** smoothing with a chosen strength (ME2). 2 million triangles take 2 to 3 s, and the real model
  with 4.5 million 5 to 9 s.
- **Done:** extruding down from a height to the plate (ME6). 2 million triangles take about 4 s.
- **Done:** coloring objects, parts and faces (CO2, CO3), picking a color from the view, and
  changing the list of colors or those of the filaments (CO10 to CO12).
- **Done:** subtracting the selection from everything that it overlaps (BO16).
- **Done:** selecting faces: a triangle, a flat or a smooth region (SE3).
- **Done:** marking overhangs, with their size for each object (VI7).
- **Done:** presets for the controls, sets of controls as files, and a sample to try them on (CT9, CT11, VI9).
- **Done:** several documents, each in its own window, with copying between them (DO7).
- **Done:** flat or smooth shading (VI13).
- **Done:** tooltips on all buttons, with shortcuts and what is needed first (U11, U12).

## Try these first

Short experiments, before the code that depends on them:

| | When | Question | If it fails |
|---|---|---|---|
| S1 | M0 | Can `QQuickRhiItem` orbit 5 million triangles at 30 frames per second on integrated graphics? | Simplified copies sooner, or a lower target |
| S2 | M0 | Does Bambu Studio open a project that we rewrote, with its settings and no warning? | Change how packages are rewritten |
| S3 | M0 | Does Manifold 4.0 handle our worst shapes, and tell us where each triangle came from? | Use 3.x |
| S4 | M1 | How much time does the worker add to opening a large file? | Keep workers waiting; adjust PE2 |
| S5 | M3 | Is hollowing with a distance field exact enough and fast enough? **Yes,** see below | Offer it with a stated precision |
| S6 | M3 | Can crossing surfaces inside one shell be resolved exactly, or only by wrapping? **Exactly, if two parts of it pass through each other.** Not folds, see below | Offer wrapping for those, and say that detail is lost |
| S7 | M3 | How close are the memory estimates for Manifold and wrapping to what is measured? | Larger margin, or run those steps in the worker |
| S8 | M1 | Can a trackpad and a mouse wheel be told apart on all three platforms? | Rely on the "Scrolling means" setting |
| S9 | M7 | Do real files from Cryengine Converter and a real `.p4k` match what [`game-assets.md`](game-assets.md) says, and do they hold the places where parts are attached (AI15)? | Change the plan before building. Import only glTF |
| S10 | M7 | How deep can painting split a triangle, and how many painted triangles stay usable in Bambu Studio? | Add triangles to the mesh instead, with a lower limit |
| S11 | M3 | Can an endless grid with labels stay free of flicker from 1 mm to 1 km, on each graphics API? **Yes with OpenGL:** over 80 zoom steps, lines always cover about 3 % of the view, and never change by 1 % of it from one step to the next. The builds test it on the other systems | Draw a large grid that moves with the view |
| S12 | M4 | How well can flat faces, round holes and cylinders be recognized in meshes, also in rough ones? DT3, DT5, DT8 and BO10 need it. **Well, up to 0.01 mm of roughness,** see below | Let the user mark the edge of the hole |
| S13 | M6 | Can edges of a mesh be rounded well enough without exact surfaces? **Yes,** see below | Offer bevels only, or only on primitives and STEP models |
| S14 | M4 | Can openings of different shapes be bridged without surfaces that cross each other? BO13 needs it. **Yes, with two ways of doing it,** see below | Join only those that are alike, and fill the others with the repair tools |
| S15 | M6.5 | Can text be laid on a rough, curved mesh with letters that keep their size, and stay solid? ME8 needs it | Project it straight onto the surface, which stretches letters on steep places |
| S16 | M6.5 | Does Bambu Studio open a project that also holds 3MF textures, without a warning and without losing painting? CO8 needs it | Keep the image in a package part of our own |
| S17 | M6.5 | Do outlines and sharp edges of ordinary STL files give a clean drawing, with hidden lines, in a few seconds? DW2 needs it | Draw hidden lines only for small models |
| S18 | M5 | Can an open surface get an even thickness without crossing itself? AR22 needs it. **Yes for smooth surfaces and scans with little noise, often not for scans that fold onto themselves,** see below | Allow less thickness there, and show where |
| S19 | M5 | Can a selected area be rebuilt and joined to the rest without a gap (AR23)? **Yes**, at 58 of 59 places chosen by chance. Wrap the area with a margin around it, keep only the side that continues the rest, and close the narrow seam with new triangles | Say where it doesn't fit, and offer remeshing, or deleting the area and filling the hole |
| S20 | M7.5 | Which touches does Qt pass on when they happen over the viewport, on Windows tablets and Linux? | Read them from the system, as for trackpads (S8) |
| S21 | M6 | What do OrcaSlicer, PrusaSlicer and Cura do with our projects, plain 3MF files and STL files, and with a second file while they are open? IO12 needs it. **OrcaSlicer takes projects, the others need plain files**, see below | Send an STL |
| S22 | M10 | Does AI name the right place if it gets pictures with numbered areas? Try 30 questions such as "the left ear" on ten models. AI4 needs it | Let the user point first, and AI only widen or narrow that |
| S24 | M7 | How long does a thumbnail of a typical `.p4k` model take, and how much space do 10,000 need? GA10 needs it | Smaller ones, or only for models that were opened |
| S25 | M10 | Does AI find the right model in an archive by paths and sheets of thumbnails? Try 20 requests | Descriptions made beforehand for chosen folders |
| S23 | M9 | How large can a mesh be so that a stroke with changing triangles stays smooth? SU5 needs it | Make the area finer before the stroke |

### Results

**S5: yes.** A trial made the inside of a 2 mm wall from a distance field that was only calculated near
that wall. On the build computer (Linux, 4 processor cores):

| Shape | Grid | Wall too thick or thin by | Time |
|---|---|---|---|
| Box, 60 mm | 0.5 mm | Volume right to 0.01 % | 0.4 s |
| Bumpy sphere, 150 mm, 99,000 triangles | 1 mm | 0.05 mm, and 0.22 mm in sharp creases | 3.5 s |
| The same | 0.5 mm | 0.02 mm, and 0.1 mm in sharp creases | 11 s |
| The same with 998,000 triangles | 0.5 mm | 0.02 mm, and 0.1 mm in sharp creases | 25 s |

- Every corner of the new surface can be moved to the exact distance, so errors are only between them.
- The trial also made an outer surface that isn't needed, so the real one should be faster.
- It makes millions of triangles. Manifold took up to 20 s more to bring them down to about 150,000. Try
  meshoptimizer for that.

**S6: partly.** One shell that crosses itself was cut into boxes around each crossing. In such a box, two
arms that pass through each other are separate pieces, which Manifold unites exactly.

| Shape | Result |
|---|---|
| Tube that passes through itself, 960,000 triangles | Right volume, solid, no crossings left, 4 s |
| Tube bent so tightly that it folds into itself | Crossings left at the folds |
| Dent pushed out through the other side; bump that leans over into its base | Wrong |

The first step of M5 cuts the whole surface along its crossings instead, without boxes. That gets all of these
right. Of 60 crumpled balls all became solid, and 7 kept one to three tiny crossings at very sharp creases.

Whether it worked is easy to see: no crossings are left. Wrapping is there for the rest.

**S7: close enough, on the high side.** Repairing 2.5 million triangles was estimated at 2.9 GB and
really took 1.2 GB. Manifold needed about 470 bytes for each triangle, and 600 are assumed. Wrapping
takes about 0.5 to 1.6 GB for each million squares of its grid, and 1.7 to 1.9 GB are assumed. The first
real file, a helmet of 4.5 million triangles, took over 6 minutes and 5.9 GB at first, because of 5,900 specks that cross each other. Without the specks it takes 40 s and
0.7 GB.

**S13: yes.** A ball is rolled along each edge until it touches both sides, and bars with that shape are cut off or
added. Tried with all edges at once, at 0.3, 1 and 2.5 mm, on boxes, steps, wedges, pyramids, cones, rods with 12 to 256
sides, a plate with a hole, two holes that cross, and a pin on a rod. All stayed closed, also when they were turned and
when every corner was off by 0.0001 mm, as in files with few digits. Off by 0.0005 mm, the shapes with crossing holes and
steps don't work any more, and the app says so. Roundings are at most 0.005 mm away from a true circle, except above a radius
of 35 mm or so, where 48 pieces make the arc. 120,000 edges take 7 seconds.

**S18: yes, except for folded scans.** Merging corners wasn't needed. Each corner behind the surface first finds
its own way, and those that would fold are spread out with their neighbors, in an area that grows until it
is enough. What is still too near comes closer to the old surface.

| Surface | Result |
|---|---|
| Bowls, half pipes, open boxes, waves, spirals, a spike, folds and sheets near each other | Solid, no crossings, every old triangle kept |
| Scan of a bowl with 79,600 triangles and bumps of 0.05 to 0.2 mm, 2 mm thick | The same. Up to 81 triangles had less room. 9 to 17 s |
| 12 pieces of 20 mm from a real scan, cutting allowed | 9 or 10 became solid. The others were refused with the places |
| Large pieces of that scan, with 35,000 to 67,000 triangles | Refused with the places |

In the last ones, hundreds of triangles lie less than 0.01 mm from what is behind them. The distance field wasn't
tried, as it can't keep the old surface exactly. **Rebuild** already works that way.

**S14: yes, with two ways of doing it.** A trial joined pairs of openings, and looked for crossings in
the result:

| Way | Shapes such as round, square, star, L and U | Random jagged outlines, flat or wavy | The same with every corner up or down at random |
|---|---|---|---|
| **Band:** triangles from one edge to the other, with the smallest area | 483 of 486 | 900 of 900 | 572 of 600 |
| **Step:** both edges are carried straight on to a plane between them, and merged there | 486 of 486 | 900 of 900 | 600 of 600 |

- So join with a band first, since it changes nothing of the objects and has no ledge. Look for crossings,
  and use the step if there are any.
- The step needs a plane that lies between the two edges, and outlines that don't cross themselves when
  seen along the way. The trial only had such openings.
- Openings that touch exactly in one plane need the step, because a band would fold flat.
- A band between two edges of 1,000 corners takes 0.2 s, and 2 s with 3,000 (`core/geometry/bridge.h`).

**S8: yes, but not with Qt alone.** On macOS and Linux, Qt says which device it was. On Windows it
reports a trackpad as a wheel (seen on a real one), so the app reads the message from Windows. On that
computer, two fingers, Shift with two fingers, and pinching then all worked.

**S1: yes.** On a Windows computer with Intel integrated graphics, a sphere of 4,999,696 triangles
turned at 95.5 frames per second at 2,200 × 1,334 pixels, and the slowest 1% of frames took 14.3 ms.
PE4 asks for 30. This was one object in one color, so measure again when there are many objects,
painting and highlighted edges. To repeat it, run the release build with
`mulciber --benchmark 5000000`.

**S4: almost none.** On the build computer (Linux), reading 998,000 triangles through the worker took
0.12 s from a binary STL file of 50 MB, and 0.44 s from an OBJ file of 39 MB. PE2 allows 2 s until it
is shown. Not measured on Windows yet.

**Opening, on the same computer,** which has no graphics card: 0.6 s until the STL file was visible,
and 9.3 s for a 3MF file with 5 million triangles, of which reading took 4.0 s. PE3 allows 10 s. The
log has these times for every file, as "shown … ms after it was chosen".

**Opening 10 million triangles, on the same computer (PE7):**

| File | Until visible | Most memory used |
|---|---|---|
| STL, 500 MB | 8.9 s | 3.4 GB |
| 3MF, 132 MB | 17.8 s | 3.4 GB |
| Painted project, 166 MB | 18.1 s | 3.9 GB |

This includes what a graphics card would hold. About 2.6 to 3.1 GB stay in use afterwards.

**Opening, on the Windows computer from S1:**

| File | Triangles | Until visible |
|---|---|---|
| 3MF, 92 MB | 5,263,298 | 5.63 s (PE3 allows 10 s) |
| 3MF, 12 MB | 706,988 | 0.84 s |
| STL, 12.6 MB | 252,210 | 0.13 s, then 0.06 s |
| OBJ, 4.9 MB | | 0.15 s to read, then 0.07 s |

The first STL and OBJ files ever opened took 3.1 s and 4.4 s. Perhaps Windows was checking the new,
unsigned programs, which signing may help with (Q6). This was not proven. The large model turned
smoothly, also with edges and in X-ray.


**S2: yes.** A small tool, since replaced by `edit_project` (in `tools/`), moved one object in a sample project that comes with
Bambu Studio, and copied every other part as it is. Bambu Studio opened the copy without a warning,
and the print settings appeared to be there. The sample has no painting and only small meshes, so
the test set for BA3 and BA4 must include larger, painted projects.

**S12: yes, for files, but not for rough scans.** The trial clicked on every wall and face of a plate with
holes and pins with radii from 1.5 to 10 mm. Part of the walls and faces that were found:

| Mesh | Round | Flat |
|---|---|---|
| Exact, 12 to 360 sides | 100 % | 100 % |
| Coordinates rounded to 0.01 or 0.05 mm | 100 % | 100 % |
| 32,000 triangles, each corner off by up to 0.01 mm | 100 % | 100 % |
| The same, off by up to 0.02 mm | 85 % | 100 % |
| The same, off by up to 0.05 mm | 0 % | None whole |

- Before the trial, no hole was found once coordinates were rounded to 0.01 mm, which many programs do.
- Axes were right to 0.01 mm and 0.1°. So the result of placing is as exact as the file.
- Finding what is under the pointer took up to 0.15 s with 32,000 rough triangles, and under 0.01 s with
  exact ones. It is only done when the pointer rests. If rough scans turn out to matter, it should move to
  another thread.

**S21: OrcaSlicer takes projects, the others get plain files.** Tried on Linux with OrcaSlicer 2.5.5, PrusaSlicer
2.9.8 and UltiMaker Cura 5.14.1:

| | Our project | Plain 3MF | STL | A second file |
|---|---|---|---|---|
| OrcaSlicer | Opens with printer, filaments and settings. One note about a setting with another name | Not tried | Not tried | A second window |
| PrusaSlicer | Loads, but **a hole becomes a solid body** | Keeps its objects, in the middle | Loads | A second program |
| Cura | Opens | Opens at the edge of the plate, partly outside | Opens in the middle | A second program |

- So PrusaSlicer starts with the plain 3MF and Cura with the STL, and both get a model with its holes cut.
- Cura opens nothing at all until a printer is set up in it. It looks as if it refused the file.
- PrusaSlicer was only tried from its command line, as its window couldn't draw here.

**S3: yes, use 4.0.0.** Measured on Linux with 4 processor cores, without oneTBB:

| | 3.5.5 | 4.0.0 |
|---|---|---|
| Subtract a sphere from another, 100,000 triangles each (PE5 allows 1 second) | 0.26 s | 0.26 s |
| Triangles left after subtracting a copy moved by 0.000001 mm (ideally none) | 17,104 | 1,122 |
| Merge six spheres of 2 million triangles each | 16 s | 19 s |
| Time to stop that merge when canceled, one try | 0.9 s | 2.0 s |

- Both stayed solid for faces that lie on each other, nearly identical spheres, long chains of cuts
  and very thin sheets. `tests/core/boolean_test.cc` keeps checking 4.0.0.
- Every new triangle names the triangle it came from, and the tests check that it lies in the same
  plane.
- Progress stayed at 0 for the first 0.3 seconds of the large merge. What it shows later wasn't
  looked at, so check this before building the progress bar for AR13.

## Risks

| Risk | Likely | Harm | Answer |
|---|---|---|---|
| Bambu Studio changes its format | High | High | Keep what we don't know. Test each new version. BA10 |
| We damage a project without noticing | Medium | High | BA3 and BA4 tests, save report, recovery copy, old file never overwritten in place |
| Changes in Qt's `QRhi` | Medium | Medium | All of it in `src/render/`; fixed Qt version |
| Repair of bad meshes is never finished | High | Medium | Fixed scope (RE1–RE3, AR1–AR19); say clearly when it fails; wrapping as the last resort |
| Mesh operations grow into each other | Medium | Medium | MO1–MO8 checked by the workflow, not only by review |
| Too much for a small project | High | High | Each milestone is useful alone. M4 to M7 can swap or shrink. M4 has two parts, which can be released one after the other. The three parts of M6.5 don't need each other. M7 could also follow 1.0, since plugins can be released on their own |
| Python makes the package large | Certain | Low | Measured: 22 MB more for Windows, 30 MB for Linux. That is fine for one download |
| Fixing the plugin interface too early | Medium | Medium | Version 0 until M8; our own plugins use it from M1 |
| A game update changes the `.p4k` or model format | High | Medium | A plugin can be updated without the app. Files from Cryengine Converter are the other way in |
| Baking makes more triangles than Bambu Studio can handle | Medium | Medium | A limit, and painting inside triangles first (BK3). S10 finds a good limit |
| The key that signs updates is lost or stolen | Low | High | Keep it offline with a backup. Build a second public key into the app, for replacing the first |

## Open questions

| | Question | Needed by | Suggested |
|---|---|---|---|
| Q2 | Is "Mulciber" free to use as a name? | M2 | Seems so. On 26 December 2026, a web search found no software or 3D printing product with the name, and it was free on PyPI and npm. The one trademark found is American, for car accessories (serial number 99492367). This was not a legal search: the registers of trademarks themselves were not searched |
| Q3 | Which is the oldest Bambu Studio to support? BA1 says 1.9, which is a guess | M1 | Choose when making the test set |
| Q4 | What exactly did 3D Builder do in the rows marked "Recalled"? | M4 | Look at an installed copy, if you still have one |
| Q5 | Are the performance targets right? | M1 | Measure, then fix them |
| Q6 | How will Windows releases be signed? It costs money or needs an application | M2 | Preview without, with a note; decide before M8 |
| Q8 | Which other slicers matter? | M6 | Answered: any can be chosen (IO9). OrcaSlicer, PrusaSlicer and Cura get a short test, and Bambu Studio a deep one |
| Q12 | How long does Meshy keep what is sent, who may use the results, and may a plugin like ours use its service? | M10 | Read the terms first. Its manual couldn't be opened while planning |
| Q13 | Should Mulciber calculate strength itself (finite elements)? | M10 | Start with thin places, layer direction and leverage, which can be explained. Decide after seeing what that misses |
| Q10 | Should design mode have its own arrangement, so that a model can be put together there while its parts lie flat on the plates? | M3 | One arrangement for now, as PV1 says. Bambu Studio keeps a second one for its assembly view, which could be used for this later |
| Q9 | Do Star Citizen's terms allow reading its `.p4k` files and printing its models, and should the `p4k` plugin come with the app? | M7 | Read the terms first. Make it a separate download, so that the app itself doesn't depend on the answer |
| Q11 | Which commands should simple mode show? The owner decides, from a list that is made then. Certain so far: inserting shapes, merging, subtracting and intersecting, and a few ways to look at the model | M7.5 | A short list, tried by a new user |
