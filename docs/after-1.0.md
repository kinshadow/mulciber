# After 1.0

Four large ideas for later. This page has what was found out so far, what is possible, and what is suggested.
The numbered requirements are in [`requirements.md`](requirements.md), and the order in [`roadmap.md`](roadmap.md).
Everything here was looked up on 31 December 2026, and should be checked again before building it.

| | | Suggested first step |
|---|---|---|
| M9 | [Sculpting](#sculpting) | Seven brushes and both sides at once, on a mesh that is already fine enough |
| M10 | [Help from AI](#help-from-ai) | Let Claude use Mulciber's tools from outside. No chat window yet |
| M11 | [Working closer with slicers](#working-closer-with-slicers) | Slice in the background with Bambu Studio |
| M12 | [Tablets and phones](#tablets-and-phones) | Opening and looking, on an Android tablet |

## Sculpting

For changing soft shapes by hand: repairing a face in a scan, adding a bump, smoothing a seam. It isn't meant to
replace Blender or ZBrush.

### What others have

| Tool | Meshmixer | Blender | Nomad Sculpt |
|---|---|---|---|
| Add or carve | Draw | Draw | ? |
| Build up like clay | | Clay, Clay Strips | Clay |
| Smooth | Several, one that doesn't shrink | Smooth | ? |
| Move a region | Move | Grab | Move |
| Drag out a horn | Drag | Snake Hook | Drag |
| Flatten | Flatten | Scrape/Fill | ? |
| Inflate | Inflate | Inflate | ? |
| Pinch or crease | Pinch, with a depth for creases | Crease | Crease |
| Pull to another object | Attract | | |
| Protect areas | | Mask | Mask |
| Finer triangles while sculpting | Yes | Yes (Dyntopo) | Yes |

Sources: the manuals of
[Meshmixer](https://help.autodesk.com/cloudhelp/2019/ENU/MSHMXR/files/GUID-FCA129C3-8DB8-489D-BE8C-37D8E610B42E.htm),
[Blender](https://docs.blender.org/manual/en/4.4/sculpt_paint/sculpting/brushes/brushes.html) and
[Nomad Sculpt](https://nomadsculpt.com/manual/tools). They were only read in the parts that a web search shows, so
an empty cell or a "?" means "not seen", not "doesn't have it". ZBrush wasn't looked at.

### What to take

| | Tools | Why |
|---|---|---|
| **First** | Add/Carve, Clay, Smooth, Move, Flatten, Inflate, Pinch/Crease | At least two of the three have each of them. Together they should cover small repairs |
| **First** | Both sides at once, protecting areas, the selection as a limit | Without them, faces and sharp parts are hard to do |
| **First** | Finer triangles under the brush | A downloaded model often has too few to sculpt. Remesh (AE10) can already prepare an area |
| **Later** | Drag out, stamping a picture, pulling to another object | Useful, but not for repairs |
| **Not** | Layers of sculpting, drawing hair or cloth, posing | For artists, who have better programs |

**For printing**, three things matter that other programs leave to the user: the bottom stays flat, walls that get
too thin are marked, and the part is still closed at the end.

**What is there already:** the brush for selecting, which finds triangles under it quickly; smoothing and
remeshing of an area; the soft falloff of AE6. **What is new:** changing millions of triangles many times a second,
sending only the changed ones to the graphics card, and undo that keeps only what a stroke changed (S23).

## Help from AI

### What AI can and can't do here

Claude reads text and pictures and can use tools that a program offers. It doesn't take a mesh as such. It is good
at understanding a question, choosing steps, and explaining. It is unreliable at judging sizes and places from a
picture. So the work is divided:

- **Mulciber measures and changes.** Every number comes from a tool: sizes, faults, gaps, thin places.
- **AI asks, connects and explains**, and suggests the next step.
- **The user decides.** A change is a preview until it is approved.

Meshy makes and changes meshes. Its service takes whole models, and offers making a model from text or pictures,
new textures, remeshing, checking and repairing for printing, and a 3MF with several colors.

### Ideas

| Idea | Example | Needs | Value |
|---|---|---|---|
| **Find a place** | "Select the left ear", "select all screw holes" | Selecting by rules (flat, round, size, height), and pictures with numbered areas | High; helps every other tool |
| **Why won't it print?** | Finds thin walls, overhangs, faults, loose parts, and says which matter | Checks that Mulciber has or gets anyway | High, and low risk |
| **Repair with a plan** | Chooses between closing, remeshing and rebuilding, tries it, compares, and goes back if it is worse | Repair scripts, comparing with the original | High |
| **Does it fit?** | "Will this lid close?" Finds the gap, and suggests moving a face by 0.2 mm | Check Fit, measuring | High |
| **Is it strong enough?** | Finds the thin neck of a hook across the layers, and suggests turning it or a rounded edge | Cross-sections, layer direction, leverage | Medium. It must be clear that this is an estimate |
| **Design from words** | "A holder for a 32 mm tube with two M4 holes" | Primitives, Booleans, screw holes | Medium. The result stays editable |
| **Explain and teach** | "How do I hollow this?" shows the tool | Actions and tooltips | Medium; suits simple mode |
| **Write a script or plugin** | "Do this to all 40 files" | Python plugins (M6), repair scripts | Medium |
| **Make a shape** | "A small dragon for the lid" | Meshy, then checks and repair | Medium |
| **Replace an area** | Sends an extracted shell or area, and joins the result back | Meshy, extracting, joining. Meshy takes whole models, so Mulciber has to cut and join | Unsure; try it |
| **New colors** | Turns a gray model into one for four filaments | Meshy's textures, baking (M7) | Medium |

### Levels

| Level | What it is | Good | Bad |
|---|---|---|---|
| **1. AI from outside** | `mulciber-cli` offers tools through MCP, a common way for AI programs to use others. Claude's own app connects to the open window | Works with an account the user has. No key and no chat window in Mulciber. Other AI programs can use it too | The user switches between two windows |
| **2. Generators** | A plugin with a form, as any tool plugin: text or picture in, model out | Fits the plugins of M6 | Costs credits; needs a key |
| **3. Chat inside** | A panel that knows the selection. "Fix this" works on what is selected | The easiest to use | Needs a key and a new part of the interface |
| **4. On its own** | Works through many files, or until a goal is met | Saves the most time | Mistakes add up; needs limits for cost and time |

**Suggested:** 1, then 2 with Meshy, then 3. Level 4 only as scripts that the user starts. OrcaSlicer builds
a server like that of level 1 into its app, and the connections for Blender work that way too.

### Limits that the user sets

- **What it may see and change:** the selection, chosen objects, or everything. A colored outline shows it. Mulciber
  refuses anything else, so a mistaken or misled AI can't get around it.
- **What it may do:** only look; look and select; or also change, asking each time or not.
- **What is sent:** numbers and pictures for Claude, the mesh of the chosen part for Meshy. It is shown first.
- **Text inside a model** can try to give AI orders. It is passed on as data, and has no way to widen the limits.
- Principle 5, offline and private, stays: without an AI plugin there is no trace of any of this.

## Working closer with slicers

### What is possible

| Way | Possible now? | What it would give |
|---|---|---|
| Starting Bambu Studio with a file | Yes, since 0.1.0 | Handing over |
| Noticing when Bambu Studio saves | Yes, since 0.1.0 (DO6) | Coming back |
| **Slicing in the background** with Bambu Studio's command line | Yes. It was used to check our files | Warnings, time and filament, without leaving Mulciber. Comparing "hollow or not?". Something AI can check its work with |
| Links such as `bambustudio://open` | Partly. They are made for downloads from websites | Nothing that starting it with a file doesn't |
| **A plugin in Bambu Studio** | **No.** Its source has no plugin system. What it calls a plugin is its own part for printers and the network. Users [have asked for one](https://github.com/bambulab/BambuStudio/issues/9614) | |
| A changed Bambu Studio | Yes, but it would be a program of its own under the AGPL, to be updated with each version | Anything |
| **A plugin in OrcaSlicer** | **Yes.** Python plugins come with version 2.5. They can add panels and pages, and read the objects on the plate | "Edit in Mulciber" on an object, and taking the result back |
| OrcaSlicer's server for AI | In its current source, off at first | Opening and adding files, deleting objects, slicing and reading results, from outside |

### Suggested

1. **Slice in the background** (SL1). Useful for everyone with Bambu Studio, and needs nobody's permission.
2. **A plugin for OrcaSlicer** (SL2), in a repository of its own, since it runs inside a program under the AGPL. The
   license has to be checked before.
3. **Bambu Studio**: watch the request above. If it gets plugins like those of OrcaSlicer, ours can be adapted. Until
   then, saving and reloading is the way.

What isn't known yet: whether OrcaSlicer's plugins can replace an object and keep its settings, or only add a new
one. The same goes for Bambu Studio, other than through a saved project. Mulciber already keeps these settings when it saves one.

## Tablets and phones

Qt runs on both, and the drawing code already works with the graphics systems they use. The touch controls come in M7.5.
What is different:

| | Problem | Answer |
|---|---|---|
| Plugins | They run as separate programs, which iOS doesn't allow, and Android restricts | Only our own importers, built in. No others at first |
| Files | An app only sees what the user picks | The system's file picker, and sharing |
| Memory | Much less, and the system ends large apps | A limit for the size of models. Heavy repairs stay on the computer |
| Screen | The object list and toolbar don't fit a phone | Tablets first, with the simple mode as a start for phones |
| Slicer | Bambu Studio doesn't run there | Pass the file on. Perhaps later, slicing on a computer in the same network |
| License | Qt is linked dynamically so that users can replace it. On iOS that is unclear | Look into it before starting. Being open source ourselves makes it easier |
| Stores | Fees, reviews, and separate updates. iOS builds need a Mac | Android first |

**Suggested order:** a viewer on Android tablets, then moving, primitives and Booleans, then iPad, then phones.
Reading and saving projects without a loss comes first, as it did in M1.
