# Decisions

Newest last. When one changes, add a new entry and mark the old one as replaced.

| | Decision | Decided by | Why | Instead of |
|---|---|---|---|---|
| D1 | Qt 6.8 or later with QML and C++20, from the `desktop` template | Project standards | One source for three platforms | |
| D2 | Name `mulciber`, app ID `io.github.kinshadow.mulciber` | Owner | The app ID can't change after release | |
| D3 | Apache License 2.0 | Owner | Permissive, with patent terms. Rules out GPL and AGPL code | MIT; GPL-3.0; closed source |
| D4 | Native plugins through a C interface, plus Python | Owner | Any compiler, and lasts across versions; scripts are easy to write | Qt plugins; native only |
| D5 | Plugins run in a separate program | Proposed | A bad file or plugin can't lose the user's work. Costs some speed and complexity | In the app, which is simpler |
| D6 | 3MF is the native format, with no private one | Proposed | Goes to the slicer without exporting | Own format plus export |
| D7 | Own 3MF reader and writer | Proposed | lib3mf drops Bambu's painting attributes | lib3mf |
| D8 | Keep the original package and rewrite only what changed | Proposed | The only way to keep what we don't know | Rebuild the file from our model |
| D9 | Manifold for booleans | Proposed | Guarantees solids; permissive | CGAL (GPL); Open CASCADE (not made for meshes) |
| D10 | Draw with `QQuickRhiItem` | Proposed | Portable, and LGPL | Qt Quick 3D (GPL); a separate engine |
| D11 | Not parametric CAD; primitives stay adjustable until edited | Proposed | Keeps it as simple as 3D Builder | Feature history |
| D12 | Windows released first; all three built from the start | Owner; standards | Finds portability faults while they are small | Port later |
| D13 | No audio or video; Qt Multimedia removed | Proposed | Not needed; smaller package | |
| D14 | An advanced mesh editing mode, with repair modeled on Netfabb | Owner | Scans and broken downloads need more than one-click repair | Whole-object tools only |
| D15 | Each mesh operation is an independent module | Owner | Changing one must not affect the others | One mesh editing library |
| D16 | Only this mode may leave a part broken between steps | Proposed | Repair by hand is impossible otherwise | Requiring a solid after every step |
| D17 | Operations report where triangles came from, and one place carries over colors and painting | Proposed | Otherwise every module would repeat those rules | Each module handles them |
| D18 | Repairs can be canceled, limited in memory, and watched on the model | Owner | Large broken meshes take long and use much memory | |
| D19 | The memory limit is kept by the operations themselves, and is an estimate inside libraries | Owner | Works the same on all three platforms, and needs no copying | A separate process with a hard limit from the operating system, which macOS supports poorly* |
| D20 | Holes are highlighted as soon as a file is opened | Owner | The user should know before printing | Only when asked, or only in mesh editing mode |
| D21 | Every mouse, trackpad and keyboard input can be changed by the user | Owner | People come from different programs, and need different things | Presets only |
| D22 | 3D mice and shadows wait until after 1.0. Touchscreens did too, until D58 | Owner | Keeps 1.0 smaller | |
| D23 | All user configuration in one XML profile, whose place can be set with `MULCIBER_PROFILE` | Owner | Portable between computers and systems | Qt's settings, which use the registry on Windows |
| D24 | An installer on Windows, made with Inno Setup | Owner; tool proposed | Installs without administrator rights, free to use. Run directly and not through CPack, with a script of our own | WiX (fee for some users); MSIX; NSIS |
| D25 | The app updates itself from GitHub releases, if the user agrees. This replaces the rule of never using the network | Owner; asking first proposed | Users stay current without looking for new versions | Manual downloads only |
| D26 | Updates have our own signature, made with a key kept off GitHub | Proposed | A stolen GitHub account can't push software to every user | Trusting HTTPS and GitHub alone |
| D27 | One public repository for source, issues and releases. Until the first preview, the source was private | Owner | Free builds, one place for everything, and people can see what they run | A private one, with a public one for releases |
| D28 | Automatic builds run for pull requests only, on all three platforms | Owner | A merged change was already tested. Releases are built from `main`, started by hand | Building every push to `main` as well |
| D29 | miniz for reading and writing packages | Proposed | One source file with nothing else to build, on all three platforms. Copies parts without unpacking them | libzip, which also needs zlib |
| D30 | An undo step is the whole earlier scene | Proposed | Can't fail or drift, and is small because meshes are shared | A way to reverse each change |
| D31 | Qt Quick Dialogs for choosing files | Owner | Each system's own file window. LGPL, and part of Qt Quick | Opening only by dropping files |
| D32 | fast_float for reading fractions | Proposed | Apple's `std::from_chars` can't read them on the oldest macOS we support. Header only | `strtod`, which depends on the language |
| D33 | Workers send results through a pipe, and native ones end after one request | Proposed | Simple, leaves nothing behind after a crash, and fast enough: 0.1 s for a million triangles | Shared memory; keeping workers waiting |
| D34 | In OBJ files, groups that touch become one part | Proposed | Groups often divide one closed surface, and alone each would be reported as open | One part for each group |
| D35 | A milestone for game assets and baking, between M6 and 1.0, which becomes M8 | Owner | Textured game models should be printable in color by 1.0 | After 1.0, as separate plugins |
| D36 | A new kind of plugin for browsing archives, whose window the app draws | Proposed | Keeps plugins without windows of their own, and suits other archives later | A separate program; letting plugins make windows |
| D37 | Our own readers for `.p4k` files and their models, written from descriptions | Proposed | Cryengine Converter is GPL, and needs a second installation | Starting the user's own copy of Cryengine Converter |
| D38 | Baking paints inside triangles first, and then adds triangles to the mesh | Proposed | Smaller files with the same detail | Only adding triangles |
| D39 | Print preview and design are two views of one arrangement | Proposed | Simple, and nothing can get out of step | An arrangement for each (roadmap, Q10) |
| D40 | Design tools that need no history or constraints, before Python and STEP | Proposed | Most of what makers need to fit parts together, without becoming a CAD program | Leaving it to CAD programs |
| D41 | How often recovery copies are written follows from how long that takes, and isn't a setting | Proposed | Keeps within two minutes without slowing down large projects | A fixed interval that the user sets |
| D42 | Previews are offered at first, until 1.0. Then the first choice becomes finished versions only | Proposed | Before 1.0 there is nothing else, so nobody would get an update | Stable from the start |
| D43 | Updates are signed with Ed25519, by one Python file that needs nothing else | Proposed | The key is used on a computer that is off line, and the file is short enough to be read first. It follows RFC 8032 and is tested with its samples | GnuPG or OpenSSL, which have to be installed; minisign |
| D44 | PLY and glTF are written by two small plugins of our own, and Assimp only reads | Proposed | Exact control of units, names and colors, in a few hundred lines, and a smaller Assimp | Assimp's exporters |
| D45 | A second program, `mulciber-cli`, for the command line | Proposed | On Windows, a program with windows can't write to the terminal, and the terminal doesn't wait for it. It also works without a display | Options of the app itself |
| D46 | A plugin is unpacked before the user is asked, and included plugins are used first | Proposed | What is installed is exactly what was shown, and installing something never changes how files opened before | Reading the package twice; preferring the newest plugin |
| D47 | The section is cut and filled by the graphics card, and never made as a mesh | Proposed | The plane can be dragged through millions of triangles without waiting | Cutting each mesh with Manifold, which is exact but slower, and needs a solid |
| D48 | Corners, edges and round holes are guessed from the triangles: bends of 30° or more, and arcs of 60° or more | Proposed | Mesh files don't say what was round. These numbers find the holes of usual STL files, and leave smooth shapes whole | Asking the user to click three points of a circle |
| D49 | Repairs fill holes before they merge crossing shells, and do some steps twice | Proposed | Merging needs closed shells, and filling can add faults of its own. Random damage showed both | Merging first, as planned at first, which leaves open shells out |
| D50 | A milestone M6.5 for images, text on curved surfaces and drawings. The other new ideas join M3 and M4 | Proposed | They need the textures and tool plugins of M6, and images should be there before baking in M7. No other milestone gets a new number | Renumbering M7 and M8; adding everything to M6, which is large already |
| D51 | An image put on an object is an ordinary texture with coordinates, not a separate kind of decoration | Proposed | Showing, saving and baking then work as for imported models | Projecting the image each time it is drawn |
| D52 | Drawings are made by a plugin that gives lines, arcs and texts on a page. Mulciber shows the page and writes the files | Proposed | Tests the plugin interface with something new, and plugins still need no windows and no PDF library | Building it into the app; letting the plugin write the PDF |
| D53 | A hole is a real part of its object, as a negative part in Bambu Studio, and is cut only when asked | Proposed | It can be moved after saving and opening, and the slicer can cut it. Files that aren't Bambu projects keep holes in our own data | A hole that exists only while a tool is open |
| D54 | Arranging lays the shadows of objects on a grid of small squares, largest first, and doesn't turn them | Proposed | Any shape and blocked area works the same way, it is quick, and nobody's strongest direction is changed | A library for nesting outlines, which packs closer but is slower |
| D55 | The size of plates belongs to the document and can be undone; for a Bambu project it is only for looking | Proposed | Everyone who opens a file sees the same plate, and the settings of a printer never fit another plate by accident | A setting of the app, which would show the same file in another way on each computer |
| D56 | The endless ground is one square per grid that moves with the camera, and a shader draws the lines from the size of a pixel | Proposed | No edge or gaps at any zoom, lines come and go slowly, and nothing has to be made anew while the view moves | Lines as geometry, which flicker far away and end somewhere |
| D57 | Painting on a triangle that was cut is copied by dividing the new triangles as finely as needed, to 0.1 mm | Proposed | A large flat side has only two triangles, so one color for each piece would lose the picture on it | The color that covers most of each piece |
| D58 | A milestone M7.5 for a simple mode and touchscreens, before 1.0 | Owner; place proposed | Both change how every tool is reached, so they come when the tools are there, and before many people try the app | Later than 1.0; in M8 with the releases |
| D59 | A surface that isn't closed gets its thickness on the hollow side at first | Owner | Such surfaces are mostly the visible outside of something, whose size should stay | On the outer side; asking each time |
| D60 | Simplifying checks the distance itself instead of using meshoptimizer | Proposed | The error that meshoptimizer keeps to is an average, so single corners move up to 9 times as far. ME1 promises a largest change | meshoptimizer with a smaller limit and a check afterwards: it left about 3 times as many triangles, or found nothing |
| D61 | Smoothing is a low-pass filter whose width is a number of usual edges. It is less on surfaces with few corners, and on large triangles | Proposed | With any strength, the finest bumps go first and the size stays. Without the two limits, a box shrank to a point, and large triangles beside small ones moved by many millimeters | Taubin's method: needs far more steps for wide bumps, and lets some waves grow; a width in millimeters: needs thousands of steps where triangles are small |
| D62 | A milestone M4.5 for a clearer interface, before mesh editing | Owner; place proposed | Menus are crowded already, and M5 adds many more commands. New names are easier to learn before there are many users | With the simple mode in M7.5; bit by bit in each milestone |
| D63 | On Windows and Linux, a second start of the app hands its files to the first one through a local socket, and ends | Owner reported the need; the way is proposed | A double click starts the app each time. Two apps can't see that a file is open already, and can't share copied objects. If the first one doesn't answer within 10 seconds, the second one starts as usual | Marking open files in a shared folder; Windows' own messages between programs (DDE) |
| D64 | Ten menus and six tabs, sorted by what a command does to the model. Tabs have the names of menus | Owner, after a review | View had 34 entries and Object 29, and most of Combine combined nothing | Fewer menus with more submenus; a Paint menu now, which would have had two commands until M6 |
| D65 | Two sets of colors for color blindness, found by a search, and tested by calculating what is seen | Default | One for red and green together, since the same colors work for both kinds | One set for all: too few colors stay apart. Published palettes: they have 8 colors, and none for a background |
| D66 | Mesh editing isn't entered by a double click, and the document has no selection meanwhile | Default | A double click happens by accident while picking a part of a group. Without a selection, no command for objects can change the part behind the mode's back | Double click as in many programs: it can still be chosen in the controls |
| D67 | Inputs for mesh editing are a second list that wins during the mode | Default | Keys 1 to 4 and L are free there, and the user's other inputs stay as they are | One list for all: too few easy keys. A mode that ignores all other inputs: moving the view and undo would be missing |
| D68 | Extracting isn't a mesh operation module | Default | A module makes one mesh from one mesh, and scripts depend on that. Extracting gives several, with places in the document | Three modules, as planned at first: each would need another module to delete what it took |
| D69 | Openings made by extracting are closed with the same surface on both sides | Default | Filled one by one, a bent cut got two different surfaces, and the halves overlapped or left a gap | Filling each side by itself |
| D70 | In mesh editing, a drag that moves, turns or scales is used at once, and extruding waits for Apply | Default | Dragging objects works at once too. Extruding adds triangles, so its distance and direction are better set before | Apply for all; or a new layer of triangles for each drag |
| D71 | Triangles that keep their corners keep exactly their painting, however far they move | Default | Finding the nearest old surface gave moved triangles the painting of what they moved next to | The nearest surface for all |
| D72 | Lining up is a way of moving, without a module of its own | Default | Going the shortest way onto a plane or a line is a matrix, like turning or scaling, and `move_vertices` takes any matrix | A module `align_vertices`, as planned at first, which would have done the same again |
| D73 | Merging within a distance counts from one vertex, not from neighbor to neighbor | Default | From neighbor to neighbor, all of a surface with short edges became one point | Neighbor to neighbor, whose result doesn't depend on the order |

\* From memory; check before relying on it.

"Proposed" means chosen while writing these documents, and open to change until M0 starts.
