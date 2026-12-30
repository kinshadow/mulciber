# Mulciber

<img src="packaging/icon/mulciber.png" width="128" alt="An anvil with a glowing top">

A 3D model viewer and editor for people who 3D print. It offers the simple solid editing of
Microsoft 3D Builder (basic shapes, merge, subtract, intersect, split), and opens and saves Bambu
Studio 3MF projects without losing their plates, filaments, painting or print settings. It also opens
STL, OBJ, PLY, glTF, COLLADA, FBX, 3DS, OFF and SVG files, and exports STL, OBJ, PLY and glTF. It runs on
Windows 10 (version 1809 or later) and Windows 11, 64-bit. macOS and Linux are built and tested too,
and will be released later.

[`docs/`](docs/README.md) says how it works and what is planned. [`samples/`](samples/README.md) has a
model to try: the anvil from the icon.

**[Download the newest version](https://github.com/kinshadow/mulciber/releases)**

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
Get-FileHash .\Mulciber-0.2.0-windows-x64.exe
```

If it is the same, choose **More info**, then **Run anyway**.

## Converting files without a window

`mulciber-cli` is in the same folder as the app:

```powershell
.\mulciber-cli.exe convert model.dae model.stl
```

It reads every format that the app opens, and writes 3MF, STL, OBJ, PLY and glTF. `--unit in` tells the
unit of a file that doesn't have one, `--up y` stands a model up that lies on its side, and
`--overwrite` replaces an existing file.

## What it sends

Nothing about you or your files. Mulciber can ask GitHub once a day whether there is a new version, and
asks you before it does that for the first time. It uses the network for nothing else.

## Problems and ideas

Please open an [issue](https://github.com/kinshadow/mulciber/issues), with the version from
**Help > About Mulciber**. The log (**Help > Show Log File**) helps, and has no names or contents of
your files.

## Build it yourself

Needs CMake 3.28 or later, Ninja, a C++20 compiler (Visual Studio 2022, Xcode or GCC 13), and Qt
6.8 or later with the **Qt Shader Tools** module. The other libraries are downloaded while
configuring. Tell CMake where Qt is, for example:

```bash
export CMAKE_PREFIX_PATH=~/Qt/6.8.3/gcc_64
```

On Windows, set the same variable to a path such as `C:\Qt\6.8.3\msvc2022_64`, and work in the "x64
Native Tools" command prompt.

```bash
cmake --preset debug
```

```bash
cmake --build --preset debug
```

```bash
ctest --preset debug
```

## Package

Builds a `.zip`, `.dmg` or `.tar.gz` for the system it runs on, with Qt included:

```bash
cmake --preset release
```

```bash
cmake --build --preset release
```

```bash
cpack --preset release
```

On Windows, unpack the `.zip` and make the installer from it with
[Inno Setup](https://jrsoftware.org/isinfo.php) 6.3 or later:

```bash
ISCC /DSource=C:\path\to\Mulciber-0.2.0-windows-x64 packaging\windows\mulciber.iss
```

See [`docs/requirements.md`](docs/requirements.md) for what must work on every platform.

## License

Mulciber is under the [Apache License 2.0](LICENSE). The licenses of everything in it are in the
`licenses` folder of the package, and in **Help > About Mulciber**.

Mulciber uses Qt 6.8.3 under the GNU Lesser General Public License, version 3. Qt is in files of its
own, which you may replace with your own build of the same version. Its source code is at
[download.qt.io](https://download.qt.io/archive/qt/6.8/6.8.3/single/).

Mulciber is not connected with Bambu Lab or Microsoft.
