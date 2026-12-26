# Installing and updating

Requirements: IN1–IN10 and UP1–UP12 in [`requirements.md`](requirements.md#installing).

## Packages

| Platform | Main package | Also | Due |
|---|---|---|---|
| Windows | Installer (`.exe`), made with Inno Setup | `.zip` to unpack and run | M2 |
| macOS | `.dmg`: drag to Applications. One app for Intel and Apple silicon | | M8 |
| Linux | AppImage: one file to download and run | `.tar.gz` | M8 |

**Every Windows release has both packages,** previews included: `Mulciber-<version>-windows-x64.exe` to
install, and `Mulciber-<version>-windows-x64.zip` to unpack and run from any folder. Both are made from
the same build, and the workflow starts the app from each of them. A release without one of them fails.

The `.dmg` and the AppImage are what users of those systems expect in place of an installer. The
workflow makes all of them from M0, so that packaging faults show early.

**Why Inno Setup:** it can install without administrator rights, and its license allows free use. WiX was
the other candidate, but its ready-made releases require a fee from users with a certain revenue. CPack
could run Inno Setup, but `packaging/windows/mulciber.iss` is easier to read than the options for it, and
takes its files from the unpacked `.zip`, so that both packages always have the same.

## The Windows installer

1. License, then **for me only** (at first; no administrator rights) or **for everyone**
2. Folder
3. Choices: Start menu, desktop shortcut, "Open with" for 3MF, STL and OBJ
4. Install, then start

- It never takes over a file type by itself. It adds Mulciber to "Open with", and Windows asks the
  user about the default. Bambu Studio users usually want to keep 3MF as it is.
- It includes the Visual C++ runtime as files beside the app, the included plugins, and license texts.
- Installing over an older version updates it and keeps the choices.
- If Mulciber is running, it asks the user to close it, and never does that itself, so that unsaved work
  can be saved. Without questions, it stops with an error instead. A mutex that the app holds shows it.
- Uninstalling removes everything it installed. It keeps the profile and installed plugins, unless
  the user ticks a box to remove them. It never deletes a profile that is somewhere else because of
  `MULCIBER_PROFILE`.
- `/SILENT` and similar switches work, for scripts and for updates. To uninstall without questions and
  also delete the settings: `unins000.exe /VERYSILENT /REMOVEDATA=1`.
- `packaging/windows/check_installer.py` installs, updates and uninstalls it in the workflow, and compares
  the files and the registry before and after.

## Updating from GitHub

### What the user sees

- On first start: "Check for updates? Mulciber asks GitHub once a day whether there is a new
  version. Nothing about you or your files is sent." **Yes** or **No**. Nothing is contacted before
  an answer.
- **Help → Check for Updates…** works either way.
- When there is one, a notice above the status bar, never a dialog: "Mulciber 1.3 is available."
  **What's new**, **Update**, **Later**, **Skip this version**.
- **Update** downloads in the background with progress and Cancel. Then **Restart to update**, or it
  waits until the app is next closed.
- Unsaved work is handled as for closing the app (DO3), and open files are opened again.
- After a failure, the old version still works, and the message says what to do.

| Setting | Choices | At first |
|---|---|---|
| Check for updates | Yes or no | Asked |
| Download updates by itself | Yes or no | No |
| Channel | Stable, or preview | Stable; preview if a preview was installed |

### How it works

```
GitHub release v1.3.0
├── Mulciber-1.3.0-windows-x64.exe and .zip, .dmg, .AppImage, …
├── update.json       # version, notes, and the name, size and SHA-256 of each package
└── update.json.sig   # our signature
```

1. Get `update.json` and its signature from the latest release in `mulciber-releases`. This is a plain
   download over HTTPS, and needs no GitHub account or token.
2. Check the signature with the public key that is built into the app. Refuse it if it is wrong.
3. Compare versions. Never offer an older or equal one.
4. Download the package, and compare its size and SHA-256.
5. Install:

| Platform | Step |
|---|---|
| Windows | Run the installer silently, with the same choices. Asks for rights only if installed for everyone |
| macOS | Replace the app after checking its Developer ID signature. Look at Sparkle (MIT) before writing our own |
| Linux AppImage | Replace the file, keeping the old one until the new one has started |
| `.zip`, `.tar.gz`, or a folder we can't write to | Show the download page |

The preview channel looks at GitHub's list of releases, since "latest" leaves out previews.

**Why our own signature as well as HTTPS:** it still protects users if someone gets into the GitHub
account and replaces a file. It works only if the private key isn't on GitHub. It is therefore kept
off line, and each release is signed by hand. This is in addition to the signing that Windows and
macOS ask for.

### Limits

- **The releases must be public,** because the app can't download from a private repository without a
  token, and a token must never be in the app. See [Two repositories](#two-repositories).
- **Turned off** when someone else does the updating: a build option for package managers, and a
  file beside the app for administrators. The settings window says so.
- **Plugins** that the user installed aren't updated. The app says if an update no longer supports
  one.
- Uses the system's proxy settings.

### Two repositories

| Repository | Visible to | Holds |
|---|---|---|
| `kinshadow/mulciber` | Private | Source, specifications, workflow |
| `kinshadow/mulciber-releases` (suggested name; create before the first preview, M2) | Everyone | Packages, `update.json` and its signature, release notes, license texts, how to get the source of the LGPL libraries, and from M8 the plugin header, examples and documentation |

To release: the private workflow builds the packages; they are downloaded, `update.json` is made and
signed offline, and both are uploaded to a draft in the public repository. The draft is tried, then
published. The workflow needs no access to the public repository, so there is no token to lose.

`packaging/releases/` holds the front page of the public repository and the notes for each version. To
release a preview, as long as there is no updater:

1. Set the version in `CMakeLists.txt`, and write `packaging/releases/<version>.md`.
2. Merge, and download `mulciber-Windows` from the build of the pull request. It has the installer, the
   `.zip` and `SHA256SUMS.txt`.
3. Try both packages by hand, once on a computer without developer tools.
4. In the public repository, update `README.md` from `packaging/releases/README.md` if it changed. Open
   every link in it.
5. Make a draft release `v<version>` there, marked as a preview, with the three files and the notes.
   Download the installer from the draft and compare its checksum. Then publish.
6. Tag the merged commit `v<version>` in the private repository.

The address of the public repository is built into the app. Moving it later would cut off installed
versions, so its name must be settled before the first version with updates (M3).

### Code

`src/update/` holds it, uses Qt Network, and is the only place that may (SC1). Installing is behind
one interface in `src/platform/`. Leaving the updater out of the build leaves out Qt Network too.
