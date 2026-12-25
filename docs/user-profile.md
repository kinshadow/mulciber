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
| Units, snapping, plate size, appearance, language | Recent files |
| Controls: only what differs from the defaults, and saved sets | Window size and position |
| Repair scripts the user made; memory limit | Recovery copies, logs, caches |
| Answers remembered for imports, and settings of plugins | The plugins themselves |
| Which plugins are turned on or off | Passwords or keys. Mulciber has none |
| Update choices | When the last update check was |
| Path to the slicer, one for each operating system | |

The right column belongs to one computer, or changes without the user deciding it. It is kept in the
app's local data folder, and losing it does no harm.

```xml
<?xml version="1.0" encoding="UTF-8"?>
<mulciberProfile version="1">
  <general units="mm" appearance="system" language="system"/>
  <snapping distance="1" angle="15"/>
  <controls preset="mulciber">
    <orbit center="selection-then-pointer" speed="1.2" reverseVertical="false"/>
    <action id="camera.pan">
      <input>Middle+Drag</input>
      <input>Space+Left+Drag</input>
    </action>
    <action id="view.isolate"/>  <!-- No input -->
  </controls>
  <repair memoryLimitMiB="4096" showProgress="true">
    <script name="My scans">
      <step operation="stitch" version="1" distance="0.05"/>
      <step operation="fill_holes" version="1" method="curved"/>
    </script>
  </repair>
  <slicer>
    <path os="windows">C:\Program Files\Bambu Studio\bambu-studio.exe</path>
  </slicer>
  <plugins>
    <plugin id="io.github.example.foo" enabled="true"/>
  </plugins>
  <updates check="true" channel="stable"/>
</mulciberProfile>
```

- UTF-8, with a decimal point whatever the system's language, and lengths in millimeters (F3).
- `Ctrl` in an input means Command on macOS, so that one file fits all systems.
- `version` rises when the layout changes. The layout is defined in `docs/profile.xsd`, written with
  the code in M1.

## Reading

- **A missing value** means the default. **A wrong value** means the default, with a note.
- **Unknown elements** are kept and written back. A profile shared with a newer version of Mulciber
  then loses nothing.
- **An older version** is updated when next saved, and a copy of the old file is kept.
- **A damaged file** is never overwritten. It is renamed, the last good copy is used, and the user
  is told.
- **What doesn't fit this computer** stays in the file and isn't used: a missing plugin, a slicer
  that isn't there, or a memory limit larger than the memory.
- DTDs and external entities are refused (SC3).

## Writing

- The whole file is written beside the old one, then replaces it. One earlier copy is kept.
- If the file changed on disk since it was read, by another window or a sync service, only the
  settings changed here are applied to the new version. If both changed the same one, the latest
  wins.
- Changes made to the file by others are noticed and used without a restart.
- A read-only file works. The settings window says that changes last until the app closes.

## Sharing

**Export** writes all of it, or chosen sections such as controls or repair scripts, in the same
format. **Import** shows what will change, and adds to or replaces the current settings. There is
one format, so sets of controls and repair scripts need no file types of their own.

A profile from someone else can hold the path of a program, as the slicer. Importing never accepts
such a path without asking (CF13).

## For developers

- `src/core/profile/` reads and writes it with pugixml, without Qt. `ui/` gets typed settings and
  change signals.
- Qt's `Settings` and `QSettings` aren't used. They would put settings in the Windows registry and
  other places. This is a deliberate difference from the desktop standard.
