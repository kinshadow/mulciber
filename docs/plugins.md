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

A plugin can't add its own windows. It lists its settings (number, choice, yes or no, text, color),
and Mulciber draws the form. That keeps every plugin usable by keyboard, translated, and the same on
every platform (U1, U6).

## Where plugins run

**Every plugin runs in a separate program, `mulciber_worker`, never in the app itself.** Importers
read files from strangers, and are the part most likely to crash. Here a crash, a hang or a memory
leak ends the worker, and the app shows a message with the document untouched (PL4).

```
mulciber (app)  ── request, settings, progress, cancel ──▶  mulciber_worker
                ◀── meshes, through shared memory ────────  └─ one plugin
```

- A worker loads one plugin and handles one request at a time. It is kept for a short while and used
  again, because starting Python takes time.
- Cancel asks first, and ends the worker after 2 seconds.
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

A sketch of the importer. Names may change until 1.0:

```c
typedef struct MulciberImporter {
  uint32_t struct_size;           // Lets fields be added at the end later.
  MulciberString id;              // "io.github.kinshadow.stl"
  const MulciberFormat* formats;  // Name, extensions.
  uint32_t format_count;
  const MulciberSetting* settings;
  uint32_t setting_count;

  // Looks at the first bytes. Returns 0 (no) to 100 (certain).
  int32_t (*probe)(MulciberBytes head, MulciberString extension);

  // Reads through `input`, and builds the result by calling `scene`.
  MulciberStatus (*import_file)(MulciberInput* input, const MulciberValues* settings,
                                MulciberSceneBuilder* scene, MulciberJob* job);
} MulciberImporter;
```

The host provides:

| Group | Functions |
|---|---|
| Input | Read, seek, size; open a neighboring file such as `.mtl`, by relative name only |
| Scene builder | Set unit and up direction; add a mesh, part, object, copy; name them; set colors |
| Job | Report progress, check for cancel, add a warning |
| Log | Write a message |

### Rules

- **Memory** is freed by the side that allocated it. Large arrays are requested from the host, so
  that they are in shared memory from the start.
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

- Mulciber comes with its own CPython and NumPy, in a private folder. It ignores any Python that is
  installed, and variables such as `PYTHONPATH` (PL3).
- The `mulciber` module has the same abilities as the C interface. Meshes are NumPy arrays that
  share memory with the host, so they aren't copied.
- Plugins include any other pure-Python packages they need. Mulciber doesn't run `pip`. Packages
  with compiled code work only if the plugin has them for each platform.

```python
import mulciber as mb

@mb.tool(
    name="Drill a grid of holes",
    settings=[mb.Length("diameter", default=5.0, minimum=0.1), mb.Length("spacing", default=10.0)],
)
def drill_grid(selection, settings, job):
    for part in selection.parts:
        holes = ...  # Built from mb.solid.cylinder
        part.mesh = mb.solid.subtract(part.mesh, holes)
        job.progress(...)
```

In mesh editing mode, a tool also gets the selected triangles and vertices. The app's own mesh
operations can be called as `mb.ops`, by the same names as in a repair script.

`mb.solid` offers primitives, booleans and split, using the same geometry code as the app.

A script console with recorded actions would be useful, and is left for after 1.0.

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
  "entry": "foo"
}
```

- Installed for one user, in the folder that `StandardPaths` gives for app data. Included plugins
  are beside the app and can be disabled but not removed.
- The manifest is read without starting the plugin.
- Installing shows the name, author, license and warning. Mulciber never looks for plugins in the
  folder of a model (SC4).
- If two plugins read the same format, the highest `probe` answer wins, then the user's choice.
  "Open with" lists all of them.
- A plugin that crashes three times in a row is disabled, with a message.

## Included plugins

| Plugin | Formats | Due |
|---|---|---|
| `stl` | STL | M1 |
| `obj` | OBJ and MTL | M1 |
| `assimp` | COLLADA, PLY, glTF, OFF, 3DS, FBX | M3 |
| `step` | STEP. A separate download if it makes the app much larger | M6 |

3MF is the exception: it is part of the app, because keeping unknown data needs access to the whole
document.

## Testing

`tests/plugins/` has plugins that behave badly on purpose: one crashes, one never returns, one uses
all the memory, one returns wrong indices, one asks for a file outside the folder. An example in
plain C proves that the header is really C.
