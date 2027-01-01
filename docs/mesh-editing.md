# Mesh editing mode

The normal tools work on whole objects and always give a solid. Mesh editing mode is for when that
isn't enough: a scan with loose fragments, a broken download, one bad corner. It works on the
triangles of one part at a time.

It is modeled on the repair features of Autodesk Netfabb. Autodesk's help pages describe its
stitching, hole closing, removal of double, degenerate and self-intersecting triangles, surface
wrapping, shell list and repair scripts. The rest of this design is our own.

Requirements: AE (editing), AR (advanced repair) and MO (modules) in
[`requirements.md`](requirements.md#mesh-editing-mode).

## The mode

| | Normal tools | Mesh editing mode |
|---|---|---|
| Works on | Objects and parts | Shells, triangles, edges and vertices of one part |
| Result | Always a solid (BO2) | May be broken between steps |
| Where | Modify tab | **Edit Mesh** on that tab |

- **Entering:** the selected part is used, or if there is no single one, the part that is clicked next. Other
  objects are dimmed, and clicks go through them. If the part has copies, the app asks whether to change all
  of them or make this one separate. A primitive or text becomes a plain mesh at the first change,
  and the app says so first. A double click doesn't start the mode, since that happens by accident.
- **During:** each action is one undo step. A panel counts faults and updates after each action.
  Faults are shown, but never block the next action.
- **Leaving:** with **Done**, Ctrl+Enter, or Escape while nothing is selected. If the mesh was changed, the
  part is checked. If it isn't a solid, the choices are **Repair**, **Keep as it
  is** (marked as faulty, as in RE2) and **Go back to editing**. Undo still works, step by step,
  afterwards. The mode also ends, without a question, when another tool is started or an object is selected or
  inserted.

**So far** there are the mode, selecting, the list of shells with the faults,
extracting, and changing the mesh: moving, turning, scaling, extruding, lining up, merging, adding faces,
dividing, simplifying, smoothing and `delete`. Then [stepping through the faults and repairing
them](#stepping-through-faults) one by one or all together, rebuilding, and giving thickness.

## Selecting

Four kinds, switched with the keys 1 to 4 while in the mode: vertex, edge, triangle, shell.

| Way | Selects |
|---|---|
| Click, Ctrl+click, box, lasso | What is under the pointer, or completely inside the box or the line. **Hidden Too** includes what is behind. **Keep Adding** keeps what was selected before |
| Brush | Everything that a circle touches on its way over the surface, also if only partly. It adds to the selection, or takes away from it. **Hidden Too** works as with a box |
| Flat region, smooth region | Neighbors up to a chosen angle |
| Connected | The whole shell |
| Edge loop | The outline of a hole, or a sharp edge (over 30°) up to the next corner |
| Grow, shrink, invert | From the current selection |
| By fault | One [place](#stepping-through-faults) at a time, or all of one kind |
| By size | Shells whose width, depth and height are all under a chosen size. Triangles whose sides are all shorter than a length, or that have a longer one |
| Convert | From one kind to another, such as triangles to their vertices |

Going to a larger kind keeps only what is completely selected, so two corners make an edge and three a
triangle. A shell is selected if any of it is. Vertices at the same place count as one.

**The lasso** is a free line that is drawn with the same drag as the box. Its end is connected to its start. What
it goes around twice is inside too. An edge or a triangle counts only if the line doesn't cross it, so nothing is
taken between the legs of a U.

**Names:** a selection can be saved under a name until the mode is left. It follows the changes: what was moved,
divided or smoothed still belongs to it, and what was deleted is gone from it. New faces, such as those that fill
a hole, don't belong to it. After undoing it is what it was before. If a change doesn't say where its triangles
come from, as with extracting, only what is still in the same place is found again.

**What a box sees** is found by drawing the part into a small picture of distances, without the graphics
card. Something hidden by less than about a thousandth of the box may be taken as well. With a million
triangles, each way of selecting takes at most about 0.1 s (PE8), and looking at the mesh on entering takes 0.15 s.

**The brush** draws the same small picture once for each view, at the start of a sweep, and keeps it for the
next ones from there. With a million triangles that takes about 0.1 s, and each movement afterwards less than
0.01 s. So the pointer is followed at once, and a quick sweep leaves no gaps. What is selected is
drawn less often if there is much of it.

**Undo** takes back selecting too: a click, a box, a sweep or a command is one step each. These steps come
before those of the document, and end when the mesh changes, as its triangles are others then. The selection
that belonged to the mesh before still comes back when the change is undone.

## Operations

Each row is one module (see below). **On** says what it accepts; "part" means everything.

| Module | Does | On | Needs |
|---|---|---|---|
| `extrude` | Pulls out or pushes in, in any direction, with new sides | Triangles, edges, vertices | AE14 |
| `move_vertices` | Moves, rotates or scales vertices by handles or numbers, with optional soft falloff. Also flattens them, or lines them up | Any | AE6, AE7 |
| `merge_vertices` | Joins vertices in their middle: all, or those within a distance | Any | AE7 |
| `delete` | Removes triangles, or vertices with their triangles | Any | AE7 |
| `add_faces` | Fills an outline, or builds a bridge between two | Vertices, edges, triangles | AE7 |
| `subdivide` | Divides triangles or edges, without moving the surface | Triangles, edges, part | AE7 |
| `simplify` | Fewer triangles, to a count or a largest change in shape | Triangles, part | AE8, ME1 |
| `smooth` | Moves vertices to even out the surface | Any, part | AE9, ME2 |
| `remesh` | Even triangles of a chosen size, close to the old surface | Triangles, part | AE10 |
| `stitch` | Joins open edges that nearly touch | Edges, part | AR2 |
| `fill_holes` | Closes holes: flat, curved to match, or simple | Edges, part | AR3 |
| `fix_facing` | Turns triangles so that all face out | Triangles, shells, part | AR4 |
| `remove_faulty` | Removes double and zero-area triangles | Triangles, part | AR5 |
| `split_shared` | Separates edges and vertices shared by too many triangles | Part | AR6 |
| `resolve_intersections` | Cuts surfaces where they cross, and removes the inside | Shells, part | AR7 |
| `remove_shells` | Removes small, hidden or inside-out shells. So far only specks | Shells, part | AR8 |
| `wrap` | Builds a new closed skin around everything, or a new surface for an area | Triangles, shells, part | AR9, AR23 |
| `thicken` | Gives an open surface a thickness, which closes it | Shells, part | AR20 to AR22 |

**Edges of a partial edit:** `simplify`, `smooth` and `remesh` must leave the outline of the
selection where it is, so the changed area still joins the rest. Smooth can fade its strength near
the outline.

**Remesh** makes triangles of one size, for an area or for everything. That suits surfaces with needles, or with
far more triangles than they need. It repeats four steps: dividing long edges, joining short ones, turning edges
so that about six triangles meet at each corner, and moving corners to the middle of their neighbors on the old
surface.

- Long edges of the outline are divided too, and with them the triangles outside. Those keep their shape.
- What is much finer than the new triangles is thinned out first. The corners that stand out most stay.
- **Keep sharp edges** keeps those over 35° that are at least three edge lengths long. In a rough scan nearly
  every bump is that sharp, so it should be off there.
- Lines between colors stay as they are, with the triangles beside them.
- It doesn't repair: open edges, crossings and edges shared by too many triangles stay. Where a surface is
  crumpled into itself, it can't become even. That is what [rebuilding an area](#rebuilding-an-area) is for.

| Tried with | Edge length | Triangles | Time | Largest move |
|---|---|---|---|---|
| Ball of 40 mm | 1 mm | 358,800 to 11,320 | 1.2 s | 0.02 mm |
| The same with bumps of 0.1 mm, sharp edges off | 1 mm | 358,800 to 11,344 | 1.2 s | 0.18 mm |
| Machined part | 0.5 mm | 224 to 154,390 | 2.7 s | 0.05 mm |

## The list of shells

It takes the place of the object list, with the largest shell first. Each row has the size, the volume if the
shell is closed, and what is special or wrong: a cavity, inside another shell, holes, edges shared by too many
triangles, faces that face opposite ways, double faces, or inside out. Below are the faults of the whole mesh.

- A click selects a shell, and pointing at one shows it in the view. A double click moves the view there.
- Below the list, all shells of one kind can be selected at once: those **smaller than** a chosen size, such as
  the fragments of a scan, those **hidden inside others**, **cavities**, and those that are **inside out**.
  Delete then removes them. So what goes is seen before, and a cavity only goes if it was asked for (AR8).
- A shell ends where an edge is shared by more than two triangles. Solids that only touch at an edge are
  separate shells without a fault.

## Stepping through faults

The list of faults has a row for each kind, with its count. A click on a row, **Next** (N) or **Previous**
(Shift+N) selects a fault and moves the view there. If it could only be seen from behind, the view turns too.
After the last one comes the first. **Select All of This Kind** takes every place of the kind together, so that
they can be repaired or looked at in one step.

- Faults of a kind that touch each other are one place. A strip of a hundred flipped triangles is one step.
- A hole selects its edges, a shell that is inside out itself, and the others their triangles or edges.
- Selecting a fault is like any other selecting, so all tools can be used on it, and Undo goes back.

Below the list are the repairs for the chosen kind. All are also in **Modify → While Editing a Mesh → Repair**:

| Repair | Does | Choices |
|---|---|---|
| **Stitch Open Edges** | Joins open edges that nearly touch | Distance |
| **Fill Holes** | Closes holes | Flat; to a point in the middle; or curved, as the surface around it. Longest outline of a hole that is filled |
| **Turn Faces Over** | Turns the selected triangles over. Without a selection, finds those that face the wrong way | |
| **Remove Double and Flat Faces** | Removes double and zero-area triangles | |
| **Separate Shared Edges** | Separates edges shared by too many triangles, always in the whole part | Remove walls inside |
| **Resolve Crossings** | Cuts closed shells where they cross each other or themselves, and keeps only the outside, always in the whole part | |
| **Rebuild Surface** | Builds a new surface for the [selected area](#rebuilding-an-area), or a closed one around the whole part, for what can't be repaired otherwise | Precision; close gaps up to a width |
| **Thicken Surface** | [Gives a surface without a back](#giving-thickness) a second side. Takes whole shells | Thickness; direction; other side; cut the surface where there is no room |

- They work on the selection, or on the whole part if nothing is selected. The bar says which.
- They show the result before it is applied, as the other tools do. Then what was repaired is selected.
- If there is nothing to repair, the bar says so.
- Corners in the same place are joined first, unless the mesh is closed as it is.

**Curved filling:** first the hole is closed flat. Then the new surface is divided until its triangles are about
as large as those around it, with at most 4,000 new vertices. Then these are moved so that the surface bends as
evenly as possible and goes on in the direction of what is around it. A hole in a ball gets a dome again. For
half a ball, whose edge has no more than a rim to go by, the dome becomes flatter than the ball was.

**Crossings within one shell:** where a bar passes through itself, the part inside counts twice, and a dent that
comes out at the other side is solid nowhere. The surface is cut along all crossings, and only the pieces with
the outside in front of them stay. Triangles that aren't cut stay as they are, and pieces keep their colors. If a
surface is crumpled so sharply that a few tiny crossings are left, wrapping helps. Shells with holes can't be
resolved, since they have no inside. Fill the holes first.

**Wrapping:** a skin is laid around everything at a small distance, whatever faults there are. What is hidden
inside of it goes. Then it shrinks onto the old surface.

- The result is always a closed solid. It takes the colors of what it is nearest to.
- **Precision** is about the size of the smallest detail that stays. At 0 it is a 200th of the size of the part.
  Flat areas and edges stay sharper than that. Edges that go inward get back their sharp line, up to about 1.5
  times the precision deep.
- Grooves narrower than about the precision can't be followed. Their sides come out rough.
- Where the skin folds over itself, it is evened out. In narrow places, a few tiny crossings can be left.
- **Close gaps up to:** the skin doesn't go through openings that are narrower. Up to twice the precision may be
  closed at any setting, and at 0 only what is smaller than the precision. The inside behind a wider opening
  gets a skin as well, so an open shell becomes one with a thin wall, as thick as the precision.
- A space inside a solid stays if the old surface faces it.
- Half the precision takes about four times the memory, and longer. The app asks first if the memory may not be
  enough, and the bar says beforehand if it will take long. The finest one that is possible depends on the area
  of the part, and is far below what most computers can do: about 0.13 mm for a helmet of 30 cm.
- **Precision** and **Close gaps up to** are in the bar beside **Rebuild**. The precision there is the one that
  will be used, so a finer one than possible goes back to the finest. **Rebuild Again** starts from the shape
  before the last rebuild, so trying several values doesn't add up their losses.

Measured on four cores, without other work:

| Part | Precision | Time | Memory | 99% of the surface is within |
|---|---|---|---|---|
| Block of 10 cm with a slot | 0.5 mm, chosen by itself | 6 to 13 s | 0.6 GB | 0.02 mm |
| Scanned helmet of 30 cm, 4.5 million triangles | 1.4 mm, chosen by itself | 75 s | 1.6 GB | 0.8 mm |
| The same | 1 mm | 8 min | 4.5 GB | 0.34 mm |
| The same | 0.7 mm | 26 min | 8.4 GB | 0.28 mm |

**When to wrap:** only if the object isn't closed after a repair. A closed surface that still crosses itself in
places can most likely be printed as it is, with all of its detail, so the bar says that beside **Rebuild**.

## Rebuilding an area

Most models have only a few bad places. With triangles or shells selected, **Rebuild Surface** wraps only these.
The rest stays exactly as it is, so it loses no detail, and a much finer precision is possible than for the whole
part.

1. The area is wrapped together with a margin of what is around it, so that the skin is closed.
2. Of the skin, only the side counts that goes on from the front of the rest. If it also reaches the back, as
   through a wide hole, it can't be told what is outside, and nothing is changed.
3. The skin goes back to the old surface, and is cut off three quarters of a step before the outline. A step is
   half the precision.
4. A band of triangles joins it to the outline. Where it crosses something, its new corners are evened out.
5. Every edge is checked. If one doesn't have exactly two triangles, nothing is changed.

- **Precision** at 0 is a 200th of the size of the area, not of the part.
- Triangles smaller than the precision go along with the area if they are in it like an island, or make its
  outline jagged. Pieces of the selection that are too narrow stay as they are. Selecting a place often takes a
  few triangles of what is beside or behind it.
- Holes in the area are closed as when wrapping everything, but the outline must not end at one. Select what is
  around the hole as well.
- If it can't be joined, nothing changes, and the places are marked. **Show Places** moves the view there. Only when
  the whole area is too small for the precision is there no place to show.
- In narrow places, the seam can leave a few tiny crossings.

| Tried with | Precision | Triangles of the area | Time | Largest move |
|---|---|---|---|---|
| The crumpled place around two holes of a scanned helmet, 28 mm wide | 0.5 mm | 695,045 to 6,500 | 8 s | 0.21 mm |
| The same | 0.3 mm | 695,045 to 10,800 | 14 s | 0.16 mm |
| 59 places of a rebuilt helmet, chosen by chance, 20 to 60 mm wide | 0.15 to 2 mm | | 2 to 59 s | the precision |

Of the 59, 58 were joined, all without a fault, and one was refused. 44 of them got at most 50 new crossings, and
the worst 383. A ball of 120 mm around the crumpled place was refused as well: it also took surfaces hidden inside
the helmet, where a skin has no room.

## Extracting

**Extract** (X) makes an object of what is selected, or a part of the same object, in the same place. Colors,
painting and settings go along. It isn't a module, since a module gives one mesh and this gives several, some of
them in other objects. It only uses `fill_holes`.

| Choice | Meaning |
|---|---|
| New object or new part | An object can be moved by itself. If the old one has copies, so does the new one |
| One for each separate piece | Up to 1,000 |
| Leave the original in place | Makes a copy. Needed if everything is selected |
| Close the openings that this makes | On both sides, with the same surface, so that both fit together. Holes from before stay open |

A new object that still touches the rest can't be printed beside it: Bambu Studio then reports a conflict. Move
one of them, or make a part.

**Extracting vertices:** a mesh is made of triangles, so a triangle goes along if all three of its
corners are selected. Another choice takes every triangle that touches the selection. If no triangle
qualifies, the app says so and offers that choice. The original can lose what was extracted, or keep
it. Separate groups can become one mesh or one each.

**Moving, rotating and scaling** work as for objects, with the same keys, handles and axes, around the middle
of the selection. A drag is one step for Undo. Typed numbers are shown at once, and used with **Apply**.

- With **Pull along what is around**, the surface near the selection follows, less the further away it is,
  up to the distance given there. Only what hangs together with the selection within that distance
  follows, so the other side of a thin wall stays.
- What was selected stays selected afterwards, and also after Undo.

**Extruding:** the distance and direction are set by dragging an arrow, or in numbers. The result is shown
at once, and used with **Apply**. Until then, nothing else can be selected. **Done** uses it as well.

| Direction | Meaning |
|---|---|
| Normal | The average of the selection, or each point along its own. All around a shell, that makes it thicker |
| Axis | X, Y or Z, of the plate or of the object |
| View | Straight towards or away from the camera |
| Edge | Along an edge that is clicked |
| Free | Any: turn the arrow with its two rings, or type its X, Y and Z |

| Selected | Result |
|---|---|
| Triangles | The area moves, and new sides join its outline to the old surface. A flat area with nothing behind it can keep its original as well (**Make it solid**), which makes a closed solid |
| Edges, or a chain of vertices | A strip of new triangles. Only open edges can join it without a fault, and the app says so |
| Vertices with whole triangles between them | As for triangles |
| One vertex alone | A small face of a chosen size is made around it first, then pulled out |

Pulling can push a surface through another. That counts as a fault as usual, and
`resolve_intersections` fixes it.

**Without handles:** the other tools show their result at once, with their settings in a bar, and use it with
**Apply**. After that they are off again, and what was changed or added is selected. Until then, nothing else
can be selected. **Cancel** or Escape drops the result, and **Done** uses it.

| Tool | Settings | Notes |
|---|---|---|
| **Line Up** | Flat or in a line, each as the vertices are now or along X, Y or Z of the plate or the object | Each vertex goes the shortest way. The plane or line goes through their middle |
| **Merge** (M) | All into one, or those that are near, up to a distance | Triangles that lose a side go. What was closed stays closed |
| **Add Faces** (F) | None | Open edges that follow each other are filled with the smallest surface, up to 1,000 of them. Two outlines, or two rows of edges, get a bridge. Three or four vertices get one or two triangles |
| **Divide** | How often each edge is halved, up to 6 times | Neighbors are divided to match, so no gap opens. Of vertices, the triangles between them are divided, or else the edges |
| **Simplify** | How many percent of the triangles stay, and how far the surface may move | It ends when one of the two is reached. The outline stays, and so do lines between colors |
| **Smooth** | Strength | The outline of selected triangles stays. Of vertices or edges, just these move. For more, use it again |

With **Those that are near**, each vertex takes those within the distance from itself, not from one to the next.
Otherwise a fine mesh would shrink to a point.

With half of a million triangles selected, simplifying takes about 3 s, and the others less than 1 s.

**Hollow shells:** a shell inside another may be a cavity made on purpose. `remove_shells` tells
cavities (facing inwards) from leftover fragments, lists what it will remove, and keeps cavities
unless told otherwise. That comes in M5. Specks are the exception, see [below](#repair-scripts).

## Giving thickness

**Thicken** is for a surface without a back, such as a mask or a shell from a game. It adds a second surface at
the chosen distance and sides along the openings. The old triangles stay as they are. It works on the shells
that have something selected, or on all. Those that are closed are left alone. For whole objects, it is also on the
[Modify tab](ui.md#thickening), with fewer settings.

- At first the thickness goes to the hollow side, where most of the surface bends towards. There the new
  surface is smaller than the old one, so its corners come closer together, and would cross in tight bends.
  They are spread out, and come nearer to the old surface where that isn't enough.
- An arrow shows the direction. **Other side**, an axis, the direction to the user, or any other can be chosen
  instead. With a direction, every place moves the same way.
- Places that end up thinner than chosen are selected, since there wasn't enough room. The bar says how many.
- If it can't be done, nothing changes, and the places are marked: where surfaces touch already, where a surface
  runs along the chosen direction, and a strip that is turned over once and so has only one side. **Show Places**
  moves the view there.
- A surface that crosses itself already is cut there, as otherwise it couldn't become solid.
- **Cut the surface where there is no room** is for rough scans, and off at first. Then the old surface is cut
  where the new one comes through it, and the bar says how many of its triangles that changed. Crossings
  that the surface had before can be left.

**Limits:** smooth surfaces and scans with little noise work well. A scan that folds onto itself often can't
be done, even with cutting. Then try it after a repair, with less thickness, or use **Rebuild**. Another
surface right behind the chosen one, which isn't to get thicker itself, may be crossed if there is no room
before it. A scan with 80,000 triangles took
2 to 18 s.

## Repair scripts

A script is a list of modules with their settings, run in order. The fault counts are shown after
each step. Three are included, and users can copy, change and share them, in **Modify → Repair Scripts**. They
are kept in the [user profile](user-profile.md):

| Script | Steps | Changes the shape |
|---|---|---|
| **Simple** | `stitch`, `remove_faulty`, `fix_facing`, `fill_holes`, `remove_faulty`, `fix_facing` | Hardly |
| **Standard** | `stitch`, `remove_faulty`, `fix_facing`, `split_shared`, `fill_holes`, `remove_faulty`, `split_shared`, `fix_facing`, `remove_shells`, `resolve_intersections` | A little |
| **Rebuild** | `wrap` | Yes. Loses detail finer than the precision |

Some steps come twice. Filling a hole can add a triangle that is already there on the other side, and
only a closed shell has an outside. `resolve_intersections` is last, since it needs closed shells.
Before the first step, corners in the same place are joined, unless the mesh is closed as it is: then
solids that only touch stay separate.

**Specks** are closed shells up to 1 mm in size that are thinner than a thousandth of a millimeter, so
no printer can make them. Merging solids leaves thousands of them in some files. `remove_shells` takes
them out before `resolve_intersections`, and the report says how many. For small models the limits are
lower: 1% of the size of the model, and a hundred-thousandth of it for the thickness. Larger shells
that are as thin stay as they are, and aren't merged.

The one-click Repair of RE3 runs Standard. If the result still has faults, it offers Rebuild. A script can be
run on several objects, and from the [command line](file-formats.md#exporting). A script file names modules
only, and can't contain code (SC4).

- Lengths in a script are those that the user sees. They are converted for objects that are scaled.
- Modules that need a selection, such as `extrude`, can't be steps.
- Each step records the version of its module. If that is another one now, the app and the command line say so.

**Surfaces in many layers:** `resolve_intersections` gives up on a shell with more crossings than triangles,
beyond the first 10,000. Real self-crossings are far below that: our crumpled balls have half as many. A
scanned helmet had 90 for each triangle, all in layers, where nothing could tell the outside from the scraps.
Such a shell stays as it is, and Rebuild is offered.

## Finding meshes that aren't closed

A closed mesh has exactly two triangles on every edge. An edge with one triangle is **open**, and
open edges joined end to end outline a **hole**. An edge with three or more is **shared by too
many**. That is a different fault with a different repair (RE8).

- The check runs in the background when a file is opened, after identical corners are joined, since
  every edge of an STL is open before that. It runs again after each change, only around what
  changed.
- It covers every part, in the normal view too, and doesn't wait to be asked. A file with holes
  opens as usual (RE4).

| Shown | How |
|---|---|
| Hole | A thick, dashed outline on the open edges, drawn over the model so that it can be seen from any side. The part behind is fainter |
| Inside of the hole | The back of the surface seen through it is striped, so an open model never looks solid |
| Tiny or distant hole | A round marker with a number, always the same size on screen. Close ones join into one marker with a count |
| Edge shared by too many | A solid thick line with a different marker |
| Crossing surfaces | A thick line where they cross, in its own color. Surfaces that only touch aren't marked |
| The part | A mark in the object list, and "Not closed: 3 holes" when selected, with **Show** and **Repair** |

Shape and pattern carry the meaning as well as color (U8). With over 1,000 holes, only the largest
are marked one by one, and the list says how many more there are. Highlights can be turned off in
the Check tab; the mark in the list stays.

## While a repair runs

This applies to the one-click repair, scripts and single repair operations.

### What is shown

```
│ Repair “Bracket”                             Step 5 of 9: Filling holes  │
│ ███████████████░░░░░░░░░  62%                                            │
│ Faults left: 16         Memory: 0.8 GB of 4.0 GB                         │
│ [✓] Show on the model                             [Stop Here]  [Cancel]  │
```

Fading, tints, **Follow** and the growing skin of `wrap` below aren't there yet. So far, the triangles being
worked on are outlined during the repair, and those that were changed or added after it.

- On the model, the area being worked on is outlined, and finished areas fade from "fixed" back to
  normal. New triangles are tinted until the repair is done.
- Within a step, the original mesh is shown with marks on it. When a step is finished, its result
  replaces it on screen, so the model is seen getting better. These are previews: the document
  changes only at the end.
- `wrap` has no single area. It shows the new skin growing, as a coarse grid of blocks.
- The view stays where the user put it. **Follow** moves it along with the work, and is off at
  first.
- A repair of less than half a second shows only its result.
- If the document is changed meanwhile, the repair stops and says so.
- Afterwards, the summary says what each step fixed, and **Show** switches between the result, the original and
  both (AR12). With both, the app measures the change: the farthest that any place of one surface is from the
  other. Only triangles that changed are looked at, at places a 200th of the size apart. Walls that were
  removed from the inside of a solid don't count, since they weren't part of its shape. This is only
  done when asked for, and its memory isn't part of the limit.

Operations don't draw. They tell the runner which triangles they are on, and the runner passes this
to the viewport at most 10 times a second and drops the rest. A slow screen therefore can't hold up
the repair (AR19).

### Canceling

| Button | Result |
|---|---|
| **Cancel** (Escape) | Everything is dropped, and the document is exactly as before |
| **Stop Here**, with several steps or objects | Finished steps are kept as one undo step. The unfinished one is dropped, and objects after it stay as they are |

- Operations check for a cancel at least every 100 ms in our own code. Manifold 4.0 has its own way
  to cancel and report progress for its slow functions, but not for all, which is why AR13 allows
  longer there. Those functions must be run in a way that allows it.
- For a library call that can't be interrupted, the app gives up the result at once and shows
  "Finishing in the background". The memory counts as used until it ends.

### Limiting memory

| Setting | Choices | At first |
|---|---|---|
| Limit memory for repairs | Off, or an amount from 256 MB to the size of the computer's memory | Off |
| Warn before using more memory than is free | On or off | On |

A limit can be changed for one run in **Repair Scripts**, and is `--repair-memory` on the command line.

**What it covers:** all memory that a repair needs beyond the open document, including the previews.
Several repairs at once share one limit.

**How it works:**

1. Every operation can estimate its need from the size of the mesh and its settings. The runner asks
   before each step (AR17).
2. Large arrays in our own code are requested from a shared budget. If there isn't enough, the
   request fails, and the operation returns an error.
3. Previews are the first to go: they stop before a repair does.

**Measured (S7):** for two crossing balls of 2.5 million triangles in all, Standard was estimated at
2.9 GB, counted as 1.8 GB, and really took 1.2 GB. For one ball of half the size without crossings,
1.5 GB, 0.3 GB and 0.15 GB. So the warning can come too early, but hardly too late. Very small meshes
with many cuts can need up to 1.3 times the estimate, which is less than a megabyte.

**How exact it is:** in our own code, exact for large arrays, with a few percent for the rest.
Manifold and other libraries take memory directly, and Manifold has no setting to limit it. For
those the limit is an **estimate**, checked before the step, with a safety margin. The setting's
description says "about". A hard limit would need a separate process for repairs; see D19.

**When it isn't enough,** the message is specific: "Wrapping needs about 6 GB, and the limit is 4
GB. Nothing was changed." It offers what applies: raise the limit, repair a selection only, use a
coarser precision, or simplify first. The app never does one of these by itself (AR16).

## Modules

The aim: **changing one operation can't change another.**

### Structure

```
src/core/
├── geometry/          # shared base: Mesh, neighbors, selection, checks, exact tests
└── mesh_ops/
    ├── api/           # MeshOperation, OperationResult, settings, registry
    ├── runner/        # runs an operation: checks, layers, undo, scripts
    ├── smooth/        # one folder and one library target for each module
    ├── stitch/
    └── …
```

```
ui, command line → runner → api → geometry
                    each module → api → geometry
```

Rules (MO1–MO8):

1. A module links only `api`, `geometry` and the outside libraries it needs, such as meshoptimizer,
   which it uses privately. **No module includes, links or calls another.**
2. Modules are combined only in a script, or by the runner. An operation that seems to need another
   is either a script, or needs a shared piece in `geometry`.
3. A module gets a mesh that it can't change, a selection and settings. It returns a result, and has
   no other effect: no document, no UI, no globals, no saved state.
4. A module describes itself: ID, version, name, what it accepts and its settings. The UI and the
   scripts are built from that, so adding a module changes no UI code.
5. One list in CMake, `MULCIBER_MESH_OPERATIONS`, says which modules are built. Leaving any one out
   must still build and pass. A script that names a missing module says so and doesn't start.

```cpp
class MeshOperation {
 public:
  virtual const OperationInfo& info() const = 0;  // ID, version, name and settings.
  // Thread-safe. Doesn't throw. Changes nothing that it is given.
  std::variant<OperationResult, OperationError> Run(const Mesh& mesh,
                                                    const MeshSelection& selection,
                                                    const OperationSettings& settings,
                                                    OperationContext& context) const;
  // Bytes needed beyond the input. May be too high, but should not be too low.
  virtual std::uint64_t EstimateMemory(const Mesh& mesh,
                                       const OperationSettings& settings) const = 0;
  // The settings that it really uses for a mesh, such as a length that fits its size.
  virtual OperationSettings Adjusted(const Mesh& mesh, const OperationSettings& settings) const;

 protected:
  virtual OperationResult DoRun(/* the same */) const = 0;  // May throw. Run() catches it.
};

// Given by the runner. The only way for an operation to reach the outside.
class OperationContext {
 public:
  virtual bool is_canceled() const = 0;
  virtual void ReportProgress(double fraction) = 0;
  virtual void ReportArea(std::span<const std::uint32_t> triangles) = 0;
  virtual void SetLibraryWork(const LibraryWork* work) = 0;  // How to cancel a library.
  MemoryBudget& memory();  // Large arrays come from here, and a request can fail.
  void Check() const;      // Throws if it is canceled. Called often.
};
```

### What a module returns

The new mesh, or none if there was nothing to do; a count of what it did; the farthest that a corner
was moved; and **where each triangle came from**: unchanged, changed or cut from an old triangle, or
new. A new selection comes with the mesh editing mode.

Only the runner uses that to carry over colors, painting, texture coordinates and unknown
attributes, to make the undo step, and to count faults again. So the rules for painting exist once,
and no module knows about Bambu Studio.

### What still connects them

- **`geometry` is shared.** A change there can reach every module. It stays small, changes to it
  need the tests of all modules to pass, and a function used by only one module belongs in that
  module.
- **Scripts depend on results.** A module's version rises when its results change on purpose.
  Scripts record the version they were made with, and the app mentions a difference.

### Tests

| Test | Proves |
|---|---|
| Contract: the same set runs on every module | Input unchanged, origins complete, cancel works in time at random moments, stays within the memory limit, fails cleanly when any request for memory is refused, estimate not too low, same input gives same output, empty and broken input handled |
| Reference results for each module, in `tests/data/operation_results.txt` | A change to one module, or to `geometry`, shows exactly which results moved |
| Build with each module left out | No hidden dependency. The workflow does it with `leave_out_each.py`; the tests of whole repairs are skipped then |
| Check of CMake links and `#include` lines | Rule 1, on every change |

Random damage to the ten primitives is a good source of cases: triangles removed, turned and doubled,
corners shaken, shells that cross. In 17,000 of them, Standard always gave a solid. In about 1 of 100,
a surface still crossed itself, before `resolve_intersections` could resolve that within one shell.

The contract compares results with a small tolerance across platforms, since rounding can differ. For
`wrap`, only volume, area, holes and what was fixed are compared, since the number of triangles differs too.

## Data

- A mesh here may be broken, so it can't be stored in a form that only allows solids. It is a list
  of triangles, with a table of neighbors that allows any number of triangles on an edge.
- Meshes never change ([architecture](architecture.md#document-model)), but copying five million
  triangles for each dragged corner would fill the undo memory. So vertices and triangles are stored
  in blocks, and a new mesh shares every block that didn't change.
- While dragging, the newest place is worked on in the background, and older ones are skipped. The step
  is made on release. With a million triangles, each new result takes about 0.1 s, or 0.25 s if many of
  them are colored. Later, only the moved vertices are sent to the graphics card; now it is the whole part.
