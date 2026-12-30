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
3. Choices: Start menu, desktop shortcut, "Open with" for 3MF, STL, OBJ and the other formats of M3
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

- On first start, the notice above the status bar asks: "Look for updates? Mulciber would ask GitHub
  once a day whether there is a new version. Nothing about you or your files is sent." **Yes** or
  **No**. Nothing is contacted before an answer.
- **Help → Check for Updates…** works either way.
- When there is one, a notice in the same place, never a dialog: "Mulciber 1.3.0 is available."
  **What's new**, **Update**, **Later**, **Skip this version**.
- **Update** downloads in the background with progress and Cancel. Then **Restart to update**, or it
  waits until the app is next closed.
- Unsaved work is handled as for closing the app (DO3), and open files are opened again.
- After a failure, the old version still works, and the message says what to do. Being offline is only
  mentioned if the user asked for the check.

| Setting | Choices | At first |
|---|---|---|
| Check for updates | Yes or no | Asked |
| Download updates by itself | Yes or no | No |
| Offer previews too | Yes or no | Yes, until 1.0 (D42) |

### How it works

```
GitHub release v1.3.0
├── Mulciber-1.3.0-windows-x64.exe and .zip, .dmg, .AppImage, …
├── update.json       # version, notes, and the name, size and SHA-256 of each package
└── update.json.sig   # our signature
```

1. Get `update.json` and its signature from the newest release in `kinshadow/mulciber`. This is a plain
   download over HTTPS, and needs no GitHub account or token.
2. Check the signature with the public keys that are built into the app. Refuse it if it is wrong, or if
   the version isn't the one that the release is named after.
3. Compare versions. Never offer an older or equal one.
4. Download the package, and compare its size and SHA-256. Compare them again right before installing.
5. Install:

| Platform | Step |
|---|---|
| Windows | Run the installer silently, with the same choices. Asks for rights only if installed for everyone |
| macOS | Replace the app after checking its Developer ID signature. Look at Sparkle (MIT) before writing our own |
| Linux AppImage | Replace the file, keeping the old one until the new one has started |
| `.zip`, `.tar.gz`, or a folder we can't write to | Show the download page |

On Windows, the app starts the installer while it closes. `/UPDATE=1` makes the installer wait for that,
and `/STARTAPP=1` and `/OPENFILE=` start the new version with the same file. A download is kept in the
app's local data folder, and removed by a later start.

With previews, the app looks at GitHub's list of releases, since "latest" leaves them out. It takes only
the version number from there, never an address. A release without `update.json.sig` isn't offered.

Requests name the app but not its version, the system or the language.

**Why our own signature as well as HTTPS:** it still protects users if someone gets into the GitHub
account and replaces a file. It works only if the private key isn't on GitHub. It is therefore kept
off line, and each release is signed by hand. This is in addition to the signing that Windows and
macOS ask for.

### Limits

- **The releases must be public,** because the app can't download from a private repository without a
  token, and a token must never be in the app. See
  [Making a release](#making-a-release).
- **Turned off** when someone else does the updating: `-DMULCIBER_UPDATES=OFF` when building, for package
  managers, and an empty file named `no-updates` beside `mulciber.exe`, for administrators. The settings
  window says so.
- **Without a public key** in `src/update/public_keys.h`, the app can't check updates and shows the
  download page instead.
- **Plugins** that the user installed aren't updated. The app says if an update no longer supports
  one.
- Uses the system's proxy settings.

### Making a release

Source, issues and downloads are in one public repository, `kinshadow/mulciber` (D27). The installer, the
portable `.zip` and `SHA256SUMS.txt` are separate downloads.

1. Set the version in `CMakeLists.txt`, and write `packaging/releases/<version>.md`. Open every link in
   `README.md`.
2. Try both packages from the build of that pull request by hand, once on a computer without developer
   tools. Then merge.
3. In the Actions tab, run the workflow `desktop` on `main` with **Make a draft release** ticked. It builds
   again, and makes a draft with the three files, `update.json` and the notes, marked as a preview. If
   GitHub has no free Mac, that build ends without a step, and there is no draft. **Re-run failed jobs**
   then goes on from there.
4. Sign it, as below, and add `update.json.sig` to the draft. Without that, nobody is offered it.
5. Install from the draft, compare the checksum, and publish it. Only that makes the tag `v<version>`.

### The keys for updates

`tools/sign_update.py` needs only Python 3.10 or later, from [python.org](https://www.python.org/). Read
it before using it. The keys belong on a USB stick or another place that isn't synchronized with
anything, with a copy in a second place.

Once, on the owner's computer, make two keys: the one to use, and a spare in case the first is lost or
stolen. Each asks for a passphrase of its own.

```bash
python sign_update.py new-key E:\mulciber-key-1.json
```

```bash
python sign_update.py new-key E:\mulciber-key-2.json
```

Each shows a public key of 64 letters and digits. Those two go into `src/update/public_keys.h`, and may
be seen by anyone. **The files and passphrases stay with the owner** (SC5): never in the repository, in an
issue, in a chat or on GitHub.

For each release, put the installer, the `.zip` and `update.json` from the draft into a folder, and try
the installer. Then:

```bash
python sign_update.py sign C:\release E:\mulciber-key-1.json
```

It compares the packages with `update.json` before it signs. Add the new `update.json.sig` to the draft.

If the first key is lost or stolen, sign the next release with the spare one. That release has a new
spare key in place of the old first one.

The address of the repository is built into the app. Moving it later would cut off installed versions.

### Code

`src/update/` holds it, uses Qt Network, and is the only place that may (SC1). Installing is behind
one interface in `src/platform/`. `tests/update/network_use_test.py` checks that nothing else uses the
network. Qt Quick itself needs Qt Network, so the library is in the package in any case.
