# Plugins

Two kinds, one set of abilities:

| | Native | Python |
|---|---|---|
| For | Importers and exporters, large meshes, wrapping existing libraries | Scripts, tools, unusual formats |
| Written in | Anything that can export C functions | Python, with NumPy |
| File | A shared library for each platform | The same files on every platform |
| Due | M1 | M6 |

| Ability | Due | What it does |
|---|---|---|
| Importer | M1 | Turns a file into objects, parts, meshes and colors |
| Exporter | M2 | Writes objects to a file |
| Tool | M6 | Takes the selection and some settings, and returns changed or new objects |
| Drawing | M6.5 | Takes the selection and some settings, and returns pages of lines, arcs, texts and measurements |
| Browser | M7 | Lists and previews what is in an archive, and gives the models chosen from it |

A plugin can't add its own windows. It lists its settings (number, choice, yes or no, text, color),
and Mulciber draws the form. That keeps every plugin usable by keyboard, translated, and the same on
every platform (U1, U6).

## Where plugins run

**Every plugin runs in a separate program, `mulciber_worker`, never in the app itself.** Importers
read files from strangers, and are the part most likely to crash. Here a crash, a hang or a memory
leak ends the worker, and the app shows a message with the document untouched (PL4).

```
mulciber (app)  ── request, cancel ───────────────────▶  mulciber_worker
                ◀── progress, warnings, meshes, by pipe ──  └─ one plugin
```

- A worker loads one native plugin, handles one request, and ends. A browser's worker instead stays
  until its window is closed. Starting it takes a few milliseconds. For a Python plugin, the worker is the
  Python that comes with Mulciber. It starts in less than 0.1 s on Linux, so none has to be kept running.
- Results come through a pipe, not shared memory. They are copied and checked anyway, and nothing is
  left behind after a crash. A file with a million triangles takes 0.1 s (STL) or 0.4 s (OBJ) in all.
- Cancel asks first, and ends the worker after 2 seconds. The worker also ends if the app does.
- A worker may use half of the computer's memory. It checks this itself, 50 times a second.
- An exporter sends what it writes to the app, which puts it in place once all of it is there. After a
  crash or cancel, an old file is as it was.
- The app checks everything that comes back as if it were a file from a stranger.
- Our own importers work the same way. There is no faster private route.
- On macOS, only the worker needs permission to load libraries signed by others, so the app itself
  stays locked down.

**This is protection from faults, not from malice.** A plugin has all the rights of the user, and
the app says so before installing one (PL7). Real isolation differs on each platform and is not
planned for 1.0.

## Native interface

One C header, `mulciber_plugin.h`, under the same Apache-2.0 license as the app. It uses only
fixed-size integers, `float`, `double`, UTF-8 `char` pointers with lengths, pointers, and opaque
handles. No C++ types, no exceptions and no Qt types cross it.

A plugin exports one function:

```c
// Returns NULL if the plugin can't work with this host.
const MulciberPlugin* mulciber_plugin_init(const MulciberHost* host);
```

[`sdk/mulciber_plugin.h`](../sdk/mulciber_plugin.h) is the reference. An exporter has one function,
`export_file`, which asks for the objects and writes the file. An importer has two functions:
`probe`, which looks at the first bytes and says from 0 to 100 how sure it is, and `import_file`,
which reads the file and builds the result. Tools have one function, `run_tool`, which gets the ID of the
tool. The host provides:

| Group | Functions | Due |
|---|---|---|
| Input | Read at any position; size; read a neighboring file such as `.mtl`, by relative name only | M1 |
| Scene | Set the unit; add an object or a part; name them; set colors for parts and corners | M1 |
| Job | Report progress, which also says if it was canceled; add a warning; set the error message | M1 |
| Output | Name of the file; its objects and parts; write the file, and companions such as `.mtl` | M2 |
| Scene | Set which way is up; copies of an object, which may be moved, turned, scaled and mirrored | M3 |
| Settings | Get a number or a text. The manifest lists them, so that the form can be shown without starting the plugin | M6 |
| Tool | Read the selection and the filaments; change, paint or remove a part; add parts and objects | M6 |
| Scene | Texture coordinates, normals for corners, materials with textures and normal maps | M6 |
| Drawing | Make a page of a size; add lines, arcs, texts and measurements in millimeters on paper | M6.5 |
| Input | Read from a texture folder that the user chose | M7 |
| Archive | Give a list of entries, a preview, or a model | M7 |

Nodes of a glTF, COLLADA or FBX file with the same meshes become copies of one object if their names differ
only by a number at the end, such as "Bolt.001" and "Bolt.002".

### Rules

- **Memory** is freed by the side that allocated it. The host copies what a plugin gives it before
  the call returns.
- **Versions:** the interface has a major and a minor number. Minor versions only add. A new major
  version may break plugins, and the app then supports the previous one for at least a year (PL8).
- **Before 1.0** the major number is 0, and anything may change.
- **Threads:** the host calls a plugin from one thread. The plugin may use others, but calls the
  host only from the first.
- **Errors** are a status code and a message for the user.

`mulciber_plugin.hpp` is an optional C++20 layer in one header. It adds ownership, spans, and a
guard that turns exceptions into errors. It is compiled into the plugin, so it isn't part of the
interface.

## Python interface

- Mulciber comes with its own CPython 3.14 and NumPy, in a private folder. It ignores any Python that is
  installed, and variables such as `PYTHONPATH` (PL3). It adds 22 MB to the download for Windows. Tkinter, pip and the
  tests of Python aren't in it.
- [`sdk/python/mulciber/__init__.py`](../sdk/python/mulciber/__init__.py) is the reference. The module `mulciber`
  has the same abilities as the C interface. Meshes are NumPy arrays.
- The package has a folder `python` with a folder that is named like `entry`, and in that an `__init__.py`. Its name
  can't be that of a module of Python, such as `json`. Code can also be in more files beside it.
- Plugins include any other pure-Python packages they need, in the same folder `python`. Mulciber doesn't run `pip`.
  Packages with compiled code work only if the plugin has them for each platform.
- An exception ends the import, export or tool, and the user sees its text. If it isn't one of `mulciber`'s own, such as
  `mb.Damaged`, the text also has its kind, the file and the line.

```python
import mulciber as mb

@mb.importer  # Or @mb.importer(probe=...), with a function that looks at the first bytes.
def read(file, scene, job):
    vertices, triangles = ...  # From file.read() or file.text().
    scene.add_object("Name").add_part(vertices, triangles, color=(255, 0, 0))

@mb.exporter
def write(file, model, job):
    for number, part in enumerate(model.parts):
        file.write(part.vertices[part.triangles])
        job.progress(number / len(model.parts))  # Also ends the export if the user canceled.
```

[`sdk/examples/python/height_map`](../sdk/examples/python/height_map) is a complete plugin. It reads terrain from `.asc`
files as a solid, and writes OFF. Pack what is in the folder as a `.zip`, and change the extension to
`.mulciberplugin`.

### Tools in Python

`plugin.json` lists the tools and their settings ([below](#tools-in-the-manifest)). The function for a tool is named
like its ID.

```python
import mulciber as mb

@mb.tool
def drill(selection, settings, job):
    for number, part in enumerate(selection.parts):
        low, high = part.bounds
        hole = mb.solid.cylinder(settings.diameter, high[2] - low[2] + 2)
        part.replace(part.solid - hole.moved(*(low + high)[:2] / 2, low[2] - 1))
        job.progress((number + 1) / len(selection.parts))
```

| | |
|---|---|
| `selection` | `parts` are those that the user chose. `objects` are their objects, with all parts. `filaments` are the colors in the document. `add_object(name)` starts a new one |
| An object | `name`, `parts`, and `add_part(solid, name=…, role=…, filament=…)`, or with vertices and triangles |
| A part | `vertices`, `triangles`, `name`, `role`, `filament`, `color`, `corner_colors`, `bounds`, `solid`, `is_selected`. `replace(…)`, `paint(…)` and `remove()` change it |
| `settings` | The values by their IDs: a number, `True` or `False`, a text, a color as three numbers, or a filament |
| `mb.solid` | `box`, `cylinder`, `cone`, `sphere`, `tube`. They stand on z = 0. `+`, `-` and `&` combine, `solid - [many]` and `union(many)` do so at once. Also `moved`, `rotated`, `scaled`, `transformed`, `split`, `bounds`, `volume` |

- `mb.solid` uses the same geometry code as the app. A mesh that isn't closed raises `mb.solid.NotSolid`, which tells the
  user to repair it first.
- Filaments count from 1, as in the app. `None` is none, and 0 in `triangle_filaments` leaves a triangle as it was.

[`sdk/examples/python/hole_grid`](../sdk/examples/python/hole_grid) is a complete plugin with two tools.

Not there yet: a tool doesn't get the vertices and triangles that are selected while a mesh is edited, and can't call
the app's other mesh operations.

A script console with recorded actions would be useful, and is left for after 1.0.

## What tools may do

The user finds them in **Modify → Tools of Plugins** and on the Modify tab. The view shows the result for the current
settings, and nothing changes before **Apply**, which is one undo step.

- A tool sees each object once, in the world and in millimeters, where the first selected copy is. What it changes, changes
  for all copies. It can't move, add or remove copies of the user's objects, or see objects that aren't selected.
- Colors and painting stay where the surface stays. New surfaces, such as the inside of a hole, have none, unless the
  tool paints them.
- Triangles that a tool didn't change keep their exact corners.
- An object whose last part is removed goes too.
- New objects stay where the tool puts them. Without a selection, they go together to where there is room.
- Each tool is also an action, so **Settings → Controls** can give it keys (CT12). They stay if the plugin is turned off,
  and go if it is removed.

## Package and installation

A plugin is a zip file with the extension `.mulciberplugin`:

```
plugin.json
LICENSE
bin/windows-x64/foo.dll      # native: any of these
bin/macos-universal/foo.dylib
bin/linux-x64/foo.so
python/foo/__init__.py       # or Python
```

```json
{
  "id": "io.github.example.foo",
  "name": "Foo importer",
  "version": "1.2.0",
  "author": "Example",
  "license": "MIT",
  "interface": "1.0",
  "kind": "native",
  "provides": ["importer"],
  "entry": "foo",
  "formats": [{ "name": "Foo", "extensions": ["foo"] }]
}
```

`entry` is the name of the library without its extension. `formats` fills the list in the Open
window, and decides which files can be dropped. `provides` can also have `exporter` and `tool`. A format may have
`companions`: extensions of other files that an export writes, with the same name. The app writes only
those, and asks before it replaces one.

`id` has only lowercase letters, digits, `.`, `-` and `_`. Extensions are lowercase letters, digits, `-`,
`_` and `+`, without the dot. Names of files must be possible on every system, so not `aux.txt` or `a?`.

### Tools in the manifest

```json
"provides": ["tool"],
"tools": [{
  "id": "drill",
  "name": "Drill",
  "about": "Drills a hole through everything that is selected.",
  "settings": [
    { "id": "diameter", "name": "Diameter", "kind": "number", "default": 5, "minimum": 0.1, "maximum": 500, "unit": "mm" }
  ]
}]
```

| `kind` | What the user sees | Also has |
|---|---|---|
| `number` | A field | `minimum`, `maximum`, `whole`, and `unit`: `mm`, `deg` or `%`. Lengths are shown in the user's unit |
| `switch` | A box to tick | |
| `choice` | A list | `choices`, each with `id` and `name` |
| `text` | A field | |
| `color` | A color to click on | |
| `filament` | The filaments of the document | No `default`. 0 or `None` if the document has none |

- `default` is optional, and so is `about`, which is shown when the pointer rests on the setting. A tool with
  `"needs_selection": false` also works without any, such as one that only adds objects.
- IDs of tools and settings have lowercase letters, digits and `_`. A plugin can have 50 tools, and each 30 settings.

### Installing

- **Settings → Plugins**, also in the Edit menu, lists the plugins. There they are installed, turned on
  and off, and removed. Dropping a package on the window also starts an installation.
- Installed for one user, in `plugins` in the app's local data folder: `%LOCALAPPDATA%`,
  `~/Library/Application Support` or `~/.local/share`, then `io.github.kinshadow/mulciber`. Included
  plugins are beside the app and can be disabled but not removed. A plugin with the ID of an included
  one is refused.
- The manifest is read without starting the plugin.
- Installing shows the name, version, author, license and warning. The package is unpacked before that,
  into a folder that is deleted if the user cancels. So what is installed is what was shown. Mulciber
  never looks for plugins in the folder of a model (SC4).
- A plugin for another version of the interface is refused. One that was installed before Mulciber
  changed is listed but not used.
- `mulciber-cli` uses the same plugins and the same settings.
- The plugins that name a file's extension are asked first, then all others, until one is at least 50
  sure. So a file with the wrong extension still opens. If several plugins open or export the same
  format, included ones come first, and the user can choose another below the list.
- A plugin that crashes three times in a row is disabled, with a message. The count is kept until it
  works again, or is turned on again.

## Included plugins

| Plugin | Formats | Due |
|---|---|---|
| `stl` | STL | M1 |
| `obj` | OBJ and MTL | M1 |
| `assimp` | COLLADA, PLY, glTF, OFF, 3DS, FBX. Only reads | M3 |
| `svg` | SVG. Only reads | M4 |
| `ply` | PLY. Only writes | M3 |
| `gltf` | glTF. Only writes | M3 |
| `step` | STEP. A separate download if it makes the app much larger | M6 |
| `drawing` | Drawing: views and measurements of an object on a sheet (DW) | M6.5 |
| `cryengine` | COLLADA and glTF from Cryengine Converter, with textures and normal maps | M7 |
| `p4k` | Browser for Star Citizen's `.p4k` files. A separate download is suggested (roadmap, Q9) | M7 |
| `bake` | Tool: textures and shading into painting | M7 |

The last three in the table are described in [`game-assets.md`](game-assets.md).

3MF is the exception: it is part of the app, because keeping unknown data needs access to the whole
document.

## Testing

`tests/plugins/` has plugins that behave badly on purpose: one crashes, one never returns, one uses
all the memory, one returns wrong indices, one asks for a file outside the folder. They are one
library, in plain C, which proves that the header is really C. Another one does the same in Python.
