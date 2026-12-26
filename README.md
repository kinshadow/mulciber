# mulciber

A 3D model viewer and editor for people who 3D print. It offers the simple solid editing of
Microsoft 3D Builder (primitives, merge, subtract, intersect, split, emboss), and opens and saves
Bambu Studio 3MF projects without losing their plates, filaments, painting or print settings. Import
plugins add other formats. Windows is released first; macOS and Linux are built and tested from the
start.

**Status: early viewer.** The app opens 3MF files, Bambu Studio projects, and STL and OBJ files. It
shows their parts, plates, filament colors and painting, and finds holes and other faults. You can
add shapes, arrange, combine and split objects, and save the result. Changed Bambu Studio projects
keep their settings. Read
[`docs/`](docs/README.md) for what is planned.

## Build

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

On Windows, unpack the `.zip` and make the installer from it with [Inno Setup](https://jrsoftware.org/isinfo.php)
6.3 or later:

```bash
ISCC /DSource=C:\path\to\Mulciber-0.1.0-windows-x64 packaging\windows\mulciber.iss
```

See [`docs/requirements.md`](docs/requirements.md) for what must work on every platform.

## License

Apache License 2.0. See [`LICENSE`](LICENSE).
