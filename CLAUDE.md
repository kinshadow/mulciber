# mulciber (Qt desktop app for Windows, macOS and Linux)

## Commands

- Configure: `cmake --preset debug` (also `release`, `asan`). Qt is found through `CMAKE_PREFIX_PATH`.
- Build: `cmake --build --preset debug`
- Test: `ctest --preset debug`; without a display on Linux, put `xvfb-run -a` in front
- Format C++: `cmake --build --preset debug --target format`; QML: `qmlformat -i <file>`
- Lint: `cmake --build --preset debug --target lint`, and `--target all_qmllint`
- Package: `cpack --preset release`, after building the release preset

Before calling a change done: build, tests, `format-check`, `lint` and `all_qmllint` pass here. Say
which platforms it has not been tried on; the workflow in `.github/` covers all three.

## Layout

- `src/core/`: plain C++ with no Qt; most logic and most tests belong here. One library for each folder
- `src/render/`: the viewport's drawing code and shaders; the only place that uses `QRhi`
- `src/ui/`: QML screens, and the thin C++ types that connect them to `core/` and `render/`
- `src/platform/`: the only place for operating-system code; no Qt
- `src/plugins/`: finds plugins, runs them in the worker, and checks what comes back
- `src/worker/`: the `mulciber_worker` program, which runs one plugin; no Qt
- `sdk/`: the public interface for plugins, in C, with an optional C++ layer
- `plugins/`: the plugins that come with the app; they use only `sdk/`
- `src/main.cc`: startup only
- `tests/`: `core/*_test.cc` for C++, `qml/tst_*.qml` for the UI, `plugins/` for the worker and importers
- `tools/`: small programs for experiments, not in the package
- `cmake/Dependencies.cmake`: third-party libraries, each fixed to a release
- `packaging/`: installer settings
- `samples/`: models for users to try, not in the package
- `docs/requirements.md`: numbered requirements; read the section you are about to change
- `docs/lessons-learned.md`: hard problems and their solutions; look here first when something is odd
- `docs/README.md`: list of the other specifications (formats, plugins, UI, architecture, roadmap)

`docs/architecture.md` describes the planned layout. Create the other folders when first needed.

## Rules

- No platform `#ifdef` outside `src/platform/`, no direct graphics API calls (only `QRhi`), no fixed paths.
- One control style and one set of screens for all platforms.
- QML shows state; decisions and calculations go in C++.
- No code copied or translated from Bambu Studio or other slicers (AGPL), and no GPL libraries.
- When saving 3MF, keep everything that wasn't edited, including what we don't recognize.
- An editing operation gives a valid solid, or fails and changes nothing. Only mesh editing mode may
  leave a part broken between steps.
- Everything the user can configure goes in the XML profile (CF1), never in `QSettings`. Only
  `src/update/` may use the network (SC1).
- Never log the names or contents of the user's files (RO4), and never trust what a plugin returns.
- No fixed keys or buttons in views or tools: all input goes through the table of actions (CT13).
- A mesh operation in `src/core/mesh_ops/` never depends on another one; see `docs/mesh-editing.md`.
- After solving a problem that other projects could meet too, add it to `docs/lessons-learned.md` in the
  same change: what was seen, the cause, the fix. The file says what belongs there.
- Ask before adding a Qt module: some are GPL-only, which would affect the app's license.
- Full standards: the `desktop-standards` skill, if the project-standards plugin is installed.
