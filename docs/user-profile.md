# User profile

Everything a user can configure is in **one XML file**. Copy it to another computer, or keep it in a
synced folder, and Mulciber behaves the same there. Requirements: CF1–CF14 in
[`requirements.md`](requirements.md#user-profile).

## Where it is

The first of these that is given wins:

1. The command line: `--profile <path>`
2. The environment variable `MULCIBER_PROFILE`
3. `profile.xml` in the folder that `StandardPaths` gives for the app's settings

| The path given is | Then |
|---|---|
| An existing file | It is used |
| A folder that exists | `profile.xml` in it is used, and created if missing |
| A file that doesn't exist, in a folder that does | It is created |
| A relative path | Refused, since it would depend on where the app was started |
| Not reachable, such as an unplugged drive | A message names the path and where it came from. **Try again**, or **Use defaults for now**, which saves nothing |

It never falls back to the usual place without saying so. Otherwise a user could change settings in
one file and wonder why the other didn't change. The settings window shows the path in use and what
chose it, with buttons to show the file and to copy its path.

## What is in it

| In the profile | Not in the profile |
|---|---|
| Units, snapping, painting when cutting, colors to choose from, plates (default and own sizes, use, looks), ground, appearance, language | Recent files |
| Controls: only what differs from the defaults, also for tools of plugins, and saved sets | Window size and position |
| Repair scripts the user made; memory limit | Recovery copies, logs, caches |
| Answers remembered for imports, and settings of plugins | The plugins themselves |
| Which plugins are turned off, and which opens or exports a format | Passwords or keys. Mulciber has none |
| Update choices | When the last update check was |
| Slicer, and a command line for each one and each operating system | |

The right column belongs to one computer, or changes without the user deciding it. It is kept in the
app's local data folder, and losing it does no harm.

These work now, and are defined in [`profile.xsd`](profile.xsd):

```xml
<?xml version="1.0" encoding="UTF-8"?>
<mulciberProfile version="1">
  <general appearance="system" units="mm" />
  <view showFaults="true" showDimensions="true" showCube="true" showToolNames="true" showTooltips="true"
        style="shaded" shading="flat" projection="perspective" mode="preview"
        overhangAngle="30" thinWall="0.8" listWidth="280" /> <!-- mode: or design. listWidth 0: only pictures -->
  <undo memoryMiB="1024" />
  <repair memoryLimitMiB="0" warnAboutMemory="true" showProgress="true"> <!-- 0: no limit -->
    <script name="My scans">
      <step operation="stitch" version="1" distance="0.05" />
      <step operation="fill_holes" version="1" is_curved="1" />
    </script>
  </repair>
  <cutting keepPainting="true" newSurfaces="object" filament="1" /> <!-- Or cutter, or filament -->
  <colors list="#d32f2f #1976d2"> <!-- To choose from. None: the usual ones -->
    <light selection="#4070d0" background="#ffffff" /> <!-- In the view. The others are the usual ones -->
    <dark selection="#00a0ff" />
  </colors>
  <snapping distance="1" angle="15" toGrid="false" toObjects="true" />
  <screwHoles allowance="0.2" /> <!-- Added to their widths -->
  <plates margin="5" gap="5" addPlates="true" showGrid="true" gridStep="10" showNames="true"
          showSize="true" showHeight="false" color="#1a2b3c"> <!-- No color: the usual one -->
    <default width="256" depth="256" height="250"> <!-- Of new documents -->
      <blocked left="0" front="0" width="18" depth="28" />
    </default>
    <plate name="My delta" width="240" depth="240" height="300" round="true" />
  </plates>
  <ground showGrid="true" showAxes="true" showLabels="true" showOrigin="true" step="0"
          showFrontGrid="false" showSideGrid="false" origin="corner" /> <!-- 0: follows the zoom -->
  <controls>
    <orbit center="selection-then-pointer" speed="1.2" reverseVertical="false" />
    <pan speed="1" reverse="false" />
    <zoom speed="1" reverse="false" />
    <scrolling means="detect" />
    <action id="camera.pan">
      <input>Middle+Drag</input>
      <input>Alt+Left+Drag</input>
    </action>
    <action id="view.isometric" /> <!-- No input -->
  </controls>
  <updates check="yes" channel="preview" download="false" skip="0.2.0" />
  <slicer use="orcaslicer"> <!-- bambu-studio, orcaslicer, prusaslicer, cura, or custom with a name="…" -->
    <command os="windows" slicer="orcaslicer" send="stl">"D:\Orca\orca-slicer.exe" {file}</command>
  </slicer>
</mulciberProfile>
```

These come with the features that need them:

```xml
  <general units="mm" language="system" />
  <snapping distance="1" angle="15" />
  <plugins>
    <plugin id="io.github.example.foo" enabled="false" />
    <open extension="ply" plugin="io.github.example.bar" />
  </plugins>
```

- The Controls page changes inputs. They can also be changed in the file, while Mulciber is closed. The
  IDs of actions are in `src/core/input/input_map.h`.
- If an input is given to an action, it is taken from the action that has it by default. If two
  actions in the file have the same one, the first by ID gets it.
- A repair script is used whole or not at all: one with a wrong number is left out, with a note. A step that this
  version doesn't know is kept, but the script can't be run then.
- Only what was changed is written, so a new profile is nearly empty.
- UTF-8, with a decimal point whatever the system's language, and lengths in millimeters (F3).
- `Ctrl` in an input means Command on macOS, so that one file fits all systems.
- `version` rises when the layout changes. `tests/data/profile_v1.xml` has every
  setting of version 1, and later versions must still read it.

## Reading

- **A missing value** means the default. **A wrong value** means the default, with a note.
- **Unknown elements** are kept and written back. A profile shared with a newer version of Mulciber
  then loses nothing.
- **An older version** is updated when next saved, and a copy of the old file is kept.
- **A damaged file** is never overwritten. It is renamed to `profile.xml.damaged`, the earlier copy
  is used, and the user is told.
- **What doesn't fit this computer** stays in the file and isn't used: a missing plugin, a slicer
  that isn't there, or a memory limit larger than the memory.
- DTDs and external entities are refused (SC3).

## Writing

- The whole file is written beside the old one, then replaces it. One earlier copy is kept,
  as `profile.xml.bak`. Deleting `profile.xml` gives the defaults again; the copy isn't used then.
- If the file changed on disk since it was read, by another window or a sync service, only the
  settings changed here are applied to the new version. If both changed the same one, the latest
  wins.
- Changes made to the file by others are noticed within seconds and used without a restart. What was
  changed here and isn't saved yet is kept. A file that is only half written is left alone.
- A read-only file works. The settings window says that changes last until the app closes.

## Sharing

All of this is in **Settings → Profile**. There is one format, so sets of controls and repair scripts
need no file types of their own.

**Modify → Repair Scripts** saves one script in such a file, and adds the scripts of a file to those that are
there. None is replaced: one with a known name gets a number.

Sets of controls are also saved and loaded in **Settings → Controls**. Such a file is a profile with only
the group `inputs`. A [preset](ui.md#presets-files-and-trying-out) isn't named in the profile: its
inputs are copied, so a later version that changes a preset doesn't change them.

- **Export** writes all of it or chosen groups: general, what the view shows, steps, plates, moving
  the view, controls, plugins, and the slicer. The file names its groups in the attribute `sections`, and has their
  settings even if they are the defaults. For controls, only what differs from the defaults is in it.
- **Import** shows for each group what would change, and which entries aren't understood. Any profile can
  be imported, so also a `profile.xml` from another computer. Dropping one on the window starts it.
- What the file doesn't mention in a chosen group gets its default, or stays as it is; the user chooses.
  An input that the file gives to an action is taken from the action that has it.
- A profile from someone else can hold a command line, for the slicer. That group isn't chosen at
  first, and has a warning (CF13).
- **Reset** gives chosen groups their defaults, and shows what would change.
- Versions up to 0.2.0 wrote the slicer as `<path os="windows">`. It is read as the command line of the slicer
  `custom`, and replaced when that changes.
- Elements that this version doesn't know aren't exported or imported. Copying the file keeps them.

## For developers

- `src/core/profile/` reads and writes it with pugixml, without Qt. `ui/` gets typed settings and
  change signals.
- Qt's `Settings` and `QSettings` aren't used. They would put settings in the Windows registry and
  other places. This is a deliberate difference from the desktop standard.
