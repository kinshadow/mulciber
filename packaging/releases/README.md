# Mulciber

View and edit 3D models for printing. Mulciber opens, edits and saves Bambu Studio projects
(3MF), and also opens STL and OBJ files. It runs on Windows 10 (version 1809 or later) and Windows 11, 64-bit.

**[Download the newest version](https://github.com/kinshadow/mulciber-releases/releases)**

| File | For |
|---|---|
| `Mulciber-…-windows-x64.exe` | Installing. Needs no administrator rights |
| `Mulciber-…-windows-x64.zip` | Unpacking and running from any folder. Start `bin\mulciber.exe` |

These are previews. **Keep a copy of projects that matter to you.**

## Windows warns about the file

Previews are not signed yet, so Windows may say that it protected your PC, or that the publisher is
unknown. To see that your file is the one from here, compare its checksum with `SHA256SUMS.txt` in the
same release:

```powershell
Get-FileHash .\Mulciber-0.1.0-windows-x64.exe
```

If it is the same, choose **More info**, then **Run anyway**.

## What it sends

Nothing. This version doesn't use the network.

## Problems and ideas

Please open an [issue](https://github.com/kinshadow/mulciber-releases/issues), with the version from
**Help > About Mulciber**. The log (**Help > Show the log file**) helps, and has no names or contents of
your files.

## Licenses

Mulciber is under the Apache License 2.0. The licenses of everything in it are in the `licenses` folder
of the package, and in **Help > About Mulciber**.

Mulciber uses Qt 6.8.3 under the GNU Lesser General Public License, version 3. Qt is in files of its
own, which you may replace with your own build of the same version. Its source code is at
[download.qt.io](https://download.qt.io/archive/qt/6.8/6.8.3/single/).

Mulciber is not connected with Bambu Lab or Microsoft.
