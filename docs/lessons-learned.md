# Lessons learned

Problems that took real work to solve, and are likely to return in other projects. Look here first
when something behaves strangely, and when starting a similar project.

**What belongs here:** a cause that was hard to find, a difference between systems, or a trap in a
tool or library, whose solution is useful outside this app. Plain bugs of our own don't, unless the
way to prevent them does. Add an entry in the same change as the fix, and correct it if it turns out
to be wrong. Why something was *chosen* goes in [`decisions.md`](decisions.md).

| Seen | Entry |
|---|---|
| Two fingers on a trackpad zoom instead of moving the view; pinching does nothing | [Trackpads on Windows](#trackpads-on-windows) |
| A shortcut that the user pressed is stored as another key, such as `Shift+!` for Shift+1 | [Letting the user press a shortcut](#letting-the-user-press-a-shortcut) |
| Menus don't show their shortcuts | [Shortcuts in menus](#shortcuts-in-menus) |
| Dark mode can't be chosen in the app on some Linux systems | [Choosing light or dark](#choosing-light-or-dark) |
| A selected surface looks as if it was painted | [Marking a surface that has colors](#marking-a-surface-that-has-colors) |
| In dark mode, one can't tell which radio button is on | [Gray buttons in dark mode](#gray-buttons-in-dark-mode) |
| Rays through a search tree take a thousand times longer than they should | [Empty boxes in a tree](#empty-boxes-in-a-tree) |
| A surface has no crossings, but parts of it are gone after joining | [What is covered completely crosses nothing](#what-is-covered-completely-crosses-nothing) |
| Closed shapes that touch along an edge are treated as open | [Touching isn't open](#touching-isnt-open) |
| Repairing one real file fills the memory, though the app counts only a little | [Lists that only a real file fills](#lists-that-only-a-real-file-fills) |
| Something that can be dragged on one system can't on another | [Handles that lie on each other](#handles-that-lie-on-each-other) |
| Only the build on a Mac fails | [Errors that only one compiler reports](#errors-that-only-one-compiler-reports) |
| The debug build has no warnings, and the same code fails in the release build | [Warnings that need optimizing](#warnings-that-need-optimizing) |
| Numbers with fractions don't compile on macOS, or are read wrongly in some languages | [Reading fractions](#reading-fractions) |
| Deleting a row of a list moves the keyboard elsewhere, or starts something in that row | [Rows that are going away](#rows-that-are-going-away) |
| A UI test passes on one computer and fails on another | [Unreliable UI tests](#unreliable-ui-tests) |
| Right after start, or after one toolbar replaces another, everything below is drawn or clicked in the wrong place | [Heights that come late](#heights-that-come-late) |
| Creating a window or changing a shortcut gets slower with every new command, and UI tests run into their time limit | [Lists that every button asks for](#lists-that-every-button-asks-for) |
| All tests pass, and the run ends at its time limit | [One time limit for all window tests](#one-time-limit-for-all-window-tests) |
| Two surfaces that touch without being joined can't be changed, or are welded together | [Corners in the same place](#corners-in-the-same-place) |
| Something that is shown while the pointer is on it disappears at once | [Entering before leaving](#entering-before-leaving) |
| UI tests on Windows print nothing | [Test output on Windows](#test-output-on-windows) |
| The wrong item is hidden or marked after another is deleted | [Things known by their place in a list](#things-known-by-their-place-in-a-list) |
| Bambu Studio prints a colored file in one color once a part of it is painted | [Colors beside painting](#colors-beside-painting) |
| A double click on a file opens it a second time, though the app checks for that | [One app for all files](#one-app-for-all-files) |
| A button is outside of a narrow window | [A row that pushed another one out of the window](#a-row-that-pushed-another-one-out-of-the-window) |
| A Python program can't be stopped or watched from inside while a library works | [Python that is busy](#python-that-is-busy) |
| A library called from Python crashes, or gives a wrong result, only sometimes | [Python that lets go too early](#python-that-lets-go-too-early) |
| A folder can't be moved or deleted on Windows right after the program in it was stopped | [Programs that are still ending](#programs-that-are-still-ending) |
| The package starts here but not elsewhere | [Packages that miss a part](#packages-that-miss-a-part) |
| Memory is damaged after an item was destroyed, and the crash comes much later | [Signals during destruction](#signals-during-destruction) |
| A file is lost or empty after a crash or power cut | [Replacing a file safely](#replacing-a-file-safely) |
| Unsaved work of a running app is taken for that of a crashed one | [Finding what a crash left](#finding-what-a-crash-left) |
| A dialog opens again at once, or Qt reports a binding loop, when a state opens it | [Dialogs opened by a state](#dialogs-opened-by-a-state) |
| A dialog looks complete, but its list has more below | [A list that hides what matters](#a-list-that-hides-what-matters) |
| Two names of a file look the same but aren't equal, only on macOS | [Names with accents on macOS](#names-with-accents-on-macos) |
| A model loses its colors if the name of its file has a space | [OBJ materials with a space in the name](#obj-materials-with-a-space-in-the-name) |
| FBX files come out 2.54 or 100 times too small | [Units of FBX files in Assimp](#units-of-fbx-files-in-assimp) |
| The app starts for developers, but not on other Windows computers | [The Visual C++ runtime](#the-visual-c-runtime) |
| Testing a Windows installer costs a long build each time | [Trying an installer without Windows](#trying-an-installer-without-windows) |
| An app sends more about the user than was meant | [What Qt adds to a request](#what-qt-adds-to-a-request) |
| Finding the shortest distance is quick for most shapes and takes minutes for a few | [Surfaces with an even gap](#surfaces-with-an-even-gap) |
| A repair passes its tests, and leaves faults in real files | [Repairs that make new faults](#repairs-that-make-new-faults) |
| Merging what is near shrinks a whole surface to a point | [Near, and near to that](#near-and-near-to-that) |
| A simplified mesh is refused as not solid, though the one before was fine | [Simplifying that leaves faults](#simplifying-that-leaves-faults) |
| A hole is right in Bambu Studio, and solid in another slicer | [Holes that others fill](#holes-that-others-fill) |
| A program that is started with a file opens, but without the file | [A program that was never set up](#a-program-that-was-never-set-up) |
| An object has another filament in Bambu Studio | [The filament of a lone part](#the-filament-of-a-lone-part) |
| A reference result differs only on macOS | [Rounding on ARM](#rounding-on-arm) |
| Smoothing makes a box vanish, or moves parts of a model by many millimeters | [Smoothing counts in triangles](#smoothing-counts-in-triangles) |
| Moving the corners of a solid makes it cross itself, although its outline is fine | [Flat faces that fold](#flat-faces-that-fold) |
| A surface that is laid around a model has rows of teeth along its edges | [Rays that hit the wrong side](#rays-that-hit-the-wrong-side) |
| Something works on a shape, but not after it was turned or saved with fewer digits | [Triangles too thin to have a direction](#triangles-too-thin-to-have-a-direction) |
| A simplified surface is farther away than the limit it was given | [Limits that are averages](#limits-that-are-averages) |
| One file takes minutes and gigabytes, though larger ones are quick | [Specks that nobody sees](#specks-that-nobody-sees) |
| Memory runs out, or an object is nowhere, although every number was checked | [A view without a size](#a-view-without-a-size) |
| Close up, everything disappears, though it is right in front of the camera | [Something far away hides what is near](#something-far-away-hides-what-is-near) |
| A test that compares pixels fails although the picture is right | [Pixels that aren't what was meant](#pixels-that-arent-what-was-meant) |
| A server in a Qt test never gets a request | [Things made before the application](#things-made-before-the-application) |
| Bambu Studio shows a hole, but prints through it | [Slicing without a window](#slicing-without-a-window) |
| Builds cost too much, or stop each other | [Builds that are paid for](#builds-that-are-paid-for) |
| Holes and flat faces are recognized in some files and not in others that look the same | [Shapes in files with few digits](#shapes-in-files-with-few-digits) |
| A step works in the app but not alone, and all tests pass | [Look at results before storing them as right](#look-at-results-before-storing-them-as-right) |
| A tool changes large faces that weren't selected, but only in simple models | [Rules made for small triangles](#rules-made-for-small-triangles) |

## Input

### Letting the user press a shortcut

Qt 6.8. Tested on Linux only so far.

- **Seen:** Shift+1 arrives as "!", so it isn't recognized as the `Shift+1` in a list of shortcuts, and
  conflicts are missed. "+" arrives with Shift on many keyboards. Existing shortcuts start while the
  user wants to press a new one.
- **Cause:** Qt reports the character that the key makes with Shift. Which one depends on the keyboard's
  language. Shortcuts are looked for before a key press reaches an item.
- **Fix:** with Shift, take the digit from the number of the key: the native virtual key on Windows, and
  the native scan code on Linux. For other symbols, leave out Shift. Accept `ShortcutOverride` in the
  item that catches keys. Let Tab and Escape pass, so that the keyboard can always leave, and offer
  lists for those and for people who can't make a gesture.
- **Code:** `src/ui/input_catcher.cc`, `tests/qml/tst_controls.qml`.

### Shortcuts in menus

Qt 6.8.

- **Seen:** items of Qt Quick menus show no shortcut, although their `Action` has one.
- **Cause:** the styles don't draw it. Only native menus, as on macOS, show it, and only the one that
  belongs to the `Action`. A second `Shortcut` with the same keys makes both stop working.
- **Fix:** our own menu item with a label at the right, and a menu that is as wide as its longest item,
  since menus don't grow by themselves.
- **Code:** `src/ui/ActionItem.qml`, `src/ui/ActionMenu.qml`.

### Trackpads on Windows

Qt 6.8, Windows 11. Confirmed on a real computer.

**Seen:** scrolling with two fingers zoomed like a wheel. Shift with two fingers did nothing.
Pinching did nothing. On macOS and Linux, Qt tells the devices apart.

**Cause:**

- Qt reports a trackpad on Windows as a mouse wheel. `QWheelEvent::device()` doesn't help.
- Windows sends pinching as `WM_MOUSEWHEEL` **with Ctrl**. It doesn't arrive as a gesture
  event, so don't wait for a `QNativeGestureEvent`.

**Fix,** in layers, because no single one is certain:

1. Ask Windows while its message is being handled, in a `QAbstractNativeEventFilter`:

   ```cpp
   // message.message is WM_MOUSEWHEEL or WM_MOUSEHWHEEL.
   INPUT_MESSAGE_SOURCE source{};
   const bool is_trackpad =
       GetCurrentInputMessageSource(&source) != 0 && source.deviceType == IMDT_TOUCHPAD;
   const bool has_ctrl = (GET_KEYSTATE_WPARAM(message.wParam) & MK_CONTROL) != 0;
   const bool holds_ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
   const bool is_pinch = has_ctrl && !holds_ctrl;
   ```

2. If Windows doesn't say, look at the size of the steps. A usual wheel moves in multiples of 120, and
   a trackpad doesn't. Keep the answer for half a second, since single steps can happen to be 120. Do
   this on Windows only: elsewhere Qt knows, and good wheels have fine steps too.
3. **Make Ctrl with scrolling zoom,** for both devices. On some computers Ctrl seems to be held during
   a pinch, so step 1 can't recognize it. This is what finally made pinching work, and it is what most
   programs do anyway.
4. Give the user a setting (detect, mouse wheel, trackpad).

**For next time:** start with step 3, which needs no system code. Log what was detected, with the step
size and held keys, so that a user can send the answer instead of describing it.

**Code:** `src/platform/scroll_message.cc`, `src/core/input/scrolling.cc`, `src/ui/scroll_input.cc`

### Which way the pan keys go

**Seen:** the arrow keys seemed reversed to the user.

**Cause:** "right" can move the view or the model, which are opposites. Dragging moves the model with
the pointer, but keys are expected to move the *view*.

**Fix:** keys move the view, dragging moves the model. Plain arrows pan while nothing is selected, so
that nobody has to know a key combination.

### Handles that lie on each other

**Seen:** a test that drags an arrow passed on Linux and failed on a Mac.

**Cause:** seen from the front, a ring lay exactly on the arrow. Both were equally near the pointer,
so rounding, which differs between processors and compilers, chose one.

**Fix:** put the handles in order of importance, and let a later one win only if it is clearly nearer
(0.5 points). In general, never let "the smallest distance" decide between things that can be equal.

**Code:** `HandleAt` in `src/core/view/handles.cc`

## Qt and QML

### Choosing light or dark

**Seen:** asking Qt for the dark color scheme did nothing on Linux without a desktop theme.

**Cause:** Qt passes the wish to the platform's theme, and there was none.

**Fix:** check whether the scheme changed, and otherwise set our own `QPalette`. Set text colors for
the active, inactive and disabled groups separately, or disabled buttons look enabled.

**Code:** `src/ui/user_settings.cc`

### Marking a surface that has colors

- **Seen:** selected faces were tinted in the color of the selection. In an app that also gives colors to
  faces, that looked like paint, and nobody could tell what was chosen from what was done.
- **Cause:** a tint is what a color looks like. It also hides the color below it, so the result of painting
  can't be seen until the selection is gone.
- **First fix, which wasn't enough:** small dots of a fixed size on the screen, with a white rim. Nobody took
  them for paint, but they covered over a third of the surface. Small details were lost, and handles in front
  of them were hard to see.
- **Fix:** let the outline carry the meaning, and leave the inside almost alone: a thick line with a rim in the
  color of the background, thin lines along the triangles, which paint never has, and a tint of only 16%.
  Handles get the same rim. Judge a highlight on a model with fine details, and with the tools that are used
  on it, not on a plain box.
- **Lines on a bent surface** were frayed, since half of their width was inside it. They are now drawn as if a
  few points nearer. In a perspective view, that is one number to add to the depth, whatever the distance.
- **Code:** `src/render/shaders/overlay.frag`, `NearerInClip` in `src/render/viewport_renderer.cc`, `FaceSelection::Border` in `src/core/document/face_selection.cc`

### Gray buttons in dark mode

**Seen:** in dark mode, a radio button that is on looked almost like the others.

**Cause:** the Fusion style draws the dot by mixing colors of the palette. On a dark ground, that is a
gray dot on dark gray. The palette itself was right.

**Fix:** our own indicators. What is on is filled with the highlight color, and also has a white dot or
tick, so that the color isn't the only sign. Look at every kind of control in both modes.

**Code:** `src/ui/ChoiceButton.qml`, `src/ui/TickBox.qml`

### qmllint and types from private modules

**Seen:** `qmllint` didn't know the base of a type made from `QQuickRhiItem`.

**Fix:** declare the base with a small `QML_FOREIGN` struct, and add `DEPENDENCIES QtQuick` to the QML
module.

**Code:** `RhiItemForeign` in `src/ui/viewport.h`

### Small QML surprises

- A list property read in JavaScript is **live**: it changes under a test that saved it. Copy it with
  `Array.from(...)`.
- Two `url` values are objects, so `a !== b` is true even for the same address. Compare
  `a.toString()`.
- `Object.fromEntries` doesn't exist in QML's JavaScript.
- A signal must not have the name of a property in the base type. `left` broke a `TextField`.
- Functions inside functions can't have type annotations.

### A list that hides what matters

- **Seen:** the list of settings to import ended exactly after a group. Nothing showed that more groups
  were below, one of them with a warning.
- **Cause:** Qt's scroll bars are only visible while something moves, and a `ListView` guesses its height
  from the rows it has made so far.
- **Fix:** for short lists, use a `Flickable` with a `Column` and a `Repeater`, and keep the scroll bar
  visible (`ScrollBar.AlwaysOn`) while there is more than fits.
- **Code:** `src/ui/ProfileDialog.qml`

### Dialogs opened by a state

- **Seen:** a dialog that opens when a QML property becomes true reports a binding loop, or opens again
  while it closes.
- **Cause:** opening it changes what the property depends on ("no other dialog is open") inside the
  property's own change handler. The state is also still true at the moment the dialog closes.
- **Fix:** open it with `Qt.callLater()`, check the state again there, and mark it as known when the
  dialog opens, not when it is answered.
- **Code:** `askAboutFile` in `src/ui/Main.qml`

### A row that pushed another one out of the window

- **Seen:** in a narrow window with a large font, the button that scrolls the tools was outside of the window. It
  showed only on the build server for Windows, after the upper row got one more button.
- **Cause:** a `ColumnLayout` is never narrower than the widest minimum of its rows. So a row that doesn't fit also
  widens the others.
- **Fix:** `Layout.minimumWidth: 0` for the upper row.
- **Code:** `src/ui/MainToolBar.qml`

## Compilers

### Errors that only one compiler reports

**Seen:** code that built on Linux failed on macOS or Windows, minutes later and at a cost.

| Compiler | What it refuses or changes |
|---|---|
| Apple Clang | An unused lambda capture |
| Apple Clang | Removed a `malloc` that nobody read, so a test that fills the memory ran forever. Keep the pointer in a `void* volatile` |
| MSVC | `const auto*` for an iterator of `std::array`. It isn't a pointer there. clang-tidy asks for this spelling, so use a loop instead of keeping the iterator. After it happened twice, `tests/array_iterator_test.py` looks for it |
| MSVC | A raw string with a backslash, such as `R"(C:\a)"`, inside of a macro such as `EXPECT_EQ`. It takes the backslash for an escape. Put the text in a variable first |
| MSVC | `near`, `far` and `interface` as names. Windows headers define them |
| MSVC | Text in the source that isn't ASCII, without `/utf-8` |
| GCC | Struct members left out of `{.a = 1}`. Give every member a default value |
| All, differently | Order of evaluation and rounding |

**Fix:** before every push, check the sources with Clang on Linux as well as GCC (`-fsyntax-only` is
enough). It catches most of what Apple Clang does. Let the workflow go on after an error
(`cmake --build … -- -k 0`), so that one run shows them all.

### Reading fractions

**Cause:** `std::from_chars` for `float` and `double` is missing from Apple's library for the older
macOS versions that we support. `strtod` and streams follow the user's language, where the decimal
sign may be a comma.

**Fix:** fast_float for reading. Choose the oldest macOS version on the first day
(`CMAKE_OSX_DEPLOYMENT_TARGET`), so that the compiler reports such things. `std::jthread` and
`std::stop_token` have the same problem.

### clang-tidy and C++20 modules

CMake adds flags for finding modules, which clang-tidy doesn't understand. If there are no modules:
`set(CMAKE_CXX_SCAN_FOR_MODULES OFF)`.

### Warnings that need optimizing

GCC.

- **Seen:** "may be used uninitialized" for a `std::optional` in a loop, and only on the build server.
- **Cause:** GCC looks for this while it optimizes, so a debug build never says it. Here it was wrong: the
  value was only read when there was one, but `value_or()` in a loop hid that from it.
- **Fix:** a plain variable that always has a value, and a `bool` beside it. Before pushing, also build
  with the release preset, since that is what the build server does.
- **Code:** `Viewport::OpeningUnder()` in `src/ui/viewport.cc`.

## Tests

### Rows that are going away

**Seen:** after undo had removed an object, typed letters went to the list and not to the text field.

**Cause:** in Qt Quick, a row that is being removed from a list gets the `index` -1 before it is gone. Its
bindings still run. -1 was also our number for "no row is being renamed", so the row opened its name field,
which took the keyboard.

**Fix:** check `index >= 0` where a row compares its number with one that can be -1.

**Code:** `isRenamed` in `src/ui/ObjectPanel.qml`

### Unreliable UI tests

**Seen:** tests passed on a fast computer and failed on a build server.

**Fix:** wait for the thing itself, never for a time or a fixed number of frames.

| Before | Wait for |
|---|---|
| Looking at a row of a list | `tryVerify(() => list.itemAtIndex(1) !== null)` |
| Pressing keys | `tryVerify(() => window.activeFocusItem !== null)` |
| Clicking something that has just appeared | `waitForPolish(window)`. `waitForItemPolished(item)` ignores the layouts inside it, and a button can still move: here by 174 pixels, so a click was lost on macOS. Also before the third of several quick clicks: without a picture in between, it was lost every time on one size of screen, and never on another |
| What is shown below the pointer | Move again until it is there. On macOS, the system said in between that its own pointer had left the window, so what had just been shown was gone (`pointAt` in `tests/qml/tst_outline.qml`). Moving the pointer out of the item shows the same failure on any system |
| Comparing pictures | `item.update()` and then `waitForRendering(item)`, which waits for the *next* picture. Without the update, it fails if the last one was already drawn, as after waiting for something else |
| Clicking something that is only there while work goes on | Work that takes far longer than the test in *any* build, and that the click ends. 300,000 triangles were enough in a debug build, but were done before the button appeared in the optimized one that CI uses |

A test can also depend on what the computer has. The app asks before a repair that needs more memory than is free,
and only the Mac build server had so little. Turn off such questions in tests that aren't about them. Filling the
memory with another program shows the failure on any computer.

Texts that name keys aren't the same everywhere: Macs say "⌘" for Ctrl. A test that looked for "Ctrl" in a hint failed
only there. Ask the app for the name (`Controls.inputTexts`, `ControlsModel.textOf`).

`keyClick` only reaches the test's own window, not a second one or a system dialog.

Texts are wider on macOS, so what just fits in a window elsewhere can be outside it there, and a click on it
is lost without a message. Scroll to an item before clicking it (`clickTool` in `tests/qml/tst_main.qml`).
A smaller window shows the same failure on any system. The same happened on Windows, whose rows are taller,
when one more plugin made a list longer than its page (`scrollTo` in `tests/qml/tst_plugins.qml`).

### Heights that come late

- **Seen:** after two toolbars were put in a `Column` as the header of the window, a click on the view cube
  right after start hit something else. By hand, all was fine.
- **Cause:** `Column`, `Row` and the layouts arrange their children only before the next picture is drawn. Until
  then the header has no height, and everything below is too high.
- **Fix:** an `Item` whose `implicitHeight` is bound to that of the toolbar that is shown. A binding is
  evaluated at once. This also avoids a first picture that jumps.
- **Code:** `header` in `src/ui/Main.qml`

### Lists that every button asks for

- **Seen:** the UI tests took a little longer with each new command, until they reached their limit of 10 minutes
  on the build computer with Windows. Removing one shortcut took half a second.
- **Cause:** a property of a C++ class held a map with the shortcut of every action, and its getter made that map
  anew. Each menu item and button read the whole map to find its own entry. So the work grew with the square of
  the number of commands, and nothing in QML shows that a property is expensive.
- **Fix:** a getter that QML binds to returns something that is ready. The lists are made once, and again only
  when the inputs are others. The tests of the controls then took 24 s in place of 108 s. A time limit that is
  reached without a hang is a reason to measure first, and not only to raise it.
- **Code:** `CurrentLists()` in `src/ui/controls.cc`

### Entering before leaving

- **Seen:** pointing at a row of a list should mark something in the view beside it, but nothing appeared.
  Moving on to the next row worked.
- **Cause:** when the pointer goes from one item to another, the new one can be told first. Then the old one says
  "the pointer has left", and that cleared what the new one had just shown.
- **Fix:** whoever shows something remembers who asked for it, and only that one can take it away. The same goes
  for the rows of a list. Test it with a pointer that comes from the other item.
- **Code:** `MeshEditTool::Hover` in `src/ui/mesh_edit_tool.cc`, `hoveredRow` in `src/ui/MeshPanel.qml`

### Test output on Windows

A Windows program with a window has no console, so the output of Qt Quick Test is lost. Write it to a
file too, and print that at the end of the workflow, also after a failure:
`-o -,txt -o ui_main.txt,txt`.

### One time limit for all window tests

- **Seen:** the window tests ran into their limit of 10 minutes on Windows, although none of them hung.
- **Cause:** all files were one test with one limit. It took a little longer with each new test, and nobody saw it.
- **Fix:** each file is a test of its own with its own limit, and the list of tests shows how long each one takes.
- **Code:** `ui_test_files` in `tests/CMakeLists.txt`

### Proving that a test works

A test for a fixed bug counts only after it has failed without the fix. The one for overlapping handles
failed in 19 places without it, and in none with it.

### Try real files from several programs

Our own test files all passed. Files from two other programs then showed three faults in a few
minutes: archives that couldn't be copied, IDs left out, and a list in another order. A small tool that
applies one edit to any file, and a list of which package parts changed, was enough.

**Code:** `tools/edit_project.cc`

### Loops that never end

A wrong constant made a search run forever instead of giving a wrong answer. Limit the number of steps
in the test, and run measuring programs with `timeout`.

## Data

### Things known by their place in a list

- **Seen:** with some copies of an object hidden for a while, deleting a visible one made a hidden
  one appear.
- **Cause:** the app remembered the numbers of the hidden copies. Deleting one gives those after it
  other numbers.
- **Fix:** keep the version of the list that the numbers are about, and find the same items in the new
  one. That is cheap here, since old versions of the document never change. An ID for each item is
  better if the design is still open. See `SameCopies()` in `src/core/document/organize.cc`.

## Packaging

### Python that is busy

- **Seen:** nothing in a Python program runs while it is in one long call to a library. So a thread in Python can't
  watch its memory, or whether it should stop.
- **Fix:** a small library with threads of its own, which end the program without asking Python.
- On Windows, such a thread must not wait by reading the standard input. Loading a library, which Python does at any
  import, asks for the kind of the input, and that waits until the reading ends. Ask again and again with
  `PeekNamedPipe()` whether the other side is still there.
- **Code:** `src/worker/watch.cc`, `WaitForInputToEnd()` in `src/platform/process.cc`

### Python that lets go too early

- **Seen:** a closed box was said to have gaps, and the next call crashed Python. The library was right, and the same
  calls worked in another order.
- **Cause:** `library.volume(make_handle().pointer)` with `ctypes`. Once the number is read from the temporary object,
  nothing needs that object any more. Python deletes it at once, and it frees the mesh before the library is called.
- **Fix:** pass the object itself, with a property `_as_parameter_` that gives the pointer. `ctypes` then keeps the
  object until the call returns. The same goes for NumPy arrays: keep them in a variable while `array.ctypes.data` is used.
- **Code:** `_Handle` in `sdk/python/mulciber/solid.py`

### Packages that miss a part

**Seen:** the app started on the developer's computer but not from its package, because a QML module
was missing.

**Cause:** Qt looks for the QML modules in use when configuring, and not again when a QML file starts
to import another.

**Fix:** make that step depend on the QML files (`rescan_changed_qml_files` in `src/CMakeLists.txt`),
and let the workflow start the *package* with Qt hidden, using a command such as `--self-check` that
opens a real file. That also finds missing plugins and helper programs.

### Programs and libraries in a macOS app

Only programs should be beside the app in `Contents/MacOS`, since signing is expected to reject other
files there. So plugins with a manifest go in `Contents/Resources`. We haven't signed an app yet.

### The Visual C++ runtime

- **Seen:** the `.zip` starts on every computer of a developer and in the workflow, but wouldn't on a
  Windows computer without Microsoft's runtime.
- **Cause:** `windeployqt` only adds `vc_redist.x64.exe`, Microsoft's installer for the runtime. Nothing
  starts it.
- **Fix:** put the runtime's DLLs beside the app with CMake's `InstallRequiredSystemLibraries`, and give Qt's
  deploy script `NO_COMPILER_RUNTIME`. The workflow checks that they are there, since it can't notice
  from starting the app.
- **Code:** `packaging/Packaging.cmake`

### Trying an installer without Windows

- **Seen:** each mistake in an installer script costs a build of ten minutes or more.
- **Fix:** Inno Setup and its installers run in Wine. Make a tiny program with MinGW from the same `.rc` file,
  package that, and run the same check script on it (`check_installer.py --wine`). This found that a
  loop had registered only the first of three file types.
- **Limits:** Wine 9 doesn't know the folder for programs of one user (`{autopf}`), so replace that for the
  test. Start it with a clean environment (`env -i`) if it crashes at once.
- **Code:** `packaging/windows/`

### The ending of plugin files

CMake gives a `MODULE` library the ending `.so` on macOS too. Set `SUFFIX` to
`${CMAKE_SHARED_LIBRARY_SUFFIX}`. A generator expression doesn't work there.

## Files

### Signals during destruction

- **Seen:** tests crashed at random places, with "unaligned tcache chunk detected", some time after an item
  was destroyed.
- **Cause:** `~QQuickItem` takes the item out of its window, and emits `windowChanged` for that. The members
  of our own class are gone by then, but a function connected with `this` as its context still runs, as
  the `QObject` is still there. It wrote to a member.
- **Fix:** override `itemChange()`, which no longer reaches our class at that point. In general, don't
  connect an object to a signal of its own base class if the function uses members and the signal can
  come from the destructor.
- **Code:** `Viewport::itemChange` in `src/ui/viewport.cc`

### Replacing a file safely

Write to a new file beside the old one, flush it to the disk (`fsync`, or `FlushFileBuffers` on
Windows), then rename it over the old one. Without flushing, a power cut can leave neither. Follow
links first, or the link itself is replaced. Killing the app 30 times while it saved lost nothing.

**Code:** `src/core/io/replacement_file.cc`

On Windows, a file can't be replaced while it is open, not even by the program that has it open. Close
the original before replacing it with its changed copy.

### Finding what a crash left

- **Problem:** at the start, tell the recovery copy of a crashed app from that of another window that is
  still open. A process number alone isn't enough, since systems use them again.
- **Fix:** one folder for each document, with a `QLockFile` held for as long as it is open. Set
  `setStaleLockTime(0)`: otherwise Qt takes a lock of more than 30 seconds for abandoned. It still
  notices when the process is gone.
- Write the new copy beside the old one, and only then a small file that names it. A crash in between
  leaves the old one.
- Keep what the document needs from its original file, too. Another program may have replaced it by the
  time of the crash.
- **Test:** the test starts itself again as a second process and ends it with `QProcess::kill()`.
- **Code:** `src/ui/recovery_folder.cc`, `tests/ui/recovery_test.cc`

### Names with accents on macOS

- **Seen:** a test that gives the name `projekt é.3mf` to another process gets a different name back,
  only on macOS. Both look the same, and both open the file.
- **Cause:** `QProcess` and `QFile::encodeName` write "é" as "e" with a separate accent there. Finder
  often does so too. Comparing such texts fails.
- **Fix:** compare files with `std::filesystem::equivalent`, not by name. Where text has to be
  compared, use `QString::normalized(QString::NormalizationForm_C)` on both first.
- **Code:** `tests/ui/recovery_test.cc`

### OBJ materials with a space in the name

- **Seen:** an OBJ file loses its colors if its MTL file is called something like `two boxes.mtl`.
- **Cause:** tinyobjloader divides the `mtllib` line at spaces, and asks for each word as a file.
  Programs that write such files, Blender among them, mean the whole line.
- **Fix:** in our `MaterialReader`, put the words together again and try those names too.
- **Code:** `plugins/obj/obj_plugin.cc`, `tests/plugins/export_test.cc`

### Units of FBX files in Assimp

Assimp 6.0.6.

- **Seen:** an FBX file in inches or meters opens as if it were in centimeters.
- **Cause:** Assimp stores `UnitScaleFactor` as a `float` and later asks for a `double`. That fails without
  a message, and the factor stays 1.
- **Fix:** read `UnitScaleFactor` from the scene's metadata as a `float`, and apply it. When updating
  Assimp, check that it isn't applied twice: a test with a file in inches notices that.
- COLLADA files are the opposite: Assimp has applied the unit, and says it nowhere. It is the scale of
  the root node. An app that lets the user correct the unit needs the numbers of the file.
- Also worth knowing: Assimp turns COLLADA, FBX and 3DS files so that y is up, but leaves the others.
  It adds a gray material where a file has none. It names COLLADA nodes by their id unless
  `AI_CONFIG_IMPORT_COLLADA_USE_COLLADA_NAMES` is set. Addresses such as `my%20model.bin` in glTF
  files reach the file system as they are, so decode them there.
- With Visual C++, an app that sets `/utf-8` with `add_compile_options()` can't build Assimp: it looks only
  in `CMAKE_CXX_FLAGS`, and otherwise adds `/source-charset:utf-8`, which is an error together (D8016).
  Set it in `CMAKE_CXX_FLAGS`.
- With Xcode 16, the zlib in Assimp doesn't compile: `_stdio.h` reports an error at `fdopen`, which
  zlib defines as `NULL` for the Mac OS of the 1990s. Compile it with `-Dfdopen=fdopen`.
- **Code:** `plugins/assimp/`, `tests/plugins/formats_test.cc`

### Archives from .NET programs

**Seen:** some 3MF files could be opened but not saved.
**Cause:** .NET writes even small zip files in the format for large ones (zip64). miniz reads them, but
`mz_zip_writer_add_from_zip_reader` refuses to copy from them into a normal archive.
**Fix:** when copying fails, read the entry and add it again.
**Code:** `Package::WriteCopy` in `src/core/io/package.cc`

### Changing XML without disturbing it

Reading a whole XML file and writing it again changes spaces, the order of attributes, and numbers. To
keep everything else exactly as it was, note where each element starts and ends (Expat:
`XML_GetCurrentByteIndex64`) and replace only those bytes. It is also faster for large meshes.

- These positions are in UTF-8. Refuse this way for files in another encoding, or with a `DOCTYPE`.
- New elements must use the prefixes that this file declares, not the usual ones.

**Code:** `src/core/io/model_outline.cc`

### Long names in zip files

miniz cuts off long names in `mz_zip_archive_file_stat`. Ask for the name separately with
`mz_zip_reader_get_filename`.

### Files for Bambu Studio

- Version 2.8.2 says "invalid config" for every 3MF file without print settings. It is harmless, and
  gone from the source of 2.8.3. Look into the other program before searching for a fault in the file.
- It finds shared meshes by their ID and ignores the path. Two files that both have an object 1 are
  fine only until something shares one of them, so give new meshes IDs that are unique in the package.
- Several files refer to objects by their place in the list. That is the order of the build items.
- Text that names an object which doesn't exist can make it refuse the whole project.
- Extra files in the package, such as our own `Metadata/mulciber.json`, are ignored.
- A negative part cuts only the parts that come before it in its object. After them, it is shown as
  usual and cuts nothing, without a warning. `WithHolesAfterParts` in `src/core/io/project_changes.cc`
  puts holes last.

### Colors beside painting

- **Seen:** while reading the code of Bambu Studio, before it could happen to a user: it matches the colors of a 3MF
  file to filaments, but not if any part has `paint_color`.
- **Cause:** it then takes the file as already painted for its filaments. Everything else gets the first one.
- **Fix:** if anything is painted, write everything whose color isn't the first as painted too.
- **Code:** `ForOtherPrograms()` in `src/core/document/palette.cc`.

### Slicing without a window

**Seen:** holes were in the file and Bambu Studio showed them, but it printed through some of them.
Tests that read our own files back all passed.
**Fix:** slice with the real program. NixOS 25.11 has a build of Bambu Studio 2.5 that runs on any Linux
with Nix. `xvfb-run bambu-studio --slice 1 --outputdir <folder> --export-3mf out.3mf <project>` writes
`plate_1.gcode`. Adding up the moves inside a hole then tells whether it is one. It needs a project
with print settings, and refuses files of a newer version. It crashed on three of our samples even
before we changed them, so try the original as well.
**Code:** `tools/edit_project.cc` makes the projects.

## Plugins and helper programs

### Keeping crashes out of the app

Reading a stranger's file in a separate program costs almost nothing: 0.12 s for a million triangles
through a pipe. A crash, a hang or a memory leak then ends only that program.

- Empty the program's error output while waiting for its results, or it can fill up and block.
- Test it with a plugin that crashes, hangs, fills the memory and returns nonsense on purpose.

### Programs that are still ending

- **Seen:** on Windows, removing a plugin right after its tool was turned off failed now and then. A UI test found
  it, and only in some runs.
- **Cause:** Windows doesn't move a folder while a program runs from it or has a file in it open. A program that
  was told to stop still does for some milliseconds.
- **Fix:** try the move again for up to a second before saying that it is in use. Other systems never notice, so
  a test holds a file open to show it.
- **Code:** `MoveOnceFree` in `src/plugins/plugin_package.cc`

## Network

### What Qt adds to a request

Qt 6.8.

- **Seen:** a test that lists every header of our requests found `Accept-Language` with the language of the
  system. Our code never set it.
- **Cause:** `QNetworkAccessManager` adds it by itself. Its usual `User-Agent` also names the browser that
  Qt pretends to be.
- **Fix:** set both to fixed values. Compare the complete list of headers in a test, so that something
  new is noticed too. A test that only looks for what must not be there would miss it.
- **Code:** `RequestFor` in `src/update/update_fetcher.cc`, `SendsNothingAboutTheUser` in
  `tests/update/update_fetcher_test.cc`

### One app for all files

- **Seen:** a file that was open already was opened again by a double click on it. The tests of "a file is open
  only once" had passed, as they asked the app itself.
- **Cause:** Windows and Linux start the app again for each file. Only macOS asks the one that runs.
- **Fix:** the first one holds a lock file and listens on a local socket. A later one sends its files
  there, waits for an answer, and ends. What to take care of:
  - Lock first, then listen. On Windows, two programs can listen under the same name.
  - Several files that are opened together start several apps at once, so a later one must wait until the
    first one listens.
  - After a crash, the socket's file stays on Linux. Whoever has the lock may remove it.
  - Windows lets only the program that the user has just started come to the front. It has to pass that
    on with `AllowSetForegroundWindow`.
  - If there is no answer, start as usual. A program that hangs must not keep files from being opened.
- **Rule:** test what the file manager does by starting the real program twice.
- **Code:** `src/ui/running_app.cc`, `tests/start_again_test.py`

### Things made before the application

- **Seen:** a `QTcpServer` in a UI test listened, but never got a request.
- **Cause:** `QUICK_TEST_MAIN_WITH_SETUP` makes the setup object before the application. Without an
  application there is no event loop to register with, and Qt says nothing.
- **Fix:** make it in `qmlEngineAvailable`.
- **Code:** `tests/ui_test_main.cc`

## Geometry

### Surfaces with an even gap

- **Seen:** the distance between two meshes took 0.01 s for a pin in a hole, and 44 s for a ball in a
  slightly larger ball, in a debug build.
- **Cause:** a tree of boxes skips pairs that are farther than the best so far. With the same gap all
  around, almost every pair is as near as the best, so nothing is skipped.
- **Fix:** a cheap lower limit for each pair of triangles before the exact distance. It is still the slow
  case, so it runs in the background and can be canceled. Try such shapes on purpose.
- **Code:** `LeastBetween` in `src/core/geometry/nearest.cc`

### Shapes in files with few digits

- **Seen:** holes were recognized in our own shapes, and in no file whose coordinates were rounded to
  0.01 mm.
- **Cause:** the normal of a long narrow triangle depends on its shortest side. On the wall of a small
  hole with many sides, rounding turns it by several degrees, so smooth walls seem to have edges.
- **Fix:** ask how far a normal can be wrong, given how far a corner can be off, and allow that much. At a
  side that two triangles share, compare the directions square to it, not the normals. Fit a plane or
  cylinder to many corners, and accept it only if the surface ends there: at edges, or by turning away.
  Otherwise, small flat pieces of any curved surface are taken for faces.
- Test with rounded coordinates and with noise from the beginning. Exact shapes hide all of this.
- **Code:** `src/core/geometry/mesh_features.cc`, `src/core/geometry/surface_fit.cc`

### Repairs that make new faults

- **Seen:** each repair step worked in its own tests. With random damage to simple shapes, about 1 of 6
  results wasn't a solid.
- **Cause:** three of ours, and one of the test. Giving each group of triangles a corner of its own joined
  two holes that touch at a corner into one, whose filling crossed itself. Filling a hole could add a
  triangle that was already there on the other side. A solid that touches itself at an edge can't be
  separated by copying corners alone. And the test itself moved each corner by another random
  distance, so it made shapes that no repair can know.
- **Fix:** leave corners at holes joined until the holes are filled, look for faults again after filling,
  and divide an edge that can't be separated. Try damage of one kind at a time to find the step, and
  no damage at all to check the test.
- **Code:** `src/core/mesh_ops/split_shared/`, `StandardRepair` in `src/core/mesh_ops/runner/repair.cc`

### Empty boxes in a tree

- **Seen:** 2,000 rays into a surface took 6 s, although each only meets a few triangles. All results were right.
- **Cause:** the tree is filled up to a power of two with empty nodes, whose box goes from plus to minus infinity.
  The usual test of a ray against a box sorts both ends of each axis, so to it an empty box was everywhere.
- **Fix:** ask whether the box is empty first. Hollowing used the same rays.
- What only makes something slow isn't found by tests. Time each new use of a shared part once, and compare it with
  what the count of steps should give.
- **Code:** `Meets` in `src/core/geometry/surface_rays.cc`

### Lists that only a real file fills

- **Seen:** the first try of the command line on a real helmet of 4.5 million triangles was ended by the system for
  lack of memory. The app counted 1 GB while it really used over 5 GB, and all tests passed.
- **Cause:** cutting a shell where it crosses itself first lists all crossings. Our models have up to half as many
  as triangles. This one lies in layers and would have had 400 million. The list was an ordinary one, so the memory
  limit didn't see it either.
- **Fix:** give up beyond one crossing for each triangle, and use `BudgetVector` and `MemoryClaim` for whatever
  grows with what is *found*, not only for what grows with the size of the mesh. The repair now takes 50 s and
  0.6 GB.
- An operation that becomes part of Standard must be tried with the largest and worst real files first.
- **Code:** `FindCuts` in `src/core/geometry/outer_surface.cc`

### Simplifying that leaves faults

- **Seen:** the inside of a hollow ball came back with 6.8 million triangles, although it should have been
  simplified to far fewer. A box was fine.
- **Cause:** `meshopt_simplify` left about 50 edges among a million with four triangles instead of two.
  Then the mesh wasn't a solid, and a fallback used the one before. Corners that lie on each other by
  rounding made it worse, since it takes them for one.
- **Fix:** move such corners apart by the smallest step there is. Look for wrong edges after simplifying,
  lock the corners around them, and simplify the original again. Two or three rounds end with none.
- A fallback that works hides a fault: print how often it is used while measuring.
- **Code:** `SimplifiedClosed` in `src/core/geometry/level_surface.cc`

### Holes that others fill

- **Seen:** a box with a hole was a box and a solid cylinder in PrusaSlicer, without a word.
- **Cause:** Bambu Studio keeps what a part is for, such as a hole, in a file of its own inside the 3MF. Others
  skip that file and see only another body.
- **Fix:** give other programs a file with the holes cut. Look at what they made of it, such as the volume, and
  not only at whether they opened it.
- **Code:** `WriteForSlicer()` in `src/plugins/slicer_file.cc`

### A program that was never set up

- **Seen:** Cura started with each of our files and showed nothing, as if it couldn't read them.
- **Cause:** it opens no file at all until a printer was chosen in it. Only its log says so.
- **Fix:** try another program with a file of its own first, and set it up as a user would. Then judge ours.

### The filament of a lone part

- **Seen:** an object that was given filament 8 was sliced with filament 1. Mulciber itself showed it right.
- **Cause:** Bambu Studio ignores the filament of a part if the object has only that one, and takes the
  object's. We wrote only the part's, and read it back in the same way, so our own tests agreed with the mistake.
- **Fix:** write it to the object too, and read it like Bambu Studio does.
- **Rule:** after a change to what is saved, slice a file with Bambu Studio's command line, and compare what it
  used. Reading our own file back proves only that we agree with ourselves.
- **Code:** `Updater::FillObject` in `src/core/io/project_updater.cc`, and `src/core/io/project_reader.cc`

### Rounding on ARM

- **Seen:** simplifying gave 1452 triangles on macOS and 1448 elsewhere, for one of 14 test shapes.
- **Cause:** Clang turns `a + b * c` into one step on ARM, which rounds once instead of twice. That was off for the
  operation, but not for the test that made the shape. Its corners differed in the last digit, and on a shape
  with much symmetry, another of two equal choices won. Changing single digits by hand did the same on Linux.
- **Fix:** `-ffp-contract=off` for all of the core and its tests, not only where the result is made.
- **Trying it on Linux:** `-mfma -ffp-contract=fast` isn't the same, since GCC and Clang join different steps. Writing
  `std::fma` at the suspected place gave exactly the numbers of macOS.
- **Code:** `calculate_alike` in `cmake/CompilerWarnings.cmake`

### Flat faces that fold

- **Seen:** a plate with a round hole was grown, so that the hole nearly closed. The result crossed itself along the
  whole top and in the wall of the hole.
- **Cause:** every corner was in the right place, but the triangles between them weren't. In a flat face, some turn over
  when its outline changes a lot. And a Boolean operation leaves corners in the middle of straight edges. When such an
  edge got shorter, they stayed where they were, beyond its end.
- **Fix:** corners in the middle of an edge are spread along it again, and flat faces with turned triangles get new
  ones from their outline.
- **Code:** `SpreadAlongEdges` and `FillFlatFace` in `src/core/geometry/flat_faces.cc`; the test
  `AHoleCanGetVerySmall` in `offset_surface_test.cc`.

### Triangles too thin to have a direction

- **Seen:** all edges of a part with holes could be rounded. After its corners had moved by 0.0001 mm, the same edges
  had "too little room".
- **Cause:** Boolean operations leave triangles that are thousands of times longer than wide. A little rounding turns
  their normals anywhere, so there were sharp edges in the middle of flat faces. They also leave edges so short that
  rounding decides where they point.
- **Fix:** triangles thinner than 0.002 mm count as part of the larger face beside them. Directions come from the
  nearest point on a surface, and not from the triangle there. Very short edges are left out, and those beside them meet.
  Tests with turned and slightly shaken shapes find such faults quickly. Clean shapes from our own code never do.
- **Code:** `SharpEdges::JoinThinFaces` in `src/core/geometry/sharp_edges.cc`, and `LeaveOutShort` in `round_edges.cc`.

### Smoothing counts in triangles

- **Seen:** at 25 %, a box of 12 triangles shrank to a point. A real model with very uneven triangles moved by
  25 mm, and some corners landed on each other, which gave new faults in files without corner numbers.
- **Cause:** averaging with neighbors knows edges, not millimeters. On a box, the whole shape is only two edges
  long. Across large triangles, a few edges are a long way.
- **Fix:** limit the width by the number of corners of each separate surface. Where edges are longer than usual,
  go only a part of the way in each step. "Usual" is the root mean square: with the middle value, thousands
  of tiny triangles decided, and nothing happened any more. Look for corners that met, as for crossings.
- **Speed:** to know *whether* something crosses, stop at the first crossing. That took 84 s down to 5 s for a
  model that has many already.
- **Code:** `src/core/mesh_ops/smooth/smooth.cc`

### Limits that are averages

- **Seen:** `meshopt_simplify` with a limit of 0.05 mm moved some corners by 0.1 to 0.45 mm. Fixing those
  corners and starting again made it worse beside them. With a smaller limit, far too many triangles were left.
- **Cause:** its error is an average over an area (quadrics). That is good for choosing what goes first, and for
  models on a screen, but it is no promise about any single place.
- **Fix:** use the average for the order only. Remember each corner that is taken out with the triangle nearest
  to it, and allow a step only if all of them stay near enough. Also look from the new surface to the old
  one, and inside large old triangles. Measure the result in another way at the end.
- **Speed:** "is something within this distance?" is much cheaper than "how far is the nearest?", above all if
  the last answer is tried first. That made measuring 4.5 million triangles 20 times faster.
- **Faults in files without corner numbers:** simplifying can give two surfaces that touch the same edge. By
  number both are fine, but STL files join corners by place. Don't make an edge between two places that
  have one already.
- **Code:** `src/core/mesh_ops/simplify/edge_joiner.cc`

### Specks that nobody sees

- **Seen:** repairing a real helmet of 4.5 million triangles ran for over 6 minutes and used 5.9 GB, more
  than estimated. The progress went back and then stood still. Our own test of 2.5 million took 13 s.
- **Cause:** the file had 5,900 closed shells, nearly all under 0.1 mm, that enclose almost nothing, left over
  from merging solids in another program. They cross each other so often that merging them made 684,000
  triangles out of 84,000. The first guess, that cutting out cavities was slow, was wrong. Looking at
  where the running program was, and timing each part, showed the real cause.
- **Fix:** take such specks out before merging, and don't merge anything that thin. A bar takes the
  largest value it has shown.
- **Also found:** the test with specks never ended. Two shells that lie on each other were each around
  the other. What is around something must enclose more, with the number deciding between equal ones.
- **Code:** `src/core/mesh_ops/remove_shells/`, `FindAround` in `src/core/geometry/shells.cc`

### A view without a size

- **Seen:** the app ran out of memory in a small calculation, right after a box was added.
- **Cause:** the camera was set up while the view was 0 pixels wide and high. 0 divided by 0 is not a
  number, and gives no error. It went on into the place of the box, and then into the size of an array.
- **Fix:** a usual width and height until the view has its own. Before a fraction decides how much memory
  or how many steps are needed, check it with `std::isfinite()`. Comparing it doesn't help, since every
  comparison with it is false.
- **Code:** `src/ui/viewport.cc` (`setDocument`), `src/core/document/plates.cc` (`AreaUnder`).

### Something far away hides what is near

- **Seen:** the endless ground vanished when zooming in to a few millimeters, but only far from the
  origin.
- **Cause:** the near plane of the camera was a thousandth of the distance to the farthest thing, to keep
  depth precise. The axes reached kilometers, so everything nearer than some millimeters was cut off.
  Many plates would have done the same.
- **Fix:** the near plane also stays well in front of what the camera looks at. Precision there depends
  almost only on the near plane, so a far plane may be very far.
- **Code:** `ProjectionMatrix` in `src/core/view/camera.cc`; the test zooms from millimeters to
  a kilometer and compares each picture with the last.

## Working

### Pixels that aren't what was meant

- **Seen:** a test counted stripes in a picture, and found some where none were drawn.
- **Cause:** it also counted letters on handles and the facets of a round wall.
- **Fix:** save the picture and look at it before changing the drawing code. Turn off everything else that
  is drawn, and look for what only the wanted thing does: stripes get brighter *and* darker in turn. A loop
  that searches a picture needs an end, or a wrong picture hangs the test.
- **Code:** `tests/qml/tst_measure.qml`

### Builds that are paid for

Builds on macOS and Windows cost minutes in a private repository, as this one was at first.

- Build pull requests only, not `main` as well, and put `[skip ci]` in changes to documents alone.
- `cancel-in-progress` stops the older build at each push. That saves money, but several small pushes
  in a row never finish one. Collect fixes, then push.
- One user with a real computer finds what no build server can: trackpads, graphics cards, and other
  programs opening our files. Give them a package early, and a log that they can send.

### Look at results before storing them as right

- **Seen:** a table of results for later comparison had a box that went from 26 triangles to 58 when shared
  edges were separated. Nothing else had failed.
- **Cause:** a triangle with one corner twice seems to share a side with itself, and was divided at each
  pass. In the app, an earlier step removes such triangles, so the tests of whole repairs never met one.
- **Fix:** the step leaves them out. Read each stored number once and ask if it can be true: closed
  shapes have 2 × corners − 4 triangles for each ball, and volumes can be worked out. Test each step
  alone with input that the steps before it would have cleaned.
- **Code:** `src/core/mesh_ops/split_shared/split_shared.cc`, `tests/core/operation_results_test.cc`

### Rays that hit the wrong side

- **Seen:** wrapping kept every limit in the tests, but a real model got rows of teeth along all edges that go
  inward. The user saw it at once.
- **Cause:** each vertex of the skin looked along its way for the other side of the solid, so that thin walls
  aren't pushed through. In an inward edge, the first thing it met was the *front* of the skin beside it. The
  wall seemed to have no thickness, so the vertex stayed where it was.
- **Fix:** count only places where the ray leaves the solid, by the direction of the triangle that it hits. Two
  more came up on the way: opening places where the skin crosses itself must look at the whole skin, since a
  simplified one hides most of them. And simplifying looks at vertices only, so check its large triangles against
  the skin, or two can lie across an open space.
- **Then only the Mac failed:** a test asked for a sharp edge everywhere, at one angle. ARM rounds differently, and
  one place came out blunt. Turning the shape by a little showed the same on every system, in 5 of 40 cases. Such a
  failure is a hint at a weak spot, not at the Mac. Vary the input before blaming the processor.
- **Prevention:** a largest distance says little about looks. Compare how far most places are off, not only the
  worst, and look at pictures of real models with their edges close up.
- **Code:** `src/core/geometry/surface_rays.cc`, `src/core/mesh_ops/wrap/`, `tests/core/wrap_test.cc`

### Near, and near to that

- **Seen:** merging vertices up to 3 mm apart made one point of a whole side of a box, 20 mm wide.
- **Cause:** each vertex was joined with all that were near, and these with all near to them. On a surface
  whose edges are shorter than the distance, this reaches everything. The tests had only separate groups.
- **Fix:** take the vertices in order. Each one that is left takes those near to itself, and these take no
  others. The result depends on the order, so keep the order fixed. Test with an even grid that is finer
  than the distance.
- **Code:** `src/core/mesh_ops/merge_vertices/merge_vertices.cc`, `tests/core/shape_mesh_test.cc`

### Corners in the same place

- **Seen:** on a repaired model, making even triangles changed nearly nothing in some areas, and took minutes.
- **Cause:** STL files have no numbers for corners, so corners in the same place count as one. But the repair had
  separated surfaces that only touch, by giving each its own corners there. Taking these for one again made edges
  with four triangles, which must not be changed.
- **Fix:** look at the edges in both ways, and use the numbers of the mesh if that gives fewer edges without
  exactly two triangles.
- **Code:** `NumbersForEdges()` in `src/core/geometry/joined_vertices.cc`, `CheckMesh()` in `src/core/geometry/mesh_check.cc`

### Rules made for small triangles

- **Seen:** rebuilding an area worked at every place of a dense scan. In a box, the sides beside the area were
  rebuilt too, though they weren't selected.
- **Cause:** to get a smooth outline, triangles with two edges in the area were added to it. In a scan these are
  tiny. In a box, one is half of a side. Areas that count as small beside the precision had the same problem: with
  a coarse one, everything was small.
- **Fix:** measure in millimeters and in relation to the area, not by how triangles lie to each other. Test with
  the coarsest model as well as with a dense one.
- **Code:** `TidySelection()` and `SmallIslands()` in `src/core/mesh_ops/wrap/area.cc`, `RebuildAreaTest` in
  `tests/core/wrap_test.cc`

### What is covered completely crosses nothing

- **Seen:** giving a surface a second side showed no crossings any more, but after resolving, some triangles of
  the old surface were gone.
- **Cause:** the check looked for triangles that cross each other. A small triangle that is completely inside the
  new wall doesn't touch any other, so it was in no pair, though it is not on the outside.
- **Fix:** also check that every old triangle is still on the outside, and look along a ray from each lost one for what
  covers it.
- **Code:** `LostFronts()` and `CoveringFronts()` in `src/core/mesh_ops/thicken/thicken.cc`

### Touching isn't open

- **Seen:** two closed boxes that share an edge got hollowed out, since they counted as open surfaces.
- **Cause:** an edge with more than two triangles has no clear neighbors, so shells are split there, and each part
  looked as if it ended there.
- **Fix:** count the sides of each shell on that edge by their direction. If they cancel each other out, the shell
  is closed there.
- **Code:** `FindOpen()` in `src/core/geometry/open_shells.cc`

### Try the risky part first

Small experiments before the code that depends on them ([roadmap](roadmap.md#try-these-first)) answered
the largest questions early: drawing 5 million triangles, and rewriting another program's
files. Write down the question, the result, and what to do if it fails.
