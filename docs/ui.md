# User interface

Familiar to 3D Builder users, without copying its icons or artwork: tabs of large, labeled buttons
above a big viewport, a list on the side, and numbers at the bottom.

## Main window

```
┌──────────────────────────────────────────────────────────────────────────┐
│ File  Edit  Insert  Object  Arrange  Combine  …       (macOS: at the top)│
├──────────────────────────────────────────────────────────────────────────┤
│ Open Save │Insert│Arrange│Combine│Modify│Check│View│ Undo Redo …   ◐ ▤ │
│ [Add Files] [Box] [Cylinder] [Cone] [Sphere] …  [Screw Hole] [Hole]      │
├───────────────────────────────────────────────────────────┬──────────────┤
│                                                           │ Objects      │
│                                                   ┌─────┐ │ ▾ Plate 1    │
│                                                   │ top │ │   ▾ Bracket  │
│                                                   └─────┘ │     body     │
│                      3D viewport                          │     ○ hole   │
│                                                           │   Lid      ⚠ │
│                                                           │ ▸ Plate 2    │
│                                                           ├──────────────┤
│   ┌───────────────────────────────────────────────┐       │ Properties   │
│   │ Move  X 12.00  Y 0.00  Z 0.00 mm   ⤓ Settle   │       │ Diameter 8   │
│   └───────────────────────────────────────────────┘       │ Filament ■ 2 │
├───────────────────────────────────────────────────────────┴──────────────┤
│ 1 object · 42.0 × 18.0 × 6.5 mm · 3.2 cm³ · 12,480 triangles             │
└──────────────────────────────────────────────────────────────────────────┘
```

| Tab | Commands |
|---|---|
| **Insert** | Add files; the ten shapes; text, text on a face; outline; screw hole, hole; copies. SVG drawings come in with add files, see [`file-formats.md`](file-formats.md#svg) |
| **Arrange** | Move, rotate, scale, mirror; settle, lay face, place against, push together, align; snapping, work plane; auto-arrange |
| **Combine** | Merge, join touching; subtract, subtract from all, intersect, cut holes; group, ungroup, separate pieces |
| **Modify** | Split, move face, extrude down, hollow, thicken; simplify, smooth surface, repair, repair scripts, edit mesh |
| **Paint** | Brush, color, select faces. Textures follow in M6 |
| **Check** | Measure, dimensions, section; overhangs, check fit, center of mass, faults |
| **View** | Zoom; shaded, edges, wireframe or X-ray; smooth shading; perspective or orthographic; only the selection; view cube |

**Groups and names** (U16, D64). Each tab has the name of a menu, and some of what is in it. What a command does
to the model decides where it is:

| Menu | What belongs in it |
|---|---|
| **File** | Documents and windows |
| **Edit** | Undoing, the clipboard, selecting, and settings |
| **Insert** | Adds something to the document |
| **Object** | How objects are listed, locked and shown |
| **Arrange** | Where objects are, and how they are turned |
| **Combine** | Several objects become one, or the reverse |
| **Modify** | Changes the shape of an object |
| **Paint** | Changes its colors |
| **Check** | Shows whether it will print and fit. Never changes the model |
| **View** | How the model is seen |
| **Help** | Mulciber itself |

- No menu has more than 17 entries, where a submenu counts as one, and no letter is underlined twice in one.
  Every command is in exactly one menu. A UI test checks all three.
- A command has the same name in its menu and on its tab, which may leave out words such as "on the Plate".
- Only Selection is in the Object menu, but on the View tab, as it is switched on and off like the others there.

**Buttons at the upper right** (U17, U18), also in **View → Show**. Neither is saved:

- **Dark for Now** switches between light and dark in all windows until the app closes, for example to see colors
  on another background while painting. Which one the app starts with is chosen in the settings. Choosing there
  ends it.
- **Object List** hides the list in this window, and shows it again. The view then takes the
  whole width, and what is about the selection is on a card (SE10). Renaming shows the list.

- Every command is in a menu as well, with its shortcut.
- A command that can't be used now is dimmed, and its tooltip says why: "Select two or more objects."
- Open, Save, Undo, Redo, Duplicate and Delete are always there, beside the tabs. In a narrow window, those on
  the right have no names.
- If the window is too narrow for a tab, arrows at both ends scroll it. The smallest size is 960 × 600.

**Several windows** (DO7). Each document has a window of its own:

- **New Window**, **Open in New Window** (one for each chosen file) and **Close Window** are in the File
  menu. The question for files that are dropped on a document has **New Window** too.
- Copied objects can be pasted in any window. They bring their colors, and need nothing from the other
  document afterwards.
- A file is open only once, whatever its format. Opening it again goes to its window.
- A file from the file manager goes to the window if that is empty, or else to a new one.
- The app runs only once (D63). Starting it again opens a new window. Only another copy of the app, or one
  with another profile, runs beside it.
- **Quit** closes all windows, and asks in each that has unsaved changes. Canceling one keeps the rest.
- After a crash, the first window offers all unsaved work. What is recovered while something is open gets a
  new window.
- Settings, such as units and how the model is drawn, are the same in all windows.

**Icons and toggles** (U9, U10):

- Merge, subtract, intersect and split have icons that show two shapes and what is left of them.
- Ways of drawing (shaded, edges, wireframe, X-ray) are in a frame, and one of them is pressed. So
  are perspective and orthographic, and move, rotate and scale. Print preview and design are the
  same, in the corner of the view.
- **Smooth Shading** (VI13) lets bent surfaces look round. Edges that bend by more than 30° stay sharp. Off, as at
  first, each triangle can be seen, which is closer to what is printed. It never changes the model.
- Section, measure, place against, screw hole, snapping, faults and the view cube stay pressed while
  they are on.
- What is on has a frame and a bar below it, so that the color isn't the only sign (U8).
- Every icon is our own drawing (`src/ui/tool_icon.cc`). It is made of lines in the colors of the
  window, so it fits light and dark, and is sharp at every scaling.
- **View → Show → Names in the Toolbar** turns the names off, which makes the toolbar lower. The
  tooltips have them then.

**Tooltips** (U11, U12) say in a sentence what a button does, in the toolbar as well as in bars, dialogs and
the side panel:

- The shortcut that is set now is on a line of its own: "Shortcut: S".
- A dimmed button also says what is needed first. In the bars of tools, that is what the bar says.
- Buttons whose text says it all, such as Close and Cancel, have none.
- **View → Show → Tooltips** turns them off. The names of buttons that show only a picture stay, such as in the
  toolbar without names, the list of objects and the colors.
- Screen readers get the same text as a description, also when tooltips are off.
- `tests/tooltips_test.py` finds buttons without one.


**Simple mode** (U13, U14, in M7.5) hides most of this for people who are new: only shapes, combining and
a few ways to look remain. Which commands exactly is still open (Q11 in the [roadmap](roadmap.md)). It is
the same window with less in it, so what is learned stays right. **Show Everything** is always in sight.

## How a tool works

All tools work alike:

1. Choose the tool. If the selection doesn't fit, the tool says what to select.
2. A bar shows its settings, with sensible values filled in. The viewport shows a preview.
3. **Apply** (Enter) or **Cancel** (Escape). Apply is one undo step.

If a preview takes over 200 ms, the old one stays, with a progress mark. If the tool can't work, the
bar says why, and Apply is dimmed.

**Move, rotate, scale** have no Apply. While something is selected, it has handles, and the bar at the
bottom has numbers. Every drag and every number is one undo step, and Escape cancels a drag.

- Handles have the letters X, Y and Z as well as colors. They are drawn over the model, and always
  have the same size on the screen. The square moves along the plate.
- **Position** is the middle of the selection, except that the height is that of its lowest point. It
  is measured from the front left corner of the plate.
- **Turn by** goes back to 0 after each turn, since turns add up in a way that no three numbers show.
- **Size** is in millimeters or percent, with a box for keeping the proportions.
- Turning and scaling go **around** the middle of the selection, the middle of each object, or a point
  that is clicked on an object or the plate. Moving has no pivot.
- **Along** says which axes are used: the plate's, or the object's own. With the object's, each
  selected object uses its own axes, and the size is measured along those of the first. Position and
  nudging always use the plate's.
- **Lay Face** waits for a click on a face, and turns that object so that the face lies on the plate.
  Escape ends the wait.
- Lengths are shown and typed in millimeters or inches, as chosen in the settings.
- A number is used after Enter, or when the keyboard goes elsewhere. Escape brings the old one back.

**Paste** puts objects where they were, or to the right of that if something is there. What was copied
stays available after another file is opened, but not in other programs. Filaments go by number, as
in Bambu Studio, so a pasted object can get another color.

**Primitives** are inserted where the user looks, in the nearest free place on the plate. While one
is selected, the side panel shows its size, wall and smoothness, which can be changed at any time.
The size is the real one, also after scaling. A number that would give no solid is replaced with the
nearest one that does.

**Booleans** are in the Combine menu and tab. The first object selected is the one that is
kept and cut. The others are the cutters, outlined differently and listed by name in the bar, with a
Swap button (BO3). A choice of "keep the cutters" leaves them in place. The view shows the result.
Apply makes it one undo step; Cancel, Escape, or any other change to the document or the selection
drops it. If there is no result, the bar says why. With **Only make a hole**, the
cutters become holes of the first object instead, which can still be moved.

- The result has the name, the place and the color of the first object. When merging, it is one part.
  When cutting, each part is cut by itself and keeps its color. Parts that nothing touches stay as
  they are.
- Of an object with several copies, only the selected copy changes.
- An object that is not a solid is refused by name. The offer to repair it comes with repairing (BO5).
- Painting stays on what is left. See below.

**Subtract from All** (BO16) takes the selection away from every other object that it overlaps, such as one
bolt from all plates of a stack. Select one or more objects, or a group, then **Combine → Subtract from All**.

- What will be cut is outlined, and named in the bar. **Keep the cutters** leaves the selection in place.
- Objects that only touch it stay as they are. So do hidden and locked ones, and the bar names those that
  would have been cut.
- Of an object with several copies, only those that it overlaps change. Each becomes an object of its own.
- If nothing would be left of an object, or if one isn't a solid, the bar says which. Lock or hide it to leave
  it out, or repair it.
- It is one undo step, and has the same choices for painting as Subtract.

**Holes** (PR5): with one object selected, Insert → Hole adds a shape that will be taken away from it.
The hole is a part of the object, listed below it, and seen through in the color of the cutters.

- It starts in the middle, at most half as wide as the object. A box, cylinder or prism goes through
  from top to bottom, and the others sit in the top side.
- The new hole is selected, so the handles, the numbers and the side panel change only the hole. Later,
  click it in the list, or click the object and then the hole.
- Any part that is chosen in the list can be moved, copied and deleted by itself in the same way. It
  changes in all copies of the object, so not while one of them is locked.
- Copied holes can be pasted into another object. Without a selected object, the shape becomes one.
- **Cut Holes** (Combine menu and side panel) cuts them with a preview, as booleans do. If only one hole is
  selected, the others stay. In a Bambu project, holes that aren't cut are cut by the slicer.
- In other files, only Mulciber finds holes that aren't cut. The app says so before saving, and after
  exporting.

**Split:** a plane with an arrow to move it and two rings to turn it. The bar has its position, two
angles, and what to keep: both sides, the one the arrow points to, or the other. The position is the
distance from the corner of the plate along the arrow, so for a level plane it is the height. Objects
that the plane misses stay as they are.

It shows where the cut will be (BO15): a line around the model where the plane meets it, fainter where it
is behind something, with the cut faces filled in. This follows the plane at once, also while the result
is still being worked out. The side that will be removed is striped and faint. When both are kept, the one
the arrow points to has small dots, and **Pull apart** moves it away in the view only, to look inside.

**Painting** (BO14): the bar of each boolean and of the split has **Keep painting**, and **Inside the cut**
for the new surfaces: as the object, as the cutter with its painting, or one of the filaments. The
preview shows it, and both are remembered. They are only there if they make a difference. When merging,
each surface keeps its color. Without **Keep painting**, the result has the color of the first object.

**Kinds of painting** (CO5): if a project has painting for supports, the seam or fuzzy skin, a box at the
top left of the view chooses which one is shown, and says what its colors mean. Everything that isn't
painted is then gray. This only changes the view, and starts with colors again in the next document that
has no such painting. It can't be edited yet.

**Groups:** a group is one object with several parts, which all stay where they were. It takes the
place of the first selected object. Its parts are listed below it.

- Ungrouping makes an object of each part. Holes and modifiers go with every part that they touch.
- Separating makes an object of each piece that touches no other. A cavity stays with the piece
  around it. The pieces keep their painting. More than 2000 pieces are refused with a message.
- In a Bambu project, an object loses its own print settings when it is grouped with others that
  have some. The app says so before saving. Ungrouping brings them back.

**The object list** shows plates, objects and the parts of groups.

- **Pictures** (SE7): each object and part has one, in its colors and turned as on the plate. They are drawn
  in the background, one at a time, without the graphics card. Until a new one is there, the old one stays.
  Holes and modifiers are only in the picture of an object that has nothing else.
- **Width** (SE8): the edge of the list can be dragged. Below 150 pixels only the pictures are left, with
  names and states as tooltips. With names, it is at least 240 wide, and at most half of the window. A double
  click on the edge goes between pictures only and the usual width. With the keyboard, Tab goes to the edge,
  and the left and right arrows move it. The width is in the profile (`listWidth`).
- With only pictures, the names come back while one is typed.
- **Card** (SE10): faults, and the properties of a shape, a text or a hole, are below a list with names.
  With only pictures or no list, they are on a card over the view, below the view cube, so that selecting
  something never changes the size of the view. If there are only faults, the card is one line at first:
  how many there are, and **Repair**. A click on the line shows them all, and another folds it again. Each
  window remembers that until it closes.
- **Marks** (SE9) are on the pictures, each in its own corner and with its own drawing: a crossed-out eye for
  hidden, a lock for locked, an exclamation mark for needs repair, and a box over the end of a plate for
  outside its plate. With names, the buttons on the right show the first two. The tooltip says all of
  it in words.
- F2 or a double click gives an object or a part another name. Enter keeps it, Escape doesn't.
- Dragging moves an object up or down, as do Alt+Up and Alt+Down. In a Bambu project, this is also
  the order in the file.
- The eye hides an object, and the lock keeps it from being selected, so that nothing changes it.
  Both can be undone. They aren't saved in the file, and don't count as unsaved changes.
- **Show Only Selection** hides everything else until it is chosen again. This isn't an undo
  step. What was hidden before stays hidden after it. New objects are shown.

## Print preview and design

What the Arrange menu has for plates: **Auto-Arrange** (A), **Add Plate**, **Move to Plate**,
**Delete Plate** and **Plate Settings**. A switch at the top of the viewport, the View menu and the key
G choose how the same document is shown.

| | Print preview | Design |
|---|---|---|
| Ground | Plates with their grid, size, name and number | An endless grid that fades with distance |
| Marked | Outside a plate, too high, areas that can't be used | The origin and the axes, with letters and distances |
| Positions from | The front left corner of the plate | The origin |
| New objects go | To a free place on a plate | Where the user looks |
| Own tools | Arrange, add plate, move to plate | Upright grids |

- **Switching** changes nothing in the document, and isn't an undo step. The mode is remembered.
- **Plate Settings** has a list of printers with their sizes, and own ones by name. Also the shape,
  the height, areas where nothing can be printed, the margin, the gap, and whether arranging may add
  plates. Changes take effect at once, and closing the dialog keeps them.
- The size belongs to the document, so changing it is an undo step, and objects stay in the middle.
  **Use for New Documents** makes it the default, also for files that say nothing about plates.
- A Bambu project brings its plate with it. Another size is then only for looking: objects keep their
  distance to the corner, nothing is unsaved, the file keeps the plate of its printer, and the dialog
  says so. One button shows that plate again.
- **How plates look:** a grid with a step, names and numbers, the size, an outline of the height, and
  the color of the lines. Each can be turned off. Labels hide when plates are small on the screen.
- **Plates in the object list:** a click selects everything on a plate, a double click or F2 gives it
  a name, and the bin deletes it. What is on it goes too, in one undo step. A plate with something
  locked on it can't be deleted, and neither can the last one.
- **Arrange** puts the selection or everything on plates. If they don't fit, it adds plates beside and
  below the first ones, as Bambu Studio does. Locked objects stay, and a notice names what fits on no
  plate.
- The object list says how much of each plate is covered, seen from above. With one plate, the status
  bar does. What lies beside a plate doesn't count.
- An object belongs to the plate that is under its middle, also after it was dragged.
- The object list says what is outside its plate, too high, or where the printer can't print. In the
  view, it has a red box while faults are shown.
- **Distances on the axes** use the chosen unit. Their steps are round numbers that follow the zoom,
  such as 1, 5, 10 and 50, or 0.1 and 0.5. In inches, too. They are left out where they would lie on each
  other or under a bar.
- **Below the plate:** in design, objects may also be below the ground. Print preview marks those that
  have nothing above the plate. Of others, a slicer prints what is above it.
- **The bar for moving** says what positions are measured from: "from the plate's corner" or "from the
  origin". Measuring, cutting and splitting use the same.
- **View → Ground → Ground Settings** turns the grid, the upright grids, the axes, their labels and the mark at
  the origin on or off, and sets a fixed step. The origin is the corner or the middle of the first plate,
  or a point that the user clicks, also with **View → Ground → Place Origin**. On an object, a corner near
  the pointer is taken exactly. Such a point lasts until another document is opened.
- **Settle** and **Lay Face** use the ground, which goes through the origin.
- **Arrange → Snap → Snap to Grid** makes dragging go to the lines of the grid: whichever of the two edges and
  the middle is nearest. It works on plates too. The keys go on moving in steps.

## Section and measuring

Both change nothing in the document.

- **Section** (Check menu, C) hides what is on one side of a plane, and fills the cut with stripes. The
  bar has **Front**, **Right**, **Top** and **Other side**, a slider, and numbers for the position and
  how far the plane leans. While nothing is selected, the plane has handles as well.
- What is cut away can't be clicked, but what is behind it can. So a hole inside a part can be measured.
- A mesh that isn't closed has no inside, so its cut stays empty.
- **Measure** (Check menu and tab, M) shows what is under the pointer before it is clicked. The bar
  says what was clicked, with the diameter of a hole, and then the distance: the shortest one, along each
  axis, and between the planes and the angle where there are such.
- For round holes, distances count from the middle of the hole.
- Clicking a third thing starts again. Escape forgets what was clicked, and then closes the tool.
- For the selection, the bar shows size, volume and surface. Objects are counted one by one, so volume
  that two of them share counts twice.

### Dimensions that stay

**Keep** in the bar for measuring (DT16) turns what it shows into a dimension: a line in the view with its length. It is
one step to undo, and is there without the tool too.

- It works between two things, and for one edge (its length) or one hole, pin or circle (its diameter, with ⌀).
- It **follows** what was measured: when an object moves, also while it is dragged, turns or gets another size, or when
  it goes into a group. Between two faces that are parallel it shows the distance between them, with a second line to
  the face if they aren't opposite each other. If they aren't parallel any more, it is from point to point.
- It is **deleted** with its object, and when a change takes away the place that it was at. Undo brings it back.
- It is hidden while one of its objects is hidden, and in mesh editing.
- **Check → Dimensions**, also on the Check tab, shows all of them or none. This is remembered.
- The **✕** at its number removes it. That is there while measuring, so that no click hits it by accident.
- It is saved in the 3MF file, and other programs ignore it. Bambu Studio leaves it out of files that it saves. Copies of
  an object, and files that are added to another one, don't bring their dimensions along.

## Repairing

- **Repair** (Modify menu, Ctrl+Shift+R, or the button above the list of faults) repairs what is
  selected. If nothing is, it repairs everything that has a fault.
- **Fill** beside a hole in that list closes only that one.
- If an object can't be combined since it isn't a solid, the bar offers to repair it.
- While it runs, the bar shows the step, how many faults are left, and the memory in use. The view can be
  turned meanwhile. Escape cancels.
- Then the bar says what each step fixed, and the changed triangles are outlined in green until it is
  closed. **Undo** in it takes the repair back.
- **Stop Here** ends a repair with several steps or objects early, and keeps what is finished. It can be
  chosen once a step has changed something.
- If faults are left, the bar offers **Rebuild**, which puts a new surface around those objects. If they are
  closed, it says that they can most likely be printed as they are, with all detail.
- **Precision** and **Close gaps up to** are beside it, with the memory that these would need, and a warning if
  that is more than is free or will take long. The precision is
  the one that fits the size until another is typed. **Automatic** goes back to it.
- After a rebuild, **Rebuild Again** makes another one from the shape before, with other values. It takes the place
  of the last, so there is still one step to undo.
- **Show** in the bar switches between the result, the original, and both. With both, what is gone is
  see-through, a red line marks where the shape changed most, and the bar says by how much. **Zoom There**
  goes to that place.
- **Repair Scripts** (Modify menu) lists the included scripts and the user's own, with their steps. The
  included ones can be copied, and the copies changed, renamed, deleted, and shared as files. A script runs on
  what is selected or, without a selection, on everything that isn't hidden or locked, with a memory limit
  just for this time.
- Before a repair that may need more memory than is free, or than the limit in the settings, the app
  asks.

More is in [`mesh-editing.md`](mesh-editing.md#while-a-repair-runs).

## Design tools

Planned for M3 (measuring), M4, and M6 (DT1 to DT18). They work like the other tools: choose, click,
see the preview, apply.

| Tool | How it works |
|---|---|
| **Measure** | Click two corners, edges, faces or holes, two points, or two objects. The line stays until the tool is closed. If the two belong to different objects, typing another number moves one of them. The bar names it, and it is marked in the color of an active handle. **Move the Other** swaps them |
| **Place against** | See [below](#placing-objects-against-each-other) |
| **Push together** | See [below](#snapping-and-pushing-together) |
| **Align** | See [below](#aligning) |
| **Screw hole** | See [below](#screw-holes) |
| **Move face** | See [below](#moving-a-face) |
| **Copies** | See [below](#making-copies) |
| **Work plane** | See [below](#work-plane) |
| **Overhangs** | See [below](#overhangs) |
| **Thin walls** | See [below](#thin-walls) |
| **Check fit** | See [below](#checking-fit) |
| **Center of mass** | See [below](#center-of-mass) |
| **Outline** | See [below](#outlines) |
| **Round edges**, **offset**, **thread** (M6) | Choose edges, a part, or a hole, pin or face, and the size |

### Making copies

**Insert → Make Copies**, also on the Insert tab. The view shows the copies at once, and **Apply** adds them as
one undo step. After that, the original and all copies are selected.

- **In rows:** how many along X, Y and Z, and the gaps between them. A negative gap lets them overlap.
- **In a circle:** how many, and over which angle. A click on a round hole or a pin makes them go around its
  axis, and one on a flat face around its middle. Without a click, choose an axis and the radius. The
  original is then at the right of the circle. **Turn along** is off if all should look the same way.
- **Mirrored:** one copy beside the original, with a gap. A click on a flat face mirrors there instead.
- All numbers count the original too. There can be up to 1000.
- Each copy is an object of its own. If a part is selected, such as a hole, its copies stay in the object.
  Then the middle of the object is used for the circle and for mirroring.
- Copies aren't moved out of the way, so they can lie on other objects or beside the plate.
- The numbers stay until the app is closed. Escape forgets the click, and at last closes the tool.

### Work plane

**Arrange → Work Plane**, also on the Arrange tab. Click a flat face to work on it, in either mode. The bar has
numbers for the height above the face, for turning, and for leaning around X and Y. **Start on the Ground**
gives a plane to raise and lean freely.

- The grid and the axes then lie on the plane. In the print preview, the plates are still shown.
- X is level, and Y goes up the face.
- New shapes and holes go to the middle of the plane, or beside what already stands there.
- Positions, sizes, measured distances, the handles and snapping to the grid follow the plane.
- These still use the plates or the ground: Settle, Lay Face, aligning, pushing, the arrow keys, pasting,
  and files that are added. Nothing snaps to other objects while there is a plane.
- **Done** closes the bar, and the plane stays. A sign below the mode switch says so, with buttons to change
  it and to go back to the ground.
- The plane doesn't move with its face. It isn't an undo step, isn't saved, and ends with the document.

### Outlines

**Insert → Outline**, also on the Insert tab. It has two steps: drawing flat shapes, and making a solid of them.

**Drawing.** The view turns to look straight at the ground, or at the work plane if there is one. **On a Face** waits
for a click on a flat face of an object, and what is made then becomes a part of that object.

| Choice | What it does |
|---|---|
| **Select** | Click a shape or a corner to see its numbers, and drag it to move it |
| **Line**, **Arc** | Click from corner to corner. An arc needs its end, and then a place on it. Both can be in one shape. Clicking the first corner, a double click or **Close Shape** finishes it |
| **Rectangle** | Two opposite corners, clicked or dragged. Its corners can be rounded afterwards |
| **Circle** | Its middle, and a place on it |

- The bar says how large something is while it is drawn. After that, every number can be typed: places, sizes,
  and the length, angle and radius of the line or arc that ends at the chosen corner.
- On the ground, numbers count from the corner of the plate. On a face, they count from its lower left corner.
- The pointer snaps to corners that are near, also those of the face, and otherwise to the grid or the usual step.
  Alt turns that off.
- **Hole** takes a shape away from those drawn before it. It is on at first for what is drawn on another shape.
- Undo and Redo take back single corners and changes while drawing. Delete removes the selected shape.
- Escape goes one step back, but doesn't throw a drawing away. **Close** does.

**Making.** The view goes to the side, and shows the solid at once.

- **Raise** gives the drawing a height.
- **Cut in** makes a hole in the object, which can be moved until **Cut Holes** makes it final. It needs a face.
- **Turn** moves the drawing around an axis, as on a lathe, all around or by an angle. The axis is upright or level
  in the drawing, at a place that can be typed, and the drawing must be on one side of it. On the ground or the
  work plane, the result stands upright. On a face, it stays where it was drawn, and can also be cut away.

What goes on a face reaches 0.1 mm into it, and what is cut goes 0.1 mm over it, so that no thin skin is left.

**Edit Outline**, below the object list, opens the drawing of the selected object or part again. It is kept in files
that Mulciber saves, until the mesh is changed in another way.

### Overhangs

**Check → Overhangs** (VI7), also on the Check tab. Marks everything that looks down and is flatter than an angle,
since it can't be printed without supports. The marked places have a color of their own and stripes.

- The angle is between the face and the plate, as in the support settings of Bambu Studio: 0° is a flat
  ceiling, and 90° a wall. It is 30° at first, and the last one is kept in the profile.
- It follows at once while objects are moved, turned or changed, also in the preview of a tool.
- What lies on the plate or the ground isn't marked.
- A list says how much of each object that isn't hidden is marked, with the largest first. Holes are taken
  away for that. The view doesn't mark the roof of a hole before it is cut with **Cut Holes**.
- Bridges between two sides count too, although many printers manage short ones. So does what rests on
  another object.

### Thin walls

**Check → Thin Walls** (VI8), also on the Check tab. Marks where an object is thinner than a limit, which is
0.8 mm at first: two lines of a usual nozzle. The last one is kept in the profile.

- It is measured straight through, from one side to a surface that is turned away from it by almost as
  much. So both sides of a plate are marked, and its edges aren't. Sharp edges, as of a knife, are.
- Only the thin part of a large face is marked. Its border is exact to about half the limit, or a 1500th of
  the object's size if that is more.
- A list says how thin each object gets and how much of its surface is thin, with the thinnest first.
- Holes are taken away for that, so it also finds a hole that is too close to a side.
- It follows when objects are changed, but not in the preview of a tool.
- It has the color of overhangs, so that turning one on turns the other off.
- A wall counts as thin if it is at least 1 % below the limit, since round shapes have flat sides.
- Gaps that are too narrow aren't found.
- A thin spot in a large flat face can be missed if it is smaller than about twice the limit.

### Checking fit

**Check → Check Fit**. Marks in red where objects overlap, and in another color where they are nearer to each
other than the smallest gap, which is 0.2 mm at first. A list says by how much. Nothing is changed.

- It stays open and follows while objects are moved.
- If something is selected, only what is beside it is checked. Hidden objects are left out.
- Holes count, so a pin in its hole is checked against the wall of the hole.
- Parts of one object aren't checked against each other.
- If an object isn't closed, only its surface is compared, and the list says so.

### Center of mass

**Check → Center of Mass**. Shows the center of what is selected, or of all objects, with a line down to the
ground and the outline of what it stands on. The outline is red if the object would fall over.

- The list says how far an object can lean before it falls. Below 10°, it "stands badly".
- Objects are weighed as if they were solid. With walls and little infill, the center can be elsewhere.
- Each object is checked by itself, also if it touches another. Supports and brims don't count.

### Placing objects against each other

**Arrange → Place Against** (T). Click a flat face of what should move, then the face that it should touch.
The view shows the result at once, and **Apply** makes it one undo step.

- If several objects are selected and the first click is on one of them, all of them move together.
  Otherwise, the object that was clicked becomes the selection.
- **Middle on middle** puts the middles of the two faces together. **Where I clicked** lets the two clicked
  points meet. **Only move up to the face** closes the distance and changes nothing else.
- The bar has numbers for a gap, for shifting on the face, and for turning on it. **Same side** makes the
  faces look the same way, so that they end in one plane.
- Two round holes, pins or cylinders are put in line instead. They keep their height unless **Middle on
  middle** is on. **Other way round** turns the object end over end.
- A face doesn't go with a hole. The bar then says what to click.
- Escape goes back by one click, and at last closes the tool.
- Faces and holes are also found if their corners are a little off, as in files with few digits
  ([S12](roadmap.md#try-these-first)).

### Moving a face

**Modify → Move Face**, also on the Modify tab. Click a flat face, then drag its arrow or type how far.
Negative numbers push it in. **Apply** makes it one undo step, and the next face can be clicked.

- The sides follow in their own directions: a slanted side keeps its slope, and a hole its shape. Colors
  and painting stay.
- A face that is pushed in cuts away what is in its way, such as a space inside. A pocket whose floor is
  pushed out at the other side becomes a hole. A face that is pulled out becomes one with what it meets.
  What is added has the color of the part.
- Sides that lean by less than 20 degrees from the face aren't followed, as at rounded edges. There,
  straight walls are made.
- If the sides would meet before that distance, as in a pyramid, the bar says so. That can come early
  where a slanted face ends at a round hole, since the short edges there vanish first.
- All copies of the object change. The object must be closed.

### Hollowing

**Modify → Hollow**, also on the Modify tab, with one object selected. The space inside is found first, which
takes from less than a second to about half a minute. **Apply** makes it one undo step.

- **Wall** is the least thickness everywhere, so also around holes and spaces that are already there. Places
  that are thinner than two walls stay solid. Spaces smaller than a cube as wide as the wall aren't made.
- Click the object to add a **drain hole**, straight into the face. **Drain at Bottom** puts one below the
  lowest place inside. A hole that wouldn't reach the inside isn't added.
- The bar says how much material goes. X-Ray and Section show the inside before it is applied.
- Walls may be thinner by up to 4 % (0.08 mm for 2 mm), and more only for thin walls in large objects: 0.2 mm
  for walls of 1 mm in a box of 250 mm. In sharp corners they are thicker.
- Parts that touch count as one, so there is no wall between them. Colors and painting outside stay.
- All copies of the object change. If they have other sizes, the wall is that thick in the selected one.
  The object must be closed.

### Tools of plugins

**Modify → Tools of Plugins**, and **Plugin Tools** on the Modify tab if there are any. A bar at the bottom of the view has
the name of the tool, what it does, its settings, and what comes out:

```
┌──────────────────────────────────────────────────────────────┐
│ Drill a Grid of Holes                                        │
│ Drills holes at equal distances, from above and through …    │
│ Shape [Round ▾]  Width [5.00] mm  Wall between [3.00] mm     │
│ Changed objects: 1.                       [Cancel]  [Apply]  │
└──────────────────────────────────────────────────────────────┘
```

The view shows the result while the settings change. They stay until the app is closed. If the plugin stops or can't do
it, the bar says so, and nothing is changed. New objects are selected after **Apply**. What tools may do is in
[`plugins.md`](plugins.md#what-tools-may-do).

### Simplifying

**Modify → Simplify**, also on the Modify tab, with one or more objects selected. The view shows the result
before **Apply** makes it one undo step.

- **Largest change** is how far the surface may move, either way, 0.05 mm at first. The result has as few
  triangles as that allows. Objects in several sizes keep to it in the largest one.
- **Number of triangles** is for all selected objects together, at first half of what they have. Each part
  gets its share. The bar says how far the surface moved. A few more triangles can be left where fewer
  would make the surface cross itself, or where colors meet.
- What is closed stays closed, and no new crossings are made. Objects that stand on the plate still do.
- Lines between colors or painted areas stay where they are, so finely painted areas keep their
  triangles. The bar says how many those are. Smooth changes of color get coarser.
- Takes about 10 s for 2 million triangles, and more for models with many faults. It can be canceled at
  any time.

### Smoothing

**Modify → Smooth Surface**, also on the Modify tab, with one or more objects selected. The view shows the result
before **Apply** makes it one undo step.

- **Strength** goes from 1 to 100 %, at first 25 %. A higher one also takes away wider bumps: those of up to
  about 5 triangles at 25 %, and 20 at 100 %. The bar says how far the surface moved.
- The size stays nearly the same, but sharp edges become round, and thin parts can get thinner.
- No triangles are added or removed. So objects of only a few, such as a box, hardly change, and the bar
  says so. A box stays as it is.
- Colors and painting stay on their triangles. Holes, modifiers and support blockers in an object don't change.
- What is closed stays closed. Where the surface would pass through itself, it moves less.
- Open edges stay where they are. Objects that stand on the plate still do.

### Thickening

**Modify → Thicken**, also on the Modify tab, with one or more objects selected. It gives their open surfaces a second
side, so that they become solid. The view shows the result before **Apply** makes it one undo step.

- **Thickness** is 2 mm at first. It is measured in the first copy of an object, if copies have several sizes.
- It goes to the hollow side, which arrows show. **Other side** turns that around for all selected objects.
- What is closed already stays as it is, and so do holes, modifiers and support blockers in an object.
- Places with less room are marked, and get thinner. **Show Places** moves the view there.
- If it isn't possible for one of the objects, nothing changes, and the places are marked. Then use less thickness, leave
  that object out, or let the surface be cut there.
- Another direction, or only some of the shells, can be chosen in the mesh mode. There are also more
  [details and limits](mesh-editing.md#giving-thickness).

### Rounding edges

**Modify → Round Edges** (DT13), also on the Modify tab. It rounds sharp edges of an object, or makes them flat. The
view shows the result before **Apply** makes it one undo step. Then other edges can be clicked.

- A click on an edge chooses it, with all that go on from it without a corner, such as around a hole. A click on a face
  chooses all edges around it. Another click lets go of them. **All Edges** takes the whole object, or the part that was
  clicked. Edges of one part can be chosen at a time.
- An edge is sharp if the surface bends by at least 25° there.
- **Round** makes an edge part of a circle with the radius that was typed. **Bevel** makes it flat, and takes the width
  that was typed from both sides. The size is 2 mm at first, and stays for the next edges. It is measured in the copy
  that was clicked.
- Outer edges lose material. Edges inside a corner, such as where a wall stands on a floor, are filled.
- Where three or more rounded edges meet, the corner becomes part of a ball. If only two of them are rounded, they meet
  in a sharp line.
- Beside a round surface, the rounding follows it, also where two pipes meet.
- If there is too little room, nothing changes, and the edges where it doesn't fit are red.
- Colors and painting stay. What is new gets the color of the part.
- It needs closed objects.

### Screw threads

**Modify → Screw Thread** (DT18), also on the Modify tab. It makes a thread for a screw, or a screw. The view shows it
before **Add** makes it one undo step. Then the next one can be clicked at once.

- A click on **the wall of a round hole or pin** puts the thread there, and proposes the nearest size. The thread is
  cut to its exact width: a hole that is too narrow gets wider, and a pin that is too thick gets thinner. If a hole is too
  wide for a size, or a pin too thin, the app says so.
- A click on **a flat face** makes a new hole with a thread, or a new screw that stands on the face. **Middle of the
  face** and the two shifts work as for [screw holes](#screw-holes).
- M3 to M36, and #4-40 to 1-8 inch, all with the usual (coarse) pitch. Width and pitch can also be typed.
- The **allowance** makes holes wider and screws narrower, each by that number. It is the same one as for screw holes,
  starts at 0.2 mm and is remembered in the profile. If a hole and a screw are both printed, it counts twice. If a printed
  one is for a screw or nut from a shop, it counts once.
- Ends where a screw goes in are beveled. The far end of a new hole that goes through an object isn't.
- **Left-hand** threads turn the other way.
- A thread is a part of the object, as from Screw Hole. A hole, and what is cut from a pin, takes material away: the
  slicer cuts it, and **Cut Holes** makes it final. A screw on a face is a normal part.
- Many printers can't print grooves with a pitch below 0.9 mm, that is, up to M5. The app says so. A heat-set insert is
  better there.
- At most 500 turns.

### Growing and shrinking

**Modify → Grow or Shrink** (DT14), also on the Modify tab, with one or more objects selected. It moves their whole
surface out or in by the same distance, for example to leave a gap between a peg and its hole. The view shows the result
before **Apply** makes it one undo step.

- **Grow** makes an object larger on every side and its holes narrower. **Shrink** does the opposite.
- The distance is 0.2 mm at first, and stays for the next objects. From side to side, the size changes by twice as much,
  which the bar says. It is measured in the first copy of an object, if copies have several sizes.
- Flat faces move by exactly this distance, and edges stay sharp. An edge as sharp as a knife gets no farther than eight
  times the distance. Where many faces meet in one corner, no place is right for all of them, and the bar says how far
  they are off.
- Holes and gaps that are too narrow close, and walls that are too thin go. On surfaces with more than 5,000 triangles,
  some spots can be left that moved less. The bar says how large they are.
- Holes in an object are cut for this. Modifiers and support blockers stay as they are.
- Each part of an object changes by itself. When shrinking, parts that touch get a gap. **Merge** them first if they
  belong together.
- Colors and painting stay. What stood on the plate still does.
- It needs closed objects. If nothing would be left of one of them, nothing changes.
- [Check Fit](#checking-fit) shows the gap between two objects afterwards.

### Extruding down

**Modify → Extrude Down**, also on the Modify tab, with one or more objects selected. It removes what is below a
height, and goes straight down from the outline there to the plate. So a figure gets a base, and what is
narrow at the bottom gets sides that need no supports. The view shows the result before **Apply** makes it
one undo step.

- **From height** is counted from the plate. It starts a tenth of the way up, and can be dragged or typed.
- Flat faces that look down at just this height belong to the outline. At the lowest height, an object that
  floats is extended to the plate.
- Holes in the outline go down too, and so do holes that are parts of the object. A hole that is below the
  height goes away. Modifiers and support blockers don't change.
- Colors and painting stay on what is above. The new sides have the object's color.
- Other copies of the object change too. The height counts for the first selected one.
- Only closed objects can be cut. For others, the bar says that they need repair.

### Selecting faces

**Paint → Select Faces**, also on the Paint tab. Click a face to select it, and add or remove others with the key
that does it for objects, Ctrl at first. The view shows the outline before the click.

- **Triangle** selects one triangle, **Flat** everything around it in the same plane, and **Smooth** everything
  around it that bends by no more than an angle from one triangle to the next, at first 30°.
- What is selected has a line with a rim around it, thin lines along its triangles, and a light tint. Shading,
  details and colors are seen through it. The rim has the color of the background, so the line is seen on every
  color, and a selection isn't mistaken for a color. If everything is selected, the line follows the sharp edges
  or a box around it.
- Ways can be mixed, and faces can be on several objects. The bar says how many triangles are selected, and
  their area. For an object with copies, that is the area of one.
- A click on a color gives it to all selected faces, as one undo step. They stay selected. To change the shape
  there, use [Edit Mesh](#mesh-editing-mode).
- Faces stay selected while objects are moved. When a surface changes, those on it are unselected.
- Escape unselects all faces, and once more ends it. Copies of an object always have the same faces selected.

### Coloring

**Paint → Color**, also on the Paint tab. Choose a color, then what a click gives it to. Each click is one undo
step, and the tool stays on until **Close** or the Escape key.

- **Object** colors everything of it that is printed, and **Part** only that part. All copies change.
- **Face** colors everything around the place up to sharp edges, at first those of more than 30°. So the wall
  of a hole is one face, and with 0° only what is flat. The view shows the outline before the click.
- **Brush** paints where you drag, as **Paint → Brush** does. See [below](#painting-with-the-brush).
- **Color Selection** colors all selected objects, or the selected part.
- With **Keep painting**, faces that have a color keep it when their object or part gets one. If nothing of
  the new color would be seen, the bar says so.
- The first choice takes colors away: of a face, or everything that was painted on an object or a part.
- In a Bambu Studio project, the choices are its filaments, and faces are painted as Bambu Studio does it.
  Each shows its number, which tells similar ones apart. Otherwise there are ten colors, and **Other…** for any.
- **Pick** makes the next click take the color of that place instead of giving one. Until then, the bar names
  the color or the filament under the pointer. Escape ends it.
- **Edit…** changes the list. Without filaments, colors can be changed, added and removed. The list is in the
  profile and the same for all documents. Objects that have a color keep it.
- In a project, **Edit…** changes the colors of its filaments, and with them everything that uses them. This is
  an undo step. As after any change, plates have to be sliced again, since their G-code has the colors in it.
- **Reset to** has the usual colors, pastel, earth and gray ones. In a project, **As in the File** goes back to the
  colors that were opened or saved last. A preset has up to ten colors; filaments after that keep theirs.
- Painting for supports, the seam and fuzzy skin stays.
- Changing the size of a basic shape keeps the colors of its faces. With another number of sides, they go.

### Painting with the brush

**Paint → Brush** (CO4), also on the Paint tab, or **Brush** in the bar of the Color tool. A circle at the pointer shows
what it covers.

- The brush has a **Width** in millimeters on the model, from 0.2 to 200, so a line is as wide wherever it is seen
  from. Shift+wheel, ] and [ change it too.
- Its edge is round, also on large triangles. It follows the surface around edges, and never goes through to the
  other side of a thin wall.
- Each stroke is one undo step. Escape drops the stroke that is being painted.
- Ctrl+left drag takes painting away, and so does the first color. What the object or the face had before the
  painting is seen again.
- A drag that starts beside the model does what it does without the brush. These inputs are those of the brush for
  selecting in a mesh, and can be changed in the settings.
- A document without filaments can have up to 32 painted colors. All copies of an object have the same painting.

### Screw holes

**Insert → Screw Hole**. Choose what the hole is for and the size, click where it should be, and press
**Add**. The next one can be clicked at once.

| Kind | Shape |
|---|---|
| **Plain** | The screw goes through freely |
| **Flat head** | With a cone, 90° for metric and 82° for inch sizes, so that the head is level with the face |
| **Socket head** | With a wider part that the head goes into |
| **Heat-set insert** | As wide as the insert needs, and 1 mm deeper than it is long |
| **Hex nut** | With a pocket with six sides. On an upright face, one corner points up, which prints best |

- M2 to M12, and #4 to 3/8 inch. Inserts go up to M8 and 1/4 inch.
- The numbers are the usual ones for screws and nuts. **Inserts differ from one maker to another**, so check
  the number against yours. All numbers can be changed.
- The **allowance** is added to all widths, since printed holes come out narrow. It starts at 0.2 mm and is
  remembered in the profile.
- **Through this wall** stops before the next wall, for example in a hollow case. **Through the object** goes
  through everything. **To a depth** is measured from the face.
- **Middle of the face** moves the hole there. Then it can be shifted by numbers. A click on the edge of a
  round face, or of a round hole, puts it in the middle of that.
- On round walls, the hole points to the axis.
- The hole is a part of the object, as from Insert → Hole. So it can be moved and deleted, the slicer cuts
  it, and **Cut Holes** makes it final. All copies of the object get it.
- Another click moves the hole. Escape forgets the place, and at last closes the tool.

### Aligning

**Arrange → Align**, or **Align** in the bar while several objects are selected.

- Left, right, front and back sides, bottoms, tops, or the middles along one of the three axes. The object
  that was selected first stays, and the others move to it, along that axis only.
- **Equal gaps** needs three objects or more. The outermost two stay. If there is too little space, the
  objects overlap evenly.
- Holes are lined up with [Place Against](#placing-objects-against-each-other).

### Snapping and pushing together

- **Snapping:** while an object is moved by its handles, its sides go to the sides of other objects, and its
  middle to their middles, when they are near on the screen. The largest flat steps of the others count as
  sides too. A frame around both objects shows where they are in line.
- Other objects come first, then the grid if that is on, and then the usual steps. The key that turns
  snapping off (Alt) works for all of them. **Arrange → Snap → Snap to Objects** turns this one off.
- Along the object's own axes, nothing snaps to others.
- **Arrange → Push Together** moves the selection left, right, to the front, to the back, down or up, until it
  touches something. It goes by the real shape, not by the box around it. Down also stops at the ground.
- If nothing is in the way, or it touches already, nothing moves and a message says so. It passes what it is
  already inside of.
- Only what will be printed counts, and hidden objects don't.

**Join Touching** is in the Combine menu and tab, beside Merge (BO9 to BO13). It is for objects that
lie directly against each other. Select them and choose it. The result is shown before it is applied.

- **Closed objects** are joined at flat faces that look at each other. The gap is filled where both faces
  are, and no wall is left. Holes that meet stay open, so that they are one passage through the result.
- **Surfaces with openings** are joined at the openings, into one closed object. New triangles go from
  edge to edge. If they would cross each other, or the openings touch and differ in shape, both edges go
  straight on to a flat face between them instead, and the bar says so.
- The edges of openings that belong together are green, with a line from one to the other. Those without
  a partner are red. The bar says how many will be left, and Repair can close them afterward.
- **To pair openings by hand,** click the edge of one and then the edge of another object's opening. They
  are joined however far they are apart. Click the same one twice to leave it open, and twice again to let
  it find a partner by itself. **Pair Automatically** forgets all that.
- In closed objects, the same colors show the holes that meet, and the holes that the other object covers.
  The bar says how far holes that meet are out of line, and whether they differ in size. **Line up the
  holes** then moves every object but the first along the face. With several holes, it moves by the
  average.
- What is new is green, and surfaces that change because a corner moves are blue. These colors are only
  in the preview.
- **Largest gap** says how far apart faces or openings may be. It is 0.5 mm at first.
- **Move corners at most** is for openings. Corners of both edges that are near enough meet halfway. With
  0, the original surfaces stay exactly as they are, and only new triangles are added.
- If an object has nothing near the others, the bar names it.

Curved faces that lie against each other aren't joined, except where they have large flat pieces. Use
Merge if the objects overlap.

## Text and images

| Tool | Due | How it works |
|---|---|---|
| **Text** | Done | See [below](#text) |
| **Text on a face** | Done | See [below](#text) |
| **Text on any surface** | M6.5 | The same tool. The text follows the surface while it is dragged. The bar adds "only paint" |
| **Image** | M6.5 | Choose a file and click an object, or select faces first. The bar has flat, cylinder, sphere or box, and repeat. Handles move, turn and scale the image |

Images are for the screen until they become painting, since filament printers can't use them. The bar
says so, and offers to convert them (CO6, and **bake** from M7).

### Text

**Insert → Text** puts text on the plate or the work plane. **Insert → Text on a Face** waits for a click on
a flat face, and puts it there as a part of the object, raised or cut in. Then type in the side panel.

- The panel has the font, bold, italic, the alignment of lines, and lying or standing, or raised or cut in.
- The size is the height of a capital letter. The gap between letters is in percent of that, and the
  distance of lines in percent of what the font wants.
- Text can have several lines, and up to 1000 characters. Letters that overlap become one solid.
- Typing is one undo step until the keyboard goes elsewhere. Escape goes back to the view.
- The object is named after its text until it gets another name.
- Raised text goes 0.1 mm into the face, so that it holds. The depth is what stands out.
- Text on a face can be moved like any other part. It doesn't stick to the face or bend with it.
- Text that is cut in is a hole: it can be moved until **Cut Holes** makes it final.
- It stays text in files that Mulciber saves. If the font isn't on the computer, it looks the same and its
  size can change, but other words need another font.
- Characters that no font has as an outline are left out, such as some emoji, and the panel says so.

## Drawings

A plugin, due in M6.5 (DW1 to DW7). Select an object and choose **Tools › Drawing**:

1. Choose the paper, the views and their order, and the scale, or let it choose the largest that fits.
2. The page appears with the size along each axis and the round holes already measured.
3. Drag a measurement to move it, delete it, or click two edges to add one.
4. Fill in the title block, then save as PDF, SVG or PNG, or print.

The drawing is a copy: it doesn't change with the object, and isn't saved in the project.

## Mesh editing mode

What the mode does is in [`mesh-editing.md`](mesh-editing.md). Its tabs replace the normal ones, and
a colored bar with **Done** shows that the mode is on. So far there is only one row of tools, so it has no
tabs:

```
│ Editing mesh: Bracket / body              Selected: 3 triangles  ↶ ↷ [Done] │
│ [Vertices] [Edges] [Triangles] [Shells] │ Select: ◉ One ○ Flat ○ Smooth ○ Brush │
│ ☐ Keep Adding  ☐ Hidden Too  [Lasso] │ [Grow] [Shrink] [Connected] [Invert]
│ [Move] [Rotate] [Scale] [Extrude] │ [Line Up] [Merge] [Add Faces] [Divide]
│ [Remesh] [Simplify] [Smooth] │ [Extract…] [Delete]
```

The edges of the part are shown, up to a million triangles. Selected triangles look as in
[Select Faces](#selecting-faces). Selected edges are thick, and selected vertices are small squares. If too
many of these are selected to show each, the triangles between them are marked.

With **Brush**, a circle at the pointer shows what a sweep touches, and a number beside the choice says how wide
it is in the view. So zooming in makes the brush finer. A drag that starts beside the mesh turns the view as
usual, and Escape during a sweep gives it up. There is no circle over a handle, which is dragged as always.

**Lasso** is on or off, and works with all of these. While it is on, the drag that puts a box around something
draws a free line instead.

Later, with more tools:

```
│ Select │ Edit │ Repair │ View                                                 │
```

The side panel shows **Shells** (size, volume, faults) in place of objects, and **Faults** below it. It has the
width of the object list, and hides with it. Choosing a kind of fault shows the buttons that repair it:

```
│ Faults                     │
│ Holes: 3                   │
│ Faces that face the wrong… │
│ Previous  Hole 1 of 3 Next │
│ [Select All of This Kind]  │
│ [Fill…][Stitch…][Thicken…] │
```

- Choosing a fault selects it and moves the camera to it.
- Between the shells and the faults is a list of what to select by size, and **Saved Selections**. **Save…** asks
  for a name. A click on a name selects that again, and Ctrl+click adds it. A name whose triangles were all deleted
  stays in the list, dimmed, as Undo may bring them back.
- Tools work as described above, with preview, Apply and Cancel. Their forms are made from each
  operation's own description, so all look alike.
- Next, Previous and the fault list give keyboard users a way to every fault. Grow, shrink and loop
  do the same for selections.
- All handles have a rim in the color of the background, so that they are seen in front of any model.
- **Move, Rotate, Scale and Extrude** show handles on the selection, and a bar at the bottom with the same in
  numbers. A second press of the button or key hides them. For **Extrude**, the arrow sets the distance, and its
  two rings the direction. The bar also has the other [directions](mesh-editing.md#operations).
- **Line Up, Merge, Add Faces, Divide, Remesh, Simplify and Smooth** need a selection, and show their result at once. The
  bar at the bottom has their settings, and says how many triangles there are before and after.
- **Rebuild** works on the selected area, or on the whole part if nothing is selected.
- **Thicken** works on the selected shells, or on all that are open. An arrow shows to which side they get
  thicker, and the bar has the [thickness and the direction](mesh-editing.md#giving-thickness).
- **Repair** opens a list with stepping through the faults and all repairs, as in the menu.
- **Remesh** starts with the edge length that keeps the number of triangles. One that would make more than 5 million
  goes back to the finest possible. Another selection starts with its usual length again.
- **Modify → While Editing a Mesh → Repair** has the repairs too. They work on the selection or, without one, on the whole part.
- Escape goes back one step at a time: first the numbers, then the handles, then the selection.

## View cube

- It is at the top right of the viewport, and shows which way the camera looks.
- A click on a face, an edge or a corner turns the view there. What is seen stays in place and keeps its
  size, unlike with the views in the menu, which also zoom to fit. From above and below, the side that
  is nearest to the bottom goes there.
- What a click would use is highlighted. Dragging the cube orbits.
- **View → Show → View Cube** hides it. **View → Viewpoint** has the same views for the keyboard.

## Shortcuts

These are the defaults. All of them can be [changed](#customizing-controls). Ctrl is Command on
macOS.

| Action | Keys |
|---|---|
| New, open, save, save as | Ctrl+N, O, S, Shift+S |
| New window, open in new window, close window | Ctrl+Shift+N, Ctrl+Shift+O, Ctrl+W |
| Export everything; the selection | Ctrl+E; Ctrl+Shift+E |
| Open in Bambu Studio | Ctrl+P |
| Undo, redo | Ctrl+Z; Ctrl+Y or Ctrl+Shift+Z |
| Cut, copy, paste | Ctrl+X, C, V |
| Settings; quit | Ctrl+comma; Ctrl+Q |
| Duplicate; delete | Ctrl+D; Delete |
| Select all; invert the selection; clear it | Ctrl+A; Ctrl+I; Escape |
| Group; ungroup | Ctrl+G; Ctrl+Shift+G |
| Move, rotate, scale | W, E, R |
| Settle; lay face down | S; F |
| Merge, subtract, intersect | Ctrl+Shift+M, B, I |
| Zoom to selection; to everything | Z; Shift+Z |
| Front, right, top; the opposite | 1, 2, 3; Shift with the same |
| Isometric | 4 |
| Perspective or orthographic | 5 |
| Print preview or design | G |
| Show the next kind of painting | P |
| Isolate the selection, or show the rest again | I |
| Hide; show everything | H; Shift+H |
| Lock; unlock everything | L; Shift+L |
| Rename; move up or down in the object list | F2; Alt+Up, Alt+Down |
| Switch between the plate's axes and the object's | X |
| Nudge by the snap step, or 1 mm without one; by a tenth | Arrows, Page Up and Down; with Shift |
| Turn snapping off while dragging | Hold Alt |

Alt with a drag moves the window on some Linux desktops. Those users can choose another key.

| In mesh editing mode | Keys |
|---|---|
| Vertex, edge, triangle, shell (in place of the standard views) | 1, 2, 3, 4 |
| Grow, shrink the selection | Ctrl + and Ctrl − |
| Select all that is connected | L |
| Move, rotate, scale; extrude | W, E, R; T |
| Merge; add faces | M; F |
| Extract | X |
| Use the brush, or stop using it | B |
| Select, unselect with the brush | Left drag, Ctrl+left drag |
| Change the size of the brush | Shift+wheel; ] and [ |
| Invert the selection | Ctrl+I |
| Next, previous fault | N, Shift+N |
| Leave the mode | Ctrl+Enter; Escape while nothing is selected |

| Viewport | Mouse | Trackpad | Keyboard |
|---|---|---|---|
| Orbit | Right drag, or left drag on empty space | Two-finger drag | Ctrl+arrows |
| Pan | Middle drag, or Shift+right drag | Shift+two fingers | Arrows while nothing is selected; Ctrl+Shift+arrows always |
| Zoom | Wheel, also with Ctrl | Pinch, or Ctrl+two fingers | +, − |
| Select; add | Click; Ctrl+click | Same | In the object list |
| Box select | Shift+left drag | Same | |

The pan keys move the view, so the model goes the other way. The keys that move the selection pan when
nothing is selected, and while merging, cutting or splitting is being set up.

With the defaults, no action needs a right click, a hover or a middle button.

## Customizing controls

**Settings → Controls**, also in the Edit menu as "Customize Controls…":

```
┌ Settings ────────────────────────────────────────────────────────────────┐
│ General │ Moving the View │ Controls │ Profile │ Updates │ Plugins       │
│ [ Search for an action or an input    ] [Find by Input…] [Reset All…]    │
├──────────────────────────────────────────────────────────────────────────┤
│ Camera                                                     Reset Group   │
│   Orbit          [Left drag ×] [Right drag ×] [Two fingers ×]    Add…    │
│   Pan            [Middle drag ×] [Shift+right drag ×]    Reset   Add…    │
│   Orbit left     [Ctrl+Left ×]                                   Add…    │
│ Views                                                      Reset Group   │
│   Wireframe      None                                            Add…    │
└──────────────────────────────────────────────────────────────────────────┘
```

- **To add an input,** choose Add, and press the new key, or do the new drag or gesture in the box. The
  same can be done with lists of keys and buttons, for people who can't make the gesture (U6), and for
  Escape, which otherwise closes the window. **×** removes an input.
- **In a conflict,** the page says which action has the input now: "Middle drag is used by “Pan”."
  **Replace** takes it from the other action, and **Cancel** changes nothing.
- **Reset** gives an action, a group or everything the defaults. If the user gave one of them to
  another action, it stays there, and the page says so. Resetting everything has no such exception.
- **An action without an input** says "None", and stays in its menu.
- What orbiting turns around, and the speeds and directions, are on the page Moving the View.
- Menus and tooltips show the keys that are set now. The menu bar of macOS shows only those of
  the File menu and similar ones.

### Presets, files and trying out

- **Start from a Preset** replaces all inputs with those of Mulciber, or with ones like those of 3D
  Builder, Bambu Studio or Blender. The page says which preset is in use, or "Your own controls" once
  something is changed. If own changes would be lost, it says so first, and offers to save them.
- **A preset follows the other program** only where Mulciber has something alike. What has no counterpart
  keeps its default, unless its input is needed. Some are left out on purpose: Ctrl+D deletes
  everything in Bambu Studio, and Alt+H opens a menu here.
- **Save and Load** use a file with only the controls, in the format of the [profile](user-profile.md#sharing).
  Loading shows first what would change, and takes only the controls from a file that has more.
- **Try Out** shows a sample beside the list. What is done there is named, and moves the view, selects or
  moves the sample. Actions that would change settings, files or the clipboard are only named.

| Preset | Turn the view | Move the view | Add to the selection | Move, rotate, scale |
|---|---|---|---|---|
| Mulciber | Right drag, or left on empty space | Middle drag, Shift+right drag | Ctrl+click | W, E, R |
| Like 3D Builder | Left drag | Right or middle drag | Shift+click, Ctrl+click | W, E, R |
| Like Bambu Studio | Left drag | Right or middle drag | Ctrl+click | M, R, S |
| Like Blender | Middle or right drag | The same with Shift | Shift+click | G, R, S |

The whole lists are in `src/core/input/input_presets.cc`. That of 3D Builder follows Microsoft's guide,
which names only the mouse. That of Bambu Studio follows the list of OrcaSlicer, which is made from it.

Mesh editing mode has its own list, so that 1 to 4 can mean different things there. While a mesh is edited,
its inputs win over the others, and all others still work. Giving an input to an action takes it only from
actions in the same list.

What can be used:

| Input | Choices | For |
|---|---|---|
| Keyboard | Any key, with any of Ctrl, Shift and Alt (Command, Shift and Option on macOS) | What is done once |
| Mouse | Click or double-click with any button, including side buttons, also with held keys | What is done once. Selecting: only clicks |
| | Drag with any button, and the wheel, also with held keys | Orbit, pan, zoom. Selecting with a box: only drags |
| Trackpad | Two-finger drag and pinch, with held keys. What else exists depends on the system | Orbit, pan, zoom |

- Before a double click, the first click does what a click does.
- Handles are dragged with the button that selects. If no click selects, it is the left one.
- Not possible: Tab, since it goes from field to field; on Windows and Linux, Alt with a letter, since
  it opens menus; and what the operating system keeps for itself, as far as that is known.
- Enter, Escape, Tab and the arrow keys always keep their meaning inside dialogs and text boxes.

Qt reports a trackpad as a wheel on Windows. There the app asks Windows itself, and also takes steps
that no usual wheel makes for a trackpad. If that is wrong for a device, the setting **Scrolling
means** (detect, mouse wheel, trackpad) decides. Windows turns pinching into scrolling with Ctrl, so
that zooms too. The log says what was detected.

Touchscreens come in M7.5 (U15), and 3D mice such as SpaceMouse after 1.0. The table of actions leaves
room for them.

## States and messages

| State | Shown |
|---|---|
| Nothing open | "Drop a file here", with buttons to open a file, insert a primitive, and recent files |
| Loading | Name, progress and Cancel. The window stays usable |
| Failed | What happened, to which file, and what to do. For example: "bracket.stl ends too early; 4,211 of 9,800 triangles could be read." with **Open what was read** and **Cancel** |
| No graphics | A message in place of the viewport. Open, export and save still work (G3) |
| Broken mesh | A mark in the list, the faults outlined and numbered in the viewport, words such as "Not closed: 3 holes", and a Repair button |
| Repairing | Step, progress, faults left and memory in a bar, with the work shown on the model. **Cancel**, and **Stop here** for scripts |
| Out of memory for a repair | Which step, about how much it needs, the limit, and what else to try |
| Saving loses something | A list of what and why, then Save or Cancel (BA7). Not shown when nothing is lost |
| Unsaved work after a crash | At the next start, a list with name and time: **Recover** or **Delete** each, or **Ask Again Next Time**. What is recovered opens as unsaved changes of its file |
| Another program changed the open file | **Load New Version** or **Keep This Version**, and **Save As** if there are unsaved changes (DO6). When saving: **Replace**, **Save As** or **Cancel** |
| Importing or resetting settings | What would change, for each group, before anything does (CF13) |

Notices that need no answer appear in a strip above the status bar, not in a dialog.

## Dropping files

Files can be dropped anywhere on the window. While they are over it, the viewport has a border and a
line of text that says what will happen:

| Dropped | On an empty window | On an open document |
|---|---|---|
| 3MF | Opens it | Asks: **Open as project**, **New window**, **Add its objects**, or **Cancel** |
| Another model format | Opens it as a new document | Asks: **New project**, **New window**, **Add its objects**, or **Cancel** |
| Several models | Adds all to a new document, side by side | Asks the same, once for all |
| Several files with a 3MF among them | Asks once: opens the first 3MF file and adds the others to it, or adds all | Same |
| A folder | As several files, for those directly inside. Asks first if there are more than 20 | Asks as for several models, and says how many |
| Plugin, or user profile | Starts the usual installation or import, with its warnings | Same |
| Anything else | Not accepted, with the reason | Same |

- **Open as project** and **New project** ask about unsaved changes first (DO3).
- Added files go to the plate under the pointer.
- A question about units (IO3) is asked once for all files that need it.
- If the pointer isn't over a plate, files go to the current plate. If several don't fit, they are
  placed beside it and marked as outside (VI5).
- After adding, the new objects are selected.
- The objects of one file stay as they are to each other. Only whole files are placed side by side.
- Of a 3MF file with several plates, the first plate with something on it goes to the pointer, and the
  others keep their distance to it. What ends up on no plate is marked as outside.
- Filaments go by their number, as when pasting.
- Files that are dropped while others are being read join them, in the same undo step. Cancel adds
  none of them.
- Files that can't be read are listed together at the end, and the others are added all the same.
- Of a folder, only what Mulciber can open counts. Folders inside it are left out, and nothing is said
  about other files.
- Dropping a user profile comes with importing one (DO15, CF13).
- Some systems don't say what is being dragged until it is dropped. Then the text says "Drop to
  open", and a file that isn't supported gets a message afterwards.
- **File → Open** and **File → Add Files…** do the same without dragging, and accept several files. Open
  replaces what is open. Add Files never does, so it doesn't ask.

## Exporting and opening in a slicer

- **File → Export** writes everything, and **Export Selection** only what is selected. The chosen type or
  the extension decides the format. The window can be used meanwhile, with a bar for progress and Cancel.
- **File → Open in Bambu Studio**, also a button beside Save, starts it with the saved file. If there are
  changes, it asks to save first. When Bambu Studio saves the file, Mulciber offers to load it (DO6).
- **Settings → Slicer** has a list with Bambu Studio, OrcaSlicer, PrusaSlicer, UltiMaker Cura and **Other
  program**, and says which weren't found. The menu and the button then say **Open in OrcaSlicer**. Another
  program can get a name.
- **Command line** is what starts it, such as `"C:\Program Files\OrcaSlicer\orca-slicer.exe" {file}`. `{file}` is
  the model. A note below says what is wrong with it. **Choose Program…** fills it in, and **Reset** goes back to
  the program that was found. Both are kept for each slicer and operating system. Shells and batch files are
  refused, as they could take a part of a file's name for a command (IO11).
- **Send** is the saved project, a plain 3MF, or an STL (IO12). The last two are written to a folder for
  temporary files, so nothing has to be saved first. Their holes are cut, as other slicers print holes of a
  project as solid bodies. A message says if something couldn't be passed on.
- If the slicer can't be started, a message says why, and leads to the settings.

## Settings

Units, snap steps, controls, appearance (system, light, dark), default plate size, memory
for undo, memory limit for repairs (off at first), showing repairs on the model,
slicer, plugins, updates, and language.

All of it is kept in the [user profile](user-profile.md). A **Profile** page shows which file is in
use and why, with Export, Import and Reset. A **Plugins** page lists the [plugins](plugins.md) with name,
version, author, license, formats and tools, with a box to turn each off. Those that the user installed can be
removed. **Install…** asks first, with a warning (PL7).

## Accessibility

- The object list is the keyboard and screen reader route to everything in the viewport. Selecting
  in one selects in the other.
- Axes have letters as well as colors. Faults have shapes as well as colors.
- Colors are taken from the palette, except for axes, filaments and the model itself.
- **Settings → Colors** (U19) changes the 15 colors of the view that mean something: selection, objects without a
  color, unpainted places, background, grid, the three axes, outlines of cuts, holes, overhangs, three kinds of
  faults, and what a repair changes. Light and dark have their own, and the page changes the look that is
  shown. Each has a Reset, and Reset All is for both looks. They are in the profile (`colors/light`,
  `colors/dark`).
- **Sets** for people who can't tell some colors from each other: "Without Red and Green" and "Without Blue and
  Yellow". A test calculates how the colors look to them, and checks that those with different meanings stay
  apart. The usual colors don't pass: the X and Y axes look nearly the same without the cones for green.
- **A warning** (U20) stands below a color that can hardly be seen on the background or, if it lies on objects,
  on those without a color. It is a distance below 0.1 in the color space Oklab, where white and black are 1
  apart.
- Text on the background is black or white if the user chose the background, whichever is easier to read.
- The color of plates (**Arrange → Plates → Plate Settings**), if there is one, goes before that of the grid.
