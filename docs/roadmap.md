# Roadmap

Each milestone ends with something that can be used. No dates are given, since they depend on how
much time goes into it.

| | Name | Delivers | Finished when |
|---|---|---|---|
| **M0** | Foundation | Template example replaced by an empty viewport; `core/` with mesh and undo; libraries building on all three platforms; license | The workflow passes on all three, and the app draws a box |
| **M1** | Viewer | Opens 3MF, Bambu projects, STL and OBJ; views, checks with holes highlighted, object list; save without changes; plugin worker; user profile | It is the better way to look at a downloaded model. BA3 passes for the whole test set |
| **M2** | Editor | Primitives, arranging, customizable controls, booleans, split, Bambu saving; recovery; Windows installer; **first public Windows preview** | "Open a project, cut a hole, print it" works from start to end |
| **M3** | Formats and depth | Updates from inside the app; COLLADA, PLY, glTF, OFF, 3DS, FBX; export; plugin manager; section, measure, repair, holes, plates; the framework for mesh operations, with canceling, memory limit and live display | Someone else's native plugin can be installed |
| **M4** | 3D Builder tools | Text, SVG, emboss, hollow, simplify, smooth, extrude down, coloring | Every "Must" in the comparison table is done |
| **M5** | Mesh editing | Mesh editing mode: selection, shells, vertices, partial smoothing and simplifying; advanced repair and scripts | A scan with fragments, holes and crossing surfaces can be made printable without another program |
| **M6** | Python and CAD | Python plugins, tool plugins, STEP, brush, textures | Both example plugins work on a clean computer |
| **M7** | 1.0 | Signed releases for Windows, macOS and Linux, all with updates; interface 1.0 fixed; user guide | The whole release checklist passes on all three |

M1 and M2 come first because keeping Bambu projects whole is the main promise and the largest
unknown.

## Try these first

Short experiments, before the code that depends on them:

| | When | Question | If it fails |
|---|---|---|---|
| S1 | M0 | Can `QQuickRhiItem` orbit 5 million triangles at 30 frames per second on integrated graphics? | Simplified copies sooner, or a lower target |
| S2 | M0 | Does Bambu Studio open a project that we rewrote, with its settings and no warning? | Change how packages are rewritten |
| S3 | M0 | Does Manifold 4.0 handle our worst shapes, and tell us where each triangle came from? | Use 3.x |
| S4 | M1 | How much time does the worker add to opening a large file? | Keep workers waiting; adjust PE2 |
| S5 | M3 | Is hollowing with a distance field exact enough and fast enough? | Offer it with a stated precision |
| S6 | M3 | Can crossing surfaces inside one shell be resolved exactly, or only by wrapping? | Offer wrapping for those, and say that detail is lost |
| S7 | M3 | How close are the memory estimates for Manifold and wrapping to what is measured? | Larger margin, or run those steps in the worker |
| S8 | M1 | Can a trackpad and a mouse wheel be told apart on all three platforms? | Rely on the "Scrolling means" setting |

## Risks

| Risk | Likely | Harm | Answer |
|---|---|---|---|
| Bambu Studio changes its format | High | High | Keep what we don't know. Test each new version. BA10 |
| We damage a project without noticing | Medium | High | BA3 and BA4 tests, save report, recovery copy, old file never overwritten in place |
| Changes in Qt's `QRhi` | Medium | Medium | All of it in `src/render/`; fixed Qt version |
| Repair of bad meshes is never finished | High | Medium | Fixed scope (RE1–RE3, AR1–AR19); say clearly when it fails; wrapping as the last resort |
| Mesh operations grow into each other | Medium | Medium | MO1–MO8 checked by the workflow, not only by review |
| Too much for a small project | High | High | Each milestone is useful alone. M4, M5 and M6 can swap or shrink |
| Python makes the package large | Certain | Low | Measure in M6; could be a separate download |
| Fixing the plugin interface too early | Medium | Medium | Version 0 until M7; our own plugins use it from M1 |
| The key that signs updates is lost or stolen | Low | High | Keep it offline with a backup. Build a second public key into the app, for replacing the first |

## Open questions

| | Question | Needed by | Suggested |
|---|---|---|---|
| Q2 | Is "Mulciber" free to use as a name? | M2 | Search for trademarks and other software before anything is published |
| Q3 | Which is the oldest Bambu Studio to support? BA1 says 1.9, which is a guess | M1 | Choose when making the test set |
| Q4 | What exactly did 3D Builder do in the rows marked "Recalled"? | M4 | Look at an installed copy, if you still have one |
| Q5 | Are the performance targets right? | M1 | Measure, then fix them |
| Q6 | How will Windows releases be signed? It costs money or needs an application | M2 | Preview without, with a note; decide before M7 |
| Q7 | How to keep the cost of builds down? The source is private, so GitHub minutes are paid for, and macOS costs the most | M0 | Run on pull requests only. Changing the trigger is fine; dropping a platform is not (P5) |
| Q8 | Which other slicers matter: OrcaSlicer, PrusaSlicer? | M3 | After 1.0, except to open and not lose data |
